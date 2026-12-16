/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#include "Stroika/Frameworks/StroikaPreComp.h"

#include <array>

#if qStroika_Platform_POSIX
#include <net/if.h>
#include <netinet/in.h>
#include <sys/socket.h>
#if qStroika_Platform_Linux
#include <linux/errqueue.h> // sock_extended_err: what an ICMP datagram socket's error queue holds
#endif
#elif qStroika_Platform_Windows
#include <WinSock2.h>

#include <WS2tcpip.h> // before Iphlpapi.h, so it declares netioapi.h's GetBestRoute2 (), if_indextoname (), IF_NAMESIZE

#include <Iphlpapi.h>

#include <IcmpAPI.h>
#endif

#include "Stroika/Foundation/Characters/StringBuilder.h"
#include "Stroika/Foundation/Characters/ToString.h"
#include "Stroika/Foundation/Containers/Collection.h"
#include "Stroika/Foundation/Execution/Finally.h"
#if qStroika_Platform_Windows
#include "Stroika/Foundation/Execution/Platform/Windows/WaitSupport.h"
#endif
#include "Stroika/Foundation/Execution/Sleep.h"
#include "Stroika/Foundation/Execution/Thread.h"
#include "Stroika/Foundation/Execution/Timeout.h"
#include "Stroika/Foundation/IO/Network/Interface.h"
#include "Stroika/Foundation/IO/Network/InternetProtocol/ICMP.h"
#include "Stroika/Foundation/IO/Network/InternetProtocol/IP.h"
#include "Stroika/Foundation/IO/Network/Socket.h"
#include "Stroika/Foundation/IO/Network/SocketAddress.h"
#include "Stroika/Foundation/Traversal/DiscreteRange.h"

#include "Ping.h"

using std::byte;

using namespace Stroika::Foundation;
using namespace Stroika::Foundation::Characters;
using namespace Stroika::Foundation::Containers;
using namespace Stroika::Foundation::Debug;
using namespace Stroika::Foundation::Execution;
using namespace Stroika::Foundation::Memory;
using namespace Stroika::Foundation::IO;
using namespace Stroika::Foundation::IO::Network;
using namespace Stroika::Foundation::IO::Network::InternetProtocol;

using namespace Stroika::Frameworks;
using namespace Stroika::Frameworks::NetworkMonitor;
using namespace Stroika::Frameworks::NetworkMonitor::Ping;

// Set to 1 to turn on aggressive noisy DbgTrace in this module
#define USE_NOISY_TRACE_IN_THIS_MODULE_ 0

#if defined(_MSC_VER)
#pragma comment(lib, "Iphlpapi.lib") // IcmpCreateFile (), IcmpSendEcho2Ex (), GetBestRoute2 (), if_indextoname () ...
#endif

/*
 ********************************************************************************
 ********************** NetworkMonitor::Ping::Options ***************************
 ********************************************************************************
 */

String Ping::Options::ToString () const
{
    StringBuilder sb;
    sb << "{"sv;
    sb << "maxHops: "sv << fMaxHops;
    sb << ", timeout: "sv << fTimeout;
    sb << ", packetPayloadSize: "sv << fPacketPayloadSize;
    if (fInterfaceIndex) {
        sb << ", interfaceIndex: "sv << *fInterfaceIndex;
    }
    if (fSourceAddress) {
        sb << ", sourceAddress: "sv << *fSourceAddress;
    }
    sb << "}"sv;
    return sb;
}

/*
 ********************************************************************************
 ********************** NetworkMonitor::Ping::Pinger::ResultType ****************
 ********************************************************************************
 */

String Pinger::ResultType::ToString () const
{
    StringBuilder sb;
    sb << "{"sv;
    sb << "pingTime: "sv << fPingTime;
    sb << ", hopCount: "sv << fHopCount;
    sb << "}"sv;
    return sb;
}

namespace {
    bool IsV6_ (const InternetAddress& a)
    {
        return a.GetAddressFamily () == InternetAddress::AddressFamily::V6;
    }

    // the size of the echo request header Pinger sends: IPv4's (V4::PacketHeader - ICMP's, and the first 4 bytes of its data), or
    // ICMPv6's
    size_t EchoHeaderSize_ (const InternetAddress& destination)
    {
        return IsV6_ (destination) ? sizeof (ICMP::V6::PacketHeader) : sizeof (ICMP::V4::PacketHeader);
    }

#if not qStroika_Platform_Windows
    /*
     *  The socket Pinger pings from: a raw one where this process may open one (root; Linux: CAP_NET_RAW too) - else an ICMP
     *  datagram socket, which sends only echo requests (as ping does), receives only ICMP messages, and needs no special rights:
     *  macOS opens one for anyone, Linux for a member of a group in net.ipv4.ping_group_range (icmp(7) - systemd's default, and
     *  Docker's, is every group).
     *
     *  macOS's datagram socket receives just as a raw one does (macOS 26.5). Linux's does not (Linux 7.0):
     *      o   It sends each echo request with its own id - its local "port" - in place of the one written in it, and receives
     *          only the answers to its own requests.
     *      o   An IPv4 message comes without its IP header - so its TTL comes as packet information (IP_RECVTTL), as an ICMPv6
     *          message's hop limit does.
     *      o   An ICMP error message answering a request (time exceeded, destination unreachable) never comes as a message: once
     *          asked (IP_RECVERR, IPV6_RECVERR - ip(7), ipv6(7)), Linux puts what it says on the socket's error queue, with the
     *          request it quotes as its data - and fails the socket's next read with the error it maps to (EHOSTUNREACH, say).
     */
    ConnectionlessSocket::Ptr NewSocket_ (bool v6)
    {
        // IPPROTO{}: glibc declares IPPROTO_ICMP and IPPROTO_ICMPV6 in different enums
        SocketAddress::FamilyType family   = v6 ? SocketAddress::INET6 : SocketAddress::INET;
        IPPROTO                   protocol = v6 ? IPPROTO{IPPROTO_ICMPV6} : IPPROTO{IPPROTO_ICMP};
        try {
            return ConnectionlessSocket::New (family, Socket::RAW, protocol);
        }
        catch (const system_error& e) {
            if (not Execution::IsA (e, errc::operation_not_permitted) and not Execution::IsA (e, errc::permission_denied)) {
                throw;
            }
            DbgTrace ("no rights to a raw socket ({}): pinging from an ICMP datagram socket"_f, current_exception ());
        }
        return ConnectionlessSocket::New (family, Socket::DGRAM, protocol);
    }

