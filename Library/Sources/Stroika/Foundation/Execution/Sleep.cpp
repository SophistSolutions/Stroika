/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#include "Stroika/Foundation/StroikaPreComp.h"

#include <thread>

#include "Stroika/Foundation/Execution/ConditionVariable.h"
#include "Stroika/Foundation/Execution/Thread.h"
#include "Stroika/Foundation/Time/Duration.h"

#include "Sleep.h"

using namespace Stroika::Foundation;
using namespace Stroika::Foundation::Execution;
using namespace Stroika::Foundation::Time;

/*
 ********************************************************************************
 *************************** Execution::SleepUntil ******************************
 ********************************************************************************
 */

void Execution::SleepUntil (Time::TimePointSeconds untilTickCount)
{
    Thread::CheckForInterruption (); // assure always check at least once, since interruption point
    if (untilTickCount <= Time::GetTickCount ()) {
        this_thread::yield (); // as Sleep (0) promises
        return;
    }
    // A wait on a ConditionVariable no one notifies, which Abort () ends however the two are timed - through the thread's stop_token
    // (or, with none, a check every sConditionVariableWaitChunkTime). A signal or an APC does not end it.
    // Not nanosleep (nor sleep ()): Abort () signals a POSIX thread just once, so a signal that comes after the CheckForInterruption
    // above but before nanosleep starts is lost, and the thread sleeps the whole time (#1195); this_thread::sleep_for resumes after
    // any signal, so never sees one. Windows' alertable SleepEx has no such gap, but this one way serves every platform.
    ConditionVariable<>           cv;
    ConditionVariable<>::LockType lock{cv.fMutex};
    while (Time::GetTickCount () < untilTickCount) {
        (void)cv.wait_until (lock, untilTickCount, [] () { return false; });
    }
}