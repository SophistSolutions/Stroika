/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#ifndef _Stroika_Foundation_Execution_Console_h_
#define _Stroika_Foundation_Execution_Console_h_ 1

#include "Stroika/Foundation/StroikaPreComp.h"

#include "Stroika/Foundation/Common/Common.h"

/**
 *  \file
 *
 *  The console (terminal window) this program is running in, if it has one.
 */

namespace Stroika::Foundation::Execution::Console {

    /**
     *  \brief Close the console window Windows opened just for this program, if it did; otherwise do nothing
     *
     *  Windows gives a console program a window of its own when the Start menu, the desktop or an installer starts it, and that
     *  window stays until the program exits. A program with nothing to show there calls this as it starts.
     *
     *  A program the user started in a shell window (e.g. a command prompt), or a script started, shares that window. It stays
     *  open, and what this program writes still appears there. So this suits a command that is started both ways.
     *
     *  It tells the two apart by how many programs are using the console, which Windows counts. A shell or script that started
     *  this program is using it too. Where this program is the only one, the window was opened for it: that includes a terminal
     *  told to run just this program, with no shell in it, and a window that the shell's start command opened.
     *
     *  On other platforms this does nothing, as starting a program opens no window for it there: one started from a menu or an
     *  installer simply runs without a terminal. Where there is a terminal window, it belongs to the terminal program the user,
     *  or the launcher, chose to run it in.
     *
     *  \note   Once the window is closed, what is written to cout and cerr is discarded, and cin is at its end. Any of them that
     *          was redirected, to a file or a pipe, still works.
     *
     *  \par Example Usage
     *      \code
     *          if (options->Has (kOpenWebPageOpt_)) {
     *              Execution::Console::CloseOwnWindow ();
     *              ...
     *      \endcode
     */
    void CloseOwnWindow () noexcept;

}

#endif /*_Stroika_Foundation_Execution_Console_h_*/
