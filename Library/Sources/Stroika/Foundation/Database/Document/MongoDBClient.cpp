/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#include "Stroika/Foundation/StroikaPreComp.h"

#include <algorithm>
#include <cmath>
#include <limits>

#if qStroika_HasComponent_mongocxxdriver
DISABLE_COMPILER_MSC_WARNING_START (4166) // avoid warning of buggy usage cdecl on CTOR/DTOR- only shows up on x86 MSVC compilers
#if defined(__clang_major__) and (16 < __clang_major__ && __clang_major__ < 21)
DISABLE_COMPILER_CLANG_WARNING_START ("clang diagnostic ignored \"-Wdeprecated-literal-operator\""); // ...bsoncxx/v_noabi/bsoncxx/json.hpp:85:54: warning: identifier '_bson' preceded by whitespace in a literal operator declaration is deprecated [-Wdeprecated-literal-operator]
#endif
#include <bsoncxx/builder/basic/document.hpp>
#include <bsoncxx/document/value.hpp>
#include <bsoncxx/json.hpp>
#include <bsoncxx/string/to_string.hpp>
#include <bsoncxx/types.hpp>
#include <bsoncxx/types/bson_value/value.hpp>
#include <bsoncxx/types/bson_value/view.hpp>
#include <bsoncxx/view_or_value.hpp>
#include <mongocxx/client.hpp>
#include <mongocxx/collection.hpp>
#include <mongocxx/exception/exception.hpp>
#include <mongocxx/exception/operation_exception.hpp>
#include <mongocxx/instance.hpp>
#include <mongocxx/pipeline.hpp>
#include <mongocxx/pool.hpp>
#include <mongocxx/uri.hpp>
#if defined(__clang_major__) and (16 < __clang_major__ && __clang_major__ < 21)
DISABLE_COMPILER_CLANG_WARNING_END ("clang diagnostic ignored \"-Wdeprecated-literal-operator\"");
#endif
DISABLE_COMPILER_MSC_WARNING_END (4166)
#endif

#include "Stroika/Foundation/Characters/CString/Utilities.h"
#include "Stroika/Foundation/Characters/Format.h"
#include "Stroika/Foundation/Characters/Number.h"
#include "Stroika/Foundation/Containers/Concrete/Sequence_stdvector.h"
#include "Stroika/Foundation/Containers/Concrete/SequencedMapping_HashTable.h"
#include "Stroika/Foundation/DataExchange/Variant/JSON/Reader.h"
#include "Stroika/Foundation/DataExchange/Variant/JSON/Writer.h"
#include "Stroika/Foundation/Database/Exception.h"
#include "Stroika/Foundation/Debug/Main.h"
#include "Stroika/Foundation/Memory/BlockAllocated.h"
#include "Stroika/Foundation/Memory/Common.h"

#include "MongoDBClient.h"

using namespace Stroika::Foundation;
using namespace Stroika::Foundation::Characters;
using namespace Stroika::Foundation::Containers;
using namespace Stroika::Foundation::Database;
using namespace Stroika::Foundation::Database::Document::MongoDBClient;
using namespace Stroika::Foundation::DataExchange;
using namespace Stroika::Foundation::Debug;
using namespace Stroika::Foundation::Execution;
using namespace Stroika::Foundation::Memory;

using Containers::Concrete::Sequence_stdvector;
using Containers::Concrete::SequencedMapping_HashTable;

using Database::Document::EngineProperties;
using Database::Document::Filter;
using Database::Document::IDType;
using Database::Document::Projection;
using Database::Document::Private_::AsStored;

// Set to 1 to turn on aggressive noisy DbgTrace in this module
#define USE_NOISY_TRACE_IN_THIS_MODULE_ 0

/**
 *  Character set Docx
 *      Haven't found clear docs about characterset (apis all take 'string') - but it appears (search through docs for
 *      characterset comes up with nothing but UTF-8) that they use UTF-8.
 */

#if qStroika_HasComponent_mongocxxdriver

using bsoncxx::builder::basic::kvp;
using bsoncxx::builder::basic::make_array;
using bsoncxx::builder::basic::make_document;
using bsoncxx::builder::basic::sub_array;
using bsoncxx::builder::basic::sub_document;

namespace {
    const String kMongoID_ = "_id"sv;
}

namespace {
    atomic<unsigned int> sActivatorLiveCnt_{0};
}

namespace {
    auto ConnectionString2MongoURI_ (const String& connectionString)
    {
        return mongocxx::uri{connectionString.AsUTF8<string> ()};
    }
}

namespace {
    bsoncxx::types::bson_value::value ToBSONId_ (const string_view& s)
    {
        if (s.length () == 24) {
            // check just hex digits too?
            return bsoncxx::types::b_oid{bsoncxx::oid{s}};
        }
        else {
            return bsoncxx::types::bson_value::value{s};
        }
    }
}

namespace {
    String cvt2String_ (const bsoncxx::stdx::string_view& bs)
    {
        return String::FromUTF8 (SpanBytesCast<span<const char8_t>> (span{bs}));
    }
    String cvt2String_ (const bsoncxx::types::b_string& bs)
    {
        return String::FromUTF8 (SpanBytesCast<span<const char8_t>> (span{bs.value}));
    }
}

