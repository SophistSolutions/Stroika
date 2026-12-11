/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#ifndef _Stroika_Foundation_IO_Network_InterfaceIndex_h_
#define _Stroika_Foundation_IO_Network_InterfaceIndex_h_ 1

#include "Stroika/Foundation/StroikaPreComp.h"

#include <compare>

#include "Stroika/Foundation/Common/Common.h"

/**
 *  \file
 *
 *  \note Code-Status:  <a href="Code-Status.md#Beta">Beta</a>
 */

namespace Stroika::Foundation::Characters {
    class String;
}

namespace Stroika::Foundation::IO::Network {

    /**
     *  \brief The operating system's number for a network interface (Interface::fIndex) - how IPv6 names an interface (in its
     *         multicast APIs, and in a link-local address's scope), and how the OS says where a datagram arrived. Called its
     *         index, but NOT its position in the list SystemInterfacesMgr::GetAll () returns.
     *
     *  Seldom the right thing to use directly - avoid it where you can. A program needs an interface's index mostly to send or
     *  receive over one particular network interface (rare), and even then it can pass the Interface itself, where an API
     *  takes one (ConnectionlessSocket's multicast calls do): more reliable, as the API maps it to its index at the call
     *  (@see the RACE note below).
     *
     *  Made only explicitly, from the number - InterfaceIndex{3} - so no other number (a count, a position, a port) passes for
     *  one by accident; GetNumber () gives the number back, for the OS's own calls.
     *
     *  The OS numbers its interfaces from 1: its calls take 0 to mean none, or any. So where there may be no interface, or any
     *  will do, Stroika takes an optional<InterfaceIndex> without a value (or, for a socket, an address: V4::kAddrAny).
     *
     *  \note RACE: an index looks like a lasting identity, but is not one - and unlike an address or a name changing, which
     *        is expected (other programs add and remove interfaces), this is easy to miss. An index names an interface only
     *        while that interface exists: no OS promises not to reuse it, so once an interface goes away, its index may be
     *        given to a DIFFERENT interface, and code still holding it silently acts on the wrong one. And an interface that
     *        goes away and comes back (an adapter disabled and re-enabled, a VPN reconnecting, a USB adapter replugged) may
     *        come back with a different index; none survives a reboot.
     *
     *        So rather than keep an index, pass the Interface itself where an API takes one (as ConnectionlessSocket's
     *        multicast calls do), which looks its index up - by Interface::fInterfaceID - at the call; else re-read the
     *        interface (SystemInterfacesMgr::GetById) just before using its index. In particular, to undo what was done by
     *        index (leave a multicast group, say), look the index up again rather than reuse the one it was done with - unless
     *        the interface is gone, when that one is all there is (Linux keeps a socket's membership of an interface that is
     *        gone: @see ConnectionlessSocket::Ptr::LeaveMulticastGroup). And redo whatever was done by index when the
     *        interfaces change (LinkMonitor) - a socket keeps the multicast interface it was given, say. For a longer-lasting
     *        name, use Interface::fInterfaceID.
     */
    class InterfaceIndex {
    public:
        /**
         *  \brief The interface the OS numbers so (POSIX: if_nametoindex (); Windows: IP_ADAPTER_ADDRESSES::IfIndex, say)
         */
        constexpr explicit InterfaceIndex (unsigned int number) noexcept;

    public:
        /**
         *  \brief The number, as the OS's calls take it (ipv6_mreq::ipv6mr_interface, sockaddr_in6::sin6_scope_id, if_indextoname ...)
         */
        constexpr unsigned int GetNumber () const noexcept;

    public:
        constexpr bool            operator== (const InterfaceIndex& rhs) const  = default;
        constexpr strong_ordering operator<=> (const InterfaceIndex& rhs) const = default;

    public:
        /**
         *  The number, in decimal.
         *
         *  @see Characters::ToString ()
         */
        nonvirtual Characters::String ToString () const;

    private:
        unsigned int fNumber_;
    };

}

/*
 ********************************************************************************
 ***************************** Implementation Details ***************************
 ********************************************************************************
 */
#include "InterfaceIndex.inl"

#endif /*_Stroika_Foundation_IO_Network_InterfaceIndex_h_*/
