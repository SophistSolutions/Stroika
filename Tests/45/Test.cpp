/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
//  TEST    Foundation::IO::Network
#include "Stroika/Foundation/StroikaPreComp.h"

#include <cstring>
#include <filesystem>
#include <iostream>

#if qStroika_Platform_POSIX
#include <cstddef>
#include <fcntl.h>
#include <ifaddrs.h>
#include <net/if.h>
#include <netinet/in.h>
#include <sys/resource.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <unistd.h>
#if qStroika_Platform_Linux
#include <net/if_arp.h>
#include <netpacket/packet.h>
#elif qStroika_Platform_MacOS
#include <net/if_dl.h>
#endif
#elif qStroika_Platform_Windows
#include <WinSock2.h>

#include <WS2tcpip.h>
#include <iphlpapi.h>
#endif

#include "Stroika/Foundation/Characters/ToString.h"
#include "Stroika/Foundation/Containers/Mapping.h"
#include "Stroika/Foundation/Containers/Sequence.h"
#include "Stroika/Foundation/Containers/SequencedAssociation.h"
#include "Stroika/Foundation/Containers/SequencedMapping.h"
#include "Stroika/Foundation/Containers/Set.h"
#include "Stroika/Foundation/Debug/Assertions.h"
#include "Stroika/Foundation/Debug/Sanitizer.h"
#include "Stroika/Foundation/Debug/Trace.h"
#include "Stroika/Foundation/Debug/Valgrind.h"
#include "Stroika/Foundation/Debug/Visualizations.h"
#include "Stroika/Foundation/Execution/Finally.h"
#include "Stroika/Foundation/Execution/Module.h"
#if qStroika_Platform_Windows
#include "Stroika/Foundation/Execution/Platform/Windows/HRESULTErrorException.h"
#endif
#include "Stroika/Foundation/Execution/Sleep.h"
#include "Stroika/Foundation/Execution/Synchronized.h"
#include "Stroika/Foundation/Execution/Thread.h"
#include "Stroika/Foundation/Execution/Throw.h"
#include "Stroika/Foundation/Execution/WaitForIOReady.h"
#include "Stroika/Foundation/Execution/WaitableEvent.h"
#include "Stroika/Foundation/IO/Network/CIDR.h"
#include "Stroika/Foundation/IO/Network/ConnectionOrientedMasterSocket.h"
#include "Stroika/Foundation/IO/Network/ConnectionOrientedStreamSocket.h"
#include "Stroika/Foundation/IO/Network/ConnectionlessSocket.h"
#include "Stroika/Foundation/IO/Network/DNS.h"
#include "Stroika/Foundation/IO/Network/Interface.h"
#include "Stroika/Foundation/IO/Network/InterfaceIndex.h"
#include "Stroika/Foundation/IO/Network/LinkMonitor.h"
#include "Stroika/Foundation/IO/Network/Listener.h"
#include "Stroika/Foundation/IO/Network/Neighbors.h"
#include "Stroika/Foundation/IO/Network/SocketStream.h"
#include "Stroika/Foundation/IO/Network/SystemFirewall.h"
#include "Stroika/Foundation/IO/Network/URI.h"
#include "Stroika/Foundation/Memory/Optional.h"
#include "Stroika/Foundation/Memory/StackBuffer.h"
#include "Stroika/Foundation/Streams/BinaryToText.h"
#include "Stroika/Foundation/Streams/TextToBinary.h"
#include "Stroika/Foundation/Time/Duration.h"

#include "Stroika/Frameworks/Test/TestHarness.h"

using std::byte;

using namespace Stroika::Foundation;
using namespace Stroika::Foundation::Characters::Literals;
using namespace Stroika::Foundation::IO;
using namespace Stroika::Foundation::IO::Network;

using namespace Stroika::Frameworks;

#if qStroika_HasComponent_googletest
namespace {
    namespace Test1_URI_ {
        namespace Private_ {
            void TestHostParsing_ ()
            {
                Debug::TraceContextBumper ctx{"Test1_URI_::Private_::TestHostParsing_"};
                using UniformResourceIdentification::Host;
                EXPECT_EQ ((Host{Network::V4::kLocalhost}.As<String> (Host::ePCTEncoded)), "127.0.0.1"sv);
                EXPECT_EQ ((Host{InternetAddress{169, 254, 0, 1}}.As<String> (Host::ePCTEncoded)), "169.254.0.1"sv);
                EXPECT_EQ ((Host{InternetAddress{"fe80::44de:4247:5b76:ddc9"}}.As<String> (Host::ePCTEncoded)), "[fe80::44de:4247:5b76:ddc9]"sv);
                EXPECT_EQ ((Host::Parse ("[fe80::44de:4247:5b76:ddc9]"sv).AsInternetAddress ()), (InternetAddress{"fe80::44de:4247:5b76:ddc9"sv}));
                EXPECT_EQ ((Host{"www.sophists.com"}.As<String> (Host::ePCTEncoded)), "www.sophists.com"sv);
                EXPECT_EQ ((Host{"hello mom"}.As<String> (Host::ePCTEncoded)), "hello%20mom"sv);
                // each UTF-8 byte of a character that is not ASCII is one %xx
                EXPECT_EQ ((Host{u"zo\u00EB"}.As<String> (Host::ePCTEncoded)), "zo%C3%AB"sv); // uppercase: RFC 3986, 2.1
                EXPECT_EQ ((Host::Parse ("zo%c3%ab")), (Host{u"zo\u00EB"}));
                EXPECT_EQ ((Host::Parse ("hello%20mom")), (Host{"hello mom"}));
                {
                    // negative tests - must throw
                    try {
                        (void)Host::Parse ("%%%");
                        EXPECT_TRUE (false); // must throw
                    }
                    catch (const runtime_error&) {
                    }
                    try {
                        (void)Host::Parse (L"%a");
                        EXPECT_TRUE (false); // must throw
                    }
                    catch (const runtime_error&) {
                    }
                    try {
                        (void)Host::Parse (L"%ag");
                        EXPECT_TRUE (false); // must throw
                    }
                    catch (const runtime_error&) {
                    }
                }
            }
            void SimpleURITests_ ()
            {
                using IO::Network::UniformResourceIdentification::SchemeType;
                Debug::TraceContextBumper ctx{"Test1_URI_::Private_::SimpleURITests_"};
                {
                    IO::Network::URI uri = IO::Network::URI::Parse ("http://localhost:1234");
                    EXPECT_TRUE (uri.GetAuthority ()->GetHost ()->AsRegisteredName () == "localhost");
                    EXPECT_TRUE (uri.GetAuthority ()->GetPort () == 1234);
                    EXPECT_TRUE (uri.As<String> () == "http://localhost:1234");
                }
                {
                    IO::Network::URI uri = IO::Network::URI::Parse ("localhost:1234");
                    EXPECT_TRUE (not uri.GetAuthority ().has_value ()); // treated as a scheme
                    EXPECT_TRUE (uri.As<String> () == "localhost:1234");
                }
                {
                    IO::Network::URI uri = IO::Network::URI::Parse ("http://www.ics.uci.edu/pub/ietf/uri/#Related");
                    EXPECT_TRUE (uri.GetAuthority ()->GetHost ()->AsRegisteredName () == "www.ics.uci.edu");
                    DbgTrace ("X={}"_f, uri);
                    EXPECT_EQ (uri.As<String> (), "http://www.ics.uci.edu/pub/ietf/uri/#Related");
                }
                {
                    IO::Network::URI uri = IO::Network::URI::Parse ("/uri/#Related");
                    EXPECT_TRUE (not uri.GetAuthority ().has_value ());
                    EXPECT_EQ (uri.As<String> (), "/uri/#Related");
                }
                {
                    // This behavior appears to meet the needs of my URL::eStroikaPre20a50BackCompatMode tests - so may work for Stroika - just replace its use with URI -- LGP 2019-04-04
                    // AT LEAST CLOSE - I THINK I CAN COME UP WITH CHEATSHEET TO MAP NAMES (like GetRElPath to GetPath () - but does it handle leading slash same?)
                    IO::Network::URI uri = IO::Network::URI::Parse ("dyn:/StyleSheet.css?ThemeName=Cupertino");
                    EXPECT_TRUE (*uri.GetScheme () == SchemeType{"dyn"sv});
                    EXPECT_TRUE (not uri.GetAuthority ().has_value ());
                    EXPECT_TRUE (uri.GetPath () == "/StyleSheet.css");
                    EXPECT_TRUE (uri.GetQuery ()->ComputeQueryString () == "ThemeName=Cupertino");
                    EXPECT_TRUE (uri.GetQuery ()->operator() ("ThemeName") == "Cupertino");
                }
                {
                    IO::Network::URI uri = IO::Network::URI::Parse ("HTTPS://www.MICROSOFT.com/Path");
                    EXPECT_TRUE (uri.Normalize ().As<String> () == "https://www.microsoft.com/Path");
                }
                {
                    URI base{"http://www.sophists.com"};
                    EXPECT_TRUE (base.Combine (URI{"/blag/foo.icon"}).As<String> () == "http://www.sophists.com/blag/foo.icon");
                }
                {
                    URI base{"http://www.sophists.com/"};
                    EXPECT_TRUE (base.Combine (URI{"/blag/foo.icon"}).As<String> () == "http://www.sophists.com/blag/foo.icon");
                }
            }
            void Test_Reference_Resolution_Examples_From_RFC_3986_ ()
            {
                Debug::TraceContextBumper ctx{"Test1_URI_::Private_::Test_Reference_Resolution_Examples_From_RFC_3986_"};
                // tests from https://tools.ietf.org/html/rfc3986#section-5.4
                URI base = URI::Parse ("http://a/b/c/d;p?q");

                // https://tools.ietf.org/html/rfc3986#section-5.4.1
                EXPECT_TRUE (base.Combine (URI::Parse ("g:h")).As<String> () == "g:h");
                EXPECT_TRUE (base.Combine (URI::Parse ("g")).As<String> () == "http://a/b/c/g");
                EXPECT_TRUE (base.Combine (URI::Parse ("./g")).As<String> () == "http://a/b/c/g");
                EXPECT_TRUE (base.Combine (URI::Parse ("/g")).As<String> () == "http://a/g");
                EXPECT_TRUE (base.Combine (URI::Parse ("//g")).As<String> () == "http://g");
                EXPECT_TRUE (base.Combine (URI::Parse ("?y")).As<String> () == "http://a/b/c/d;p?y");
                EXPECT_TRUE (base.Combine (URI::Parse ("g?y")).As<String> () == "http://a/b/c/g?y");
                EXPECT_TRUE (base.Combine (URI::Parse ("#s")).As<String> () == "http://a/b/c/d;p?q#s");
                EXPECT_TRUE (base.Combine (URI::Parse ("g#s")).As<String> () == "http://a/b/c/g#s");
                EXPECT_TRUE (base.Combine (URI::Parse ("g?y#s")).As<String> () == "http://a/b/c/g?y#s");
                EXPECT_TRUE (base.Combine (URI::Parse (";x")).As<String> () == "http://a/b/c/;x");
                EXPECT_TRUE (base.Combine (URI::Parse ("g;x")).As<String> () == "http://a/b/c/g;x");
                EXPECT_TRUE (base.Combine (URI::Parse ("")).As<String> () == "http://a/b/c/d;p?q");
                EXPECT_TRUE (base.Combine (URI::Parse (".")).As<String> () == "http://a/b/c/");
                EXPECT_TRUE (base.Combine (URI::Parse ("./")).As<String> () == "http://a/b/c/");
                EXPECT_TRUE (base.Combine (URI::Parse ("..")).As<String> () == "http://a/b/");
                EXPECT_TRUE (base.Combine (URI::Parse ("../")).As<String> () == "http://a/b/");
                EXPECT_TRUE (base.Combine (URI::Parse ("../g")).As<String> () == "http://a/b/g");
                EXPECT_TRUE (base.Combine (URI::Parse ("../..")).As<String> () == "http://a/");
                EXPECT_TRUE (base.Combine (URI::Parse ("../../")).As<String> () == "http://a/");
                EXPECT_TRUE (base.Combine (URI::Parse ("../../g")).As<String> () == "http://a/g");

                // https://tools.ietf.org/html/rfc3986#section-5.4.2 Abnormal Examples
                EXPECT_TRUE (base.Combine (URI::Parse ("../../../g")).As<String> () == "http://a/g");
                EXPECT_TRUE (base.Combine (URI::Parse ("../../../../g")).As<String> () == "http://a/g");
                EXPECT_TRUE (base.Combine (URI::Parse ("/./g")).As<String> () == "http://a/g");
                EXPECT_TRUE (base.Combine (URI::Parse ("/../g")).As<String> () == "http://a/g");
                EXPECT_TRUE (base.Combine (URI::Parse ("g.")).As<String> () == "http://a/b/c/g.");
                EXPECT_TRUE (base.Combine (URI::Parse (".g")).As<String> () == "http://a/b/c/.g");
                EXPECT_TRUE (base.Combine (URI::Parse ("g..")).As<String> () == "http://a/b/c/g..");
                EXPECT_TRUE (base.Combine (URI::Parse ("..g")).As<String> () == "http://a/b/c/..g");
                EXPECT_TRUE (base.Combine (URI::Parse ("./../g")).As<String> () == "http://a/b/g");
                EXPECT_TRUE (base.Combine (URI::Parse ("./g/.")).As<String> () == "http://a/b/c/g/");
                EXPECT_TRUE (base.Combine (URI::Parse ("g/./h")).As<String> () == "http://a/b/c/g/h");
                EXPECT_TRUE (base.Combine (URI::Parse ("g/../h")).As<String> () == "http://a/b/c/h");
                EXPECT_TRUE (base.Combine (URI::Parse ("g;x=1/./y")).As<String> () == "http://a/b/c/g;x=1/y");
                EXPECT_TRUE (base.Combine (URI::Parse ("g;x=1/../y")).As<String> () == "http://a/b/c/y");
                EXPECT_TRUE (base.Combine (URI::Parse ("g?y/./x")).As<String> () == "http://a/b/c/g?y/./x");
                EXPECT_TRUE (base.Combine (URI::Parse ("g?y/../x")).As<String> () == "http://a/b/c/g?y/../x");
                EXPECT_TRUE (base.Combine (URI::Parse ("g#s/./x")).As<String> () == "http://a/b/c/g#s/./x");
                EXPECT_TRUE (base.Combine (URI::Parse ("g#s/../x")).As<String> () == "http://a/b/c/g#s/../x");
                EXPECT_TRUE (base.Combine (URI::Parse ("http:g")).As<String> () == "http:g"); // strict interpretation "for strict parsers"
            }
            void TestEmptyURI_ ()
            {
                Debug::TraceContextBumper ctx{"TestEmptyURI_"};
                {
                    URI u{};
                    EXPECT_EQ (u.As<String> (), "");
                }
                {
                    URI u{""};
                    EXPECT_EQ (u.As<String> (), "");
                }
                {
                    URI u{" "};
                    EXPECT_EQ (u.As<String> (URI::ePCTEncoded), "%20"); // @todo REVIEW SPEC- urlparse(' ').geturl () produces space, but I think this makes more sense
                    EXPECT_EQ (u.As<String> (URI::ePlainText), " ");
                    EXPECT_EQ (u.GetPath (), " ");
                }
            }
            void TestSamplesFromPythonURLParseDocs_ ()
            {
                Debug::TraceContextBumper ctx{"TestSamplesFromPythonURLParseDocs_"};
                using namespace IO::Network::UniformResourceIdentification;
                {
                    /*
                     *  From https://docs.python.org/2/library/urlparse.html
                     *      from urlparse import urlparse
                     *      o = urlparse('http://www.cwi.nl:80/%7Eguido/Python.html')
                     *      o.scheme
                     *      o.port
                     *      o.geturl ()
                     */
                    auto o = URI{"http://www.cwi.nl:80/%7Eguido/Python.html"};
                    EXPECT_TRUE (o.GetScheme () == SchemeType{"http"});
                    EXPECT_TRUE (o.GetAuthority ()->GetPort () == 80);
                    // NOTE - here python emits '%7Eguido' instead of '~guido'. However, according to
                    // https://tools.ietf.org/html/rfc3986#section-2.3, '~' - %7E - is an unreserved character, and
                    // so Stroika does NOT encode it.
                    EXPECT_TRUE (o.As<string> () == "http://www.cwi.nl:80/~guido/Python.html");
                }
                {
                    /*
                     *  From https://docs.python.org/2/library/urlparse.html
                     *      from urlparse import urlparse
                     *      o = urlparse('//www.cwi.nl:80/%7Eguido/Python.html')
                     *      o.scheme
                     *      o.netloc
                     *      o.path
                     *      o.query
                     *      o.fragment
                     */
                    auto o = URI{"//www.cwi.nl:80/%7Eguido/Python.html"};
                    EXPECT_TRUE (o.GetScheme () == nullopt);
                    EXPECT_TRUE (o.GetAuthority () == Authority::Parse ("www.cwi.nl:80"));
                    EXPECT_TRUE (o.GetPath () == "/~guido/Python.html");
                    EXPECT_TRUE (o.GetQuery () == nullopt);
                    EXPECT_TRUE (o.GetFragment (URI::ePCTEncoded) == nullopt);
                    EXPECT_TRUE (o.As<string> () == "//www.cwi.nl:80/~guido/Python.html");
                }
                {
                    /*
                     *  From https://docs.python.org/2/library/urlparse.html
                     *      from urlparse import urlparse
                     *      o = urlparse('www.cwi.nl/%7Eguido/Python.html')
                     *      o.scheme
                     *      o.netloc
                     *      o.path
                     *      o.query
                     *      o.fragment
                     */
                    auto o = URI{"www.cwi.nl/%7Eguido/Python.html"};
                    EXPECT_TRUE (o.GetScheme () == nullopt);
                    EXPECT_TRUE (o.GetAuthority () == nullopt);
                    EXPECT_TRUE (o.GetPath () == "www.cwi.nl/~guido/Python.html"); // again, differ from python because our getPath returns decoded string
                    EXPECT_TRUE (o.GetQuery () == nullopt);
                    EXPECT_TRUE (o.GetFragment (URI::ePCTEncoded) == nullopt);
                    EXPECT_TRUE (o.As<string> () == "www.cwi.nl/~guido/Python.html"); // again, differ from python because %7E (~) is unreserved character
                }
                {
                    /*
                     *  From https://docs.python.org/2/library/urlparse.html
                     *      from urlparse import urlparse
                     *      o = urlparse('help/Python.html')
                     *      o.scheme
                     *      o.netloc
                     *      o.path
                     *      o.query
                     *      o.fragment
                     */
                    auto o = URI{"help/Python.html"};
                    EXPECT_TRUE (o.GetScheme () == nullopt);
                    EXPECT_TRUE (o.GetAuthority () == nullopt);
                    EXPECT_TRUE (o.GetPath () == "help/Python.html");
                    EXPECT_TRUE (o.GetQuery () == nullopt);
                    EXPECT_TRUE (o.GetFragment (URI::ePCTEncoded) == nullopt);
                    EXPECT_TRUE (o.As<string> () == "help/Python.html");
                }
                {
                    /*
                     *  From https://docs.python.org/2/library/urlparse.html
                     *      from urlparse import urljoin
                     *      urljoin('http://www.cwi.nl/%7Eguido/Python.html', 'FAQ.html')
                     */
                    auto o = URI{"http://www.cwi.nl/%7Eguido/Python.html"}.Combine (URI{"FAQ.html"});
                    EXPECT_TRUE (o.As<string> () == "http://www.cwi.nl/~guido/FAQ.html"); // again, differ from python because %7E (~) is unreserved character
                }
                {
                    /*
                     *  From https://docs.python.org/2/library/urlparse.html
                     *      from urlparse import urljoin
                     *      urljoin('http://www.cwi.nl/%7Eguido/Python.html', '//www.python.org/%7Eguido')
                     */
                    auto o = URI{"http://www.cwi.nl/%7Eguido/Python.html"}.Combine (URI{"//www.python.org/%7Eguido"});
                    EXPECT_TRUE (o.As<string> () == "http://www.python.org/~guido"); // again, differ from python because %7E (~) is unreserved character
                }
            }
            void Test_PatternUsedInHealthFrame_ ()
            {
                Debug::TraceContextBumper ctx{"Test_PatternUsedInHealthFrame_"};
                using namespace IO::Network::UniformResourceIdentification;
                {
                    auto o = URI{"dyn:/Reminders/Home.htm"};
                    EXPECT_TRUE (o.GetScheme () == SchemeType{"dyn"});
                    EXPECT_TRUE (o.GetPath () == "/Reminders/Home.htm");
                }
                {
                    auto o = URI{"dyn:/StyleSheet.css?ThemeName=Cupertino"};
                    EXPECT_TRUE (o.GetScheme () == SchemeType{"dyn"});
                    EXPECT_TRUE (o.GetPath () == "/StyleSheet.css");
                    EXPECT_TRUE ((*o.GetQuery<Query> ()) ("ThemeName") == "Cupertino");
                }
            }
            void Test_RegressionDueToBugInCompareURIsC20Spaceship_ ()
            {
                Debug::TraceContextBumper ctx{"Test_RegressionDueToBugInCompareURIsC20Spaceship_"};
                URI                       fred = URI{"http://abc.com/bar"};
                if (fred) {
                    // make sure operator bool working
                }
                else {
                    EXPECT_TRUE (false);
                }
                for (URI u : {URI{"http://httpbin.org/get"}, URI{"http://www.google.com"}, fred, URI{"http://www.cnn.com"}}) {
                    auto schemeAndAuthority = fred.GetSchemeAndAuthority ();
                    URI  fURL_              = u;
                    URI  newURL             = u;
                    newURL.SetScheme (schemeAndAuthority.GetScheme ());
                    newURL.SetAuthority (schemeAndAuthority.GetAuthority ());
                    auto b1 = (fURL_ == newURL);
                    auto b2 = (fURL_ < newURL);
                    auto b3 = (fURL_ > newURL);
                    auto b4 = (fURL_ != newURL);
                    EXPECT_TRUE (b1 != b4);
                    EXPECT_TRUE (b2 != b3 or b1);
                }
            }
            void Test_UPNPBadURIIPv6_ ()
            {
                // Test case for fix: https://github.com/SophistSolutions/Stroika/issues/1089 (STK-957)
                {
                    using namespace IO::Network::UniformResourceIdentification;
                    // Sub-problem where original bug lies
                    try {
                        optional<Authority> authority = Authority::Parse ("[fe80::354f:9016:fed2:8b9b]:2869"sv);
                        EXPECT_TRUE (authority->GetPort () == 2869);
                        EXPECT_TRUE (authority->GetHost () == InternetAddress{"fe80::354f:9016:fed2:8b9b"sv});
                    }
                    catch (...) {
                        EXPECT_TRUE (false); // not reached - valid parse
                    }
                }
                try {
                    auto uri = URI::Parse ("http://[fe80::354f:9016:fed2:8b9b]:2869/upnphost/udhisapi.dll?content=uuid:4becec11-428e-46e0-801b-9b293cf1d2c7"sv);
                    EXPECT_TRUE (uri.GetAuthority ()->GetPort () == 2869);
                    EXPECT_TRUE (uri.GetAuthority ()->GetHost () == InternetAddress{"fe80::354f:9016:fed2:8b9b"sv});
                    EXPECT_TRUE (uri.GetAbsPath () == "/upnphost/udhisapi.dll"sv);
                }
                catch (...) {
                    EXPECT_TRUE (false); // not reached - valid parse
                }
                try {
                    auto uri = URI::Parse ("http://[fe80::354f:9016:fed2:8b9b"sv);
                    EXPECT_TRUE (false); // not reached - invalid URL
                }
                catch (...) {
                    // GOOD - sb exception
                }
            }
            void Test_SetScheme_ ()
            {
                URI u;
                u.SetScheme (URI::SchemeType{"http"});
            }
            void Test_roundtrip_IPV6NumericHostname_ ()
            {
                String v                 = "http://[::1]:{}/"_f(9080);
                URI    ShowAsExternalURI = v;
                EXPECT_EQ (ShowAsExternalURI.As<String> (), "http://[::1]:9080/");
            }
            void TestNotPCTEncodingColonOnURLPath_ ()
            {
                // From https://www.ietf.org/rfc/rfc2396.txt pchar         = unreserved | escaped | ":" | "@" | "&" | "=" | "+" | "$" | ","
                {
                    // uri='https://generativelanguage.googleapis.com/v1/models/gemini-pro:generateContent'
                    URI u{"https://generativelanguage.googleapis.com/v1/models/gemini-pro:generateContent"sv};
                    EXPECT_EQ (u.GetAuthorityRelativeResource (), "/v1/models/gemini-pro:generateContent"sv); // Don't PCT-encode the :
                }
                {
                    URI u{"https://generativelanguage.googleapis.com/v1/models/gemini-pro&generateContent"sv};
                    EXPECT_EQ (u.GetAuthorityRelativeResource (), "/v1/models/gemini-pro&generateContent"sv); // &
                }
                {
                    URI u{"https://generativelanguage.googleapis.com/v1/models/gemini-pro+generateContent"sv};
                    EXPECT_EQ (u.GetAuthorityRelativeResource (), "/v1/models/gemini-pro+generateContent"sv); // +
                }
                {
                    URI u{"https://generativelanguage.googleapis.com/v1/models/gemini-pro$generateContent"sv};
                    EXPECT_EQ (u.GetAuthorityRelativeResource (), "/v1/models/gemini-pro$generateContent"sv); // $
                }
            }
        }
    }
}

