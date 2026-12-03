/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#ifndef _Stroika_Foundation_Execution_Signals_h_
#define _Stroika_Foundation_Execution_Signals_h_ 1

#include "Stroika/Foundation/StroikaPreComp.h"

#include <csignal>
#include <thread>

#include "Stroika/Foundation/Characters/String.h"
#include "Stroika/Foundation/Common/Common.h"

/**
 * Description:
 *
 *      This module defines support for POSIX (and std c++ defined) Signals (not to be confused
 *  with the 'Signals and slots' design pattern which is largely unrelated).
 *
 *
 * TODO:
 *
 */

namespace Stroika::Foundation::Execution {

#if !qCompilerAndStdLib_Supports_errno_t
    using errno_t = int;
#endif

    /**
     *  \brief SignalID is the type of a signal, which is an integer (POSIX and C++ standard).
     *         https://man7.org/linux/man-pages/man7/signal.7.html
     */
    using SignalID = int;

    /**
     */
    Characters::String SignalToName (SignalID signal);

    /**
     * Send the given signal to a specific thread (within this process)
     *
     *  Only the signal's eInSignalHandler handlers run on that thread: its eOnSafeThread ones run later, on SafeSignalsManager's
     *  thread (see SignalHandler::Type).
     *
     *  This function returns an errno error number.
     *      o   if the error number is ESRCH, this just means the target thread doesn't
     *          exist anymore, which can easily happen (race) - like if you are sending an abort
     *          to a thread but it exits first.
     *
     *      o   other error numbers - for now - generate an assertion error. The function returns
     *          zero if no error
     */
    errno_t SendSignal (thread::native_handle_type target, SignalID signal);

}

/*
 ********************************************************************************
 ***************************** Implementation Details ***************************
 ********************************************************************************
 */
#include "Signals.inl"

#endif /*_Stroika_Foundation_Execution_Signals_h_*/
