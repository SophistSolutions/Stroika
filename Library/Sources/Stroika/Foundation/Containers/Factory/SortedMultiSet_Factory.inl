/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#include "Stroika/Foundation/Containers/Concrete/SortedMultiSet_stdmap.h"

namespace Stroika::Foundation::Containers::Concrete {
    template <typename T, typename TRAITS>
    class SortedMultiSet_stdmap; // avoid issue with #include deadly embrace
}
namespace Stroika::Foundation::Containers::Factory {

    /*
     ********************************************************************************
     *************** SortedMultiSet_Factory<T, TRAITS, COMPARER> ********************
     ********************************************************************************
     */

    template <typename T, typename TRAITS, ITotallyOrderingComparer<T> COMPARER>
    constexpr SortedMultiSet_Factory<T, TRAITS, COMPARER>::SortedMultiSet_Factory (FactoryFunctionType f)
        : fFactory_{f}
    {
    }
    template <typename T, typename TRAITS, ITotallyOrderingComparer<T> COMPARER>
    constexpr SortedMultiSet_Factory<T, TRAITS, COMPARER>::SortedMultiSet_Factory ()
        : SortedMultiSet_Factory{Hints{}}
    {
    }
    template <typename T, typename TRAITS, ITotallyOrderingComparer<T> COMPARER>
    constexpr SortedMultiSet_Factory<T, TRAITS, COMPARER>::SortedMultiSet_Factory ([[maybe_unused]] const Hints& hints)
        : SortedMultiSet_Factory{[] () -> FactoryFunctionType {
            return [] (const COMPARER& comparer) -> ConstructedType {
                if constexpr (Common::IInOrderComparer<T, COMPARER>) {
                    return Concrete::SortedMultiSet_stdmap<T, TRAITS>{comparer};
                }
                else {
                    return Concrete::SortedMultiSet_stdmap<T, TRAITS>{Common::InOrderComparerAdapter<T, COMPARER>{comparer}};
                }
            };
        }()}
    {
    }
    template <typename T, typename TRAITS, ITotallyOrderingComparer<T> COMPARER>
    inline auto SortedMultiSet_Factory<T, TRAITS, COMPARER>::operator() (const COMPARER& comparer) const -> ConstructedType
    {
        return fFactory_.load () (comparer);
    }
    template <typename T, typename TRAITS, ITotallyOrderingComparer<T> COMPARER>
    inline SortedMultiSet_Factory<T, TRAITS, COMPARER>::SortedMultiSet_Factory (const SortedMultiSet_Factory& src)
        : fFactory_{src.fFactory_.load ()}
    {
    }
    template <typename T, typename TRAITS, ITotallyOrderingComparer<T> COMPARER>
    inline auto SortedMultiSet_Factory<T, TRAITS, COMPARER>::operator= (const SortedMultiSet_Factory& rhs) -> SortedMultiSet_Factory&
    {
        fFactory_.store (rhs.fFactory_.load ());
        return *this;
    }
    template <typename T, typename TRAITS, ITotallyOrderingComparer<T> COMPARER>
    constinit SortedMultiSet_Factory<T, TRAITS, COMPARER> SortedMultiSet_Factory<T, TRAITS, COMPARER>::sThe;

    /*
     ********************************************************************************
     ***************************** DEPRECATED BELOW *********************************
     ********************************************************************************
     */

    template <typename T, typename TRAITS, ITotallyOrderingComparer<T> COMPARER>
    inline auto SortedMultiSet_Factory<T, TRAITS, COMPARER>::Default () -> const SortedMultiSet_Factory&
    {
        return sThe;
    }
    template <typename T, typename TRAITS, ITotallyOrderingComparer<T> COMPARER>
    void SortedMultiSet_Factory<T, TRAITS, COMPARER>::Register (const optional<SortedMultiSet_Factory>& f)
    {
        sThe = f.value_or (SortedMultiSet_Factory{});
    }

}
