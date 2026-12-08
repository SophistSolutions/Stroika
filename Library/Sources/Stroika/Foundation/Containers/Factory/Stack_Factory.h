/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#ifndef _Stroika_Foundation_Containers_Concrete_Stack_Factory_h_
#define _Stroika_Foundation_Containers_Concrete_Stack_Factory_h_

#include "Stroika/Foundation/StroikaPreComp.h"

#include <atomic>
#include <optional>

/**
 *  \file
 */

namespace Stroika::Foundation::Containers {
    template <typename T>
    class Stack;
}

namespace Stroika::Foundation::Containers::Factory {

    /**
     *  \brief   Singleton factory object - Used to create the default backend implementation of a Stack<> container; typically not called directly
     *
     *  Stack_Factory::sThe is the factory Stack's constructors use: assign to it to change their backend.
     *
     *  \note   \em Thread-Safety   <a href="Thread-Safety.md#Internally-Synchronized-Thread-Safety">Internally-Synchronized-Thread-Safety</a>
     */
    template <typename T>
    class Stack_Factory {
    public:
        static_assert (not is_reference_v<T>,
                       "typically if this fails its because a (possibly indirect) caller forgot to use forward<>(), or remove_cvref_t");

    public:
        /**
         *  The type of object produced by the factory.
         */
        using ConstructedType = Stack<T>;

    public:
        /**
         *  Function type to create an ConstructedType object. A plain function pointer (a lambda capturing nothing converts to one), so a factory
         *  is replaced with one atomic store, and used with one atomic load.
         */
        using FactoryFunctionType = ConstructedType (*) ();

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
        constexpr Stack_Factory ();
        constexpr Stack_Factory (const Hints& hints);
        constexpr Stack_Factory (FactoryFunctionType f);
        Stack_Factory (const Stack_Factory& src);

    public:
        /**
         *  Replaces this factory's function. Internally synchronized (one atomic store): safe at any time, from any thread,
         *  even while others use this one - a container being constructed meanwhile gets the old one's backend, or the new one's.
         */
        nonvirtual Stack_Factory& operator= (const Stack_Factory& rhs);

    public:
        /**
         *  The factory Stack's constructors use. Assign to it to change their backend - from any thread, at any time.
         *  constinit, so usable before main ().
         */
        static Stack_Factory sThe;

    public:
        /**
         *  You can call this directly, but there is no need, as the Stack<T> CTOR does so automatically.
         */
        nonvirtual ConstructedType operator() () const;
        template <typename IT>
        nonvirtual ConstructedType operator() (IT&& start, IT&& end) const;

    private:
        atomic<FactoryFunctionType> fFactory_{nullptr}; // null: Stroika's choice of backend

    public:
        // DEPRECATED - kept only so code written for older Stroika versions keeps compiling
        [[deprecated ("Since Stroika v3.0d26 - use sThe")]] static const Stack_Factory& Default ();
        [[deprecated ("Since Stroika v3.0d26 - assign to sThe")]] static void Register (const optional<Stack_Factory>& f = nullopt);
    };

}

/*
 ********************************************************************************
 ******************************* Implementation Details *************************
 ********************************************************************************
 */
#include "Stack_Factory.inl"

#endif /*_Stroika_Foundation_Containers_Concrete_Stack_Factory_h_ */
