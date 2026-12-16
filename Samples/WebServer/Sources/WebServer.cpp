/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#include "Stroika/Frameworks/StroikaPreComp.h"

#include <iostream>

#include "Stroika/Foundation/Characters/ToString.h"
#include "Stroika/Foundation/Cryptography/PKI/Certificate.h"
#include "Stroika/Foundation/Cryptography/PKI/PEMFile.h"
#include "Stroika/Foundation/DataExchange/InternetMediaTypeRegistry.h"
#include "Stroika/Foundation/Debug/Visualizations.h"
#include "Stroika/Foundation/Execution/CommandLine.h"
#include "Stroika/Foundation/Execution/Module.h"
#include "Stroika/Foundation/Execution/SignalHandlers.h"
#include "Stroika/Foundation/Execution/WaitableEvent.h"
#include "Stroika/Foundation/IO/Network/HTTP/Exception.h"
#include "Stroika/Foundation/IO/Network/HTTP/Headers.h"
#include "Stroika/Foundation/IO/Network/HTTP/Methods.h"
#include "Stroika/Foundation/Streams/BinaryToText.h"
#include "Stroika/Foundation/Time/Duration.h"

#include "Stroika/Frameworks/WebServer/ConnectionManager.h"
#include "Stroika/Frameworks/WebServer/FileSystemRequestHandler.h"
#include "Stroika/Frameworks/WebServer/Router.h"

#include "AppVersion.h"

using namespace std;

using namespace Stroika::Foundation;
using namespace Stroika::Foundation::Characters;
using namespace Stroika::Foundation::Execution;
using namespace Stroika::Foundation::IO::Network;
using namespace Stroika::Frameworks::WebServer;

using Characters::String;
using Memory::BLOB;

using Stroika::Frameworks::WebServer::FileSystemRequestHandler;
using Stroika::Frameworks::WebServer::Request;
using Stroika::Frameworks::WebServer::Response;
using Time::Duration;

namespace {

    /*
     *  You don't need to specify any of this, but it maybe helpful to specify caching control policies to
     *  get the best web-server performance.
     */
    const FileSystemRequestHandler::Options kFileSystemRouterOptions_{[] () {
        Sequence<pair<RegularExpression, CacheControl>> cacheControlSettings{
            {RegularExpression{".*\\.gif", eCaseInsensitive}, CacheControl{.fMaxAge = Duration{5min}.As<int32_t> ()}}};
        return FileSystemRequestHandler::Options{.fURLPrefix2Strip       = "/Files/"_k,
                                                 .fDefaultIndexFileNames = Sequence<filesystem::path>{"index.html"sv},
                                                 .fCacheControlSettings  = cacheControlSettings};
    }()};

    /**
     *  You don't need to specify any of this, but its a good idea to properly identify your application.
     */
    const Headers kDefaultResponseHeaders_{[] () {
        Headers h;
        h.server = "Stroika-Sample-WebServer/"_k + AppVersion::kVersion.AsMajorMinorString ();
        return h;
    }()};

    /**
     *  It's often helpful to structure together, routes, special interceptors, with your connection manager, to package up
     *  all the logic /options for HTTP interface.
     *
     *  This particular organization also makes it easy to save instance variables with the webserver (like a pointer to a handler)
     *  and access them from the Route handler functions.
     */
    struct MyWebServer_ {

        /**
         *  Routes specify the 'handlers' for the various web URLs your webserver will support.
         */
        const Sequence<Route> kRoutes_;

        /**
         *  The connectionMgr specifies parameters that govern the procedural behavior of your webserver.
         *  For example, caching settings go here, thread pool settings, network bindings, and so on.
         */
        ConnectionManager fConnectionMgr_;

        MyWebServer_ (uint16_t portNumber, const optional<Cryptography::SSL::ServerContext::Options>& tls)
            : kRoutes_{/*
                        *  Define the 'routes' for your webserver - the dispatch of URLs to callbacks (usually lambdas).
                        *  But - sometimes the callbacks are complex objects, like the filesystem handler.
                        *
                        *  \see the ../../../WebService, or ../../../HTMLUI samples for more complex examples of routers.
                        */
                       Route{""_RegEx, DefaultPage_}

                       /*
                        *  You can put the code for a route into a separate procedure
                        */
                       ,
                       Route{HTTP::MethodsRegEx::kPost, "SetAppState"_RegEx, SetAppState_}

                       /*
                        *  Or you can put the code for a route into a lambda directly - whichever you find easier/more maintainable.
                        */
                       ,
                       Route{"FRED/?"_RegEx,
                             [] (Request&, Response& response) {
                                 response.contentType = DataExchange::InternetMediaTypes::kText_PLAIN;
                                 response.write ("FRED"sv);
                             }}

                       /*
                        *  Or use complex, pre-built handlers that do something complicated (like feed content from filesystem).
                        */
                       ,
                       Route{"Files/.*"_RegEx, FileSystemRequestHandler{GetEXEDir () / "html", kFileSystemRouterOptions_}}

                       /*
                        * Access webserver (connection manager) statistics, and print them (health check?)
                        */
                       ,
                       Route{"stats"_RegEx, [this] (Message& m) { PrintServerStats_ (m); }}

              }
            , fConnectionMgr_{SocketAddresses (InternetAddresses_Any (), portNumber), kRoutes_,
                              ConnectionManager::Options{.fBindFlags              = ConnectionOrientedMasterSocket::BindFlags{},
                                                         .fDefaultResponseHeaders = kDefaultResponseHeaders_,
                                                         .fTLS                    = tls}} // given: HTTPS
        {
            cerr << "Listening on {}..."_f(fConnectionMgr_.bindings ()) << endl;
        }

