/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#ifndef _Stroika_Foundation_Execution_Synchronized_h_
#define _Stroika_Foundation_Execution_Synchronized_h_ 1

#include "Stroika/Foundation/StroikaPreComp.h"

#include <atomic>
#include <compare>
#include <concepts>
#include <condition_variable>
#include <functional>
#include <mutex>
#include <optional>
#include <shared_mutex>
#include <type_traits>

#include "Stroika/Foundation/Common/Common.h"
#include "Stroika/Foundation/Common/Empty.h"
#include "Stroika/Foundation/Common/TypeHints.h"
#include "Stroika/Foundation/Execution/Common.h"
#include "Stroika/Foundation/Execution/ConditionVariable.h"
#include "Stroika/Foundation/Execution/Finally.h"
#include "Stroika/Foundation/Execution/SpinLock.h"

/**
 *  \file
 *
 *  \note Code-Status:  <a href="Code-Status.md#Beta">Beta</a>
 */

namespace Stroika::Foundation::Execution {

    /**
     *  The type InternallySynchronized is intended to be used as a flag to mark whether or not a given class/type/object
     *  is internally synchronized, or not.
     * 
     *  Internally synchronized means that an object can be safely accessed from multiple threads at the same time. If an object
     *  is 'not known internally synchronized' - you must use mutexes or some similar means to assure the object in question
     *  is not accessed by multiple threads simultaneously.
     *
     *  It is typically provided as an optional argument to static New () methods, such as 
     *  MemoryStream<>::New ()
     *
     *  \note something marked eNotKnownInternallySynchronized - may in fact be internally synchronized.
     */
    enum class InternallySynchronized {
        eInternallySynchronized,
        eNotKnownInternallySynchronized
    };
    constexpr InternallySynchronized eInternallySynchronized         = InternallySynchronized::eInternallySynchronized;
    constexpr InternallySynchronized eNotKnownInternallySynchronized = InternallySynchronized::eNotKnownInternallySynchronized;

    namespace Private_ {
        /*
         *  Equivalent to Execution::ThrowError (errc::timed_out), but declarable HERE - Synchronized.h cannot include
         *  Exceptions.h (deadly embrace), and ThrowError () is inline, so forward-declaring it would compile and then fail
         *  to link. Defined out-of-line in Synchronized.cpp.
         */
        [[noreturn]] void ThrowTimeout_ ();

        struct DbgTraceNameObj_ {
            // avoid use of Stroika String, due to mutual dependencies - this is low level code
            optional<std::wstring> fDbgTraceLocksName;
        };

        /*
         *  A Synchronized can wait (WriteLock::Wait) when its TRAITS name a ConditionVariableType (@see
         *  SynchronizedSupport::WaitableTraits). Detected, not required of every traits type, so traits written before waiting
         *  existed still work.
         */
        template <typename TRAITS>
        concept IWaitableTraits_ = requires { typename TRAITS::ConditionVariableType; };

        /*
         *  A change wakes one waiter, not every one, when the TRAITS say so (@see SynchronizedSupport::WakeOneWaitableTraits) -
         *  detected, as waiting is
         */
        template <typename TRAITS>
        constexpr bool kWakesOneWaiter_ = requires { requires TRAITS::kWakeOneWaiter; };

        /*
         *  ARGS is a single argument of type SYNCHRONIZED (any const or reference): a copy - which Synchronized's forwarding
         *  constructor leaves to its copy constructor, rather than make a T from it
         */
        template <typename SYNCHRONIZED, typename... ARGS>
        concept ISoleArgumentIs_ = sizeof...(ARGS) == 1 and (same_as<remove_cvref_t<ARGS>, SYNCHRONIZED> and ...);

        /*
         *  The type of each member only waiting uses, where it is not used: empty, and so no space - but not Common::Empty. A
         *  Synchronized and its locks may have Common::Empty as a base (@see DbgTraceNameObj_), and two empty objects of one
         *  type cannot share an address: a Common::Empty member would take space after all (8 bytes in a WriteLock, g++ 16).
         */
        struct NotWaitable_ {};

        /*
         *  What waiting uses: the condition variable the waits are on, and how many threads wait on it - so a change with none
         *  waiting wakes no one, and costs nothing. fWaiters changes, and is read, only with the Synchronized's mutex held: a wait
         *  counts itself holding it, and the condition variable takes it back before the wait returns, or throws.
         */
        template <typename CONDITION_VARIABLE>
        struct Waiting_ {
            CONDITION_VARIABLE fChanged;
            unsigned int       fWaiters{0};
        };

        // counts a waiter in Waiting_::fWaiters as long as it exists
        struct CountWaiter_ {
            unsigned int& fWaiters;
            CountWaiter_ (unsigned int& waiters)
                : fWaiters{waiters}
            {
                ++fWaiters;
            }
            ~CountWaiter_ ()
            {
                --fWaiters;
            }
        };

        template <typename TRAITS>
        struct WaitingOf_ {
            using type = NotWaitable_;
        };
        template <IWaitableTraits_ TRAITS>
        struct WaitingOf_<TRAITS> {
            using type = Waiting_<typename TRAITS::ConditionVariableType>;
        };

        /*
         *  SHARED_MUTEX (shared_mutex, shared_timed_mutex), held a third way besides shared and exclusive: upgradable - the mutex
         *  an UpgradableSynchronized holds (@see SynchronizedSupport::UpgradableTraits). Each exclusive lock, and each upgradable
         *  one, also takes fUpgrade_, a plain mutex readers never take. So an upgradable lock - fUpgrade_, then a shared lock -
         *  lets readers in, but no writer nor other upgrader; and it becomes exclusive (unlock_upgrade_and_lock) with only readers
         *  able to come and go between its two steps.
         */
        template <typename SHARED_MUTEX>
        class UpgradableSharedMutex_ {
        public:
            UpgradableSharedMutex_ ()                              = default;
            UpgradableSharedMutex_ (const UpgradableSharedMutex_&) = delete;

        public:
            // exclusive - a writer's: fUpgrade_, then SHARED_MUTEX's exclusive lock
            nonvirtual void lock ();
            nonvirtual bool try_lock ();
            template <typename DURATION>
            nonvirtual bool try_lock_for (const DURATION& timeout);
            template <typename TIME_POINT>
            nonvirtual bool try_lock_until (const TIME_POINT& timeoutAt);
            nonvirtual void unlock ();

        public:
            // shared - a reader's: SHARED_MUTEX's shared lock alone
            nonvirtual void lock_shared ();
            nonvirtual bool try_lock_shared ();
            template <typename DURATION>
            nonvirtual bool try_lock_shared_for (const DURATION& timeout);
            template <typename TIME_POINT>
            nonvirtual bool try_lock_shared_until (const TIME_POINT& timeoutAt);
            nonvirtual void unlock_shared ();

        public:
            // upgradable: fUpgrade_, then SHARED_MUTEX's shared lock
            nonvirtual void lock_upgrade ();
            nonvirtual void unlock_upgrade ();
            // upgradable to exclusive: still holding fUpgrade_, so only readers can come and go between the two
            nonvirtual void unlock_upgrade_and_lock ();

        private:
            SHARED_MUTEX fShared_;
            // a timed_mutex where SHARED_MUTEX has timed locks, so try_lock_for and try_lock_until can wait for it too
            conditional_t<same_as<SHARED_MUTEX, shared_timed_mutex>, timed_mutex, mutex> fUpgrade_;
        };

        template <typename MUTEX>
        concept IUpgradableMutex_ = requires (MUTEX& m) {
            m.lock_upgrade ();
            m.unlock_upgrade ();
            m.unlock_upgrade_and_lock ();
        };

#if qStroika_Foundation_Debug_AssertionsChecked
        /*
         *  Debug builds only: the wrappers that assert a thread does not lock a mutex it holds again (@see
         *  SynchronizedSupport::DefaultTraits::MutexType).
         */

        // at a different address in each thread: what ReentryCheckedMutex_ records as the thread holding its lock
        inline thread_local char tThisThread_;

        /*
         *  MUTEX - one a thread cannot lock twice (std::mutex, timed_mutex, SpinLock) - which, in Debug builds, a Synchronized
         *  holds wrapped in this (@see SynchronizedSupport::DefaultTraits::MutexType). It asserts that the thread holding the
         *  lock does not lock it again: with MUTEX, that is undefined behavior - in practice a deadlock, the thread waiting for
         *  itself - so the assertion makes the mistake plain, where it was made.
         */
        template <typename MUTEX>
        class ReentryCheckedMutex_ {
        public:
            constexpr ReentryCheckedMutex_ ()                  = default;
            ReentryCheckedMutex_ (const ReentryCheckedMutex_&) = delete;

        public:
            nonvirtual void lock ();
            nonvirtual bool try_lock ();
            template <typename DURATION>
            nonvirtual bool try_lock_for (const DURATION& timeout);
            template <typename TIME_POINT>
            nonvirtual bool try_lock_until (const TIME_POINT& timeoutAt);
            nonvirtual void unlock ();

        private:
            nonvirtual bool HeldByThisThread_ () const noexcept;

        private:
            MUTEX fMutex_;
            // the thread holding fMutex_, if any (its tThisThread_): only that thread sets it to itself, so a thread finds
            // its own address here only if it holds the lock
            atomic<const char*> fHolder_{nullptr};
        };

