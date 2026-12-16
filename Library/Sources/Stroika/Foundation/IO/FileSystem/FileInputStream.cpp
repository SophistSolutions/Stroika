/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#include "Stroika/Foundation/StroikaPreComp.h"

#include <cerrno>
#include <fcntl.h>
#include <sys/stat.h>
#include <sys/types.h>

#if qStroika_Platform_POSIX
#include <poll.h>
#include <unistd.h>
#elif qStroika_Platform_Windows
#include <io.h>

#include <windows.h>
#endif

#include "Stroika/Foundation/Characters/Format.h"
#include "Stroika/Foundation/Characters/ToString.h"
#include "Stroika/Foundation/Debug/AssertExternallySynchronizedChecker.h"
#include "Stroika/Foundation/Debug/Trace.h"
#include "Stroika/Foundation/Execution/Activity.h"
#include "Stroika/Foundation/Execution/Common.h"
#include "Stroika/Foundation/Execution/Exceptions.h"
#include "Stroika/Foundation/Execution/Sleep.h"
#include "Stroika/Foundation/Execution/Thread.h"
#include "Stroika/Foundation/Execution/Throw.h"
#include "Stroika/Foundation/Execution/WaitForIOReady.h"
#if qStroika_Platform_Windows
#include "Stroika/Foundation/Execution/Platform/Windows/Exception.h"
#endif
#include "Stroika/Foundation/IO/FileSystem/Exception.h"
#include "Stroika/Foundation/Streams/BufferedInputStream.h"

#include "FileInputStream.h"

using std::byte;

using namespace Stroika::Foundation;
using namespace Stroika::Foundation::Characters;
using namespace Stroika::Foundation::Debug;
using namespace Stroika::Foundation::Execution;
using namespace Stroika::Foundation::IO;
using namespace Stroika::Foundation::IO::FileSystem;
using namespace Stroika::Foundation::IO::FileSystem::FileInputStream;
using namespace Stroika::Foundation::Streams;

using Memory::MakeSharedPtr;
using Streams::SeekOffsetType;

// Set to 1 to turn on aggressive noisy DbgTrace in this module
#define USE_NOISY_TRACE_IN_THIS_MODULE_ 0

namespace {
#if qStroika_Platform_POSIX
    // a read or write of a pipe, a socket or a tty can block; one of a regular file cannot
    bool CanBlock_ (int fd)
    {
        struct stat s{};
        return ::fstat (fd, &s) != 0 or not S_ISREG (s.st_mode);
    }
#elif qStroika_Platform_Windows
    // a read of a pipe or a console can block; one of a disk file cannot
    bool CanBlock_ (int fd)
    {
        return ::GetFileType (reinterpret_cast<HANDLE> (::_get_osfhandle (fd))) != FILE_TYPE_DISK;
    }

    // The bytes a read of fd returns without waiting, or nullopt if it would wait. End of input counts as available (the read
    // returns 0 bytes at once), as does anything not known to wait.
    optional<size_t> AvailableWithoutWaiting_ (int fd)
    {
        HANDLE h = reinterpret_cast<HANDLE> (::_get_osfhandle (fd));
        if (h == INVALID_HANDLE_VALUE) {
            return 1; // let the read report the bad descriptor
        }
        switch (::GetFileType (h)) {
            case FILE_TYPE_PIPE: {
                DWORD nAvail{};
                if (not ::PeekNamedPipe (h, nullptr, 0, nullptr, &nAvail, nullptr)) {
                    return 1; // the write end closed (ERROR_BROKEN_PIPE) is end of input
                }
                return nAvail == 0 ? nullopt : optional<size_t>{nAvail};
            }
            case FILE_TYPE_CHAR: {
                DWORD mode{};
                if (not ::GetConsoleMode (h, &mode)) {
                    return 1; // not a console (NUL, say)
                }
                // A console has input (keys typed) when a key press with a character is pending, and in line input mode (the
                // default) a read waits for the whole line, so for its Enter. Events are counted, not the bytes they will make.
                DWORD nEvents{};
                if (not ::GetNumberOfConsoleInputEvents (h, &nEvents) or nEvents == 0) {
                    return nullopt;
                }
                vector<INPUT_RECORD> events (nEvents);
                if (not ::PeekConsoleInputW (h, events.data (), nEvents, &nEvents)) {
                    return 1;
                }
                size_t nChars{};
                bool   sawEnter{false};
                for (DWORD i = 0; i < nEvents; ++i) {
                    const auto& k = events[i].Event.KeyEvent;
                    if (events[i].EventType == KEY_EVENT and k.bKeyDown and k.uChar.UnicodeChar != 0) {
                        ++nChars;
                        sawEnter = sawEnter or k.uChar.UnicodeChar == L'\r';
                    }
                }
                if (nChars == 0 or ((mode & ENABLE_LINE_INPUT) != 0 and not sawEnter)) {
                    return nullopt;
                }
                return nChars;
            }
            default:
                return 1; // a disk file: a read never waits
        }
    }
#endif

