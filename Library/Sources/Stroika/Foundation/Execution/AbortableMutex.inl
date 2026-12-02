/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */

#include "Stroika/Foundation/Execution/Thread.h"

namespace Stroika::Foundation::Execution {

    inline void AbortableMutex::lock ()
    {
        while (not fM_.try_lock_for (chrono::milliseconds{10})) {
            Thread::CheckForInterruption ();
        }
    }
    inline void AbortableMutex::unlock ()
    {
        fM_.unlock ();
    }

}
