/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#ifndef _Stroika_Foundation_DataExchange_Variant_FormURLEncoded_Writer_h_
#define _Stroika_Foundation_DataExchange_Variant_FormURLEncoded_Writer_h_ 1

#include "Stroika/Foundation/StroikaPreComp.h"

#include "Stroika/Foundation/Common/Common.h"
#include "Stroika/Foundation/Containers/Association.h"
#include "Stroika/Foundation/DataExchange/Variant/Writer.h"
#include "Stroika/Foundation/DataExchange/VariantValue.h"
#include "Stroika/Foundation/Streams/OutputStream.h"

/**
 *  \file
 *
 *  \note Code-Status:  <a href="Code-Status.md#Beta">Beta</a>
 *
 */

namespace Stroika::Foundation::DataExchange::Variant::FormURLEncoded {

    using Containers::Association;
    using Traversal::Iterable;

    /**
     *  \brief Association (or VariantValue) to the output stream - following https://url.spec.whatwg.org/#application/x-www-form-urlencoded
     * 
     *  \see InternetMediaTypes::kWWWFormURLEncoded
     *
     *  \note Writes the fields in the order they iterate - so a form Reader read is written back in the order read.
     * 
     *  \par Example Usage
     *      \code
     *          SequencedAssociation<String, String> form{{"name", "John Doe"}, {"topping", "cheese"}, {"topping", "olives"}};
     *          Memory::BLOB                         body = Variant::FormURLEncoded::Writer{}.WriteAsBLOB (form);
     *          // body is: name=John%20Doe&topping=cheese&topping=olives
     *      \endcode
     */
    class Writer : public Variant::Writer {
    private:
        using inherited = Variant::Writer;

    private:
        class Rep_;

    public:
        /**
         */
        Writer ();

    public:
        /**
         *  \brief As Variant::Writer::Write (), and also overloaded to take the fields as an Association, as Reader::ReadAssociation () gives them
         */
        using inherited::Write;
        nonvirtual void Write (const Association<String, String>& m, const Streams::OutputStream::Ptr<byte>& out) const;

    public:
        /**
         *  \brief As Variant::Writer::WriteAsBLOB (), and also overloaded to take the fields as an Association, as Reader::ReadAssociation () gives them
         */
        using inherited::WriteAsBLOB;
        [[nodiscard]] nonvirtual Memory::BLOB WriteAsBLOB (const Association<String, String>& m) const;
    };

}

/*
 ********************************************************************************
 ***************************** Implementation Details ***************************
 ********************************************************************************
 */
#include "Writer.inl"

#endif /*_Stroika_Foundation_DataExchange_Variant_FormURLEncoded_Writer_h_*/