    class Rep_ : public InputStream::IRep<byte> {
    public:
        Rep_ ()            = delete;
        Rep_ (const Rep_&) = delete;
        Rep_ (const filesystem::path& fileName, SeekableFlag seekable)
            : fFD_{-1}
            , fSeekable_{seekable}
            , fFileName_{fileName}
        {
            auto            activity = LazyEvalActivity{[&] () -> String { return "opening {} for read access"_f(fFileName_); }};
            DeclareActivity currentActivity{&activity};
#if qStroika_Platform_Windows
            errno_t e = ::_wsopen_s (&fFD_, fileName.c_str (), (O_RDONLY | O_BINARY), _SH_DENYNO, 0);
            if (e != 0) {
                FileSystem::Exception::ThrowPOSIXErrNo (e, fileName);
            }
            if (fFD_ == -1) {
                FileSystem::Exception::ThrowSystemErrNo (fileName);
            }
#else
            // An open of a FIFO blocks till something opens its other end, and a signal - a thread abort's, say - then ends it with
            // EINTR: so retry, seeing an abort first. (Not Handle_ErrNoResultInterruption: its error would not name the file.)
            do {
                Execution::Thread::CheckForInterruption ();
                fFD_ = ::open (fileName.generic_string ().c_str (), O_RDONLY);
            } while (fFD_ < 0 and errno == EINTR);
            FileSystem::Exception::ThrowPOSIXErrNoIfNegative (fFD_, fileName);
#endif
            fCanBlock_ = CanBlock_ (fFD_);
            if constexpr (USE_NOISY_TRACE_IN_THIS_MODULE_) {
                DbgTrace ("opened fd: {}"_f, fFD_);
            }
        }
        Rep_ (FileDescriptorType fd, AdoptFDPolicy adoptFDPolicy, SeekableFlag seekable)
            : fFD_{fd}
            , fSeekable_{seekable}
            , fAdoptFDPolicy_{adoptFDPolicy}
        {
            fCanBlock_ = CanBlock_ (fFD_);
            if constexpr (USE_NOISY_TRACE_IN_THIS_MODULE_) {
                DbgTrace ("attached fd: {}"_f, fFD_);
            }
        }
        ~Rep_ ()
        {
#if USE_NOISY_TRACE_IN_THIS_MODULE_
            Debug::TraceContextBumper ctx{"FileInputStream::Rep_::~Rep_"};
            if (fAdoptFDPolicy_ == AdoptFDPolicy::eCloseOnDestruction and IsOpenRead ()) {
                DbgTrace ("closing {}"_f, fFD_);
            }
#endif
            if (fAdoptFDPolicy_ == AdoptFDPolicy::eCloseOnDestruction and IsOpenRead ()) {
#if qStroika_Platform_Windows
                ::_close (fFD_);
#else
                ::close (fFD_);
#endif
            }
        }
        nonvirtual Rep_& operator= (const Rep_&) = delete;

