/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#ifndef _Stroika_Foundation_IO_Network_Socket_Private_h_
#define _Stroika_Foundation_IO_Network_Socket_Private_h_ 1

#include "Stroika/Foundation/StroikaPreComp.h"

// ONLY INCLUDED BY Network-Socket CPP implementation code. Do not include directly

#include <cstdlib>
#include <sys/types.h>

#if qStroika_Platform_POSIX
#include <netdb.h>
#include <poll.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <unistd.h>
#elif qStroika_Platform_Windows
#include <winsock2.h>

#include <io.h>
#include <ws2tcpip.h>

#include <Mstcpip.h>
#endif
#if qStroika_Platform_Linux
#include <netinet/in.h>
#include <netinet/tcp.h>
#endif

#include "Stroika/Foundation/Debug/AssertExternallySynchronizedChecker.h"
#include "Stroika/Foundation/Debug/Trace.h"
#include "Stroika/Foundation/Execution/OperationNotSupportedException.h"
#include "Stroika/Foundation/Execution/Thread.h"
#include "Stroika/Foundation/Execution/WaitForIOReady.h"
#if qStroika_Platform_Windows
#include "Stroika/Foundation/Execution/Platform/Windows/Exception.h"
#include "Stroika/Foundation/IO/Network/Platform/Windows/WinSock.h"
#endif

#include "Stroika/Foundation/IO/Network/Socket.h"

/*
 ********************************************************************************
 ***************************** Implementation Details ***************************
 ********************************************************************************
 */
namespace Stroika::Foundation::IO::Network {

    namespace Private_ {
        using namespace Stroika::Foundation;
        using namespace Stroika::Foundation::Characters;
        using namespace Stroika::Foundation::Execution;
        using namespace Stroika::Foundation::Memory;
        using namespace Stroika::Foundation::IO;
        using namespace Stroika::Foundation::IO::Network;

        using Debug::AssertExternallySynchronizedChecker;

#if qStroika_Platform_POSIX
        /*
         *  Internally we use this -1 value to mean invalid socket, but keep that a private implementation
         *  detail, since I'm not sure it will be good for all socket implementations?
         */
        constexpr Socket::PlatformNativeHandle kINVALID_NATIVE_HANDLE_ = -1; // right value??
#elif qStroika_Platform_Windows
        constexpr Socket::PlatformNativeHandle kINVALID_NATIVE_HANDLE_ = INVALID_SOCKET;
#endif

