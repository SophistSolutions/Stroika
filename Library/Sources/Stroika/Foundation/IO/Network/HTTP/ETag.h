/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#ifndef _Stroika_Foundation_IO_Network_HTTP_ETag_h_
#define _Stroika_Foundation_IO_Network_HTTP_ETag_h_ 1

#include "Stroika/Foundation/StroikaPreComp.h"

#include "Stroika/Foundation/Characters/String.h"
#include "Stroika/Foundation/Common/StdCompat.h"
#include "Stroika/Foundation/DataExchange/BadFormatException.h"
#include "Stroika/Foundation/Execution/Throw.h"

/**
 */

namespace Stroika::Foundation::IO::Network::HTTP {

    using Characters::String;

    /**
     *  ETag is formatted with surrounding quotes (@see https://developer.mozilla.org/en-US/docs/Web/HTTP/Headers/ETag)
     */
    struct ETag {

        ETag (const String& value, bool weak = false);

        /**
         *  wireFormat as an ETag ("xyz", or W/"xyz" - a weak one): Parse throws a DataExchange::BadFormatException if it is ill-formed, where
         *  ParseQuietly returns it instead - Parse (s) is ThrowIfFailed (ParseQuietly (s)).
         *
         *  \note Before Stroika v3.0d26 Parse returned optional<ETag>, nullopt where it now throws.
         */
        static ETag Parse (const String& wireFormat);
        static Common::StdCompat::expected<ETag, DataExchange::BadFormatException> ParseQuietly (const String& wireFormat); ///< \brief the ETag, or why not

        String fValue;
        bool   fWeak{false};

        /**
         *  This As<> encodes the ETag as specified in HTTP SPEC (URL)
         *
         *  T can be among these:
         *      o   String
         */
        template <typename T>
        T As () const;

        /**
         *  @see Characters::ToString ();
         */
        nonvirtual String ToString () const;

        /**
         */
        nonvirtual strong_ordering operator<=> (const ETag& rhs) const = default;
    };

}

/*
 ********************************************************************************
 ***************************** Implementation Details ***************************
 ********************************************************************************
 */
#include "ETag.inl"

#endif /*_Stroika_Foundation_IO_Network_HTTP_ETag_h_*/
