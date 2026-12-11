/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#include "Stroika/Frameworks/StroikaPreComp.h"

#if qStroika_Platform_Windows
#include <WinSock2.h>

#include <WS2tcpip.h> // before Iphlpapi.h: its netioapi.h declares MIB_IF_ROW2 only after ws2ipdef.h

#include <Iphlpapi.h>
#endif

#include "Stroika/Foundation/Characters/Number.h"
#include "Stroika/Foundation/Characters/ToString.h"
#include "Stroika/Foundation/Containers/Mapping.h"
#include "Stroika/Foundation/Containers/Sequence.h"
#include "Stroika/Foundation/Containers/Set.h"
#include "Stroika/Foundation/DataExchange/Variant/CharacterDelimitedLines/Reader.h"
#include "Stroika/Foundation/DataExchange/Variant/JSON/Writer.h"
#include "Stroika/Foundation/Debug/AssertExternallySynchronizedChecker.h"
#include "Stroika/Foundation/Debug/Assertions.h"
#include "Stroika/Foundation/Debug/Trace.h"
#include "Stroika/Foundation/Execution/ProcessRunner.h"
#include "Stroika/Foundation/Execution/Synchronized.h"
#include "Stroika/Foundation/IO/FileSystem/FileInputStream.h"
#include "Stroika/Foundation/Memory/BlockAllocated.h"
#include "Stroika/Foundation/Streams/BinaryToText.h"
#include "Stroika/Foundation/Streams/InputStream.h"
#include "Stroika/Foundation/Streams/MemoryStream.h"
#include "Stroika/Frameworks/SystemPerformance/Support/InstrumentHelpers.h"

#include "Network.h"

using namespace Stroika::Foundation;
using namespace Stroika::Foundation::Characters::Literals;
using namespace Stroika::Foundation::Containers;
using namespace Stroika::Foundation::DataExchange;
using namespace Stroika::Foundation::Execution;
using namespace Stroika::Foundation::IO::Network;
using namespace Stroika::Foundation::Memory;

using namespace Stroika::Frameworks;
using namespace Stroika::Frameworks::SystemPerformance;

using Characters::Character;
using Containers::Mapping;
using Containers::Sequence;
using Containers::Set;
using Time::DurationSeconds;
using Time::TimePointSeconds;

using Instruments::Network::Info;
using Instruments::Network::InterfaceInfo;
using Instruments::Network::IOStatistics;
using Instruments::Network::Options;

// Set to 1 to turn on aggressive noisy DbgTrace in this module
#define USE_NOISY_TRACE_IN_THIS_MODULE_ 0

#ifndef qSupportProcNet_
#define qSupportProcNet_ qStroika_Platform_Linux
#endif

#if qStroika_Platform_Windows
#pragma comment(lib, "iphlpapi.lib")
#endif

/*
 ********************************************************************************
 *********************** Instruments::Network::IOStatistics *********************
 ********************************************************************************
 */

IOStatistics& IOStatistics::operator+= (const IOStatistics& rhs)
{
    Memory::AccumulateIf (&fTotalBytesSent, rhs.fTotalBytesSent);
    Memory::AccumulateIf (&fTotalBytesReceived, rhs.fTotalBytesReceived);
    Memory::AccumulateIf (&fBytesPerSecondSent, rhs.fBytesPerSecondSent);
    Memory::AccumulateIf (&fBytesPerSecondReceived, rhs.fBytesPerSecondReceived);
    Memory::AccumulateIf (&fTotalTCPSegments, rhs.fTotalTCPSegments);
    Memory::AccumulateIf (&fTCPSegmentsPerSecond, rhs.fTCPSegmentsPerSecond);
    Memory::AccumulateIf (&fTotalTCPRetransmittedSegments, rhs.fTotalTCPRetransmittedSegments);
    Memory::AccumulateIf (&fTCPRetransmittedSegmentsPerSecond, rhs.fTCPRetransmittedSegmentsPerSecond);
    Memory::AccumulateIf (&fTotalPacketsSent, rhs.fTotalPacketsSent);
    Memory::AccumulateIf (&fTotalPacketsReceived, rhs.fTotalPacketsReceived);
    Memory::AccumulateIf (&fPacketsPerSecondSent, rhs.fPacketsPerSecondSent);
    Memory::AccumulateIf (&fPacketsPerSecondReceived, rhs.fPacketsPerSecondReceived);
    Memory::AccumulateIf (&fTotalErrors, rhs.fTotalErrors);
    Memory::AccumulateIf (&fTotalPacketsDropped, rhs.fTotalPacketsDropped);
    return *this;
}

