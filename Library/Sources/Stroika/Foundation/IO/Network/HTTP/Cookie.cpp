/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#include "Stroika/Foundation/Characters/Number.h"
#include "Stroika/Foundation/StroikaPreComp.h"

#include "Stroika/Foundation/Characters/StringBuilder.h"
#include "Stroika/Foundation/Streams/BinaryToText.h"

#include "Cookie.h"

using namespace Stroika::Foundation;
using namespace Stroika::Foundation::Characters;
using namespace Stroika::Foundation::Containers;
using namespace Stroika::Foundation::IO;
using namespace Stroika::Foundation::IO::Network;
using namespace Stroika::Foundation::IO::Network::HTTP;
using namespace Stroika::Foundation::Streams;

using Traversal::Iterable;

namespace {
    // an attribute's name matches whatever its case (RFC 6265, 5.2) - unlike a cookie's name, matched exactly
    constexpr auto kAttributeNameEqualsComparer_ = String::EqualsComparer{eCaseInsensitive};
}

/*
 ********************************************************************************
 ********************************* HTTP::Cookie *********************************
 ********************************************************************************
 */

Cookie::Cookie (const String& name, const String& value, const Mapping<String, String>& attributes)
    : Cookie{name, value}
{
    for (const auto& i : attributes) {
        AddAttribute (i.fKey, i.fValue);
    }
}

Mapping<String, String> Cookie::GetAttributes () const
{
    Mapping<String, String> result;
    if (fExpires) {
        result.Add (kExpiresAttributeLabel, fExpires->Format (Time::DateTime::kHTTPDateFormat)); // https://tools.ietf.org/html/rfc6265#section-4.1.1
    }
    if (fMaxAge) {
        result.Add (kMaxAgeAttributeLabel, "{}"_f(*fMaxAge));
    }
    if (fDomain) {
        result.Add (kDomainAttributeLabel, *fDomain);
    }
    if (fPath) {
        result.Add (kPathAttributeLabel, *fPath);
    }
    if (fSecure) {
        result.Add (kSecureAttributeLabel, String{});
    }
    if (fHttpOnly) {
        result.Add (kHttpOnlyAttributeLabel, String{});
    }
    if (fOtherAttributes) {
        result += *fOtherAttributes;
    }
    return result;
}

void Cookie::AddAttribute (const String& aEqualsBAttributePair)
{
    if (auto i = aEqualsBAttributePair.Find ('=')) {
        AddAttribute (aEqualsBAttributePair.SubString (0, *i), aEqualsBAttributePair.SubString (*i + 1));
    }
    else {
        AddAttribute (aEqualsBAttributePair, String{}); // a name alone, such as Secure
    }
}

void Cookie::AddAttribute (const String& key, const String& value)
{
    using Time::DateTime;
    // ordered so most likely first
    if (kAttributeNameEqualsComparer_ (key, kPathAttributeLabel)) {
        fPath = value;
    }
    else if (kAttributeNameEqualsComparer_ (key, kDomainAttributeLabel)) {
        fDomain = value;
    }
    else if (kAttributeNameEqualsComparer_ (key, kExpiresAttributeLabel)) {
        fExpires = DateTime::Parse (value, DateTime::kHTTPDateFormat);
    }
    else if (kAttributeNameEqualsComparer_ (key, kMaxAgeAttributeLabel)) {
        fMaxAge = Number::ParseQuietly<int> (value).value_or (0);
    }
    else if (kAttributeNameEqualsComparer_ (key, kSecureAttributeLabel)) {
        fSecure = true;
    }
    else if (kAttributeNameEqualsComparer_ (key, kHttpOnlyAttributeLabel)) {
        fHttpOnly = true;
    }
    else {
        if (fOtherAttributes) {
            fOtherAttributes->Add (key, value);
        }
        else {
            fOtherAttributes = Mapping<String, String>{KeyValuePair<String, String>{key, value}};
        }
    }
}

template <>
String Cookie::As<String> () const
{
    // @todo re-read spec more carefully about character encoding...
    StringBuilder sb;
    sb << fKey << "="sv << fValue;
    for (const KeyValuePair<String, String>& kvp : GetAttributes ()) {
        sb << "; "sv << kvp.fKey;
        bool valueless = kAttributeNameEqualsComparer_ (kvp.fKey, kSecureAttributeLabel) or
                         kAttributeNameEqualsComparer_ (kvp.fKey, kHttpOnlyAttributeLabel);
        if (not valueless) {
            sb << "="sv << kvp.fValue;
        }
    }
    return sb;
}

