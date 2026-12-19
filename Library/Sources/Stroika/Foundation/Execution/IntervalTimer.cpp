/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#include "Stroika/Foundation/StroikaPreComp.h"

#include <random>

#include "Stroika/Foundation/Characters/StringBuilder.h"
#include "Stroika/Foundation/Characters/ToString.h"
#include "Stroika/Foundation/Containers/Collection.h"
#include "Stroika/Foundation/Debug/Main.h"
#include "Stroika/Foundation/Debug/Trace.h"
#include "Stroika/Foundation/Execution/Finally.h"
#include "Stroika/Foundation/Execution/Synchronized.h"
#include "Stroika/Foundation/Execution/Thread.h"
#include "Stroika/Foundation/Memory/BlockAllocated.h"
#include "Stroika/Foundation/Time/Realtime.h"

#include "IntervalTimer.h"

using namespace Stroika::Foundation;
using namespace Stroika::Foundation::Characters;
using namespace Stroika::Foundation::Containers;
using namespace Stroika::Foundation::Execution;
using namespace Stroika::Foundation::Time;

using Memory::MakeSharedPtr;

namespace {
    thread_local const void* tRunnerOf_{}; // on a timer thread, the manager (DefaultRep::Rep_) it runs timers for
}

/*
 ********************************************************************************
 *********************** IntervalTimer::RegisteredTask **************************
 ********************************************************************************
 */

Characters::String IntervalTimer::RegisteredTask::ToString () const
{
    StringBuilder sb;
    sb << "{"sv;
    sb << "id: "sv << fID;
    sb << ", callNextAt: "sv << fCallNextAt;
    sb << ", frequency: "sv << fFrequency;
    sb << ", hysteresis: "sv << fHysteresis;
    sb << "}"sv;
    return sb;
}

/*
 ********************************************************************************
 ******************** IntervalTimer::Manager::DefaultRep ************************
 ********************************************************************************
 */

struct IntervalTimer::Manager::DefaultRep ::Rep_ {
    Rep_ ()          = default;
    virtual ~Rep_ () = default;
    void AddOneShot (TimerID timer, const TimerCallback& intervalTimer, const Time::Duration& when)
    {
        Debug::TraceContextBumper ctx{"IntervalTimer::Manager: default implementation: AddOneShot"};
        fState_.rwget ()->fTasks.Add (RegisteredTask{timer, intervalTimer, Time::GetTickCount () + when}); // its end wakes the timer thread
        StartTimerThreadIfNeeded_ ();
    }
    void AddRepeating (TimerID timer, const TimerCallback& intervalTimer, const Time::Duration& repeatInterval, const optional<Time::Duration>& hysteresis)
    {
        Debug::TraceContextBumper ctx{"IntervalTimer::Manager: default implementation: AddRepeating"};
        fState_.rwget ()->fTasks.Add ({timer, intervalTimer, Time::GetTickCount () + repeatInterval, repeatInterval, hysteresis}); // its end wakes the timer thread
        StartTimerThreadIfNeeded_ ();
    }
    bool Remove (TimerID timer) noexcept
    {
        Debug::TraceContextBumper ctx{"IntervalTimer::Manager: default implementation: Remove"};
        bool                      wasThere;
        {
            StateLock_ lk{fState_};
            // not there: a one-shot already called (the timer thread removes it once its call ends), or removed already
            wasThere = lk->fTasks.RemoveIf (timer);
            // if it is running now, wait for that call to finish: once removed, it is not running, and not called again. But not
            // on the timer thread - the callback removing itself - which would wait for itself, forever.
            // Uninterruptibly - an abort of this thread does not end the wait - as Remove is noexcept: IntervalTimer::Adder's
            // destructor calls it, and an aborted wait would throw. Safe to wait through an abort: what this waits for is the rest
            // of one callback's run
            if (tRunnerOf_ != this) {
                lk.WaitUninterruptibly ([&] (const State_& s) { return s.fRunning != timer; });
            }
        } // this lock's end wakes the timer thread
        return wasThere;
    }
    RegisteredTaskCollection GetAllRegisteredTasks () const
    {
        Debug::TraceContextBumper ctx{"IntervalTimer::Manager: default implementation: GetAllRegisteredTasks"};
        return fState_.cget ()->fTasks;
    }