        /*
         *  The shared mutexes this thread holds, in any mode - so ReentryCheckedSharedMutex_ can check it does not lock one again.
         *  A fixed size, so no lock allocates. A thread may hold more than kSharedMutexesHeldMax_ at once - that is no error -
         *  but those past it are not recorded, so not checked: locking one of them again does not assert.
         */
        inline constexpr unsigned       kSharedMutexesHeldMax_{16};
        inline thread_local const void* tSharedMutexesHeld_[kSharedMutexesHeldMax_]{};
        inline thread_local unsigned    tNSharedMutexesHeld_{0};

        /*
         *  SHARED_MUTEX - shared_mutex, shared_timed_mutex, or UpgradableSharedMutex_ - which, in Debug builds, an RWSynchronized or
         *  UpgradableSynchronized holds wrapped in this. It asserts that a thread holding the lock, in any mode, does not lock it
         *  again, in any mode: with SHARED_MUTEX that is undefined behavior - a deadlock, or, for a second shared lock, one only
         *  when a writer started waiting between the two (Windows' SRWLOCK) - so the assertion makes the mistake plain, where it
         *  was made. Many threads can hold it at once, so each thread lists those it holds (tSharedMutexesHeld_).
         */
        template <typename SHARED_MUTEX>
        class ReentryCheckedSharedMutex_ {
        public:
            ReentryCheckedSharedMutex_ ()                                  = default;
            ReentryCheckedSharedMutex_ (const ReentryCheckedSharedMutex_&) = delete;

        public:
            nonvirtual void lock ();
            nonvirtual bool try_lock ();
            template <typename DURATION>
            nonvirtual bool try_lock_for (const DURATION& timeout);
            template <typename TIME_POINT>
            nonvirtual bool try_lock_until (const TIME_POINT& timeoutAt);
            nonvirtual void unlock ();

        public:
            nonvirtual void lock_shared ();
            nonvirtual bool try_lock_shared ();
            template <typename DURATION>
            nonvirtual bool try_lock_shared_for (const DURATION& timeout);
            template <typename TIME_POINT>
            nonvirtual bool try_lock_shared_until (const TIME_POINT& timeoutAt);
            nonvirtual void unlock_shared ();

        public:
            nonvirtual void lock_upgrade ()
                requires (IUpgradableMutex_<SHARED_MUTEX>);
            nonvirtual void unlock_upgrade ()
                requires (IUpgradableMutex_<SHARED_MUTEX>);
            nonvirtual void unlock_upgrade_and_lock ()
                requires (IUpgradableMutex_<SHARED_MUTEX>);

        private:
            nonvirtual bool HeldByThisThread_ () const noexcept;
            nonvirtual void NoteLocked_ () noexcept;
            nonvirtual void NoteUnlocked_ () noexcept;

        private:
            SHARED_MUTEX fMutex_;
        };
#endif
    }

    /**
     *  \brief Support for Synchronized: its traits - which mutex it holds, and what that allows (shared locks, timeouts,
     *         locking again, waiting)
     *
     *  Programs seldom write a traits type: each alias of Synchronized chooses one for them. QuickSynchronized<T>,
     *  TimedSynchronized<T>, RecursiveSynchronized<T>, RWSynchronized<T>, UpgradableSynchronized<T> and WaitableSynchronized<T>
     *  are each Synchronized<T, its traits> - RWSynchronized<T> is Synchronized<T, DefaultTraits<shared_timed_mutex>>, say. Write
     *  one only for what no alias offers - TracingTraits, to trace each lock and unlock, say.
     */
    namespace SynchronizedSupport {

        /**
         *  \brief The traits a Synchronized uses unless given others - and the base of the others here (TracingTraits, WaitableTraits)
         *
         *  MUTEX:
         *      std::mutex by default - not recursive, so a thread that locks a Synchronized it already holds is stopped at once
         *      (Debug builds assert; Release deadlocks), rather than let into a value its own outer code may be partway through
         *      changing. Where re-entry is intended, use recursive_mutex (@see RecursiveSynchronized - which says why it is not
         *      the default).
         *
         *      To use timed-locks, use timed_mutex (@see TimedSynchronized).
         *
         *      For a lock held only very briefly, SpinLock will often work best (@see QuickSynchronized).
         *
         *  \par Example Usage
         *      \code
         *          Synchronized<String> n;                                                 // SAME
         *          Synchronized<String, SynchronizedSupport::DefaultTraits<>> n;           // SAME
         *          Synchronized<String, SynchronizedSupport::DefaultTraits<mutex>> n;      // SAME
         *      \endcode
         *
         *  or slightly faster, but possibly slower or less safe (depending on usage)
         *      Synchronized<String, SynchronizedSupport::DefaultTraits<SpinLock>> n;
         *
         *  \note Use of SUPPORTS_SHARED_LOCKS has HIGH PERFORMANCE OVERHEAD, and only makes sense when you have
         *        read locks held for a long time (and multiple threads doing so).
         *
         *        @see http://joeduffyblog.com/2009/02/11/readerwriter-locks-and-their-lack-of-applicability-to-finegrained-synchronization/
         *
         *  \note To change the value of one of the constexpr or type members of DefaultTraits, use template
         *        specialization (or pass a completely different traits object to Synchronized<>).
         *
         *  \note Before Stroika v3.0d26 it was named Synchronized_Traits (still a deprecated alias).
         *
         *  \note Before Stroika v3.0d26, the default MUTEX was recursive_mutex - RecursiveSynchronized's now.
         */
        template <typename MUTEX = mutex>
        struct DefaultTraits {
            /**
             *  The mutex a Synchronized holds: MUTEX. But in Debug builds, for a MUTEX a thread cannot lock again while it holds it
             *  - std::mutex, timed_mutex, SpinLock, and the shared ones, shared_mutex and shared_timed_mutex, in any mode - MUTEX
             *  wrapped to assert that the thread holding it does not lock it again (a deadlock, or undefined behavior) - so the
             *  mistake shows as an assertion, not a hang.
             */
#if qStroika_Foundation_Debug_AssertionsChecked
            using MutexType =
                conditional_t<same_as<MUTEX, mutex> or same_as<MUTEX, timed_mutex> or same_as<MUTEX, SpinLock>, Private_::ReentryCheckedMutex_<MUTEX>,
                              conditional_t<same_as<MUTEX, shared_mutex> or same_as<MUTEX, shared_timed_mutex>, Private_::ReentryCheckedSharedMutex_<MUTEX>, MUTEX>>;
#else
            using MutexType = MUTEX;
#endif

            /**
             *  True where a thread can lock MUTEX again while it holds it, to read: recursive_mutex and recursive_timed_mutex - not
             *  a shared mutex: a thread holding a shared_mutex, even to read, and locking it again, even to read, is undefined
             *  behavior (on Windows, a deadlock when a writer started waiting between the two). Only so are lock () and the like
             *  usable, as reading the value then locks again. If you mean to use differently, specialize.
             *
             *  \note Unlike kIsRecursiveLockMutex, about locking again to read - which reading the value through the Synchronized
             *        (load () or cget ()) does. The two differ only for a mutex that allows a second read lock, but not a
             *        second write lock (a custom traits' - none of Stroika's).
             *
             *  \note Before Stroika v3.0d26, it was true for shared_mutex and shared_timed_mutex too.
             */
            static constexpr bool kIsRecursiveReadMutex = same_as<MUTEX, recursive_mutex> or same_as<MUTEX, recursive_timed_mutex>;

            /**
             *  True where a thread can lock MUTEX again exclusively while it holds it: recursive_mutex and recursive_timed_mutex.
             *  Waiting needs it false (@see WaitableTraits): a wait releases the mutex once, so a thread that held it twice would
             *  still hold it while it waited - and no other thread could make the change it waits for. If you mean to use
             *  differently, specialize.
             *
             *  \note Unlike kIsRecursiveReadMutex, about locking again exclusively - to write (rwget (), store ()), or to wait.
             */
            static constexpr bool kIsRecursiveLockMutex = same_as<MUTEX, recursive_mutex> or same_as<MUTEX, recursive_timed_mutex>;

            /**
             *  If enabled, fTraceLocksName field available, and if its set, DbgTrace calls on lock/unlock.
             */
            static constexpr bool kDbgTraceLockUnlockIfNameSet = qStroika_Foundation_Debug_DefaultTracingOn;

            /**
             */
            static constexpr bool kSupportsTimedLocks =
                same_as<MUTEX, shared_timed_mutex> or same_as<MUTEX, recursive_timed_mutex> or same_as<MUTEX, timed_mutex>;

            /**
             */
            static constexpr bool kSupportSharedLocks = same_as<MUTEX, shared_timed_mutex> or same_as<MUTEX, shared_mutex>;

            /**
             */
            using ReadLockType = conditional_t<kSupportSharedLocks, shared_lock<MutexType>, unique_lock<MutexType>>;

            /**
             */
            using WriteLockType = unique_lock<MutexType>;
        };

        /**
         *  \brief DefaultTraits, with each lock and unlock traced (DbgTrace) in every build, once the Synchronized's
         *         fDbgTraceLocksName is set
         *
         *  \note Before Stroika v3.0d26 it was named Tracing_Synchronized_Traits (still a deprecated alias).
         */
        template <typename MUTEX>
        struct TracingTraits : DefaultTraits<MUTEX> {
            static constexpr bool kDbgTraceLockUnlockIfNameSet = true;
        };

