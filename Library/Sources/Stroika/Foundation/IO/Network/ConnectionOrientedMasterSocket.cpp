/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#include "Stroika/Foundation/StroikaPreComp.h"

#if qStroika_Platform_POSIX
#include <fcntl.h>
#endif

#include "Stroika/Foundation/Characters/ToString.h"
#include "Stroika/Foundation/Execution/Finally.h"
#include "Stroika/Foundation/Memory/BlockAllocated.h"

#include "Stroika/Foundation/IO/Network/Socket-Private_.h"

#include "Stroika/Foundation/IO/Network/ConnectionOrientedMasterSocket.h"

// Comment this in to turn on aggressive noisy DbgTrace in this module
//#define   USE_NOISY_TRACE_IN_THIS_MODULE_       1

using namespace Stroika::Foundation;
using namespace Stroika::Foundation::Characters;
using namespace Stroika::Foundation::Execution;
using namespace Stroika::Foundation::Memory;
using namespace Stroika::Foundation::IO;
using namespace Stroika::Foundation::IO::Network;

using namespace Stroika::Foundation::IO::Network::Private_;

namespace {
    struct Rep_ final : NativeSocketRep_<ConnectionOrientedMasterSocket::_IRep> {
        using inherited = NativeSocketRep_<ConnectionOrientedMasterSocket::_IRep>;
        Rep_ (Socket::PlatformNativeHandle sd)
            : inherited{sd}
        {
        }
        virtual void Listen (unsigned int backlog) override
        {
            Debug::TraceContextBumper                         ctx{"IO::Network::Socket::Listen", "backlog={}"_f, backlog};
            AssertExternallySynchronizedChecker::WriteContext declareContext{fThisAssertExternallySynchronized};
#if qStroika_Platform_POSIX
            Handle_ErrNoResultInterruption ([this, &backlog] () -> int { return ::listen (fSD_, backlog); });
#elif qStroika_Platform_Windows
            ThrowWSASystemErrorIfSOCKET_ERROR (::listen (fSD_, backlog));
#else
            AssertNotImplemented ();
#endif
        }
        virtual ConnectionOrientedStreamSocket::Ptr Accept () override
        {
            AssertExternallySynchronizedChecker::WriteContext declareContext{fThisAssertExternallySynchronized};
            sockaddr_storage                                  peer{};
            socklen_t                                         sz = sizeof (peer);
#if qStroika_Platform_POSIX
            // non-blocking for the call, so it waits for a connection in IOInterruptibly_, which sees an abort however it is timed: a
            // blocking accept sees one only if the abort's signal comes while it is blocked (#1195)
            int savedFlags = ThrowPOSIXErrNoIfNegative (::fcntl (fSD_, F_GETFL));
            ThrowPOSIXErrNoIfNegative (::fcntl (fSD_, F_SETFL, savedFlags | O_NONBLOCK));
            [[maybe_unused]] auto&& cleanup = Finally ([this, savedFlags] () noexcept {
                if (::fcntl (fSD_, F_SETFL, savedFlags) < 0) {
                    AssertNotReached (); // cannot throw here
                }
            });

            ConnectionOrientedStreamSocket::Ptr result = ConnectionOrientedStreamSocket::Attach (IOInterruptibly_ (
                fSD_, Execution::WaitForIOReady<>::TypeOfMonitor::eRead, [] () { return Time::TimePointSeconds{Time::kInfinity}; },
                [&] () { return ::accept (fSD_, reinterpret_cast<sockaddr*> (&peer), &sz); }));
#if not qStroika_Platform_Linux
            // BSD's accept - so macOS's - gives the new socket the listener's O_NONBLOCK; Linux's does not (accept(2), NOTES). It
            // blocks, as any other
            int flags = ThrowPOSIXErrNoIfNegative (::fcntl (result.GetNativeSocket (), F_GETFL));
            ThrowPOSIXErrNoIfNegative (::fcntl (result.GetNativeSocket (), F_SETFL, flags & ~O_NONBLOCK));
#endif
            return result;
#elif qStroika_Platform_Windows
            return ConnectionOrientedStreamSocket::Attach (
                IOWhenReady_ (fSD_, Execution::WaitForIOReady<>::TypeOfMonitor::eRead, Time::TimePointSeconds{Time::kInfinity},
                              [&] () { return ::accept (fSD_, reinterpret_cast<sockaddr*> (&peer), &sz); }));
#else
            AssertNotImplemented ();
#endif
        }
    };
}

/*
 ********************************************************************************
 ************************ ConnectionOrientedMasterSocket ************************
 ********************************************************************************
 */

ConnectionOrientedMasterSocket::Ptr ConnectionOrientedMasterSocket::New (SocketAddress::FamilyType family, Type socketKind, const optional<IPPROTO>& protocol)
{
    return Ptr{Memory::MakeSharedPtr<Rep_> (_Protected::mkLowLevelSocket_ (family, socketKind, protocol))};
}

ConnectionOrientedMasterSocket::Ptr ConnectionOrientedMasterSocket::Attach (PlatformNativeHandle sd)
{
    return Ptr{Memory::MakeSharedPtr<Rep_> (sd)};
}

/*
 ********************************************************************************
 ****************** ConnectionOrientedMasterSocket::Ptr ************************
 ********************************************************************************
 */

void ConnectionOrientedMasterSocket::Ptr::Bind (const SocketAddress& sockAddr, BindFlags bindFlags)
{
    // @see BindFlags for what each flag means, and these mappings
#if qStroika_Platform_Windows
    if (not bindFlags.fBindDespiteOldConnections) {
        ThrowError (errc::operation_not_supported, "Windows always binds despite old connections (BindFlags::fBindDespiteOldConnections)"sv);
    }
    setsockopt<int> (SOL_SOCKET, bindFlags.fShareWithCooperatingSockets ? SO_REUSEADDR : SO_EXCLUSIVEADDRUSE, 1);
#else
    if (bindFlags.fShareWithCooperatingSockets and not bindFlags.fBindDespiteOldConnections) {
        ThrowError (errc::operation_not_supported, "sharing (SO_REUSEPORT) also binds despite old connections (BindFlags::fBindDespiteOldConnections)"sv);
    }
    setsockopt<int> (SOL_SOCKET, SO_REUSEADDR, bindFlags.fBindDespiteOldConnections ? 1 : 0);
    if (bindFlags.fShareWithCooperatingSockets) {
        setsockopt<int> (SOL_SOCKET, SO_REUSEPORT, 1);
    }
#endif
    _Bind (sockAddr);
}
