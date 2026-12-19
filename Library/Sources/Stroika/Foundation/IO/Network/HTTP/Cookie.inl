/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */

namespace Stroika::Foundation::IO::Network::HTTP {

    /*
     ********************************************************************************
     ********************************** HTTP::Cookie ********************************
     ********************************************************************************
     */

    inline Cookie::Cookie (const String& name, const String& value)
        : KeyValuePair<String, String>{name, value}
    {
    }
    inline String HTTP::Cookie::ToString () const
    {
        return As<String> ();
    }

    /*
     ********************************************************************************
     ******************************** HTTP::CookieList ******************************
     ********************************************************************************
     */

    inline CookieList::CookieList (const Mapping<String, String>& basicCookies)
    {
        SetCookies_ (basicCookies);
    }
    inline CookieList::CookieList (const Sequence<Cookie>& cookieDetails)
        : fCookieDetails_{cookieDetails}
    {
    }
    inline Mapping<String, String> CookieList::GetCookies_ () const
    {
        return fCookieDetails_.As<Mapping<String, String>> ();
    }
    inline void CookieList::SetCookies_ (const Mapping<String, String>& basicCookies)
    {
        fCookieDetails_ = basicCookies.Map<Sequence<Cookie>> ([] (const auto& i) { return Cookie{i.fKey, i.fValue}; });
    }
    inline Sequence<Cookie> CookieList::GetCookieDetails_ () const
    {
        return fCookieDetails_;
    }
    inline void CookieList::SetCookieDetails_ (const Sequence<Cookie>& newCookieDetails)
    {
        fCookieDetails_ = newCookieDetails;
    }
    inline String HTTP::CookieList::ToString () const
    {
        return EncodeForCookieHeader ();
    }
    inline bool CookieList::operator== (const CookieList& rhs) const
    {
        // each side's cookies sorted by name - stably, so cookies of one name keep their order - so only that order matters
        auto byName = [] (const Sequence<Cookie>& cookies) {
            return cookies.OrderBy ([] (const Cookie& l, const Cookie& r) { return l.fKey < r.fKey; });
        };
        return Traversal::Iterable<Cookie>::SequentialEqualsComparer<>{}(byName (fCookieDetails_), byName (rhs.fCookieDetails_));
    }

    /*
     ********************************************************************************
     ***************************** DEPRECATED BELOW *********************************
     ********************************************************************************
     */

    inline CookieList::CookieList (const Collection<Cookie>& cookieDetails)
        : CookieList{Sequence<Cookie>{cookieDetails}}
    {
    }

}
