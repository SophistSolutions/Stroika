/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
//  TEST    Frameworks::SystemPerformance
#include "Stroika/Frameworks/StroikaPreComp.h"

#include <atomic>
#include <bit>
#include <fstream>
#include <iostream>
#include <iterator>
#include <map>
#include <sstream>
#include <vector>

#if qStroika_Platform_Windows
#include <WinSock2.h>

#include <WS2tcpip.h> // before iphlpapi.h: its netioapi.h declares MIB_IF_ROW2 only after ws2ipdef.h

#include <iphlpapi.h>
#endif

#include "Stroika/Foundation/Common/GUID.h"
#include "Stroika/Foundation/Debug/Assertions.h"
#include "Stroika/Foundation/Debug/Trace.h"
#include "Stroika/Foundation/Debug/Visualizations.h"
#include "Stroika/Foundation/Execution/Exceptions.h"
#include "Stroika/Foundation/Execution/Process.h"
#include "Stroika/Foundation/Execution/Sleep.h"
#include "Stroika/Foundation/Execution/Thread.h"
#include "Stroika/Foundation/Execution/WaitableEvent.h"
#include "Stroika/Foundation/IO/Network/ConnectionOrientedMasterSocket.h"
#include "Stroika/Foundation/IO/Network/ConnectionOrientedStreamSocket.h"
#include "Stroika/Foundation/IO/Network/ConnectionlessSocket.h"
#include "Stroika/Foundation/Time/Realtime.h"

#include "Stroika/Frameworks/SystemPerformance/Capturer.h"
#include "Stroika/Frameworks/SystemPerformance/Instruments/CPU.h"
#include "Stroika/Frameworks/SystemPerformance/Instruments/Filesystem.h"
#include "Stroika/Frameworks/SystemPerformance/Instruments/Memory.h"
#include "Stroika/Frameworks/SystemPerformance/Instruments/Network.h"
#include "Stroika/Frameworks/SystemPerformance/Instruments/Process.h"
#include "Stroika/Frameworks/Test/TestHarness.h"

using namespace Stroika::Foundation;
using namespace Stroika::Frameworks;
using namespace Stroika::Frameworks::SystemPerformance;

#if qStroika_HasComponent_googletest
namespace {
    /*
     *  A Capturer's callback that throws stops neither the other callbacks, nor the capturing: it ended the capturing thread's
     *  loop, so no measurements came after it at all.
     */
    GTEST_TEST (Frameworks_SystemPerformance, Capturer_CallbackThrows_)
    {
        Debug::TraceContextBumper ctx{"Capturer_CallbackThrows_"};
        atomic<unsigned int>      calls{0}; // before the capturer, so it outlives the capturing thread's calls
        Capturer                  capturer;
        capturer.AddMeasurementsCallback (
            [] ([[maybe_unused]] const MeasurementSet& ms) { Execution::Throw (Execution::Exception<>{"a test's callback, throwing"sv}); });
        capturer.AddMeasurementsCallback ([&] ([[maybe_unused]] const MeasurementSet& ms) { ++calls; });
        capturer.AddCaptureSet (CaptureSet{100ms}); // no instruments: just a MeasurementSet each 100ms, for the callbacks
        for (Time::TimePointSeconds giveUpAt = Time::GetTickCount () + 10s; calls < 3 and Time::GetTickCount () < giveUpAt;) {
            Execution::Sleep (50ms);
        }
        EXPECT_GE (calls.load (), 3u) << "the capturing stopped after a callback threw";
    }

    /*
     *  Copies of an Instrument share its capture context - what its averages are measured from - and may capture at once, on
     *  two threads: that context is internally synchronized (@see Instrument::ICaptureContext). Before Stroika v3.0d26 each
     *  copy locked only its own pointer to it, so two captures at once raced on it (as ThreadSanitizer reports).
     */
    GTEST_TEST (Frameworks_SystemPerformance, InstrumentCopiesCaptureAtOnce_)
    {
        Debug::TraceContextBumper    ctx{"InstrumentCopiesCaptureAtOnce_"};
        Instruments::CPU::Instrument cpu;
        Instrument                   copy       = cpu; // shares cpu's capture context
        constexpr unsigned int       kCaptures_ = 200;
        Execution::Thread::Ptr       other      = Execution::Thread::New (
            [&] () {
                for (unsigned int i = 0; i < kCaptures_; ++i) {
                    (void)copy.Capture ();
                }
            },
            Execution::Thread::eAutoStart);
        for (unsigned int i = 0; i < kCaptures_; ++i) {
            (void)cpu.Capture ();
        }
        other.Join ();
    }

