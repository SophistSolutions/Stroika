/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
//  TEST    Foundation::Execution::Threads
#include "Stroika/Foundation/StroikaPreComp.h"

#include <atomic>
#include <iostream>
#include <mutex>
#include <thread>

#include "Stroika/Foundation/Characters/ToString.h"
#include "Stroika/Foundation/Containers/Collection.h"
#include "Stroika/Foundation/Containers/Sequence.h"
#include "Stroika/Foundation/Debug/BackTrace.h"
#include "Stroika/Foundation/Debug/Sanitizer.h"
#include "Stroika/Foundation/Debug/TimingTrace.h"
#include "Stroika/Foundation/Debug/Visualizations.h"
#include "Stroika/Foundation/Execution/BlockingQueue.h"
#include "Stroika/Foundation/Execution/Finally.h"
#include "Stroika/Foundation/Execution/Sleep.h"
#include "Stroika/Foundation/Execution/SpinLock.h"
#include "Stroika/Foundation/Execution/Synchronized.h"
#include "Stroika/Foundation/Execution/Thread.h"
#include "Stroika/Foundation/Execution/ThreadPool.h"
#include "Stroika/Foundation/Execution/UpdatableWaitForIOReady.h"
#include "Stroika/Foundation/Execution/WaitForIOReady.h"
#include "Stroika/Foundation/Execution/WaitableEvent.h"

#include "Stroika/Frameworks/Test/TestHarness.h"

using namespace Stroika::Foundation;
using namespace Stroika::Foundation::Characters::Literals;
using namespace Stroika::Foundation::Execution;

using namespace Stroika::Frameworks;

using Characters::String;
using Containers::Sequence;

#if qStroika_HasComponent_googletest
namespace {
    void RegressionTest1_ ()
    {
        Debug::TraceContextBumper traceCtx{"RegressionTest1_"};
        Debug::TimingTrace        tt;
        static const bool         kRunningValgrind_ = Debug::IsRunningUnderValgrind ();
        if (kRunningValgrind_ and qStroika_Foundation_Debug_AssertionsChecked) {
            // Test passes, but takes 2-3 HRs on ubuntu 23.10 and quite a while (hours) on other ubuntu releases. Not without valgrind however
            GTEST_SKIP () << "too slow under valgrind";
        }
        struct FRED {
            static void DoIt ([[maybe_unused]] void* ignored)
            {
                for (int i = 1; i < 10; i++) {
                    Execution::Sleep (1ms);
                }
            }
        };

        Thread::Ptr thread = Thread::New (bind (&FRED::DoIt, const_cast<char*> ("foo")));
        thread.Start ();
        thread.WaitForDone ();
    }
}

namespace {
    recursive_mutex sharedCriticalSection_;
    void            RegressionTest2_ ()
    {
        Debug::TraceContextBumper traceCtx{"RegressionTest2_"};
        Debug::TimingTrace        tt;
        static const bool         kRunningValgrind_ = Debug::IsRunningUnderValgrind ();
        if (kRunningValgrind_ and qStroika_Foundation_Debug_AssertionsChecked) {
            // Test passes, but takes 2-3 HRs on ubuntu 23.10 and quite a while (hours) on other ubuntu releases. Not without valgrind however
            GTEST_SKIP () << "too slow under valgrind";
        }

        // Make 2 concurrent threads, which share a critical section object to take turns updating a variable
        auto DoIt = [] (void* ignored) {
            int* argP = reinterpret_cast<int*> (ignored);
            for (int i = 0; i < 10; i++) {
                lock_guard<recursive_mutex> critSect{sharedCriticalSection_};
                int                         tmp = *argP;
                Execution::Sleep (1ms);
                //DbgTrace ("Updating value in thread id %d", ::GetCurrentThreadId  ());
                *argP = tmp + 1;
            }
        };

        int         updaterValue = 0;
        Thread::Ptr thread1      = Thread::New (bind (DoIt, &updaterValue));
        Thread::Ptr thread2      = Thread::New (bind (DoIt, &updaterValue));
        Thread::Start ({thread1, thread2});
        Thread::WaitForDone ({thread1, thread2});
        EXPECT_TRUE (updaterValue == 2 * 10);
    }
}

