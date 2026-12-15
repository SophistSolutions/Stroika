/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#include "Stroika/Foundation/StroikaPreComp.h"

#include <cerrno>
#include <fcntl.h>
#include <sys/stat.h>
#include <sys/types.h>

#if qStroika_Platform_POSIX
#include <unistd.h>
#elif qStroika_Platform_Windows
#include <io.h>
#endif

#include "Stroika/Foundation/Characters/Format.h"
#include "Stroika/Foundation/Characters/ToString.h"
#include "Stroika/Foundation/Debug/AssertExternallySynchronizedChecker.h"
#include "Stroika/Foundation/Execution/Activity.h"
#include "Stroika/Foundation/Execution/Common.h"
#include "Stroika/Foundation/Execution/Exceptions.h"
#include "Stroika/Foundation/Execution/Thread.h"
#include "Stroika/Foundation/Execution/Throw.h"
#include "Stroika/Foundation/Execution/WaitForIOReady.h"
#if qStroika_Platform_Windows
#include "Stroika/Foundation/Execution/Platform/Windows/Exception.h"
#endif
#include "Stroika/Foundation/Streams/InternallySynchronizedOutputStream.h"

#include "Stroika/Foundation/IO/FileSystem/Exception.h"

#include "FileOutputStream.h"

using std::byte;

using namespace Stroika::Foundation;
using namespace Stroika::Foundation::Characters;
using namespace Stroika::Foundation::Debug;
using namespace Stroika::Foundation::Execution;
using namespace Stroika::Foundation::IO;
using namespace Stroika::Foundation::IO::FileSystem;
using namespace Stroika::Foundation::IO::FileSystem::FileOutputStream;

using Execution::ThrowPOSIXErrNo;
using Execution::ThrowPOSIXErrNoIfNegative;
using Execution::ThrowSystemErrNo;
#if qStroika_Platform_Windows
using Execution::Platform::Windows::ThrowIfZeroGetLastError;
#endif
using Memory::MakeSharedPtr;

namespace {
#if qStroika_Platform_POSIX
    // a read or write of a pipe, a socket or a tty can block; one of a regular file cannot
    bool CanBlock_ (int fd)
    {
        struct stat s{};
        return ::fstat (fd, &s) != 0 or not S_ISREG (s.st_mode);
    }
#endif

