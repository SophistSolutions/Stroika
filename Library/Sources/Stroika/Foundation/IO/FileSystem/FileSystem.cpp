/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#include "Stroika/Foundation/StroikaPreComp.h"

#if qStroika_Platform_Windows
#include <windows.h>

#include <shellapi.h>
#include <shlobj.h>
#elif qStroika_Platform_POSIX
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>
#endif
#if qStroika_Platform_Linux
#include <fcntl.h> // AT_FDCWD, for statx
#include <linux/limits.h>
#endif
#include "Stroika/Foundation/Characters/Format.h"
#include "Stroika/Foundation/Characters/ToString.h"
#include "Stroika/Foundation/Containers/Collection.h"
#include "Stroika/Foundation/Containers/Set.h"
#include "Stroika/Foundation/Debug/Trace.h"
#if qStroika_Platform_Windows
#include "Stroika/Foundation/Execution/Platform/Windows/Exception.h"
#include "Stroika/Foundation/Execution/Platform/Windows/HRESULTErrorException.h"
#endif
#include "Stroika/Foundation/Execution/Exceptions.h"
#include "Stroika/Foundation/Execution/Finally.h"

#include "Stroika/Foundation/IO/FileSystem/Exception.h"

#include "Stroika/Foundation/IO/FileSystem/DirectoryIterable.h"
#include "Stroika/Foundation/IO/FileSystem/FileUtils.h"

#include "FileSystem.h"

using namespace Stroika::Foundation;
using namespace Stroika::Foundation::Characters;
using namespace Stroika::Foundation::Containers;
using namespace Stroika::Foundation::Execution;
using namespace Stroika::Foundation::IO;
using namespace Stroika::Foundation::IO::FileSystem;

#if qStroika_Platform_Windows
using Execution::Platform::Windows::ThrowIfZeroGetLastError;
#endif

// Comment this in to turn on aggressive noisy DbgTrace in this module
// #define USE_NOISY_TRACE_IN_THIS_MODULE_ 1

/*
 ********************************************************************************
 ********************************** FileSystem::Ptr *****************************
 ********************************************************************************
 */

bool IO::FileSystem::Ptr::Access (const filesystem::path& fileFullPath, AccessMode accessMode) const noexcept
{
// @todo FIX to only do ONE system call, not two!!!
#if qStroika_Platform_POSIX
    // Not REALLY right - but an OK hack for now... -- LGP 2011-09-26
    //http://linux.die.net/man/2/access
    if ((accessMode & AccessMode::eRead) == AccessMode::eRead) {
        if (access (fileFullPath.c_str (), R_OK) != 0) {
            return false;
        }
    }
    if ((accessMode & AccessMode::eWrite) == AccessMode::eWrite) {
        if (access (fileFullPath.c_str (), W_OK) != 0) {
            return false;
        }
    }
    return true;
#elif qStroika_Platform_Windows
    if ((accessMode & AccessMode::eRead) == AccessMode::eRead) {
        DWORD attribs = ::GetFileAttributesW (fileFullPath.c_str ());
        if (attribs == INVALID_FILE_ATTRIBUTES) {
            return false;
        }
    }
    if ((accessMode & AccessMode::eWrite) == AccessMode::eWrite) {
        DWORD attribs = ::GetFileAttributesW (fileFullPath.c_str ());
        if ((attribs == INVALID_FILE_ATTRIBUTES) or (attribs & FILE_ATTRIBUTE_READONLY)) {
            return false;
        }
    }
    return true;
#else
    AssertNotImplemented ();
    return false;
#endif
}

void IO::FileSystem::Ptr::CheckAccess (const filesystem::path& fileFullPath, AccessMode accessMode)
{
    // quick hack - not fully implemented - but since advsiory only - not too important...
    if (not Access (fileFullPath, accessMode)) {
        // @todo take into account 'accessMode' in the resulting message
        Execution::Throw (IO::FileSystem::Exception{make_error_code (errc::permission_denied), fileFullPath});
    }
}