namespace {
    [[noreturn]] void DoReThrow_ ()
    {
        // @todo ALSO - should check if current_exception() already a Stroika exception - and only bother wrapping native mongo ones, but this caputres
        // most such cases...
        if (AnyCurrentActivities ()) {
            // capture current activities in message
            Throw (NestedException{current_exception ()});
        }
        else {
            ReThrow ();
        }
    }
    String ID_2_string_ (const bsoncxx::types::bson_value::view& value)
    {
        switch (value.type ()) {
            case bsoncxx::type::k_oid:
                return String{value.get_oid ().value.to_string ()};
            case bsoncxx::type::k_string:
                return cvt2String_ (value.get_string ());
            default:
                AssertNotReached ();
                return String{};
        }
    }
    template <Common::IAnyOf<bsoncxx::types::bson_value::view, bsoncxx::document::element, bsoncxx::document::value, bsoncxx::array::element> T>
    VariantValue BSON2VV_ (const T& value)
    {
        switch (value.type ()) {
            case bsoncxx::type::k_double:
                return value.get_double ().value;
            case bsoncxx::type::k_string:
                return cvt2String_ (value.get_string ());
            case bsoncxx::type::k_document: {
                // a BSON document's members are ordered: kept in that order, built directly (an Add with no virtual call), then moved
                // into a SequencedMapping_HashTable
                SequencedMapping_HashTable<String, VariantValue>::INSERTION_ORDERED_HASHTABLE<> vvResult;
                const bsoncxx::types::b_document&                                               thisDoc = value.get_document ();
                for (auto di : thisDoc.value) {
                    vvResult.Add (String::FromUTF8 (span{di.key ()}), BSON2VV_ (di));
                }
                return VariantValue{SequencedMapping_HashTable<String, VariantValue>{move (vvResult)}};
            }
            case bsoncxx::type::k_array: {
                vector<VariantValue>           vvResult;
                const bsoncxx::types::b_array& thisArray = value.get_array ();
                vvResult.reserve (distance (thisArray.value.begin (), thisArray.value.end ()));
                for (auto ai : thisArray.value) {
                    vvResult.push_back (BSON2VV_ (ai));
                }
                return VariantValue{Sequence_stdvector<VariantValue>{move (vvResult)}};
            }
            case bsoncxx::type::k_binary:
                return Memory::BLOB{span{value.get_binary ().bytes, static_cast<size_t> (value.get_binary ().size)}};
            case bsoncxx::type::k_undefined:
                return VariantValue{nullptr}; // Stroika VariantValue doesn't distinguish between null and undefined
            case bsoncxx::type::k_oid:
                return String{value.get_oid ().value.to_string ()};
            case bsoncxx::type::k_bool:
                return static_cast<bool> (value.get_bool ());
            case bsoncxx::type::k_date:
                // Note - STROIKA doesn't usually (ever) generate these, because of problems documented in VV2BSONV_
                return Time::DateTime{chrono::time_point<chrono::system_clock>{value.get_date ().value}}; // UTC datetime.
            case bsoncxx::type::k_null:
                return VariantValue{nullptr};
            case bsoncxx::type::k_regex:
                return cvt2String_ (value.get_regex ().regex); // its pattern: VariantValue has no regex (its options are lost)
            case bsoncxx::type::k_dbpointer:
                WeakAssertNotReached (); ///< DBPointer. @deprecated
                return VariantValue{};
            case bsoncxx::type::k_code:
                WeakAssertNotReached ();
                return VariantValue{};
            case bsoncxx::type::k_symbol:
                WeakAssertNotReached (); ///< Symbol. @deprecated
                return VariantValue{};
            case bsoncxx::type::k_codewscope:
                WeakAssertNotReached ();
                return VariantValue{};
            case bsoncxx::type::k_int32:
                return value.get_int32 ().value;
            case bsoncxx::type::k_timestamp:
                WeakAssertNotReached (); // not sure how to translate/interpret
                return VariantValue{};
            case bsoncxx::type::k_int64:
                return value.get_int64 ().value;
            case bsoncxx::type::k_decimal128: {
                // VV2BSONV_ writes one for an unsigned integer past int64's range: read back as that; another, as a double
                string text = value.get_decimal128 ().value.to_string ();
                if (auto u = Characters::Number::ParseQuietly<uint64_t> (span{text})) {
                    return VariantValue{*u};
                }
                return Characters::Number::Parse<double> (span{text});
            }
            case bsoncxx::type::k_maxkey:
            case bsoncxx::type::k_minkey:
                WeakAssertNotReached (); // not sure what todo
                return VariantValue{};
            default:
                AssertNotReached (); // all cases covered
                return VariantValue{};
        }
    }
    bsoncxx::types::bson_value::value VV2BSONV_ (const VariantValue& vv)
    {
        using namespace std::chrono;
        // @todo adequate first draft, but not 100% right conversions --LGP 2025-03-24
        switch (vv.GetType ()) {
            case VariantValue::Type::eNull:
                return bsoncxx::types::bson_value::value{nullptr};
            case VariantValue::Type::eBLOB:
                return bsoncxx::types::bson_value::value{vv.As<Memory::BLOB> ().As<vector<uint8_t>> ()};
            case VariantValue::Type::eBoolean:
                return bsoncxx::types::bson_value::value{vv.As<bool> ()};
            case VariantValue::Type::eInteger:
                return bsoncxx::types::bson_value::value{vv.As<int64_t> ()};
            case VariantValue::Type::eUnsignedInteger: {
                uint64_t u = vv.As<uint64_t> ();
                if (u <= static_cast<uint64_t> (numeric_limits<int64_t>::max ())) {
                    return bsoncxx::types::bson_value::value{static_cast<int64_t> (u)};
                }
                // past BSON's largest integer (int64): a Decimal128 holds it exactly, and BSON2VV_ reads it back as this
                return bsoncxx::types::bson_value::value{bsoncxx::types::b_decimal128{bsoncxx::decimal128{to_string (u)}}};
            }
            case VariantValue::Type::eFloat:
                return bsoncxx::types::bson_value::value{vv.As<double> ()};
            case VariantValue::Type::eDate:
                // MongoDB doesn't support dates before 1970, so store as string
                // Also, because mongocxx api uses system_clock, which is neither a steady_clock nor monotonic_clock, its really not suitable for roundtripping.
                // So just store dates as strings in the database (and our read code will convert them back to DateTime as appropriate - really VariantValue)
                //      if (Date dt = vv.As<Date> (); dt > Date{1970y / January / 1d}) {
                //          return bsoncxx::types::bson_value::value{bsoncxx::types::b_date{dt.As<std::chrono::system_clock::time_point> ()}};
                //      }
                return AsStored (vv).As<String> ().AsUTF8<string> (); // as every engine stores one (@see Document)
            case VariantValue::Type::eDateTime:
                // MongoDB doesn't support dates before 1970, so store as string
                // Also, because mongocxx api uses system_clock, which is neither a steady_clock nor monotonic_clock, its really not suitable for roundtripping.
                // So just store dates as strings in the database (and our read code will convert them back to DateTime as appropriate - really VariantValue)
                //      if (DateTime dt = vv.As<DateTime> ().AsUTC (); dt.GetDate () > Date{1970y / January / 1d}) {
                //          return bsoncxx::types::bson_value::value{bsoncxx::types::b_date{dt.As<std::chrono::system_clock::time_point> ()}};
                //      }
                return AsStored (vv).As<String> ().AsUTF8<string> (); // as every engine stores one (@see Document): its UTC text
            case VariantValue::Type::eString:
                return bsoncxx::types::bson_value::value{vv.As<String> ().AsUTF8<string> ()};
            case VariantValue::Type::eArray: {
                bsoncxx::builder::basic::array bsonArr;
                for (const auto& ai : vv.As<Sequence<VariantValue>> ()) {
                    bsonArr.append (VV2BSONV_ (ai));
                }
                return bsoncxx::types::bson_value::value{bsonArr};
            }
            case VariantValue::Type::eMap: {
                bsoncxx::builder::basic::document bsonDoc;
                for (const KeyValuePair<String, VariantValue>& ai : vv.As<Mapping<String, VariantValue>> ()) {
                    bsonDoc.append (kvp (ai.fKey.AsUTF8<string> (), VV2BSONV_ (ai.fValue)));
                }
                return bsoncxx::types::bson_value::value{bsonDoc};
            }
            default:
                AssertNotReached (); // all cases covered
                return bsoncxx::types::bson_value::value{nullptr};
        }
    }
    Document::Document FromBSON_ (const bsoncxx::document::view_or_value& b)
    {
        Mapping<String, VariantValue> result;
        for (const bsoncxx::document::element& di : b.view ()) {
            result.Add (String::FromUTF8 (span{di.key ()}), BSON2VV_ (di));
        }
        if (result.ContainsKey (kMongoID_)) {
            // patch '_id':oid => 'id':string
            VariantValue idValue = result[kMongoID_]; // {id: {$oid -> 67da17b30c4265ac0302f483}}
            result.Remove (kMongoID_);
            result.Add (Database::Document::kID, idValue);
        }
        return result;
    }
    bsoncxx::document::value ToBSON_ (const Document::Document& vv)
    {
        // more complex, but more performant version of
        //      bsoncxx::from_json (Variant::JSON::Writer{}.WriteAsString (VariantValue{vvv}).AsUTF8<string> ());
        Document::Document newDoc = vv;
        optional<string>   id; // patch 'id':string => '_id':oid
        if (vv.ContainsKey (Database::Document::kID)) {
            auto idValue = vv[Database::Document::kID];
            newDoc.Remove (Database::Document::kID);
            id = idValue.As<String> ().AsUTF8<string> ();
        }
        bsoncxx::builder::basic::document bsonDoc;
        for (const KeyValuePair<String, VariantValue>& ai : newDoc) {
            bsonDoc.append (kvp (ai.fKey.AsUTF8<string> (), VV2BSONV_ (ai.fValue)));
        }
        if (id) {
            bsonDoc.append (kvp ("_id", ToBSONId_ (*id)));
        }
        return bsonDoc.extract ();
    }
}