    // the timers, and the one whose callback the timer thread is running now, if any - under one lock, so Remove can wait, under
    // the lock it removes a timer with, for that timer's call to finish
    struct State_ {
        RegisteredTaskCollection fTasks; // @todo - re-implement using priority q, with next time at top of q
        optional<TimerID>        fRunning;
    };
    using StateLock_ = WaitableSynchronized<State_>::WriteLock;
    WaitableSynchronized<State_>                 fState_;
    Synchronized<shared_ptr<Thread::CleanupPtr>> fThread_{}; // last, so destroyed first: the thread is stopped before what it uses goes

    // when the earliest timer is due - kInfinity with none. This is where a priority queue would be better
    static TimePointSeconds NextWakeupTime_ (const RegisteredTaskCollection& tasks)
    {
        return tasks.Map<Iterable<TimePointSeconds>> ([] (const RegisteredTask& i) { return i.fCallNextAt; }).MinValue (TimePointSeconds{kInfinity});
    }
    void RunnerLoop_ ()
    {
        tRunnerOf_ = this; // so a callback removing a timer is known to be on this thread
        // keep checking for timer events to run
        random_device rd;
        mt19937       gen{rd ()};
        while (true) {
            Require (Debug::AppearsDuringMainLifetime ());
            // now process any timer events that are ready (could easily be more than one).
            // if we had a priority q, we would do them in order, but for now, just do all that are ready
            // NOTE - to avoid holding a lock (in case these guys remove themselves or whatever) - run them from a copy of the list;
            // so each is looked up again before it is run, and again after - it may have been removed meanwhile
            Collection<RegisteredTask> elts2Run;
            {
                StateLock_       lk{fState_};
                TimePointSeconds wakeAt = NextWakeupTime_ (lk->fTasks);
                // till the earliest timer is due - or a timer added or removed moves the earliest one: then this loop waits again,
                // till that one
                (void)lk.WaitQuietly ([&] (const State_& s) { return NextWakeupTime_ (s.fTasks) != wakeAt; }, wakeAt - Time::GetTickCount ());
                TimePointSeconds now = Time::GetTickCount ();
                elts2Run             = lk->fTasks.Where ([=] (const RegisteredTask& i) { return i.fCallNextAt <= now; });
            }
            // note - this can be empty: when a change moved the earliest timer, say
            for (const RegisteredTask& i : elts2Run) {
                {
                    StateLock_ lk{fState_};
                    if (not lk->fTasks.Contains (i.fID)) {
                        continue; // removed since the copy was taken
                    }
                    lk->fRunning = i.fID;
                }
                // the write lock's end wakes a Remove waiting for this call to finish
                [[maybe_unused]] auto&& doneRunning = Finally ([this] () noexcept { fState_.rwget ()->fRunning = nullopt; });
                IgnoreExceptionsExceptThreadAbortForCall (i.fCallback ());
                // set its next time - from when it finished - unless it was removed while running: adding it then would bring it back
                StateLock_ lk{fState_};
                if (optional<RegisteredTask> current = lk->fTasks.Lookup (i.fID)) {
                    if (current->fFrequency.has_value ()) {
                        current->fCallNextAt = Time::GetTickCount () + *current->fFrequency;
                        if (current->fHysteresis) {
                            uniform_real_distribution<> dis{-current->fHysteresis->count (), current->fHysteresis->count ()};
                            current->fCallNextAt += Time::DurationSeconds{dis (gen)}; // can use fCallNextAt to be called immediately again... or even be < now
                        }
                        lk->fTasks.Add (*current); // replaces it
                    }
                    else {
                        lk->fTasks.Remove (i.fID); // a one-shot: done
                    }
                }
            }
        }
    }
    // The timer thread starts with the first timer, and stays - idle while there are none - until this goes. Stopping it as the
    // last timer went (before v3.0d25) waited for it holding fThread_'s lock: a deadlock, with a callback adding or removing a
    // timer just then, which needs that lock too.
    void StartTimerThreadIfNeeded_ ()
    {
        auto lk = fThread_.rwget ();
        if (lk.cref () == nullptr and not fState_.cget ()->fTasks.empty ()) {
            lk.store (MakeSharedPtr<Thread::CleanupPtr> (Thread::CleanupPtr::eAbortBeforeWaiting,
                                                         Thread::New ([this] () { RunnerLoop_ (); }, Thread::eAutoStart, "Default-Interval-Timer"sv)));
        }
    }
};