        template <typename T>
        void BreakWriteIntoParts_ (span<const T> data, size_t maxSendAtATime, const function<size_t (span<const T>)>& writeFunc)
        {
#if USE_NOISY_TRACE_IN_THIS_MODULE_
            Debug::TraceContextBumper ctx{
                Stroika_Foundation_Debug_OptionalizeTraceArgs ("IO::Network::Private_::BreakWriteIntoParts_", "n={}"_f, data.size ())};
#endif
            ptrdiff_t amountToSend          = data.size ();
            ptrdiff_t amountRemainingToSend = amountToSend;
            const T*  remainingSendFrom     = data.data ();
            while (amountRemainingToSend > 0) {
                size_t amountToSendThisIteration = min<size_t> (maxSendAtATime, amountRemainingToSend);
                size_t amountSent                = writeFunc (span{remainingSendFrom, amountToSendThisIteration});
                Assert (amountSent <= amountToSendThisIteration);
                Assert (static_cast<size_t> (amountRemainingToSend) >= amountSent);
                amountRemainingToSend -= amountSent;
                remainingSendFrom += amountSent;
#if USE_NOISY_TRACE_IN_THIS_MODULE_
                if (amountSent < amountToSendThisIteration) {
                    DbgTrace (
                        L"write broken into parts - amountSent=%lld out of amountToSendThisIteration=%lld, amountRemainingToSend=%lld",
                        static_cast<long long> (amountSent), static_cast<long long> (amountToSendThisIteration),
                        static_cast<long long> (amountRemainingToSend));
                }
#endif
            }
        }

#if qStroika_Platform_POSIX
        /*
         *  Runs io - a call on socket sd that never blocks: it passes MSG_DONTWAIT, or sd is non-blocking - till it does not fail
         *  with EAGAIN (would block), waiting between tries for sd to be ready (waitFor). A blocking call sees a thread abort only
         *  if the abort's signal comes while it is blocked: one that came just before is not seen till the call returns, if it ever
         *  does (#1195). WaitForIOReady sees an abort however it is timed.
         *
         *  getTimeoutAt () - called once, only if io would block - says when to stop waiting: past it, errc::timed_out.
         *
         *  Returns what io returned: never negative.
         */
        template <invocable IO, invocable GET_TIMEOUT_AT>
        auto IOInterruptibly_ (int sd, Execution::WaitForIOReady<>::TypeOfMonitor waitFor, GET_TIMEOUT_AT&& getTimeoutAt, IO&& io)
            -> invoke_result_t<IO>
        {
            Execution::Thread::CheckForInterruption (); // here too, as io may never have to wait
            optional<Time::TimePointSeconds> timeoutAt;
            while (true) {
                auto n = io ();
                if (n >= 0) {
                    return n;
                }
                if (errno == EINTR) {
                    Execution::Thread::CheckForInterruption ();
                    continue;
                }
                if (errno != EAGAIN and errno != EWOULDBLOCK) {
                    Execution::ThrowPOSIXErrNo ();
                }
                if (not timeoutAt) {
                    timeoutAt = getTimeoutAt ();
                }
                if (Time::GetTickCount () >= *timeoutAt) {
                    Execution::ThrowError (errc::timed_out);
                }
                (void)Execution::WaitForIOReady{sd, {waitFor}}.WaitQuietlyUntil (*timeoutAt);
            }
        }
#elif qStroika_Platform_Windows
        /*
         *  Waits until socket sd is ready for io (waitFor: eRead before a recv or an accept, eWrite before a send), then runs io -
         *  a Winsock call on sd - and returns what it returned. If io fails (returns SOCKET_ERROR), throws the Winsock error. If
         *  sd is still not ready at timeoutAt, throws errc::timed_out.
         *
         *  Why wait first, rather than just make the call: on Windows, aborting a thread (Thread::Abort ()) does not end a
         *  Winsock call it is blocked in (#1096) - the thread stays blocked till data, room or a connection comes. A wait in
         *  WaitForIOReady does end on an abort, whenever the abort comes - before the wait starts, or during it. And once sd is
         *  ready, io returns without waiting, but for the case below.
         *
         *  The POSIX code (IOInterruptibly_) instead makes the call itself non-blocking, and waits only if it would block. Windows
         *  has no per-call way to do that (POSIX's MSG_DONTWAIT), and making the whole socket non-blocking for the call would
         *  race with a call on another thread - a Read and a Write may run at once. So here a send bigger than the room left in
         *  the socket's buffer can still block, part way through.
         */
        template <invocable IO>
        auto IOWhenReady_ (SOCKET sd, Execution::WaitForIOReady<>::TypeOfMonitor waitFor, Time::TimePointSeconds timeoutAt, IO&& io)
            -> invoke_result_t<IO>
        {
            Execution::WaitForIOReady ready{sd, {waitFor}};
            while (ready.WaitQuietlyUntil (timeoutAt).empty ()) {
                if (Time::GetTickCount () >= timeoutAt) {
                    Execution::ThrowError (errc::timed_out);
                }
            }
            return ThrowWSASystemErrorIfSOCKET_ERROR (io ());
        }
#endif

