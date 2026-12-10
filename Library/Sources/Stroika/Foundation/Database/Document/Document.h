/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#ifndef _Stroika_Foundation_Database_Document_Document_h_
#define _Stroika_Foundation_Database_Document_Document_h_ 1

#include "Stroika/Foundation/StroikaPreComp.h"

#include "Stroika/Foundation/Characters/String.h"
#include "Stroika/Foundation/Containers/Mapping.h"
#include "Stroika/Foundation/DataExchange/VariantValue.h"

/**
 *  \file
 * 
 *  \note Code-Status:  <a href="Code-Status.md#Alpha">Alpha</a>
 */

namespace Stroika::Foundation::Database::Document {

    using Characters::String;
    using Containers::Mapping;
    using DataExchange::VariantValue;

    /**
     * In a document database, a document is a mapping of field names to values (slightly different than just a VariantValue)
     *
     *  Every engine stores a Date or DateTime - in any field, at any depth - as text, and reads it back as that String:
     *      o   a Date as its ISO 8601 text: 2026-12-07
     *      o   a DateTime as the same moment in UTC, in ISO 8601 with all 9 digits of its fraction of a second:
     *          2026-12-07T17:30:00.000000000Z (one holding only a date, in UTC, as that date)
     *  So a DateTime's time zone is not kept - only its moment, to the nanosecond - and the text sorts in time order, as a
     *  comparison needs (@see FilterElements::Comparison). As<DateTime> () reads the text back as a DateTime, in UTC.
     *
     *  \note Why a Date or DateTime is stored as this text, not as given: each engine compares what it stores itself - SQLite
     *        in SQL, MongoDB in its query, either one using an index - so the stored text must sort in time order when it is
     *        written. The alternatives cost more:
     *          o   stored as given, compared as moments when queried: work on every row of every query, with no index, and
     *              precision lost (SQLite's julianday () is a double; MongoDB's own dates hold milliseconds)
     *          o   stored as given, with ranges of times documented as unspecified: wrong answers, silently
     *          o   stored as a number (nanoseconds since 1970): reads back as no date, and holds only the years 1678 to 2262
     *        The price: the time zone, and a pass over each document written (@see Private_::AsStored) - cheap, and only a
     *        document holding a Date or DateTime is copied.
     */
    using Document = Mapping<String, VariantValue>;

    /**
     *  'Type' used for value of 'id' field.
     * 
     *  \note - we considered using GUID, but String is more flexible given that different systems (e.g. XML, MongoDB etc) all might
     *          have different requirements on how to format/size/rules for those IDs. String is lingua-franca.
     */
    using IDType = String;

    /**
     *  \note this special value kID is used to identify the ID field in a document (Mapping::KeyType).
     * 
     *  \note mongodb uses "_id", but in this API, uses "id", so the Stroika/mongodb layer must translate
     *  \note dont want to hardwire queer choice of mongodb, but dont want to have todo a lot of needless mapping/translation later.
     *  \note the VALUE associated with this key is of type IDType.
     */
    inline const String kID = "id"sv;

    namespace Private_ {
        // v as every engine stores it (@see Document): each Date and DateTime in it, at any depth, as its text - v itself (shared,
        // not copied) where it holds none.
        //
        // A later optimization, if a profile ever shows this pass: each engine writing the stored form as it serializes, with no
        // pass of its own - as MongoDB already does (VV2BSONV_ converts each value as it writes BSON). SQLite would need a
        // JSON::Writer option to write a Date or DateTime this way; LocalDocumentDB's file storage the same. Its memory
        // storage keeps the pass, a small part of its Add.
        VariantValue AsStored (const VariantValue& v);
        Document     AsStored (const Document& d); // each field's value as stored
    }

}

/*
 ********************************************************************************
 ***************************** Implementation Details ***************************
 ********************************************************************************
 */
#include "Document.inl"

#endif /*_Stroika_Foundation_Database_Document_Document_h_*/
