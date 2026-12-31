/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
//  TEST    Foundation::IO::Network::HTTP
#include "Stroika/Foundation/StroikaPreComp.h"

#include <iostream>

#include "Stroika/Foundation/Characters/String.h"
#include "Stroika/Foundation/Containers/Sequence.h"
#include "Stroika/Foundation/DataExchange/BadFormatException.h"
#include "Stroika/Foundation/DataExchange/InternetMediaTypeRegistry.h"
#include "Stroika/Foundation/Debug/Assertions.h"
#include "Stroika/Foundation/Debug/Trace.h"
#include "Stroika/Foundation/Debug/Visualizations.h"

#include "Stroika/Foundation/IO/Network/HTTP/CacheControl.h"
#include "Stroika/Foundation/IO/Network/HTTP/ClientErrorException.h"
#include "Stroika/Foundation/IO/Network/HTTP/Cookie.h"
#include "Stroika/Foundation/IO/Network/HTTP/Headers.h"
#include "Stroika/Foundation/IO/Network/HTTP/MessageStartTextInputStreamBinaryAdapter.h"
#include "Stroika/Foundation/IO/Network/HTTP/Response.h"
#include "Stroika/Foundation/Streams/MemoryStream.h"
#include "Stroika/Foundation/Streams/SharedMemoryStream.h"

#include "Stroika/Frameworks/Test/TestHarness.h"

using namespace Stroika::Foundation;
using namespace Stroika::Foundation::Characters;
using namespace Stroika::Foundation::IO::Network;
using namespace Stroika::Foundation::IO::Network::HTTP;

using namespace Stroika::Frameworks;