    /*
     *  RemoveMeasurementsCallback, given the ID AddMeasurementsCallback returned: once it returns, that callback is not called
     *  again - while another goes on being called, as the capturing goes on.
     */
    GTEST_TEST (Frameworks_SystemPerformance, Capturer_RemoveMeasurementsCallback_)
    {
        Debug::TraceContextBumper ctx{"Capturer_RemoveMeasurementsCallback_"};
        atomic<unsigned int>      calls{0}; // these before the capturer, so they outlive the capturing thread's calls
        atomic<unsigned int>      othersCalls{0};
        Capturer                  capturer;
        Capturer::MeasurementsCallbackID id = capturer.AddMeasurementsCallback ([&] ([[maybe_unused]] const MeasurementSet& ms) { ++calls; });
        capturer.AddMeasurementsCallback ([&] ([[maybe_unused]] const MeasurementSet& ms) { ++othersCalls; });
        capturer.AddCaptureSet (CaptureSet{100ms}); // its first capture is made on this thread, before this returns
        EXPECT_GE (calls.load (), 1u);
        capturer.RemoveMeasurementsCallback (id);
        unsigned int callsThen       = calls;
        unsigned int othersCallsThen = othersCalls;
        Execution::Sleep (500ms); // five more captures
        EXPECT_EQ (calls.load (), callsThen) << "called after RemoveMeasurementsCallback returned";
        EXPECT_GT (othersCalls.load (), othersCallsThen) << "no capture since - so the test shows nothing";
    }

    /*
     *  RemoveMeasurementsCallback waits for a call of that callback under way, on the capturing thread - but, called from within
     *  the callback, not for itself; either way, the callback is not called again
     */
    GTEST_TEST (Frameworks_SystemPerformance, Capturer_RemoveCallbackWhileItRuns_)
    {
        Debug::TraceContextBumper ctx{"Capturer_RemoveCallbackWhileItRuns_"};
        // these before the capturer, so they outlive the capturing thread's calls
        atomic<unsigned int>                       blockerCalls{0};
        atomic<unsigned int>                       selfRemoverCalls{0};
        Execution::WaitableEvent                   blocking;
        Execution::WaitableEvent                   letGo;
        optional<Capturer::MeasurementsCallbackID> selfRemover;
        Capturer                                   capturer;
        Capturer::MeasurementsCallbackID blocker = capturer.AddMeasurementsCallback ([&] ([[maybe_unused]] const MeasurementSet& ms) {
            if (++blockerCalls == 2) { // the first is AddCaptureSet's, on this thread: the second, the capturing thread's
                blocking.Set ();
                (void)letGo.WaitQuietly (30s);
            }
        });
        selfRemover                              = capturer.AddMeasurementsCallback ([&] ([[maybe_unused]] const MeasurementSet& ms) {
            ++selfRemoverCalls;
            capturer.RemoveMeasurementsCallback (*selfRemover); // from within itself: does not wait for itself
        });
        capturer.AddCaptureSet (CaptureSet{100ms}); // its first capture is made on this thread, before this returns
        blocking.Wait (30s);
        atomic<bool>           removed{false};
        Execution::Thread::Ptr remover = Execution::Thread::New (
            [&] () {
                capturer.RemoveMeasurementsCallback (blocker);
                removed = true;
            },
            Execution::Thread::eAutoStart);
        Execution::Sleep (300ms);
        EXPECT_FALSE (removed) << "RemoveMeasurementsCallback returned while that callback ran";
        letGo.Set ();
        remover.WaitForDone (30s);
        EXPECT_TRUE (removed);
        unsigned int blockerCallsThen = blockerCalls;
        Execution::Sleep (500ms); // five more captures
        EXPECT_EQ (blockerCalls.load (), blockerCallsThen);
        EXPECT_EQ (selfRemoverCalls.load (), 1u);
    }
}