/*
 ********************************************************************************
 ******************* Instruments::Network::IOStatistics *************************
 ********************************************************************************
 */

String Instruments::Network::IOStatistics::ToString () const
{
    return DataExchange::Variant::JSON::Writer{}.WriteAsString (Network::Instrument::kObjectVariantMapper.FromObject (*this));
}

/*
********************************************************************************
********************** Instruments::Network::Info ******************************
********************************************************************************
*/

String Instruments::Network::Info::ToString () const
{
    return DataExchange::Variant::JSON::Writer{}.WriteAsString (Network::Instrument::kObjectVariantMapper.FromObject (*this));
}

/*
********************************************************************************
********************** Instruments::Network::InterfaceInfo *********************
********************************************************************************
*/

String Instruments::Network::InterfaceInfo::ToString () const
{
    return DataExchange::Variant::JSON::Writer{}.WriteAsString (Network::Instrument::kObjectVariantMapper.FromObject (*this));
}

namespace {
    template <typename CONTEXT>
    using InstrumentRepBase_ = SystemPerformance::Support::InstrumentRep_COMMON<Options, CONTEXT>;

    struct _Context : SystemPerformance::Support::Context {
        // The totals as of the capture before - each interface's, and the host's TCP ones: the rates are averaged from them
        struct Totals {
            Mapping<String, IOStatistics> fInterfaces; // by fInterfaceID
            IOStatistics                  fHostTCP;
            TimePointSeconds              fAt;
        };
        optional<Totals> fLast;
    };

    // The rate a total grew at, from was to now; none if either is missing, or it went back (the OS's counter was reset - as an
    // adapter's is when it is disabled and enabled again)
    optional<double> Rate_ (optional<uint64_t> was, optional<uint64_t> now, DurationSeconds over)
    {
        if (was and now and *was <= *now) {
            return static_cast<double> (*now - *was) / over.count ();
        }
        return nullopt;
    }

    // Each rate in stats, from its total's change since was - over the time between them
    void SetRates_ (const IOStatistics& was, DurationSeconds over, IOStatistics* stats)
    {
        RequireNotNull (stats);
        stats->fBytesPerSecondReceived            = Rate_ (was.fTotalBytesReceived, stats->fTotalBytesReceived, over);
        stats->fBytesPerSecondSent                = Rate_ (was.fTotalBytesSent, stats->fTotalBytesSent, over);
        stats->fPacketsPerSecondReceived          = Rate_ (was.fTotalPacketsReceived, stats->fTotalPacketsReceived, over);
        stats->fPacketsPerSecondSent              = Rate_ (was.fTotalPacketsSent, stats->fTotalPacketsSent, over);
        stats->fTCPSegmentsPerSecond              = Rate_ (was.fTotalTCPSegments, stats->fTotalTCPSegments, over);
        stats->fTCPRetransmittedSegmentsPerSecond = Rate_ (was.fTotalTCPRetransmittedSegments, stats->fTotalTCPRetransmittedSegments, over);
    }
}

#if qStroika_Platform_POSIX
namespace {
    struct InstrumentRep_POSIX_ : InstrumentRepBase_<_Context> {

        using InstrumentRepBase_<_Context>::InstrumentRepBase_;

