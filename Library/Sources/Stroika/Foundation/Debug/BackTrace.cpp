/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#include "Stroika/Foundation/StroikaPreComp.h"

#include <cstdlib> // to force __GLIBCXX__ define reference
#include <sstream>

#if qStroika_Platform_POSIX
#include <dlfcn.h>
#endif

#if qStroika_Platform_Linux
#include <execinfo.h>
#include <link.h>
#include <unistd.h>
#if defined(__GNUC__) && defined(__GLIBCXX__)
#include <cxxabi.h>
#endif
#elif qStroika_Platform_MacOS
#define BOOST_STACKTRACE_GNU_SOURCE_NOT_REQUIRED 1
#elif qStroika_Platform_Windows
#include <Windows.h>
// BOOST_STACKTRACE_USE_WINDBG seems to be default on windows, and very slow
#define BOOST_STACKTRACE_USE_WINDBG_CACHED 1
#endif

#if qStroika_HasComponent_libbacktrace
#include <backtrace.h>
#include <cxxabi.h>
#endif

#if defined(__cpp_lib_stacktrace)
#include <stacktrace>
#endif

#if qStroika_HasComponent_boost
#include <boost/stacktrace.hpp>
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
#if qStroika_Platform_POSIX
    // Where a frame's call lies - "[<module>+0x<offset>]", the arguments addr2line takes - for a frame with no name; "" if
    // dladdr cannot tell. A frame's address is where its call returns to, just past the call: one byte back is in the call,
    // whose line - and function - addr2line should give. On Linux the offset is from the module's load bias, as addr2line
    // wants: how far it was loaded from where it was linked - for a shared library or a position-independent program its
    // base, but 0 for a program linked without PIE (-no-pie). Elsewhere it is from the module's base (dli_fbase).
    [[maybe_unused]] string ModuleAndOffset_ (const void* returnAddress)
    {
        const void* call = static_cast<const std::byte*> (returnAddress) - 1;
        Dl_info     info{};
#if qStroika_Platform_Linux
        link_map* module = nullptr;
        if (::dladdr1 (call, &info, reinterpret_cast<void**> (&module), RTLD_DL_LINKMAP) == 0 or module == nullptr) {
            return string{};
        }
        uintptr_t loadBias = module->l_addr;
#else
        if (::dladdr (call, &info) == 0 or info.dli_fbase == nullptr) {
            return string{};
        }
        uintptr_t loadBias = reinterpret_cast<uintptr_t> (info.dli_fbase);
#endif
        stringstream o;
        o << "[" << (info.dli_fname == nullptr ? "?" : info.dli_fname) << "+0x" << hex << reinterpret_cast<uintptr_t> (call) - loadBias << "]";
        return o.str ();
    }
#endif

#if qStroika_HasComponent_libbacktrace
    // libbacktrace's state for this program: made once, as first needed, and kept - libbacktrace has no way to free one. Threaded,
    // as any thread may take a backtrace
    backtrace_state* LibBacktraceState_ ()
    {
        static backtrace_state* sState_ = ::backtrace_create_state (nullptr, 1, [] (void*, const char*, int) {}, nullptr);
        return sState_;
    }

    // a C++ (mangled) name as the source writes it - or as given, if it is not one
    string Demangle_ (const char* name)
    {
        int                     status    = -1;
        char*                   demangled = abi::__cxa_demangle (name, nullptr, nullptr, &status);
        [[maybe_unused]] auto&& cleanup   = Execution::Finally ([demangled] () noexcept { ::free (demangled); });
        return status == 0 and demangled != nullptr ? string{demangled} : string{name};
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
#endif
}

/*
 ********************************************************************************
 ************************ Debug::BackTrace::Capture *****************************
 ********************************************************************************
 */
wstring Debug::BackTrace::Capture ([[maybe_unused]] const BackTrace::Options& options)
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
    [[maybe_unused]] unsigned int                    useSkipFrames = options.fSkipFrames.value_or (BackTrace::Options::sDefault_SkipFrames);

    useSkipFrames += 1; // always skip this frame, because anyone calling BackTrace() doens't care to see its implementation in the trace

    [[maybe_unused]] unsigned usingMaxFrames = options.fMaxFrames.value_or (BackTrace::Options::sDefault_MaxFrames);

