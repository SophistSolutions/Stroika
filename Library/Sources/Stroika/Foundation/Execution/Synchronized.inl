/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */

// Comment this in to turn on aggressive noisy DbgTrace in this module (note the extra long name since its in a header)
//#define Stroika_Foundation_Execution_Synchronized_USE_NOISY_TRACE_IN_THIS_MODULE_ 1

#include "Stroika/Foundation/Debug/Assertions.h"
#include "Stroika/Foundation/Debug/Trace.h"
#if Stroika_Foundation_Execution_Synchronized_USE_NOISY_TRACE_IN_THIS_MODULE_
#include "Stroika/Foundation/Characters/Format.h"
#endif

namespace Stroika::Foundation::Execution {
    namespace Private_ {
#if qStroika_Foundation_Debug_DefaultTracingOn
        void DbgTraceHelper_ (const wchar_t* w1, const optional<std::wstring>& w2);
#endif
    }
}

namespace Stroika::Foundation::Execution {

#if qStroika_Foundation_Debug_AssertionsChecked
    /*
     ********************************************************************************
     ********************* Private_::ReentryCheckedMutex_<MUTEX> ********************
     ********************************************************************************
     */

    template <typename MUTEX>
    inline void Private_::ReentryCheckedMutex_<MUTEX>::lock ()
    {
        Require (not HeldByThisThread_ ()); // this thread holds the lock already: locking it again would deadlock
        fMutex_.lock ();
        fHolder_.store (&tThisThread_, memory_order_relaxed);
    }
    template <typename MUTEX>
    inline bool Private_::ReentryCheckedMutex_<MUTEX>::try_lock ()
    {
        Require (not HeldByThisThread_ ()); // this thread holds the lock already
        if (fMutex_.try_lock ()) {
            fHolder_.store (&tThisThread_, memory_order_relaxed);
            return true;
        }
        return false;
    }
    template <typename MUTEX>
    template <typename DURATION>
    inline bool Private_::ReentryCheckedMutex_<MUTEX>::try_lock_for (const DURATION& timeout)
    {
        Require (not HeldByThisThread_ ()); // this thread holds the lock already: waiting for it would time out, always
        if (fMutex_.try_lock_for (timeout)) {
            fHolder_.store (&tThisThread_, memory_order_relaxed);
            return true;
        }
        return false;
    }
    template <typename MUTEX>
    template <typename TIME_POINT>
    inline bool Private_::ReentryCheckedMutex_<MUTEX>::try_lock_until (const TIME_POINT& timeoutAt)
    {
        Require (not HeldByThisThread_ ()); // this thread holds the lock already: waiting for it would time out, always
        if (fMutex_.try_lock_until (timeoutAt)) {
            fHolder_.store (&tThisThread_, memory_order_relaxed);
            return true;
        }
        return false;
    }
    template <typename MUTEX>
    inline void Private_::ReentryCheckedMutex_<MUTEX>::unlock ()
    {
        fHolder_.store (nullptr, memory_order_relaxed);
        fMutex_.unlock ();
    }
    template <typename MUTEX>
    inline bool Private_::ReentryCheckedMutex_<MUTEX>::HeldByThisThread_ () const noexcept
    {
        // relaxed is enough: only this thread ever stores its own address here, and it sees its own stores in order
        return fHolder_.load (memory_order_relaxed) == &tThisThread_;
    }
#endif

    /*
     ********************************************************************************
     **************** Private_::UpgradableSharedMutex_<SHARED_MUTEX> ****************
     ********************************************************************************
     */

    template <typename SHARED_MUTEX>
    inline void Private_::UpgradableSharedMutex_<SHARED_MUTEX>::lock ()
    {
        unique_lock upgradeLock{fUpgrade_}; // kept by the release below - or, if the exclusive lock throws, unlocked
        fShared_.lock ();
        upgradeLock.release ();
    }
    template <typename SHARED_MUTEX>
    inline bool Private_::UpgradableSharedMutex_<SHARED_MUTEX>::try_lock ()
    {
        unique_lock upgradeLock{fUpgrade_, try_to_lock};
        if (upgradeLock.owns_lock () and fShared_.try_lock ()) {
            upgradeLock.release ();
            return true;
        }
        return false;
    }
    template <typename SHARED_MUTEX>
    template <typename DURATION>
    inline bool Private_::UpgradableSharedMutex_<SHARED_MUTEX>::try_lock_for (const DURATION& timeout)
    {
#if qCompilerAndStdLib_stdlib_timed_mutex_steady_clock_tsan_Buggy
        return try_lock_until (chrono::system_clock::now () + timeout); // one deadline for both mutexes
#else
        return try_lock_until (chrono::steady_clock::now () + timeout); // one deadline for both mutexes
#endif
    }
    template <typename SHARED_MUTEX>
    template <typename TIME_POINT>
    inline bool Private_::UpgradableSharedMutex_<SHARED_MUTEX>::try_lock_until (const TIME_POINT& timeoutAt)
    {
        unique_lock upgradeLock{fUpgrade_, defer_lock};
        if (upgradeLock.try_lock_until (timeoutAt) and fShared_.try_lock_until (timeoutAt)) {
            upgradeLock.release ();
            return true;
        }
        return false;
    }
    template <typename SHARED_MUTEX>
    inline void Private_::UpgradableSharedMutex_<SHARED_MUTEX>::unlock ()
    {
        fShared_.unlock ();
        fUpgrade_.unlock ();
    }
    template <typename SHARED_MUTEX>
    inline void Private_::UpgradableSharedMutex_<SHARED_MUTEX>::lock_shared ()
    {
        fShared_.lock_shared ();
    }
    template <typename SHARED_MUTEX>
    inline bool Private_::UpgradableSharedMutex_<SHARED_MUTEX>::try_lock_shared ()
    {
        return fShared_.try_lock_shared ();
    }
    template <typename SHARED_MUTEX>
    template <typename DURATION>
    inline bool Private_::UpgradableSharedMutex_<SHARED_MUTEX>::try_lock_shared_for (const DURATION& timeout)
    {
        return fShared_.try_lock_shared_for (timeout);
    }
    template <typename SHARED_MUTEX>
    template <typename TIME_POINT>
    inline bool Private_::UpgradableSharedMutex_<SHARED_MUTEX>::try_lock_shared_until (const TIME_POINT& timeoutAt)
    {
        return fShared_.try_lock_shared_until (timeoutAt);
    }
    template <typename SHARED_MUTEX>
    inline void Private_::UpgradableSharedMutex_<SHARED_MUTEX>::unlock_shared ()
    {
        fShared_.unlock_shared ();
    }
    template <typename SHARED_MUTEX>
    inline void Private_::UpgradableSharedMutex_<SHARED_MUTEX>::lock_upgrade ()
    {
        unique_lock upgradeLock{fUpgrade_}; // kept by the release below - or, if the shared lock throws, unlocked
        fShared_.lock_shared ();
        upgradeLock.release ();
    }
    template <typename SHARED_MUTEX>
    inline void Private_::UpgradableSharedMutex_<SHARED_MUTEX>::unlock_upgrade ()
    {
        fShared_.unlock_shared ();
        fUpgrade_.unlock ();
    }
    template <typename SHARED_MUTEX>
    inline void Private_::UpgradableSharedMutex_<SHARED_MUTEX>::unlock_upgrade_and_lock ()
    {
        unique_lock upgradeLock{fUpgrade_, adopt_lock}; // kept by the release below - or, if the exclusive lock throws, unlocked
        fShared_.unlock_shared ();
        fShared_.lock (); // waits for the readers to end: no writer can take it meanwhile, as none holds fUpgrade_
        upgradeLock.release ();
    }

#if qStroika_Foundation_Debug_AssertionsChecked
    /*
     ********************************************************************************
     ************* Private_::ReentryCheckedSharedMutex_<SHARED_MUTEX> ***************
     ********************************************************************************
     */