    // An echo request's id and sequence number - which its reply echoes, and an error message answering it quotes
    struct EchoRequestID_ {
        uint16_t fID{};
        uint16_t fSequenceNumber{};

        bool operator== (const EchoRequestID_&) const = default;

        String ToString () const
        {
            return "{{id: 0x{:x}, sequenceNumber: {}}}"_f(fID, fSequenceNumber);
        }
    };

    // An ICMP message a ping's socket received, as far as Pinger cares
    struct Received_ {
        enum Kind_ {
            eEchoReply,
            eTTLExpired,
            eDestinationUnreachable,
            eOther, // not an answer to any echo request - another host's echo request, or the one sent (pinging this host)
        };
        Kind_                    fKind{eOther};
        optional<EchoRequestID_> fRequest; // the echo request it answers - which a reply echoes, and an error message quotes
        uint8_t                  fCode{};
        optional<uint8_t>        fHopLimit; // what it arrived with - IPv4's TTL, IPv6's hop limit
        InternetAddress          fFrom;
    };

    // the length, in bytes, of the IPv4 header packet starts with (its ihl) - nullopt if packet is too short for that header,
    // or for an ICMP header after it
    optional<size_t> IPHeaderLengthBeforeICMP_ (span<const byte> packet)
    {
        if (packet.size () < sizeof (IP::V4::PacketHeader)) {
            return nullopt;
        }
        size_t length = reinterpret_cast<const IP::V4::PacketHeader*> (packet.data ())->ihl * 4;
        if (length < sizeof (IP::V4::PacketHeader) or packet.size () < length + ICMP::V4::ICMP_MIN) {
            return nullopt;
        }
        return length;
    }
    // The echo request an ICMP error message (time exceeded, destination unreachable) quotes: after its own 8-byte ICMP header
    // comes the request's IP header (with any options) and the first 8 bytes of its data - the request's ICMP header (RFC 792).
    // nullopt if the message is too short to quote it.
    optional<EchoRequestID_> QuotedRequestV4_ (span<const byte> icmpMessage)
    {
        span<const byte> quoted = icmpMessage.subspan (ICMP::V4::ICMP_MIN);
        if (optional<size_t> ipHeaderLength = IPHeaderLengthBeforeICMP_ (quoted)) {
            const ICMP::V4::PacketHeader* request = reinterpret_cast<const ICMP::V4::PacketHeader*> (quoted.data () + *ipHeaderLength);
            return EchoRequestID_{request->id, request->seq};
        }
        return nullopt;
    }
    // what an ICMP message (IPv4's) says, as far as Pinger cares: it came from from, with hopLimit - nullopt if too short for an
    // ICMP header
    optional<Received_> ReadV4Message_ (span<const byte> icmpMessage, const InternetAddress& from, optional<uint8_t> hopLimit)
    {
        if (icmpMessage.size () < ICMP::V4::ICMP_MIN) {
            return nullopt;
        }
        const ICMP::V4::PacketHeader* icmpHeader = reinterpret_cast<const ICMP::V4::PacketHeader*> (icmpMessage.data ());
        Received_                     result{.fCode = icmpHeader->code, .fHopLimit = hopLimit, .fFrom = from};
        switch (icmpHeader->type) {
            case ICMP::V4::ICMP_ECHO_REPLY:
                result.fKind    = Received_::eEchoReply;
                result.fRequest = EchoRequestID_{icmpHeader->id, icmpHeader->seq};
                break;
            case ICMP::V4::ICMP_TTL_EXPIRE:
                result.fKind    = Received_::eTTLExpired;
                result.fRequest = QuotedRequestV4_ (icmpMessage);
                break;
            case ICMP::V4::ICMP_DEST_UNREACH:
                result.fKind    = Received_::eDestinationUnreachable;
                result.fRequest = QuotedRequestV4_ (icmpMessage);
                break;
        }
        return result;
    }
    // what an IPv4 raw socket received: the packet, its IP header first - nullopt if too short for what its headers say
    optional<Received_> ReadV4Packet_ (span<const byte> packet)
    {
        optional<size_t> ipHeaderLength = IPHeaderLengthBeforeICMP_ (packet);
        if (not ipHeaderLength) {
            return nullopt;
        }
        const IP::V4::PacketHeader* ipHeader = reinterpret_cast<const IP::V4::PacketHeader*> (packet.data ());
        return ReadV4Message_ (packet.subspan (*ipHeaderLength), InternetAddress{ipHeader->saddr}, ipHeader->ttl);
    }
    // what an ICMPv6 message says, as far as Pinger cares: it came from from, with hopLimit (a socket receives the message alone,
    // with no IPv6 header before it - @see ICMP::V6). nullopt if too short for an ICMPv6 header.
    optional<Received_> ReadV6Message_ (span<const byte> icmpMessage, const InternetAddress& from, optional<uint8_t> hopLimit)
    {
        if (icmpMessage.size () < ICMP::V6::ICMP_MIN) {
            return nullopt;
        }
        const ICMP::V6::PacketHeader* icmpHeader = reinterpret_cast<const ICMP::V6::PacketHeader*> (icmpMessage.data ());
        Received_                     result{.fCode = icmpHeader->code, .fHopLimit = hopLimit, .fFrom = from};
        // An ICMPv6 error message quotes as much of the packet it answers as fits (RFC 4443, 3.1, 3.3): after its own 8-byte
        // header, the request's IPv6 header, then its ICMPv6 header
        auto quotedRequest = [&] () -> optional<EchoRequestID_> {
            constexpr size_t kQuotedICMPAt = ICMP::V6::ICMP_MIN + ICMP::V6::kIPHeaderSize;
            if (icmpMessage.size () < kQuotedICMPAt + sizeof (ICMP::V6::PacketHeader)) {
                return nullopt;
            }
            const ICMP::V6::PacketHeader* request = reinterpret_cast<const ICMP::V6::PacketHeader*> (icmpMessage.data () + kQuotedICMPAt);
            return EchoRequestID_{request->id, request->seq};
        };
        switch (icmpHeader->type) {
            case ICMP::V6::ICMP_ECHO_REPLY:
                result.fKind    = Received_::eEchoReply;
                result.fRequest = EchoRequestID_{icmpHeader->id, icmpHeader->seq};
                break;
            case ICMP::V6::ICMP_TTL_EXPIRE:
                result.fKind    = Received_::eTTLExpired;
                result.fRequest = quotedRequest ();
                break;
            case ICMP::V6::ICMP_DEST_UNREACH:
                result.fKind    = Received_::eDestinationUnreachable;
                result.fRequest = quotedRequest ();
                break;
        }
        return result;
    }

#if qStroika_Platform_Linux
    // The ICMP error message (an ICMPv6 one if v6) at the head of a Linux ICMP datagram socket's error queue, as far as Pinger
    // cares - taken off the queue - or nullopt if the queue is empty (@see NewSocket_)
    optional<Received_> ReadErrorQueue_ (const ConnectionlessSocket::Ptr& socket, bool v6)
    {
        // its data: the request the message quotes, from its ICMP header on, as much as fits - that header is all Pinger reads
        array<byte, sizeof (ICMP::V4::PacketHeader)> quoted{};
        // its control messages: any packet information asked for (@see ConnectionlessSocket::Ptr::SetReceivePacketInfo), then the
        // error - a sock_extended_err, then the address of whoever sent the message (SO_EE_OFFENDER)
        constexpr size_t kErrorSize = sizeof (sock_extended_err) + sizeof (sockaddr_in6);
        Stroika_ATTRIBUTE_INDETERMINATE alignas (cmsghdr)
            byte control[CMSG_SPACE (sizeof (in6_pktinfo)) + CMSG_SPACE (sizeof (int)) + CMSG_SPACE (kErrorSize)];
        iovec    iov{quoted.data (), quoted.size ()};
        msghdr   m{};
        m.msg_iov        = &iov;
        m.msg_iovlen     = 1;
        m.msg_control    = control;
        m.msg_controllen = sizeof (control);
        ssize_t n        = ::recvmsg (socket.GetNativeSocket (), &m, MSG_ERRQUEUE | MSG_DONTWAIT);
        if (n < 0) {
            if (errno == EAGAIN or errno == EWOULDBLOCK) {
                return nullopt;
            }
            ThrowPOSIXErrNo ();
        }
        for (cmsghdr* c = CMSG_FIRSTHDR (&m); c != nullptr; c = CMSG_NXTHDR (&m, c)) {
            if (not((c->cmsg_level == IPPROTO_IP and c->cmsg_type == IP_RECVERR) or (c->cmsg_level == IPPROTO_IPV6 and c->cmsg_type == IPV6_RECVERR))) {
                continue;
            }
            sock_extended_err* error = reinterpret_cast<sock_extended_err*> (CMSG_DATA (c));
            // one this host made, sending (ee_origin SO_EE_ORIGIN_LOCAL), is no answer to an echo request
            if (error->ee_origin != (v6 ? SO_EE_ORIGIN_ICMP6 : SO_EE_ORIGIN_ICMP)) {
                return Received_{};
            }
            Received_ result{.fCode = error->ee_code,
                             .fFrom = SocketAddress{SO_EE_OFFENDER (error), c->cmsg_len - CMSG_LEN (sizeof (*error))}.GetInternetAddress ()};
            if (v6) {
                switch (static_cast<ICMP::V6::ICMP_PacketTypes> (error->ee_type)) {
                    case ICMP::V6::ICMP_TTL_EXPIRE:
                        result.fKind = Received_::eTTLExpired;
                        break;
                    case ICMP::V6::ICMP_DEST_UNREACH:
                        result.fKind = Received_::eDestinationUnreachable;
                        break;
                }
            }
            else {
                switch (static_cast<ICMP::V4::ICMP_PacketTypes> (error->ee_type)) {
                    case ICMP::V4::ICMP_TTL_EXPIRE:
                        result.fKind = Received_::eTTLExpired;
                        break;
                    case ICMP::V4::ICMP_DEST_UNREACH:
                        result.fKind = Received_::eDestinationUnreachable;
                        break;
                }
            }
            // ICMPv6's echo request header lays out its id and sequence number as ICMP's does
            if (static_cast<size_t> (n) >= ICMP::V4::ICMP_MIN) {
                const ICMP::V4::PacketHeader* request = reinterpret_cast<const ICMP::V4::PacketHeader*> (quoted.data ());
                result.fRequest                       = EchoRequestID_{request->id, request->seq};
            }
            return result;
        }
        return Received_{}; // (each entry on the queue carries its error)
    }

