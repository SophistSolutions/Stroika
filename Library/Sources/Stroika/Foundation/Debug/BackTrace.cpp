/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#include "Stroika/Foundation/StroikaPreComp.h"

#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <limits>
#include <optional>
#include <sstream>
#include <string>
#include <vector>

#if qStroika_Platform_POSIX
#include <cxxabi.h>
#include <dlfcn.h>
#include <execinfo.h>
#endif
#if qStroika_Platform_Linux
#include <link.h>
#endif
#if qStroika_Platform_Windows
#include <Windows.h>
#endif

// Built with the thread sanitizer? Debug::kBuiltWithThreadSanitizer's test, as an #if needs it (Sanitizer.h)
#if defined(__SANITIZE_THREAD__)
#define qBuiltWithThreadSanitizer_ 1
#elif defined(__has_feature)
#if __has_feature(thread_sanitizer)
#define qBuiltWithThreadSanitizer_ 1
#endif
#endif
#if not defined(qBuiltWithThreadSanitizer_)
#define qBuiltWithThreadSanitizer_ 0
#endif

/*
 *  The backend - one, the best this build has, each its own CaptureWith..._ function below:
 *      o   GCC's libbacktrace (Linux, where the compiler finds it): every function named, in Release too
 *      o   else std::stacktrace (Windows, as MSVC builds C++23; libstdc++'s in C++23, which is libbacktrace too)
 *      o   else, on Windows, boost's
 *      o   else execinfo's backtrace () - unrelated to libbacktrace, despite the name (macOS, Linux without libbacktrace, and
 *          any build with the thread sanitizer)
 *  Not libbacktrace under the thread sanitizer: libbacktrace synchronizes its threads with atomics the sanitizer cannot see
 *  (libbacktrace is not built with it), so the sanitizer reports races in it - and can deadlock: reporting one, it holds its
 *  own lock and waits for glibc's loader lock, while another thread, setting libbacktrace up, holds the loader lock and waits
 *  for the sanitizer's (seen with g++ 15, Ubuntu 26.10).
 */
#if qStroika_HasComponent_libbacktrace and not qBuiltWithThreadSanitizer_
#define qImplementWith_LibBacktrace_ 1
#include <backtrace.h>
#elif defined(__cpp_lib_stacktrace) and not qBuiltWithThreadSanitizer_
#define qImplementWith_StdStacktrace_ 1
#include <stacktrace>
#elif qStroika_Platform_Windows and qStroika_HasComponent_boost
#define qImplementWith_Boost_ 1
// BOOST_STACKTRACE_USE_WINDBG seems to be default on windows, and very slow
#define BOOST_STACKTRACE_USE_WINDBG_CACHED 1
#include <boost/stacktrace.hpp>
#elif qStroika_Platform_POSIX
#define qImplementWith_Execinfo_ 1
#endif

#include "Stroika/Foundation/Characters/LineEndings.h"
#include "Stroika/Foundation/Characters/SDKString.h"
#include "Stroika/Foundation/Debug/Sanitizer.h"
#include "Stroika/Foundation/Execution/Finally.h"
#include "Stroika/Foundation/Execution/Thread.h"

#include "BackTrace.h"

using namespace Stroika::Foundation;
using namespace Stroika::Foundation::Characters;
using namespace Stroika::Foundation::Debug;

