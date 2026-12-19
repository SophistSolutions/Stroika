/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#include <atomic>

#include "Stroika/Foundation/Common/StdCompat.h"
#include "Stroika/Foundation/Execution/Synchronized.h"
#include "Stroika/Foundation/Execution/WaitableEvent.h"

namespace Stroika::Foundation::Execution {

    /*
     ********************************************************************************
     ********************************* Thread::Ptr::Rep_ ****************************
     ********************************************************************************
     */

    /**
     *  \note   \em Thread-Safety   <a href="Thread-Safety.md#Internally-Synchronized-Thread-Safety">Internally-Synchronized-Thread-Safety</a>
     */
    class Thread::Ptr::Rep_ {
    public:
        Rep_ (const function<void ()>& runnable, const optional<Configuration>& configuration);
        ~Rep_ ();

    public:
        nonvirtual IDType GetID () const;

    private:
        // same as GetStatus but using Peek so avoids some locks, and can be used in ToString() without causing that to lock stuff...
        // BEWARE calling PeekStatusForToString_ - as its values returned CAN BE STALE
        nonvirtual Status PeekStatusForToString_ () const noexcept;
        nonvirtual bool   IsDone_ () const noexcept;

    public:
        nonvirtual NativeHandleType GetNativeHandle ();

#if defined(__cpp_lib_jthread)
    public:
        nonvirtual stop_token GetStopToken () const;
#endif

    public:
        nonvirtual Characters::String ToString () const;

    public:
        nonvirtual void ApplyThreadName2OSThreadObject ();

    public:
        nonvirtual void ApplyPriority (Priority priority);

    private:
        nonvirtual void Run_ ();

    private:
        // Called - typically from ANOTHER thread (but could  be this thread). By default this does nothing,
        // and is just called by Thread::Abort (). It sets (indirectly) the thread-local-storage interrupted
        // flag for the target thread. And if called from an aborting thread, it may throw
        nonvirtual void NotifyOfInterruptionFromAnyThread_ ();

    private:
        static void ThreadMain_ (const shared_ptr<Rep_> thisThreadRep) noexcept;

    private:
#if qStroika_Platform_POSIX
        static void InterruptionSignalHandler_ (SignalID signal) noexcept;
#elif qStroika_Platform_Windows
        static void CALLBACK CalledInRepThreadAbortProc_ (ULONG_PTR lpParameter);
#endif

    private:
        function<void ()> fRunnable_;
        atomic<bool>      fAbortRequested_{false}; // regular interrupt, abort interrupt, or none
        // Before Stroika v3.0d5 - we had a  mutex to protect fThread_ object, but it caused more trouble than it solved, so removed
#if defined(__cpp_lib_jthread)
        stop_source fStopSource_;
        stop_token  fStopToken_; // initialized in Ptr::Start() before ThreadMain_ called
        jthread     fThread_;
#else
        thread fThread_;
#endif
        atomic<bool>  fStartEverInitiated_{false};
        atomic<bool>  fThreadValid_{false}; // protect a few accesses to fThread so we dont check if until assignment definitely completed
        WaitableEvent fRefCountBumpedInsideThreadMainEvent_; // see "Stroika thread-start choreography" for description of these events
        WaitableEvent fStartReadyToTransitionToRunningEvent_;
        WaitableEvent fThreadDoneAndCanJoin_;
        // What is recorded about the thread: each value set once or twice and read rarely, but from any thread (ToString
        // included) - so one small lock guards them all. Held only to copy or assign a value (a SpinLock is not recursive).
        struct Bookkeeping_ {
            wstring            fThreadName;
            exception_ptr      fSavedException;  // what the thread's function threw - but not an AbortException
            optional<Priority> fInitialPriority; // set before the thread starts, applied as it does
        };
        Synchronized<Bookkeeping_, SynchronizedSupport::DefaultTraits<SpinLock>> fBookkeeping_;
#if qStroika_Platform_Windows
        bool fThrowInterruptExceptionInsideUserAPC_{false};
#endif

#if qStroika_Platform_Windows
    private:
        // Between an AbortCancelsSynchronousIOInContext's construction and destruction fInCancellableSynchronousIO_ is true, and
        // the abort path cancels the thread's synchronous I/O. fCancelMutex_ is held by whoever is canceling, and by the
        // context as it ends, so a cancel never lands on I/O the thread starts after the context.
        mutex        fCancelMutex_;
        atomic<bool> fInCancellableSynchronousIO_{false};
#endif

