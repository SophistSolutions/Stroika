/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
//  TEST    Foundation::Execution::ThreadSafetyBuiltinObject
#include "Stroika/Foundation/StroikaPreComp.h"

#include <atomic>
#include <iostream>
#include <mutex>

#include "Stroika/Foundation/Cache/LRUCache.h"
#include "Stroika/Foundation/Cache/TimedCache.h"
#include "Stroika/Foundation/Characters/Format.h"
#include "Stroika/Foundation/Characters/StringBuilder.h"
#include "Stroika/Foundation/Containers/Bijection.h"
#include "Stroika/Foundation/Containers/Collection.h"
#include "Stroika/Foundation/Containers/Deque.h"
#include "Stroika/Foundation/Containers/Mapping.h"
#include "Stroika/Foundation/Containers/MultiSet.h"
#include "Stroika/Foundation/Containers/Queue.h"
#include "Stroika/Foundation/Containers/Sequence.h"
#include "Stroika/Foundation/Containers/Set.h"
#include "Stroika/Foundation/Containers/SortedCollection.h"
#include "Stroika/Foundation/Containers/SortedMapping.h"
#include "Stroika/Foundation/Containers/SortedMultiSet.h"
#include "Stroika/Foundation/Containers/SortedSet.h"
#include "Stroika/Foundation/Containers/Stack.h"
#include "Stroika/Foundation/DataExchange/StructuredStreamEvents/IConsumer.h"
#include "Stroika/Foundation/DataExchange/XML/SAXReader.h"
#include "Stroika/Foundation/DataExchange/XML/Schema.h"
#include "Stroika/Foundation/Debug/Visualizations.h"
#include "Stroika/Foundation/Execution/Finally.h"
#include "Stroika/Foundation/Execution/NullLock.h"
#include "Stroika/Foundation/Execution/Sleep.h"
#include "Stroika/Foundation/Execution/Synchronized.h"
#include "Stroika/Foundation/Execution/Thread.h"
#include "Stroika/Foundation/Math/Common.h"
#include "Stroika/Foundation/Memory/BLOB.h"
#include "Stroika/Foundation/Memory/Optional.h"
#include "Stroika/Foundation/Streams/InputStream.h"
#include "Stroika/Foundation/Time/DateTime.h"
#include "Stroika/Foundation/Traversal/DiscreteRange.h"

#if qStroika_HasComponent_libxml2
#include "Stroika/Foundation/DataExchange/XML/Providers/LibXML2.h"
#endif
#if qStroika_HasComponent_xerces
#include "Stroika/Foundation/DataExchange/XML/Providers/Xerces.h"
#endif

#include "Stroika/Frameworks/Test/ArchtypeClasses.h"
#include "Stroika/Frameworks/Test/TestHarness.h"

using namespace Stroika::Foundation;
using namespace Characters;
using namespace Containers;
using namespace Execution;

using namespace Stroika::Frameworks;

using Test::ArchtypeClasses::OnlyDefaultConstructibleAndMoveable;

#if qStroika_HasComponent_googletest
namespace {
    bool kVerySlow_ = qStroika_Foundation_Debug_AssertionsChecked and (Debug::IsRunningUnderValgrind () or Debug::kBuiltWithThreadSanitizer);
    bool kSortaSlow_ = qStroika_Foundation_Debug_AssertionsChecked or Debug::IsRunningUnderValgrind () or Debug::kBuiltWithThreadSanitizer;
}

namespace {
    template <typename ITERABLE_TYPE, typename LOCK_TYPE>
    Thread::Ptr mkIterateOverThread_ (Synchronized<ITERABLE_TYPE>* iterable, LOCK_TYPE* lock, unsigned int repeatCount)
    {
        using value_type = typename ITERABLE_TYPE::value_type;
        return Thread::New ([iterable, lock, repeatCount] () {
            Debug::TraceContextBumper traceCtx{"{}IterateOverThread::MAIN..."};
            for (unsigned int i = 0; i < repeatCount; ++i) {
                lock_guard critSec{*lock};
                for (value_type e : iterable->load ()) {
                    [[maybe_unused]] value_type e2 = e; // do something
                }
            }
        });
    };
}

namespace {
    template <typename ITERABLE_TYPE, typename ITERABLE_TYPE2, typename LOCK_TYPE>
    Thread::Ptr mkOverwriteThread_ (ITERABLE_TYPE* oneToKeepOverwriting, ITERABLE_TYPE2 elt1, ITERABLE_TYPE2 elt2, LOCK_TYPE* lock, unsigned int repeatCount)
    {
        return Thread::New ([oneToKeepOverwriting, lock, repeatCount, elt1, elt2] () {
            Debug::TraceContextBumper traceCtx{"{}OverwriteThread::MAIN..."};
            for (unsigned int i = 0; i < repeatCount; ++i) {
                for (int ii = 0; ii <= 100; ++ii) {
                    if (Math::IsOdd (ii)) {
                        lock_guard critSec{*lock};
                        (*oneToKeepOverwriting) = elt1;
                    }
                    else {
                        lock_guard critSec{*lock};
                        (*oneToKeepOverwriting) = elt2;
                    }
                }
            }
        });
    };
}

namespace {
    namespace AssignAndIterateAtSameTimeTest_1_ {
        template <typename ITERABLE_TYPE>
        void DoItOnce_ (ITERABLE_TYPE elt1, ITERABLE_TYPE elt2, unsigned int repeatCount)
        {
            Debug::TraceContextBumper traceCtx{"{}::AssignAndIterateAtSameTimeTest_1_::DoIt::DoItOnce_ ()"};
            NullLock                  lock;
            //mutex lock;
            Synchronized<ITERABLE_TYPE> oneToKeepOverwriting{elt1};
            Thread::Ptr                 iterateThread   = mkIterateOverThread_ (&oneToKeepOverwriting, &lock, repeatCount);
            Thread::Ptr                 overwriteThread = mkOverwriteThread_ (&oneToKeepOverwriting, elt1, elt2, &lock, repeatCount);
            Thread::Start ({iterateThread, overwriteThread});
            Thread::WaitForDone ({iterateThread, overwriteThread});
        }
        GTEST_TEST (Foundation_Execution_ThreadSafetyBuiltinObject, AssignAndIterateAtSameTimeTest_)
        {
            Debug::TraceContextBumper traceCtx{"AssignAndIterateAtSameTimeTest_"};
            static const unsigned int kRepeatCount_ = kVerySlow_ ? 100u : 500u;
            //const unsigned int kRepeatCount_ = 1;
            static const initializer_list<int>            kOrigValueInit_       = {1, 3, 4, 5, 6, 33, 12, 13};
            static const initializer_list<int>            kUpdateValueInit_     = {4, 5, 6, 33, 12, 34, 596, 13, 1, 3, 99, 33, 4, 5};
            static const initializer_list<pair<int, int>> kOrigPairValueInit_   = {{1, 3}, {4, 5}, {6, 33}, {12, 13}};
            static const initializer_list<pair<int, int>> kUPairpdateValueInit_ = {
                pair<int, int> (4, 5), pair<int, int> (6, 33),  pair<int, int> (12, 34), pair<int, int> (596, 13),
                pair<int, int> (1, 3), pair<int, int> (99, 35), pair<int, int> (4, 5)};
            DoItOnce_<String> ("123456789"_k, "abcdedfghijkqlmopqrstuvwxyz", kRepeatCount_);
            DoItOnce_<Bijection<int, int>> (Bijection<int, int> (kOrigPairValueInit_), Bijection<int, int>{kUPairpdateValueInit_}, kRepeatCount_);
            DoItOnce_<Collection<int>> (Collection<int>{kOrigValueInit_}, Collection<int>{kUpdateValueInit_}, kRepeatCount_);
            // Queue/Deque NYI here cuz of assign from initializer
            //DoItOnce_<Deque<int>> (Deque<int> (kOrigValueInit_), Deque<int> (kUpdateValueInit_), kRepeatCount_);
            //DoItOnce_<Queue<int>> (Queue<int> (kOrigValueInit_), Queue<int> (kUpdateValueInit_), kRepeatCount_);
            DoItOnce_<MultiSet<int>> (MultiSet<int>{kOrigValueInit_}, MultiSet<int>{kUpdateValueInit_}, kRepeatCount_);
            DoItOnce_<Mapping<int, int>> (Mapping<int, int>{kOrigPairValueInit_}, Mapping<int, int>{kUPairpdateValueInit_}, kRepeatCount_);
            DoItOnce_<Sequence<int>> (Sequence<int>{kOrigValueInit_}, Sequence<int>{kUpdateValueInit_}, kRepeatCount_);
            DoItOnce_<Set<int>> (Set<int> (kOrigValueInit_), Set<int>{kUpdateValueInit_}, kRepeatCount_);
            DoItOnce_<SortedCollection<int>> (SortedCollection<int>{kOrigValueInit_}, SortedCollection<int>{kUpdateValueInit_}, kRepeatCount_);
            DoItOnce_<SortedMapping<int, int>> (SortedMapping<int, int>{kOrigPairValueInit_}, SortedMapping<int, int>{kUPairpdateValueInit_}, kRepeatCount_);
            DoItOnce_<SortedMultiSet<int>> (SortedMultiSet<int>{kOrigValueInit_}, SortedMultiSet<int>{kUpdateValueInit_}, kRepeatCount_);
            DoItOnce_<SortedSet<int>> (SortedSet<int>{kOrigValueInit_}, SortedSet<int>{kUpdateValueInit_}, kRepeatCount_);

            // Stack NYI cuz not enough of stack implemented (op=)
            //DoItOnce_<Stack<int>> (Stack<int> (kOrigValueInit_), Stack<int> (kUpdateValueInit_), kRepeatCount_);
        }
    }
}