    // Receive_ (below) on a Linux ICMP datagram socket (@see NewSocket_)
    optional<Received_> ReceiveOnLinuxDatagramSocket_ (const ConnectionlessSocket::Ptr& socket, bool v6, span<byte> buffer, Time::TimePointSeconds timeoutAt)
    {
        SocketAddress                              from;
        optional<ConnectionlessSocket::PacketInfo> packetInfo; // for the hop limit: no IP header comes, IPv4's either
        span<const byte>                           message;
        try {
            message = socket.ReceiveFrom (buffer, 0, &from, &packetInfo, timeoutAt - Time::GetTickCount ());
        }
        catch (const system_error& e) {
            // the error an ICMP error message maps to, the message itself on the error queue - unless the read timed out, or failed
            // with nothing queued
            if (not Execution::IsA (e, errc::timed_out)) {
                if (optional<Received_> errorMessage = ReadErrorQueue_ (socket, v6)) {
                    return errorMessage;
                }
            }
            throw;
        }
        optional<uint8_t> hopLimit = packetInfo ? packetInfo->fHopLimit : nullopt;
        return v6 ? ReadV6Message_ (message, from.GetInternetAddress (), hopLimit) : ReadV4Message_ (message, from.GetInternetAddress (), hopLimit);
    }
#endif

