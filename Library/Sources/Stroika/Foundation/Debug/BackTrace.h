/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#ifndef _Stroika_Foundation_Debug_Backtrace_h_
#define _Stroika_Foundation_Debug_Backtrace_h_ 1

#include "Stroika/Foundation/StroikaPreComp.h"

#include <limits>

#include "Stroika/Foundation/Characters/String.h"

/**
 *  \file
 *
 */

namespace Stroika::Foundation::Debug {

    namespace BackTrace {
        struct Options {
            /**
             * SkipFrames allows skipping the initial couple of frames that are really implementation details of the stacktrace code
             * and uninteresting.
             */
            optional<unsigned int>     fSkipFrames;
            static inline unsigned int sDefault_SkipFrames = 0;

            /**
             * Max frames to return (doesn't count skipped frames)
             */
            optional<unsigned int>     fMaxFrames;
            static inline unsigned int sDefault_MaxFrames = numeric_limits<unsigned int>::max ();

            /**
             * IncludeSourceLines wont always work, and defaults off cuz makes stacktrace longer without adding much value.
             */
            optional<bool>     fIncludeSourceLines;
            static inline bool sDefault_IncludeSourceLines = false;
        };

        /**
         *  Return a string/printable version of the current stack backtrace (deepest part of the stack first). This is handy in debugging.
         *
         *  This function will fail gracefully and return an empty string if needed.
         *
         *  There are cases where one would want to limit the number of 'stack frames' returned - since this is just used
         *  for debugging...
         *
         *  The frames are EOL (line) delimited.
         *
         *  \note ***Not Cancellation Point*** - but since it allocates memory, it can throw
         * 
         *  \note - if you've distributed a copy of the program without symbols, you can use gdb to read back symbol names with:
         *      > gdb-multiarch Output/arm-linux-gnueabi/Debug/BLKQCL-Controller
         *        info symbol 0x770368
         *        info symbol 0x1b974
         *      ... etc for each symbol returned in []
         *
         *  \note   A frame shows its function's name where one can be found - from the best source the build has:
         *          o   Linux: GCC's libbacktrace, which configure uses wherever the compiler finds it (GCC ships it): every
         *              function, from the program's symbol table and debug information (so in Release too, unless stripped),
         *              with its file and line (fIncludeSourceLines), and each function inlined into a frame a frame of its own.
         *          o   Windows: std::stacktrace (as MSVC builds C++23): every function, from the program's .pdb; else boost's.
         *          o   macOS - and Linux without libbacktrace, or built with the thread sanitizer (with which libbacktrace does
         *              not work): the dynamic symbol table (dladdr), which holds a program's own functions where it exports
         *              them - macOS does; Linux only if linked with -rdynamic, as Debug configurations are (configure's
         *              --apply-default-debug-flags; or --extra-linker-args -rdynamic) - and never one with internal linkage.
         *          On UNIX, a frame with no name shows where its call lies instead, [<module>+0x<offset>] - or, where no
         *          module is known, just its address, [0x<address>]. On Linux, addr2line -f -C -i -e <module> 0x<offset>
         *          turns [<module>+0x<offset>] into function, file and line (-i: with the functions inlined there) - for a
         *          stripped program, run against the unstripped build of it.
         *
         *  \note   BackTrace () Uses no Stroika classes internally (like String, InlineBuffer) etc, since
         *          doing so could create deadlocks in the likely use cases where one would want to call this, from
         *          a low level place where you might have locks.
         *
         *          This DOES - however - however, call STL routines and C-library routines, like string::CTOR {}
         *
         *  \note   On Windows the names come through DbgEng, whose symbol path - with no _NT_SYMBOL_PATH set - is Microsoft's
         *          symbol server (cache*;SRV*https://msdl.microsoft.com/download/symbols), wherever symsrv.dll loads (Windows
         *          Server's System32 has it): a process's first backtrace then asks that server for the program's own .pdb,
         *          over the network, which can be slow, and keeps a copy of each .pdb it loads in a sym directory. Set
         *          _NT_SYMBOL_PATH - to the program's directory, say - to keep it local.
         *
         *  \note   On Windows without std::stacktrace (a C++20 build), this uses boost's, which may use COM, initializing it
         *          with unfriendly values (like MultiThreading init). You can construct a
         *          Execution::Platform::Windows::COMInitializer before any invocations to Capture() (stacktrace) - to avoid
         *          problems caused by this (only really affects COM-based applications).
         *
         *  \note The first few frames are internal to the implementation of BackTrace() so not interesting
         *
         *  \note   The stack walk can stop early. On x86 it stops at the first frame without a frame pointer - and optimized
         *          MSVC x86 builds omit them (-Oy, the Release default) - often after a single frame, but how far it gets
         *          differs from one call site to the next. Build with -Oy- to get whole backtraces there. x64 (table-based
         *          unwinding) is not affected.
         */
        wstring Capture (const Options& options = {});
    }

}
#endif /*_Stroika_Foundation_Debug_Backtrace_h_*/