GTEST_TEST (Foundation_IO_Network, Test1_URI_)
{
    Debug::TraceContextBumper ctx{"Test1_URI_::DoTests"};
    using namespace Test1_URI_;
    Private_::TestHostParsing_ ();
    Private_::SimpleURITests_ ();
    Private_::Test_Reference_Resolution_Examples_From_RFC_3986_ ();
    Private_::TestEmptyURI_ ();
    Private_::TestSamplesFromPythonURLParseDocs_ ();
    Private_::Test_PatternUsedInHealthFrame_ ();
    Private_::Test_RegressionDueToBugInCompareURIsC20Spaceship_ ();
    Private_::Test_UPNPBadURIIPv6_ ();
    Private_::Test_SetScheme_ ();
    Private_::Test_roundtrip_IPV6NumericHostname_ ();
    Private_::TestNotPCTEncodingColonOnURLPath_ ();
}

/*
 *  PCTDecode2String (const String&) decodes text that is not all ASCII too (e.g. an IRI, or what Qt's QUrl writes, which
 *  percent-encodes only what a URL reserves): its other characters pass through as they are, and each %XX is one byte of
 *  the UTF-8 text.
 */
GTEST_TEST (Foundation_IO_Network, PCTDecode2String_NonASCII_)
{
    using namespace IO::Network::UniformResourceIdentification;
    EXPECT_EQ (PCTDecode2String (String{"Tom%20%26%20Jerry"sv}), "Tom & Jerry"sv);
    EXPECT_EQ (PCTDecode2String (String{u"C:/\u03A9photos/Tom %26 Jerry"}), String{u"C:/\u03A9photos/Tom & Jerry"});
    EXPECT_EQ (PCTDecode2String (String{u"\u03A9%c3%ab"}), String{u"\u03A9\u00EB"});
    EXPECT_EQ (PCTDecode2String (u8string{u8"\u03A9%c3%ab"}), String{u"\u03A9\u00EB"}); // the u8string overload agrees
}

/*
 *  A host name made from a String holds the text it spells, a character that is not ASCII (e.g. in an IRI) included
 */
GTEST_TEST (Foundation_IO_Network, Host_Parse_NonASCII_)
{
    using namespace IO::Network::UniformResourceIdentification;
    EXPECT_EQ (Host::Parse (String{"example.com"sv}).AsRegisteredName (), "example.com"sv); // ASCII unchanged
    EXPECT_EQ (Host::Parse (String{u"\u00F6lbaum.de"}).AsRegisteredName (), String{u"\u00F6lbaum.de"});
    EXPECT_EQ (Host::Parse (String{"%C3%B6lbaum.de"sv}).AsRegisteredName (), String{u"\u00F6lbaum.de"}); // its %-encoded form agrees
}

/*
 *  A Query made from a String holds the text it spells, a character that is not ASCII included; the u8string overload agrees
 */
GTEST_TEST (Foundation_IO_Network, Query_NonASCII_)
{
    using namespace IO::Network::UniformResourceIdentification;
    EXPECT_EQ (Query{String{"k=v&a=b"sv}}.Lookup ("k"sv), "v"sv); // ASCII unchanged
    EXPECT_EQ (Query{String{u"k=\u03A9%c3%ab&a=b"}}.Lookup ("k"sv), String{u"\u03A9\u00EB"});
    EXPECT_EQ (Query{u8string{u8"k=\u03A9%c3%ab&a=b"}}.Lookup ("k"sv), String{u"\u03A9\u00EB"});
}

/*
 *  URI::ToString masks what is likely secret by default - the password in its user info, its query's and fragment's values -
 *  and shows it all given eShowSensitiveData, through what holds a URI too (Characters::SensitiveData)
 */
GTEST_TEST (Foundation_IO_Network, URI_ToStringMasksSecrets_)
{
    using Characters::eShowSensitiveData;
    URI u{"http://user:password@host:8080/p?apiKey=k&page=2#f"};
    EXPECT_EQ (u.ToString (), "http://user:*@host:8080/p?apiKey=*&page=*#*");
    EXPECT_EQ (Characters::ToString (u), u.ToString ());
    EXPECT_EQ (u.ToString (eShowSensitiveData), "http://user:password@host:8080/p?apiKey=k&page=2#f");
    EXPECT_EQ (URI{"http://user@host/"}.ToString (), "http://user@host/"); // a user name alone is no secret
    EXPECT_EQ (URI{"http://host/p?flag"}.ToString (), "http://host/p?*");
    EXPECT_EQ (u.GetAuthority ()->GetUserInfo ()->ToString (), "user:*");
    EXPECT_EQ (u.GetAuthority ()->GetUserInfo ()->ToString (eShowSensitiveData), "user:password");
    URI::Query q{"apiKey=k&page=2"sv};
    EXPECT_TRUE (q.ToString ().Contains ("{apiKey: *}"sv)) << q.ToString ();
    EXPECT_TRUE (q.ToString (eShowSensitiveData).Contains ("{apiKey: k}"sv)) << q.ToString (eShowSensitiveData);
    URI::Query repeated{"key=k1&key=k2"sv};
    EXPECT_FALSE (repeated.ToString ().Contains ("k1"sv) or repeated.ToString ().Contains ("k2"sv)) << repeated.ToString ();
    EXPECT_TRUE (repeated.ToString (eShowSensitiveData).Contains ("k1"sv) and repeated.ToString (eShowSensitiveData).Contains ("k2"sv));
    EXPECT_FALSE (Characters::ToString (Containers::Sequence<URI>{u}).Contains ("password"sv));
    EXPECT_TRUE (Characters::ToString (Containers::Sequence<URI>{u}, eShowSensitiveData).Contains ("password"sv));
    EXPECT_TRUE (Characters::ToString (optional<URI>{u}, eShowSensitiveData).Contains ("password"sv));
}

/*
 *  A Query keeps its fields in order, so editing one - SetField, RemoveFieldIfAny - changes the query string only there (a
 *  signed URL, or a cache keyed by URL, depends on it); in another order, the query is not equal
 */
GTEST_TEST (Foundation_IO_Network, URI_QueryKeepsFieldOrder_)
{
    URI        u{"http://host/p?q=stroika&page=2&sort=desc&lang=en&id=42&format=json&debug=0&utm_source=mail"};
    URI::Query q = *u.GetQuery ();
    EXPECT_EQ (q.ComputeQueryString (), "q=stroika&page=2&sort=desc&lang=en&id=42&format=json&debug=0&utm_source=mail"sv);
    q.SetField ("page"sv, "3"sv); // keeps its place
    q.RemoveFieldIfAny ("debug"sv);
    q.SetField ("token"sv, "abc"sv); // a new field goes last
    u.SetQuery (q);
    EXPECT_EQ (u.As<String> (), "http://host/p?q=stroika&page=3&sort=desc&lang=en&id=42&format=json&utm_source=mail&token=abc"sv);
    const URI::Query kAB_{"a=1&b=2"sv};
    const URI::Query kBA_{"b=2&a=1"sv};
    EXPECT_NE (kAB_, kBA_);
    // compared as Mappings, their order does not count
    EXPECT_EQ ((Containers::Mapping<String, String>{kAB_.GetFields ()}), (Containers::Mapping<String, String>{kBA_.GetFields ()}));
}

/*
 *  A name may be repeated in a query, as a form with several values for one name sends it: each value is kept, in its place
 */
GTEST_TEST (Foundation_IO_Network, URI_QueryKeepsRepeatedNames_)
{
    const URI        u{"http://host/p?tag=a&q=x&tag=b%26&tag=c&flag"};
    const URI::Query q = *u.GetQuery ();
    EXPECT_EQ (q.ComputeQueryString (), "tag=a&q=x&tag=b%26&tag=c&flag="sv);
    EXPECT_EQ (u.LookupQueryArg ("tag"sv), "a"sv); // the first
    EXPECT_EQ (q.Lookup ("tag"sv), "a"sv);
    EXPECT_EQ (q ("tag"sv), "a"sv);
    EXPECT_EQ (q (u8string{u8"tag"}), "a"sv);
    EXPECT_TRUE (q.HasField ("tag"sv));
    EXPECT_EQ (q.Lookup ("none"sv), nullopt);
    EXPECT_EQ (q ("none"sv), ""sv);
    EXPECT_FALSE (q.HasField ("none"sv));
    URI copy{"http://host/p"};
    copy.SetQuery (q);
    EXPECT_EQ (copy.As<String> (), "http://host/p?tag=a&q=x&tag=b%26&tag=c&flag="sv);
    EXPECT_EQ (copy, u);
}

/*
 *  LookupAll gives each value of a repeated name, in order; AddField adds one more, SetField leaves one, and RemoveFieldIfAny none
 */
GTEST_TEST (Foundation_IO_Network, URI_QueryEditsRepeatedNames_)
{
    const URI::Query kOriginal_{"tag=a&q=x&tag=b&page=2&tag=c"sv};
    auto             edited = [&] (const function<void (URI::Query&)>& edit) {
        URI::Query q = kOriginal_;
        edit (q);
        return q.ComputeQueryString ();
    };
    EXPECT_EQ (kOriginal_.LookupAll ("tag"sv).As<vector<String>> (), (vector<String>{"a", "b", "c"}));
    EXPECT_EQ (kOriginal_.LookupAll ("q"sv).As<vector<String>> (), (vector<String>{"x"}));
    EXPECT_TRUE (kOriginal_.LookupAll ("none"sv).empty ());
    EXPECT_EQ (kOriginal_.GetFields ().Keys ().As<vector<String>> (), (vector<String>{"tag", "q", "tag", "page", "tag"}));
    EXPECT_EQ (kOriginal_.GetFields ().MappedValues ().As<vector<String>> (), (vector<String>{"a", "x", "b", "2", "c"}));

    EXPECT_EQ (edited ([] (URI::Query& q) { q.AddField ("tag"sv, "d"sv); }), "tag=a&q=x&tag=b&page=2&tag=c&tag=d"sv);
    EXPECT_EQ (edited ([] (URI::Query& q) { q.AddField ("tag"sv, "a"sv); }), "tag=a&q=x&tag=b&page=2&tag=c&tag=a"sv); // a value already there too
    EXPECT_EQ (edited ([] (URI::Query& q) { q.AddField ("new"sv, "1"sv); }), "tag=a&q=x&tag=b&page=2&tag=c&new=1"sv);
    EXPECT_EQ (edited ([] (URI::Query& q) { q.SetField ("tag"sv, "d&"sv); }), "tag=d%26&q=x&page=2"sv);
    EXPECT_EQ (edited ([] (URI::Query& q) { q.SetField ("q"sv, "y"sv); }), "tag=a&q=y&tag=b&page=2&tag=c"sv);
    EXPECT_EQ (edited ([] (URI::Query& q) { q.SetField ("new"sv, "1"sv); }), "tag=a&q=x&tag=b&page=2&tag=c&new=1"sv);
    {
        URI::Query q{"b=1&a=1&a=2&a=3"sv}; // the ones to remove: side by side, and last
        q.SetField ("a"sv, "4"sv);
        EXPECT_EQ (q.ComputeQueryString (), "b=1&a=4"sv);
        EXPECT_EQ (q.LookupAll ("a"sv).As<vector<String>> (), (vector<String>{"4"}));
    }
    EXPECT_EQ (edited ([] (URI::Query& q) { q.RemoveFieldIfAny ("tag"sv); }), "q=x&page=2"sv);
    EXPECT_EQ (edited ([] (URI::Query& q) { q.RemoveFieldIfAny (u8string{u8"tag"}); }), "q=x&page=2"sv);
    EXPECT_EQ (edited ([] (URI::Query& q) { q.RemoveFieldIfAny ("none"sv); }), kOriginal_.ComputeQueryString ());
    EXPECT_EQ (kOriginal_.ComputeQueryString (), "tag=a&q=x&tag=b&page=2&tag=c"sv); // a copy edited leaves the original

    // the deprecated GetMap () still gives each name once: its last value, in its first place
    DISABLE_COMPILER_GCC_WARNING_START ("GCC diagnostic ignored \"-Wdeprecated-declarations\"");
    DISABLE_COMPILER_CLANG_WARNING_START ("clang diagnostic ignored \"-Wdeprecated-declarations\"");
    DISABLE_COMPILER_MSC_WARNING_START (4996);
    EXPECT_EQ (kOriginal_.GetMap ().Keys ().As<vector<String>> (), (vector<String>{"tag", "q", "page"}));
    EXPECT_EQ (kOriginal_.GetMap ().MappedValues ().As<vector<String>> (), (vector<String>{"c", "x", "2"}));
    DISABLE_COMPILER_MSC_WARNING_END (4996);
    DISABLE_COMPILER_CLANG_WARNING_END ("clang diagnostic ignored \"-Wdeprecated-declarations\"");
    DISABLE_COMPILER_GCC_WARNING_END ("GCC diagnostic ignored \"-Wdeprecated-declarations\"");
}

/*
 *  A Query's fields come from a container of names and values, and go back to one: a SequencedAssociation keeps all of them, in
 *  order; a Mapping has one value for each name, the last
 */