namespace {
    // an Instrument that only counts its captures (its copies too: a CaptureSet holds a copy)
    Instrument CountingInstrument_ (const Characters::String& name, atomic<unsigned int>& count)
    {
        struct Rep_ : Instrument::IRep {
            atomic<unsigned int>& fCount;
            Rep_ (atomic<unsigned int>& count)
                : fCount{count}
            {
            }
            virtual MeasurementSet Capture () override
            {
                ++fCount;
                MeasurementSet none; // not MeasurementSet{}: that copy-list-initializes its Range, whose default constructor is explicit
                return none;
            }
            virtual unique_ptr<IRep> Clone () const override
            {
                return make_unique<Rep_> (fCount);
            }
            virtual shared_ptr<Instrument::ICaptureContext> GetContext () const override
            {
                return nullptr;
            }
            virtual void SetContext ([[maybe_unused]] const shared_ptr<Instrument::ICaptureContext>& context) override
            {
            }
        };
        return Instrument{InstrumentNameType{name}, make_unique<Rep_> (count), {}, {}, DataExchange::ObjectVariantMapper{}};
    }
    // does count reach n within 10s
    bool Reaches_ (const atomic<unsigned int>& count, unsigned int n)
    {
        for (Time::TimePointSeconds giveUpAt = Time::GetTickCount () + 10s; count < n and Time::GetTickCount () < giveUpAt;) {
            Execution::Sleep (20ms);
        }
        return count >= n;
    }

    /*
     *  Capture sets due at the same time each run: the capturing thread's queue, keyed by when each is due, kept only one of them
     */
    GTEST_TEST (Frameworks_SystemPerformance, Capturer_SetsDueTogether_)
    {
        Debug::TraceContextBumper ctx{"Capturer_SetsDueTogether_"};
        atomic<unsigned int>      a{0}; // these before the capturer, so they outlive the capturing thread's calls
        atomic<unsigned int>      b{0};
        Capturer                  capturer;
        capturer.AddCaptureSet (CaptureSet{100ms, {CountingInstrument_ ("a"sv, a)}});
        capturer.AddCaptureSet (CaptureSet{100ms, {CountingInstrument_ ("b"sv, b)}});
        EXPECT_TRUE (Reaches_ (a, 3) and Reaches_ (b, 3)) << "a: " << a.load () << ", b: " << b.load ();
    }

    /*
     *  A capture set added while the capturing thread waits for another, due much later, runs on its own schedule: it waited
     *  for the other
     */
    GTEST_TEST (Frameworks_SystemPerformance, Capturer_AddedWhileWaiting_)
    {
        Debug::TraceContextBumper ctx{"Capturer_AddedWhileWaiting_"};
        atomic<unsigned int>      a{0}; // these before the capturer, so they outlive the capturing thread's calls
        atomic<unsigned int>      b{0};
        Capturer                  capturer;
        capturer.AddCaptureSet (CaptureSet{1h, {CountingInstrument_ ("a"sv, a)}});
        Execution::Sleep (100ms); // so the capturing thread is waiting for it
        capturer.AddCaptureSet (CaptureSet{100ms, {CountingInstrument_ ("b"sv, b)}});
        EXPECT_TRUE (Reaches_ (b, 3)) << "b: " << b.load ();
    }

    /*
     *  Setting captureSets starts capturing them, and setting none stops it: the capturing thread never saw a set
     */
    GTEST_TEST (Frameworks_SystemPerformance, Capturer_SetCaptureSets_)
    {
        Debug::TraceContextBumper ctx{"Capturer_SetCaptureSets_"};
        atomic<unsigned int>      a{0}; // before the capturer, so it outlives the capturing thread's calls
        Capturer                  capturer;
        capturer.captureSets = Containers::Collection<CaptureSet>{CaptureSet{100ms, {CountingInstrument_ ("a"sv, a)}}};
        EXPECT_TRUE (Reaches_ (a, 3)) << "a: " << a.load ();
        capturer.captureSets = Containers::Collection<CaptureSet>{};
        Execution::Sleep (50ms); // for a capture under way as it was set
        unsigned int aThen = a;
        Execution::Sleep (500ms); // five periods
        EXPECT_EQ (a.load (), aThen) << "still capturing a set no longer there";
    }
}

namespace {
    using Instruments::Network::InterfaceInfo;
    using Instruments::Network::IOStatistics;
    using NetworkInfo_ = Instruments::Network::Info;

