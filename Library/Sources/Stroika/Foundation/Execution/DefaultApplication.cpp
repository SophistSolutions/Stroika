/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#include "Stroika/Foundation/StroikaPreComp.h"

#if qStroika_Platform_Windows
#include <Windows.h>

#include <shellapi.h>
#endif

#include "Stroika/Foundation/Characters/Format.h"
#include "Stroika/Foundation/Characters/String.h"
#include "Stroika/Foundation/Debug/Trace.h"
#include "Stroika/Foundation/Execution/OperationNotSupportedException.h"
#include "Stroika/Foundation/Execution/ProcessRunner.h"
#if qStroika_Platform_Windows
#include "Stroika/Foundation/Execution/Platform/Windows/COM.h"
#include "Stroika/Foundation/Execution/Platform/Windows/Exception.h"
#endif
#include "Stroika/Foundation/IO/Network/URI.h"

#include "DefaultApplication.h"

using namespace Stroika::Foundation;
using namespace Stroika::Foundation::Characters;
using namespace Stroika::Foundation::Characters::Literals;
using namespace Stroika::Foundation::Containers;
using namespace Stroika::Foundation::Execution;

using IO::Network::URI;

#if qStroika_Platform_Windows
#pragma comment(lib, "ole32.lib")   // COMInitializer
#pragma comment(lib, "Shell32.lib") // ShellExecuteExW ()
#endif

/*
 ********************************************************************************
 ********************* Execution::OpenInDefaultApplication **********************
 ********************************************************************************
 */

namespace {
    /*
     *  what is a URI, percent-encoded, or a document's absolute path.
     */
    void Open_ (const String& what)
    {
        Debug::TraceContextBumper ctx{"Execution::OpenInDefaultApplication", "what={}"_f, what};
#if qStroika_Platform_Linux
        // Detached, as where there is no desktop environment xdg-open runs the application itself, and lasts as long as it does
        (void)ProcessRunner{CommandLine{Sequence<String>{"xdg-open"sv, what}}, ProcessRunner::Options{.fDetached = true}}.RunInBackground ();
#elif qStroika_Platform_MacOS
        // This exits once it has asked for the application, and its exit status says whether that worked
        (void)ProcessRunner{CommandLine{Sequence<String>{"open"sv, what}}}.Run ();
#elif qStroika_Platform_Windows
        /*
         *  Windows may have a shell extension open it, through COM, so COM should be initialized, as Microsoft's documentation of
         *  ShellExecuteEx says. On a thread already using COM in the other mode, COMInitializer leaves it as it is.
         */
        const Execution::Platform::Windows::COMInitializer initCOMForScope{static_cast<COINIT> (COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE)};
        const wstring file = what.As<wstring> ();
        // NOASYNC: finish before returning, as this process may exit right after. FLAG_NO_UI: report a failure to the caller, not in a message box
        SHELLEXECUTEINFOW info{
            .cbSize = sizeof (SHELLEXECUTEINFOW), .fMask = SEE_MASK_NOASYNC | SEE_MASK_FLAG_NO_UI, .lpFile = file.c_str (), .nShow = SW_SHOWNORMAL};
        Execution::Platform::Windows::ThrowIfZeroGetLastError (::ShellExecuteExW (&info));
#else
        Throw (OperationNotSupportedException{"OpenInDefaultApplication"sv});
#endif
    }
}

void Execution::OpenInDefaultApplication (const URI& uri)
{
    Require (uri.GetScheme ().has_value ());
    Open_ (uri.As<String> ());
}

void Execution::OpenInDefaultApplication (const filesystem::path& document)
{
    Open_ (String{filesystem::absolute (document)});
}