    class Rep_ : public Streams::OutputStream::IRep<byte> {
    public:
        Rep_ ()            = delete;
        Rep_ (const Rep_&) = delete;
        Rep_ (const filesystem::path& fileName, AppendFlag appendFlag, FlushFlag flushFlag)
            : fFD_{-1}
            , fFlushFlag{flushFlag}
            , fFileName_{fileName}
        {
            auto            activity = LazyEvalActivity ([&] () -> String { return "opening {} for write access"_f(fFileName_); });
            DeclareActivity currentActivity{&activity};
#if qStroika_Platform_Windows
            int     appendFlag2Or = appendFlag == eStartFromStart ? _O_TRUNC : _O_APPEND;
            errno_t e = ::_wsopen_s (&fFD_, fileName.generic_wstring ().c_str (), _O_WRONLY | _O_CREAT | _O_BINARY | appendFlag2Or,
                                     _SH_DENYNO, _S_IREAD | _S_IWRITE);
            if (e != 0) {
                FileSystem::Exception::ThrowPOSIXErrNo (e, fileName);
            }
            if (fFD_ == -1) {
                FileSystem::Exception::ThrowSystemErrNo (fileName);
            }
#else
            int          appendFlag2Or = appendFlag == eStartFromStart ? O_TRUNC : O_APPEND;
            const mode_t kCreateMode_  = S_IRUSR | S_IWUSR | S_IRGRP | S_IWGRP | S_IROTH | S_IWOTH;
            // An open of a FIFO blocks till something opens its other end, and a signal - a thread abort's, say - then ends it with
            // EINTR: so retry, seeing an abort first. (Not Handle_ErrNoResultInterruption: its error would not name the file.)
            do {
                Execution::Thread::CheckForInterruption ();
                fFD_ = ::open (fileName.generic_string ().c_str (), O_WRONLY | O_CREAT | appendFlag2Or, kCreateMode_);
            } while (fFD_ < 0 and errno == EINTR);
            FileSystem::Exception::ThrowPOSIXErrNoIfNegative (fFD_, fileName);
            fCanBlock_ = CanBlock_ (fFD_);
#endif
        }
        Rep_ (FileDescriptorType fd, AdoptFDPolicy adoptFDPolicy, SeekableFlag seekableFlag, FlushFlag flushFlag)
            : fFD_{fd}
            , fFlushFlag{flushFlag}
            , fAdoptFDPolicy_{adoptFDPolicy}
            , fSeekable_{seekableFlag == SeekableFlag::eSeekable}
        {
#if qStroika_Platform_POSIX
            fCanBlock_ = CanBlock_ (fFD_);
#endif
        }
        ~Rep_ ()
        {
            if (IsOpenWrite ()) {
                IgnoreExceptionsForCall (Flush ()); // for fFlushFlag == FlushFlag::eToDisk
                if (fAdoptFDPolicy_ == AdoptFDPolicy::eCloseOnDestruction) {
#if qStroika_Platform_Windows
                    ::_close (fFD_);
#else
                    ::close (fFD_);
#endif
                }
            }
        }
        nonvirtual Rep_& operator= (const Rep_&) = delete;
        virtual bool     IsSeekable () const override
        {
            return fSeekable_;
        }
        virtual void CloseWrite () override
        {
            if (IsOpenWrite ()) {
                // The stream is closed even if the flush fails (a retry could find the error cleared, and so succeed, though data was
                // lost), and the descriptor is gone once close () returns, even if it reports an error: so never close it again.
                // The flush's error is the one thrown, if both fail.
                exception_ptr flushError;
                try {
                    Flush ();
                }
                catch (...) {
                    flushError = current_exception ();
                }
                int fd          = fFD_;
                fFD_            = -1;
                int closeResult = 0;
                if (fAdoptFDPolicy_ == AdoptFDPolicy::eCloseOnDestruction) {
#if qStroika_Platform_Windows
                    closeResult = ::_close (fd);
#else
                    closeResult = ::close (fd);
#endif
                }
                if (flushError != nullptr) {
                    rethrow_exception (flushError);
                }
                ThrowPOSIXErrNoIfNegative (closeResult);
            }
            Ensure (not IsOpenWrite ());
        }
        virtual bool IsOpenWrite () const override
        {
            return fFD_ >= 0;
        }
        virtual void Write (span<const byte> elts) override
        {
            Require (not elts.empty ());
            AssertExternallySynchronizedChecker::WriteContext declareContext{fThisAssertExternallySynchronized_};
            auto            activity = LazyEvalActivity ([&] () -> String { return "writing to {}"_f(fFileName_); });
            DeclareActivity currentActivity{&activity};
            const byte*     i   = elts.data ();
            const byte*     end = elts.data () + elts.size ();
            while (i < end) {
#if qStroika_Platform_Windows
                int n = ThrowPOSIXErrNoIfNegative (_write (fFD_, i, Common::StdCompat::saturating_cast<unsigned int> (end - i)));
#else
                if (fCanBlock_) {
                    // A write blocked on a full pipe sees an abort only through its one signal - lost if it came just before the
                    // write (#1195) - so wait for room first, in WaitForIOReady, which sees an abort however it is timed
                    (void)Execution::WaitForIOReady{fFD_, { Execution::WaitForIOReady<>::TypeOfMonitor::eWrite }}.WaitQuietly ();
                }
                auto n = Execution::Handle_ErrNoResultInterruption ([&] () { return ::write (fFD_, i, end - i); });
#endif
                Assert (n <= (end - i));
                i += n;
            }
        }
        virtual void Flush () override
        {
            // normally nothing todo - write 'writes thru' (except if fFlushFlag)
            if (fFlushFlag == FlushFlag::eToDisk) {
                AssertExternallySynchronizedChecker::WriteContext declareContext{fThisAssertExternallySynchronized_};
                auto            activity = LazyEvalActivity{[&] () -> String { return "flushing data to {}"_f(fFileName_); }};
                DeclareActivity currentActivity{&activity};
#if qStroika_Platform_POSIX
                // A signal can end fsync with EINTR (rarely): retry, and not for a thread abort - the destructor flushes here
                // too, and an abort would skip the flush
                int r;
                while ((r = ::fsync (fFD_)) < 0 and errno == EINTR) {
                }
                ThrowPOSIXErrNoIfNegative (r);
#elif qStroika_Platform_Windows
                ThrowIfZeroGetLastError (::FlushFileBuffers (reinterpret_cast<HANDLE> (::_get_osfhandle (fFD_))));
#else
                AssertNotImplemented ();
#endif
            }
        }
        virtual Streams::SeekOffsetType GetWriteOffset () const override
        {
            AssertExternallySynchronizedChecker::ReadContext declareContext{fThisAssertExternallySynchronized_};
#if qStroika_Platform_Linux
            return static_cast<Streams::SeekOffsetType> (ThrowPOSIXErrNoIfNegative (::lseek64 (fFD_, 0, SEEK_CUR)));
#elif qStroika_Platform_Windows
            return static_cast<Streams::SeekOffsetType> (ThrowPOSIXErrNoIfNegative (::_lseeki64 (fFD_, 0, SEEK_CUR)));
#else
            return static_cast<Streams::SeekOffsetType> (ThrowPOSIXErrNoIfNegative (::lseek (fFD_, 0, SEEK_CUR)));
#endif
        }
        virtual Streams::SeekOffsetType SeekWrite (Streams::Whence whence, Streams::SignedSeekOffsetType offset) override
        {
            Require (fSeekable_);
            using namespace Streams;
            static const auto                                 kException_ = range_error{"seek"};
            AssertExternallySynchronizedChecker::WriteContext declareContext{fThisAssertExternallySynchronized_};
            switch (whence) {
                case eFromStart: {
                    if (offset < 0) [[unlikely]] {
                        Execution::Throw (kException_);
                    }
#if qStroika_Platform_Linux
                    return static_cast<Streams::SeekOffsetType> (ThrowPOSIXErrNoIfNegative (::lseek64 (fFD_, offset, SEEK_SET)));
#elif qStroika_Platform_Windows
                    return static_cast<Streams::SeekOffsetType> (ThrowPOSIXErrNoIfNegative (::_lseeki64 (fFD_, offset, SEEK_SET)));
#else
                    return static_cast<Streams::SeekOffsetType> (ThrowPOSIXErrNoIfNegative (::lseek (fFD_, offset, SEEK_SET)));
#endif
                } break;
                case eFromCurrent: {
#if qStroika_Platform_Linux
                    return static_cast<Streams::SeekOffsetType> (ThrowPOSIXErrNoIfNegative (::lseek64 (fFD_, offset, SEEK_CUR)));
#elif qStroika_Platform_Windows
                    return static_cast<Streams::SeekOffsetType> (ThrowPOSIXErrNoIfNegative (::_lseeki64 (fFD_, offset, SEEK_CUR)));
#else
                    return static_cast<Streams::SeekOffsetType> (ThrowPOSIXErrNoIfNegative (::lseek (fFD_, offset, SEEK_CUR)));
#endif
                } break;
                case eFromEnd: {
#if qStroika_Platform_Linux
                    return static_cast<Streams::SeekOffsetType> (ThrowPOSIXErrNoIfNegative (::lseek64 (fFD_, offset, SEEK_END)));
#elif qStroika_Platform_Windows
                    return static_cast<Streams::SeekOffsetType> (ThrowPOSIXErrNoIfNegative (::_lseeki64 (fFD_, offset, SEEK_END)));
#else
                    return static_cast<Streams::SeekOffsetType> (ThrowPOSIXErrNoIfNegative (::lseek (fFD_, offset, SEEK_END)));
#endif
                } break;
            }
            RequireNotReached ();
            return 0;
        }

