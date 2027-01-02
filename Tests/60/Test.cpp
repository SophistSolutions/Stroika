/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
//  TEST    Frameworks::WebServer
#include "Stroika/Foundation/StroikaPreComp.h"

#include <fstream>
#include <iostream>
#include <thread>

#include "Stroika/Foundation/Common/GUID.h"
#include "Stroika/Foundation/Common/Property.h"
#include "Stroika/Foundation/Containers/KeyedCollection.h"
#include "Stroika/Foundation/Containers/Set.h"
#include "Stroika/Foundation/Cryptography/PKI/Certificate.h"
#include "Stroika/Foundation/Cryptography/Providers/OpenSSL/SocketStream.h"
#include "Stroika/Foundation/Cryptography/SSL/SocketStream.h"
#include "Stroika/Foundation/DataExchange/Compression/Deflate.h"
#include "Stroika/Foundation/DataExchange/Compression/GZip.h"
#include "Stroika/Foundation/DataExchange/Compression/ZStd.h"
#include "Stroika/Foundation/DataExchange/InternetMediaTypeRegistry.h"
#include "Stroika/Foundation/DataExchange/JSON/Patch.h"
#include "Stroika/Foundation/DataExchange/ObjectVariantMapper.h"
#include "Stroika/Foundation/DataExchange/Variant/JSON/Reader.h"
#include "Stroika/Foundation/DataExchange/Variant/JSON/Writer.h"
#include "Stroika/Foundation/Debug/Assertions.h"
#include "Stroika/Foundation/Debug/Trace.h"
#include "Stroika/Foundation/Debug/Visualizations.h"
#include "Stroika/Foundation/Execution/Finally.h"
#include "Stroika/Foundation/Execution/Module.h"
#include "Stroika/Foundation/Execution/RequiredComponentMissingException.h"
#include "Stroika/Foundation/Execution/Sleep.h"
#include "Stroika/Foundation/Execution/Synchronized.h"
#include "Stroika/Foundation/Execution/ThreadPool.h"
#include "Stroika/Foundation/Execution/WaitableEvent.h"
#include "Stroika/Foundation/IO/FileSystem/TemporaryFile.h"
#include "Stroika/Foundation/IO/Network/ConnectionOrientedMasterSocket.h"
#include "Stroika/Foundation/IO/Network/HTTP/ClientErrorException.h"
#include "Stroika/Foundation/IO/Network/Transfer/Connection.h"
#include "Stroika/Foundation/Streams/BinaryToText.h"
#include "Stroika/Foundation/Streams/MemoryStream.h"

#include "Stroika/Frameworks/Test/ArchtypeClasses.h"
#include "Stroika/Frameworks/Test/TestHarness.h"
#include "Stroika/Frameworks/WebServer/ConnectionManager.h"
#include "Stroika/Frameworks/WebServer/DefaultFaultInterceptor.h"
#include "Stroika/Frameworks/WebServer/FileSystemRequestHandler.h"
#include "Stroika/Frameworks/WebServer/Router.h"

using std::byte;

using namespace Stroika::Foundation;
using namespace Stroika::Foundation::Containers;
using namespace Stroika::Foundation::Characters;
using namespace Stroika::Foundation::DataExchange;
using namespace Stroika::Foundation::Execution;
using namespace Stroika::Foundation::Memory;

using namespace Stroika::Frameworks;
using namespace Stroika::Frameworks::WebServer;

using Common::GUID;
using Debug::TraceContextBumper;
using IO::Network::HTTP::ClientErrorException;
using Memory::BLOB;
using Time::Duration;

namespace {
    namespace TestDeflateEnc1_ {
        const BLOB kDecoded = "TEST"_blob;
        // Produced with echo -n TEST | openssl zlib -e | od -t x1
        const BLOB kEncoded = "\x78\x9c\x0b\x71\x0d\x0e\x01\x00\x03\x1d\x01\x41"_blob;
    }
}

namespace {
    /*
     *  It's often helpful to structure together, routes, special interceptors, with your connection manager, to package up
     *  all the logic /options for HTTP interface.
     *
     *  This particular organization also makes it easy to save instance variables with the webserver (like a pointer to a handler)
     *  and access them from the Route handler functions.
     */
    struct MyWebServer_ {

        /**
         *  Routes specify the 'handlers' for the various web urls your webserver will support.
         */
        const Sequence<Route> kRoutes_;

        /**
         *  The connectionMgr specifies parameters that govern the behavior of your webserver.
         *  For example, caching settings go here, thread pool settings, network bindings, and so on.
         */
        ConnectionManager fConnectionMgr_;

        optional<HTTP ::TransferEncoding> fUseTransferEncoding_;

        MyWebServer_ (uint16_t portNumber, optional<HTTP::TransferEncoding> transferEncoding)
            : kRoutes_{Route{""_RegEx, [this] (Request& req, Response& res) { DefaultPage_ (req, res); }},
                       Route{"test-chunked-transfer.*"_RegEx, [] (Request& req, Response& res) { TestOptionalTransferChunking_ (req, res); }},
                       Route{HTTP::MethodsRegEx::kPost, "SetAppState"_RegEx, [this] (Message& message) { SetAppState_ (message); }},
                       Route{HTTP::MethodsRegEx::kPost, "SetAppState2"_RegEx, [this] (Message& message) { SetAppState2_ (message); }},
                       Route{"FRED"_RegEx,
                             [] (Request&, Response& response) {
                                 response.contentType = DataExchange::InternetMediaTypes::kText_PLAIN;
                                 response.write ("FRED");
                             }},
                       Route{"TEST"_RegEx,
                             [] (Request&, Response& response) {
                                 response.contentType = DataExchange::InternetMediaTypes::kText_PLAIN;
                                 response.write (TestDeflateEnc1_::kDecoded);
                             }}}
            , fConnectionMgr_{SocketAddresses (InternetAddresses_Any (), portNumber), kRoutes_}
            , fUseTransferEncoding_{transferEncoding}
        {
        }
        // Can declare arguments as Request*,Response*
        void DefaultPage_ (Request&, Response& response)
        {
            //constexpr bool kUseTransferCoding_ = true;
            //            constexpr bool kUseTransferCoding_ = false;
            //          if (kUseTransferCoding_) {
            //            response.rwHeaders ().transferEncoding = HTTP::TransferEncoding::kChunked;
            //      }
            if (fUseTransferEncoding_) {
                response.rwHeaders ().transferEncoding = *fUseTransferEncoding_;
            }
            response.contentType = DataExchange::InternetMediaTypes::kHTML;
            response.writeln ("<html><body>"sv);
            response.writeln ("<p>Hi Mom</p>"sv);
            response.writeln ("<ul>"sv);
            response.writeln ("Run the service (under the debugger if you wish)"sv);
            response.writeln ("<li>curl http://localhost:8080/ OR</li>"sv);
            response.writeln ("<li>curl http://localhost:8080/FRED OR      (to see error handling)</li>"sv);
            response.writeln ("<li>curl -H \"Content-Type: application/json\" -X POST -d '{\"AppState\":\"Start\"}' http://localhost:8080/SetAppState</li>"sv);
            response.writeln ("<li>curl http://localhost:8080/Files/index.html -v</li>"sv);
            response.writeln ("</ul>"sv);
            response.writeln ("</body></html>"sv);
        }
        static void TestOptionalTransferChunking_ (Request& request, Response& response)
        {
            if (request.url ().LookupQueryArg ("useChunked"sv) == "true"sv) {
                response.automaticTransferChunkSize = 25;
            }
            else if (request.url ().LookupQueryArg ("useChunked"sv) == "false"sv) {
                response.automaticTransferChunkSize = Response::kNoChunkedTransfer;
            }
            else {
                // default behavior...
            }
            DbgTrace ("response.automaticTransferChunkSize={}"_f, response.automaticTransferChunkSize ());
            response.contentType = DataExchange::InternetMediaTypes::kHTML;
            response.writeln ("<html><body>"sv);
            response.writeln ("<p>Hi Mom</p>"sv);
            response.writeln ("<ul>"sv);
            response.writeln ("Run the service (under the debugger if you wish)"sv);
            response.writeln ("<li>curl http://localhost:8080/ OR</li>"sv);
            response.writeln ("<li>curl http://localhost:8080/FRED OR      (to see error handling)</li>"sv);
            response.writeln ("<li>curl -H \"Content-Type: application/json\" -X POST -d '{\"AppState\":\"Start\"}' http://localhost:8080/SetAppState</li>"sv);
            response.writeln ("<li>curl http://localhost:8080/Files/index.html -v</li>"sv);
            response.writeln ("</ul>"sv);
            response.writeln ("</body></html>"sv);
        }
        void SetAppState_ (Message& message)
        {
            if (fUseTransferEncoding_) {
                message.rwResponse ().rwHeaders ().transferEncoding = *fUseTransferEncoding_;
            }
            message.rwResponse ().contentType = DataExchange::InternetMediaTypes::kHTML;
            String argsAsString               = Streams::BinaryToText::Reader::New (message.rwRequest ().GetBody ()).ReadAll ();
            message.rwResponse ().writeln ("<html><body><p>Hi SetAppState ("sv + argsAsString + ")</p></body></html>");
        }
        void SetAppState2_ (Message& message)
        {
            if (fUseTransferEncoding_) {
                message.rwResponse ().rwHeaders ().transferEncoding = *fUseTransferEncoding_;
            }
            message.rwResponse ().contentType = DataExchange::InternetMediaTypes::kText_PLAIN;
            String argsAsString               = DataExchange::Variant::JSON::Reader{}
                                                    .Read (message.rwRequest ().GetBody ())
                                                    .As<Mapping<String, DataExchange::VariantValue>> ()
                                                    .LookupChecked ("AppState", Execution::Exception<runtime_error>{"oops"})
                                                    .As<String> ();
            message.rwResponse ().write (argsAsString);
        }
    };
}

#if qStroika_HasComponent_googletest
namespace {
    GTEST_TEST (Frameworks_WebServer, SimpleStartStopServerTest)
    {
        TraceContextBumper ctx{"SimpleStartStopServerTest"};
        const auto         portNumber = 8082;
        const auto         quitAfter  = 1s;
        MyWebServer_       myWebServer{portNumber, nullopt}; // listen and dispatch while this object exists
        WaitableEvent{}.WaitQuietly (quitAfter);             // leave it running for a bit
    }
}

namespace {
    GTEST_TEST (Frameworks_WebServer, SimpleCurlTestTalk2Server)
    {
        TraceContextBumper          ctx{"SimpleCurlTestTalk2Server"};
        const IO::Network::PortType portNumber = 8082;
        MyWebServer_                myWebServer{portNumber, nullopt}; // listen and dispatch while this object exists
        try {
            auto                            c = IO::Network::Transfer::Connection::New ();
            IO::Network::Transfer::Response r = c.GET (URI{"http", URI::Authority{URI::Host{"localhost"}, portNumber}});
            EXPECT_TRUE (r.GetSucceeded ());
            EXPECT_GT (r.GetData ().size (), 1u);
            String response = r.GetDataTextInputStream ().ReadAll ();
            //DbgTrace ("response={}"_f, response);
            EXPECT_TRUE (response.StartsWith ("<html>"));
            EXPECT_TRUE (response.EndsWith ("</html>\r\n"));
        }
        catch (const RequiredComponentMissingException&) {
            DbgTrace ("ignore RequiredComponentMissingException cuz no IO::Network::Transfer::Connection factory"_f);
        }
    }
}

namespace {
    GTEST_TEST (Frameworks_WebServer, SimpleCurlTestWithChunkedEncodingResponse)
    {
        TraceContextBumper          ctx{"SimpleCurlTestWithChunkedEncodingResponse"};
        const IO::Network::PortType portNumber = 8082;
        MyWebServer_ myWebServer{portNumber, HTTP::TransferEncoding::kChunked}; // listen and dispatch while this object exists
        try {
            auto                            c = IO::Network::Transfer::Connection::New ();
            IO::Network::Transfer::Response r = c.GET (URI{"http", URI::Authority{URI::Host{"localhost"}, portNumber}});
            EXPECT_TRUE (r.GetSucceeded ());
            EXPECT_GT (r.GetData ().size (), 1u);
            //DbgTrace ("headers={}"_f, r.GetHeaders ());
            //DbgTrace ("data=byte[{}]{}"_f, r.GetData ().size (), r.GetData ());
            String response = r.GetDataTextInputStream ().ReadAll ();
            //DbgTrace ("response={}"_f, response);
            EXPECT_TRUE (response.StartsWith ("<html>"));
            EXPECT_TRUE (response.EndsWith ("</html>\r\n"));
        }
        catch (const RequiredComponentMissingException&) {
            DbgTrace ("ignore RequiredComponentMissingException cuz no IO::Network::Transfer::Connection factory"_f);
        }
    }
}

namespace {
    GTEST_TEST (Frameworks_WebServer, TestPOST)
    {
        TraceContextBumper          ctx{"TestPOST"};
        const IO::Network::PortType portNumber = 8082;
        MyWebServer_                myWebServer{portNumber, nullopt}; // listen and dispatch while this object exists
        try {
            auto c = IO::Network::Transfer::Connection::New ();
            using namespace DataExchange;
            using DataExchange::VariantValue;
            auto                            arg    = VariantValue{Mapping<String, VariantValue>{{"AppState", "Start"}}};
            auto                            toJson = [] (const VariantValue& v) { return Variant::JSON::Writer{}.WriteAsBLOB (v); };
            IO::Network::Transfer::Response r = c.POST (URI{"http", URI::Authority{URI::Host{"localhost"}, portNumber}, "/SetAppState2"sv},
                                                        TypedBLOB{toJson (arg), DataExchange::InternetMediaTypes::kJSON});
            EXPECT_TRUE (r.GetSucceeded ());
            EXPECT_GT (r.GetData ().size (), 1u);
            String response = r.GetDataTextInputStream ().ReadAll ();
            //DbgTrace ("response={}"_f, response);
            EXPECT_EQ (response, "Start");
        }
        catch (const RequiredComponentMissingException&) {
            DbgTrace ("ignore RequiredComponentMissingException cuz no IO::Network::Transfer::Connection factory"_f);
        }
    }
}

namespace {
    GTEST_TEST (Frameworks_WebServer, TestEncContent)
    {
        TraceContextBumper ctx{"TestEncContent"};
        // @todo add tests with different flags about allowed compression - and add asserts about returned content-encoding headers.
        /// @todo - add tests with different Accept-Encoding headers

        if constexpr (Compression::Deflate::kSupported) { // without zlib the server just sends the body uncompressed
            EXPECT_EQ (Compression::Deflate::Compress::New ().Transform (TestDeflateEnc1_::kDecoded), TestDeflateEnc1_::kEncoded);
        }
        const IO::Network::PortType portNumber = 8082;
        MyWebServer_                myWebServer{portNumber, nullopt}; // listen and dispatch while this object exists
        try {
            auto                            c = IO::Network::Transfer::Connection::New ();
            IO::Network::Transfer::Response r = c.GET (URI{"http", URI::Authority{URI::Host{"localhost"}, portNumber}, "/TEST"sv});
            EXPECT_TRUE (r.GetSucceeded ());
            EXPECT_GT (r.GetData ().size (), 1u);
            String response = r.GetDataTextInputStream ().ReadAll ();
            //DbgTrace ("response={}"_f, response);
            EXPECT_EQ (response, "TEST");
            // @todo enhance this test so we force accept-encoding none, and force accept-endcing : deflate, and check raw
            // result???
        }
        catch (const RequiredComponentMissingException&) {
            DbgTrace ("ignore RequiredComponentMissingException cuz no IO::Network::Transfer::Connection factory"_f);
        }
    }
}

