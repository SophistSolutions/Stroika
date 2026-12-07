/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#include "Stroika/Foundation/Containers/Concrete/Stack_LinkedList.h"

namespace Stroika::Foundation::Containers::Concrete {
    // avoid issue with #include deadly embrace
    template <typename T>
    class Stack_LinkedList;
}
namespace Stroika::Foundation::Containers::Factory {

    /*
     ********************************************************************************
     ******************************* Stack_Factory<T> *******************************
     ********************************************************************************
     */

    template <typename T>
    constexpr Stack_Factory<T>::Stack_Factory (FactoryFunctionType f)
        : fFactory_{f}
    {
    }
    template <typename T>
    constexpr Stack_Factory<T>::Stack_Factory ()
        : Stack_Factory{Hints{}}
    {
    }
    template <typename T>
    constexpr Stack_Factory<T>::Stack_Factory ([[maybe_unused]] const Hints& hints)
        : Stack_Factory{nullptr}
    {
    }
    template <typename T>
    inline auto Stack_Factory<T>::operator() () const -> ConstructedType
    {
        if (FactoryFunctionType f = fFactory_.load (); f == nullptr) [[likely]] {
            static const auto kDefault_ = Concrete::Stack_LinkedList<T>{}; // some stacks remain empty, so why not share them...
            return kDefault_;
        }
        else {
            return f ();
        }
    }
    template <typename T>
    template <typename IT>
    auto Stack_Factory<T>::operator() (IT&& start, IT&& end) const -> ConstructedType
    {
        if (FactoryFunctionType f = fFactory_.load (); f == nullptr) [[likely]] {
            return Concrete::Stack_LinkedList<T>{forward<IT> (start), forward<IT> (end)};
        }
        else {
            ConstructedType r = f ();
            vector<T>       tmp;
            copy (forward<IT> (start), forward<IT> (end), back_inserter (tmp));
            for (auto ri = tmp.rbegin (); ri != tmp.rend (); ++ri) {
                r.Push (*ri);
            }
            return r;
        }
    }
    template <typename T>
    inline Stack_Factory<T>::Stack_Factory (const Stack_Factory& src)
        : fFactory_{src.fFactory_.load ()}
    {
    }
    template <typename T>
    inline auto Stack_Factory<T>::operator= (const Stack_Factory& rhs) -> Stack_Factory&
    {
        fFactory_.store (rhs.fFactory_.load ());
        return *this;
    }
    template <typename T>
    constinit Stack_Factory<T> Stack_Factory<T>::sThe;

    /*
     ********************************************************************************
     ***************************** DEPRECATED BELOW *********************************
     ********************************************************************************
     */

    template <typename T>
    inline auto Stack_Factory<T>::Default () -> const Stack_Factory&
    {
        return sThe;
    }
    template <typename T>
    void Stack_Factory<T>::Register (const optional<Stack_Factory>& f)
    {
        sThe = f.value_or (Stack_Factory{});
    }

}