namespace {
    namespace IterateWhileMutatingContainer_Test_2_ {
        template <typename ITERABLE_TYPE, typename LOCK, typename MUTATE_FUNCTION>
        void DoItOnce_ (LOCK* lock, ITERABLE_TYPE elt1, unsigned int repeatCount, MUTATE_FUNCTION baseMutateFunction)
        {
            Synchronized<ITERABLE_TYPE> oneToKeepOverwriting{elt1};
            auto                        mutateFunction = [&oneToKeepOverwriting, repeatCount, &baseMutateFunction] () {
                Debug::TraceContextBumper traceCtx{"{}::MutateFunction ()"};
                DbgTrace ("(type {})"_f, Characters::ToString (typeid (ITERABLE_TYPE).name ()));
                for (unsigned int i = 0; i < repeatCount; ++i) {
                    baseMutateFunction (&oneToKeepOverwriting);
                }
            };
            Thread::Ptr iterateThread{mkIterateOverThread_ (&oneToKeepOverwriting, lock, repeatCount)};
            Thread::Ptr mutateThread{Thread::New (mutateFunction)};
            Thread::Start ({iterateThread, mutateThread});
            Thread::WaitForDone ({iterateThread, mutateThread});
        }
        GTEST_TEST (Foundation_Execution_ThreadSafetyBuiltinObject, IterateWhileMutatingContainer_)
        {
            // This test (used to) demonstrate the need for qStroika_Foundation_Traveral_IteratorRepHoldsIterableOwnerSharedPtr_
            // but been fixed
            Debug::TraceContextBumper traceCtx{"IterateWhileMutatingContainer_"};

            const unsigned int kRepeatCount_ = kVerySlow_ ? 20 : 250;

            static constexpr initializer_list<int> kOrigValueInit_   = {1, 3, 4, 5, 6, 33, 12, 13};
            static constexpr initializer_list<int> kUpdateValueInit_ = {4, 5, 6, 33, 12, 34, 596, 13, 1, 3, 99, 33, 4, 5};

            NullLock lock;
            //mutex lock;

            DoItOnce_<Set<int>> (&lock, Set<int> (kOrigValueInit_), kRepeatCount_, [&lock] (Synchronized<Set<int>>* oneToKeepOverwriting) {
                for (int ii = 0; ii <= 100; ++ii) {
                    //DbgTrace ("doing update loop %d", ii);
                    if (Math::IsOdd (ii)) {
                        lock_guard<decltype (lock)> critSec{lock};
                        (*oneToKeepOverwriting) = Set<int>{kUpdateValueInit_};
                    }
                    else {
                        lock_guard<decltype (lock)> critSec{lock};
                        (*oneToKeepOverwriting) = Set<int>{kUpdateValueInit_};
                    }
                }
            });

            DoItOnce_<Sequence<int>> (&lock, Sequence<int>{kOrigValueInit_}, kRepeatCount_, [&lock] (Synchronized<Sequence<int>>* oneToKeepOverwriting) {
                for (int ii = 0; ii <= 100; ++ii) {
                    if (Math::IsOdd (ii)) {
                        lock_guard<decltype (lock)> critSec{lock};
                        (*oneToKeepOverwriting) = Sequence<int>{kUpdateValueInit_};
                    }
                    else {
                        lock_guard<decltype (lock)> critSec{lock};
                        (*oneToKeepOverwriting) = Sequence<int>{kUpdateValueInit_};
                    }
                }
            });

            DoItOnce_<String> (&lock, "123456789", kRepeatCount_, [&lock] (Synchronized<String>* oneToKeepOverwriting) {
                for (int ii = 0; ii <= 100; ++ii) {
                    if (Math::IsOdd (ii)) {
                        lock_guard<decltype (lock)> critSec{lock};
                        (*oneToKeepOverwriting) = "abc123"_k;
                    }
                    else {
                        lock_guard<decltype (lock)> critSec{lock};
                        (*oneToKeepOverwriting) = "123abc"_k;
                    }
                }
            });
        }
    }
}

namespace {
    GTEST_TEST (Foundation_Execution_ThreadSafetyBuiltinObject, SynchronizedOptional_)
    {
        Debug::TraceContextBumper traceCtx{"SynchronizedOptional_"};
        using namespace Memory;
        try {
            Synchronized<optional<int>> sharedValue{0};
            static const int            kMaxVal_ = kVerySlow_ ? 5 : 100000;
            Thread::Ptr                 reader   = Thread::New ([&sharedValue] () {
                optional<int> prevValue;
                while ((prevValue = sharedValue.load ()) < kMaxVal_) {
                    EXPECT_TRUE (sharedValue.load () <= kMaxVal_);
                }
                EXPECT_EQ (sharedValue.load (), kMaxVal_);
            });
            Thread::Ptr                 adder    = Thread::New ([&sharedValue] () {
                while (sharedValue.load () < kMaxVal_) {
                    sharedValue.store (*sharedValue.load () + 1);
                }
                EXPECT_EQ (sharedValue.load (), kMaxVal_);
            });
            Thread::Start ({reader, adder});
            [[maybe_unused]] auto&& cleanup =
                Execution::Finally ([&reader, &adder] () noexcept { Thread::AbortAndWaitForDone ({reader, adder}); });
            // wait long time cuz of debuggers (esp valgrind) etc
            Thread::WaitForDone ({reader, adder}, 15 * 60s);
            EXPECT_EQ (sharedValue.load (), kMaxVal_);
        }
        catch (...) {
            Stroika::Frameworks::Test::WarnTestIssue ("unexpected exception: {}"_f(current_exception ()));
            EXPECT_TRUE (false);
        }
    }
}