    // The next ICMP message socket receives (an ICMPv6 one if v6), read into buffer, as far as Pinger cares - waiting for one till
    // timeoutAt, then throwing errc::timed_out. nullopt for one too short for what its headers say.
    optional<Received_> Receive_ (const ConnectionlessSocket::Ptr& socket, bool v6, span<byte> buffer, Time::TimePointSeconds timeoutAt)
    {
#if qStroika_Platform_Linux
        if (socket.GetType () == Socket::DGRAM) {
            return ReceiveOnLinuxDatagramSocket_ (socket, v6, buffer, timeoutAt);
        }
#endif
        // a raw socket - or macOS's datagram socket, which receives as one does (@see NewSocket_)
        SocketAddress                              from;
        optional<ConnectionlessSocket::PacketInfo> packetInfo; // for an ICMPv6 message's hop limit
        span<const byte> packet = socket.ReceiveFrom (buffer, 0, &from, v6 ? &packetInfo : nullptr, timeoutAt - Time::GetTickCount ());
        if constexpr (USE_NOISY_TRACE_IN_THIS_MODULE_) {
            DbgTrace ("got back packet from {}"_f, from);
        }
        optional<Received_> result =
            v6 ? ReadV6Message_ (packet, from.GetInternetAddress (), packetInfo ? packetInfo->fHopLimit : nullopt) : ReadV4Packet_ (packet);
        if (not result) {
            // a raw socket gets every ICMP packet this host does, from anyone
            DbgTrace ("ignoring a packet too short to be an ICMP message ({} bytes) from {}"_f, packet.size (), from);
        }
        return result;
    }
#endif

    // How many hops an echo reply crossed, from the hop limit it arrived with: what its sender set, less one per hop. Which
    // starting value the sender used is a guess - the usual ones are 64, 128 and 255 - the nearest above. 0 if unknown.
    unsigned int HopCount_ (optional<uint8_t> hopLimit)
    {
        if (not hopLimit) {
            return 0;
        }
        if (*hopLimit > 128) {
            return 257 - *hopLimit;
        }
        else if (*hopLimit > 64) {
            return 129 - *hopLimit;
        }
        return 65 - *hopLimit;
    }

    // The name the OS gives the interface with this index (if_indextoname - POSIX's, and Windows' too), now -
    // errc::no_such_device if none has it
    array<char, IF_NAMESIZE> InterfaceName_ (InterfaceIndex index)
    {
        array<char, IF_NAMESIZE> name{};
        if (::if_indextoname (index.GetNumber (), name.data ()) == nullptr) {
            Execution::Throw (SystemErrorException{make_error_code (errc::no_such_device), "no network interface has index {}"_f(index)});
        }
        return name;
    }

    // The index of the interface options choose - nullopt if none - having checked that it exists, and holds fSourceAddress
    // (@see Ping::Options::fInterfaceIndex, Ping::Options::fSourceAddress)
    optional<InterfaceIndex> ChosenInterfaceIndex_ (const Ping::Options& options)
    {
        if (options.fInterfaceIndex) {
            (void)InterfaceName_ (*options.fInterfaceIndex); // throws if there is no such interface
        }
        if (not options.fSourceAddress) {
            return options.fInterfaceIndex;
        }
        for (const Interface& i : SystemInterfacesMgr{}.GetAll ()) {
            if (i.fIndex and (not options.fInterfaceIndex or i.fIndex == options.fInterfaceIndex) and
                i.fBindings.fAddresses.Contains (*options.fSourceAddress)) {
                return i.fIndex;
            }
        }
        Execution::Throw (SystemErrorException{
            make_error_code (errc::address_not_available),
            not options.fInterfaceIndex ? "{} is not an address of this host"_f(*options.fSourceAddress)
                                        : "{} is not an address of network interface {}"_f(*options.fSourceAddress, *options.fInterfaceIndex)});
    }

