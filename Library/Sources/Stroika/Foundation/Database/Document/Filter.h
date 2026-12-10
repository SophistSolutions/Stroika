/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#ifndef _Stroika_Foundation_Database_Document_Filter_h_
#define _Stroika_Foundation_Database_Document_Filter_h_ 1

#include "Stroika/Foundation/StroikaPreComp.h"

#include "Stroika/Foundation/Characters/String.h"
#include "Stroika/Foundation/Containers/Sequence.h"
#include "Stroika/Foundation/DataExchange/VariantValue.h"
#include "Stroika/Foundation/Database/Document/Document.h"

/**
 *  \file
 * 
 *  \note Code-Status:  <a href="Code-Status.md#Alpha">Alpha</a>
 */

namespace Stroika::Foundation::Database::Document {

    using Containers::Sequence;

    namespace FilterElements {

        /**
         *  \brief The name of a document's top-level field, or kID (String like object, but explicitly different type)
         *
         *  \pre IsTopLevelFieldName (*this) - checked where a Filter is made, and where a comparison is matched
         */
        struct FieldName : String {
            using String::String;
            bool operator== (const FieldName&) const = default;
        };

        /**
         *  \brief True if name can name a top-level field on every engine: no '.' or '"', and no leading '$' (MongoDB and
         *         SQLite read a path, or an operator, in those)
         *
         *  A filter takes only top-level field names for now, so a name means the same on every engine: "a.b" would be the
         *  field b of the map in field a to MongoDB and SQLite, but a field named "a.b" to the local engines. Paths to nested
         *  fields may come later (a future extension) - meaning the same on every engine; until then this rule keeps a
         *  dotted name from matching differently, and silently, on different engines.
         */
        bool IsTopLevelFieldName (const String& name);

        /**
         * \note this special value kID is used to identify the ID field in a document. Its value is "_id" (in mongodb, but in this API, its "id")
         * ?????? dont want to hardwire queer choice of mongodb, but dont want to have todo a lot of needless mapping/translation later. RETHINK!!!
         */
        static inline const FieldName kID{Database::Document::kID};

        /**
         * VariantValue like object, but explicitly different type
         */
        struct Value : VariantValue {
            using VariantValue::VariantValue;

            bool operator== (const Value&) const = default;
        };

        /**
         *  \brief How a Comparison relates a field to a value
         */
        enum class Relation {
            eEquals,
            eLess,
            eLessOrEqual,
            eGreater,
            eGreaterOrEqual
        };

        /**
         *  \brief fLHS RELATION fRHS: a document's field compared with a value - or with another of its fields
         *
         *  A comparison means the same on every engine - whether the database runs it, or Matches runs it on the documents
         *  the database returns. A field matches only if it holds the same kind of value as fRHS:
         *      o   a number (integer, unsigned or float): a field holding a number; compared exactly - integers as integers,
         *          an integer with a float with no rounding (as SQLite and MongoDB compare them)
         *      o   text - a String, Date or DateTime: a field holding text; compared by code point, case-sensitive (String's
         *          <=>) - a Date or DateTime as it is stored (@see Document): so a DateTime in time order with any the
         *          database holds, whatever zone each was written in
         *      o   null (Equals only): a field holding null - or no such field
         *      o   a bool (Equals only): a field holding that bool
         *  So a missing field never matches a range, and nor does a field of another kind: a number is never "less than" a
         *  String, and a bool or null is no number.
         *
         *  Compared with another field (fRHS holds a FieldName), both fields must be present, of the same kind as above;
         *  Matches does this on every engine, after the database.
         *
         *  Not supported: a field holding an array, a map or a BLOB. Today such a field never matches, on every engine; a later
         *  version may compare one.
         *
         *  Unspecified: a float NaN or infinity.
         *
         *  \pre IsTopLevelFieldName (fLHS) - and (fRHS), where it holds a FieldName
         *  \pre a Value fRHS holds a number, String, Date or DateTime - or, for Equals, also null or a bool
         *  \pre (fLHS == kID) => a Value fRHS holds a String (an ID is text)
         *
         *  \par Example Usage
         *      \code
         *          using namespace Database::Document::FilterElements;
         *
         *          // the documents whose field "sequence" (a number) is above the highest one already read
         *          int64_t lastSeen = 1234;
         *          auto    newer    = c.GetAll (Filter{{Greater{.fLHS = FieldName{"sequence"}, .fRHS = Value{lastSeen}}}});
         *
         *          // the documents whose field "start" (a DateTime) is in one week
         *          DateTime weekStart{Date{Year{2026}, December, day{7}}, TimeOfDay{0h}, Timezone::kUTC};
         *          auto     week = c.GetAll (Filter{{GreaterOrEqual{.fLHS = FieldName{"start"}, .fRHS = Value{weekStart}},
         *                                            Less{.fLHS = FieldName{"start"}, .fRHS = Value{weekStart.AddDays (7)}}}});
         *
         *          // a range of IDs. An ID is text - a GUID's, unless the application gives each document its own (with
         *          // fAddAllowsExternallySpecifiedIDs; SQLite and MongoDB take any text). They index the ID, so a range of
         *          // IDs reads only the documents in it, where a range of another field reads every document. Here each ID
         *          // is "<series>/<UTC start time>", e.g. "cpu/2026-12-08T14:00:00Z", so one series' week is one range:
         *          auto cpuWeek = c.GetAll (Filter{{GreaterOrEqual{.fLHS = kID, .fRHS = Value{"cpu/2026-12-07"_k}},
         *                                           Less{.fLHS = kID, .fRHS = Value{"cpu/2026-12-14"_k}}}});
         *      \endcode
         */
        template <Relation RELATION>
        struct Comparison {
            /**
             *  \brief RELATION - so code given any Comparison (a visit over an Operation) can tell which it is
             */
            static constexpr Relation kRelation = RELATION;