#if qStroika_HasComponent_googletest
namespace {
    namespace Cookies_Test01_ {
        void RunAll ()
        {
            // Examples from https://tools.ietf.org/html/rfc6265#section-3.1
            {
                Cookie c = Cookie::Parse ("SID=31d4d96e407aad42");
                EXPECT_TRUE (c.fKey == "SID" and c.fValue == "31d4d96e407aad42");
                EXPECT_TRUE (c.GetAttributes ().empty ());
            }
            {
                Cookie c = Cookie::Parse ("SID=31d4d96e407aad42; Path=/; Secure; HttpOnly");
                EXPECT_TRUE (c.fKey == "SID" and c.fValue == "31d4d96e407aad42");
                EXPECT_TRUE (c.fPath == "/");
                EXPECT_TRUE (c.fSecure);
                EXPECT_TRUE (c.fHttpOnly);
                c.fPath     = nullopt;
                c.fSecure   = false;
                c.fHttpOnly = false;
                EXPECT_TRUE (c.GetAttributes ().empty ());
            }
            {
                Cookie c = Cookie::Parse ("lang=en-US; Path=/; Domain=example.com");
                EXPECT_TRUE (c.fKey == "lang" and c.fValue == "en-US");
                EXPECT_TRUE (c.fPath == "/");
                EXPECT_TRUE (c.fDomain == "example.com");
                c.fPath   = nullopt;
                c.fDomain = nullopt;
                EXPECT_TRUE (c.GetAttributes ().empty ());
            }
            {
                // As<String> writes it as a Set-Cookie header's value - name=value, then its attributes - which Parse reads back
                Cookie c{"lang", "en-US"};
                c.fPath   = "/docs";
                c.fSecure = true;
                String s  = c.As<String> ();
                EXPECT_TRUE (s.StartsWith ("lang=en-US"sv)) << s;
                Cookie d = Cookie::Parse (s);
                EXPECT_EQ (d.fKey, c.fKey);
                EXPECT_EQ (d.fValue, c.fValue);
                EXPECT_EQ (d.fPath, c.fPath);
                EXPECT_EQ (d.fSecure, c.fSecure);
            }
            {
                Cookie c = Cookie::Parse ("lang=en-US; Expires=Wed, 09 Jun 2021 10:18:14 GMT");
                EXPECT_TRUE (c.fKey == "lang" and c.fValue == "en-US");
                using namespace Time;
                EXPECT_TRUE (c.fExpires == (DateTime{Date{Time::Year{2021}, June, DayOfMonth{9}}, TimeOfDay{10, 18, 14}, Timezone::kUTC}));
                c.fExpires = nullopt;
                EXPECT_TRUE (c.GetAttributes ().empty ());
            }
            {
                // and written as HTTP writes dates, in GMT - so a browser reads it, as does Parse
                using namespace Time;
                Cookie c{"lang", "en-US"};
                c.fExpires = DateTime{Date{Time::Year{2021}, June, DayOfMonth{9}}, TimeOfDay{6, 18, 14}, Timezone{-4 * 60}};
                EXPECT_EQ (c.GetAttributes ().LookupValue (Cookie::kExpiresAttributeLabel), "Wed, 09 Jun 2021 10:18:14 GMT"sv);
                EXPECT_EQ (Cookie::Parse (c.As<String> ()).fExpires, c.fExpires);
                // and read in HTTP's other date forms - such as this, the most common in cookies (from Netscape's original spec)
                EXPECT_EQ (Cookie::Parse ("lang=en-US; Expires=Wed, 09-Jun-2021 10:18:14 GMT"sv).fExpires, c.fExpires);
            }
            {
                // AddAttribute of one string, as a Set-Cookie header writes an attribute: name=value, or a name alone
                Cookie c{"lang", "en-US"};
                c.AddAttribute ("Path=/docs"sv);
                EXPECT_TRUE (c.fPath == "/docs");
                c.AddAttribute ("Priority=High"sv);
                EXPECT_EQ (c.GetAttributes ().LookupValue ("Priority"sv), "High"sv);
                c.AddAttribute ("Secure"sv);
                EXPECT_TRUE (c.fSecure);
                c.AddAttribute ("Partitioned"sv);
                EXPECT_TRUE (c.GetAttributes ().ContainsKey ("Partitioned"sv));
            }
        }
    }
    namespace CacheControl_Test02_ {
        void RunAll ()
        {
            {
                CacheControl c{};
                EXPECT_TRUE (c.As<String> () == "");
                EXPECT_TRUE (c == CacheControl::Parse (""));
            }
            {
                CacheControl c{CacheControl::eNoStore};
                EXPECT_TRUE (c.As<String> () == "no-store");
                EXPECT_TRUE (c == CacheControl::Parse ("no-store"));
            }
            {
                CacheControl c{.fCacheability = CacheControl::eNoStore, .fMaxAge = 0};
                EXPECT_TRUE (c.As<String> () == "no-store, max-age=0");
                EXPECT_TRUE (c == CacheControl::Parse ("no-store, max-age=0"));
            }
        }
    }
    namespace HTTPHeaders_Test03_ {
        void RunAll ()
        {
            {
                IO::Network::HTTP::Headers h;
                h.contentLength        = 3;
                const auto kReference_ = Mapping<String, String>{{"Content-Length", "3"}};
                EXPECT_TRUE ((h.As<Mapping<String, String>> () == kReference_));
            }
            {
                IO::Network::HTTP::Headers h;
                h.ETag                 = ETag{"1-2-3-4"};
                const auto kReference_ = Mapping<String, String>{{"ETag", "\"1-2-3-4\""}};
                EXPECT_TRUE ((h.As<Mapping<String, String>> () == kReference_));
                h = IO::Network::HTTP::Headers{kReference_};
                EXPECT_TRUE ((h.As<Mapping<String, String>> () == kReference_));
            }
            {
                IO::Network::HTTP::Headers h;
                h.contentLength        = 3;
                h.cacheControl         = CacheControl{CacheControl::eNoCache};
                const auto kReference_ = Mapping<String, String>{{"Cache-Control", "no-cache"}, {"Content-Length", "3"}};
                EXPECT_TRUE ((h.As<Mapping<String, String>> () == kReference_));
            }
            {
                const auto kReference_ =
                    Mapping<String, String>{{"Cache-Control", "no-cache"}, {"blah-blah", "unknown-header"}, {"Content-Length", "3"}};
                IO::Network::HTTP::Headers h{kReference_};
                EXPECT_TRUE (h.contentLength () == 3);
                EXPECT_TRUE (h.cacheControl () == CacheControl{CacheControl::eNoCache});
                EXPECT_TRUE ((h.As<Mapping<String, String>> () == kReference_));
            }
            {
                using namespace Time;
                IO::Network::HTTP::Headers h1;
                // Test cases from https://tools.ietf.org/html/rfc2616#section-3.3.1
                const DateTime kReferenceTest_{Date{Year{1994}, November, DayOfMonth{6}}, TimeOfDay{8, 49, 37}, Timezone::kUTC};
                const String   kTest1_ = "Sun, 06 Nov 1994 08:49:37 GMT";
                const String   kTest2_ = "Sunday, 06-Nov-94 08:49:37 GMT";
                const String   kTest3_ = "Sun Nov  6 08:49:37 1994";
                EXPECT_TRUE (h1.date () == nullopt);
                EXPECT_TRUE (h1.LookupOne (HTTP::HeaderName::kDate) == nullopt);
                h1.date = kReferenceTest_;
                EXPECT_TRUE (h1.date () == kReferenceTest_);
                EXPECT_TRUE (h1.LookupOne (HTTP::HeaderName::kDate) == kTest1_);
                IO::Network::HTTP::Headers h2 = h1;
                EXPECT_TRUE (h2.date () == kReferenceTest_);
                EXPECT_TRUE (h2.LookupOne (HTTP::HeaderName::kDate) == kTest1_);
                // now check older formats still work
                h2.date = nullopt;
                h2.Set (HTTP::HeaderName::kDate, kTest2_);
                EXPECT_TRUE (h2.date () == kReferenceTest_);
                EXPECT_TRUE (h2.LookupOne (HTTP::HeaderName::kDate) == kTest1_);
                h2.date = nullopt;
                h2.Set (HTTP::HeaderName::kDate, kTest3_);
                EXPECT_TRUE (h2.date () == kReferenceTest_);
                EXPECT_TRUE (h2.LookupOne (HTTP::HeaderName::kDate) == kTest1_);
            }
            {
                IO::Network::HTTP::Headers h1;
                ETag                       etag = ETag{"1-2-3-4"};
                h1.ETag                         = etag;
                IO::Network::HTTP::Headers h2;
                h2.ifNoneMatch = IfNoneMatch{{etag}};
                EXPECT_TRUE (h1 != h2);
                EXPECT_TRUE (h2.ifNoneMatch ().value ().fETags.Contains (etag));
            }
        }
    }
}