Cookie Cookie::Parse (Streams::InputStream::Ptr<Character> src)
{
    Require (src.IsSeekable ());
    auto skipWS = [&] () {
        while (optional<Character> c = src.ReadBlocking ()) {
            if (not c->IsWhitespace ()) {
                src.SeekBlocking (eFromCurrent, -1);
                return;
            }
        }
    };
    // scan up to target char; leave stream after that character, but return string just before it
    auto skipUpTo = [&] (Character targetChar, String* s) {
        StringBuilder sb;
        while (optional<Character> c = src.ReadBlocking ()) {
            if (*c == targetChar) {
                break;
            }
            else {
                sb.Append (*c);
            }
        }
        *s = sb.str ();
    };
    // same as skipUpTo, but with 2 possible characters
    auto skipUpTo2 = [&] (Character targetChar, Character targetChar2, String* s) {
        StringBuilder sb;
        while (optional<Character> c = src.ReadBlocking ()) {
            if (*c == targetChar or *c == targetChar2) {
                break;
            }
            else {
                sb.Append (*c);
            }
        }
        *s = sb.str ();
    };
    auto prevChar = [&] () {
        src.SeekBlocking (eFromCurrent, -1);
        auto c = src.ReadBlocking ();
        Assert (c.has_value ());
        return *c;
    };
    skipWS ();
    String key;
    skipUpTo ('=', &key);
    String value;
    skipUpTo (';', &value);
    Cookie result{key, value};
    while (not src.IsAtEOF ()) {
        skipWS ();
        String k2;
        String val2;
        skipUpTo2 ('=', ';', &k2);
        if (prevChar () == '=') {
            skipUpTo (';', &val2);
        }
        if (not k2.empty ()) {
            result.AddAttribute (k2, val2); // in order, so of an attribute given twice the last counts (RFC 6265, 5.3)
        }
    }
    return result;
}

Cookie Cookie::Parse (const String& src)
{
    return Parse (BinaryToText::Reader::New (src));
}

/*
 ********************************************************************************
 ***************************** HTTP::CookieList *********************************
 ********************************************************************************
 */

CookieList::CookieList ()
    : cookies{[qStroika_Foundation_Common_Property_ExtraCaptureStuff] ([[maybe_unused]] const auto* property) -> Mapping<String, String> {
                  const CookieList* thisObj = qStroika_Foundation_Common_Property_OuterObjPtr (property, &CookieList::cookies);
                  return thisObj->fCookieDetails_.As<Mapping<String, String>> ();
              },
              [qStroika_Foundation_Common_Property_ExtraCaptureStuff] ([[maybe_unused]] auto* property, const Mapping<String, String>& basicCookies) {
                  CookieList* thisObj      = qStroika_Foundation_Common_Property_OuterObjPtr (property, &CookieList::cookies);
                  thisObj->fCookieDetails_ = basicCookies.Map<Sequence<Cookie>> ([] (const auto& i) { return Cookie{i.fKey, i.fValue}; });
              }}
    , cookieDetails{[qStroika_Foundation_Common_Property_ExtraCaptureStuff] ([[maybe_unused]] const auto* property) -> Sequence<Cookie> {
                        const CookieList* thisObj = qStroika_Foundation_Common_Property_OuterObjPtr (property, &CookieList::cookieDetails);
                        return thisObj->fCookieDetails_;
                    },
                    [qStroika_Foundation_Common_Property_ExtraCaptureStuff] ([[maybe_unused]] auto* property, const Sequence<Cookie>& cookies) {
                        CookieList* thisObj      = qStroika_Foundation_Common_Property_OuterObjPtr (property, &CookieList::cookieDetails);
                        thisObj->fCookieDetails_ = cookies;
                    }}
{
}

String CookieList::EncodeForCookieHeader () const
{
    return String::Join (fCookieDetails_.Map<Iterable<String>> ([] (const auto& i) { return i.fKey + "="sv + i.fValue; }), "; "sv);
}

CookieList CookieList::Parse (const String& cookieValueArg)
{
    Sequence<Cookie> results;
    for (const auto& keyValuePair : cookieValueArg.Tokenize ({';'})) {
        results.Append (Cookie::Parse (keyValuePair));
    }
    return results;
}
