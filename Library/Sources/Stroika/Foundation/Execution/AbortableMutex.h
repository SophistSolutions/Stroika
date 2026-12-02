/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#ifndef _Stroika_Foundation_Execution_AbortableMutex_h_
#define _Stroika_Foundation_Execution_AbortableMutex_h_ 1

#include "Stroika/Foundation/StroikaPreComp.h"

#include <mutex>

#include "Stroika/Foundation/Common/Common.h"

_DeprecatedFile_ ("DEPRECATED AbortableMutex.h - since v3.0d26 - hold no mutex across a long wait: wait on a ConditionVariable or "
                  "WaitableEvent, whose waits are cancellation points");

namespace Stroika::Foundation::Execution {

    class [[deprecated ("Since Stroika v3.0d26 - hold no mutex across a long wait: wait on a ConditionVariable or WaitableEvent, "
                        "whose waits are cancellation points")]] AbortableMutex {
    public:
        nonvirtual void lock ();
        nonvirtual void unlock ();

    private:
        timed_mutex fM_;
    };

}

/*
 ********************************************************************************
 ***************************** Implementation Details ***************************
 ********************************************************************************
 */
#include "AbortableMutex.inl"

#endif /*_Stroika_Foundation_Execution_AbortableMutex_h_*/