namespace {
    WaitableEvent sRegTest3Event_T1_{};
    WaitableEvent sRegTest3Event_T2_{};
    namespace WAITABLE_EVENTS_ {
        void NOTIMEOUTS_ ()
        {
            Debug::TraceContextBumper traceCtx{"pingpong threads with event.wait(WAITABLE_EVENTS_::NOTIMEOUTS)"};
            // Make 2 concurrent threads, which share 2 events to synchonize taking turns updating a variable
            struct FRED1 {
                static void DoIt (void* ignored)
                {
                    int* argP = reinterpret_cast<int*> (ignored);
                    for (int i = 0; i < 10; i++) {
                        sRegTest3Event_T1_.WaitAndReset ();
                        int tmp = *argP;
                        Execution::Sleep (.001);
                        // Since fred1/fred2 always take turns, and Fred1 always goes first...
                        EXPECT_TRUE (tmp % 2 == 0);
                        //DbgTrace ("FRED1: Updating value in of %d", tmp);
                        *argP = tmp + 1;
                        sRegTest3Event_T2_.Set ();
                    }
                }
            };
            struct FRED2 {
                static void DoIt (void* ignored)
                {
                    int* argP = reinterpret_cast<int*> (ignored);
                    for (int i = 0; i < 10; i++) {
                        sRegTest3Event_T2_.WaitAndReset ();
                        int tmp = *argP;
                        Execution::Sleep (.001);
                        //DbgTrace ("FRED2: Updating value in of %d", tmp);
                        *argP = tmp + 1;
                        sRegTest3Event_T1_.Set ();
                    }
                }
            };

            sRegTest3Event_T1_.Reset ();
            sRegTest3Event_T2_.Reset ();
            int updaterValue = 0;

            {
                Thread::Ptr thread1 = Thread::New (bind (&FRED1::DoIt, &updaterValue));
                Thread::Ptr thread2 = Thread::New (bind (&FRED2::DoIt, &updaterValue));
                Thread::Start ({thread1, thread2});
                // Both threads start out waiting - until we get things rolling telling one to start.
                // Then they pingpong back and forther
                sRegTest3Event_T1_.Set ();
                Thread::WaitForDone ({thread1, thread2});
                //DbgTrace ("Test3 - updaterValue = %d", updaterValue);
                // If there was a race - its unlikely you'd end up with exact 20 as your result
                EXPECT_TRUE (updaterValue == 2 * 10);
            }
        }
        void PingBackAndForthWithSimpleTimeouts_ ()
        {
            Debug::TraceContextBumper traceCtx{"pingpong threads with event.wait(WAITABLE_EVENTS_::PingBackAndForthWithSimpleTimeouts_)"};
            // Make 2 concurrent threads, which share 2 events to synchonize taking turns updating a variable
            struct FRED1 {
                static void DoIt (void* ignored)
                {
                    int* argP = reinterpret_cast<int*> (ignored);
                    for (int i = 0; i < 10; i++) {
                        sRegTest3Event_T1_.WaitAndReset (5.0);
                        int tmp = *argP;
                        Execution::Sleep (1ms);
                        // Since fred1/fred2 always take turns, and Fred1 always goes first...
                        EXPECT_TRUE (tmp % 2 == 0);
                        //DbgTrace ("FRED1: Updating value in of %d", tmp);
                        *argP = tmp + 1;
                        sRegTest3Event_T2_.Set ();
                    }
                }
            };
            struct FRED2 {
                static void DoIt (void* ignored)
                {
                    int* argP = reinterpret_cast<int*> (ignored);
                    for (int i = 0; i < 10; i++) {
                        sRegTest3Event_T2_.WaitAndReset (5.0);
                        int tmp = *argP;
                        Execution::Sleep (1ms);
                        //DbgTrace ("FRED2: Updating value in of %d", tmp);
                        *argP = tmp + 1;
                        sRegTest3Event_T1_.Set ();
                    }
                }
            };

            sRegTest3Event_T1_.Reset ();
            sRegTest3Event_T2_.Reset ();
            int updaterValue = 0;
            {
                Thread::Ptr thread1 = Thread::New (bind (&FRED1::DoIt, &updaterValue));
                Thread::Ptr thread2 = Thread::New (bind (&FRED2::DoIt, &updaterValue));
                Thread::Start ({thread1, thread2});
                // Both threads start out waiting - until we get things rolling telling one to start.
                // Then they pingpong back and forther
                sRegTest3Event_T1_.Set ();
                thread1.WaitForDone ();
                thread2.WaitForDone ();
                //DbgTrace ("Test3 - updaterValue = %d", updaterValue);
                // If there was a race - its unlikely you'd end up with exact 20 as your result
                EXPECT_TRUE (updaterValue == 2 * 10);
            }
        }
        void TEST_TIMEOUT_EXECPETIONS_ ()
        {
            Debug::TraceContextBumper traceCtx{"Event wait timeouts (WAITABLE_EVENTS_::TEST_TIMEOUT_EXECPETIONS_)"};
            bool                      passed  = false;
            auto                      startAt = Time::GetTickCount ();
            sRegTest3Event_T1_.Reset ();
            try {
                sRegTest3Event_T1_.Wait (0.5s); // should timeout
            }
            catch (const system_error& e) {
                passed = (Execution::IsA (e, errc::timed_out));
            }
            catch (...) {
            }
            EXPECT_TRUE (passed);
            if (Time::GetTickCount () - startAt > 1.0s) {
                Stroika::Frameworks::Test::WarnTestIssue ("TEST_TIMEOUT_EXECPETIONS_ took too long");
            }
        }
        void TEST_ThreadCancellationOnAThreadWhichIsWaitingOnAnEvent_ ()
        {
            Debug::TraceContextBumper traceCtx{"Deadlock block on waitable event and abort thread (thread cancellation)- "
                                               "WAITABLE_EVENTS_::TEST_ThreadCancellationOnAThreadWhichIsWaitingOnAnEvent_"};
            // Make a thread to wait a 'LONG TIME' on a single event, and verify it gets cancelled reasonably
            static constexpr Time::DurationSeconds kLONGTimeForThread2Wait_{60.0s}; // just has to be much more than the waits below
            static WaitableEvent                   s_autoResetEvent_{};
            auto                                   myWaitingThreadProc = [] () {
                Debug::TraceContextBumper innerThreadLoopCtx{"innerThreadLoop"};
                s_autoResetEvent_.Wait (kLONGTimeForThread2Wait_);
            };

            s_autoResetEvent_.Reset ();
            Thread::Ptr t = Thread::New (myWaitingThreadProc, Thread::eAutoStart, "myWaitingThreadProc"sv);

            // At this point the thread 't' SHOULD block and wait kLONGTimeForThread2Wait_ seconds
            // So we wait a shorter time for it, and that should fail
            {
                Debug::TraceContextBumper ctx1{"expect-failed-wait"};
                // The timeout below is this process's FIRST throw, and with tracing on Throw () symbolizes a backtrace
                // for its trace line - the first symbolization in a process can take ~30s on Windows. Pay that one-time
                // cost here, outside the timed wait. @see https://github.com/SophistSolutions/Stroika/issues/1183
                if constexpr (qStroika_Foundation_Execution_Throw_TraceThrowpointBacktrace) {
                    (void)Debug::BackTrace::Capture ();
                }
                constexpr Time::DurationSeconds kMarginOfErrorLo_ = .5s;
                constexpr Time::DurationSeconds kMarginOfErrorHi_Warn_ =
                    qStroika_Foundation_Debug_AssertionsChecked ? 5.0s : 3.0s; // if sys busy, thread could be put to sleep almost any amount of time
                constexpr Time::DurationSeconds kMarginOfErrorHi_Error_ = 15.0s; // ""
                constexpr Time::DurationSeconds kWaitOnAbortFor         = 1.0s;
                Time::TimePointSeconds          startTestAt             = Time::GetTickCount ();
                Time::TimePointSeconds          caughtExceptAt          = Time::TimePointSeconds{};

                //  Sample the clock alongside the wait. A 1s wait taking 30s looks the same whether the
                //  WAIT misbehaved or the whole PROCESS stopped running - and CI runners do stop, ~30s at
                //  a stretch. The max gap tells the two apart.
                Time::DurationSeconds  maxClockGap_{};
                Time::TimePointSeconds expectedEndAt = startTestAt + kWaitOnAbortFor;
                {
                    Test::ClockContinuitySampler clockCheck_;
                    try {
                        t.WaitForDone (kWaitOnAbortFor);
                    }
                    catch (const system_error& e) {
                        EXPECT_TRUE (Execution::IsA (e, errc::timed_out));
                        caughtExceptAt = Time::GetTickCount ();
                    }
                    maxClockGap_ = clockCheck_.GetMaxObservedGap ();
                }
                if (not(expectedEndAt - kMarginOfErrorLo_ <= caughtExceptAt and caughtExceptAt <= expectedEndAt + kMarginOfErrorHi_Warn_)) {
                    DbgTrace ("expectedEndAt={}, caughtExceptAt={}"_f, expectedEndAt.time_since_epoch ().count (),
                              caughtExceptAt.time_since_epoch ().count ());
                }
                EXPECT_TRUE (expectedEndAt - kMarginOfErrorLo_ <= caughtExceptAt);
                // FAILURE:
                //      2.0a208x release - in regtests on raspberrypi-gcc-5, regtests  - (caughtExceptAt - expectedEndAt) was 4.1,
                //      so may need to be much larger occasionally (on slow raspberry pi) - but rarely fails.
                //      But failed with kMarginOfErrorHi_=2.0, so from 2.5 5.0 for future releases
                //
                // FAILURE:
                //      2.0a222x release (raspberrypi-gcc-6 config (a debug build), failed with (caughtExceptAt - expectedEndAt) about 5.1
                //      so set kMarginOfErrorHi_ to 6.0 -- LGP 2017-11-13
                //
                // FAILURE:
                //      2.1d18x release (raspberrypi-g++-8-debug-sanitize_undefined config (a debug/sanitize build), failed with (caughtExceptAt - expectedEndAt) about 6.2
                //      so set kMarginOfErrorHi_ to 7.0 -- LGP 2019-02-27
                //
                // Got another failure 2019-04-17 on raspberrypi - so change limit of kMarginOfErrorHi_==7, to kMarginOfErrorHi_Warn_ = 5.0, kMarginOfErrorHi_Error_ = 10.0
                // and use VerifyTestResultWarning -- LGP 2019-04-17
                //
                // Got another warning 2019-08-12 on raspberrypi - but no change cuz about to upgrade to faster raspberrypi
                //
                // IF YOU ARE READING THIS BECAUSE THE ASSERTION BELOW JUST FIRED - read the clock-gap number in
                // its message first, and do NOT simply raise the margin again (the list above is what that
                // habit produces: 2 -> 5 -> 7 -> 10 -> 15s, each bump made without knowing what was being
                // accommodated).
                //      gap of SECONDS   the host stopped running the process - measured on Windows CI runners
                //                       at ~32s, a dozen times in one 13 minute test phase. The number says
                //                       nothing about Stroika; demote this to VerifyTestResultWarning for that
                //                       case rather than loosening the bound for everyone.
                //      gap of ~0.06s    the process kept running, so the time went into Stroika - either the WAIT
                //                       really did oversleep (a real bug in Thread::WaitForDone / WaitableEvent /
                //                       ConditionVariable, worth chasing), or the THROW did: caughtExceptAt is
                //                       taken after the timeout exception is thrown, and a traced throw symbolizes
                //                       a backtrace. That cost 32.9s here once (GitHub Actions, 2026-09-29, first
                //                       throw in the process - see issue 1183), hence the warm-up above; the
                //                       trace log's 'Throwing exception' timestamp tells the two apart.
                // Full analysis in the commit message for 118e1e2b88. Never yet seen on medusa-windows-dev's
                // own regression runs - only in GitHub Actions. -- LGP 2026-09-22
                //
                EXPECT_LE (caughtExceptAt, expectedEndAt + kMarginOfErrorHi_Error_)
                    << "largest clock gap observed during the wait = " << maxClockGap_.count ()
                    << "s (seconds here means the PROCESS stopped running, so this measures the host, not Stroika)";
                VerifyTestResultWarning (caughtExceptAt <= expectedEndAt + kMarginOfErrorHi_Warn_);
            }

            // Now ABORT and WAITFORDONE - that should kill it nearly immediately
            {
                Debug::TraceContextBumper ctx1{"expect-abort-to-work-and-wait-to-succceed"};
                constexpr Time::DurationSeconds kMarginOfError_ = 10s; // larger margin of error cuz sometimes fails on raspberrypi (esp with asan)
                constexpr Time::DurationSeconds kWaitOnAbortFor = qStroika_Foundation_Debug_AssertionsChecked ? 8.0s : 3.0s;
                // use such a long timeout cuz we run this on 'debug' builds,
                // with asan, valgrind, and on small arm devices. Upped from 2.0 to 2.5 seconds
                // due to timeout on raspberrypi (rare even there)
                //
                // Upped from 2.5 to 3.0 because failed twice between July and August 2017 on
                // raspberrypi -- LGP 2017-08-23
                //
                // Upped from 3 to 6 since failed running under docker / windows on laptop -- LGP 2020-03-09
                // Upped to 7 for debug, but back to 3 otherwise -- LGP 2020-03-20
                Time::TimePointSeconds startTestAt = Time::GetTickCount ();
                try {
                    t.AbortAndWaitForDone (kWaitOnAbortFor);
                }
                catch (const system_error&) { // any system_error here is a failure; a timeout is the expected-but-wrong one
                    EXPECT_TRUE (false);      // shouldn't fail to wait cuz we did abort
                    // Note - saw this fail once on raspberry pi but appears the machine was just being slow - nothing looked other than slow - wrong in
                    // the tracelog - so don't worry unless we see again. That machine can be quite slow
                    //  -- LGP 2017-07-05
                    //
                    //  NOTE - saw this a second time on raspberrypi - with:
                    //      "This should ALMOST NEVER happen - where we did an abort but it came BEFORE the system call and so needs to be called again to re-interrupt: tries: 1." in the log
                    //      about 6 seconds into wait
                    //      SIGNAL to abort other thread set at 1.6 TICKCOUNT, and it got it and started aborting at 2.1
                    //      and 0x762ff450][0007.556]       In Thread::Rep_::ThreadProc_ - setting state to COMPLETED (InterruptException) for thread: {id: 0x762ff450, status: Aborting}
                    // and this failed at 0007.583, so just wait a little longer
                    // CHANGE NEXT RELEASE A BIT MORE
                    //
                    /// @todo CHANGED TIME FROM 2.5 to 3 2017-08-23 - so if we see again react, and if not, clear out these warnings/docs
                    //
                    //  @todo SAW AGAIN - 2017-10-07
                    //      [---MAIN---][0000.628]          <Thread::WaitForDoneUntil (*this={id: 0x762ff450, status: Running}, timeoutAt=1.627011e+00)> {
                    //      [---MAIN---][0001.647]              Throwing exception: Timeout Expired from /tmp/Test38(Stroika::Foundation::Debug::BackTrace[abi:cxx11](unsigned int)+0x51) [0x4e9f7e]; /tmp/Test38(Stroika::Foundation::Execution::Private_::GetBT_ws[abi:cxx11]()+0x23) [0x4f0558]; /tmp/Test38(Stroika::Foundation::Execution::Private_::GetBT_s[abi:cxx11]()+0x1d) [0x4f0496]; /tmp/Test38(void Stroika::Foundation::Execution::Throw<Stroika::Foundation::Execution::TimeOutException>(Stroika::Foundation::Execution::TimeOutException const&)+0x3d) [0x47449e]; /tmp/Test38(Stroika::Foundation::Execution::Thread::Ptr::WaitForDoneUntil(double) const+0x91) [0x5352c6]; /tmp/Test38(Stroika::Foundation::Execution::Thread::Ptr::WaitForDone(double) const+0x3f) [0x46eca8]; /tmp/Test38() [0x45f152]; /tmp/Test38() [0x45f500]; /tmp/Test38() [0x463464]; /tmp/Test38(Stroika::TestHarness::PrintPassOrFail(void (*)())+0x19) [0x4a7442]; /tmp/Test38(main+0x25) [0x4634fe]; /lib/arm-linux-gnueabihf/libc.so.6(__libc_start_main+0x114) [0x76cca678];
                    //      [---MAIN---][0001.648]          } </Thread::WaitForDoneUntil>
                    //      [---MAIN---][0001.649]          <Thread::AbortAndWaitForDoneUntil (*this={id: 0x762ff450, status: Running}, timeoutAt=4.647912e+00)> {
                    //      [---MAIN---][0001.649]              <Thread::Abort (*this={id: 0x762ff450, status: Running})> {
                    //      [---MAIN---][0001.651]                  <Stroika::Foundation::Execution::SignalHandlerRegistry::{}::SetSignalHandlers (signal: SIGUSR2, handlers: [ {type: Direct, target: 0xfa8e50} ])/>
                    //      [---MAIN---][0001.653]                  <Stroika::Foundation::Execution::Signals::Execution::SendSignal (target = 0x762ff450, signal = SIGUSR2)/>
                    //      [---MAIN---][0001.653]              } </Thread::Abort>
                    //      [0x762ff450][0002.155]      Throwing exception: Thread Abort from /tmp/Test38(Stroika::Foundation::Debug::BackTrace[abi:cxx11](unsigned int)+0x51) [0x4e9f7e]; /tmp/Test38(Stroika::Foundation::Execution::Private_::GetBT_ws[abi:cxx11]()+0x23) [0x4f0558]; /tmp/Test38(Stroika::Foundation::Execution::Private_::GetBT_s[abi:cxx11]()+0x1d) [0x4f0496]; /tmp/Test38(void Stroika::Foundation::Execution::Throw<Stroika::Foundation::Execution::Thread::AbortException>(Stroika::Foundation::Execution::Thread::AbortException const&)+0x3d) [0x53b9ee]; /tmp/Test38(Stroika::Foundation::Execution::CheckForInterruption()+0x91) [0x535eee]; /tmp/Test38(Stroika::Foundation::Execution::WaitableEvent::WE_::WaitUntilQuietly(double)+0x5d) [0x57297a]; /tmp/Test38(Stroika::Foundation::Execution::WaitableEvent::WE_::WaitUntil(double)+0x21) [0x5728ba]; /tmp/Test38(Stroika::Foundation::Execution::WaitableEvent::Wait(double)+0x33) [0x46f198]; /tmp/Test38() [0x45f01c]; /tmp/Test38() [0x466066]; /tmp/Test38(std::function<void ()>::operator()() c
                    //      onst+0x2f) [0x4726e0]; /tmp/Test38(void Stroika::Foundation::Execution::Function<void ()>::operator()<>() const+0x5b) [0x53a16c]; /tmp/Test38(Stroika::Foundation::Execution::Thread::Rep_::Run_()+0x1b) [0x53308c]; /tmp/Test38(Stroika::Foundation::Execution::Thread::Rep_::ThreadMain_(std::shared_ptr<Stroika::Foundation::Execution::Thread::Rep_> const*)+0x3cd) [0x533da6];
                    //      [---MAIN---][0006.378]              This should ALMOST NEVER happen - where we did an abort but it came BEFORE the system call and so needs to be called again to re-interrupt: tries: 1.
                    //      [---MAIN---][0006.379]              <Thread::Abort (*this={id: 0x762ff450, status: Aborting})> {
                    //      [0x762ff450][0006.379]      In Thread::Rep_::ThreadProc_ - setting state to COMPLETED (InterruptException) for thread: {id: 0x762ff450, status: Aborting}
                    //      [---MAIN---][0006.379]                  <Stroika::Foundation::Execution::Signals::Execution::SendSignal (target = 0x762ff450, signal = SIGUSR2)/>
                    //      [---MAIN---][0006.380]              } </Thread::Abort>
                    //      [0x762ff450][0006.380]      removing thread id 0x762ff450 from sRunningThreads_ ([ 0x762ff450 ])
                    //
                    //  So issue is, why the delay from [0002.155] to [0006.378]..."This should ALMOST NEVER happen..."
                    //
                    // @todo SAW AGAIN (but only when running with ASAN)
                    //      [---MAIN---][0001.659]          <expect-abort-to-work-and-wait-to-succceed> {
                    //      [---MAIN---][0001.660]              <Thread::AbortAndWaitForDoneUntil (*this={id: 0x763ff450, status: Running}, timeoutAt=4.659056e+00)> {
                    //      [---MAIN---][0001.661]                  <Thread::Abort (*this={id: 0x763ff450, status: Running})> {
                    //      [---MAIN---][0001.663]                      <Stroika::Foundation::Execution::SignalHandlerRegistry::{}::SetSignalHandlers (signal: SIGUSR2, handlers: [ {type: Direct, target: 0x57112c60} ])/>
                    //      [---MAIN---][0001.665]                      <Stroika::Foundation::Execution::Signals::Execution::SendSignal (target = 0x763ff450, signal = SIGUSR2)/>
                    //      [---MAIN---][0001.665]                  } </Thread::Abort>
                    //      [---MAIN---][0002.666]                  This should ALMOST NEVER happen - where we did an abort but it came BEFORE the system call and so needs to be called again to re-interrupt: tries: 1.
                    //      [0x763ff450][0010.359]          Throwing exception: Thread Abort from /tmp/Test38(Stroika::Foundation::Debug::BackTrace[abi:cxx11](unsigned int)+0x51) [0x54fef58a]; /tmp/Test38(Stroika::Foundation::Execution::Private_::GetBT_ws[abi:cxx11]()+0x23) [0x54ff5f80]; /tmp/Test38(Stroika::Foundation::Execution::Private_::GetBT_s[abi:cxx11]()+0x1d) [0x54ff5eba]; /tmp/Test38(void Stroika::Foundation::Execution::Throw<Stroika::Foundation::Execution::Thread::AbortException>(Stroika::Foundation::Execution::Thread::AbortException const&)+0x3d) [0x55043ebe]; /tmp/Test38(Stroika::Foundation::Execution::CheckForInterruption()+0x8b) [0x5503ed60]; /tmp/Test38(Stroika::Foundation::Execution::ConditionVariable<std::mutex, std::condition_variable>::wait_until(std::unique_lock<std::mutex>&, double)+0x43) [0x54f7503c]; /tmp/Test38(+0x535260) [0x5507e260]; /tmp/Test38(Stroika::Foundation::Execution::WaitableEvent::WE_::WaitUntilQuietly(double)+0x41) [0x5507e012]; /tmp/Test38(Stroika::Foundation::Execution::WaitableEvent::WE_::WaitUnti
                    //      l(double)+0x21) [0x5507df2a]; /tmp/Test38(Stroika::Foundation::Execution::WaitableEvent::Wait(double)+0x33) [0x54f6ce30]; /tmp/Test38(+0x41158e) [0x54f5a58e]; /tmp/Test38(+0x4195ae) [0x54f625ae]; /tmp/Test38(std::function<void ()>::operator()() const+0x2f) [0x54f70578]; /tmp/Test38(void Stroika::Foundation::Execution::Function<void ()>::operator()<>() const+0x4b) [0x550425f0]; /tmp/Test38(Stroika::Foundation::Execution::Thread::Rep_::Run_()+0x1b) [0x5503bd58]; /tmp/Test38(Stroika::Foundation::Execution::Thread::Rep_::ThreadMain_(std::shared_ptr<Stroika::Foundation::Execution::Thread::Rep_> const*)+0x37d) [0x5503ca32];
                    //      [0x763ff450][0010.359]      } </innerThreadLoop>
                    //      [---MAIN---][0010.359]                  <Thread::Abort (*this={id: 0x763ff450, status: Aborting})> {
                    //      [---MAIN---][0010.360]                      <Stroika::Foundation::Execution::Signals::Execution::SendSignal (target = 0x763ff450, signal = SIGUSR2)> {
                    //      [0x763ff450][0010.361]      In Thread::Rep_::ThreadProc_ - setting state to COMPLETED (InterruptException) for thread: {id: 0x763ff450, status: Aborting}
                    //      [---MAIN---][0010.361]                      } </Stroika::Foundation::Execution::Signals::Execution::SendSignal>
                    //      [---MAIN---][0010.361]                  } </Thread::Abort>
                    //      [0x763ff450][0010.361]      removing thread id 0x763ff450 from sRunningThreads_ ([ 0x763ff450 ])
                    //      [0x763ff450][0010.362]  } </Thread::Rep_::ThreadMain_>
                    //      [---MAIN---][0010.362]                  <Thread::WaitForDoneUntil (*this={id: 0x763ff450, status: Completed}, timeoutAt=4.659056e+00)/>
                    //      [---MAIN---][0010.363]              } </Thread::AbortAndWaitForDoneUntil>
                    //      [---MAIN---][0010.363]              startTestAt=1.659040, doneAt=10.362815, expectedEndAt=4.659040
                    //      [---MAIN---][0010.363]              FAILED: RegressionTestFailure; startTestAt <= doneAt and doneAt <= expectedEndAt + kMarginOfError_; ; Test.cpp; 311
                    //  So upped kMarginOfError_ from 3.5 to 10 seconds.
                    //
                    // Very rare - but saw this again on Raspberrypi - raspberrypi-g++-8-debug-sanitize_undefined- 2.1a2x -- LGP 2019-10-11
                    //
                    // Now once saw on (slow windows VM on hercules) system, during builds, so probably nothing -- LGP 2021-02-27
                    //
                    // Saw on raspberry pi, so upped timeout to 8 seconds - very rare - was 7 seconds --LGP 2025-05-04
                }
                Time::TimePointSeconds doneAt        = Time::GetTickCount ();
                Time::TimePointSeconds expectedEndAt = startTestAt + kWaitOnAbortFor;
                if (not(startTestAt <= doneAt and doneAt <= expectedEndAt + kMarginOfError_)) {
                    DbgTrace ("startTestAt={}, doneAt={}, expectedEndAt={}"_f, startTestAt.time_since_epoch ().count (),
                              doneAt.time_since_epoch ().count (), expectedEndAt.time_since_epoch ().count ());
                }
                EXPECT_TRUE (startTestAt <= doneAt and doneAt <= expectedEndAt + kMarginOfError_);
            }

            // Thread MUST be done/terminated by this point
            EXPECT_TRUE (t.GetStatus () == Thread::Status::eCompleted);
        }
    }
    void RegressionTest3_WaitableEvents_ ()
    {
        Debug::TraceContextBumper traceCtx{"RegressionTest3_WaitableEvents_"};
        Debug::TimingTrace        tt;
        static const bool         kRunningValgrind_ = Debug::IsRunningUnderValgrind ();
        if (kRunningValgrind_ and qStroika_Foundation_Debug_AssertionsChecked) {
            // Test passes, but takes 2-3 HRs on ubuntu 23.10 and quite a while (hours) on other ubuntu releases. Not without valgrind however
            GTEST_SKIP () << "too slow under valgrind";
        }
        WAITABLE_EVENTS_::NOTIMEOUTS_ ();
        WAITABLE_EVENTS_::PingBackAndForthWithSimpleTimeouts_ ();
        WAITABLE_EVENTS_::TEST_TIMEOUT_EXECPETIONS_ ();
        WAITABLE_EVENTS_::TEST_ThreadCancellationOnAThreadWhichIsWaitingOnAnEvent_ ();
    }
}