        /**
         *  \brief Traits for a Synchronized whose WriteLock can wait till its value is ready (@see WaitableSynchronized)
         *
         *  Each WriteLock wakes the waiters as it ends - as do assigning the Synchronized, its store (), and its unlock () - so no change
         *  can be made without waking them. With no thread waiting, that costs nothing: no one is woken.
         *
         *  MUTEX must not be recursive: a wait releases the mutex once, so a recursive one held twice would stay locked, and the
         *  wait never end.
         *
         *  ConditionVariableType is what the waits are built on - its wait ends on a thread abort, however it is timed. It holds no
         *  mutex of its own (ConditionVariableSupport::MutexOwnership::eExternal): the waits are on the Synchronized's.
         */
        template <typename MUTEX = mutex>
        struct WaitableTraits : DefaultTraits<MUTEX> {
            static_assert (not DefaultTraits<MUTEX>::kIsRecursiveLockMutex,
                           "a wait releases the mutex once, so a recursive mutex held twice would stay locked, and the wait never end");
            using ConditionVariableType =
                ConditionVariable<typename DefaultTraits<MUTEX>::MutexType, condition_variable_any, ConditionVariableSupport::MutexOwnership::eExternal>;
        };

        /**
         *  \brief WaitableTraits, but each change wakes ONE waiter, not every one - for waiters that all wait for the same thing,
         *         any of whom can act on it: workers taking jobs from a queue, say (@see BlockingQueue)
         *
         *  WaitableTraits wake every waiter at each change: with many waiting for one thing that one of them takes (a job), each
         *  change wakes them all, and all but one find nothing to do and wait again - wake-ups in proportion to the waiters. These
         *  wake one: the next waiter is woken as that one's lock ends, as every WriteLock wakes one as it ends. So a change that
         *  left more for others (a second job; the end of input, which every waiter must see) reaches them, one after another.
         *
         *  \note RISK - a hang: use these ONLY when every waiter waits for the same condition, so whichever is woken can act. With
         *        waiters waiting for different things, the one woken may be one whose condition is still false: it waits again -
         *        and one whose condition came true is never woken, till some later change happens to wake it.
         *
         *  \note No such risk from the waiter woken leaving without acting - aborted, or timed out, just as it was woken: the
         *        wake-up does not go with it. Every wait is in a WriteLock (WriteLock::Wait), and its lock - ending as the abort's
         *        exception, or the timeout, leaves the wait - wakes the next waiter, as any WriteLock's end does. With
         *        condition_variable's notify_one alone, the item would sit, unclaimed, while every other waiter slept on.
         */
        template <typename MUTEX = mutex>
        struct WakeOneWaitableTraits : WaitableTraits<MUTEX> {
            static constexpr bool kWakeOneWaiter = true;
        };

        /**
         *  \brief Traits for a Synchronized whose readers can upgrade (@see UpgradableSynchronized, UpgradableLock)
         *
         *  MUTEX is a shared mutex, as for RWSynchronized. MutexType adds to it the plain mutex each writer and upgrader takes
         *  (a few bytes more, and one more lock and unlock per write), so an UpgradableLock becomes a WriteLock with no write
         *  between.
         */
        template <typename MUTEX = shared_timed_mutex>
        struct UpgradableTraits : DefaultTraits<MUTEX> {
            static_assert (DefaultTraits<MUTEX>::kSupportSharedLocks, "an upgradable lock is a shared one that becomes exclusive");
            // in Debug builds, wrapped to assert a thread holding it, in any mode, does not lock it again (@see DefaultTraits::MutexType)
#if qStroika_Foundation_Debug_AssertionsChecked
            using MutexType = Private_::ReentryCheckedSharedMutex_<Private_::UpgradableSharedMutex_<MUTEX>>;
#else
            using MutexType = Private_::UpgradableSharedMutex_<MUTEX>;
#endif
            using ReadLockType  = shared_lock<MutexType>;
            using WriteLockType = unique_lock<MutexType>;
        };

    }

    /**
     *  \brief  Wrap any object with Synchronized<> and it can be used similarly to the base type,
     *          but safely in a thread safe manner, from multiple threads. This is similar to std::atomic.
     *
     *  The idea behind any of these synchronized classes is that they can be used freely from
     *  different threads without worry of data corruption. Each single operation - load (), store (), or one cget () or
     *  rwget () used within one expression - takes the lock, does its work, and releases the lock: on its own it is atomic.
     *
     *  But two such operations are two locks, and another thread can change the value between them. So two lines like
     *      \code
     *          if (fCounts_.cget ()->ContainsKey (k)) {    // lock, check, unlock
     *              fCounts_.rwget ()->Add (k, n);          // lock, change, unlock - k may be gone by now
     *          }
     *      \endcode
     *  read like one atomic check-then-act, but are not. Anything that must hold across several steps - a check and the
     *  action it decides, or two values that must agree - needs ONE lock for all of them: a named lock, in a block of its own,
     *  so the lock ends where the block does, before the code that follows:
     *      \code
     *          {
     *              auto lockedCounts = fCounts_.rwget ();
     *              if (lockedCounts->ContainsKey (k)) {
     *                  lockedCounts->Add (k, n);
     *              }
     *          }
     *      \endcode
     *  Never hold the lock across a call out - to a callback, or code that waits for another thread - which may need it too.
     *  Gather what the call needs under the lock, end the block, and make the call after.
     *
     *  \par Locking
     *
     *  There are two ways to hold a Synchronized's lock across several steps:
     *      \code
     *          {
     *              Synchronized<Stats>::WriteLock lk = fStats_.rwget ();   // a lock object - any Synchronized
     *              lk->fCount++;                                           // the value through lk: no second lock
     *          }
     *          {
     *              lock_guard critSec{fRecursiveStats_};                   // no lock object - a RecursiveSynchronized ONLY
     *              fRecursiveStats_.rwget ()->fCount++;                    // the value through fRecursiveStats_: locks it again
     *          }
     *      \endcode
     *  Use the first - for most code, and always the safer: rwget () gives a WriteLock, cget () a ReadLock (an
     *  UpgradableSynchronized also has an UpgradableLock), which holds the lock and gives the value through it, so nothing
     *  locks again. The second works only where a thread may lock the Synchronized again while it holds it - a recursive
     *  mutex: on any other Synchronized, lock_guard{s} does not compile (it has no lock ()). No thread may lock a Synchronized
     *  it holds again, in any mode - even a second ReadLock - but a RecursiveSynchronized: Debug builds assert it.
     *
     *  cgetQuietly () and rwgetQuietly () give the lock object only if the lock is free (or comes free within a time given),
     *  else nullopt - what try_lock () is to lock ().
     *
     *  \par Which Synchronized
     *
     *  | You need                                                                                         | Use                       |
     *  | ------------------------------------------------------------------------------------------------ | ------------------------- |
     *  | Most shared data - and for a read-decide-write, one WriteLock across it all                      | Synchronized<T>           |
     *  | Locks held only very briefly, under heavy contention                                             | QuickSynchronized<T>      |
     *  | A timeout on taking the lock                                                                     | TimedSynchronized<T>      |
     *  | To wait till the value meets a condition other threads will bring about                          | WaitableSynchronized<T>   |
     *  | Many readers at once, with long reads - writers store, or check again cheaply                    | RWSynchronized<T>         |
     *  | That, and a slow or side-effecting decision that must not run twice, readers not waiting for it  | UpgradableSynchronized<T> |
     *  | Code holding the lock calls code that may lock it again, by design (a last resort)               | RecursiveSynchronized<T>  |
     *
     *  \par Reading, then writing what that read decided
     *
     *  | How                                                                     | When                                                                    |
     *  | ----------------------------------------------------------------------- | ----------------------------------------------------------------------- |
     *  | One WriteLock across it all (any Synchronized)                          | Reads few, or short: the simplest                                       |
     *  | RWSynchronized: cget (), decide, then rwget () and check again          | Many readers; writers' decisions cheap to check again, run in parallel  |
     *  | UpgradableSynchronized: an UpgradableLock, then its Upgrade ()          | The decision slow, or with side effects, and must not run twice; no     |
     *  |                                                                         | reader waits for it - but upgraders run one at a time                   |
     *  | RWSynchronized: UpgradeLockNonAtomically (not recommended otherwise)    | Upgrading from a ReadLock already held - perhaps a caller's - and       |
     *  |                                                                         | reading on after; or many upgraders at once, rarely conflicting, whose  |
     *  |                                                                         | decisions are costly to check again (@see UpgradeLockNonAtomically)    |
     *
     *  If one thread does a Read operation on Synchronized<T> while another does a write (modification)
     *  operation on Synchronized<T>, the Read will always return a consistent reasonable value, from
     *  before the modification or afterwards, but never a distorted invalid value.
     *
     *  This is very much closely logically the java 'synchronized' attribute, except that its
     *  not a language extension/attribute here, but rather a class wrapper. Its also implemented
     *  in the library, not the programming language.
     *
     *  \note   LIKE JAVA SYNCHRONIZED
     *          This is SIMPLE to use like the Java (and .net) synchronized attribute(lock) mechanism.
     *          But why does it not suffer from the same performance defect?
     *
     *          Because with Java - you mix up exceptions and assertions. With Stroika, we have builtin
     *          checking for races (Debug::AssertExternallySynchronizedChecker) in most objects, so
     *          you only use Synchronized<> (or some other more performant mechanism) in the few places
     *          you need it.
     *
     *  \note   Synchronized<> is similar to std::atomic, except that
     *          *   You can hold its lock for an extended period of time (a ReadLock or WriteLock).
     *          *   This supports read/write locks.
     *          *   This supports locking objects and updated bits of them - not just replacing all at one go
     *
     *  \par Example Usage
     *      \code
     *          Synchronized<String> n;                                                 // SAME
     *          Synchronized<String,SynchronizedSupport::DefaultTraits<>> n;            // SAME
     *          Synchronized<String,SynchronizedSupport::DefaultTraits<mutex>> n;       // SAME
     *      \endcode
     *
     *  or slightly faster, but possibly slower or less safe (depending on usage)
     *      \code
     *          Synchronized<String,SynchronizedSupport::DefaultTraits<SpinLock>>              n;
     *      \endcode
     *
     *  or to allow timed locks
     *      \code
     *          Synchronized<String,SynchronizedSupport::DefaultTraits<timed_mutex>>   n;   // or TimedSynchronized<String> n;
     *      \endcode
     *
     *  or to read-modify-update in place (the named lock lasts till the end of its enclosing block)
     *      \code
     *          {
     *              auto lockedConfigData = fConfig_.rwget ();
     *              lockedConfigData->SomeValueChanged = 1;
     *          }
     *      \endcode
     *
     *  or to read-modify-update with explicit temporary
     *      \code
     *          {
     *              auto lockedConfigData = fConfig_.rwget ();
     *              T    value            = lockedConfigData;
     *              value.SomeValueChanged = 1;
     *              lockedConfigData.store (value);
     *          }
     *      \endcode
     *
     *  or to check and change under one lock - reading and writing through the lock, not through n (which would take its lock
     *  again: @see load ()):
     *      \code
     *          Synchronized<String>::WriteLock lockedN{n};
     *          // locked, so no one else changes n after we made sure it looked good
     *          if (looks_good (lockedN.load ())) {
     *              lockedN.store (lockedN.load () + lockedN.load ());
     *          }
     *      \endcode
     *
     *  \note Upgrading a read lock to a write lock
     *        Straight from a ReadLock, an upgrade can deadlock - two threads each holding one, each waiting for the other's to
     *        end - so there is no such upgrade. Instead:
     *          o   UpgradableSynchronized's UpgradableLock: one thread holds one at a time (readers still alongside it), so its
     *              Upgrade () cannot deadlock that way, and no write comes between it and the WriteLock it becomes;
     *          o   UpgradeLockNonAtomically, from any ReadLock of an RWSynchronized: it lets the read lock go before taking the
     *              write lock, so another writer can get in between - hence 'NonAtomically' - and the caller checks again, or
     *              starts over.
     *
     *  \note ***Not Cancellation Point***: taking a Synchronized's lock (cget, rwget, load, store, lock, ...) is not a cancellation
     *        point. A thread waiting for the lock does not end when it is aborted: it waits till the lock is free - as with the
     *        std::mutex it wraps. Making each lock a cancellation point would cost something on every lock, and would make it throw
     *        where code cannot take a throw (a destructor, a noexcept function). So hold the lock only briefly, and never wait
     *        for another thread while holding a lock that thread may need.
     */
    template <typename T, typename TRAITS = SynchronizedSupport::DefaultTraits<>>
    class Synchronized : public conditional_t<TRAITS::kDbgTraceLockUnlockIfNameSet, Private_::DbgTraceNameObj_, Common::Empty> {
    public:
        using element_type = T;