namespace {
    GTEST_TEST (Foundation_IO_Network_HTTP, MessageStartTextInputStreamBinaryAdapter_ToString)
    {
        Debug::TraceContextBumper ctx{"MessageStartTextInputStreamBinaryAdapter_ToString"};
        const std::byte           kMessageStart_[] = {std::byte{'G'},  std::byte{'E'},  std::byte{'T'},  std::byte{0xab},
                                                      std::byte{'\r'}, std::byte{'\n'}, std::byte{'\r'}, std::byte{'\n'}};
        MessageStartTextInputStreamBinaryAdapter::Ptr adapter =
            MessageStartTextInputStreamBinaryAdapter::New (Streams::MemoryStream::New<std::byte> (span{kMessageStart_}));
        EXPECT_TRUE (adapter.AssureHeaderSectionAvailable ());
        String asBytes = adapter.ToString (MessageStartTextInputStreamBinaryAdapter::eAsBytes); // hex - it threw format_error
        EXPECT_TRUE (asBytes.Contains ("x47, x45, x54, xab, "sv)) << asBytes.AsNarrowSDKString ();
    }

    /*
     *  A header that has arrived only in part is not available yet - AssureHeaderSectionAvailable returns false, keeping what
     *  it read - and is, once the rest arrives. Before Stroika v3.0d26 it threw EWouldBlock instead.
     */
    GTEST_TEST (Foundation_IO_Network_HTTP, MessageStartTextInputStreamBinaryAdapter_HeaderInPieces_)
    {
        Debug::TraceContextBumper                     ctx{"MessageStartTextInputStreamBinaryAdapter_HeaderInPieces_"};
        Streams::InputOutputStream::Ptr<std::byte>    source  = Streams::SharedMemoryStream::New<std::byte> ();
        MessageStartTextInputStreamBinaryAdapter::Ptr adapter = MessageStartTextInputStreamBinaryAdapter::New (source);
        auto arrives = [&] (string_view s) { source.Write (as_bytes (span{s.data (), s.size ()})); };
        arrives ("GET /x HTTP/1.1\r\nHo"sv);
        EXPECT_FALSE (adapter.AssureHeaderSectionAvailable ());
        arrives ("st: h\r\n\r\n"sv);
        ASSERT_TRUE (adapter.AssureHeaderSectionAvailable ());
        EXPECT_EQ (adapter.ReadLine (), "GET /x HTTP/1.1\r\n"sv);
        EXPECT_EQ (adapter.ReadLine (), "Host: h\r\n"sv);
    }

    GTEST_TEST (Foundation_IO_Network_HTTP, MessageStartTextInputStreamBinaryAdapter_Close_)
    {
        Debug::TraceContextBumper                     ctx{"MessageStartTextInputStreamBinaryAdapter_Close_"};
        MessageStartTextInputStreamBinaryAdapter::Ptr adapter =
            MessageStartTextInputStreamBinaryAdapter::New (Streams::MemoryStream::New<std::byte> (as_bytes (span{"GET / HTTP/1.1\r\n\r\n", 18})));
        EXPECT_TRUE (adapter.IsOpen ());
        adapter.Close ();
        EXPECT_FALSE (adapter.IsOpen ());
    }

