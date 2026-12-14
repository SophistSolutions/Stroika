/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#ifndef _Stroika_Foundation_Execution_Common_h_
#define _Stroika_Foundation_Execution_Common_h_ 1

#include "Stroika/Foundation/StroikaPreComp.h"

#include <execution>

#include "Stroika/Foundation/Common/Enumeration.h"

namespace Stroika::Foundation::Execution {

    /**
     *  \brief The C++ standard's four execution policies - std::execution::seq, par, unseq and par_unseq - as one enum;
     *         if in any doubt at all, use eSequential
     *
     *  Simpler to just have a single enum rather than the standard's 4 classes (especially for non-templated code). STL choice
     *  based on (probably more historical) C++ limitations with overloading (no constexpr) - not much point in that anymore, I
     *  don't think.
     *
     *  A policy is a PERMISSION the caller gives an algorithm, never an order: it says what the caller's function tolerates -
     *  being called on other threads at once, and having its calls interleaved on one thread. The algorithm may use fewer
     *  permissions than it was given, never more: it may run eParallelUnsequenced as eParallel, eUnsequenced or eSequential,
     *  and eParallel or eUnsequenced as eSequential.
     *
     *      |                       | Calls run one at a time, each to its end | Calls on one thread may interleave (SIMD) |
     *      |-----------------------|------------------------------------------|-------------------------------------------|
     *      | On the calling thread | eSequential                              | eUnsequenced                              |
     *      | On other threads too  | eParallel                                | eParallelUnsequenced                      |
     *
     *  Interleaving means the compiler may vectorize: run step 1 of four calls side by side, then step 2 of all four.
     *
     *  What the function passed (to Iterable<T>::Apply (), say) must obey under each:
     *
     *      | Policy               | The function must...                                                                               |
     *      |----------------------|----------------------------------------------------------------------------------------------------|
     *      | eSequential          | Promise nothing: it may share state unguarded, depend on call order, and throw (which propagates). |
     *      | eParallel            | Guard shared state with a lock or an atomic; not depend on call order; not throw.                  |
     *      | eUnsequenced         | Take no lock; share state only through lock-free atomics; not depend on call order; not throw.     |
     *      | eParallelUnsequenced | Obey both rows above, and not depend on which thread runs it (thread_local included).              |
     *
     *  Why no lock when calls interleave: one thread can then take the same lock twice - in step 1 of two calls - and deadlock
     *  against itself. Stroika's block allocator holds such a lock (it retries an atomic exchange until no one else holds its
     *  free list), and the reps of Strings and containers come from it, so creating a String or a container is out too. Plain
     *  new and delete are allowed: the standard exempts them ([algorithms.parallel.defns]).
     *
     *  Why not throw: a std algorithm called with any policy, std::execution::seq included, calls std::terminate () when the
     *  function exits via an exception ([algorithms.parallel.exceptions]) - and Stroika passes every policy but eSequential
     *  on to std's algorithm.
     *
     *  A function taking a SequencePolicy defaults it to eSequential, and says so in its declaration ('SequencePolicy seq =
     *  SequencePolicy::eSequential'): a caller that says nothing grants nothing, so any function it passes works. That default
     *  never widens - the functions callers pass today never promised more.
     *
     *  Whether parallel would pay is a separate question, which a policy does not answer. A function safe in parallel, used
     *  where parallel would not pay (a few elements, not a hot path), passes no policy - so runs eSequential.
     *
     *  \note   There is deliberately no 'default' name: a default that could change would silently grant callers' functions
     *          permissions they never promised to meet. So a declaration says '= SequencePolicy::eSequential' - which a
     *          reader sees, and which never changes.
     *
     *  \note   For code taking a SequencePolicy (Stroika's own Apply, Find, OrderBy ...): run the policy given, or one
     *          granting less - never more. Stroika's Apply and OrderBy run eParallel, eParallelUnsequenced and
     *          eUnsequenced as std::execution::par, par_unseq and unseq, where the standard library has them; elsewhere,
     *          and where it does not, a policy runs sequentially, which every policy allows. So a switch on a
     *          SequencePolicy names the policies it hands to std, and sends 'default' to the sequential code - never the
     *          reverse ('case eSequential: <sequential>; default: <parallel>'), which would run eUnsequenced on other
     *          threads it never permitted.
     */
    enum class SequencePolicy {
        /**
         *  \brief One call at a time, in iteration order, on the calling thread - so the function passed may do anything: share
         *         state unguarded, depend on call order, throw
         *
         *  The default, wherever a SequencePolicy is taken. Like std::execution::seq (sequenced_policy), but promises more:
         *  std's runs calls one at a time on the calling thread, in no promised order, and calls std::terminate () if one
         *  throws. Stroika's eSequential calls the std algorithm without a policy, so calls go in order and an exception
         *  propagates to the caller.
         *
         *  \par Example Usage
         *      \code
         *          Iterable<int> c{3, 5, 9};
         *          int           sum{};    // a plain int: calls run one at a time
         *          Sequence<int> seen;     // and in order, so seen keeps c's order
         *          c.Apply ([&] (int i) { sum += i; seen += i; });     // no policy passed: eSequential
         *      \endcode
         */
        eSequential,

