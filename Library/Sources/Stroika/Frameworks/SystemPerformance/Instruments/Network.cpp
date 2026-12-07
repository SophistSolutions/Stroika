/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#include "Stroika/Frameworks/StroikaPreComp.h"

#if qStroika_Platform_Windows
#include <WinSock2.h>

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

#if qStroika_Platform_Windows
#include "Stroika/Foundation/Execution/Platform/Windows/Exception.h"
#endif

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
using Instruments::Network::IOStatistics;
using Instruments::Network::Options;

// Set to 1 to turn on aggressive noisy DbgTrace in this module
#define USE_NOISY_TRACE_IN_THIS_MODULE_ 0

#ifndef qUseWMICollectionSupport_
#define qUseWMICollectionSupport_ qStroika_Platform_Windows
#endif

#ifndef qSupportProcNet_
#define qSupportProcNet_ qStroika_Platform_Linux
#endif

#if qUseWMICollectionSupport_
#include "Stroika/Frameworks/SystemPerformance/Support/WMICollector.h"

using SystemPerformance::Support::WMICollector;
#endif

#if qUseWMICollectionSupport_
namespace {
    const String kBytesReceivedPerSecond_{"Bytes Received/sec"sv};
    const String kBytesSentPerSecond_{"Bytes Sent/sec"sv};
    const String kPacketsReceivedPerSecond_{"Packets Received/sec"sv};
    const String kPacketsSentPerSecond_{"Packets Sent/sec"sv};
    const String kTCPSegmentsPerSecond_{"Segments/sec"sv};
    const String kSegmentsRetransmittedPerSecond_{"Segments Retransmitted/sec"sv};
}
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
}

#if qStroika_Platform_POSIX
namespace {
    struct Last {
        uint64_t         fTotalBytesReceived;
        uint64_t         fTotalBytesSent;
        uint64_t         fTotalPacketsReceived;
        uint64_t         fTotalPacketsSent;
        TimePointSeconds fAt;
    };
    struct LastSum {
        uint64_t         fTotalTCPSegments;
        uint64_t         fTotalTCPRetransmittedSegments;
        TimePointSeconds fAt;
    };

    struct _Context : SystemPerformance::Support::Context {
        Mapping<String, Last> fLast;
        optional<LastSum>     fLastSum;
    };

    struct InstrumentRep_POSIX_ : InstrumentRepBase_<_Context> {

        using InstrumentRepBase_<_Context>::InstrumentRepBase_;