void IO::FileSystem::Ptr::CheckAccess (const filesystem::path& fileFullPath, bool checkCanRead, bool checkCanWrite)
{
    if (checkCanRead and checkCanWrite) {
        CheckAccess (fileFullPath, IO::AccessMode::eReadWrite);
    }
    else if (checkCanRead) {
        CheckAccess (fileFullPath, IO::AccessMode::eRead);
    }
    else if (checkCanWrite) {
        CheckAccess (fileFullPath, IO::AccessMode::eWrite);
    }
}

DateTime IO::FileSystem::Ptr::GetFileLastModificationDate (const filesystem::path& fileName)
{
#if qStroika_Platform_POSIX
    struct stat s{};
    FileSystem::Exception::ThrowPOSIXErrNoIfNegative (::stat (fileName.generic_string ().c_str (), &s), fileName);
#if qStroika_Platform_MacOS
    return DateTime{s.st_mtimespec}; // POSIX's st_mtim, under macOS's name: to the nanosecond
#else
    return DateTime{s.st_mtim}; // to the nanosecond
#endif
#elif qStroika_Platform_Windows
    WIN32_FILE_ATTRIBUTE_DATA fileAttrData{};
    FileSystem::Exception::ThrowIfZeroGetLastError (::GetFileAttributesExW (fileName.c_str (), GetFileExInfoStandard, &fileAttrData), fileName);
    return DateTime{fileAttrData.ftLastWriteTime};
#else
    AssertNotImplemented ();
    return DateTime{};
#endif
}

DateTime IO::FileSystem::Ptr::GetFileLastAccessDate (const filesystem::path& fileName)
{
#if qStroika_Platform_POSIX
    struct stat s{};
    FileSystem::Exception::ThrowPOSIXErrNoIfNegative (::stat (fileName.generic_string ().c_str (), &s), fileName);
#if qStroika_Platform_MacOS
    return DateTime{s.st_atimespec}; // POSIX's st_atim, under macOS's name: to the nanosecond
#else
    return DateTime{s.st_atim}; // to the nanosecond
#endif
#elif qStroika_Platform_Windows
    WIN32_FILE_ATTRIBUTE_DATA fileAttrData{};
    FileSystem::Exception::ThrowIfZeroGetLastError (::GetFileAttributesExW (fileName.c_str (), GetFileExInfoStandard, &fileAttrData), fileName);
    return DateTime{fileAttrData.ftLastAccessTime};
#else
    AssertNotImplemented ();
    return DateTime{};
#endif
}

optional<DateTime> IO::FileSystem::Ptr::GetFileCreationDate (const filesystem::path& fileName)
{
#if qStroika_Platform_Linux
    struct statx s{};
    FileSystem::Exception::ThrowPOSIXErrNoIfNegative (::statx (AT_FDCWD, fileName.generic_string ().c_str (), 0, STATX_BTIME, &s), fileName);
    if (s.stx_mask & STATX_BTIME) {
        return DateTime{timespec{.tv_sec = static_cast<time_t> (s.stx_btime.tv_sec), .tv_nsec = static_cast<long> (s.stx_btime.tv_nsec)}};
    }
    return nullopt;
#elif qStroika_Platform_MacOS
    struct stat s{};
    FileSystem::Exception::ThrowPOSIXErrNoIfNegative (::stat (fileName.generic_string ().c_str (), &s), fileName);
    return DateTime{s.st_birthtimespec};
#elif qStroika_Platform_Windows
    WIN32_FILE_ATTRIBUTE_DATA fileAttrData{};
    FileSystem::Exception::ThrowIfZeroGetLastError (::GetFileAttributesExW (fileName.c_str (), GetFileExInfoStandard, &fileAttrData), fileName);
    return DateTime{fileAttrData.ftCreationTime};
#else
    return nullopt;
#endif
}

/*
 ********************************************************************************
 **************************** FileSystem::Default *******************************
 ********************************************************************************
 */

IO::FileSystem::Ptr IO::FileSystem::Default ()
{
    static IO::FileSystem::Ptr sThe_;
    return sThe_;
}
