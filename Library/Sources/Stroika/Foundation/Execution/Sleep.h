/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#ifndef _Stroika_Foundation_Execution_Sleep_h_
#define _Stroika_Foundation_Execution_Sleep_h_ 1

#include "Stroika/Foundation/StroikaPreComp.h"

#include "Stroika/Foundation/Common/Common.h"
#include "Stroika/Foundation/Time/Duration.h"
#include "Stroika/Foundation/Time/Realtime.h"

namespace Stroika::Foundation::Execution {

    /**
     *  \brief Block the calling thread for the given time - as std::this_thread::sleep_for (), but a cancellation point
     *
     *  It sleeps the whole time given: nothing ends it early but a thread abort, which throws - however the abort is timed, even
     *  just before the sleep starts. A signal (POSIX) does not end it.
     *
     *  \note   On Windows the wait is not alertable, so no APC runs during it: code that needs one to (a ReadFileEx completion
     *          routine) calls SleepEx itself.
     *
     *  \note   Before Stroika v3.0d26 it was a loop of alertable SleepEx () calls on Windows, and that works too: an abort's APC
     *          ends one, even if queued just before it starts.
     *
     *  \par Example Usage
     *      \code
     *          Execution::Sleep (30ms);
     *      \endcode
     *
     *  \note   Sleep (0) still yields the processor (as std::this_thread::yield ())
     *
     *  \pre    seconds2Wait >= 0
     *
     *  \note   \em Thread-Safety   <a href="Thread-Safety.md#Internally-Synchronized-Thread-Safety">Internally-Synchronized-Thread-Safety</a>
     *
     *  \note   ***Cancellation Point***
     *
     *  @see SleepUntil
     */
    void Sleep (Time::Duration seconds2Wait);

    /**
     *  Wait until the tickCount is >= the given value.
     *
     *  \par Example Usage
     *      \code
     *          Time::TimePointSeconds startedAt = Time::GetTickCount ();
     *          do_something_dont_know_how_long_it_will_take();
     *          Execution::SleepUntil (1.0s + startedAt);        // make sure do_something_dont_know_how_long_it_will_take () took at least one second
     *      \endcode
     *
     *  @see Sleep ();
     *
     *  \note   ***Cancellation Point***
     *
     *  \note   \em Thread-Safety   <a href="Thread-Safety.md#Internally-Synchronized-Thread-Safety">Internally-Synchronized-Thread-Safety</a>
     *
     *  \note   As Sleep (), nothing ends it early but a thread abort, which throws - however the abort is timed; not a signal
     *          (POSIX). So if it returns, untilTickCount has passed.
     *
     *  \note   On Windows the wait is not alertable, so no APC runs during it: code that needs one to (a ReadFileEx completion
     *          routine) calls SleepEx itself.
     *
     *  \note   Before Stroika v3.0d26 it was a loop of alertable SleepEx () calls on Windows, and that works too: an abort's APC
     *          ends one, even if queued just before it starts.
     *
     *  \note   It is not an error to call with a tickCount which has already passed: it just returns quickly.
     *
     *  \note   Very similar to std::this_thread::sleep_until () - except adding cancellation support
     */
    void SleepUntil (Time::TimePointSeconds untilTickCount);

}

/*
 ********************************************************************************
 ***************************** Implementation Details ***************************
 ********************************************************************************
 */
#include "Sleep.inl"

#endif /*_Stroika_Foundation_Execution_Sleep_h_*/
