/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#ifndef _Stroika_Foundation_IO_Network_HTTP_IfNoneMatch_h_
#define _Stroika_Foundation_IO_Network_HTTP_IfNoneMatch_h_ 1

#include "Stroika/Foundation/StroikaPreComp.h"

#include "Stroika/Foundation/Characters/String.h"
#include "Stroika/Foundation/Common/StdCompat.h"
#include "Stroika/Foundation/Containers/Sequence.h"
#include "Stroika/Foundation/DataExchange/BadFormatException.h"
#include "Stroika/Foundation/Execution/Throw.h"

#include "Stroika/Foundation/IO/Network/HTTP/ETag.h"

/**
 */

namespace Stroika::Foundation::IO::Network::HTTP {

    using Characters::String;

    /**
     *  If-None-Match is typically a list of just one ETag (@see https://tools.ietf.org/html/rfc7232#section-3.2)
     */
    struct IfNoneMatch {

        IfNoneMatch (const Containers::Sequence<ETag>& etags);

        /**
         *  wireFormat as an If-None-Match header's value ("*", or ETags): Parse throws a DataExchange::BadFormatException if it is ill-formed, where
         *  ParseQuietly returns it instead - Parse (s) is ThrowIfFailed (ParseQuietly (s)).
         *
         *  \note Before Stroika v3.0d26 Parse returned optional<IfNoneMatch>, nullopt where it now throws.
         */
        static IfNoneMatch Parse (const String& wireFormat);
        static Common::StdCompat::expected<IfNoneMatch, DataExchange::BadFormatException> ParseQuietly (const String& wireFormat); ///< \brief the IfNoneMatch, or why not

        Containers::Sequence<ETag> fETags;

        // true iff fETags is empty
        bool IsAsterisk () const;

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
        nonvirtual strong_ordering operator<=> (const IfNoneMatch& rhs) const = default;
    };

}

/*
 ********************************************************************************
 ***************************** Implementation Details ***************************
 ********************************************************************************
 */
#include "IfNoneMatch.inl"

#endif /*_Stroika_Foundation_IO_Network_HTTP_IfNoneMatch_h_*/