namespace {
    GTEST_TEST (Frameworks_WebServer, TestChunkedTransfer_)
    {
        TraceContextBumper ctx{"TestChunkedTransfer_"};

        // @todo add tests with different flags about allowed compression - and add asserts about returned content-encoding headers.
        const IO::Network::PortType portNumber = 8082;
        MyWebServer_                myWebServer{portNumber, nullopt}; // listen and dispatch while this object exists
        try {
            auto c = IO::Network::Transfer::Connection::New ();
            {
                IO::Network::Transfer::Response r =
                    c.GET (URI{"http", URI::Authority{URI::Host{"localhost"}, portNumber}, "/test-chunked-transfer"sv});
                EXPECT_TRUE (r.GetSucceeded ());
                EXPECT_GT (r.GetData ().size (), 100u);
                //DbgTrace ("respheaders={}"_f, r.GetHeaders ());
            }
            {
                c = IO::Network::Transfer::Connection::New ();
                IO::Network::Transfer::Response r =
                    c.GET (URI{"http", URI::Authority{URI::Host{"localhost"}, portNumber}, "/test-chunked-transfer", "useChunked=true"sv});
                EXPECT_TRUE (r.GetSucceeded ());
                //DbgTrace ("respheaders={}"_f, r.GetHeaders ());
                EXPECT_TRUE (r.GetHeaders ().LookupOne (String{IO::Network::HTTP::HeaderName::kTransferEncoding}).value_or (String{}).Contains ("chunked"));
                EXPECT_GT (r.GetData ().size (), 100u);
            }
            {
                IO::Network::Transfer::Response r =
                    c.GET (URI{"http", URI::Authority{URI::Host{"localhost"}, portNumber}, "/test-chunked-transfer", "useChunked=false"sv});
                //DbgTrace ("respheaders={}"_f, r.GetHeaders ());
                EXPECT_TRUE (r.GetSucceeded ());
                EXPECT_EQ (r.GetHeaders ().LookupOne (String{IO::Network::HTTP::HeaderName::kTransferEncoding}), nullopt);
                EXPECT_GT (r.GetData ().size (), 100u);
            }
        }
        catch (const RequiredComponentMissingException&) {
            DbgTrace ("ignore RequiredComponentMissingException cuz no IO::Network::Transfer::Connection factory"_f);
        }
    }
}

namespace {
    // a server on loopback with routes, and a request to it with headers - its response
    constexpr IO::Network::PortType kRouterTestPort_ = 8082;
    IO::Network::Transfer::Response Ask_ (const String& method, const String& path, const Mapping<String, String>& headers)
    {
        auto c = IO::Network::Transfer::Connection::New ();
        c.SetSchemeAndAuthority (URI{"http", URI::Authority{URI::Host{"localhost"}, kRouterTestPort_}});
        IO::Network::Transfer::Request r;
        r.fMethod               = method;
        r.fAuthorityRelativeURL = URI{path};
        r.fOverrideHeaders      = IO::Network::HTTP::Headers{headers};
        return c.Send (r);
    }
    const Route kFRED_{"FRED"_RegEx, [] (Request&, Response& response) {
                           response.contentType = DataExchange::InternetMediaTypes::kText_PLAIN;
                           response.write ("FRED");
                       }};

    /*
     *  A handler given the handled flag - and the request and response, and the URL's matches - leaves it to the handler: one that
     *  declines (handled = false) has the next route matching the request handle it. Before Stroika v3.0d25 that overload did
     *  not compile.
     */
    GTEST_TEST (Frameworks_WebServer, Router_HandledFlag_)
    {
        TraceContextBumper ctx{"Router_HandledFlag_"};
        auto               writeText = [] (Response& response, const String& text) {
            response.contentType = DataExchange::InternetMediaTypes::kText_PLAIN;
            response.write (text);
        };
        ConnectionManager server{
            SocketAddresses (InternetAddresses_Any (), kRouterTestPort_),
            Sequence<Route>{Route{"decline"_RegEx, [] (Request&, Response&, const Sequence<String>&, bool& handled) { handled = false; }},
                            Route{"decline"_RegEx, [&] (Request&, Response& response) { writeText (response, "the next route"sv); }},
                            Route{"take/(.+)"_RegEx, [&] (Request&, Response& response, const Sequence<String>& matches, bool& handled) {
                                      writeText (response, matches[0]);
                                      handled = true;
                                  }}}};
        try {
            EXPECT_EQ (Ask_ (IO::Network::HTTP::Methods::kGet, "/decline"sv, {}).GetDataTextInputStream ().ReadAll (), "the next route"sv);
            EXPECT_EQ (Ask_ (IO::Network::HTTP::Methods::kGet, "/take/abc"sv, {}).GetDataTextInputStream ().ReadAll (), "abc"sv);
        }
        catch (const RequiredComponentMissingException&) {
            DbgTrace ("ignore RequiredComponentMissingException cuz no IO::Network::Transfer::Connection factory"_f);
        }
    }

    /*
     *  An unexpected exception from a handler answers 500 - with its text, which may name files, hosts or a query, only given
     *  eShowSensitiveData (DefaultFaultInterceptor)
     */
    GTEST_TEST (Frameworks_WebServer, FaultHidesExceptionText_)
    {
        TraceContextBumper ctx{"FaultHidesExceptionText_"};
        const Route        throws{"throws"_RegEx, [] (Request&, Response&) {
                               static const Execution::Exception<runtime_error> kException_{"INTERNAL-DETAIL"sv};
                               Execution::Throw (kException_);
                                  }};
        try {
            {
                ConnectionManager server{SocketAddresses (InternetAddresses_Any (), kRouterTestPort_), Sequence<Route>{throws}};
                IO::Network::Transfer::Response r = Ask_ (IO::Network::HTTP::Methods::kGet, "/throws"sv, {});
                EXPECT_EQ (r.GetStatus (), IO::Network::HTTP::StatusCodes::kInternalError);
                String body = r.GetDataTextInputStream ().ReadAll ();
                EXPECT_FALSE (body.Contains ("INTERNAL-DETAIL"sv)) << body;
            }
            {
                ConnectionManager server{SocketAddresses (InternetAddresses_Any (), kRouterTestPort_), Sequence<Route>{throws}};
                server.defaultFaultInterceptor    = DefaultFaultInterceptor{eShowSensitiveData};
                IO::Network::Transfer::Response r = Ask_ (IO::Network::HTTP::Methods::kGet, "/throws"sv, {});
                EXPECT_EQ (r.GetStatus (), IO::Network::HTTP::StatusCodes::kInternalError);
                String body = r.GetDataTextInputStream ().ReadAll ();
                EXPECT_TRUE (body.Contains ("INTERNAL-DETAIL"sv)) << body;
            }
        }
        catch (const RequiredComponentMissingException&) {
            DbgTrace ("ignore RequiredComponentMissingException cuz no IO::Network::Transfer::Connection factory"_f);
        }
    }

    /*
     *  A CORS preflight asking for headers, with CORSOptions::fAllowedHeaders a list: Access-Control-Allow-Headers gives those of
     *  them allowed - and is not sent if none is. Before Stroika v3.0d25 that test was inverted: none sent when some were allowed.
     */
    GTEST_TEST (Frameworks_WebServer, CORS_AllowedHeaders_)
    {
        TraceContextBumper ctx{"CORS_AllowedHeaders_"};
        using namespace IO::Network::HTTP;
        ConnectionManager server{SocketAddresses (InternetAddresses_Any (), kRouterTestPort_), Sequence<Route>{kFRED_},
                                 ConnectionManager::Options{.fCORS = CORSOptions{.fAllowedHeaders = Set<String>{"X-Custom"sv}}}};
        try {
            auto preflight = [] (const String& requestHeaders) {
                return Ask_ (Methods::kOptions, "/FRED"sv,
                             {{String{HeaderName::kOrigin}, "http://example.com"sv},
                              {"Access-Control-Request-Method"sv, String{Methods::kGet}},
                              {String{HeaderName::kAccessControlRequestHeaders}, requestHeaders}})
                    .GetHeaders ();
            };
            EXPECT_EQ (preflight ("X-Custom"sv).LookupOne (String{HeaderName::kAccessControlAllowHeaders}), "X-Custom"sv);
            EXPECT_EQ (preflight ("X-Other"sv).LookupOne (String{HeaderName::kAccessControlAllowHeaders}), nullopt);
        }
        catch (const RequiredComponentMissingException&) {
            DbgTrace ("ignore RequiredComponentMissingException cuz no IO::Network::Transfer::Connection factory"_f);
        }
    }

    /*
     *  CORS with credentials (Fetch, "CORS protocol and credentials"): an origin allowed by name is answered with itself and
     *  Access-Control-Allow-Credentials: true - on an ordinary response as on a preflight; any origin allowed (*) gets *, and never
     *  Allow-Credentials, which browsers refuse beside *; with credentials not allowed, Allow-Credentials is never sent (its only
     *  value is true). Before Stroika v3.0d25 an ordinary response never sent it, a preflight sent true beside *, and false.
     */
    GTEST_TEST (Frameworks_WebServer, CORS_Credentials_)
    {
        TraceContextBumper ctx{"CORS_Credentials_"};
        using namespace IO::Network::HTTP;
        const String kOrigin_{"http://example.com"sv};
        auto         ask = [&] (const CORSOptions& cors, const String& method) {
            ConnectionManager       server{SocketAddresses (InternetAddresses_Any (), kRouterTestPort_), Sequence<Route>{kFRED_},
                                           ConnectionManager::Options{.fCORS = cors}};
            Mapping<String, String> headers{{String{HeaderName::kOrigin}, kOrigin_}};
            if (method == Methods::kOptions) {
                headers.Add ("Access-Control-Request-Method"sv, String{Methods::kGet});
            }
            Mapping<String, String> r = Ask_ (method, "/FRED"sv, headers).GetHeaders ().As<Mapping<String, String>> ();
            return make_pair (r.Lookup (String{HeaderName::kAccessControlAllowOrigin}), r.Lookup (String{HeaderName::kAccessControlAllowCredentials}));
        };
        try {
            const CORSOptions kByName_{.fAllowCredentials = true, .fAllowedOrigins = Set<String>{kOrigin_}};
            const CORSOptions kAny_{.fAllowCredentials = true, .fAllowedOrigins = Set<String>{CORSOptions::kAccessControlWildcard}};
            const CORSOptions kByNameNoCredentials_{.fAllowCredentials = false, .fAllowedOrigins = Set<String>{kOrigin_}};
            for (const String& method : {String{Methods::kGet}, String{Methods::kOptions}}) {
                EXPECT_EQ (ask (kByName_, method), make_pair (optional<String>{kOrigin_}, optional<String>{"true"sv})) << method.AsNarrowSDKString ();
                EXPECT_EQ (ask (kAny_, method), make_pair (optional<String>{String{CORSOptions::kAccessControlWildcard}}, optional<String>{}))
                    << method.AsNarrowSDKString ();
                EXPECT_EQ (ask (kByNameNoCredentials_, method), make_pair (optional<String>{kOrigin_}, optional<String>{}))
                    << method.AsNarrowSDKString ();
            }
        }
        catch (const RequiredComponentMissingException&) {
            DbgTrace ("ignore RequiredComponentMissingException cuz no IO::Network::Transfer::Connection factory"_f);
        }
    }

    /*
     *  A server that has fallen behind - every handler thread busy, and the queue full - answers a further request 503 (Service
     *  Unavailable) at once, and still serves those it took. Before Stroika v3.0d26 that request was never answered, its
     *  connection left open.
     */
    GTEST_TEST (Frameworks_WebServer, BusyServerAnswers503_)
    {
        TraceContextBumper ctx{"BusyServerAnswers503_"};
        WaitableEvent      handlerEntered;
        WaitableEvent      releaseHandlers;
        // one handler thread, so a queue of one: the first request runs, the second waits, the third finds no room
        ConnectionManager server{SocketAddresses (InternetAddresses_Any (), kRouterTestPort_),
                                 Sequence<Route>{Route{"slow"_RegEx,
                                                       [&] (Request&, Response& response) {
                                                           handlerEntered.Set ();
                                                           releaseHandlers.Wait ();
                                                           response.contentType = DataExchange::InternetMediaTypes::kText_PLAIN;
                                                           response.write ("done"sv);
                                                       }}},
                                 ConnectionManager::Options{.fMaxConcurrentlyHandledConnections = 1}};
        auto              askStatus = [] () {
            auto c = IO::Network::Transfer::Connection::New ();
            c.SetTimeout (10s); // a request never answered fails the test, not hangs it
            c.SetSchemeAndAuthority (URI{"http", URI::Authority{URI::Host{"localhost"}, kRouterTestPort_}});
            IO::Network::Transfer::Request r;
            r.fMethod               = IO::Network::HTTP::Methods::kGet;
            r.fAuthorityRelativeURL = URI{"/slow"sv};
            return c.Send (r).GetStatus ();
        };
        try {
            (void)IO::Network::Transfer::Connection::New (); // here, not in a client task: so a build with no HTTP client says so at once
            ThreadPool              clients{ThreadPool::Options{.fThreadCount = 2}};
            [[maybe_unused]] auto&& cleanup = Finally ([&] () noexcept { releaseHandlers.Set (); }); // before ~clients waits for them
            auto                    first   = clients.AddTaskWithResult (askStatus);
            handlerEntered.Wait (10s);
            auto second = clients.AddTaskWithResult (askStatus);
            for (Time::TimePointSeconds giveUpAt = Time::GetTickCount () + 10s; server.statistics ().fConnections.fNumberOfActiveConnections < 2;) {
                ASSERT_LT (Time::GetTickCount (), giveUpAt) << "the second request never reached the server's queue";
                Execution::Sleep (10ms);
            }
            EXPECT_EQ (askStatus (), IO::Network::HTTP::StatusCodes::kServiceUnavailable);
            EXPECT_EQ (server.statistics ().fConnections.fRequestsRejected, 1u);
            releaseHandlers.Set ();
            EXPECT_EQ (first.GetResult (10s), IO::Network::HTTP::StatusCodes::kOK);
            EXPECT_EQ (second.GetResult (10s), IO::Network::HTTP::StatusCodes::kOK);
        }
        catch (const RequiredComponentMissingException&) {
            DbgTrace ("ignore RequiredComponentMissingException cuz no IO::Network::Transfer::Connection factory"_f);
        }
    }