        // Each interface, with its totals
        Collection<InterfaceInfo> _ReadInterfaces ()
        {
            Collection<InterfaceInfo> result;
#if qSupportProcNet_
            // Some Linux builds may not have all (any) of the /proc stuff mounted (e.g. WSL 1)
            IgnoreExceptionsExceptThreadAbortForCall (Read_proc_net_dev_ (&result));
#endif
            return result;
        }
        // The host's TCP totals
        IOStatistics _ReadHostTCP ()
        {
            IOStatistics result;
#if qSupportProcNet_
            IgnoreExceptionsExceptThreadAbortForCall (Read_proc_net_snmp_ (&result));
#endif
            return result;
        }
#if qSupportProcNet_
        void Read_proc_net_dev_ (Collection<InterfaceInfo>* interfaceResults)
        {
            SystemInterfacesMgr systemInterfacesMgr;
            RequireNotNull (interfaceResults);
            DataExchange::Variant::CharacterDelimitedLines::Reader reader{{':', ' ', '\t'}};
            static const filesystem::path                          kProcFileName_{"/proc/net/dev"};
            //static    const String kProcFileName_ { L"c:\\Sandbox\\VMSharedFolder\\proc-net-dev"sv };
            // Note - /procfs files always unseekable
            unsigned int nLine  = 0;
            unsigned int n2Skip = 2;
            for (const Sequence<String>& line :
                 reader.ReadMatrix (IO::FileSystem::FileInputStream::New (kProcFileName_, IO::FileSystem::FileInputStream::eNotSeekable))) {
                if constexpr (USE_NOISY_TRACE_IN_THIS_MODULE_) {
                    DbgTrace ("in Instruments::Network::Info capture_ linesize={}, line[0]={}"_f, line.size (), line.empty () ? ""_k : line[0]);
                }
                ++nLine;
                if (n2Skip > 0) {
                    --n2Skip;
                    continue;
                }
                if (line.size () >= 17) {
                    constexpr int kOffset2XMit_ = 8;
                    InterfaceInfo ii;
                    if (auto info = systemInterfacesMgr.GetById (line[0])) {
                        ii.fInterface = *info;
                    }
                    else {
                        ii.fInterface.fInterfaceID  = line[0];
                        ii.fInterface.fFriendlyName = line[0];
                    }
                    ii.fIOStatistics.fTotalBytesReceived = Characters::Number::ParseQuietly<uint64_t> (line[1]).value_or (0);
                    ii.fIOStatistics.fTotalBytesSent = Characters::Number::ParseQuietly<uint64_t> (line[kOffset2XMit_ + 1]).value_or (0);
                    ii.fIOStatistics.fTotalPacketsReceived = Characters::Number::ParseQuietly<uint64_t> (line[2]).value_or (0);
                    ii.fIOStatistics.fTotalPacketsSent = Characters::Number::ParseQuietly<uint64_t> (line[kOffset2XMit_ + 2]).value_or (0);
                    ii.fIOStatistics.fTotalErrors      = Characters::Number::ParseQuietly<uint64_t> (line[3]).value_or (0) +
                                                         Characters::Number::ParseQuietly<uint64_t> (line[kOffset2XMit_ + 3]).value_or (0);
                    ii.fIOStatistics.fTotalPacketsDropped = Characters::Number::ParseQuietly<uint64_t> (line[4]).value_or (0) +
                                                            Characters::Number::ParseQuietly<uint64_t> (line[kOffset2XMit_ + 4]).value_or (0);
                    interfaceResults->Add (ii);
                }
                else {
                    DbgTrace ("Line {} bad in file {}"_f, nLine, kProcFileName_);
                }
            }
        }
        void Read_proc_net_netstat_ (IOStatistics* accumSummary)
        {
            AssertNotReached (); // don't use this for now
            RequireNotNull (accumSummary);
            DataExchange::Variant::CharacterDelimitedLines::Reader reader{{' ', '\t'}};
            static const filesystem::path                          kProcFileName_{"/proc/net/netstat"};
            // Note - /procfs files always unseekable
            bool                    firstTime = true;
            Mapping<String, size_t> labelMap;
            for (const Sequence<String>& line :
                 reader.ReadMatrix (IO::FileSystem::FileInputStream::New (kProcFileName_, IO::FileSystem::FileInputStream::eNotSeekable))) {
                if constexpr (USE_NOISY_TRACE_IN_THIS_MODULE_) {
                    DbgTrace ("in Instruments::Network::Info Read_proc_net_netstat_ linesize={}, line[0]={}"_f, line.size (),
                              line.empty () ? ""_k : line[0]);
                }
                if (line.size () >= 2 and line[0].Trim () == "TcpExt:"sv) {
                    if (firstTime) {
                        size_t idx = 0;
                        for (const String& i : line) {
                            labelMap.Add (i.Trim (), idx++);
                        }
                        firstTime = false;
                    }
                    else {
                        // @todo must sum several fields - NYI
                        if (auto oTCPSynRetransIdx = labelMap.Lookup ("TCPSynRetrans"sv)) {
                            if (*oTCPSynRetransIdx < line.length ()) {
                                uint64_t TCPSynRetrans = Characters::Number::ParseQuietly<uint64_t> (line[*oTCPSynRetransIdx]).value_or (0);
                                accumSummary->fTotalTCPRetransmittedSegments = TCPSynRetrans;
                            }
                        }
                    }
                }
            }
        }
        void Read_proc_net_snmp_ (IOStatistics* accumSummary)
        {
            RequireNotNull (accumSummary);
            DataExchange::Variant::CharacterDelimitedLines::Reader reader{{' ', '\t'}};
            static const filesystem::path                          kProcFileName_{"/proc/net/snmp"sv};
            // Note - /procfs files always unseekable
            bool                    firstTime = true;
            Mapping<String, size_t> labelMap;
            optional<uint64_t>      totalTCPSegments;
            for (const Sequence<String>& line :
                 reader.ReadMatrix (IO::FileSystem::FileInputStream::New (kProcFileName_, IO::FileSystem::FileInputStream::eNotSeekable))) {
                if constexpr (USE_NOISY_TRACE_IN_THIS_MODULE_) {
                    DbgTrace ("in Instruments::Network::Info Read_proc_net_snmp_ linesize={}, line[0]={}"_f, line.size (),
                              line.empty () ? ""_k : line[0]);
                }
                if (line.size () >= 2 and line[0].Trim () == "Tcp:"sv) {
                    if (firstTime) {
                        size_t idx = 0;
                        for (const String& i : line) {
                            labelMap.Add (i.Trim (), idx++);
                        }
                        firstTime = false;
                    }
                    else {
                        static const String kInSegs_{"InSegs"sv};
                        static const String kOutSegs_{"OutSegs"sv};
                        static const String kRetransSegs_{"RetransSegs"sv};
                        if (auto idx = labelMap.Lookup (kInSegs_)) {
                            if (*idx < line.length ()) {
                                Memory::AccumulateIf (&totalTCPSegments, Characters::Number::ParseQuietly<uint64_t> (line[*idx]).value_or (0));
                            }
                        }
                        if (auto idx = labelMap.Lookup (kOutSegs_)) {
                            if (*idx < line.length ()) {
                                Memory::AccumulateIf (&totalTCPSegments, Characters::Number::ParseQuietly<uint64_t> (line[*idx]).value_or (0));
                            }
                        }
                        if (auto idx = labelMap.Lookup (kRetransSegs_)) {
                            if (*idx < line.length ()) {
                                accumSummary->fTotalTCPRetransmittedSegments = Characters::Number::ParseQuietly<uint64_t> (line[*idx]).value_or (0);
                            }
                        }
                    }
                }
            }
            Memory::CopyToIf (&accumSummary->fTotalTCPSegments, totalTCPSegments);
        }
#endif
    };
}
#endif