namespace {
    // One frame of the backtrace, numbered, on its own line - after a "..." line, before the first, where the skipped frames
    // were (Capture's own, at least)
    [[maybe_unused]] void WriteFrame_ (stringstream& out, unsigned int frameNumber, const string& frame)
    {
        if (frameNumber == 0) {
            out << "..." << Characters::kEOL<char>;
        }
        out.width (2);
        out << frameNumber;
        out.width (0);
        out << "# " << frame << ";" << Characters::kEOL<char>;
    }

#if qStroika_Platform_POSIX
    // Where a frame's call lies - "[<module>+0x<offset>]", the arguments addr2line takes - for a frame with no name; where
    // dladdr finds no module, just the call's address, "[0x<address>]" (dyld's start under Rosetta, as of macOS 26.5). A
    // frame's address is where its call returns to, just past the call: one byte back is in the call, whose line - and
    // function - addr2line should give. On Linux the offset is from the module's load bias, as addr2line wants: how far it
    // was loaded from where it was linked - for a shared library or a position-independent program its base, but 0 for a
    // program linked without PIE (-no-pie). Elsewhere it is from the module's base (dli_fbase).
    [[maybe_unused]] string ModuleAndOffset_ (const void* returnAddress)
    {
        const void*         call = static_cast<const std::byte*> (returnAddress) - 1;
        Dl_info             info{};
        optional<uintptr_t> loadBias;
#if qStroika_Platform_Linux
        link_map* module = nullptr;
        if (::dladdr1 (call, &info, reinterpret_cast<void**> (&module), RTLD_DL_LINKMAP) != 0 and module != nullptr) {
            loadBias = module->l_addr;
        }
#else
        if (::dladdr (call, &info) != 0 and info.dli_fbase != nullptr) {
            loadBias = reinterpret_cast<uintptr_t> (info.dli_fbase);
        }
#endif
        stringstream o;
        o << "[";
        if (loadBias) {
            o << (info.dli_fname == nullptr ? "?" : info.dli_fname) << "+";
        }
        o << "0x" << hex << reinterpret_cast<uintptr_t> (call) - loadBias.value_or (0) << "]";
        return o.str ();
    }

    // a C++ (mangled) name as the source writes it - or as given, if it is not one
    [[maybe_unused]] string Demangle_ (const char* name)
    {
        int                     status    = -1;
        char*                   demangled = abi::__cxa_demangle (name, nullptr, nullptr, &status);
        [[maybe_unused]] auto&& cleanup   = Execution::Finally ([demangled] () noexcept { ::free (demangled); });
        return status == 0 and demangled != nullptr ? string{demangled} : string{name};
    }
#endif

#if defined(qImplementWith_LibBacktrace_)
    // libbacktrace's state for this program: made once, as first needed, and kept - libbacktrace has no way to free one. Threaded,
    // as any thread may take a backtrace
    backtrace_state* LibBacktraceState_ ()
    {
        static backtrace_state* sState_ = ::backtrace_create_state (nullptr, 1, [] (void*, const char*, int) {}, nullptr);
        return sState_;
    }

    // a frame - or a function inlined into one - as libbacktrace describes it: its function, from the debug information, else
    // the symbol table's name for its code, else where that code lies; pc is in the call (not where it returns to)
    string LibBacktraceFrame_ (uintptr_t pc, const char* file, int line, const char* function, bool includeSourceLines)
    {
        string frame;
        if (function != nullptr) {
            frame = Demangle_ (function);
            if (includeSourceLines and file != nullptr) {
                frame += string{" at "} + file + ":" + to_string (line);
            }
            return frame;
        }
        ::backtrace_syminfo (
            LibBacktraceState_ (), pc,
            [] (void* data, uintptr_t, const char* symbol, uintptr_t, uintptr_t) {
                if (symbol != nullptr) {
                    *static_cast<string*> (data) = Demangle_ (symbol);
                }
            },
            [] (void*, const char*, int) {}, &frame);
        return frame.empty () ? ModuleAndOffset_ (reinterpret_cast<const void*> (pc + 1)) : frame;
    }

