/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#ifndef _Stroika_Frameworks_NetworkMonitor_Traceroute_h_
#define _Stroika_Frameworks_NetworkMonitor_Traceroute_h_ 1

#include "Stroika/Frameworks/StroikaPreComp.h"

#include "Stroika/Foundation/Containers/Sequence.h"
#include "Stroika/Foundation/IO/Network/Interface.h"
#include "Stroika/Foundation/IO/Network/InternetAddress.h"
#include "Stroika/Foundation/IO/Network/InternetProtocol/ICMP.h"
#include "Stroika/Foundation/IO/Network/InternetProtocol/IP.h"
#include "Stroika/Foundation/Time/Duration.h"
#include "Stroika/Foundation/Traversal/Range.h"

/**
 *
 *  \note Code-Status:  <a href="Code-Status.md#Beta">Beta</a>
 *
 */

namespace Stroika::Frameworks::NetworkMonitor::Traceroute {

    using namespace Stroika::Foundation;

    using Characters::String;
    using Containers::Sequence;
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
        static const inline Duration kDefaultTimeout{1.0s};

        /**
         *  time after a single ping is sent before we treat the ping as having timed out 
         *  (so not total time if multiple samples taken).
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
        static constexpr Traversal::Range<size_t> kAllowedICMPPayloadSizeRange{
            0,
            numeric_limits<uint16_t>::max () -
                (sizeof (IO::Network::InternetProtocol::ICMP::V4::PacketHeader) + sizeof (IO::Network::InternetProtocol::IP::V4::PacketHeader)),
            Traversal::Openness::eClosed, Traversal::Openness::eClosed};

        /**
         *  \not including ICMP nor IP header overhead.
         */
        size_t fPacketPayloadSize{kDefaultPayloadSize};

        /**
         *  The interface the probes go out by (Interface::kAnyIndex: the one the OS's routing table picks) - @see
         *  Ping::Options::fInterfaceIndex
         */
        unsigned int fInterfaceIndex{IO::Network::Interface::kAnyIndex};

        /**
         *  The address the probes are sent from - and, given without fInterfaceIndex, the interface: the one holding it - @see
         *  Ping::Options::fSourceAddress
         */
        optional<InternetAddress> fSourceAddress;

        /**
         */
        struct SampleInfo {
            Duration     fInterval;
            unsigned int fSampleCount{};

            /**
             *  @see Characters::ToString ();
             */
            nonvirtual Characters::String ToString () const;
        };
        /**
         *  Default to ONE sample, so we get immediate exception results.
         */
        optional<SampleInfo> fSampleInfo;

        /**
         *  @see Characters::ToString ();
         */
        nonvirtual Characters::String ToString () const;
    };

    /**
     */
    struct Hop {
        optional<Duration> fTime; // nullopt: no answer (a timeout)
        InternetAddress    fAddress;

        /**
         *  @see Characters::ToString ();
         */
        nonvirtual String ToString () const;
    };

    /**
     */
    Sequence<Hop> Run (const InternetAddress& addr, const Options& options = {});
    void          Run (const InternetAddress& addr, function<void (Hop)> perHopCallback, const Options& options = {});

}

/*
 ********************************************************************************
 ***************************** Implementation Details ***************************
 ********************************************************************************
 */
#include "Traceroute.inl"

#endif /*_Stroika_Frameworks_NetworkMonitor_Traceroute_h_*/
