/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#include "Stroika/Foundation/StroikaPreComp.h"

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