    // each frame named from the program's symbol table and debug information, which libbacktrace reads from its files - in a
    // Release build too - with each function inlined into it a frame of its own, innermost first
    dont_inline string CaptureWithLibBacktrace_ (unsigned int skipFrames, unsigned int maxFrames, bool includeSourceLines)
    {
        stringstream out;
        struct Walk_ {
            bool          fIncludeSourceLines;
            unsigned int  fMaxFrames;
            unsigned int  fFrames;
            stringstream* fOut;
        } walk{includeSourceLines, maxFrames, 0, &out};
        auto onFrame = [] (void* data, uintptr_t pc, const char* file, int line, const char* function) -> int {
            Walk_& w = *static_cast<Walk_*> (data);
            if (pc == static_cast<uintptr_t> (-1)) {
                // past the outermost frame (_start), where the unwinder stopped: address 0, backed up by one as libbacktrace
                // backs up each return address into its call - no frame at all
                return 0;
            }
            if (w.fFrames >= w.fMaxFrames) {
                return 1; // ends the walk
            }
            WriteFrame_ (*w.fOut, w.fFrames++, LibBacktraceFrame_ (pc, file, line, function, w.fIncludeSourceLines));
            return 0;
        };
        ::backtrace_full (LibBacktraceState_ (), static_cast<int> (skipFrames), onFrame, [] (void*, const char*, int) {}, &walk);
        return out.str ();
    }
#endif

#if defined(qImplementWith_StdStacktrace_)
    // each frame as std::stacktrace describes it - from the program's .pdb (MSVC), or libbacktrace (libstdc++)
    dont_inline string CaptureWithStdStacktrace_ (unsigned int skipFrames, unsigned int maxFrames, bool includeSourceLines)
    {
        // current () requires skip + max_depth to fit its size_type - just 16 bits in libstdc++, and 32 for MSVC x86 - and the
        // default maxFrames is UINT_MAX
        auto st = std::stacktrace::current (skipFrames, min<size_t> (maxFrames, numeric_limits<std::stacktrace::size_type>::max () - skipFrames));
        stringstream out;
        unsigned int frameNumber = 0;
        for (const stacktrace_entry& entry : st) {
#if qCompilerAndStdLib_stacktrace_ends_with_empty_entry_Buggy
            if (not entry) {
                continue;
            }
#endif
            string frame = entry.description ();
            if (frame.empty ()) {
                // no name: its source file and line, where debug information gives them; else where its code lies
                if (not entry.source_file ().empty ()) {
                    frame = entry.source_file () + ":" + to_string (entry.source_line ());
                }
#if qStroika_Platform_POSIX
                else {
                    frame = ModuleAndOffset_ (reinterpret_cast<const void*> (entry.native_handle ()));
                }
#endif
            }
            else if (includeSourceLines and not entry.source_file ().empty ()) {
                frame += " at " + entry.source_file () + ":" + to_string (entry.source_line ());
            }
            WriteFrame_ (out, frameNumber++, frame);
        }
        return out.str ();
    }
#endif

#if qStroika_Platform_Windows
    // This applies only to a backtrace captured from code that Windows runs while holding its loader lock: e.g. a thread's
    // thread_local destructors, which run as the thread ends, or a DLL's DllMain, which constructs and destroys the DLL's
    // static objects. Naming frames there deadlocks, so such a backtrace gets the frames' addresses only; everywhere else,
    // frames are named as usual.
    // The loader lock (one per process) is the lock Windows takes to start or end a thread, and to load or unload a DLL - so a
    // new thread must wait for it before it can start. std::stacktrace_entry::description () and boost's stacktrace (both use
    // dbgeng) start a thread the first time they name a frame, and wait for it - which, while the lock is held, never happens
    // (as of MSVC 19.52, Windows 11).
    // RtlIsThreadWithinLoaderCallout is ntdll's - exported, though not documented: where it is missing, WithinLoaderLock_ ()
    // returns false, and frames are named as before.
    bool WithinLoaderLock_ ()
    {
        using RtlIsThreadWithinLoaderCallout_ = BOOLEAN (NTAPI*) ();
        static const auto sIsWithin_          = reinterpret_cast<RtlIsThreadWithinLoaderCallout_> (
            ::GetProcAddress (::GetModuleHandleW (L"ntdll.dll"), "RtlIsThreadWithinLoaderCallout"));
        return sIsWithin_ != nullptr and sIsWithin_ () != FALSE;
    }

