/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */

namespace Stroika::Foundation::IO::Network::HTTP {

    /*
     ********************************************************************************
     ***************************** HTTP::IfNoneMatch ********************************
     ********************************************************************************
     */

    inline IfNoneMatch::IfNoneMatch (const Containers::Sequence<ETag>& etags)
        : fETags{etags}
    {
    }
    inline bool IfNoneMatch::IsAsterisk () const
    {
        return fETags.empty ();
    }
    inline IfNoneMatch IfNoneMatch::Parse (const String& wireFormat)
    {
        return Execution::ThrowIfFailed (ParseQuietly (wireFormat));
    }
    inline auto IfNoneMatch::ParseQuietly (const String& wireFormat) -> Common::StdCompat::expected<IfNoneMatch, DataExchange::BadFormatException>
    {
        using ERRT = Common::StdCompat::unexpected<DataExchange::BadFormatException>;
        // @see https://tools.ietf.org/html/rfc7232#section-3.2
        //      If-None-Match = "*" / 1#entity-tag
        // @see https://tools.ietf.org/html/rfc7232#appendix-C
        //      If-Match = "*" / ( *( "," OWS ) entity-tag *( OWS "," [ OWS entity-tag ] ) )
        //      entity-tag = [ weak ] opaque-tag
        //      opaque-tag = DQUOTE *etagc DQUOTE
        //      etagc = "!" / %x23-7E ; '#'-'~' / obs - text
        //      weak = %x57.2F ; W/
        // @see https://tools.ietf.org/html/rfc7230#section-3.2.6
        //      obs-text       = %x80-FF
        //
        // So space/comma separated. But etags always start with W or ", and always end with next "
        Containers::Sequence<ETag> result;
        wstring                    t = wireFormat.As<wstring> ();
        wstring                    curETagToken;
        bool                       readingETag   = false;
        int                        quotesInToken = 0; // a tag ends at its second quote - the first opens it, after any W/
        for (auto i = t.begin (); i != t.end (); ++i) {
            if (readingETag) {
                curETagToken += *i;
                if (*i == '\"' and ++quotesInToken == 2) {
                    if (auto oe = ETag::ParseQuietly (curETagToken)) {
                        result += *oe;
                        readingETag = false;
                        curETagToken.clear ();
                    }
                    else {
                        return ERRT{oe.error ()}; // a bad ETag is a bad If-None-Match
                    }
                }
            }
            else {
                if (*i == 'W' or *i == '\"') {
                    curETagToken += *i;
                    readingETag   = true;
                    quotesInToken = *i == '\"' ? 1 : 0;
                }
            }
        }
        if (readingETag) {
            return ERRT{DataExchange::BadFormatException{"ill-formed If-None-Match: an unterminated ETag"sv}};
        }
        else {
            return IfNoneMatch{result};
        }
    }
    template <>
    inline Characters::String IfNoneMatch::As () const
    {
        if (IsAsterisk ()) {
            return "*"sv;
        }
        return String::Join (fETags.Map<Traversal::Iterable<String>> ([] (const ETag& e) { return e.As<String> (); }));
    }
    inline Characters::String IfNoneMatch::ToString () const
    {
        return As<String> ();
    }

}
