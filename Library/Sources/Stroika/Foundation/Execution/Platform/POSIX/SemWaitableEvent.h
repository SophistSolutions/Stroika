/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#ifndef _Stroika_Foundation_Execution_Platform_POSIX_SemWaitableEvent_h_
#define _Stroika_Foundation_Execution_Platform_POSIX_SemWaitableEvent_h_ 1

#include "Stroika/Foundation/StroikaPreComp.h"

#include <semaphore.h>

#if !qStroika_Platform_POSIX
#error "ONLY INCLUDE FOR POSIX"
#endif

/**
 *
 * TODO:
 */

namespace Stroika::Foundation::Execution::Platform::POSIX {

    /**
     *  Very simplistic wrapper on sem_init/sem_wait/sem_post POSIX semaphore APIs.
     *
     *  Useful because Set () works from a signal handler, when most other APIs don't - so a handler can wake a thread waiting in
     *  Wait ().
     */
    class SemWaitableEvent {
    public:
        SemWaitableEvent ();
        SemWaitableEvent (const SemWaitableEvent&) = delete;

    public:
        ~SemWaitableEvent ();

    public:
        /**
         *  @see http://pubs.opengroup.org/onlinepubs/7908799/xsh/sem_wait.html
         *
         *  \note NOT safe to call from a signal handler: sem_wait is not async-signal-safe (POSIX lists sem_post, not sem_wait).
         *  \note Thread::Abort () does not interrupt it (an interrupted sem_wait is restarted): to stop a thread waiting here,
         *        abort it, then Set ().
         */
        nonvirtual void Wait () noexcept;

    public:
        /**
         *  @see http://pubs.opengroup.org/onlinepubs/7908799/xsh/sem_post.html
         *
         *  \note this is SAFE to call from within a signal handler on POSIX.
         */
        nonvirtual void Set () noexcept;

    private:
#if qCompilerAndStdLib_unnamed_semaphores_Buggy
        sem_t* fSem_;
#else
        sem_t fSem_;
#endif
    };

}

/*
 ********************************************************************************
 ***************************** Implementation Details ***************************
 ********************************************************************************
 */
#include "SemWaitableEvent.inl"

#endif /*_Stroika_Foundation_Execution_Platform_POSIX_SemWaitableEvent_h_*/