        Instruments::Network::Info _InternalCapture ()
        {
            using Instruments::Network::Info;
            using Instruments::Network::InterfaceInfo;

            Collection<InterfaceInfo> interfaceResults;
            IOStatistics              accumSummary;
#if qSupportProcNet_
            // Some Linux builds may not have all (any) of the /proc stuff mounted (e.g. WSL 1)
            IgnoreExceptionsExceptThreadAbortForCall (Read_proc_net_dev_ (&interfaceResults, &accumSummary));
            IgnoreExceptionsExceptThreadAbortForCall (Read_proc_net_snmp_ (&accumSummary));
#endif

            TimePointSeconds                  now         = Time::GetTickCount ();
            Synchronized<_Context>::WriteLock contextLock = _fContext->rwget ();
            _Context*                         context     = &contextLock.rwref ();
            if (context->fLastSum and accumSummary.fTotalTCPSegments) {
                Time::DurationSeconds timespan{now - context->fLastSum->fAt};
                if (timespan >= _fOptions.fMinimumAveragingInterval) {
                    accumSummary.fTCPSegmentsPerSecond =
                        (NullCoalesce (accumSummary.fTotalTCPSegments) - context->fLastSum->fTotalTCPSegments) / timespan.count ();
                }
            }
            if (context->fLastSum and accumSummary.fTotalTCPRetransmittedSegments) {
                Time::DurationSeconds timespan{now - context->fLastSum->fAt};
                if (timespan >= _fOptions.fMinimumAveragingInterval) {
                    accumSummary.fTCPRetransmittedSegmentsPerSecond =
                        (NullCoalesce (accumSummary.fTotalTCPRetransmittedSegments) - context->fLastSum->fTotalTCPRetransmittedSegments) /
                        timespan.count ();
                }
            }
            if (accumSummary.fTotalTCPSegments and accumSummary.fTotalTCPRetransmittedSegments) {
                context->fLastSum = LastSum{*accumSummary.fTotalTCPSegments, *accumSummary.fTotalTCPRetransmittedSegments, now};
            }
            _NoteCompletedCapture (*context);
            return Info{interfaceResults, accumSummary};
        }
#if qSupportProcNet_
        void Read_proc_net_dev_ (Collection<Instruments::Network::InterfaceInfo>* interfaceResults, IOStatistics* accumSummary)
        {
            SystemInterfacesMgr systemInterfacesMgr;
            using Instruments::Network::InterfaceInfo;
            RequireNotNull (interfaceResults);
            RequireNotNull (accumSummary);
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
                    ii.fIOStatistics.fTotalPacketsReceived = Characters::Number::ParseQuietly<uint64_t> (line[kOffset2XMit_ + 2]).value_or (0);
                    ii.fIOStatistics.fTotalPacketsSent = Characters::Number::ParseQuietly<uint64_t> (line[2]).value_or (0);
                    ii.fIOStatistics.fTotalErrors      = Characters::Number::ParseQuietly<uint64_t> (line[3]).value_or (0) +
                                                         Characters::Number::ParseQuietly<uint64_t> (line[kOffset2XMit_ + 3]).value_or (0);
                    ii.fIOStatistics.fTotalPacketsDropped = Characters::Number::ParseQuietly<uint64_t> (line[4]).value_or (0) +
                                                            Characters::Number::ParseQuietly<uint64_t> (line[kOffset2XMit_ + 4]).value_or (0);

                    TimePointSeconds now = Time::GetTickCount ();
                    if (auto o = _fContext->cget ()->fLast.Lookup (ii.fInterface.fInterfaceID)) {
                        DurationSeconds scanTime = now - o->fAt;
                        if (scanTime > _fOptions.fMinimumAveragingInterval) {
                            ii.fIOStatistics.fBytesPerSecondReceived =
                                (*ii.fIOStatistics.fTotalBytesReceived - o->fTotalBytesReceived) / scanTime.count ();
                            ii.fIOStatistics.fBytesPerSecondSent = (*ii.fIOStatistics.fTotalBytesSent - o->fTotalBytesSent) / scanTime.count ();
                            ii.fIOStatistics.fPacketsPerSecondReceived =
                                (*ii.fIOStatistics.fTotalPacketsReceived - o->fTotalPacketsReceived) / scanTime.count ();
                            ii.fIOStatistics.fPacketsPerSecondSent =
                                (*ii.fIOStatistics.fTotalPacketsReceived - o->fTotalPacketsReceived) / scanTime.count ();
                        }
                    }
                    (*accumSummary) += ii.fIOStatistics;
                    interfaceResults->Add (ii);
                    _fContext->rwget ()->fLast.Add (ii.fInterface.fInterfaceID,
                                                    Last{*ii.fIOStatistics.fTotalBytesReceived, *ii.fIOStatistics.fTotalBytesSent,
                                                         *ii.fIOStatistics.fTotalPacketsReceived, *ii.fIOStatistics.fTotalPacketsSent, now});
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
    struct _Context : SystemPerformance::Support::Context {
#if qUseWMICollectionSupport_
        WMICollector fNetworkWMICollector_{
            "Network Interface"sv, {}, {kBytesReceivedPerSecond_, kBytesSentPerSecond_, kPacketsReceivedPerSecond_, kPacketsSentPerSecond_}};
        WMICollector fTCPv4WMICollector_{"TCPv4"sv, {}, {kTCPSegmentsPerSecond_, kSegmentsRetransmittedPerSecond_}};
        WMICollector fTCPv6WMICollector_{"TCPv6"sv, {}, {kTCPSegmentsPerSecond_, kSegmentsRetransmittedPerSecond_}};
        Set<String>  fAvailableInstances_{fNetworkWMICollector_.GetAvailableInstances ()};
#endif
    };

    struct InstrumentRep_Windows_ : InstrumentRepBase_<_Context> {

        InstrumentRep_Windows_ (const Options& options, const shared_ptr<_SynchronizedContext>& context)
            : InstrumentRepBase_<_Context>{options, context}
        {
#if qUseWMICollectionSupport_
            if constexpr (USE_NOISY_TRACE_IN_THIS_MODULE_) {
                Debug::TraceContextBumper ctx{"ALL WMI Network Avialable instances"};
                Set<String>               availableInstances = _fContext->cget ()->fAvailableInstances_;
                for (const String& i : availableInstances) {
                    DbgTrace ("wmiInstanceName='{}'"_f, i);
                }
            }
#endif
        }

        Instruments::Network::Info _InternalCapture ()
        {
            using Instruments::Network::Info;
            using Instruments::Network::InterfaceInfo;
            using IO::Network::Interface;

            Info                      result;
            Collection<InterfaceInfo> interfaceResults;
            IOStatistics              accumSummary;
            SystemInterfacesMgr       systemInterfacesMgr;
            Iterable<Interface>       networkInterfacs{systemInterfacesMgr.GetAll ()};
#if qUseWMICollectionSupport_
            _fContext->rwget ()->fNetworkWMICollector_.Collect ();
            _fContext->rwget ()->fTCPv4WMICollector_.Collect ();
            _fContext->rwget ()->fTCPv6WMICollector_.Collect ();
#endif
            {
                for (const IO::Network::Interface& networkInterface : networkInterfacs) {
                    InterfaceInfo ii;
#if 0
                    ii.fInterfaceID = networkInterface.fInterfaceID;
                    ii.fDisplayName = networkInterface.fFriendlyName;
                    ii.fInterfaceType = networkInterface.fType;
                    ii.fInterfaceStatus = networkInterface.fStatus;
#endif
                    ii.fInterface = networkInterface;
#if qUseWMICollectionSupport_
                    Read_WMI_ (networkInterface, &ii);
#endif
                    accumSummary += ii.fIOStatistics;
                    interfaceResults.Add (move (ii));
                }
            }
            result.fInterfaces = interfaceResults;
            {
                MIB_IPSTATS stats{}; // maybe more useful stats we could pull out of this?
                Execution::Platform::Windows::ThrowIfNot_NO_ERROR (::GetIpStatistics (&stats));
                accumSummary.fTotalPacketsReceived = stats.dwInReceives;
                accumSummary.fTotalPacketsSent     = stats.dwOutRequests;
            }
            result.fSummaryIOStatistics = accumSummary;
            _NoteCompletedCapture ();
            return result;
        }
#if qUseWMICollectionSupport_
        void Read_WMI_ (const IO::Network::Interface& iFace, Instruments::Network::InterfaceInfo* updateResult)
        {
#if USE_NOISY_TRACE_IN_THIS_MODULE_
            Debug::TraceContextBumper ctx{"Instruments::Network::....Read_WMI_"};
#endif
            /*
             *  @todo - this mapping of descriptions to WMI instance names is an INCREDIBLE KLUDGE. Not sure how to do this properly.
             *          a research question.
             *          --LGP 2015-04-16
             */
            String wmiInstanceName = NullCoalesce (iFace.fDescription).ReplaceAll ("("sv, "["sv).ReplaceAll (")"sv, "]"sv).ReplaceAll ("#"sv, "_"sv);

            if constexpr (USE_NOISY_TRACE_IN_THIS_MODULE_) {
                DbgTrace ("iFace.fDescription='{}'"_f, NullCoalesce (iFace.fDescription));
                DbgTrace ("wmiInstanceName='{}'"_f, wmiInstanceName);
            }

            /*
             *  @todo   this fAvailableInstances_.Contains code all over the place is a horrible kludge prevent WMI crashes. Not sure
             *          what the best solution is. COULD just pre-add all interfaces. BUt that might monitor/collect too much?
             *
             *          And it might miss if new interfaces are added dynamically.
             *          --LGP 2015-04-16
             */
            if (_fContext->cget ()->fAvailableInstances_.Contains (wmiInstanceName)) {
                Synchronized<_Context>::WriteLock contextLock = _fContext->rwget ();
                _Context*                         context     = &contextLock.rwref ();
                context->fNetworkWMICollector_.AddInstancesIf (wmiInstanceName);
                context->fTCPv4WMICollector_.AddInstancesIf (wmiInstanceName);
                context->fTCPv6WMICollector_.AddInstancesIf (wmiInstanceName);
            }

            if (_fContext->cget ()->fAvailableInstances_.Contains (wmiInstanceName)) {
                Synchronized<_Context>::WriteLock contextLock = _fContext->rwget ();
                _Context*                         context     = &contextLock.rwref ();
                /*
                 *  Note because WMI maintains these per/second numbers, its not clear there is a need for me to strip them out if
                 *  lastCapture time since now < = _fOptions.fMinimumAveragingInterval
                 */
                Memory::CopyToIf (&updateResult->fIOStatistics.fBytesPerSecondReceived,
                                  context->fNetworkWMICollector_.PeekCurrentValue (wmiInstanceName, kBytesReceivedPerSecond_));
                Memory::CopyToIf (&updateResult->fIOStatistics.fBytesPerSecondSent,
                                  context->fNetworkWMICollector_.PeekCurrentValue (wmiInstanceName, kBytesSentPerSecond_));
                Memory::CopyToIf (&updateResult->fIOStatistics.fPacketsPerSecondReceived,
                                  context->fNetworkWMICollector_.PeekCurrentValue (wmiInstanceName, kPacketsReceivedPerSecond_));
                Memory::CopyToIf (&updateResult->fIOStatistics.fPacketsPerSecondSent,
                                  context->fNetworkWMICollector_.PeekCurrentValue (wmiInstanceName, kPacketsSentPerSecond_));

                Memory::AccumulateIf (&updateResult->fIOStatistics.fTCPSegmentsPerSecond,
                                      context->fTCPv4WMICollector_.PeekCurrentValue (wmiInstanceName, kTCPSegmentsPerSecond_));
                Memory::AccumulateIf (&updateResult->fIOStatistics.fTCPSegmentsPerSecond,
                                      context->fTCPv6WMICollector_.PeekCurrentValue (wmiInstanceName, kTCPSegmentsPerSecond_));

                Memory::AccumulateIf (&updateResult->fIOStatistics.fTCPRetransmittedSegmentsPerSecond,
                                      context->fTCPv4WMICollector_.PeekCurrentValue (wmiInstanceName, kSegmentsRetransmittedPerSecond_));
                Memory::AccumulateIf (&updateResult->fIOStatistics.fTCPRetransmittedSegmentsPerSecond,
                                      context->fTCPv6WMICollector_.PeekCurrentValue (wmiInstanceName, kSegmentsRetransmittedPerSecond_));
            }
        }
#endif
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
        : InstrumentRepBase_<SystemPerformance::Support::Context>
#endif
    {
#if qStroika_Platform_POSIX
        using inherited = InstrumentRep_POSIX_;
#elif qStroika_Platform_Windows
        using inherited = InstrumentRep_Windows_;
#else
        using inherited = InstrumentRepBase_<SystemPerformance::Support::Context>;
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
            return inherited::_InternalCapture ();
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