namespace {
    namespace RegressionTest4_Synchronized_ {
        namespace Private_ {
            struct data_ {};
            void Test1_ ()
            {
                using namespace Execution;
                using syncofdata = Synchronized<data_, SynchronizedSupport::DefaultTraits<recursive_mutex>>;
                using syncofint  = Synchronized<int, SynchronizedSupport::DefaultTraits<recursive_mutex>>;

                Debug::TraceContextBumper traceCtx{"Test1_"};
                {
                    syncofdata                  x;
                    [[maybe_unused]] syncofdata y = data_ ();
                    x                             = data_ ();
                }
                {
                    syncofint                  x;
                    [[maybe_unused]] syncofint y = 3;
                    x                            = 4;
                }
                {
                    // Make 2 concurrent threads, which update a lynchronized variable
                    struct FRED {
                        static void DoIt (void* ignored)
                        {
                            syncofint* argP = reinterpret_cast<syncofint*> (ignored);
                            for (int i = 0; i < 10; i++) {
                                syncofint::WriteLock r   = argP->rwget ();
                                int                  tmp = r;
                                Execution::Sleep (10ms);
                                //DbgTrace ("Updating value in thread id %d", ::GetCurrentThreadId  ());
                                r = tmp + 1;
                            }
                        }
                    };
                    syncofint   updaterValue = 0;
                    Thread::Ptr thread1      = Thread::New (bind (&FRED::DoIt, &updaterValue));
                    Thread::Ptr thread2      = Thread::New (bind (&FRED::DoIt, &updaterValue));
                    Thread::Start ({thread1, thread2});
                    thread1.WaitForDone ();
                    thread2.WaitForDone ();
                    EXPECT_TRUE (updaterValue.load () == 2 * 10);
                }
            }
            void Test2_LongWritesBlock_ ()
            {
                Debug::TraceContextBumper              ctx{"Test2_LongWritesBlock_"};
                static constexpr int                   kBaseRepititionCount_ = 100;
                static constexpr Time::DurationSeconds kBaseSleepTime_       = 0.001s;
                Synchronized<int>                      syncData{0};
                atomic<bool>                           writerDone{false};
                Thread::Ptr                            readerThread = Thread::New ([&] () {
                    Debug::TraceContextBumper ctx{"readerThread"};
                    // Do 10x more reads than writer loop, but sleep 1/10th as long - and only while it writes: a read after that shows
                    // nothing, and its sleep lasts 15 ms or so on Windows, however short the one asked for
                    for (int i = 0; i < kBaseRepititionCount_ * 10 and not writerDone; ++i) {
                        EXPECT_TRUE (syncData.cget ().load () % 2 == 0);
                        Execution::Sleep (kBaseSleepTime_ / 10.0); // hold the lock kBaseSleepTime_ / 10.0 (note - on ubuntu 1804 and fast host, inside vm, median sleep time here is really about 2ms despite division - LGP 2018-06-20)
                    }
                });
                Thread::Ptr                            writerThread = Thread::New ([&] () {
                    Debug::TraceContextBumper ctx{"writerThread"};
                    for (int i = 0; i < kBaseRepititionCount_; ++i) {
                        auto rwLock = syncData.rwget ();
                        rwLock.store (rwLock.load () + 1);  // set to a value that will cause reader thread to fail
                        Execution::Sleep (kBaseSleepTime_); // hold the lock kBaseSleepTime_
                        EXPECT_TRUE (rwLock.load () % 2 == 1);
                        rwLock.store (rwLock.load () + 1); // set to a safe value
                    }
                    EXPECT_TRUE (syncData.cget ().load () == kBaseRepititionCount_ * 2);
                    writerDone = true;
                });
                Thread::Start ({readerThread, writerThread});
                Thread::WaitForDone ({readerThread, writerThread});
            }
        }
        void DoIt ()
        {
            Debug::TraceContextBumper ctx{"RegressionTest4_Synchronized_"};
            Debug::TimingTrace        tt;
            static const bool         kRunningValgrind_ = Debug::IsRunningUnderValgrind ();
            if (kRunningValgrind_ and qStroika_Foundation_Debug_AssertionsChecked) {
                // Test passes, but takes hours and adds insufficient value to wait
                GTEST_SKIP () << "too slow under valgrind";
            }
            Private_::Test1_ ();
            Private_::Test2_LongWritesBlock_ ();
        }
    }
}

namespace {
    void RegressionTest5_Aborting_ ()
    {
        Debug::TraceContextBumper traceCtx{"RegressionTest5_Aborting_"};
        Debug::TimingTrace        tt;
        static const bool         kRunningValgrind_ = Debug::IsRunningUnderValgrind ();
        if (kRunningValgrind_ and qStroika_Foundation_Debug_AssertionsChecked) {
            // Test passes, but takes 2-3 HRs on ubuntu 23.10 and quite a while (hours) on other ubuntu releases. Not without valgrind however
            GTEST_SKIP () << "too slow under valgrind";
        }
        {
            struct FRED {
                static void DoIt ()
                {
                    while (true) {
                        Thread::CheckForInterruption ();
                    }
                }
            };
            Thread::Ptr thread = Thread::New (&FRED::DoIt);
            thread.Start ();
            try {
                thread.WaitForDone (0.1s); // should timeout
                EXPECT_TRUE (false);
            }
            catch (const system_error& e) {
                EXPECT_TRUE (Execution::IsA (e, errc::timed_out)); // GOOD
            }
            catch (...) {
                EXPECT_TRUE (false);
            }
            // Now - abort it, and wait
            thread.AbortAndWaitForDone ();
        }
        {
            Thread::Ptr thread = Thread::New ([] () {
                while (true) {
                    // test alertable sleep
                    Execution::Sleep (10000);
                }
            });
            thread.Start ();
            try {
                thread.WaitForDone (0.1s); // should timeout
                EXPECT_TRUE (false);
            }
            catch (const system_error& e) {
                EXPECT_TRUE (Execution::IsA (e, errc::timed_out)); // GOOD
            }
            catch (...) {
                EXPECT_TRUE (false);
            }
            // Now - abort it, and wait
            thread.AbortAndWaitForDone ();
        }
    }
}

namespace {
    void RegressionTest6_ThreadWaiting_ ()
    {
        Debug::TraceContextBumper traceCtx{"RegressionTest6_ThreadWaiting_"};
        Debug::TimingTrace        tt;
        static const bool         kRunningValgrind_ = Debug::IsRunningUnderValgrind ();
        if (kRunningValgrind_ and qStroika_Foundation_Debug_AssertionsChecked) {
            // Test passes, but takes a while under valgrind.
            GTEST_SKIP () << "too slow under valgrind";
        }
#if qStroika_Foundation_Execution_Thread_SupportThreadStatistics
        // if this triggers - add waits to end of procedure - so we assure no 'side effects' moving on to next test...
        [[maybe_unused]] auto&& cleanupReport = Finally ([] () noexcept {
            again:
                auto runningThreads = Execution::Thread::GetStatistics ().fRunningThreads;
                DbgTrace ("Total Running threads at end: {}"_f, runningThreads.size ());
                for (Execution::Thread::IDType threadID : runningThreads) {
                    DbgTrace ("Exiting main with thread {} running"_f, Characters::ToString (threadID));
                }
                if (not runningThreads.empty ()) {
                    Execution::Sleep (10ms);
                    DbgTrace ("trying again..."_f);
                    goto again;
                }
                EXPECT_TRUE (runningThreads.size () == 0);
        });
#endif
        struct FRED {
            static void DoIt ()
            {
                Execution::Sleep (0.01);
            }
        };

        {
            // Normal usage
            {
                Thread::Ptr thread = Thread::New (&FRED::DoIt);
                thread.Start ();
                thread.WaitForDone ();
            }

            // OK to never wait
            for (int i = 0; i < 100; ++i) {
                Thread::Ptr thread = Thread::New (&FRED::DoIt);
                thread.Start ();
            }

            // OK to wait and wait
            {
                Thread::Ptr thread = Thread::New (&FRED::DoIt);
                thread.Start ();
                thread.WaitForDone ();
                thread.WaitForDone (1.0s); // doesn't matter how long cuz its already DONE
                thread.WaitForDone ();
                thread.WaitForDone ();
            }
        }
    }
}

namespace {
    void RegressionTest7_SimpleThreadPool_ ()
    {
        Debug::TraceContextBumper traceCtx{"RegressionTest7_SimpleThreadPool_"};
        Debug::TimingTrace        tt;
        {
            ThreadPool p{ThreadPool::Options{.fThreadCount = 1}};
        }
        {
            ThreadPool         p{ThreadPool::Options{.fThreadCount = 1}};
            int                intVal = 3;
            ThreadPool::TaskID task   = p.AddTask ([&intVal] () { intVal++; });
            p.WaitForTask (task);
            EXPECT_TRUE (intVal == 4);
        }
        {
            // tasks named by the TaskID AddTask returns: one running, one queued behind it (one thread)
            ThreadPool         p{ThreadPool::Options{.fThreadCount = 1}};
            WaitableEvent      started;
            WaitableEvent      letGo;
            ThreadPool::TaskID running = p.AddTask ([&] () {
                started.Set ();
                letGo.Wait ();
            });
            started.Wait ();
            ThreadPool::TaskID queued = p.AddTask ([] () {});
            EXPECT_NE (running, queued);
            EXPECT_TRUE (p.IsRunning (running));
            EXPECT_TRUE (p.IsPresent (queued) and not p.IsRunning (queued));
            EXPECT_TRUE (p.GetRunningTasks ().Contains (running) and p.GetPendingTasks ().Contains (queued));
            EXPECT_FALSE (p.IsPresent (ThreadPool::TaskID{}) or p.IsRunning (ThreadPool::TaskID{})); // names none - not the idle-thread
            p.AbortTask (queued);                                                                    // not yet started: just dropped
            EXPECT_FALSE (p.IsPresent (queued));
            letGo.Set ();
            p.WaitForTask (running);
            EXPECT_FALSE (p.IsPresent (running));
        }
    }
}

namespace {
    void RegressionTest8_ThreadPool_ ()
    {
        Debug::TraceContextBumper traceCtx{"RegressionTest8_ThreadPool_"};
        Debug::TimingTrace        tt;
        static const bool         kRunningValgrind_ = Debug::IsRunningUnderValgrind ();
        if (kRunningValgrind_ and qStroika_Foundation_Debug_AssertionsChecked) {
            // Test passes, but takes a while under valgrind.
            GTEST_SKIP () << "too slow under valgrind";
        }
        recursive_mutex useCritSection;
        // Make 2 concurrent tasks, which share a critical section object to take turns updating a variable
        auto doIt = [&] (int* argP) {
            for (int i = 0; i < 10; i++) {
                [[maybe_unused]] auto&& critSect = lock_guard{useCritSection};
                int                     tmp      = *argP;
                Execution::Sleep (.002);
                *argP = tmp + 1;
            }
        };
        {
            for (unsigned int threadPoolSize = 1; threadPoolSize < 10; ++threadPoolSize) {
                ThreadPool         p{ThreadPool::Options{.fThreadCount = threadPoolSize}};
                int                updaterValue = 0;
                ThreadPool::TaskID task1        = p.AddTask ([&updaterValue, &doIt] () { doIt (&updaterValue); });
                ThreadPool::TaskID task2        = p.AddTask ([&updaterValue, &doIt] () { doIt (&updaterValue); });
                p.WaitForTask (task1);
                p.WaitForTask (task2);
                EXPECT_TRUE (updaterValue == 2 * 10);
            }
        }
    }
}

namespace {
    void RegressionTest9_ThreadsAbortingEarly_ ()
    {
        Debug::TraceContextBumper traceCtx{"RegressionTest9_ThreadsAbortingEarly_"};
        Debug::TimingTrace        tt;
        // I was seeing SOME rare thread bug - trying to abort a thread which was itself trying to create a new thread - and was
        // between the create of thread and Abort
        Containers::Collection<Thread::Ptr> innerThreads;
        Thread::Ptr                         thread = Thread::New ([&innerThreads] () {
            while (true) {
                static int  sInnerThreadNum{};
                Thread::Ptr t = Thread::New ([] () { Execution::Sleep (.01); }, "innerthread{}"_f(++sInnerThreadNum));
                Execution::Sleep (.02);
                t.Start ();
                innerThreads.Add (t); // only add thread after its started. Illegal since Stroika v3.0d5 to Abort non-started threads
            }
        });
        thread.Start ();
        Execution::Sleep (.5);
        thread.AbortAndWaitForDone ();
        // NB: we must call AbortAndWaitForDone on innerThreads because we could have created the thread but not started it, so
        // wait for done will never terminate
        innerThreads.Apply ([] (Thread::Ptr t) { t.AbortAndWaitForDone (); }); // assure subthreads complete before the test exits (else valgrind may report leak)
    }
}