    // address, as a socket address to send from: with the index of its interface as its scope, where it needs one (an IPv6
    // link-local address)
    SocketAddress SourceSocketAddress_ (const InternetAddress& address, InterfaceIndex interfaceIndex)
    {
        SocketAddress result{address};
        if (IsV6_ (address) and address.IsLinkLocalAddress ()) {
            sockaddr_in6 withScope  = result.As<sockaddr_in6> ();
            withScope.sin6_scope_id = interfaceIndex.GetNumber ();
            result                  = SocketAddress{withScope};
        }
        return result;
    }

#if not qStroika_Platform_Windows
    // What socket sends then goes out the interface with this index (an existing one), whatever the route to its destination
    void BindToInterface_ (ConnectionlessSocket::Ptr& socket, InterfaceIndex interfaceIndex, [[maybe_unused]] bool v6)
    {
#if qStroika_Platform_Linux
        // by its name (SO_BINDTOIFINDEX, taking its index, needs Linux 5.0); and the socket then receives only what arrives there
        socket.setsockopt (SOL_SOCKET, SO_BINDTODEVICE, InterfaceName_ (interfaceIndex));
#elif qStroika_Platform_MacOS
        if (v6) {
            socket.setsockopt<int> (IPPROTO_IPV6, IPV6_BOUND_IF, static_cast<int> (interfaceIndex.GetNumber ()));
        }
        else {
            socket.setsockopt<int> (IPPROTO_IP, IP_BOUND_IF, static_cast<int> (interfaceIndex.GetNumber ()));
        }
#else
        AssertNotImplemented ();
#endif
    }
#endif

#if qStroika_Platform_MacOS
    // macOS does not confine an ICMP socket to the loopback interface (seen in macOS 26.5.2): with IP_BOUND_IF naming lo0, a
    // ping to a far address still goes out another interface, and is answered - where a UDP socket so bound is refused
    // (ENETUNREACH). So a destination the loopback interface cannot reach - an address not of this host - is refused here,
    // as UDP's is
    void ThrowIfLoopbackCannotReach_ (InterfaceIndex interfaceIndex, const InternetAddress& destination)
    {
        if (destination.IsLocalhostAddress ()) {
            return;
        }
        bool loopback = false;
        for (const Interface& i : SystemInterfacesMgr{}.GetAll ()) {
            if (i.fBindings.fAddresses.Contains (destination)) {
                return; // an address of this host, which the loopback interface reaches
            }
            loopback = loopback or (i.fIndex == interfaceIndex and i.fType == Interface::Type::eLoopback);
        }
        if (loopback) {
            Execution::Throw (SystemErrorException{make_error_code (errc::network_unreachable),
                                                   "no route to {} through network interface {}"_f(destination, interfaceIndex)});
        }
    }
#endif

#if qStroika_Platform_Windows
    // The code (ICMP's, or ICMPv6's - RFC 4443) of the destination unreachable message whose status (IP_STATUS) Windows' ICMP
    // API reports - nullopt for any other status, IP_DEST_UNREACHABLE too: a destination unreachable message whose code it
    // does not say
    optional<uint8_t> DestinationUnreachableCode_ (bool v6, IP_STATUS status)
    {
        if (v6) {
            switch (status) {
                case IP_DEST_NO_ROUTE:
                    return uint8_t{0};
                case IP_DEST_PROHIBITED:
                    return uint8_t{1};
                case IP_DEST_SCOPE_MISMATCH:
                    return uint8_t{2};
                case IP_DEST_ADDR_UNREACHABLE:
                    return uint8_t{3};
                case IP_DEST_PORT_UNREACHABLE:
                    return uint8_t{4};
            }
        }
        else {
            switch (status) {
                case IP_DEST_NET_UNREACHABLE:
                    return uint8_t{0};
                case IP_DEST_HOST_UNREACHABLE:
                    return uint8_t{1};
                case IP_DEST_PROT_UNREACHABLE:
                    return uint8_t{2};
                case IP_DEST_PORT_UNREACHABLE:
                    return uint8_t{3};
            }
        }
        return nullopt;
    }

    // Throws the error Windows' ICMP API reports (by GetLastError): a Win32 error, or an IP_STATUS (IcmpAPI.h, IPExport.h) - whose
    // numbers some Win32 errors' share (IP_BUF_TOO_SMALL is WSAHOST_NOT_FOUND), so its text comes from GetIpErrorString
    [[noreturn]] void ThrowICMPAPIError_ (DWORD error)
    {
        if (error == IP_REQ_TIMED_OUT) {
            ThrowError (errc::timed_out);
        }
        if (IP_STATUS_BASE < error and error <= MAX_IP_STATUS) {
            wchar_t message[256]{};
            DWORD   messageSize = static_cast<DWORD> (std::size (message) - 1);
            if (::GetIpErrorString (error, message, &messageSize) != NO_ERROR) {
                message[0] = '\0';
            }
            Execution::Throw (Execution::Exception{"ICMP request failed: {} (IP_STATUS {})"_f(String{message}.Trim (), error)});
        }
        ThrowSystemErrNo (error);
    }

    // The address Windows' routing table picks to reach destination through the interface with this index - looked up for each
    // ping, so it follows the interface's address as that changes. errc::network_unreachable if that interface has no route
    // to destination - as Windows' ICMP API reports, sending from an address of such an interface (ERROR_NETWORK_UNREACHABLE).
    SocketAddress SourceAddressThrough_ (InterfaceIndex interfaceIndex, const InternetAddress& destination)
    {
        SOCKADDR_INET to{};
        if (IsV6_ (destination)) {
            to.Ipv6 = SocketAddress{destination}.As<sockaddr_in6> ();
        }
        else {
            to.Ipv4 = SocketAddress{destination}.As<sockaddr_in> ();
        }
        MIB_IPFORWARD_ROW2 route{};
        SOCKADDR_INET      bestSource{};
        if (DWORD error = ::GetBestRoute2 (nullptr, interfaceIndex.GetNumber (), nullptr, &to, 0, &route, &bestSource); error != NO_ERROR) {
            if (error == ERROR_NETWORK_UNREACHABLE) {
                Execution::Throw (SystemErrorException{make_error_code (errc::network_unreachable),
                                                       "no route to {} through network interface {}"_f(destination, interfaceIndex)});
            }
            ThrowSystemErrNo (error);
        }
        return IsV6_ (destination) ? SocketAddress{bestSource.Ipv6} : SocketAddress{bestSource.Ipv4};
    }
#endif
}

/*
 ********************************************************************************
 *************************** NetworkMonitor::Ping::Pinger ***********************
 ********************************************************************************
 */

Pinger::Pinger (const InternetAddress& addr, const Options& options)
    : fDestination_{addr}
    , fOptions_{options}
    , fICMPPacketSize_{Options::kAllowedICMPPayloadSizeRange.Clamp (options.fPacketPayloadSize) + EchoHeaderSize_ (addr)}
    , fSendPacket_{fICMPPacketSize_}
#if qStroika_Platform_Windows
    , fInterfaceIndex_{ChosenInterfaceIndex_ (options)} // before fICMPHandle_, so a throw here leaks no handle
    , fICMPHandle_{IsV6_ (addr) ? ::Icmp6CreateFile () : ::IcmpCreateFile ()}
#else
    , fSocket_{NewSocket_ (IsV6_ (addr))}
    , fNextSequenceNumber_{static_cast<uint16_t> (fAllUInt16Distribution_ (fRng_))}