namespace {
    using Document::FilterElements::Relation;

    // MongoDB's query operator for relation
    bsoncxx::stdx::string_view OperatorName_ (Relation relation)
    {
        switch (relation) {
            case Relation::eEquals:
                return "$eq";
            case Relation::eLess:
                return "$lt";
            case Relation::eLessOrEqual:
                return "$lte";
            case Relation::eGreater:
                return "$gt";
            case Relation::eGreaterOrEqual:
                return "$gte";
        }
        AssertNotReached ();
        return "$eq";
    }

    /*
     *  A filter's condition on field, for Comparison{field, value}.Matches - or nullopt where MongoDB cannot compare as Matches
     *  does, so Matches must. MongoDB's type bracketing keeps out a field of another kind, as Matches does: a number compares
     *  only with numbers (exactly, an int64 with a double too), text only with strings (by code point), and $eq null matches a
     *  missing field too. Left for Matches: an unsigned above int64's max (BSON has no such integer), and a NaN - which
     *  MongoDB orders below every number, and equal to itself, where Matches finds it unordered - and an infinity with it, as
     *  SQLite leaves them.
     *
     *  A field holding an array never matches, as on every engine (Comparison: not supported) - where MongoDB alone would match
     *  it if any element did: so each condition also requires that the field not be an array. A Date or DateTime compares as
     *  it is stored (@see Document), which VV2BSONV_ writes.
     *
     *  Text is a b_string: before mongo-cxx-driver 4.6.2 (CXX-3606) a bson_value::value holding "" appends a null - and a
     *  system-installed driver may be older.
     */
    optional<bsoncxx::document::value> ComparisonBSON_ (Relation relation, const String& field, const VariantValue& value)
    {
        auto on = [&] (const auto& v) {
            return make_document (kvp (field.AsUTF8<string> (), make_document (kvp (OperatorName_ (relation), v),
                                                                               kvp ("$not", make_document (kvp ("$type", "array"))))));
        };
        switch (value.GetType ()) {
            case VariantValue::eNull:
            case VariantValue::eBoolean: // Equals only (Comparison's \pre)
            case VariantValue::eInteger:
                return on (VV2BSONV_ (value));
            case VariantValue::eUnsignedInteger:
                if (value.As<unsigned long long> () <= static_cast<unsigned long long> (numeric_limits<int64_t>::max ())) {
                    return on (VV2BSONV_ (value));
                }
                return nullopt;
            case VariantValue::eFloat:
                if (isfinite (value.As<double> ())) {
                    return on (VV2BSONV_ (value));
                }
                return nullopt;
            case VariantValue::eString: {
                string text = value.As<String> ().AsUTF8<string> ();
                return on (bsoncxx::types::b_string{text});
            }
            case VariantValue::eDate:
            case VariantValue::eDateTime:
                return on (VV2BSONV_ (value)); // as stored - never "", so no null (above)
            default:
                return nullopt;
        }
    }

    /*
     *  An ObjectId's text - a document's ID, as Matches compares it - is its 12 bytes as 24 lowercase hex digits, which sort as
     *  the bytes do, as MongoDB compares ObjectIds.
     */
    constexpr size_t kObjectIDTextLength_ = 24;

    /*
     *  The least ObjectId text not below text (UTF-8, which sorts as its code points do) - so an ObjectId's text is below
     *  text exactly when it is below this - or nullopt where every ObjectId's text is below text.
     */
    optional<string> LeastObjectIDTextNotBelow_ (const string& text)
    {
        constexpr string_view kDigits_ = "0123456789abcdef"sv; // in order
        size_t                n        = 0;                    // text's leading digits, up to 24
        while (n < text.size () and n < kObjectIDTextLength_ and kDigits_.find (text[n]) != string_view::npos) {
            ++n;
        }
        string result = text.substr (0, n);
        if (n == text.size ()) {
            // all digits: the least ObjectId text beginning with them - text itself, at 24 digits
            result.append (kObjectIDTextLength_ - n, '0');
            return result;
        }
        if (n < kObjectIDTextLength_) {
            // text[n] is no digit: the least digit above it, if any, then 0s
            auto above = find_if (kDigits_.begin (), kDigits_.end (),
                                  [&] (char d) { return static_cast<unsigned char> (d) > static_cast<unsigned char> (text[n]); });
            if (above != kDigits_.end ()) {
                result += *above;
                result.append (kObjectIDTextLength_ - result.size (), '0');
                return result;
            }
        }
        // every ObjectId text beginning with result is below text: the least beginning with result's successor, if any
        while (not result.empty () and result.back () == 'f') {
            result.pop_back ();
        }
        if (result.empty ()) {
            return nullopt;
        }
        result.back () = result.back () == '9' ? 'a' : static_cast<char> (result.back () + 1);
        result.append (kObjectIDTextLength_ - result.size (), '0');
        return result;
    }

