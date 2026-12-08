/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#ifndef _Stroika_Foundation_Containers_Concrete_Mapping_Factory_h_
#define _Stroika_Foundation_Containers_Concrete_Mapping_Factory_h_

#include "Stroika/Foundation/StroikaPreComp.h"

#include <atomic>
#include <functional>
#include <optional>
#include <type_traits>

#include "Stroika/Foundation/Common/Compare.h"

/**
 *  \file
 */

namespace Stroika::Foundation::Containers {
    template <typename KEY_TYPE, typename MAPPED_VALUE_TYPE>
    class Mapping;
}

namespace Stroika::Foundation::Containers::Factory {

    using Common::IEqualsComparer;

    /**
     *  \brief   Singleton factory object - Used to create the default backend implementation of a Mapping<> container; typically not called directly
     *
     *  Mapping_Factory::sThe is the factory Mapping's constructors use: assign to it to change their backend.
     *
     *  \note   \em Thread-Safety   <a href="Thread-Safety.md#Internally-Synchronized-Thread-Safety">Internally-Synchronized-Thread-Safety</a>
     *
     *  \note   Mapping_Factory<K,P> makes up its own default comparer, and so can use order mappings, like Mapping_stdmap, whereas
     *          Mapping_Factory<K,P,E> - since it takes an equals comparer - is restricted to backends that work with an equals comparer.
     */
    template <typename KEY_TYPE, typename VALUE_TYPE, IEqualsComparer<KEY_TYPE> KEY_EQUALS_COMPARER = equal_to<KEY_TYPE>>
    class Mapping_Factory {
    public:
        static_assert (not is_reference_v<KEY_TYPE> and not is_reference_v<VALUE_TYPE> and not is_reference_v<KEY_EQUALS_COMPARER>,
                       "typically if this fails its because a (possibly indirect) caller forgot to use forward<TTT>(), or remove_cvref_t");

    public:
        /**
         *  The type of object produced by the factory.
         */
        using ConstructedType = Mapping<KEY_TYPE, VALUE_TYPE>;

    public:
        /**
         *  Function type to create an Mapping object. A plain function pointer (a lambda capturing nothing converts to one), so a factory
         *  is replaced with one atomic store, and used with one atomic load.
         */
        using FactoryFunctionType = ConstructedType (*) (const KEY_EQUALS_COMPARER& keyEqualsComparer);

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
        constexpr Mapping_Factory ();
        constexpr Mapping_Factory (const Hints& hints);
        constexpr Mapping_Factory (FactoryFunctionType f);
        Mapping_Factory (const Mapping_Factory& src);

    public:
        /**
         *  Replaces this factory's function. Internally synchronized (one atomic store): safe at any time, from any thread,
         *  even while others use this one - a container being constructed meanwhile gets the old one's backend, or the new one's.
         */
        nonvirtual Mapping_Factory& operator= (const Mapping_Factory& rhs);

    public:
        /**
         *  The factory Mapping's constructors use. Assign to it to change their backend - from any thread, at any time.
         *  constinit, so usable before main ().
         */
        static Mapping_Factory sThe;

    public:
        /**
         *  You can call this directly, but there is no need, as the Mapping<T> CTOR does so automatically.
         */
        nonvirtual ConstructedType operator() (const KEY_EQUALS_COMPARER& keyEqualsComparer) const;

    private:
        atomic<FactoryFunctionType> fFactory_{nullptr}; // null: Stroika's choice of backend (MakeDefault_<true>)

    private:
        // Stroika's choice of backend - the hint (Hints::fOptimizeForLookupSpeedOverUpdateSpeed) as the template argument: it
        // matters only for a comparer that allows neither hashing nor ordering
        template <bool OPTIMIZE_FOR_LOOKUP_SPEED_OVER_UPDATE_SPEED>
        static ConstructedType MakeDefault_ (const KEY_EQUALS_COMPARER& keyEqualsComparer);

    public:
        // DEPRECATED - kept only so code written for older Stroika versions keeps compiling
        [[deprecated ("Since Stroika v3.0d26 - use sThe")]] static const Mapping_Factory& Default ();
        [[deprecated ("Since Stroika v3.0d26 - assign to sThe")]] static void Register (const optional<Mapping_Factory>& f = nullopt);
    };

}

/*
 ********************************************************************************
 ******************************* Implementation Details *************************
 ********************************************************************************
 */
#include "Mapping_Factory.inl"

#endif /*_Stroika_Foundation_Containers_Concrete_Mapping_Factory_h_ */