#endif
    , fPingTimeout_{options.fTimeout}
{
    Debug::TraceContextBumper ctx{"Frameworks::NetworkMonitor::Ping::Pinger::CTOR", "addr={}, options={}"_f, fDestination_, fOptions_};
    Require (addr.GetAddressFamily () == InternetAddress::AddressFamily::V4 or IsV6_ (addr));
    Require (not options.fSourceAddress or options.fSourceAddress->GetAddressFamily () == addr.GetAddressFamily ());
#if qStroika_Platform_Windows
    if (fICMPHandle_ == INVALID_HANDLE_VALUE) {
        ThrowSystemErrNo ();
    }
#else
    if (IsV6_ (addr)) {
        fSocket_.SetReceivePacketInfo (true); // for a reply's hop limit - the IPv6 header with it does not come
    }
#if qStroika_Platform_Linux
    if (fSocket_.GetType () == Socket::DGRAM) {
        // what Linux's ICMP datagram socket says only when asked (@see NewSocket_): an IPv4 reply's TTL, and the ICMP error
        // messages answering its requests
        if (IsV6_ (addr)) {
            fSocket_.setsockopt<int> (IPPROTO_IPV6, IPV6_RECVERR, 1);
        }
        else {
            fSocket_.SetReceivePacketInfo (true);
            fSocket_.setsockopt<int> (IPPROTO_IP, IP_RECVERR, 1);
        }
    }
#endif
    if (optional<InterfaceIndex> interfaceIndex = ChosenInterfaceIndex_ (options)) {
#if qStroika_Platform_MacOS
        ThrowIfLoopbackCannotReach_ (*interfaceIndex, addr);
#endif
        BindToInterface_ (fSocket_, *interfaceIndex, IsV6_ (addr));
        if (options.fSourceAddress) {
            fSocket_.Bind (SourceSocketAddress_ (*options.fSourceAddress, *interfaceIndex)); // the source address of what it sends
        }
    }
#endif
    // use random data as a payload
    for (byte* p = (byte*)fSendPacket_.begin () + EchoHeaderSize_ (addr); p < fSendPacket_.end (); ++p) {
        uniform_int_distribution<mt19937::result_type> anyByteDistribution (0, numeric_limits<uint8_t>::max ());
        *p = static_cast<byte> (anyByteDistribution (fRng_));
    }
}

Pinger::~Pinger ()
{
#if qStroika_Platform_Windows
    Verify (::IcmpCloseHandle (fICMPHandle_));
#endif
}

Pinger::ResultType Pinger::RunOnce (const optional<unsigned int>& ttl)
{
    Debug::TraceContextBumper ctx{"Frameworks::NetworkMonitor::Ping::Pinger::RunOnce", "ttl={}"_f, ttl};
    return RunOnce_ICMP_ (ttl.value_or (fOptions_.fMaxHops));
}

#if qStroika_Platform_Windows
/*
 *  Windows Firewall, at its defaults, passes a raw socket no ICMPv4 time exceeded message, nor most destination unreachable
 *  ones: its "Core Networking" rules allow ICMPv6's, and of ICMPv4's only "Destination Unreachable Fragmentation Needed". So a
 *  ping from a raw socket with a TTL short of its target got no answer, and Traceroute no hop (Windows 11 26300, elevated or
 *  not). Windows' own ICMP API, which tracert uses, gets those answers - so on Windows, Pinger sends through that, with no raw
 *  socket.
 */