#if qStroika_Platform_Windows
namespace {
    struct InstrumentRep_Windows_ : InstrumentRepBase_<_Context> {

        using InstrumentRepBase_<_Context>::InstrumentRepBase_;

        // Each interface, with its totals: GetIfEntry2's (MIB_IF_ROW2)
        Collection<InterfaceInfo> _ReadInterfaces ()
        {
            Collection<InterfaceInfo> result;
            for (const Interface& i : SystemInterfacesMgr{}.GetAll ()) {
                InterfaceInfo ii{.fInterface = i};
                if (i.fIndex) {
                    MIB_IF_ROW2 row{};
                    row.InterfaceIndex = i.fIndex->GetNumber (); // read just now, with the interface (@see InterfaceIndex's RACE note)
                    if (::GetIfEntry2 (&row) == NO_ERROR) {
                        IOStatistics& s         = ii.fIOStatistics;
                        s.fTotalBytesReceived   = row.InOctets;
                        s.fTotalBytesSent       = row.OutOctets;
                        s.fTotalPacketsReceived = row.InUcastPkts + row.InNUcastPkts;
                        s.fTotalPacketsSent     = row.OutUcastPkts + row.OutNUcastPkts;
                        s.fTotalErrors          = row.InErrors + row.OutErrors;
                        s.fTotalPacketsDropped  = row.InDiscards + row.OutDiscards;
                    }
                }
                result.Add (ii);
            }
            return result;
        }
        // The host's TCP totals - IPv4's and IPv6's
        IOStatistics _ReadHostTCP ()
        {
            IOStatistics result;
            for (ULONG family : {AF_INET, AF_INET6}) {
                MIB_TCPSTATS2 stats{};
                if (::GetTcpStatisticsEx2 (&stats, family) == NO_ERROR) { // not for IPv6 where it is not installed
                    Memory::AccumulateIf (&result.fTotalTCPSegments, stats.dw64InSegs + stats.dw64OutSegs);
                    Memory::AccumulateIf (&result.fTotalTCPRetransmittedSegments, uint64_t{stats.dwRetransSegs});
                }
            }
            return result;
        }
    };
}
#endif