namespace {
    void RegressionTest10_BlockingQueue_ ()
    {
        Debug::TraceContextBumper ctx{"RegressionTest10_BlockingQueue_"};
        Debug::TimingTrace        tt;
        enum {
            START = 0,
            END   = 100
        };
        int                              expectedValue = (START + END) * (END - START + 1) / 2;
        int                              counter       = 0;
        BlockingQueue<function<void ()>> q;

        Verify (q.size () == 0);

        Thread::Ptr producerThread = Thread::New (
            [&q, &counter] () {
                for (int incBy = START; incBy <= END; ++incBy) {
                    q.AddTail ([&counter, incBy] () { counter += incBy; });
                }
                q.SignalEndOfInput ();
            },
            Thread::eAutoStart, "Producer");
        Thread::Ptr consumerThread = Thread::New (
            [&q] () {
                // Since we call SignalEndOfInput () - the RemoveHead () will eventually timeout
                while (true) {
                    function<void ()> f = q.RemoveHead ();
                    f ();
                }
            },
            Thread::eAutoStart, "Consumer");
        // producer already set to run off the end...
        // consumer will end due to exception reading from end
        Thread::WaitForDone ({producerThread, consumerThread});
        Verify (counter == expectedValue);
    }
}

namespace {
    void RegressionTest11_AbortSubAbort_ ()
    {
        Debug::TraceContextBumper ctx{"RegressionTest11_AbortSubAbort_"};
        Debug::TimingTrace        tt;
        // both threads are at their sleeps - then a moment more, for them to be blocked there
        auto waitTilBlocked = [] (WaitableEvent& innerSleeping, WaitableEvent& testSleeping) {
            innerSleeping.Wait ();
            testSleeping.Wait ();
            Execution::Sleep (50ms);
        };
        auto testFailToProperlyAbort = [&] () {
            WaitableEvent innerSleeping;
            WaitableEvent testSleeping;
            Thread::Ptr   innerThread = Thread::New (
                [&innerSleeping] () {
                    innerSleeping.Set ();
                    Execution::Sleep (1000);
                },
                "innerThread");
            Thread::Ptr testThread = Thread::New (
                [&innerThread, &testSleeping] () {
                    innerThread.Start ();
                    testSleeping.Set ();
                    Execution::Sleep (1000s);
                    innerThread.AbortAndWaitForDone ();
                },
                Thread::eAutoStart, "testThread");
            waitTilBlocked (innerSleeping, testSleeping);
            testThread.AbortAndWaitForDone ();
            // This is the BUG SuppressInterruptionInContext was meant to solve!
            EXPECT_TRUE (innerThread.GetStatus () == Thread::Status::eRunning);
            innerThread.AbortAndWaitForDone ();
        };
        auto testInnerThreadProperlyShutDownByOuterThread = [&] () {
            WaitableEvent innerSleeping;
            WaitableEvent testSleeping;
            Thread::Ptr   innerThread = Thread::New (
                [&innerSleeping] () {
                    innerSleeping.Set ();
                    Execution::Sleep (1000s);
                },
                "innerThread");
            Thread::Ptr testThread = Thread::New (
                [&innerThread, &testSleeping] () {
                    innerThread.Start ();
                    [[maybe_unused]] auto&& cleanup = Finally ([&innerThread] () noexcept {
                        Thread::SuppressInterruptionInContext suppressInterruptions;
                        innerThread.AbortAndWaitForDone ();
                    });
                    testSleeping.Set ();
                    Execution::Sleep (1000s);
                },
                Thread::eAutoStart, "testThread");
            waitTilBlocked (innerSleeping, testSleeping);
            // This is the BUG SuppressInterruptionInContext was meant to solve!
            testThread.AbortAndWaitForDone ();
            EXPECT_TRUE (innerThread.GetStatus () == Thread::Status::eCompleted);
        };
        testFailToProperlyAbort ();
        testInnerThreadProperlyShutDownByOuterThread ();
    }
}

namespace {
    void RegressionTest12_WaitAny_ ()
    {
        Debug::TraceContextBumper ctx{"RegressionTest12_WaitAny_"};
#if qStroika_Foundation_Execution_WaitableEvent_SupportWaitForMultipleObjects
        Debug::TimingTrace tt;
        // EXPERIMENTAL
        WaitableEvent                          we1{};
        WaitableEvent                          we2{};
        static constexpr Time::DurationSeconds kMaxWaitTime_{5.0s};
        Thread::Ptr                            t1      = Thread::New ([&we1] () {
            Execution::Sleep (kMaxWaitTime_); // wait long enough that we are pretty sure t2 will always trigger before we do
            we1.Set ();
        });
        Thread::Ptr                            t2      = Thread::New ([&we2] () {
            Execution::Sleep (0.1);
            we2.Set ();
        });
        Time::TimePointSeconds                 startAt = Time::GetTickCount ();
        Thread::Start ({t1, t2});
        /*
         *  Saw this: FAILED: RegressionTestFailure; WaitableEvent::WaitForAny (Sequence<WaitableEvent*> ({&we1, &we2})) == set<WaitableEvent*> ({&we2});;..\..\..\38\Test.cpp: 712
         *      2017-10-10 - but just once and not since (and on loaded machine so that could have caused queer scheduling) - Windows ONLY
         *      2018-03-10 - saw happen on Linux, but still very rare
         *      2018-12-21 - saw happen on Linux (WSL), but still very rare
         *      2019-08-28 - saw happen on Linux (WSL), but still very rare
         *      2020-07-07 - saw happen on Windows, but still very rare
         *      2021-05-29 - saw happen on Ubuntu 2004(docker), but still very rare
         *      2022-04-10 - saw happen on Ununtu 2004(docker), but still very rare
         */
        VerifyTestResultWarning (WaitableEvent::WaitForAny (Sequence<WaitableEvent*> ({&we1, &we2})) ==
                                 set<WaitableEvent*> ({&we2})); // may not indicate a real problem if triggered rarely - just threads ran in queer order, but can happen
        Time::DurationSeconds timeTaken = Time::GetTickCount () - startAt;
        EXPECT_TRUE (timeTaken <= kMaxWaitTime_); // make sure we didnt wait for the full kMaxWaitTime_ on first thread
        // They capture so must wait for them to complete
        t1.AbortAndWaitForDone ();
        t2.AbortAndWaitForDone ();
#endif
    }
}

namespace {
    void RegressionTest13_WaitAll_ ()
    {
        Debug::TraceContextBumper ctx{"RegressionTest13_WaitAll_"};
        Debug::TimingTrace        tt;
#if qStroika_Foundation_Execution_WaitableEvent_SupportWaitForMultipleObjects
        // EXPERIMENTAL
        WaitableEvent we1{};
        WaitableEvent we2{};
        bool          w1Fired = false;
        bool          w2Fired = false;
        Thread::Ptr   t1      = Thread::New ([&we1, &w1Fired] () {
            Execution::Sleep (0.5s);
            w1Fired = true;
            we1.Set ();
        });
        Thread::Ptr   t2      = Thread::New ([&we2, &w2Fired] () {
            Execution::Sleep (0.1s);
            w2Fired = true;
            we2.Set ();
        });
        t2.Start ();
        t1.Start ();
        WaitableEvent::WaitForAll (Sequence<WaitableEvent*>{{&we1, &we2}});
        EXPECT_TRUE (w1Fired and w2Fired);
        // They capture so must wait for them to complete
        t1.AbortAndWaitForDone ();
        t2.AbortAndWaitForDone ();
#endif
    }
}

namespace {
    void RegressionTest14_SpinLock_ ()
    {
        Debug::TraceContextBumper ctx{"RegressionTest14_SpinLock_"};
        Debug::TimingTrace        tt;
        SpinLock                  lock;
        int                       sum = 0;
        Thread::Ptr               t1  = Thread::New ([&lock, &sum] () {
            for (int i = 0; i < 100; ++i) {
                Execution::Sleep (0.001s);
                lock_guard<SpinLock> critSec{lock};
                sum += i;
            }
        });
        Thread::Ptr               t2  = Thread::New ([&lock, &sum] () {
            for (int i = 0; i < 100; ++i) {
                Execution::Sleep (0.001s);
                lock_guard<SpinLock> critSec{lock};
                sum -= i;
            }
        });
        Thread::Start ({t1, t2});
        t1.WaitForDone ();
        t2.WaitForDone ();
        EXPECT_TRUE (sum == 0);
    }
}

namespace {
    void RegressionTest14b_SpinLock_PublishesWhatItProtects_ ()
    {
        Debug::TraceContextBumper ctx{"RegressionTest14b_SpinLock_PublishesWhatItProtects_"};
        Debug::TimingTrace        tt;
        /*
         *  RegressionTest14_SpinLock_ (just above) checks only that a SpinLock EXCLUDES. But a lock must also
         *  PUBLISH: whatever a thread wrote while holding it must be visible to the next thread that takes it.
         *  That is the acquire on SpinLock::try_lock () pairing with the release on SpinLock::unlock ().
         *
         *  payload and generation below are deliberately plain ints - not atomics - so the SpinLock is the
         *  only thing making them safe to touch. Each holder must see the FULL generation its predecessor
         *  published (every slot, not some of them), then publish the next one.
         *
         *  \note   This can pass on x86 even if the ordering were weakened, because the hardware is strongly
         *          ordered enough to hide it. It earns its keep in two other places: on the weakly-ordered arm64
         *          macOS CI runners, and under ThreadSanitizer - which could not analyze SpinLock-protected code
         *          at all until v3.0d25, because tsan cannot model the atomic_thread_fence () SpinLock used to
         *          call. @see Execution::SpinLock::try_lock ()
         */
        constexpr int                       kSlots_   = 64;
        constexpr int                       kRounds_  = 1000;
        constexpr unsigned                  kThreads_ = 4;
        SpinLock                            lock;
        int                                 payload[kSlots_]{};
        int                                 generation{};
        unsigned                            tornPublicationsSeen{}; // all three guarded by 'lock'
        Containers::Collection<Thread::Ptr> threads;
        for (unsigned i = 0; i < kThreads_; ++i) {
            threads.Add (Thread::New (
                [&] () {
                    for (int r = 0; r < kRounds_; ++r) {
                        lock_guard<SpinLock> critSec{lock};
                        for (int si = 0; si < kSlots_; ++si) {
                            if (payload[si] != generation) [[unlikely]] {
                                ++tornPublicationsSeen;
                            }
                        }
                        ++generation;
                        for (int si = 0; si < kSlots_; ++si) {
                            payload[si] = generation;
                        }
                    }
                },
                "SpinLockPublish{}"_f(i)));
        }
        threads.Apply ([] (Thread::Ptr t) { t.Start (); });
        threads.Apply ([] (Thread::Ptr t) { t.WaitForDone (); });
        EXPECT_TRUE (tornPublicationsSeen == 0);
        EXPECT_TRUE (generation == static_cast<int> (kThreads_) * kRounds_);
        for (int si = 0; si < kSlots_; ++si) {
            EXPECT_TRUE (payload[si] == generation);
        }
    }
}

namespace {
    void RegressionTest15_ThreadPoolStarvationBug_ ()
    {
        //?? DO WE NEED TO ADD
        //#if 0
        //      //fTasksAdded_.WaitQuietly (0.1);
        //      fTasksAdded_.Wait ();
        //#endif
        // Maybe no bug??? BUt tried to reproduce what looked like it MIGHT be a bug/issue based on behavior in
        // BLKQCL...--LGP 2015-10-05
        //
        Debug::TraceContextBumper traceCtx{"RegressionTest15_ThreadPoolStarvationBug_"};
        Debug::TimingTrace        tt;
        static const bool         kRunningValgrind_ = Debug::IsRunningUnderValgrind ();
        {
            Time::TimePointSeconds    testStartedAt    = Time::GetTickCount ();
            static constexpr unsigned kThreadPoolSize_ = 10;
            // wag - should go through each thread pretty quickly. Under valgrind, just a couple of tasks per thread: it runs one
            // thread at a time, so the full count is slow, and memcheck gets its value from the first few anyway.
            static const unsigned                  kStepsToGetTrouble_ = (kRunningValgrind_ ? 2 : 100) * kThreadPoolSize_;
            static constexpr Time::DurationSeconds kTime2WaitPerTask_{0.01s};
            static const Time::DurationSeconds     kRoughEstimateOfTime2Run_ = kTime2WaitPerTask_ * kStepsToGetTrouble_ / kThreadPoolSize_;
            ThreadPool                             p{ThreadPool::Options{.fThreadCount = kThreadPoolSize_}};
            auto                                   doItHandler = [] () { Execution::Sleep (kTime2WaitPerTask_); }; // sb pretty quick

            for (unsigned i = 0; i < kStepsToGetTrouble_; ++i) {
                p.AddTask (doItHandler);
            }

            const double kBigSafetyMultiplierIncaseRunningUnderValgrind_{10000}; // valgrind not speedy ;-)
            Time::TimePointSeconds betterFinishBy = Time::GetTickCount () + kBigSafetyMultiplierIncaseRunningUnderValgrind_ * kRoughEstimateOfTime2Run_;
            while (Time::GetTickCount () <= betterFinishBy) {
                if (p.GetTasksCount () == 0) {
                    break;
                }
                Execution::Sleep (10ms); // dont spin too aggressively.
            }
            EXPECT_TRUE (p.GetTasksCount () == 0);
            Time::DurationSeconds totalTestTime = Time::GetTickCount () - testStartedAt;
            Verify (totalTestTime < kBigSafetyMultiplierIncaseRunningUnderValgrind_ * kRoughEstimateOfTime2Run_);
        }
    }
}

namespace {
    namespace RegressionTest16_SimpleThreadConstructDestructLeak_ {
        void RunTests ()
        {
            Debug::TraceContextBumper ctx{"RegressionTest16_SimpleThreadConstructDestructLeak_::RunTests"};
            Debug::TimingTrace        tt;
            // This test doesn't do a lot by itself, but we run this test under valgrind to look for leaks
            {
                Thread::Ptr t;
            }
            {
                Thread::Ptr t = Thread::New ([] () {});
            }
        }
    }
}

