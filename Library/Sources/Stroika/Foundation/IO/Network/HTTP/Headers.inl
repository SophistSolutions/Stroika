/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */

namespace Stroika::Foundation::IO::Network::HTTP {

    /*
     ********************************************************************************
     ********************************* HTTP::Headers ********************************
     ********************************************************************************
     */

    inline void Headers::Add (const KeyValuePair<String, String>& hrdAndValue)
    {
        Add (hrdAndValue.fKey, hrdAndValue.fValue);
    }
    inline void Headers::Add (const pair<String, String>& hrdAndValue)
    {
        Add (hrdAndValue.first, hrdAndValue.second);
    }
    inline void Headers::operator+= (const pair<String, String>& hrdAndValue)
    {
        Add (hrdAndValue);
    }
    inline void Headers::operator+= (const KeyValuePair<String, String>& hrdAndValue)
    {
        Add (hrdAndValue);
    }
    inline void Headers::operator+= (const Headers& headers)
    {
        AddAll (headers);
    }
    template <>
    inline Iterable<KeyValuePair<String, String>> Headers::As () const
    {
        return As<Sequence<KeyValuePair<String, String>>> ();
    }
    inline bool Headers::operator== (const Headers& rhs) const
    {
        // each side's lines sorted by name - stably, so one name's lines keep their order - so only the order of one name's lines matters
        auto byName = [] (const Sequence<KeyValuePair<String, String>>& lines) {
            return lines.OrderBy ([] (const KeyValuePair<String, String>& l, const KeyValuePair<String, String>& r) {
                return kHeaderNameInOrderComparer (l.fKey, r.fKey);
            });
        };
        using ExtrasComparer = Iterable<KeyValuePair<String, String>>::SequentialEqualsComparer<>;
        // clang-format off
        return 
            ExtrasComparer{}(byName (fExtraHeaders_), byName (rhs.fExtraHeaders_))
            and fCacheControl_ == rhs.fCacheControl_ 
            and fContentLength_ == rhs.fContentLength_ 
            and fContentType_ == rhs.fContentType_ 
            and fCookieList_ == rhs.fCookieList_ 
            and fDate_ == rhs.fDate_ 
            and fETag_ == rhs.fETag_ 
            and fHost_ == rhs.fHost_ 
            and fIfNoneMatch_ == rhs.fIfNoneMatch_
            and fSetCookieList_ == rhs.fSetCookieList_
            and fTransferEncoding_ == rhs.fTransferEncoding_
            and fVary_ == rhs.fVary_
            ;
        // clang-format on
    }

}