    // An interface's counters, and the host's TCP ones - read here, as the OS gives them, not as the instrument reads them
    struct InterfaceCounts_ {
        uint64_t fBytesReceived;
        uint64_t fPacketsReceived;
        uint64_t fBytesSent;
        uint64_t fPacketsSent;
    };
    struct TCPCounts_ {
        uint64_t fSegments; // received and sent
        uint64_t fRetransmitted;
    };
#if qStroika_Platform_Linux
    // by interface name - its fInterfaceID
    map<string, InterfaceCounts_> ReadInterfaceCounts_ ()
    {
        map<string, InterfaceCounts_> result;
        ifstream                      in{"/proc/net/dev"};
        for (string line; getline (in, line);) {
            size_t colon = line.find (':'); // none in the two heading lines
            if (colon == string::npos) {
                continue;
            }
            string name = line.substr (0, colon);
            name.erase (0, name.find_first_not_of (' '));
            istringstream fields{line.substr (colon + 1)};
            uint64_t      f[16]{}; // 8 received counts (bytes, packets, errs, drop, ...), then 8 sent (bytes, packets, ...)
            for (uint64_t& i : f) {
                fields >> i;
            }
            if (fields) {
                result[name] = InterfaceCounts_{f[0], f[1], f[8], f[9]};
            }
        }
        return result;
    }
    optional<TCPCounts_> ReadTCPCounts_ ()
    {
        ifstream       in{"/proc/net/snmp"};
        vector<string> names; // the first "Tcp:" line names the second's values
        for (string line; getline (in, line);) {
            if (not line.starts_with ("Tcp:")) {
                continue;
            }
            istringstream  words{line};
            vector<string> w{istream_iterator<string>{words}, istream_iterator<string>{}};
            if (names.empty ()) {
                names = w;
                continue;
            }
            auto value = [&] (const char* name) { return stoull (w.at (find (names.begin (), names.end (), name) - names.begin ())); };
            return TCPCounts_{value ("InSegs") + value ("OutSegs"), value ("RetransSegs")};
        }
        return nullopt;
    }
#elif qStroika_Platform_Windows
    // by fInterfaceID - its GUID, which names it to GetIfEntry2 (the instrument looks it up by its index)
    map<string, InterfaceCounts_> ReadInterfaceCounts_ ()
    {
        map<string, InterfaceCounts_> result;
        for (const IO::Network::Interface& i : IO::Network::SystemInterfacesMgr{}.GetAll ()) {
            ::GUID      guid = bit_cast<::GUID> (Common::GUID{i.fInterfaceID});
            MIB_IF_ROW2 row{};
            if (::ConvertInterfaceGuidToLuid (&guid, &row.InterfaceLuid) == NO_ERROR and ::GetIfEntry2 (&row) == NO_ERROR) {
                result[i.fInterfaceID.AsNarrowSDKString ()] =
                    InterfaceCounts_{row.InOctets, row.InUcastPkts + row.InNUcastPkts, row.OutOctets, row.OutUcastPkts + row.OutNUcastPkts};
            }
        }
        return result;
    }
    optional<TCPCounts_> ReadTCPCounts_ ()
    {
        optional<TCPCounts_> result;
        for (ULONG family : {AF_INET, AF_INET6}) {
            MIB_TCPSTATS2 stats{};
            if (::GetTcpStatisticsEx2 (&stats, family) == NO_ERROR) {
                TCPCounts_ r = result.value_or (TCPCounts_{});
                result       = TCPCounts_{r.fSegments + stats.dw64InSegs + stats.dw64OutSegs, r.fRetransmitted + stats.dwRetransSegs};
            }
        }
        return result;
    }
#endif

    // Packets out, none back - so the interface they leave by sends more than it receives: UDP to the discard port of an address
    // kept for documentation (RFC 5737), out the default route - where there is one
    void SendSomePacketsOut_ ()
    {
        using namespace IO::Network;
        ConnectionlessSocket::Ptr s = ConnectionlessSocket::New (SocketAddress::INET, Socket::DGRAM);
        const std::byte           kData[]{std::byte{'x'}};
        for (int i = 0; i < 200; ++i) {
            s.SendTo (kData, SocketAddress{InternetAddress{192, 0, 2, 1}, 9});
        }
    }