    /*
     *  Conditions on _id for Comparison{kID, id}.Matches, which compares the ID's text: one for the string _ids, and one for
     *  the ObjectId _ids - or nullopt where no ObjectId's text matches. Type bracketing keeps each to its own kind of _id:
     *  a string compares only with strings (by code point, as Matches compares text), an ObjectId only with ObjectIds.
     */
    tuple<bsoncxx::document::value, optional<bsoncxx::document::value>> IDComparisonBSON_ (Relation relation, const String& id)
    {
        auto onID = [] (bsoncxx::stdx::string_view op, const auto& v) {
            return make_document (kvp (kMongoID_.AsUTF8<string> (), make_document (kvp (op, v))));
        };
        auto onObjectIDs = [&] (bsoncxx::stdx::string_view op, const string& objectIDText) {
            return onID (op, bsoncxx::types::b_oid{bsoncxx::oid{objectIDText}});
        };
        string           text      = id.AsUTF8<string> ();
        auto             stringIDs = onID (OperatorName_ (relation), bsoncxx::types::b_string{text}); // a b_string, as ComparisonBSON_ says
        optional<string> least     = LeastObjectIDTextNotBelow_ (text);
        if (least == text) {
            return make_tuple (stringIDs, onObjectIDs (OperatorName_ (relation), text)); // an ObjectId's text: compare with it
        }
        // text is no ObjectId's: an ObjectId's text is below it where below least, and above it where not
        switch (relation) {
            case Relation::eLess:
            case Relation::eLessOrEqual:
                return make_tuple (stringIDs,
                                   least ? onObjectIDs ("$lt", *least)
                                         : make_document (kvp (kMongoID_.AsUTF8<string> (), make_document (kvp ("$type", "objectId")))));
            case Relation::eGreater:
            case Relation::eGreaterOrEqual:
                return make_tuple (stringIDs, least ? make_optional (onObjectIDs ("$gte", *least)) : nullopt);
            case Relation::eEquals:
                break;
        }
        return make_tuple (stringIDs, nullopt);
    }

    /**
     * Break the given Stroika filter into parts that can be remoted to MongoDB, and parts that must be handled locally
     */
    tuple<optional<bsoncxx::document::value>, optional<Filter>> Partition_ (const optional<Filter>& filter)
    {
        if (filter) {
            /*
             *  The top level conjunction's comparisons of a field with a value go to MongoDB, each a condition of its own in an
             *  $and - so several on one field all hold; the rest - a comparison of two fields, or with a value MongoDB cannot
             *  compare as Matches does (ComparisonBSON_) - stay for Matches, on the documents MongoDB returns.
             *
             *  An _id is a string or an ObjectId: the ID's comparisons go in an $or of two $ands - of the string _ids, and of the
             *  ObjectId _ids (IDComparisonBSON_) - so a range of IDs is a walk of the _id index for each.
             */
            Sequence<Document::FilterElements::Operation> clientSideOps;
            bsoncxx::builder::basic::array                conditions;
            bsoncxx::builder::basic::array                stringIDConditions;
            bsoncxx::builder::basic::array                objectIDConditions;
            bool                                          anyConditions     = false;
            bool                                          anyIDConditions   = false;
            bool                                          objectIDsCanMatch = true;
            for (const Document::FilterElements::Operation& op : filter->GetConjunctionOperations ()) {
                auto [relation, lhs, rhs] = visit ([] (const auto& c) { return make_tuple (c.kRelation, c.fLHS, c.fRHS); }, op);
                const Document::FilterElements::Value* value = get_if<Document::FilterElements::Value> (&rhs);
                if (value != nullptr and lhs == Database::Document::kID) {
                    auto [stringIDs, objectIDs] = IDComparisonBSON_ (relation, value->As<String> ());
                    stringIDConditions.append (stringIDs.view ());
                    if (objectIDs) {
                        objectIDConditions.append (objectIDs->view ());
                    }
                    else {
                        objectIDsCanMatch = false;
                    }
                    anyIDConditions = true;
                }
                else if (optional<bsoncxx::document::value> condition = value == nullptr ? nullopt : ComparisonBSON_ (relation, lhs, *value)) {
                    conditions.append (condition->view ());
                    anyConditions = true;
                }
                else {
                    clientSideOps += op; // keep for client side
                }
            }
            if (anyIDConditions) {
                bsoncxx::builder::basic::array idKinds;
                idKinds.append (make_document (kvp ("$and", stringIDConditions.view ())));
                if (objectIDsCanMatch) {
                    idKinds.append (make_document (kvp ("$and", objectIDConditions.view ())));
                }
                conditions.append (make_document (kvp ("$or", idKinds.view ())));
                anyConditions = true;
            }
            if (anyConditions) {
                // if we moved any to server side, then return the filter document and the client side ops
                return make_tuple (make_document (kvp ("$and", conditions.view ())),
                                   clientSideOps.empty () ? optional<Filter>{} : make_optional (Filter{clientSideOps}));
            }
            // else no change
            return make_tuple (nullopt, filter);
        }
        return make_tuple (nullopt, nullopt);
    }
}

namespace {
    /**
     * Break the given Stroika filter into parts that can be remoted to MongoDB, and parts that must be handled locally
     * 
     * @param filter 
     * @return tuple<optional<bsoncxx::document::value>, optional<Projection>> 
     * 
     * SEE https://stackoverflow.com/questions/62704615/mongodb-projection-on-c
     */
    tuple<optional<bsoncxx::document::value>, optional<Projection>> Partition_ (const optional<Projection>& p)
    {
        if (p) {
            /*
             *  support mongoProjection - e.g. {{a: 1, b:0}} etc...
             */
            tuple<Document::Projection::Flag, Set<String>> fields = p->GetFields ();
            Require (get<1> (fields).size () >= 1); // cannot (usefully) project to null-space
            bsoncxx::builder::basic::document projectionDoc;
            for (String f : get<1> (fields)) {
                String mongoFieldName = f;
                if (mongoFieldName == Database::Document::kID) {
                    mongoFieldName = kMongoID_;
                }
                projectionDoc.append (kvp (mongoFieldName.AsUTF8<string> (), get<0> (fields) == Document::Projection::Flag::eInclude ? 1 : 0));
            }
            if (get<0> (fields) == Document::Projection::Flag::eInclude and not get<1> (fields).Contains (Database::Document::kID)) {
                projectionDoc.append (kvp (kMongoID_.AsUTF8<string> (), 0)); // MongoDB gives _id unless told not to
            }
            return make_tuple (projectionDoc.extract (), nullopt);
        }
        return make_tuple (nullopt, nullopt);
    }
}

namespace {
    template <InternallySynchronized SYNC_STYLE>
    using MyMaybeLock_ =
        conditional_t<SYNC_STYLE == InternallySynchronized::eNotKnownInternallySynchronized, Debug::AssertExternallySynchronizedChecker, recursive_mutex>;
    static_assert (Common::StdCompat::BasicLockable<MyMaybeLock_<InternallySynchronized::eNotKnownInternallySynchronized>>);
    static_assert (Common::StdCompat::BasicLockable<MyMaybeLock_<InternallySynchronized::eInternallySynchronized>>);
}