    template <typename SHARED_MUTEX>
    inline void Private_::ReentryCheckedSharedMutex_<SHARED_MUTEX>::lock ()
    {
        Require (not HeldByThisThread_ ()); // this thread holds the lock already, in some mode: locking it again is undefined behavior
        fMutex_.lock ();
        NoteLocked_ ();
    }
    template <typename SHARED_MUTEX>
    inline bool Private_::ReentryCheckedSharedMutex_<SHARED_MUTEX>::try_lock ()
    {
        Require (not HeldByThisThread_ ()); // this thread holds the lock already, in some mode
        if (fMutex_.try_lock ()) {
            NoteLocked_ ();
            return true;
        }
        return false;
    }
    template <typename SHARED_MUTEX>
    template <typename DURATION>
    inline bool Private_::ReentryCheckedSharedMutex_<SHARED_MUTEX>::try_lock_for (const DURATION& timeout)
    {
        Require (not HeldByThisThread_ ()); // this thread holds the lock already, in some mode
        if (fMutex_.try_lock_for (timeout)) {
            NoteLocked_ ();
            return true;
        }
        return false;
    }
    template <typename SHARED_MUTEX>
    template <typename TIME_POINT>
    inline bool Private_::ReentryCheckedSharedMutex_<SHARED_MUTEX>::try_lock_until (const TIME_POINT& timeoutAt)
    {
        Require (not HeldByThisThread_ ()); // this thread holds the lock already, in some mode
        if (fMutex_.try_lock_until (timeoutAt)) {
            NoteLocked_ ();
            return true;
        }
        return false;
    }
    template <typename SHARED_MUTEX>
    inline void Private_::ReentryCheckedSharedMutex_<SHARED_MUTEX>::unlock ()
    {
        NoteUnlocked_ ();
        fMutex_.unlock ();
    }
    template <typename SHARED_MUTEX>
    inline void Private_::ReentryCheckedSharedMutex_<SHARED_MUTEX>::lock_shared ()
    {
        Require (not HeldByThisThread_ ()); // this thread holds the lock already, in some mode: even a second read lock is undefined behavior
        fMutex_.lock_shared ();
        NoteLocked_ ();
    }
    template <typename SHARED_MUTEX>
    inline bool Private_::ReentryCheckedSharedMutex_<SHARED_MUTEX>::try_lock_shared ()
    {
        Require (not HeldByThisThread_ ()); // this thread holds the lock already, in some mode
        if (fMutex_.try_lock_shared ()) {
            NoteLocked_ ();
            return true;
        }
        return false;
    }
    template <typename SHARED_MUTEX>
    template <typename DURATION>
    inline bool Private_::ReentryCheckedSharedMutex_<SHARED_MUTEX>::try_lock_shared_for (const DURATION& timeout)
    {
        Require (not HeldByThisThread_ ()); // this thread holds the lock already, in some mode
        if (fMutex_.try_lock_shared_for (timeout)) {
            NoteLocked_ ();
            return true;
        }
        return false;
    }
    template <typename SHARED_MUTEX>
    template <typename TIME_POINT>
    inline bool Private_::ReentryCheckedSharedMutex_<SHARED_MUTEX>::try_lock_shared_until (const TIME_POINT& timeoutAt)
    {
        Require (not HeldByThisThread_ ()); // this thread holds the lock already, in some mode
        if (fMutex_.try_lock_shared_until (timeoutAt)) {
            NoteLocked_ ();
            return true;
        }
        return false;
    }
    template <typename SHARED_MUTEX>
    inline void Private_::ReentryCheckedSharedMutex_<SHARED_MUTEX>::unlock_shared ()
    {
        NoteUnlocked_ ();
        fMutex_.unlock_shared ();
    }
    template <typename SHARED_MUTEX>
    inline void Private_::ReentryCheckedSharedMutex_<SHARED_MUTEX>::lock_upgrade ()
        requires (IUpgradableMutex_<SHARED_MUTEX>)
    {
        Require (not HeldByThisThread_ ()); // this thread holds the lock already, in some mode
        fMutex_.lock_upgrade ();
        NoteLocked_ ();
    }
    template <typename SHARED_MUTEX>
    inline void Private_::ReentryCheckedSharedMutex_<SHARED_MUTEX>::unlock_upgrade ()
        requires (IUpgradableMutex_<SHARED_MUTEX>)
    {
        NoteUnlocked_ ();
        fMutex_.unlock_upgrade ();
    }
    template <typename SHARED_MUTEX>
    inline void Private_::ReentryCheckedSharedMutex_<SHARED_MUTEX>::unlock_upgrade_and_lock ()
        requires (IUpgradableMutex_<SHARED_MUTEX>)
    {
        fMutex_.unlock_upgrade_and_lock (); // still held by this thread - now exclusively
    }
    template <typename SHARED_MUTEX>
    inline bool Private_::ReentryCheckedSharedMutex_<SHARED_MUTEX>::HeldByThisThread_ () const noexcept
    {
        for (unsigned i = 0; i < tNSharedMutexesHeld_; ++i) {
            if (tSharedMutexesHeld_[i] == this) {
                return true;
            }
        }
        return false;
    }
    template <typename SHARED_MUTEX>
    inline void Private_::ReentryCheckedSharedMutex_<SHARED_MUTEX>::NoteLocked_ () noexcept
    {
        if (tNSharedMutexesHeld_ < kSharedMutexesHeldMax_) {
            tSharedMutexesHeld_[tNSharedMutexesHeld_++] = this;
        }
    }
    template <typename SHARED_MUTEX>
    inline void Private_::ReentryCheckedSharedMutex_<SHARED_MUTEX>::NoteUnlocked_ () noexcept
    {
        for (unsigned i = 0; i < tNSharedMutexesHeld_; ++i) {
            if (tSharedMutexesHeld_[i] == this) {
                tSharedMutexesHeld_[i] = tSharedMutexesHeld_[--tNSharedMutexesHeld_]; // the last in its place: order does not matter
                return;
            }
        }
    }
#endif

