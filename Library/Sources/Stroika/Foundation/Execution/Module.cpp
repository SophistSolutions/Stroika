/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#include "Stroika/Foundation/StroikaPreComp.h"

#include <cstdio>

#if qStroika_Platform_Linux
#include <link.h>
#endif
#if qStroika_Platform_MacOS
#include <crt_externs.h>
#include <libproc.h>
#include <mach-o/dyld.h>
#include <mach-o/loader.h>
#endif
#if qStroika_Platform_POSIX && qStroika_FeatureSupported_ProcFilesystem
#include <unistd.h>
#endif
#if qStroika_Platform_Windows
#include <windows.h>
#endif

#include "Stroika/Foundation/Characters/CharacterEncodingException.h"
#include "Stroika/Foundation/Characters/Format.h"
#include "Stroika/Foundation/Containers/Sequence.h"
#include "Stroika/Foundation/Debug/Trace.h"
#include "Stroika/Foundation/Execution/Exceptions.h"
#include "Stroika/Foundation/Execution/Synchronized.h"
#include "Stroika/Foundation/Execution/Throw.h"
#include "Stroika/Foundation/Memory/StackBuffer.h"

#include "Module.h"

using namespace Stroika::Foundation;
using namespace Stroika::Foundation::Characters;
using namespace Stroika::Foundation::Containers;
using namespace Stroika::Foundation::Execution;

// Set to 1 to turn on aggressive noisy DbgTrace in this module
#define USE_NOISY_TRACE_IN_THIS_MODULE_ 0

/*
 ********************************************************************************
 ***************************** Execution::GetEXEDir *****************************
 ********************************************************************************
 */

filesystem::path Execution::GetEXEDir ()
{
    return GetEXEPath ().parent_path ();
}

/*
 ********************************************************************************
 **************************** Execution::GetEXEPath *****************************
 ********************************************************************************
 */

filesystem::path Execution::GetEXEPath ()
{
// See also http://stackoverflow.com/questions/1023306/finding-current-executables-path-without-proc-self-exe
//      Mac OS X: _NSGetExecutablePath() (man 3 dyld)
//      Linux: readlink /proc/self/exe
//      Solaris: getexecname()
//      FreeBSD: sysctl CTL_KERN KERN_PROC KERN_PROC_PATHNAME -1
//      BSD with procfs: readlink /proc/curproc/file
//      Windows: GetModuleFileName() with hModule = nullptr
//
#if qStroika_Platform_MacOS
    uint32_t bufSize = 0;
    Verify (_NSGetExecutablePath (nullptr, &bufSize) == -1);
    Assert (bufSize > 0);
    Memory::StackBuffer<char> buf{Memory::eUninitialized, bufSize};
    Verify (_NSGetExecutablePath (buf.begin (), &bufSize) == 0);
    Assert (buf[bufSize - 1] == '\0');
    return buf.begin ();
#elif qStroika_Platform_POSIX && qStroika_FeatureSupported_ProcFilesystem
    // readlink () isn't clear about finding the right size. The only way to tell it wasn't enuf (maybe) is
    // if all the bytes passed in are used. That COULD mean it all fit, or there was more. If we get that -
    // double buf size and try again
    Memory::StackBuffer<SDKChar> buf{Memory::eUninitialized, 1024};
    ssize_t                      n;
    while ((n = ::readlink ("/proc/self/exe", buf.data (), buf.GetSize ())) == buf.GetSize ()) {
        buf.GrowToSize_uninitialized (buf.GetSize () * 2);
    }
    if (n < 0) {
        ThrowPOSIXErrNo (errno);
    }
    Assert (n <= buf.GetSize ()); // could leave no room for NUL-byte, but not needed
    return SDKString{buf.begin (), buf.begin () + n};
#elif qStroika_Platform_Windows
    SDKChar buf[MAX_PATH];
    Verify (::GetModuleFileName (nullptr, buf, static_cast<DWORD> (std::size (buf))));
    buf[std::size (buf) - 1] = '\0'; // cheaper and just as safe as memset() - more even. Buffer always nul-terminated, and if GetModuleFileName succeeds will be nul-terminated
    return buf;
#else
    AssertNotImplemented ();
    return filesystem::path{};
#endif
}

/*
 ********************************************************************************
 ***************************** Execution::GetEXEPath ****************************
 ********************************************************************************
 */

