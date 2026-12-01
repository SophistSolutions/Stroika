/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#include "Stroika/Foundation/Containers/Concrete/DenseDataHyperRectangle_Vector.h"

namespace Stroika::Foundation::Containers::Concrete {
    template <typename T, typename... INDEXES>
    class DenseDataHyperRectangle_Vector;
}

namespace Stroika::Foundation::Containers::Factory {

    /*
     ********************************************************************************
     ******************** DenseDataHyperRectangle_Factory<T> ************************
     ********************************************************************************
     */

    template <typename T, typename... INDEXES>
    constexpr DenseDataHyperRectangle_Factory<T, INDEXES...>::DenseDataHyperRectangle_Factory (FactoryFunctionType f)
        : fFactory_{f}
    {
    }
    template <typename T, typename... INDEXES>
    constexpr DenseDataHyperRectangle_Factory<T, INDEXES...>::DenseDataHyperRectangle_Factory ()
        : DenseDataHyperRectangle_Factory{Hints{}}
    {
    }
    template <typename T, typename... INDEXES>
    constexpr DenseDataHyperRectangle_Factory<T, INDEXES...>::DenseDataHyperRectangle_Factory ([[maybe_unused]] const Hints& hints)
        : DenseDataHyperRectangle_Factory{[] () -> FactoryFunctionType {
            return [] (INDEXES... dimensions) -> ConstructedType {
                return Concrete::DenseDataHyperRectangle_Vector<T, INDEXES...>{forward<INDEXES> (dimensions)...};
            };
        }()}
    {
    }
    template <typename T, typename... INDEXES>
    inline auto DenseDataHyperRectangle_Factory<T, INDEXES...>::operator() (INDEXES... dimensions) const -> ConstructedType
    {
        return fFactory_.load () (forward<INDEXES> (dimensions)...);
    }
    template <typename T, typename... INDEXES>
    inline DenseDataHyperRectangle_Factory<T, INDEXES...>::DenseDataHyperRectangle_Factory (const DenseDataHyperRectangle_Factory& src)
        : fFactory_{src.fFactory_.load ()}
    {
    }
    template <typename T, typename... INDEXES>
    inline auto DenseDataHyperRectangle_Factory<T, INDEXES...>::operator= (const DenseDataHyperRectangle_Factory& rhs)
        -> DenseDataHyperRectangle_Factory&
    {
        fFactory_.store (rhs.fFactory_.load ());
        return *this;
    }
    template <typename T, typename... INDEXES>
    constinit DenseDataHyperRectangle_Factory<T, INDEXES...> DenseDataHyperRectangle_Factory<T, INDEXES...>::sThe;

    /*
     ********************************************************************************
     ***************************** DEPRECATED BELOW *********************************
     ********************************************************************************
     */

    template <typename T, typename... INDEXES>
    inline auto DenseDataHyperRectangle_Factory<T, INDEXES...>::Default () -> const DenseDataHyperRectangle_Factory&
    {
        return sThe;
    }
    template <typename T, typename... INDEXES>
    void DenseDataHyperRectangle_Factory<T, INDEXES...>::Register (const optional<DenseDataHyperRectangle_Factory>& f)
    {
        sThe = f.value_or (DenseDataHyperRectangle_Factory{});
    }

}