    private:
        friend class Ptr;
        friend void CheckForInterruption ();
#if qStroika_Platform_Windows
        friend class AbortCancelsSynchronousIOInContext;
#endif
    };

    /*
     ********************************************************************************
     *********************************** Thread::Rep_ *******************************
     ********************************************************************************
     */

#if defined(__cpp_lib_jthread)
    inline stop_token Thread::Ptr::Rep_::GetStopToken () const
    {
        return this->fStopToken_;
    }
#endif
    inline Thread::IDType Thread::Ptr::Rep_::GetID () const
    {
        return fThread_.get_id ();
    }
    inline Thread::NativeHandleType Thread::Ptr::Rep_::GetNativeHandle ()
    {
        return fThread_.native_handle ();
    }
    inline Thread::Status Thread::Ptr::Rep_::PeekStatusForToString_ () const noexcept
    {
        if (fThreadDoneAndCanJoin_.PeekIsSet ()) {
            return Status::eCompleted;
        }
        if (fAbortRequested_) {
            return Status::eAborting;
        }
        if (fStartReadyToTransitionToRunningEvent_.PeekIsSet ()) {
            return Status::eRunning;
        }
        return Status::eNotYetRunning;
    }
    inline bool Thread::Ptr::Rep_::IsDone_ () const noexcept
    {
        return fThreadDoneAndCanJoin_.GetIsSet ();
    }

    /*
     ********************************************************************************
     ******************************** Thread::Ptr ***********************************
     ********************************************************************************
     */

