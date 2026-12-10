/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#ifndef _Stroika_Frameworks_NetworkMonitor_Ping_h_
#define _Stroika_Frameworks_NetworkMonitor_Ping_h_ 1

#include "Stroika/Frameworks/StroikaPreComp.h"

#include <limits>
#include <optional>
#include <random>

#if qStroika_Platform_Windows
#include <Windows.h>
#endif

#include "Stroika/Foundation/Characters/String.h"
#include "Stroika/Foundation/IO/Network/ConnectionlessSocket.h"
#include "Stroika/Foundation/IO/Network/Interface.h"
#include "Stroika/Foundation/IO/Network/InternetAddress.h"
#include "Stroika/Foundation/IO/Network/InternetProtocol/ICMP.h"
#include "Stroika/Foundation/IO/Network/InternetProtocol/IP.h"
#include "Stroika/Foundation/Time/Duration.h"
#include "Stroika/Foundation/Traversal/Range.h"

/**
 *  \file
 *
 *  \note Code-Status:  <a href="Code-Status.md#Beta">Beta</a>
 *
 */

namespace Stroika::Frameworks::NetworkMonitor::Ping {

    using namespace Stroika::Foundation;

    using IO::Network::InternetAddress;
    using Time::Duration;

    /**
     */
    struct Options {
        /**
         */
        static constexpr unsigned int kDefaultMaxHops = 64;

        /**
         */
        unsigned int fMaxHops{kDefaultMaxHops};

        /**
         */
        static const inline Duration kDefaultTimeout{3.0s};

        /**
         *  time after a single ping is sent before we treat the ping as having timed out (so not total time if multiple samples taken).
         */
        Duration fTimeout{kDefaultTimeout};

        /*
         * No standard for this, but just what this library does.
         */
        static constexpr size_t kDefaultPayloadSize = 32;

        /**
         *  The range of supported payload (not including ICMP and IP packet headers)
         *
         *      @see http://stackoverflow.com/questions/9449837/maximum-legal-size-of-icmp-echo-packet
         *
         *      This does NOT include the IP header, nor the ICMP Header
         */
        static inline constexpr Traversal::Range<size_t> kAllowedICMPPayloadSizeRange{
            0,
            numeric_limits<uint16_t>::max () -
                (sizeof (IO::Network::InternetProtocol::ICMP::V4::PacketHeader) + sizeof (IO::Network::InternetProtocol::IP::V4::PacketHeader)),
            Traversal::Openness::eClosed, Traversal::Openness::eClosed};

        /**
         *  \not including ICMP nor IP header overhead.
         */
        size_t fPacketPayloadSize{kDefaultPayloadSize};

        /**
         *  The interface the echo requests go out by - so a host with two links to one network (wired and Wi-Fi to one LAN) can
         *  measure each - given by its index (IO::Network::Interface::fIndex). Interface::kAnyIndex (the default): the interface
         *  holding fSourceAddress, where that is given; else the one the OS's routing table picks for the destination.
         *
         *  The interface must exist when the Pinger is made - else it throws errc::no_such_device - and the Pinger keeps it: an
         *  index names an interface only while that interface exists, so make a new Pinger when the interfaces change (@see
         *  Interface::fIndex).
         *
         *  A destination off the interface's own network needs a route out of that interface - a default route per interface,
         *  as Windows and NetworkManager keep (by metric). With none, each ping fails: as unreachable (on Windows, throwing
         *  errc::network_unreachable), or on Linux - which then takes the destination to be on the interface's own link -
         *  usually by timing out.
         *
         *  How each OS is told:
         *      o   Linux: SO_BINDTODEVICE on the socket - which limits what it receives to that interface, too. Without root, that
         *          needs Linux 5.7 or later: before, SO_BINDTODEVICE needed CAP_NET_RAW.
         *      o   macOS: IP_BOUND_IF (IPv6: IPV6_BOUND_IF) on the socket. That does not confine an ICMP socket to the loopback
         *          interface, so through it the Pinger refuses, when made, a destination not of this host:
         *          errc::network_unreachable.
         *      o   Windows: by the source address its ICMP API sends from (IcmpSendEcho2Ex, Icmp6SendEcho2) - Windows sends from an
         *          address only through the interface holding it - so fSourceAddress, else the address Windows' routing table
         *          picks through that interface for the destination (GetBestRoute2), looked up for each ping.
         */
        unsigned int fInterfaceIndex{IO::Network::Interface::kAnyIndex};

        /**
         *  The address the echo requests are sent from - one of this host's, of the destination's family. Given without
         *  fInterfaceIndex, it chooses the interface too: the one holding it (as ping -I takes an interface or an address). Binding
         *  a socket to an address alone would not do that everywhere - Linux sends by the route's interface whatever the source
         *  address - so the Pinger binds to that interface as well (@see fInterfaceIndex). Given with fInterfaceIndex, it must be
         *  one of that interface's addresses - a choice among several (an IPv6 interface's temporary and stable addresses, say).
         *
         *  Not this host's address (that interface's, where fInterfaceIndex is given): the Pinger throws
         *  errc::address_not_available. nullopt: the OS picks, from the interface's addresses.
         *
         *  \note An IPv6 link-local address can be on more than one interface - give fInterfaceIndex with it.
         */
        optional<InternetAddress> fSourceAddress;