GTEST_TEST (Foundation_IO_Network, URI_QueryFromAndToContainers_)
{
    using Containers::Mapping;
    using Containers::SequencedAssociation;
    using Containers::SequencedMapping;
    using Fields_ = SequencedAssociation<String, String>;

    const Fields_    kFields_{{"tag", "a"}, {"page", "2"}, {"tag", "b&c"}};
    const URI::Query kFromFields_{kFields_};
    EXPECT_EQ (kFromFields_.ComputeQueryString (), "tag=a&page=2&tag=b%26c"sv);
    EXPECT_TRUE (kFromFields_.GetFields ().SequentialEquals (kFields_));

    // given as they are: what looks percent-encoded is not decoded
    EXPECT_EQ ((URI::Query{Fields_{{"x", "%41 +"}}}.Lookup ("x"sv)), "%41 +"sv);

    const Mapping<String, String> kMapping_{{"name", "Joe"}, {"x", "a&b"}};
    const URI::Query              fromMapping{kMapping_};
    EXPECT_EQ (fromMapping.Lookup ("x"sv), "a&b"sv);
    EXPECT_EQ ((Mapping<String, String>{fromMapping.GetFields ()}), kMapping_);
    EXPECT_EQ ((URI::Query{SequencedMapping<String, String>{{"b", "1"}, {"a", "2"}}}.ComputeQueryString ()), "b=1&a=2"sv);
    EXPECT_EQ (URI::Query{Fields_{}}, URI::Query{""sv});

    const Mapping<String, String> kLast_{kFromFields_.GetFields ()};
    EXPECT_EQ (kLast_, (Mapping<String, String>{{"page", "2"}, {"tag", "b&c"}}));

    // names are case sensitive, but for a Mapping with a comparer that says otherwise
    const URI::Query kCased_{"Tag=a"sv};
    EXPECT_EQ (kCased_.Lookup ("tag"sv), nullopt);
    EXPECT_EQ ((Mapping<String, String>{String::EqualsComparer{Characters::eCaseInsensitive}, kCased_.GetFields ()}.Lookup ("tag"sv)), "a"sv);

    URI u{"http://host/p"sv};
    u.SetQuery (URI::Query{kFields_});
    EXPECT_EQ (u.As<String> (), "http://host/p?tag=a&page=2&tag=b%26c"sv);
}

/*
 *  Queries with the same names and values, in the same order, are equal, however they were encoded; and <=> orders the rest
 *  consistently: equivalent exactly where == says equal, and sorting by it works
 */
GTEST_TEST (Foundation_IO_Network, URI_QueryCompare_)
{
    struct Case {
        Case (const char* text, int same)
            : fText{text}
            , fSame{same}
            , fQuery{String{text}}
            , fURI{"http://host/p?"s + text}
        {
        }
        string     fText;
        int        fSame; // equal exactly where this is
        URI::Query fQuery;
        URI        fURI;
    };
    const vector<Case> kCases_{{"a=2", 1},      {"a=1&a=2", 2},      {"a=2&a=1", 3},      {"a=1", 4},          {"%61=%31", 4},
                               {"a=1&a=1", 5},  {"a=1&a=1&a=2", 6},  {"a=1&a=2&a=1", 7},  {"a=1&a=2&a=2", 8},  {"a=1&b=2", 9},
                               {"b=2&a=1", 10}, {"a=1&b=2&a=3", 11}, {"b=2&a=3&a=1", 12}, {"a=3&b=1&a=2", 13}, {"a", 14},
                               {"a=", 14},      {"A=1", 15},         {"b=1", 16},         {"a=1&b", 17},       {"a=b&c=d", 18},
                               {"a=d&c=b", 19}};
    for (auto li = kCases_.begin (); li != kCases_.end (); ++li) {
        for (auto ri = li; ri != kCases_.end (); ++ri) {
            const Case& l      = *li;
            const Case& r      = *ri;
            const bool  kSame_ = l.fSame == r.fSame;
            EXPECT_EQ (l.fQuery == r.fQuery, kSame_) << l.fText << ", " << r.fText;
            const strong_ordering cmp = l.fQuery <=> r.fQuery;
            EXPECT_EQ (cmp == strong_ordering::equal, kSame_) << l.fText << ", " << r.fText;
            EXPECT_EQ (cmp == strong_ordering::less, (r.fQuery <=> l.fQuery) == strong_ordering::greater) << l.fText << ", " << r.fText;
            EXPECT_EQ (l.fURI == r.fURI, kSame_) << l.fText << ", " << r.fText;
        }
    }
    vector<Case> sorted = kCases_;
    sort (sorted.begin (), sorted.end (), [] (const Case& l, const Case& r) { return l.fQuery < r.fQuery; });
    for (size_t i = 0; i < sorted.size (); ++i) {
        for (size_t j = i; j < sorted.size (); ++j) {
            EXPECT_FALSE (sorted[j].fQuery < sorted[i].fQuery) << sorted[i].fText << ", " << sorted[j].fText;
        }
    }
    EXPECT_TRUE (URI::Query{""sv} == URI::Query{"&&"sv});
    EXPECT_TRUE (URI::Query{""sv} < URI::Query{"a"sv});
}

/*
 *  A '%' that begins no %XX is itself in a query, as in the URL standard: so a URI with one, which a client may send, can be
 *  compared, and its query read, without throwing. In a path, or a host, one is refused as the URI is parsed.
 */
GTEST_TEST (Foundation_IO_Network, URI_QueryPercentThatBeginsNoEscape_)
{
    for (const auto& [encoded, decoded] : initializer_list<pair<const char*, const char*>>{
             {"%zz", "%zz"},
             {"%%41", "%A"},
             {"%4", "%4"},
             {"%4g", "%4g"},
             {"%g4", "%g4"},
             {"%", "%"},
             {"%%", "%%"},
             {"100%+sure", "100% sure"},
             {"%2541", "%41"}, // decoded once
             {"%41%", "A%"},
         }) {
        const URI u{"http://host/p?x="s + encoded + "&" + encoded + "=y"}; // in a value, and in a name
        EXPECT_EQ (u.LookupQueryArg ("x"sv), String{decoded});
        EXPECT_EQ (u.LookupQueryArg (String{decoded}), "y"sv);
        EXPECT_EQ (u, u);
        EXPECT_EQ (URI{u.As<string> ()}, u); // written, its '%' is %25
    }
    for (const char* bad : {"http://host/%zz", "http://host/100%", "http://host/%4", "http://ho%st/", "http://host%/", "http://user%@host/"}) {
        EXPECT_THROW (URI{bad}, runtime_error) << bad;
    }
}

/*
 *  A Query's field names are decoded as its values are ('+' a space, %XX a byte), and a field with no '=' (?flag) is there,
 *  with the empty value - so a query read and written back keeps them
 */
GTEST_TEST (Foundation_IO_Network, URI_QueryDecodesNamesAndKeepsFieldsWithoutValues_)
{
    URI::Query q{"a%20b=1&flag&c+d=2&&e=%41"sv};
    EXPECT_EQ (q ("a b"sv), "1"sv);
    EXPECT_TRUE (q.HasField ("flag"sv));
    EXPECT_EQ (q ("flag"sv), ""sv);
    EXPECT_EQ (q ("c d"sv), "2"sv);
    EXPECT_EQ (q ("e"sv), "A"sv);
    EXPECT_EQ (q.GetFields ().size (), 4u); // "&&": no field between
    EXPECT_EQ (q.ComputeQueryString (), "a+b=1&flag=&c+d=2&e=A"sv);
}

/*
 *  A URI's percent-encoded text is the text it was parsed from: each %XX of its path, query and fragment is there, neither
 *  decoded nor encoded a second time (RFC 3986, 2.4) - so parsing it again gives an equal URI
 */
GTEST_TEST (Foundation_IO_Network, URI_EncodedRoundTrip_)
{
    for (const char* text : {
             "https://example.com/a%20page?name=%C3%A9&x=a%26b#s%20t",
             "http://user%40example.com:p%2Fw@example.com:8080/a%3Fb%23c/100%25/caf%C3%A9/%5Bd%5D",
             "http://example.com/p?a%26b=c%3Dd&e=f+g%2Bh&i=100%25&j=%c3%a9&k",
             "http://example.com/p?next=https%3A%2F%2Fexample.org%2F%3Fq%3D1%23f",
             "http://example.com/p#a%23b%25?c/d=%C3%A9",
             "http://example.com/",
             "http://example.com",
             "/a%20page?x=%20",
             "mailto:John.Doe@example.com",
         }) {
        URI u{text};
        EXPECT_EQ (u.As<string> (URI::ePCTEncoded), text);
        EXPECT_EQ (u.As<string> (), text); // the default
        EXPECT_EQ (u.As<String> (URI::ePCTEncoded), String{text});
        EXPECT_EQ (u.As<String> (), String{text}); // for a String too
        EXPECT_EQ (URI{u.As<string> ()}, u);
    }
    // and what each part says
    URI u{"https://example.com/a%20page?name=%C3%A9&x=a%26b&y=c%3Dd+e%2Bf#s%20t"};
    EXPECT_EQ (u.GetPath (), "/a page"sv);
    EXPECT_EQ (u.LookupQueryArg ("name"sv), String{u"\u00E9"});
    EXPECT_EQ (u.LookupQueryArg ("x"sv), "a&b"sv);
    EXPECT_EQ (u.LookupQueryArg ("y"sv), "c=d e+f"sv);
    EXPECT_EQ (u.GetQuery ()->ComputeQueryString (), "name=%C3%A9&x=a%26b&y=c%3Dd+e%2Bf"sv); // percent-encoded
    EXPECT_EQ (u.GetFragment (URI::ePCTEncoded), "s%20t"sv);
    EXPECT_EQ (u.GetFragment (URI::ePlainText), "s t"sv);
    // what an HTTP request line has: no scheme, authority or fragment
    EXPECT_EQ (u.GetAuthorityRelativeResource (), "/a%20page?name=%C3%A9&x=a%26b&y=c%3Dd+e%2Bf"sv);
    EXPECT_EQ (u.GetAuthorityRelativeResource<string> (), "/a%20page?name=%C3%A9&x=a%26b&y=c%3Dd+e%2Bf");
    EXPECT_EQ (u.GetAuthorityRelativeResource<URI> ().As<string> (), "/a%20page?name=%C3%A9&x=a%26b&y=c%3Dd+e%2Bf");
    // Combine and Normalize keep it
    EXPECT_EQ (URI{"https://example.com/x/y"}.Combine (URI{"../a%20page?x=a%26b#s%20t"}).As<string> (),
               "https://example.com/a%20page?x=a%26b#s%20t");
    EXPECT_EQ (URI{"HTTPS://EXAMPLE.com/./a%20page?x=a%26b#s%20t"}.Normalize ().As<string> (),
               "https://example.com/a%20page?x=a%26b#s%20t");
    // no query, and an empty one, which reads as none
    EXPECT_EQ (URI{"http://example.com/p"}.GetQuery (), nullopt);
    EXPECT_EQ (URI{"http://example.com/p?"}, URI{"http://example.com/p"});
    EXPECT_EQ (URI{"http://example.com/p?"}.As<string> (), "http://example.com/p");
}

/*
 *  A URI built from its parts takes its path decoded, and its query and fragment percent-encoded - and encodes in those two only
 *  what may not appear there: a '%' that begins no %XX, a space, a '#', a character that is not ASCII
 */
GTEST_TEST (Foundation_IO_Network, URI_EncodedFromParts_)
{
    const URI::Authority kHost_{URI::Host{"example.com"sv}};
    URI                  u{"http"sv, kHost_, "/100% of a?b#c%20"sv, String{u"x=100%&y=a b&z=50%25&w=\u00E9#%4&v=%zz"}, "s t#100%25%"sv};
    EXPECT_EQ (u.As<string> (),
               "http://example.com/100%25%20of%20a%3Fb%23c%2520?x=100%25&y=a%20b&z=50%25&w=%C3%A9%23%254&v=%25zz#s%20t%23100%25%25");
    URI back{u.As<string> ()};
    EXPECT_EQ (back.As<string> (), u.As<string> ());
    EXPECT_EQ (back.GetPath (), "/100% of a?b#c%20"sv);
    EXPECT_EQ (back.LookupQueryArg ("x"sv), "100%"sv);
    EXPECT_EQ (back.LookupQueryArg ("y"sv), "a b"sv);
    EXPECT_EQ (back.LookupQueryArg ("z"sv), "50%"sv);
    EXPECT_EQ (back.LookupQueryArg ("w"sv), String{u"\u00E9#%4"});
    EXPECT_EQ (back.LookupQueryArg ("v"sv), "%zz"sv);
    // the setters take what the accessors return
    URI viaSetters{"http"sv, kHost_};
    viaSetters.SetPath (back.GetPath ());
    viaSetters.SetQuery (back.GetQuery ());
    for (auto form : {URI::ePCTEncoded, URI::ePlainText}) {
        viaSetters.SetFragment (back.GetFragment (form), form);
        EXPECT_EQ (viaSetters, back);
        EXPECT_EQ (URI{viaSetters.As<string> ()}, back);
    }
    viaSetters.SetQuery (nullopt);
    EXPECT_EQ (viaSetters.GetQuery (), nullopt);
    // a fragment's text means different things in the two forms
    URI f{"http://example.com/p"sv};
    f.SetFragment ("section 2 #1 100%25"sv, URI::ePlainText);
    EXPECT_EQ (f.As<string> (), "http://example.com/p#section%202%20%231%20100%2525");
    EXPECT_EQ (f.GetFragment (URI::ePlainText), "section 2 #1 100%25"sv);
    f.SetFragment ("state=a%26b&x=1"sv, URI::ePCTEncoded);
    EXPECT_EQ (f.As<string> (), "http://example.com/p#state=a%26b&x=1");
    EXPECT_EQ (f.GetFragment (URI::ePCTEncoded), "state=a%26b&x=1"sv);
    EXPECT_EQ (f.GetFragment (URI::ePlainText), "state=a&b&x=1"sv);
    f.SetFragment (nullopt, URI::ePlainText);
    EXPECT_EQ (f.GetFragment (URI::ePlainText), nullopt);
    // a Query encodes its fields itself: whatever they hold comes back
    URI::Query q{"lang=en"sv};
    q.AddField ("a&b"sv, String{u"c=d&e+f 100% %41 \u00E9"});
    URI fromQuery{"http"sv, kHost_, "/p"sv};
    fromQuery.SetQuery (q);
    EXPECT_EQ (fromQuery.As<string> (), "http://example.com/p?" + q.ComputeQueryString ().AsASCII ());
    EXPECT_EQ (URI{fromQuery.As<string> ()}, fromQuery);
    EXPECT_EQ (URI{fromQuery.As<string> ()}.LookupQueryArg ("a&b"sv), String{u"c=d&e+f 100% %41 \u00E9"});
}

/*
 *  A URI's text with its path and host decoded - As<String> (ePlainText) - may hold any character. It is given only if asked for:
 *  a URI's text, and an Authority's, is percent-encoded by default, as a String or a string
 */
GTEST_TEST (Foundation_IO_Network, URI_DecodedText_)
{
    URI u{"http://caf%C3%A9.example.com/caf%C3%A9%20menu?q=%C3%A9#%C3%A9"};
    EXPECT_EQ (u.As<String> (URI::ePlainText), String{u"http://caf\u00E9.example.com/caf\u00E9 menu?q=%C3%A9#%C3%A9"});
    EXPECT_EQ (u.As<String> (), "http://caf%C3%A9.example.com/caf%C3%A9%20menu?q=%C3%A9#%C3%A9"sv);
    const URI::Authority authority{URI::Host{String{u"caf\u00E9"}}, PortType{80}, UniformResourceIdentification::UserInfo{String{u"jos\u00E9"}}};
    EXPECT_EQ (authority.As<String> (), "jos%C3%A9@caf%C3%A9:80"sv);
    EXPECT_EQ (authority.As<string> (), "jos%C3%A9@caf%C3%A9:80");
    EXPECT_EQ (authority.As<String> (URI::ePlainText), String{u"jos\u00E9@caf\u00E9:80"});
    // a Host's and a UserInfo's text: percent-encoded for Parse (), decoded for the constructor
    auto bothForms = [] (const auto& part, const String& decoded, const string& encoded) {
        using PART = remove_cvref_t<decltype (part)>;
        EXPECT_EQ (part.template As<String> (URI::ePlainText), decoded);
        EXPECT_EQ (part.template As<String> (URI::ePCTEncoded), String{encoded});
        EXPECT_EQ (part.template As<string> (URI::ePCTEncoded), encoded);
        EXPECT_EQ (PART{part.template As<String> (URI::ePlainText)}, part);
        EXPECT_EQ (PART::Parse (part.template As<String> (URI::ePCTEncoded)), part);
    };
    bothForms (*authority.GetHost (), String{u"caf\u00E9"}, "caf%C3%A9");
    bothForms (*authority.GetUserInfo (), String{u"jos\u00E9"}, "jos%C3%A9");
    EXPECT_EQ (hash<URI>{}(URI{u.As<string> ()}), hash<URI>{}(u));
}