    /*
     *  A weak entity-tag is W/"..." (RFC 9110, 8.8.3): read, and written back, as that - in an ETag header, and among an
     *  If-None-Match header's tags
     */
    GTEST_TEST (Foundation_IO_Network_HTTP, WeakETag_)
    {
        ETag weak = ETag::Parse ("W/\"v1\""sv);
        EXPECT_TRUE (weak.fWeak);
        EXPECT_EQ (weak.fValue, "v1"sv);
        EXPECT_EQ (weak.As<String> (), "W/\"v1\""sv);
        ETag strong = ETag::Parse ("\"v2\""sv);
        EXPECT_FALSE (strong.fWeak);
        EXPECT_EQ (strong.As<String> (), "\"v2\""sv);
        // ill-formed: Parse throws what ParseQuietly returns
        EXPECT_FALSE (ETag::ParseQuietly ("v3"sv));
        EXPECT_THROW ((void)ETag::Parse ("v3"sv), DataExchange::BadFormatException);
        EXPECT_FALSE (IfNoneMatch::ParseQuietly ("\"v4"sv));

        Headers h;
        h.Add (String{HeaderName::kETag}, "W/\"v1\""sv);
        EXPECT_EQ (h.LookupOne (String{HeaderName::kETag}), "W/\"v1\""sv);
        h.Add (String{HeaderName::kIfNoneMatch}, "W/\"v1\", \"v2\""sv);
        EXPECT_EQ (h.LookupOne (String{HeaderName::kIfNoneMatch}), "W/\"v1\", \"v2\""sv);
    }

    /*
     *  Headers' contentLength and ETag (Stroika_Property): read and set as a function or as a field - the same header either
     *  way - and copied and moved with their Headers
     */
    GTEST_TEST (Foundation_IO_Network_HTTP, Properties_)
    {
        Headers h;
        h.contentLength = 5u;
        EXPECT_EQ (h.contentLength (), 5u);
        optional<uint64_t> n = h.contentLength;
        EXPECT_EQ (n, 5u);
        h.contentLength (7u);
        EXPECT_EQ (h.contentLength (), 7u);
        EXPECT_EQ (h.LookupOne (String{HeaderName::kContentLength}), "7"sv);
        h.ETag = ETag{"v1"sv};
        EXPECT_EQ (h.ETag (), ETag{"v1"sv});
        h.ETag (ETag{"v2"sv});
        optional<ETag> e = h.ETag;
        EXPECT_EQ (e, ETag{"v2"sv});

        Headers copied{h};
        EXPECT_EQ (copied.contentLength (), 7u);
        EXPECT_EQ (copied.ETag (), ETag{"v2"sv});
        copied.contentLength = 9u; // the copy is its own
        EXPECT_EQ (h.contentLength (), 7u);
        EXPECT_EQ (copied.contentLength (), 9u);
        Headers moved{move (copied)};
        EXPECT_EQ (moved.contentLength (), 9u);
        Headers assigned;
        assigned = h;
        EXPECT_EQ (assigned.contentLength (), 7u);
        assigned = move (moved);
        EXPECT_EQ (assigned.contentLength (), 9u);
        assigned.contentLength = h.contentLength ();
        EXPECT_EQ (assigned.contentLength (), 7u);

        const Headers& ch = h;
        EXPECT_EQ (ch.contentLength (), 7u);
        EXPECT_EQ (optional<ETag>{ch.ETag}, ETag{"v2"sv});

        h.contentLength = nullopt;
        EXPECT_EQ (h.contentLength (), nullopt);
        EXPECT_FALSE (h.LookupOne (String{HeaderName::kContentLength}));

        // every well-known header is one - e.g. contentType - and so are HTTP::Response's status, statusAndOverrideReason and contentType
        h.contentType = DataExchange::InternetMediaTypes::kJSON;
        EXPECT_EQ (h.contentType (), DataExchange::InternetMediaTypes::kJSON);
        HTTP::Response r;
        r.status = StatusCodes::kNotFound;
        EXPECT_EQ (r.status (), StatusCodes::kNotFound);
        r.statusAndOverrideReason = make_tuple (StatusCodes::kOK, optional<String>{"fine"sv});
        EXPECT_EQ (get<1> (r.statusAndOverrideReason ()), "fine"sv);
        r.status = StatusCodes::kOK; // clears the override reason
        EXPECT_EQ (get<1> (r.statusAndOverrideReason ()), nullopt);
        r.contentType = DataExchange::InternetMediaTypes::kText_PLAIN;
        EXPECT_EQ (r.headers ().contentType (), DataExchange::InternetMediaTypes::kText_PLAIN);
    }

