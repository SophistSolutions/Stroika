/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#include "Stroika/Foundation/StroikaPreComp.h"

#include <concepts>
#include <cstdlib>

#if qStroika_Platform_POSIX
#include <fcntl.h>
#include <sys/socket.h>
#include <unistd.h>
#elif qStroika_Platform_Windows
#include <io.h>
#endif

#if qStroika_HasComponent_OpenSSL
#include <openssl/bio.h>
#include <openssl/err.h>
#include <openssl/ssl.h>
#endif

#include "Stroika/Foundation/Cryptography/Providers/OpenSSL/Exception.h"
#include "Stroika/Foundation/Debug/Trace.h"
#include "Stroika/Foundation/Execution/Exceptions.h"
#include "Stroika/Foundation/Execution/Finally.h"
#include "Stroika/Foundation/Execution/OperationNotSupportedException.h"
#include "Stroika/Foundation/Execution/Thread.h"
#include "Stroika/Foundation/Execution/Throw.h"
#include "Stroika/Foundation/Execution/WaitForIOReady.h"
#include "Stroika/Foundation/Memory/BlockAllocated.h"
#include "Stroika/Foundation/Streams/InternallySynchronizedInputOutputStream.h"

#include "SocketStream.h"

using namespace Stroika::Foundation;
using namespace Stroika::Foundation::Characters;
using namespace Stroika::Foundation::Cryptography;
using namespace Stroika::Foundation::Cryptography::Providers;
using namespace Stroika::Foundation::Streams;
using namespace Stroika::Foundation::IO;
using namespace Stroika::Foundation::IO::Network;

using Memory::MakeSharedPtr;

using std::byte;

#if qStroika_HasComponent_OpenSSL
namespace {
    /*
     *  Makes sd non-blocking while it lives, for one OpenSSL call - as OpenSSL takes no MSG_DONTWAIT (the socket is the caller's).
     *  That cannot race with another call on sd, as a socket Read and Write could: an SSL connection takes one call at a time.
     */
    class NonBlockingForTheCall_ {
    public:
        NonBlockingForTheCall_ (Socket::PlatformNativeHandle sd)
            : fSD_{sd}
        {
#if qStroika_Platform_POSIX
            fSavedFlags_ = Execution::ThrowPOSIXErrNoIfNegative (::fcntl (sd, F_GETFL));
            Execution::ThrowPOSIXErrNoIfNegative (::fcntl (sd, F_SETFL, fSavedFlags_ | O_NONBLOCK));
#elif qStroika_Platform_Windows
            u_long nonBlocking = 1;
            if (::ioctlsocket (sd, FIONBIO, &nonBlocking) == SOCKET_ERROR) {
                Execution::ThrowSystemErrNo (::WSAGetLastError ());
            }
#endif
        }
        NonBlockingForTheCall_ (const NonBlockingForTheCall_&) = delete;
        ~NonBlockingForTheCall_ ()
        {
#if qStroika_Platform_POSIX
            (void)::fcntl (fSD_, F_SETFL, fSavedFlags_);
#elif qStroika_Platform_Windows
            // Windows cannot read a socket's blocking mode back, so this sets it back to blocking - as Stroika's sockets are
            u_long nonBlocking = 0;
            (void)::ioctlsocket (fSD_, FIONBIO, &nonBlocking);
#endif
        }

    private:
        Socket::PlatformNativeHandle fSD_;
#if qStroika_Platform_POSIX
        int fSavedFlags_{};
#endif
    };