namespace {
    namespace RegressionTest18_RWSynchronized_ {
        namespace Private_ {
            template <typename SYNCHRONIZED_INT>
            void Test1_MultipleConcurrentReaders (bool mustBeEqualToZero, unsigned int repeatCount, double sleepTime)
            {
                Debug::TraceContextBumper ctx{"...Test1_MultipleConcurrentReaders"};
                /**
                 *  Verify that both threads are maintaining the lock at the same time.
                 */
                // NOTE - CRITICALLY - IF YOU CHANGE RWSynchronized to Synchronized the EXPECT_TRUE about countWhereTwoHoldingRead below will fail!
                SYNCHRONIZED_INT sharedData{0};
                atomic<unsigned int> countMaybeHoldingReadLock{0}; // if >0, definitely holding lock, if 0, maybe holding lock (cuz we decremenent before losing lock)
                atomic<unsigned int> countWhereTwoHoldingRead{0};
                atomic<unsigned int> sum1{};
                // holding it through a sleep, two at once seen this often is proof enough: more repeats would only take longer
                const unsigned int enoughOverlaps = sleepTime > 0 ? 20u : numeric_limits<unsigned int>::max ();
                auto               lambda         = [&] () {
                    Debug::TraceContextBumper ctx{"...lambda"};
                    for (unsigned int i = 0; i < repeatCount and countWhereTwoHoldingRead < enoughOverlaps; i++) {
                        auto holdReadOnlyLock = sharedData.cget ();
                        countMaybeHoldingReadLock++;
                        Execution::Sleep (sleepTime);
                        sum1 += holdReadOnlyLock.load ();
                        if (countMaybeHoldingReadLock >= 2) {
                            countWhereTwoHoldingRead++;
                        }
                        countMaybeHoldingReadLock--;
                    }
                };
                Thread::Ptr t1 = Thread::New (lambda);
                Thread::Ptr t2 = Thread::New (lambda);
                Thread::Start ({t1, t2});
                Thread::WaitForDone ({t1, t2});
                if (mustBeEqualToZero) {
                    EXPECT_TRUE (countWhereTwoHoldingRead == 0);
                }
                else {
                    EXPECT_TRUE (countWhereTwoHoldingRead >= 1 or sleepTime <= 0); // not logically true, but a good test.. (if sleepTime == 0, this is less likely to be true - so dont fail test because of it)
                }
                DbgTrace ("countWhereTwoHoldingRead={} (percent={})"_f, countWhereTwoHoldingRead.load (),
                          100.0 * double (countWhereTwoHoldingRead.load ()) / (2 * repeatCount));
            }
            void Test2_LongWritesBlock_ ()
            {
                Debug::TraceContextBumper              ctx{"Test2_LongWritesBlock_"};
                static constexpr int                   kBaseRepititionCount_ = 100;
                static constexpr Time::DurationSeconds kBaseSleepTime_       = 0.001s;
                RWSynchronized<int>                    syncData{0};
                Thread::Ptr                            readerThread = Thread::New (
                    [&] () {
                        Debug::TraceContextBumper ctx{"readerThread"};
                        // Do 10x more reads than writer loop, but sleep 1/10th as long
                        for (int i = 0; i < kBaseRepititionCount_ * 10; ++i) {
                            EXPECT_TRUE (syncData.cget ().load () % 2 == 0);
                            // occasional sleep so the reader doesn't get ahead of writer, but rarely cuz this is very slow on linux (ubuntu 1804) - often taking > 2ms, even for sleep of 100us) -- LGP 2018-06-20
                            if (i % 100 == 0) {
                                Execution::Sleep (kBaseSleepTime_ / 10.0); // hold the lock kBaseSleepTime_ / 10.0
                            }
                        }
                    },
                    "readerThread"sv);
                Thread::Ptr writerThread = Thread::New (
                    [&] () {
                        Debug::TraceContextBumper ctx{"writerThread"};
                        for (int i = 0; i < kBaseRepititionCount_; ++i) {
                            auto rwLock = syncData.rwget ();
                            rwLock.store (rwLock.load () + 1);  // set to a value that will cause reader thread to fail
                            Execution::Sleep (kBaseSleepTime_); // hold the lock kBaseSleepTime_
                            EXPECT_TRUE (rwLock.load () % 2 == 1);
                            rwLock.store (rwLock.load () + 1); // set to a safe value
                        }
                        EXPECT_TRUE (syncData.cget ().load () == kBaseRepititionCount_ * 2);
                    },
                    "writerThread"sv);
                Thread::Start ({readerThread, writerThread});
                Thread::WaitForDone ({readerThread, writerThread});
            }
        }
        void DoIt ()
        {
            Debug::TraceContextBumper ctx{"RegressionTest18_RWSynchronized_"};
            Debug::TimingTrace        tt;
            static const bool         kRunningValgrind_ = Debug::IsRunningUnderValgrind ();
            // if using RWSynchonized, we must get overlap, and if using Synchonized<> (no shared lock) - we must not get overlap (first arg to test function)
            Private_::Test1_MultipleConcurrentReaders<RWSynchronized<int>> (false, kRunningValgrind_ ? 1000u : 10000u, 0.0);
            Private_::Test1_MultipleConcurrentReaders<Synchronized<int>> (true, kRunningValgrind_ ? 1000u : 10000u, 0.0);
            Private_::Test1_MultipleConcurrentReaders<RWSynchronized<int>> (false, kRunningValgrind_ ? 100u : 1000u, 0.001);
            // (each holds its lock through a sleep, so were two let in at once, the first few repeats would show it)
            Private_::Test1_MultipleConcurrentReaders<Synchronized<int>> (true, 50u, 0.001);
            Private_::Test2_LongWritesBlock_ ();
        }
    }
}

namespace {
    namespace RegressionTest19_ThreadPoolAndBlockingQueue_ {
        namespace Private_ {
            void TEST_ ()
            {
                static const bool kRunningValgrind_ = Debug::IsRunningUnderValgrind ();

                static const unsigned int kThreadPoolSize_{kRunningValgrind_ ? 5u : 10u};
                ThreadPool consumerThreadPool{ThreadPool::Options{.fThreadCount = kThreadPoolSize_, .fThreadPoolName = "consumers"}};
                ThreadPool producerThreadPool{ThreadPool::Options{.fThreadCount = kThreadPoolSize_, .fThreadPoolName = "producers"}};

                // Under valgrind, few items and tasks: it runs one thread at a time, so every queue handoff is slow, and
                // memcheck gets its value from the first few anyway.
                static constexpr int             START = 0;
                static const int                 END   = kRunningValgrind_ ? 10 : 100;
                atomic<uint64_t>                 counter{};
                BlockingQueue<function<void ()>> q;

                Verify (q.size () == 0);

                static const size_t kTaskCounts_ = kRunningValgrind_ ? kThreadPoolSize_ : (kThreadPoolSize_ * 10);

                for (size_t i = 0; i < kTaskCounts_; ++i) {
                    producerThreadPool.AddTask ([&q, &counter] () {
                        for (int incBy = START; incBy <= END; ++incBy) {
                            q.AddTail ([&counter, incBy] () { counter += incBy; });
                        }
                    });
                    consumerThreadPool.AddTask ([&q] () {
                        while (true) {
                            function<void ()> f = q.RemoveHead ();
                            f ();
                        }
                    });
                }

                // wait for all producers to be done, and then mark the input Q with EOF
                producerThreadPool.WaitForTasksDone ();
                q.SignalEndOfInput ();

                // Wait for consumers to finish, and validate their side-effect - count - is correct.
                consumerThreadPool.WaitForTasksDone ();
                int expectedValue = ((START + END) * (END - START + 1) / 2) * (int)kTaskCounts_;
                Verify (counter == expectedValue);
            }
        }
        void DoIt ()
        {
            Debug::TraceContextBumper ctx{"RegressionTest19_ThreadPoolAndBlockingQueue_"};
            Debug::TimingTrace        tt;
            Private_::TEST_ ();
        }
    }
}

namespace {
    void RegressionTest20_BlockingQueueWithRemoveHeadIfPossible_ ()
    {
        Debug::TraceContextBumper ctx{"RegressionTest20_BlockingQueueWithRemoveHeadIfPossible_"};
        Debug::TimingTrace        tt;
        enum {
            START = 0,
            END   = 100
        };
        int                              expectedValue = (START + END) * (END - START + 1) / 2;
        int                              counter       = 0;
        BlockingQueue<function<void ()>> q;

        Verify (q.size () == 0);

        Thread::Ptr consumerThread = Thread::New (
            [&q] () {
                while (not q.QAtEOF ()) {
                    if (optional<function<void ()>> of = q.RemoveHeadIfPossible ()) {
                        function<void ()> f = *of;
                        f ();
                    }
                    else {
                        Execution::Sleep (.1); // give time for producer to catch up
                    }
                }
            },
            Thread::eAutoStart, "Consumer"sv);
        Execution::Sleep (0.1); // so consume gets a chance to fail removehead at least once...
        Thread::Ptr producerThread = Thread::New (
            [&q, &counter] () {
                for (int incBy = START; incBy <= END; ++incBy) {
                    q.AddTail ([&counter, incBy] () { counter += incBy; });
                    if (incBy == (END - START) / 2) {
                        Execution::Sleep (100ms); // illogical in real app, but give time for consumer to catch up to help check no race
                    }
                }
                q.SignalEndOfInput ();
            },
            Thread::eAutoStart, "Producer"sv);
        // producer already set to run off the end...
        // consumer will end due to exception reading from end
        Thread::WaitForDone ({producerThread, consumerThread});
        Verify (counter == expectedValue);
    }
}

namespace {
    void RegressionTest21_BlockingQueueAbortWhileBlockedWaiting_ ()
    {
        Debug::TraceContextBumper        ctx{"RegressionTest21_BlockingQueueAbortWhileBlockedWaiting_"};
        Debug::TimingTrace               tt;
        BlockingQueue<function<void ()>> q;
        Verify (q.size () == 0);
        Thread::Ptr consumerThread = Thread::New (
            [&q] () {
                while (true) {
                    function<void ()> f = q.RemoveHead ();
                    f ();
                }
            },
            Thread::eAutoStart, "Consumer");
        Execution::Sleep (0.1);
        // make sure we can interrupt a blocking read on the BlockingQueue
        consumerThread.AbortAndWaitForDone ();
    }
}

namespace {
    void RegressionTest22_SycnhonizedUpgradeLock_ ()
    {
        /*
         *  The idea here is we want most of our threads to only open readonly lock, and only occasionally upgrade the lock.
         *
         *  BUt there can still be one special thread that always write locks
         */
        Debug::TraceContextBumper ctx{"RegressionTest22_SycnhonizedUpgradeLock_"};
        Debug::TimingTrace        tt;

        {
            auto runSyncTest = [] (auto& isEven, auto readerFun) {
                Thread::Ptr writerThread = Thread::New (
                    [&] () {
                        constexpr unsigned int kWrites_ = 60;
                        for (unsigned int i = 0; i < kWrites_; ++i) {
                            Execution::Sleep (10ms);
                            Execution::Thread::CheckForInterruption ();
                            auto rwLock = isEven.rwget ();
                            rwLock.store (not rwLock.load ()); // toggle back and forth
                        }
                    },
                    Thread::eAutoStart, "writerThread"sv);
                Thread::Ptr readerThatSometimesWritesThread1 = Thread::New (readerFun, Thread::eAutoStart, "readerFun1"sv);
                Thread::Ptr readerThatSometimesWritesThread2 = Thread::New (readerFun, Thread::eAutoStart, "readerFun2"sv);
                // the readers never let go for long, so the writer may have to wait for its lock again and again: 3 seconds at most
                (void)writerThread.WaitForDoneUntilQuietly (Time::GetTickCount () + 3s);
                Thread::AbortAndWaitForDone ({writerThread, readerThatSometimesWritesThread1, readerThatSometimesWritesThread2});
            };

            bool skipTestCuzVerySlow = Debug::IsRunningUnderValgrind (); // As of 2023-10-24, this appears to work, but take about 1 day (valgrind-debug-SSLPurify config on ununtu 20.04, 22.04, and 23.10) using valgrind memcheck

            if (not skipTestCuzVerySlow) {
                auto testUpgradeLockNonAtomically1 = [] (auto& isEven) {
                    while (true) {
                        Thread::CheckForInterruption ();
                        auto rLock = isEven.cget ();
                        if (rLock.load ()) {
                            isEven.UpgradeLockNonAtomically (&rLock, [&] (auto&& writeLock) {
                                // MUST RECHECK writeLock.load () for now because UpgradeLockNonAtomically () unlocks first and lets others get a crack
                                if (writeLock.load ()) {
                                    writeLock.store (false);
                                }
                            });
                            // WE CANNOT test this - because UpgradeLockNonAtomically () releases lock before re-acuqitring readlock - but should fix that soon
                            // so we can test this!!!
                            //EXPECT_TRUE (not isEven.cget ());
                        }
                    }
                };
                Debug::TraceContextBumper ctx1{"run-test (1) RWSynchronized NonAtomically"};
                RWSynchronized<bool>      isEven{true};
                runSyncTest (isEven, [&] () { testUpgradeLockNonAtomically1 (isEven); });
            }
            if (not skipTestCuzVerySlow) {
                auto testUpgradeLockNonAtomically2 = [] (auto& isEven) {
                    while (true) {
                        Thread::CheckForInterruption ();
                        auto rLock = isEven.cget ();
                        if (rLock.load ()) {
                            isEven.UpgradeLockNonAtomically (&rLock, [&] (auto&& writeLock, bool interveningWriteLock) {
                                if (interveningWriteLock) {
                                    // MUST RECHECK writeLock.load () for now because UpgradeLockNonAtomically () unlocks first and lets others get a crack
                                    if (writeLock.load ()) {
                                        writeLock.store (false);
                                    }
                                }
                                else {
                                    // in this case we effectively did an atomic upgrade, because no intervening writers
                                    EXPECT_TRUE (writeLock.load ());
                                    writeLock.store (false);
                                }
                                return true; // instead of reloading here, could return false and let retyr code happen
                            });
                        }
                    }
                };
                Debug::TraceContextBumper ctx1{"run-test (2) RWSynchronized NonAtomically"};
                RWSynchronized<bool>      isEven{true};
                runSyncTest (isEven, [&] () { testUpgradeLockNonAtomically2 (isEven); });
            }
            if (not skipTestCuzVerySlow) {
                auto testUpgradeLockNonAtomically3 = [] (auto& isEven) {
                    while (true) {
                        Thread::CheckForInterruption ();
                        auto rLock = isEven.cget ();
                        if (rLock.load ()) {
                            isEven.UpgradeLockNonAtomicallyQuietly (&rLock, [&] (auto&& writeLock, bool interveningWriteLock) {
                                if (interveningWriteLock) {
                                    return false; // will get retried
                                }
                                else {
                                    // in this case we effectively did an atomic upgrade, because no intervening writers
                                    EXPECT_TRUE (writeLock.load ());
                                    writeLock.store (false);
                                    return true; // instead of reloading here, could return false and let retyr code happen
                                }
                            });
                        }
                    }
                };
                Debug::TraceContextBumper ctx1{"run-test (3) RWSynchronized NonAtomically"};
                RWSynchronized<bool>      isEven{true};
                runSyncTest (isEven, [&] () { testUpgradeLockNonAtomically3 (isEven); });
            }
        }
    }
}

