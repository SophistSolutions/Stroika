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
         *  \note ***Not Cancelation Point*** - but since it allocates memory, it can throw
         * 
         *  \note - if you've distributed a copy of the program without symbols, you can use gdb to read back symbol names with:
         *      > gdb-multiarch Output/arm-linux-gnueabi/Debug/BLKQCL-Controller
         *        info symbol 0x770368
         *        info symbol 0x1b974
         *      ... etc for each symbol returned in []
         *
         *  \note   A frame shows its function's name where one can be found. On Linux, with GCC's libbacktrace - which
         *          configure uses wherever the compiler finds it (GCC ships it) - that is every function, from the program's
         *          symbol table and debug information (so in Release too, unless stripped), with its file and line
         *          (fIncludeSourceLines), and each function inlined into a frame a frame of its own. Without it - and on
         *          macOS - a name comes from the dynamic symbol table (boost's default, glibc's backtrace ()), which holds a
         *          program's own functions only if it is linked with -rdynamic - as Debug configurations are (configure's
         *          --apply-default-debug-flags; or --extra-linker-args -rdynamic). On UNIX, a frame with no name shows where
         *          its call lies instead, [<module>+0x<offset>]: on Linux, addr2line -f -C -i -e <module> 0x<offset> turns
         *          that into function, file and line (-i: with the functions inlined there) - for a stripped program, run
         *          against the unstripped build of it.
         *
         *  \note   BackTrace () Uses no Stroika classes internally (like String, InlineBuffer) etc, since
         *          doing so could create deadlocks in the likely use cases where one would want to call this, from
         *          a low level place where you might have locks.
         *
         *          This DOES - however - however, call STL routines and C-library routines, like string::CTOR {}
         *
         *  \note   On Windows, this maybe implemented using Boost, and may use COM, initializing it with unfriendly
         *          values (like MultiThreading init).
         *
         *          You can construct a Execution::Platform::Windows::COMInitializer before any invocations to Capture()
         *          (stacktrace) - to avoid problems caused by this (only really affects COM-based applications).
         *
         *  \note   There was a proposal to add something like this to C++20 (http://www.open-std.org/jtc1/sc22/wg21/docs/papers/2019/p0881r5.html)
         *          but it doesn't appear to have made the cat.
         *
         *          For now, typically delegate to https://www.boost.org/doc/libs/1_65_1/doc/html/stacktrace.html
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
