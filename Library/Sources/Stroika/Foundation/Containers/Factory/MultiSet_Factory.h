/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#ifndef _Stroika_Foundation_Containers_Concrete_MultiSet_Factory_h_
#define _Stroika_Foundation_Containers_Concrete_MultiSet_Factory_h_

#include "Stroika/Foundation/StroikaPreComp.h"

#include <atomic>
#include <functional>
#include <optional>

#include "Stroika/Foundation/Common/Compare.h"

/**
 *  \file
 */

namespace Stroika::Foundation::Containers {
    template <typename T, typename TRAITS>
    class MultiSet;
}

namespace Stroika::Foundation::Containers::Factory {

    using Common::IEqualsComparer;

    /**
     *  \brief   Singleton factory object - Used to create the default backend implementation of a MultiSet<> container; typically not called directly
     *
     *  MultiSet_Factory::sThe is the factory MultiSet's constructors use: assign to it to change their backend.
     *
     *  \note   \em Thread-Safety   <a href="Thread-Safety.md#Internally-Synchronized-Thread-Safety">Internally-Synchronized-Thread-Safety</a>
     */
    template <typename T, typename TRAITS, IEqualsComparer<T> EQUALS_COMPARER = equal_to<T>>
    class MultiSet_Factory {
    public:
        static_assert (not is_reference_v<T> and not is_reference_v<EQUALS_COMPARER>,
                       "typically if this fails its because a (possibly indirect) caller forgot to use forward<>(), or remove_cvref_t");

    public:
        /**
         *  The type of object produced by the factory.
         */
        using ConstructedType = MultiSet<T, TRAITS>;

    public:
        /**
         *  Function type to create an ConstructedType object. A plain function pointer (a lambda capturing nothing converts to one), so a factory
         *  is replaced with one atomic store, and used with one atomic load.
         */
        using FactoryFunctionType = ConstructedType (*) (const EQUALS_COMPARER& equalsComparer);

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
        constexpr MultiSet_Factory ();
        constexpr MultiSet_Factory (const Hints& hints);
        constexpr MultiSet_Factory (FactoryFunctionType f);
        MultiSet_Factory (const MultiSet_Factory& src);

    public:
        /**
         *  Replaces this factory's function. Internally synchronized (one atomic store): safe at any time, from any thread,
         *  even while others use this one - a container being constructed meanwhile gets the old one's backend, or the new one's.
         */
        nonvirtual MultiSet_Factory& operator= (const MultiSet_Factory& rhs);

    public:
        /**
         *  The factory MultiSet's constructors use. Assign to it to change their backend - from any thread, at any time.
         *  constinit, so usable before main ().
         */
        static MultiSet_Factory sThe;

    public:
        /**
         *  You can call this directly, but there is no need, as the MultiSet<T,TRAITS> CTOR does so automatically.
         */
        nonvirtual ConstructedType operator() (const EQUALS_COMPARER& equalsComparer = {}) const;

    private:
        atomic<FactoryFunctionType> fFactory_{nullptr}; // null: Stroika's choice of backend

    public:
        // DEPRECATED - kept only so code written for older Stroika versions keeps compiling
        [[deprecated ("Since Stroika v3.0d26 - use sThe")]] static const MultiSet_Factory& Default ();
        [[deprecated ("Since Stroika v3.0d26 - assign to sThe")]] static void Register (const optional<MultiSet_Factory>& f = nullopt);
    };

}

/*
 ********************************************************************************
 **************************** Implementation Details ****************************
 ********************************************************************************
 */
#include "MultiSet_Factory.inl"

#endif /*_Stroika_Foundation_Containers_Concrete_MultiSet_Factory_h_ */
