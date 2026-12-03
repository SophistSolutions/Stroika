/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#include "Stroika/Frameworks/StroikaPreComp.h"

#include <iostream>

#include "Stroika/Foundation/Characters/ToString.h"
#include "Stroika/Foundation/Debug/Trace.h"
#include "Stroika/Foundation/Debug/Visualizations.h"
#include "Stroika/Foundation/Execution/CommandLine.h"
#include "Stroika/Foundation/Execution/Logger.h"
#include "Stroika/Foundation/IO/FileSystem/FileOutputStream.h"

#include "AppConfiguration.h"
#include "MoreConfiguration.h"

using namespace std;

using namespace Stroika::Foundation;
using namespace Stroika::Foundation::Characters;
using namespace Stroika::Foundation::Execution;
using namespace Stroika::Foundation::IO::FileSystem;
using namespace Stroika::Foundation::Memory;

using namespace StroikaSample;
using namespace StroikaSample::AppSettings;

int main (int argc, const char* argv[])
{
    try {
        CommandLine               cmdLine{argc, argv};
        Debug::TraceContextBumper ctx{"main", "argv={}"_f, cmdLine};

        Logger::Activator logMgrActivator; // OptionsFile uses this by default...'

        // for a test app, writing to stdout, seems a plausible default...
        Logger::sThe.AddAppender (
            MakeSharedPtr<Logger::StreamAppender> (FileOutputStream::New (STDOUT_FILENO, FileStream::AdoptFDPolicy::eDisconnectOnDestruction)));

        // Simple example using OpensFile, and ModuleGetterSetter
        [[maybe_unused]] uint16_t usePort = gAppConfiguration->WebServerPort.value_or (AppConfigurationType::kWebServerPort_Default);

        // Fancier examples
        TestUse1 ();
        TestUse2 ();
        TestUse3 ();
        TestUse4 ();

        return EXIT_SUCCESS;
    }
    catch (...) {
        IgnoreExceptionsForCall (cerr << endl << "EXCEPTION: {}"_f(current_exception ()) << endl);
        return EXIT_FAILURE;
    }
}