Pinger::ResultType Pinger::RunOnce_ICMP_ (unsigned int ttl)
{
    Debug::TraceContextBumper ctx{
        Stroika_Foundation_Debug_OptionalizeTraceArgs ("Frameworks::NetworkMonitor::Ping::Pinger::RunOnce_ICMP_", "ttl={}"_f, ttl)};
    Thread::CheckForInterruption ();
    const bool v6 = IsV6_ (fDestination_);
    // the address to send from: any - Windows picks - unless the Options chose an interface: then one of its addresses, which is
    // how Windows is told the interface (@see Options::fInterfaceIndex)
    SocketAddress sendFrom{v6 ? V6::kAddrAny : V4::kAddrAny};
    if (fOptions_.fSourceAddress) {
        Assert (fInterfaceIndex_.has_value ()); // the interface holding it (ChosenInterfaceIndex_)
        sendFrom = SourceSocketAddress_ (*fOptions_.fSourceAddress, *fInterfaceIndex_);
    }
    else if (fInterfaceIndex_) {
        sendFrom = SourceAddressThrough_ (*fInterfaceIndex_, fDestination_);
    }
    // Windows writes the echo request's header itself: it gets just the payload
    span<const byte>      payload = span<const byte>{fSendPacket_.data (), fSendPacket_.size ()}.subspan (EchoHeaderSize_ (fDestination_));
    IP_OPTION_INFORMATION requestOptions{.Ttl = static_cast<UCHAR> (min (ttl, 255u))}; // max # of hops - what IP's TTL field holds
    // the answer: its reply struct, then its data - as much as was sent, or an error message's 8 bytes - then an IO_STATUS_BLOCK
    // (winternl.h: 2 pointers), which Windows keeps there too (IcmpSendEcho2's documentation)
    StackBuffer<byte> replyBuffer{Memory::eUninitialized,
                                  (v6 ? sizeof (ICMPV6_ECHO_REPLY) : sizeof (ICMP_ECHO_REPLY)) + payload.size () + 8 + 2 * sizeof (void*)};
    HANDLE            answered = ::CreateEvent (nullptr, true, false, nullptr);
    if (answered == nullptr) {
        ThrowSystemErrNo ();
    }
    [[maybe_unused]] auto&& closeEvent = Finally ([&] () noexcept { Verify (::CloseHandle (answered)); });

    // timed here, not from the reply's RoundTripTime: whole milliseconds are too coarse
    Time::TimePointSeconds sentAt    = Time::GetTickCount ();
    DWORD                  timeoutMS = Execution::Platform::Windows::Duration2Milliseconds (fPingTimeout_);
    if (v6) {
        sockaddr_in6 sendFromAddress = sendFrom.As<sockaddr_in6> ();
        sockaddr_in6 to              = SocketAddress{fDestination_}.As<sockaddr_in6> ();
        (void)::Icmp6SendEcho2 (fICMPHandle_, answered, nullptr, nullptr, &sendFromAddress, &to, const_cast<byte*> (payload.data ()),
                                static_cast<WORD> (payload.size ()), &requestOptions, replyBuffer.data (),
                                static_cast<DWORD> (replyBuffer.size ()), timeoutMS);
    }
    else {
        (void)::IcmpSendEcho2Ex (fICMPHandle_, answered, nullptr, nullptr, sendFrom.As<sockaddr_in> ().sin_addr.s_addr,
                                 fDestination_.As<in_addr> ().s_addr, const_cast<byte*> (payload.data ()), static_cast<WORD> (payload.size ()),
                                 &requestOptions, replyBuffer.data (), static_cast<DWORD> (replyBuffer.size ()), timeoutMS);
    }
    // given an event, the request runs on after the call (ERROR_IO_PENDING), and sets the event as it ends
    if (DWORD error = ::GetLastError (); error != ERROR_IO_PENDING) {
        ThrowICMPAPIError_ (error);
    }
    // Windows' ICMP API cannot cancel a request (CancelIoEx fails on its handle - Windows 11 26300), which writes its answer into
    // replyBuffer as it ends, by its timeout at the latest: so even when an abort ends the wait below, RunOnce waits for that
    [[maybe_unused]] auto&& waitForEnd = Finally ([&] () noexcept { (void)::WaitForSingleObject (answered, INFINITE); });
    DWORD                   waitResult;
    while ((waitResult = ::WaitForSingleObjectEx (answered, INFINITE, true)) == WAIT_IO_COMPLETION) {
        Thread::CheckForInterruption (); // alertable, so an abort (an APC) ends the wait (@see Thread::Ptr::Abort)
    }
    Verify (waitResult == WAIT_OBJECT_0);
    Time::DurationSeconds pingTime = Time::GetTickCount () - sentAt;

    if ((v6 ? ::Icmp6ParseReplies (replyBuffer.data (), static_cast<DWORD> (replyBuffer.size ()))
            : ::IcmpParseReplies (replyBuffer.data (), static_cast<DWORD> (replyBuffer.size ()))) == 0) {
        ThrowICMPAPIError_ (::GetLastError ()); // no answer: IP_REQ_TIMED_OUT, say
    }
    IP_STATUS         status;
    InternetAddress   from;
    optional<uint8_t> hopLimit; // what the answer arrived with - IPv4's TTL; Windows' ICMPv6 reply does not say
    if (v6) {
        const ICMPV6_ECHO_REPLY* reply = reinterpret_cast<const ICMPV6_ECHO_REPLY*> (replyBuffer.data ());
        in6_addr                 fromAddress;
        static_assert (sizeof (reply->Address.sin6_addr) == sizeof (fromAddress));
        (void)::memcpy (&fromAddress, reply->Address.sin6_addr, sizeof (fromAddress));
        status = reply->Status;
        from   = InternetAddress{fromAddress};
    }
    else {
        const ICMP_ECHO_REPLY* reply = reinterpret_cast<const ICMP_ECHO_REPLY*> (replyBuffer.data ());
        status                       = reply->Status;
        from                         = InternetAddress{static_cast<in_addr_t> (reply->Address)};
        hopLimit                     = reply->Options.Ttl;
    }
    switch (status) {
        case IP_SUCCESS: {
            if constexpr (USE_NOISY_TRACE_IN_THIS_MODULE_) {
                DbgTrace ("reply hop limit = {}, nHops = {}"_f, hopLimit, HopCount_ (hopLimit));
            }
            return ResultType{Duration{pingTime}, HopCount_ (hopLimit)};
        }
        case IP_TTL_EXPIRED_TRANSIT: // IPv6's IP_HOP_LIMIT_EXCEEDED
        case IP_TTL_EXPIRED_REASSEM: // IPv6's IP_REASSEMBLY_TIME_EXCEEDED
        case IP_TIME_EXCEEDED: {
            Execution::Throw (ICMP::TTLExpiredException{from});
        }
    }
    if (optional<uint8_t> code = DestinationUnreachableCode_ (v6, status)) {
        Execution::Throw (ICMP::DestinationUnreachableException{*code, from});
    }
    ThrowICMPAPIError_ (status);
}
#else
Pinger::ResultType Pinger::RunOnce_ICMP_ (unsigned int ttl)
{
    Debug::TraceContextBumper ctx{
        Stroika_Foundation_Debug_OptionalizeTraceArgs ("Frameworks::NetworkMonitor::Ping::Pinger::RunOnce_ICMP_", "ttl={}"_f, ttl)};
    const bool     v6 = IsV6_ (fDestination_);
    EchoRequestID_ request{static_cast<uint16_t> (fAllUInt16Distribution_ (fRng_)), ++fNextSequenceNumber_};
    if (v6) {
        fSocket_.setsockopt (IPPROTO_IPV6, IPV6_UNICAST_HOPS, static_cast<int> (ttl)); // max # of hops
        ICMP::V6::PacketHeader pingRequest{};
        pingRequest.type = ICMP::V6::ICMP_ECHO_REQUEST;
        pingRequest.id   = request.fID;
        pingRequest.seq  = request.fSequenceNumber;
        // no checksum: the OS computes it - it covers the source address the OS picks (RFC 4443, 2.3)
        (void)::memcpy (fSendPacket_.begin (), &pingRequest, sizeof (pingRequest));
    }
    else {
        fSocket_.setsockopt (IPPROTO_IP, IP_TTL, ttl); // max # of hops
        ICMP::V4::PacketHeader pingRequest{};
        pingRequest.type = ICMP::V4::ICMP_ECHO_REQUEST;
        pingRequest.id   = request.fID;
        pingRequest.seq  = request.fSequenceNumber;
        (void)::memcpy (fSendPacket_.begin (), &pingRequest, sizeof (pingRequest));
        reinterpret_cast<ICMP::V4::PacketHeader*> (fSendPacket_.begin ())->checksum =
            IP::ip_checksum (fSendPacket_.begin (), fSendPacket_.begin () + fICMPPacketSize_);
    }
    // timed here, not from a timestamp sent in the request: one that fits there is too coarse, and wraps
    Time::TimePointSeconds sentAt = Time::GetTickCount ();
    fSocket_.SendTo (fSendPacket_, SocketAddress{fDestination_, 0});
#if qStroika_Platform_Linux
    if (fSocket_.GetType () == Socket::DGRAM) {
        // Linux sent it with the socket's own id (@see NewSocket_): its local "port" - which it has, having sent - as an echo
        // request's id field holds it
        optional<SocketAddress> local = fSocket_.GetLocalAddress ();
        Assert (local.has_value ());
        request.fID = htons (local->GetPort ());
    }
#endif

    // Find first packet responding (some packets could be bogus/ignored)
    Time::TimePointSeconds pingTimeoutAfter = sentAt + fPingTimeout_;
    constexpr size_t       kExtraSluff_{100}; // Leave a little extra room in case some packets return extra
    // fICMPPacketSize_ is ONE ICMP header and the payload, but an error message (TTL exceeded) quoting the request has 2 ICMP
    // headers, and an IP header or two (IPv4: its own, and the quoted one; IPv6: the quoted one)
    StackBuffer<byte> recv_buf{Memory::eUninitialized, fICMPPacketSize_ + sizeof (ICMP::V4::PacketHeader) +
                                                           2 * sizeof (IP::V4::PacketHeader) + ICMP::V6::kIPHeaderSize + kExtraSluff_};
    while (true) {
        ThrowTimeoutExceptionAfter (pingTimeoutAfter);
        // A raw socket gets every ICMP packet this host does, from anyone: one too short for what its headers say is skipped, as
        // is one that answers no request of this pinger's (below) - the wait goes on, to the timeout
        optional<Received_> received = Receive_ (fSocket_, v6, recv_buf, pingTimeoutAfter);
        if (not received) {
            continue;
        }
        if (received->fKind == Received_::eOther) {
            if constexpr (USE_NOISY_TRACE_IN_THIS_MODULE_) {
                DbgTrace ("ignoring an ICMP packet answering no echo request, from {}"_f, received->fFrom);
            }
            continue;
        }
        if (received->fRequest != request) {
            // for another pinger running locally (likely quite rare), or an earlier request of this one's (answered after its
            // timeout) - or an error message too short to say which request
            DbgTrace ("ignoring an answer to echo request {}, not to this one ({})"_f, received->fRequest, request);
            continue;
        }
        switch (received->fKind) {
            case Received_::eEchoReply: {
                // where no IP header with it comes (IPv6's; Linux's datagram socket's IPv4's), the OSes Stroika supports all report
                // it, asked (SetReceivePacketInfo)
                WeakAssert (received->fHopLimit.has_value ());
                if constexpr (USE_NOISY_TRACE_IN_THIS_MODULE_) {
                    DbgTrace ("reply hop limit = {}, nHops = {}"_f, received->fHopLimit, HopCount_ (received->fHopLimit));
                }
                return ResultType{Duration{Time::GetTickCount () - sentAt}, HopCount_ (received->fHopLimit)};
            }
            case Received_::eTTLExpired: {
                Execution::Throw (ICMP::TTLExpiredException{received->fFrom});
            }
            case Received_::eDestinationUnreachable: {
                Execution::Throw (ICMP::DestinationUnreachableException{received->fCode, received->fFrom});
            }
            default: {
                AssertNotReached (); // skipped above
            }
        }
    }
    AssertNotReached ();
    return ResultType{};
}
#endif