    /*
     *  Cache-Control as RFC 9111 has it: s-maxage (not "s-max-age") both ways; immutable read back; a delta-seconds argument
     *  read quoted or not, one too big for 31 bits as kMaximumAgeValue, one not digits as 0
     */
    GTEST_TEST (Foundation_IO_Network_HTTP, CacheControl_RFC9111_)
    {
        CacheControl shared{.fSharedMaxAge = 600};
        EXPECT_EQ (shared.As<String> (), "s-maxage=600"sv);
        EXPECT_TRUE (CacheControl::Parse ("s-maxage=600") == shared);
        EXPECT_TRUE (CacheControl::Parse (CacheControl::kImmutable.As<String> ()) == CacheControl::kImmutable);
        EXPECT_TRUE (CacheControl::Parse ("max-age=\"5\"").fMaxAge == 5u);
        EXPECT_TRUE (CacheControl::Parse ("max-age=99999999999").fMaxAge == CacheControl::kMaximumAgeValue);
        EXPECT_TRUE (CacheControl::Parse ("max-age=-5").fMaxAge == 0u);
        EXPECT_TRUE (CacheControl::Parse ("max-age=abc").fMaxAge == 0u);
    }

    /*
     *  A Keep-Alive header's parameters (https://developer.mozilla.org/en-US/docs/Web/HTTP/Headers/Keep-Alive) are all read,
     *  in either order, one that is not a number skipped - and written as read.
     */
    GTEST_TEST (Foundation_IO_Network_HTTP, KeepAlive_)
    {
        for (const String& value : {"timeout=5, max=100"_k, "max=100, timeout=5"_k}) {
            KeepAlive k = KeepAlive::Parse (value);
            EXPECT_TRUE (k.fTimeout == 5s);
            EXPECT_TRUE (k.fMessages == 100u);
        }
        KeepAlive bad = KeepAlive::Parse ("timeout=soon, max=many"sv);
        EXPECT_FALSE (bad.fTimeout.has_value ());
        EXPECT_FALSE (bad.fMessages.has_value ());

        KeepAlive written{.fMessages = 100, .fTimeout = 5s};
        EXPECT_EQ (written.AsValue (), "timeout=5, max=100"sv);
        Headers h;
        h.keepAlive = written;
        EXPECT_EQ (h.LookupOne (String{HeaderName::kKeepAlive}), "timeout=5, max=100"sv);
    }

    /*
     *  Merging two Keep-Alive limits keeps the stricter of each - the fewer messages, the shorter timeout; a limit only one sets,
     *  that one's
     */
    GTEST_TEST (Foundation_IO_Network_HTTP, KeepAlive_Merge_)
    {
        optional<KeepAlive> m = KeepAlive::Merge (KeepAlive{.fMessages = 100, .fTimeout = 5s}, KeepAlive{.fMessages = 5, .fTimeout = 60s});
        ASSERT_TRUE (m.has_value ());
        EXPECT_TRUE (m->fMessages == 5u);
        EXPECT_TRUE (m->fTimeout == 5s);
        m = KeepAlive::Merge (KeepAlive{.fMessages = 3}, KeepAlive{.fTimeout = 10s});
        ASSERT_TRUE (m.has_value ());
        EXPECT_TRUE (m->fMessages == 3u);
        EXPECT_TRUE (m->fTimeout == 10s);
        m = KeepAlive::Merge (nullopt, KeepAlive{.fMessages = 7});
        ASSERT_TRUE (m.has_value ());
        EXPECT_TRUE (m->fMessages == 7u);
        EXPECT_FALSE (KeepAlive::Merge (nullopt, nullopt).has_value ());
    }

    /*
     *  Content-Length read as RFC 9112 (6.3) has it: digits, or a list of the same value; anything else - not digits, a sign, a
     *  list of different values - throws ClientErrorException
     */
    GTEST_TEST (Foundation_IO_Network_HTTP, ContentLength_RFC9112_)
    {
        Headers one;
        one.Add ("Content-Length"sv, "5"sv);
        EXPECT_TRUE (one.contentLength () == 5u);
        Headers repeated;
        repeated.Add ("Content-Length"sv, "5, 5"sv);
        EXPECT_TRUE (repeated.contentLength () == 5u);
        for (string_view bad : {"abc"sv, "-1"sv, "+5"sv, "5x"sv, "5, 6"sv, ""sv}) {
            Headers h;
            EXPECT_THROW (h.Add ("Content-Length"sv, String{bad}), ClientErrorException) << bad;
        }
    }
}

namespace {
    /*
     *  Headers::ToString masks credentials and session cookies by default (Characters::SensitiveData)
     */
    GTEST_TEST (Foundation_IO_Network_HTTP, Headers_ToStringMasksSecrets_)
    {
        Headers h;
        h.Add ("Authorization"sv, "Bearer TOKEN"sv);
        h.Add ("cookie"sv, "session=COOKIE"sv); // a header's name is case-insensitive
        h.Add ("X-Other"sv, "visible"sv);
        String masked = h.ToString ();
        EXPECT_FALSE (masked.Contains ("TOKEN"sv)) << masked;
        EXPECT_FALSE (masked.Contains ("COOKIE"sv)) << masked;
        EXPECT_TRUE (masked.Contains ("visible"sv)) << masked;
        String shown = h.ToString (eShowSensitiveData);
        EXPECT_TRUE (shown.Contains ("TOKEN"sv) and shown.Contains ("COOKIE"sv)) << shown;
    }

