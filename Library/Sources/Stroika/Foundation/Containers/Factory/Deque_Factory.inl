/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#include "Stroika/Foundation/Containers/Concrete/Deque_DoublyLinkedList.h"

namespace Stroika::Foundation::Containers::Concrete {
    // avoid issue with #include deadly embrace
    template <typename T>
    class Deque_DoublyLinkedList;
}
namespace Stroika::Foundation::Containers::Factory {

    /*
     ********************************************************************************
     ******************************* Deque_Factory<T> *******************************
     ********************************************************************************
     */

    template <typename T>
    constexpr Deque_Factory<T>::Deque_Factory (FactoryFunctionType f)
        : fFactory_{f}
    {
    }
    template <typename T>
    constexpr Deque_Factory<T>::Deque_Factory ()
        : Deque_Factory{Hints{}}
    {
    }
    template <typename T>
    constexpr Deque_Factory<T>::Deque_Factory ([[maybe_unused]] const Hints& hints)
        : Deque_Factory{[] () -> FactoryFunctionType {
            // @todo some alternatives
            return [] () -> ConstructedType { return Concrete::Deque_DoublyLinkedList<T>{}; };
        }()}
    {
    }
    template <typename T>
    inline auto Deque_Factory<T>::operator() () const -> ConstructedType
    {
        return fFactory_.load () ();
    }
    template <typename T>
    inline Deque_Factory<T>::Deque_Factory (const Deque_Factory& src)
        : fFactory_{src.fFactory_.load ()}
    {
    }
    template <typename T>
    inline auto Deque_Factory<T>::operator= (const Deque_Factory& rhs) -> Deque_Factory&
    {
        fFactory_.store (rhs.fFactory_.load ());
        return *this;
    }
    template <typename T>
    constinit Deque_Factory<T> Deque_Factory<T>::sThe;

    /*
     ********************************************************************************
     ***************************** DEPRECATED BELOW *********************************
     ********************************************************************************
     */

    template <typename T>
    inline auto Deque_Factory<T>::Default () -> const Deque_Factory&
    {
        return sThe;
    }
    template <typename T>
    void Deque_Factory<T>::Register (const optional<Deque_Factory>& f)
    {
        sThe = f.value_or (Deque_Factory{});
    }

}
