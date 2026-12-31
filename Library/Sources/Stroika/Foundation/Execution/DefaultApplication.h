/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#ifndef _Stroika_Foundation_Execution_DefaultApplication_h_
#define _Stroika_Foundation_Execution_DefaultApplication_h_ 1

#include "Stroika/Foundation/StroikaPreComp.h"

#include <filesystem>

#include "Stroika/Foundation/Common/Common.h"

/**
 *  \file
 */

namespace Stroika::Foundation::IO::Network {
    class URI;
}

namespace Stroika::Foundation::Execution {

    /**
     *  \brief Open this in the application the user has for it: a web address in their browser, a document in its viewer or editor
     *
     *  It does what double-clicking it on the desktop does. The system picks the application, and often hands it to one
     *  already running (e.g. a browser adds a tab). So there is no process to wait for or to stop, and no exit status: to run a
     *  program you name, use ProcessRunner.
     *
     *  This returns once the system has been asked, not when the user is done with what it opened. It throws if the system
     *  answers that it cannot be opened: e.g. there is no such file, or no application for it. On Linux it throws only if there
     *  is no xdg-open to ask (e.g. on a computer with no desktop). What xdg-open then makes of it is not known, as xdg-open can
     *  run for as long as the application does.
     *
     *  \note   Opening a program runs it, on Windows even from a file: URI. So check anything that came from elsewhere before
     *          passing it here: e.g. that a URI's scheme is http or https.
     *
     *  \note   It opens on this computer, for the user this process runs as. A service has no desktop to show it on.
     *
     *  \note   Say which it is, URI{"..."} or filesystem::path{"..."}: a string alone could be either, and does not compile.
     *
     *  \par Example Usage
     *      \code
     *          OpenInDefaultApplication (URI{"https://github.com/SophistSolutions/Stroika"});
     *          OpenInDefaultApplication (IO::FileSystem::WellKnownLocations::GetTemporary () / "report.html");
     *      \endcode
     *
     *  \pre uri.GetScheme ().has_value ()
     */
    void OpenInDefaultApplication (const IO::Network::URI& uri);
    void OpenInDefaultApplication (const filesystem::path& document); ///< \brief a relative path is from this process's current directory

}

#endif /*_Stroika_Foundation_Execution_DefaultApplication_h_*/