    inline Thread::Ptr::Ptr (nullptr_t)
    {
    }
    inline Thread::Ptr::Ptr (const shared_ptr<Rep_>& rep)
        : fRep_{rep}
    {
    }
    inline Thread::Ptr::Ptr (const Ptr& src)
        : fRep_{src.fRep_}
    {
    }
    inline Thread::Ptr::Ptr (Ptr&& src) noexcept
        : fRep_{move (src.fRep_)}
    {
    }
    inline Thread::Ptr& Thread::Ptr::operator= (const Ptr& rhs)
    {
        Debug::AssertExternallySynchronizedChecker::ReadContext  readLock1{rhs.fThisAssertExternallySynchronized_};
        Debug::AssertExternallySynchronizedChecker::WriteContext declareContext{fThisAssertExternallySynchronized_};
        fRep_ = rhs.fRep_;
        return *this;
    }
    inline Thread::Ptr& Thread::Ptr::operator= (Ptr&& rhs) noexcept
    {
        Debug::AssertExternallySynchronizedChecker::WriteContext declareWriteContext1{rhs.fThisAssertExternallySynchronized_};
        Debug::AssertExternallySynchronizedChecker::WriteContext declareWriteContext2{fThisAssertExternallySynchronized_};
        fRep_ = move (rhs.fRep_);
        return *this;
    }
    inline Thread::IDType Thread::Ptr::GetID () const
    {
        Debug::AssertExternallySynchronizedChecker::ReadContext declareReadContext{fThisAssertExternallySynchronized_};
        if (fRep_ == nullptr) [[unlikely]] {
            return IDType{};
        }
        return fRep_->GetID ();
    }
    inline Thread::NativeHandleType Thread::Ptr::GetNativeHandle () const noexcept
    {
        Debug::AssertExternallySynchronizedChecker::ReadContext declareReadContext{fThisAssertExternallySynchronized_};
        if (fRep_ == nullptr) [[unlikely]] {
            return NativeHandleType{};
        }
        return fRep_->GetNativeHandle ();
    }
#if defined(__cpp_lib_jthread)
    inline stop_token Thread::Ptr::GetStopToken () const
    {
        Debug::AssertExternallySynchronizedChecker::ReadContext declareReadContext{fThisAssertExternallySynchronized_};
        RequireNotNull (fRep_);
        return fRep_->GetStopToken ();
    }
#endif
    inline void Thread::Ptr::reset () noexcept
    {
        Debug::AssertExternallySynchronizedChecker::WriteContext declareContext{fThisAssertExternallySynchronized_};
        fRep_ = nullptr;
    }
    inline function<void ()> Thread::Ptr::GetFunction () const
    {
        Debug::AssertExternallySynchronizedChecker::ReadContext declareReadContext{fThisAssertExternallySynchronized_};
        if (fRep_ == nullptr) [[unlikely]] {
            return nullptr;
        }
        return fRep_->fRunnable_;
    }
    inline bool Thread::Ptr::operator== (const Ptr& rhs) const
    {
        Debug::AssertExternallySynchronizedChecker::ReadContext readLock1{fThisAssertExternallySynchronized_};
        Debug::AssertExternallySynchronizedChecker::ReadContext readLock2{rhs.fThisAssertExternallySynchronized_};
        return fRep_ == rhs.fRep_;
    }
    inline bool Thread::Ptr::operator== (nullptr_t) const
    {
        Debug::AssertExternallySynchronizedChecker::ReadContext readLock1{fThisAssertExternallySynchronized_};
        return fRep_ == nullptr;
    }
    inline strong_ordering Thread::Ptr::operator<=> (const Ptr& rhs) const
    {
        Debug::AssertExternallySynchronizedChecker::ReadContext readLock1{fThisAssertExternallySynchronized_};
        Debug::AssertExternallySynchronizedChecker::ReadContext readLock2{rhs.fThisAssertExternallySynchronized_};
        return Foundation::Common::StdCompat::compare_three_way{}(fRep_, rhs.fRep_);
    }
    inline strong_ordering Thread::Ptr::operator<=> (nullptr_t) const
    {
        Debug::AssertExternallySynchronizedChecker::ReadContext readLock1{fThisAssertExternallySynchronized_};
#if qCompilerAndStdLib_stdlib_compare_three_way_present_but_Buggy
        return Foundation::Common::StdCompat::compare_three_way{}(fRep_, nullptr);
#else
        return fRep_ <=> nullptr;
#endif
    }
    inline Thread::Ptr::operator bool () const
    {
        Debug::AssertExternallySynchronizedChecker::ReadContext declareReadContext{fThisAssertExternallySynchronized_};
        return fRep_ != nullptr;
    }
#if qStroika_Platform_Windows
    inline bool Thread::Ptr::ThrowInterruptExceptionInsideUserAPC () const noexcept
    {
        Debug::AssertExternallySynchronizedChecker::ReadContext declareReadContext{fThisAssertExternallySynchronized_};
        return fRep_ == nullptr ? false : fRep_->fThrowInterruptExceptionInsideUserAPC_;
    }
    inline bool Thread::Ptr::ThrowInterruptExceptionInsideUserAPC (optional<bool> throwInterruptExceptionInsideUserAPC)
    {
        Debug::AssertExternallySynchronizedChecker::WriteContext critSec1{fThisAssertExternallySynchronized_};
        bool result = fRep_ == nullptr ? false : fRep_->fThrowInterruptExceptionInsideUserAPC_;
        if (throwInterruptExceptionInsideUserAPC) {
            RequireNotNull (fRep_);
            fRep_->fThrowInterruptExceptionInsideUserAPC_ = throwInterruptExceptionInsideUserAPC.value ();
        }
        return result;
    }
#endif
    inline Thread::Status Thread::Ptr::GetStatus () const noexcept
    {
        RequireNotNull (fRep_);
        Debug::AssertExternallySynchronizedChecker::ReadContext declareReadContext{fThisAssertExternallySynchronized_};
        if (fRep_->fThreadDoneAndCanJoin_.GetIsSet ()) {
            return Status::eCompleted;
        }
        if (fRep_->fAbortRequested_) {
            return Status::eAborting;
        }
        if (fRep_->fStartReadyToTransitionToRunningEvent_.GetIsSet ()) {
            return Status::eRunning;
        }
        return Status::eNotYetRunning;
    }
    inline bool Thread::Ptr::IsDone () const
    {
        Debug::AssertExternallySynchronizedChecker::ReadContext declareReadContext{fThisAssertExternallySynchronized_};
        RequireNotNull (fRep_);
        return fRep_->fThreadDoneAndCanJoin_.GetIsSet ();
    }
    inline void Thread::Ptr::Join (Time::DurationSeconds timeout) const
    {
        JoinUntil (timeout + Time::GetTickCount ());
    }
    inline void Thread::Ptr::JoinUntil (Time::TimePointSeconds timeoutAt) const
    {
        Debug::AssertExternallySynchronizedChecker::ReadContext declareReadContext{fThisAssertExternallySynchronized_};
        WaitForDoneUntil (timeoutAt);
        ThrowIfDoneWithException ();
    }
    inline void Thread::Ptr::WaitForDone (Time::DurationSeconds timeout) const
    {
        Debug::AssertExternallySynchronizedChecker::ReadContext declareReadContext{fThisAssertExternallySynchronized_};
        WaitForDoneUntil (timeout + Time::GetTickCount ());
    }
    inline void Thread::Ptr::AbortAndWaitForDone (Time::DurationSeconds timeout) const
    {
        Debug::AssertExternallySynchronizedChecker::ReadContext declareReadContext{fThisAssertExternallySynchronized_};
        AbortAndWaitForDoneUntil (timeout + Time::GetTickCount ());
    }