    // each frame's address only - capturing them names nothing, so is safe holding the loader lock
    dont_inline string CaptureAddresses_ (unsigned int skipFrames, unsigned int maxFrames)
    {
        Stroika_ATTRIBUTE_INDETERMINATE void* frames[128];
        USHORT n = ::RtlCaptureStackBackTrace (skipFrames, min<DWORD> (maxFrames, static_cast<DWORD> (size (frames))), frames, nullptr);
        stringstream out;
        for (USHORT i = 0; i < n; ++i) {
            stringstream frame;
            frame << "[0x" << hex << reinterpret_cast<uintptr_t> (frames[i]) << "]";
            WriteFrame_ (out, i, frame.str ());
        }
        out << "(addresses only: within Windows' loader lock, naming them would deadlock)" << Characters::kEOL<char>;
        return out.str ();
    }
#endif

#if defined(qImplementWith_Boost_)
    // boost skips its own frames (its constructors are force-inlined; init and collect skip themselves) - so skip just ours,
    // and let it apply the limit too
    dont_inline string CaptureWithBoost_ (unsigned int skipFrames, unsigned int maxFrames, bool includeSourceLines)
    {
        auto         bt = boost::stacktrace::stacktrace (skipFrames, maxFrames);
        stringstream out;
        for (size_t i = 0; i < bt.size (); ++i) {
            WriteFrame_ (out, static_cast<unsigned int> (i), includeSourceLines ? boost::stacktrace::to_string (bt[i]) : bt[i].name ());
        }
        return out.str ();
    }
#endif

#if defined(qImplementWith_Execinfo_)
    // execinfo's backtrace () gives just each frame's address: each is named from the dynamic symbol table (dladdr) - where a
    // program's own functions are only if it exports them (macOS does; Linux only with -rdynamic), and never one with
    // internal linkage - else shown as where its code lies
    dont_inline string CaptureWithExecinfo_ (unsigned int skipFrames, unsigned int maxFrames)
    {
        if constexpr (Debug::kBuiltWithAddressSanitizer or Debug::kBuiltWithThreadSanitizer) {
            ++skipFrames; // ASan and TSan interpose on backtrace (), so their interceptor is its first frame
        }
        vector<void*> frames (min<size_t> (static_cast<size_t> (skipFrames) + maxFrames, 256)); // backtrace () takes an int count
        int           n = ::backtrace (frames.data (), static_cast<int> (frames.size ()));
        stringstream  out;
        for (int i = static_cast<int> (skipFrames); i < n; ++i) {
            const void* call = static_cast<const std::byte*> (frames[i]) - 1; // one byte back from where it returns: in the call
            Dl_info     info{};
            WriteFrame_ (out, static_cast<unsigned int> (i) - skipFrames,
                         ::dladdr (call, &info) != 0 and info.dli_sname != nullptr ? Demangle_ (info.dli_sname) : ModuleAndOffset_ (frames[i]));
        }
        return out.str ();
    }
#endif
}

/*
 ********************************************************************************
 ************************ Debug::BackTrace::Capture *****************************
 ********************************************************************************
 */

dont_inline wstring Debug::BackTrace::Capture ([[maybe_unused]] const BackTrace::Options& options)
{
    // Throw () logs a Capture (), and Capture () calls code that may throw (character conversion, allocation) - so a
    // Capture () inside a Capture () returns nothing, rather than recursing
    static thread_local bool tCapturing_{false};
    if (tCapturing_) {
        return wstring{};
    }
    tCapturing_                   = true;
    [[maybe_unused]] auto&& clear = Execution::Finally ([] () noexcept { tCapturing_ = false; });

    Execution::Thread::SuppressInterruptionInContext suppressAborts;
    // fSkipFrames = 0 starts at Capture's caller: so two frames are always skipped, Capture's own and the CaptureWith..._
    // function's it calls. Both are always there: each is dont_inline - Capture too, or link-time code generation (MSVC's
    // -LTCG) inlines it into its caller, whose frame is then the one skipped - and each does work after its call, so that
    // call is not its last, which an optimizer could make a tail call, leaving no frame of its own.
    [[maybe_unused]] unsigned int skipFrames = options.fSkipFrames.value_or (BackTrace::Options::sDefault_SkipFrames) + 2;
    [[maybe_unused]] unsigned int maxFrames  = options.fMaxFrames.value_or (BackTrace::Options::sDefault_MaxFrames);
    [[maybe_unused]] bool includeSourceLines = options.fIncludeSourceLines.value_or (BackTrace::Options::sDefault_IncludeSourceLines);
#if qStroika_Platform_Windows
    if (WithinLoaderLock_ ()) {
        return Characters::NarrowSDK2Wide (CaptureAddresses_ (skipFrames, maxFrames), eIgnoreErrors);
    }
#endif
#if defined(qImplementWith_LibBacktrace_)
    string text = CaptureWithLibBacktrace_ (skipFrames, maxFrames, includeSourceLines);
#elif defined(qImplementWith_StdStacktrace_)
    string text = CaptureWithStdStacktrace_ (skipFrames, maxFrames, includeSourceLines);
#elif defined(qImplementWith_Boost_)
    string text = CaptureWithBoost_ (skipFrames, maxFrames, includeSourceLines);
#elif defined(qImplementWith_Execinfo_)
    string text = CaptureWithExecinfo_ (skipFrames, maxFrames);
#else
    string text; // no backend in this build: nothing to show
#endif
    return Characters::NarrowSDK2Wide (text, eIgnoreErrors);
}
