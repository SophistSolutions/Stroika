/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#include "Stroika/Foundation/StroikaPreComp.h"

#include <cstdio>

#if qStroika_Platform_Windows
#include <windows.h>
#elif qStroika_Platform_POSIX
#include <unistd.h>
#endif

#include "Stroika/Foundation/Characters/Format.h"
#include "Stroika/Foundation/Characters/ToString.h"
#include "Stroika/Foundation/Containers/Common.h"
#include "Stroika/Foundation/Execution/Activity.h"
#include "Stroika/Foundation/Execution/Exceptions.h"
#include "Stroika/Foundation/Execution/Sleep.h"
#include "Stroika/Foundation/Execution/Throw.h"
#if qStroika_Platform_Windows
#include "Stroika/Foundation/Execution/Platform/Windows/Exception.h"
#endif
#include "Stroika/Foundation/Debug/Trace.h"
#include "Stroika/Foundation/IO/FileSystem/Exception.h"
#include "Stroika/Foundation/IO/FileSystem/TemporaryFile.h"

#include "ThroughTmpFileWriter.h"

using namespace Stroika::Foundation;
using namespace Stroika::Foundation::Characters;
using namespace Stroika::Foundation::Containers;
using namespace Stroika::Foundation::Execution;
using namespace Stroika::Foundation::IO;
using namespace Stroika::Foundation::IO::FileSystem;

#if qStroika_Platform_Windows
using Execution::Platform::Windows::ThrowIfZeroGetLastError;
#endif

/*
 ********************************************************************************
 ************************ FileSystem::ThroughTmpFileWriter **********************
 ********************************************************************************
 */

ThroughTmpFileWriter::ThroughTmpFileWriter (const filesystem::path& realFileName, const String& tmpSuffix)
    : fRealFilePath_{realFileName}
{
    Require (not realFileName.empty ());
    Require (not tmpSuffix.empty ());
    // in the real file's folder, so Commit's rename stays on one file system; named for it - settings.json's is settings-NNNN.tmp
    filesystem::path folder      = realFileName.parent_path ();
    filesystem::path tmpBaseName = realFileName.filename ();
    tmpBaseName.replace_extension (tmpSuffix.As<filesystem::path> ());
    create_directories (folder);
    fTmpFilePath_ = CreateTmpFile (String{tmpBaseName}, folder);
}

ThroughTmpFileWriter::~ThroughTmpFileWriter ()
{
    if (not fTmpFilePath_.empty ()) {
        DbgTrace ("ThroughTmpFileWriter::DTOR - tmpfile not successfully commited to {}"_f, fRealFilePath_);
        // ignore errors on unlink, cuz nothing to be done in DTOR anyhow...(@todo perhaps should at least tracelog)
#if qStroika_Platform_POSIX
        (void)::unlink (fTmpFilePath_.c_str ());
#elif qStroika_Platform_Windows
        // if antivirus scanning prevents a delete, use this to eventually delete the file
        if (::DeleteFileW (fTmpFilePath_.c_str ()) == 0) {
            (void)::MoveFileExW (fTmpFilePath_.c_str (), nullptr, MOVEFILE_DELAY_UNTIL_REBOOT);
        }
#else
        AssertNotImplemented ();
#endif
    }
}

void ThroughTmpFileWriter::Commit ()
{
    Require (not fTmpFilePath_.empty ()); // cannot Commit more than once
    // Also - NOTE - you MUST close fTmpFilePath (any file descriptors that have opened it) BEFORE the Commit!

    auto activity = LazyEvalActivity ([&] () -> String { return "committing temporary file '{}' to '{}'"_f(fTmpFilePath_, fRealFilePath_); });
    DeclareActivity currentActivity{&activity};
#if qStroika_Platform_POSIX
    FileSystem::Exception::ThrowPOSIXErrNoIfNegative (::rename (fTmpFilePath_.c_str (), fRealFilePath_.c_str ()), fTmpFilePath_, fRealFilePath_);
#elif qStroika_Platform_Windows
    try {
        ThrowIfZeroGetLastError (::MoveFileExW (fTmpFilePath_.c_str (), fRealFilePath_.c_str (), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH));
    }
    catch (const system_error& we) {
        // Sadly this happens pretty often on Windoze, due to virus scanners. But when that is the cause, retrying
        // a little later should do the trick --LGP 2026-02-07
        if (Execution::Platform::Windows::IsWin32Error (we.code (), ERROR_SHARING_VIOLATION) or
            Execution::Platform::Windows::IsWin32Error (we.code (), ERROR_ACCESS_DENIED)) {
            auto retryLoop = [&] () {
                if (fRetryOnSharingViolationFor != kRetryOnSharingViolationFor_Disable) {
                    DbgTrace ("ThroughTmpFileWriter::Commit: {}, so retrying for {}"_f,
                              we.code ().value () == ERROR_SHARING_VIOLATION ? "ERROR_SHARING_VIOLATION"_k : "ERROR_ACCESS_DENIED"_k,
                              fRetryOnSharingViolationFor.value_or (kRetryOnSharingViolationFor_Default));
                    Time::TimePointSeconds until = Time::GetTickCount () + fRetryOnSharingViolationFor.value_or (kRetryOnSharingViolationFor_Default);
                    unsigned int nRetries = 0;
                    do {
                        Execution::Sleep (nRetries * 10ms);
                        if (BOOL r = ::MoveFileExW (fTmpFilePath_.c_str (), fRealFilePath_.c_str (), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
                            DbgTrace ("retry worked!"_f);
                            return; // return from retryLoop, not ThroughTmpFileWriter::Commit
                        }
                        else {
                            DWORD lastError = ::GetLastError ();
                            Assert (lastError != 0);
                            // the same two errors that started the retrying - anything else is not a file held by someone else
                            if (lastError != ERROR_SHARING_VIOLATION and lastError != ERROR_ACCESS_DENIED) {
                                Execution::ThrowSystemErrNo (lastError);
                            }
                        }
                        nRetries++;
                    } while (Time::GetTickCount () < until); // when the time is up, rethrow the original error (below)
                }
                ReThrow ();
            };
            retryLoop ();
        }
        else {
            ReThrow ();
        }
    }
#else
    AssertNotImplemented ();
#endif
    fTmpFilePath_.clear ();
}