    // a connection to the test server, on loopback
    IO::Network::ConnectionOrientedStreamSocket::Ptr ConnectToTestServer_ ()
    {
        auto s = IO::Network::ConnectionOrientedStreamSocket::New (IO::Network::SocketAddress::INET);
        s.Connect (IO::Network::SocketAddress{IO::Network::V4::kLocalhost, kRouterTestPort_});
        return s;
    }

    // what the server sent on s before closing it - or nullopt if s is still open after 10 seconds
    optional<string> ReadUntilClosed_ (const IO::Network::ConnectionOrientedStreamSocket::Ptr& s)
    {
        string received;
        for (Time::TimePointSeconds giveUpAt = Time::GetTickCount () + 10s; Time::GetTickCount () < giveUpAt;) {
            byte buf[1024];
            try {
                if (auto r = s.ReadNonBlocking (span{buf})) {
                    if (r->empty ()) {
                        return received; // end of stream
                    }
                    received.append (reinterpret_cast<const char*> (r->data ()), r->size ());
                    continue;
                }
            }
            catch (...) {
                return received; // reset: closed too
            }
            Execution::Sleep (50ms);
        }
        return nullopt;
    }

    // what the server sent on s, once it ends with suffix - or nullopt if s closes first, or 10 seconds pass
    optional<string> ReadUntilEndsWith_ (const IO::Network::ConnectionOrientedStreamSocket::Ptr& s, string_view suffix)
    {
        string received;
        for (Time::TimePointSeconds giveUpAt = Time::GetTickCount () + 10s; Time::GetTickCount () < giveUpAt;) {
            byte buf[1024];
            try {
                if (auto r = s.ReadNonBlocking (span{buf})) {
                    if (r->empty ()) {
                        return nullopt; // closed
                    }
                    received.append (reinterpret_cast<const char*> (r->data ()), r->size ());
                    if (received.ends_with (suffix)) {
                        return received;
                    }
                    continue;
                }
            }
            catch (...) {
                return nullopt; // reset: closed too
            }
            Execution::Sleep (10ms);
        }
        return nullopt;
    }

    // everything the test server sends, for these requests on one connection: the last of them must ask to close it
    string AskTestServer_ (const string& requests)
    {
        IO::Network::ConnectionOrientedStreamSocket::Ptr client = ConnectToTestServer_ ();
        client.Write (as_bytes (span<const char>{requests}));
        return ReadUntilClosed_ (client).value_or ("(the connection was left open)");
    }

    // does the Content-Length of this one response count just what follows its header?
    bool ContentLengthIsRight_ (const string& response)
    {
        const size_t headerEnd = response.find ("\r\n\r\n");
        return headerEnd != string::npos and
               response.find ("\r\nContent-Length: " + to_string (response.length () - (headerEnd + 4)) + "\r\n") < headerEnd;
    }

#if qStroika_HasComponent_OpenSSL
    // the test server's TLS: a self-signed certificate for localhost, made once
    Cryptography::SSL::ServerContext::Options TestServerTLS_ ()
    {
        using namespace Cryptography::PKI;
        static const tuple<PrivateKey::Ptr, Certificate::Ptr> kCertificate_ =
            Certificate::New (Certificate::SelfSignedCertParams{.fSubject = {.fCommonName = "localhost"sv}});
        return Cryptography::SSL::ServerContext::Options{.fCertificate = kCertificate_};
    }

    // a TLS connection to the test server - its certificate not checked (the client checks none)
    Streams::InputOutputStream::Ptr<byte> ConnectTLSToTestServer_ ()
    {
        return Cryptography::SSL::SocketStream::New (ConnectToTestServer_ (), Cryptography::SSL::ClientContext::Options{});
    }

    // what the server sent on in, once done (it) says so - or nullopt if in closes first, or 10 seconds pass
    optional<string> ReadTLSUntil_ (const Streams::InputStream::Ptr<byte>& in, const function<bool (const string&)>& done)
    {
        string received;
        for (Time::TimePointSeconds giveUpAt = Time::GetTickCount () + 10s; Time::GetTickCount () < giveUpAt;) {
            byte buf[1024];
            try {
                if (auto r = in.ReadNonBlocking (span{buf})) {
                    if (r->empty ()) {
                        return nullopt; // closed
                    }
                    received.append (reinterpret_cast<const char*> (r->data ()), r->size ());
                    if (done (received)) {
                        return received;
                    }
                    continue;
                }
            }
            catch (...) {
                return nullopt; // reset: closed too
            }
            Execution::Sleep (10ms);
        }
        return nullopt;
    }

    // how many times what occurs in s
    size_t CountOf_ (const string& s, string_view what)
    {
        size_t n = 0;
        for (size_t i = s.find (what); i != string::npos; i = s.find (what, i + what.size ())) {
            ++n;
        }
        return n;
    }
#endif

    /*
     *  A server given Options::fTLS speaks HTTPS: requests one after the other on one connection, and requests pipelined - sent
     *  in one write, so decrypted together: the second, already read off the socket, wakes no poller.
     */
    GTEST_TEST (Frameworks_WebServer, HTTPS_)
    {
#if qStroika_HasComponent_OpenSSL
        TraceContextBumper    ctx{"HTTPS_"};
        ConnectionManager     server{SocketAddresses (InternetAddresses_Any (), kRouterTestPort_), Sequence<Route>{kFRED_},
                                     ConnectionManager::Options{.fTLS = TestServerTLS_ ()}};
        constexpr string_view kRequest_ = "GET /FRED HTTP/1.1\r\nHost: localhost\r\n\r\n"sv;
        {
            Streams::InputOutputStream::Ptr<byte> tls = ConnectTLSToTestServer_ ();
            for (int i = 0; i < 2; ++i) {
                tls.Write (as_bytes (span<const char>{kRequest_}));
                optional<string> response = ReadTLSUntil_ (tls, [] (const string& s) { return s.ends_with ("FRED"); });
                ASSERT_TRUE (response) << "no answer to request " << i;
                EXPECT_TRUE (response->starts_with ("HTTP/1.1 200")) << *response;
            }
        }
        {
            Streams::InputOutputStream::Ptr<byte> tls       = ConnectTLSToTestServer_ ();
            string                                pipelined = string{kRequest_} + string{kRequest_};
            tls.Write (as_bytes (span<const char>{pipelined}));
            optional<string> responses =
                ReadTLSUntil_ (tls, [] (const string& s) { return CountOf_ (s, "HTTP/1.1 200") == 2 and s.ends_with ("FRED"); });
            ASSERT_TRUE (responses) << "the second of two pipelined requests was not answered";
        }
#else
        GTEST_SKIP () << "built without OpenSSL";
#endif
    }

    /*
     *  Clients that ask again over TLS, and are gone before the answer - as a browser is when its user leaves the page - have
     *  their connections closed: none stays open at the server, counted against Options::fMaxConnections (#1382).
     */
    GTEST_TEST (Frameworks_WebServer, HTTPS_ClientsGoneMidRequest_)
    {
#if qStroika_HasComponent_OpenSSL
        TraceContextBumper    ctx{"HTTPS_ClientsGoneMidRequest_"};
        ConnectionManager     server{SocketAddresses (InternetAddresses_Any (), kRouterTestPort_), Sequence<Route>{kFRED_},
                                     ConnectionManager::Options{.fTLS = TestServerTLS_ ()}};
        constexpr string_view kRequest_ = "GET /FRED HTTP/1.1\r\nHost: localhost\r\n\r\n"sv;
        for (int i = 0; i < 20; ++i) {
            IO::Network::ConnectionOrientedStreamSocket::Ptr client = ConnectToTestServer_ ();
            Streams::InputOutputStream::Ptr<byte> tls = Cryptography::SSL::SocketStream::New (client, Cryptography::SSL::ClientContext::Options{});
            tls.Write (as_bytes (span<const char>{kRequest_}));
            ASSERT_TRUE (ReadTLSUntil_ (tls, [] (const string& s) { return s.ends_with ("FRED"); })) << "no answer to client " << i;
            tls.Write (as_bytes (span<const char>{kRequest_}));
            client.Close ();
        }
        auto open = [&] () { return server.statistics ().fConnections.fNumberOfOpenConnections; };
        for (Time::TimePointSeconds giveUpAt = Time::GetTickCount () + 15s; open () != 0 and Time::GetTickCount () < giveUpAt;) {
            Execution::Sleep (50ms);
        }
        EXPECT_EQ (open (), 0u) << "connections whose clients are gone";
#else
        GTEST_SKIP () << "built without OpenSSL";
#endif
    }

    /*
     *  A connection the server ends over TLS - here after a request asking it to, "Connection: close" - ends its TLS session
     *  first (close_notify), so the client can tell the end of the stream from a stream cut short.
     */
    GTEST_TEST (Frameworks_WebServer, HTTPS_ServerClosedConnectionEndsCleanly_)
    {
#if qStroika_HasComponent_OpenSSL
        TraceContextBumper ctx{"HTTPS_ServerClosedConnectionEndsCleanly_"};
        namespace OpenSSL = Cryptography::Providers::OpenSSL;
        ConnectionManager          server{SocketAddresses (InternetAddresses_Any (), kRouterTestPort_), Sequence<Route>{kFRED_},
                                          ConnectionManager::Options{.fTLS = TestServerTLS_ ()}};
        OpenSSL::SocketStream::Ptr client         = OpenSSL::SocketStream::New (ConnectToTestServer_ (), OpenSSL::ClientContext::Options{});
        Streams::InputOutputStream::Ptr<byte> tls = client;
        tls.Write (as_bytes (span<const char>{"GET /FRED HTTP/1.1\r\nHost: localhost\r\nConnection: close\r\n\r\n"sv}));
        string received;
        for (Time::TimePointSeconds giveUpAt = Time::GetTickCount () + 10s;;) {
            ASSERT_LT (Time::GetTickCount (), giveUpAt) << "the server left the connection open, after: " << received;
            byte buf[1024];
            try {
                auto r = tls.ReadNonBlocking (span{buf});
                if (not r) {
                    Execution::Sleep (10ms);
                    continue; // nothing yet
                }
                if (r->empty ()) {
                    break; // the end of the stream
                }
                received.append (reinterpret_cast<const char*> (r->data ()), r->size ());
            }
            catch (...) {
                FAIL () << "reading to the end of the stream failed: " << Characters::ToString (current_exception ()) << ", after: " << received;
            }
        }
        EXPECT_TRUE (received.ends_with ("FRED")) << received;
        EXPECT_NE (::SSL_get_shutdown (client.Get_SSL ()) & SSL_RECEIVED_SHUTDOWN, 0) << "the stream ended with no close_notify";
#else
        GTEST_SKIP () << "built without OpenSSL";
#endif
    }

    /*
     *  A TLS stream whose socket its owner closed under it sends nothing when it is destroyed: the descriptor it holds may by then
     *  be another connection's (e.g. the next one a server accepts), and close_notify would go to that connection's peer, in place
     *  of its handshake.
     */
    GTEST_TEST (Frameworks_WebServer, HTTPS_ClosedSocketsStreamSendsNothingToANewConnection_)
    {
#if qStroika_HasComponent_OpenSSL
        TraceContextBumper ctx{"HTTPS_ClosedSocketsStreamSendsNothingToANewConnection_"};
        auto listener = IO::Network::ConnectionOrientedMasterSocket::New (IO::Network::SocketAddress::INET, IO::Network::Socket::STREAM);
        listener.Bind (IO::Network::SocketAddress{IO::Network::V4::kLocalhost, kRouterTestPort_});
        listener.Listen (4);
        // a connection, and its TLS handshake at both ends - the client's end kept open until the server's handshake is done too: a
        // TLS 1.3 client's ends first, and closing it then can fail the server's. Should the server's fail, the client is aborted.
        Streams::InputOutputStream::Ptr<byte> clientTLS{nullptr};
        Thread::CleanupPtr client{Thread::CleanupPtr::eAbortBeforeWaiting,
                                  Thread::New ([&] () { clientTLS = ConnectTLSToTestServer_ (); }, Thread::eAutoStart, "TLS client"sv)};
        IO::Network::ConnectionOrientedStreamSocket::Ptr serverSocket = listener.Accept ();
        Streams::InputOutputStream::Ptr<byte>            serverTLS = Cryptography::SSL::SocketStream::New (serverSocket, TestServerTLS_ ());
        client.Join (); // throws the client's failure, if it failed
        auto oldDescriptor = serverSocket.GetNativeSocket ();
        auto newClient = IO::Network::ConnectionOrientedStreamSocket::New (IO::Network::SocketAddress::INET); // made before the close, so the closed descriptor is the lowest free one at the next Accept
        // as WebServer::Connection's destructor does, the socket is closed while the TLS stream is still alive
        serverSocket.Close ();
        newClient.Connect (IO::Network::SocketAddress{IO::Network::V4::kLocalhost, kRouterTestPort_});
        IO::Network::ConnectionOrientedStreamSocket::Ptr newServerSocket = listener.Accept ();
        if (newServerSocket.GetNativeSocket () != oldDescriptor) {
            GTEST_SKIP () << "the new connection did not get the closed descriptor (the OS does not reuse the lowest first)";
        }
        serverTLS = nullptr; // destroys the TLS stream
        Execution::Sleep (300ms);
        byte buf[64];
        auto sent = newClient.ReadNonBlocking (span{buf});
        EXPECT_FALSE (sent.has_value ())
            << "the new connection was sent bytes, with no handshake begun: the old stream wrote to its descriptor";
#else
        GTEST_SKIP () << "built without OpenSSL";
#endif
    }

    /*
     *  A client that begins its TLS handshake and stops has its connection closed Options::fClientStallTimeout later - and the
     *  server goes on serving.
     */
    GTEST_TEST (Frameworks_WebServer, HTTPS_HandshakeStall_)
    {
#if qStroika_HasComponent_OpenSSL
        TraceContextBumper ctx{"HTTPS_HandshakeStall_"};
        ConnectionManager  server{SocketAddresses (InternetAddresses_Any (), kRouterTestPort_), Sequence<Route>{kFRED_},
                                  ConnectionManager::Options{.fClientStallTimeout = 1s, .fTLS = TestServerTLS_ ()}};
        IO::Network::ConnectionOrientedStreamSocket::Ptr stalled = ConnectToTestServer_ ();
        stalled.Write (as_bytes (span<const char>{"\x16"sv})); // a TLS record's first byte (a handshake), and never the rest
        EXPECT_TRUE (ReadUntilClosed_ (stalled).has_value ()) << "the stalled handshake's connection was left open";
        Streams::InputOutputStream::Ptr<byte> tls = ConnectTLSToTestServer_ ();
        tls.Write (as_bytes (span<const char>{"GET /FRED HTTP/1.1\r\nHost: localhost\r\n\r\n"sv}));
        EXPECT_TRUE (ReadTLSUntil_ (tls, [] (const string& s) { return s.ends_with ("FRED"); }).has_value ())
            << "the server stopped serving";
#else
        GTEST_SKIP () << "built without OpenSSL";
#endif
    }

