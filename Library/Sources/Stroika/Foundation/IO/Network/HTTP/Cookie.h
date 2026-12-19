/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#ifndef _Stroika_Foundation_IO_Network_HTTP_Cookie_h_
#define _Stroika_Foundation_IO_Network_HTTP_Cookie_h_ 1

#include "Stroika/Foundation/StroikaPreComp.h"

#include "Stroika/Foundation/Characters/String.h"
#include "Stroika/Foundation/Characters/ToString.h"
#include "Stroika/Foundation/Common/KeyValuePair.h"
#include "Stroika/Foundation/Common/Property.h"
#include "Stroika/Foundation/Containers/Collection.h"
#include "Stroika/Foundation/Containers/Mapping.h"
#include "Stroika/Foundation/Containers/Sequence.h"
#include "Stroika/Foundation/Streams/InputStream.h"
#include "Stroika/Foundation/Time/DateTime.h"

/**
 */

namespace Stroika::Foundation::IO::Network::HTTP {

    using Characters::Character;
    using Characters::String;
    using Common::KeyValuePair;
    using Containers::Collection;
    using Containers::Mapping;
    using Containers::Sequence;

    /**
     *  \brief object representing an HTTP cookie - from https://tools.ietf.org/html/rfc6265
     *
     *  A cookie's name (fKey) is case-sensitive: RFC 6265 matches it exactly. Its attribute names are not: Parse and AddAttribute
     *  read "path" as Path, "httponly" as HttpOnly (RFC 6265, 5.2).
     */
    struct Cookie : KeyValuePair<String, String> {
        /**
         */
        Cookie () = default;
        Cookie (const String& name, const String& value);
        Cookie (const String& name, const String& value, const Mapping<String, String>& attributes);

        /*
         * https://tools.ietf.org/html/rfc6265#section-4.1.2.1
         */
        static constexpr string_view kExpiresAttributeLabel = "Expires"sv;
        optional<Time::DateTime>     fExpires;

        /*
         * https://tools.ietf.org/html/rfc6265#section-4.1.2.2
         */
        static constexpr string_view kMaxAgeAttributeLabel = "Max-Age"sv;
        optional<int>                fMaxAge;

        /*
         * https://tools.ietf.org/html/rfc6265#section-4.1.2.3
         */
        static constexpr string_view kDomainAttributeLabel = "Domain"sv;
        optional<String>             fDomain;

        /*
         * https://tools.ietf.org/html/rfc6265#section-4.1.2.4
         */
        static constexpr string_view kPathAttributeLabel = "Path"sv;
        optional<String>             fPath;

        /*
         * https://tools.ietf.org/html/rfc6265#section-4.1.2.5
         *
         *  valueless attribute- just presence/absense of this attribute counts
         */
        static constexpr string_view kSecureAttributeLabel = "Secure"sv;
        bool                         fSecure{false};

        /*
         * https://tools.ietf.org/html/rfc6265#section-4.1.2.6
         *
         *  valueless attribute- just presence/absense of this attribute counts
         */
        static constexpr string_view kHttpOnlyAttributeLabel = "HttpOnly"sv;
        bool                         fHttpOnly{false};

        /*
         * https://tools.ietf.org/html/rfc6265#section-4.1.1
         */
        optional<Mapping<String, String>> fOtherAttributes;

        /**
         *  Return a combined mapping of the other attributes with the expicit (known name) attributes)
         */
        nonvirtual Mapping<String, String> GetAttributes () const;

        /**
         *  \brief Add an attribute, as a Set-Cookie header writes one: one of the above (Path, Secure...) sets its field; any other goes in fOtherAttributes
         *
         *  The one-string form takes name=value, or a name alone (a valueless attribute, such as Secure). The name matches one of the
         *  above whatever its case (RFC 6265, 5.2). An attribute added again replaces the earlier one.
         */
        nonvirtual void AddAttribute (const String& aEqualsBAttributePair);
        nonvirtual void AddAttribute (const String& key, const String& value); ///< \brief Add an attribute, as a Set-Cookie header writes one: one of the above (Path, Secure...) sets its field; any other goes in fOtherAttributes

        /**
         *  \brief render as a Set-Cookie header's value: name=value, then its attributes (as HTTP::Headers writes Set-Cookie)
         *      @see https://tools.ietf.org/html/rfc6265#section-4.1.1
         */
        template <typename T = String>
        nonvirtual String As () const;

