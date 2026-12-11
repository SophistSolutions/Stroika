/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#ifndef _Stroika_Framework_SystemPerformance_Instruments_Network_h_
#define _Stroika_Framework_SystemPerformance_Instruments_Network_h_ 1

#include "Stroika/Frameworks/StroikaPreComp.h"

#include <optional>

#include "Stroika/Foundation/Containers/Collection.h"
#include "Stroika/Foundation/Containers/Set.h"
#include "Stroika/Foundation/DataExchange/ObjectVariantMapper.h"
#include "Stroika/Foundation/IO/Network/Interface.h"

#include "Stroika/Frameworks/SystemPerformance/Instrument.h"

/*
 *  \file
 *
 *  \note Code-Status:  <a href="Code-Status.md#Beta">Beta</a>
 *
 *  TODO:
 *      @todo   https://github.com/SophistSolutions/Stroika/issues/613 (STK-479) - Add (elaborated) TCPStats - like we have in Process TCPStats
 */

namespace Stroika::Frameworks::SystemPerformance::Instruments::Network {

    using Containers::Collection;
    using DataExchange::ObjectVariantMapper;

    /**
     *  Note that the total values are 'total ever' while the OS has been running, and the rate values are
     *  averaged over the collection interval.
     *
     *  Each rate is its total's change since the instrument's first capture, or the last that gave rates, over the time between
     *  them - at least Options::fMinimumAveragingInterval. So an instrument's first capture has none, nor has a capture sooner than
     *  that after those totals, nor a total that went back (the OS reset its counter, as it does an adapter's when it is disabled
     *  and enabled again).
     *
     *  Linux and Windows give each interface's bytes, packets, errors and dropped packets, and the host's TCP segments; other
     *  platforms (macOS), none yet.
     */
    struct IOStatistics {
        /**
         *  bytes
         *  The total number of bytes of data transmitted or received by the interface.
         */
        optional<uint64_t> fTotalBytesSent;
        optional<uint64_t> fTotalBytesReceived;

        /**
         *  @todo TBD
         */
        optional<double> fBytesPerSecondSent;
        optional<double> fBytesPerSecondReceived;

        /**
         *  TCP segments received and sent - MIB-II's tcpInSegs + tcpOutSegs, IPv4's and IPv6's together.
         *
         *  \note Host-wide: the OS counts TCP segments for the whole host, not per interface - so only Info::fSummaryIOStatistics
         *        has them, and an InterfaceInfo's are always missing (before Stroika v3.0d26, on Windows, each interface held the
         *        host's rates, and the summary their sum).
         */
        optional<uint64_t> fTotalTCPSegments;
        optional<double>   fTCPSegmentsPerSecond;

        /**
         *  TCP segments retransmitted - MIB-II's tcpRetransSegs, IPv4's and IPv6's together.
         *
         *  \note Host-wide, as fTotalTCPSegments: only Info::fSummaryIOStatistics has them.
         */
        optional<uint64_t> fTotalTCPRetransmittedSegments;
        optional<double>   fTCPRetransmittedSegmentsPerSecond;

        /**
         *  packets
         *  The total number of packets of data transmitted or received by the interface.
         */
        optional<uint64_t> fTotalPacketsSent;
        optional<uint64_t> fTotalPacketsReceived;

        /**
         *  @todo TBD
         */
        optional<double> fPacketsPerSecondSent;
        optional<double> fPacketsPerSecondReceived;

        /**
         *  errs
         *  The total number of transmit or receive errors detected by the device driver.
         */
        optional<uint64_t> fTotalErrors;

        /**
         *  drop
         *  The total number of packets dropped by the device driver.
         */
        optional<uint64_t> fTotalPacketsDropped;

        /**
         *  Utility to accomulate statistics. This simply sums each member, and if one side or the other was missing, it starts at zero.
         *  If both sides missing, the result stays missing.
         */
        nonvirtual IOStatistics& operator+= (const IOStatistics& rhs);

        /**
         *  @see Characters::ToString ();
         */
        nonvirtual String ToString () const;
    };

    /**
     */
    struct InterfaceInfo {

        /**
         */
        using Interface = Foundation::IO::Network::Interface;

        /**
         *  This sub-object contains most of the configuration information about the interface.
         *
         *      @todo replace most of whats below
         */
        Interface fInterface;

        /**
         *  Per interface I/O transfer statistics.
         */
        IOStatistics fIOStatistics;

        /**
         *  @see Characters::ToString ();
         */
        nonvirtual String ToString () const;
    };

    /**
     *  A single captured network status measurement.
     */
    struct Info {
        optional<Collection<InterfaceInfo>> fInterfaces;

        /**
         *  The sum of fInterfaces' statistics, and the host's TCP counts - which no interface has (@see
         *  IOStatistics::fTotalTCPSegments).
         */
        optional<IOStatistics> fSummaryIOStatistics;

        /**
         *  @see Characters::ToString ();
         */
        nonvirtual String ToString () const;
    };

    /**
     *  To control the behavior of the instrument.
     *
     *      @todo add option controlling if we return details and if we return summary
     */
    struct Options {
        /**
         *  To compute averages, the instrument may keep around some earlier snapshots of data. This time interval is regulated by how often
         *  the capture is called (typically the Captureset::'run interval'. However, this value can be used to override that partly, and provide
         *  a minimum time for averaging.
         *
         *  If you call capture more frequently than this interval, some (averaged) items maybe missing from the result.
         *
         *  \pre fMinimumAveragingInterval > 0
         */
        Time::DurationSeconds fMinimumAveragingInterval{1.0s};
    };

    /**
     *  This class is designed to be object-sliced into just the SystemPerformance::Instrument
     * 
     *  \note Constructing the instrument does no capturing (so sb quick/cheap) - capturing starts when you
     *        first call i.Capture()
     */
    struct Instrument : SystemPerformance::Instrument {
    public:
        Instrument (const Options& options = Options{});

    public:
        /**
         *  For Instruments::Network::Info, etc types.
         */
        static const ObjectVariantMapper kObjectVariantMapper;
    };

}

namespace Stroika::Frameworks::SystemPerformance {

    /*
     *  Specialization to improve performance
     */
    template <>
    Instruments::Network::Info Instrument::CaptureOneMeasurement (Range<TimePointSeconds>* outMeasuredAt);

}

/*
 ********************************************************************************
 ***************************** Implementation Details ***************************
 ********************************************************************************
 */

#endif /*_Stroika_Framework_SystemPerformance_Instruments_Network_h_*/