filesystem::path Execution::GetEXEPath ([[maybe_unused]] pid_t processID)
{
#if qStroika_Platform_MacOS
    Stroika_ATTRIBUTE_INDETERMINATE char pathbuf[PROC_PIDPATHINFO_MAXSIZE];
    int                                  ret = ::proc_pidpath (processID, pathbuf, sizeof (pathbuf));
    if (ret <= 0) {
        Throw (Exception{"proc_pidpath failed"sv}); // @todo - horrible reporting, but not obvious what this API is? proc_pidpath?
    }
    else {
        return pathbuf;
    }
#elif qStroika_Platform_POSIX && qStroika_FeatureSupported_ProcFilesystem
    // readlink () isn't clear about finding the right size. The only way to tell it wasn't enuf (maybe) is
    // if all the bytes passed in are used. That COULD mean it all fit, or there was more. If we get that -
    // double buf size and try again
    Memory::StackBuffer<SDKChar>         buf{Memory::eUninitialized, 1024};
    ssize_t                              n;
    Stroika_ATTRIBUTE_INDETERMINATE char linkNameBuf[1024];
    (void)std::snprintf (linkNameBuf, sizeof (linkNameBuf), "/proc/%ld/exe", static_cast<long> (processID));
    while ((n = ::readlink (linkNameBuf, buf.data (), buf.GetSize ())) == buf.GetSize ()) {
        buf.GrowToSize_uninitialized (buf.GetSize () * 2);
    }
    if (n < 0) {
        ThrowPOSIXErrNo (errno);
    }
    Assert (n <= buf.GetSize ()); // could leave no room for NUL-byte, but not needed
    return SDKString{buf.begin (), buf.begin () + n};
#elif qStroika_Platform_Windows
    // https://msdn.microsoft.com/en-us/library/windows/desktop/ms682621(v=vs.85).aspx but a bit of work
    // not needed yet
    AssertNotImplemented ();
    return filesystem::path{};
#else
    AssertNotImplemented ();
    return filesystem::path{};
#endif
}

/*
 ********************************************************************************
 *************** Execution::IsAddressReadOnlyApplicationLifetime ****************
 ********************************************************************************
 */

namespace {
    void AddRange_ (Execution::Private_::ReadOnlyImage_& r, uintptr_t start, uintptr_t end)
    {
        if (start < end and r.fCount < r.kMaxRanges) {
            r.fRanges[r.fCount++] = {start, end};
        }
    }
}

const Execution::Private_::ReadOnlyImage_& Execution::Private_::GetReadOnlyImage_ ()
{
    static const ReadOnlyImage_ sImage_ = [] () {
        ReadOnlyImage_ result;
#if qStroika_Platform_Linux
        // the first object dl_iterate_phdr reports is the main program: its loadable segments without write permission
        ::dl_iterate_phdr (
            [] (::dl_phdr_info* info, [[maybe_unused]] size_t size, void* data) -> int {
                ReadOnlyImage_& r = *static_cast<ReadOnlyImage_*> (data);
                for (size_t i = 0; i < info->dlpi_phnum; ++i) {
                    const ElfW (Phdr) & ph = info->dlpi_phdr[i];
                    if (ph.p_type == PT_LOAD and (ph.p_flags & PF_W) == 0) {
                        uintptr_t start = info->dlpi_addr + ph.p_vaddr;
                        AddRange_ (r, start, start + ph.p_memsz);
                    }
                }
                r.fKnown = true;
                return 1; // stop after the first
            },
            &result);
#elif qStroika_Platform_MacOS
        // image 0 is the main executable: its segments readable but not writable from the start (__TEXT, with the literals)
        const mach_header_64* header = reinterpret_cast<const mach_header_64*> (::_dyld_get_image_header (0));
        if (header == nullptr or header->magic != MH_MAGIC_64) {
            return result;
        }
        uintptr_t           slide = static_cast<uintptr_t> (::_dyld_get_image_vmaddr_slide (0));
        const load_command* lc    = reinterpret_cast<const load_command*> (header + 1);
        for (uint32_t i = 0; i < header->ncmds; ++i) {
            if (lc->cmd == LC_SEGMENT_64) {
                const segment_command_64* seg = reinterpret_cast<const segment_command_64*> (lc);
                if ((seg->initprot & VM_PROT_READ) != 0 and (seg->initprot & VM_PROT_WRITE) == 0) {
                    AddRange_ (result, seg->vmaddr + slide, seg->vmaddr + slide + seg->vmsize);
                }
            }
            lc = reinterpret_cast<const load_command*> (reinterpret_cast<const byte*> (lc) + lc->cmdsize);
        }
        result.fKnown = true;
#elif qStroika_Platform_Windows
        // the main executable's image: its sections readable but not writable (.rdata, with the literals, and .text) - nor
        // discardable, which promises nothing about lasting
        const byte*             base = reinterpret_cast<const byte*> (::GetModuleHandleW (nullptr));
        const IMAGE_DOS_HEADER* dos  = reinterpret_cast<const IMAGE_DOS_HEADER*> (base);
        if (base == nullptr or dos->e_magic != IMAGE_DOS_SIGNATURE) {
            return result;
        }
        const IMAGE_NT_HEADERS* nt = reinterpret_cast<const IMAGE_NT_HEADERS*> (base + dos->e_lfanew);
        if (nt->Signature != IMAGE_NT_SIGNATURE) {
            return result;
        }
        const IMAGE_SECTION_HEADER* sections = IMAGE_FIRST_SECTION (nt);
        for (WORD i = 0; i < nt->FileHeader.NumberOfSections; ++i) {
            DWORD c = sections[i].Characteristics;
            if ((c & IMAGE_SCN_MEM_READ) != 0 and (c & (IMAGE_SCN_MEM_WRITE | IMAGE_SCN_MEM_DISCARDABLE)) == 0) {
                uintptr_t start = reinterpret_cast<uintptr_t> (base) + sections[i].VirtualAddress;
                AddRange_ (result, start, start + sections[i].Misc.VirtualSize);
            }
        }
        result.fKnown = true;
#endif
        // first the range a literal is in - and so the others, as a rule - so checking one takes one comparison
        uintptr_t literal = reinterpret_cast<uintptr_t> ("a literal");
        for (size_t i = 1; i < result.fCount; ++i) {
            if (result.fRanges[i].first <= literal and literal < result.fRanges[i].second) {
                swap (result.fRanges[0], result.fRanges[i]);
                break;
            }
        }
        return result;
    }();
    return sImage_;
}