    /*
     ********************************************************************************
     **************************** Synchronized<T, TRAITS> ***************************
     ********************************************************************************
     */

    template <typename T, typename TRAITS>
    template <typename... ARGUMENT_TYPES>
    constexpr Synchronized<T, TRAITS>::Synchronized (ARGUMENT_TYPES&&... args)
        requires (constructible_from<T, ARGUMENT_TYPES...> and not Private_::ISoleArgumentIs_<Synchronized, ARGUMENT_TYPES...>)
        : fProtectedValue_ (forward<ARGUMENT_TYPES> (args)...) // use () not {} so works with T with explicit CTOR (empirically has trouble - not sure why)
    {
    }
    template <typename T, typename TRAITS>
    inline Synchronized<T, TRAITS>::Synchronized (const Synchronized& src)
        : fProtectedValue_{src.cget ().load ()}
    {
    }
    template <typename T, typename TRAITS>
    inline auto Synchronized<T, TRAITS>::operator= (const Synchronized& rhs) -> Synchronized&
    {
        if (&rhs != this) [[likely]] {
            auto                        value = rhs.cget ().load (); // load outside the lock to avoid possible deadlock
            [[maybe_unused]] lock_guard critSec{fMutex_};
            [[maybe_unused]] auto&&     cleanup = Execution::Finally ([this] () noexcept { NoteLockStateChanged_ (L"Unlocked"); });
            NoteLockStateChanged_ (L"Locked");
            ++fWriteLockCount_;
            fProtectedValue_ = value;
            NotifyWaiters_ ();
        }
        return *this;
    }
    template <typename T, typename TRAITS>
    inline auto Synchronized<T, TRAITS>::operator= (T&& rhs) -> Synchronized&
    {
        [[maybe_unused]] lock_guard critSec{fMutex_};
        [[maybe_unused]] auto&&     cleanup = Execution::Finally ([this] () noexcept { NoteLockStateChanged_ (L"Unlocked"); });
        NoteLockStateChanged_ (L"Locked");
        fProtectedValue_ = move (rhs);
        ++fWriteLockCount_;
        NotifyWaiters_ ();
        return *this;
    }
    template <typename T, typename TRAITS>
    inline auto Synchronized<T, TRAITS>::operator= (const T& rhs) -> Synchronized&
    {
        [[maybe_unused]] lock_guard critSec{fMutex_};
        [[maybe_unused]] auto&&     cleanup = Execution::Finally ([this] () noexcept { NoteLockStateChanged_ (L"Unlocked"); });
        NoteLockStateChanged_ (L"Locked");
        fProtectedValue_ = rhs;
        ++fWriteLockCount_;
        NotifyWaiters_ ();
        return *this;
    }
    template <typename T, typename TRAITS>
    inline T Synchronized<T, TRAITS>::load () const
    {
        ReadLockType_ fromCritSec{fMutex_};
        return fProtectedValue_;
    }
    template <typename T, typename TRAITS>
    inline T Synchronized<T, TRAITS>::load (const chrono::duration<double>& tryFor) const
        requires (TRAITS::kSupportsTimedLocks)
    {
        ReadLockType_ critSec{fMutex_, tryFor};
        if (not critSec) [[unlikely]] {
            Private_::ThrowTimeout_ ();
        }
        return fProtectedValue_;
    }
    template <typename T, typename TRAITS>
    inline void Synchronized<T, TRAITS>::store (const T& v)
    {
        [[maybe_unused]] lock_guard critSec{fMutex_};
        [[maybe_unused]] auto&&     cleanup = Execution::Finally ([this] () noexcept { NoteLockStateChanged_ (L"Unlocked"); });
        NoteLockStateChanged_ (L"Locked");
        ++fWriteLockCount_;
        fProtectedValue_ = v;
        NotifyWaiters_ ();
    }
    template <typename T, typename TRAITS>
    inline void Synchronized<T, TRAITS>::store (T&& v)
    {
        [[maybe_unused]] lock_guard critSec{fMutex_};
        [[maybe_unused]] auto&&     cleanup = Execution::Finally ([this] () noexcept { NoteLockStateChanged_ (L"Unlocked"); });
        NoteLockStateChanged_ (L"Locked");
        ++fWriteLockCount_;
        fProtectedValue_ = std::move (v);
        NotifyWaiters_ ();
    }
    template <typename T, typename TRAITS>
    inline void Synchronized<T, TRAITS>::store (const T& v, const chrono::duration<double>& tryFor)
        requires (TRAITS::kSupportsTimedLocks)
    {
        [[maybe_unused]] unique_lock critSec{fMutex_, tryFor};
        if (not critSec) [[unlikely]] {
            Private_::ThrowTimeout_ ();
        }
        [[maybe_unused]] auto&& cleanup = Execution::Finally ([this] () noexcept { NoteLockStateChanged_ (L"Unlocked"); });
        NoteLockStateChanged_ (L"Locked");
        ++fWriteLockCount_;
        fProtectedValue_ = v;
        NotifyWaiters_ ();
    }
    template <typename T, typename TRAITS>
    inline void Synchronized<T, TRAITS>::store (T&& v, const chrono::duration<double>& tryFor)
        requires (TRAITS::kSupportsTimedLocks)
    {
        [[maybe_unused]] unique_lock critSec{fMutex_, tryFor};
        if (not critSec) [[unlikely]] {
            Private_::ThrowTimeout_ ();
        }
        [[maybe_unused]] auto&& cleanup = Execution::Finally ([this] () noexcept { NoteLockStateChanged_ (L"Unlocked"); });
        NoteLockStateChanged_ (L"Locked");
        ++fWriteLockCount_;
        fProtectedValue_ = std::move (v);
        NotifyWaiters_ ();
    }
    template <typename T, typename TRAITS>
    inline auto Synchronized<T, TRAITS>::cget () const -> ReadLock
    {
        return ReadLock{this};
    }
    template <typename T, typename TRAITS>
    inline auto Synchronized<T, TRAITS>::cget (const chrono::duration<double>& tryFor) const -> ReadLock
        requires (TRAITS::kSupportsTimedLocks)
    {
        ReadLockType_ critSec{fMutex_, tryFor};
        if (not critSec) [[unlikely]] {
            Private_::ThrowTimeout_ ();
        }
        return ReadLock{this, move (critSec)};
    }
    template <typename T, typename TRAITS>
    inline auto Synchronized<T, TRAITS>::rwget () -> WriteLock
    {
        return WriteLock{this};
    }
    template <typename T, typename TRAITS>
    inline auto Synchronized<T, TRAITS>::rwget (const chrono::duration<double>& tryFor) -> WriteLock
        requires (TRAITS::kSupportsTimedLocks)
    {
        [[maybe_unused]] unique_lock critSec{fMutex_, tryFor};
        if (not critSec) [[unlikely]] {
            Private_::ThrowTimeout_ ();
        }
        return WriteLock{this, move (critSec)};
    }
    template <typename T, typename TRAITS>
    inline auto Synchronized<T, TRAITS>::cgetQuietly () const -> optional<ReadLock>
    {
        ReadLockType_ critSec{fMutex_, try_to_lock};
        if (not critSec.owns_lock ()) {
            return nullopt;
        }
        return ReadLock{this, move (critSec)};
    }
    template <typename T, typename TRAITS>
    inline auto Synchronized<T, TRAITS>::cgetQuietly (const chrono::duration<double>& tryFor) const -> optional<ReadLock>
        requires (TRAITS::kSupportsTimedLocks)
    {
        ReadLockType_ critSec{fMutex_, tryFor};
        if (not critSec.owns_lock ()) {
            return nullopt;
        }
        return ReadLock{this, move (critSec)};
    }
    template <typename T, typename TRAITS>
    inline auto Synchronized<T, TRAITS>::rwgetQuietly () -> optional<WriteLock>
    {
        WriteLockType_ critSec{fMutex_, try_to_lock};
        if (not critSec.owns_lock ()) {
            return nullopt;
        }
        return WriteLock{this, move (critSec)};
    }
    template <typename T, typename TRAITS>
    inline auto Synchronized<T, TRAITS>::rwgetQuietly (const chrono::duration<double>& tryFor) -> optional<WriteLock>
        requires (TRAITS::kSupportsTimedLocks)
    {
        WriteLockType_ critSec{fMutex_, tryFor};
        if (not critSec.owns_lock ()) {
            return nullopt;
        }
        return WriteLock{this, move (critSec)};
    }
    template <typename T, typename TRAITS>
    inline void Synchronized<T, TRAITS>::lock_shared () const
        requires (TRAITS::kIsRecursiveReadMutex and TRAITS::kSupportSharedLocks)
    {
#if Stroika_Foundation_Execution_Synchronized_USE_NOISY_TRACE_IN_THIS_MODULE_
        using namespace Characters::Literals;
        Debug::TraceContextBumper ctx{"Synchronized<T, TRAITS>::lock_shared", "&fMutex_={}"_f, static_cast<const void*> (&fMutex_)};
#endif
        fMutex_.lock_shared ();
        NoteLockStateChanged_ (L"Locked Shared");
    }
    template <typename T, typename TRAITS>
    inline void Synchronized<T, TRAITS>::unlock_shared () const
        requires (TRAITS::kIsRecursiveReadMutex and TRAITS::kSupportSharedLocks)
    {
#if Stroika_Foundation_Execution_Synchronized_USE_NOISY_TRACE_IN_THIS_MODULE_
        using namespace Characters::Literals;
        Debug::TraceContextBumper ctx{"Synchronized<T, TRAITS>::unlock_shared", "&fMutex_={}"_f, static_cast<const void*> (&fMutex_)};
#endif
        fMutex_.unlock_shared ();
        NoteLockStateChanged_ (L"Unlocked Shared");
    }
    template <typename T, typename TRAITS>
    inline void Synchronized<T, TRAITS>::lock () const
        requires (TRAITS::kIsRecursiveReadMutex)
    {
#if Stroika_Foundation_Execution_Synchronized_USE_NOISY_TRACE_IN_THIS_MODULE_
        using namespace Characters::Literals;
        Debug::TraceContextBumper ctx{"Synchronized<T, TRAITS>::lock", "&fMutex_={}"_f, static_cast<const void*> (&fMutex_)};
#endif
        fMutex_.lock ();
        NoteLockStateChanged_ (L"Locked");
        ++fWriteLockCount_;
    }
    template <typename T, typename TRAITS>
    inline bool Synchronized<T, TRAITS>::try_lock () const
        requires (TRAITS::kIsRecursiveReadMutex)
    {
#if Stroika_Foundation_Execution_Synchronized_USE_NOISY_TRACE_IN_THIS_MODULE_
        using namespace Characters::Literals;
        Debug::TraceContextBumper ctx{"Synchronized<T, TRAITS>::try_lock", "&fMutex_={}"_f, static_cast<const void*> (&fMutex_)};
#endif
        bool result = fMutex_.try_lock ();
        if (result) [[likely]] {
            NoteLockStateChanged_ (L"Locked");
            ++fWriteLockCount_;
        }
        return result;
    }
    template <typename T, typename TRAITS>
    inline bool Synchronized<T, TRAITS>::try_lock_for (const chrono::duration<double>& tryFor) const
        requires (TRAITS::kIsRecursiveReadMutex and TRAITS::kSupportsTimedLocks)
    {
#if Stroika_Foundation_Execution_Synchronized_USE_NOISY_TRACE_IN_THIS_MODULE_
        using namespace Characters::Literals;
        Debug::TraceContextBumper ctx{"Synchronized<T, TRAITS>::try_lock_for", "&fMutex_={}"_f, static_cast<const void*> (&fMutex_)};
#endif
        bool result = fMutex_.try_lock_for (tryFor);
        if (result) [[likely]] {
            NoteLockStateChanged_ (L"Locked");
            ++fWriteLockCount_;
        }
        return result;
    }
    template <typename T, typename TRAITS>
    inline void Synchronized<T, TRAITS>::unlock () const
        requires (TRAITS::kIsRecursiveReadMutex)
    {
#if Stroika_Foundation_Execution_Synchronized_USE_NOISY_TRACE_IN_THIS_MODULE_
        using namespace Characters::Literals;
        Debug::TraceContextBumper ctx{"Synchronized<T, TRAITS>::unlock", "&fMutex_={}"_f, static_cast<const void*> (&fMutex_)};
#endif
        NoteLockStateChanged_ (L"Unlocked");
        NotifyWaiters_ ();
        fMutex_.unlock ();
    }
    template <typename T, typename TRAITS>
    inline bool Synchronized<T, TRAITS>::UpgradeLockNonAtomicallyQuietly ([[maybe_unused]] ReadLock* lockBeingUpgraded,
                                                                          const function<void (WriteLock&&)>& doWithWriteLock, Time::DurationSeconds timeout)
        requires (TRAITS::kSupportSharedLocks and TRAITS::kSupportsTimedLocks)
    {
        return UpgradeLockNonAtomicallyQuietly (
            lockBeingUpgraded,
            [&] (WriteLock&& wRef, [[maybe_unused]] bool interveningWriteLock) {
                if (interveningWriteLock) [[unlikely]] {
#if Stroika_Foundation_Execution_Synchronized_USE_NOISY_TRACE_IN_THIS_MODULE_
                    using namespace Characters::Literals;
                    DbgTrace ("in UpgradeLockNonAtomicallyQuietly - turning interveningWriteLock into fake timeout"_f);
#endif
                    return false;
                }
                else {
                    doWithWriteLock (std::move (wRef));
                    return true;
                }
            },
            timeout);
    }
    template <typename T, typename TRAITS>
    bool Synchronized<T, TRAITS>::UpgradeLockNonAtomicallyQuietly ([[maybe_unused]] ReadLock* lockBeingUpgraded,
                                                                   const function<bool (WriteLock&&, bool interveningWriteLock)>& doWithWriteLock,
                                                                   Time::DurationSeconds timeout)
        requires (TRAITS::kSupportSharedLocks and TRAITS::kSupportsTimedLocks)
    {
        using Time::DurationSeconds;
#if Stroika_Foundation_Execution_Synchronized_USE_NOISY_TRACE_IN_THIS_MODULE_
        using namespace Characters::Literals;
        Debug::TraceContextBumper ctx{"Synchronized<T, TRAITS>::UpgradeLockNonAtomically", "&fMutex_={}, timeout={}"_f,
                                      static_cast<const void*> (&fMutex_), timeout};
#endif
        RequireNotNull (lockBeingUpgraded);
        Require (lockBeingUpgraded->fSharedLock_.mutex () == &fMutex_);
        Require (lockBeingUpgraded->fSharedLock_.owns_lock ());
        auto writeLockCountBeforeReleasingReadLock = fWriteLockCount_;
        fMutex_.unlock_shared ();
        [[maybe_unused]] auto&&        cleanup = Execution::Finally ([this] () noexcept {
            fMutex_.lock_shared (); // this API requires (regardless of timeout) that we re-lock (shared)
            NoteLockStateChanged_ (L"in Synchronized<T, TRAITS>::UpgradeLockNonAtomicallyQuietly finally relocked shared");
        });
        typename TRAITS::WriteLockType upgradeLock{fMutex_, std::defer_lock}; // NOTE ONLY held til the end of this and doWithWriteLock
        if (timeout >= Time::DurationSeconds::max ()) {
            upgradeLock.lock (); // if wait 'infinite' use no-time-arg lock call
        }
        else {
            if (not upgradeLock.try_lock_for (timeout)) {
                return false;
            }
        }
        NoteLockStateChanged_ (L"in Synchronized<T, TRAITS>::UpgradeLockNonAtomicallyQuietly acquired Lock"); // no need to message on unlock cuz lock transfered to WriteLock that messages on unlock
        WriteLock wr                   = WriteLock{this, std::move (upgradeLock)};
        bool      interveningWriteLock = fWriteLockCount_ > 1 + writeLockCountBeforeReleasingReadLock;
        // pass 'interveningWriteLock' flag to callback so IT can decide how to handle - ignore or throw
        return doWithWriteLock (std::move (wr), interveningWriteLock);
    }
    template <typename T, typename TRAITS>
    inline void Synchronized<T, TRAITS>::UpgradeLockNonAtomically ([[maybe_unused]] ReadLock* lockBeingUpgraded,
                                                                   const function<void (WriteLock&&)>& doWithWriteLock, Time::DurationSeconds timeout)
        requires (TRAITS::kSupportSharedLocks and TRAITS::kSupportsTimedLocks)
    {
#if Stroika_Foundation_Execution_Synchronized_USE_NOISY_TRACE_IN_THIS_MODULE_
        using namespace Characters::Literals;
        Debug::TraceContextBumper ctx{"Synchronized<T, TRAITS>::UpgradeLockNonAtomically", "&fMutex_={}, timeout={}"_f,
                                      static_cast<const void*> (&fMutex_), timeout};
#endif
        if (not UpgradeLockNonAtomicallyQuietly (lockBeingUpgraded, doWithWriteLock, timeout)) [[unlikely]] {
            Execution::Private_::ThrowTimeout_ (); // @todo a bit of a defect, could be returned false not due to timeout, but do to doWithWriteLock returning false...
        }
    }
    template <typename T, typename TRAITS>
    void Synchronized<T, TRAITS>::UpgradeLockNonAtomically ([[maybe_unused]] ReadLock* lockBeingUpgraded,
                                                            const function<bool (WriteLock&&, bool interveningWriteLock)>& doWithWriteLock,
                                                            Time::DurationSeconds                                          timeout)
        requires (TRAITS::kSupportSharedLocks and TRAITS::kSupportsTimedLocks)
    {
#if Stroika_Foundation_Execution_Synchronized_USE_NOISY_TRACE_IN_THIS_MODULE_
        using namespace Characters::Literals;
        Debug::TraceContextBumper ctx{"Synchronized<T, TRAITS>::UpgradeLockNonAtomically", "&fMutex_={}, timeout={}"_f,
                                      static_cast<const void*> (&fMutex_), timeout};
#endif
        if (not UpgradeLockNonAtomicallyQuietly (lockBeingUpgraded, doWithWriteLock, timeout)) [[unlikely]] {
            Execution::Private_::ThrowTimeout_ (); // @todo a bit of a defect, could be returned false not due to timeout, but do to doWithWriteLock returning false...
        }
    }
    template <typename T, typename TRAITS>
    inline void Synchronized<T, TRAITS>::NotifyWaiters_ () const noexcept
    {
        if constexpr (Private_::IWaitableTraits_<TRAITS>) {
            // always called holding fMutex_, as fWaiters changes (@see Private_::Waiting_): with none waiting, no one to wake
            if (fWaiting_.fWaiters != 0) {
                if constexpr (Private_::kWakesOneWaiter_<TRAITS>) {
                    fWaiting_.fChanged.notify_one ();
                }
                else {
                    fWaiting_.fChanged.notify_all ();
                }
            }
        }
    }
    template <typename T, typename TRAITS>
    inline void Synchronized<T, TRAITS>::NoteLockStateChanged_ ([[maybe_unused]] const wchar_t* m) const noexcept
    {
        if constexpr (TRAITS::kDbgTraceLockUnlockIfNameSet) {
            if (this->fDbgTraceLocksName) {
#if qStroika_Foundation_Debug_DefaultTracingOn
                Private_::DbgTraceHelper_ (m, this->fDbgTraceLocksName);
#endif
            }
        }
    }

