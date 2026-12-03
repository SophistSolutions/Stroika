/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#include "Stroika/Frameworks/StroikaPreComp.h"

#include <cstdlib>
#include <iostream>

#include "Stroika/Foundation/Characters/ToString.h"
#include "Stroika/Foundation/Debug/Fatal.h"
#include "Stroika/Foundation/Debug/Trace.h"
#include "Stroika/Foundation/Debug/Visualizations.h"
#include "Stroika/Foundation/Execution/CommandLine.h"
#include "Stroika/Foundation/Execution/Finally.h"
#include "Stroika/Foundation/Execution/SignalHandlers.h"
#include "Stroika/Foundation/Execution/Thread.h"
#if qStroika_Platform_Windows
#include "Stroika/Foundation/Execution/Platform/Windows/Exception.h"
#include "Stroika/Foundation/Execution/Platform/Windows/StructuredException.h"
#endif
#include "Stroika/Foundation/IO/FileSystem/FileOutputStream.h"
#include "Stroika/Foundation/Memory/BlockAllocated.h"
#include "Stroika/Frameworks/Service/Main.h"

#include "AppVersion.h"

#include "Service.h"

/**
 *  \file
 *
 *  SAMPLE CODE
 *
 *  Sample Simple Service Application
 *
 *  This sample demonstrates a few Stroika features.
 *
 *      o   Creating a service application (one that can be automatically started/stopped by
 *          the OS, and one where you can query the status, check process ID, etc)
 *
 *      o   Simple example of command line processing
 *
 *      o   Simple example of Logging (to syslog or windows log or other)
 */

using namespace std;

using namespace Stroika::Foundation;
using namespace Stroika::Foundation::Characters;
using namespace Stroika::Foundation::Execution;
using namespace Stroika::Frameworks::Service;

using Containers::Sequence;
using Memory::MakeSharedPtr;

#if qUseLogger
#include "Stroika/Foundation/Debug/BackTrace.h"
#include "Stroika/Foundation/Execution/Logger.h"
#endif