GTEST_TEST (Foundation_IO_Network, Test2_InternetAddress_)
{
    Debug::TraceContextBumper trcCtx{"Test2_InternetAddress_"};
    {
        EXPECT_TRUE ((InternetAddress{169, 254, 0, 1}).As<String> () == "169.254.0.1");
        EXPECT_TRUE ((InternetAddress{1, 2, 3, 4}).As<String> () == "1.2.3.4");
        EXPECT_TRUE ((InternetAddress{"1.2.3.4"}).As<String> () == "1.2.3.4");
        EXPECT_TRUE ((InternetAddress{"1.2.3.4"}).As<String> () == "1.2.3.4");
    }
    {
        EXPECT_TRUE ((InternetAddress{1, 2, 3, 4}.As<array<uint8_t, 4>> ()[0] == 1));
        EXPECT_TRUE ((InternetAddress{1, 2, 3, 4}.As<array<uint8_t, 4>> ()[2] == 3));
    }
    {
        // a bare integer is no address (an interface index, say), so it never converts to one silently
        static_assert (not convertible_to<uint32_t, InternetAddress>);
        static_assert (constructible_from<InternetAddress, IO::Network::in_addr_t>);
        EXPECT_EQ (InternetAddress{IO::Network::in_addr_t{0}}, V4::kAddrAny);
    }
    {
        auto testRoundtrip = [] (const String& s) {
            InternetAddress iaddr1{s};
            InternetAddress iaddr2{s.As<wstring> ()};
            InternetAddress iaddr3{s.AsASCII ()};
            EXPECT_TRUE (iaddr1 == iaddr2);
            EXPECT_TRUE (iaddr2 == iaddr3);
            EXPECT_TRUE (iaddr1.As<String> () == s);
            EXPECT_TRUE (iaddr2.As<String> () == s);
            EXPECT_TRUE (iaddr3.As<String> () == s);
        };
        testRoundtrip ("192.168.131.3");
        testRoundtrip ("::");
        testRoundtrip ("fec0:0:0:ffff::1");
        testRoundtrip ("fe80::44de:4247:5b76:ddc9");
    }
    {
        struct Tester {
            InternetAddress addr;
            bool            isLocalHost;
            bool            isLinkLocal;
            bool            isMulticast;
            bool            isPrivate;
        };
        const InternetAddress kSamplePrivateAddr_{"192.168.244.121"};
        const InternetAddress kSSDPAddr_{239, 255, 255, 250};
        const InternetAddress kSomeIPV4LinkLocalAddr_{"169.254.0.1"};
        const InternetAddress kSomeIPV6LinkLocalAddr_{"fe80::44de:4247:5b76:ddc9"};
        const Tester          kTests_[] = {
            //  ADDR                                    localhost   linklocal   multicast   privateaddr
            {V4::kAddrAny, false, false, false, false},
            {V6::kAddrAny, false, false, false, false},
            {V4::kLocalhost, true, false, false, false},
            {V6::kLocalhost, true, false, false, false},
            {kSSDPAddr_, false, false, true, false},
            {kSomeIPV4LinkLocalAddr_, false, true, false, false},
            {kSomeIPV6LinkLocalAddr_, false, true, false, false},
            {kSamplePrivateAddr_, false, false, false, true},
            {InternetAddress{10, 0, 0, 0}, false, false, false, true},
            {InternetAddress{10, 255, 255, 255}, false, false, false, true},
            {InternetAddress{172, 16, 0, 1}, false, false, false, true},
            {InternetAddress{172, 16, 0, 3}, false, false, false, true},
            {InternetAddress{172, 31, 255, 255}, false, false, false, true},
            {InternetAddress{192, 168, 0, 0}, false, false, false, true},
            {InternetAddress{192, 168, 255, 255}, false, false, false, true},
        };
        for (auto i : kTests_) {
            DbgTrace ("i.addr={}"_f, i.addr);
            EXPECT_TRUE (i.addr.IsLocalhostAddress () == i.isLocalHost);
            EXPECT_TRUE (i.addr.IsLinkLocalAddress () == i.isLinkLocal);
            EXPECT_TRUE (i.addr.IsMulticastAddress () == i.isMulticast);
            EXPECT_TRUE (i.addr.IsPrivateAddress () == i.isPrivate);
        }
    }
    {
        EXPECT_TRUE (InternetAddress (V4::kLocalhost.As<in_addr> ()) == V4::kLocalhost);
        EXPECT_TRUE (InternetAddress (V4::kLocalhost.As<in_addr> (InternetAddress::ByteOrder::Host)) != V4::kLocalhost or
                     ntohl (0x01020304) == 0x01020304); // if big-endian machine, net byte order equals host byte order
    }
    {
        EXPECT_TRUE (InternetAddress{"192.168.99.1"}.AsAddressFamily (InternetAddress::AddressFamily::V6) ==
                     InternetAddress{"2002:C0A8:6301::"});
        EXPECT_TRUE (InternetAddress{"2002:C0A8:6301::"}.AsAddressFamily (InternetAddress::AddressFamily::V4) ==
                     InternetAddress{"192.168.99.1"});
    }
}