namespace {
    void RegressionTest23_SycnhonizedWithTimeout_ ()
    {
        Debug::TraceContextBumper traceCtx{"RegressionTest23_SycnhonizedWithTimeout_"};
        TimedSynchronized<int>    test;
        WaitableEvent             t1HasLock;
        Thread::Ptr               t1 = Thread::New (
            [&] () {
                auto lk = test.cget ();
                t1HasLock.Set ();
                Sleep (30s);
            },
            Thread::eAutoStart, "t1");
        t1HasLock.Wait ();
        try {
            test.load (5ms);
            EXPECT_TRUE (false); // NOT REACHED
        }
        catch (...) {
            DbgTrace ("Expect this to timeout, cuz t1 holding the lock"_f);
        }
        try {
            auto c = test.cget (5ms);
            EXPECT_TRUE (false); // NOT REACHED
        }
        catch (...) {
            DbgTrace ("Expect this to timeout, cuz t1 holding the lock"_f);
        }
        t1.AbortAndWaitForDone ();
        try {
            auto c = test.cget (5ms);
        }
        catch (...) {
            EXPECT_TRUE (false); // NOT REACHED
        }
    }
}

namespace {
    constexpr bool kDoLoggingToStdErr_ = false;
    struct mymutex_ : recursive_timed_mutex {
        using recursive_timed_mutex::recursive_timed_mutex;
        void lock ()
        {
            if (kDoLoggingToStdErr_) {
                cerr << this_thread::get_id () << "] ENtering lock" << endl;
            }
            recursive_timed_mutex::lock ();
        }
        bool try_lock () noexcept
        {
            if (kDoLoggingToStdErr_) {
                cerr << this_thread::get_id () << "]ENtering try_lock" << endl;
            }
            auto r = recursive_timed_mutex::try_lock ();
            if (kDoLoggingToStdErr_) {
                cerr << this_thread::get_id () << "] and the try_lock returned " << r << endl;
            }
            return r;
        }
        template <typename _Rep, typename _Period>
        bool try_lock_for (const chrono::duration<_Rep, _Period>& __rtime)
        {
            if (kDoLoggingToStdErr_) {
                cerr << this_thread::get_id () << "]ENtering try_lock_for" << endl;
            }
            auto r = recursive_timed_mutex::try_lock_for (__rtime);
            if (kDoLoggingToStdErr_) {
                cerr << this_thread::get_id () << "]and the try_lock_for returned " << r << endl;
            }
            return r;
        }
        template <typename _Clock, typename _Duration>
        bool try_lock_until (const chrono::time_point<_Clock, _Duration>& __atime)
        {
            if (kDoLoggingToStdErr_) {
                cerr << this_thread::get_id () << "]ENtering try_lock_until" << endl;
            }
            auto r = recursive_timed_mutex::try_lock_until (__atime);
            if (kDoLoggingToStdErr_) {
                cerr << this_thread::get_id () << "]and the try_lock_until returned " << r << endl;
            }
            return r;
        }
        void unlock ()
        {
            if (kDoLoggingToStdErr_) {
                cerr << this_thread::get_id () << "] Entering unlock" << endl;
            }
            recursive_timed_mutex::unlock ();
        }
    };
    DISABLE_COMPILER_CLANG_WARNING_START ("clang diagnostic ignored \"-Wunused-const-variable\""); // kIsRecursiveLockMutex
    struct xxSynchronized_Traits {
        using MutexType                             = mymutex_;
        static constexpr bool kIsRecursiveReadMutex = true;
        static constexpr bool kIsRecursiveLockMutex = true;
        static constexpr bool kSupportsTimedLocks   = true;
        static constexpr bool kSupportSharedLocks   = false;
        using ReadLockType                          = conditional_t<kSupportSharedLocks, shared_lock<MutexType>, unique_lock<MutexType>>;
        using WriteLockType                         = unique_lock<MutexType>;
    };
    DISABLE_COMPILER_CLANG_WARNING_END ("clang diagnostic ignored \"-Wunused-const-variable\""); // kIsRecursiveLockMutex
    void RegressionTest24_qCompiler_SanitizerDoubleLockWithConditionVariables_Buggy_ ()
    {
        Debug::TraceContextBumper                traceCtx{"RegressionTest24_qCompiler_SanitizerDoubleLockWithConditionVariables_Buggy_"};
        Synchronized<int, xxSynchronized_Traits> test;
        WaitableEvent                            t1HasLock;
        Thread::Ptr                              t1 = Thread::New (
            [&] () {
                auto lk = test.cget ();
                t1HasLock.Set ();
                Sleep (30s);
            },
            Thread::eAutoStart, "t1");
        t1HasLock.Wait ();
        try {
            test.load (5ms);
            EXPECT_TRUE (false); // NOT REACHED
        }
        catch (...) {
            DbgTrace ("Expect this to timeout, cuz t1 holding the lock"_f);
        }
        try {
            auto c = test.cget (5ms);
            EXPECT_TRUE (false); // NOT REACHED
        }
        catch (...) {
            DbgTrace ("Expect this to timeout, cuz t1 holding the lock"_f);
        }
        t1.AbortAndWaitForDone ();
        // doing this last part is what triggers TSAN failure if SanitizerDoubleLockWithConditionVariables
        // see https://github.com/SophistSolutions/Stroika/issues/851 (STK-717)
        try {
            auto c = test.cget (5ms);
        }
        catch (...) {
            EXPECT_TRUE (false); // NOT REACHED
        }
    }
}

namespace {
    namespace RegressionTest26_AbortDuringWaitForIOReady_ {
        /*
         *  Aborting a thread that is blocked in WaitForIOReady () must wake it up promptly - a single Abort ()
         *  must be enough. @see https://github.com/SophistSolutions/Stroika/issues/1165
         *
         *  ***What this does and does not catch.*** This is a PROPERTY test, not a reproducer for the race
         *  that motivated it. The bug was that aborting delivers a signal whose handler deliberately does
         *  nothing - the wakeup IS the EINTR it causes in the blocking call - so a signal arriving in the
         *  window between checking for interruption and entering the wait interrupted nothing and was simply
         *  lost, leaving the thread to sleep out its whole timeout.
         *
         *  That window was measured at 15-54us, and trying to land an abort inside it from a test turned out
         *  to be impractical: with the window artificially widened to 200us the hit rate was already only
         *  1 in 500, and at its true width nothing was caught in thousands of attempts across four different
         *  timing strategies. Scheduling jitter simply swamps it. So do not expect this test to fail if the
         *  race comes back - it will not, reliably.
         *
         *  What it does do is assert the property cheaply and stably, on a code path that had NO direct test
         *  coverage at all before it.
         *
         *  \note   ***Which mechanism this exercises.*** WaitForIOReady () compiles in exactly one of three
         *          wakeup mechanisms depending on the toolchain, so this test does not exercise the same
         *          code everywhere - @see the qStroika_Foundation_Execution_WaitForIOReady_* macros. The
         *          property asserted is the same in all three; only the machinery under it differs.
         *
         *  \note   Evidence, such as it is: the signal-blocking ppoll () mechanism was verified by
         *          temporarily widening the window in WaitForIOReady.cpp, where the failure becomes
         *          deterministic - every widened attempt lost the wakeup before the fix, none after. The
         *          stop_token/EventFD mechanism has had no equivalent harness run against it; it rests on
         *          std::stop_callback's guarantee to run during its own construction when stop has already
         *          been requested, which leaves no window to widen.
         *
         *  \note   The sweep below still varies when the abort lands, which costs almost nothing and can only
         *          help; just do not mistake it for a reliable detector.
         */
        using namespace Stroika::Foundation::Execution::WaitForIOReadySupport;

        // The victim asks to wait far longer than this test would tolerate, so that a lost wakeup shows up as
        // a failure instead of as a slow pass.
        constexpr Time::DurationSeconds kVictimWaitsFor_{60.0};
        constexpr Time::DurationSeconds kMustWakeWithin_{5.0};

        void Test ()
        {
            Debug::TraceContextBumper traceCtx{"RegressionTest26_AbortDuringWaitForIOReady_"};
            Debug::TimingTrace        tt;
            // instrumented builds are slow enough that the full sweep is not worth its wall-clock there
            const unsigned kIterations_ =
                (Debug::IsRunningUnderValgrind () or Debug::kBuiltWithAddressSanitizer or Debug::kBuiltWithThreadSanitizer) ? 60u : 200u;
            constexpr unsigned        kSweepStepNanoseconds_ = 20000; // so the sweep covers 0 .. kIterations_*200ns
            unsigned                  lostWakeups{};
            [[maybe_unused]] unsigned iterations{};
            for (unsigned i = 0; i < kIterations_; ++i) {
                auto eventFD  = mkEventFD (); // never Set (), so never ready - only the abort can end this wait
                auto waitInfo = eventFD->GetWaitInfo ();
                // Anchor the abort to the moment the victim is about to enter the wait. Anchoring on Start ()
                // instead does not work: thread startup jitter (milliseconds, in an instrumented debug build)
                // dwarfs the window being aimed at, so every abort lands before the victim runs at all and
                // takes the safe CheckForInterruption path.
                atomic<bool> aboutToWait{false};
                Thread::Ptr  victim = Thread::New (
                    [&] () {
                        WaitForIOReady<SDKPollableType> waiter{waitInfo.first, waitInfo.second};
                        aboutToWait = true; // set as late as possible before the blocking call
                        (void)waiter.Wait (kVictimWaitsFor_);
                    },
                    "WaitForIOReadyAbortVictim");
                victim.Start ();
                // Busy-spin, NOT yield (): sched_yield is a syscall, and on a loaded box the main thread can
                // fail to notice the flag for tens of microseconds - already past the window being aimed at.
                while (not aboutToWait.load ())
                    ;
                // Spin, do not sleep: the window is microseconds wide and Linux timer slack is ~50us, so
                // sleep_for cannot resolve it - every "short" sleep would land well after poll () was already
                // entered, where the signal does interrupt it and nothing is lost.
                auto spinUntil = chrono::steady_clock::now () + chrono::nanoseconds{i * kSweepStepNanoseconds_};
                while (chrono::steady_clock::now () < spinUntil)
                    ;
                victim.Abort (); // exactly ONE abort - that it suffices is the property under test
                ++iterations;
                if (not victim.WaitForDoneUntilQuietly (Time::GetTickCount () + kMustWakeWithin_)) {
                    ++lostWakeups;
                    // Do not leak a thread that would otherwise sleep out kVictimWaitsFor_. Re-aborting finds it
                    // settled inside poll () by now, where the signal does interrupt it.
                    while (not victim.WaitForDoneUntilQuietly (Time::GetTickCount () + kMustWakeWithin_)) {
                        victim.Abort ();
                    }
                }
            }
            DbgTrace ("RegressionTest26: lostWakeups={} of {} iterations"_f, lostWakeups, iterations);
            EXPECT_TRUE (lostWakeups == 0);
        }
    }
}

namespace {
    namespace RegressionTest27_EventFD_ {
        /*
         *  The EventFD contract WaitForIOReady's abort wakeup and UpdatableWaitForIOReady both rely on: readable
         *  exactly while Set (), with Set () and Clear () each idempotent. mkEventFD () picks a different backend per
         *  platform, so each platform's regression run checks its own.
         */
        using namespace Stroika::Foundation::Execution::WaitForIOReadySupport;

        bool IsReadable_ (EventFD& e, Time::DurationSeconds waitUpTo)
        {
            auto waitInfo = e.GetWaitInfo ();
            return not WaitForIOReady<SDKPollableType>{waitInfo.first, waitInfo.second}.WaitQuietly (waitUpTo).empty ();
        }

        void Test ()
        {
            Debug::TraceContextBumper traceCtx{"RegressionTest27_EventFD_"};
            // generous, since a readable descriptor returns at once - it only matters if the contract is broken
            constexpr Time::DurationSeconds kReadableWithin_{10.0};
            {
                auto e = mkEventFD ();
                EXPECT_FALSE (e->IsSet ());
                EXPECT_FALSE (IsReadable_ (*e, 0s));
                // several cycles: a Clear () that fails to drain shows up as a still-readable descriptor on the next one
                for (int i = 0; i < 3; ++i) {
                    e->Set ();
                    e->Set (); // idempotent
                    EXPECT_TRUE (e->IsSet ());
                    EXPECT_TRUE (IsReadable_ (*e, kReadableWithin_));
                    e->Clear ();
                    e->Clear (); // idempotent
                    EXPECT_FALSE (e->IsSet ());
                    EXPECT_FALSE (IsReadable_ (*e, 0s));
                }
                // a Set () from another thread wakes a wait already in progress
                Thread::Ptr setter = Thread::New (
                    [&] () {
                        Sleep (100ms);
                        e->Set ();
                    },
                    "EventFDSetter");
                setter.Start ();
                EXPECT_TRUE (IsReadable_ (*e, kReadableWithin_));
                setter.Join ();
            }
            // each one owns descriptors, so a leak would exhaust a 1024-descriptor limit well before this ends
            for (int i = 0; i < 1100; ++i) {
                (void)mkEventFD ();
            }
        }
    }
}

namespace {
    namespace RegressionTest28_EventFDSetClearRace_ {
        /*
         *  Set () and Clear () racing on two threads must still leave IsSet () and the descriptor's readability
         *  agreeing - https://github.com/SophistSolutions/Stroika/issues/1175. Each call is a flag change plus a
         *  syscall, and unless the pair is atomic one call can land between the other's two steps:
         *      -   a Set () inside a Clear () leaves "set" with nothing to read. Every later Set () is then a no-op,
         *          so a wait already in progress is never woken.
         *      -   a Clear () inside a Set () leaves "clear" but readable. Every later Clear () then skips the drain,
         *          so every wait returns at once - a spin.
         *  Each round sets up one of those, makes ONE call on one thread, and repeats the other call on the other
         *  thread until it returns. That aims many attempts at the window, and neither broken state is repaired by
         *  more of the repeated call, so it is still there to be seen once both stop.
         *
         *  Probabilistic, like RegressionTest26: passing cannot prove the race gone, but failing proves it present.
         */
        using namespace Stroika::Foundation::Execution::WaitForIOReadySupport;
        using RegressionTest27_EventFD_::IsReadable_;