    /*
     *  Header lines keep the order added - lines of one name must (RFC 9110, 5.3): of two Set-Cookie lines for one cookie, a
     *  client keeps the later. As<> () gives the well-known headers (held as properties) first, then the others.
     */
    GTEST_TEST (Foundation_IO_Network_HTTP, Headers_KeepOrderAdded_)
    {
        using Containers::Sequence;
        Headers h;
        h.Add ("X-Zeta"sv, "1"sv);
        h.Add ("WWW-Authenticate"sv, "Negotiate"sv);
        h.Add ("WWW-Authenticate"sv, "NTLM"sv);
        h.Add ("Set-Cookie"sv, "session=old; Path=/"sv);
        h.Add ("Set-Cookie"sv, "session=new; Path=/"sv);
        h.Add ("Link"sv, "<b>; rel=next"sv);
        h.Add ("Link"sv, "<a>; rel=prev"sv);
        EXPECT_EQ (h.As<> ().Map<Sequence<String>> ([] (const KeyValuePair<String, String>& i) { return i.fKey + ": "sv + i.fValue; }),
                   (Sequence<String>{"Set-Cookie: session=old; Path=/", "Set-Cookie: session=new; Path=/", "X-Zeta: 1",
                                     "WWW-Authenticate: Negotiate", "WWW-Authenticate: NTLM", "Link: <b>; rel=next", "Link: <a>; rel=prev"}));
        EXPECT_EQ (h.LookupAll ("Set-Cookie"sv), (Sequence<String>{"session=old; Path=/", "session=new; Path=/"}));
        EXPECT_EQ (h.LookupAll ("WWW-Authenticate"sv), (Sequence<String>{"Negotiate", "NTLM"}));
        EXPECT_EQ (h.setCookie ().cookieDetails ().Map<Sequence<String>> ([] (const Cookie& c) { return c.fValue; }),
                   (Sequence<String>{"old", "new"}));
        EXPECT_EQ ((h.As<Mapping<String, String>> ().LookupValue ("set-cookie"sv)), "session=new; Path=/"sv); // one line per name: the last

        // so comparing them minds the order of one name's lines, but not the order of different names'
        auto headers = [] (initializer_list<pair<String, String>> lines) {
            Headers r;
            for (const auto& i : lines) {
                r.Add (i);
            }
            return r;
        };
        EXPECT_EQ (headers ({{"A", "1"}, {"B", "2"}}), headers ({{"B", "2"}, {"A", "1"}}));
        EXPECT_NE (headers ({{"Link", "<a>"}, {"Link", "<b>"}}), headers ({{"Link", "<b>"}, {"Link", "<a>"}}));
    }

    /*
     *  A cookie's attribute names match whatever their case (RFC 6265, 5.2) - so a server's "path=/; httponly" sets Path and
     *  HttpOnly - and of an attribute given twice, the last counts (RFC 6265, 5.3)
     */
    GTEST_TEST (Foundation_IO_Network_HTTP, Cookie_AttributeNamesIgnoreCase_)
    {
        Cookie c = Cookie::Parse ("k=v; path=/; httponly"sv);
        EXPECT_EQ (c.fPath, "/"sv);
        EXPECT_TRUE (c.fHttpOnly);
        EXPECT_FALSE (c.fOtherAttributes.has_value ());
        Cookie twice = Cookie::Parse ("k=v; Domain=a.example; DOMAIN=b.example; max-age=5; SECURE; expires=Wed, 09 Jun 2021 10:18:14 GMT"sv);
        EXPECT_EQ (twice.fDomain, "b.example"sv);
        EXPECT_EQ (twice.fMaxAge, 5);
        EXPECT_TRUE (twice.fSecure);
        EXPECT_TRUE (twice.fExpires.has_value ());
        EXPECT_TRUE (Cookie::Parse ("k=v; "sv).GetAttributes ().empty ()); // a trailing separator is no attribute
        Cookie written{"k", "v"};
        written.fOtherAttributes = Mapping<String, String>{{"secure", ""}};
        EXPECT_EQ (written.As<String> (), "k=v; secure"sv); // a valueless attribute, whatever its case
    }

