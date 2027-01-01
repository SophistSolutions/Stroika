/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#include "Stroika/Foundation/StroikaPreComp.h"

#if qStroika_Platform_Linux
#include <fcntl.h>
#include <poll.h>
#include <unistd.h>
#elif qStroika_Platform_MacOS
#include <fstab.h>
#elif qStroika_Platform_Windows
#include <Windows.h>
#include <winioctl.h>
#endif

#include "Stroika/Foundation/Characters/CString/Utilities.h"
#include "Stroika/Foundation/Characters/Format.h"
#include "Stroika/Foundation/Characters/String.h"
#include "Stroika/Foundation/Characters/StringBuilder.h"
#include "Stroika/Foundation/Characters/ToString.h"
#include "Stroika/Foundation/DataExchange/Variant/CharacterDelimitedLines/Reader.h"
#include "Stroika/Foundation/Debug/Sanitizer.h"
#include "Stroika/Foundation/Execution/Finally.h"
#include "Stroika/Foundation/Execution/Synchronized.h"
#include "Stroika/Foundation/Execution/Thread.h"
#include "Stroika/Foundation/IO/FileSystem/FileInputStream.h"
#include "Stroika/Foundation/IO/FileSystem/FileSystem.h"

#include "MountedFilesystem.h"

using std::byte;

using namespace Stroika::Foundation;
using namespace Stroika::Foundation::Characters;
using namespace Stroika::Foundation::Containers;
using namespace Stroika::Foundation::IO;
using namespace Stroika::Foundation::IO::FileSystem;

// Set to 1 to turn on aggressive noisy DbgTrace in this module
#define USE_NOISY_TRACE_IN_THIS_MODULE_ 0

#if qStroika_Platform_Linux
namespace {
    // This is quirky, and only works for Linux, and /proc/mounts
    struct Watcher_Proc_Mounts_ {
        int mfd;
        Watcher_Proc_Mounts_ (const filesystem::path& fn)
            : mfd{::open (fn.c_str (), O_RDONLY, 0)}
        {
        }
        ~Watcher_Proc_Mounts_ ()
        {
            ::close (mfd);
        }
        bool IsNewAvail () const
        {
            // according to http://stackoverflow.com/questions/5070801/monitoring-mount-point-changes-via-proc-mounts
            // have to use poll with POLLPRI | POLLERR flags
            //
            // and from https://linux.die.net/man/5/proc
            //      /proc/[pid]/mounts (since Linux 2.4.19)...
            //      Since kernel version 2.6.15, this file is pollable: after opening the file for reading, a change in this file
            //      (i.e., a file system mount or unmount) causes select(2) to mark the file descriptor as readable, and poll(2)
            //      and epoll_wait(2) mark the file as having an error condition.
            struct pollfd pfd;
            int           rv;
            pfd.fd      = mfd;
            pfd.events  = POLLERR | POLLPRI;
            pfd.revents = 0;
            if ((rv = ::poll (&pfd, 1, 0)) >= 0) {
                if (pfd.revents & POLLERR) {
                    return true;
                }
            }
            return false;
        }
    };
}
#endif

#if qStroika_Platform_MacOS
namespace {
    // this also works on Linux, but is a horrible API
    Containers::KeyedCollection<MountedFilesystemType, filesystem::path> ReadMountInfo_getfsent_ ()
    {
        // @todo - note - this only appears to capture 'fixed disks' - not network mounts, and and virtual mount points like /dev/
        KeyedCollection<MountedFilesystemType, filesystem::path> results{[] (const MountedFilesystemType& e) { return e.fMountedOn; }};
        static mutex                sMutex_; // this API (getfsent) is NOT threadsafe, but we can at least make our use re-entrant
        [[maybe_unused]] lock_guard critSec{sMutex_};
        [[maybe_unused]] auto&&     cleanup = Execution::Finally ([&] () noexcept { ::endfsent (); });
        while (fstab* fs = ::getfsent ()) {
            results += MountedFilesystemType{fs->fs_file, Containers::Set<filesystem::path>{fs->fs_spec}, String::FromNarrowSDKString (fs->fs_vfstype)};
        }
        return results;
    }
}
#endif