        // The part of every socket rep that owns its native socket (fSD_), implementing the _IRep calls that do not depend on
        // the kind of socket. Each socket's Rep_ (ConnectionOrientedStreamSocket, ConnectionOrientedMasterSocket,
        // ConnectionlessSocket) derives from it, BASE_REP being that socket's _IRep.
        template <typename BASE_REP>
        struct NativeSocketRep_ : public BASE_REP {
            Socket::PlatformNativeHandle fSD_;
            NativeSocketRep_ (Socket::PlatformNativeHandle sd)
                : fSD_{sd}
            {
            }
            ~NativeSocketRep_ ()
            {
                if (fSD_ != kINVALID_NATIVE_HANDLE_) {
                    Close ();
                }
            }
            virtual Socket::PlatformNativeHandle Detach () override
            {
                Debug::AssertExternallySynchronizedChecker::WriteContext declareContext{fThisAssertExternallySynchronized};
                Socket::PlatformNativeHandle                             h = fSD_;
                fSD_                                                       = kINVALID_NATIVE_HANDLE_;
                return h;
            }
            virtual void Shutdown (Socket::ShutdownTarget shutdownTarget) override
            {
                Debug::AssertExternallySynchronizedChecker::WriteContext declareContext{fThisAssertExternallySynchronized};
                if (fSD_ != kINVALID_NATIVE_HANDLE_) {
                    // Intentionally ignore shutdown results because in most cases there is nothing todo (maybe in some cases we should log?)
                    switch (shutdownTarget) {
                        case Socket::ShutdownTarget::eReads:
#if qStroika_Platform_POSIX
                            ::shutdown (fSD_, SHUT_RD);
#elif qStroika_Platform_Windows
                            ::shutdown (fSD_, SD_RECEIVE);
#endif
                            break;
                        case Socket::ShutdownTarget::eWrites:
// I believe this triggers TCP FIN
#if qStroika_Platform_POSIX
                            ::shutdown (fSD_, SHUT_WR);
#elif qStroika_Platform_Windows
                            ::shutdown (fSD_, SD_SEND);
#endif
                            break;
                        case Socket::ShutdownTarget::eBoth:
#if qStroika_Platform_POSIX
                            ::shutdown (fSD_, SHUT_RDWR);
#elif qStroika_Platform_Windows
                            ::shutdown (fSD_, SD_BOTH);
#endif
                            break;
                        default:
                            RequireNotReached ();
                    }
                }
            }
            virtual void Close () override
            {
                Debug::AssertExternallySynchronizedChecker::WriteContext declareContext{fThisAssertExternallySynchronized};
                if (fSD_ != kINVALID_NATIVE_HANDLE_) {
                    // A failure that means a bug is asserted; any other is ignored - never retried, since the number may already
                    // be another socket's
#if qStroika_Platform_POSIX
                    if (::close (fSD_) != 0) {
                        // EBADF: not ours to close (closed twice?) - a bug. EINTR: a signal (a thread abort, say) came during a
                        // lingering close (SO_LINGER) - Linux and macOS release it anyway, as POSIX 2024 requires
                        Assert (errno != EBADF);
                    }
#elif qStroika_Platform_Windows
                    if (::closesocket (fSD_) == SOCKET_ERROR) {
                        // WSAENOTSOCK: not ours to close (closed twice?) - a bug. WSAEWOULDBLOCK: a non-blocking socket lingering,
                        // left open - these sockets block, so also a bug. Others (WSAENETDOWN: the network subsystem failed)
                        // leave nothing to do
                        [[maybe_unused]] int e = ::WSAGetLastError ();
                        Assert (e != WSAENOTSOCK and e != WSAEWOULDBLOCK);
                    }
#else
                    AssertNotImplemented ();
#endif
                    fSD_ = kINVALID_NATIVE_HANDLE_;
                }
            }
            virtual optional<IO::Network::SocketAddress> GetLocalAddress () const override
            {
                Debug::AssertExternallySynchronizedChecker::ReadContext declareContext{fThisAssertExternallySynchronized};
                struct sockaddr_storage                                 radr;
                socklen_t                                               len = sizeof (radr);
                if (::getsockname (fSD_, reinterpret_cast<struct sockaddr*> (&radr), &len) == 0) {
                    IO::Network::SocketAddress sa{radr};
                    return sa;
                }
                return nullopt;
            }
            virtual SocketAddress::FamilyType GetAddressFamily () const override
            {
                Debug::AssertExternallySynchronizedChecker::ReadContext declareContext{fThisAssertExternallySynchronized};
#if defined(SO_DOMAIN)
                return static_cast<SocketAddress::FamilyType> (getsockopt<int> (SOL_SOCKET, SO_DOMAIN)); // an int, per socket(7)
#elif qStroika_Platform_Windows
                // getsockname cannot stand in here: Windows fails it (WSAEINVAL) on a socket not yet bound
                WSAPROTOCOL_INFOW info{};
                socklen_t         infoLen = sizeof (info);
                getsockopt (SOL_SOCKET, SO_PROTOCOL_INFOW, &info, &infoLen);
                return static_cast<SocketAddress::FamilyType> (info.iAddressFamily);
#else
                // No SO_DOMAIN (macOS, as of macOS 26): getsockname reports the family. POSIX leaves its result unspecified for
                // a socket not yet bound, but macOS fills in the family then too.
                sockaddr_storage radr{};
                socklen_t        len = sizeof (radr);
                ThrowPOSIXErrNoIfNegative (::getsockname (fSD_, reinterpret_cast<sockaddr*> (&radr), &len));
                return static_cast<SocketAddress::FamilyType> (radr.ss_family);
#endif
            }
            virtual Socket::PlatformNativeHandle GetNativeSocket () const override
            {
                Debug::AssertExternallySynchronizedChecker::ReadContext declareContext{fThisAssertExternallySynchronized};
                return fSD_;
            }
            virtual void getsockopt (int level, int optname, void* optval, socklen_t* optvallen) const override
            {
                Debug::AssertExternallySynchronizedChecker::ReadContext declareContext{fThisAssertExternallySynchronized};
                // According to http://linux.die.net/man/2/getsockopt cannot return EINTR, so no need to retry
                RequireNotNull (optval);
#if qStroika_Platform_POSIX
                ThrowPOSIXErrNoIfNegative (::getsockopt (fSD_, level, optname, reinterpret_cast<char*> (optval), optvallen));
#elif qStroika_Platform_Windows
                ThrowWSASystemErrorIfSOCKET_ERROR (::getsockopt (fSD_, level, optname, reinterpret_cast<char*> (optval), optvallen));
#else
                AssertNotImplemented ();
#endif
            }
            template <typename RESULT_TYPE>
            inline RESULT_TYPE getsockopt (int level, int optname) const
            {
                Debug::AssertExternallySynchronizedChecker::ReadContext declareContext{fThisAssertExternallySynchronized};
                RESULT_TYPE                                             r{};
                socklen_t                                               roptlen = sizeof (r);
                this->getsockopt (level, optname, &r, &roptlen);
                return r;
            }
            virtual void setsockopt (int level, int optname, const void* optval, socklen_t optvallen) override
            {
                Debug::AssertExternallySynchronizedChecker::WriteContext declareContext{fThisAssertExternallySynchronized};
                // According to http://linux.die.net/man/2/setsockopt cannot return EINTR, so no need to retry
                RequireNotNull (optval);
#if qStroika_Platform_POSIX
                ThrowPOSIXErrNoIfNegative (::setsockopt (fSD_, level, optname, optval, optvallen));
#elif qStroika_Platform_Windows
                ThrowWSASystemErrorIfSOCKET_ERROR (::setsockopt (fSD_, level, optname, reinterpret_cast<const char*> (optval), optvallen));
#else
                AssertNotImplemented ();
#endif
            }
            template <typename ARG_TYPE>
            inline void setsockopt (int level, int optname, ARG_TYPE arg)
            {
                socklen_t optvallen = sizeof (arg);
                this->setsockopt (level, optname, &arg, optvallen);
            }
            // The time at which a call that waits (IOInterruptibly_ on POSIX, IOWhenReady_ on Windows) gives up, as a blocking call
            // would: once the socket's own timeout for that call has passed. optName says which: SO_RCVTIMEO for a read, SO_SNDTIMEO
            // for a write; a timeout of zero means none (kInfinity). The call then fails with errc::timed_out on every platform, as
            // Windows' own blocking calls do (WSAETIMEDOUT).
            nonvirtual Time::TimePointSeconds IOTimeoutAt_ (int optName) const
            {
#if qStroika_Platform_POSIX
                timeval tv = getsockopt<timeval> (SOL_SOCKET, optName);
                if (tv.tv_sec == 0 and tv.tv_usec == 0) {
                    return Time::TimePointSeconds{Time::kInfinity};
                }
                return Time::GetTickCount () + Time::DurationSeconds{static_cast<double> (tv.tv_sec) + static_cast<double> (tv.tv_usec) / 1e6};
#elif qStroika_Platform_Windows
                DWORD ms = getsockopt<DWORD> (SOL_SOCKET, optName); // Windows' is a DWORD of milliseconds, not a timeval
                if (ms == 0) {
                    return Time::TimePointSeconds{Time::kInfinity};
                }
                return Time::GetTickCount () + Time::DurationSeconds{static_cast<double> (ms) / 1e3};
#endif
            }
            // last: @see qCompilerAndStdLib_NO_UNIQUE_ADDR_REALLYREALLY_Buggy
            Stroika_ATTRIBUTE_NO_UNIQUE_ADDRESS Debug::AssertExternallySynchronizedChecker fThisAssertExternallySynchronized;
        };
    }

}

#endif /*_Stroika_Foundation_IO_Network_Socket_Private_h_*/