// Synchronized's operator^ is deprecated - tested until it is removed
DISABLE_COMPILER_MSC_WARNING_START (4996);
DISABLE_COMPILER_GCC_WARNING_START ("GCC diagnostic ignored \"-Wdeprecated-declarations\"");
DISABLE_COMPILER_CLANG_WARNING_START ("clang diagnostic ignored \"-Wdeprecated-declarations\"");
namespace {
    GTEST_TEST (Foundation_Execution_ThreadSafetyBuiltinObject, SetSpecificSyncMethods)
    {
        Debug::TraceContextBumper           traceCtx{"{}::SetSpecificSyncMethods"};
        Set<int>                            sensorsToActuallyRead{2, 3};
        static const Synchronized<Set<int>> kACUSensors_{Set<int>{1, 2}};
        Set<int>                            acufpgaSensors1 = kACUSensors_ ^ sensorsToActuallyRead;
        Set<int>                            acufpgaSensors2 = sensorsToActuallyRead ^ kACUSensors_;
        EXPECT_EQ (acufpgaSensors1, (Set<int>{2}));
        EXPECT_EQ (acufpgaSensors2, (Set<int>{2}));
    }
}
DISABLE_COMPILER_MSC_WARNING_END (4996);
DISABLE_COMPILER_GCC_WARNING_END ("GCC diagnostic ignored \"-Wdeprecated-declarations\"");
DISABLE_COMPILER_CLANG_WARNING_END ("clang diagnostic ignored \"-Wdeprecated-declarations\"");

namespace {
    namespace Test7_Synchronized_ {
        namespace Private_ {
            void TestBasics_ ()
            {
                using namespace Execution;
                {
                    Synchronized<int> tmp;
                    tmp = 4;
                    int a{tmp.load ()};
                    EXPECT_EQ (a, 4);
                }
                {
                    Synchronized<int> tmp{4};
                    int               a{tmp.load ()};
                    EXPECT_EQ (a, 4);
                }
                {
                    Synchronized<String> tmp{"x"};
                    String               a{tmp.load ()};
                    EXPECT_EQ (a, "x");
                    EXPECT_EQ (tmp.cget ()->find ('z'), string::npos);
                    EXPECT_EQ (tmp.cget ()->find ('x'), 0u);
                }
                {
                    // make sure explicit locks work too - recursive, as reading tmp, holding that lock, locks it again
                    static RecursiveSynchronized<String> tmp{"x"};
                    [[maybe_unused]] auto&&              critSec = lock_guard{tmp};
                    String                               a{tmp.load ()};
                    EXPECT_EQ (a, "x");
                    EXPECT_EQ (tmp.cget ()->find ('z'), string::npos);
                    EXPECT_EQ (tmp.cget ()->find ('x'), 0u);
                }
            }
            template <typename INTISH_TYPE>
            void DoInterlocktest_ (function<void (INTISH_TYPE*)> increment, function<void (INTISH_TYPE*)> decrement)
            {
                using namespace Execution;
                static constexpr int kMaxTimes_  = 100 * 1000;
                INTISH_TYPE          s           = 0;
                Thread::Ptr          incrementer = Thread::New ([&s, increment] () {
                    for (int i = 0; i < kMaxTimes_; ++i) {
                        increment (&s);
                    }
                });
                Thread::Ptr          decrementer = Thread::New ([&s, decrement] () {
                    for (int i = 0; i < kMaxTimes_; ++i) {
                        decrement (&s);
                    }
                });
                incrementer.Start ();
                decrementer.Start ();
                incrementer.WaitForDone ();
                decrementer.WaitForDone ();
                if constexpr (requires { s.load (); }) {
                    EXPECT_TRUE (s.load () == 0); // a Synchronized: its value
                }
                else {
                    EXPECT_TRUE (s == 0);
                }
            }
            void DoThreadTest_ ()
            {
                using namespace Execution;
                if (false) {
                    // Fails cuz no synchonization
                    DoInterlocktest_<int> ([] (int* i) { (*i)++; }, [] (int* i) { (*i)--; });
                }
                struct intish_object1 {
                    int fVal;
                    intish_object1 (int i)
                        : fVal{i}
                    {
                    }
                    bool operator== (const intish_object1& rhs) const
                    {
                        return rhs.fVal == fVal;
                    }
                };
                if (false) {
                    // Fails cuz no synchonization
                    DoInterlocktest_<intish_object1> ([] (intish_object1* i) { (i->fVal)++; }, [] (intish_object1* i) { (i->fVal)--; });
                }
                DoInterlocktest_<Synchronized<intish_object1>> ([] (Synchronized<intish_object1>* i) { (i->rwget ()->fVal)++; },
                                                                [] (Synchronized<intish_object1>* i) { (i->rwget ()->fVal)--; });
            }
            void TestSynchronizedNotCopyable_ ()
            {
                {
                    Synchronized<OnlyDefaultConstructibleAndMoveable> x;
                    x.store (OnlyDefaultConstructibleAndMoveable{});
                    x.rwget ().rwref ().method ();
                    x.cget ().cref ().const_method ();
                }
                {
                    Synchronized<unique_ptr<OnlyDefaultConstructibleAndMoveable>> x;
                    x.store (make_unique<OnlyDefaultConstructibleAndMoveable> ());
                    x.rwget ().rwref ()->method ();
                    x.cget ().cref ()->const_method ();
                }
                {
                    Synchronized<optional<OnlyDefaultConstructibleAndMoveable>> x;
                    x.store (optional<OnlyDefaultConstructibleAndMoveable>{OnlyDefaultConstructibleAndMoveable{}});
                    x.rwget ().rwref ()->method ();
                    x.cget ().cref ()->const_method ();
                }
                {
                    Synchronized<optional<OnlyDefaultConstructibleAndMoveable>> x;
                    auto                                                        l = x.rwget ();
                    l.store ({});
                }
            }
        }
        GTEST_TEST (Foundation_Execution_ThreadSafetyBuiltinObject, Synchronized_)
        {
            Debug::TraceContextBumper traceCtx{"{}::Synchronized_"};
            Private_::TestBasics_ ();
            Private_::DoThreadTest_ ();
            Private_::TestSynchronizedNotCopyable_ ();
        }
    }
}