    /*
     *  A server restarts at once on its port, though it was stopped with a client connected: it closed that connection first,
     *  which leaves its end in TIME_WAIT for a minute or so - and meanwhile POSIX refuses to bind the port without SO_REUSEADDR.
     *  Before Stroika v3.0d26 the restart failed there: address already in use.
     */
    GTEST_TEST (Frameworks_WebServer, ServerRestartsAtOnce_)
    {
        TraceContextBumper ctx{"ServerRestartsAtOnce_"};
        auto               start = [] () {
            return make_unique<ConnectionManager> (SocketAddresses (InternetAddresses_Any (), kRouterTestPort_), Sequence<Route>{kFRED_});
        };
        auto server = start ();
        auto client = ConnectToTestServer_ ();
        for (Time::TimePointSeconds giveUpAt = Time::GetTickCount () + 10s; server->statistics ().fConnections.fNumberOfOpenConnections < 1;) {
            ASSERT_LT (Time::GetTickCount (), giveUpAt) << "the server never took the connection";
            Execution::Sleep (10ms);
        }
        server.reset (); // closes the client's connection - first
        client.Close ();
        EXPECT_NO_THROW (start ());
    }

    /*
     *  The server closes a connection idle past Options::fIdleConnectionTimeout - one that never sent a request, and one kept
     *  alive after one. Before Stroika v3.0d26 a connection stayed open until its client closed it, or the ConnectionManager went.
     */
    GTEST_TEST (Frameworks_WebServer, IdleConnectionsClosed_)
    {
        TraceContextBumper ctx{"IdleConnectionsClosed_"};
        namespace ConnectionOrientedStreamSocket = IO::Network::ConnectionOrientedStreamSocket;
        ConnectionManager                   server{SocketAddresses (InternetAddresses_Any (), kRouterTestPort_), Sequence<Route>{kFRED_},
                                                   ConnectionManager::Options{.fIdleConnectionTimeout = 1s}};
        ConnectionOrientedStreamSocket::Ptr silent    = ConnectToTestServer_ ();
        ConnectionOrientedStreamSocket::Ptr keptAlive = ConnectToTestServer_ ();
        keptAlive.Write (as_bytes (span{"GET /FRED HTTP/1.1\r\nHost: localhost\r\n\r\n"sv}));
        EXPECT_EQ (ReadUntilClosed_ (silent), string{});
        optional<string> response = ReadUntilClosed_ (keptAlive);
        ASSERT_TRUE (response) << "the kept-alive connection is still open";
        EXPECT_TRUE (String::FromLatin1 (*response).Contains ("keep-alive"sv, eCaseInsensitive)) << *response; // so closed idle, not after its response
        EXPECT_TRUE (response->ends_with ("FRED")) << *response;
        EXPECT_EQ (server.statistics ().fConnections.fNumberOfOpenConnections, 0u);
    }

    /*
     *  A request that does not ask to keep its connection - "Connection: close", or HTTP/1.0 without "Connection: keep-alive" -
     *  is answered, and its connection closed at once, not left for the idle timeout. Before Stroika v3.0d26 both were kept
     *  alive: the request line's CRLF stayed on its HTTP version ("1.1\r\n"), which then matched neither 1.0 nor 1.1.
     */
    GTEST_TEST (Frameworks_WebServer, ConnectionCloseHonored_)
    {
        TraceContextBumper ctx{"ConnectionCloseHonored_"};
        ConnectionManager  server{SocketAddresses (InternetAddresses_Any (), kRouterTestPort_), Sequence<Route>{kFRED_}};
        for (string_view request : {"GET /FRED HTTP/1.1\r\nHost: localhost\r\nConnection: close\r\n\r\n"sv, "GET /FRED HTTP/1.0\r\n\r\n"sv}) {
            IO::Network::ConnectionOrientedStreamSocket::Ptr client = ConnectToTestServer_ ();
#if qCompilerAndStdLib_span_requires_explicit_type_for_BLOBCVT_Buggy
            client.Write (as_bytes (span<const char>{request}));
#else
            client.Write (as_bytes (span{request}));
#endif
            optional<string> response = ReadUntilClosed_ (client);
            ASSERT_TRUE (response) << "the server left the connection open, after: " << request;
            EXPECT_TRUE (String::FromLatin1 (*response).Contains ("Connection: close"sv, eCaseInsensitive)) << *response;
            EXPECT_TRUE (response->ends_with ("FRED")) << *response;
        }
    }

    /*
     *  A response with no body says Content-Length: 0, also to a client that accepts compression, as browsers do: one that says more
     *  than is sent leaves the client waiting for the rest
     */
    GTEST_TEST (Frameworks_WebServer, EmptyResponseBody_)
    {
        TraceContextBumper ctx{"EmptyResponseBody_"};
        ConnectionManager  server{SocketAddresses (InternetAddresses_Any (), kRouterTestPort_),
                                  Sequence<Route>{kFRED_, Route{"empty"_RegEx, [] (Request&, Response&) {}}}};
        for (string acceptEncoding : {"", "Accept-Encoding: gzip\r\n", "Accept-Encoding: deflate\r\n", "Accept-Encoding: gzip, deflate, br, zstd\r\n"}) {
            string response = AskTestServer_ ("GET /empty HTTP/1.1\r\nHost: localhost\r\n" + acceptEncoding + "Connection: close\r\n\r\n");
            EXPECT_TRUE (response.starts_with ("HTTP/1.1 200 ")) << response;
            EXPECT_TRUE (ContentLengthIsRight_ (response)) << response;
            EXPECT_TRUE (response.ends_with ("\r\n\r\n")) << response;
            EXPECT_EQ (response.find ("Content-Encoding:"), string::npos) << response;
            // and a response with a body is right too, compressed or not
            response = AskTestServer_ ("GET /FRED HTTP/1.1\r\nHost: localhost\r\n" + acceptEncoding + "Connection: close\r\n\r\n");
            EXPECT_TRUE (response.starts_with ("HTTP/1.1 200 ")) << response;
            EXPECT_TRUE (ContentLengthIsRight_ (response)) << response;
        }
    }

    /*
     *  A response's header lines go out in the order added - lines of one name must (RFC 9110, 5.3): of two Set-Cookie lines for
     *  one cookie, the browser keeps the later.
     */
    GTEST_TEST (Frameworks_WebServer, ResponseHeadersInOrderAdded_)
    {
        TraceContextBumper ctx{"ResponseHeadersInOrderAdded_"};
        auto               addHeaders = [] (Request&, Response& response) {
            response.rwHeaders ().Add ("Set-Cookie"sv, "session=old"sv);
            response.rwHeaders ().Add ("Set-Cookie"sv, "session=new"sv);
            response.rwHeaders ().Add ("WWW-Authenticate"sv, "Negotiate"sv);
            response.rwHeaders ().Add ("WWW-Authenticate"sv, "NTLM"sv);
            response.contentType = DataExchange::InternetMediaTypes::kText_PLAIN;
            response.write ("FRED");
        };
        ConnectionManager server{SocketAddresses (InternetAddresses_Any (), kRouterTestPort_), Sequence<Route>{Route{"ordered"_RegEx, addHeaders}}};
        IO::Network::ConnectionOrientedStreamSocket::Ptr client = ConnectToTestServer_ ();
        client.Write (as_bytes (span{"GET /ordered HTTP/1.1\r\nHost: localhost\r\nConnection: close\r\n\r\n"sv}));
        optional<string> response = ReadUntilClosed_ (client);
        ASSERT_TRUE (response) << "the server left the connection open";
        EXPECT_LT (response->find ("session=old"), response->find ("session=new")) << *response;
        EXPECT_LT (response->find ("Negotiate"), response->find ("NTLM")) << *response;
    }

    /*
     *  A request's header lines go out in the order added - every line of a name, as lines of one name must keep their order
     *  (RFC 9110, 5.3)
     */
    GTEST_TEST (Frameworks_WebServer, RequestHeadersInOrderAdded_)
    {
        TraceContextBumper ctx{"RequestHeadersInOrderAdded_"};
        auto               echo = [] (Request& request, Response& response) {
            response.contentType = DataExchange::InternetMediaTypes::kText_PLAIN;
            response.write (String::Join (request.headers ().LookupAll ("X-Repeated"sv)));
        };
        ConnectionManager server{SocketAddresses (InternetAddresses_Any (), kRouterTestPort_), Sequence<Route>{Route{"echo"_RegEx, echo}}};
        try {
            auto c = IO::Network::Transfer::Connection::New ();
            c.SetSchemeAndAuthority (URI{"http", URI::Authority{URI::Host{"localhost"}, kRouterTestPort_}});
            IO::Network::Transfer::Request r;
            r.fMethod               = IO::Network::HTTP::Methods::kGet;
            r.fAuthorityRelativeURL = URI{"/echo"sv};
            r.fOverrideHeaders.Add ("X-Repeated"sv, "b"sv);
            r.fOverrideHeaders.Add ("X-Repeated"sv, "a"sv);
            EXPECT_EQ (c.Send (r).GetDataTextInputStream ().ReadAll (), "b, a"sv);
        }
        catch (const RequiredComponentMissingException&) {
            DbgTrace ("ignore RequiredComponentMissingException cuz no IO::Network::Transfer::Connection factory"_f);
        }
    }

    /*
     *  A handler is given the path, and the query's fields, that the client's URL means, whatever had to be percent-encoded on the
     *  way - and so it is for the URL a redirect sends the client to
     */
    GTEST_TEST (Frameworks_WebServer, RequestURLPercentEncoded_)
    {
        TraceContextBumper ctx{"RequestURLPercentEncoded_"};
        const URI          url{"/a%20page?name=%C3%A9&x=a%26b"sv};
        auto               asGiven = [] (Request& request, Response& response) {
            response.contentType = DataExchange::InternetMediaTypes::kText_PLAIN;
            response.write ("{}, name={}, x={}"_f(request.url ().GetPath (), request.url ().LookupQueryArg ("name"sv).value_or (String{}),
                                                  request.url ().LookupQueryArg ("x"sv).value_or (String{})));
        };
        auto redirect = [&] (Request&, Response& response) {
            response.status   = HTTP::StatusCodes::kMovedPermanently;
            response.location = url;
        };
        ConnectionManager server{SocketAddresses (InternetAddresses_Any (), kRouterTestPort_),
                                 Sequence<Route>{Route{"a page"_RegEx, asGiven}, Route{"moved"_RegEx, redirect}}};
        try {
            for (const URI& ask : {url, URI{"/moved"sv}}) {
                auto c = IO::Network::Transfer::Connection::New ();
                c.SetSchemeAndAuthority (URI{"http", URI::Authority{URI::Host{"localhost"}, kRouterTestPort_}});
                EXPECT_EQ (c.GET (ask).GetDataTextInputStream ().ReadAll (), String{u"/a page, name=\u00E9, x=a&b"});
            }
        }
        catch (const RequiredComponentMissingException&) {
            DbgTrace ("ignore RequiredComponentMissingException cuz no IO::Network::Transfer::Connection factory"_f);
        }
    }

    /*
     *  Response::Redirect () answers the request, with what the handler already wrote as its body; and the connection goes on to
     *  the next request
     */
    GTEST_TEST (Frameworks_WebServer, Redirect_)
    {
        TraceContextBumper ctx{"Redirect_"};
        const URI          url{"http://localhost/FRED?x=a%26b"sv};
        auto               redirect         = [&] (Request&, Response& response) { response.Redirect (url); };
        auto               redirectWithBody = [&] (Request&, Response& response) {
            response.contentType = DataExchange::InternetMediaTypes::kText_PLAIN;
            response.write ("see FRED");
            response.Redirect (url);
        };
        ConnectionManager server{SocketAddresses (InternetAddresses_Any (), kRouterTestPort_),
                                 Sequence<Route>{kFRED_, Route{"moved"_RegEx, redirect}, Route{"moved-with-body"_RegEx, redirectWithBody}}};

        auto expectRedirect = [] (const string& response) {
            EXPECT_TRUE (response.starts_with ("HTTP/1.1 301 ")) << response;
            EXPECT_NE (response.find ("\r\nLocation: http://localhost/FRED?x=a%26b\r\n"), string::npos) << response;
            EXPECT_TRUE (ContentLengthIsRight_ (response)) << response;
        };
        const string kLast_ = "Host: localhost\r\nConnection: close\r\n\r\n";

        string noBody = AskTestServer_ ("GET /moved HTTP/1.1\r\n" + kLast_);
        expectRedirect (noBody);
        EXPECT_TRUE (noBody.ends_with ("\r\n\r\n")) << noBody;

        string withBody = AskTestServer_ ("GET /moved-with-body HTTP/1.1\r\n" + kLast_);
        expectRedirect (withBody);
        EXPECT_TRUE (withBody.ends_with ("\r\n\r\nsee FRED")) << withBody;

        expectRedirect (AskTestServer_ ("GET /moved-with-body HTTP/1.1\r\nAccept-Encoding: gzip, deflate\r\n" + kLast_)); // its body compressed
        expectRedirect (AskTestServer_ ("GET /moved HTTP/1.1\r\nAccept-Encoding: gzip, deflate\r\n" + kLast_));

        // on a connection that stays open, the answer comes at once - not along with the next response - and then the next request is served
        IO::Network::ConnectionOrientedStreamSocket::Ptr client = ConnectToTestServer_ ();
        client.Write (as_bytes (span{"GET /moved HTTP/1.1\r\nHost: localhost\r\n\r\n"sv}));
        optional<string> first = ReadUntilEndsWith_ (client, "\r\n\r\n");
        ASSERT_TRUE (first) << "no answer, though the connection is open";
        expectRedirect (*first);
        EXPECT_EQ (first->find ("Connection: close"), string::npos) << *first;
        client.Write (as_bytes (span<const char>{"GET /FRED HTTP/1.1\r\n" + kLast_}));
        string second = ReadUntilClosed_ (client).value_or ("(the connection was left open)");
        EXPECT_TRUE (second.starts_with ("HTTP/1.1 200 ") and second.ends_with ("FRED")) << second;
    }

    /*
     *  A request whose header arrives in pieces - over a slow link, or from a client that writes its request line and its
     *  header lines separately - is answered. Before Stroika v3.0d26 the pieces before the last were lost: the server read
     *  them, found the header incomplete, and on the next piece began a new request with it.
     */
    GTEST_TEST (Frameworks_WebServer, RequestHeaderInPieces_)
    {
        TraceContextBumper ctx{"RequestHeaderInPieces_"};
        ConnectionManager  server{SocketAddresses (InternetAddresses_Any (), kRouterTestPort_), Sequence<Route>{kFRED_}};
        IO::Network::ConnectionOrientedStreamSocket::Ptr client = ConnectToTestServer_ ();
        for (string_view piece : {"GET /FRED HT"sv, "TP/1.1\r\nHost: local"sv, "host\r\n"sv, "\r\n"sv}) {
#if qCompilerAndStdLib_span_requires_explicit_type_for_BLOBCVT_Buggy
            client.Write (as_bytes (span<const char>{piece}));
#else
            client.Write (as_bytes (span{piece}));
#endif
            Execution::Sleep (100ms); // so the server reads each piece on its own
        }
        optional<string> response = ReadUntilEndsWith_ (client, "FRED"sv);
        ASSERT_TRUE (response) << "no answer to a request whose header came in pieces";
        EXPECT_TRUE (response->starts_with ("HTTP/1.1 200")) << *response;
    }