#if qStroika_Platform_POSIX
namespace {
    namespace Test3_NetworkInterfaceList_Private_ {
        // what getifaddrs () reports - the system's own answer, which SystemInterfacesMgr::GetAll () must agree with
        struct IFAddr_ {
            Characters::String     fInterface;
            InternetAddress        fAddress;
            optional<unsigned int> fPrefixLength;
        };
        // the prefix length a netmask encodes - read as the ADDRESS's family (macOS can leave the netmask's own sa_family 0,
        // and its sa_len short)
        optional<unsigned int> PrefixLength_ (const sockaddr* netmask, int family)
        {
            if (netmask == nullptr) {
                return nullopt;
            }
            sockaddr_storage ss{};
#if qStroika_Platform_MacOS
            ::memcpy (&ss, netmask, min<size_t> (netmask->sa_len, sizeof (ss)));
#else
            ::memcpy (&ss, netmask, family == AF_INET ? sizeof (sockaddr_in) : sizeof (sockaddr_in6));
#endif
            const uint8_t* p = family == AF_INET ? reinterpret_cast<const uint8_t*> (&reinterpret_cast<const sockaddr_in*> (&ss)->sin_addr)
                                                 : reinterpret_cast<const uint8_t*> (&reinterpret_cast<const sockaddr_in6*> (&ss)->sin6_addr);
            size_t       n    = family == AF_INET ? 4 : 16;
            unsigned int bits = 0;
            for (size_t i = 0; i < n; ++i) {
                for (int b = 7; b >= 0; --b) {
                    if (not(p[i] & (1 << b))) {
                        return bits;
                    }
                    ++bits;
                }
            }
            return bits;
        }
        // every interface name getifaddrs () lists (with or without an address), and every IPv4/IPv6 address on each
        // every interface's 6-byte link-layer (MAC) address, as getifaddrs () reports it (on Linux, Ethernet ones only - the
        // ones Stroika reports there), formatted as Stroika formats it (aa:bb:cc:dd:ee:ff)
        Containers::Mapping<Characters::String, Characters::String> GetHardwareAddresses_ ()
        {
            ifaddrs* ifa = nullptr;
            EXPECT_EQ (::getifaddrs (&ifa), 0);
            [[maybe_unused]] auto&& cleanup = Execution::Finally ([ifa] () noexcept { ::freeifaddrs (ifa); });
            Containers::Mapping<Characters::String, Characters::String> result;
            for (const ifaddrs* p = ifa; p != nullptr; p = p->ifa_next) {
                if (p->ifa_addr == nullptr) {
                    continue;
                }
                uint8_t mac[6];
                bool    found = false;
#if qStroika_Platform_Linux
                if (p->ifa_addr->sa_family == AF_PACKET) {
                    sockaddr_ll ll{};
                    ::memcpy (&ll, p->ifa_addr, sizeof (ll));
                    if (ll.sll_hatype == ARPHRD_ETHER and ll.sll_halen == 6) {
                        ::memcpy (mac, ll.sll_addr, 6);
                        found = true;
                    }
                }
#elif qStroika_Platform_MacOS
                if (p->ifa_addr->sa_family == AF_LINK) {
                    // a sockaddr_dl is often longer than the struct (name + address can exceed sdl_data) - so copy by sa_len
                    alignas (sockaddr_dl) uint8_t buf[sizeof (sockaddr_storage)]{};
                    ::memcpy (buf, p->ifa_addr, min<size_t> (p->ifa_addr->sa_len, sizeof (buf)));
                    const sockaddr_dl* sdl = reinterpret_cast<const sockaddr_dl*> (buf);
                    if (sdl->sdl_alen == 6 and offsetof (sockaddr_dl, sdl_data) + sdl->sdl_nlen + 6 <= sizeof (buf)) {
                        ::memcpy (mac, LLADDR (sdl), 6);
                        found = true;
                    }
                }
#endif
                if (found) {
                    char txt[18];
                    (void)::snprintf (txt, sizeof (txt), "%02x:%02x:%02x:%02x:%02x:%02x", mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
                    result.Add (Characters::String::FromSDKString (p->ifa_name), Characters::String{txt});
                }
            }
            return result;
        }
        pair<Containers::Set<Characters::String>, Containers::Sequence<IFAddr_>> GetIFAddrs_ ()
        {
            ifaddrs* ifa = nullptr;
            EXPECT_EQ (::getifaddrs (&ifa), 0);
            [[maybe_unused]] auto&&             cleanup = Execution::Finally ([ifa] () noexcept { ::freeifaddrs (ifa); });
            Containers::Set<Characters::String> names;
            Containers::Sequence<IFAddr_>       addrs;
            for (const ifaddrs* p = ifa; p != nullptr; p = p->ifa_next) {
                Characters::String name = Characters::String::FromSDKString (p->ifa_name);
#if qStroika_Platform_Linux
                if (optional<size_t> colon = name.Find (':')) {
                    name = name.SubString (0, *colon); // an IPv4 address's label (eth0:1): the address is its device's, eth0's
                }
#endif
                names.Add (name);
                if (p->ifa_addr != nullptr and p->ifa_addr->sa_family == AF_INET) {
                    sockaddr_in a{};
                    ::memcpy (&a, p->ifa_addr, sizeof (a));
                    addrs += IFAddr_{name, InternetAddress{a.sin_addr}, PrefixLength_ (p->ifa_netmask, AF_INET)};
                }
                else if (p->ifa_addr != nullptr and p->ifa_addr->sa_family == AF_INET6) {
                    sockaddr_in6 a{};
                    ::memcpy (&a, p->ifa_addr, sizeof (a));
                    addrs += IFAddr_{name, InternetAddress{a.sin6_addr}, PrefixLength_ (p->ifa_netmask, AF_INET6)};
                }
            }
            return {names, addrs};
        }
    }
}
#endif

GTEST_TEST (Foundation_IO_Network, Test3_NetworkInterfaceList_)
{
    Debug::TraceContextBumper       trcCtx{"Test3_NetworkInterfaceList_"};
    Containers::Sequence<Interface> interfaces{SystemInterfacesMgr{}.GetAll ()};
    for ([[maybe_unused]] const Interface& iFace : interfaces) {
        DbgTrace ("iFace: {}"_f, iFace);
    }
#if qStroika_Platform_POSIX
    using namespace Test3_NetworkInterfaceList_Private_;
    auto find = [&] (const Characters::String& name) -> optional<Interface> {
        return interfaces.First ([&] (const Interface& i) { return i.fInterfaceID == name; });
    };
    auto [names, addrs] = GetIFAddrs_ ();
    // every interface the system lists - including one with no address at all
    for (const Characters::String& n : names) {
        EXPECT_TRUE (find (n).has_value ()) << "missing interface " << n.AsNarrowSDKString ();
    }
    // every address it lists, on the same interface, with the same prefix
    for (const IFAddr_& a : addrs) {
        if (optional<Interface> i = find (a.fInterface)) {
            EXPECT_TRUE (i->fBindings.fAddresses.Contains (a.fAddress))
                << "missing address " << Characters::ToString (a.fAddress).AsNarrowSDKString () << " on " << a.fInterface.AsNarrowSDKString ();
            EXPECT_TRUE (i->fBindings.fAddressRanges.Contains (CIDR{a.fAddress, a.fPrefixLength}))
                << "missing or wrong range for " << Characters::ToString (CIDR{a.fAddress, a.fPrefixLength}).AsNarrowSDKString () << " on "
                << a.fInterface.AsNarrowSDKString ();
        }
    }
    // and nothing else - no address the system does not have (an IPv6 address read from too few bytes, say)
    for (const Interface& i : interfaces) {
        for (const InternetAddress& ia : i.fBindings.fAddresses) {
            EXPECT_TRUE (addrs.Any ([&] (const IFAddr_& a) { return a.fInterface == i.fInterfaceID and a.fAddress == ia; }))
                << "bogus address " << Characters::ToString (ia).AsNarrowSDKString () << " on " << i.fInterfaceID.AsNarrowSDKString ();
        }
    }
#endif
    // an interface's bindings are its own addresses - not the multicast groups it has joined
    for (const Interface& i : interfaces) {
        for (const InternetAddress& ia : i.fBindings.fAddresses) {
            EXPECT_FALSE (ia.IsMulticastAddress ())
                << "multicast address " << Characters::ToString (ia).AsNarrowSDKString () << " on " << i.fInterfaceID.AsNarrowSDKString ();
        }
        for (const CIDR& r : i.fBindings.fAddressRanges) {
            EXPECT_FALSE (r.GetBaseInternetAddress ().IsMulticastAddress ())
                << "multicast range " << Characters::ToString (r).AsNarrowSDKString () << " on " << i.fInterfaceID.AsNarrowSDKString ();
        }
    }
}

GTEST_TEST (Foundation_IO_Network, Test3_HardwareAddresses_)
{
    Debug::TraceContextBumper trcCtx{"Test3_HardwareAddresses_"};
#if qStroika_Platform_Linux or qStroika_Platform_MacOS
    using namespace Test3_NetworkInterfaceList_Private_;
    Containers::Mapping<Characters::String, Characters::String> expected = GetHardwareAddresses_ ();
    // each interface's hardware address is the one the system reports for it - and none where it reports none
    for (const Interface& i : SystemInterfacesMgr{}.GetAll ()) {
        EXPECT_EQ (i.fHardwareAddress, expected.Lookup (i.fInterfaceID)) << i.fInterfaceID.AsNarrowSDKString ();
    }
#endif
}

GTEST_TEST (Foundation_IO_Network, Test3_InterfaceTypeAndHostInternal_)
{
    Debug::TraceContextBumper trcCtx{"Test3_InterfaceTypeAndHostInternal_"};
    // what Interface::fType, fHostInternal and fVLANInfo promise, whatever interfaces this machine has
    for (const Interface& i : SystemInterfacesMgr{}.GetAll ()) {
        DbgTrace ("{}: type={}, hostInternal={}, VLAN={}"_f, i.fInterfaceID, i.fType, i.fHostInternal, i.fVLANInfo);
        const auto id = i.fInterfaceID.AsNarrowSDKString ();
        if constexpr (qStroika_Platform_Linux or qStroika_Platform_MacOS or qStroika_Platform_Windows) {
            EXPECT_TRUE (i.fType.has_value ()) << id;
        }
        if (i.fType == Interface::Type::eLoopback) {
            EXPECT_TRUE (i.fHostInternal == true) << id << ": loopback";
        }
        if (i.fGateways) {
            EXPECT_TRUE (i.fHostInternal == false) << id << ": holds a default gateway, so leads off the host";
        }
        if (i.fWirelessInfo) {
            EXPECT_TRUE (i.fType == Interface::Type::eWiFi) << id << ": has wireless info";
        }
        if (i.fVLANInfo) {
            EXPECT_LE (i.fVLANInfo->fID, 4094) << id;
            EXPECT_TRUE (i.fVLANInfo->fParentInterfaceID != i.fInterfaceID) << id << ": tagged on itself";
        }
    }
}

GTEST_TEST (Foundation_IO_Network, Test3_WirelessInfo_)
{
    Debug::TraceContextBumper trcCtx{"Test3_WirelessInfo_"};
    // what Interface::WirelessInfo promises, for each Wi-Fi interface this machine has (none: nothing checked) - each one's
    // connection printed, as what else it should say depends on the network. The interfaces whose details could not be had
    // (@see Test3_InterfaceDetailFailures_) are noted.
    Containers::Set<Characters::String> detailsFailed;
    SystemInterfacesMgr mgr{SystemInterfacesMgr::Options{.fOnDetailFailure = [&] (const optional<Interface::SystemIDType>& interfaceID, const exception_ptr&) {
        if (interfaceID) {
            detailsFailed += *interfaceID;
        }
    }}};
    for (const Interface& i : mgr.GetAll ()) {
        const auto id = i.fInterfaceID.AsNarrowSDKString ();
#if qStroika_Platform_Linux
        // nl80211 knows each Wi-Fi interface with a cfg80211 driver (one with a phy80211 link in sysfs) - so each has a
        // WirelessInfo, unless asking nl80211 about it failed
        if (i.fType == Interface::Type::eWiFi and filesystem::exists (filesystem::path{"/sys/class/net"} / id / "phy80211") and
            not detailsFailed.Contains (i.fInterfaceID)) {
            EXPECT_TRUE (i.fWirelessInfo.has_value ()) << id << ": a cfg80211 Wi-Fi interface, with no WirelessInfo, and no failure reported";
        }
#endif
        if (not i.fWirelessInfo) {
            continue;
        }
        const Interface::WirelessInfo& w = *i.fWirelessInfo;
        cout << "\tWi-Fi " << id << ": " << Characters::ToString (w).AsUTF8<string> () << ", transmit "
             << Characters::ToString (i.fTransmitSpeedBaud).AsUTF8<string> () << " and receive "
             << Characters::ToString (i.fReceiveLinkSpeedBaud).AsUTF8<string> () << " bits/second" << endl;
        // a client of an access point says how far its connection has got
        if (w.fBSSType == Interface::WirelessInfo::BSSType::eInfrastructure) {
            EXPECT_TRUE (w.fState.has_value ()) << id;
        }
        if (w.fSignalStrength) {
            EXPECT_TRUE (-120 <= *w.fSignalStrength and *w.fSignalStrength <= 0) << id << ": " << *w.fSignalStrength << " dBm";
        }
        if (w.fSignalQuality) {
            EXPECT_TRUE (0 <= *w.fSignalQuality and *w.fSignalQuality <= 100) << id << ": " << *w.fSignalQuality;
        }
#if qStroika_Platform_Linux or qStroika_Platform_MacOS
        // the quality is the strength's, on Windows' line: -100 dBm is 0, -50 dBm 100
        if (w.fSignalStrength) {
            EXPECT_EQ (w.fSignalQuality, clamp ((*w.fSignalStrength + 100) * 2, 0.0, 100.0)) << id;
        }
#endif
    }
}

GTEST_TEST (Foundation_IO_Network, Test3_InterfaceDetailFailures_)
{
    Debug::TraceContextBumper trcCtx{"Test3_InterfaceDetailFailures_"};
    // a failure to get an interface's optional details (its Wi-Fi details) does not fail the listing: it goes to
    // Options::fOnDetailFailure, with the interface's ID as the listing gives it (none where it concerns them all) - and a
    // callback that rethrows fails the listing. Whether anything fails depends on the machine (from Windows 11 24H2: has this
    // program location access?), so each failure is printed - and where none does, there is nothing more to check.
    using Report = pair<optional<Interface::SystemIDType>, exception_ptr>;
    Containers::Sequence<Report> reports;
    const InterfacesByID         interfaces = SystemInterfacesMgr{
        SystemInterfacesMgr::Options{.fOnDetailFailure = [&] (const optional<Interface::SystemIDType>& interfaceID, const exception_ptr& failure) {
            reports += Report{interfaceID, failure};
        }}}.GetAll ();
    for (const Report& r : reports) {
        const string id = r.first ? r.first->AsNarrowSDKString () : string{"every interface"};
        cout << "\tdetails of " << id << " left out: " << Characters::ToString (r.second).AsUTF8<string> () << endl;
        EXPECT_TRUE (r.second != nullptr) << id;
        if (r.first) {
            optional<Interface> i = interfaces.Lookup (*r.first);
            EXPECT_TRUE (i and i->fType == Interface::Type::eWiFi) << id << ": not a Wi-Fi interface of the listing";
        }
    }

    // a callback that rethrows fails the listing, with the failure it was told of - where it is told of one
    optional<Characters::String> reported;
    optional<Characters::String> thrown;
    try {
        (void)SystemInterfacesMgr{SystemInterfacesMgr::Options{.fOnDetailFailure = [&] (const optional<Interface::SystemIDType>&, const exception_ptr& failure) {
            reported = Characters::ToString (failure);
            rethrow_exception (failure);
        }}}.GetAll ();
    }
    catch (...) {
        thrown = Characters::ToString (current_exception ());
        cout << "\twith a callback that rethrows, GetAll threw: " << thrown->AsUTF8<string> () << endl;
    }
    EXPECT_EQ (thrown, reported);
    if (reports.empty () == reported.has_value ()) {
        Stroika::Frameworks::Test::WarnTestIssue (
            "Test3_InterfaceDetailFailures_: {} failure(s) in one listing, {} in the next"_f(reports.size (), reported ? "some" : "none"));
    }
}

GTEST_TEST (Foundation_IO_Network, Test3_LocalAddressToReach_)
{
    Debug::TraceContextBumper trcCtx{"Test3_LocalAddressToReach_"};
    // reaching loopback is done from loopback
    EXPECT_EQ (GetLocalAddressToReach (SocketAddress{V4::kLocalhost}), V4::kLocalhost);
    // and reaching one of this machine's own addresses, from an address of that same interface - usually that very address,
    // but Linux reaches a secondary address (a second one in a subnet the interface is already on) from the interface's
    // primary one, as 'ip route get' says (not link-local ones: those need a scope id)
    for (const Interface& i : SystemInterfacesMgr{}.GetAll ()) {
        for (const InternetAddress& a : i.fBindings.fAddresses) {
            if (not a.IsLinkLocalAddress ()) {
                optional<InternetAddress> from = GetLocalAddressToReach (SocketAddress{a});
                EXPECT_TRUE (from and i.fBindings.fAddresses.Contains (*from))
                    << Characters::ToString (a).AsNarrowSDKString () << " on " << i.fInterfaceID.AsNarrowSDKString () << ", reached from "
                    << Characters::ToString (from).AsNarrowSDKString ();
            }
        }
    }
}

GTEST_TEST (Foundation_IO_Network, Test3_InterfaceIDs_)
{
    // fInterfaceID is the OS's own identity for an interface (unique among those there at one moment): checked
    // against the OS's own list of its interfaces, with their indexes - not against how Interface.cpp derives it. (On Linux,
    // an IPv4 address with a label - eth0:1 - still belongs to its device, eth0.)
    Debug::TraceContextBumper                               trcCtx{"Test3_InterfaceIDs_"};
    Containers::Mapping<Characters::String, InterfaceIndex> osInterfaces; // the OS's ID -> index
#if qStroika_Platform_POSIX
    struct if_nameindex* all = ::if_nameindex ();
    ASSERT_NE (all, nullptr) << "if_nameindex () failed"; // else the comparison below would be with nothing, and prove nothing
    for (const struct if_nameindex* p = all; p->if_index != 0; ++p) {
        osInterfaces.Add (Characters::String::FromSDKString (p->if_name), InterfaceIndex{p->if_index});
    }
    ::if_freenameindex (all);
#elif qStroika_Platform_Windows
    Memory::StackBuffer<std::byte> buf;
    for (ULONG size = 16 * 1024;;) {
        buf.GrowToSize_uninitialized (size);
        DWORD r = ::GetAdaptersAddresses (AF_UNSPEC, 0, nullptr, reinterpret_cast<IP_ADAPTER_ADDRESSES*> (buf.data ()), &size);
        if (r == ERROR_BUFFER_OVERFLOW) {
            continue;
        }
        ASSERT_EQ (r, static_cast<DWORD> (NO_ERROR));
        for (const IP_ADAPTER_ADDRESSES* a = reinterpret_cast<IP_ADAPTER_ADDRESSES*> (buf.data ()); a != nullptr; a = a->Next) {
            osInterfaces.Add (Characters::String::FromNarrowSDKString (a->AdapterName),
                              InterfaceIndex{static_cast<unsigned int> (a->IfIndex != 0 ? a->IfIndex : a->Ipv6IfIndex)});
        }
        break;
    }
#endif
    InterfacesByID interfaces = SystemInterfacesMgr{}.GetAll ();
    for (const Interface& i : interfaces) {
        optional<InterfaceIndex> osIndex = osInterfaces.Lookup (i.fInterfaceID);
        EXPECT_TRUE (osIndex.has_value ()) << "not one of the OS's interfaces: " << i.fInterfaceID.AsNarrowSDKString ();
        EXPECT_EQ (i.fIndex, osIndex) << i.fInterfaceID.AsNarrowSDKString ();
    }
    for (const auto& kv : osInterfaces) {
        EXPECT_TRUE (interfaces.Contains (kv.fKey)) << "missing interface " << kv.fKey.AsNarrowSDKString ();
    }
#if qStroika_Platform_Windows
    // the adapter's GUID as AdapterName spells it - upper case, in braces - which is how LinkMonitor names an interface (from
    // the GUID the OS gives it)
    for (const Interface& i : interfaces) {
        const Characters::String& id = i.fInterfaceID;
        EXPECT_TRUE (id.size () == 38 and id.StartsWith ("{"sv) and id.EndsWith ("}"sv) and id == id.ToUpperCase ()) << id.AsNarrowSDKString ();
    }
#endif
    // and found by its ID
    if (optional<Interface> any = interfaces.First ()) {
        optional<Interface> found = SystemInterfacesMgr{}.GetById (any->fInterfaceID);
        EXPECT_TRUE (found and found->fInterfaceID == any->fInterfaceID) << any->fInterfaceID.AsNarrowSDKString ();
    }
}

namespace {
    // can a socket join a multicast group on an interface given as an ARG?
    template <typename ARG>
    concept JoinsOn_ = requires (ConnectionlessSocket::Ptr s, ARG a) { s.JoinMulticastGroup (InternetAddress{}, a); };
}

GTEST_TEST (Foundation_IO_Network, Test3_InterfaceIndex_)
{
    Debug::TraceContextBumper trcCtx{"Test3_InterfaceIndex_"};
    {
        // made only explicitly, from the number - so no other number passes for one by accident - which it gives back
        static_assert (constructible_from<InterfaceIndex, unsigned int>);
        static_assert (not convertible_to<unsigned int, InterfaceIndex>);
        static_assert (not convertible_to<int, InterfaceIndex>);
        static_assert (not convertible_to<InterfaceIndex, unsigned int>);
        // a socket joins on an interface's index, never on a plain number - which would else become an address (0.0.0.3)
        static_assert (JoinsOn_<InterfaceIndex> and not JoinsOn_<unsigned int> and not JoinsOn_<int>);
        constexpr InterfaceIndex k3{3};
        static_assert (k3.GetNumber () == 3);
        static_assert (k3 == InterfaceIndex{3} and k3 != InterfaceIndex{4} and k3 < InterfaceIndex{4});
        EXPECT_EQ (Characters::ToString (k3), "3"sv);
        EXPECT_EQ ("index {}"_f(k3), "index 3"sv);
        // where there may be none: an optional, compared with an index as with another optional
        optional<InterfaceIndex> none;
        EXPECT_NE (none, k3);
        EXPECT_EQ (optional<InterfaceIndex>{k3}, k3);
    }
    {
        Interface gone;
#if qStroika_Platform_Windows
        gone.fInterfaceID = Common::GUID::GenerateNew ().As<Characters::String> (); // as an adapter's GUID, but no adapter's
#else
        gone.fInterfaceID = "stroika-nosuch"sv;
#endif
        // with a real interface's index, as if one had since taken the index it had - joining on it still fails: it is looked
        // up by its fInterfaceID
        if (optional<Interface> real = SystemInterfacesMgr{}.GetAll ().First ([] (const Interface& i) { return i.fIndex.has_value (); })) {
            gone.fIndex = real->fIndex;
        }
        ConnectionlessSocket::Ptr s = ConnectionlessSocket::New (SocketAddress::INET, Socket::DGRAM);
        EXPECT_THROW (s.JoinMulticastGroup (InternetAddress{"239.255.255.250"sv}, gone), system_error);
    }
    for (const Interface& i : SystemInterfacesMgr{}.GetAll ()) {
        EXPECT_TRUE (i.fIndex and i.fIndex->GetNumber () != 0) << i.fInterfaceID.AsNarrowSDKString (); // the OS numbers them from 1
#if qStroika_Platform_POSIX
        EXPECT_EQ (i.fIndex, InterfaceIndex{::if_nametoindex (i.fInterfaceID.AsNarrowSDKString ().c_str ())}) << i.fInterfaceID.AsNarrowSDKString ();
#endif
    }
}

GTEST_TEST (Foundation_IO_Network, Test3_MulticastInterface_)
{
    // the interface multicasts go out of is the one set (read back with getsockopt); and a group joined on an interface - by
    // index, by one of its addresses, or as an Interface (even one whose fIndex is stale) - is joined on THAT interface: leaving
    // it by the interface's index fails otherwise.
    // Only running, non-loopback interfaces - loopback's multicast support varies by OS.
    Debug::TraceContextBumper    trcCtx{"Test3_MulticastInterface_"};
    static const InternetAddress kSSDPGroupV4_{"239.255.255.250"sv};
    static const InternetAddress kSSDPGroupV6_{"ff02::c"sv};
    unsigned int                 nChecked = 0;
    // join group on onInterface; a join the environment refuses is only a warning - but EINVAL or EADDRNOTAVAIL is a malformed
    // or misdirected request: our bug
    auto tryJoin = [] (const ConnectionlessSocket::Ptr& s, const InternetAddress& group, const auto& onInterface, const Characters::String& where) -> bool {
        try {
            s.JoinMulticastGroup (group, onInterface);
            return true;
        }
        catch (...) {
            bool ourBug = false;
            try {
                throw;
            }
            catch (const system_error& e) {
                ourBug = Execution::IsA (e, errc::invalid_argument) or Execution::IsA (e, errc::address_not_available);
            }
            catch (...) {
            }
            Characters::String msg = "could not join {} on {} (as {}): {}"_f(group, where, onInterface, current_exception ());
            EXPECT_FALSE (ourBug) << msg.AsNarrowSDKString ();
            if (not ourBug) {
                Stroika::Frameworks::Test::WarnTestIssue (("Test3_MulticastInterface_: "sv + msg).AsNarrowSDKString ().c_str ());
            }
            return false;
        }
    };
    // join group on interface i (named as onInterface), then leave by i's index
    auto joinThenLeaveByIndex = [&] (SocketAddress::FamilyType family, const InternetAddress& group, const Interface& i, const auto& onInterface) {
        ConnectionlessSocket::Ptr s = ConnectionlessSocket::New (family, Socket::DGRAM);
        if (tryJoin (s, group, onInterface, i.fInterfaceID)) {
            EXPECT_NO_THROW (s.LeaveMulticastGroup (group, *i.fIndex))
                << Characters::ToString (group).AsNarrowSDKString () << " joined on "
                << Characters::ToString (onInterface).AsNarrowSDKString () << " is not joined on " << i.fInterfaceID.AsNarrowSDKString ();
            ++nChecked;
        }
    };
    auto multicastIndexOf = [] (const ConnectionlessSocket::Ptr& s) {
        unsigned int got = 0;
        socklen_t    len = sizeof (got);
        EXPECT_EQ (::getsockopt (s.GetNativeSocket (), IPPROTO_IPV6, IPV6_MULTICAST_IF, reinterpret_cast<char*> (&got), &len), 0);
        return InterfaceIndex{got};
    };
    bool anyV4 = false;
    bool anyV6 = false;
    for (const Interface& i : SystemInterfacesMgr{}.GetAll ()) {
        if (i.fType == Interface::Type::eLoopback or not(i.fStatus and i.fStatus->Contains (Interface::Status::eRunning)) or not i.fIndex) {
            continue;
        }
        bool      hasV4 = false;
        bool      hasV6 = false;
        Interface stale = i; // as if read before its index changed: an Interface is joined on by its fInterfaceID, not fIndex
        stale.fIndex    = InterfaceIndex{i.fIndex->GetNumber () + 1000};
        for (const InternetAddress& a : i.fBindings.fAddresses) {
            if (a.GetAddressFamily () == InternetAddress::AddressFamily::V4) {
                hasV4                       = true;
                anyV4                       = true;
                ConnectionlessSocket::Ptr s = ConnectionlessSocket::New (SocketAddress::INET, Socket::DGRAM);
                s.SetMulticastInterface (a);
                in_addr   got{};
                socklen_t len = sizeof (got);
                EXPECT_EQ (::getsockopt (s.GetNativeSocket (), IPPROTO_IP, IP_MULTICAST_IF, reinterpret_cast<char*> (&got), &len), 0);
                EXPECT_EQ (InternetAddress{got}, a) << i.fInterfaceID.AsNarrowSDKString ();
                ++nChecked;
                joinThenLeaveByIndex (SocketAddress::INET, kSSDPGroupV4_, i, a);
            }
            else if (a.GetAddressFamily () == InternetAddress::AddressFamily::V6) {
                hasV6 = true;
                anyV6 = true;
                if (not a.IsLinkLocalAddress ()) { // a link-local address can be on more than one interface
                    ConnectionlessSocket::Ptr s = ConnectionlessSocket::New (SocketAddress::INET6, Socket::DGRAM);
                    s.SetMulticastInterface (a); // looked up - IPv6 names an interface by index
                    EXPECT_EQ (multicastIndexOf (s), *i.fIndex) << Characters::ToString (a).AsNarrowSDKString ();
                    ++nChecked;
                    joinThenLeaveByIndex (SocketAddress::INET6, kSSDPGroupV6_, i, a);
                }
            }
        }
        if (hasV4) {
            joinThenLeaveByIndex (SocketAddress::INET, kSSDPGroupV4_, i, *i.fIndex);
            joinThenLeaveByIndex (SocketAddress::INET, kSSDPGroupV4_, i, i);
            joinThenLeaveByIndex (SocketAddress::INET, kSSDPGroupV4_, i, stale);
            ConnectionlessSocket::Ptr s = ConnectionlessSocket::New (SocketAddress::INET, Socket::DGRAM);
            s.SetMulticastInterface (i); // one of its IPv4 addresses
            in_addr   got{};
            socklen_t len = sizeof (got);
            EXPECT_EQ (::getsockopt (s.GetNativeSocket (), IPPROTO_IP, IP_MULTICAST_IF, reinterpret_cast<char*> (&got), &len), 0);
            EXPECT_TRUE (i.fBindings.fAddresses.Contains (InternetAddress{got})) << i.fInterfaceID.AsNarrowSDKString ();
            ++nChecked;
        }
        if (hasV6) {
            ConnectionlessSocket::Ptr s = ConnectionlessSocket::New (SocketAddress::INET6, Socket::DGRAM);
            s.SetMulticastInterface (*i.fIndex);
            EXPECT_EQ (multicastIndexOf (s), *i.fIndex) << i.fInterfaceID.AsNarrowSDKString ();
            ++nChecked;
            joinThenLeaveByIndex (SocketAddress::INET6, kSSDPGroupV6_, i, *i.fIndex);
            joinThenLeaveByIndex (SocketAddress::INET6, kSSDPGroupV6_, i, i);
            joinThenLeaveByIndex (SocketAddress::INET6, kSSDPGroupV6_, i, stale);
            ConnectionlessSocket::Ptr s6 = ConnectionlessSocket::New (SocketAddress::INET6, Socket::DGRAM);
            s6.SetMulticastInterface (i); // its current index
            EXPECT_EQ (multicastIndexOf (s6), *i.fIndex) << i.fInterfaceID.AsNarrowSDKString ();
            ++nChecked;
        }
    }
    // and 'the OS picks the interface' - kAddrAny - as SSDP's responder joins
    if (anyV4) {
        ConnectionlessSocket::Ptr s = ConnectionlessSocket::New (SocketAddress::INET, Socket::DGRAM);
        if (tryJoin (s, kSSDPGroupV4_, V4::kAddrAny, "any interface"sv)) {
            EXPECT_NO_THROW (s.LeaveMulticastGroup (kSSDPGroupV4_, V4::kAddrAny));
            ++nChecked;
        }
    }
#if qStroika_Platform_MacOS
    anyV6 = false; // macOS (as of 26.5) cannot pick the interface for a link-local-scope group like ff02::c (EADDRNOTAVAIL)
#endif
    if (anyV6) {
        ConnectionlessSocket::Ptr s = ConnectionlessSocket::New (SocketAddress::INET6, Socket::DGRAM);
        if (tryJoin (s, kSSDPGroupV6_, V6::kAddrAny, "any interface"sv)) {
            EXPECT_NO_THROW (s.LeaveMulticastGroup (kSSDPGroupV6_, V6::kAddrAny));
            ++nChecked;
        }
    }
    if (nChecked == 0) {
        Stroika::Frameworks::Test::WarnTestIssue ("Test3_MulticastInterface_: no running, non-loopback interface - nothing checked");
    }
}

GTEST_TEST (Foundation_IO_Network, Test3_PacketInfo_)
{
    // ReceiveFrom says where a datagram arrived - the interface, the address it was sent to, and the hop limit it arrived with -
    // once SetReceivePacketInfo (true); not asked for, it says nothing. Over loopback, so the interface is loopback's, and no
    // router lowers the hop limit the sender set.
    Debug::TraceContextBumper trcCtx{"Test3_PacketInfo_"};
    for (const InternetAddress& localhost : {V4::kLocalhost, V6::kLocalhost}) {
        SocketAddress::FamilyType family =
            localhost.GetAddressFamily () == InternetAddress::AddressFamily::V4 ? SocketAddress::INET : SocketAddress::INET6;
        ConnectionlessSocket::Ptr receiver = ConnectionlessSocket::New (family, Socket::DGRAM);
        try {
            receiver.Bind (SocketAddress{localhost, 0});
        }
        catch (...) {
            Stroika::Frameworks::Test::WarnTestIssue (
                "Test3_PacketInfo_: no {} here: {}"_f(localhost, current_exception ()).AsNarrowSDKString ().c_str ());
            continue;
        }
        const SocketAddress       to     = *receiver.GetLocalAddress ();
        ConnectionlessSocket::Ptr sender = ConnectionlessSocket::New (family, Socket::DGRAM);
        constexpr int             kHopLimit{37};
        if (family == SocketAddress::INET) {
            sender.setsockopt (IPPROTO_IP, IP_TTL, kHopLimit);
        }
        else {
            sender.setsockopt (IPPROTO_IPV6, IPV6_UNICAST_HOPS, kHopLimit);
        }
        const std::byte                            kHi[]{std::byte{'h'}, std::byte{'i'}};
        std::byte                                  buf[16];
        optional<ConnectionlessSocket::PacketInfo> info = ConnectionlessSocket::PacketInfo{InterfaceIndex{1}}; // so nullopt shows a reset
        // not asked for
        EXPECT_FALSE (receiver.GetReceivePacketInfo ());
        sender.SendTo (kHi, to);
        EXPECT_EQ (receiver.ReceiveFrom (buf, 0, nullptr, &info, 5s).size (), size (kHi));
        EXPECT_FALSE (info.has_value ()) << Characters::ToString (localhost).AsNarrowSDKString ();
        // asked for
        receiver.SetReceivePacketInfo (true);
        EXPECT_TRUE (receiver.GetReceivePacketInfo ());
        sender.SendTo (kHi, to);
        SocketAddress from;
        EXPECT_EQ (receiver.ReceiveFrom (buf, 0, &from, &info, 5s).size (), size (kHi));
        EXPECT_EQ (from.GetInternetAddress (), localhost);
        ASSERT_TRUE (info.has_value ()) << Characters::ToString (localhost).AsNarrowSDKString ();
        EXPECT_EQ (info->fDestination, localhost);
        EXPECT_EQ (info->fHopLimit, kHopLimit) << Characters::ToString (*info).AsNarrowSDKString ();
        optional<Interface> loopback =
            SystemInterfacesMgr{}.GetAll ().First ([&] (const Interface& i) { return i.fBindings.fAddresses.Contains (localhost); });
        if (loopback and loopback->fIndex) {
            EXPECT_EQ (info->fInterfaceIndex, *loopback->fIndex) << Characters::ToString (*info).AsNarrowSDKString ();
        }
        else {
            EXPECT_NE (info->fInterfaceIndex.GetNumber (), 0u) << Characters::ToString (*info).AsNarrowSDKString ();
        }
        // and stopped
        receiver.SetReceivePacketInfo (false);
        EXPECT_FALSE (receiver.GetReceivePacketInfo ());
    }
}

GTEST_TEST (Foundation_IO_Network, Test3_ReceiveFromNegativeTimeout_)
{
    // A timeout below zero - what is left of a deadline once it has passed - waits for nothing: with no packet there, it times
    // out at once, rather than waiting for ever
    Debug::TraceContextBumper trcCtx{"Test3_ReceiveFromNegativeTimeout_"};
    ConnectionlessSocket::Ptr s = ConnectionlessSocket::New (SocketAddress::INET, Socket::DGRAM);
    s.Bind (SocketAddress{V4::kLocalhost, 0});
    std::byte              buf[16];
    Time::TimePointSeconds start = Time::GetTickCount ();
    try {
        (void)s.ReceiveFrom (buf, 0, nullptr, -1s);
        ADD_FAILURE () << "a packet arrived, though none was sent";
    }
    catch (const system_error& e) {
        EXPECT_TRUE (e.code () == errc::timed_out) << e.what ();
    }
    EXPECT_LT (Time::GetTickCount () - start, 5s);
}

/*
 *  A firewall rule for a protocol without ports - ICMP's - registers, and unregisters. Changing the firewall needs an
 *  administrator, and a firewall service: where a plain TCP rule cannot be registered either, nothing is tested.
 */
GTEST_TEST (Foundation_IO_Network, SystemFirewall_RuleWithoutPorts_)
{
#if qStroika_Platform_Windows
    Debug::TraceContextBumper ctx{"SystemFirewall_RuleWithoutPorts_"};
    SystemFirewall::Manager   m;
    auto                      ruleFor = [] (const String& name, NET_FW_IP_PROTOCOL_ protocol, const String& ports) {
        return SystemFirewall::Rule{.fName        = name,
                                    .fDescription = "Stroika's IO::Network test - removed as it ends"sv,
                                    .fGroup       = "Stroika-NetworkTest"sv,
                                    .fApplication = Execution::GetEXEPath (),
                                    .fProfileMask = NET_FW_PROFILE2_ALL,
                                    .fDirection   = NET_FW_RULE_DIR_IN,
                                    .fProtocol    = protocol,
                                    .fLocalPorts  = ports,
                                    .fRemotePorts = {},
                                    .fAction      = NET_FW_ACTION_ALLOW,
                                    .fEnabled     = true};
    };
    const SystemFirewall::Rule tcp     = ruleFor ("Stroika-NetworkTest-TCP"sv, NET_FW_IP_PROTOCOL_TCP, "40999"sv);
    const SystemFirewall::Rule icmp    = ruleFor ("Stroika-NetworkTest-ICMP"sv, static_cast<NET_FW_IP_PROTOCOL_> (1) /* ICMPv4 */, {});
    [[maybe_unused]] auto&&    cleanup = Execution::Finally ([&] () noexcept {
        IgnoreExceptionsForCall ((void)m.Unregister (tcp.fName));
        IgnoreExceptionsForCall ((void)m.Unregister (icmp.fName));
    });
    try {
        (void)m.Register (tcp);
    }
    catch (const system_error& e) {
        // A Windows container has no firewall service, so the call to it fails with EPT_S_NOT_REGISTERED (no endpoint
        // registered with the RPC endpoint mapper). That is how the machine is, not something Stroika got wrong: skip quietly.
        if (e.code () == error_code{HRESULT_FROM_WIN32 (EPT_S_NOT_REGISTERED), Execution::Platform::Windows::HRESULT_error_category ()}) {
            GTEST_SKIP () << "no firewall service on this machine (a Windows container)";
        }
        Stroika::Frameworks::Test::WarnTestIssue (
            "SystemFirewall_RuleWithoutPorts_: no rule can be registered here: {}"_f(Characters::ToString (current_exception ())));
        GTEST_SKIP ();
    }
    EXPECT_TRUE (m.Register (icmp));
    EXPECT_FALSE (m.Register (icmp)); // there already, unchanged
    EXPECT_TRUE (m.Lookup (icmp.fName).has_value ());
    EXPECT_TRUE (m.Unregister (icmp.fName));
    EXPECT_FALSE (m.Lookup (icmp.fName).has_value ());
    EXPECT_FALSE (m.Unregister (icmp.fName));
#else
    GTEST_SKIP () << "Windows only";
#endif
}

GTEST_TEST (Foundation_IO_Network, Test4_DNS_)
{
    Debug::TraceContextBumper ctx{"Test4_DNS_::DoTests_"};
    {
        DNS::HostEntry e = DNS::sThe.GetHostEntry ("www.sophists.com");
        EXPECT_TRUE (e.fCanonicalName.Contains (".sophists.com"));
        EXPECT_TRUE (e.fAddressList.size () >= 1);
    }
    {
        DNS::HostEntry e = DNS::sThe.GetHostEntry ("www.google.com");
        EXPECT_TRUE (e.fAddressList.size () >= 1);
    }
    {
        DNS::HostEntry e = DNS::sThe.GetHostEntry ("www.cnn.com");
        EXPECT_TRUE (e.fAddressList.size () >= 1);
    }
    {
        optional<String> aaa = DNS::sThe.ReverseLookup (InternetAddress{23, 56, 90, 167});
        DbgTrace ("reverselookup {}"_f, Memory::NullCoalesce (aaa));
    }
}

namespace {
    /*
     *  An address a reverse lookup takes seconds over, on Windows - none answers, and its NetBIOS fallback asks the address
     *  itself, about 9s: .250 in this machine's first IPv4 network, where usually nothing is. Elsewhere, or where a name server
     *  answers for it, the lookup returns at once - and a test using it passes without proving anything.
     */
    optional<InternetAddress> AddressNoneAnswers_ ()
    {
        for (const Interface& i : SystemInterfacesMgr{}.GetAll ()) {
            if (i.fType == Interface::Type::eLoopback) {
                continue;
            }
            for (const CIDR& r : i.fBindings.fAddressRanges) {
                InternetAddress base = r.GetBaseInternetAddress ();
                if (base.GetAddressFamily () == InternetAddress::AddressFamily::V4 and r.GetNumberOfSignificantBits () <= 24) {
                    auto octets = base.As<InternetAddress::IPv4AddressOctets> ();
                    octets[3]   = 250;
                    return InternetAddress{octets};
                }
            }
        }
        return nullopt;
    }