namespace {
    /*
     *  A WaitableSynchronized's WriteLock waits - without holding the lock - till another thread's change makes its condition
     *  true; WaitQuietly gives up at its timeout, and Wait throws then; a thread abort ends Wait, but not WaitUninterruptibly
     */
    GTEST_TEST (Foundation_Execution_ThreadSafetyBuiltinObject, WaitableSynchronized_)
    {
        Debug::TraceContextBumper traceCtx{"WaitableSynchronized_"};
        // waiting adds the condition variable, and a count of the threads waiting, and nothing more - no second mutex: the
        // condition variable, with up to its alignment's padding before it, and the count, padded to that alignment
        static_assert (sizeof (WaitableSynchronized<int>) <=
                       sizeof (Synchronized<int>) + sizeof (condition_variable_any) + 2 * alignof (condition_variable_any));
        // and costs a Synchronized without it nothing: its WriteLock is its ReadLock and the write lock it holds
        static_assert (sizeof (Synchronized<int>::WriteLock) <= sizeof (Synchronized<int>::ReadLock) + sizeof (unique_lock<mutex>));
        using Lock_ = WaitableSynchronized<int>::WriteLock;
        WaitableSynchronized<int> s{0};
        {
            // another thread's change - which it can make only because the waiter does not hold the lock - wakes the waiter
            Thread::CleanupPtr setter{Thread::CleanupPtr::eDirectlyWait, Thread::New (
                                                                             [&] () {
                                                                                 Execution::Sleep (100ms);
                                                                                 Lock_{s}.store (1);
                                                                             },
                                                                             Thread::eAutoStart)};
            Lock_              lk{s};
            lk.Wait ([] (const int& v) { return v == 1; });
            EXPECT_EQ (lk.cref (), 1);
        }
        {
            Lock_ lk{s};
            EXPECT_FALSE (lk.WaitQuietly ([] (const int& v) { return v == 99; }, 50ms));
            EXPECT_THROW (lk.Wait ([] (const int& v) { return v == 99; }, 50ms), system_error);
        }
        Stroika::Frameworks::Test::ExpectAbortEnds (
            [&] () {
                Lock_ lk{s};
                lk.Wait ([] (const int& v) { return v == 2; }); // blocks: nothing sets 2
            },
            [&] () {
                // called only if the abort did not end the wait: setting 2 lets it return
                Lock_{s}.store (2);
            });
        {
            atomic<bool> waitEnded{false};
            Thread::Ptr  t = Thread::New (
                [&] () {
                    Lock_ lk{s};
                    lk.WaitUninterruptibly ([] (const int& v) { return v == 3; });
                    waitEnded = true;
                },
                Thread::eAutoStart);
            Execution::Sleep (250ms); // time to start waiting
            t.Abort ();
            Execution::Sleep (250ms);
            EXPECT_FALSE (waitEnded); // the abort did not end the wait
            Lock_{s}.store (3);
            t.WaitForDone ();
            EXPECT_TRUE (waitEnded);
        }
    }
}

namespace {
    /*
     *  With WakeOneWaitableTraits a change wakes ONE waiter - and one that leaves without acting on it (declining here, as one
     *  aborted or timed out just then would) passes the wake-up on: its lock wakes the next waiter as it ends. So the change
     *  reaches a waiter that acts, whichever was woken first; and a change every waiter must see reaches them all, in turn.
     */
    GTEST_TEST (Foundation_Execution_ThreadSafetyBuiltinObject, WakeOneWaitableSynchronized_)
    {
        Debug::TraceContextBumper traceCtx{"WakeOneWaitableSynchronized_"};
        using S_              = Synchronized<int, SynchronizedSupport::WakeOneWaitableTraits<>>;
        using Lock_           = S_::WriteLock;
        auto waitForAtMost10s = [] (const function<bool ()>& done) {
            for (Time::TimePointSeconds giveUpAt = Time::GetTickCount () + 10s; not done () and Time::GetTickCount () < giveUpAt;) {
                Execution::Sleep (1ms);
            }
            return done ();
        };
        for (int round = 0; round < 50; ++round) {
            S_                 jobs{0};
            atomic<bool>       taken{false};
            Thread::CleanupPtr decliner{Thread::CleanupPtr::eAbortBeforeWaiting, Thread::New (
                                                                                     [&] () {
                                                                                         Lock_ lk{jobs};
                                                                                         lk.Wait ([] (const int& n) { return n > 0; });
                                                                                         // and leaves the job
                                                                                     },
                                                                                     Thread::eAutoStart)};
            Execution::Sleep (5ms); // the decliner waits first, so is usually the one woken
            Thread::CleanupPtr taker{Thread::CleanupPtr::eAbortBeforeWaiting, Thread::New (
                                                                                  [&] () {
                                                                                      Lock_ lk{jobs};
                                                                                      lk.Wait ([] (const int& n) { return n > 0; });
                                                                                      lk.store (lk.cref () - 1);
                                                                                      taken = true;
                                                                                  },
                                                                                  Thread::eAutoStart)};
            Execution::Sleep (5ms); // both waiting
            jobs.store (1);
            ASSERT_TRUE (waitForAtMost10s ([&] () { return taken.load (); })) << "round " << round << ": the job was never taken";
        }
        {
            constexpr int         kWaiters_ = 16;
            S_                    done{0};
            atomic<int>           ended{0};
            Sequence<Thread::Ptr> waiters;
            for (int i = 0; i < kWaiters_; ++i) {
                waiters.push_back (Thread::New (
                    [&] () {
                        Lock_ lk{done};
                        lk.Wait ([] (const int& d) { return d == 1; });
                        ++ended;
                    },
                    Thread::eAutoStart));
            }
            [[maybe_unused]] auto&& cleanup = Finally ([&] () noexcept { Thread::AbortAndWaitForDone (waiters); });
            Execution::Sleep (50ms); // all waiting
            done.store (1);
            EXPECT_TRUE (waitForAtMost10s ([&] () { return ended == kWaiters_; })) << ended << " of " << kWaiters_ << " waiters saw it";
        }
    }
}

namespace {
    /*
     *  load (), store () and copying work with every mutex - not only a recursive one - each taking (and releasing) a lock of
     *  its own; and a WaitableSynchronized's store () wakes its waiters, as the end of its WriteLock does
     */
    GTEST_TEST (Foundation_Execution_ThreadSafetyBuiltinObject, SynchronizedLoadStoreAnyMutex_)
    {
        Debug::TraceContextBumper traceCtx{"SynchronizedLoadStoreAnyMutex_"};
        auto                      check = [] (auto& s) {
            s.store (1);
            EXPECT_EQ (s.load (), 1);
            remove_cvref_t<decltype (s)> copy = s; // the copy constructor: a Synchronized alone is never made into a T
            EXPECT_EQ (copy.load (), 1);
        };
        {
            Synchronized<int, SynchronizedSupport::DefaultTraits<mutex>> s{0};
            check (s);
        }
        {
            QuickSynchronized<int> s{0};
            check (s);
        }
        {
            RWSynchronized<int> s{0};
            check (s);
        }
        {
            WaitableSynchronized<int> s{0};
            check (s);
        }
        {
            Synchronized<int, SynchronizedSupport::DefaultTraits<timed_mutex>> s{0};
            check (s);
            s.store (3, 1s);
            EXPECT_EQ (s.load (1s), 3);
        }
        {
            // a WaitableSynchronized's store () wakes a waiter: long before the timeout it would otherwise wait out
            WaitableSynchronized<int>            s{0};
            Thread::CleanupPtr                   setter{Thread::CleanupPtr::eDirectlyWait, Thread::New (
                                                                                               [&] () {
                                                                                 Execution::Sleep (100ms);
                                                                                 s.store (1);
                                                                                               },
                                                                                               Thread::eAutoStart)};
            WaitableSynchronized<int>::WriteLock lk{s};
            Time::TimePointSeconds               start = Time::GetTickCount ();
            EXPECT_TRUE (lk.WaitQuietly ([] (const int& v) { return v == 1; }, 30s));
            EXPECT_TRUE (Time::GetTickCount () - start < 15s);
        }
    }
    // lock () and the like only where a thread may lock the Synchronized again while holding it (@see kIsRecursiveReadMutex)
    template <typename SYNCHRONIZED>
    concept ILockableByHand_ = requires (SYNCHRONIZED& s) { s.lock (); };
    static_assert (ILockableByHand_<RecursiveSynchronized<int>>);
    static_assert (not ILockableByHand_<Synchronized<int>>);
    static_assert (not ILockableByHand_<RWSynchronized<int>>);
    static_assert (not ILockableByHand_<UpgradableSynchronized<int>>);