namespace {
    template <Execution::InternallySynchronized SYNC_STYLE>
    struct AdminRep_ final : Stroika::Foundation::Database::Document::MongoDBClient::AdminConnection::IRep {
#if qCompilerAndStdLib_NO_UNIQUE_ADDR_REALLYREALLY_Buggy
        variant<mongocxx::client, mongocxx::pool::entry> fClientStorage_;
        mongocxx::client*                                fClientPtr_;
        Stroika_ATTRIBUTE_NO_UNIQUE_ADDRESS mutable MyMaybeLock_<SYNC_STYLE> fMaybeLock_; // mutable cuz this is what we lock to assure internal sync for const/non-const methods
#else
        Stroika_ATTRIBUTE_NO_UNIQUE_ADDRESS mutable MyMaybeLock_<SYNC_STYLE> fMaybeLock_; // mutable cuz this is what we lock to assure internal sync for const/non-const methods
        variant<mongocxx::client, mongocxx::pool::entry> fClientStorage_;
        mongocxx::client*                                fClientPtr_;
#endif

        AdminRep_ (const AdminRep_&) = delete;
        AdminRep_ (const AdminConnection::Options& options)
        {
            TraceContextBumper ctx{"MongoDBClient:::AdminConnection::Rep_::CTOR"};
            if (auto os = get_if<String> (&options.fConnectionTarget)) {
                fClientStorage_ = mongocxx::client{ConnectionString2MongoURI_ (*os)};
                fClientPtr_     = get_if<mongocxx::client> (&fClientStorage_);
            }
            else if (auto op = get_if<ConnectionPool> (&options.fConnectionTarget)) {
                fClientStorage_ = op->PeekPool ().acquire ();
                fClientPtr_     = get<mongocxx::pool::entry> (fClientStorage_).operator->();
            }
            EnsureNotNull (fClientPtr_);
        }
        ~AdminRep_ () = default;

        // MongoDBClient::Connection::IRep overrides
    public:
        virtual mongocxx::client& GetClientRef () override
        {
            return *fClientPtr_;
        }
        virtual Document::Document run_command (const Document::Document& v) override
        {
#if USE_NOISY_TRACE_IN_THIS_MODULE_
            TraceContextBumper ctx{"MongoDBClient::AdminRep_::run_command"};
#endif
            scoped_lock critSec{fMaybeLock_};
            try {
                return FromBSON_ (fClientPtr_->database ("admin").run_command (ToBSON_ (v)));
            }
            catch (...) {
                DoReThrow_ ();
            }
        }
        virtual Set<String> GetDatabases () override
        {
            scoped_lock critSec{fMaybeLock_};
            try {
                vector<string> n = fClientPtr_->list_database_names ();
                return Iterable<string>{n}.Map<Set<String>> ([] (string i) { return String::FromUTF8 (i); });
            }
            catch (...) {
                DoReThrow_ ();
            }
        }
        virtual void DropDatabase (const String& dbName) override
        {
            scoped_lock critSec{fMaybeLock_};
            try {
                mongocxx::database{fClientPtr_->database (dbName.AsUTF8<string> ())}.drop ();
            }
            catch (...) {
                DoReThrow_ ();
            }
        }
        virtual void CreateDatabase (const String& dbName) override
        {
            scoped_lock critSec{fMaybeLock_};
            try {
                // doesn't appear to be anything todo to create the database except maybe  writing to it
                mongocxx::database d{fClientPtr_->database (dbName.AsUTF8<string> ())};
                d.create_collection ("_junk_");
                d.collection ("_junk_").drop ();
            }
            catch (...) {
                DoReThrow_ ();
            }
        }
    };
}

namespace {
    template <Execution::InternallySynchronized SYNC_STYLE>
    struct ConnectionRep_ final : Stroika::Foundation::Database::Document::MongoDBClient::Connection::IRep {
        struct CollectionRep_ final : Stroika::Foundation::Database::Document::Collection::IRep {
            shared_ptr<ConnectionRep_> fConnectionRep_; // save to bump reference count
            mongocxx::collection       fCollection_;