    /*
     *  How long a thread blocked in lookup takes to end, once it is aborted.
     *
     *  With tracing on, each throw writes a backtrace to the trace log, and the first one through any given code reads that
     *  code's debug information: seconds, for a program this big on a slow machine (a Raspberry Pi). That says nothing about how
     *  soon the lookup ended, so one lookup is aborted untimed first, and the one timed throws through the same code.
     */
    Time::DurationSeconds TimeToEndOnceAborted_ (const function<void ()>& lookup)
    {
        auto abortOne = [&] () -> Time::DurationSeconds {
            Execution::Thread::Ptr t = Execution::Thread::New (lookup, Execution::Thread::eAutoStart);
            Execution::Sleep (100ms);
            Time::TimePointSeconds start = Time::GetTickCount ();
            t.AbortAndWaitForDone ();
            return Time::GetTickCount () - start;
        };
        if constexpr (qStroika_Foundation_Execution_Throw_TraceThrowpointBacktrace) {
            (void)abortOne ();
        }
        return abortOne ();
    }
}

namespace {
    // looked up by name, so on the resolver's pool of threads (a numeric address needs none)
    const bool kFoundBeforeMain_ = [] () { return DNS::sThe.GetHostAddressesQuietly ("localhost"sv).has_value (); }();
}

GTEST_TEST (Foundation_IO_Network, DNS_BeforeMain_)
{
    Debug::TraceContextBumper ctx{"DNS_BeforeMain_"};
    // DNS::sThe may be used before main - and still works after that
    EXPECT_TRUE (kFoundBeforeMain_);
    EXPECT_TRUE (DNS::sThe.GetHostAddressesQuietly ("localhost"sv));
}

GTEST_TEST (Foundation_IO_Network, DNS_Replaced_)
{
    Debug::TraceContextBumper ctx{"DNS_Replaced_"};
    // assigning to DNS::sThe replaces the resolver it uses, with one of its own threads; a default constructed Ptr is the default
    // one again
    [[maybe_unused]] auto&& cleanup = Execution::Finally ([] () noexcept { DNS::sThe = DNS::Ptr{}; });
    for (unsigned int threadCount : {1u, 4u}) {
        DNS::sThe = DNS::NativePlatform::New ({{.fTimeout = 30s}, threadCount});
        EXPECT_TRUE (DNS::sThe.GetHostAddressesQuietly ("localhost"sv));
    }
    DNS::sThe = DNS::Ptr{};
    EXPECT_TRUE (DNS::sThe.GetHostAddressesQuietly ("localhost"sv));
}

GTEST_TEST (Foundation_IO_Network, DNS_LookupEndsWhenAborted_)
{
    Debug::TraceContextBumper ctx{"DNS_LookupEndsWhenAborted_"};
    // aborting a thread blocked in a lookup ends the lookup at once (with Thread::AbortException)
    optional<InternetAddress> address = AddressNoneAnswers_ ();
    if (not address) {
        GTEST_SKIP () << "no IPv4 network";
    }
    // a resolver of its own, with a thread for each of the two lookups: one given up holds its thread till it returns
    DNS::Ptr              dns  = DNS::NativePlatform::New ({{}, 2});
    Time::DurationSeconds took = TimeToEndOnceAborted_ ([&] () { (void)dns.ReverseLookupQuietly (*address); });
    DbgTrace ("lookup of {} ended {} after its abort"_f, *address, took);
    EXPECT_LT (took, 1s);
}

GTEST_TEST (Foundation_IO_Network, DNS_LookupTimesOut_)
{
    Debug::TraceContextBumper ctx{"DNS_LookupTimesOut_"};
    // a lookup gives up after fTimeout: with errc::timed_out
    optional<InternetAddress> address = AddressNoneAnswers_ ();
    if (not address) {
        GTEST_SKIP () << "no IPv4 network";
    }
    DNS::Ptr               dns   = DNS::NativePlatform::New ({{.fTimeout = 100ms}});
    Time::TimePointSeconds start = Time::GetTickCount ();
    DNS::Expected<String>  name  = dns.ReverseLookupQuietly (*address);
    Time::DurationSeconds  took  = Time::GetTickCount () - start;
    DbgTrace ("lookup of {} ended after {}"_f, *address, took);
    EXPECT_LT (took, 1s);
    if (name) {
        // a name server answered for it (@see AddressNoneAnswers_): no failure, but no timeout was seen
        Stroika::Frameworks::Test::WarnTestIssue ("DNS_LookupTimesOut_: {} has a name here ({}) - nothing checked"_f(*address, *name));
    }
    // letting the resolver go does not wait for the lookup given up, still going on one of its threads
    start = Time::GetTickCount ();
    dns   = DNS::Ptr{};
    EXPECT_LT (Time::GetTickCount () - start, 1s);
}

GTEST_TEST (Foundation_IO_Network, DNS_Quietly_)
{
    Debug::TraceContextBumper ctx{"DNS_Quietly_"};
    // a ...Quietly lookup gives its answer, or why not - and the throwing one throws that why
    DNS::Expected<Containers::Sequence<InternetAddress>> addresses = DNS::sThe.GetHostAddressesQuietly ("127.0.0.1"sv);
    ASSERT_TRUE (addresses);
    EXPECT_EQ (*addresses, Containers::Sequence<InternetAddress>{V4::kLocalhost});
    DNS::Expected<InternetAddress> v6 = DNS::sThe.GetHostAddressQuietly ("127.0.0.1"sv, InternetAddress::AddressFamily::V6);
    ASSERT_FALSE (v6);
    EXPECT_TRUE (Execution::IsA (v6.error (), errc::no_such_device));
    EXPECT_THROW (DNS::sThe.GetHostAddress ("127.0.0.1"sv, InternetAddress::AddressFamily::V6), system_error);
}

#if qStroika_HasComponent_cares
GTEST_TEST (Foundation_IO_Network, DNS_CAres_)
{
    Debug::TraceContextBumper ctx{"DNS_CAres_"};
    // c-ares answers a numeric address itself, asking no server
    EXPECT_EQ (DNS::CAres::New ().GetHostAddresses ("127.0.0.1"sv), Containers::Sequence<InternetAddress>{V4::kLocalhost});
    // asking only a server that never answers (192.0.2.1 - TEST-NET-1, RFC 5737), a lookup gives up after fTimeout, and ends at
    // once when its thread is aborted. Where the network refuses at once instead (an ICMP error), these pass without proving
    // anything.
    DNS::CAres::Options o;
    o.fServers = Containers::Sequence<InternetAddress>{InternetAddress{192, 0, 2, 1}};
    o.fTimeout = 200ms;
    {
        DNS::Ptr                      dns   = DNS::CAres::New (o);
        Time::TimePointSeconds        start = Time::GetTickCount ();
        DNS::Expected<DNS::HostEntry> e     = dns.GetHostEntryQuietly ("www.example.com"sv);
        DbgTrace ("lookup asking a silent server ended after {}"_f, Time::GetTickCount () - start);
        EXPECT_FALSE (e);
        EXPECT_LT (Time::GetTickCount () - start, 1s);
    }
    o.fTimeout = Time::kInfinity;
    {
        DNS::Ptr              dns  = DNS::CAres::New (o);
        Time::DurationSeconds took = TimeToEndOnceAborted_ ([&] () { (void)dns.GetHostEntryQuietly ("www.example.com"sv); });
        DbgTrace ("lookup asking a silent server ended {} after its abort"_f, took);
        EXPECT_LT (took, 1s);
    }
}
#endif

GTEST_TEST (Foundation_IO_Network, DNS_AddressLiteral_)
{
    Debug::TraceContextBumper ctx{"DNS_AddressLiteral_"};
    // an address looked up as a literal comes back as itself - an IPv6 one whole: before Stroika v3.0d26 only its first 8 bytes
    // came back, so ::1 came back as ::
    for (const InternetAddress& a : {V4::kLocalhost, V6::kLocalhost, InternetAddress{"fd7a:115c:a1e0::6701:612c"sv}}) {
        EXPECT_EQ (DNS::sThe.GetHostAddresses (a.As<String> ()), Containers::Sequence<InternetAddress>{a})
            << Characters::ToString (a).AsNarrowSDKString ();
    }
}

GTEST_TEST (Foundation_IO_Network, Test5_CIDR_)
{
    Debug::TraceContextBumper ctx{"Test5_CIDR_::DoTests_"};
    {
        CIDR cidr{"10.70.0.0/15"};
        auto cidr2 = CIDR{InternetAddress{"10.70.0.0"}, 15};
        EXPECT_TRUE (cidr == cidr2);
        EXPECT_TRUE (Characters::ToString (cidr) == "10.70.0.0/15");
        EXPECT_TRUE (cidr.GetNumberOfSignificantBits () == 15);
        EXPECT_TRUE ((cidr.GetRange () == Traversal::DiscreteRange<InternetAddress>{InternetAddress{10, 70, 0, 0}, InternetAddress{10, 71, 255, 255}}));
    }
    {
        auto cidr = CIDR{InternetAddress{"192.168.56.1"}, 24};
        EXPECT_TRUE (Characters::ToString (cidr) == "192.168.56.0/24");
    }
    {
        auto cidr = CIDR{InternetAddress{"172.28.240.1"}, 20};
        EXPECT_TRUE (Characters::ToString (cidr) == "172.28.240.0/20");
    }
    {
        auto cidr = CIDR{InternetAddress{"172.17.185.1"}, 28};
        EXPECT_TRUE (Characters::ToString (cidr) == "172.17.185.0/28");
    }
    {
        // fix for https://github.com/SophistSolutions/Stroika/issues/1041 (STK-909)
        auto cidr = CIDR{V6::kAddrAny, 64};
        EXPECT_TRUE (Characters::ToString (cidr) == "in6addr_any/64");
        EXPECT_TRUE (CIDR{cidr.As<String> ()} == cidr); // can roundtrip numeric form
    }
}

GTEST_TEST (Foundation_IO_Network, Test6_Neighbors_)
{
    Debug::TraceContextBumper ctx{"Test6_Neighbors_::DoTests_"};
    {
        IO::Network::NeighborsMonitor monitor;
        Time::TimePointSeconds        timeoutAt = (Time::GetTickCount () + Time::Duration{3s});
        while (Time::GetTickCount () < timeoutAt) {
            // Note - this try/catch is ONLY needed to workaround bug with MSFT WSL (windows subsystem for linux), and when thats fixed we can remove the try/catch -- LGP 2020-03-20
            try {
                for (NeighborsMonitor::Neighbor n : monitor.GetNeighbors ()) {
                    DbgTrace ("discovered {}"_f, n);
                }
            }
            catch ([[maybe_unused]] const filesystem::filesystem_error& e) {
#if qStroika_Platform_Linux
                if (Execution::IsA (e, errc::no_such_file_or_directory)) {
                    Stroika::Frameworks::Test::WarnTestIssue ("Ignoring NeighborsMonitor exeption on linux cuz probably WSL failure: {}"_f(
                        current_exception ())); // hopefully fixed soon on WSL - arp -a --LGP 2020-03-19
                    GTEST_SKIP () << "NeighborsMonitor unavailable (probably WSL)";
                }
#endif
                Execution::ReThrow ();
            }
        }
    }
}

GTEST_TEST (Foundation_IO_Network, GetAddressFamily_)
{
    Debug::TraceContextBumper ctx{"GetAddressFamily_"};
    // a socket reports the family it was created with - UDP and TCP, IPv4 and IPv6, not yet bound
    for (auto [family, name] :
         initializer_list<pair<SocketAddress::FamilyType, string_view>>{{SocketAddress::INET, "IPv4"sv}, {SocketAddress::INET6, "IPv6"sv}}) {
        optional<ConnectionlessSocket::Ptr> udp;
        try {
            udp = ConnectionlessSocket::New (family, Socket::DGRAM);
        }
        catch (const system_error&) {
            SkipTestPart (string{"no "} + string{name} + " sockets on this host");
            continue;
        }
        EXPECT_EQ (udp->GetAddressFamily (), family) << name << " UDP";
        EXPECT_EQ (ConnectionOrientedStreamSocket::New (family).GetAddressFamily (), family) << name << " TCP";
    }
}

GTEST_TEST (Foundation_IO_Network, InternetAddresses_Any_Bind_)
{
    Debug::TraceContextBumper ctx{"InternetAddresses_Any_Bind_"};
    // a socket binds each of InternetAddresses_Any () - so a server bound to them all starts. Before Stroika v3.0d26, where
    // the OS refuses IPv6 sockets (Linux booted with ipv6.disable=1), [::] was among them, and no such server started (#1245)
    for (const InternetAddress& a : InternetAddresses_Any ()) {
        EXPECT_NO_THROW (ConnectionlessSocket::New (SocketAddress{a, 0}.GetAddressFamily (), Socket::DGRAM).Bind (SocketAddress{a, 0}))
            << Characters::ToString (a).AsNarrowSDKString ();
    }
}

GTEST_TEST (Foundation_IO_Network, MulticastOptions_)
{
    Debug::TraceContextBumper ctx{"MulticastOptions_"};
    // set each multicast option, then read it back - on an IPv4 and an IPv6 UDP socket
    for (auto [family, name] :
         initializer_list<pair<SocketAddress::FamilyType, string_view>>{{SocketAddress::INET, "IPv4"sv}, {SocketAddress::INET6, "IPv6"sv}}) {
        optional<ConnectionlessSocket::Ptr> s;
        try {
            s = ConnectionlessSocket::New (family, Socket::DGRAM);
        }
        catch (const system_error&) {
            SkipTestPart (string{"no "} + string{name} + " UDP socket on this host");
            continue;
        }
        for (bool loop : {false, true}) {
            s->SetMulticastLoopMode (loop);
            EXPECT_EQ (s->GetMulticastLoopMode (), loop) << name;
        }
        for (uint8_t ttl : {uint8_t{3}, uint8_t{1}, uint8_t{64}}) {
            s->SetMulticastTTL (ttl);
            EXPECT_EQ (s->GetMulticastTTL (), ttl) << name;
        }
    }
}

GTEST_TEST (Foundation_IO_Network, LinkMonitor_)
{
    // LinkMonitors share one backend - on POSIX, a thread waiting on the OS's address-change notifications (on Windows an OS
    // registration, so no thread) - started by the first to add a callback, and stopped when the last goes away
    Debug::TraceContextBumper ctx{"LinkMonitor_"};
    namespace Thread = Execution::Thread;
    auto addCallback = [] (LinkMonitor& lm) -> bool {
        try {
            lm.AddCallback ([] (const LinkMonitor::Event&) {});
            return true;
        }
        catch (...) {
            Stroika::Frameworks::Test::WarnTestIssue (
                ("LinkMonitor_: cannot monitor links here: {}"_f(current_exception ())).AsNarrowSDKString ().c_str ());
            return false;
        }
    };
#if qStroika_Foundation_Execution_Thread_SupportThreadStatistics
    const Containers::Set<Thread::IDType> before{Thread::GetStatistics ().fRunningThreads};
    auto                                  newThreads = [&] () {
        return Thread::GetStatistics ().fRunningThreads.Where ([&] (Thread::IDType id) { return not before.Contains (id); }).size ();
    };
#endif
    {
        LinkMonitor lm1;
        LinkMonitor lm2;
        LinkMonitor lm3;
        if (not(addCallback (lm1) and addCallback (lm2) and addCallback (lm3))) {
            return;
        }
#if qStroika_Foundation_Execution_Thread_SupportThreadStatistics
        EXPECT_LE (newThreads (), 1u) << "three LinkMonitors share one backend";
#endif
        // a callback removed by the ID AddCallback gave it; removing it again, or one never added, does nothing
        LinkMonitor::CallbackID id = lm1.AddCallback ([] (const LinkMonitor::Event&) {});
        lm1.RemoveCallback (id);
        lm1.RemoveCallback (id);
        lm1.RemoveCallback (LinkMonitor::CallbackID{});
    }
#if qStroika_Foundation_Execution_Thread_SupportThreadStatistics
    for (Time::TimePointSeconds giveUpAt = Time::GetTickCount () + 5s; newThreads () != 0 and Time::GetTickCount () < giveUpAt;) {
        Execution::Sleep (10ms);
    }
    EXPECT_EQ (newThreads (), 0u) << "the backend stops when the last LinkMonitor goes";
#endif
    // and many come and go at once, from several threads - so starting and stopping the backend race each other
    Containers::Sequence<Thread::Ptr> churners;
    for (int t = 0; t < 4; ++t) {
        churners += Thread::New (
            [] () {
                for (int i = 0; i < 25; ++i) {
                    LinkMonitor lm;
                    lm.AddCallback ([] (const LinkMonitor::Event&) {});
                }
            },
            Thread::eAutoStart, "LinkMonitor_ churn {}"_f(t));
    }
    for (const Thread::Ptr& t : churners) {
        t.Join (5min);
    }
}

namespace {
    GTEST_TEST (Foundation_IO_Network, SocketStream)
    {
        Debug::TraceContextBumper ctx{"::SocketStream"};
        using namespace IO::Network;
        using namespace Streams;

        // both pairs equal - and can use EITHER as from and either as 'to'
        auto [writeRawSocket, readRawSocket] = ConnectionOrientedStreamSocket::NewPair (SocketAddress::INET);

        auto writeStrm = SocketStream::New (writeRawSocket); // these are both input/output streams, but we only use one side for this test
        auto readStrm  = SocketStream::New (readRawSocket);

        // completely symmetric up til now, so pick which to write to and which to read from
        auto textWriter = TextToBinary::Writer::New (writeStrm);
        auto textReader = BinaryToText::Reader::New (readStrm);

        textWriter.Write ("Hello");
        textWriter.Flush ();
        EXPECT_TRUE (writeRawSocket.IsOpen () and readRawSocket.IsOpen ());

        textWriter.Close (); // this only closes part of the source (enuf but not all) - sends socket shutdown (one sided)
        EXPECT_TRUE (not textWriter.IsOpen ());
        EXPECT_TRUE (not writeStrm.IsOpenWrite ());
        EXPECT_TRUE (writeStrm.IsOpenRead ());
        EXPECT_TRUE (writeRawSocket.IsOpen ()); // only closed when both ends of socket-stream closed

        // even though write socket is open, its send side is 'shutdown' so this read will complete
        auto readData = textReader.ReadAll ();
        EXPECT_EQ (readData, "Hello");

        // now CAN (no need) either close the writeStrm or writeRawSocket, in either order
        writeRawSocket.Close ();
        writeStrm.Close ();
        EXPECT_TRUE (not textWriter.IsOpen ());
        EXPECT_TRUE (not writeStrm.IsOpenWrite ());
        EXPECT_TRUE (not writeStrm.IsOpenRead ());
        EXPECT_TRUE (not writeRawSocket.IsOpen ());

        // reading streams and sockets still wide open
        // could close them, but no need (done automatically when we return and last reference goes out of scope)
        EXPECT_TRUE (textReader.IsOpen ());
        EXPECT_TRUE (readStrm.IsOpenWrite ());
        EXPECT_TRUE (readStrm.IsOpenRead ());
        EXPECT_TRUE (readRawSocket.IsOpen ());
        auto moreData = textReader.ReadAll (); // fine, but will be empty
        EXPECT_TRUE (moreData.empty ());
    }
    // An internally synchronized SocketStream is full duplex: a Write goes through while another thread's Read waits for data
    GTEST_TEST (Foundation_IO_Network, SocketStreamInternallySynchronizedWritesWhileAReadWaits_)
    {
        Debug::TraceContextBumper ctx{"SocketStreamInternallySynchronizedWritesWhileAReadWaits_"};
        using namespace IO::Network;
        auto [mySocket, peerSocket]   = ConnectionOrientedStreamSocket::NewPair (SocketAddress::INET);
        SocketStream::Ptr      s      = SocketStream::New (Execution::eInternallySynchronized, mySocket);
        constexpr byte         kHi_[] = {byte{'h'}, byte{'i'}};
        Execution::Thread::Ptr reader = Execution::Thread::New (
            [&] () {
                byte buf[1];
                (void)s.ReadBlocking (span{buf}); // waits: the peer sends nothing till the write below is done
            },
            Execution::Thread::eAutoStart);
        Execution::Sleep (250ms); // give the read time to start waiting
        Execution::Thread::Ptr writer = Execution::Thread::New ([&] () { s.Write (span{kHi_}); }, Execution::Thread::eAutoStart);
        try {
            writer.WaitForDone (5s);
        }
        catch (...) {
            ADD_FAILURE () << "the Write waited for the other thread's Read";
        }
        // the peer answers, so the read returns - and a write that waited for it then goes through
        peerSocket.Write (span{kHi_});
        reader.WaitForDone ();
        writer.WaitForDone ();
        // what the Write sent arrived
        byte   got[2]{};
        size_t n = 0;
        while (n < size (got)) {
            n += peerSocket.Read (span{got}.subspan (n)).size ();
        }
        EXPECT_EQ (got[0], byte{'h'});
        EXPECT_EQ (got[1], byte{'i'});
    }
    // A socket stream's input ends at the peer's close (its FIN), a TCP connection's only end: so EndedCleanly () says it ended
    // cleanly, once it has - also made internally synchronized
    GTEST_TEST (Foundation_IO_Network, SocketStreamEndedCleanly_)
    {
        Debug::TraceContextBumper ctx{"SocketStreamEndedCleanly_"};
        using namespace IO::Network;
        for (Execution::InternallySynchronized sync : {Execution::eNotKnownInternallySynchronized, Execution::eInternallySynchronized}) {
            auto [mySocket, peerSocket] = ConnectionOrientedStreamSocket::NewPair (SocketAddress::INET);
            mySocket.SetReceiveTimeout (10s); // a failure here fails the test, not hangs it
            SocketStream::Ptr s = SocketStream::New (sync, mySocket);
            peerSocket.Write (as_bytes (span{"Hello"sv}));
            peerSocket.Close ();
            EXPECT_FALSE (s.EndedCleanly ()) << "not read to its end yet";
            string received;
            byte   buf[2];
            for (span<byte> r; not(r = s.ReadBlocking (span{buf})).empty ();) {
                received.append (reinterpret_cast<const char*> (r.data ()), r.size ());
            }
            EXPECT_EQ (received, "Hello");
            EXPECT_TRUE (s.EndedCleanly ());
        }
    }
}

namespace {
    // ConnectionOrientedMasterSocket::BindFlags: each test binds listeners on loopback, at a port the OS picked
    namespace ListenerBind_ {
        using ConnectionOrientedMasterSocket::BindFlags;
        ConnectionOrientedMasterSocket::Ptr Listen_ (const SocketAddress& addr, BindFlags flags = {})
        {
            ConnectionOrientedMasterSocket::Ptr s = ConnectionOrientedMasterSocket::New (SocketAddress::INET, Socket::STREAM);
            s.Bind (addr, flags);
            s.Listen (32);
            return s;
        }
        SocketAddress FreshAddress_ ()
        {
            return *Listen_ (SocketAddress{V4::kLocalhost, 0}).GetLocalAddress ();
        }
        // a listener on addr takes a connection and closes it first - so its end waits in TIME_WAIT - then itself closes
        void LeaveOldConnections_ (const SocketAddress& addr)
        {
            ConnectionOrientedMasterSocket::Ptr l = Listen_ (addr);
            ConnectionOrientedStreamSocket::Ptr c = ConnectionOrientedStreamSocket::New (SocketAddress::INET, Socket::STREAM);
            c.Connect (addr);
            l.Accept ().Close ();
            Execution::Sleep (100ms); // the server's close arrives first
            c.Close ();
            l.Close ();
        }
        // the error a bind attempt threw - or nullopt if it bound
        optional<error_code> BindError_ (const SocketAddress& addr, BindFlags flags)
        {
            try {
                Listen_ (addr, flags);
                return nullopt;
            }
            catch (const system_error& e) {
                return e.code ();
            }
        }
    }