        /**
         *  @see Characters::ToString ();
         */
        nonvirtual Characters::String ToString () const;
    };

    /**
     *  Pings addr - IPv4 (ICMP) or IPv6 (ICMPv6) - with echo requests: on Windows through its ICMP API (IcmpSendEcho2,
     *  Icmp6SendEcho2 - as tracert does), which needs no special rights. Elsewhere from a raw socket where this process may open
     *  one (root; Linux: CAP_NET_RAW too) - else from an ICMP datagram socket, which needs no special rights either: macOS lets
     *  anyone open one, Linux a member of a group in net.ipv4.ping_group_range (icmp(7) - systemd's default, and Docker's, is
     *  every group). Where it may open neither, the Pinger throws as it is made (errc::permission_denied, say).
     *
     *  \note   \em Thread-Safety   <a href="Thread-Safety.md#C++-Standard-Thread-Safety">C++-Standard-Thread-Safety</a>
     */
    class Pinger {
    public:
        Pinger ()              = delete;
        Pinger (const Pinger&) = delete;
        Pinger (const InternetAddress& addr, const Options& options = {}); ///< \pre addr is IPv4 or IPv6, and options.fSourceAddress (if given) of its family
        ~Pinger ();

    public:
        struct ResultType;

    public:
        /**
         *  \brief run the Ping () operation one time, and return the (timing) results.
         * 
         *  \note - the argument 'ttl' is really a number of hops (perhaps should change name). But
         *        its typically referred to as a TTL because its implemented with a TTL field in the IP
         *        header
         *
         *  Can throw:
         *      a timeout - a std::system_error whose code () == errc::timed_out (@see Execution::ThrowError (errc::timed_out))
         *      InternetProtocol::ICMP::DestinationUnreachableException
         *      InternetProtocol::ICMP::TTLExpiredException
         *      others...
         *
         *  \warning On Windows, an abort (Thread::Ptr::Abort) does not end RunOnce at once: it ends RunOnce when the echo request
         *           in flight ends - its reply arriving, or Options::fTimeout passing - so up to one fTimeout late (3 seconds by
         *           default; Traceroute's probes, 1). Windows' ICMP API (IcmpSendEcho2) cannot cancel a request, and writes its
         *           reply into RunOnce's buffer when it ends, so RunOnce cannot return before that. A sequence of pings - a
         *           traceroute, repeated samples - still stops at the abort, at most one probe late. Where a prompt abort
         *           matters, keep fTimeout short. Other platforms end RunOnce at the abort.
         */
        nonvirtual ResultType RunOnce (const optional<unsigned int>& ttl = {});

    private:
        nonvirtual ResultType RunOnce_ICMP_ (unsigned int ttl);

    private:
        std::mt19937               fRng_{std::random_device{}()};
        InternetAddress            fDestination_;
        Options                    fOptions_;
        size_t                     fICMPPacketSize_;
        Memory::InlineBuffer<byte> fSendPacket_;
#if qStroika_Platform_Windows
        unsigned int fInterfaceIndex_; // Options::fInterfaceIndex, else the interface holding Options::fSourceAddress (Interface::kAnyIndex: neither)
        HANDLE fICMPHandle_;           // Windows' ICMP API's (IcmpCreateFile, Icmp6CreateFile): no raw socket there (@see RunOnce_ICMP_)
#else
        std::uniform_int_distribution<std::mt19937::result_type> fAllUInt16Distribution_{0, numeric_limits<uint16_t>::max ()};
        IO::Network::ConnectionlessSocket::Ptr                   fSocket_; // raw, else an ICMP datagram socket (@see Pinger)
        uint16_t                                                 fNextSequenceNumber_;
#endif
        Time::DurationSeconds fPingTimeout_;
    };

    /**
     */
    struct Pinger::ResultType {
        Duration fPingTime;

        /**
         *  How many hops the reply crossed - a guess, from the hop limit it arrived with (IPv4's TTL, IPv6's hop limit) and the
         *  usual starting values (64, 128, 255). 0 if the OS did not say (Windows does not, for IPv6).
         */
        unsigned int fHopCount{};

        /**
         *  @see Characters::ToString ();
         */
        nonvirtual Characters::String ToString () const;
    };

    /**
     */
    struct SampleOptions {
        Duration     fInterval;
        unsigned int fSampleCount{};

        /**
         *  @see Characters::ToString ();
         */
        nonvirtual Characters::String ToString () const;
    };

    /**
     */
    struct SampleResults {
        optional<Duration>     fMedianPingTime; // excludes timeouts
        optional<unsigned int> fMedianHopCount;
        unsigned int           fExceptionCount{};

        /**
         *  @see Characters::ToString ();
         */
        nonvirtual Characters::String ToString () const;
    };

    /**
     *  \brief Send network packets to the argument internet address (govered by sample Options and optins) - and return the sampled results (e.g. averages)
     *
     *  'options' govern how the pinging is done.
     *
     *  'sampleOptions' govern how the results are statistically processed.
     *
     *  Sample () will summarize most exceptions in Results.
     */
    SampleResults Sample (const InternetAddress& addr, const SampleOptions& sampleOptions = {}, const Options& options = {});

}

/*
 ********************************************************************************
 ***************************** Implementation Details ***************************
 ********************************************************************************
 */
#include "Ping.inl"

#endif /*_Stroika_Frameworks_NetworkMonitor_Ping_h_*/
