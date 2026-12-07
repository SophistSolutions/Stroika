/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#include "Stroika/Foundation/Containers/Concrete/Queue_DoublyLinkedList.h"

namespace Stroika::Foundation::Containers::Concrete {
    // avoid issue with #include deadly embrace
    template <typename T>
    class Queue_DoublyLinkedList;
}
namespace Stroika::Foundation::Containers::Factory {

    /*
     ********************************************************************************
     ******************************* Queue_Factory<T> *******************************
     ********************************************************************************
     */

    template <typename T>
    constexpr Queue_Factory<T>::Queue_Factory (FactoryFunctionType f)
        : fFactory_{f}
    {
    }
    template <typename T>
    constexpr Queue_Factory<T>::Queue_Factory ()
        : Queue_Factory{Hints{}}
    {
    }
    template <typename T>
    constexpr Queue_Factory<T>::Queue_Factory ([[maybe_unused]] const Hints& hints)
        : Queue_Factory{[] () -> FactoryFunctionType {
            // @todo could use array impl due to better locality
            return [] () -> ConstructedType { return Concrete::Queue_DoublyLinkedList<T>{}; };
        }()}
    {
    }
    template <typename T>
    inline auto Queue_Factory<T>::operator() () const -> ConstructedType
    {
        return fFactory_.load () ();
    }
    template <typename T>
    inline Queue_Factory<T>::Queue_Factory (const Queue_Factory& src)
        : fFactory_{src.fFactory_.load ()}
    {
    }
    template <typename T>
    inline auto Queue_Factory<T>::operator= (const Queue_Factory& rhs) -> Queue_Factory&
    {
        fFactory_.store (rhs.fFactory_.load ());
        return *this;
    }
    template <typename T>
    constinit Queue_Factory<T> Queue_Factory<T>::sThe;

    /*
     ********************************************************************************
     ***************************** DEPRECATED BELOW *********************************
     ********************************************************************************
     */

    template <typename T>
    inline auto Queue_Factory<T>::Default () -> const Queue_Factory&
    {
        return sThe;
    }
    template <typename T>
    void Queue_Factory<T>::Register (const optional<Queue_Factory>& f)
    {
        sThe = f.value_or (Queue_Factory{});
    }

}