    /*
     *  A request line whose URL has no path - only a query or fragment mark - is answered 400 (Bad Request): a request-target
     *  is "/...", "*" or an absolute URI.
     */
    GTEST_TEST (Frameworks_WebServer, RequestURLWithoutPath_)
    {
        TraceContextBumper ctx{"RequestURLWithoutPath_"};
        ConnectionManager  server{SocketAddresses (InternetAddresses_Any (), kRouterTestPort_), Sequence<Route>{kFRED_}};
        for (string_view request : {"GET ? HTTP/1.1\r\nHost: localhost\r\nConnection: close\r\n\r\n"sv,
                                    "GET # HTTP/1.1\r\nHost: localhost\r\nConnection: close\r\n\r\n"sv}) {
            IO::Network::ConnectionOrientedStreamSocket::Ptr client = ConnectToTestServer_ ();
#if qCompilerAndStdLib_span_requires_explicit_type_for_BLOBCVT_Buggy
            client.Write (as_bytes (span<const char>{request}));
#else
            client.Write (as_bytes (span{request}));
#endif
            optional<string> response = ReadUntilClosed_ (client);
            ASSERT_TRUE (response) << "the server left the connection open, after: " << request;
            EXPECT_TRUE (response->starts_with ("HTTP/1.1 400")) << *response;
        }
    }

    /*
     *  A server given SocketAddress::kAnyPort listens on ports the OS chose - one for each address - and its bindings say them,
     *  as bound: a request to one is answered.
     */
    GTEST_TEST (Frameworks_WebServer, BindingsAsBound_)
    {
        TraceContextBumper ctx{"BindingsAsBound_"};
        ConnectionManager server{SocketAddresses (InternetAddresses_Any (), IO::Network::SocketAddress::kAnyPort), Sequence<Route>{kFRED_}};
        Traversal::Iterable<IO::Network::SocketAddress> bound = server.bindings ();
        EXPECT_EQ (bound.size (), SocketAddresses (InternetAddresses_Any (), IO::Network::SocketAddress::kAnyPort).size ());
        EXPECT_TRUE (bound.All ([] (const IO::Network::SocketAddress& a) { return a.GetPort () != 0; }))
            << Characters::ToString (bound).AsNarrowSDKString ();
        optional<IO::Network::SocketAddress> v4 = bound.First ([] (const IO::Network::SocketAddress& a) {
            return a.GetInternetAddress ().GetAddressFamily () == IO::Network::InternetAddress::AddressFamily::V4;
        });
        ASSERT_TRUE (v4) << Characters::ToString (bound).AsNarrowSDKString ();
        auto client = IO::Network::ConnectionOrientedStreamSocket::New (IO::Network::SocketAddress::INET);
        client.Connect (IO::Network::SocketAddress{IO::Network::V4::kLocalhost, v4->GetPort ()});
        constexpr string_view kRequest_ = "GET /FRED HTTP/1.1\r\nHost: localhost\r\nConnection: close\r\n\r\n"sv;
#if qCompilerAndStdLib_span_requires_explicit_type_for_BLOBCVT_Buggy
        client.Write (as_bytes (span<const char>{kRequest_}));
#else
        client.Write (as_bytes (span{kRequest_}));
#endif
        optional<string> response = ReadUntilClosed_ (client);
        ASSERT_TRUE (response) << "the server left the connection open";
        EXPECT_TRUE (response->starts_with ("HTTP/1.1 200")) << *response;
    }

    /*
     *  A malformed request - its request line, a header line, its HTTP version, or its Content-Length - is answered 400 (Bad
     *  Request), and its connection closed.
     */
    GTEST_TEST (Frameworks_WebServer, MalformedRequest_)
    {
        TraceContextBumper ctx{"MalformedRequest_"};
        ConnectionManager  server{SocketAddresses (InternetAddresses_Any (), kRouterTestPort_), Sequence<Route>{kFRED_}};
        for (string_view request : {"GARBAGE\r\nHost: localhost\r\n\r\n"sv, "GET /FRED HTTP/1.1\r\nHost localhost\r\n\r\n"sv,
                                    "GET /FRED HTTP/\r\nHost: localhost\r\n\r\n"sv, "GET /FRED HTTP/one\r\nHost: localhost\r\n\r\n"sv,
                                    "GET /FRED HTTP/1.1\r\nHost: localhost\r\nContent-Length: abc\r\n\r\n"sv,
                                    "GET /FRED HTTP/1.1\r\nHost: localhost\r\nContent-Length: 5, 6\r\n\r\n"sv}) {
            IO::Network::ConnectionOrientedStreamSocket::Ptr client = ConnectToTestServer_ ();
#if qCompilerAndStdLib_span_requires_explicit_type_for_BLOBCVT_Buggy
            client.Write (as_bytes (span<const char>{request}));
#else
            client.Write (as_bytes (span{request}));
#endif
            optional<string> response = ReadUntilClosed_ (client);
            ASSERT_TRUE (response) << "the server left the connection open, after: " << request;
            EXPECT_TRUE (response->starts_with ("HTTP/1.1 400")) << request << " -> " << *response;
            EXPECT_TRUE (String::FromLatin1 (*response).Contains ("Connection: close"sv, eCaseInsensitive)) << *response;
        }
    }

    /*
     *  A request header line holding a NUL or a bare CR - which RFC 9112 (2.2) makes invalid - or whose value Headers cannot
     *  take (e.g. a Content-Type that is no media type) is answered 400 (Bad Request), and its connection closed. Before Stroika
     *  v3.0d26 a NUL or a bare CR ended the line, so the text after it was taken as a header of its own, and a Content-Type
     *  that is no media type closed the connection unanswered.
     */
    GTEST_TEST (Frameworks_WebServer, BadRequestHeaderLine_Answers400_)
    {
        TraceContextBumper ctx{"BadRequestHeaderLine_Answers400_"};
        ConnectionManager  server{SocketAddresses (InternetAddresses_Any (), kRouterTestPort_), Sequence<Route>{kFRED_}};
        for (string_view request : {"GET /FRED HTTP/1.1\r\nHost: localhost\r\nX-Test: a\0X-Injected: b\r\nConnection: close\r\n\r\n"sv,
                                    "GET /FRED HTTP/1.1\r\nHost: localhost\r\nX-Test: a\rX-Injected: b\r\nConnection: close\r\n\r\n"sv,
                                    "GET /FRED HTTP/1.1\r\nHost: localhost\r\nContent-Type: nonsense\r\nConnection: close\r\n\r\n"sv}) {
            IO::Network::ConnectionOrientedStreamSocket::Ptr client = ConnectToTestServer_ ();
#if qCompilerAndStdLib_span_requires_explicit_type_for_BLOBCVT_Buggy
            client.Write (as_bytes (span<const char>{request}));
#else
            client.Write (as_bytes (span{request}));
#endif
            optional<string> response = ReadUntilClosed_ (client);
            ASSERT_TRUE (response) << "the server left the connection open, after: " << request;
            EXPECT_TRUE (response->starts_with ("HTTP/1.1 400")) << request << " -> " << *response;
        }
    }

    /*
     *  A handler that sets a header to text holding a CR LF (e.g. text from the request) does not send what follows the
     *  CR LF as a header of its own (HTTP response splitting): setting it throws, so the client is answered 500 (Internal
     *  Server Error).
     */
    GTEST_TEST (Frameworks_WebServer, ResponseHeaderWithCRLF_NotSplit_)
    {
        TraceContextBumper ctx{"ResponseHeaderWithCRLF_NotSplit_"};
        auto               setHeader = [] (Request&, Response& response) {
            response.rwHeaders ().Set ("X-User"sv, "bob\r\nSet-Cookie: session=attacker"sv);
            response.contentType = DataExchange::InternetMediaTypes::kText_PLAIN;
            response.write ("FRED");
        };
        ConnectionManager server{SocketAddresses (InternetAddresses_Any (), kRouterTestPort_), Sequence<Route>{Route{"split"_RegEx, setHeader}}};
        IO::Network::ConnectionOrientedStreamSocket::Ptr client = ConnectToTestServer_ ();
        client.Write (as_bytes (span{"GET /split HTTP/1.1\r\nHost: localhost\r\nConnection: close\r\n\r\n"sv}));
        optional<string> response = ReadUntilClosed_ (client);
        ASSERT_TRUE (response) << "the server left the connection open";
        EXPECT_TRUE (response->starts_with ("HTTP/1.1 500")) << *response;
        EXPECT_EQ (response->find ("\r\nSet-Cookie:"), string::npos) << *response;
    }

    /*
     *  An error's reason - free text, which may quote the request - is written in the status line with each CR, LF and NUL in it
     *  a space, so it cannot end the status line early and add a header of its own (HTTP response splitting).
     */
    GTEST_TEST (Frameworks_WebServer, ReasonWithCRLF_NotSplit_)
    {
        TraceContextBumper ctx{"ReasonWithCRLF_NotSplit_"};
        auto               reject = [] (Request&, Response&) {
            Execution::Throw (ClientErrorException{"bad name: bob\r\nSet-Cookie: session=attacker\0"sv});
        };
        ConnectionManager server{SocketAddresses (InternetAddresses_Any (), kRouterTestPort_), Sequence<Route>{Route{"reject"_RegEx, reject}}};
        IO::Network::ConnectionOrientedStreamSocket::Ptr client = ConnectToTestServer_ ();
        client.Write (as_bytes (span{"GET /reject HTTP/1.1\r\nHost: localhost\r\nConnection: close\r\n\r\n"sv}));
        optional<string> response = ReadUntilClosed_ (client);
        ASSERT_TRUE (response) << "the server left the connection open";
        string head = response->substr (0, response->find ("\r\n\r\n")); // the status line and headers: the body may quote the reason
        EXPECT_TRUE (head.starts_with ("HTTP/1.1 400 bad name: bob  Set-Cookie: session=attacker \r\n")) << head;
        EXPECT_EQ (head.find ("\r\nSet-Cookie:"), string::npos) << head;
    }

    /*
     *  A client that resets its connection with its request's body unread - the server reading the rest of it, so the
     *  connection's next request starts after it - has the connection closed, and the server goes on serving.
     */
    GTEST_TEST (Frameworks_WebServer, ClientResetMidBody_)
    {
        TraceContextBumper ctx{"ClientResetMidBody_"};
        WaitableEvent      handlerEntered;
        WaitableEvent      clientGone;
        Route              ignoreBody{IO::Network::HTTP::MethodsRegEx::kPost, "IGNORE"_RegEx, [&] (Request&, Response& response) {
                             handlerEntered.Set ();
                             clientGone.Wait (10s);
                             Execution::Sleep (100ms); // so its reset has come
                             response.write ("IGNORED");
                                      }};
        ConnectionManager  server{SocketAddresses (InternetAddresses_Any (), kRouterTestPort_), Sequence<Route>{kFRED_, ignoreBody}};
        {
            IO::Network::ConnectionOrientedStreamSocket::Ptr client = ConnectToTestServer_ ();
            client.SetLinger (0); // so closing it resets the connection (RST)
            client.Write (as_bytes (span{"POST /IGNORE HTTP/1.1\r\nHost: localhost\r\nContent-Length: 10\r\n\r\nabc"sv})); // and never the rest
            handlerEntered.Wait (10s);
            client.Close ();
            clientGone.Set ();
        }
        IO::Network::ConnectionOrientedStreamSocket::Ptr next = ConnectToTestServer_ ();
        next.Write (as_bytes (span{"GET /FRED HTTP/1.1\r\nHost: localhost\r\n\r\n"sv}));
        EXPECT_TRUE (ReadUntilEndsWith_ (next, "FRED"sv).has_value ()) << "the server stopped serving";
    }

    /*
     *  A request whose header has not all come Options::fRequestHeaderTimeout after it began has its connection closed, with
     *  no response.
     */
    GTEST_TEST (Frameworks_WebServer, RequestHeaderTimeout_)
    {
        TraceContextBumper ctx{"RequestHeaderTimeout_"};
        ConnectionManager  server{SocketAddresses (InternetAddresses_Any (), kRouterTestPort_), Sequence<Route>{kFRED_},
                                  ConnectionManager::Options{.fRequestHeaderTimeout = 1s}};
        IO::Network::ConnectionOrientedStreamSocket::Ptr client = ConnectToTestServer_ ();
        Time::TimePointSeconds                           start  = Time::GetTickCount ();
        client.Write (as_bytes (span{"GET /FRED HTTP/1.1\r\nHost: local"sv})); // and never the rest
        EXPECT_EQ (ReadUntilClosed_ (client), string{}) << "the connection was left open, its request's header incomplete";
        EXPECT_GE ((Time::GetTickCount () - start).count (), 0.9) << "closed before its header's timeout";
    }

    /*
     *  A request whose body stops coming has its connection closed Options::fClientStallTimeout after the last of it came, and
     *  the thread handling it freed.
     */
    GTEST_TEST (Frameworks_WebServer, ClientStall_RequestBody_)
    {
        TraceContextBumper ctx{"ClientStall_RequestBody_"};
        atomic<bool>       handlerDone{false};
        Route              readBody{IO::Network::HTTP::MethodsRegEx::kPost, "BODY"_RegEx, [&] (Request& request, Response&) {
                           [[maybe_unused]] auto&& done = Finally ([&] () noexcept { handlerDone = true; });
                           (void)request.GetBody ();
                                    }};
        ConnectionManager  server{SocketAddresses (InternetAddresses_Any (), kRouterTestPort_), Sequence<Route>{readBody},
                                  ConnectionManager::Options{.fClientStallTimeout = 1s}};
        IO::Network::ConnectionOrientedStreamSocket::Ptr client = ConnectToTestServer_ ();
        client.Write (as_bytes (span{"POST /BODY HTTP/1.1\r\nHost: localhost\r\nContent-Length: 10\r\n\r\nabc"sv})); // and never the rest
        EXPECT_TRUE (ReadUntilClosed_ (client).has_value ()) << "the connection was left open, its request's body stalled";
        EXPECT_TRUE (handlerDone) << "the handler is still reading the body";
    }