            CollectionRep_ (const shared_ptr<ConnectionRep_>& connectionRep, const String& collectionName)
                : fConnectionRep_{connectionRep}
                , fCollection_{connectionRep->fDatabase_.collection (collectionName.AsUTF8<string> ())}
            {
            }
            virtual String GetName () const override
            {
                return cvt2String_ (fCollection_.name ());
            }
            virtual IDType Add (const Document::Document& v) override
            {
#if USE_NOISY_TRACE_IN_THIS_MODULE_
                TraceContextBumper ctx{"MongoDBClient::CollectionRep_::Add"};
#endif
                Require (not v.ContainsKey (Database::Document::kID) or fConnectionRep_->fOptions_.fAddAllowsExternallySpecifiedIDs);
                scoped_lock declareContext{fConnectionRep_->fMaybeLock_};
                return fConnectionRep_->WrapExecute_ (
                    [&] () {
                        try {
                            // auto insert_one_result = fCollection_.insert_one(make_document(kvp("i", 0)));
                            if (auto insert_one_result = fCollection_.insert_one (ToBSON_ (v))) {
                                return ID_2_string_ (insert_one_result->inserted_id ());
                            }
                        }
                        catch (...) {
                            DoReThrow_ ();
                        }
                        Throw (Execution::Exception<runtime_error>{"failed to add document"sv});
                    },
                    cvt2String_ (fCollection_.name ()), true);
            }
            virtual optional<Document::Document> Get (const IDType& id, const optional<Projection>& projection) override
            {
#if USE_NOISY_TRACE_IN_THIS_MODULE_
                TraceContextBumper ctx{"MongoDBClient::CollectionRep_::Get"};
#endif
                scoped_lock declareContext{fConnectionRep_->fMaybeLock_};
                return fConnectionRep_->WrapExecute_ (
                    [&] () -> optional<Document::Document> {
                        try {
                            bsoncxx::builder::basic::document filterDoc;
                            filterDoc.append (kvp ("_id", ToBSONId_ (id.AsUTF8<string> ()))); //kMongoID
                            auto [mongoProjection, myProjection] = Partition_ (projection);
                            mongocxx::options::find o;
                            if (mongoProjection) {
                                o.projection (mongoProjection->view ());
                            }
                            auto result = fCollection_.find_one (filterDoc.view (), o);
                            if (result) {
                                auto rr = FromBSON_ (bsoncxx::document::view_or_value{*result});
                                if (myProjection) {
                                    rr = myProjection->Apply (rr);
                                }
                                return rr;
                            }
                            return nullopt;
                        }
                        catch (...) {
                            DoReThrow_ ();
                        }
                    },
                    cvt2String_ (fCollection_.name ()), false);
            }
            virtual Sequence<Document::Document> GetAll (const optional<Filter>& filter, const optional<Projection>& projection) override
            {
#if USE_NOISY_TRACE_IN_THIS_MODULE_
                TraceContextBumper ctx{"MongoDBClient::CollectionRep_::GetAll", "filter={}, projection={}"_f, filter, projection};
#endif
                scoped_lock declareContext{fConnectionRep_->fMaybeLock_};
                return fConnectionRep_->WrapExecute_ (
                    [&] () {
                        auto [mongoFilter, myFilter] = Partition_ (filter);
                        // must be careful if myFilter != nullptr, may not be able to do projection server-side!
                        // cuz data needed client side to do the filtering...
                        auto [mongoProjection, myProjection] = myFilter == nullopt ? Partition_ (projection) : make_tuple (nullopt, projection);
                        if constexpr (USE_NOISY_TRACE_IN_THIS_MODULE_) {
                            DbgTrace ("myFilter={}"_f, myFilter);
                            if (mongoFilter) {
                                //    DbgTrace ("mongoFilter={}"_f, BSON2VV_ (*mongoFilter));
                            }
                        }
                        Sequence<Document::Document> result;
                        mongocxx::options::find      o;
                        if (mongoProjection) {
                            o.projection (mongoProjection->view ());
                        }
                        try {
                            auto cursor = fCollection_.find (mongoFilter ? mongoFilter->view () : bsoncxx::builder::basic::document{}.view (), o);
                            for (auto&& doc : cursor) {
                                auto rr = FromBSON_ (doc);
                                if (not myFilter or myFilter->Matches (rr)) { // before the projection, which may drop fields it compares
                                    if (myProjection) {
                                        rr = myProjection->Apply (rr);
                                    }
                                    result += rr;
                                }
                            }
                            return result;
                        }
                        catch (...) {
                            DoReThrow_ ();
                        }
                    },
                    cvt2String_ (fCollection_.name ()), false);
            }
            virtual void Update (const IDType& id, const Document::Document& newV, const optional<Set<String>>& onlyTheseFields) override
            {
#if USE_NOISY_TRACE_IN_THIS_MODULE_
                TraceContextBumper ctx{"MongoDBClient::CollectionRep_::Update"};
#endif
                scoped_lock declareContext{fConnectionRep_->fMaybeLock_};
                fConnectionRep_->WrapExecute_ (
                    [&] () {
                        try {
                            bsoncxx::document::value idFilter = make_document (kvp ("_id", ToBSONId_ (id.AsUTF8<string> ())));
                            if (onlyTheseFields) {
                                /*
                                 *  One update, so no other writer's change can come between reading the document and writing it back: each
                                 *  field named gets newV's value, or is removed where newV has none. By its name - $setField and $unsetField
                                 *  (MongoDB 5.0) in an update pipeline - where $set and $unset would read a '.' in a name as a path into a
                                 *  sub-document, and a leading '$' as an operator; $literal keeps each name and value as given.
                                 */
                                mongocxx::pipeline update;
                                bool               anyField = false;
                                for (const String& field : *onlyTheseFields) {
                                    if (field == Database::Document::kID) {
                                        continue; // never written to the document
                                    }
                                    anyField                      = true;
                                    bsoncxx::document::value name = make_document (kvp ("$literal", field.AsUTF8<string> ()));
                                    if (optional<VariantValue> v = newV.Lookup (field)) {
                                        update.append_stage (make_document (kvp (
                                            "$replaceWith",
                                            make_document (kvp (
                                                "$setField", make_document (kvp ("field", name.view ()), kvp ("input", "$$ROOT"),
                                                                            kvp ("value", make_document (kvp ("$literal", VV2BSONV_ (*v))))))))));
                                    }
                                    else {
                                        update.append_stage (make_document (kvp (
                                            "$replaceWith", make_document (kvp ("$unsetField", make_document (kvp ("field", name.view ()),
                                                                                                              kvp ("input", "$$ROOT")))))));
                                    }
                                }
                                // a document with this id is updated; with none, nothing is added, and it throws
                                bool found = false;
                                if (anyField) {
                                    auto r = fCollection_.update_one (idFilter.view (), update);
                                    if (not r) {
                                        static const auto kExcept_ = Execution::Exception<runtime_error>{"failed to update doc"sv};
                                        Throw (kExcept_);
                                    }
                                    found = r->matched_count () != 0; // not modified_count (): 0 when the fields already held these values
                                }
                                else {
                                    found = fCollection_.count_documents (idFilter.view (), mongocxx::options::count{}.limit (1)) != 0;
                                }
                                if (not found) {
                                    static const auto kNoSuchIDException_ = Execution::Exception<runtime_error>{"no such id"sv};
                                    Throw (kNoSuchIDException_);
                                }
                            }
                            else {
                                Document::Document uploadDoc = newV;
                                uploadDoc.RemoveIf (Database::Document::kID);
                                bsoncxx::document::value bsonDoc = ToBSON_ (uploadDoc);
                                // upsert: a Replace of an id not in the collection adds it. Its modified_count () says nothing of success: it
                                // is 0 when newV is what the document already holds
                                if (not fCollection_.replace_one (idFilter.view (), bsonDoc.view (), mongocxx::options::replace{}.upsert (true))) {
                                    static const auto kExcept_ = Execution::Exception<runtime_error>{"failed to replace doc"sv};
                                    Throw (kExcept_);
                                }
                            }
                        }
                        catch (...) {
                            DoReThrow_ ();
                        }
                    },
                    cvt2String_ (fCollection_.name ()), true);
            }
            virtual void Remove (const IDType& id) override
            {
#if USE_NOISY_TRACE_IN_THIS_MODULE_
                TraceContextBumper ctx{"MongoDBClient::CollectionRep_::Remove"};
#endif
                scoped_lock declareContext{fConnectionRep_->fMaybeLock_};
                fConnectionRep_->WrapExecute_ (
                    [&] () {
                        try {
                            bsoncxx::builder::basic::document filterDoc;
                            filterDoc.append (kvp ("_id", ToBSONId_ (id.AsUTF8<string> ()))); // kMongoID_
                            auto result = fCollection_.delete_one (filterDoc.view ());
                            if (result && result->deleted_count () == 0) {
                                Throw (Execution::Exception<runtime_error>{"failed to delete doc"sv});
                            }
                        }
                        catch (...) {
                            DoReThrow_ ();
                        }
                    },
                    cvt2String_ (fCollection_.name ()), true);
            }