        virtual bool IsSeekable () const override
        {
            return fSeekable_ == eSeekable;
        }
        virtual void CloseRead () override
        {
            if (IsOpenRead ()) {
                if (fAdoptFDPolicy_ == AdoptFDPolicy::eCloseOnDestruction) {
#if qStroika_Platform_Windows
                    ::_close (fFD_);
#else
                    ::close (fFD_);
#endif
                }
                fFD_ = -1;
            }
            Ensure (not IsOpenRead ());
        }
        virtual bool IsOpenRead () const override
        {
            return fFD_ >= 0;
        }
        virtual optional<size_t> AvailableToRead () override
        {
            if (fSeekable_ == eSeekable) {
                // a seekable file never blocks (and poll reports it readable even at its end), so the bytes left are known: 0 is EOF.
                // Capped at size_t's max, which what is left of a file can exceed in a 32-bit build
                return static_cast<size_t> (min<SeekOffsetType> (*RemainingLength (), numeric_limits<size_t>::max ()));
            }
#if qStroika_Platform_POSIX
            pollfd pollData{fFD_, POLLIN, 0};
            int    pollResult = Execution::Handle_ErrNoResultInterruption ([&] () { return ::poll (&pollData, 1, 0); });
            Assert (pollResult >= 0);
            if (pollResult == 0) {
                return nullopt; // if no data available, return nullopt
            }
            else {
                // we don't know how much is available, but at least one byte. If not actually reading, just return 1
                return 1;
            }
#endif
#if qStroika_Platform_Windows
            return AvailableWithoutWaiting_ (fFD_);
#endif
        }
        virtual optional<SeekOffsetType> RemainingLength () override
        {
            AssertExternallySynchronizedChecker::WriteContext declareContext{fThisAssertExternallySynchronized_};
            if (fSeekable_ == eSeekable) {
                auto saved = GetReadOffset ();
                auto eof   = SeekRead (Whence::eFromEnd, 0);
                SeekRead (eFromStart, saved);
                Ensure (eof >= saved);
                return eof - saved;
            }
            else {
                return nullopt;
            }
        }
        virtual optional<span<byte>> Read (span<byte> intoBuffer, NoDataAvailableHandling blockFlag) override
        {
            Require (not intoBuffer.empty ());
            size_t nRequested = intoBuffer.size ();
#if USE_NOISY_TRACE_IN_THIS_MODULE_
            Debug::TraceContextBumper ctx{L"FileInputStream::Rep_::Read", L"nRequested: %llu", static_cast<unsigned long long> (nRequested)};
#endif
            AssertExternallySynchronizedChecker::WriteContext declareContext{fThisAssertExternallySynchronized_};
            auto            readingFromFileActivity = LazyEvalActivity{[&] () -> String { return "reading from {}"_f(fFileName_); }};
            DeclareActivity currentActivity{&readingFromFileActivity};

            if (blockFlag == NoDataAvailableHandling::eDontBlock) {
#if qStroika_Platform_POSIX
                pollfd pollData{fFD_, POLLIN, 0};
                int    pollResult = Execution::Handle_ErrNoResultInterruption ([&] () { return ::poll (&pollData, 1, 0); });
                Assert (pollResult >= 0);
                if (pollResult == 0) {
                    return nullopt; // if no data available, return nullopt
                }
                else {
                    // if there is data available, safe to perform normal read = fall-thru
                }
#endif
#if qStroika_Platform_Windows
                // _read of a pipe or a console waits for data, so look first
                if (not AvailableWithoutWaiting_ (fFD_)) {
                    return nullopt;
                }
#endif
            }

            /*
             *  Standard blocking read
             */
#if qStroika_Platform_Windows
            if (fCanBlock_) {
                // A read blocked on a pipe or a console waits in the kernel, where Abort ()'s APC cannot reach it (the wait is not
                // alertable) - so wait for data first: look, then sleep (Execution::Sleep sees an abort), the interval growing so a
                // chatty pipe is seen quickly and an idle one is polled seldom. Another reader of the pipe can still take the data
                // in between: then the read blocks.
                for (auto interval = 1ms; not AvailableWithoutWaiting_ (fFD_); interval = min (interval * 2, 10ms)) {
                    Execution::Sleep (interval);
                }
            }
            return intoBuffer.subspan (0, static_cast<size_t> (ThrowPOSIXErrNoIfNegative (::_read (
                                              fFD_, intoBuffer.data (), Common::StdCompat::saturating_cast<unsigned int> (nRequested)))));
#else
            if (fCanBlock_) {
                // A read blocked on a pipe or a tty sees an abort only through its one signal - lost if it came just before the
                // read (#1195) - so wait for data first, in WaitForIOReady, which sees an abort however it is timed. Another reader
                // of the pipe (the shell, of a shared stdin) can still take the data in between: then the read blocks, as before.
                (void)Execution::WaitForIOReady{fFD_}.WaitQuietly ();
            }
            return intoBuffer.subspan (0, static_cast<size_t> (Execution::Handle_ErrNoResultInterruption (
                                              [&] () { return ::read (fFD_, intoBuffer.data (), nRequested); })));
#endif
        }
        virtual Streams::SeekOffsetType GetReadOffset () const override
        {
            AssertExternallySynchronizedChecker::ReadContext declareContext{fThisAssertExternallySynchronized_};
#if qStroika_Platform_Windows
            return static_cast<Streams::SeekOffsetType> (ThrowPOSIXErrNoIfNegative (::_lseeki64 (fFD_, 0, SEEK_CUR)));
#elif qStroika_Platform_Linux
            return static_cast<Streams::SeekOffsetType> (ThrowPOSIXErrNoIfNegative (::lseek64 (fFD_, 0, SEEK_CUR)));
#else
            return static_cast<Streams::SeekOffsetType> (ThrowPOSIXErrNoIfNegative (::lseek (fFD_, 0, SEEK_CUR)));
#endif
        }
        virtual Streams::SeekOffsetType SeekRead (Streams::Whence whence, Streams::SignedSeekOffsetType offset) override
        {
            using namespace Streams;
#if USE_NOISY_TRACE_IN_THIS_MODULE_
            Debug::TraceContextBumper ctx{"FileInputStream::Rep_::SeekRead", "whence: {}, offset: {}", whence, offset};
#endif
            static const auto                                 kException_ = range_error{"seek"};
            AssertExternallySynchronizedChecker::WriteContext declareContext{fThisAssertExternallySynchronized_};
            switch (whence) {
                case eFromStart: {
                    if (offset < 0) [[unlikely]] {
                        Execution::Throw (kException_);
                    }
#if qStroika_Platform_Windows
                    return static_cast<Streams::SeekOffsetType> (ThrowPOSIXErrNoIfNegative (::_lseeki64 (fFD_, offset, SEEK_SET)));
#elif qStroika_Platform_Linux
                    return static_cast<Streams::SeekOffsetType> (ThrowPOSIXErrNoIfNegative (::lseek64 (fFD_, offset, SEEK_SET)));
#else
                    return static_cast<Streams::SeekOffsetType> (ThrowPOSIXErrNoIfNegative (::lseek (fFD_, offset, SEEK_SET)));
#endif
                } break;
                case eFromCurrent: {
#if qStroika_Platform_Windows
                    return static_cast<Streams::SeekOffsetType> (ThrowPOSIXErrNoIfNegative (::_lseeki64 (fFD_, offset, SEEK_CUR)));
#elif qStroika_Platform_Linux
                    return static_cast<Streams::SeekOffsetType> (ThrowPOSIXErrNoIfNegative (::lseek64 (fFD_, offset, SEEK_CUR)));
#else
                    return static_cast<Streams::SeekOffsetType> (ThrowPOSIXErrNoIfNegative (::lseek (fFD_, offset, SEEK_CUR)));
#endif
                } break;
                case eFromEnd: {
#if qStroika_Platform_Windows
                    return static_cast<Streams::SeekOffsetType> (ThrowPOSIXErrNoIfNegative (::_lseeki64 (fFD_, offset, SEEK_END)));
#elif qStroika_Platform_Linux
                    return static_cast<Streams::SeekOffsetType> (ThrowPOSIXErrNoIfNegative (::lseek64 (fFD_, offset, SEEK_END)));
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
        SeekableFlag                                                                    fSeekable_;
        AdoptFDPolicy                                                                   fAdoptFDPolicy_{AdoptFDPolicy::eCloseOnDestruction};
        optional<filesystem::path>                                                      fFileName_;
        Stroika_ATTRIBUTE_NO_UNIQUE_ADDRESS_VCFORCE AssertExternallySynchronizedChecker fThisAssertExternallySynchronized_;
        bool                                                                            fCanBlock_{false}; // @see CanBlock_
    };
}

/*
 ********************************************************************************
 **************************** FileSystem::FileInputStream ***********************
 ********************************************************************************
 */

auto FileInputStream::New (const filesystem::path& fileName, SeekableFlag seekable) -> Ptr
{
    return Ptr{MakeSharedPtr<Rep_> (fileName, seekable)};
}

auto FileInputStream::New (FileDescriptorType fd, AdoptFDPolicy adoptFDPolicy, SeekableFlag seekable) -> Ptr
{
    return Ptr{MakeSharedPtr<Rep_> (fd, adoptFDPolicy, seekable)};
}

auto FileInputStream::New (Execution::InternallySynchronized internallySynchronized, const filesystem::path& fileName, SeekableFlag seekable) -> Ptr
{
    switch (internallySynchronized) {
        case Execution::eInternallySynchronized:
            return Streams::InternallySynchronizedInputStream::New<Rep_> ({}, fileName, seekable);
        case Execution::eNotKnownInternallySynchronized:
            return New (fileName, seekable);
        default:
            RequireNotReached ();
            return Ptr{};
    }
}

auto FileInputStream::New (Execution::InternallySynchronized internallySynchronized, FileDescriptorType fd, AdoptFDPolicy adoptFDPolicy,
                           SeekableFlag seekable) -> Ptr
{
    switch (internallySynchronized) {
        case Execution::eInternallySynchronized:
            return Streams::InternallySynchronizedInputStream::New<Rep_> ({}, fd, adoptFDPolicy, seekable);
        case Execution::eNotKnownInternallySynchronized:
            return New (fd, adoptFDPolicy, seekable);
        default:
            RequireNotReached ();
            return New (fd, adoptFDPolicy, seekable);
    }
}

InputStream::Ptr<byte> FileInputStream::New (const filesystem::path& fileName, SeekableFlag seekable, BufferFlag bufferFlag)
{
#if USE_NOISY_TRACE_IN_THIS_MODULE_
    Debug::TraceContextBumper ctx{"FileInputStream::New", "fileName: {}, seekable: {}, bufferFlag: {}", fileName, seekable, bufferFlag};
#endif
    InputStream::Ptr<byte> in = FileInputStream::New (fileName, seekable);
    switch (bufferFlag) {
        case eBuffered:
            return Streams::BufferedInputStream::New<byte> (in);
        case eUnbuffered:
            return in;
        default:
            RequireNotReached ();
            return in;
    }
}

InputStream::Ptr<byte> FileInputStream::New (FileDescriptorType fd, AdoptFDPolicy adoptFDPolicy, SeekableFlag seekable, BufferFlag bufferFlag)
{
#if USE_NOISY_TRACE_IN_THIS_MODULE_
    Debug::TraceContextBumper ctx{"FileInputStream::New", "fd: {}, seekable: {}, bufferFlag: {}"_f, fd, seekable, bufferFlag};
#endif
    InputStream::Ptr<byte> in = FileInputStream::New (fd, adoptFDPolicy, seekable);
    switch (bufferFlag) {
        case eBuffered:
            return Streams::BufferedInputStream::New<byte> (in);
        case eUnbuffered:
            return in;
        default:
            AssertNotReached ();
            return in;
    }
}