    /*
     *  A response its client stops taking has its connection closed Options::fClientStallTimeout after the client last took
     *  some, and the thread handling it freed.
     */
    GTEST_TEST (Frameworks_WebServer, ClientStall_Response_)
    {
        TraceContextBumper ctx{"ClientStall_Response_"};
        atomic<bool>       handlerDone{false};
        atomic<bool>       wroteAll{false};
        Route              big{"BIG"_RegEx, [&] (Request&, Response& response) {
                      [[maybe_unused]] auto&&   done = Finally ([&] () noexcept { handlerDone = true; });
                      static const vector<byte> kMegabyte_ (1024 * 1024);
                      for (int i = 0; i < 256; ++i) { // far more than the sockets' buffers hold
                          response.write (span{kMegabyte_});
                      }
                      wroteAll = true;
                               }};
        ConnectionManager  server{SocketAddresses (InternetAddresses_Any (), kRouterTestPort_), Sequence<Route>{big},
                                  ConnectionManager::Options{.fClientStallTimeout = 1s}};
        IO::Network::ConnectionOrientedStreamSocket::Ptr client = ConnectToTestServer_ ();
        client.Write (as_bytes (span{"GET /BIG HTTP/1.1\r\nHost: localhost\r\n\r\n"sv})); // and never read the response
        // FAILURE:
        //      3.0d26x (3.0d25-194) Ubuntu 22.04 regression run, g++-debug-sanitize_undefined: the handler had not ended at 10 seconds
        //      (normally ~3), and the test took 123 seconds. The host was thrashing those two minutes (swap full; systemd-oomd killed
        //      the desktop session as it ended). Not reproduced: 20 runs alone, 10 of the whole test, same binary -- 2026-11-13
        for (Time::TimePointSeconds giveUpAt = Time::GetTickCount () + 10s; not handlerDone;) {
            ASSERT_LT (Time::GetTickCount (), giveUpAt) << "the handler is still writing a response its client stopped taking";
            Execution::Sleep (10ms);
        }
        EXPECT_FALSE (wroteAll);
    }

    /*
     *  A request's Keep-Alive: max=N limits its connection to N requests: the Nth is answered "Connection: close", and the
     *  connection closed.
     */
    GTEST_TEST (Frameworks_WebServer, KeepAliveMax_)
    {
        TraceContextBumper ctx{"KeepAliveMax_"};
        ConnectionManager  server{SocketAddresses (InternetAddresses_Any (), kRouterTestPort_), Sequence<Route>{kFRED_}};
        IO::Network::ConnectionOrientedStreamSocket::Ptr client = ConnectToTestServer_ ();
        client.Write (as_bytes (span{"GET /FRED HTTP/1.1\r\nHost: localhost\r\nKeep-Alive: max=2\r\n\r\n"sv}));
        optional<string> first = ReadUntilEndsWith_ (client, "FRED"sv);
        ASSERT_TRUE (first);
        EXPECT_TRUE (String::FromLatin1 (*first).Contains ("Connection: keep-alive"sv, eCaseInsensitive)) << *first;
        client.Write (as_bytes (span{"GET /FRED HTTP/1.1\r\nHost: localhost\r\nKeep-Alive: max=2\r\n\r\n"sv}));
        optional<string> second = ReadUntilClosed_ (client);
        ASSERT_TRUE (second) << "the connection was left open after its last request";
        EXPECT_TRUE (String::FromLatin1 (*second).Contains ("Connection: close"sv, eCaseInsensitive)) << *second;
        EXPECT_TRUE (second->ends_with ("FRED")) << *second;
    }

    /*
     *  A request's Keep-Alive: timeout=T limits how long its connection may stay idle after it: closed sooner than
     *  Options::fIdleConnectionTimeout would.
     */
    GTEST_TEST (Frameworks_WebServer, KeepAliveTimeout_)
    {
        TraceContextBumper ctx{"KeepAliveTimeout_"};
        ConnectionManager  server{SocketAddresses (InternetAddresses_Any (), kRouterTestPort_), Sequence<Route>{kFRED_},
                                  ConnectionManager::Options{.fIdleConnectionTimeout = 6s}}; // swept every 3 seconds
        IO::Network::ConnectionOrientedStreamSocket::Ptr client = ConnectToTestServer_ ();
        client.Write (as_bytes (span{"GET /FRED HTTP/1.1\r\nHost: localhost\r\nKeep-Alive: timeout=1\r\n\r\n"sv}));
        ASSERT_TRUE (ReadUntilEndsWith_ (client, "FRED"sv).has_value ());
        Time::TimePointSeconds answered = Time::GetTickCount ();
        EXPECT_EQ (ReadUntilClosed_ (client), string{}) << "the connection was left open";
        EXPECT_LT ((Time::GetTickCount () - answered).count (), 5.0) << "closed only by the server's own idle timeout";
    }

    /*
     *  A kept-alive response says when its connection will be closed idle (Keep-Alive: timeout=, from
     *  Options::fIdleConnectionTimeout), and - a request's Keep-Alive having set max= - how many requests it may yet serve. A
     *  response closing its connection says neither.
     */
    GTEST_TEST (Frameworks_WebServer, KeepAliveAdvertised_)
    {
        TraceContextBumper ctx{"KeepAliveAdvertised_"};
        ConnectionManager  server{SocketAddresses (InternetAddresses_Any (), kRouterTestPort_), Sequence<Route>{kFRED_},
                                  ConnectionManager::Options{.fIdleConnectionTimeout = 30s}};
        IO::Network::ConnectionOrientedStreamSocket::Ptr client = ConnectToTestServer_ ();
        client.Write (as_bytes (span{"GET /FRED HTTP/1.1\r\nHost: localhost\r\n\r\n"sv}));
        optional<string> first = ReadUntilEndsWith_ (client, "FRED"sv);
        ASSERT_TRUE (first);
        EXPECT_TRUE (String::FromLatin1 (*first).Contains ("Keep-Alive: timeout=30\r\n"sv, eCaseInsensitive)) << *first;
        client.Write (as_bytes (span{"GET /FRED HTTP/1.1\r\nHost: localhost\r\nKeep-Alive: max=3\r\n\r\n"sv}));
        optional<string> second = ReadUntilEndsWith_ (client, "FRED"sv);
        ASSERT_TRUE (second);
        EXPECT_TRUE (String::FromLatin1 (*second).Contains ("Keep-Alive: timeout=30, max=2\r\n"sv, eCaseInsensitive)) << *second;
        client.Write (as_bytes (span{"GET /FRED HTTP/1.1\r\nHost: localhost\r\nConnection: close\r\n\r\n"sv}));
        optional<string> last = ReadUntilClosed_ (client);
        ASSERT_TRUE (last);
        EXPECT_FALSE (String::FromLatin1 (*last).Contains ("Keep-Alive:"sv, eCaseInsensitive)) << *last;
    }

    /*
     *  Options::fAutomaticTransferChunkSize says when a response turns to chunked transfer: once its body is longer than that -
     *  never, for Response::kNoChunkedTransfer. Before Stroika v3.0d26 the option did nothing: every response turned at
     *  Response::kAutomaticTransferChunkSize_Default.
     */
    GTEST_TEST (Frameworks_WebServer, AutomaticTransferChunkSize_)
    {
        TraceContextBumper ctx{"AutomaticTransferChunkSize_"};
        constexpr size_t   kSmallBody_ = Response::kAutomaticTransferChunkSize_Default / 4;
        constexpr size_t   kBigBody_   = Response::kAutomaticTransferChunkSize_Default * 4;
        // is the response to a GET of a body this long chunked - from a server with this fAutomaticTransferChunkSize
        auto chunked = [] (size_t bodyLength, optional<size_t> chunkSize) {
            ConnectionManager                                server{SocketAddresses (InternetAddresses_Any (), kRouterTestPort_),
                                                                    Sequence<Route>{Route{"body"_RegEx,
                                                                                          [=] (Request&, Response& response) {
                                                               response.contentType = DataExchange::InternetMediaTypes::kText_PLAIN;
                                                               const string body (bodyLength, 'x');
                                                               response.write (as_bytes (span{body}));
                                                                                          }}},
                                                                    ConnectionManager::Options{.fAutomaticTransferChunkSize = chunkSize}};
            IO::Network::ConnectionOrientedStreamSocket::Ptr client = ConnectToTestServer_ ();
            client.Write (as_bytes (span{"GET /body HTTP/1.1\r\nHost: localhost\r\nConnection: close\r\n\r\n"sv}));
            optional<string> response = ReadUntilClosed_ (client);
            EXPECT_TRUE (response) << "the server left the connection open";
            return String::FromLatin1 (response.value_or (string{})).Contains ("Transfer-Encoding: chunked"sv, eCaseInsensitive);
        };
        EXPECT_FALSE (chunked (kSmallBody_, nullopt));
        EXPECT_TRUE (chunked (kSmallBody_, kSmallBody_ / 4));
        EXPECT_TRUE (chunked (kBigBody_, nullopt));
        EXPECT_FALSE (chunked (kBigBody_, Response::kNoChunkedTransfer));
    }

    /*
     *  The Content-Length and ETag of a response are computed from its body as the status line and headers are sent; an
     *  If-None-Match naming that ETag is answered 304, which has no body.
     */
    GTEST_TEST (Frameworks_WebServer, SendTimeComputedHeaders_)
    {
        TraceContextBumper ctx{"SendTimeComputedHeaders_"};
        ConnectionManager  server{SocketAddresses (InternetAddresses_Any (), kRouterTestPort_),
                                  Sequence<Route>{Route{"body"_RegEx, [] (Request&, Response& response) {
                                                           response.contentType = DataExchange::InternetMediaTypes::kText_PLAIN;
                                                           response.write ("hello"sv);
                                                        }}}};
        auto               get = [] (const string& extraHeaders) {
            IO::Network::ConnectionOrientedStreamSocket::Ptr client = ConnectToTestServer_ ();
            const string request = "GET /body HTTP/1.1\r\nHost: localhost\r\nConnection: close\r\n" + extraHeaders + "\r\n";
            client.Write (as_bytes (span{request}));
            return ReadUntilClosed_ (client).value_or (string{});
        };
        string first = get ({});
        EXPECT_TRUE (first.starts_with ("HTTP/1.1 200")) << first;
        EXPECT_TRUE (first.find ("Content-Length: 5\r\n") != string::npos) << first;
        EXPECT_TRUE (first.ends_with ("hello")) << first;
        size_t etagAt = first.find ("ETag: ");
        ASSERT_TRUE (etagAt != string::npos) << first;
        etagAt += 6;
        string etag  = first.substr (etagAt, first.find ("\r\n", etagAt) - etagAt);
        string again = get ("If-None-Match: " + etag + "\r\n");
        EXPECT_TRUE (again.starts_with ("HTTP/1.1 304")) << again;
        EXPECT_TRUE (not again.ends_with ("hello")) << again;
    }

    /*
     *  Interceptors added from two threads at once are all in the chain a new connection gets.
     */
    GTEST_TEST (Frameworks_WebServer, AddInterceptorConcurrently_)
    {
        TraceContextBumper     ctx{"AddInterceptorConcurrently_"};
        ConnectionManager      server{SocketAddresses (InternetAddresses_Any (), kRouterTestPort_), Sequence<Route>{kFRED_}};
        atomic<unsigned int>   called{0};
        constexpr unsigned int kPerThread_ = 100;
        WaitableEvent          go;
        auto                   addMany = [&] (ConnectionManager::InterceptorAddRelativeTo where) {
            go.Wait (); // so the two threads add at once
            for (unsigned int i = 0; i < kPerThread_; ++i) {
                server.AddInterceptor (Interceptor{[&] (Message&) { ++called; }}, where);
            }
        };
        Thread::Ptr appender  = Thread::New ([&] () { addMany (ConnectionManager::eAppend); }, Thread::eAutoStart);
        Thread::Ptr prepender = Thread::New ([&] () { addMany (ConnectionManager::ePrepend); }, Thread::eAutoStart);
        go.Set ();
        appender.Join ();
        prepender.Join ();
        IO::Network::ConnectionOrientedStreamSocket::Ptr client = ConnectToTestServer_ ();
        client.Write (as_bytes (span{"GET /FRED HTTP/1.1\r\nHost: localhost\r\n\r\n"sv}));
        EXPECT_TRUE (ReadUntilEndsWith_ (client, "FRED"sv).has_value ());
        EXPECT_EQ (called.load (), 2 * kPerThread_) << "interceptors added at once were lost from the chain";
    }

    /*
     *  An InterceptorChain holds no lock while its interceptors run, nor across a comparison: so an interceptor can read
     *  and change the chain running it, and a chain equals itself. Before Stroika v3.0d26 each locked the chain a second
     *  time (in Debug builds, an assertion; with a writer waiting between, on Windows, a deadlock).
     */
    GTEST_TEST (Frameworks_WebServer, InterceptorChain_UsedFromItsOwnInterceptor_)
    {
        TraceContextBumper ctx{"InterceptorChain_UsedFromItsOwnInterceptor_"};
        InterceptorChain   chain;
        size_t             seen = 0;
        chain.interceptors      = Sequence<Interceptor>{Interceptor{[&] (Message&) {
            seen               = chain.interceptors ().size (); // reads the chain running it
            chain.interceptors = Sequence<Interceptor>{};       // and changes it, for the next message
        }}};
        EXPECT_TRUE (chain == chain);
        Message m{Request{Streams::MemoryStream::New<byte> ()}, Response{nullptr, Streams::MemoryStream::New<byte> ()}};
        chain.HandleMessage (m);
        EXPECT_EQ (seen, 1u);
        EXPECT_EQ (chain.interceptors ().size (), 0u);
    }

    /*
     *  An interceptor added among the early ones (ePrependsToEarly) can be removed - and is then not called.
     */
    GTEST_TEST (Frameworks_WebServer, RemoveEarlyInterceptor_)
    {
        TraceContextBumper   ctx{"RemoveEarlyInterceptor_"};
        ConnectionManager    server{SocketAddresses (InternetAddresses_Any (), kRouterTestPort_), Sequence<Route>{kFRED_}};
        atomic<unsigned int> called{0};
        Interceptor          counter{[&] (Message&) { ++called; }};
        server.AddInterceptor (counter, ConnectionManager::ePrependsToEarly);
        server.RemoveInterceptor (counter);
        IO::Network::ConnectionOrientedStreamSocket::Ptr client = ConnectToTestServer_ ();
        client.Write (as_bytes (span{"GET /FRED HTTP/1.1\r\nHost: localhost\r\n\r\n"sv}));
        EXPECT_TRUE (ReadUntilEndsWith_ (client, "FRED"sv).has_value ());
        EXPECT_EQ (called.load (), 0u);
    }

    /*
     *  RemoveInterceptor does not wait for a call of the interceptor under way - the connection making it goes on - and a
     *  connection accepted after it returns does not call it.
     */
    GTEST_TEST (Frameworks_WebServer, RemoveInterceptorWhileItRuns_)
    {
        TraceContextBumper   ctx{"RemoveInterceptorWhileItRuns_"};
        atomic<unsigned int> calls{0}; // these before the server, so they outlive its threads' calls
        WaitableEvent        running;
        WaitableEvent        letGo;
        ConnectionManager    server{SocketAddresses (InternetAddresses_Any (), kRouterTestPort_), Sequence<Route>{kFRED_}};
        Interceptor          blocker{[&] (Message&) {
            ++calls;
            running.Set ();
            (void)letGo.WaitQuietly (30s);
        }};
        server.AddInterceptor (blocker, ConnectionManager::eAppend);
        IO::Network::ConnectionOrientedStreamSocket::Ptr client = ConnectToTestServer_ ();
        client.Write (as_bytes (span{"GET /FRED HTTP/1.1\r\nHost: localhost\r\n\r\n"sv}));
        running.Wait (30s);
        Time::TimePointSeconds start = Time::GetTickCount ();
        server.RemoveInterceptor (blocker);
        EXPECT_LT (Time::GetTickCount () - start, 15s) << "RemoveInterceptor waited for the call under way";
        letGo.Set ();
        EXPECT_TRUE (ReadUntilEndsWith_ (client, "FRED"sv).has_value ());
        IO::Network::ConnectionOrientedStreamSocket::Ptr later = ConnectToTestServer_ ();
        later.Write (as_bytes (span{"GET /FRED HTTP/1.1\r\nHost: localhost\r\n\r\n"sv}));
        EXPECT_TRUE (ReadUntilEndsWith_ (later, "FRED"sv).has_value ());
        EXPECT_EQ (calls.load (), 1u);
    }

