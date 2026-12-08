/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
//  TEST    Frameworks::SystemPerformance
#include "Stroika/Frameworks/StroikaPreComp.h"

#include <atomic>
#include <fstream>
#include <iostream>
#include <map>
#include <sstream>

#include "Stroika/Foundation/Debug/Assertions.h"
#include "Stroika/Foundation/Debug/Trace.h"
#include "Stroika/Foundation/Debug/Visualizations.h"
#include "Stroika/Foundation/Execution/Exceptions.h"
#include "Stroika/Foundation/Execution/Sleep.h"
#include "Stroika/Foundation/Execution/Thread.h"
#include "Stroika/Foundation/Execution/WaitableEvent.h"
#include "Stroika/Foundation/IO/Network/ConnectionlessSocket.h"
#include "Stroika/Foundation/Time/Realtime.h"

#include "Stroika/Frameworks/SystemPerformance/Capturer.h"
#include "Stroika/Frameworks/SystemPerformance/Instruments/CPU.h"
#include "Stroika/Frameworks/SystemPerformance/Instruments/Network.h"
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

#if qStroika_Platform_Linux
    // an interface's counters as /proc/net/dev gives them - read here, not as the instrument reads them
    struct ProcNetDevCounts_ {
        uint64_t fBytesReceived;
        uint64_t fPacketsReceived;
        uint64_t fBytesSent;
        uint64_t fPacketsSent;
    };
    map<string, ProcNetDevCounts_> ReadProcNetDev_ ()
    {
        map<string, ProcNetDevCounts_> result;
        ifstream                       in{"/proc/net/dev"};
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
                result[name] = ProcNetDevCounts_{f[0], f[1], f[8], f[9]};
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
     *  An interface's totals are the OS's own - received as received, sent as sent: on Linux, between those /proc/net/dev gives
     *  just before and just after the capture. Before Stroika v3.0d26 Linux's packet totals were swapped.
     */
    GTEST_TEST (Frameworks_SystemPerformance, Network_InterfaceTotals_)
    {
        Debug::TraceContextBumper        ctx{"Network_InterfaceTotals_"};
        Instruments::Network::Instrument instrument;
#if qStroika_Platform_Linux
        map<string, ProcNetDevCounts_> before = ReadProcNetDev_ ();
        NetworkInfo_                   info   = instrument.CaptureOneMeasurement<NetworkInfo_> ();
        map<string, ProcNetDevCounts_> after  = ReadProcNetDev_ ();
        ASSERT_TRUE (info.fInterfaces);
        unsigned int nChecked = 0;
        for (const InterfaceInfo& i : *info.fInterfaces) {
            string name = i.fInterface.fInterfaceID.AsNarrowSDKString ();
            if (not before.contains (name) or not after.contains (name)) {
                continue; // came or went during the capture
            }
            const IOStatistics& s       = i.fIOStatistics;
            auto                between = [&] (const char* what, optional<uint64_t> v, uint64_t ProcNetDevCounts_::* field) {
                ASSERT_TRUE (v) << name << ": " << what;
                EXPECT_LE (before.at (name).*field, *v) << name << ": " << what;
                EXPECT_LE (*v, after.at (name).*field) << name << ": " << what;
            };
            between ("bytes received", s.fTotalBytesReceived, &ProcNetDevCounts_::fBytesReceived);
            between ("packets received", s.fTotalPacketsReceived, &ProcNetDevCounts_::fPacketsReceived);
            between ("bytes sent", s.fTotalBytesSent, &ProcNetDevCounts_::fBytesSent);
            between ("packets sent", s.fTotalPacketsSent, &ProcNetDevCounts_::fPacketsSent);
            ++nChecked;
        }
        EXPECT_GE (nChecked, 1u) << "not even the loopback interface";
#else
        (void)instrument.CaptureOneMeasurement<NetworkInfo_> ();
#endif
    }

    /*
     *  An interface's rates are its totals' change since the capture before, over the time between them - sent from sent,
     *  received from received. Before Stroika v3.0d26, on Linux, the received packet rate came from the packets sent.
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
        if (not first.fInterfaces or not second.fInterfaces) {
            return;
        }
        Containers::Mapping<Characters::String, IOStatistics> firstByID;
        for (const InterfaceInfo& i : *first.fInterfaces) {
            firstByID.Add (i.fInterface.fInterfaceID, i.fIOStatistics);
        }
        for (const InterfaceInfo& i : *second.fInterfaces) {
            optional<IOStatistics> was = firstByID.Lookup (i.fInterface.fInterfaceID);
            if (not was) {
                continue;
            }
            const IOStatistics& now = i.fIOStatistics;
            auto agree              = [&] (const char* what, optional<uint64_t> total1, optional<uint64_t> total2, optional<double> rate) {
                if (total1 and total2 and rate and *total1 <= *total2) {
                    double change = static_cast<double> (*total2 - *total1);
                    EXPECT_LE (*rate * shortest, change * 1.000001 + 0.001) << i.fInterface.fInterfaceID << ": " << what;
                    EXPECT_GE (*rate * longest, change * 0.999999 - 0.001) << i.fInterface.fInterfaceID << ": " << what;
                }
            };
            agree ("bytes received", was->fTotalBytesReceived, now.fTotalBytesReceived, now.fBytesPerSecondReceived);
            agree ("bytes sent", was->fTotalBytesSent, now.fTotalBytesSent, now.fBytesPerSecondSent);
            agree ("packets received", was->fTotalPacketsReceived, now.fTotalPacketsReceived, now.fPacketsPerSecondReceived);
            agree ("packets sent", was->fTotalPacketsSent, now.fTotalPacketsSent, now.fPacketsPerSecondSent);
        }
    }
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
