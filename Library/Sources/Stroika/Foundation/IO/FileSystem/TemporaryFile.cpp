/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#include "Stroika/Foundation/StroikaPreComp.h"

#include <random>

#include <fcntl.h>
#include <sys/stat.h>
#include <sys/types.h>

#if qStroika_Platform_Windows
#include <io.h>
#include <windows.h>
#elif qStroika_Platform_POSIX
#include <unistd.h>
#endif

#include "Stroika/Foundation/Characters/Format.h"
#include "Stroika/Foundation/Debug/Trace.h"
#include "Stroika/Foundation/Execution/Common.h"
#include "Stroika/Foundation/Execution/Exceptions.h"
#include "Stroika/Foundation/Execution/Module.h"
#include "Stroika/Foundation/Execution/Process.h"
#include "Stroika/Foundation/IO/FileSystem/Exception.h"
#include "Stroika/Foundation/IO/FileSystem/FileSystem.h"

#include "Stroika/Foundation/IO/FileSystem/WellKnownLocations.h"

#include "TemporaryFile.h"

using namespace Stroika::Foundation;
using namespace Stroika::Foundation::Characters;
using namespace Stroika::Foundation::Execution;
using namespace Stroika::Foundation::IO;
using namespace Stroika::Foundation::IO::FileSystem;
using namespace Stroika::Foundation::Memory;

/*
 ********************************************************************************
 ************************ FileSystem::AppTmpFileManager *************************
 ********************************************************************************
 */

namespace {
    filesystem::path GetSysTmpRelativePath_ (const AppTmpFileManager::Options& o)
    {
        return o.fRelativePathInsideTmpDir.value_or (GetEXEPath ().stem ()); // @todo optimize this use of value_or cuz evaluates args always (sad)
    }

    // a number for a new temporary file or directory's name - random, so not the same in each run, or in each process (as
    // ::rand ()'s are, never seeded); the create that follows is what makes the name the caller's alone
    uint32_t RandomNameNumber_ ()
    {
        static thread_local mt19937 sGenerator_{random_device{}()};
        return uniform_int_distribution<uint32_t>{}(sGenerator_);
    }
}

struct AppTmpFileManager::Rep_ {
    Rep_ (const Options& options); // creates the directory
    Rep_ (const Rep_&) = delete;
    ~Rep_ (); // removes it, and every file in it

    filesystem::path fTmpDir;
};

AppTmpFileManager::Rep_::Rep_ (const Options& options)
{
    Debug::TraceContextBumper ctx{"AppTmpFileManager::Rep_::CTOR"};
    filesystem::path          tmpDir         = WellKnownLocations::GetTemporary ();
    filesystem::path          cleanedExePath = Execution::GetEXEPath ();
    filesystem::path          exeFileName    = cleanedExePath.stem ();
    // no biggie, but avoid spaces in tmpfile path name (but don't try too hard, should be
    // harmless)
    //  -- LGP 2009-08-16    // replace any spaces in name with -
    {
        auto u = exeFileName.u32string ();
        for (auto i = u.begin (); i != u.end (); ++i) {
            if (*i == ' ') {
                *i = '-';
            }
        }
        exeFileName = u;
    }

    // Need to include more than just the process-id, since code linked against this lib could be
    // loaded as a DLL into this process, and it would
    // use the same dir, and then delete it when that DLL exits (such as the rebranding DLL).
    //
    // But whatever we do, the DLL may do also, so we must use what is in the filesystem
    // to disambiguiate.
    //
    tmpDir /= GetSysTmpRelativePath_ (options);
    DbgTrace ("tmpDir={} (assuring created now...)"_f, tmpDir);
    try {
        create_directories (tmpDir);
    }
    catch (...) {
        DbgTrace ("Error creating tmpdirs, so adjusting and retrying : {}"_f, current_exception ());
        // tmpDir == GetEXEPath (): happens in regtests - maybe better way to handle -
        tmpDir.replace_filename (GetEXEPath ().stem ().generic_string () + "-tmpdir");
        create_directories (tmpDir); // if that doesn't do it, just throw
    }
    for (int i = 0; i < INT_MAX; ++i) {
        filesystem::path trialD =
            tmpDir / Format ("{}-{}-{}"_f, exeFileName, Execution::GetCurrentProcessID (), RandomNameNumber_ ()).As<filesystem::path> ();

        if (create_directory (trialD) == false) {
            continue; // try again - DIRECTORY EXISTS
        }
        // we succeeded - good! Done... (create_directory throws if cannot create directory)
        tmpDir = trialD;
        break;
    }
    fTmpDir = tmpDir;
}

