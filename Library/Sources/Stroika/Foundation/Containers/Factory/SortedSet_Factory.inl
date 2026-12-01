/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#include "Stroika/Foundation/Containers/Concrete/SortedSet_stdset.h"

namespace Stroika::Foundation::Containers::Concrete {
    template <typename T>
    class SortedSet_stdset; // avoid issue with #include deadly embrace
}
namespace Stroika::Foundation::Containers::Factory {

    /*
     ********************************************************************************
     ************************** SortedSet_Factory<T, COMPARER> **********************
     ********************************************************************************
     */

    template <typename T, ITotallyOrderingComparer<T> COMPARER>
    constexpr SortedSet_Factory<T, COMPARER>::SortedSet_Factory (FactoryFunctionType f)
        : fFactory_{f}
    {
    }
    template <typename T, ITotallyOrderingComparer<T> COMPARER>
    constexpr SortedSet_Factory<T, COMPARER>::SortedSet_Factory ()
        : SortedSet_Factory{Hints{}}
    {
    }
    template <typename T, ITotallyOrderingComparer<T> COMPARER>
    constexpr SortedSet_Factory<T, COMPARER>::SortedSet_Factory ([[maybe_unused]] const Hints& hints)
        : SortedSet_Factory{[] () -> FactoryFunctionType {
            return [] (const COMPARER& comparer) -> ConstructedType {
                if constexpr (Common::IInOrderComparer<T, COMPARER>) {
                    return Concrete::SortedSet_stdset<T>{comparer};
                }
                else {
                    return Concrete::SortedSet_stdset<T>{Common::InOrderComparerAdapter<T, COMPARER>{comparer}};
                }
            };
        }()}
    {
    }
    template <typename T, ITotallyOrderingComparer<T> COMPARER>
    inline auto SortedSet_Factory<T, COMPARER>::operator() (const COMPARER& comparer) const -> ConstructedType
    {
        return fFactory_.load () (comparer);
    }
    template <typename T, ITotallyOrderingComparer<T> COMPARER>
    inline SortedSet_Factory<T, COMPARER>::SortedSet_Factory (const SortedSet_Factory& src)
        : fFactory_{src.fFactory_.load ()}
    {
    }
    template <typename T, ITotallyOrderingComparer<T> COMPARER>
    inline auto SortedSet_Factory<T, COMPARER>::operator= (const SortedSet_Factory& rhs) -> SortedSet_Factory&
    {
        fFactory_.store (rhs.fFactory_.load ());
        return *this;
    }
    template <typename T, ITotallyOrderingComparer<T> COMPARER>
    constinit SortedSet_Factory<T, COMPARER> SortedSet_Factory<T, COMPARER>::sThe;

    /*
     ********************************************************************************
     ***************************** DEPRECATED BELOW *********************************
     ********************************************************************************
     */

    template <typename T, ITotallyOrderingComparer<T> COMPARER>
    inline auto SortedSet_Factory<T, COMPARER>::Default () -> const SortedSet_Factory&
    {
        return sThe;
    }
    template <typename T, ITotallyOrderingComparer<T> COMPARER>
    void SortedSet_Factory<T, COMPARER>::Register (const optional<SortedSet_Factory>& f)
    {
        sThe = f.value_or (SortedSet_Factory{});
    }

}