    /*
     ********************************************************************************
     ***************** Synchronized<T, TRAITS>::ReadLock *******************
     ********************************************************************************
     */

    template <typename T, typename TRAITS>
    inline Synchronized<T, TRAITS>::ReadLock::ReadLock (const Synchronized* s, _ExternallyLocked)
        : fT{(RequireExpression (s != nullptr), &s->fProtectedValue_)}
    {
        RequireNotNull (s);
#if Stroika_Foundation_Execution_Synchronized_USE_NOISY_TRACE_IN_THIS_MODULE_
        using namespace Characters::Literals;
        DbgTrace ("ReadLock::CTOR -- locks (_eExternallyLocked)"_f);
#endif
        if constexpr (TRAITS::kDbgTraceLockUnlockIfNameSet) {
            this->fDbgTraceLocksName = s->fDbgTraceLocksName;
        }
    }
    template <typename T, typename TRAITS>
    inline Synchronized<T, TRAITS>::ReadLock::ReadLock (const Synchronized* s, ReadLockType_&& readLock)
        : fT{(RequireExpression (s != nullptr), &s->fProtectedValue_)}
        , fSharedLock_{move (readLock)}
    {
        RequireNotNull (s);
#if Stroika_Foundation_Execution_Synchronized_USE_NOISY_TRACE_IN_THIS_MODULE_
        using namespace Characters::Literals;
        DbgTrace ("ReadLock::CTOR -- locks (readLock)"_f);
#endif
        if constexpr (TRAITS::kDbgTraceLockUnlockIfNameSet) {
            this->fDbgTraceLocksName = s->fDbgTraceLocksName;
        }
    }
    template <typename T, typename TRAITS>
    inline Synchronized<T, TRAITS>::ReadLock::ReadLock (const Synchronized* s)
        : fT{(RequireExpression (s != nullptr), &s->fProtectedValue_)}
        , fSharedLock_{(RequireExpression (s != nullptr), s->fMutex_)}
    {
        RequireNotNull (fT);
#if Stroika_Foundation_Execution_Synchronized_USE_NOISY_TRACE_IN_THIS_MODULE_
        using namespace Characters::Literals;
        DbgTrace ("ReadLock::CTOR -- locks (fSharedLock_ with mutex_={})"_f, static_cast<const void*> (&s->fMutex_));
#endif
        if constexpr (TRAITS::kDbgTraceLockUnlockIfNameSet) {
            this->fDbgTraceLocksName = s->fDbgTraceLocksName;
        }
        _NoteLockStateChanged (L"ReadLock Locked");
    }
    template <typename T, typename TRAITS>
    inline Synchronized<T, TRAITS>::ReadLock::ReadLock (const Synchronized& s)
        : ReadLock{&s}
    {
    }
    template <typename T, typename TRAITS>
    inline Synchronized<T, TRAITS>::ReadLock::ReadLock (ReadLock&& src)
        : fT{src.fT} // its a pointer so move same as copy
        , fSharedLock_{std::move (src.fSharedLock_)}
    {
        if constexpr (TRAITS::kDbgTraceLockUnlockIfNameSet) {
            this->fDbgTraceLocksName = move (src.fDbgTraceLocksName);
        }
        _NoteLockStateChanged (L"ReadLock move-Locked");
        if constexpr (qStroika_Foundation_Debug_AssertionsChecked) {
            src.fT = nullptr;
        }
        //src.fSharedLock_ = nullptr;
    }
    template <typename T, typename TRAITS>
    inline Synchronized<T, TRAITS>::ReadLock::~ReadLock ()
    {
#if Stroika_Foundation_Execution_Synchronized_USE_NOISY_TRACE_IN_THIS_MODULE_
        using namespace Characters::Literals;
        DbgTrace ("ReadLock::DTOR -- locks (fSharedLock_ mutex_={})"_f, static_cast<const void*> (fSharedLock_.mutex ()));
#endif
        if (fSharedLock_.owns_lock ()) {
            _NoteLockStateChanged (L"ReadLock Unlocked");
        }
    }
    template <typename T, typename TRAITS>
    inline const T* Synchronized<T, TRAITS>::ReadLock::operator->() const
    {
        EnsureNotNull (fT);
        return fT;
    }
    template <typename T, typename TRAITS>
    inline const T& Synchronized<T, TRAITS>::ReadLock::cref () const
    {
        EnsureNotNull (fT);
        return *fT;
    }
    template <typename T, typename TRAITS>
    inline Synchronized<T, TRAITS>::ReadLock::operator const T&() const
    {
        EnsureNotNull (fT);
        return *fT;
    }
    template <typename T, typename TRAITS>
    inline T Synchronized<T, TRAITS>::ReadLock::load () const
    {
        EnsureNotNull (fT);
        return *fT;
    }
    template <typename T, typename TRAITS>
    inline void Synchronized<T, TRAITS>::ReadLock::_NoteLockStateChanged ([[maybe_unused]] const wchar_t* m) const
    {
        if constexpr (TRAITS::kDbgTraceLockUnlockIfNameSet) {
            if (this->fDbgTraceLocksName) {
#if qStroika_Foundation_Debug_DefaultTracingOn
                Private_::DbgTraceHelper_ (m, this->fDbgTraceLocksName);
#endif
            }
        }
    }