AppTmpFileManager::Rep_::~Rep_ ()
{
    DbgTrace ("AppTmpFileManager::Rep_::DTOR: clearing {}"_f, fTmpDir);
    try {
        remove_all (fTmpDir);
    }
    catch (...) {
        DbgTrace ("Ignoring exception clearly AppTmpFileManager files: {}"_f, current_exception ());
    }
}

AppTmpFileManager::AppTmpFileManager (const Options& options)
    : fOptions_{options}
{
}

AppTmpFileManager& AppTmpFileManager::operator= (AppTmpFileManager&& rhs) noexcept
{
    if (&rhs != this) [[likely]] {
        Options                options;
        shared_ptr<const Rep_> rep;
        {
            lock_guard critSec{rhs.fLock_};
            options = exchange (rhs.fOptions_, Options{});
            rep     = move (rhs.fRep_);
        }
        {
            lock_guard critSec{fLock_};
            swap (fOptions_, options);
            swap (fRep_, rep);
        }
        // rep, now this one's old rep, is let go here, outside the lock - its directory removed unless a call under way holds it
    }
    return *this;
}

auto AppTmpFileManager::GetRep_ () const -> shared_ptr<const Rep_>
{
    lock_guard critSec{fLock_};
    if (fRep_ == nullptr) {
        fRep_ = MakeSharedPtr<Rep_> (fOptions_); // creates the directory, under the lock: a thread waiting meanwhile yields (SpinLock)
    }
    return fRep_;
}

filesystem::path AppTmpFileManager::GetRootTmpDir () const
{
    return GetRep_ ()->fTmpDir;
}

filesystem::path AppTmpFileManager::GetTmpFile (const String& fileBaseName)
{
    shared_ptr<const Rep_> rep = GetRep_ (); // held to the end, so its directory is not removed meanwhile
    create_directories (rep->fTmpDir);
    return CreateTmpFile (fileBaseName, rep->fTmpDir);
}

filesystem::path AppTmpFileManager::GetTmpDir (const String& dirNameBase)
{
    shared_ptr<const Rep_>  rep = GetRep_ (); // held to the end, so its directory is not removed meanwhile
    const filesystem::path& fn  = rep->fTmpDir;
    create_directories (fn);
    for (int attempts = 0; attempts < 5; ++attempts) {
        filesystem::path trialName = fn / "{}-{}"_f(dirNameBase, RandomNameNumber_ ()).As<filesystem::path> ();
        // create_directories returns false where a directory already has the name - taken: try another - and throws on any
        // other failure (permission denied, a name too long, a file with that name), so that propagates
        if (create_directories (trialName)) {
            DbgTrace ("AppTmpFileManager::GetTempDir (): returning '{}'"_f, trialName);
            WeakAssert (is_directory (trialName)); // possible for someone to have manually deleted, but unlikely
            return trialName;
        }
        DbgTrace ("Attempt to create directory collided, so retrying ({})"_f, trialName, attempts);
    }
    Execution::Throw (FileSystem::Exception{make_error_code (errc::file_exists), fn});
}

/*
 ********************************************************************************
 **************************** FileSystem::ScopedTmpDir **************************
 ********************************************************************************
 */

ScopedTmpDir::ScopedTmpDir (const String& fileNameBase)
    : fTmpDir_{AppTmpFileManager::sThe.GetTmpDir (fileNameBase)}
{
}