            FieldName                 fLHS;
            variant<FieldName, Value> fRHS;

            /**
             *  \brief Does doc's field fLHS relate to fRHS (a value, or doc's field fRHS) as RELATION says - by the rules
             *         above?
             */
            nonvirtual bool Matches (const Database::Document::Document& doc) const;

            /**
             *  @see Characters::ToString ()
             */
            nonvirtual String ToString () const;

            bool operator== (const Comparison&) const = default;
        };
        using Equals         = Comparison<Relation::eEquals>;         ///< \brief field == value
        using Less           = Comparison<Relation::eLess>;           ///< \brief field < value
        using LessOrEqual    = Comparison<Relation::eLessOrEqual>;    ///< \brief field <= value
        using Greater        = Comparison<Relation::eGreater>;        ///< \brief field > value
        using GreaterOrEqual = Comparison<Relation::eGreaterOrEqual>; ///< \brief field >= value

        /**
         *  \brief One of a Filter's conjuncts
         */
        using Operation = variant<Equals, Less, LessOrEqual, Greater, GreaterOrEqual>;

        /**
         *  Call the .Matches() method of the appropriate variant.
         */
        bool Matches (const Operation& op, const Database::Document::Document& doc);

        namespace Private_ {
            bool Matches (Relation relation, const FieldName& lhs, const variant<FieldName, Value>& rhs, const Database::Document::Document& doc);
            String ToString (Relation relation, const FieldName& lhs, const variant<FieldName, Value>& rhs);
        }

    }

    /**
     *  \brief A conjunction (AND) of comparisons - FilterElements::Operation - each of a document's field with a value, or
     *         with another of its fields
     *
     *  Each engine runs in the database the comparisons it can, and the rest (Matches) on the documents the database
     *  returns - with the same result either way (@see FilterElements::Comparison).
     *
     *  The design is conjunctive normal form: any query - of ANDs, ORs and NOTs - can be written as an AND of terms, each an
     *  OR of comparisons (or their negations). So a Filter is an AND at the top, with one level of ORs under it. Today each
     *  term is a single comparison: ORs (and negations) are a future extension.
     *
     *  \par Example Usage
     *      \code
     *          auto filter = Filter{{FilterElements::Equals{.fLHS = FilterElements::FieldName{kID}, .fRHS = FilterElements::Value{id}}}};
     *          auto allWithID = db.GetAll (filter);
     *      \endcode
     *
     */
    class Filter {
    public:
        /**
         *  \brief A document matches the filter if it matches every one of the conjunction's comparisons (an AND)
         *
         *  A Date or DateTime value is kept as it is stored (@see Document) - the text it compares as - so it is converted
         *  once, not for each document: GetConjunctionOperations () gives it back as that String.
         *
         *  \pre each comparison's preconditions (FilterElements::Comparison)
         */
        Filter (const Sequence<FilterElements::Operation>& conjunction);

    public:
        /**
         */
        nonvirtual bool Matches (const Database::Document::Document& doc) const;

    public:
        nonvirtual Sequence<FilterElements::Operation> GetConjunctionOperations () const;

    public:
        /**
         *  @see Characters::ToString ()
         */
        nonvirtual String ToString () const;

    private:
        // todo list of function objects - or operator, arglist, with predefined constant functions for equals, and a few others
        // hardwired ones can be passed to mongo, and others applied ex-post-facto

        // conjunctive normal form (CNF)
        Sequence<FilterElements::Operation> fConjunction_;
    };

}

/*
 ********************************************************************************
 ***************************** Implementation Details ***************************
 ********************************************************************************
 */
#include "Filter.inl"

#endif /*_Stroika_Foundation_Database_Document_Filter_h_*/