    /*
     *  A CookieList keeps its cookies in order, which matters among cookies of one name (RFC 6265, 5.3 and 5.4): two are equal
     *  when they differ only in the order of cookies of different names. A cookie's name is case-sensitive.
     */
    GTEST_TEST (Foundation_IO_Network_HTTP, CookieList_InOrder_)
    {
        using Containers::Sequence;
        CookieList l = CookieList::Parse ("sid=long; theme=dark; sid=short"sv);
        EXPECT_EQ (l.cookieDetails ().Map<Sequence<String>> ([] (const Cookie& c) { return c.fKey + "="sv + c.fValue; }),
                   (Sequence<String>{"sid=long", "theme=dark", "sid=short"}));
        EXPECT_EQ (l.EncodeForCookieHeader (), "sid=long; theme=dark; sid=short"sv);
        EXPECT_EQ (l.cookies ().LookupValue ("sid"sv), "short"sv); // one per name: the last
        EXPECT_EQ (l, CookieList::Parse ("theme=dark; sid=long; sid=short"sv));
        EXPECT_NE (l, CookieList::Parse ("sid=short; theme=dark; sid=long"sv));
        EXPECT_EQ (CookieList::Parse ("sid=1; SID=2"sv).cookies ().size (), 2u);
    }

    /*
     *  Remove (name, value) removes Set-Cookie's line of that value, as it does another header's
     */
    GTEST_TEST (Foundation_IO_Network_HTTP, Headers_RemoveSetCookieLine_)
    {
        Headers h;
        h.Add ("Set-Cookie"sv, "a=1"sv);
        h.Add ("Set-Cookie"sv, "b=2"sv);
        EXPECT_EQ (h.Remove ("Set-Cookie"sv, "a=1"sv), 1u);
        EXPECT_EQ (h.LookupAll ("Set-Cookie"sv).size (), 1u);
        EXPECT_EQ (h.LookupOne ("Set-Cookie"sv), "b=2"sv);
    }

    /*
     *  Set ("Set-Cookie", v) sets one cookie - its attributes after ';' - not a Cookie line's list of cookies; and Headers built
     *  from lines keeps every line, a name repeated too
     */
    GTEST_TEST (Foundation_IO_Network_HTTP, Headers_SetCookieLineIsOneCookie_)
    {
        Headers h;
        h.Set ("Set-Cookie"sv, "sid=1; Path=/"sv);
        EXPECT_EQ (h.LookupAll ("Set-Cookie"sv), (Sequence<String>{"sid=1; Path=/"}));
        Headers fromLines{Sequence<KeyValuePair<String, String>>{{"Set-Cookie", "a=1; Path=/"}, {"Set-Cookie", "b=2"}, {"X-Zeta", "1"}, {"X-Zeta", "2"}}};
        EXPECT_EQ (fromLines.LookupAll ("Set-Cookie"sv), (Sequence<String>{"a=1; Path=/", "b=2"}));
        EXPECT_EQ (fromLines.LookupAll ("X-Zeta"sv), (Sequence<String>{"1", "2"}));
    }

    /*
     *  A list-valued header Headers holds in one field takes each line's list: a second line adds to it, as RFC 9110 (5.3)
     *  combines the lines (Cookie's with "; ", RFC 9113, 8.2.3) - and a Cookie line is kept once, not again among the others
     */
    GTEST_TEST (Foundation_IO_Network_HTTP, Headers_ListValuedLinesCombine_)
    {
        Headers h;
        h.Add ("Cache-Control"sv, "no-cache"sv);
        h.Add ("Cache-Control"sv, "max-age=5"sv);
        EXPECT_TRUE (h.cacheControl () == CacheControl::Parse ("no-cache, max-age=5"sv));
        h.Set ("Vary"sv, "Accept-Encoding,  Origin"sv); // a list's commas may have spaces around them
        EXPECT_TRUE (h.vary () == (Containers::Set<String>{"Accept-Encoding", "Origin"}));
        h.Set ("Vary"sv, "Accept-Encoding"sv);
        h.Add ("Vary"sv, "Origin"sv);
        EXPECT_TRUE (h.vary () == (Containers::Set<String>{"Accept-Encoding", "Origin"}));
        h.Set ("Content-Encoding"sv, "gzip, br"sv);
        ASSERT_TRUE (h.contentEncoding ());
        EXPECT_EQ (h.contentEncoding ()->size (), 2u);
        h.Add ("Cookie"sv, "a=1"sv);
        h.Add ("Cookie"sv, "b=2"sv);
        EXPECT_EQ (h.LookupAll ("Cookie"sv), (Sequence<String>{"a=1; b=2"}));
        EXPECT_EQ ((h.As<Sequence<KeyValuePair<String, String>>> ().Where ([] (const auto& l) { return l.fKey == "Cookie"sv; }).size ()), 1u);
    }

