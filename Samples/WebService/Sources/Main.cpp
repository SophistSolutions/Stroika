/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#include "Stroika/Frameworks/StroikaPreComp.h"

#include <iostream>

#include "Stroika/Foundation/Characters/ToString.h"
#include "Stroika/Foundation/Containers/Sequence.h"
#include "Stroika/Foundation/Debug/Visualizations.h"
#include "Stroika/Foundation/Execution/CommandLine.h"
#include "Stroika/Foundation/Execution/Module.h"
#include "Stroika/Foundation/Execution/SignalHandlers.h"
#include "Stroika/Foundation/Execution/WaitableEvent.h"
#include "Stroika/Foundation/Memory/BlockAllocated.h"

#include "WSImpl.h"
#include "WebServer.h"

#include "AppVersion.h"

using namespace std;

using namespace Stroika::Foundation;
using namespace Stroika::Foundation::Characters::Literals;
using namespace Stroika::Foundation::Execution;

using Characters::String;
using Containers::Sequence;
using Memory::MakeSharedPtr;

using namespace StroikaSample::WebServices;

int main (int argc, const char* argv[])
{
    CommandLine               cmdLine{argc, argv};
    Debug::TraceContextBumper ctx{"main", "argv={}"_f, cmdLine};

    uint16_t              portNumber{}; // from --port
    Time::DurationSeconds quitAfter = Time::kInfinity;

    const CommandLine::Option kPortO_{
        .fLongName = "port"sv, .fSupportsArgument = true, .fDefaultArgument = "8080"sv, .fHelpOptionText = "specify webservice listen port"sv};
    const CommandLine::Option kQuitAfterO_{
        .fLongName = "quit-after"sv, .fSupportsArgument = true, .fHelpOptionText = "automatically quit after <argument> seconds"sv};
    const Sequence<CommandLine::Option> kAllOptions_{StandardCommandLineOptions::kHelp, kPortO_, kQuitAfterO_};

    try {
        CommandLine::OptionValues args = cmdLine.ApplyOptions (kAllOptions_);
        if (args.Has (StandardCommandLineOptions::kHelp)) {
            cerr << cmdLine.GenerateUsage (kAllOptions_);
            return EXIT_SUCCESS;
        }
        portNumber = args.GetArgumentValue<uint16_t> (kPortO_);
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
     *  Ctrl-C (SIGINT), or SIGTERM (as docker stop and systemd send), sets quit - so main returns, and the web service shuts
     *  down cleanly; a second one, if that takes too long, ends it on the spot. Samples/WebServer says why the handler is a
     *  safe one.
     */
    WaitableEvent                             quit;        // before safeSignals, so it outlives the handler that sets it
    SignalHandlerRegistry::SafeSignalsManager safeSignals; // destroying it removes the safe handlers
    SignalHandler                             quitOnSignal{[&quit] (SignalID signal) {
                                   cerr << "{} - exiting..."_f(SignalToName (signal)) << endl;
                                   quit.Set ();
                                   SignalHandlerRegistry::sThe.SetSignalHandlers (signal); // none: a second one gets the default action
                                                           },
                                                           SignalHandler::eOnSafeThread};
    SignalHandlerRegistry::sThe.AddSignalHandler (SIGINT, quitOnSignal);
    SignalHandlerRegistry::sThe.AddSignalHandler (SIGTERM, quitOnSignal);

    try {
        WebServer myWebServer{portNumber, MakeSharedPtr<WSImpl> ()}; // listen and dispatch while this object exists
        quit.Wait (quitAfter);                                       // wait quitAfter seconds, or till Ctrl-C or SIGTERM
    }
    catch (const system_error& e) {
        if (Execution::IsA (e, errc::timed_out)) {
            cerr << "Timed out - so - exiting..." << endl;
            return EXIT_SUCCESS;
        }
        cerr << "Exception - " << Characters::ToString (e) << " - terminating..." << endl;
        return EXIT_FAILURE;
    }
    catch (...) {
        cerr << "Error encountered: " << Characters::ToString (current_exception ()) << " - terminating..." << endl;
        return EXIT_FAILURE;
    }
    return EXIT_SUCCESS;
}