            /*
             *  An index's key document: each field ascending, {a: 1, b: 1} - kID as _id
             */
            static bsoncxx::document::value IndexKeys_ (const Database::Document::Index& i)
            {
                bsoncxx::builder::basic::document keys;
                for (const String& f : i.fFields) {
                    keys.append (kvp ((f == Database::Document::kID ? kMongoID_ : f).AsUTF8<string> (), 1));
                }
                return keys.extract ();
            }
            // the collection's indexes but the _id one every collection has; called with fMaybeLock_ held
            Sequence<Database::Document::Index> ListIndexes_ ()
            {
                Sequence<Database::Document::Index> result;
                for (const bsoncxx::document::view& d : fCollection_.list_indexes ()) {
                    Sequence<Database::Document::FilterElements::FieldName> fields;
                    for (const bsoncxx::document::element& k : d["key"].get_document ().view ()) {
                        String name = cvt2String_ (k.key ());
                        fields += name == kMongoID_ ? Database::Document::kID : name;
                    }
                    if (fields != Sequence<Database::Document::FilterElements::FieldName>{Database::Document::kID}) {
                        result += Database::Document::Index{.fFields = fields};
                    }
                }
                return result;
            }
            virtual void CreateIndex (const Database::Document::Index& i) override
            {
                scoped_lock declareContext{fConnectionRep_->fMaybeLock_};
                fConnectionRep_->WrapExecute_ (
                    [&] () {
                        try {
                            (void)fCollection_.create_index (IndexKeys_ (i).view ()); // does nothing if the collection has it
                        }
                        catch (...) {
                            DoReThrow_ ();
                        }
                    },
                    cvt2String_ (fCollection_.name ()), true);
            }
            virtual void DropIndex (const Database::Document::Index& i) override
            {
                scoped_lock declareContext{fConnectionRep_->fMaybeLock_};
                fConnectionRep_->WrapExecute_ (
                    [&] () {
                        try {
                            if (ListIndexes_ ().Contains (i)) { // MongoDB refuses to drop an index the collection lacks
                                fCollection_.indexes ().drop_one (IndexKeys_ (i).view ());
                            }
                        }
                        catch (...) {
                            DoReThrow_ ();
                        }
                    },
                    cvt2String_ (fCollection_.name ()), true);
            }
            virtual Sequence<Database::Document::Index> GetIndexes () override
            {
                scoped_lock declareContext{fConnectionRep_->fMaybeLock_};
                return fConnectionRep_->WrapExecute_ (
                    [&] () -> Sequence<Database::Document::Index> {
                        try {
                            return ListIndexes_ ();
                        }
                        catch (...) {
                            DoReThrow_ ();
                        }
                    },
                    cvt2String_ (fCollection_.name ()), false);
            }
        };

#if qCompilerAndStdLib_NO_UNIQUE_ADDR_REALLYREALLY_Buggy
        variant<mongocxx::client, mongocxx::pool::entry> fClientStorage_; // not directly used, but needed to free the resource when this connection obj goes away - and implicitly stored in database
        mongocxx::database        fDatabase_;
        const Connection::Options fOptions_;
        Stroika_ATTRIBUTE_NO_UNIQUE_ADDRESS mutable MyMaybeLock_<SYNC_STYLE> fMaybeLock_; // mutable cuz this is what we lock to assure internal sync for const/non-const methods
#else
        Stroika_ATTRIBUTE_NO_UNIQUE_ADDRESS mutable MyMaybeLock_<SYNC_STYLE> fMaybeLock_; // mutable cuz this is what we lock to assure internal sync for const/non-const methods
        variant<mongocxx::client, mongocxx::pool::entry> fClientStorage_; // not directly used, but needed to free the resource when this connection obj goes away - and implicitly stored in database
        mongocxx::database        fDatabase_;
        const Connection::Options fOptions_;
#endif

        ConnectionRep_ (const Connection::Options& options)
            : fOptions_{options}
        {
            TraceContextBumper ctx{"MongoDBClient::ConnectionRep_::CTOR"};
            try {
                if (auto os = get_if<String> (&options.fConnectionTarget)) {
                    fClientStorage_ = mongocxx::client{ConnectionString2MongoURI_ (*os)};
                    fDatabase_      = get<mongocxx::client> (fClientStorage_).database (options.fDatabase.AsUTF8<string> ());
                }
                else if (auto op = get_if<ConnectionPool> (&options.fConnectionTarget)) {
                    fClientStorage_ = op->PeekPool ().acquire ();
                    fDatabase_      = get<mongocxx::pool::entry> (fClientStorage_)->database (options.fDatabase.AsUTF8<string> ());
                }
                Ensure (fDatabase_); // properly constructed
            }
            catch (...) {
                DoReThrow_ ();
            }
        }
        ~ConnectionRep_ () = default;

        // Document::Connection::IRep overrides
    public:
        virtual shared_ptr<const EngineProperties> GetEngineProperties () const override
        {
            struct MyEngineProperties_ final : EngineProperties {
                virtual String GetEngineName () const override
                {
                    return "mongo-cxx-driver"sv; // must indirect to connection to get more info (from dns at least? not clear)
                }
            };
            return Memory::MakeSharedPtr<const MyEngineProperties_> (); // dynamic info based on connection/dsn
        }
        virtual Document::Connection::Options GetOptions () const override
        {
            return fOptions_;
        }
        virtual uintmax_t GetSpaceConsumed () const override
        {
            bsoncxx::builder::basic::document db_stats_cmd_builder;
            db_stats_cmd_builder.append (bsoncxx::builder::basic::kvp ("dbStats", 1));
            bsoncxx::document::value command_result = mongocxx::database{fDatabase_}.run_command (db_stats_cmd_builder.view ());
            bsoncxx::document::view  result_view    = command_result.view ();
            // DbgTrace ("dbStats result={}"_f, FromBSON_ (result_view));
            if (auto oStorageSize = result_view["storageSize"]) {
                if (oStorageSize.type () == bsoncxx::types::b_int64::type_id) {
                    return oStorageSize.get_int64 ();
                }
                else if (oStorageSize.type () == bsoncxx::types::b_double::type_id) {
                    return static_cast<uintmax_t> (oStorageSize.get_double ());
                }
                else {
                    DbgTrace ("dbStats result_view[storageSize].type ()={}"_f, oStorageSize.type ());
                }
            }
            WeakAssertNotReached ();
            return 0;
        }
        virtual Set<String> GetCollections () override
        {
            scoped_lock declareContext{fMaybeLock_};
            return WrapExecute_ (
                [&] () -> Set<String> {
                    try {
                        vector<string> n = fDatabase_.list_collection_names ();
                        return Iterable<string>{n}.Map<Set<String>> ([] (string i) { return String{i}; }); // @todo fix wrong codepage map (not sure right one)
                    }
                    catch (const mongocxx::v_noabi::operation_exception& e) {
                        DbgTrace ("e={}"_f, e);
                        if (e.raw_server_error ()) {
                            DbgTrace ("e.raw={}"_f, FromBSON_ (e.raw_server_error ()->view ()));
                        }
                        // a specific error here - check for that - and throw others... no such database gets mapped to empty collection list
                        return {};
                    }
                    catch (...) {
                        DoReThrow_ ();
                    }
                },
                nullopt, false);
        }
        virtual Document::Collection::Ptr CreateCollection (const String& name) override
        {
#if USE_NOISY_TRACE_IN_THIS_MODULE_
            TraceContextBumper ctx{"mongocxx::CreateCollection", "name={}"_f, name};
#endif
            scoped_lock declareContext{fMaybeLock_};
            return WrapExecute_ (
                [&] () {
                    fDatabase_.create_collection (name.AsUTF8<string> ());
                    return GetCollection (name);
                },
                name, true);
        }
        virtual void DropCollection (const String& name) override
        {
#if USE_NOISY_TRACE_IN_THIS_MODULE_
            TraceContextBumper ctx{"mongocxx::DropCollection", "name={}"_f, name};
#endif
            scoped_lock declareContext{fMaybeLock_};
            WrapExecute_ (
                [&] () {
                    try {
                        fDatabase_.collection (name.AsUTF8<string> ()).drop ();
                    }
                    catch (...) {
                        DoReThrow_ ();
                    }
                },
                name, true);
        }
        virtual Document::Collection::Ptr GetCollection (const String& name) override
        {
            scoped_lock declareContext{fMaybeLock_};
            Require (GetCollections ().Contains (name));
            try {
                return Document::Collection::Ptr{
                    Memory::MakeSharedPtr<CollectionRep_> (Debug::UncheckedDynamicPointerCast<ConnectionRep_> (shared_from_this ()), name)};
            }
            catch (...) {
                DoReThrow_ ();
            }
        }
        virtual Document::Transaction mkTransaction () override
        {
            scoped_lock declareContext{fMaybeLock_};
            try {
                Connection::Ptr conn = Connection::Ptr{Debug::UncheckedDynamicPointerCast<Connection::IRep> (shared_from_this ())};
                return Transaction{conn};
            }
            catch (...) {
                DoReThrow_ ();
            }
        }

