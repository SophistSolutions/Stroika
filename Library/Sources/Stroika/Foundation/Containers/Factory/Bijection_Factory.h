/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#ifndef _Stroika_Foundation_Containers_Concrete_Bijection_Factory_h_
#define _Stroika_Foundation_Containers_Concrete_Bijection_Factory_h_

#include "Stroika/Foundation/StroikaPreComp.h"

#include <atomic>
#include <optional>
#include <type_traits>

#include "Stroika/Foundation/Common/Compare.h"
#include "Stroika/Foundation/DataExchange/ValidationStrategy.h"

/**
 *  \file
 */

namespace Stroika::Foundation::Containers {
    template <typename DOMAIN_TYPE, typename RANGE_TYPE>
    class Bijection;
}

namespace Stroika::Foundation::Containers::Factory {

    using Common::IEqualsComparer;

    /**
     *  \brief   Singleton factory object - Used to create the default backend implementation of a Bijection<> container; typically not used directly
     *
     *  Bijection_Factory::sThe is the factory Bijection's constructors use: assign to it to change their backend.
     *
     *  \note   \em Thread-Safety   <a href="Thread-Safety.md#Internally-Synchronized-Thread-Safety">Internally-Synchronized-Thread-Safety</a>
     */
    template <typename DOMAIN_TYPE, typename RANGE_TYPE, IEqualsComparer<DOMAIN_TYPE> DOMAIN_EQUALS_COMPARER, IEqualsComparer<RANGE_TYPE> RANGE_EQUALS_COMPARER>
    class Bijection_Factory {
    public:
        static_assert (not is_reference_v<DOMAIN_TYPE>,
                       "typically if this fails its because a (possibly indirect) caller forgot to use forward<TTT>(), or remove_cvref_t");
        static_assert (not is_reference_v<RANGE_TYPE>,
                       "typically if this fails its because a (possibly indirect) caller forgot to use forward<TTT>(), or remove_cvref_t");
        static_assert (not is_reference_v<DOMAIN_EQUALS_COMPARER>,
                       "typically if this fails its because a (possibly indirect) caller forgot to use forward<TTT>(), or remove_cvref_t");
        static_assert (not is_reference_v<RANGE_EQUALS_COMPARER>,
                       "typically if this fails its because a (possibly indirect) caller forgot to use forward<TTT>(), or remove_cvref_t");

    public:
        /**
         *  The type of object produced by the factory.
         */
        using ConstructedType = Bijection<DOMAIN_TYPE, RANGE_TYPE>;

    public:
        /**
         *  Function type to create an ConstructedType object. A plain function pointer (a lambda capturing nothing converts to one), so a factory
         *  is replaced with one atomic store, and used with one atomic load.
         */
        using FactoryFunctionType = ConstructedType (*) (DataExchange::ValidationStrategy injectivityCheckPolicy,
                                                         const DOMAIN_EQUALS_COMPARER&    domainEqualsComparer,
                                                         const RANGE_EQUALS_COMPARER&     rangeEqualsComparer);

    public:
        /**
         *  Hints can be used in factory constructor to guide the choice of the best container implementation/backend.
         */
        struct Hints {
            optional<bool> fOptimizeForLookupSpeedOverUpdateSpeed;
        };

    public:
        /**
         *  Construct a factory for producing new ConstructedType objects: the default makes Stroika's choice of backend,
         *  as Hints{} does; or give a function to make one.
         */
        constexpr Bijection_Factory ();
        constexpr Bijection_Factory (const Hints& hints);
        constexpr Bijection_Factory (FactoryFunctionType f);
        Bijection_Factory (const Bijection_Factory& src);

    public:
        /**
         *  Replaces this factory's function. Internally synchronized (one atomic store): safe at any time, from any thread,
         *  even while others use this one - a container being constructed meanwhile gets the old one's backend, or the new one's.
         */
        nonvirtual Bijection_Factory& operator= (const Bijection_Factory& rhs);

    public:
        /**
         *  The factory Bijection's constructors use. Assign to it to change their backend - from any thread, at any time.
         *  constinit, so usable before main ().
         */
        static Bijection_Factory sThe;

    public:
        /**
         *  You can call this directly, but there is no need, as the Bijection<DOMAIN_TYPE, RANGE_TYPE> CTOR does so automatically.
         */
        nonvirtual ConstructedType operator() (const DOMAIN_EQUALS_COMPARER& domainEqualsComparer = {},
                                               const RANGE_EQUALS_COMPARER&  rangeEqualsComparer  = {}) const;
        nonvirtual ConstructedType operator() (DataExchange::ValidationStrategy injectivityCheckPolicy,
                                               const DOMAIN_EQUALS_COMPARER&    domainEqualsComparer = {},
                                               const RANGE_EQUALS_COMPARER&     rangeEqualsComparer  = {}) const;

    private:
        atomic<FactoryFunctionType> fFactory_{nullptr}; // null: Stroika's choice of backend

    public:
        // DEPRECATED - kept only so code written for older Stroika versions keeps compiling
        [[deprecated ("Since Stroika v3.0d26 - use sThe")]] static const Bijection_Factory& Default ();
        [[deprecated ("Since Stroika v3.0d26 - assign to sThe")]] static void Register (const optional<Bijection_Factory>& f = nullopt);
    };

}

/*
 ********************************************************************************
 **************************** Implementation Details ****************************
 ********************************************************************************
 */
#include "Bijection_Factory.inl"

#endif /*_Stroika_Foundation_Containers_Concrete_Bijection_Factory_h_ */