    /*
     *  Runs call - an SSL_read, SSL_write, SSL_connect or SSL_accept on ssl - and returns its result, for the caller to judge as
     *  before. ssl's socket is non-blocking for the call, so it never blocks: while it would (it wants to read, or to write - a
     *  TLS read can need a write), the thread waits in WaitForIOReady, which ends on a thread abort whenever the abort comes. A
     *  blocking call does not: on POSIX it misses an abort that came just before it (#1195); on Windows it misses any (#1096).
     *  It gives up, as a blocking call would, once the socket's own timeout for it (timeoutOptName: SO_RCVTIMEO or SO_SNDTIMEO;
     *  zero is none) has passed - with errc::timed_out, as a socket read or write does.
     */
    template <invocable CALL>
    int SSLInterruptibly_ (::SSL* ssl, int timeoutOptName, CALL&& call)
    {
        Execution::Thread::CheckForInterruption ();
        int fd = ::SSL_get_fd (ssl);
        if (fd < 0) {
            return call (); // not over a descriptor (a memory BIO, say): nothing to wait on
        }
        const auto             sd = static_cast<Socket::PlatformNativeHandle> (fd);
        NonBlockingForTheCall_ nonBlocking{sd};
#if qStroika_Platform_POSIX
        // the socket's own timeout for the call
        auto getTimeout = [&] () -> optional<Time::DurationSeconds> {
            timeval   tv{};
            socklen_t len = sizeof (tv);
            if (::getsockopt (sd, SOL_SOCKET, timeoutOptName, &tv, &len) != 0 or (tv.tv_sec == 0 and tv.tv_usec == 0)) {
                return nullopt;
            }
            return Time::DurationSeconds{static_cast<double> (tv.tv_sec) + static_cast<double> (tv.tv_usec) / 1e6};
        };
#elif qStroika_Platform_Windows
        // the socket's own timeout for the call: Windows' is a DWORD of milliseconds, not a timeval
        auto getTimeout = [&] () -> optional<Time::DurationSeconds> {
            DWORD ms{};
            int   len = sizeof (ms);
            if (::getsockopt (sd, SOL_SOCKET, timeoutOptName, reinterpret_cast<char*> (&ms), &len) != 0 or ms == 0) {
                return nullopt;
            }
            return Time::DurationSeconds{static_cast<double> (ms) / 1e3};
        };
#endif
        optional<Time::TimePointSeconds> timeoutAt;
        while (true) {
            ::ERR_clear_error (); // SSL_get_error reads the error queue, which must be empty before the call
            int                                        r = call ();
            Execution::WaitForIOReady<>::TypeOfMonitor waitFor;
            switch (::SSL_get_error (ssl, r)) {
                case SSL_ERROR_WANT_READ:
                    waitFor = Execution::WaitForIOReady<>::TypeOfMonitor::eRead;
                    break;
                case SSL_ERROR_WANT_WRITE:
                    waitFor = Execution::WaitForIOReady<>::TypeOfMonitor::eWrite;
                    break;
                default:
                    return r;
            }
            if (not timeoutAt) {
                auto timeout = getTimeout ();
                timeoutAt    = timeout ? Time::GetTickCount () + *timeout : Time::TimePointSeconds{Time::kInfinity};
            }
            if (Time::GetTickCount () >= *timeoutAt) {
                Execution::ThrowError (errc::timed_out);
            }
            (void)Execution::WaitForIOReady{sd, {waitFor}}.WaitQuietlyUntil (*timeoutAt);
        }
    }

    /*
     *  Runs call - an SSL_read, SSL_peek or SSL_shutdown on ssl - waiting for nothing: its result, for the caller to judge, or nullopt
     *  where the call would have to wait (to read, or to write - a TLS read can need a write).
     */
    template <invocable CALL>
    optional<int> SSLWithoutWaiting_ (::SSL* ssl, CALL&& call)
    {
        optional<NonBlockingForTheCall_> nonBlocking; // none if ssl is not over a descriptor (a memory BIO, say)
        if (int fd = ::SSL_get_fd (ssl); fd >= 0) {
            nonBlocking.emplace (static_cast<Socket::PlatformNativeHandle> (fd));
        }
        ::ERR_clear_error (); // SSL_get_error reads the error queue, which must be empty before the call
        int r = call ();
        switch (::SSL_get_error (ssl, r)) {
            case SSL_ERROR_WANT_READ:
            case SSL_ERROR_WANT_WRITE:
                return nullopt;
            default:
                return r;
        }
    }

    /*
     *  Has ssl read and write the socket sd. Its writes to a connection the peer has closed then fail, raising no SIGPIPE - as the
     *  socket's own do (@see ConnectionOrientedStreamSocket::Ptr::Write): its socket BIO sends with MSG_NOSIGNAL. Before OpenSSL
     *  4.0 (only with --OpenSSL use-system) the BIO writes with write (), which no flag reaches: there, a program must ignore
     *  SIGPIPE.
     */
    void SetSocket_ (::SSL* ssl, const ConnectionOrientedStreamSocket::Ptr& sd)
    {
        OpenSSL::Exception::ThrowLastErrorIfFailed (::SSL_set_fd (ssl, static_cast<int> (sd.GetNativeSocket ())));
#if qStroika_Platform_POSIX and OPENSSL_VERSION_MAJOR >= 4
        OpenSSL::Exception::ThrowLastErrorIfFailed (static_cast<int> (::BIO_set_send_flags (::SSL_get_wbio (ssl), MSG_NOSIGNAL)));
#endif
    }