    // A listener binds at once though an earlier one's connections are still closing - so a server restarts at once. Before
    // Stroika v3.0d26, POSIX refused (address in use) for a minute or so: Bind set no SO_REUSEADDR unless asked.
    GTEST_TEST (Foundation_IO_Network, ListenerBind_DespiteOldConnections_)
    {
        Debug::TraceContextBumper ctx{"ListenerBind_DespiteOldConnections_"};
        using namespace ListenerBind_;
        SocketAddress addr = FreshAddress_ ();
        LeaveOldConnections_ (addr);
        EXPECT_NO_THROW (Listen_ (addr));
    }

    // fBindDespiteOldConnections = false: POSIX refuses while old connections close; Windows cannot - it always binds
    GTEST_TEST (Foundation_IO_Network, ListenerBind_NotDespiteOldConnections_)
    {
        Debug::TraceContextBumper ctx{"ListenerBind_NotDespiteOldConnections_"};
        using namespace ListenerBind_;
        SocketAddress addr = FreshAddress_ ();
        LeaveOldConnections_ (addr);
        optional<error_code> e = BindError_ (addr, BindFlags{.fBindDespiteOldConnections = false});
        ASSERT_TRUE (e.has_value ());
#if qStroika_Platform_Windows
        EXPECT_EQ (*e, errc::operation_not_supported) << e->message ();
#else
        EXPECT_EQ (*e, errc::address_in_use) << e->message ();
#endif
    }

    // A live listener that did not consent to share keeps its address - from one that did not ask, and from one that did
    GTEST_TEST (Foundation_IO_Network, ListenerBind_NotShared_)
    {
        Debug::TraceContextBumper ctx{"ListenerBind_NotShared_"};
        using namespace ListenerBind_;
        SocketAddress                       addr  = FreshAddress_ ();
        ConnectionOrientedMasterSocket::Ptr first = Listen_ (addr);
        EXPECT_TRUE (BindError_ (addr, BindFlags{}).has_value ());
        EXPECT_TRUE (BindError_ (addr, BindFlags{.fShareWithCooperatingSockets = true}).has_value ());
    }

    // Listeners that ALL consent share the address, and between them take every connection (which one gets each: the OS's choice)
    GTEST_TEST (Foundation_IO_Network, ListenerBind_Shared_)
    {
        Debug::TraceContextBumper ctx{"ListenerBind_Shared_"};
        using namespace ListenerBind_;
        SocketAddress                       addr   = FreshAddress_ ();
        ConnectionOrientedMasterSocket::Ptr first  = Listen_ (addr, BindFlags{.fShareWithCooperatingSockets = true});
        ConnectionOrientedMasterSocket::Ptr second = Listen_ (addr, BindFlags{.fShareWithCooperatingSockets = true});
        EXPECT_TRUE (BindError_ (addr, BindFlags{}).has_value ()); // one that did not consent cannot join them
        constexpr unsigned int                                    kConnections_ = 24;
        unsigned int                                              byFirst{};
        unsigned int                                              bySecond{};
        Containers::Sequence<ConnectionOrientedStreamSocket::Ptr> clients;
        Containers::Sequence<ConnectionOrientedStreamSocket::Ptr> accepted;
        Execution::WaitForIOReady<ConnectionOrientedMasterSocket::Ptr> ready{Containers::Sequence<ConnectionOrientedMasterSocket::Ptr>{first, second}};
        for (unsigned int i = 0; i < kConnections_; ++i) {
            ConnectionOrientedStreamSocket::Ptr c = ConnectionOrientedStreamSocket::New (SocketAddress::INET, Socket::STREAM);
            c.Connect (addr);
            clients += c;
            for (const ConnectionOrientedMasterSocket::Ptr& l : ready.Wait (10s)) {
                accepted += l.Accept ();
                ++(l.GetNativeSocket () == first.GetNativeSocket () ? byFirst : bySecond);
                break;
            }
        }
        DbgTrace ("{} connections: {} to the first listener, {} to the second"_f, kConnections_, byFirst, bySecond);
        EXPECT_EQ (byFirst + bySecond, kConnections_);
#if qStroika_Platform_Linux
        EXPECT_TRUE (byFirst > 0 and bySecond > 0) << byFirst << " / " << bySecond; // Linux spreads them
#endif
    }

    // A combination the OS cannot honor throws
    GTEST_TEST (Foundation_IO_Network, ListenerBind_NotSupported_)
    {
        Debug::TraceContextBumper ctx{"ListenerBind_NotSupported_"};
        using namespace ListenerBind_;
#if qStroika_Platform_Windows
        constexpr BindFlags kNotSupported_{.fBindDespiteOldConnections = false}; // Windows always binds despite them
#else
        constexpr BindFlags kNotSupported_{.fBindDespiteOldConnections = false, .fShareWithCooperatingSockets = true}; // SO_REUSEPORT does
#endif
        optional<error_code> e = BindError_ (FreshAddress_ (), kNotSupported_);
        ASSERT_TRUE (e.has_value ());
        EXPECT_EQ (*e, errc::operation_not_supported) << e->message ();
    }

    // ConnectionlessSocket::BindFlags: sharing an address takes BOTH sockets' consent
    GTEST_TEST (Foundation_IO_Network, UDPBind_)
    {
        Debug::TraceContextBumper ctx{"UDPBind_"};
        using ConnectionlessSocket::BindFlags;
        auto bound = [] (const SocketAddress& addr, BindFlags flags = {}) {
            ConnectionlessSocket::Ptr s = ConnectionlessSocket::New (SocketAddress::INET, Socket::DGRAM);
            s.Bind (addr, flags);
            return s;
        };
        auto binds = [&] (const SocketAddress& addr, BindFlags flags) {
            try {
                bound (addr, flags);
                return true;
            }
            catch (const system_error&) {
                return false;
            }
        };
        SocketAddress addr = *bound (SocketAddress{V4::kLocalhost, 0}).GetLocalAddress ();
        {
            ConnectionlessSocket::Ptr first = bound (addr);
            EXPECT_FALSE (binds (addr, BindFlags{}));
            EXPECT_FALSE (binds (addr, BindFlags{.fShareWithCooperatingSockets = true}));
        }
        {
            ConnectionlessSocket::Ptr first  = bound (addr, BindFlags{.fShareWithCooperatingSockets = true});
            ConnectionlessSocket::Ptr second = bound (addr, BindFlags{.fShareWithCooperatingSockets = true});
            EXPECT_FALSE (binds (addr, BindFlags{}));
        }
    }

