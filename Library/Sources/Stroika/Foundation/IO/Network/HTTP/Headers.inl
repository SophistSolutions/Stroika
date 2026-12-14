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
        auto byName = [] (const Iterable<KeyValuePair<String, String>>& lines) {
            return lines.OrderBy ([] (const KeyValuePair<String, String>& l, const KeyValuePair<String, String>& r) {
                return kHeaderNameInOrderComparer (l.fKey, r.fKey);
            });
        };
        // a line's name compared as HTTP compares names, its value exactly
        auto sameLine = Common::DeclareEqualsComparer ([] (const KeyValuePair<String, String>& l, const KeyValuePair<String, String>& r) {
            return kHeaderNameEqualsComparer (l.fKey, r.fKey) and l.fValue == r.fValue;
        });
        using ExtrasComparer = Iterable<KeyValuePair<String, String>>::SequentialEqualsComparer<decltype (sameLine)>;
        // clang-format off
        return 
            fCacheControl_ == rhs.fCacheControl_ 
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
            and fExtraHeaders_.size () == rhs.fExtraHeaders_.size ()     // the other lines last: sorting them is the costly part
            and ExtrasComparer{sameLine}(byName (fExtraHeaders_), byName (rhs.fExtraHeaders_))
            ;
        // clang-format on
    }

}
