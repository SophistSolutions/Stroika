/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#include "Stroika/Foundation/Containers/Concrete/Sequence_Array.h"

namespace Stroika::Foundation::Containers::Concrete {
    // avoid issue with #include deadly embrace
    template <typename T>
    class Sequence_Array;
}
namespace Stroika::Foundation::Containers::Factory {

    /*
     ********************************************************************************
     **************************** Sequence_Factory<T> *******************************
     ********************************************************************************
     */

    template <typename T>
    constexpr Sequence_Factory<T>::Sequence_Factory (FactoryFunctionType f)
        : fFactory_{f}
    {
    }
    template <typename T>
    constexpr Sequence_Factory<T>::Sequence_Factory ()
        : Sequence_Factory{Hints{}}
    {
    }
    template <typename T>
    constexpr Sequence_Factory<T>::Sequence_Factory ([[maybe_unused]] const Hints& hints)
        : Sequence_Factory{nullptr}
    {
    }
    template <typename T>
    inline auto Sequence_Factory<T>::operator() () const -> ConstructedType
    {
        if (FactoryFunctionType f = fFactory_.load (); f == nullptr) {
            // Sequence_Array not always the best. Linked list can perform better for some uses,
            // but not clear how best to characterize them in hints --LGP 2023-04-19
            static const auto kDefault_ = Concrete::Sequence_Array<T>{}; // internal call to CloneEmpty if ever added to, but some sequences are empty, so why not share
            return kDefault_;
        }
        else {
            return f ();
        }
    }
    template <typename T>
    inline Sequence_Factory<T>::Sequence_Factory (const Sequence_Factory& src)
        : fFactory_{src.fFactory_.load ()}
    {
    }
    template <typename T>
    inline auto Sequence_Factory<T>::operator= (const Sequence_Factory& rhs) -> Sequence_Factory&
    {
        fFactory_.store (rhs.fFactory_.load ());
        return *this;
    }
    template <typename T>
    constinit Sequence_Factory<T> Sequence_Factory<T>::sThe;

    /*
     ********************************************************************************
     ***************************** DEPRECATED BELOW *********************************
     ********************************************************************************
     */

    template <typename T>
    inline auto Sequence_Factory<T>::Default () -> const Sequence_Factory&
    {
        return sThe;
    }
    template <typename T>
    void Sequence_Factory<T>::Register (const optional<Sequence_Factory>& f)
    {
        sThe = f.value_or (Sequence_Factory{});
    }

}
