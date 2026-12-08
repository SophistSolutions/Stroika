/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#ifndef _Stroika_Foundation_Containers_Concrete_KeyedCollection_Factory_h_
#define _Stroika_Foundation_Containers_Concrete_KeyedCollection_Factory_h_

#include "Stroika/Foundation/StroikaPreComp.h"

#include <atomic>
#include <functional>
#include <optional>
#include <type_traits>

/**
 *  \file
 */

namespace Stroika::Foundation::Containers {
    template <typename T, typename KEY_TYPE, typename TRAITS>
    class KeyedCollection;
}

namespace Stroika::Foundation::Containers::Factory {

    /**
     *  \brief   Singleton factory object - Used to create the default backend implementation of a KeyedCollection<> container; typically not called directly
     *
     *  KeyedCollection_Factory::sThe is the factory KeyedCollection's constructors use: assign to it to change their backend.
     *
     *  \note   \em Thread-Safety   <a href="Thread-Safety.md#Internally-Synchronized-Thread-Safety">Internally-Synchronized-Thread-Safety</a>
     */
    template <typename T, typename KEY_TYPE, typename TRAITS, typename KEY_EQUALS_COMPARER = equal_to<KEY_TYPE>>
    class KeyedCollection_Factory {
    public:
        static_assert (not is_reference_v<T> and not is_reference_v<KEY_TYPE> and not is_reference_v<KEY_EQUALS_COMPARER>,
                       "typically if this fails its because a (possibly indirect) caller forgot to use forward<TTT>(), or remove_cvref_t");

    public:
        /**
         *  The type of object produced by the factory.
         */
        using ConstructedType = KeyedCollection<T, KEY_TYPE, TRAITS>;

    public:
        using KeyExtractorType = typename ConstructedType::KeyExtractorType;

    public:
        /**
         *  Function type to create an ConstructedType object. A plain function pointer (a lambda capturing nothing converts to one), so a factory
         *  is replaced with one atomic store, and used with one atomic load.
         */
        using FactoryFunctionType = ConstructedType (*) (const KeyExtractorType& keyExtractor, const KEY_EQUALS_COMPARER& keyComparer);

    public:
        /**
         *  Hints can be used in factory constructor to guide the choice of the best container implementation/backend.
         */
        struct Hints {
            /**
             */
            optional<bool> fOptimizeForLookupSpeedOverUpdateSpeed;
        };

    public:
        /**
         *  Construct a factory for producing new ConstructedType objects: the default makes Stroika's choice of backend,
         *  as Hints{} does; or give a function to make one.
         */
        constexpr KeyedCollection_Factory ();
        constexpr KeyedCollection_Factory (const Hints& hints);
        constexpr KeyedCollection_Factory (FactoryFunctionType f);
        KeyedCollection_Factory (const KeyedCollection_Factory& src);

    public:
        /**
         *  Replaces this factory's function. Internally synchronized (one atomic store): safe at any time, from any thread,
         *  even while others use this one - a container being constructed meanwhile gets the old one's backend, or the new one's.
         */
        nonvirtual KeyedCollection_Factory& operator= (const KeyedCollection_Factory& rhs);

    public:
        /**
         *  The factory KeyedCollection's constructors use. Assign to it to change their backend - from any thread, at any time.
         *  constinit, so usable before main ().
         */
        static KeyedCollection_Factory sThe;

    public:
        /**
         *  You can call this directly, but there is no need, as the KeyedCollection<T,TRAITS> CTOR does so automatically.
         */
        nonvirtual ConstructedType operator() (const KeyExtractorType& keyExtractor, const KEY_EQUALS_COMPARER& keyComparer) const;

    private:
        atomic<FactoryFunctionType> fFactory_{nullptr}; // null: Stroika's choice of backend

    public:
        // DEPRECATED - kept only so code written for older Stroika versions keeps compiling
        [[deprecated ("Since Stroika v3.0d26 - use sThe")]] static const KeyedCollection_Factory& Default ();
        [[deprecated ("Since Stroika v3.0d26 - assign to sThe")]] static void Register (const optional<KeyedCollection_Factory>& f = nullopt);
    };

}

/*
 ********************************************************************************
 ******************************* Implementation Details *************************
 ********************************************************************************
 */
#include "KeyedCollection_Factory.inl"

#endif /*_Stroika_Foundation_Containers_Concrete_KeyedCollection_Factory_h_ */