        // MongoDBClient::Connection::IRep overrides
    public:
        virtual mongocxx::client& GetClientRef () override
        {
            if (auto oc = get_if<mongocxx::client> (&fClientStorage_)) {
                return *oc;
            }
            else if (auto oe = get_if<mongocxx::pool::entry> (&fClientStorage_)) {
                return *oe->operator->();
            }
            else {
                AssertNotReached ();
                static mongocxx::client x;
                return x;
            }
        }

    public:
        template <typename FUN>
        inline auto WrapExecute_ (FUN&& f, const optional<String>& collectionName, bool write) -> invoke_result_t<FUN>
        {
            return Document::Connection::Private_::WrapLoggingExecuteHelper_ (forward<FUN> (f), this, fOptions_, collectionName, write);
        }
    };
}

/*
 ********************************************************************************
 ********************* Document::MongoDBClient::Activator ***********************
 ********************************************************************************
 */

unique_ptr<mongocxx::instance> Document::MongoDBClient::Activator::sMongoInstance_;

Document::MongoDBClient::Activator::Activator ()
    : fAllowReactivation_{false}
{
    Require (Debug::AppearsDuringMainLifetime ());
    if (sActivatorLiveCnt_.fetch_add (1) == 0) {
        if (not sMongoInstance_) {
            sMongoInstance_ = make_unique<mongocxx::instance> ();
        }
    }
}

Document::MongoDBClient::Activator::Activator (AllowReactivateFlag)
    : Activator{}
{
    fAllowReactivation_ = true;
}

Document::MongoDBClient::Activator::~Activator ()
{
    Require (Debug::AppearsDuringMainLifetime ());
    Require (sActivatorLiveCnt_ > 0);
    if (sActivatorLiveCnt_.fetch_sub (1) == 0 and not fAllowReactivation_) {
        sMongoInstance_ = nullptr;
    }
}

/*
 ********************************************************************************
 ******************* Document::MongoDBClient::ConnectionPool ********************
 ********************************************************************************
 */

ConnectionPool::ConnectionPool (shared_ptr<mongocxx::pool>&& poolRep)
    : fPool_{move (poolRep)}
{
}
ConnectionPool::ConnectionPool (const String& connectionString)
    : ConnectionPool{Memory::MakeSharedPtr<mongocxx::pool> (ConnectionString2MongoURI_ (connectionString))}
{
}

mongocxx::pool& ConnectionPool::PeekPool () const
{
    AssertNotNull (fPool_);
    return *fPool_;
}

/*
 ********************************************************************************
 ****************** Document::MongoDBClient::Connection::Ptr ********************
 ********************************************************************************
 */

Document::MongoDBClient::Connection::Ptr::Ptr (const shared_ptr<IRep>& src)
    : inherited{src}
{
}

/*
 ********************************************************************************
 **************** Document::MongoDBClient::AdminConnection::New *****************
 ********************************************************************************
 */

auto Document::MongoDBClient::AdminConnection::New (const AdminConnection::Options& options) -> Ptr
{
    Require (sActivatorLiveCnt_ > 0);
    switch (options.fInternallySynchronizedLetter) {
        case Execution::eInternallySynchronized:
            return Ptr{Memory::MakeSharedPtr<AdminRep_<Execution::eInternallySynchronized>> (options)};
        case Execution::eNotKnownInternallySynchronized:
            return Ptr{Memory::MakeSharedPtr<AdminRep_<Execution::eNotKnownInternallySynchronized>> (options)};
        default:
            RequireNotReached ();
            return nullptr;
    }
}

/*
 ********************************************************************************
 ******************* Document::MongoDBClient::Connection::New *******************
 ********************************************************************************
 */

auto Document::MongoDBClient::Connection::New (const Connection::Options& options) -> Ptr
{
    Require (sActivatorLiveCnt_ > 0);
    switch (options.fInternallySynchronizedLetter) {
        case Execution::eInternallySynchronized:
            return Ptr{Memory::MakeSharedPtr<ConnectionRep_<Execution::eInternallySynchronized>> (options)};
        case Execution::eNotKnownInternallySynchronized:
            return Ptr{Memory::MakeSharedPtr<ConnectionRep_<Execution::eNotKnownInternallySynchronized>> (options)};
        default:
            RequireNotReached ();
            return nullptr;
    }
}

/*
 ********************************************************************************
 ******************************* SQLite::Transaction ****************************
 ********************************************************************************
 */

struct Transaction::MyRep_ : public MongoDBClient::Transaction::IRep {
    MyRep_ (const Connection::Ptr& db)
        : fConnectionPtr_{db}
    {
        AssertNotImplemented ();
    }
    virtual void Commit () override
    {
        Require (not fCompleted_);
        fCompleted_ = true;
        // fConnectionPtr_->Exec ("COMMIT;"sv);
    }
    virtual void Rollback () override
    {
        Require (not fCompleted_);
        fCompleted_ = true;
        // fConnectionPtr_->Exec ("ROLLBACK;"sv);
    }
    virtual Disposition GetDisposition () const override
    {
        // @todo record more info so we can report finer grained status ; try/catch in rollback/commit and dbgtraces
        return fCompleted_ ? Disposition::eCompleted : Disposition::eNone;
    }
    Connection::Ptr fConnectionPtr_;
    bool            fCompleted_{false};
};
Transaction::Transaction (const Connection::Ptr& db)
    : inherited{make_unique<MyRep_> (db)}
{
}
#endif
