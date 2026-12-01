/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#include "Stroika/Foundation/Containers/Concrete/SparseDataHyperRectangle_stdmap.h"

namespace Stroika::Foundation::Containers::Concrete {

    template <typename T, typename... INDEXES>
    class SparseDataHyperRectangle_stdmap;
}

namespace Stroika::Foundation::Containers::Factory {

    /*
     ********************************************************************************
     ************************ SparseDataHyperRectangle_Factory<T> *******************
     ********************************************************************************
     */

    template <typename T, typename... INDEXES>
    constexpr SparseDataHyperRectangle_Factory<T, INDEXES...>::SparseDataHyperRectangle_Factory (FactoryFunctionType f)
        : fFactory_{f}
    {
    }
    template <typename T, typename... INDEXES>
    constexpr SparseDataHyperRectangle_Factory<T, INDEXES...>::SparseDataHyperRectangle_Factory ()
        : SparseDataHyperRectangle_Factory{Hints{}}
    {
    }
    template <typename T, typename... INDEXES>
    constexpr SparseDataHyperRectangle_Factory<T, INDEXES...>::SparseDataHyperRectangle_Factory ([[maybe_unused]] const Hints& hints)
        : SparseDataHyperRectangle_Factory{[] () -> FactoryFunctionType {
            return [] (Common::ArgByValueType<T> defaultItem) -> ConstructedType {
                return Concrete::SparseDataHyperRectangle_stdmap<T, INDEXES...>{defaultItem};
            };
        }()}
    {
    }
    template <typename T, typename... INDEXES>
    inline auto SparseDataHyperRectangle_Factory<T, INDEXES...>::operator() (Common::ArgByValueType<T> defaultItem) const -> ConstructedType
    {
        return fFactory_.load () (defaultItem);
    }
    template <typename T, typename... INDEXES>
    inline SparseDataHyperRectangle_Factory<T, INDEXES...>::SparseDataHyperRectangle_Factory (const SparseDataHyperRectangle_Factory& src)
        : fFactory_{src.fFactory_.load ()}
    {
    }
    template <typename T, typename... INDEXES>
    inline auto SparseDataHyperRectangle_Factory<T, INDEXES...>::operator= (const SparseDataHyperRectangle_Factory& rhs)
        -> SparseDataHyperRectangle_Factory&
    {
        fFactory_.store (rhs.fFactory_.load ());
        return *this;
    }
    template <typename T, typename... INDEXES>
    constinit SparseDataHyperRectangle_Factory<T, INDEXES...> SparseDataHyperRectangle_Factory<T, INDEXES...>::sThe;

    /*
     ********************************************************************************
     ***************************** DEPRECATED BELOW *********************************
     ********************************************************************************
     */

    template <typename T, typename... INDEXES>
    inline auto SparseDataHyperRectangle_Factory<T, INDEXES...>::Default () -> const SparseDataHyperRectangle_Factory&
    {
        return sThe;
    }
    template <typename T, typename... INDEXES>
    void SparseDataHyperRectangle_Factory<T, INDEXES...>::Register (const optional<SparseDataHyperRectangle_Factory>& f)
    {
        sThe = f.value_or (SparseDataHyperRectangle_Factory{});
    }

}
