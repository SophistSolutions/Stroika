/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#include "Stroika/Foundation/Debug/Assertions.h"

namespace Stroika::Foundation::Execution {

    /*
     ********************************************************************************
     ***************************** Execution::Sleep *********************************
     ********************************************************************************
     */

    inline void Sleep (Time::Duration seconds2Wait)
    {
        // to avoid accumulating error on total time waited, compute the UNTIL value and keep waiting UNTIL that point
        Require (seconds2Wait >= 0s);
        SleepUntil (Time::GetTickCount () + seconds2Wait);
    }

    /// <summary>
    //////////////////////////// DEPRECATED BELOW.../////////////////////////////
    /// </summary>

    [[deprecated ("Since Stroika v3.0d26 use Sleep/1 or SleepUntil - nothing but an abort (which throws) ends a sleep early, so none "
                  "remains")]] inline void
    Sleep (Time::Duration seconds2Wait, Time::DurationSeconds* remainingInSleep)
    {
        RequireNotNull (remainingInSleep);
        Sleep (seconds2Wait);
        *remainingInSleep = 0s;
    }

}