        /**
         *  Parse (decode) an http cookie into an object - a Set-Cookie header's value, as As<String> () writes.
         *      @see https://tools.ietf.org/html/rfc6265#section-4.1.1
         *
         *  Its attributes are added in order (AddAttribute), so of an attribute given twice, the last counts (RFC 6265, 5.3).
         *
         *  \pre src.IsSeekable () for InputStream overload
         */
        static Cookie Parse (Streams::InputStream::Ptr<Character> src);
        static Cookie Parse (const String& src);

        /**
         *  @see Characters::ToString ();
         */
        nonvirtual Characters::String ToString () const;

    public:
        /**
         */
        nonvirtual bool operator== (const Cookie& rhs) const = default;
    };
    template <>
    String Cookie::As<String> () const;

    /**
     *  This corresponds to the value of the Cookie, or Set-Cookie in an HTTP Request header
     *
     *  The cookies are a Sequence because their order matters among cookies of the same name; between cookies of different names
     *  it means nothing:
     *      o   Set-Cookie: the browser processes the lines in order, and a later cookie with the same name, domain and path replaces
     *          an earlier one (RFC 6265, 5.3).
     *      o   Cookie: the browser lists cookies of one name longest path first (RFC 6265, 5.4), and servers commonly take the first.
     *
     *  Cookie names compare case-sensitively (RFC 6265 matches a cookie's name exactly).
     *
     *  @see https://developer.mozilla.org/en-US/docs/Web/HTTP/Headers/Cookie
     *  @see https://developer.mozilla.org/en-US/docs/Web/HTTP/Headers/Set-Cookie
     */
    class CookieList {
        Stroika_PropertyOwner (CookieList);

    public:
        /**
         */
        CookieList ()                      = default;
        CookieList (const CookieList& src) = default;
        CookieList (CookieList&& src)      = default;
        CookieList (const Mapping<String, String>& basicCookies);
        CookieList (const Sequence<Cookie>& cookieDetails);
        [[deprecated ("Since Stroika v3.0d26 use Sequence<Cookie>")]] CookieList (const Collection<Cookie>& cookieDetails);

    public:
        /**
         */
        nonvirtual CookieList& operator= (CookieList&& rhs)      = default;
        nonvirtual CookieList& operator= (const CookieList& rhs) = default;

    private:
        using BasicCookies_ = Mapping<String, String>; // cookies' type: Stroika_Property's T has no comma

    public:
        /**
         *  This representation omits the cookie attributes, and holds one cookie of each name: of cookies of one name, the last.
         *  A Mapping, as the order of different names' cookies means nothing - but of one name's it does: for a Cookie header, the
         *  cookie a server usually wants is the first of its name (the longest path's), so read that from cookieDetails.
         */
        Stroika_Property (BasicCookies_, cookies, GetCookies_, SetCookies_); // key-value-pair, as would appear in HTTP Cookie: header

    public:
        /**
         *  This representation includes any cookie attributes, and every cookie, in order.
         */
        Stroika_Property (Sequence<Cookie>, cookieDetails, GetCookieDetails_, SetCookieDetails_);

    public:
        /**
         *  \brief render as a string suitable for a cookie header
         *      @see https://tools.ietf.org/html/rfc6265#section-4.2.1
         */
        nonvirtual String EncodeForCookieHeader () const;

    public:
        /**
         *  Parse (decode) the string as a CookieList. The input format can be the value of a Cookie: HTTP header (which can produce multiple cooklies)
         *  or a Set-Cookie: HTTP header (in which case it produces a single entry cookie list, possibly containing attributes).
         *  The cookies are in the order read.
         */
        static CookieList Parse (const String& cookieValueArg);

    public:
        /**
         *  @see Characters::ToString ();
         */
        nonvirtual Characters::String ToString () const;

    public:
        /**
         *  Equal when both hold the same cookies: the order of cookies of one name matters, that of different names' does not.
         */
        nonvirtual bool operator== (const CookieList& rhs) const;

    private:
        nonvirtual Mapping<String, String> GetCookies_ () const;
        nonvirtual void                    SetCookies_ (const Mapping<String, String>& basicCookies);
        nonvirtual Sequence<Cookie> GetCookieDetails_ () const;
        nonvirtual void             SetCookieDetails_ (const Sequence<Cookie>& newCookieDetails);

    private:
        Sequence<Cookie> fCookieDetails_; // redundant representation
    };

}

/*
 ********************************************************************************
 ***************************** Implementation Details ***************************
 ********************************************************************************
 */
#include "Cookie.inl"

#endif /*_Stroika_Foundation_IO_Network_HTTP_Cookie_h_*/