    class Rep_ final : public OpenSSL::SocketStream::IRep {
    public:
        bool           fOpenForRead_{true};
        bool           fOpenForWrite_{true};
        SeekOffsetType fReadSeekOffset_{};
        ConnectionOrientedStreamSocket::Ptr fSocket_{nullptr}; // what fSSLConnection_ reads and writes, kept open while it lives (so declared before it) - unless a holder's Close () closes it for all
        variant<OpenSSL::ClientContext::Ptr, OpenSSL::ServerContext::Ptr> fContext_; // dont access really, but keep cuz fSSLConnection_ object may retain pointer to context inside here
        OpenSSL::SocketStream::LibRepType fSSLConnection_;

        Rep_ (OpenSSL::SocketStream::LibRepType&& r)
            : fSSLConnection_{move (r)}
        {
        }
        Rep_ (const ConnectionOrientedStreamSocket::Ptr& sd, const OpenSSL::ClientContext::Options& o)
            : fSocket_{sd}
            , fContext_{OpenSSL::ClientContext::New (o)}
            , fSSLConnection_{::SSL_new (get<OpenSSL::ClientContext::Ptr> (fContext_)->Get_SSL_CTX ())}
        {
            SetSocket_ (fSSLConnection_.get (), sd);
            switch (int ar =
                        SSLInterruptibly_ (fSSLConnection_.get (), SO_RCVTIMEO, [this] () { return ::SSL_connect (fSSLConnection_.get ()); })) {
                case 1:
                    break; // all is well
                case 2:
                    OpenSSL::Exception::ThrowLastError ();
                default:
                    if (ar < 0) {
                        OpenSSL::Exception::ThrowLastError ();
                    }
                    DbgTrace ("ar={}"_f, ar);
                    AssertNotReached ();
                    break;
            }
        }
        Rep_ (const ConnectionOrientedStreamSocket::Ptr& sd, const OpenSSL::ServerContext::Options& o)
            : Rep_{sd, OpenSSL::ServerContext::New (o)}
        {
        }
        Rep_ (const ConnectionOrientedStreamSocket::Ptr& sd, const OpenSSL::ServerContext::Ptr& context)
            : fSocket_{sd}
            , fContext_{context}
            , fSSLConnection_{::SSL_new (context->Get_SSL_CTX ())}
        {
            RequireNotNull (context);
            SetSocket_ (fSSLConnection_.get (), sd);
            switch (int ar =
                        SSLInterruptibly_ (fSSLConnection_.get (), SO_RCVTIMEO, [this] () { return ::SSL_accept (fSSLConnection_.get ()); })) {
                case 1:
                    break; // all is well
                case 2:
                    OpenSSL::Exception::ThrowLastError ();
                default:
                    if (ar < 0) {
                        OpenSSL::Exception::ThrowLastError ();
                    }
                    DbgTrace ("ar={}"_f, ar);
                    AssertNotReached ();
                    break;
            }
        }
        ~Rep_ ()
        {
            // Tell the peer, if that takes no waiting, that this end is done (close_notify) - so it reads the end of the stream, not
            // a truncated one. A destructor neither blocks on the network nor throws: where the socket has no room, or the
            // connection is gone, the peer sees the socket close instead. It sends nothing once the socket has been closed (by its
            // owner, while this stream lives on): the descriptor SSL holds may by then be another connection's, and close_notify would
            // go to that connection's peer.
            if (fSSLConnection_ and (fSocket_ == nullptr or fSocket_.IsOpen ()) and
                (::SSL_get_shutdown (fSSLConnection_.get ()) & SSL_SENT_SHUTDOWN) == 0) {
                try {
                    (void)SSLWithoutWaiting_ (fSSLConnection_.get (), [this] () { return SendCloseNotify_ (); });
                }
                catch (...) {
                    // making the socket non-blocking failed (the socket was closed, say): nothing more to try
                }
                ::ERR_clear_error ();
            }
        }