    /*
     ********************************************************************************
     *************** Synchronized<T, TRAITS>::WriteLock *********************
     ********************************************************************************
     */

    template <typename T, typename TRAITS>
    inline Synchronized<T, TRAITS>::WriteLock::WriteLock (Synchronized* s)
        : ReadLock{s, ReadLock::_ExternallyLocked::_eExternallyLocked}
        , fWriteLock_{s->fMutex_}
    {
        RequireNotNull (s);
        if constexpr (Private_::IWaitableTraits_<TRAITS>) {
            fSynchronized_ = s;
        }
        this->_NoteLockStateChanged (L"WriteLock Locked");
        ++s->fWriteLockCount_;
    }
    template <typename T, typename TRAITS>
    inline Synchronized<T, TRAITS>::WriteLock::WriteLock (Synchronized* s, WriteLockType_&& writeLock)
        : ReadLock{s, ReadLock::_ExternallyLocked::_eExternallyLocked}
        , fWriteLock_{std::move (writeLock)}
    {
        RequireNotNull (s);
        if constexpr (Private_::IWaitableTraits_<TRAITS>) {
            fSynchronized_ = s;
        }
        this->_NoteLockStateChanged (L"WriteLock move-Locked");
        ++s->fWriteLockCount_; // update lock count cuz though not a new lock, new to WriteLock
                               // and just used outside construct of WriteLock to control how lock acquired
    }
    template <typename T, typename TRAITS>
    inline Synchronized<T, TRAITS>::WriteLock::WriteLock (Synchronized* s, Time::DurationSeconds timeout)
        : ReadLock{s, ReadLock::_ExternallyLocked::_eExternallyLocked}
        , fWriteLock_{s->fMutex_, timeout}
    {
        RequireNotNull (s);
        if (not fWriteLock_.owns_lock ()) [[unlikely]] {
            Execution::Private_::ThrowTimeout_ ();
        }
        if constexpr (Private_::IWaitableTraits_<TRAITS>) {
            fSynchronized_ = s;
        }
        this->_NoteLockStateChanged (L"WriteLock Locked");
        ++s->fWriteLockCount_;
    }
    template <typename T, typename TRAITS>
    inline Synchronized<T, TRAITS>::WriteLock::WriteLock (WriteLock&& src)
        : ReadLock{std::move (src)}
        , fWriteLock_{std::move (src.fWriteLock_)}
        , fSynchronized_{src.fSynchronized_}
    {
        // no change to writelock count cuz not a new lock - just moved
        this->_NoteLockStateChanged (L"WriteLock move-Locked");
    }
    template <typename T, typename TRAITS>
    inline Synchronized<T, TRAITS>::WriteLock::WriteLock (Synchronized& s)
        : WriteLock{&s}
    {
    }
    template <typename T, typename TRAITS>
    inline Synchronized<T, TRAITS>::WriteLock::~WriteLock ()
    {
        if constexpr (Private_::IWaitableTraits_<TRAITS>) {
            if (fWriteLock_.owns_lock ()) { // not moved from
                fSynchronized_->NotifyWaiters_ ();
            }
        }
    }
#if not qCompilerAndStdLib_RequiresNotMatchInlineOutOfLineForTemplateClassBeingDefined_Buggy
    template <typename T, typename TRAITS>
    template <predicate<const T&> PREDICATE>
    inline void Synchronized<T, TRAITS>::WriteLock::Wait (PREDICATE&& readyToWake)
        requires (Private_::IWaitableTraits_<TRAITS>)
    {
        (void)WaitQuietly (forward<PREDICATE> (readyToWake), Time::kInfinity);
    }
    template <typename T, typename TRAITS>
    template <predicate<const T&> PREDICATE>
    inline void Synchronized<T, TRAITS>::WriteLock::Wait (PREDICATE&& readyToWake, Time::DurationSeconds timeout)
        requires (Private_::IWaitableTraits_<TRAITS>)
    {
        if (not WaitQuietly (forward<PREDICATE> (readyToWake), timeout)) [[unlikely]] {
            Execution::Private_::ThrowTimeout_ ();
        }
    }
    template <typename T, typename TRAITS>
    template <predicate<const T&> PREDICATE>
    inline bool Synchronized<T, TRAITS>::WriteLock::WaitQuietly (PREDICATE&& readyToWake, Time::DurationSeconds timeout)
        requires (Private_::IWaitableTraits_<TRAITS>)
    {
        Require (fWriteLock_.owns_lock ());
        Private_::CountWaiter_ countedWhileWaiting{fSynchronized_->fWaiting_.fWaiters};
        // ConditionVariable's wait: ends on a thread abort however it is timed (the thread's stop_token), and honors
        // Thread::SuppressInterruptionInContext
        return fSynchronized_->fWaiting_.fChanged.wait_until (fWriteLock_, Time::GetTickCount () + timeout,
                                                              [&] () { return readyToWake (this->cref ()); });
    }
    template <typename T, typename TRAITS>
    template <predicate<const T&> PREDICATE>
    inline void Synchronized<T, TRAITS>::WriteLock::WaitUninterruptibly (PREDICATE&& readyToWake) noexcept
        requires (Private_::IWaitableTraits_<TRAITS>)
    {
        Require (fWriteLock_.owns_lock ());
        Private_::CountWaiter_ countedWhileWaiting{fSynchronized_->fWaiting_.fWaiters};
        // the plain condition_variable_any wait, with no stop_token: neither a thread abort nor its signal ends it
        fSynchronized_->fWaiting_.fChanged.fConditionVariable.wait (fWriteLock_, [&] () { return readyToWake (this->cref ()); });
    }
#endif
    template <typename T, typename TRAITS>
    inline auto Synchronized<T, TRAITS>::WriteLock::operator= (T rhs) -> const WriteLock&
    {
        RequireNotNull (this->fT);
        // const_cast Safe because the only way to construct one of these is from a non-const pointer, or another WriteLock
        *const_cast<T*> (this->fT) = rhs;
        return *this;
    }
    template <typename T, typename TRAITS>
    inline T* Synchronized<T, TRAITS>::WriteLock::operator->()
    {
        // const_cast Safe because the only way to construct one of these is from a non-const pointer, or another WriteLock
        EnsureNotNull (this->fT);
        return const_cast<T*> (this->fT);
    }
    template <typename T, typename TRAITS>
    inline const T* Synchronized<T, TRAITS>::WriteLock::operator->() const
    {
        return ReadLock::operator->();
    }
    template <typename T, typename TRAITS>
    inline T& Synchronized<T, TRAITS>::WriteLock::rwref ()
    {
        // const_cast Safe because the only way to construct one of these is from a non-const pointer, or another WriteLock
        EnsureNotNull (this->fT);
        return *const_cast<T*> (this->fT);
    }
    template <typename T, typename TRAITS>
    inline void Synchronized<T, TRAITS>::WriteLock::store (const T& v)
    {
        rwref () = v;
    }
    template <typename T, typename TRAITS>
    inline void Synchronized<T, TRAITS>::WriteLock::store (T&& v)
    {
        rwref () = std::move (v);
    }