    /*
     *  An interceptor may remove itself, from inside its own call - without deadlock - and a connection accepted after does not
     *  call it.
     */
    GTEST_TEST (Frameworks_WebServer, InterceptorRemovesItself_)
    {
        TraceContextBumper    ctx{"InterceptorRemovesItself_"};
        atomic<unsigned int>  calls{0}; // these before the server, so they outlive its threads' calls
        optional<Interceptor> self;
        ConnectionManager     server{SocketAddresses (InternetAddresses_Any (), kRouterTestPort_), Sequence<Route>{kFRED_}};
        self = Interceptor{[&] (Message&) {
            ++calls;
            server.RemoveInterceptor (*self);
        }};
        server.AddInterceptor (*self, ConnectionManager::eAppend);
        for (int i = 0; i < 2; ++i) {
            IO::Network::ConnectionOrientedStreamSocket::Ptr client = ConnectToTestServer_ ();
            client.Write (as_bytes (span{"GET /FRED HTTP/1.1\r\nHost: localhost\r\n\r\n"sv}));
            EXPECT_TRUE (ReadUntilEndsWith_ (client, "FRED"sv).has_value ());
        }
        EXPECT_EQ (calls.load (), 1u);
    }

    /*
     *  At Options::fMaxConnections, a new connection makes room by closing the one idle longest. Before Stroika v3.0d26 the
     *  limit was not enforced.
     */
    GTEST_TEST (Frameworks_WebServer, MaxConnections_ClosesLongestIdle_)
    {
        TraceContextBumper ctx{"MaxConnections_ClosesLongestIdle_"};
        namespace ConnectionOrientedStreamSocket = IO::Network::ConnectionOrientedStreamSocket;
        ConnectionManager server{SocketAddresses (InternetAddresses_Any (), kRouterTestPort_), Sequence<Route>{kFRED_},
                                 ConnectionManager::Options{.fMaxConnections = 2}};
        auto              served = [] (const ConnectionOrientedStreamSocket::Ptr& s) {
            s.Write (as_bytes (span{"GET /FRED HTTP/1.1\r\nHost: localhost\r\n\r\n"sv}));
            return ReadUntilEndsWith_ (s, "FRED"sv).has_value ();
        };
        ConnectionOrientedStreamSocket::Ptr older = ConnectToTestServer_ ();
        ASSERT_TRUE (served (older));
        Execution::Sleep (100ms); // so older has been idle longer
        ConnectionOrientedStreamSocket::Ptr newer = ConnectToTestServer_ ();
        ASSERT_TRUE (served (newer));
        ConnectionOrientedStreamSocket::Ptr third = ConnectToTestServer_ ();
        EXPECT_TRUE (served (third)) << "the connection beyond the limit was not served";
        EXPECT_EQ (ReadUntilClosed_ (older), string{}) << "the connection idle longest was not closed";
        EXPECT_TRUE (served (newer)) << "the other idle connection was closed too";
    }

    /*
     *  At Options::fMaxConnections with every connection handling a request, a new one is answered 503 (Service Unavailable)
     *  and closed. Before Stroika v3.0d26 the limit was not enforced.
     */
    GTEST_TEST (Frameworks_WebServer, MaxConnections_AllBusyAnswers503_)
    {
        TraceContextBumper ctx{"MaxConnections_AllBusyAnswers503_"};
        namespace ConnectionOrientedStreamSocket = IO::Network::ConnectionOrientedStreamSocket;
        atomic<unsigned int> handlersEntered{0};
        WaitableEvent        releaseHandlers;
        // more handler threads than fMaxConnections: so the limit, not the handler queue, is what refuses the third
        ConnectionManager       server{SocketAddresses (InternetAddresses_Any (), kRouterTestPort_),
                                       Sequence<Route>{Route{"slow"_RegEx,
                                                             [&] (Request&, Response& response) {
                                                           ++handlersEntered;
                                                           releaseHandlers.Wait ();
                                                           response.contentType (DataExchange::InternetMediaTypes::kText_PLAIN);
                                                           response.write ("done"sv);
                                                             }}},
                                       ConnectionManager::Options{.fMaxConnections = 2, .fMaxConcurrentlyHandledConnections = 4}};
        [[maybe_unused]] auto&& cleanup = Finally ([&] () noexcept { releaseHandlers.Set (); }); // before ~server waits for them
        auto                    slow    = [] () {
            ConnectionOrientedStreamSocket::Ptr s = ConnectToTestServer_ ();
            s.Write (as_bytes (span{"GET /slow HTTP/1.1\r\nHost: localhost\r\n\r\n"sv}));
            return s;
        };
        ConnectionOrientedStreamSocket::Ptr a = slow ();
        ConnectionOrientedStreamSocket::Ptr b = slow ();
        for (Time::TimePointSeconds giveUpAt = Time::GetTickCount () + 10s; handlersEntered < 2;) {
            ASSERT_LT (Time::GetTickCount (), giveUpAt) << "the two requests never reached their handlers";
            Execution::Sleep (10ms);
        }
        optional<string> answer = ReadUntilClosed_ (ConnectToTestServer_ ());
        ASSERT_TRUE (answer) << "the connection beyond the limit was left open";
        EXPECT_TRUE (answer->starts_with ("HTTP/1.1 503")) << *answer;
        EXPECT_EQ (server.statistics ().fConnections.fRequestsRejected, 1u);
        releaseHandlers.Set ();
        EXPECT_TRUE (ReadUntilEndsWith_ (a, "done"sv).has_value ());
        EXPECT_TRUE (ReadUntilEndsWith_ (b, "done"sv).has_value ());
    }

    /*
     *  Connection::stats, asked on another thread - as ConnectionManager::statistics () asks it - while the connection's own
     *  thread changes its socket (sets an option; shuts it down, closes it): stats reports the socket as the connection was
     *  made, without using it.
     */
    GTEST_TEST (Frameworks_WebServer, ConnectionStatsWhileItsSocketChanges_)
    {
        TraceContextBumper ctx{"ConnectionStatsWhileItsSocketChanges_"};
        namespace ConnectionOrientedStreamSocket = IO::Network::ConnectionOrientedStreamSocket;
        auto [serverSide, clientSide]            = ConnectionOrientedStreamSocket::NewPair ();
        WebServer::Connection connection{serverSide, WebServer::Connection::Options{}};
        const auto            socketID = serverSide.GetNativeSocket ();
        atomic<bool>          stop{false};
        atomic<unsigned int>  wrongIDs{0};
        std::thread           statsReader{[&connection, socketID, &stop, &wrongIDs] () {
            while (not stop) {
                if (connection.stats ().fSocketID != socketID) {
                    ++wrongIDs;
                }
            }
        }};
        for (Time::TimePointSeconds until = Time::GetTickCount () + 1s; Time::GetTickCount () < until;) {
            serverSide.SetTCPNoDelay (true); // takes the socket's write lock, as Shutdown and Close do
        }
        stop = true;
        statsReader.join ();
        EXPECT_EQ (wrongIDs, 0u);
    }
}

namespace {
    // An output stream whose client has gone: each Write fails, as a socket's does once its peer has reset the connection
    struct ClientGoneStream_ final : Streams::OutputStream::IRep<byte> {
        bool         fOpen_{true};
        virtual bool IsSeekable () const override
        {
            return false;
        }
        virtual void CloseWrite () override
        {
            fOpen_ = false;
        }
        virtual bool IsOpenWrite () const override
        {
            return fOpen_;
        }
        virtual Streams::SeekOffsetType GetWriteOffset () const override
        {
            return 0;
        }
        virtual Streams::SeekOffsetType SeekWrite (Streams::Whence, Streams::SignedSeekOffsetType) override
        {
            AssertNotReached (); // not seekable
            return 0;
        }
        virtual void Write (span<const byte>) override
        {
            ThrowError (errc::connection_reset);
        }
        virtual void Flush () override
        {
        }
    };

    /*
     *  A response small enough to stay in Response's buffer until End meets its gone client only in End's final Flush - and
     *  End then leaves it aborted, as it promises for any failure (#1269).
     */
    GTEST_TEST (Frameworks_WebServer, Response_EndWhenClientGone_)
    {
        TraceContextBumper ctx{"Response_EndWhenClientGone_"};
        Response           response{IO::Network::ConnectionOrientedStreamSocket::New (IO::Network::SocketAddress::INET),
                                    Streams::OutputStream::Ptr<byte>{MakeSharedPtr<ClientGoneStream_> ()}};
        response.contentType = DataExchange::InternetMediaTypes::kText_PLAIN;
        response.write ("a small body"_k);
        EXPECT_ANY_THROW (response.End ());
        EXPECT_TRUE (response.responseCompleted ());
        EXPECT_TRUE (response.responseAborted ());
    }
}

namespace {
    /*
     *  A FileSystemRequestHandler's fallback file - served for a path with no file - gets its own cache rule, not the rule for
     *  the path asked for: index.html, served for a missing assets/x.js, is not cached as an immutable x.js (#1253).
     */
    GTEST_TEST (Frameworks_WebServer, FileSystemRequestHandler_FallbackFileCacheRule_)
    {
        TraceContextBumper           ctx{"FileSystemRequestHandler_FallbackFileCacheRule_"};
        IO::FileSystem::ScopedTmpDir site{"FileSystemRequestHandler_FallbackFileCacheRule_"};
        filesystem::create_directory (filesystem::path{site} / "assets");
        ofstream{filesystem::path{site} / "index.html"} << "the index";
        ofstream{filesystem::path{site} / "assets" / "app-1a2b.js"} << "the app";
        const CacheControl                      kNoCache{.fCacheability = CacheControl::eNoCache};
        const FileSystemRequestHandler::Options kOptions{
            .fCacheControlSettings = Sequence<pair<RegularExpression, CacheControl>>{{"assets/.+"_RegEx, CacheControl::kImmutable},
                                                                                     {RegularExpression::kAny, kNoCache}},
            .fFallbackFile         = "index.html"};
        ConnectionManager server{SocketAddresses (InternetAddresses_Any (), kRouterTestPort_),
                                 Sequence<Route>{Route{RegularExpression::kAny, FileSystemRequestHandler{site, kOptions}}}};
        try {
            auto check = [] (const String& path, const String& expectedBody, const CacheControl& expectedCacheControl) {
                IO::Network::Transfer::Response r = Ask_ (IO::Network::HTTP::Methods::kGet, path, {});
                EXPECT_EQ (r.GetDataTextInputStream ().ReadAll (), expectedBody) << path;
                EXPECT_EQ (r.GetHeaders ().cacheControl (), expectedCacheControl) << path;
            };
            check ("/assets/app-1a2b.js"sv, "the app"sv, CacheControl::kImmutable);
            check ("/assets/app-9z8y.js"sv, "the index"sv, kNoCache); // no such file: the fallback, with its own rule
            check ("/devices"sv, "the index"sv, kNoCache);
        }
        catch (const RequiredComponentMissingException&) {
            DbgTrace ("ignore RequiredComponentMissingException cuz no IO::Network::Transfer::Connection factory"_f);
        }
    }
}

namespace {
    /*
     *  A FileSystemRequestHandler sends Last-Modified (the file's modification time), and answers a GET or HEAD whose If-Modified-Since
     *  is no earlier than that with 304 Not Modified, without the body (RFC 9110 sections 8.8.2, 13.1.3, 13.2.2) (#1204).
     */
    GTEST_TEST (Frameworks_WebServer, FileSystemRequestHandler_LastModified_)
    {
        TraceContextBumper           ctx{"FileSystemRequestHandler_LastModified_"};
        IO::FileSystem::ScopedTmpDir site{"FileSystemRequestHandler_LastModified_"};
        const filesystem::path       kFile = filesystem::path{site} / "a.txt";
        ofstream{kFile} << "the body";
        // a time with a fraction of a second, so the comparison must be to the whole second: 2020-06-01 12:00:00.5 UTC
        const chrono::system_clock::time_point kModified = chrono::sys_days{chrono::year{2020} / chrono::June / 1} + 12h + 500ms;
        filesystem::last_write_time (kFile, Time::clock_cast<chrono::file_clock> (kModified));
        constexpr string_view kLastModifiedLine = "Last-Modified: Mon, 01 Jun 2020 12:00:00 GMT\r\n"sv;

        ConnectionManager server{SocketAddresses (InternetAddresses_Any (), kRouterTestPort_),
                                 Sequence<Route>{Route{RegularExpression::kAny, FileSystemRequestHandler{site}}}};
        // the whole response (status line, headers, body), to a request with the given extra header lines
        auto ask = [] (string_view method, string_view extraHeaderLines) {
            string request = string{method} + " /a.txt HTTP/1.1\r\nHost: localhost\r\nConnection: close\r\n"s + string{extraHeaderLines} + "\r\n"s;
            IO::Network::ConnectionOrientedStreamSocket::Ptr client = ConnectToTestServer_ ();
            client.Write (as_bytes (span{request}));
            optional<string> response = ReadUntilClosed_ (client);
            EXPECT_TRUE (response) << "the server left the connection open";
            return response.value_or (string{});
        };
        auto hasBody = [] (const string& response) { return response.ends_with ("the body"); };
        {
            string r = ask ("GET"sv, ""sv);
            EXPECT_TRUE (r.starts_with ("HTTP/1.1 200")) << r;
            EXPECT_TRUE (r.find (kLastModifiedLine) != string::npos) << r;
            EXPECT_TRUE (hasBody (r)) << r;
        }
        // at, and after, the file's time: not modified, and no body - the fraction of a second is not compared
        for (string_view ims : {"Mon, 01 Jun 2020 12:00:00 GMT"sv, "Mon, 01 Jun 2020 12:00:01 GMT"sv, "Tue, 02 Jun 2020 00:00:00 GMT"sv}) {
            for (string_view method : {"GET"sv, "HEAD"sv}) {
                string r = ask (method, "If-Modified-Since: "s + string{ims} + "\r\n"s);
                EXPECT_TRUE (r.starts_with ("HTTP/1.1 304")) << method << " " << ims << ": " << r;
                EXPECT_TRUE (r.find (kLastModifiedLine) != string::npos) << r;
                EXPECT_FALSE (hasBody (r)) << r;
                EXPECT_FALSE (r.find ("ETag:"sv) != string::npos) << r; // not the digest of the empty body that was never read
            }
        }
        // earlier, or not a date (so ignored): the whole file
        for (string_view ims : {"Mon, 01 Jun 2020 11:59:59 GMT"sv, "not a date"sv}) {
            string r = ask ("GET"sv, "If-Modified-Since: "s + string{ims} + "\r\n"s);
            EXPECT_TRUE (r.starts_with ("HTTP/1.1 200")) << ims << ": " << r;
            EXPECT_TRUE (hasBody (r)) << ims << ": " << r;
        }
        // If-None-Match, where present, decides: one matching nothing gives the file, despite a current If-Modified-Since
        string r = ask ("GET"sv, "If-Modified-Since: Mon, 01 Jun 2020 12:00:00 GMT\r\nIf-None-Match: \"no-such-etag\"\r\n"sv);
        EXPECT_TRUE (r.starts_with ("HTTP/1.1 200")) << r;
        EXPECT_TRUE (hasBody (r)) << r;
    }
}