ScopedTmpDir::~ScopedTmpDir ()
{
    Debug::TraceContextBumper ctx{"ScopedTmpDir::~ScopedTmpDir", "readfilename={}"_f, fTmpDir_};
    try {
        remove_all (fTmpDir_);
    }
    catch (...) {
        DbgTrace ("Ignoring exception DTOR: {}"_f, current_exception ());
    }
}

/*
 ********************************************************************************
 *********************** FileSystem::ScopedTmpFile ******************************
 ********************************************************************************
 */

ScopedTmpFile::ScopedTmpFile (const String& fileBaseName)
    : fTmpFile_{AppTmpFileManager::sThe.GetTmpFile (fileBaseName)}
{
}

ScopedTmpFile::~ScopedTmpFile ()
{
    try {
        remove (fTmpFile_);
    }
    catch (...) {
        DbgTrace ("Ignoring exception clearing file in ScopedTmpFile::~ScopedTmpFile: {}"_f, current_exception ());
    }
}

/*
 ********************************************************************************
 ************************ FileSystem::CreateTmpFile *****************************
 ********************************************************************************
 */

filesystem::path FileSystem::CreateTmpFile (const String& baseName)
{
    return CreateTmpFile (baseName, WellKnownLocations::GetTemporary ());
}

filesystem::path FileSystem::CreateTmpFile (const String& baseName, const filesystem::path& inFolder)
{
    filesystem::path baseNamePath = baseName.As<filesystem::path> ();
    Require (not baseNamePath.has_root_path ());
    String basename{baseNamePath.stem ()};
    String ext{baseNamePath.extension ()};
    if (ext.empty ()) {
        ext = ".txt"sv;
    }
    // The create is exclusive, so it decides whether a name is free: only a name already taken is retried (with another) - any
    // other failure would fail the same way for any name, so it throws at once
    constexpr int kMaxAttempts_{100};
    for (int attempts = 0; attempts < kMaxAttempts_; ++attempts) {
        filesystem::path trialName = inFolder / "{}-{}{}"_f(basename, RandomNameNumber_ (), ext).As<filesystem::path> ();
#if qStroika_Platform_Windows
        if (HANDLE fd = ::CreateFile (trialName.native ().c_str (), GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE,
                                      nullptr, CREATE_NEW, FILE_ATTRIBUTE_TEMPORARY, nullptr);
            fd != INVALID_HANDLE_VALUE) {
            ::CloseHandle (fd);
            DbgTrace ("CreateTmpFile (): returning {}"_f, trialName);
            WeakAssert (is_regular_file (trialName)); // possible for someone to have manually deleted, but unlikely
            return trialName;
        }
        DWORD      err = ::GetLastError ();
        error_code ignored;
        // CREATE_NEW fails with ERROR_FILE_EXISTS where a file has the name, but ERROR_ACCESS_DENIED where a directory has it
        bool nameTaken = err == ERROR_FILE_EXISTS or (err == ERROR_ACCESS_DENIED and is_directory (trialName, ignored));
        if (not nameTaken) {
            FileSystem::Exception::ThrowSystemErrNo (err, trialName);
        }
#else
        // O_EXCL: fails (EEXIST) if anything has the name - else two processes trying the same name could both open it as theirs
        if (int fd = ::open (trialName.generic_string ().c_str (), O_RDWR | O_CREAT | O_EXCL, filesystem::perms::all); fd >= 0) {
            close (fd);
            DbgTrace ("CreateTmpFile (): returning {}"_f, trialName);
            WeakAssert (is_regular_file (trialName)); // possible for someone to have manually deleted, but unlikely
            return trialName;
        }
        if (errno != EEXIST) {
            FileSystem::Exception::ThrowPOSIXErrNo (errno, trialName);
        }
#endif
        DbgTrace ("Attempt to create file ({}) collided, so retrying ({} attempts)"_f, trialName, attempts);
    }
    Execution::Throw (FileSystem::Exception{make_error_code (errc::file_exists), inFolder});
}