        // Can declare arguments as Request&,Response&, or Message&, or many other options - see WebServer::RequestHandler constructor for details
        static void DefaultPage_ (Request& request, Response& response)
        {
            /*
             *  Control aspects of the response, like chunked transfer (before writing).
             */
            if (request.url ().LookupQueryArg ("useChunked"sv) == "true"sv) {
                response.automaticTransferChunkSize = 25;
            }
            else if (request.url ().LookupQueryArg ("useChunked"sv) == "false"sv) {
                response.automaticTransferChunkSize = Response::kNoChunkedTransfer;
            }
            else {
                // use the default if requester didn't specify
            }

            response.contentType = DataExchange::InternetMediaTypes::kHTML;
            /*
             *  \note can also use HTMLViewCompiler to generate 'server side html' using more standard html syntax...
             */
            response.writeln ("<html><body>"sv);
            response.writeln ("<p>Run the service (under the debugger if you wish)</p>"sv);
            response.writeln ("<ul>"sv);
            response.writeln ("<li>curl -v http://localhost:8080/ OR</li>"sv);
            response.writeln ("<li>curl -v http://localhost:8080/?useChunked=true OR</li>"sv);
            response.writeln ("<li>curl -v http://localhost:8080/FRED OR      (to see error handling)</li>"sv);
            response.writeln ("<li>curl -v -H \"Content-Type: application/json\" -X POST -d '{\"AppState\":\"Start\"}' http://localhost:8080/SetAppState</li>"sv);
            response.writeln ("<li>curl -v http://localhost:8080/Files/index.html</li>"sv);
            response.writeln ("<li>curl -v http://localhost:8080/stats OR</li>"sv);
            response.writeln ("<li>(run with --https: curl -k -v https://localhost:8080/)</li>"sv);
            response.writeln ("</ul>"sv);
            response.writeln ("</body></html>"sv);
        }
        void PrintServerStats_ (Message& m)
        {
            auto      stats       = this->fConnectionMgr_.statistics ();
            auto      connections = this->fConnectionMgr_.connections (); // but sometimes when debugging/exploring....
            Response& r           = m.rwResponse ();
            r.contentType         = DataExchange::InternetMediaTypes::kText_PLAIN;
            r.writeln ("statistics: {");
            r.writeln ("  {},"_f(stats));
            r.writeln ("}");
            r.writeln ("connections: [");
            for (auto s : connections) {
                // could check if slow-handled-connection:
                //   return s.fMostRecentMessage and s.fMostRecentMessage->ReplaceEnd (min (s.fMostRecentMessage->GetUpperBound (), now)).GetDistanceSpanned () > threshold
                r.writeln ("  {},"_f(s));
            }
            r.writeln ("]");
        }
        // Can declare arguments as Message& message
        static void SetAppState_ (Message& message)
        {
            message.rwResponse ().contentType = DataExchange::InternetMediaTypes::kHTML;
            String argsAsString               = Streams::BinaryToText::Reader::New (message.rwRequest ().GetBody ()).ReadAll ();
            message.rwResponse ().writeln ("<html><body><p>Hi SetAppState ("sv + argsAsString + ")</p></body></html>");
        }
    };
}

