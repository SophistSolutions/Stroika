/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#ifndef _Stroika_Foundation_IO_FileSystem_TemporaryFile_h_
#define _Stroika_Foundation_IO_FileSystem_TemporaryFile_h_ 1

#include "Stroika/Foundation/StroikaPreComp.h"

#include "Stroika/Foundation/Execution/SpinLock.h"
#include "Stroika/Foundation/IO/FileSystem/Common.h"

/**
 *  \file
 *
 *  \note Code-Status:  <a href="Code-Status.md#Beta">Beta</a>
 */

namespace Stroika::Foundation::IO::FileSystem {

    /**
     *  Creates an empty file with a random/unique name (based on baseName) in inFolder (or if not specified, in the WellKnownLocations::GetTemporary () directory) and returns that filename.
     *  These files are NOT automatically cleaned up by Stroika (for that see ScopedTmpFile).
     * 
     *  The create is exclusive, so the file is the caller's alone. A name already taken is retried with another; any other failure
     *  to create the file (e.g. inFolder missing or not writable, or the name too long) throws at once, saying why.
     * 
     *  require root_path is empty - just filename and possibly extention. If extension missing, maybe added automatically
     * 
     *  \note this actually creates (an empty) file
     */
    filesystem::path CreateTmpFile (const String& baseName);
    filesystem::path CreateTmpFile (const String& baseName, const filesystem::path& inFolder);

    /**
     *  Create the 'basenamed' temporary directory (no worries about name conflicts) from the argument filenameBase.
     * 
     *  Directory and its contents destroyed on destruction (exceptions caught internally and DbgTraced, but otherwise ignored).
     * 
     *  \note references AppTmpFileManager::sThe
     */
    class ScopedTmpDir {
    public:
        ScopedTmpDir (const String& fileNameBase);
        ScopedTmpDir (const ScopedTmpDir&) = delete;
        ~ScopedTmpDir ();
        ScopedTmpDir& operator= (const ScopedTmpDir&) = delete;

    public:
        operator filesystem::path () const;

    private:
        filesystem::path fTmpDir_;
    };

    /**
     *  Create the 'basenamed' temporary file (no worries about name conflicts) from the argument filenameBase (including file suffix).
     * 
     *  The file is removed on destruction (exceptions caught internally and DbgTraced, but otherwise ignored).
     * 
     *  \note references AppTmpFileManager::sThe
     */
    class ScopedTmpFile {
    public:
        ScopedTmpFile (const String& fileBaseName);
        ScopedTmpFile (const ScopedTmpFile&) = delete;
        ~ScopedTmpFile ();
        ScopedTmpFile& operator= (const ScopedTmpFile&) = delete;

    public:
        operator filesystem::path () const;

    private:
        filesystem::path fTmpFile_;
    };

    /**
     *  Generally not used directly - prefer using ScopedTmpDir or ScopedTmpFile.
     *
     *  If used directly, you can make your own, or use AppTmpFileManager::sThe.
     *
     *  Its directory (in the system's temporary directory, named for the executable) is created on first use, and removed - with
     *  every file in it - when the AppTmpFileManager is destroyed, or replaced by assigning to it.
     *
     *  \note   \em Thread-Safety   <a href="Thread-Safety.md#Internally-Synchronized-Thread-Safety">Internally-Synchronized-Thread-Safety</a>
     * 
     */
    class AppTmpFileManager {
    public:
        /**
         */
        struct Options {
            optional<filesystem::path> fRelativePathInsideTmpDir; // defaults to EXE name (less extensions)
        };

    public:
        /**
         *  In typical use, this won't be directly constructed - just use the default sThe
         */
        constexpr AppTmpFileManager ()               = default;
        AppTmpFileManager (const AppTmpFileManager&) = delete;
        AppTmpFileManager (const Options& options);

    public:
        /**
         *  Replaces this one's directory with rhs's (rhs is left with none, and default Options). This one's directory, and every
         *  file in it, is removed - once no call under way (GetTmpFile, ...) still uses it.
         *
         *  Internally synchronized: safe at any time, from any thread, even while others use this one.
         *
         *  This maybe used as in main () {
         *      AppTmpFileManager::sThe = AppTmpFileManager{AppTmpFileManager::Options{... custom options}}
         */
        AppTmpFileManager& operator= (AppTmpFileManager&& rhs) noexcept;

    public:
        /**
         *  Note - this global variable is used by ScopedTmpDir, and ScopedTmpFile. Assigning to it replaces it (@see operator=).
         */
        static AppTmpFileManager sThe;

    public:
        /**
         *  The directory - created by the first call (of this, GetTmpFile or GetTmpDir).
         */
        nonvirtual filesystem::path GetRootTmpDir () const;

    public:
        /**
         *  require root_path is empty - just filename and possibly extention. If extension missing, maybe added automatically
         *  \note this actually creates (an empty) file
         */
        nonvirtual filesystem::path GetTmpFile (const String& fileBaseName);

    public:
        nonvirtual filesystem::path GetTmpDir (const String& dirNameBase);

    private:
        struct Rep_;

    private:
        // The rep - made, so the directory created, by the first call
        nonvirtual shared_ptr<const Rep_> GetRep_ () const;

    private:
        mutable Execution::SpinLock    fLock_; // for fOptions_ and fRep_
        Options                        fOptions_;
        mutable shared_ptr<const Rep_> fRep_;
    };
    inline constinit AppTmpFileManager AppTmpFileManager::sThe;

}

/*
 ********************************************************************************
 ***************************** Implementation Details ***************************
 ********************************************************************************
 */
#include "TemporaryFile.inl"

#endif /*_Stroika_Foundation_IO_FileSystem_TemporaryFile_h_*/