    GTEST_TEST (Foundation_Execution_ThreadSafetyBuiltinObject, UpgradableSynchronized_)
    {
        Debug::TraceContextBumper traceCtx{"UpgradableSynchronized_"};
        using S_ = UpgradableSynchronized<int>;
        // only an UpgradableSynchronized can take an UpgradableLock
        static_assert (constructible_from<S_::UpgradableLock, S_&>);
        static_assert (not constructible_from<RWSynchronized<int>::UpgradableLock, RWSynchronized<int>&>);
        static_assert (not constructible_from<Synchronized<int>::UpgradableLock, Synchronized<int>&>);
        {
            // while one thread holds an UpgradableLock, others can read - but not write, nor take an UpgradableLock
            S_           s{1};
            atomic<bool> secondUpgraderIn{false};
            Thread::Ptr  upgrader;
            {
                S_::UpgradableLock lk{s};
                Thread::Ptr        reader = Thread::New ([&] () { EXPECT_EQ (s.cget ().load (), 1); }, Thread::eAutoStart);
                reader.WaitForDone (30s); // a timeout, if reading waited for lk
                Thread::Ptr writer = Thread::New ([&] () { EXPECT_ANY_THROW ((void)s.rwget (250ms)); }, Thread::eAutoStart);
                writer.WaitForDone (30s);
                upgrader = Thread::New (
                    [&] () {
                        S_::UpgradableLock lk2{s};
                        secondUpgraderIn = true;
                    },
                    Thread::eAutoStart);
                Execution::Sleep (250ms);
                EXPECT_FALSE (secondUpgraderIn); // still waiting for lk
            }
            upgrader.WaitForDone (30s); // in, once lk ended
            EXPECT_TRUE (secondUpgraderIn);
        }
        {
            // a writer waiting meanwhile cannot get in between what an UpgradableLock read and its Upgrade ()
            S_          s{1};
            Thread::Ptr writer;
            {
                S_::UpgradableLock lk{s};
                int                seen = lk.load ();
                writer                  = Thread::New ([&] () { s.store (100); }, Thread::eAutoStart);
                Execution::Sleep (250ms); // time for the writer to start waiting
                S_::WriteLock w = lk.Upgrade ();
                EXPECT_EQ (w.load (), seen);
                w.store (seen + 1);
            }
            writer.WaitForDone (30s);
            EXPECT_EQ (s.load (), 100); // the writer's store, after the upgrader's
        }
        {
            // read, then write what it read plus one, under one UpgradableLock - from two threads, with a reader alongside: no
            // increment is lost, as nothing comes between a thread's read and its write
            S_            s{0};
            constexpr int kN_       = 1000;
            auto          increment = [&] () {
                for (int i = 0; i < kN_; ++i) {
                    S_::UpgradableLock lk{s};
                    int                v = lk.load ();
                    lk.Upgrade ().store (v + 1);
                }
            };
            atomic<bool> stop{false};
            Thread::Ptr  reader = Thread::New (
                [&] () {
                    while (not stop) {
                        (void)s.load ();
                    }
                },
                Thread::eAutoStart);
            Thread::WaitForDone ({Thread::New (increment, Thread::eAutoStart), Thread::New (increment, Thread::eAutoStart)}, 5min);
            stop = true;
            reader.WaitForDone (30s);
            EXPECT_EQ (s.load (), 2 * kN_);
        }
    }

    // Runs f while another thread holds s's lock - a ReadLock if toRead, else a WriteLock
    template <typename SYNCHRONIZED, typename F>
    void WhileAnotherThreadHolds_ (SYNCHRONIZED& s, bool toRead, F&& f)
    {
        atomic<bool>       held{false};
        Thread::CleanupPtr holder{Thread::CleanupPtr::eAbortBeforeWaiting, Thread::New (
                                                                               [&] () {
                                                                                   if (toRead) {
                                                                                       auto lk = s.cget ();
                                                                                       held    = true;
                                                                                       Execution::Sleep (24h); // till aborted
                                                                                   }
                                                                                   else {
                                                                                       auto lk = s.rwget ();
                                                                                       held    = true;
                                                                                       Execution::Sleep (24h); // till aborted
                                                                                   }
                                                                               },
                                                                               Thread::eAutoStart)};
        while (not held) {
            Execution::Sleep (1ms);
        }
        f ();
    }
    // the tryFor overloads only where the mutex can time a wait
    template <typename SYNCHRONIZED>
    concept IGetsQuietlyWithin_ = requires (SYNCHRONIZED& s) {
        s.cgetQuietly (1s);
        s.rwgetQuietly (1s);
    };
    static_assert (IGetsQuietlyWithin_<TimedSynchronized<int>> and IGetsQuietlyWithin_<RWSynchronized<int>>);
    static_assert (not IGetsQuietlyWithin_<Synchronized<int>>);

    // cgetQuietly () and rwgetQuietly () on s: with the lock free, held by another thread, and given a tryFor
    template <typename SYNCHRONIZED>
    void CheckGetQuietly_ (SYNCHRONIZED& s, bool readsShare)
    {
        // the lock free: each gets it - a lock like any other
        {
            optional<typename SYNCHRONIZED::WriteLock> w = s.rwgetQuietly ();
            ASSERT_TRUE (w.has_value ());
            w->store (1);
        }
        {
            optional<typename SYNCHRONIZED::ReadLock> r = s.cgetQuietly ();
            ASSERT_TRUE (r.has_value ());
            EXPECT_EQ (r->load (), 1);
        }
        // another thread writing: neither gets one
        WhileAnotherThreadHolds_ (s, false, [&] () {
            EXPECT_FALSE (s.cgetQuietly ().has_value ());
            EXPECT_FALSE (s.rwgetQuietly ().has_value ());
        });
        // another thread reading: a writer gets none; a reader gets one where reads share the lock
        WhileAnotherThreadHolds_ (s, true, [&] () {
            EXPECT_EQ (s.cgetQuietly ().has_value (), readsShare);
            EXPECT_FALSE (s.rwgetQuietly ().has_value ());
        });
        if constexpr (IGetsQuietlyWithin_<SYNCHRONIZED>) {
            // given a tryFor: nullopt once it passes with the lock still held...
            WhileAnotherThreadHolds_ (s, false, [&] () {
                EXPECT_FALSE (s.cgetQuietly (100ms).has_value ());
                EXPECT_FALSE (s.rwgetQuietly (100ms).has_value ());
            });
            // ...but the lock, if let go meanwhile
            atomic<bool> got{false};
            Thread::Ptr  waiter;
            {
                auto lk = s.rwget ();
                waiter  = Thread::New ([&] () { got = s.rwgetQuietly (30s).has_value (); }, Thread::eAutoStart);
                Execution::Sleep (100ms); // the waiter waiting, meanwhile
            }
            waiter.WaitForDone (30s);
            EXPECT_TRUE (got);
        }
    }