    public:
        using MutexType = typename TRAITS::MutexType;

    public:
        class ReadLock;

    public:
        class WriteLock;

    public:
        class UpgradableLock;

    public:
        using ReadableReference [[deprecated ("Since Stroika v3.0d26 - use ReadLock")]]  = ReadLock;
        using WritableReference [[deprecated ("Since Stroika v3.0d26 - use WriteLock")]] = WriteLock;

    public:
        /**
         *  Create a Synchronized with any argument type the underlying type will be constructed with the same
         *  (perfectly) forwarded arguments.
         * 
         *  And plain copy constructor.
         * 
         *  FOR NOW, avoid MOVE constructor (cuz synchronized is a combination of original data with lock, and not sure what moving
         *  the lock means).
         *
         *  It is constexpr where T's constructor and the mutex's are (std::mutex's - the default - and SpinLock's are;
         *  recursive_mutex's is not), so such a Synchronized can be constinit - as the rep a singleton makes on first use is
         *  held (@see Design-Overview.md, "Final Singleton objects").
         *
         *  A Synchronized alone - const or not, an rvalue too - is copied, by the copy constructor: never made into a T.
         */
        template <typename... ARGUMENT_TYPES>
        constexpr Synchronized (ARGUMENT_TYPES&&... args)
            requires (constructible_from<T, ARGUMENT_TYPES...> and not Private_::ISoleArgumentIs_<Synchronized, ARGUMENT_TYPES...>);
        Synchronized (const Synchronized& src);

    public:
        /**
         */
        nonvirtual Synchronized& operator= (const Synchronized& rhs);
        nonvirtual Synchronized& operator= (T&& rhs);
        nonvirtual Synchronized& operator= (const T& rhs);

    public:
        [[deprecated ("Since Stroika v3.0d26 use load () - an implicit read hid the lock it took")]] nonvirtual operator T () const;

    public:
        /**
         *  Note - unlike operator->, load () returns a copy of the internal data, and only locks while fetching it, so that the
         *  lock does not persist while using the result.
         *
         *  \note   Using load () can be most efficient (least lock contention) with read/write locks (@see RWSynchronized),
         *          since it just uses a read lock and releases it immediately.
         *
         *  \par Example Usage
         *      \code
         *          Synchronized<Thread::Ptr> sharedData;
         *          sharedData.load ().AbortAndWaitTilDone ();      // a copy of the Thread::Ptr: no lock held while it waits
         *          sharedData.cget ()->AbortAndWaitTilDone ();     // the Thread::Ptr itself - its lock held all the while it waits: avoid
         *      \endcode
         *
         *  \pre    This thread holds no lock on this Synchronized - no ReadLock, WriteLock or UpgradableLock; Debug builds assert it.
         *          load () takes a lock of its own, which would wait for the one this thread holds: a deadlock (for a shared mutex,
         *          undefined behavior). A thread holding a lock reads through it instead - that lock's own load ().
         *
         *  \note   A RecursiveSynchronized is the exception: its mutex lets the thread holding it lock it again.
         */
        nonvirtual T load () const;
        nonvirtual T load (const chrono::duration<double>& tryFor) const ///< \brief load (), giving up (throwing a timeout) after tryFor
            requires (TRAITS::kSupportsTimedLocks);

    public:
        /**
         * @see load ()
         *
         *  Save the given value into this synchronized object, acquiring the needed write lock first - and wake the threads waiting
         *  on it, as the end of every WriteLock does (@see WaitableSynchronized).
         *
         *  \pre    This thread holds no lock on this Synchronized - no ReadLock, WriteLock or UpgradableLock; Debug builds assert it.
         *          store () takes a lock of its own, which would wait for the one this thread holds: a deadlock (for a shared mutex,
         *          undefined behavior). A thread holding a WriteLock writes through it instead - that lock's own store ().
         *
         *  \note   A RecursiveSynchronized is the exception: its mutex lets the thread holding it lock it again.
         */
        nonvirtual void store (const T& v);
        nonvirtual void store (T&& v);                                             ///< \brief store (), moving v in
        nonvirtual void store (const T& v, const chrono::duration<double>& tryFor) ///< \brief store (), giving up (throwing a timeout) after tryFor
            requires (TRAITS::kSupportsTimedLocks);
        nonvirtual void store (T&& v, const chrono::duration<double>& tryFor) ///< \brief store (), moving v in, giving up (throwing a timeout) after tryFor
            requires (TRAITS::kSupportsTimedLocks);

    public:
        /**
         *  \brief  get a read-only smart pointer to the underlying Synchronized<> object, holding the readlock the whole
         *          time the return (often temporary) ReadLock exists.
         *
         *  \note   this supports multiple readers/single writer, iff the mutex used with Synchronized<> supports it (@see Synchronized)
         *
         *  \par Example Usage
         *      \code
         *          auto    lockedConfigData = fConfig_.cget ();
         *          fCurrentCell_ = lockedConfigData->fCell.Value (Cell::Short);
         *          fCurrentPressure_ = lockedConfigData->fPressure.Value (Pressure::Low);
         *      \endcode
         *
         *  This is roughly equivalent (if using a recursive mutex) to (COUNTER_EXAMPLE):
         *      \code
         *          lock_guard<Synchronized<T,TRAITS>>  critSec{fConfig_};
         *          fCurrentCell_ = fConfig_->fCell.Value (Cell::Short);
         *          fCurrentPressure_ = fConfig_->fPressure.Value (Pressure::Low);
         *      \endcode
         *
         *  NOTE - THIS EXAMPLE USAGE IS UNSAFE - DONT DO!
         *      \code
         *          auto    danglingCRef = fConfig_.cget ().cref(); // the cref() is reference is only valid til the end of the full expression
         *          use (danglingCRef); // BAD cref dangles after end of previous expression;
         *      \endcode
         *
         *  Except that this works whether using a shared_mutex or regular mutex. Also - this provides only read-only access
         *  (use rwget for read-write access).
         *
         *  \pre    This thread holds no lock on this Synchronized - unless it is a RecursiveSynchronized (@see load ()).
         */
        nonvirtual ReadLock cget () const;
        nonvirtual ReadLock cget (const chrono::duration<double>& tryFor) const ///< \brief cget (), giving up (throwing a timeout) after tryFor
            requires (TRAITS::kSupportsTimedLocks);

