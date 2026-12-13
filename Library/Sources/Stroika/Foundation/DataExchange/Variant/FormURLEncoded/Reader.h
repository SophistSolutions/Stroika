/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#ifndef _Stroika_Foundation_DataExchange_Variant_FormURLEncoded_Reader_h_
#define _Stroika_Foundation_DataExchange_Variant_FormURLEncoded_Reader_h_ 1

#include "Stroika/Foundation/StroikaPreComp.h"

#include "Stroika/Foundation/Common/Common.h"
#include "Stroika/Foundation/Containers/SequencedAssociation.h"
#include "Stroika/Foundation/DataExchange/Variant/Reader.h"
#include "Stroika/Foundation/DataExchange/VariantValue.h"
#include "Stroika/Foundation/Streams/InputStream.h"

/**
 *  \file
 *
 *  \note Code-Status:  <a href="Code-Status.md#Beta">Beta</a>
 *
 * TODO:
 */

namespace Stroika::Foundation::DataExchange::Variant::FormURLEncoded {

    using Characters::Character;
    using Characters::String;
    using Containers::SequencedAssociation;
    using Traversal::Iterable;

    /**
     *  \brief Read a stream into a SequencedAssociation (or VariantValue) - following https://url.spec.whatwg.org/#application/x-www-form-urlencoded
     * 
     *  \see InternetMediaTypes::kWWWFormURLEncoded
     *
     *  \note Keeps the order read: ReadAssociation gives every field, a name repeated too; Read's VariantValue maps each name
     *        once, to its last value, in the place it first appeared.
     * 
     *  \par Example Usage
     *      \code
     *         
     *      \endcode
     */
    class Reader : public Variant::Reader {
    private:
        using inherited = Variant::Reader;

    private:
        class Rep_;

    public:
        Reader ();

    public:
        /**
         *  Alternative reading API for this file type, which maybe helpful, to read as a series of lines.
         */
        nonvirtual SequencedAssociation<String, String> ReadAssociation (const Streams::InputStream::Ptr<byte>& in) const;
        nonvirtual SequencedAssociation<String, String> ReadAssociation (const Streams::InputStream::Ptr<Character>& in) const;
        nonvirtual SequencedAssociation<String, String> ReadAssociation (const Iterable<Character>& in) const;
        nonvirtual SequencedAssociation<String, String> ReadAssociation (istream& in) const;
        nonvirtual SequencedAssociation<String, String> ReadAssociation (wistream& in) const;
    };

}

/*
 ********************************************************************************
 ***************************** Implementation Details ***************************
 ********************************************************************************
 */
#include "Reader.inl"

#endif /*_Stroika_Foundation_DataExchange_Variant_FormURLEncoded_Reader_h_*/