    /*
     *  An interface's totals are the OS's own - received as received, sent as sent: between those it gives just before and
     *  just after the capture. Before Stroika v3.0d26 Linux's packet totals were swapped, and Windows gave no totals.
     */
    GTEST_TEST (Frameworks_SystemPerformance, Network_InterfaceTotals_)
    {
        Debug::TraceContextBumper        ctx{"Network_InterfaceTotals_"};
        Instruments::Network::Instrument instrument;
#if qStroika_Platform_Linux or qStroika_Platform_Windows
        map<string, InterfaceCounts_> before = ReadInterfaceCounts_ ();
        NetworkInfo_                  info   = instrument.CaptureOneMeasurement<NetworkInfo_> ();
        map<string, InterfaceCounts_> after  = ReadInterfaceCounts_ ();
        ASSERT_TRUE (info.fInterfaces);
        unsigned int nChecked = 0;
        for (const InterfaceInfo& i : *info.fInterfaces) {
            string name = i.fInterface.fInterfaceID.AsNarrowSDKString ();
            if (not before.contains (name) or not after.contains (name)) {
                continue; // came or went during the capture
            }
            const IOStatistics& s       = i.fIOStatistics;
            auto                between = [&] (const char* what, optional<uint64_t> v, uint64_t InterfaceCounts_::* field) {
                ASSERT_TRUE (v) << name << ": " << what;
                EXPECT_LE (before.at (name).*field, *v) << name << ": " << what;
                EXPECT_LE (*v, after.at (name).*field) << name << ": " << what;
            };
            between ("bytes received", s.fTotalBytesReceived, &InterfaceCounts_::fBytesReceived);
            between ("packets received", s.fTotalPacketsReceived, &InterfaceCounts_::fPacketsReceived);
            between ("bytes sent", s.fTotalBytesSent, &InterfaceCounts_::fBytesSent);
            between ("packets sent", s.fTotalPacketsSent, &InterfaceCounts_::fPacketsSent);
            EXPECT_TRUE (s.fTotalErrors) << name;
            EXPECT_TRUE (s.fTotalPacketsDropped) << name;
            ++nChecked;
        }
        EXPECT_GE (nChecked, 1u) << "not even the loopback interface";
#else
        (void)instrument.CaptureOneMeasurement<NetworkInfo_> ();
#endif
    }

    /*
     *  The TCP counts are the host's: only the summary has them, and its totals are the OS's. Before Stroika v3.0d26, on
     *  Windows, each interface held the host's TCP rates, and the summary their sum - the host's times the number of interfaces.
     */
    GTEST_TEST (Frameworks_SystemPerformance, Network_TCPIsHostWide_)
    {
        Debug::TraceContextBumper        ctx{"Network_TCPIsHostWide_"};
        Instruments::Network::Instrument instrument{Instruments::Network::Options{.fMinimumAveragingInterval = 100ms}};
        (void)instrument.CaptureOneMeasurement<NetworkInfo_> (); // so the capture below has rates
        Execution::Sleep (150ms);
#if qStroika_Platform_Linux or qStroika_Platform_Windows
        optional<TCPCounts_> before = ReadTCPCounts_ ();
        NetworkInfo_         info   = instrument.CaptureOneMeasurement<NetworkInfo_> ();
        optional<TCPCounts_> after  = ReadTCPCounts_ ();
#else
        NetworkInfo_ info = instrument.CaptureOneMeasurement<NetworkInfo_> ();
#endif
        if (info.fInterfaces) {
            for (const InterfaceInfo& i : *info.fInterfaces) {
                const IOStatistics& s = i.fIOStatistics;
                EXPECT_FALSE (s.fTotalTCPSegments or s.fTCPSegmentsPerSecond) << i.fInterface.fInterfaceID;
                EXPECT_FALSE (s.fTotalTCPRetransmittedSegments or s.fTCPRetransmittedSegmentsPerSecond) << i.fInterface.fInterfaceID;
            }
        }
#if qStroika_Platform_Linux or qStroika_Platform_Windows
        ASSERT_TRUE (before and after);
        ASSERT_TRUE (info.fSummaryIOStatistics);
        const IOStatistics& s = *info.fSummaryIOStatistics;
        ASSERT_TRUE (s.fTotalTCPSegments and s.fTotalTCPRetransmittedSegments);
        EXPECT_LE (before->fSegments, *s.fTotalTCPSegments);
        EXPECT_LE (*s.fTotalTCPSegments, after->fSegments);
        EXPECT_LE (before->fRetransmitted, *s.fTotalTCPRetransmittedSegments);
        EXPECT_LE (*s.fTotalTCPRetransmittedSegments, after->fRetransmitted);
        EXPECT_TRUE (s.fTCPSegmentsPerSecond and s.fTCPRetransmittedSegmentsPerSecond);
#endif
    }