/*
 ********************************************************************************
 ********************** NetworkMonitor::Ping::SampleOptions *********************
 ********************************************************************************
 */

Characters::String SampleOptions::ToString () const
{
    StringBuilder sb;
    sb << "{"sv;
    sb << "interval: "sv << fInterval;
    sb << ", count: "sv << fSampleCount;
    sb << "}"sv;
    return sb;
}

/*
 ********************************************************************************
 ******************* NetworkMonitor::Ping::SampleResults ************************
 ********************************************************************************
 */

String SampleResults::ToString () const
{
    StringBuilder sb;
    sb << "{"sv;
    if (fMedianPingTime) {
        sb << "medianPingTime: "sv << *fMedianPingTime;
    }
    if (fMedianHopCount) {
        sb << ", medianHopCount: "sv << fMedianHopCount;
    }
    if (fExceptionCount != 0) {
        sb << ", exceptionCount: "sv << fExceptionCount; // to see exceptions - run with sample-count = 1
    }
    sb << "}"sv;
    return sb;
}

/*
 ********************************************************************************
 ************************* NetworkMonitor::Ping::Sample *************************
 ********************************************************************************
 */

SampleResults NetworkMonitor::Ping::Sample (const InternetAddress& addr, const SampleOptions& sampleOptions, const Options& options)
{
    Debug::TraceContextBumper ctx{"Frameworks::NetworkMonitor::Ping::Sample", "addr={}, sampleOptions={}, options={}"_f, addr, sampleOptions, options};
    Pinger                            pinger{addr, options};
    Collection<Time::DurationSeconds> sampleTimes;
    Collection<unsigned int>          sampleHopCounts;
    unsigned int                      samplesTaken{};
    while (samplesTaken < sampleOptions.fSampleCount) {
        if (samplesTaken != 0) {
            Execution::Sleep (sampleOptions.fInterval);
        }
        try {
            Pinger::ResultType tmp = pinger.RunOnce ();
            sampleTimes += tmp.fPingTime;
            sampleHopCounts += tmp.fHopCount;
            ++samplesTaken;
        }
        catch (...) {
            ++samplesTaken;
        }
    }
    return sampleTimes.empty () ? SampleResults{{}, {}, samplesTaken}
                                : SampleResults{Duration{*sampleTimes.Median ()}, *sampleHopCounts.Median (),
                                                static_cast<unsigned int> (samplesTaken - sampleTimes.size ())};
}