        // Streams::InputOutputStream::IRep overrides
        virtual bool IsSeekable () const override
        {
            return false;
        }
        virtual void CloseWrite () override
        {
            if (IsOpenWrite ()) {
                // closed for writing however sending close_notify ends (an abort or timeout included), as FileOutputStream::CloseWrite is
                [[maybe_unused]] auto&& cleanup = Execution::Finally ([this] () noexcept {
                    ::ERR_clear_error (); // a failed close_notify leaves its error in this thread's queue
                    fOpenForWrite_ = false;
                    if (not fOpenForRead_) {
                        fSSLConnection_ = nullptr;
                    }
                });
                if ((::SSL_get_shutdown (fSSLConnection_.get ()) & SSL_SENT_SHUTDOWN) == 0) {
                    // One close_notify is enough: the peer's is not waited for. A peer that has gone (a reset connection, a broken
                    // pipe) fails the send, which is not an error in closing - nothing is left to tell it. Waiting for room to send
                    // can be ended by an abort, or by the socket's send timeout (errc::timed_out), and those do throw.
                    (void)SSLInterruptibly_ (fSSLConnection_.get (), SO_SNDTIMEO, [this] () { return SendCloseNotify_ (); });
                }
            }
            Ensure (not IsOpenWrite ());
        }
        virtual bool IsOpenWrite () const override
        {
            return fOpenForWrite_;
        }
        virtual void CloseRead () override
        {
            if (fOpenForRead_) {
                // TLS has no half-close of the read side: SSL_shutdown sends close_notify, which ends the WRITE direction, so it
                // waits for CloseWrite (or the destructor)
                fOpenForRead_ = false;
                if (not fOpenForWrite_) {
                    fSSLConnection_ = nullptr;
                }
            }
            Ensure (not IsOpenRead ());
        }
        virtual bool IsOpenRead () const override
        {
            return fOpenForRead_;
        }
        virtual SeekOffsetType GetReadOffset () const override
        {
            Require (IsOpenRead ());
            return fReadSeekOffset_;
        }
        virtual optional<size_t> AvailableToRead () override
        {
            Require (IsOpenRead ());
            ::SSL* ssl = fSSLConnection_.get ();
            // what OpenSSL holds decrypted already: a Read of it reads no socket
            if (int pending = ::SSL_pending (ssl); pending > 0) {
                return pending;
            }
            if ((::SSL_get_shutdown (ssl) & SSL_RECEIVED_SHUTDOWN) != 0) {
                return 0; // the peer's close_notify has come: the end of the stream
            }
            // Else what has come to the socket, which OpenSSL must read to know whether it holds data, the peer's close_notify or
            // neither (nothing till a whole TLS record has come). SSL_peek consumes nothing of the data.
            byte          ignored{};
            optional<int> r = SSLWithoutWaiting_ (ssl, [&] () { return ::SSL_peek (ssl, &ignored, 1); });
            if (not r) {
                return nullopt;
            }
            if (*r > 0) {
                return static_cast<size_t> (::SSL_pending (ssl));
            }
            if (*r == 0) {
                return 0; // as for Read: the end of the stream
            }
            OpenSSL::Exception::ThrowLastError ();
        }
        virtual optional<SeekOffsetType> RemainingLength () override
        {
            Require (IsOpenRead ());
            return nullopt; // maybe in some cases we can answer this like closed, but not generally
        }
        virtual bool EndedCleanly () const override
        {
            Require (IsOpenRead ());
            return (::SSL_get_shutdown (fSSLConnection_.get ()) & SSL_RECEIVED_SHUTDOWN) != 0; // the peer's close_notify has come
        }
        virtual Common::StdCompat::expected<span<byte>, Streams::EWouldBlock> Read (span<byte> intoBuffer, NoDataAvailableHandling blockFlag) override
        {
            // SSL_read returns 0 at the end of the stream - the peer's close_notify, or a connection it dropped without one, which
            // OpenSSL 3 reports as an error but which ends the stream here too (EndedCleanly () tells the two apart) - and Read
            // returns it again each time asked; and fewer bytes than asked for whenever it has no more yet: both as Read's contract
            // says. Below 0 is an error.
            Require (IsOpenRead ());
            optional<span<byte>> result;
            switch (blockFlag) {
                case NoDataAvailableHandling::eBlockIfNoDataAvailable: {
                    auto r = SSLInterruptibly_ (fSSLConnection_.get (), SO_RCVTIMEO, [&] () {
                        return ::SSL_read (fSSLConnection_.get (), intoBuffer.data (), static_cast<int> (intoBuffer.size ()));
                    });
                    if (r > 0) {
                        result = intoBuffer.subspan (0, r);
                    }
                    else if (r == 0) {
                        ::ERR_clear_error (); // a dropped connection leaves OpenSSL's "unexpected EOF" error in this thread's queue
                        result = span<byte>{};
                    }
                    else {
                        OpenSSL::Exception::ThrowLastError ();
                    }
                } break;
                case NoDataAvailableHandling::eDontBlock: {
                    auto read = [&] () {
                        return ::SSL_read (fSSLConnection_.get (), intoBuffer.data (), static_cast<int> (intoBuffer.size ()));
                    };
                    // what OpenSSL holds decrypted already (reading no socket), else what a read of the socket gets without waiting -
                    // nothing till a whole TLS record has come
                    optional<int> r = ::SSL_pending (fSSLConnection_.get ()) > 0 ? read () : SSLWithoutWaiting_ (fSSLConnection_.get (), read);
                    if (not r) {
                        return Common::StdCompat::unexpected<Streams::EWouldBlock>{Streams::EWouldBlock::kThe}; // nothing available without blocking (@see InputStream::IRep::Read)
                    }
                    if (*r > 0) {
                        result = intoBuffer.subspan (0, *r);
                    }
                    else if (*r == 0) {
                        ::ERR_clear_error (); // a dropped connection leaves OpenSSL's "unexpected EOF" error in this thread's queue
                        result = span<byte>{};
                    }
                    else {
                        OpenSSL::Exception::ThrowLastError ();
                    }
                } break;
                default:
                    RequireNotReached ();
            }
            Assert (result);
            fReadSeekOffset_ += result->size ();
            return *result;
        }
        virtual SeekOffsetType GetWriteOffset () const override
        {
            RequireNotReached (); // not seekable
            Require (IsOpenWrite ());
            return 0;
        }
        virtual SeekOffsetType SeekWrite (Whence /*whence*/, SignedSeekOffsetType /*offset*/) override
        {
            RequireNotReached (); // not seekable
            Require (IsOpenWrite ());
            return 0;
        }
        virtual void Write (span<const byte> elts) override
        {
            Require (IsOpenWrite ());
            int r = SSLInterruptibly_ (fSSLConnection_.get (), SO_SNDTIMEO,
                                       [&] () { return ::SSL_write (fSSLConnection_.get (), elts.data (), static_cast<int> (elts.size ())); });
            if (r != static_cast<int> (elts.size ())) {
                // https://linux.die.net/man/3/ssl_write appears to indicate anything other than full write success is an error
                // and probably unrecoverable (unlike socket writes which can write incompletely).
                OpenSSL::Exception::ThrowLastError ();
            }
        }
        virtual void Flush () override
        {
            Require (IsOpenWrite ());
            // OpenSSL has no flush API, so write must do the trick...
        }