namespace {
    const MeasurementType kNetworkInterfacesMeasurement_ = MeasurementType{L"Network-Interfaces"sv};
}

namespace {
    struct NetworkInstrumentRep_
#if qStroika_Platform_POSIX
        : InstrumentRep_POSIX_
#elif qStroika_Platform_Windows
        : InstrumentRep_Windows_
#else
        : InstrumentRepBase_<_Context>
#endif
    {
#if qStroika_Platform_POSIX
        using inherited = InstrumentRep_POSIX_;
#elif qStroika_Platform_Windows
        using inherited = InstrumentRep_Windows_;
#else
        using inherited = InstrumentRepBase_<_Context>;
#endif
        NetworkInstrumentRep_ (const Options& options, const shared_ptr<_SynchronizedContext>& context = MakeSharedPtr<_SynchronizedContext> ())
            : inherited{options, context}
        {
            Require (_fOptions.fMinimumAveragingInterval > 0s);
        }
        virtual MeasurementSet Capture () override
        {
            Debug::TraceContextBumper ctx{"SystemPerformance::Instrument...Network...NetworkInstrumentRep_::Capture ()"};
            MeasurementSet            results;
            Measurement m{kNetworkInterfacesMeasurement_,
                          Instruments::Network::Instrument::kObjectVariantMapper.FromObject (Capture_Raw (&results.fMeasuredAt))};
            results.fMeasurements.Add (m);
            return results;
        }
        nonvirtual Info Capture_Raw (Range<TimePointSeconds>* outMeasuredAt)
        {
            auto before         = _GetCaptureContextTime ();
            Info rawMeasurement = _InternalCapture ();
            if (outMeasuredAt != nullptr) {
                using Traversal::Openness;
                *outMeasuredAt = Range<TimePointSeconds> (before, _GetCaptureContextTime (), Openness::eClosed, Openness::eClosed);
            }
            return rawMeasurement;
        }
        virtual unique_ptr<IRep> Clone () const override
        {
            return make_unique<NetworkInstrumentRep_> (_fOptions, _fContext);
        }
        Instruments::Network::Info _InternalCapture ()
        {
            AssertExternallySynchronizedChecker::WriteContext declareContext{*this};
#if USE_NOISY_TRACE_IN_THIS_MODULE_
            Debug::TraceContextBumper ctx{"Instruments::Network::capture_"};
#endif
            Collection<InterfaceInfo> interfaces = inherited::_ReadInterfaces ();
            IOStatistics              hostTCP    = inherited::_ReadHostTCP ();
            TimePointSeconds          now        = Time::GetTickCount ();

            Synchronized<_Context>::WriteLock contextLock = _fContext->rwget ();
            _Context&                         context     = contextLock.rwref ();
            // the rates are averaged since the capture before - if that was at least fMinimumAveragingInterval ago
            const _Context::Totals* was = context.fLast and now - context.fLast->fAt >= _fOptions.fMinimumAveragingInterval ? &*context.fLast : nullptr;
            Collection<InterfaceInfo>     results;
            Mapping<String, IOStatistics> totals;
            IOStatistics                  summary;
            for (InterfaceInfo ii : interfaces) {
                if (was != nullptr) {
                    if (optional<IOStatistics> o = was->fInterfaces.Lookup (ii.fInterface.fInterfaceID)) {
                        SetRates_ (*o, now - was->fAt, &ii.fIOStatistics);
                    }
                }
                totals.Add (ii.fInterface.fInterfaceID, ii.fIOStatistics);
                summary += ii.fIOStatistics;
                results.Add (ii);
            }
            if (was != nullptr) {
                SetRates_ (was->fHostTCP, now - was->fAt, &hostTCP);
            }
            summary += hostTCP; // the TCP counts are the host's, not any interface's (@see IOStatistics::fTotalTCPSegments)
            context.fLast = _Context::Totals{totals, hostTCP, now};
            _NoteCompletedCapture (context, now);
            return Info{results, summary};
        }
    };
}