    /*
     *  cgetQuietly () and rwgetQuietly () give the lock object where cget () and rwget () would get it at once (or within
     *  tryFor), and nullopt where they would wait - for every kind of Synchronized
     */
    GTEST_TEST (Foundation_Execution_ThreadSafetyBuiltinObject, SynchronizedGetQuietly_)
    {
        Debug::TraceContextBumper traceCtx{"SynchronizedGetQuietly_"};
        {
            Synchronized<int> s{0};
            CheckGetQuietly_ (s, false);
        }
        {
            QuickSynchronized<int> s{0};
            CheckGetQuietly_ (s, false);
        }
        {
            TimedSynchronized<int> s{0};
            CheckGetQuietly_ (s, false);
        }
        {
            WaitableSynchronized<int> s{0};
            CheckGetQuietly_ (s, false);
        }
        {
            RecursiveSynchronized<int> s{0};
            CheckGetQuietly_ (s, false);
        }
        {
            RWSynchronized<int> s{0};
            CheckGetQuietly_ (s, true);
        }
        {
            UpgradableSynchronized<int> s{0};
            CheckGetQuietly_ (s, true);
        }
    }
}

#if qStroika_Foundation_Debug_AssertionsChecked
namespace {
    /*
     *  A thread locking a Synchronized whose mutex it cannot lock twice (std::mutex here), while it holds that lock already,
     *  asserts in Debug builds - where it would otherwise deadlock, waiting for itself
     */
    GTEST_TEST (Foundation_Execution_ThreadSafetyBuiltinObject, SynchronizedReentryAsserts_)
    {
        Debug::TraceContextBumper traceCtx{"SynchronizedReentryAsserts_"};
        EXPECT_DEATH_IF_SUPPORTED (
            {
                WaitableSynchronized<int>            s{0};
                WaitableSynchronized<int>::WriteLock lk{s};
                WaitableSynchronized<int>::ReadLock  again{s}; // this thread holds the lock already
            },
            "");
        // and taking it again once released is fine
        WaitableSynchronized<int> s{0};
        {
            WaitableSynchronized<int>::WriteLock lk{s};
        }
        WaitableSynchronized<int>::ReadLock again{s};
        EXPECT_EQ (again.cref (), 0);

        // so too a shared mutex's, in any mode - a second read lock as well: undefined behavior, which on Windows deadlocks when
        // a writer started waiting between the two
        EXPECT_DEATH_IF_SUPPORTED (
            {
                RWSynchronized<int>           rw{0};
                RWSynchronized<int>::ReadLock lk{rw};
                RWSynchronized<int>::ReadLock againRead{rw}; // this thread holds the lock already
            },
            "");
        EXPECT_DEATH_IF_SUPPORTED (
            {
                UpgradableSynchronized<int>                 u{0};
                UpgradableSynchronized<int>::UpgradableLock lk{u};
                UpgradableSynchronized<int>::ReadLock       againRead{u}; // this thread holds the lock already
            },
            "");
        EXPECT_DEATH_IF_SUPPORTED (
            {
                RWSynchronized<int>            rw{0};
                RWSynchronized<int>::WriteLock lk{rw};
                RWSynchronized<int>::ReadLock  againRead{rw}; // this thread holds the lock already
            },
            "");
        // and taking it again once released is fine
        RWSynchronized<int> rw{0};
        {
            RWSynchronized<int>::ReadLock lk{rw};
        }
        RWSynchronized<int>::WriteLock againWrite{rw};
        EXPECT_EQ (againWrite.cref (), 0);
    }
}
#endif

namespace {
    namespace Test8_AssertExternallySynchronized_ {
        namespace Private_ {
            void TestBasics_ ()
            {
                struct A {
                    int x;
                };
                struct APrime : Debug::AssertExternallySynchronizedChecker {
                    int x;
                };
                if constexpr (not qStroika_Foundation_Debug_AssertionsChecked) {
                    EXPECT_EQ (sizeof (A), sizeof (APrime));
                }
            }
        }
        GTEST_TEST (Foundation_Execution_ThreadSafetyBuiltinObject, Test8_AssertExternallySynchronized_)
        {
            Debug::TraceContextBumper traceCtx{"{}::Test8_AssertExternallySynchronized_::DoIt ()"};
            Private_::TestBasics_ ();
        }
    }
}

namespace {
    namespace Test9_MutlipleThreadsReadingUnsynchronizedContainer_ {
        namespace Private_ {
            void TestBasics_ ()
            {
                static const size_t kIOverallRepeatCount_{
                    (qStroika_Foundation_Debug_AssertionsChecked or Debug::IsRunningUnderValgrind ()) ? 50u : 1000u}; // tweak count cuz too slow
                Sequence<int> tmp{Traversal::DiscreteRange<int>{1, 1000}};
                Thread::Ptr   t1 = Thread::New ([&tmp] () {
                    for (size_t i = 1; i < kIOverallRepeatCount_; ++i) {
                        for (int j : tmp) {
                            EXPECT_TRUE (1 <= j and j <= 1000);
                        }
                    }
                });
                Thread::Ptr   t2 = Thread::New ([&tmp] () {
                    for (size_t i = 1; i < kIOverallRepeatCount_; ++i) {
                        for (int j : tmp) {
                            EXPECT_TRUE (1 <= j and j <= 1000);
                        }
                    }
                });
                Thread::Ptr   t3 = Thread::New ([&tmp] () {
                    for (size_t i = 1; i < kIOverallRepeatCount_; ++i) {
                        if (tmp.size () == 1000) {
                            EXPECT_EQ (tmp.IndexOf (6), 5u);
                            EXPECT_EQ (*tmp.First (), 1);
                            EXPECT_EQ (*tmp.Last (), 1000);
                        }
                    }
                });
                Thread::Start ({t1, t2, t3});
                Thread::WaitForDone ({t1, t2, t3});
            }
        }
        GTEST_TEST (Foundation_Execution_ThreadSafetyBuiltinObject, Test9_MutlipleThreadsReadingUnsynchronizedContainer_)
        {
            Debug::TraceContextBumper traceCtx{"{}::Test9_MutlipleThreadsReadingUnsynchronizedContainer_::DoIt ()"};
            Private_::TestBasics_ ();
        }
    }
}