    public:
        /**
         *  \brief  get a read-write smart pointer to the underlying Synchronized<> object, holding the full lock the whole
         *          time the (often temporary) WriteLock exists.
         *
         *  \pre    This thread holds no lock on this Synchronized - unless it is a RecursiveSynchronized (@see load ()).
         *
         *  For several steps under one lock - a check and the change it decides - name the lock, in a block of its own (@see the
         *  class doc):
         *      \code
         *          {
         *              auto lockedCounts = fCounts_.rwget ();
         *              if (lockedCounts->ContainsKey (k)) {
         *                  lockedCounts->Add (k, n);
         *              }
         *          }
         *      \endcode
         */
        nonvirtual WriteLock rwget ();
        nonvirtual WriteLock rwget (const chrono::duration<double>& tryFor) ///< \brief rwget (), giving up (throwing a timeout) after tryFor
            requires (TRAITS::kSupportsTimedLocks);

    public:
        /**
         *  \brief cget (), but where that would wait - another thread holding the lock (to write, where reads share it) - nullopt, at once
         *
         *  For work that can skip a busy lock - statistics, an opportunistic cleanup - or a thread that must not wait, or taking a
         *  second lock out of the usual order (try it, and on nullopt back off). The lock, when got, is a ReadLock like any other.
         *
         *  Like a mutex's try_lock (), it may now and then give nullopt though no other thread held the lock (the standard allows
         *  that): so never count on getting it.
         *
         *  \par Example Usage
         *      \code
         *          if (optional<Synchronized<Stats>::ReadLock> lk = fStats_.cgetQuietly ()) {
         *              Report (lk->cref ());       // the lock was free
         *          }                               // else busy: report next time
         *      \endcode
         *
         *  \pre    This thread holds no lock on this Synchronized (unless it is a RecursiveSynchronized). cgetQuietly () asks whether
         *          OTHER threads hold the lock; asking while this thread holds it is illegal, as with a mutex's try_lock ()
         *          (undefined behavior for a std::mutex). Debug builds assert it.
         */
        nonvirtual optional<ReadLock> cgetQuietly () const;
        nonvirtual optional<ReadLock> cgetQuietly (const chrono::duration<double>& tryFor) const ///< \brief cget (tryFor), but nullopt where that throws - tryFor passed with no lock
            requires (TRAITS::kSupportsTimedLocks);

    public:
        /**
         *  \brief rwget (), but where that would wait - another thread holding the lock, in any mode - nullopt, at once
         *
         *  The WriteLock, when got, is like any other (@see cgetQuietly ()).
         *
         *  \pre    This thread holds no lock on this Synchronized - unless it is a RecursiveSynchronized (@see cgetQuietly ()).
         */
        nonvirtual optional<WriteLock> rwgetQuietly ();
        nonvirtual optional<WriteLock> rwgetQuietly (const chrono::duration<double>& tryFor) ///< \brief rwget (tryFor), but nullopt where that throws - tryFor passed with no lock
            requires (TRAITS::kSupportsTimedLocks);

    public:
        [[deprecated ("Since Stroika v3.0d26 use cget ()-> - the operator hid the lock it took")]] nonvirtual ReadLock operator->() const;

    public:
        /**
         *  \brief Lock this Synchronized as a shared mutex - to read - with no lock object (@see lock (), for when that can be)
         *
         *  Only with traits whose mutex both shares, and lets a thread lock it again while holding it: none of Stroika's - a
         *  std::shared_mutex does not, even for a second read lock. Use cget () - a ReadLock - instead.
         */
        nonvirtual void lock_shared () const
            requires (TRAITS::kIsRecursiveReadMutex and TRAITS::kSupportSharedLocks);

    public:
        /**
         *  \brief End a lock_shared () (@see lock_shared ())
         */
        nonvirtual void unlock_shared () const
            requires (TRAITS::kIsRecursiveReadMutex and TRAITS::kSupportSharedLocks);

    public:
        /**
         *  \brief Lock this Synchronized as a mutex - exclusively - with no lock object: as lock_guard{s} does
         *
         *  Every Synchronized can be locked by a lock object - cget () or rwget () (a ReadLock or WriteLock; an UpgradableLock
         *  for an UpgradableSynchronized) - which holds the lock, and gives the value through it, so nothing locks again. With
         *  no lock object, the value can be reached only through the Synchronized - load () or cget () - which locks again.
         *  So this is only for a Synchronized whose mutex lets a thread lock it again while holding it: RecursiveSynchronized.
         */
        nonvirtual void lock () const
            requires (TRAITS::kIsRecursiveReadMutex);

    public:
        /**
         *  \brief lock (), unless another thread holds the lock - false then (@see lock (); and rwgetQuietly (), on any Synchronized)
         */
        nonvirtual bool try_lock () const
            requires (TRAITS::kIsRecursiveReadMutex);

    public:
        /**
         *  \brief lock (), waiting no longer than tryFor - false if that was not long enough (@see lock ())
         */
        nonvirtual bool try_lock_for (const chrono::duration<double>& tryFor) const
            requires (TRAITS::kIsRecursiveReadMutex and TRAITS::kSupportsTimedLocks);

    public:
        /**
         *  \brief End a lock () (@see lock ())
         */
        nonvirtual void unlock () const
            requires (TRAITS::kIsRecursiveReadMutex);

    public:
        [[deprecated ("Since Stroika v3.0d26 compare what load () returns - the comparison hid the lock it took")]] nonvirtual bool
        operator== (const Synchronized& rhs) const
            requires (equality_comparable<T>);
        [[deprecated ("Since Stroika v3.0d26 compare what load () returns - the comparison hid the lock it took")]] nonvirtual bool
        operator== (const T& rhs) const
            requires (equality_comparable<T>);
        [[deprecated ("Since Stroika v3.0d26 compare what load () returns - the comparison hid the lock it took")]] nonvirtual auto
        operator<=> (const Synchronized& rhs) const
            requires (three_way_comparable<T>);
        [[deprecated ("Since Stroika v3.0d26 compare what load () returns - the comparison hid the lock it took")]] nonvirtual auto
        operator<=> (const T& rhs) const
            requires (three_way_comparable<T>);

    public:
        /**
         *  \brief Upgrade a shared_lock (ReadLock) to a (WriteLock) full lock temporarily in the context of argument function; return true if succeeds, and false if fails (timeout trying to full-lock) or argument doWithWriteLock () returns false
         *
         *  Another writer can get in between the read lock and the write lock. For an upgrade with no write between, @see
         *  UpgradableSynchronized (its UpgradableLock).
         *
         *  \note Not recommended for most code - it is easy to misuse. UpgradableSynchronized's UpgradableLock (nothing to redo),
         *        or plain code - cget (), decide, then rwget () and check again - is simpler to get right. Its pitfalls:
         *          o   another writer can get in between, so doWithWriteLock must check interveningWriteLock and decide again -
         *              and the overloads whose doWithWriteLock takes no interveningWriteLock report an intervening write as a
         *              timeout (even with no timeout given);
         *          o   on return, lockBeingUpgraded is read-locked again, but the value may have changed meanwhile (by
         *              doWithWriteLock, or another writer): anything computed from it before - an iterator, a reference - is stale.
         *        Where it fits better than either: upgrading from a ReadLock already held - perhaps a caller's - and reading on
         *        after, with other readers let in again; or many threads upgrading at once, rarely conflicting, whose decision is
         *        costly to check again - interveningWriteLock says cheaply when nothing changed, and no upgrader waits for another.
         *
         *  @see UpgradeLockNonAtomically - to just calls UpgradeLockNonAtomicallyQuietly () and throws timeout on timeout intervening WriteLock or doWithWriteLock returns false
         *
         *  A DEFEFCT with (this) UpgradeLockNonAtomically API, is that you cannot count on values computed with the read lock to remain
         *  valid in the upgrade lock (since we unlock and then re-lock). We resolve this by having two versions of UpgradeLockNonAtomically,
         *  one where the callback gets notified there was an intervening writelock, and one where the entire call fails and you have to
         *  re-run.
         *
         *  \note optional 'bool interveningWriteLock' parameter - if present, intervening locks are flagged with this parameter, and if 
         *        the parameter is NOT present, intervening locks are treated as timeouts (even if infinite timeout specified)
         *
         *  \note - also returns false on intervening lock IFF doWithWriteLock/1 passed in has no intervening WriteLock parameter.
         *
         *  \note optional 'bool interveningWriteLock' parameter - if present, intervening locks are flagged with this parameter, and if 
         *        the parameter is NOT present, intervening locks are treated as timeouts (even if infinite timeout specified)
         *
         *  \note - This does NOT require the mutex be recursive  - just supporting both lock_shared and lock ()
         * 
         *  \note - This function takes as argument an existing ReadLock, which MUST come from a cget on this Synchronized object
         *          (and therefore must be locked) and DURING the context of this function call that becomes invalid, but when this call returns
         *          it will still be locked READONLY. This does NOT change the lock to writable (after the call) - but ONLY during the call
         *          of the argument function.
         * 
         *  \par Example Usage
         *      \code
         *          Execution::RWSynchronized<Status_> fStatus_;
         *          ...
         *          again:
         *          auto lockedStatus = fStatus_.cget ();
         *          // do a bunch of code that only needs read access
         *          if (some rare event) {
         *              if (not fStatus_.UpgradeLockNonAtomicallyQuietly (&lockedStatus, [=](auto&& writeLock) {
         *                      writeLock.rwref ().fCompletedScans.Add (scan);
         *                  }
         *              )) {
         *                  Execution::Sleep (1s);
         *                  goto again;   // important to goto before we acquire readlock to avoid deadlock when multiple threads do this
         *              }
         *          }
         *      \endcode
         */
        nonvirtual bool UpgradeLockNonAtomicallyQuietly (ReadLock* lockBeingUpgraded, const function<void (WriteLock&&)>& doWithWriteLock,
                                                         Time::DurationSeconds timeout = Time::kInfinity)
            requires (TRAITS::kSupportSharedLocks and TRAITS::kSupportsTimedLocks);
        nonvirtual bool UpgradeLockNonAtomicallyQuietly (ReadLock*                                                      lockBeingUpgraded,
                                                         const function<bool (WriteLock&&, bool interveningWriteLock)>& doWithWriteLock,
                                                         Time::DurationSeconds timeout = Time::kInfinity)
            requires (TRAITS::kSupportSharedLocks and TRAITS::kSupportsTimedLocks);
        ;