/*
 ********************************************************************************
 ********************** Instruments::Network::Instrument ************************
 ********************************************************************************
 */

const ObjectVariantMapper Instruments::Network::Instrument::kObjectVariantMapper = [] () -> ObjectVariantMapper {
    ObjectVariantMapper mapper;
    mapper.Add (mapper.MakeCommonSerializer_NamedEnumerations<Interface::Type> ());
    mapper.AddCommonType<optional<Interface::Type>> ();
    mapper.Add (mapper.MakeCommonSerializer_NamedEnumerations<Interface::Status> ());
    mapper.AddCommonType<Set<Interface::Status>> ();
    mapper.AddCommonType<optional<Set<Interface::Status>>> ();
    mapper.AddClass<Interface::VLANInfo> ({
        {"ID"sv, &Interface::VLANInfo::fID},
        {"Parent-Interface-ID"sv, &Interface::VLANInfo::fParentInterfaceID},
    });
    mapper.AddCommonType<optional<Interface::VLANInfo>> ();
    mapper.AddClass<InterfaceInfo::Interface> ({
        {"Interface-ID"sv, &InterfaceInfo::Interface::fInterfaceID},
        {"Friendly-Name"sv, &InterfaceInfo::Interface::fFriendlyName},
        {"Description"sv, &InterfaceInfo::Interface::fDescription},
        {"Interface-Type"sv, &InterfaceInfo::Interface::fType},
        {"Host-Internal"sv, &InterfaceInfo::Interface::fHostInternal},
        {"Hardware-Address"sv, &InterfaceInfo::Interface::fHardwareAddress},
        {"VLAN"sv, &InterfaceInfo::Interface::fVLANInfo},
        {"Interface-Status"sv, &InterfaceInfo::Interface::fStatus},
        {"Transmit-Speed-Baud"sv, &InterfaceInfo::Interface::fTransmitSpeedBaud},
        {"Receive-Link-Speed-Baud"sv, &InterfaceInfo::Interface::fReceiveLinkSpeedBaud},
        // TODO ADD:
        //Containers::Set<InternetAddress>            fBindings;
    });
    mapper.AddClass<IOStatistics> ({
        {"Total-Bytes-Sent"sv, &IOStatistics::fTotalBytesSent},
        {"Total-Bytes-Received"sv, &IOStatistics::fTotalBytesReceived},
        {"Bytes-Per-Second-Sent"sv, &IOStatistics::fBytesPerSecondSent},
        {"Bytes-Per-Second-Received"sv, &IOStatistics::fBytesPerSecondReceived},
        {"Total-TCP-Segments"sv, &IOStatistics::fTotalTCPSegments},
        {"TCP-Segments-Per-Second"sv, &IOStatistics::fTCPSegmentsPerSecond},
        {"Total-TCP-Retransmitted-Segments"sv, &IOStatistics::fTotalTCPRetransmittedSegments},
        {"TCP-Retransmitted-Segments-Per-Second"sv, &IOStatistics::fTCPRetransmittedSegmentsPerSecond},
        {"Total-Packets-Sent"sv, &IOStatistics::fTotalPacketsSent},
        {"Total-Packets-Received"sv, &IOStatistics::fTotalPacketsReceived},
        {"Packets-Per-Second-Sent"sv, &IOStatistics::fPacketsPerSecondSent},
        {"Packets-Per-Second-Received"sv, &IOStatistics::fPacketsPerSecondReceived},
        {"Total-Errors"sv, &IOStatistics::fTotalErrors},
        {"Total-Packets-Dropped"sv, &IOStatistics::fTotalPacketsDropped},
    });
    mapper.AddClass<InterfaceInfo> ({
        {"Interface"sv, &InterfaceInfo::fInterface},
        {"IO-Statistics"sv, &InterfaceInfo::fIOStatistics},
    });
    mapper.AddCommonType<Collection<InterfaceInfo>> ();
    mapper.AddCommonType<optional<Collection<InterfaceInfo>>> ();
    mapper.AddCommonType<optional<IOStatistics>> ();
    mapper.AddClass<Info> ({
        {"Interfaces"sv, &Info::fInterfaces},
        {"Summary-IO-Statistics"sv, &Info::fSummaryIOStatistics},
    });
    return mapper;
}();

Instruments::Network::Instrument::Instrument (const Options& options)
    : SystemPerformance::Instrument{InstrumentNameType{"Network"sv},
                                    make_unique<NetworkInstrumentRep_> (options),
                                    {kNetworkInterfacesMeasurement_},
                                    {KeyValuePair<type_index, MeasurementType>{typeid (Info), kNetworkInterfacesMeasurement_}},
                                    kObjectVariantMapper}
{
}

/*
 ********************************************************************************
 ********* SystemPerformance::Instrument::CaptureOneMeasurement *****************
 ********************************************************************************
 */

template <>
Instruments::Network::Info SystemPerformance::Instrument::CaptureOneMeasurement (Range<TimePointSeconds>* outMeasuredAt)
{
    Debug::TraceContextBumper ctx{"SystemPerformance::Instrument::CaptureOneMeasurement<Network::Info>"};
    NetworkInstrumentRep_*    myCap = dynamic_cast<NetworkInstrumentRep_*> (fCaptureRep_.get ());
    AssertNotNull (myCap);
    return myCap->Capture_Raw (outMeasuredAt);
}
