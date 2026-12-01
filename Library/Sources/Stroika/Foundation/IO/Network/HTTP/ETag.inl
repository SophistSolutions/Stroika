/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */

namespace Stroika::Foundation::IO::Network::HTTP {

    /*
     ********************************************************************************
     ************************************ HTTP::ETag ********************************
     ********************************************************************************
     */

    inline ETag::ETag (const String& value, bool weak)
        : fValue{value}
        , fWeak{weak}
    {
    }
    inline ETag ETag::Parse (const String& wireFormat)
    {
        return Execution::ThrowIfFailed (ParseQuietly (wireFormat));
    }
    inline auto ETag::ParseQuietly (const String& wireFormat) -> Common::StdCompat::expected<ETag, DataExchange::BadFormatException>
    {
        // entity-tag = [ weak ] opaque-tag; weak = W/; opaque-tag = DQUOTE *etagc DQUOTE (RFC 9110, 8.8.3)
        if (wireFormat.EndsWith ('\"')) {
            if (wireFormat.size () >= 2 and wireFormat.StartsWith ('\"')) {
                return ETag{wireFormat.SubString (1, -1)};
            }
            if (wireFormat.size () >= 4 and wireFormat.StartsWith ("W/\""sv)) {
                return ETag{wireFormat.SubString (3, -1), true};
            }
        }
        return Common::StdCompat::unexpected<DataExchange::BadFormatException>{DataExchange::BadFormatException{"ill-formed ETag"sv}};
    }
    template <>
    inline Characters::String ETag::As () const
    {
        return (fWeak ? "W/\""sv : "\""sv) + fValue + "\""sv;
    }
    inline Characters::String ETag::ToString () const
    {
        return As<String> ();
    }

}