    public:
        /**
         *  \brief Same as UpgradeLockNonAtomicallyQuietly, but throws on failure (either timeout or if argument function returns false)
         * 
         *  \note - the 'ReadLock' must be shared_locked coming in, and will be identically shared_locked on return.
         *
         *  \note - throws on timeout OR if interveningWriteLock and doWithWriteLock/1 passed, or if doWithWriteLock returns false
         *
         *  \note - This does NOT require the mutex be recursive  - just supporting both lock_shared and lock ()
         *
         *  \note - the timeout refers ONLY the acquiring the upgrade - not the time it takes to re-acquire the shared lock or perform
         *          the argument operation
         *
         *  \par Example Usage
         *      \code
         *          Execution::RWSynchronized<Status_> fStatus_;
         *          auto lockedStatus = fStatus_.cget ();
         *          // do a bunch of code that only needs read access
         *          if (some rare event) {
         *              // This COULD fail/throw only if called from intervening lock
         *              fStatus_.UpgradeLockNonAtomically ([=](auto&& writeLock) {
         *                  writeLock.rwref ().fCompletedScans.Add (scan);
         *              });
         *          }
         *      \endcode
         */
        nonvirtual void UpgradeLockNonAtomically (ReadLock* lockBeingUpgraded, const function<void (WriteLock&&)>& doWithWriteLock,
                                                  Time::DurationSeconds timeout = Time::kInfinity)
            requires (TRAITS::kSupportSharedLocks and TRAITS::kSupportsTimedLocks);
        nonvirtual void UpgradeLockNonAtomically (ReadLock* lockBeingUpgraded, const function<bool (WriteLock&&, bool interveningWriteLock)>& doWithWriteLock,
                                                  Time::DurationSeconds timeout = Time::kInfinity)
            requires (TRAITS::kSupportSharedLocks and TRAITS::kSupportsTimedLocks);
        ;

    private:
        nonvirtual void NoteLockStateChanged_ (const wchar_t* m) const noexcept;

    private:
        // with waiting traits, wakes each WriteLock waiting (WriteLock::Wait) to check its condition again; called
        // still holding the lock, at the end of each change - after it, another thread may destroy this Synchronized
        nonvirtual void NotifyWaiters_ () const noexcept;

    private:
        using ReadLockType_ = typename TRAITS::ReadLockType;

    private:
        using WriteLockType_ = typename TRAITS::WriteLockType;

    private:
        static_assert (not Private_::IWaitableTraits_<TRAITS> or not TRAITS::kIsRecursiveLockMutex,
                       "a wait releases the mutex once, so a recursive mutex held twice would stay locked, and the wait never end");

    private:
        T                 fProtectedValue_;
        mutable MutexType fMutex_;
        /*
         *  note: we don't need to use atomic/or extra lock for updating this because
         *  its ONLY INCREMENETED and EXAMINED when fMutex_ is owned.
         */
        mutable unsigned int fWriteLockCount_{0};
        // with waiting traits, what a WriteLock waits on, with a lock on fMutex_ (it holds no mutex of its own), and how many
        // threads wait - else empty
        Stroika_ATTRIBUTE_NO_UNIQUE_ADDRESS_VCFORCE mutable typename Private_::WaitingOf_<TRAITS>::type fWaiting_;
    };

    /**
     *  \brief A read lock on a Synchronized - what cget () returns - holding the lock as long as it exists, and giving read access
     *         to the value
     *
     *      \code
     *          Synchronized<Config>::ReadLock lockedConfig{fConfig_};      // the same as: auto lockedConfig = fConfig_.cget ();
     *          use (lockedConfig->fName, lockedConfig->fSize);             // both read under the one lock
     *      \endcode
     *
     *  Several threads can each hold a ReadLock at the same time, if the Synchronized's mutex supports shared locks (@see
     *  RWSynchronized<>).
     *
     *  \note Before Stroika v3.0d26 it was named ReadableReference (still a deprecated alias).
     */
    template <typename T, typename TRAITS>
    class Synchronized<T, TRAITS>::ReadLock : public conditional_t<TRAITS::kDbgTraceLockUnlockIfNameSet, Private_::DbgTraceNameObj_, Common::Empty> {
    protected:
        /**
         *  If specified, either subclass, or external lock used for lifetime of this object. So this class
         *  just provides access, but doesn't actually do a lock.
         */
        enum class _ExternallyLocked {
            _eExternallyLocked
        };

    protected:
        /**
         *  Can construct ReadLock with nullptr_t mutex, in which case its the subclasses responsibility to manage locking
         *
         *  \pre t != nullptr, and this class holds onto that pointer.
         */
        ReadLock (const Synchronized* s);
        ReadLock (const Synchronized* s, _ExternallyLocked);
        ReadLock (const Synchronized* s, ReadLockType_&& readLock);

    public:
        /**
         *  \brief Lock s for reading - the same as s.cget (), but with the lock's type written out: Synchronized<T>::ReadLock lk{s};
         */
        explicit ReadLock (const Synchronized& s);

    public:
        ReadLock (const ReadLock& src) = delete; // must move because both src and dest cannot have the unique lock

    public:
        ReadLock (ReadLock&& src);

    public:
        nonvirtual const ReadLock& operator= (const ReadLock& rhs) = delete;

    public:
        ~ReadLock ();

    public:
        /**
         *  \note   Considered losing operator-> here as possibly confusing (e.g. when mixed with Synchronized<optional<xxx>>>).
         *          But you don't need to use it, and this really does act as a smart pointer so it should most often just be
         *          more clear.
         */
        nonvirtual const T* operator->() const;

    public:
        /**
         */
        nonvirtual const T& cref () const;

    public:
        /**
         *  \brief  alias for cref () - but allows often simpler short-hand. Use explicit .cref () if you run into ambiguities.
         *
         *  \note   OK to return const reference here because we own a lock anyhow
         */
        nonvirtual operator const T&() const;

    public:
        /**
         *  \brief  more or less identical to cref () - except return value is value, not reference.
         */
        nonvirtual T load () const;

    protected:
        const T* fT;

    protected:
        nonvirtual void _NoteLockStateChanged (const wchar_t* m) const;

    private:
        ReadLockType_ fSharedLock_{}; // MAYBE unused if actual readlock held elsewhere, like in subclass

    private:
        friend class Synchronized;
    };

    /**
     *  \brief A write lock on a Synchronized - what rwget () returns - holding the lock as long as it exists, and giving read and
     *         write access to the value
     *
     *      \code
     *          Synchronized<Config>::WriteLock lockedConfig{fConfig_};     // the same as: auto lockedConfig = fConfig_.rwget ();
     *          if (lockedConfig->fSize == 0) {
     *              lockedConfig->fSize = kDefaultSize;
     *          }
     *      \endcode
     *
     *  With waiting traits (@see WaitableSynchronized), a WriteLock can also wait - releasing the lock - till the value is ready
     *  (Wait).
     *
     *  \note Before Stroika v3.0d26 it was named WritableReference (still a deprecated alias).
     */
    template <typename T, typename TRAITS>
    class Synchronized<T, TRAITS>::WriteLock : public Synchronized<T, TRAITS>::ReadLock {
    private:
        using inherited = typename Synchronized<T, TRAITS>::ReadLock;

    protected:
        /**
         */
        WriteLock (Synchronized* s);
        WriteLock (Synchronized* s, WriteLockType_&& writeLock);
        WriteLock (Synchronized* s, Time::DurationSeconds timeout);
        WriteLock (const WriteLock& src) = delete; // must move because both src and dest cannot have the unique lock

    public:
        /**
         *  \brief Lock s for writing - the same as s.rwget (), but with the lock's type written out: Synchronized<T>::WriteLock lk{s};
         */
        explicit WriteLock (Synchronized& s);

    public:
        WriteLock (WriteLock&& src);
        nonvirtual WriteLock&       operator= (const WriteLock& rhs) = delete;
        nonvirtual const WriteLock& operator= (T rhs);

    public:
        /**
         *  Ends the lock - and, as the end of every write lock does, wakes any WriteLock waiting (Wait) for the value to change, to
         *  check its condition again. So no change can be made without waking the waiters. (Only a Synchronized with waiting
         *  traits can have waiters: @see WaitableSynchronized.)
         */
        ~WriteLock ();