int main (int argc, const char* argv[])
{
    try {
        CommandLine               cmdLine{argc, argv};
        Debug::TraceContextBumper ctx{"main", "argv={}"_f, cmdLine};

#if qStroika_Foundation_Execution_Thread_SupportThreadStatistics
        [[maybe_unused]] auto&& cleanupReport =
            Finally ([] () noexcept { DbgTrace ("Exiting main with thread {} running"_f, Thread::GetStatistics ().fRunningThreads); });
#endif

        /*
         *  Which signals this program handles, and how (@see SignalHandler::Type):
         *      o   SIGINT and SIGTERM stop it, and SIGHUP calls OnReReadConfigurationRequest - on Windows, run directly, Ctrl+C and
         *          Ctrl+Break stop it: safe handlers, which Service::Main adds while it runs (@see Main, "Stopping and reloading").
         *          Safe handlers need this SafeSignalsManager - they run on its thread - so it is made before Main, and
         *          destroyed after (Main's constructor checks it exists: SafeSignalsManager::AssertEstablished).
         *      o   The crash signals (SignalHandlerRegistry::GetStandardCrashSignals - SIGSEGV and the like) log a backtrace and end
         *          it: direct handlers, run in the signal itself, which the error handling setup below sets.
         */
        SignalHandlerRegistry::SafeSignalsManager safeSignals;

        /*
         *  Setup basic (optional) error handling.
         */
#if qStroika_Platform_Windows
        Execution::Platform::Windows::RegisterDefaultHandler_invalid_parameter ();
        Execution::Platform::Windows::RegisterDefaultHandler_StructuredException ();
#endif
        Debug::RegisterDefaultFatalErrorHandlers (DefaultLoggingFatalErrorHandler);

        /*
         *  SetStandardCrashHandlerSignals not really needed, but helpful for many applications so you get a decent log message/debugging on crash.
         */
        SignalHandlerRegistry::sThe.SetStandardCrashHandlerSignals (SignalHandler{DefaultLoggingCrashSignalHandler, SignalHandler::eInSignalHandler});

        /*
         *  Setup Logging to the OS logging facility.
         */
#if qUseLogger
        /*
         *  Optional - use buffering feature
         *  Optional - use suppress duplicates in a 15 second window
         */
        Logger::Activator loggerActivation{Logger::Options{
            .fLogBufferingEnabled         = true,
            .fSuppressDuplicatesThreshold = 15s,
        }};
        bool              dockerContainerFlag = false; // get from command-line???
        if (dockerContainerFlag) {
            using namespace IO::FileSystem;
            Logger::sThe.AddAppender (MakeSharedPtr<Logger::StreamAppender> (
                FileOutputStream::New (STDOUT_FILENO, FileStream::AdoptFDPolicy::eDisconnectOnDestruction)));
        }
        else {
#if qStroika_HasComponent_syslog
            Logger::sThe.SetAppenders (MakeSharedPtr<Logger::SysLogAppender> ("Stroika-Sample-Service"sv));
#elif qStroika_Platform_Windows
            Logger::sThe.SetAppenders (MakeSharedPtr<Logger::WindowsEventLogAppender> ("Stroika-Sample-Service"sv));
#endif
        }
#endif

#if qStroika_Foundation_Debug_TraceToFile and qUseLogger
        Logger::sThe.Log (Logger::eInfo, "Debugging Log2TraceFile: {}"_f, Debug::GetTraceFileName ());
#endif

        /*
         *  Parse command line arguments, and start looking at options.
         */
        shared_ptr<Main::IServiceIntegrationRep> serviceIntegrationRep = Main::mkDefaultServiceIntegrationRep ();
#if qUseLogger
        serviceIntegrationRep = MakeSharedPtr<Main::LoggerServiceWrapper> (serviceIntegrationRep);
#endif

        /*
         *  Create service handler instance.
         *
         *  \note safeSignals (above) must exist all the while m does - m's signal handlers run on its thread - so it is declared
         *        first, in the same scope: made before m, and destroyed after.
         */
        Main m{MakeSharedPtr<Samples::Service::SampleAppServiceRep> (), serviceIntegrationRep};

        /*
         *  Run request.
         */
        using StandardCommandLineOptions::kHelp;
        using StandardCommandLineOptions::kVersion;
        Sequence<CommandLine::Option> allMyOptions =
            Sequence<CommandLine::Option>{Main::CommandOptions::kAll} + Sequence<CommandLine::Option>{kHelp, kVersion};
        try {
            CommandLine::OptionValues args = cmdLine.ApplyOptions (allMyOptions); // throws InvalidCommandLineArgument, as m.Run () can

            if (args.Has (Main::CommandOptions::kStatus)) {
                cout << m.GetServiceStatusMessage ().AsUTF8<string> ();
                return EXIT_SUCCESS;
            }
            else if (args.Has (kHelp)) {
                cerr << cmdLine.GenerateUsage (allMyOptions);
                return EXIT_SUCCESS;
            }
            else if (args.Has (kVersion)) {
                cout << m.GetServiceDescription ().fPrettyName << ": "sv << Characters::ToString (AppVersion::kVersion) << endl;
                return EXIT_SUCCESS;
            }
            else {
                /*
                 *  Run the commands, and capture/display exceptions
                 */
                m.Run (args);
            }
        }
        catch (const InvalidCommandLineArgument& e) {
            cerr << Characters::ToString (e) << endl;
            cerr << cmdLine.GenerateUsage (allMyOptions);
            return EXIT_FAILURE;
        }
#if qUseLogger
        catch (...) {
            // logged here, while loggerActivation still exists - main's outer catch is too late for that
            Logger::sThe.Log (Logger::eError, "{}"_f, current_exception ());
            throw; // main's outer catch reports it, and returns EXIT_FAILURE
        }
#endif
        return EXIT_SUCCESS;
    }
    catch (...) {
        IgnoreExceptionsForCall (cerr << endl << "EXCEPTION: {}"_f(current_exception ()) << endl);
        return EXIT_FAILURE;
    }
}