    /*
     *  Location's URL is written percent-encoded, as a header's URL must be, and reads back the same
     */
    GTEST_TEST (Foundation_IO_Network_HTTP, Headers_LocationPercentEncoded_)
    {
        constexpr string_view kURL_ = "https://example.com/a%20page/caf%C3%A9?x=a%26b#s%20t"sv;
        Headers               h;
        h.location = URI{kURL_};
        EXPECT_EQ (h.LookupOne ("Location"sv), kURL_);
        EXPECT_EQ (h.location (), URI{kURL_});
    }

    /*
     *  Headers are equal when their lines are: a line's name compared as HTTP compares names, ignoring case (RFC 9110, 5.1),
     *  its value exactly
     */
    GTEST_TEST (Foundation_IO_Network_HTTP, Headers_EqualIgnoresNameCase_)
    {
        using Lines = Sequence<KeyValuePair<String, String>>;
        Headers a{Lines{{"X-Zeta", "1"}, {"X-Zeta", "2"}, {"Accept", "text/html"}}};
        EXPECT_TRUE (a == (Headers{Lines{{"accept", "text/html"}, {"x-zeta", "1"}, {"X-ZETA", "2"}}}));
        EXPECT_FALSE (a == (Headers{Lines{{"accept", "TEXT/HTML"}, {"x-zeta", "1"}, {"X-ZETA", "2"}}})); // a value compares exactly
        EXPECT_FALSE (a == (Headers{Lines{{"accept", "text/html"}, {"x-zeta", "2"}, {"X-ZETA", "1"}}})); // one name's lines keep their order
        EXPECT_FALSE (a == (Headers{Lines{{"accept", "text/html"}, {"x-zeta", "1"}}}));
    }

    /*
     *  A header is written as one line, "name: value", so neither its name nor its value may hold a CR, LF or NUL (RFC 9110, 5.1
     *  and 5.5): a CR LF would end the line early, and what followed it would be read as another header (HTTP response
     *  splitting). Add, Set and the properties throw DataExchange::BadFormatException for one, changing nothing, and take any
     *  other text.
     */
    GTEST_TEST (Foundation_IO_Network_HTTP, Headers_RefuseCRLFAndNUL_)
    {
        using DataExchange::BadFormatException;
        for (string_view bad : {"bob\r\nSet-Cookie: session=attacker"sv, "bob\nSet-Cookie: session=attacker"sv, "bob\rX"sv, "bob\0X"sv}) {
            Headers h;
            h.Set ("X-User"sv, "alice"sv);
            EXPECT_THROW (h.Set ("X-User"sv, String{bad}), BadFormatException);
            EXPECT_THROW (h.Add ("X-User"sv, String{bad}), BadFormatException);
            EXPECT_THROW (h.Add (String{bad}, "v"sv), BadFormatException);             // a name
            EXPECT_THROW (h.Add ("Authorization"sv, String{bad}), BadFormatException); // a header held as a property
            EXPECT_EQ (h.LookupAll ("X-User"sv), (Sequence<String>{"alice"}));         // unchanged
            // the properties: text, and the values whose text is made from what they were given
            InternetMediaType badType{"text"_k, "plain"_k, Mapping<String, String>{{"charset"_k, String{bad}}}};
            CookieList        badCookies{Sequence<Cookie>{Cookie{"session"_k, String{bad}}}};
            EXPECT_THROW (h.server = String{bad}, BadFormatException);
            EXPECT_THROW (h.authorization = String{bad}, BadFormatException);
            EXPECT_THROW (h.vary = Containers::Set<String>{String{bad}}, BadFormatException);
            EXPECT_THROW (h.ETag = HTTP::ETag{String{bad}}, BadFormatException);
            EXPECT_THROW (h.contentType = badType, BadFormatException);
            EXPECT_THROW (h.setCookie = badCookies, BadFormatException);
            EXPECT_EQ (h.As<> ().size (), 1u) << h.ToString (); // still X-User alone
        }
        Headers h;
        h.Add ("X-User"sv, "bob \"the builder\"\t:;"sv); // any other text
        EXPECT_EQ (h.LookupOne ("X-User"sv), "bob \"the builder\"\t:;"sv);
    }
}

namespace {
    GTEST_TEST (Foundation_IO_Network_HTTP, all)
    {
        Cookies_Test01_::RunAll ();
        CacheControl_Test02_::RunAll ();
        HTTPHeaders_Test03_::RunAll ();
    }
}
#endif

int main (int argc, const char* argv[])
{
    Test::Setup (argc, argv);
#if qStroika_HasComponent_googletest
    return RUN_ALL_TESTS ();
#else
    cerr << "[  SKIPPED ] every test - Stroika regression tests require building with google test feature" << endl;
#endif
}