    public:
        /**
         *  \brief Wait till readyToWake (the value) is true - releasing this lock while waiting - and return holding it again
         *
         *  Only with waiting traits (@see WaitableSynchronized). The lock is released while waiting, and held again each time
         *  readyToWake is checked - so it reads the value under the lock - and when this returns: the value is then as readyToWake
         *  last saw it, till this lock ends. Another thread's WriteLock wakes this, as that lock ends, to check again.
         *
         *  The overload taking a timeout throws a timeout exception if readyToWake is still false once the timeout has passed.
         *
         *  \note ***Cancellation Point***: a thread abort ends the wait, throwing Thread::AbortException. For code that must not throw
         *        - a destructor, a noexcept function - use WaitUninterruptibly.
         *
         *  \par Example Usage
         *      \code
         *          WaitableSynchronized<State_>::WriteLock lk{fState_};
         *          lk.Wait ([] (const State_& s) { return s.fStopping or not s.fJobs.empty (); });
         *          Assert (lk->fStopping or not lk->fJobs.empty ());    // Wait returns holding the lock, its condition true
         *      \endcode
         */
        template <predicate<const T&> PREDICATE>
        nonvirtual void Wait (PREDICATE&& readyToWake)
            requires (Private_::IWaitableTraits_<TRAITS>)
#if qCompilerAndStdLib_RequiresNotMatchInlineOutOfLineForTemplateClassBeingDefined_Buggy
        {
            (void)WaitQuietly (forward<PREDICATE> (readyToWake), Time::kInfinity);
        }
#else
        ;
#endif
        template <predicate<const T&> PREDICATE>
        nonvirtual void Wait (PREDICATE&& readyToWake, Time::DurationSeconds timeout) ///< \brief Wait, throwing a timeout if readyToWake is still false after timeout
            requires (Private_::IWaitableTraits_<TRAITS>)
#if qCompilerAndStdLib_RequiresNotMatchInlineOutOfLineForTemplateClassBeingDefined_Buggy
        {
            if (not WaitQuietly (forward<PREDICATE> (readyToWake), timeout)) [[unlikely]] {
                Execution::Private_::ThrowTimeout_ ();
            }
        }
#else
        ;
#endif

    public:
        /**
         *  \brief Wait (readyToWake, timeout), but returns false if readyToWake is still false once the timeout has passed, rather
         *         than throw
         *
         *  \note ***Cancellation Point***
         */
        template <predicate<const T&> PREDICATE>
        nonvirtual bool WaitQuietly (PREDICATE&& readyToWake, Time::DurationSeconds timeout)
            requires (Private_::IWaitableTraits_<TRAITS>)
#if qCompilerAndStdLib_RequiresNotMatchInlineOutOfLineForTemplateClassBeingDefined_Buggy
        {
            Require (fWriteLock_.owns_lock ());
            Private_::CountWaiter_ countedWhileWaiting{fSynchronized_->fWaiting_.fWaiters};
            // ConditionVariable's wait: ends on a thread abort however it is timed (the thread's stop_token), and honors
            // Thread::SuppressInterruptionInContext
            return fSynchronized_->fWaiting_.fChanged.wait_until (fWriteLock_, Time::GetTickCount () + timeout,
                                                                  [&] () { return readyToWake (this->cref ()); });
        }
#else
        ;
#endif

    public:
        /**
         *  \brief Wait (readyToWake) - but NOT a cancellation point: a thread abort does not end this wait
         *
         *  For code that must not throw - a destructor, a noexcept function - waiting for something sure to come soon (another
         *  thread finishing a callback, say). It waits however long readyToWake takes to come true, and readyToWake must not throw.
         *
         *  \note ***Not Cancellation Point***
         */
        template <predicate<const T&> PREDICATE>
        nonvirtual void WaitUninterruptibly (PREDICATE&& readyToWake) noexcept
            requires (Private_::IWaitableTraits_<TRAITS>)
#if qCompilerAndStdLib_RequiresNotMatchInlineOutOfLineForTemplateClassBeingDefined_Buggy
        {
            Require (fWriteLock_.owns_lock ());
            Private_::CountWaiter_ countedWhileWaiting{fSynchronized_->fWaiting_.fWaiters};
            // the plain condition_variable_any wait, with no stop_token: neither a thread abort nor its signal ends it
            fSynchronized_->fWaiting_.fChanged.fConditionVariable.wait (fWriteLock_, [&] () { return readyToWake (this->cref ()); });
        }
#else
        ;
#endif

    public:
        /**
         *  \note   Considered losing operator-> here as possibly confusing (e.g. when mixed with Synchronized<optional<xxx>>>).
         *          But you don't need to use it, and this really does act as a smart pointer so it should most often just be
         *          more clear.
         */
        nonvirtual T*       operator->();
        nonvirtual const T* operator->() const;

    public:
        /**
         *  Get readable and writable reference to the underlying object.
         *
         *  \note   We experimented with overloading just ref() with const and non const versions, but the trouble with this
         *          is that from the caller, its not obvious which version you are getting, and it often matters a lot, so
         *          this appeared - though less convenient - less confusing.
         *
         *          We can always add (back) a ref () - so overloaded - method.
         */
        nonvirtual T& rwref ();

    public:
        /**
         */
        nonvirtual void store (const T& v);
        nonvirtual void store (T&& v);

    private:
        WriteLockType_ fWriteLock_; // can be empty if actual lock held elsewhere (like in caller/subclass)
        // with waiting traits, the Synchronized locked - whose condition variable a Wait waits on, and this lock's end wakes
        Stroika_ATTRIBUTE_NO_UNIQUE_ADDRESS_VCFORCE conditional_t<Private_::IWaitableTraits_<TRAITS>, Synchronized*, Private_::NotWaitable_> fSynchronized_{};

    private:
        friend class Synchronized;
        friend class UpgradableLock; // its Upgrade () makes one, from the lock it holds
    };

    /**
     *  \brief A ReadLock on an UpgradableSynchronized that can become a WriteLock: other readers still lock alongside it, but no
     *         writer, nor other UpgradableLock, can lock till it ends - so its Upgrade () gives a WriteLock with no write between
     *
     *      \code
     *          UpgradableSynchronized<Cache>::UpgradableLock lk{fCache_};         // readers still get in; writers, other upgraders wait
     *          if (not lk->Contains (key)) {
     *              Value v = Compute (key);                                       // slow - and done once: another thread missing key waits
     *              UpgradableSynchronized<Cache>::WriteLock w = lk.Upgrade ();   // the cache just as lk read it
     *              w.rwref ().Add (key, v);
     *          }
     *      \endcode
     *
     *  Only one thread holds an UpgradableLock at a time, so two cannot deadlock upgrading at once, as two ReadLocks each waiting
     *  to become exclusive would: the second waits before it reads anything.
     *
     *  While holding one, do not wait for a thread that may need a WriteLock or UpgradableLock on the same Synchronized - the
     *  deadlock rule of any exclusive lock.
     *
     *  \note Only an UpgradableSynchronized - whose traits' MutexType can upgrade (@see SynchronizedSupport::UpgradableTraits) -
     *        can be locked so: for any other Synchronized, UpgradableLock's constructor does not compile.
     */
    template <typename T, typename TRAITS>
    class Synchronized<T, TRAITS>::UpgradableLock : public Synchronized<T, TRAITS>::ReadLock {
    private:
        using inherited = typename Synchronized<T, TRAITS>::ReadLock;

    public:
        /**
         *  \brief Lock s for reading, with the right to upgrade - waiting for any WriteLock, or other UpgradableLock, to end
         *
         *  Only for an UpgradableSynchronized (its traits' MutexType can upgrade): the requires-clause keeps it from compiling
         *  for any other - so to a concept, too (constructible_from), it is not constructible there.
         */
        explicit UpgradableLock (Synchronized& s)
            requires (Private_::IUpgradableMutex_<typename TRAITS::MutexType>);
        UpgradableLock (const UpgradableLock& src) = delete; // must move because both src and dest cannot hold the lock
        UpgradableLock (UpgradableLock&& src);

    public:
        nonvirtual UpgradableLock& operator= (const UpgradableLock& rhs) = delete;

    public:
        ~UpgradableLock ();

    public:
        /**
         *  \brief Make the lock exclusive - waiting for readers only, to end their locks - and hand it on as a WriteLock: the
         *         value just as this lock read it, as no writer could get in between
         *
         *  This UpgradableLock then holds nothing: read and write through the WriteLock.
         */
        nonvirtual WriteLock Upgrade ();

    private:
        Synchronized* fSynchronized_; // nullptr once upgraded, or moved from
    };

    /**
     */
    template <typename T, typename TRAITS, typename RHSTYPE>
    auto operator-= (Synchronized<T, TRAITS>& lhs, RHSTYPE rhs) -> decltype (lhs.rwget ()->operator-= (rhs));

    /**
     */
    template <typename T, typename TRAITS, typename RHSTYPE>
    auto operator+= (Synchronized<T, TRAITS>& lhs, RHSTYPE rhs) -> decltype (lhs.rwget ()->operator+= (rhs));

    /**
     * QuickSynchronized will always use a mutex which is quick, and not a cancellation point. It will typically be
     * implemented using a std::mutex, or a SpinLock, whichever is faster. So - don't use this where you hold
     * onto the lock for extended periods ;-).
     */
    template <typename T>
    using QuickSynchronized =
        conditional_t<kSpinLock_IsFasterThan_mutex, Synchronized<T, SynchronizedSupport::DefaultTraits<SpinLock>>, Synchronized<T, SynchronizedSupport::DefaultTraits<mutex>>>;

