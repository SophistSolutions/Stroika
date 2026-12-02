/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */

#include "Stroika/Foundation/Time/Common.h"

namespace Stroika::Foundation::Execution {

    // Declared here instead of including Thread.h - so these must NOT be inline: an inline function must be defined in every
    // translation unit that uses it, and many that use these never see Thread.inl (optimized non-LTO builds then fail to link)
    namespace Thread {
        void CheckForInterruption ();
        bool IsCurrentThreadInterruptible ();
#if defined(__cpp_lib_jthread)
        optional<stop_token> GetCurrentThreadStopToken ();
#endif
    }

    /*
     ********************************************************************************
     **************** ConditionVariable<MUTEX, CONDITION_VARIABLE> ******************
     ********************************************************************************
     */

    template <typename MUTEX, typename CONDITION_VARIABLE, ConditionVariableSupport::MutexOwnership MUTEX_OWNERSHIP>
    inline void ConditionVariable<MUTEX, CONDITION_VARIABLE, MUTEX_OWNERSHIP>::release_and_notify_one (LockType& lock) noexcept
    {
        lock.unlock ();
        notify_one ();
    }
    template <typename MUTEX, typename CONDITION_VARIABLE, ConditionVariableSupport::MutexOwnership MUTEX_OWNERSHIP>
    inline void ConditionVariable<MUTEX, CONDITION_VARIABLE, MUTEX_OWNERSHIP>::release_and_notify_all (LockType& lock) noexcept
    {
        lock.unlock ();
        notify_all ();
    }
    template <typename MUTEX, typename CONDITION_VARIABLE, ConditionVariableSupport::MutexOwnership MUTEX_OWNERSHIP>
    inline void ConditionVariable<MUTEX, CONDITION_VARIABLE, MUTEX_OWNERSHIP>::notify_one () noexcept
    {
        fConditionVariable.notify_one ();
    }
    template <typename MUTEX, typename CONDITION_VARIABLE, ConditionVariableSupport::MutexOwnership MUTEX_OWNERSHIP>
    inline void ConditionVariable<MUTEX, CONDITION_VARIABLE, MUTEX_OWNERSHIP>::notify_all () noexcept
    {
        fConditionVariable.notify_all ();
    }
    template <typename MUTEX, typename CONDITION_VARIABLE, ConditionVariableSupport::MutexOwnership MUTEX_OWNERSHIP>
    cv_status ConditionVariable<MUTEX, CONDITION_VARIABLE, MUTEX_OWNERSHIP>::WaitUntil_ (LockType& lock, Time::TimePointSeconds timeoutAt)
    {
        /*
         *  NOTE: this CAN return spurrious wakeups, and just checks timeoutAt to see which cv_status to return.
         *
         *  Its stop-token branch serves only the deprecated no-predicate wait_until and wait_for (and wakes for no notify there):
         *  the PREDICATE wait_until calls this only when this thread has no stop token.
         */
        Require (lock.owns_lock ());

        Thread::CheckForInterruption ();
        if (Time::GetTickCount () > timeoutAt) [[unlikely]] {
            Ensure (lock.owns_lock ());
            return cv_status::timeout;
        }

        auto timeoutAtStopPoint = timeoutAt;

        if constexpr (kSupportsStopToken) {
            // If no predicate function is provided (to say when we are done) - use stop_requested() as the predicate
#if defined(__cpp_lib_jthread)
            if (optional<stop_token> ost = Thread::GetCurrentThreadStopToken ()) {
                if (fConditionVariable.wait_until (lock, *ost, Time::Pin2SafeSeconds (timeoutAt), [&] () { return ost->stop_requested (); }))
                    [[unlikely]] {
                    Thread::CheckForInterruption ();
                }
                return (Time::GetTickCount () < timeoutAt) ? cv_status::no_timeout : cv_status::timeout;
            }
#endif
        }

        // Not all threads are interruptible: the 'main' thread, and any thread not started by Stroika, cannot be aborted.
        // But if  kSupportsStopToken, and the current thread supports interruption, we don't get here. So just check the other case
        bool currentThreadIsInterruptible = (not kSupportsStopToken) and Thread::IsCurrentThreadInterruptible ();
        Assert (not kSupportsStopToken or not currentThreadIsInterruptible); // just cuz of tests above

        if (currentThreadIsInterruptible) {
            timeoutAtStopPoint = min (timeoutAt, Time::GetTickCount () + sConditionVariableWaitChunkTime);
        }

        Assert (lock.owns_lock ());

        // If for some reason, we cannot use the stop token (old c++, on main thread or not Stroika thread, or not using condition_variable_any)
        // fall back on basic condition variable code
        (void)fConditionVariable.wait_until (lock, Time::Pin2SafeSeconds (timeoutAtStopPoint));
        Ensure (lock.owns_lock ());

        // cannot use fConditionVariable.wait_until result because we may have fiddled its timeoutAtStopPoint
        // can be spurious wakeup, or real, no way to know
        return (Time::GetTickCount () > timeoutAt) ? cv_status::timeout : cv_status::no_timeout;
    }
    template <typename MUTEX, typename CONDITION_VARIABLE, ConditionVariableSupport::MutexOwnership MUTEX_OWNERSHIP>
    template <invocable PREDICATE>
    bool ConditionVariable<MUTEX, CONDITION_VARIABLE, MUTEX_OWNERSHIP>::wait_until (LockType& lock, Time::TimePointSeconds timeoutAt, PREDICATE&& readyToWake)
    {
        Require (lock.owns_lock ());
        Thread::CheckForInterruption ();

        // Support interruption using the c++20 stop token API, if possible (supported and we are called from a thread with a Thread object
        // whose stop_token we can access)
        if constexpr (kSupportsStopToken) {
#if defined(__cpp_lib_jthread)
            if (optional<stop_token> ost = Thread::GetCurrentThreadStopToken ()) {
                // NB: 'readyToWake' is passed as a plain lvalue here and in the re-wait below, never forwarded:
                // wait_until () takes its Predicate BY VALUE, and the re-wait sits in a loop, so forwarding would
                // move out of the caller's predicate and then keep re-reading the moved-from object.
                bool ready = fConditionVariable.wait_until (lock, *ost, Time::Pin2SafeSeconds (timeoutAt), readyToWake);
                while (ost->stop_requested () and not ready) {
                    // tricky case.
                    //
                    // We are blocking, waiting for a signaled condition. This thread has been asked to stop. But the only reason why we wouldn't throw in the CheckForInterruption is that it
                    // was suppressed by (SuppressInterruptionInContext).
                    //
                    // This function is NOT permitted to return spurious interrupts. Just readyToWake return, or timeout.
                    //
                    // If you find yourself looping here - consider if you really wanted to SuppressInterruptionInContext around this!
                    //
                    Thread::CheckForInterruption ();
                    if (Time::GetTickCount () > timeoutAt) {
                        return ready; // don't throw here - this API doesn't throw timeout...
                    }
                    // must recheck / re-wait ONLY on the condition var itself - no stop token (cuz then this instantly returns and doesn't unlock argument lock so the signaler can progress)
                    ready = fConditionVariable.wait_until (
                        lock, Time::Pin2SafeSeconds (min (timeoutAt, Time::GetTickCount () + sConditionVariableWaitChunkTime)), readyToWake);
                }
                Thread::CheckForInterruption (); // the standard returns ready even with a stop requested; an aborted thread still throws
                return ready;
            }
#endif
        }

        // if kSupportsStopToken not in use (or not in a Stroika thread so this thread not stoppable)
        while (not readyToWake ()) {
            Assert (lock.owns_lock ()); // lock owned during readyToWake call and before wait_until call
            // NB: further checks for interruption happen inside WaitUntil_ () called here...
            //
            // Another SUBTLE point. we could get here with kSupportsStopToken==false, which might be because of
            // the kind of condition_variable used, etc (many reasons). Point is - we need to be interrupted
            // in 3 cases:
            //      o   timeout
            //      o   interrupted
            //      o   readyToWake() (variable it looks at) changes, which happens spontaneously (other thread wakes us toggling lock).
            //
            //  We DONT need to tweak timeoutAt with sConditionVariableWaitChunkTime (as is done in called wait_until) because
            //  if its possible to handle the interruption case, that's done in called wait_until (possibly using sConditionVariableWaitChunkTime).
            //  if we are woken because of a toggle of lock, we'll get (apparently from point of view of called wait_until) spurious wakeup and can check
            //  again.
            //
            if (WaitUntil_ (lock, timeoutAt) == cv_status::timeout) {
                /*
                 *  Somewhat ambiguous if this should check readyToWake or just return false. Probably best to check, since the condition is met, and that's
                 *  probably more important than the timeout.
                 * 
                 *  Also - docs in https://en.cppreference.com/w/cpp/thread/condition_variable/wait_until - make it clear this is the right thing todo.
                 */
                auto result = readyToWake ();
                Ensure (lock.owns_lock ());
                Thread::CheckForInterruption ();
                return result;
            }
            // Maybe a real wakeup, or a spurious one, so just check the readyToWake() predicate again, and keep looping!
        }
        Ensure (lock.owns_lock ());
        Thread::CheckForInterruption (); // an aborted thread throws, even with readyToWake () true
        return true;
    }
    template <typename MUTEX, typename CONDITION_VARIABLE, ConditionVariableSupport::MutexOwnership MUTEX_OWNERSHIP>
    template <invocable PREDICATE>
    inline bool ConditionVariable<MUTEX, CONDITION_VARIABLE, MUTEX_OWNERSHIP>::wait_for (LockType& lock, Time::DurationSeconds timeout, PREDICATE&& readyToWake)
    {
        Require (lock.owns_lock ());
        Assert (isinf (timeout.count ()) == isinf ((timeout + Time::GetTickCount ()).time_since_epoch ().count ())); // make sure arithmatic works right with inf
        return wait_until (lock, timeout + Time::GetTickCount (), forward<PREDICATE> (readyToWake));
    }
    template <typename MUTEX, typename CONDITION_VARIABLE, ConditionVariableSupport::MutexOwnership MUTEX_OWNERSHIP>
    template <invocable FUNCTION>
    inline void ConditionVariable<MUTEX, CONDITION_VARIABLE, MUTEX_OWNERSHIP>::MutateDataNotifyAll (FUNCTION&& mutatorFunction)
        requires (MUTEX_OWNERSHIP == ConditionVariableSupport::MutexOwnership::eOwned)
    {
        // See https://en.cppreference.com/w/cpp/thread/condition_variable for why we modify the data under the lock
        // but call the notify_all() after releasing the lock - also https://stackoverflow.com/questions/35775501/c-should-condition-variable-be-notified-under-lock
        {
            QuickLockType quickLock{fMutex};
            mutatorFunction ();
        }
        fConditionVariable.notify_all ();
    }
    template <typename MUTEX, typename CONDITION_VARIABLE, ConditionVariableSupport::MutexOwnership MUTEX_OWNERSHIP>
    template <invocable FUNCTION>
    inline void ConditionVariable<MUTEX, CONDITION_VARIABLE, MUTEX_OWNERSHIP>::MutateDataNotifyOne (FUNCTION&& mutatorFunction)
        requires (MUTEX_OWNERSHIP == ConditionVariableSupport::MutexOwnership::eOwned)
    {
        // See https://en.cppreference.com/w/cpp/thread/condition_variable for why we modify the data under the lock
        // but call the notify_all() after releasing the lock - also https://stackoverflow.com/questions/35775501/c-should-condition-variable-be-notified-under-lock
        {
            QuickLockType quickLock{fMutex};
            mutatorFunction ();
        }
        fConditionVariable.notify_one ();
    }

    //////////////////////////// DEPRECATED BELOW.../////////////////////////////

    template <typename MUTEX, typename CONDITION_VARIABLE, ConditionVariableSupport::MutexOwnership MUTEX_OWNERSHIP>
    inline cv_status ConditionVariable<MUTEX, CONDITION_VARIABLE, MUTEX_OWNERSHIP>::wait_until (LockType& lock, Time::TimePointSeconds timeoutAt)
    {
        return WaitUntil_ (lock, timeoutAt);
    }
    template <typename MUTEX, typename CONDITION_VARIABLE, ConditionVariableSupport::MutexOwnership MUTEX_OWNERSHIP>
    inline cv_status ConditionVariable<MUTEX, CONDITION_VARIABLE, MUTEX_OWNERSHIP>::wait_for (LockType& lock, Time::DurationSeconds timeout)
    {
        Require (lock.owns_lock ());
        Assert (isinf (timeout.count ()) == isinf ((timeout + Time::GetTickCount ()).time_since_epoch ().count ())); // make sure arithmetic works right with inf
        return WaitUntil_ (lock, timeout + Time::GetTickCount ());
    }

}