IntervalTimer::Manager::DefaultRep::DefaultRep ()
    : fHiddenRep_{MakeSharedPtr<Rep_> ()}
{
}

void IntervalTimer::Manager::DefaultRep::AddOneShot (TimerID timer, const TimerCallback& intervalTimer, const Time::Duration& when)
{
    AssertNotNull (fHiddenRep_);
    fHiddenRep_->AddOneShot (timer, intervalTimer, when);
}

void IntervalTimer::Manager::DefaultRep::AddRepeating (TimerID timer, const TimerCallback& intervalTimer,
                                                       const Time::Duration& repeatInterval, const optional<Time::Duration>& hysteresis)
{
    AssertNotNull (fHiddenRep_);
    fHiddenRep_->AddRepeating (timer, intervalTimer, repeatInterval, hysteresis);
}

bool IntervalTimer::Manager::DefaultRep::Remove (TimerID timer) noexcept
{
    AssertNotNull (fHiddenRep_);
    return fHiddenRep_->Remove (timer);
}

auto IntervalTimer::Manager::DefaultRep::GetAllRegisteredTasks () const -> RegisteredTaskCollection
{
    AssertNotNull (fHiddenRep_);
    return fHiddenRep_->GetAllRegisteredTasks ();
}

/*
 ********************************************************************************
 ********************* IntervalTimer::Manager::Activator ************************
 ********************************************************************************
 */

IntervalTimer::Manager::Activator::Activator ()
{
    Debug::TraceContextBumper ctx{"IntervalTimer::Manager::Activator::Activator"};
    Require (Manager::sThe.fRep_ == nullptr); // only one activator object allowed
    Require (Debug::AppearsDuringMainLifetime ());
    Manager::sThe.fRep_ = MakeSharedPtr<IntervalTimer::Manager::DefaultRep> ();
}

IntervalTimer::Manager::Activator::~Activator ()
{
    Debug::TraceContextBumper ctx{"IntervalTimer::Manager::Activator::~Activator"};
    RequireNotNull (Manager::sThe.fRep_); // this is the only way to remove, and so must not be null here
    Require (Debug::AppearsDuringMainLifetime ());
    Manager::sThe.fRep_ = nullptr;
}

/*
 ********************************************************************************
 ***************************** IntervalTimer::Adder *****************************
 ********************************************************************************
 */

IntervalTimer::Adder::Adder (IntervalTimer::Manager& manager, const TimerCallback& f, const Time::Duration& repeatInterval,
                             RunImmediatelyFlag runImmediately, const optional<Time::Duration>& hysteresis)
    : fManager_{&manager}
    , fFunction_{f}
    , fTimer_{manager.AddRepeating (f, repeatInterval, hysteresis)}
{
    if (runImmediately == RunImmediatelyFlag::eRunImmediately) {
        IgnoreExceptionsExceptThreadAbortForCall (fFunction_ ());
    }
}
