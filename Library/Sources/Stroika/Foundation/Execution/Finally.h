/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#ifndef _Stroika_Foundation_Execution_Finally_h_
#define _Stroika_Foundation_Execution_Finally_h_ 1

#include "Stroika/Foundation/StroikaPreComp.h"

#include <concepts>
#include <functional>

#include "Stroika/Foundation/Common/Common.h"
#include "Stroika/Foundation/Common/Concepts.h"

/**
 *  \file
 *
 *      Finally utility - to approximate C++ try/finally support.
 *
 *  \note Code-Status:  <a href="Code-Status.md#Beta">Beta</a>
 *
 *  TODO:
 *      @todo   Consider checking noexcept (f), and avoiding the IgnoreExceptionsForCall
 *
 *      @todo   Consider adding optional parameter to auto include context to suppress thread exceptions (since that's a common need)
 */

namespace Stroika::Foundation::Execution {

    namespace Private_ {
        template <Common::INoThrowInvocable FUNCTION>
        class FinallySentry {
        public:
            FinallySentry () = delete;
            FinallySentry (FUNCTION&& f);
            FinallySentry (FinallySentry&&)      = default;
            FinallySentry (const FinallySentry&) = delete;

        public:
            ~FinallySentry ();

        public:
            nonvirtual FinallySentry& operator= (const FinallySentry&) = delete;

        private:
            FUNCTION fCleanupCodeBlock_;
        };
    }

    /**
     *  This helpful utility to plug a missing feature from C++11 - to have a block of code run at the end
     *  of a scope - regardless of whether you use normal exit or exception based exit.
     *
     *  This has some defects:
     *      o   The syntax is ugly - the cleanup having to be declared
     *          BEFORE the block instead of afterwards (languages like C# with try/finally the finally goes
     *          at the end)
     *
     *      o   Exceptions inside of cleanupCodeBlock must be suppressed
     *
     *  Inspired by:
     *      http://nerds-central.blogspot.com/2012/03/c11-trycatchfinally-pattern-using-raii.html
     * 
     *  \note SEE https://en.cppreference.com/w/cpp/experimental/scope_exit
     *            https://en.cppreference.com/w/cpp/experimental/scope_fail
     *            https://en.cppreference.com/w/cpp/experimental/scope_success
     *      (these may replace Finally - success/fail variants maybe better, and scope_exit I think basically
     *       the same, except not sure always available)
     *
     *  \note   For cleanup which is important/critical to be completed, its sometimes wise to include
     *              Thread::SuppressInterruptionInContext suppressThreadInterrupts;
     *          in the function body
     *
     *  \note   This is (now) done in such a way that no locks are used or memory allocated, except if
     *          argument lambda uses them/does it.
     *
     *  \note   The argument function must be noexcept (checked: Common::INoThrowInvocable) - it runs in a destructor, which
     *          cannot pass an exception on. That noexcept is the caller's promise, so one that throws anyway ends the program
     *          (std::terminate): a cleanup that may throw says itself what becomes of its exceptions - drops them, say, with
     *          IgnoreExceptionsForCall, as the second example does.
     *
     *  \note   Important parts of why this works: use auto so 'type' (size of struct for params) is dynamically calculated,
     *          and on stack with no memory allocation/indirection; and NAMED rvalue-reference so that its lifetime
     *          extends to the end of the scope in which its contained.
     *
     *  \par Example Usage
     *      \code
     *          [[maybe_unused]]auto&& cleanup  =   Finally ([] () noexcept { Require (not sKnownBadBeforeMainOrAfterMain_); });
     *      \endcode
     * 
     *  \par Example Usage (more terse version of try/catch to report exception)
     *      \code
     *          // Instead of 
     *          try {X (); } catch (...) { Logger::sThe.Log (Logger::eError, "mongoDB exception: {}"_f, e); }
     * 
     *          // You can use
     *          [[maybe_unused]]auto&& reportOnException  =   Finally ([] () noexcept { if (auto e = current_exception ()) { IgnoreExceptionsForCall (Logger::sThe.Log (Logger::eError, "exception: {}"_f, e)); } });
     *          X ();
     * 
     *          // OK - I know the first example looks shorter, but imagine you have to indent X, and its bigger (many lines)
     *      \endcode
     */
    template <Common::INoThrowInvocable FUNCTION>
    auto Finally (FUNCTION&& f) -> Private_::FinallySentry<FUNCTION>;

}

/*
 ********************************************************************************
 ***************************** Implementation Details ***************************
 ********************************************************************************
 */
#include "Finally.inl"

#endif /*_Stroika_Foundation_Execution_Finally_h_*/