#if qStroika_HasComponent_libbacktrace
    // each frame named from the program's symbol table and debug information, which libbacktrace reads from its files - in a
    // Release build too - with each function inlined into it a frame of its own, innermost first
    struct Walk_ {
        bool         fIncludeSourceLines;
        unsigned int fMaxFrames;
        unsigned int fFrames{0};
        stringstream fOut;
    } walk{options.fIncludeSourceLines.value_or (BackTrace::Options::sDefault_IncludeSourceLines), usingMaxFrames};
    auto onFrame = [] (void* data, uintptr_t pc, const char* file, int line, const char* function) -> int {
        Walk_& w = *static_cast<Walk_*> (data);
        if (pc == static_cast<uintptr_t> (-1)) {
            // past the outermost frame (_start), where the unwinder stopped: address 0, backed up by one as libbacktrace backs
            // up each return address into its call - no frame at all
            return 0;
        }
        if (w.fFrames >= w.fMaxFrames) {
            return 1; // ends the walk
        }
        if (w.fFrames == 0) {
            w.fOut << "..." << Characters::kEOL<char>; // where the skipped frames were - Capture's own, at least
        }
        w.fOut.width (2);
        w.fOut << w.fFrames++;
        w.fOut.width (0);
        w.fOut << "# " << LibBacktraceFrame_ (pc, file, line, function, w.fIncludeSourceLines) << ";" << Characters::kEOL<char>;
        return 0;
    };
    ::backtrace_full (LibBacktraceState_ (), static_cast<int> (useSkipFrames), onFrame, [] (void*, const char*, int) {}, &walk);
    return Characters::NarrowSDK2Wide (walk.fOut.str (), eIgnoreErrors);
#elif defined(__cpp_lib_stacktrace)
    // current () requires skip + max_depth to fit its size_type - just 16 bits in libstdc++, and 32 for MSVC x86 - and the
    // default usingMaxFrames is UINT_MAX
    auto st = std::stacktrace::current (useSkipFrames, min<size_t> (usingMaxFrames, numeric_limits<std::stacktrace::size_type>::max () - useSkipFrames));
    stringstream o;
    for (const stacktrace_entry& entry : st) {
#if qCompilerAndStdLib_stacktrace_ends_with_empty_entry_Buggy
        if (not entry) {
            continue;
        }
#endif
        string eText = entry.description ();
        if (eText.empty ()) {
            // no name: its source file and line, where debug information gives them; else where its code lies
            eText = entry.source_file ();
            if (not eText.empty ()) {
                eText += "#" + to_string (entry.source_line ());
            }
#if qStroika_Platform_POSIX
            else {
                eText = ModuleAndOffset_ (reinterpret_cast<const void*> (entry.native_handle ()));
            }
#endif
        }
        else if (options.fIncludeSourceLines.value_or (BackTrace::Options::sDefault_IncludeSourceLines)) {
            eText += "#" + to_string (entry.source_line ());
        }
        o << eText << ";" << Characters::kEOL<char>;
    }
    return Characters::NarrowSDK2Wide (o.str (), eIgnoreErrors);
#elif qStroika_HasComponent_boost
    using namespace boost;

    // boost skips its own frames (its constructors are force-inlined; init and collect skip themselves), in Debug or
    // Release - so skip just ours, and let it apply the limit too
    auto bt = stacktrace::stacktrace (useSkipFrames, usingMaxFrames);

    wstringstream result; // avoid use of StringBuild to avoid dependencies on the rest of stroika
    streamsize    w      = result.width ();
    size_t        frames = bt.size ();

    if (useSkipFrames != 0 and frames != 0) {
        result << L"..." << Characters::kEOL<wchar_t>;
    }

    bool includeSrcLines = options.fIncludeSourceLines.value_or (BackTrace::Options::sDefault_IncludeSourceLines);
    for (size_t i = 0; i < frames; ++i) {
        result.width (2);
        result << i;
        result.width (w);
        result << L"# ";
        string name  = bt[i].name ();
        string frame = includeSrcLines ? boost::stacktrace::to_string (bt[i]) : name;
#if qStroika_Platform_POSIX
        if (name.empty ()) {
            string where = ModuleAndOffset_ (bt[i].address ());
            frame += (frame.empty () or where.empty () ? "" : " ") + where;
        }
#endif
        result << String::FromNarrowSDKString (frame).As<wstring> ();
        result << L";" << Characters::kEOL<wchar_t>;
    }
    return result.str ();