    private:
        int                                                                             fFD_;
        FlushFlag                                                                       fFlushFlag;
        AdoptFDPolicy                                                                   fAdoptFDPolicy_{AdoptFDPolicy::eCloseOnDestruction};
        bool                                                                            fSeekable_{true};
        optional<filesystem::path>                                                      fFileName_;
        Stroika_ATTRIBUTE_NO_UNIQUE_ADDRESS_VCFORCE AssertExternallySynchronizedChecker fThisAssertExternallySynchronized_;
#if qStroika_Platform_POSIX
        bool fCanBlock_{false}; // @see CanBlock_
#endif
    };
}

/*
 ********************************************************************************
 ************************* FileSystem::FileOutputStream *************************
 ********************************************************************************
 */

auto FileOutputStream::New (const filesystem::path& fileName, FlushFlag flushFlag) -> Ptr
{
    return Ptr{MakeSharedPtr<Rep_> (fileName, AppendFlag::eDEFAULT, flushFlag)};
}

auto FileOutputStream::New (const filesystem::path& fileName, AppendFlag appendFlag, FlushFlag flushFlag) -> Ptr
{
    return Ptr{MakeSharedPtr<Rep_> (fileName, appendFlag, flushFlag)};
}

auto FileOutputStream::New (FileDescriptorType fd, AdoptFDPolicy adoptFDPolicy, SeekableFlag seekableFlag, FlushFlag flushFlag) -> Ptr
{
    return Ptr{MakeSharedPtr<Rep_> (fd, adoptFDPolicy, seekableFlag, flushFlag)};
}