    /*
     ********************************************************************************
     ******************************** Thread::CleanupPtr ****************************
     ********************************************************************************
     */

    inline Thread::CleanupPtr::CleanupPtr (AbortFlag abortFlag, Ptr threadPtr)
        : Ptr{threadPtr}
        , fAbort_{abortFlag == AbortFlag::eAbortBeforeWaiting}
    {
    }
    inline Thread::CleanupPtr& Thread::CleanupPtr::operator= (const Ptr& rhs)
    {
        // preserve constructed with fAbort flag
        Ptr::operator= (rhs);
        return *this;
    }

    /*
     ********************************************************************************
     ************************************* Thread ***********************************
     ********************************************************************************
     */

    inline Thread::Ptr Thread::New (const function<void ()>& fun2CallOnce, const optional<Configuration>& configuration)
    {
        return New (fun2CallOnce, nullopt, configuration);
    }
    inline Thread::Ptr Thread::New (const function<void ()>& fun2CallOnce, const Characters::String& name, const optional<Configuration>& configuration)
    {
        return New (fun2CallOnce, optional<Characters::String>{name}, configuration);
    }
    inline auto Thread::New (const function<void ()>& fun2CallOnce, AutoStartFlag, const optional<Characters::String>& name,
                             const optional<Configuration>& configuration) -> Ptr
    {
        Ptr ptr = New (fun2CallOnce, name, configuration);
        ptr.Start ();
        return ptr;
    }
    inline auto Thread::New (const function<void ()>& fun2CallOnce, AutoStartFlag, const Characters::String& name,
                             const optional<Configuration>& configuration) -> Ptr
    {
        return New (fun2CallOnce, AutoStartFlag::eAutoStart, optional<Characters::String>{name}, configuration);
    }
    inline auto Thread::New (const function<void ()>& fun2CallOnce, AutoStartFlag, const optional<Configuration>& configuration) -> Ptr
    {
        return New (fun2CallOnce, AutoStartFlag::eAutoStart, nullopt, configuration);
    }
    inline void Thread::AbortAndWaitForDone (const Traversal::Iterable<Ptr>& threads, Time::DurationSeconds timeout)
    {
        AbortAndWaitForDoneUntil (threads, timeout + Time::GetTickCount ());
    }
    inline void Thread::Start (const Traversal::Iterable<Ptr>& threads)
    {
        threads.Apply ([] (const Ptr& p) { p.Start (); });
    }
    inline void Thread::WaitForDone (const Traversal::Iterable<Ptr>& threads, Time::DurationSeconds timeout)
    {
        WaitForDoneUntil (threads, timeout + Time::GetTickCount ());
    }

    /*
     ********************************************************************************
     ************************ Thread::GetCurrentThreadID ****************************
     ********************************************************************************
     */

    inline Thread::IDType Thread::GetCurrentThreadID () noexcept
    {
        return this_thread::get_id ();
    }

    /*
     ********************************************************************************
     ***************************** Thread::GetCurrent *******************************
     ********************************************************************************
     */

    inline Thread::Ptr Thread::GetCurrent ()
    {
#if qCompilerAndStdLib_thread_local_static_inline_twice_Buggy
        return Ptr{Ptr::sCurrentThreadRep_BWA_ ().lock ()};
#else
        return Ptr{Ptr::sCurrentThreadRep_.lock ()};
#endif
    }

}

namespace Stroika::Foundation::Execution::Thread {
    Common::StroikaNaming EnumNamingRule (Status);
    Common::StroikaNaming EnumNamingRule (Priority);
}

/*
 ********************************************************************************
 ******************************** DEPRECATED ************************************
 ********************************************************************************
 *
 *  Kept only so code written for older Stroika versions keeps compiling - each says what replaces it.
 */
namespace Stroika::Foundation::Execution::Thread {
    using InterruptException [[deprecated ("Since Stroika v3.0d4 - use AbortException")]] = AbortException;
}