    /*
     ********************************************************************************
     ****************** Synchronized<T, TRAITS>::UpgradableLock *********************
     ********************************************************************************
     */

    template <typename T, typename TRAITS>
    inline Synchronized<T, TRAITS>::UpgradableLock::UpgradableLock (Synchronized& s)
        requires (Private_::IUpgradableMutex_<typename TRAITS::MutexType>)
        : ReadLock{&s, ReadLock::_ExternallyLocked::_eExternallyLocked}
        , fSynchronized_{&s}
    {
        s.fMutex_.lock_upgrade ();
        this->_NoteLockStateChanged (L"UpgradableLock Locked");
    }
    template <typename T, typename TRAITS>
    inline Synchronized<T, TRAITS>::UpgradableLock::UpgradableLock (UpgradableLock&& src)
        : ReadLock{std::move (src)}
        , fSynchronized_{exchange (src.fSynchronized_, nullptr)}
    {
    }
    template <typename T, typename TRAITS>
    inline Synchronized<T, TRAITS>::UpgradableLock::~UpgradableLock ()
    {
        if (fSynchronized_ != nullptr) { // not upgraded, nor moved from
            this->_NoteLockStateChanged (L"UpgradableLock Unlocked");
            fSynchronized_->fMutex_.unlock_upgrade ();
        }
    }
    template <typename T, typename TRAITS>
    auto Synchronized<T, TRAITS>::UpgradableLock::Upgrade () -> WriteLock
    {
        RequireNotNull (fSynchronized_); // not upgraded already, nor moved from
        Synchronized* s = exchange (fSynchronized_, nullptr);
        this->fT        = nullptr; // read through the WriteLock now
        s->fMutex_.unlock_upgrade_and_lock ();
        this->_NoteLockStateChanged (L"UpgradableLock Upgraded");
        return WriteLock{s, WriteLockType_{s->fMutex_, adopt_lock}};
    }

