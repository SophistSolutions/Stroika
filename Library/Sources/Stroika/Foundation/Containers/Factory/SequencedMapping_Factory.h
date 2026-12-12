/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#ifndef _Stroika_Foundation_Containers_Concrete_SequencedMapping_Factory_h_
#define _Stroika_Foundation_Containers_Concrete_SequencedMapping_Factory_h_

#include "Stroika/Foundation/StroikaPreComp.h"

#include <atomic>
#include <functional>
#include <type_traits>

#include "Stroika/Foundation/Common/Compare.h"

/**
 *  \file
 */

namespace Stroika::Foundation::Containers {
    template <typename KEY_TYPE, typename MAPPED_VALUE_TYPE>
    class SequencedMapping;
}

namespace Stroika::Foundation::Containers::Factory {

    using Common::IEqualsComparer;

    /**
     *  \brief   Singleton factory object - Used to create the default backend implementation of a SequencedMapping<> container; typically not called directly
     *
     *  SequencedMapping_Factory::sThe is the factory SequencedMapping's constructors use: assign to it to change their backend.
     *
     *  Stroika's choice is a Concrete::SequencedMapping_HashTable, hashing keys with std::hash where the comparer is equal_to<KEY_TYPE>
     *  and std::hash knows KEY_TYPE. For any other comparer no hasher is known to agree with it, so it hashes every key alike: a lookup
     *  then compares keys one by one, as Mapping_Array's does. For hashed lookup with such a comparer, construct a
     *  SequencedMapping_HashTable with a hasher that agrees with it.
     *
     *  \note   \em Thread-Safety   <a href="Thread-Safety.md#Internally-Synchronized-Thread-Safety">Internally-Synchronized-Thread-Safety</a>
     */
    template <typename KEY_TYPE, typename VALUE_TYPE, IEqualsComparer<KEY_TYPE> KEY_EQUALS_COMPARER = equal_to<KEY_TYPE>>
    class SequencedMapping_Factory {
    public:
        static_assert (not is_reference_v<KEY_TYPE> and not is_reference_v<VALUE_TYPE> and not is_reference_v<KEY_EQUALS_COMPARER>,
                       "typically if this fails its because a (possibly indirect) caller forgot to use forward<>(), or remove_cvref_t");

    public:
        /**
         *  The type of object produced by the factory.
         */
        using ConstructedType = SequencedMapping<KEY_TYPE, VALUE_TYPE>;

    public:
        /**
         *  Function type to create an ConstructedType object. A plain function pointer (a lambda capturing nothing converts to one), so a factory
         *  is replaced with one atomic store, and used with one atomic load.
         */
        using FactoryFunctionType = ConstructedType (*) (const KEY_EQUALS_COMPARER& keyEqualsComparer);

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
        constexpr SequencedMapping_Factory ();
        constexpr SequencedMapping_Factory (const Hints& hints);
        constexpr SequencedMapping_Factory (FactoryFunctionType f);
        SequencedMapping_Factory (const SequencedMapping_Factory& src);

    public:
        /**
         *  Replaces this factory's function. Internally synchronized (one atomic store): safe at any time, from any thread,
         *  even while others use this one - a container being constructed meanwhile gets the old one's backend, or the new one's.
         */
        nonvirtual SequencedMapping_Factory& operator= (const SequencedMapping_Factory& rhs);

    public:
        /**
         *  The factory SequencedMapping's constructors use. Assign to it to change their backend - from any thread, at any time.
         *  constinit, so usable before main ().
         */
        static SequencedMapping_Factory sThe;

    public:
        /**
         *  You can call this directly, but there is no need, as the SequencedMapping<> CTOR does so automatically.
         */
        nonvirtual ConstructedType operator() (const KEY_EQUALS_COMPARER& keyEqualsComparer = {}) const;

    private:
        atomic<FactoryFunctionType> fFactory_{nullptr}; // each constructor sets it - Hints{} to Stroika's choice of backend

    private:
        // agrees with every equals comparer (equal keys hash alike), so any comparer can use the hashed backend - each lookup
        // comparing keys one by one
        struct HashesAllAlike_ {
            constexpr size_t operator() ([[maybe_unused]] const KEY_TYPE& key) const noexcept
            {
                return 0;
            }
        };
    };

}

/*
 ********************************************************************************
 ******************************* Implementation Details *************************
 ********************************************************************************
 */
#include "SequencedMapping_Factory.inl"

#endif /*_Stroika_Foundation_Containers_Concrete_SequencedMapping_Factory_h_ */
