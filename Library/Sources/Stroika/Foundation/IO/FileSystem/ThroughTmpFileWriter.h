/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#ifndef _Stroika_Foundation_IO_FileSystem_ThroughTmpFileWriter_h_
#define _Stroika_Foundation_IO_FileSystem_ThroughTmpFileWriter_h_ 1

#include "Stroika/Foundation/StroikaPreComp.h"

#include <filesystem>

#include "Stroika/Foundation/Characters/String.h"
#include "Stroika/Foundation/Time/Realtime.h"

/**
 *  \file
 *
 *  \note Code-Status:  <a href="Code-Status.md#Release">Release</a>
 */

namespace Stroika::Foundation::IO::FileSystem {

    using Characters::String;

    /**
     * \brief utility to atomically update/write a file.
     * 
     * Specify the name of a file to write, and an optional file suffix for a tempfile, and
     * support writing through the tempfile, and then atomicly renaming the file when done.
     *
     * Even in case of failure, assure the tmpfile is removed.
     *
     * There is no need to first remove 'realFileName' - as this will not fail because it already exists (unless
     * we don't have permission to remove it).
     *
     * The point of this is to allow writing a file in such a way that the entire file write is
     * atomic. We don't want to partially update a file and upon failure, leave it corrupted (partly updated).
     *
     * Using this class, you create a tempfile, write to it, and the Commit () the change. NOTE,
     * it is REQUIRED you call Commit () after all writing to tmpfile is done (and closed),
     * otherwise the changes are abandoned.
     *
     *  \par Example Usage
     *      \code
     *          ThroughTmpFileWriter    tmpFile{targetFileName};
     *          IO::FileSystem::FileOutputStream::Ptr outStream = IO::FileSystem::FileOutputStream::New (tmpFile.GetFilePath ());
     *          YourCodeToWriteDataToStream (your_data, out);
     *          out.clear();        // close like this so we can throw exception - cannot throw if we count on DTOR
     *          tmpFile.Commit ();  // any exceptions cause the tmp file to be automatically cleaned up
     *      \endcode
     *
     *  \par Example Usage
     *      \code
     *          ThroughTmpFileWriter    tmpFile{targetFileName};
     *          {
     *              IO::FileSystem::FileOutputStream::Ptr outStream = IO::FileSystem::FileOutputStream::New (tmpFile.GetFilePath ());
     *              YourCodeToWriteDataToStream (your_data, outStream);
     *              // use scope (braces) to force close before commit (or call out.clear())
     *          }
     *          tmpFile.Commit ();  // any exceptions cause the tmp file to be automatically cleaned up
     *      \endcode
     * 
     *  \note - despite the similaries, this does not use AppTempFile module, because that writes in a specific place,
     *          and for 'rename' to work, it must be in the same filesystem (disk/os dependent), so write in same folder (is what this does).
     * 
     *  \note to assure no conflicts in multithreading/multiprocessing scenarios, the file is actually created by this function (empty), but
     *        not kept open.
     * 
     *  \todo for qStroika_Platform_Windows/fRetryOnSharingViolationFor issue/feature, maybe check ACCESS
     *        on eventual target file on CTOR, so any real issues with access caught immediately, before we write through
     *        tmp file
     */
    class ThroughTmpFileWriter {
    public:
        /**
         *  Creates the temporary file (empty) beside realFileName - in its folder, made if missing - and named for it:
         *  settings.json's is e.g. settings-1234567890.tmp.
         *
         *  Throws if the temporary file cannot be created (e.g. the folder is not writable, or the name is too long).
         */
        ThroughTmpFileWriter (const filesystem::path& realFileName, const String& tmpSuffix = ".tmp"sv);
        ThroughTmpFileWriter (const ThroughTmpFileWriter&) = delete;
        ~ThroughTmpFileWriter ();

    public:
        nonvirtual ThroughTmpFileWriter& operator= (const ThroughTmpFileWriter&) = delete;

    public:
        /**
         */
        nonvirtual filesystem::path GetTmpFilePath () const;

    public:
        /**
         */
        nonvirtual filesystem::path GetRealFilePath () const;

    public:
        /**
         *  Before commit this returns the tmpfile name. After commit returns the eventual file name.
         */
        nonvirtual filesystem::path GetFilePath () const;

    public:
        /**
         * tmpfile must have been closed the time we call Commit, and it atomicly renames the file
         *  to the target name. This CAN fail (in which case cleanup is handled automatically)
         */
        nonvirtual void Commit ();

#if qStroika_Platform_Windows
    public:
        /**
         * Sadly windows has issues with antivirus scanners. They often OPEN a file (frequently when just created like
         * this scenario) and still have it open when we are ready to rename it. Because of flaws in windows filesystem,
         * this then fails (due to rename failure). OFTEN the best approach is to just wait and retry.
         * 
         * Do that by default, but allow for different behaviors. If fRetryOnSharingViolationFor == 0, this won't be
         * retried.
         * 
         * \note ERROR_SHARING_VIOLATION (32) and ERROR_ACCESS_DENIED (5) retried.
         */
        optional<Time::DurationSeconds> fRetryOnSharingViolationFor;
        static constexpr auto           kRetryOnSharingViolationFor_Default = 1s;
        static constexpr auto           kRetryOnSharingViolationFor_Disable = 0s;
#endif

    private:
        filesystem::path fRealFilePath_;
        filesystem::path fTmpFilePath_;
    };

}

/*
 ********************************************************************************
 ***************************** Implementation Details ***************************
 ********************************************************************************
 */
#include "ThroughTmpFileWriter.inl"

#endif /*_Stroika_Foundation_IO_FileSystem_ThroughTmpFileWriter_h_*/