    /*
     *  A rate is its total's change since the capture before, over the time between them - sent from sent, received from
     *  received. Before Stroika v3.0d26, on Linux, an interface's received packet rate came from the packets sent.
     */
    GTEST_TEST (Frameworks_SystemPerformance, Network_RatesFromTotals_)
    {
        Debug::TraceContextBumper        ctx{"Network_RatesFromTotals_"};
        Instruments::Network::Instrument instrument; // averaging over at least 1s (Options::fMinimumAveragingInterval)
        Time::TimePointSeconds           start1 = Time::GetTickCount ();
        NetworkInfo_                     first  = instrument.CaptureOneMeasurement<NetworkInfo_> ();
        Time::TimePointSeconds           end1   = Time::GetTickCount ();
        IgnoreExceptionsForCall (SendSomePacketsOut_ ()); // so an interface's sent and received rates differ
        Execution::Sleep (1200ms);
        Time::TimePointSeconds start2 = Time::GetTickCount ();
        NetworkInfo_           second = instrument.CaptureOneMeasurement<NetworkInfo_> ();
        Time::TimePointSeconds end2   = Time::GetTickCount ();
        // each capture read its totals at some moment while it ran, so the time between them is in [shortest, longest]
        double shortest = (start2 - end1).count ();
        double longest  = (end2 - start1).count ();
        auto agree = [&] (const Characters::String& whose, const char* what, optional<uint64_t> total1, optional<uint64_t> total2, optional<double> rate) {
            if (total1 and total2 and rate and *total1 <= *total2) {
                double change = static_cast<double> (*total2 - *total1);
                EXPECT_LE (*rate * shortest, change * 1.000001 + 0.001) << whose << ": " << what;
                EXPECT_GE (*rate * longest, change * 0.999999 - 0.001) << whose << ": " << what;
            }
        };
        if (first.fInterfaces and second.fInterfaces) {
            Containers::Mapping<Characters::String, IOStatistics> firstByID;
            for (const InterfaceInfo& i : *first.fInterfaces) {
                firstByID.Add (i.fInterface.fInterfaceID, i.fIOStatistics);
            }
            for (const InterfaceInfo& i : *second.fInterfaces) {
                if (optional<IOStatistics> was = firstByID.Lookup (i.fInterface.fInterfaceID)) {
                    const IOStatistics&       now = i.fIOStatistics;
                    const Characters::String& id  = i.fInterface.fInterfaceID;
                    agree (id, "bytes received", was->fTotalBytesReceived, now.fTotalBytesReceived, now.fBytesPerSecondReceived);
                    agree (id, "bytes sent", was->fTotalBytesSent, now.fTotalBytesSent, now.fBytesPerSecondSent);
                    agree (id, "packets received", was->fTotalPacketsReceived, now.fTotalPacketsReceived, now.fPacketsPerSecondReceived);
                    agree (id, "packets sent", was->fTotalPacketsSent, now.fTotalPacketsSent, now.fPacketsPerSecondSent);
                }
            }
        }
        if (first.fSummaryIOStatistics and second.fSummaryIOStatistics) {
            const IOStatistics& was = *first.fSummaryIOStatistics;
            const IOStatistics& now = *second.fSummaryIOStatistics;
            agree ("summary"sv, "TCP segments", was.fTotalTCPSegments, now.fTotalTCPSegments, now.fTCPSegmentsPerSecond);
            agree ("summary"sv, "TCP segments retransmitted", was.fTotalTCPRetransmittedSegments, now.fTotalTCPRetransmittedSegments,
                   now.fTCPRetransmittedSegmentsPerSecond);
        }
    }

    /*
     *  A capture sooner than fMinimumAveragingInterval after the totals the rates are averaged from gives no rates, and leaves
     *  those totals: so captures closer together than that still give rates, once it has passed - the third of these at the
     *  latest, 1.2 s after the first (which of them, depends on how long each capture takes) - and with that, the test is done.
     */
    GTEST_TEST (Frameworks_SystemPerformance, Network_FrequentCapturesStillGetRates_)
    {
        Debug::TraceContextBumper        ctx{"Network_FrequentCapturesStillGetRates_"};
        Instruments::Network::Instrument instrument; // averaging over at least 1s (Options::fMinimumAveragingInterval)
        NetworkInfo_                     info      = instrument.CaptureOneMeasurement<NetworkInfo_> ();
        bool                             gaveRates = false;
        for (int i = 0; i < 4 and not gaveRates; ++i) { // each 0.6 s after the one before - sooner than 1 s
            Execution::Sleep (600ms);
            info      = instrument.CaptureOneMeasurement<NetworkInfo_> ();
            gaveRates = gaveRates or (info.fSummaryIOStatistics and info.fSummaryIOStatistics->fBytesPerSecondReceived);
        }
        if (info.fSummaryIOStatistics and info.fSummaryIOStatistics->fTotalBytesReceived) { // else the platform gives no totals
            EXPECT_TRUE (gaveRates) << "2.4 s of captures, each sooner than 1 s after the one before, but none gave rates";
        }
    }
}