#elif qStroika_Platform_Linux
    /*
     *  @see http://man7.org/linux/man-pages/man3/backtrace.3.html
     */
    constexpr size_t kMaxStackSize_ = 100; // could look at return size and re-run if equals exactly...
    // @todo combine maxFrames with trial and error on backtrace() calls
    if constexpr (Debug::kBuiltWithAddressSanitizer or Debug::kBuiltWithThreadSanitizer) {
        ++useSkipFrames; // ASan and TSan interpose on backtrace (), so their interceptor is its first frame
    }
    void*  stackTraceBuf[kMaxStackSize_]{};
    int    nptrs = ::backtrace (stackTraceBuf, std::size (stackTraceBuf));
    char** syms  = ::backtrace_symbols (stackTraceBuf, nptrs);
    if (syms == NULL) {
        //DbgTrace ("%d errno", errno); // perror("backtrace_symbols");
        return wstring{};
    }
    auto narrow2Wide = [] (const char* s) -> wstring {
        wstring symStr;
        for (const char* p = s; *p != '\0'; ++p) {
            symStr += *p;
        }
        return symStr;
    };
    [[maybe_unused]] auto&& cleanup = Execution::Finally ([syms] () noexcept {
        if (syms != nullptr)
            ::free (syms);
    });
    wstring                 out;
    if (useSkipFrames != 0 and nptrs != 0) {
        out += wstring{L"..."} + Characters::kEOL<wchar_t>;
    }
    for (int j = 0; j < nptrs; j++) {
        if (j < useSkipFrames) {
            continue;
        }
        if (j - useSkipFrames >= usingMaxFrames) {
            break;
        }
        wstring symStr = narrow2Wide (syms[j]);
#if defined(__GNUC__) && defined(__GLIBCXX__)
        //
        // Example output from backtrace_symbols:
        //      /media/Sandbox/lewis-Sandbox/Stroika-DevRoot/Builds/Debug/Samples_SimpleService(_ZN7Stroika10Foundation9Execution8Private_8GetBT_wsEv+0x21) [0x7fc677]
        //
        //  abi::__cxa_demangle requires just the _ZN7Stroika10Foundation9Execution8Private_8GetBT_wsEv part, so extract it.
        //
        const char* beginOfName = ::strchr (syms[j], '(');
        if (beginOfName != nullptr) {
            beginOfName++;
        }
        const char* endOfName = (beginOfName == nullptr) ? nullptr : ::strchr (beginOfName, '+');
        //if (endOfName == nullptr and beginOfName != nullptr) {
        //  endOfName = ::strchr (beginOfName, ')');    // maybe no + sometimes?
        //}
        if (beginOfName != nullptr and endOfName != nullptr) {
            int    status = -1;
            string tmp{beginOfName, endOfName};
            char*  realname = abi::__cxa_demangle (tmp.c_str (), 0, 0, &status);
            if (status == 0) {
                symStr = narrow2Wide ((string{static_cast<const char*> (syms[j]), beginOfName} + realname + endOfName).c_str ());
            }
            if (realname != nullptr) {
                ::free (realname);
            }
        }
#endif
        out += symStr + L";" + Characters::kEOL<wchar_t>;
    }
    return out;
#elif qStroika_Platform_Windows
    // No real need todo this because boost does so well, but could be done pretty easily - see
    // http://www.debuginfo.com/examples/src/SymFromAddr.cpp -- LGP 2020-03-01
    return wstring{};
#else
    return wstring{};
#endif
}