        void Test ()
        {
            Debug::TraceContextBumper traceCtx{"RegressionTest28_EventFDSetClearRace_"};
            Debug::TimingTrace        tt;
            // Enough that the rarer case (Clear inside Set) shows reliably - still cheap under asan/ubsan, but not under
            // tsan, which slows every syscall and atomic far more; it loses nothing, as this race is not a data race.
            // Under valgrind, just a few: it runs one thread at a time, so it can hardly hit the race, and each busy-spin
            // handoff costs a whole scheduling slice - but a few rounds still put memcheck over both Set/Clear paths.
            const unsigned kRounds_ = Debug::IsRunningUnderValgrind () ? 4u : Debug::kBuiltWithThreadSanitizer ? 2000u : 20000u;
            // Under valgrind every wait below also yields: a spin that never gives up the one core valgrind runs threads on can
            // starve the thread it waits for (4 rounds did not finish on 24.04's valgrind 3.22), and the window cannot be hit there anyway
            const bool kYieldInSpins_ = Debug::IsRunningUnderValgrind ();
            // generous, since a readable descriptor returns at once - and only paid on a failure
            constexpr Time::DurationSeconds kReadableWithin_{10.0};
            auto                            e = mkEventFD ();
            // odd rounds: helper calls Clear () once, main repeats Set (). Even rounds: main calls Set () once, helper repeats Clear ().
            atomic<unsigned> go{0};         // main -> helper: start this round
            atomic<unsigned> mainDone{0};   // main -> helper: this round's one Set () returned
            atomic<unsigned> helperDone{0}; // helper -> main: this round's Clear ()s returned
            atomic<bool>     stop{false};   // main -> helper: no more rounds
            Thread::Ptr      helper = Thread::New (
                [&] () {
                    for (unsigned round = 1; round <= kRounds_; ++round) {
                        // Busy-spin, NOT yield (), for the same reason as RegressionTest26: the window is microseconds wide
                        while (go.load () < round) {
                            if (stop) {
                                return;
                            }
                            if (kYieldInSpins_) {
                                this_thread::yield ();
                            }
                        }
                        if (round % 2 == 1) {
                            e->Clear ();
                        }
                        else {
                            do {
                                e->Clear ();
                                if (kYieldInSpins_) {
                                    this_thread::yield ();
                                }
                            } while (mainDone.load () < round);
                        }
                        helperDone = round;
                    }
                },
                "EventFDSetClearRace");
            helper.Start ();
            [[maybe_unused]] auto&&   cleanup = Finally ([&] () noexcept {
                stop = true;
                helper.Join ();
            });
            [[maybe_unused]] unsigned rounds{};
            bool                      agreed = true;
            for (unsigned round = 1; round <= kRounds_ and agreed; ++round) {
                e->Set ();
                e->Clear (); // clear with nothing to read, from ANY state - including the previous round's mismatch
                if (round % 2 == 1) {
                    e->Set ();
                }
                go = round;
                if (round % 2 == 1) {
                    do {
                        e->Set ();
                        if (kYieldInSpins_) {
                            this_thread::yield ();
                        }
                    } while (helperDone.load () < round);
                }
                else {
                    e->Set ();
                    mainDone = round;
                    while (helperDone.load () < round) {
                        if (kYieldInSpins_) {
                            this_thread::yield ();
                        }
                    }
                }
                ++rounds;
                bool isSet = e->IsSet ();
                agreed     = isSet == IsReadable_ (*e, isSet ? kReadableWithin_ : 0s);
                if (not agreed) {
                    DbgTrace ("RegressionTest28: round {} ({}) left IsSet ()={}, but readable={}"_f, round,
                              round % 2 == 1 ? "Set inside Clear"_k : "Clear inside Set"_k, isSet, not isSet);
                }
            }
            DbgTrace ("RegressionTest28: {} rounds, agreed={}"_f, rounds, agreed);
            EXPECT_TRUE (agreed);
        }
    }
}

namespace {
    namespace RegressionTest29_UpdatableWaitForIOReadyDurationOverload_ {
        /*
         *  WaitQuietly (const Time::Duration&) used to call itself - overload resolution prefers the exact match
         *  over converting to DurationSeconds - so it recursed until the stack overflowed (or, with tail calls
         *  optimized, spun forever). Nothing called it, which is how it went unnoticed.
         */
        void Test ()
        {
            Debug::TraceContextBumper traceCtx{"RegressionTest29_UpdatableWaitForIOReadyDurationOverload_"};
            UpdatableWaitForIOReady<> poller;
            EXPECT_TRUE (poller.WaitQuietly (Time::Duration{0.1}).empty ()); // nothing to wait on, so this just times out
        }
    }
}

namespace {
    namespace RegressionTest30_AbortWhileBusyInStdLibrary_ {
        /*
         *  Abort () interrupts a thread with a signal (POSIX), which can land anywhere in it - here, inside the standard library:
         *  debug-mode container iterators, and shared_ptr atomics, which may each hold a lock for a moment. A signal handler that
         *  needs the same lock deadlocks the thread on itself (#128) - and then any thread that next needs that lock, this one
         *  too. So a watchdog on a thread of its own, touching no container, aborts the process if the trials stop: for a core
         *  dump, and a prompt failure rather than a hung test run.
         *
         *  Abort () sets the thread's abort flag before it sends the signal, so the thread looks for the flag only every few
         *  milliseconds - else it would usually see it, and be on its way out, before the signal came.
         */
        void Test ()
        {
            Debug::TraceContextBumper traceCtx{"RegressionTest30_AbortWhileBusyInStdLibrary_"};
            const unsigned int        kTrials = Debug::IsRunningUnderValgrind () ? 20 : 500;
            atomic<unsigned int>      trialsDone{0};
            atomic<bool>              finished{false};
            std::thread               watchdog{[&] () {
                unsigned int lastSeen    = 0;
                auto         lastChanged = chrono::steady_clock::now ();
                while (not finished) {
                    this_thread::sleep_for (100ms);
                    if (unsigned int done = trialsDone; done != lastSeen) {
                        lastSeen    = done;
                        lastChanged = chrono::steady_clock::now ();
                    }
                    else if (chrono::steady_clock::now () - lastChanged > 60s) {
                        cerr << "RegressionTest30_AbortWhileBusyInStdLibrary_: stuck at trial " << done
                             << " for 60s - deadlocked in the signal handler? - aborting for a core dump" << endl;
                        abort ();
                    }
                }
            }};
            [[maybe_unused]] auto&&   stopWatchdog = Finally ([&] () noexcept {
                finished = true;
                watchdog.join ();
            });
            for (unsigned int trial = 0; trial < kTrials; ++trial) {
                atomic<bool> running{false};
                Thread::Ptr  t = Thread::New (
                    [&running] () {
                        vector<vector<int>> vs (64, vector<int> (2)); // many containers, so their locks cover the pool
#if not defined(__cpp_lib_atomic_shared_ptr)
                        shared_ptr<int> sp = make_shared<int> (1);
#endif
                        running        = true;
                        auto nextCheck = chrono::steady_clock::now () + 2ms;
                        while (true) {
                            for (const vector<int>& v : vs) {
                                for (auto i = v.begin (); i != v.end (); ++i) {
                                }
                            }
#if not defined(__cpp_lib_atomic_shared_ptr)
                            [[maybe_unused]] shared_ptr<int> copy = atomic_load (&sp);
#endif
                            if (chrono::steady_clock::now () > nextCheck) {
                                Thread::CheckForInterruption ();
                                nextCheck = chrono::steady_clock::now () + 2ms;
                            }
                        }
                    },
                    Thread::eAutoStart, "busy"sv);
                while (not running) {
                    this_thread::yield ();
                }
                t.AbortAndWaitForDone ();
                ++trialsDone;
            }
        }
    }
}

namespace {
    /*
     *  Many consumers: each item is taken by exactly one, and the end of input reaches every one - though an item, or the end of
     *  input, wakes just one waiting consumer (the next is woken as that one's lock ends)
     */
    void RegressionTest31_BlockingQueueManyConsumers_ ()
    {
        Debug::TraceContextBumper ctx{"RegressionTest31_BlockingQueueManyConsumers_"};
        constexpr int             kConsumers_ = 32;
        constexpr int             kItems_     = 10'000;
        BlockingQueue<int>        q;
        atomic<int>               taken{0};
        atomic<long long>         sum{0};
        atomic<int>               sawEnd{0};
        Sequence<Thread::Ptr>     consumers;
        for (int i = 0; i < kConsumers_; ++i) {
            consumers.push_back (Thread::New (
                [&] () {
                    try {
                        while (true) {
                            sum += q.RemoveHead ();
                            ++taken;
                        }
                    }
                    catch (const Streams::EOFException&) {
                        ++sawEnd;
                    }
                },
                Thread::eAutoStart));
        }
        [[maybe_unused]] auto&& cleanup = Execution::Finally ([&] () noexcept { Thread::AbortAndWaitForDone (consumers); });
        Execution::Sleep (50ms); // all waiting: an item each wakes one
        for (int i = 1; i <= kItems_; ++i) {
            q.AddTail (i);
        }
        q.SignalEndOfInput ();
        Thread::WaitForDone (consumers, 60s);
        EXPECT_EQ (taken, kItems_);
        EXPECT_EQ (sum, static_cast<long long> (kItems_) * (kItems_ + 1) / 2);
        EXPECT_EQ (sawEnd, kConsumers_);
    }
}

namespace {
    /*
     *  RemoveHead and RemoveHeadIfPossible are cancellation points even with an item ready: a thread being aborted that calls
     *  one throws, and the item stays queued
     */
    void RegressionTest32_BlockingQueueRemoveIsACancellationPoint_ ()
    {
        Debug::TraceContextBumper ctx{"RegressionTest32_BlockingQueueRemoveIsACancellationPoint_"};
        for (bool ifPossible : {false, true}) {
            BlockingQueue<int> q;
            q.AddTail (1);
            atomic<bool> running{false};
            atomic<bool> abortRequested{false};
            atomic<bool> threw{false};
            Thread::Ptr  t = Thread::New (
                [&] () {
                    running = true;
                    while (not abortRequested) {
                        this_thread::yield (); // not a cancellation point
                    }
                    try {
                        if (ifPossible) {
                            (void)q.RemoveHeadIfPossible ();
                        }
                        else {
                            (void)q.RemoveHead ();
                        }
                    }
                    catch (const Thread::AbortException&) {
                        threw = true;
                        throw;
                    }
                },
                Thread::eAutoStart);
            while (not running) { // a thread aborted before it starts never runs
                this_thread::yield ();
            }
            t.Abort ();
            abortRequested = true;
            t.WaitForDone ();
            EXPECT_EQ (q.size (), 1u) << (ifPossible ? "RemoveHeadIfPossible" : "RemoveHead") << " took the item ready, though aborted";
            EXPECT_TRUE (threw);
        }
    }
}

namespace {
    namespace RegressionTest25_AbortNotYetStartedThread_ {
        void Test ()
        {
            Debug::TraceContextBumper traceCtx{"RegressionTest25_AbortNotYetStartedThread_"};
            Thread::Ptr               t1 = Thread::New ([&] () { Sleep (30s); }, "t1"sv);
            t1.AbortAndWaitForDone ();
        }
    }
}

namespace {
    /*
     *  ThreadPool::AbortTasks with a task running: the aborted thread's cleanup takes the pool's lock, so AbortTasks must not wait
     *  for it holding that lock - and the pool runs tasks again afterwards
     */
    GTEST_TEST (Foundation_Execution_Threads, ThreadPool_AbortTasksWhileOneRuns_)
    {
        Debug::TraceContextBumper traceCtx{"ThreadPool_AbortTasksWhileOneRuns_"};
        ThreadPool                p{ThreadPool::Options{.fThreadCount = 1}};
        WaitableEvent             started;
        WaitableEvent             neverSet;
        p.AddTask ([&] () {
            started.Set ();
            neverSet.Wait (); // until aborted
        });
        started.Wait ();
        EXPECT_NO_THROW (p.AbortTasks (5s));
        EXPECT_EQ (p.GetPoolSize (), 1u);
        atomic<bool>       ran{false};
        ThreadPool::TaskID task = p.AddTask ([&] () { ran = true; });
        EXPECT_NO_THROW (p.WaitForTask (task, 5s));
        EXPECT_TRUE (ran);
    }

    /*
     *  ThreadPool::SetPoolSize, shrinking, stops the thread it takes out - so once the pool is gone, no thread of it is left running
     */
    GTEST_TEST (Foundation_Execution_Threads, ThreadPool_ShrinkStopsTheThread_)
    {
        Debug::TraceContextBumper traceCtx{"ThreadPool_ShrinkStopsTheThread_"};
#if qStroika_Foundation_Execution_Thread_SupportThreadStatistics
        const Containers::Set<Thread::IDType> before{Thread::GetStatistics ().fRunningThreads};
        {
            ThreadPool p{ThreadPool::Options{.fThreadCount = 2}};
            p.SetPoolSize (1);
            EXPECT_EQ (p.GetPoolSize (), 1u);
        }
        size_t leftRunning = Thread::GetStatistics ().fRunningThreads.Where ([&] (Thread::IDType id) { return not before.Contains (id); }).size ();
        EXPECT_EQ (leftRunning, 0u);
#else
        GTEST_SKIP () << "needs thread statistics (qStroika_Foundation_Execution_Thread_SupportThreadStatistics)";
#endif
    }

    /*
     *  ThreadPool::GetTaskInfo: a running task's, a pending one's, and nullopt once each is done
     */
    GTEST_TEST (Foundation_Execution_Threads, ThreadPool_GetTaskInfo_)
    {
        Debug::TraceContextBumper traceCtx{"ThreadPool_GetTaskInfo_"};
        ThreadPool                p{ThreadPool::Options{.fThreadCount = 1}};
        WaitableEvent             started;
        WaitableEvent             go;
        ThreadPool::TaskID        running = p.AddTask (
            [&] () {
                started.Set ();
                go.Wait ();
            },
            "running"sv);
        ThreadPool::TaskID pending = p.AddTask ([] () {}, "pending"sv);
        started.Wait ();
        optional<ThreadPool::TaskInfo> runningInfo = p.GetTaskInfo (running);
        ASSERT_TRUE (runningInfo.has_value ());
        EXPECT_EQ (runningInfo->fID, running);
        EXPECT_EQ (runningInfo->fName, "running"sv);
        EXPECT_TRUE (runningInfo->IsRunning ());
        optional<ThreadPool::TaskInfo> pendingInfo = p.GetTaskInfo (pending);
        ASSERT_TRUE (pendingInfo.has_value ());
        EXPECT_EQ (pendingInfo->fName, "pending"sv);
        EXPECT_FALSE (pendingInfo->IsRunning ());
        go.Set ();
        p.WaitForTasksDone (5s);
        EXPECT_FALSE (p.GetTaskInfo (running).has_value ());
        EXPECT_FALSE (p.GetTaskInfo (pending).has_value ());
    }

    /*
     *  ThreadPool runs tasks at once when it has idle threads for them: two tasks, each waiting for the other to start, on two
     *  idle threads - neither may have to wait for the other to end
     */
    GTEST_TEST (Foundation_Execution_Threads, ThreadPool_IdleThreadsTakePendingTasks_)
    {
        Debug::TraceContextBumper traceCtx{"ThreadPool_IdleThreadsTakePendingTasks_"};
        ThreadPool                p{ThreadPool::Options{.fThreadCount = 2}};
        for (int i = 0; i < 200; ++i) {
            atomic<int> started{0};
            atomic<int> together{0}; // tasks that saw the other start
            atomic<int> done{0};
            auto        task = [&] () {
                ++started;
                for (Time::TimePointSeconds giveUpAt = Time::GetTickCount () + 5s; started < 2 and Time::GetTickCount () < giveUpAt;) {
                    this_thread::yield ();
                }
                if (started == 2) {
                    ++together;
                }
                ++done;
            };
            p.AddTask (task);
            p.AddTask (task);
            while (done < 2) {
                this_thread::yield ();
            }
            ASSERT_EQ (together, 2) << "iteration " << i;
        }
    }