namespace {
    /*
     *  Each instrument's rates, as the Network one's (@see Network_FrequentCapturesStillGetRates_): captures closer together
     *  than fMinimumAveragingInterval still give rates, once it has passed.
     *
     *  Before Stroika v3.0d26 the CPU instrument measured that interval in the CPU time counted, summed over all cores (on Linux,
     *  in clock ticks): so on Linux even a capture soon after the one before gave rates, averaged over that little time.
     */
    GTEST_TEST (Frameworks_SystemPerformance, CPU_FrequentCapturesStillGetRates_)
    {
        Debug::TraceContextBumper ctx{"CPU_FrequentCapturesStillGetRates_"};
        // a process's first CPU capture can be slow (a Debug build reads the CPU configuration then): so none timed below is
        (void)Instruments::CPU::Instrument{}.CaptureOneMeasurement<Instruments::CPU::Info> ();
        Instruments::CPU::Instrument instrument; // averaging over at least 1s (Options::fMinimumAveragingInterval)
        Time::TimePointSeconds       start = Time::GetTickCount ();
        Instruments::CPU::Info       info  = instrument.CaptureOneMeasurement<Instruments::CPU::Info> ();
        Execution::Sleep (600ms);
        info = instrument.CaptureOneMeasurement<Instruments::CPU::Info> ();
        if (Time::GetTickCount () - start < 1s) { // else this machine is too slow to tell
            EXPECT_FALSE (info.fTotalCPUUsage.has_value ()) << "a rate averaged over less than 1 s";
        }
        bool gaveRates = info.fTotalCPUUsage.has_value ();
        for (int i = 0; i < 3 and not gaveRates; ++i) { // each 0.6 s after the one before - sooner than 1 s
            Execution::Sleep (600ms);
            info      = instrument.CaptureOneMeasurement<Instruments::CPU::Info> ();
            gaveRates = gaveRates or info.fTotalCPUUsage.has_value ();
        }
#if qStroika_Platform_Linux or qStroika_Platform_Windows // elsewhere it gives no CPU usage at all
        EXPECT_TRUE (gaveRates) << "2.4 s of captures, each sooner than 1 s after the one before, but none gave rates";
#endif
    }

    GTEST_TEST (Frameworks_SystemPerformance, Filesystem_FrequentCapturesStillGetRates_)
    {
        Debug::TraceContextBumper           ctx{"Filesystem_FrequentCapturesStillGetRates_"};
        Instruments::Filesystem::Instrument instrument; // averaging over at least 1s (Options::fMinimumAveragingInterval)
        (void)instrument.CaptureOneMeasurement<Instruments::Filesystem::Info> ();
        bool hadIOTotals = false;
        bool gaveRates   = false;
        for (int i = 0; i < 4 and not gaveRates; ++i) { // each 0.6 s after the one before - sooner than 1 s
            Execution::Sleep (600ms);
            Instruments::Filesystem::Info info = instrument.CaptureOneMeasurement<Instruments::Filesystem::Info> ();
            for (const auto& fs : info.fMountedFilesystems) {
                if (fs.fValue.fCombinedIOStats and fs.fValue.fCombinedIOStats->fBytesTransferred) {
                    hadIOTotals = true;
                    gaveRates   = gaveRates or fs.fValue.fCombinedIOStats->fQLength.has_value ();
                }
            }
        }
        if (hadIOTotals) { // else no volume has any (as in a container, which has no device node for a volume)
            EXPECT_TRUE (gaveRates) << "2.4 s of captures, each sooner than 1 s after the one before, but none gave a queue length";
        }
    }

