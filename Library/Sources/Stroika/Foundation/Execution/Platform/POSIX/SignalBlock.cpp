/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#include "Stroika/Foundation/StroikaPreComp.h"

#include <cerrno>
#include <ctime>
#include <mutex>

#include "Stroika/Foundation/Characters/Format.h"

#include "SignalBlock.h"

using namespace Stroika::Foundation;
using namespace Stroika::Foundation::Characters::Literals;
using namespace Stroika::Foundation::Execution;
using namespace Stroika::Foundation::Execution::Platform::POSIX;

// Set to 1 to turn on aggressive noisy DbgTrace in this module
#define USE_NOISY_TRACE_IN_THIS_MODULE_ 0

/*
 ********************************************************************************
 ************* Execution::ScopedBlockCurrentThreadSignal ************************
 ********************************************************************************
 */

ScopedBlockCurrentThreadSignal::ScopedBlockCurrentThreadSignal ()
    : fRestoreMask_{}
{
    if constexpr (USE_NOISY_TRACE_IN_THIS_MODULE_) {
        DbgTrace ("ScopedBlockCurrentThreadSignal blocking signals all signals"_f);
    }
    sigset_t mySet;
    Verify (sigemptyset (&mySet) == 0);         // nb: cannot use :: cuz crapple uses macro --LGP 2016-12-31
    Verify (sigfillset (&mySet) == 0);          // ""
    Verify (sigemptyset (&fRestoreMask_) == 0); // Unclear if this emptyset call is needed?
    Verify (::pthread_sigmask (SIG_BLOCK, &mySet, &fRestoreMask_) == 0);
}

ScopedBlockCurrentThreadSignal::ScopedBlockCurrentThreadSignal (SignalID signal)
    : fRestoreMask_{}
{
    if constexpr (USE_NOISY_TRACE_IN_THIS_MODULE_) {
        DbgTrace ("ScopedBlockCurrentThreadSignal blocking signals for {}"_f, SignalToName (signal));
    }
    sigset_t mySet;
    Verify (sigemptyset (&mySet) == 0); // nb: cannot use :: cuz crapple uses macro --LGP 2016-12-31
    Verify (sigaddset (&mySet, signal) == 0);
    Verify (sigemptyset (&fRestoreMask_) == 0); // Unclear if this emptyset call is needed?
    Verify (::pthread_sigmask (SIG_BLOCK, &mySet, &fRestoreMask_) == 0);
}

ScopedBlockCurrentThreadSignal::~ScopedBlockCurrentThreadSignal ()
{
    if constexpr (USE_NOISY_TRACE_IN_THIS_MODULE_) {
        DbgTrace ("ScopedBlockCurrentThreadSignal restoring signals"_f);
    }
    Verify (::pthread_sigmask (SIG_SETMASK, &fRestoreMask_, nullptr) == 0);
}

/*
 ********************************************************************************
 *********** Platform::POSIX::ScopedSuppressCurrentThreadSIGPIPE ****************
 ********************************************************************************
 */

namespace {
    bool IsSIGPIPEPending_ ()
    {
        sigset_t pending;
        Verify (::sigpending (&pending) == 0);
        return sigismember (&pending, SIGPIPE) == 1;
    }
}

ScopedSuppressCurrentThreadSIGPIPE::ScopedSuppressCurrentThreadSIGPIPE ()
    : fPendingBefore_{IsSIGPIPEPending_ ()}
{
}

ScopedSuppressCurrentThreadSIGPIPE::~ScopedSuppressCurrentThreadSIGPIPE ()
{
    const int savedErrno = errno;
    // Where SIGPIPE is ignored, the system may discard it at once, so that none is pending
    if (not fPendingBefore_ and IsSIGPIPEPending_ ()) {
        sigset_t sigpipe;
        Verify (sigemptyset (&sigpipe) == 0);
        Verify (sigaddset (&sigpipe, SIGPIPE) == 0);
#if qStroika_Platform_MacOS
        int taken;
        (void)::sigwait (&sigpipe, &taken); // macOS has no sigtimedwait, as of 26.5
#else
        constexpr timespec kDontWait_{};
        (void)::sigtimedwait (&sigpipe, nullptr, &kDontWait_);
#endif
    }
    errno = savedErrno;
}