namespace {
    // POSTs body to the server on kRouterTestPort_ as the given Content-Encoding header value says ("" for no such header), with
    // the given Content-Type, and returns everything the server sent before closing the connection
    string PostWithContentEncoding_ (string_view path, string_view contentEncoding, const BLOB& body, string_view contentType = "application/json"sv)
    {
        string request =
            "POST /"s + string{path} + " HTTP/1.1\r\nHost: localhost\r\nConnection: close\r\nContent-Type: "s + string{contentType} + "\r\n"s;
        if (not contentEncoding.empty ()) {
            request += "Content-Encoding: "s + string{contentEncoding} + "\r\n"s;
        }
        request += "Content-Length: "s + to_string (body.size ()) + "\r\n\r\n"s + body.As<string> ();
        IO::Network::ConnectionOrientedStreamSocket::Ptr client = ConnectToTestServer_ ();
        client.Write (as_bytes (span{request}));
        optional<string> response = ReadUntilClosed_ (client);
        EXPECT_TRUE (response) << "the server left the connection open";
        return response.value_or (string{});
    }

    // routes: "echo" answers with the request body as GetBody () gives it; "echojson" with GetBodyVariantValue ()'s "name" member
    Sequence<Route> BodyEchoRoutes_ (bool* handlerRan = nullptr)
    {
        auto echo = [=] (Request& request, Response& response) {
            if (handlerRan != nullptr) {
                *handlerRan = true;
            }
            response.contentType = DataExchange::InternetMediaTypes::kText_PLAIN;
            response.write (request.GetBody ().As<string> ());
        };
        auto echoJSON = [] (Request& request, Response& response) {
            response.contentType = DataExchange::InternetMediaTypes::kText_PLAIN;
            response.write (request.GetBodyVariantValue ().As<Mapping<String, VariantValue>> ().LookupValue ("name"sv).As<String> ());
        };
        return Sequence<Route>{Route{HTTP::MethodsRegEx::kPost, "echo"_RegEx, echo}, Route{HTTP::MethodsRegEx::kPost, "echojson"_RegEx, echoJSON}};
    }

    bool EndsWith_ (const string& s, string_view suffix)
    {
        return s.size () >= suffix.size () and s.compare (s.size () - suffix.size (), suffix.size (), suffix) == 0;
    }

    const BLOB kBodyText_ = "Some request body, repeated: Some request body, repeated: Some request body, repeated"_blob;

    /*
     *  A request body sent with a Content-Encoding the server supports reaches the handler decoded (RFC 9110, 8.4); one with no
     *  coding, or "identity", is unchanged.
     */
    GTEST_TEST (Frameworks_WebServer, RequestBodyContentEncoding_GZip_)
    {
        TraceContextBumper ctx{"RequestBodyContentEncoding_GZip_"};
        if constexpr (DataExchange::Compression::GZip::kSupported) {
            ConnectionManager server{SocketAddresses (InternetAddresses_Any (), kRouterTestPort_), BodyEchoRoutes_ ()};
            BLOB              compressed = DataExchange::Compression::GZip::Compress::New ().Transform (kBodyText_);
            string            response   = PostWithContentEncoding_ ("echo"sv, "gzip"sv, compressed);
            EXPECT_TRUE (response.starts_with ("HTTP/1.1 200")) << response;
            EXPECT_TRUE (EndsWith_ (response, kBodyText_.As<string> ())) << response;
            // the coding's name is case-insensitive
            response = PostWithContentEncoding_ ("echo"sv, "GZip"sv, compressed);
            EXPECT_TRUE (EndsWith_ (response, kBodyText_.As<string> ())) << response;
            // GetBodyVariantValue () parses the decoded body
            BLOB json = DataExchange::Compression::GZip::Compress::New ().Transform (BLOB{"{\"name\": \"Fred\"}"_blob});
            response  = PostWithContentEncoding_ ("echojson"sv, "gzip"sv, json);
            EXPECT_TRUE (EndsWith_ (response, "Fred"sv)) << response;
        }
        else {
            GTEST_SKIP () << "built without zlib";
        }
    }

    GTEST_TEST (Frameworks_WebServer, RequestBodyContentEncoding_Deflate_)
    {
        TraceContextBumper ctx{"RequestBodyContentEncoding_Deflate_"};
        if constexpr (DataExchange::Compression::Deflate::kSupported) {
            ConnectionManager server{SocketAddresses (InternetAddresses_Any (), kRouterTestPort_), BodyEchoRoutes_ ()};
            string            response =
                PostWithContentEncoding_ ("echo"sv, "deflate"sv, DataExchange::Compression::Deflate::Compress::New ().Transform (kBodyText_));
            EXPECT_TRUE (response.starts_with ("HTTP/1.1 200")) << response;
            EXPECT_TRUE (EndsWith_ (response, kBodyText_.As<string> ())) << response;
        }
        else {
            GTEST_SKIP () << "built without zlib";
        }
    }

    GTEST_TEST (Frameworks_WebServer, RequestBodyContentEncoding_ZStd_)
    {
        TraceContextBumper ctx{"RequestBodyContentEncoding_ZStd_"};
        if constexpr (DataExchange::Compression::ZStd::kSupported) {
            ConnectionManager server{SocketAddresses (InternetAddresses_Any (), kRouterTestPort_), BodyEchoRoutes_ ()};
            string response = PostWithContentEncoding_ ("echo"sv, "zstd"sv, DataExchange::Compression::ZStd::Compress::New ().Transform (kBodyText_));
            EXPECT_TRUE (response.starts_with ("HTTP/1.1 200")) << response;
            EXPECT_TRUE (EndsWith_ (response, kBodyText_.As<string> ())) << response;
        }
        else {
            GTEST_SKIP () << "built without zstd";
        }
    }

    // codings are listed in the order applied, so decoded in reverse
    GTEST_TEST (Frameworks_WebServer, RequestBodyContentEncoding_TwoCodings_)
    {
        TraceContextBumper ctx{"RequestBodyContentEncoding_TwoCodings_"};
        if constexpr (DataExchange::Compression::GZip::kSupported and DataExchange::Compression::ZStd::kSupported) {
            ConnectionManager server{SocketAddresses (InternetAddresses_Any (), kRouterTestPort_), BodyEchoRoutes_ ()};
            BLOB              twice = DataExchange::Compression::ZStd::Compress::New ().Transform (
                DataExchange::Compression::GZip::Compress::New ().Transform (kBodyText_));
            string response = PostWithContentEncoding_ ("echo"sv, "gzip, zstd"sv, twice);
            EXPECT_TRUE (response.starts_with ("HTTP/1.1 200")) << response;
            EXPECT_TRUE (EndsWith_ (response, kBodyText_.As<string> ())) << response;
        }
        else {
            GTEST_SKIP () << "built without zlib or zstd";
        }
    }

    GTEST_TEST (Frameworks_WebServer, RequestBodyContentEncoding_IdentityAndNone_)
    {
        TraceContextBumper ctx{"RequestBodyContentEncoding_IdentityAndNone_"};
        ConnectionManager  server{SocketAddresses (InternetAddresses_Any (), kRouterTestPort_), BodyEchoRoutes_ ()};
        for (string_view ce : {""sv, "identity"sv}) {
            string response = PostWithContentEncoding_ ("echo"sv, ce, kBodyText_);
            EXPECT_TRUE (response.starts_with ("HTTP/1.1 200")) << response;
            EXPECT_TRUE (EndsWith_ (response, kBodyText_.As<string> ())) << response;
        }
    }

    // a coding the server cannot decode is answered 415 (RFC 9110, 8.4), without the handler seeing the body - and the 415 lists, in
    // Accept-Encoding, the codings the server does decode (RFC 9110, 15.5.16)
    GTEST_TEST (Frameworks_WebServer, RequestBodyContentEncoding_Unknown_Answers415_)
    {
        TraceContextBumper ctx{"RequestBodyContentEncoding_Unknown_Answers415_"};
        bool               handlerRan = false;
        ConnectionManager  server{SocketAddresses (InternetAddresses_Any (), kRouterTestPort_), BodyEchoRoutes_ (&handlerRan)};
        for (string_view ce : {"br"sv, "x-unheard-of"sv, "gzip, x-unheard-of"sv}) {
            string response = PostWithContentEncoding_ ("echo"sv, ce, kBodyText_);
            EXPECT_TRUE (response.starts_with ("HTTP/1.1 415")) << ce << ": " << response;
            size_t lineStart = response.find ("\r\nAccept-Encoding:"sv);
            ASSERT_NE (lineStart, string::npos) << response;
            string acceptEncoding = response.substr (lineStart + 2, response.find ("\r\n"sv, lineStart + 2) - (lineStart + 2));
            EXPECT_EQ (acceptEncoding.find ("deflate"sv) != string::npos, DataExchange::Compression::Deflate::kSupported) << acceptEncoding;
            EXPECT_EQ (acceptEncoding.find ("gzip"sv) != string::npos, DataExchange::Compression::GZip::kSupported) << acceptEncoding;
            EXPECT_EQ (acceptEncoding.find ("zstd"sv) != string::npos, DataExchange::Compression::ZStd::kSupported) << acceptEncoding;
        }
        EXPECT_FALSE (handlerRan);
    }

    /*
     *  A body that is not what its Content-Encoding says - not data of that coding at all, corrupt, or cut short - is the client's
     *  error: answered 400 Bad Request (RFC 9110, 15.5.1), not 500. 415 is for a coding the server does not decode.
     */
    GTEST_TEST (Frameworks_WebServer, RequestBodyContentEncoding_BadData_Answers400_)
    {
        TraceContextBumper ctx{"RequestBodyContentEncoding_BadData_Answers400_"};
        if constexpr (DataExchange::Compression::GZip::kSupported and DataExchange::Compression::ZStd::kSupported) {
            ConnectionManager server{SocketAddresses (InternetAddresses_Any (), kRouterTestPort_), BodyEchoRoutes_ ()};
            BLOB              gzipped   = DataExchange::Compression::GZip::Compress::New ().Transform (kBodyText_);
            BLOB              truncated = gzipped.Slice (0, gzipped.size () - 6);
            // the body as GetBody () reads it, and as GetBodyVariantValue () does
            for (string_view path : {"echo"sv, "echojson"sv}) {
                string response = PostWithContentEncoding_ (path, "gzip"sv, kBodyText_); // not gzip at all
                EXPECT_TRUE (response.starts_with ("HTTP/1.1 400")) << path << ": " << response;
                response = PostWithContentEncoding_ (path, "gzip"sv, truncated);
                EXPECT_TRUE (response.starts_with ("HTTP/1.1 400")) << path << ": " << response;
            }
            string response = PostWithContentEncoding_ ("echo"sv, "zstd"sv, kBodyText_);
            EXPECT_TRUE (response.starts_with ("HTTP/1.1 400")) << response;
            // the inner coding's data is bad: decoding zstd gives back what is not gzip
            response = PostWithContentEncoding_ ("echo"sv, "gzip, zstd"sv, DataExchange::Compression::ZStd::Compress::New ().Transform (kBodyText_));
            EXPECT_TRUE (response.starts_with ("HTTP/1.1 400")) << response;
            // the connection goes on: the next request on it is read from just after the bad body
            string twoRequests = "POST /echo HTTP/1.1\r\nHost: localhost\r\nContent-Encoding: gzip\r\nContent-Length: "s +
                                 to_string (kBodyText_.size ()) + "\r\n\r\n"s + kBodyText_.As<string> () +
                                 "POST /echo HTTP/1.1\r\nHost: localhost\r\nConnection: close\r\nContent-Length: "s +
                                 to_string (kBodyText_.size ()) + "\r\n\r\n"s + kBodyText_.As<string> ();
            IO::Network::ConnectionOrientedStreamSocket::Ptr client = ConnectToTestServer_ ();
            client.Write (as_bytes (span{twoRequests}));
            response = ReadUntilClosed_ (client).value_or (string{});
            EXPECT_TRUE (response.starts_with ("HTTP/1.1 400")) << response;
            EXPECT_TRUE (response.find ("HTTP/1.1 200"sv) != string::npos) << response;
            EXPECT_TRUE (EndsWith_ (response, kBodyText_.As<string> ())) << response;
        }
        else {
            GTEST_SKIP () << "built without zlib or zstd";
        }
    }

    // a body GetBodyVariantValue () cannot parse as its Content-Type says is the client's error: answered 400, not 500
    GTEST_TEST (Frameworks_WebServer, GetBodyVariantValue_BadBody_Answers400_)
    {
        TraceContextBumper ctx{"GetBodyVariantValue_BadBody_Answers400_"};
        ConnectionManager  server{SocketAddresses (InternetAddresses_Any (), kRouterTestPort_), BodyEchoRoutes_ ()};
        string             response = PostWithContentEncoding_ ("echojson"sv, ""sv, "{\"name\": \"Fred\""_blob); // no closing brace
        EXPECT_TRUE (response.starts_with ("HTTP/1.1 400")) << response;
        response = PostWithContentEncoding_ ("echojson"sv, ""sv, "{\"name\": \"\xff\"}"_blob); // not UTF-8
        EXPECT_TRUE (response.starts_with ("HTTP/1.1 400")) << response;
    }

    // a Content-Type GetBodyVariantValue () has no parser for is answered 415 Unsupported Media Type (RFC 9110, 15.5.16)
    GTEST_TEST (Frameworks_WebServer, GetBodyVariantValue_UnknownContentType_Answers415_)
    {
        TraceContextBumper ctx{"GetBodyVariantValue_UnknownContentType_Answers415_"};
        ConnectionManager  server{SocketAddresses (InternetAddresses_Any (), kRouterTestPort_), BodyEchoRoutes_ ()};
        string response = PostWithContentEncoding_ ("echojson"sv, ""sv, "{\"name\": \"Fred\"}"_blob, "application/x-unheard-of"sv);
        EXPECT_TRUE (response.starts_with ("HTTP/1.1 415")) << response;
        response = PostWithContentEncoding_ ("echojson"sv, ""sv, "{\"name\": \"Fred\"}"_blob); // the same body, as JSON
        EXPECT_TRUE (response.starts_with ("HTTP/1.1 200")) << response;
        EXPECT_TRUE (EndsWith_ (response, "Fred"sv)) << response;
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