    /*
     *  A finished task whose captures take long to destroy (a socket, closing) holds up only its own thread: the pool's other
     *  thread takes, and runs, the next task meanwhile (#1381)
     */
    GTEST_TEST (Foundation_Execution_Threads, ThreadPool_SlowToDestroyTaskHoldsUpNoOther_)
    {
        Debug::TraceContextBumper traceCtx{"ThreadPool_SlowToDestroyTaskHoldsUpNoOther_"};
        WaitableEvent             allAdded;
        WaitableEvent             destroying;
        WaitableEvent             destroyed;
        WaitableEvent             nextTaskRan;
        atomic<bool>              ranMeanwhile{false};
        struct SlowToDestroy_ {
            function<void ()> fOnDestroy;
            ~SlowToDestroy_ ()
            {
                fOnDestroy ();
            }
        };
        ThreadPool p{ThreadPool::Options{.fThreadCount = 2}};
        {
            auto slow        = make_shared<SlowToDestroy_> ();
            slow->fOnDestroy = [&] () {
                destroying.Set ();
                ranMeanwhile = nextTaskRan.WaitQuietly (5s) == WaitableEvent::WaitStatus::eTriggered;
                destroyed.Set ();
            };
            p.AddTask ([&allAdded, slow] () { allAdded.Wait (); });
        }
        allAdded.Set (); // only now, so the pool holds the last reference to slow
        destroying.Wait (30s);
        p.AddTask ([&] () { nextTaskRan.Set (); });
        destroyed.Wait (30s);
        EXPECT_TRUE (ranMeanwhile) << "no other task ran while one's captures were being destroyed";
    }

    /*
     *  ThreadPool's waits end once what they wait for happens: WaitForTask once its task is done, AddTask with a QMax once the
     *  queue has room
     */
    GTEST_TEST (Foundation_Execution_Threads, ThreadPool_WaitsEndPromptly_)
    {
        Debug::TraceContextBumper traceCtx{"ThreadPool_WaitsEndPromptly_"};
        ThreadPool                p{ThreadPool::Options{.fThreadCount = 1}};
        Time::TimePointSeconds    start = Time::GetTickCount ();
        for (int i = 0; i < 5; ++i) {
            p.WaitForTask (p.AddTask ([] () { Execution::Sleep (10ms); }));
        }
        // each WaitForTask returns about 10ms after its task is added; checking once a second, the five took 5s
        EXPECT_LT ((Time::GetTickCount () - start).count (), 2.5);
        start = Time::GetTickCount ();
        for (int i = 0; i < 20; ++i) {
            p.AddTask ([] () { Execution::Sleep (5ms); }, ThreadPool::QMax{.fLength = 1, .fAddBlockTimeout = 30s});
        }
        // each AddTask waits at most about 5ms for room; checking twice a second, the twenty took about 5s
        EXPECT_LT ((Time::GetTickCount () - start).count (), 2.5);
        p.WaitForTasksDone (30s);
    }

    /*
     *  ThreadPool::SetPoolSize, shrinking with every thread busy: a busy thread goes once its running task ends - SetPoolSize
     *  waits for that - and the pool runs tasks as before
     */
    GTEST_TEST (Foundation_Execution_Threads, ThreadPool_ShrinkWhileBusy_)
    {
        Debug::TraceContextBumper traceCtx{"ThreadPool_ShrinkWhileBusy_"};
        ThreadPool                p{ThreadPool::Options{.fThreadCount = 2}};
        WaitableEvent             go;
        atomic<int>               started{0};
        for (int i = 0; i < 2; ++i) {
            p.AddTask ([&] () {
                ++started;
                go.Wait ();
            });
        }
        while (started < 2) {
            this_thread::yield ();
        }
        Thread::Ptr releaser = Thread::New (
            [&] () {
                Execution::Sleep (200ms);
                go.Set ();
            },
            Thread::eAutoStart);
        p.SetPoolSize (1);
        EXPECT_EQ (p.GetPoolSize (), 1u);
        releaser.Join ();
        atomic<bool>       ran{false};
        ThreadPool::TaskID task = p.AddTask ([&] () { ran = true; });
        EXPECT_NO_THROW (p.WaitForTask (task, 5s));
        EXPECT_TRUE (ran);
    }

    /*
     *  ThreadPool::AddTaskWithResult: GetResult () gives the task's value or exception - operation_canceled for a task aborted
     *  while it ran, or removed before it ran - and waiting in it is a cancellation point, with a timeout
     */
    GTEST_TEST (Foundation_Execution_Threads, ThreadPool_AddTaskWithResult_)
    {
        Debug::TraceContextBumper traceCtx{"ThreadPool_AddTaskWithResult_"};
        ThreadPool                p{ThreadPool::Options{.fThreadCount = 1}};
        EXPECT_EQ (p.AddTaskWithResult ([] () { return 6 * 7; }, "answer"sv).GetResult (), 42);
        EXPECT_NO_THROW (p.AddTaskWithResult ([] () {}).GetResult ());
        auto thrower = p.AddTaskWithResult ([] () -> int { throw range_error{"thrown by the task"}; });
        EXPECT_THROW (thrower.GetResult (), range_error);
        EXPECT_THROW (thrower.GetResult (), range_error); // every call, and every copy, shares the one result
        auto throwsA = [] (const function<void ()>& getResult, errc e) {
            try {
                getResult ();
            }
            catch (const system_error& se) {
                return IsA (se, e);
            }
            return false;
        };
        WaitableEvent started;
        WaitableEvent neverSet;
        auto          running = p.AddTaskWithResult ([&] () {
            started.Set ();
            neverSet.Wait (); // until aborted
        });
        auto          pending = p.AddTaskWithResult ([] () { return 1; });
        started.Wait ();
        EXPECT_FALSE (running.IsDone ());
        EXPECT_TRUE (throwsA ([&] () { running.GetResult (10ms); }, errc::timed_out));
        // a thread waiting in GetResult is aborted at once, though the task still runs
        Thread::Ptr waiter = Thread::New ([&] () { running.GetResult (); }, Thread::eAutoStart);
        Execution::Sleep (50ms);
        EXPECT_NO_THROW (waiter.AbortAndWaitForDone (5s));
        p.AbortTasks (5s);
        EXPECT_TRUE (throwsA ([&] () { running.GetResult (); }, errc::operation_canceled));
        EXPECT_TRUE (throwsA ([&] () { pending.GetResult (); }, errc::operation_canceled));
    }

    /*
     *  ConditionVariable::wait_until, with a predicate, throws in an aborted thread even when the predicate comes true with the
     *  abort - as it does when the abort comes before the wait
     */
    GTEST_TEST (Foundation_Execution_Threads, ConditionVariable_AbortThrowsEvenWhenReady_)
    {
        Debug::TraceContextBumper traceCtx{"ConditionVariable_AbortThrowsEvenWhenReady_"};
        ConditionVariable<>       cv;
        bool                      ready{false}; // under cv.fMutex
        atomic<bool>              waiting{false};
        atomic<bool>              returned{false};
        Thread::Ptr               t = Thread::New (
            [&] () {
                ConditionVariable<>::LockType lock{cv.fMutex};
                waiting = true;
                (void)cv.wait_until (lock, Time::GetTickCount () + 30s, [&] () { return ready; });
                returned = true;
            },
            Thread::eAutoStart);
        while (not waiting) {
            this_thread::yield ();
        }
        {
            // the lock is free only once t waits: the predicate comes true and t is aborted, before t can wake
            ConditionVariable<>::QuickLockType lock{cv.fMutex};
            ready = true;
            t.Abort ();
        }
        cv.notify_all ();
        t.WaitForDone ();
        EXPECT_FALSE (returned);
    }

    /*
     *  An abort ends Sleep at once, however it is timed - requested before Sleep starts, or while it sleeps
     */
    GTEST_TEST (Foundation_Execution_Threads, Sleep_EndsWhenAborted_)
    {
        Debug::TraceContextBumper traceCtx{"Sleep_EndsWhenAborted_"};
        for (bool abortFirst : {true, false}) {
            atomic<bool> running{false};
            atomic<bool> aborted{false};
            Thread::Ptr  t = Thread::New (
                [&] () {
                    running = true;
                    while (abortFirst and not aborted) {
                        this_thread::yield ();
                    }
                    Execution::Sleep (10s);
                },
                Thread::eAutoStart);
            while (not running) {
                this_thread::yield ();
            }
            if (not abortFirst) {
                this_thread::sleep_for (100ms); // so t is asleep
            }
            t.Abort ();
            aborted = true;
            EXPECT_TRUE (t.WaitForDoneUntilQuietly (Time::GetTickCount () + 5s)) << "abortFirst=" << abortFirst;
            t.WaitForDone ();
        }
    }

    /*
     *  Sleep and SleepUntil last their whole time; Sleep (0) leaves none remaining
     */
    GTEST_TEST (Foundation_Execution_Threads, Sleep_LastsItsTime_)
    {
        Debug::TraceContextBumper traceCtx{"Sleep_LastsItsTime_"};
        Time::TimePointSeconds    start = Time::GetTickCount ();
        Execution::Sleep (100ms);
        EXPECT_GE (Time::GetTickCount () - start, 100ms);
        Time::TimePointSeconds until = Time::GetTickCount () + 50ms;
        Execution::SleepUntil (until);
        EXPECT_GE (Time::GetTickCount (), until);
    }

    /*
     *  A copy of a Synchronized container, taken under its lock, read on another thread and dropped, while the original is
     *  written: once the copy is gone, copy-on-write writes in place - so the copy's reads must happen-before that write, or it
     *  is a data race (which ThreadSanitizer reports; @see qCompilerAndStdLib_shared_ptr_copy_is_acquire)
     */
    GTEST_TEST (Foundation_Execution_Threads, SynchronizedSequence_CopyReadElsewhereWhileWritten_)
    {
        Debug::TraceContextBumper traceCtx{"SynchronizedSequence_CopyReadElsewhereWhileWritten_"};
#if defined(_GLIBCXX_RELEASE) and not qCompilerAndStdLib_shared_ptr_copy_is_acquire
        // the define is 0 here, so ThreadSanitizer builds fall back to a fence, which it cannot see: check the newer library
        Stroika::Frameworks::Test::WarnTestIssue (
            "libstdc++ {} is outside the versions qCompilerAndStdLib_shared_ptr_copy_is_acquire was checked for: "
            "check its ext/atomicity.h"_f(_GLIBCXX_RELEASE));
#endif
        constexpr int kSize_ = 64;
        // under valgrind, which runs one thread at a time, each read waits seconds for the writes it spins on - and memcheck,
        // seeing no races, needs only a few
        const int                   kReads_ = Debug::IsRunningUnderValgrind () ? 10 : 2000;
        Synchronized<Sequence<int>> s;
        for (int i = 0; i < kSize_; ++i) {
            s.rwget ()->push_back (0);
        }
        // counted relaxed (each read and write): they order nothing, for ThreadSanitizer or anyone
        atomic<int>  nReads{0};
        atomic<int>  nWrites{0};
        atomic<bool> stop{false};
        long long    readSum = 0; // checked below, so an optimizer cannot drop the reads
        Thread::Ptr  reader  = Thread::New (
            [&] () {
                long long sum = 0;
                while (not stop) {
                    for (int i : s.load ()) {
                        sum += i;
                    }
                    nReads.fetch_add (1, memory_order_relaxed);
                    // the copy gone and the lock free, wait for two more writes - the second surely made after the copy went,
                    // so in place
                    int seen = nWrites.load (memory_order_relaxed);
                    while (nWrites.load (memory_order_relaxed) < seen + 2 and not stop) {
                        this_thread::yield ();
                    }
                }
                readSum = sum;
            },
            Thread::eAutoStart);
        int i = 0;
        for (; nReads.load (memory_order_relaxed) < kReads_; ++i) {
            s.rwget ()->SetAt (i % kSize_, i);
            nWrites.fetch_add (1, memory_order_relaxed);
        }
        stop = true;
        reader.WaitForDone ();
        EXPECT_GE (readSum, 0); // every value written is
        EXPECT_EQ (s.load ()[(i - 1) % kSize_], i - 1);
    }

    GTEST_TEST (Foundation_Execution_Threads, all)
    {
#if qStroika_Foundation_Execution_Thread_SupportThreadStatistics
        [[maybe_unused]] auto&& cleanupReport = Finally ([] () noexcept {
            auto runningThreads = Execution::Thread::GetStatistics ().fRunningThreads;
            DbgTrace ("Total Running threads at end: {}"_f, runningThreads.size ());
            for (Execution::Thread::IDType threadID : runningThreads) {
                DbgTrace ("Exiting main with thread {} running"_f, Characters::ToString (threadID));
            }
            EXPECT_TRUE (runningThreads.size () == 0);
        });
#endif
        RegressionTest1_ ();
        RegressionTest2_ ();
        RegressionTest3_WaitableEvents_ ();
        RegressionTest4_Synchronized_::DoIt ();
        RegressionTest5_Aborting_ ();
        RegressionTest6_ThreadWaiting_ ();
        RegressionTest7_SimpleThreadPool_ ();
        RegressionTest8_ThreadPool_ ();
        RegressionTest9_ThreadsAbortingEarly_ ();
        RegressionTest10_BlockingQueue_ ();
        RegressionTest11_AbortSubAbort_ ();
        RegressionTest12_WaitAny_ ();
        RegressionTest13_WaitAll_ ();
        RegressionTest14_SpinLock_ ();
        RegressionTest14b_SpinLock_PublishesWhatItProtects_ ();
        RegressionTest15_ThreadPoolStarvationBug_ ();
        RegressionTest16_SimpleThreadConstructDestructLeak_::RunTests ();
        RegressionTest18_RWSynchronized_::DoIt ();
        RegressionTest19_ThreadPoolAndBlockingQueue_::DoIt ();
        RegressionTest20_BlockingQueueWithRemoveHeadIfPossible_ ();
        RegressionTest21_BlockingQueueAbortWhileBlockedWaiting_ ();
        RegressionTest22_SycnhonizedUpgradeLock_ ();
        RegressionTest23_SycnhonizedWithTimeout_ ();
        RegressionTest24_qCompiler_SanitizerDoubleLockWithConditionVariables_Buggy_ ();
        RegressionTest25_AbortNotYetStartedThread_::Test ();
        RegressionTest26_AbortDuringWaitForIOReady_::Test ();
        RegressionTest27_EventFD_::Test ();
        RegressionTest28_EventFDSetClearRace_::Test ();
        RegressionTest29_UpdatableWaitForIOReadyDurationOverload_::Test ();
        RegressionTest30_AbortWhileBusyInStdLibrary_::Test ();
        RegressionTest31_BlockingQueueManyConsumers_ ();
        RegressionTest32_BlockingQueueRemoveIsACancellationPoint_ ();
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
