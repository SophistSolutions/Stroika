/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#ifndef _Stroika_Foundation_Containers_Concrete_SparseDataHyperRectangle_Factory_h_
#define _Stroika_Foundation_Containers_Concrete_SparseDataHyperRectangle_Factory_h_

#include "Stroika/Foundation/StroikaPreComp.h"

#include <atomic>
#include <optional>

#include "Stroika/Foundation/Common/TypeHints.h"

/**
 *  \file
 */

namespace Stroika::Foundation::Containers {
    template <typename T, typename... INDEXES>
    class SparseDataHyperRectangle;
}

namespace Stroika::Foundation::Containers::Factory {

    /**
     *  \brief   Singleton factory object - Used to create the default backend implementation of a SparseDataHyperRectangle<> container; typically not called directly
     *
     *  SparseDataHyperRectangle_Factory::sThe is the factory SparseDataHyperRectangle's constructors use: assign to it to change their backend.
     *
     *  \note   \em Thread-Safety   <a href="Thread-Safety.md#Internally-Synchronized-Thread-Safety">Internally-Synchronized-Thread-Safety</a>
     */
    template <typename T, typename... INDEXES>
    class SparseDataHyperRectangle_Factory {
    public:
        /**
         *  The type of object produced by the factory.
         */
        using ConstructedType = SparseDataHyperRectangle<T, INDEXES...>;

    public:
        /**
         *  Function type to create an ConstructedType object. A plain function pointer (a lambda capturing nothing converts to one), so a factory
         *  is replaced with one atomic store, and used with one atomic load.
         */
        using FactoryFunctionType = ConstructedType (*) (Common::ArgByValueType<T> defaultItem);

    public:
        /**
         */
        struct Hints {};

    public:
        /**
         *  Construct a factory for producing new ConstructedType objects: the default makes Stroika's choice of backend,
         *  as Hints{} does; or give a function to make one.
         */
        constexpr SparseDataHyperRectangle_Factory ();
        constexpr SparseDataHyperRectangle_Factory (const Hints& hints);
        constexpr SparseDataHyperRectangle_Factory (FactoryFunctionType f);
        SparseDataHyperRectangle_Factory (const SparseDataHyperRectangle_Factory& src);

    public:
        /**
         *  Replaces this factory's function. Internally synchronized (one atomic store): safe at any time, from any thread,
         *  even while others use this one - a container being constructed meanwhile gets the old one's backend, or the new one's.
         */
        nonvirtual SparseDataHyperRectangle_Factory& operator= (const SparseDataHyperRectangle_Factory& rhs);

    public:
        /**
         *  The factory SparseDataHyperRectangle's constructors use. Assign to it to change their backend - from any thread, at any time.
         *  constinit, so usable before main ().
         */
        static SparseDataHyperRectangle_Factory sThe;

    public:
        /**
         *  You can call this directly, but there is no need, as the SparseDataHyperRectangle<T, INDEXES...> CTOR does so automatically.
         */
        nonvirtual ConstructedType operator() (Common::ArgByValueType<T> defaultItem = {}) const;

    private:
        atomic<FactoryFunctionType> fFactory_{nullptr}; // null: Stroika's choice of backend

    public:
        // DEPRECATED - kept only so code written for older Stroika versions keeps compiling
        [[deprecated ("Since Stroika v3.0d26 - use sThe")]] static const SparseDataHyperRectangle_Factory& Default ();
        [[deprecated ("Since Stroika v3.0d26 - assign to sThe")]] static void Register (const optional<SparseDataHyperRectangle_Factory>& f = nullopt);
    };

}

/*
 ********************************************************************************
 ******************************* Implementation Details *************************
 ********************************************************************************
 */
#include "SparseDataHyperRectangle_Factory.inl"

#endif /*_Stroika_Foundation_Containers_Concrete_SparseDataHyperRectangle_Factory_h_ */