int main (int argc, const char* argv[])
{
    try {
        CommandLine               cmdLine{argc, argv};
        Debug::TraceContextBumper ctx{"main", "argv={}"_f, cmdLine};

        uint16_t              portNumber{}; // from --port
        Time::DurationSeconds quitAfter = Time::kInfinity;

        const CommandLine::Option kPortO_{
            .fLongName = "port"sv, .fSupportsArgument = true, .fDefaultArgument = "8080"sv, .fHelpOptionText = "specify webserver listen port"sv};
        const CommandLine::Option kQuitAfterO_{
            .fLongName = "quit-after"sv, .fSupportsArgument = true, .fHelpOptionText = "automatically quit after <argument> seconds"sv};
        const CommandLine::Option kHTTPSO_{.fLongName = "https"sv, .fHelpOptionText = "serve HTTPS, with a self-signed certificate for localhost"sv};
        const CommandLine::Option kPEMO_{
            .fLongName         = "pem"sv,
            .fSupportsArgument = true,
            .fRepeatable       = true,
            .fHelpOptionText   = "serve HTTPS (as --https does) with the private key and certificates in the PEM file <argument> - "
                                 "the server's certificate first, then the intermediate certificates its CA issued it through, "
                                 "in order (as a CA's fullchain.pem has them); may be given more than once, to read them from several files"sv};
        const Sequence<CommandLine::Option> kAllOptions_{StandardCommandLineOptions::kHelp, kPortO_, kQuitAfterO_, kHTTPSO_, kPEMO_};
        bool                                https = false;
        Sequence<filesystem::path>          pemFiles; // from --pem

        try {
            CommandLine::OptionValues args = cmdLine.ApplyOptions (kAllOptions_);
            if (args.Has (StandardCommandLineOptions::kHelp)) {
                cerr << cmdLine.GenerateUsage (kAllOptions_);
                return EXIT_SUCCESS;
            }
            portNumber = args.GetArgumentValue<uint16_t> (kPortO_);
            pemFiles   = args.GetArguments<filesystem::path> (kPEMO_);
            https      = args.Has (kHTTPSO_) or not pemFiles.empty ();
            if (optional<double> o = args.GetArgument<double> (kQuitAfterO_)) {
                quitAfter = Time::DurationSeconds{*o};
            }
        }
        catch (const InvalidCommandLineArgument& e) {
            cerr << Characters::ToString (e) << endl;
            cerr << cmdLine.GenerateUsage (kAllOptions_);
            return EXIT_FAILURE;
        }

        /*
         *  Ctrl-C (SIGINT), or SIGTERM (as docker stop and systemd send), sets quit - so main returns, and the web server shuts
         *  down cleanly. By default either signal ends the program on the spot; here a second one does, if shutting down takes
         *  too long. The handler is a safe one, run on safeSignals' thread just after the signal: a signal handler itself may not
         *  write to cerr, nor set a WaitableEvent, which takes a lock (@see SignalHandler::Type).
         */
        WaitableEvent                             quit;        // before safeSignals, so it outlives the handler that sets it
        SignalHandlerRegistry::SafeSignalsManager safeSignals; // destroying it removes the safe-thread handlers

        auto quitOnSignalFunction = [&quit] (SignalID signal) {
            cerr << "{} - exiting..."_f(SignalToName (signal)) << endl;
            quit.Set ();
            SignalHandlerRegistry::sThe.SetSignalHandlers (signal); // none: a second one gets the default action
        };
        SignalHandler quitOnSignal{quitOnSignalFunction, SignalHandler::eOnSafeThread};
        SignalHandlerRegistry::sThe.AddSignalHandler (SIGINT, quitOnSignal);
        SignalHandlerRegistry::sThe.AddSignalHandler (SIGTERM, quitOnSignal);

        optional<Cryptography::SSL::ServerContext::Options> tls;
        if (https) {
            // Stroika built without OpenSSL throws here
            using namespace Cryptography::PKI;
            if (pemFiles.empty ()) {
                // a certificate made now, signed by itself - so a browser warns before using it (and curl needs -k)
                tls = Cryptography::SSL::ServerContext::Options{
                    .fCertificate = Certificate::New (Certificate::SelfSignedCertParams{.fSubject = {.fCommonName = "localhost"sv}})};
            }
            else {
                // a real one: the first certificate found is the server's own, the rest its CA's intermediates (--pem)
                PrivateKey::Ptr            key;
                Certificate::Ptr           certificate;
                Sequence<Certificate::Ptr> intermediates;
                for (const filesystem::path& f : pemFiles) {
                    PEMFile::Ptr pem = PEMFile::New (f);
                    if (not key) {
                        key = pem.GetByType<PrivateKey::Ptr> ().FirstValue (nullptr);
                    }
                    for (const Certificate::Ptr& c : pem.GetByType<Certificate::Ptr> ()) {
                        if (certificate == nullptr) {
                            certificate = c;
                        }
                        else {
                            intermediates += c;
                        }
                    }
                }
                if (key == nullptr or certificate == nullptr) {
                    Throw (InvalidCommandLineArgument{"--pem files must hold a private key and a certificate"sv});
                }
                tls = Cryptography::SSL::ServerContext::Options{.fCertificate = make_tuple (key, certificate), .fCertificateChain = intermediates};
            }
        }
        MyWebServer_ myWebServer{portNumber, tls};                                 // listen and dispatch while this object exists
        if (quit.WaitQuietly (quitAfter) == WaitableEvent::WaitStatus::eTimeout) { // wait quitAfter seconds, or till Ctrl-C or SIGTERM
            cerr << "Timed out - so - exiting..." << endl;
        }
        return EXIT_SUCCESS;
    }
    catch (...) {
        IgnoreExceptionsForCall (cerr << endl << "EXCEPTION: {}"_f(current_exception ()) << endl);
        return EXIT_FAILURE;
    }
}