        /**
         *  \brief Calls may run on other threads at once - the function guards shared state (via a lock or an atomic - if it has
         *         any shared state), does not depend on the order of calls, and does not throw
         *
         *  This is equivalent to std::execution::par (parallel_policy): each call runs to its end, on the calling thread or on
         *  one the library creates; calls on different threads overlap.
         *
         *  \par Example Usage
         *      \code
         *          Iterable<int> c{3, 5, 9};
         *          atomic<int>   sum{0};   // shared: an atomic ...
         *          mutex         m;        // ... or a lock - eParallel allows either
         *          Sequence<int> seen;     // guarded by m; its order is unspecified
         *          c.Apply ([&] (int i) { sum += i; lock_guard critSec{m}; seen += i; }, SequencePolicy::eParallel);
         *      \endcode
         */
        eParallel,

        /**
         *  \brief Calls may run on other threads AND interleave on each - the function obeys both eParallel's and eUnsequenced's
         *         rules, and does not depend on which thread runs it
         *
         *  This is equivalent to std::execution::par_unseq (parallel_unsequenced_policy). So the function takes no lock, shares
         *  state only through lock-free atomics, and uses no thread_local: its threads are unspecified.
         *
         *  \par Example Usage
         *      \code
         *          Iterable<int> c{3, 5, 9};
         *          atomic<int>   sum{0};   // the only way to share: a lock-free atomic (atomic<int>::is_always_lock_free) -
         *                                  // no lock, no thread_local, no new String or container
         *          c.Apply ([&] (int i) { sum += i; }, SequencePolicy::eParallelUnsequenced);
         *      \endcode
         */
        eParallelUnsequenced,

        /**
         *  \brief Calls may interleave on the calling thread (SIMD) - the function takes no lock, shares state only through
         *         lock-free atomics, does not depend on the order of calls, and does not throw
         *
         *  This is equivalent to std::execution::unseq (unsequenced_policy, C++20): every call on the calling thread, but not
         *  one at a time - the compiler may vectorize, running step 1 of several calls side by side, then step 2. "No lock"
         *  includes Stroika's block allocator's, so the function creates no String or container (the SequencePolicy doc says why).
         *
         *  \par Example Usage
         *      \code
         *          Iterable<int> c{3, 5, 9};
         *          atomic<int>   sum{0};   // a lock-free atomic even on one thread: interleaved calls make '+=' on a plain
         *                                  // int undefined - and no lock, which one thread could take twice
         *          c.Apply ([&] (int i) { sum += i; }, SequencePolicy::eUnsequenced);
         *      \endcode
         */
        eUnsequenced,

        eSeq [[deprecated ("Since Stroika v3.0d26 - use eSequential")]]               = eSequential,
        ePar [[deprecated ("Since Stroika v3.0d26 - use eParallel")]]                 = eParallel,
        eParUnseq [[deprecated ("Since Stroika v3.0d26 - use eParallelUnsequenced")]] = eParallelUnsequenced,
        eUnseq [[deprecated ("Since Stroika v3.0d26 - use eUnsequenced")]]            = eUnsequenced,
        eDEFAULT [[deprecated ("Since Stroika v3.0d24 - use eSequential, or pass no policy (which means eSequential)")]] = eSequential,
    };
    constexpr Common::EnumBounds<SequencePolicy> EnumBoundsOf (SequencePolicy)
    {
        return {SequencePolicy::eSequential, SequencePolicy::eUnsequenced};
    }
    Common::StroikaNaming EnumNamingRule (SequencePolicy);

}

/*
 ********************************************************************************
 ***************************** Implementation Details ***************************
 ********************************************************************************
 */

#endif /*_Stroika_Foundation_Execution_Common_h_*/
