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
     *      A form, as a browser sends it. It is all one line, and a name can be repeated:
     *           name=John+Doe&email=john%40example.com&topping=cheese&topping=olives
     *      \code
     *          // e.g. in a WebServer request handler, whose Message is m
     *          SequencedAssociation<String, String> form     = Variant::FormURLEncoded::Reader{}.ReadAssociation (m.rwRequest ().GetBodyStream ());
     *          String                               name     = form.LookupOneValue ("name");  // John Doe
     *          String                               email    = form.LookupOneValue ("email"); // john@example.com
     *          Iterable<String>                     toppings = form.Lookup ("topping");       // cheese, olives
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
         *  \brief Read the form's fields: each name with its value, in the order read, and a name repeated each time it appears
         *
         *  This is the main way to use a Reader. Read () gives the same fields as a VariantValue, but each name only once.
         *
         *  This reads 'in' to its end. 'in' need not be seekable, so it can be the body of a request still arriving.
         *
         *  A form is defined as bytes, so text is read as its UTF-8 bytes, as https://url.spec.whatwg.org/#urlencoded-parsing says.
         *
         *  A field with no '=' is a name whose value is empty. An empty field, as in the middle of "a=1&&b=2", is skipped.
         */
        nonvirtual SequencedAssociation<String, String> ReadAssociation (const Streams::InputStream::Ptr<byte>& in) const;
        nonvirtual SequencedAssociation<String, String> ReadAssociation (const Streams::InputStream::Ptr<Character>& in) const; ///< \brief ... from text
        nonvirtual SequencedAssociation<String, String> ReadAssociation (const Iterable<Character>& in) const; ///< \brief ... from text, e.g. a String
        nonvirtual SequencedAssociation<String, String> ReadAssociation (istream& in) const;  ///< \brief ... from an istream's bytes
        nonvirtual SequencedAssociation<String, String> ReadAssociation (wistream& in) const; ///< \brief ... from a wistream's text
    };

}

/*
 ********************************************************************************
 ***************************** Implementation Details ***************************
 ********************************************************************************
 */
#include "Reader.inl"

#endif /*_Stroika_Foundation_DataExchange_Variant_FormURLEncoded_Reader_h_*/
