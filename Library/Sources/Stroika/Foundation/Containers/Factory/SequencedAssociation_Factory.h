/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#ifndef _Stroika_Foundation_Containers_Concrete_SequencedAssociation_Factory_h_
#define _Stroika_Foundation_Containers_Concrete_SequencedAssociation_Factory_h_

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
    class SequencedAssociation;
}

namespace Stroika::Foundation::Containers::Factory {

    using Common::IEqualsComparer;

    /**
     *  \brief   Singleton factory object - Used to create the default backend implementation of a SequencedAssociation<> container; typically not called directly
     *
     *  SequencedAssociation_Factory::sThe is the factory SequencedAssociation's constructors use: assign to it to change their backend.
     *
     *  Stroika's choice is a Concrete::SequencedAssociation_Array, for any key comparer: an Add appends, and a lookup compares the keys
     *  one by one - quick for the few elements of a form or a request's header lines.
     *
     *  \note   \em Thread-Safety   <a href="Thread-Safety.md#Internally-Synchronized-Thread-Safety">Internally-Synchronized-Thread-Safety</a>
     */
    template <typename KEY_TYPE, typename VALUE_TYPE, IEqualsComparer<KEY_TYPE> KEY_EQUALS_COMPARER = equal_to<KEY_TYPE>>
    class SequencedAssociation_Factory {
    public:
        static_assert (not is_reference_v<KEY_TYPE> and not is_reference_v<VALUE_TYPE> and not is_reference_v<KEY_EQUALS_COMPARER>,
                       "typically if this fails its because a (possibly indirect) caller forgot to use forward<>(), or remove_cvref_t");

    public:
        /**
         *  The type of object produced by the factory.
         */
        using ConstructedType = SequencedAssociation<KEY_TYPE, VALUE_TYPE>;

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
        constexpr SequencedAssociation_Factory ();
        constexpr SequencedAssociation_Factory (const Hints& hints);
        constexpr SequencedAssociation_Factory (FactoryFunctionType f);
        SequencedAssociation_Factory (const SequencedAssociation_Factory& src);

    public:
        /**
         *  Replaces this factory's function. Internally synchronized (one atomic store): safe at any time, from any thread,
         *  even while others use this one - a container being constructed meanwhile gets the old one's backend, or the new one's.
         */
        nonvirtual SequencedAssociation_Factory& operator= (const SequencedAssociation_Factory& rhs);

    public:
        /**
         *  The factory SequencedAssociation's constructors use. Assign to it to change their backend - from any thread, at any time.
         *  constinit, so usable before main ().
         */
        static SequencedAssociation_Factory sThe;

    public:
        /**
         *  You can call this directly, but there is no need, as the SequencedAssociation<> CTOR does so automatically.
         */
        nonvirtual ConstructedType operator() (const KEY_EQUALS_COMPARER& keyEqualsComparer = {}) const;

    private:
        atomic<FactoryFunctionType> fFactory_{nullptr}; // each constructor sets it - Hints{} to Stroika's choice of backend
    };

}

/*
 ********************************************************************************
 ******************************* Implementation Details *************************
 ********************************************************************************
 */
#include "SequencedAssociation_Factory.inl"

#endif /*_Stroika_Foundation_Containers_Concrete_SequencedAssociation_Factory_h_ */