/*
 ********************************************************************************
 ******************** Execution::MayHaveApplicationLifetime *********************
 ********************************************************************************
 */

bool Execution::MayHaveApplicationLifetime (span<const byte> s)
{
    return s.empty () or IsAddressReadOnlyApplicationLifetime (s) != false;
}

/*
 ********************************************************************************
 ******************************** Execution::kPath ******************************
 ********************************************************************************
 */

const LazyInitialized<Sequence<filesystem::path>> Execution::kPath{[] () -> Sequence<filesystem::path> {
    if (optional<String> pathVar = kEnvironment ().Lookup ("PATH"sv)) {
        if constexpr (qStroika_Platform_POSIX) {
            return pathVar->Tokenize ({':'}).Map<Sequence<filesystem::path>> ([] (auto i) { return i.template As<filesystem::path> (); });
        }
        else if constexpr (qStroika_Platform_Windows) {
            return pathVar->Tokenize ({';'}).Map<Sequence<filesystem::path>> ([] (auto i) { return i.template As<filesystem::path> (); });
        }
        else {
            AssertNotImplemented ();
        }
    }
    return {};
}};

#if qStroika_Platform_Windows
/*
 ********************************************************************************
 ***************************** Execution::kPathEXT ******************************
 ********************************************************************************
 */

const LazyInitialized<Sequence<filesystem::path>> Execution::kPathEXT{[] () -> Sequence<filesystem::path> {
    if (optional<String> pathVar = kEnvironment ().Lookup ("PATHEXT"sv)) {
        return pathVar->Tokenize ({';'}).Map<Sequence<filesystem::path>> ([] (auto i) { return i.template As<filesystem::path> (); });
    }
    return {};
}};
#endif

/*
 ********************************************************************************
 ************************ Execution::kRawEnvironment ****************************
 ********************************************************************************
 */

