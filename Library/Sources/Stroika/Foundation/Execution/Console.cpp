/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#include "Stroika/Foundation/StroikaPreComp.h"

#if qStroika_Platform_Windows
#include <cstdio>
#include <initializer_list>
#include <span>
#include <utility>

#include <Windows.h>

#include <io.h>
#endif

#include "Console.h"

using namespace Stroika::Foundation;
using namespace Stroika::Foundation::Execution;

/*
 ********************************************************************************
 *********************** Execution::Console::CloseOwnWindow *********************
 ********************************************************************************
 */
void Execution::Console::CloseOwnWindow () noexcept
{
#if qStroika_Platform_Windows
    DWORD ids[1]; // GetConsoleProcessList returns how many programs share the console, however few of their IDs fit here
    if (::GetConsoleProcessList (ids, 1) != 1) {
        return; // no console, or one that whoever started this program is using too
    }
    /*
     *  FreeConsole closes the handles stdin, stdout and stderr began with, but the streams would go on using their numbers, which
     *  Windows then gives to the files and sockets opened next: writing to cerr would write into one of those. So first switch
     *  the streams that are on the console to NUL.
     *
     *  NUL's handles likely get the same numbers, as those were just freed, and FreeConsole goes by number (seen on Windows 11):
     *  so protect them from being closed until it is done.
     */
    HANDLE onNUL[3];
    size_t nOnNUL{};
    for (auto [stream, mode] : initializer_list<pair<FILE*, const char*>>{{stdin, "r"}, {stdout, "w"}, {stderr, "w"}}) {
        auto  getHandle = [=] () { return reinterpret_cast<HANDLE> (::_get_osfhandle (::_fileno (stream))); };
        DWORD consoleMode; // only a console has one
        FILE* ignored;
        if (::GetConsoleMode (getHandle (), &consoleMode) and ::freopen_s (&ignored, "NUL", mode, stream) == 0) {
            onNUL[nOnNUL] = getHandle ();
            (void)::SetHandleInformation (onNUL[nOnNUL++], HANDLE_FLAG_PROTECT_FROM_CLOSE, HANDLE_FLAG_PROTECT_FROM_CLOSE);
        }
    }
    (void)::FreeConsole ();
    for (HANDLE h : span{onNUL, nOnNUL}) {
        (void)::SetHandleInformation (h, HANDLE_FLAG_PROTECT_FROM_CLOSE, 0);
    }
#endif
}