namespace {
    /* 
     *  Something like this is used on many unix systems.
     */
    KeyedCollection<MountedFilesystemType, filesystem::path> ReadMountInfo_MTabLikeFile_ (const Streams::InputStream::Ptr<byte>& readStream)
    {
        /*
         *  I haven't found this clearly documented yet, but it appears that a filesystem can be over-mounted.
         *  See https://www.kernel.org/doc/Documentation/filesystems/ramfs-rootfs-initramfs.txt
         *
         *  So the last one with a given mount point in the file wins.
         *
         *  EXAMPLE OUTPUT (from ubuntu on WSL):
         *       cat /proc/mounts
         *       /dev/sdb / ext4 rw,relatime,discard,errors=remount-ro,data=ordered 0 0
         *       tmpfs /mnt/wsl tmpfs rw,relatime 0 0
         *       tools /init 9p ro,dirsync,relatime,aname=tools;fmask=022,loose,access=client,trans=fd,rfd=6,wfd=6 0 0
         *       none /dev devtmpfs rw,nosuid,relatime,size=6474068k,nr_inodes=1618517,mode=755 0 0
         *       sysfs /sys sysfs rw,nosuid,nodev,noexec,noatime 0 0
         *       ...
         */
        KeyedCollection<MountedFilesystemType, filesystem::path> results{[] (const MountedFilesystemType& e) { return e.fMountedOn; }};
        DataExchange::Variant::CharacterDelimitedLines::Reader   reader{
            {.fColumnDelimiters = {' ', '\t'}, .fMergeDelimiters = true, .fQuoteCharacter = nullopt}};
        for (Sequence<String> line : reader.ReadMatrix (readStream)) {
            if constexpr (USE_NOISY_TRACE_IN_THIS_MODULE_) {
                DbgTrace ("in IO::FileSystem::{{}}::ReadMountInfo_MTabLikeFile_ linesize={}, line[0]={}"_f, line.size (),
                          line.empty () ? ""_k : line[0]);
            }
            //
            // https://www.centos.org/docs/5/html/5.2/Deployment_Guide/s2-proc-mounts.html
            //
            //  1 - device name
            //  2 - mounted on
            //  3 - fstype
            //
            if (line.size () >= 3) {
                String devName = line[0];
                // procfs/mounts often contains symbolic links to device files
                // e.g. /dev/disk/by-uuid/e1d70192-1bb0-461d-b89f-b054e45bfa00
                if (devName.StartsWith ("/"sv)) {
                    IgnoreExceptionsExceptThreadAbortForCall (devName = String{filesystem::canonical (devName.As<filesystem::path> ())});
                }
                filesystem::path    mountedAt = line[1].As<filesystem::path> ();
                String              fstype    = line[2];
                static const String kNone_{"none"sv};
                results.Add (MountedFilesystemType{
                    mountedAt, devName == kNone_ ? Set<filesystem::path>{} : Set<filesystem::path>{devName.As<filesystem::path> ()}, fstype}); // special name none often used when there is no name
            }
        }
        return results;
    }
}
#if qStroika_Platform_Linux
namespace {
    Containers::KeyedCollection<MountedFilesystemType, filesystem::path> ReadMountInfo_FromProcFSMounts_ ()
    {
        // Note - /procfs files always unseekable
        static const filesystem::path                                                            kUseFile2List_{"/proc/mounts"};
        static const Watcher_Proc_Mounts_                                                        sWatcher_{kUseFile2List_};
        static Execution::Synchronized<KeyedCollection<MountedFilesystemType, filesystem::path>> sLastResult_{
            [] (const MountedFilesystemType& e) { return e.fMountedOn; }};
        static bool sFirstTime_{true};
        if (sFirstTime_ or sWatcher_.IsNewAvail ()) {
            sLastResult_ = ReadMountInfo_MTabLikeFile_ (FileInputStream::New (kUseFile2List_, IO::FileSystem::FileInputStream::eNotSeekable));
            sFirstTime_ = false;
        }
        return sLastResult_.load ();
    }
}
#endif
#if qStroika_Platform_Linux
namespace {
    Collection<MountedFilesystemType> ReadMountInfo_ETC_MTAB_ ()
    {
        // Note - /procfs files always unseekable and this is sklink to /procfs
        static const filesystem::path kUseFile2List_{"/etc/mtab"};
        return ReadMountInfo_MTabLikeFile_ (FileInputStream::New (kUseFile2List_, IO::FileSystem::FileInputStream::eNotSeekable));
    }
}
#endif
#if qStroika_Platform_Windows
namespace {
    using DynamicDiskIDType_ = filesystem::path;
    DynamicDiskIDType_ GetPhysNameForDriveNumber_ (unsigned int i)
    {
        // This format is NOT super well documented, and was mostly derived from reading the remarks section
        // of https://msdn.microsoft.com/en-us/library/windows/desktop/aa363216%28v=vs.85%29.aspx?f=255&MSPPError=-2147217396
        // (DeviceIoControl function)
        return "\\\\.\\PhysicalDrive{}"_f(i).As<filesystem::path> ();
    }
    DISABLE_COMPILER_MSC_WARNING_START (6262) // stack usage OK
    optional<Set<DynamicDiskIDType_>> GetDisksForVolume_ (String volumeName)
    {
        Stroika_ATTRIBUTE_INDETERMINATE wchar_t volPathsBuf[10 * 1024]; // OUT parameter: read only if GetVolumePathNamesForVolumeNameW () succeeds
        DWORD                        retLen = 0;
        Memory::StackBuffer<wchar_t> buf{};
        DWORD                        x = ::GetVolumePathNamesForVolumeNameW (get<0> (volumeName.c_str (&buf)), volPathsBuf,
                                                                             static_cast<DWORD> (std::size (volPathsBuf)), &retLen);
        if (x == 0) {
            return {}; // missing - no known - not empty - answer
        }
        else if (retLen <= 1) {
            return Set<DynamicDiskIDType_>{};
        }
        Assert (1 <= Characters::CString::Length (volPathsBuf) and Characters::CString::Length (volPathsBuf) < std::size (volPathsBuf));
        volumeName = "\\\\.\\"sv + String::FromSDKString (volPathsBuf).SubString (0, -1);

        // @todo - rewrite this - must somehow otherwise callocate this to be large enuf (dynamic alloc) - if we want more disk exents, but not sure when that happens...
        VOLUME_DISK_EXTENTS volumeDiskExtents;
        {
            /*
             *  For reasons I don't understand (maybe a hit at http://superuser.com/questions/733687/give-regular-user-permission-to-access-physical-drive-on-windows)
             *  this only works with admin privileges
             */
            HANDLE hHandle = ::CreateFileW (volumeName.As<wstring> ().c_str (), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr,
                                            OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
            if (hHandle == INVALID_HANDLE_VALUE) {
                return {};
            }
            DWORD dwBytesReturned = 0;
            BOOL  bResult         = ::DeviceIoControl (hHandle, IOCTL_VOLUME_GET_VOLUME_DISK_EXTENTS, nullptr, 0, &volumeDiskExtents,
                                                       sizeof (volumeDiskExtents), &dwBytesReturned, NULL);
            ::CloseHandle (hHandle);
            if (not bResult) {
                return {};
            }
        }
        Set<DynamicDiskIDType_> result;
        for (DWORD n = 0; n < volumeDiskExtents.NumberOfDiskExtents; ++n) {
            result.Add (GetPhysNameForDriveNumber_ (volumeDiskExtents.Extents[n].DiskNumber));
        }
        return result;
    }
    DISABLE_COMPILER_MSC_WARNING_END (6262)

    DISABLE_COMPILER_MSC_WARNING_START (6262) // stack usage OK
    Containers::KeyedCollection<MountedFilesystemType, filesystem::path> GetMountedFilesystems_Windows_ ()
    {
        Containers::KeyedCollection<MountedFilesystemType, filesystem::path> results{
            [] (const MountedFilesystemType& e) { return e.fMountedOn; }};
        Stroika_ATTRIBUTE_INDETERMINATE TCHAR volumeNameBuf[1024]; // OUT parameter: read only if FindFirstVolume () succeeds

        HANDLE                  hVol    = INVALID_HANDLE_VALUE;
        [[maybe_unused]] auto&& cleanup = Execution::Finally ([&] () noexcept {
            if (hVol != INVALID_HANDLE_VALUE) {
                ::CloseHandle (hVol);
            }
        });

        for (hVol = ::FindFirstVolume (volumeNameBuf, static_cast<DWORD> (std::size (volumeNameBuf))); hVol != INVALID_HANDLE_VALUE;) {
            DWORD                                 lpMaximumComponentLength;
            DWORD                                 dwSysFlags;
            Stroika_ATTRIBUTE_INDETERMINATE TCHAR fileSysNameBuf[1024];
            if (::GetVolumeInformation (volumeNameBuf, nullptr, static_cast<DWORD> (std::size (volumeNameBuf)), nullptr, &lpMaximumComponentLength,
                                        &dwSysFlags, fileSysNameBuf, static_cast<DWORD> (std::size (fileSysNameBuf)))) {
                MountedFilesystemType v;
                v.fFileSystemType = String::FromSDKString (fileSysNameBuf);
                v.fVolumeID       = String::FromSDKString (volumeNameBuf);
                v.fDevicePaths    = GetDisksForVolume_ (volumeNameBuf);

                Stroika_ATTRIBUTE_INDETERMINATE TCHAR volPathsBuf[10 * 1024];
                DWORD                                 retLen = 0;
                DWORD x = ::GetVolumePathNamesForVolumeName (volumeNameBuf, volPathsBuf, static_cast<DWORD> (std::size (volPathsBuf)), &retLen);
                if (x == 0) {
                    DbgTrace ("Ignoring error getting paths (volume='{}')"_f, String::FromSDKString (volumeNameBuf));
                }
                else if (volPathsBuf[0] == 0) {
                    // Ignore - unmounted!
                    DbgTrace ("Ignoring unmounted filesystem (volume='{}')"_f, String::FromSDKString (volumeNameBuf));
                }
                else {
                    for (const TCHAR* NameIdx = volPathsBuf; NameIdx[0] != L'\0'; NameIdx += Characters::CString::Length (NameIdx) + 1) {
                        v.fMountedOn = filesystem::path{NameIdx};
                        results.Add (v);
                    }
                }
            }

            // find next
            if (not ::FindNextVolume (hVol, volumeNameBuf, static_cast<DWORD> (std::size (volumeNameBuf)))) {
                ::FindVolumeClose (hVol);
                hVol = INVALID_HANDLE_VALUE;
            }
        }
        return results;
    }
    DISABLE_COMPILER_MSC_WARNING_END (6262)
}
#endif

/*
 ********************************************************************************
 ******************** IO::FileSystem::MountedFilesystemType *********************
 ********************************************************************************
 */

String MountedFilesystemType::ToString () const
{
    StringBuilder sb;
    sb << "{"sv;
    sb << "mountedOn: "sv << fMountedOn;
    if (fDevicePaths) {
        sb << ", devicePaths: "sv << *fDevicePaths;
    }
    if (fFileSystemType) {
        sb << ", fileSystemType: '"sv << *fFileSystemType << "'"sv;
    }
    if (fVolumeID) {
        sb << ", volumeID: '"sv << *fVolumeID;
    }
    sb << "}"sv;
    return sb;
}

/*
 ********************************************************************************
 ******************** IO::FileSystem::GetMountedFilesystems *********************
 ********************************************************************************
 */

Containers::KeyedCollection<MountedFilesystemType, filesystem::path> IO::FileSystem::GetMountedFilesystems ()
{
#if qStroika_Platform_Linux
    return ReadMountInfo_FromProcFSMounts_ ();
#elif qStroika_Platform_MacOS
    return ReadMountInfo_getfsent_ ();
#elif qStroika_Platform_Windows
    return GetMountedFilesystems_Windows_ ();
#else
    // @todo - maybe a start on macos would be to walk the directory /Volumes
    WeakAssertNotImplemented ();
    return Containers::KeyedCollection<MountedFilesystemType, filesystem::path>{[] (const MountedFilesystemType& e) { return e.fMountedOn; }};
#endif
}