const LazyInitialized<Mapping<SDKString, SDKString>> Execution::kRawEnvironment{[] () -> Mapping<SDKString, SDKString> {
#if qStroika_Platform_Windows
    // names match as Windows matches them: ordinal, ignoring case
    Mapping<SDKString, SDKString> r{Common::DeclareEqualsComparer ([] (const SDKString& lhs, const SDKString& rhs) -> bool {
#if qStroika_Foundation_Characters_SDKUseswchar_t
        return ::CompareStringOrdinal (lhs.c_str (), static_cast<int> (lhs.size ()), rhs.c_str (), static_cast<int> (rhs.size ()), TRUE) == CSTR_EQUAL;
#else
        return String::EqualsComparer{eCaseInsensitive}(String::FromSDKString (lhs), String::FromSDKString (rhs));
#endif
    })};
#else
    Mapping<SDKString, SDKString> r;
#endif
    const SDKChar* const* envHead = nullptr;
#if qStroika_Platform_Windows
    // documented in https://learn.microsoft.com/en-us/cpp/c-runtime-library/reference/getenv-wgetenv?view=msvc-170 can happen, and how to workaround
    DISABLE_COMPILER_MSC_WARNING_START (4996)
    if constexpr (same_as<SDKChar, wchar_t>) {
        if (_wenviron == nullptr) {
            [[maybe_unused]] auto ignored = ::_wgetenv (L"PATH");
        }
    }
    else {
        if (environ == nullptr) {
            [[maybe_unused]] auto ignored = ::getenv ("PATH");
        }
    }
    DISABLE_COMPILER_MSC_WARNING_END (4996)
#endif
#if qStroika_Platform_Windows
    if constexpr (same_as<SDKChar, wchar_t>) {
        envHead = _wenviron;
    }
    else
#endif
    {
#if qStroika_Platform_MacOS
        envHead = (*_NSGetEnviron ());
#else
        envHead = environ;
#endif
    }
    // NULL-terminated array of NUL-terminated strings
    AssertNotNull (envHead);
    for (const SDKChar* const* p = envHead; *p; ++p) {
        SDKString eltStr = *p;
        size_t    i      = eltStr.find ('=');
        if (i == SDKString::npos) {
            DbgTrace ("bad env elt: {}"_f, String::FromSDKString (eltStr));
            WeakAssertNotReached ();
        }
        else {
            r.Add (eltStr.substr (0, i), eltStr.substr (i + 1), AddReplaceMode::eAddIfMissing); // a repeated name: the first, as getenv
        }
    }
    return r;
}};

/*
 ********************************************************************************
 *************************** Execution::kEnvironment ****************************
 ********************************************************************************
 */

const LazyInitialized<Mapping<String, String>> Execution::kEnvironment{[] () -> Mapping<String, String> {
#if qStroika_Platform_Windows
    Mapping<String, String> r{String::EqualsComparer{eCaseInsensitive}};
#else
    Mapping<String, String> r;
#endif
    for (auto i : kRawEnvironment ()) {
        try {
            r.Add (String::FromSDKString (i.fKey), String::FromSDKString (i.fValue));
        }
        catch (const CharacterEncodingException&) {
            // left out, as if unset, so one bad variable cannot make every lookup throw; kRawEnvironment still has it
            DbgTrace ("kEnvironment: skipped a variable that does not decode"_f);
        }
    }
    return r;
}};

/*
 ********************************************************************************
 ********************** Execution::FindExecutableInPath *************************
 ********************************************************************************
 */

optional<filesystem::path> Execution::FindExecutableInPath (const filesystem::path& fn)
{
    return FindExecutableInPath (fn, kPath ());
}

optional<filesystem::path> Execution::FindExecutableInPath (const filesystem::path& fn, const Sequence<filesystem::path>& searchPath)
{
    auto checkExists = [] (const filesystem::path& exe) {
        // better to use 'access' api?
        return filesystem::exists (exe) and filesystem::is_regular_file (exe) and
               static_cast<bool> (filesystem::status (exe).permissions () & filesystem::perms::owner_exec);
    };
    if (fn.is_absolute ()) {
        if (checkExists (fn)) {
            return fn;
        }
#if qStroika_Platform_Windows
        if (fn.extension ().empty ()) {
            filesystem::path exe = fn;
            for (auto exeExt : kPathEXT ()) {
                exe.replace_extension (exeExt);
                if (checkExists (exe)) {
                    return exe;
                }
            }
        }
#endif
    }
    else {
        // if not absolute, try relative to each element of the path (and CWD? not for now??)
        for (filesystem::path d : searchPath) {
            filesystem::path exe = d / fn;
            if (checkExists (exe)) {
                return exe;
            }
#if qStroika_Platform_Windows
            if (fn.extension ().empty ()) {
                for (auto exeExt : kPathEXT ()) {
                    exe.replace_extension (exeExt);
                    if (checkExists (exe)) {
                        return exe;
                    }
                }
            }
#endif
        }
    }
    return nullopt;
}