    /**
     *  \note - TimedSynchronized doesn't do shared_locks - just a single mutex lock (not recursive; it allows timeouts)
     *
     *  \note Before Stroika v3.0d26 its mutex was recursive (recursive_timed_mutex).
     */
    template <typename T>
    using TimedSynchronized = Synchronized<T, SynchronizedSupport::DefaultTraits<timed_mutex>>;

    /**
     *  \brief A Synchronized whose lock a thread may take again while it holds it - for an object that, holding its lock,
     *         calls code that may call back into it (where Synchronized<T> deadlocks - Debug builds assert)
     *
     *  Use it only where re-entry is intended and safe: the value consistent at every point where the lock's holder calls out.
     *  Otherwise prefer Synchronized<T>, whose mutex is not recursive, because a recursive mutex hides mistakes:
     *      o   A re-entering call runs while the outer lock's holder may be partway through a change - the value inconsistent -
     *          and nothing stops it. With Synchronized<T>, re-entry fails at once (Debug builds assert; Release deadlocks).
     *      o   A condition variable's wait releases only one level of the lock: a waiter that had re-entered sleeps still
     *          holding it, so no other thread can change the value - a hang (why WaitableSynchronized's mutex is not recursive).
     *      o   It hides lock-order mistakes - two objects locked in opposite orders - till another thread takes the other order.
     *      o   It costs a little more than a std::mutex.
     *
     *  \note Before Stroika v3.0d26, Synchronized<T>'s default mutex was recursive: what RecursiveSynchronized<T> is now.
     */
    template <typename T>
    using RecursiveSynchronized = Synchronized<T, SynchronizedSupport::DefaultTraits<recursive_mutex>>;

    /**
     *  \brief A Synchronized many threads can read at once - their ReadLocks shared - while a WriteLock keeps out all others
     *
     *  For read-mostly data, read by many threads at once, for long: a shared mutex costs more than a plain one on every lock,
     *  so it pays only where readers would otherwise wait long for each other.
     *
     *  RWSynchronized or UpgradableSynchronized? Both let readers in together. They differ in what a writer gets that decides
     *  from what it read:
     *      o   RWSynchronized: it decides under a ReadLock, and writes under a WriteLock taken after - so another writer can get
     *          in between, and it checks again under the WriteLock, deciding again if what it read changed. In return, any number
     *          of such writers decide at once. Choose it where writers just store, or can check again cheaply. (Its
     *          UpgradeLockNonAtomically suits two narrower cases - upgrading a ReadLock already held, and reading on after; or
     *          many upgraders, rarely conflicting, with costly checks: @see it.)
     *      o   UpgradableSynchronized: one decider at a time (its UpgradableLock), and nothing can change between its decision and
     *          its write (Upgrade ()) - so it never decides twice. Choose it where the decision is slow, or has side effects (I/O,
     *          a fetch, an allocation), and must not run twice - as filling a cache miss, where a second thread missing the same
     *          key waits for the first's result rather than compute it again. It costs one more mutex per object, and one more
     *          lock per write.
     *  Where reads are few, or short, neither: a Synchronized, with one WriteLock across the read-decide-write, is simpler and
     *  cheaper (@see Synchronized, "Which Synchronized").
     */
    template <typename T>
    using RWSynchronized = Synchronized<T, SynchronizedSupport::DefaultTraits<shared_timed_mutex>>;

    /**
     *  \brief An RWSynchronized whose readers can also upgrade: an UpgradableLock is a ReadLock - other readers alongside it - that
     *         becomes a WriteLock (Upgrade ()) with no write between
     *
     *      \code
     *          UpgradableSynchronized<Cache> fCache_;
     *          ...
     *          UpgradableSynchronized<Cache>::UpgradableLock lk{fCache_};    // readers still get in; writers, other upgraders wait
     *          if (not lk->Contains (key)) {
     *              Value v = Compute (key);                                  // slow - and done once: another thread missing key waits
     *              lk.Upgrade ().rwref ().Add (key, v);                      // the cache just as lk read it
     *          }
     *      \endcode
     *
     *  RWSynchronized or UpgradableSynchronized? Both let readers in together. They differ in what a writer gets that decides
     *  from what it read:
     *      o   RWSynchronized: it decides under a ReadLock, and writes under a WriteLock taken after - so another writer can get
     *          in between, and it checks again under the WriteLock, deciding again if what it read changed. In return, any number
     *          of such writers decide at once. Choose it where writers just store, or can check again cheaply. (Its
     *          UpgradeLockNonAtomically suits two narrower cases - upgrading a ReadLock already held, and reading on after; or
     *          many upgraders, rarely conflicting, with costly checks: @see it.)
     *      o   UpgradableSynchronized: one decider at a time (its UpgradableLock), and nothing can change between its decision and
     *          its write (Upgrade ()) - so it never decides twice. Choose it where the decision is slow, or has side effects (I/O,
     *          a fetch, an allocation), and must not run twice - as filling a cache miss, where a second thread missing the same
     *          key waits for the first's result rather than compute it again. It costs one more mutex per object, and one more
     *          lock per write.
     *  Where reads are few, or short, neither: a Synchronized, with one WriteLock across the read-decide-write, is simpler and
     *  cheaper (@see Synchronized, "Which Synchronized").
     */
    template <typename T>
    using UpgradableSynchronized = Synchronized<T, SynchronizedSupport::UpgradableTraits<>>;

    /**
     *  \brief A Synchronized whose WriteLock can wait - releasing the lock - till its value is ready (WriteLock::Wait)
     *
     *  Use it when threads share some data, and a thread must WAIT till a condition on that data is true - one only other
     *  threads' changes can make true. Waiting for something about the shared state, not for time, nor for I/O:
     *      o   a worker waits till there is a job (or it is told to stop); other threads add the jobs;
     *      o   IntervalTimer's Remove waits till the callback it removes is no longer running;
     *      o   a shutdown waits till no requests are outstanding.
     *
     *  The choreography:
     *      o   Changers change the data under a WriteLock, as with any Synchronized. They need not know who waits, or for what:
     *          each WriteLock's end wakes every waiter.
     *      o   Waiters lock, and Wait (condition). If the condition holds, it returns at once; else it sleeps, without the lock,
     *          till a change wakes it, and checks again. Every waiter wakes for every change, but each goes on only once its own
     *          condition holds.
     *      o   Wait returns holding the lock, so the waiter acts on the condition while it still holds - takes the job, removes
     *          the timer. Waiters go on one at a time: if the first takes the only job, the next finds its condition false
     *          again, and waits again.
     *
     *  What it guarantees: a waiter never misses the change that makes its condition true (@see the note on the condition
     *  variable discipline, below). What it does not: noticing every change. A waiter sees states, not changes - if the value
     *  goes 1, 2, 3 quickly, a waiter for 2 may wake only at 3. So wait for a condition that stays true till someone acts on it
     *  ('a job is present'), not for an event ('a job was added').
     *
     *  It is one lock for the data and the waiting, where otherwise a Synchronized would sit beside a mutex and condition
     *  variable of their own, with an order between the two locks to keep.
     *
     *  Not for: data no thread waits on (Synchronized); a wait for time alone (Sleep). For many waiters all waiting for the same
     *  thing - workers taking jobs - where each change need wake just one of them, Synchronized<T,
     *  SynchronizedSupport::WakeOneWaitableTraits<>> - after reading the RISK note on WakeOneWaitableTraits.
     *
     *  \par Example Usage
     *      \code
     *          struct State_ {
     *              Collection<Job> fJobs;
     *              bool            fStopping{false};
     *          };
     *          WaitableSynchronized<State_> fState_;
     *
     *          // a worker thread: waits - without holding the lock - till there is a job, or it is told to stop
     *          {
     *              WaitableSynchronized<State_>::WriteLock lk{fState_};
     *              lk.Wait ([] (const State_& s) { return s.fStopping or not s.fJobs.empty (); });
     *              Assert (lk->fStopping or not lk->fJobs.empty ());    // Wait returns holding the lock, its condition true
     *              ...  // still holding the lock: take a job
     *          }
     *
     *          // another thread: this lock's end wakes the worker
     *          fState_.rwget ()->fJobs.Add (job);
     *      \endcode
     *
     *  \note Why a wait starts holding the lock, and lets it go while waiting - the condition variable discipline:
     *        o   The condition reads the value, so it is checked under the lock.
     *        o   While it is false, the thread must sleep till another thread changes the value - which that thread can do only
     *            holding the lock. So the wait releases the lock, and takes it back before checking again. That period, without
     *            the lock, is the wait.
     *        o   Releasing the lock and going to sleep are one step, that nothing can come between. As two steps, another
     *            thread's change - and the wake-up its lock's end sends - could come between them: the wake-up would find no one
     *            asleep, and the waiter would then sleep on, its condition true (a 'lost wake-up').
     *        o   A wake-up says only: look again. Another thread may have changed the value back first. So Wait checks the
     *            condition each time it wakes, and returns only once it is true - still holding the lock, so the code after it
     *            acts on the condition while it still holds.
     *
     *  \note Its mutex is not recursive. So while a thread holds a ReadLock or WriteLock on it, it reads and writes through that
     *        lock - the lock's own load () and store (): the Synchronized's take a lock of their own, which would wait for the one
     *        the thread holds (a deadlock, which Debug builds assert).
     */
    template <typename T>
    using WaitableSynchronized = Synchronized<T, SynchronizedSupport::WaitableTraits<>>;

}

/*
 ********************************************************************************
 ***************************** Implementation Details ***************************
 ********************************************************************************
 */
#include "Synchronized.inl"

#endif /*_Stroika_Foundation_Execution_Synchronized_h_*/
