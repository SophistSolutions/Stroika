/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#ifndef _Stroika_Foundation_Containers_Concrete_SortedKeyedCollection_Factory_h_
#define _Stroika_Foundation_Containers_Concrete_SortedKeyedCollection_Factory_h_

#include "Stroika/Foundation/StroikaPreComp.h"

#include <atomic>
#include <functional>
#include <optional>

#include "Stroika/Foundation/Common/Compare.h"

/**
 *  \file
 */

namespace Stroika::Foundation::Containers {
    template <typename T, typename KEY_TYPE, typename TRAITS>
    class SortedKeyedCollection;
}

namespace Stroika::Foundation::Containers::Factory {

    using Common::ITotallyOrderingComparer;

    /**
     *  \brief   Singleton factory object - Used to create the default backend implementation of a Collection<> container; typically not called directly
     *
     *  SortedKeyedCollection_Factory::sThe is the factory SortedKeyedCollection's constructors use: assign to it to change their backend.
     *
     *  \note   \em Thread-Safety   <a href="Thread-Safety.md#Internally-Synchronized-Thread-Safety">Internally-Synchronized-Thread-Safety</a>
     */
    template <typename T, typename KEY_TYPE, typename TRAITS, ITotallyOrderingComparer<KEY_TYPE> KEY_COMPARER = less<KEY_TYPE>>
    class SortedKeyedCollection_Factory {
    public:
        /**
         *  The type of object produced by the factory.
         */
        using ConstructedType = SortedKeyedCollection<T, KEY_TYPE, TRAITS>;

    public:
        using KeyExtractorType = typename ConstructedType::KeyExtractorType;

    public:
        /**
         *  Function type to create an ConstructedType object. A plain function pointer (a lambda capturing nothing converts to one), so a factory
         *  is replaced with one atomic store, and used with one atomic load.
         */
        using FactoryFunctionType = ConstructedType (*) (const KeyExtractorType& keyExtractor, const KEY_COMPARER& keyComparer);

    public:
        /**
         *  Hints can be used in factory constructor to guide the choice of the best container implementation/backend.
         */
        struct Hints {};

    public:
        /**
         *  Construct a factory for producing new ConstructedType objects: the default makes Stroika's choice of backend,
         *  as Hints{} does; or give a function to make one.
         */
        constexpr SortedKeyedCollection_Factory ();
        constexpr SortedKeyedCollection_Factory (const Hints& hints);
        constexpr SortedKeyedCollection_Factory (FactoryFunctionType f);
        SortedKeyedCollection_Factory (const SortedKeyedCollection_Factory& src);

    public:
        /**
         *  Replaces this factory's function. Internally synchronized (one atomic store): safe at any time, from any thread,
         *  even while others use this one - a container being constructed meanwhile gets the old one's backend, or the new one's.
         */
        nonvirtual SortedKeyedCollection_Factory& operator= (const SortedKeyedCollection_Factory& rhs);

    public:
        /**
         *  The factory SortedKeyedCollection's constructors use. Assign to it to change their backend - from any thread, at any time.
         *  constinit, so usable before main ().
         */
        static SortedKeyedCollection_Factory sThe;

    public:
        /**
         *  You can call this directly, but there is no need, as the SortedKeyedCollection<> CTOR does so automatically.
         */
        nonvirtual ConstructedType operator() (const KeyExtractorType& keyExtractor = {}, const KEY_COMPARER& keyComparer = {}) const;

    private:
        atomic<FactoryFunctionType> fFactory_{nullptr}; // null: Stroika's choice of backend

    public:
        // DEPRECATED - kept only so code written for older Stroika versions keeps compiling
        [[deprecated ("Since Stroika v3.0d26 - use sThe")]] static const SortedKeyedCollection_Factory& Default ();
        [[deprecated ("Since Stroika v3.0d26 - assign to sThe")]] static void Register (const optional<SortedKeyedCollection_Factory>& f = nullopt);
    };

}

/*
 ********************************************************************************
 ******************************* Implementation Details *************************
 ********************************************************************************
 */
#include "SortedKeyedCollection_Factory.inl"

#endif /*_Stroika_Foundation_Containers_Concrete_SortedKeyedCollection_Factory_h_ */