namespace {
    namespace Test10_MutlipleThreadsReadingOneUpdateUsingSynchronizedContainer_ {
        namespace Private_ {
            template <typename CONTAINER, typename ADD_FUNCTION, typename REMOVE_FUNCTION, typename EXAMINE_FUNCTION, typename ITER_FUNCTION>
            void TestBasics_ (ADD_FUNCTION addF, REMOVE_FUNCTION remF, EXAMINE_FUNCTION examineF, ITER_FUNCTION iterF)
            {
                static const size_t kIOverallRepeatCount_ = kVerySlow_ ? 10 : (kSortaSlow_ ? 50 : 1000);
                static const int    kInnerConstantForHowMuchStuffTodo_ =
                    kVerySlow_ ? 10 : ((qStroika_Foundation_Debug_AssertionsChecked or kSortaSlow_) ? 100 : 1000);
                Synchronized<CONTAINER> syncObj;
                Thread::Ptr             adderThread = Thread::New (
                    [&syncObj, &addF] () {
                        for (size_t i = 1; i < kIOverallRepeatCount_; ++i) {
                            for (int j : Traversal::DiscreteRange<int>{1, kInnerConstantForHowMuchStuffTodo_}) {
                                addF (&syncObj.rwget ().rwref (), j);
                            }
                        }
                    },
                    "adderThread"_k);
                Thread::Ptr removerThread = Thread::New (
                    [&syncObj, &remF] () {
                        for (size_t i = 1; i < kIOverallRepeatCount_; ++i) {
                            for (int j : Traversal::DiscreteRange<int>{1, kInnerConstantForHowMuchStuffTodo_}) {
                                remF (&syncObj.rwget ().rwref (), j);
                            }
                        }
                    },
                    "removerThread"_k);
                Thread::Ptr examineThread = Thread::New (
                    [&syncObj, &examineF] () {
                        constexpr size_t kMultiplierCuzThisTooFast_{10};
                        for (size_t i = 1; i < kIOverallRepeatCount_ * kMultiplierCuzThisTooFast_; ++i) {
                            examineF (&syncObj.cget ().cref ());
                        }
                    },
                    "examineThread"_k);
                Thread::Ptr walkerThread = Thread::New (
                    [&syncObj, &iterF] () {
                        constexpr size_t kMultiplierCuzThisTooFast_{7};
                        for (size_t i = 1; i < kIOverallRepeatCount_ * kMultiplierCuzThisTooFast_; ++i) {
                        // turn workaround off 2023-12-06 to test

#if 0
                            /*
                             *  SADLY, even after major cleanups to container code, I still have this bug:
                             *      https://github.com/SophistSolutions/Stroika/issues/129 (STK-700)
                             * 
                             *  To reproduce:
                             *      +   Use Ubuntu 2004
                             *      +   configure xxx --compiler-driver g++ --apply-default-release-flags --trace2file enable --cppstd-version c++17 --sanitize none,thread --block-allocation disable
                             *          (much of the above just to make quick repro and easier to debug)
                             *      +   Only the below case 'TestBasics_<Sequence<int>>' is needed to reproduce the bug. Any of the other
                             *          Stroika ones reproduces it, but the vector one does NOT (strongly hinting the bug is with the container code not
                             *          with the Locking code).
                             *      +   useful to add DbgTrace (L"consructing new sharedimpl for %p", fSharedImpl_.get ()); etc in SharedByValue<T, TRAITS>::BreakReferences_
                             *      +   First note - performarnce issue described below (see ANTI-PATTERN below).
                             *      +   The storm of clones appears to trigger some bug in the cloning logic with respect to threads. MAYBE because
                             *          we really do need todo some sort of atomic support for the shared_ptr stuff (though I dont think so).
                             *          Anyhow, I spent hours tracking this down and didn't solve, so just make notes for a later attempt.
                             *              --LGP 2021-11-17
                             */
                            auto HACK_WORKAROUND_SERIOUS_BUG = syncObj.cget ();
#endif

                            /**
                             *  Note that this code is something of an ANTI-PATTERN (even once we fix https://github.com/SophistSolutions/Stroika/issues/129 (STK-700)).
                             *  Because the syncObj.load () upps the reference count to 2 during the iteration, the other threads will then be forced
                             *  (as part of their updates) to do a storm of Clones. It would be better performance wise - typically - to
                             *  iterate under a ReadLock (syncObj.cget ()), since that way UPDATES will BLOCK (instead of going ahead and cloning).
                             *  You might want this behavior in some cases, but mostly probably not.
                             */
                            for (auto j : syncObj.load ()) {
                                iterF (j);
                            }
                        }
                    },
                    "walkerThread"_k);
                Thread::Start ({adderThread, removerThread, examineThread, walkerThread});
                Thread::WaitForDone ({adderThread, removerThread, examineThread, walkerThread});
            }
        }
        GTEST_TEST (Foundation_Execution_ThreadSafetyBuiltinObject, Test10_MutlipleThreadsReadingOneUpdateUsingSynchronizedContainer_)
        {
            //
            //  If you see hang here/TSAN issue - see
            //      https://github.com/SophistSolutions/Stroika/issues/129 (STK-700)
            //
            Debug::TraceContextBumper traceCtx{"{}::Test10_MutlipleThreadsReadingOneUpdateUsingSynchronizedContainer_::DoIt ()"};
            if (Debug::kBuiltWithThreadSanitizer) {
                // PROBABLY STILL BUGGY - BUT SKIP FOR NOW AND DEBUG LATER... - NOT RECENT REGRESSION - BUT IMPORTANT TO UNDERATNAD
                // marked high priority in JIRA - LGP 2023-12-06
                GTEST_SKIP () << "not run under TSAN - https://github.com/SophistSolutions/Stroika/issues/129";
            }
            int64_t cnt{};
            {
                Debug::TraceContextBumper ctx1{"TestBasics_<vector<int>>"};
                Private_::TestBasics_<vector<int>> ([] (vector<int>* c, int i) { c->push_back (i); },
                                                    [] (vector<int>* c, [[maybe_unused]] int i) {
                                                        size_t n = c->size ();
                                                        if (n != 0)
                                                            c->erase (c->begin () + (n / 2));
                                                    },
                                                    [] (const vector<int>* c) { (void)std::find (c->begin (), c->end (), 3); },
                                                    [&cnt] (int v) { cnt += v; });
            }
            {
                Debug::TraceContextBumper ctx1{"...TestBasics_<Sequence<int>>"};
                Private_::TestBasics_<Sequence<int>> (
                    [] (Sequence<int>* c, int i) { c->Append (i); },
                    [] (Sequence<int>* c, [[maybe_unused]] int i) {
                        size_t n = c->size ();
                        if (n != 0)
                            c->Remove (n / 2);
                    },
                    [] (const Sequence<int>* c) { [[maybe_unused]] size_t n = Memory::NullCoalesce (c->IndexOf (3)); },
                    [&cnt] (int v) { cnt += v; });
            }
            {
                Debug::TraceContextBumper ctx1{"...TestBasics_<Set<int>>"};
                Private_::TestBasics_<Set<int>> ([] (Set<int>* c, int i) { c->Add (i); }, [] (Set<int>* c, int i) { c->RemoveIf (i); },
                                                 [] (const Set<int>* c) { [[maybe_unused]] bool b = c->Contains (5); },
                                                 [&cnt] (int v) { cnt += v; });
            }
            {
                Debug::TraceContextBumper ctx1{"...TestBasics_<Mapping<int, Time::DateTime>>"};
                Private_::TestBasics_<Mapping<int, Time::DateTime>> (
                    [] (Mapping<int, Time::DateTime>* c, int i) { c->Add (i, Time::DateTime::Now ()); },
                    [] (Mapping<int, Time::DateTime>* c, int i) { c->RemoveIf (i); },
                    [] (const Mapping<int, Time::DateTime>* c) { [[maybe_unused]] bool b = c->ContainsKey (5); },
                    [&cnt] (KeyValuePair<int, Time::DateTime> v) { cnt += v.fKey; });
            }
        }
    }
}

