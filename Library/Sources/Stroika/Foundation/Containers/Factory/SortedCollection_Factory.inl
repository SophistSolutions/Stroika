/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#include "Stroika/Foundation/Containers/Concrete/SortedCollection_stdmultiset.h"

namespace Stroika::Foundation::Containers::Factory {

    /*
     ********************************************************************************
     ******************** SortedCollection_Factory<T, COMPARER> *********************
     ********************************************************************************
     */

    template <typename T, ITotallyOrderingComparer<T> COMPARER>
    constexpr SortedCollection_Factory<T, COMPARER>::SortedCollection_Factory (FactoryFunctionType f)
        : fFactory_{f}
    {
    }
    template <typename T, ITotallyOrderingComparer<T> COMPARER>
    constexpr SortedCollection_Factory<T, COMPARER>::SortedCollection_Factory ()
        : SortedCollection_Factory{Hints{}}
    {
    }
    template <typename T, ITotallyOrderingComparer<T> COMPARER>
    constexpr SortedCollection_Factory<T, COMPARER>::SortedCollection_Factory ([[maybe_unused]] const Hints& hints)
        : SortedCollection_Factory{[] () -> FactoryFunctionType {
            return [] (const COMPARER& comparer) -> ConstructedType {
                if constexpr (Common::IInOrderComparer<COMPARER, T>) {
                    return Concrete::SortedCollection_stdmultiset<T>{comparer};
                }
                else {
                    return Concrete::SortedCollection_stdmultiset<T>{Common::InOrderComparerAdapter<T, COMPARER>{comparer}};
                }
            };
        }()}
    {
    }
    template <typename T, ITotallyOrderingComparer<T> COMPARER>
    inline auto SortedCollection_Factory<T, COMPARER>::operator() (const COMPARER& comparer) const -> ConstructedType
    {
        return fFactory_.load () (comparer);
    }
    template <typename T, ITotallyOrderingComparer<T> COMPARER>
    inline SortedCollection_Factory<T, COMPARER>::SortedCollection_Factory (const SortedCollection_Factory& src)
        : fFactory_{src.fFactory_.load ()}
    {
    }
    template <typename T, ITotallyOrderingComparer<T> COMPARER>
    inline auto SortedCollection_Factory<T, COMPARER>::operator= (const SortedCollection_Factory& rhs) -> SortedCollection_Factory&
    {
        fFactory_.store (rhs.fFactory_.load ());
        return *this;
    }
    template <typename T, ITotallyOrderingComparer<T> COMPARER>
    constinit SortedCollection_Factory<T, COMPARER> SortedCollection_Factory<T, COMPARER>::sThe;

    /*
     ********************************************************************************
     ***************************** DEPRECATED BELOW *********************************
     ********************************************************************************
     */

    template <typename T, ITotallyOrderingComparer<T> COMPARER>
    inline auto SortedCollection_Factory<T, COMPARER>::Default () -> const SortedCollection_Factory&
    {
        return sThe;
    }
    template <typename T, ITotallyOrderingComparer<T> COMPARER>
    void SortedCollection_Factory<T, COMPARER>::Register (const optional<SortedCollection_Factory>& f)
    {
        sThe = f.value_or (SortedCollection_Factory{});
    }

}