auto FileOutputStream::New (Execution::InternallySynchronized internallySynchronized, const filesystem::path& fileName, FlushFlag flushFlag) -> Ptr
{
    switch (internallySynchronized) {
        case Execution::eInternallySynchronized:
            return Streams::InternallySynchronizedOutputStream::New<Rep_> ({}, fileName, AppendFlag::eDEFAULT, flushFlag);
        case Execution::eNotKnownInternallySynchronized:
            return New (fileName, AppendFlag::eDEFAULT, flushFlag);
        default:
            RequireNotReached ();
            return Ptr{};
    }
}

auto FileOutputStream::New (Execution::InternallySynchronized internallySynchronized, const filesystem::path& fileName,
                            AppendFlag appendFlag, FlushFlag flushFlag) -> Ptr
{
    switch (internallySynchronized) {
        case Execution::eInternallySynchronized:
            return Streams::InternallySynchronizedOutputStream::New<Rep_> ({}, fileName, appendFlag, flushFlag);
        case Execution::eNotKnownInternallySynchronized:
            return New (fileName, appendFlag, flushFlag);
        default:
            RequireNotReached ();
            return Ptr{};
    }
}

auto FileOutputStream::New (Execution::InternallySynchronized internallySynchronized, FileDescriptorType fd, AdoptFDPolicy adoptFDPolicy,
                            SeekableFlag seekableFlag, FlushFlag flushFlag) -> Ptr
{
    switch (internallySynchronized) {
        case Execution::eInternallySynchronized:
            return Streams::InternallySynchronizedOutputStream::New<Rep_> ({}, fd, adoptFDPolicy, seekableFlag, flushFlag);
        case Execution::eNotKnownInternallySynchronized:
            return New (fd, adoptFDPolicy, seekableFlag, flushFlag);
        default:
            RequireNotReached ();
            return Ptr{};
    }
}
