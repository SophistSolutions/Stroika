/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#ifndef _Stroika_Foundation_Execution_Platform_POSIX_SignalBlock_h_
#define _Stroika_Foundation_Execution_Platform_POSIX_SignalBlock_h_ 1

#include "Stroika/Foundation/StroikaPreComp.h"

#include <csignal>
#include <mutex>

#if !qStroika_Platform_POSIX
#error "ONLY INCLUDE FOR POSIX"
#endif

#include "Stroika/Foundation/Execution/Signals.h"

/**
 *
 * TODO:
 */

namespace Stroika::Foundation::Execution::Platform::POSIX {

    /**
     *  For the lifetime of this object - save the initial signal block state for thread signals,
     *  and then block the given signal (or all for no arg CTOR). Restore on destructor.
     *
     *  This is similar to sigblock/sigprocmask to resture (in DTOR), but only applying to the current thread,
     *  and it takes a signal as argument, not a set/mask.
     */
    class ScopedBlockCurrentThreadSignal {
    public:
        ScopedBlockCurrentThreadSignal ();
        ScopedBlockCurrentThreadSignal (SignalID signal);
        ScopedBlockCurrentThreadSignal (const ScopedBlockCurrentThreadSignal&) = delete;
        ~ScopedBlockCurrentThreadSignal ();

    public:
        nonvirtual ScopedBlockCurrentThreadSignal& operator= (const ScopedBlockCurrentThreadSignal&) = delete;

    private:
        sigset_t fRestoreMask_;
    };

    /**
     *  \brief For the lifetime of this object, this thread's writes to a closed pipe or connection raise no SIGPIPE: they just fail, with EPIPE
     *
     *  SIGPIPE's default action ends the program. This is for a write that no flag can keep from raising it, as MSG_NOSIGNAL does a
     *  socket's send: one to a pipe, or one made inside a library. It changes nothing for other threads, as ignoring SIGPIPE would.
     *
     *  It blocks SIGPIPE in this thread, so one that a write raises stays pending, and the destructor discards it: once unblocked,
     *  it would be delivered after all. One already pending when this object was made is not from these writes, and is left. The
     *  destructor leaves errno as it was, so a write's can still be read after it.
     *
     *  \note   This relies on the SIGPIPE a write raises being sent to the thread that wrote, as POSIX requires. macOS (seen through
     *          26.5) sends it to the process instead, where another thread may take it. So there, also keep the pipe or socket itself from
     *          raising it: with F_SETNOSIGPIPE or SO_NOSIGPIPE.
     */
    class ScopedSuppressCurrentThreadSIGPIPE {
    public:
        ScopedSuppressCurrentThreadSIGPIPE ();
        ScopedSuppressCurrentThreadSIGPIPE (const ScopedSuppressCurrentThreadSIGPIPE&) = delete;
        ~ScopedSuppressCurrentThreadSIGPIPE ();

    public:
        nonvirtual ScopedSuppressCurrentThreadSIGPIPE& operator= (const ScopedSuppressCurrentThreadSIGPIPE&) = delete;

    private:
        ScopedBlockCurrentThreadSignal fBlock_{SIGPIPE};
        bool                           fPendingBefore_;
    };

}

/*
 ********************************************************************************
 ***************************** Implementation Details ***************************
 ********************************************************************************
 */
#include "SignalBlock.inl"

#endif /*_Stroika_Foundation_Execution_Platform_POSIX_SignalBlock_h_*/