    // Code written before Stroika v3.0d26 - Socket::BindFlags - still compiles, and converts to each kind's BindFlags
    GTEST_TEST (Foundation_IO_Network, DeprecatedBindFlags_)
    {
        Debug::TraceContextBumper ctx{"DeprecatedBindFlags_"};
        DISABLE_COMPILER_MSC_WARNING_START (4996);
        DISABLE_COMPILER_GCC_WARNING_START ("GCC diagnostic ignored \"-Wdeprecated-declarations\"");
        DISABLE_COMPILER_CLANG_WARNING_START ("clang diagnostic ignored \"-Wdeprecated-declarations\"");
        ConnectionOrientedMasterSocket::BindFlags listening = Socket::BindFlags{.fSO_REUSEADDR = false};
        EXPECT_TRUE (listening.fBindDespiteOldConnections); // always now
        EXPECT_FALSE (listening.fShareWithCooperatingSockets);
        ConnectionlessSocket::BindFlags udp = Socket::BindFlags{.fSO_REUSEADDR = true};
        EXPECT_TRUE (udp.fShareWithCooperatingSockets);
        ConnectionlessSocket::Ptr s = ConnectionlessSocket::New (SocketAddress::INET, Socket::DGRAM);
        s.Bind (SocketAddress{V4::kLocalhost, 0}, Socket::BindFlags{.fSO_REUSEADDR = true});
        DISABLE_COMPILER_MSC_WARNING_END (4996);
        DISABLE_COMPILER_GCC_WARNING_END ("GCC diagnostic ignored \"-Wdeprecated-declarations\"");
        DISABLE_COMPILER_CLANG_WARNING_END ("clang diagnostic ignored \"-Wdeprecated-declarations\"");
    }

#if qStroika_Platform_Linux
    // Out of file descriptors, Accept fails and leaves its connection queued: the Listener pauses between tries, rather than
    // spinning at full CPU, and takes the connection once a descriptor frees.
    // Linux only: macOS's accept drops the connection instead (seen with macOS 26), leaving nothing to spin on, or to take later.
    GTEST_TEST (Foundation_IO_Network, ListenerOutOfDescriptors_)
    {
        Debug::TraceContextBumper ctx{"ListenerOutOfDescriptors_"};
        if (Debug::kBuiltWithUndefinedBehaviorSanitizer) {
            GTEST_SKIP () << "the undefined behavior sanitizer's vptr check opens a pipe, and fails out of descriptors";
        }
        if (Debug::IsRunningUnderValgrind ()) {
            GTEST_SKIP () << "valgrind emulates RLIMIT_NOFILE: an accept over it takes the connection and closes it";
        }
        SocketAddress addr = ListenerBind_::FreshAddress_ ();
        Execution::Synchronized<vector<ConnectionOrientedStreamSocket::Ptr>> acceptedConnections; // kept open: none closes behind the test's back
        Execution::WaitableEvent accepted;
        Listener                 listener{addr, [&] (const ConnectionOrientedStreamSocket::Ptr& s) {
                              acceptedConnections.rwget ()->push_back (s);
                              accepted.Set ();
                                          }};

        // first, one connection accepted as usual, so the listening thread is waiting: its first wait opens a descriptor of its
        // own, which must not take the one this test leaves for the client
        ConnectionOrientedStreamSocket::Ptr first = ConnectionOrientedStreamSocket::New (SocketAddress::INET, Socket::STREAM);
        first.Connect (addr);
        ASSERT_NO_THROW (accepted.Wait (5s));
        accepted.Reset ();

        // lower the process's descriptor limit to just above those open, and use up all but one
        ::rlimit saved{};
        ASSERT_EQ (::getrlimit (RLIMIT_NOFILE, &saved), 0);
        int lowestFree = ::open ("/dev/null", O_RDONLY);
        ASSERT_GE (lowestFree, 0);
        ::close (lowestFree);
        ::rlimit lowered = saved;
        lowered.rlim_cur = lowestFree + 8;
        vector<int> hogs;
        auto        release = [&] () {
            for (int fd : hogs) {
                ::close (fd);
            }
            hogs.clear ();
            ::setrlimit (RLIMIT_NOFILE, &saved);
        };
        [[maybe_unused]] auto&& cleanup = Execution::Finally ([&] () noexcept { release (); });
        ASSERT_EQ (::setrlimit (RLIMIT_NOFILE, &lowered), 0);
        for (int fd; (fd = ::open ("/dev/null", O_RDONLY)) >= 0;) {
            hogs.push_back (fd);
        }
        ASSERT_EQ (errno, EMFILE);
        ASSERT_FALSE (hogs.empty ());
        ::close (hogs.back ());
        hogs.pop_back ();

        // the client takes the last descriptor, so the Listener's Accept fails (EMFILE)
        ConnectionOrientedStreamSocket::Ptr client = ConnectionOrientedStreamSocket::New (SocketAddress::INET, Socket::STREAM);
        client.Connect (addr);
        auto cpuTime = [] () {
            ::rusage u{};
            ::getrusage (RUSAGE_SELF, &u);
            return Time::DurationSeconds{u.ru_utime.tv_sec + u.ru_stime.tv_sec + (u.ru_utime.tv_usec + u.ru_stime.tv_usec) / 1e6};
        };
        Time::DurationSeconds  cpuBefore = cpuTime ();
        Time::TimePointSeconds startedAt = Time::GetTickCount ();
        Execution::Sleep (1s);
        Time::DurationSeconds cpuUsed = cpuTime () - cpuBefore;
        Time::DurationSeconds elapsed = Time::GetTickCount () - startedAt;
        EXPECT_FALSE (accepted.PeekIsSet ());
        EXPECT_LT (cpuUsed, elapsed / 4) << "spun: " << cpuUsed.count () << " s of CPU in " << elapsed.count () << " s";

        release (); // a descriptor frees: the Listener takes the waiting connection
        EXPECT_NO_THROW (accepted.Wait (5s));
    }
#endif

    GTEST_TEST (Foundation_IO_Network, SocketReadSeesAnAbortBeforeIt_)
    {
        Debug::TraceContextBumper           ctx{"SocketReadSeesAnAbortBeforeIt_"};
        ConnectionOrientedMasterSocket::Ptr listener = ListenerBind_::Listen_ (SocketAddress{V4::kLocalhost, 0});
        ConnectionOrientedStreamSocket::Ptr client   = ConnectionOrientedStreamSocket::New (SocketAddress::INET, Socket::STREAM);
        client.Connect (*listener.GetLocalAddress ());
        ConnectionOrientedStreamSocket::Ptr server = listener.Accept ();
        Stroika::Frameworks::Test::ExpectAbortEnds (
            [&] () {
                byte buf[10];
                (void)server.Read (span{buf}); // blocks: the client sends nothing
            },
            [&] () {
                // called only if the abort did not end the read: closing the client's end makes the read see the end of the
                // stream, and return
                client.Close ();
            });
    }
#if qStroika_Platform_POSIX
    // not on Windows: there a send to a peer on loopback that never reads takes even 64MB at once, so it cannot be made to block
    GTEST_TEST (Foundation_IO_Network, SocketWriteSeesAnAbortBeforeIt_)
    {
        Debug::TraceContextBumper           ctx{"SocketWriteSeesAnAbortBeforeIt_"};
        ConnectionOrientedMasterSocket::Ptr listener = ListenerBind_::Listen_ (SocketAddress{V4::kLocalhost, 0});
        ConnectionOrientedStreamSocket::Ptr client   = ConnectionOrientedStreamSocket::New (SocketAddress::INET, Socket::STREAM);
        client.Connect (*listener.GetLocalAddress ());
        ConnectionOrientedStreamSocket::Ptr server = listener.Accept ();
        // 64MB of zeros: more than both sides' socket buffers hold. Made out here, not in io: in an unoptimized build, libc++'s vector
        // constructs and destroys its elements one call at a time - even bytes, whose destruction does nothing - which for 64MB is
        // slow (@see ExpectAbortEnds on why io does only the call)
        const vector<byte> lots (64 * 1024 * 1024);
        Stroika::Frameworks::Test::ExpectAbortEnds (
            [&] () {
                server.Write (span{lots}); // blocks: the buffers fill, and the client never reads
            },
            [&] () {
                // called only if the abort did not end the write: closing the client's end makes the write fail, which ends it
                client.Close ();
            },
            Stroika::Frameworks::Test::IfTheCallReturns::eSkipWithWarning); // the OS can grow its buffers past 64MB
    }
#endif
    // A write to a connection the peer has closed throws - and raises no SIGPIPE, whose default action would end this program
    // (which leaves SIGPIPE's action as it is). The first writes can succeed, till the peer's reset arrives.
    GTEST_TEST (Foundation_IO_Network, SocketWriteToAPeerThatClosedThrows_)
    {
        Debug::TraceContextBumper           ctx{"SocketWriteToAPeerThatClosedThrows_"};
        ConnectionOrientedMasterSocket::Ptr listener = ListenerBind_::Listen_ (SocketAddress{V4::kLocalhost, 0});
        ConnectionOrientedStreamSocket::Ptr client   = ConnectionOrientedStreamSocket::New (SocketAddress::INET, Socket::STREAM);
        client.Connect (*listener.GetLocalAddress ());
        listener.Accept ().Close ();
        const std::byte kData_[1024]{};
        unsigned int    failures = 0;
        for (Time::TimePointSeconds giveUpAt = Time::GetTickCount () + 10s; failures < 3 and Time::GetTickCount () < giveUpAt;) {
            try {
                client.Write (span{kData_});
            }
            catch (const system_error&) {
                ++failures;
            }
            Execution::Sleep (1ms);
        }
        EXPECT_EQ (failures, 3u);
    }
    GTEST_TEST (Foundation_IO_Network, SocketReceiveFromSeesAnAbortBeforeIt_)
    {
        Debug::TraceContextBumper ctx{"SocketReceiveFromSeesAnAbortBeforeIt_"};
        ConnectionlessSocket::Ptr receiver = ConnectionlessSocket::New (SocketAddress::INET, Socket::DGRAM);
        receiver.Bind (SocketAddress{V4::kLocalhost, 0});
        // read here, not in the stop lambda below: stop runs while the io lambda's thread is still using receiver
        const SocketAddress       to     = *receiver.GetLocalAddress ();
        ConnectionlessSocket::Ptr sender = ConnectionlessSocket::New (SocketAddress::INET, Socket::DGRAM);
        for (bool askPacketInfo : {false, true}) { // ReceiveFrom receives in two ways - without packetInfo, and with it: test both
            Stroika::Frameworks::Test::ExpectAbortEnds (
                [&] () {
                    byte                                       buf[16];
                    optional<ConnectionlessSocket::PacketInfo> info;
                    // blocks: nothing is sent to receiver, and ReceiveFrom has no timeout
                    (void)receiver.ReceiveFrom (buf, 0, nullptr, askPacketInfo ? &info : nullptr);
                },
                [&] () {
                    // called only if the abort did not end the receive: a datagram to receive lets it return
                    const byte kHi[]{byte{'h'}, byte{'i'}};
                    sender.SendTo (kHi, to);
                });
        }
    }
#if qStroika_Platform_POSIX
    // not on Windows: there a connection to a full queue is refused at once (listen's docs), so a Connect cannot be made to wait
    GTEST_TEST (Foundation_IO_Network, SocketConnectSeesAnAbortBeforeIt_)
    {
        Debug::TraceContextBumper ctx{"SocketConnectSeesAnAbortBeforeIt_"};
        // a listener whose queue of connections not yet accepted is full: Linux and BSD then drop a new connection's first
        // packet (SYN), so its Connect waits - till the queue has room, and the client tries again
        ConnectionOrientedMasterSocket::Ptr listener = ConnectionOrientedMasterSocket::New (SocketAddress::INET, Socket::STREAM);
        listener.Bind (SocketAddress{V4::kLocalhost, 0});
        listener.Listen (1);
        const SocketAddress                         addr = *listener.GetLocalAddress ();
        vector<ConnectionOrientedStreamSocket::Ptr> queued;
        while (true) {
            ConnectionOrientedStreamSocket::Ptr c = ConnectionOrientedStreamSocket::New (SocketAddress::INET, Socket::STREAM);
            try {
                c.Connect (addr, 500ms); // the client tries again only after a second
            }
            catch (...) {
                break; // full
            }
            queued.push_back (c);
            if (queued.size () > 100) {
                Stroika::Frameworks::Test::WarnTestIssue ("SocketConnectSeesAnAbortBeforeIt_: the listener's queue never filled");
                return;
            }
        }
        ConnectionOrientedStreamSocket::Ptr client = ConnectionOrientedStreamSocket::New (SocketAddress::INET, Socket::STREAM);
        Stroika::Frameworks::Test::ExpectAbortEnds (
            [&] () {
                client.Connect (addr); // blocks: the listener's queue is full, and this Connect has no timeout
            },
            [&] () {
                // called only if the abort did not end the connect: accepting the queued connections makes room in the queue,
                // so the client's next try connects
                for (size_t i = 0; i < queued.size (); ++i) {
                    (void)listener.Accept ();
                }
            });
    }
#endif
#if qStroika_Platform_Windows
    // Windows' test of a Connect that waits. On Windows a connection to a full listen queue is refused at once (listen's docs),
    // so - unlike SocketConnectSeesAnAbortBeforeIt_ on POSIX - this one has to connect to an address that never answers.
    GTEST_TEST (Foundation_IO_Network, SocketConnectToAnAddressThatNeverAnswersSeesAnAbort_)
    {
        Debug::TraceContextBumper ctx{"SocketConnectToAnAddressThatNeverAnswersSeesAnAbort_"};
        // 192.0.2.1 is in TEST-NET-1, reserved for documentation (RFC 5737): no host has it, so nothing answers a connection
        // to it, and a connect waits till the OS gives up - unless the network says at once that it cannot reach the address
        const SocketAddress addr{InternetAddress{192, 0, 2, 1}, 80};
        {
            ConnectionOrientedStreamSocket::Ptr probe = ConnectionOrientedStreamSocket::New (SocketAddress::INET, Socket::STREAM);
            const Time::TimePointSeconds        start = Time::GetTickCount ();
            try {
                probe.Connect (addr, 1s);
            }
            catch (...) {
                // timed out - as expected - or refused at once; the time it took says which
            }
            if (Time::GetTickCount () - start < 500ms) {
                GTEST_SKIP () << "this network answers a connection to 192.0.2.1 at once, so a Connect to it cannot be made to wait";
            }
        }
        ConnectionOrientedStreamSocket::Ptr client = ConnectionOrientedStreamSocket::New (SocketAddress::INET, Socket::STREAM);
        Stroika::Frameworks::Test::ExpectAbortEnds (
            [&] () {
                client.Connect (addr); // blocks: nothing answers, and this Connect has no timeout
            },
            [&] () {
                // called only if the abort did not end the connect: nothing can end it sooner than the OS giving up on the
                // address, so this lets that happen
            });
    }
#endif
    GTEST_TEST (Foundation_IO_Network, SocketAcceptSeesAnAbortBeforeIt_)
    {
        Debug::TraceContextBumper           ctx{"SocketAcceptSeesAnAbortBeforeIt_"};
        ConnectionOrientedMasterSocket::Ptr listener = ListenerBind_::Listen_ (SocketAddress{V4::kLocalhost, 0});
        const SocketAddress                 addr     = *listener.GetLocalAddress ();
        ConnectionOrientedStreamSocket::Ptr client   = ConnectionOrientedStreamSocket::New (SocketAddress::INET, Socket::STREAM);
        Stroika::Frameworks::Test::ExpectAbortEnds (
            [&] () {
                (void)listener.Accept (); // blocks: no one connects
            },
            [&] () {
                // called only if the abort did not end the accept: a connection to accept lets it return
                client.Connect (addr);
            });
        // and one that takes a connection leaves both sockets blocking, as they were
        ConnectionOrientedStreamSocket::Ptr client2 = ConnectionOrientedStreamSocket::New (SocketAddress::INET, Socket::STREAM);
        client2.Connect (addr);
        ConnectionOrientedStreamSocket::Ptr server = listener.Accept ();
#if qStroika_Platform_POSIX
        EXPECT_EQ (::fcntl (listener.GetNativeSocket (), F_GETFL) & O_NONBLOCK, 0);
        EXPECT_EQ (::fcntl (server.GetNativeSocket (), F_GETFL) & O_NONBLOCK, 0);
#endif
    }

#if qStroika_Platform_POSIX
    // A socket numbered FD_SETSIZE (1024) or more - in a process with that many files open, where its limit allows that (docker's
    // does) - connects with a timeout, and says what it can read, as any other: no wait uses select (), whose fd_set holds only
    // FD_SETSIZE descriptors - for such a socket, FD_SET writes past it
    GTEST_TEST (Foundation_IO_Network, SocketNumberedAboveFD_SETSIZE_)
    {
        Debug::TraceContextBumper           ctx{"SocketNumberedAboveFD_SETSIZE_"};
        ConnectionOrientedMasterSocket::Ptr listener = ListenerBind_::Listen_ (SocketAddress{V4::kLocalhost, 0});
        SocketAddress                       addr     = *listener.GetLocalAddress ();

        // room above FD_SETSIZE, and every descriptor below it taken - so the next sockets are numbered FD_SETSIZE or more
        constexpr rlim_t kNeeded_ = FD_SETSIZE + 16;
        ::rlimit         saved{};
        ASSERT_EQ (::getrlimit (RLIMIT_NOFILE, &saved), 0);
        if (saved.rlim_cur != RLIM_INFINITY and saved.rlim_cur < kNeeded_) {
            ::rlimit raised = saved;
            raised.rlim_cur = kNeeded_;
            if (::setrlimit (RLIMIT_NOFILE, &raised) != 0) {
                GTEST_SKIP () << "the open-files limit (soft " << saved.rlim_cur << ", hard " << saved.rlim_max << ") cannot be raised to " << kNeeded_;
            }
        }
        vector<int>             fillers;
        [[maybe_unused]] auto&& cleanup = Execution::Finally ([&] () noexcept {
            for (int fd : fillers) {
                ::close (fd);
            }
            ::setrlimit (RLIMIT_NOFILE, &saved);
        });
        while (fillers.empty () or fillers.back () < FD_SETSIZE - 1) {
            int fd = ::open ("/dev/null", O_RDONLY);
            ASSERT_GE (fd, 0);
            fillers.push_back (fd);
        }

        ConnectionOrientedStreamSocket::Ptr client = ConnectionOrientedStreamSocket::New (SocketAddress::INET, Socket::STREAM);
        ASSERT_GE (client.GetNativeSocket (), FD_SETSIZE);
        client.Connect (addr, 10s);
        ConnectionOrientedStreamSocket::Ptr server = listener.Accept ();
        ASSERT_GE (server.GetNativeSocket (), FD_SETSIZE);
        EXPECT_FALSE (server.AvailableToRead ().has_value ()); // nothing sent yet
        const std::byte kSent_[]{std::byte{1}, std::byte{2}, std::byte{3}};
        client.Write (span{kSent_});
        optional<size_t> available;
        for (Time::TimePointSeconds giveUpAt = Time::GetTickCount () + 10s;
             not(available = server.AvailableToRead ()).has_value () and Time::GetTickCount () < giveUpAt;) {
            Execution::Sleep (10ms);
        }
        EXPECT_EQ (available, std::size (kSent_));
    }
#endif

    // ReadNonBlocking () reports there being nothing to read yet as the unexpected Streams::EWouldBlock, and what was sent once it arrives
    GTEST_TEST (Foundation_IO_Network, ConnectionOrientedStreamSocket_ReadNonBlocking_WouldBlock_)
    {
        Debug::TraceContextBumper ctx{"ConnectionOrientedStreamSocket_ReadNonBlocking_WouldBlock_"};
        using namespace ListenerBind_;
        ConnectionOrientedMasterSocket::Ptr listener = Listen_ (SocketAddress{V4::kLocalhost, 0});
        ConnectionOrientedStreamSocket::Ptr client   = ConnectionOrientedStreamSocket::New (SocketAddress::INET, Socket::STREAM);
        client.Connect (*listener.GetLocalAddress (), 10s);
        ConnectionOrientedStreamSocket::Ptr server = listener.Accept ();
        std::byte                           buf[16];
        // (an expected<..., EWouldBlock> cannot be assigned to - the exception holds a mutex - so each result is its own variable)
        auto nothingYet = server.ReadNonBlocking (span{buf});
        ASSERT_FALSE (nothingYet.has_value ());
        EXPECT_THROW (Execution::ThrowIfFailed (nothingYet), Streams::EWouldBlock);
        const std::byte kSent_[]{std::byte{1}, std::byte{2}, std::byte{3}};
        client.Write (span{kSent_});
        size_t nRead{};
        for (Time::TimePointSeconds giveUpAt = Time::GetTickCount () + 10s; nRead == 0 and Time::GetTickCount () < giveUpAt;) {
            Execution::Sleep (10ms);
            if (auto r = server.ReadNonBlocking (span{buf})) {
                nRead = r->size ();
            }
        }
        EXPECT_EQ (nRead, std::size (kSent_));
        client.Close ();
        optional<size_t> atEOF;
        for (Time::TimePointSeconds giveUpAt = Time::GetTickCount () + 10s; not atEOF.has_value () and Time::GetTickCount () < giveUpAt;) {
            if (auto r = server.ReadNonBlocking (span{buf})) {
                atEOF = r->size ();
            }
            else {
                Execution::Sleep (10ms);
            }
        }
        ASSERT_TRUE (atEOF.has_value ());
        EXPECT_EQ (*atEOF, 0u); // the client closed: EOF is a value, not would-block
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