    /*
     ********************************************************************************
     ********************************** operator-= **********************************
     ********************************************************************************
     */

    template <typename T, typename TRAITS, typename RHSTYPE>
    inline auto operator-= (Synchronized<T, TRAITS>& lhs, RHSTYPE rhs) -> decltype (lhs.rwget ()->operator-= (rhs))
    {
        return lhs.rwget ()->operator-= (rhs);
    }

    /*
     ********************************************************************************
     ********************************** operator+= **********************************
     ********************************************************************************
     */

    template <typename T, typename TRAITS, typename RHSTYPE>
    inline auto operator+= (Synchronized<T, TRAITS>& lhs, RHSTYPE rhs) -> decltype (lhs.rwget ()->operator+= (rhs))
    {
        return lhs.rwget ()->operator+= (rhs);
    }

    /*
     ********************************************************************************
     ***************************** DEPRECATED BELOW *********************************
     ********************************************************************************
     */

    template <typename MUTEX = recursive_mutex>
    using Synchronized_Traits [[deprecated ("Since Stroika v3.0d26 - use SynchronizedSupport::DefaultTraits")]] =
        SynchronizedSupport::DefaultTraits<MUTEX>;
    template <typename MUTEX>
    using Tracing_Synchronized_Traits [[deprecated ("Since Stroika v3.0d26 - use SynchronizedSupport::TracingTraits")]] =
        SynchronizedSupport::TracingTraits<MUTEX>;
    template <typename T, typename TRAITS>
    inline Synchronized<T, TRAITS>::operator T () const
    {
        return load ();
    }
    template <typename T, typename TRAITS>
    inline auto Synchronized<T, TRAITS>::operator->() const -> ReadLock
    {
        return ReadLock{this};
    }
    template <typename T, typename TRAITS>
    inline bool Synchronized<T, TRAITS>::operator== (const Synchronized& rhs) const
        requires (equality_comparable<T>)
    {
        return load () == rhs.load ();
    }
    template <typename T, typename TRAITS>
    inline bool Synchronized<T, TRAITS>::operator== (const T& rhs) const
        requires (equality_comparable<T>)
    {
        return load () == rhs;
    }
    template <typename T, typename TRAITS>
    inline auto Synchronized<T, TRAITS>::operator<=> (const Synchronized& rhs) const
        requires (three_way_comparable<T>)
    {
        return load () <=> rhs.load ();
    }
    template <typename T, typename TRAITS>
    inline auto Synchronized<T, TRAITS>::operator<=> (const T& rhs) const
        requires (three_way_comparable<T>)
    {
        return load () <=> rhs;
    }
    template <typename T, typename TRAITS>
    [[deprecated ("Since Stroika v3.0d26 use load () - the operator hid the lock it took")]] inline auto
    operator^ (const Synchronized<T, TRAITS>& lhs, T rhs) -> decltype (T{} ^ T{})
    {
        return lhs.load () ^ rhs;
    }
    template <typename T, typename TRAITS>
    [[deprecated ("Since Stroika v3.0d26 use load () - the operator hid the lock it took")]] inline auto
    operator^ (T lhs, const Synchronized<T, TRAITS>& rhs) -> decltype (T{} ^ T{})
    {
        return lhs ^ rhs.load ();
    }
    template <typename T, typename TRAITS>
    [[deprecated ("Since Stroika v3.0d26 use load () - the operator hid the lock it took")]] inline auto
    operator^ (const Synchronized<T, TRAITS>& lhs, const Synchronized<T, TRAITS>& rhs) -> decltype (T{} ^ T{})
    {
        auto l = lhs.load ();
        auto r = rhs.load ();
        return l ^ r;
    }
    template <typename T, typename TRAITS>
    [[deprecated ("Since Stroika v3.0d26 use load () - the operator hid the lock it took")]] inline auto
    operator* (const Synchronized<T, TRAITS>& lhs, T rhs) -> decltype (T{} * T{})
    {
        return lhs.load () * rhs;
    }
    template <typename T, typename TRAITS>
    [[deprecated ("Since Stroika v3.0d26 use load () - the operator hid the lock it took")]] inline auto
    operator* (T lhs, const Synchronized<T, TRAITS>& rhs) -> decltype (T{} * T{})
    {
        return lhs * rhs.load ();
    }
    template <typename T, typename TRAITS>
    [[deprecated ("Since Stroika v3.0d26 use load () - the operator hid the lock it took")]] inline auto
    operator* (const Synchronized<T, TRAITS>& lhs, const Synchronized<T, TRAITS>& rhs) -> decltype (T{} * T{})
    {
        auto l = lhs.load ();
        auto r = rhs.load ();
        return l * r;
    }
    template <typename T, typename TRAITS>
    [[deprecated ("Since Stroika v3.0d26 use load () - the operator hid the lock it took")]] inline auto
    operator+ (const Synchronized<T, TRAITS>& lhs, T rhs) -> decltype (T{} + T{})
    {
        return lhs.load () + rhs;
    }
    template <typename T, typename TRAITS>
    [[deprecated ("Since Stroika v3.0d26 use load () - the operator hid the lock it took")]] inline auto
    operator+ (T lhs, const Synchronized<T, TRAITS>& rhs) -> decltype (T{} + T{})
    {
        return lhs + rhs.load ();
    }
    template <typename T, typename TRAITS>
    [[deprecated ("Since Stroika v3.0d26 use load () - the operator hid the lock it took")]] inline auto
    operator+ (const Synchronized<T, TRAITS>& lhs, const Synchronized<T, TRAITS>& rhs) -> decltype (T{} + T{})
    {
        auto l = lhs.load ();
        auto r = rhs.load ();
        return l + r;
    }
    template <typename T, typename TRAITS>
    [[deprecated ("Since Stroika v3.0d26 use load () - the operator hid the lock it took")]] inline auto
    operator- (const Synchronized<T, TRAITS>& lhs, T rhs) -> decltype (T{} - T{})
    {
        return lhs.load () + rhs;
    }
    template <typename T, typename TRAITS>
    [[deprecated ("Since Stroika v3.0d26 use load () - the operator hid the lock it took")]] inline auto
    operator- (T lhs, const Synchronized<T, TRAITS>& rhs) -> decltype (T{} - T{})
    {
        return lhs - rhs.load ();
    }
    template <typename T, typename TRAITS>
    [[deprecated ("Since Stroika v3.0d26 use load () - the operator hid the lock it took")]] inline auto
    operator- (const Synchronized<T, TRAITS>& lhs, const Synchronized<T, TRAITS>& rhs) -> decltype (T{} - T{})
    {
        auto l = lhs.load ();
        auto r = rhs.load ();
        return l - r;
    }

}