    GTEST_TEST (Frameworks_SystemPerformance, Memory_FrequentCapturesStillGetRates_)
    {
        Debug::TraceContextBumper       ctx{"Memory_FrequentCapturesStillGetRates_"};
        Instruments::Memory::Instrument instrument; // averaging over at least 1s (Options::fMinimumAveragingInterval)
        Instruments::Memory::Info       info = instrument.CaptureOneMeasurement<Instruments::Memory::Info> ();
        EXPECT_FALSE (info.fPaging.fMinorPageFaultsPerSecond.has_value ()) << "a rate from the first capture, with nothing to average from";
        bool gaveRates = false;
        for (int i = 0; i < 4 and not gaveRates; ++i) { // each 0.6 s after the one before - sooner than 1 s
            Execution::Sleep (600ms);
            info      = instrument.CaptureOneMeasurement<Instruments::Memory::Info> ();
            gaveRates = gaveRates or info.fPaging.fMinorPageFaultsPerSecond.has_value ();
        }
        if (info.fPaging.fMinorPageFaultsSinceBoot) { // else the platform gives no totals
            EXPECT_TRUE (gaveRates) << "2.4 s of captures, each sooner than 1 s after the one before, but none gave rates";
        }
    }

    GTEST_TEST (Frameworks_SystemPerformance, Process_FrequentCapturesStillGetRates_)
    {
        Debug::TraceContextBumper     ctx{"Process_FrequentCapturesStillGetRates_"};
        const Execution::pid_t        self = Execution::GetCurrentProcessID ();
        Instruments::Process::Options options;
        options.fRestrictToPIDs = Containers::Set<Execution::pid_t>{self};
        Instruments::Process::Instrument instrument{options}; // averaging over at least 1s (Options::fMinimumAveragingInterval)
        Instruments::Process::Info       info      = instrument.CaptureOneMeasurement<Instruments::Process::Info> ();
        bool                             gaveRates = false;
        for (int i = 0; i < 4 and not gaveRates; ++i) { // each 0.6 s after the one before - sooner than 1 s
            for (Time::TimePointSeconds until = Time::GetTickCount () + 600ms; Time::GetTickCount () < until;) {
                // busy, so this process has CPU time to average
            }
            info = instrument.CaptureOneMeasurement<Instruments::Process::Info> ();
            if (optional<Instruments::Process::ProcessType> p = info.Lookup (self)) {
                gaveRates = gaveRates or p->fAverageCPUTimeUsed.has_value ();
            }
        }
        if (optional<Instruments::Process::ProcessType> p = info.Lookup (self); p and p->fTotalCPUTimeEverUsed) { // else the platform gives no totals
            EXPECT_TRUE (gaveRates) << "2.4 s of captures, each sooner than 1 s after the one before, but none gave rates";
        }
    }

#if qStroika_Platform_Linux
    /*
     *  The TCP statistics are counts of the connections a process can see, whichever process has them: so they include this test's.
     */
    GTEST_TEST (Frameworks_SystemPerformance, Process_TCPStatistics_)
    {
        using namespace IO::Network;
        Debug::TraceContextBumper           ctx{"Process_TCPStatistics_"};
        ConnectionOrientedMasterSocket::Ptr listener = ConnectionOrientedMasterSocket::New (SocketAddress::INET, Socket::STREAM);
        listener.Bind (SocketAddress{V4::kLocalhost, 0});
        listener.Listen (1);
        ConnectionOrientedStreamSocket::Ptr client = ConnectionOrientedStreamSocket::NewConnection (*listener.GetLocalAddress ());
        const Execution::pid_t              self   = Execution::GetCurrentProcessID ();
        Instruments::Process::Options       options;
        options.fRestrictToPIDs       = Containers::Set<Execution::pid_t>{self};
        options.fCaptureTCPStatistics = true;
        Instruments::Process::Instrument            instrument{options};
        optional<Instruments::Process::ProcessType> p = instrument.CaptureOneMeasurement<Instruments::Process::Info> ().Lookup (self);
        ASSERT_TRUE (p and p->fTCPStats);
        EXPECT_GE (p->fTCPStats->fListening, 1u);
        EXPECT_GE (p->fTCPStats->fEstablished, 2u); // both ends of the connection
    }
#endif
}
#endif

int main (int argc, const char* argv[])
{
    Test::Setup (argc, argv);
#if qStroika_HasComponent_googletest
    return RUN_ALL_TESTS ();
#else
    cerr << "[  SKIPPED ] every test - Stroika regression tests require building with google test feature" << endl;
#endif
}