namespace {
    namespace Test11_SynchronizedCaches_ {
        namespace Private_ {
            static const size_t kIOverallRepeatCount_ = kVerySlow_ ? 10 : kSortaSlow_ ? 50 : 1000;
            void                SyncLRUCacheT1_ ()
            {
                Debug::TraceContextBumper traceCtx{"{}SyncLRUCacheT1_..."};
                using namespace Cache;
#if qCompilerAndStdLib_deduce_template_arguments_Using_Buggy
                auto
#else
                LRUCache
#endif
                    cache = Cache::Factory::LRUCache::Maker<string, string, InternallySynchronized::eInternallySynchronized>{}(10u, 10u);
                Thread::Ptr writerThread = Thread::New (
                    [&cache] () {
                        for (size_t i = 1; i < kIOverallRepeatCount_; ++i) {
                            cache.Add ("a", "1");
                            cache.Add ("b", "2");
                            cache.Add ("c", "3");
                            cache.Add ("d", "4");
                            auto oa = cache.Lookup ("a");
                            EXPECT_TRUE (not oa.has_value () or oa == "1"); // could be missing or found but if found same value
                            auto ob = cache.Lookup ("b");
                            EXPECT_TRUE (not ob.has_value () or ob == "2"); // ""
                            auto od = cache.Lookup ("d");
                            EXPECT_TRUE (od == "4");
                        }
                    },
                    "writerThread"_k);
                Thread::Ptr copierThread = Thread::New (
                    [&cache] () {
                        for (size_t i = 1; i < kIOverallRepeatCount_; ++i) {
                            {
                                auto oa = cache.Lookup ("a");
                                EXPECT_TRUE (not oa.has_value () or oa == "1"); // could be missing or found but if found same value
                                auto ob = cache.Lookup ("b");
                                EXPECT_TRUE (not ob.has_value () or ob == "2"); // ""
                                auto od = cache.Lookup ("d");
                                EXPECT_TRUE (not od.has_value () or od == "4"); // ""
                            }
#if qCompilerAndStdLib_deduce_template_arguments_Using_Buggy
                            auto
#else
                            LRUCache
#endif
                                 tmp2 = cache;
                            auto oa   = tmp2.Lookup ("a");
                            EXPECT_TRUE (not oa.has_value () or oa == "1"); // could be missing or found but if found same value
                            auto ob = tmp2.Lookup ("b");
                            EXPECT_TRUE (not ob.has_value () or ob == "2"); // ""
                            auto od = tmp2.Lookup ("d");
                            EXPECT_TRUE (not od.has_value () or od == "4"); // ""
                        }
                    },
                    "copierThread"_k);
                Thread::Start ({writerThread, copierThread});
                Thread::WaitForDone ({writerThread, copierThread});
            }
            void SyncCallerStalenessCacheT1_ ()
            {
                Debug::TraceContextBumper traceCtx{"{}SyncCallerStalenessCacheT1_..."};
                using namespace Cache;
                SynchronizedTimedCache<int, int> cache;
                auto mapValue = [&cache] (int value, optional<Time::DurationSeconds> allowedStaleness = {}) -> int {
                    return cache.LookupValue (value, allowedStaleness.value_or (30s), [=] (int v) {
                        return v; // could be more expensive computation
                    });
                };
                Thread::Ptr writerThread = Thread::New (
                    [&mapValue] () {
                        for (size_t i = 1; i < kIOverallRepeatCount_; ++i) {
                            EXPECT_TRUE (mapValue (static_cast<int> (i)) == static_cast<int> (i));
                        }
                    },
                    "writerThread"_k);
                Thread::Ptr copierThread = Thread::New (
                    [&mapValue] () {
                        for (size_t i = 1; i < kIOverallRepeatCount_; ++i) {
                            EXPECT_TRUE (mapValue (static_cast<int> (i)) == static_cast<int> (i));
                        }
                    },
                    "copierThread"_k);
                Thread::Start ({writerThread, copierThread});
                Thread::WaitForDone ({writerThread, copierThread});
            }
        }
        GTEST_TEST (Foundation_Execution_ThreadSafetyBuiltinObject, Test11_SynchronizedCaches_)
        {
            Debug::TraceContextBumper traceCtx{"{}Test11_SynchronizedCaches_..."};
            Private_::SyncLRUCacheT1_ ();
            Private_::SyncCallerStalenessCacheT1_ ();
        }
    }
}

#if qStroika_Foundation_DataExchange_XML_SupportSchema and qStroika_Foundation_DataExchange_XML_SupportParsing
namespace {
    namespace Test12_XMLSchemaSharedAcrossThreads_ {
        namespace Private_ {
            struct TextOf_ : DataExchange::StructuredStreamEvents::IConsumer {
                StringBuilder<> fText;
                virtual void    TextInsideElement (const String& text) override
                {
                    fText << text;
                }
            };
            /*
             *  One XML::Schema::Ptr validating on several threads at once - as a validating Variant::XML::Reader, whose Read is
             *  const, is used. Each document declares a namespace no other does, so each parse adds a URI to whatever the
             *  provider shares between parses (Xerces: the schema's grammar pool, safe to share between threads only locked).
             *  Each parse's text is checked, and every tenth document is invalid, so a corrupted pool shows as a wrong answer,
             *  not only as a crash.
             */
            template <typename PROVIDER>
            void ValidateOnManyThreads_ (const PROVIDER& provider)
            {
                using namespace DataExchange;
                constexpr string_view  kXSD_  = R"(<xs:schema xmlns:xs="http://www.w3.org/2001/XMLSchema">
  <xs:element name="a"><xs:complexType><xs:sequence><xs:element name="n" type="xs:int"/></xs:sequence></xs:complexType></xs:element>
</xs:schema>)";
                const XML::Schema::Ptr schema = XML::Schema::New (provider, Memory::BLOB{as_bytes (span{kXSD_.data (), kXSD_.size ()})});
                atomic<unsigned int>   wrong{0};
                Sequence<Thread::Ptr>  threads;
                for (unsigned int t = 0; t < 8; ++t) {
                    threads += Thread::New ([&, t] () {
                        constexpr unsigned int kParsesEach_{200};
                        for (unsigned int i = 0; i < kParsesEach_; ++i) {
                            const bool   valid = i % 10 != 0;
                            const string doc =
                                "<a xmlns:p{}x{}=\"urn:stroika-test:{}-{}\"><n>{}</n></a>"_f(t, i, t, i, valid ? "7"sv : "seven"sv).AsUTF8<string> ();
                            TextOf_ text;
                            try {
                                XML::SAXParse (provider,
                                               Memory::BLOB{as_bytes (span{doc.data (), doc.size ()})}.As<Streams::InputStream::Ptr<std::byte>> (),
                                               &text, schema);
                                if (not valid or text.fText.str () != "7"sv) {
                                    ++wrong; // an invalid document accepted, or a valid one read wrongly
                                }
                            }
                            catch (...) {
                                if (valid) {
                                    ++wrong; // a valid document refused
                                }
                            }
                        }
                    });
                }
                Thread::Start (threads);
                Thread::WaitForDone (threads);
                EXPECT_EQ (wrong.load (), 0u);
            }
        }
        GTEST_TEST (Foundation_Execution_ThreadSafetyBuiltinObject, Test12_XMLSchemaSharedAcrossThreads_)
        {
            Debug::TraceContextBumper traceCtx{"Test12_XMLSchemaSharedAcrossThreads_"};
#if qStroika_HasComponent_libxml2
            Private_::ValidateOnManyThreads_ (DataExchange::XML::Providers::LibXML2::kDefaultProvider);
#endif
#if qStroika_HasComponent_xerces
            Private_::ValidateOnManyThreads_ (DataExchange::XML::Providers::Xerces::kDefaultProvider);
#endif
        }
    }
}
#endif
#endif

int main (int argc, const char* argv[])
{
    Test::Setup (argc, argv);
#if qStroika_Foundation_Execution_Thread_SupportThreadStatistics
    [[maybe_unused]] auto&& cleanupReport = Execution::Finally ([] () noexcept {
        auto runningThreads = Execution::Thread::GetStatistics ().fRunningThreads;
        DbgTrace ("Total Running threads at end: {}"_f, runningThreads.size ());
        for (Execution::Thread::IDType threadID : runningThreads) {
            DbgTrace ("Exiting main with thread {} running"_f, threadID);
        }
        if (not runningThreads.empty ()) {
            cerr << "runningThreads still" << endl;
            exit (1);
        }
    });
#endif
#if qStroika_HasComponent_googletest
    return RUN_ALL_TESTS ();
#else
    cerr << "[  SKIPPED ] every test - Stroika regression tests require building with google test feature" << endl;
#endif
}