        // OpenSSL::SocketStream::IRep overrides
        virtual ::SSL* Get_SSL () const override
        {
            return fSSLConnection_.get ();
        }

    private:
        /*
         *  Sends close_notify, and returns what SSL_shutdown does once it has: 1 - or <= 0 where it could not (the connection is
         *  gone, or it must wait). SSL_shutdown returns 0 when it has sent close_notify but the peer's has not come, which
         *  OpenSSL says not to pass to SSL_get_error, as SSLInterruptibly_ and SSLWithoutWaiting_ do: that is success here.
         */
        int SendCloseNotify_ ()
        {
            int r = ::SSL_shutdown (fSSLConnection_.get ());
            return r == 0 ? 1 : r;
        }
    };
}

/*
 ********************************************************************************
 ************** Cryptography::Providers::OpenSSL::SocketStream ******************
 ********************************************************************************
 */

auto Cryptography::Providers::OpenSSL::SocketStream::New (LibRepType&& r) -> Ptr
{
    return Ptr{MakeSharedPtr<Rep_> (move (r))};
}
auto Cryptography::Providers::OpenSSL::SocketStream::New (const ConnectionOrientedStreamSocket::Ptr& sd, const ClientContext::Options& o) -> Ptr
{
    return Ptr{MakeSharedPtr<Rep_> (sd, o)};
}
auto Cryptography::Providers::OpenSSL::SocketStream::New (const ConnectionOrientedStreamSocket::Ptr& sd, const ServerContext::Options& o) -> Ptr
{
    return Ptr{MakeSharedPtr<Rep_> (sd, o)};
}
auto Cryptography::Providers::OpenSSL::SocketStream::New (const ConnectionOrientedStreamSocket::Ptr& sd, const ServerContext::Ptr& context) -> Ptr
{
    return Ptr{MakeSharedPtr<Rep_> (sd, context)};
}
#endif