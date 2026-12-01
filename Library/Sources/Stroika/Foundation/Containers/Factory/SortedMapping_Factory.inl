/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#include "Stroika/Foundation/Containers/Concrete/SortedMapping_stdmap.h"

namespace Stroika::Foundation::Containers::Concrete {
    template <typename KEY_TYPE, typename MAPPED_VALUE_TYPE>
    class SortedMapping_stdmap; // avoid issue with #include deadly embrace
}
namespace Stroika::Foundation::Containers::Factory {

    /*
     ********************************************************************************
     ************ SortedMapping_Factory<KEY_TYPE, VALUE_TYPE, TRAITS> ***************
     ********************************************************************************
     */

    template <typename KEY_TYPE, typename VALUE_TYPE, ITotallyOrderingComparer<KEY_TYPE> KEY_COMPARER>
    constexpr SortedMapping_Factory<KEY_TYPE, VALUE_TYPE, KEY_COMPARER>::SortedMapping_Factory (FactoryFunctionType f)
        : fFactory_{f}
    {
    }
    template <typename KEY_TYPE, typename VALUE_TYPE, ITotallyOrderingComparer<KEY_TYPE> KEY_COMPARER>
    constexpr SortedMapping_Factory<KEY_TYPE, VALUE_TYPE, KEY_COMPARER>::SortedMapping_Factory ()
        : SortedMapping_Factory{Hints{}}
    {
    }
    template <typename KEY_TYPE, typename VALUE_TYPE, ITotallyOrderingComparer<KEY_TYPE> KEY_COMPARER>
    constexpr SortedMapping_Factory<KEY_TYPE, VALUE_TYPE, KEY_COMPARER>::SortedMapping_Factory ([[maybe_unused]] const Hints& hints)
        : SortedMapping_Factory{[] () -> FactoryFunctionType {
            return [] (const KEY_COMPARER& keyComparer) -> ConstructedType {
                if constexpr (Common::IInOrderComparer<KEY_TYPE, KEY_COMPARER>) {
                    return Concrete::SortedMapping_stdmap<KEY_TYPE, VALUE_TYPE>{keyComparer};
                }
                else {
                    return Concrete::SortedMapping_stdmap<KEY_TYPE, VALUE_TYPE>{Common::InOrderComparerAdapter<KEY_TYPE, KEY_COMPARER>{keyComparer}};
                }
            };
        }()}
    {
    }
    template <typename KEY_TYPE, typename VALUE_TYPE, ITotallyOrderingComparer<KEY_TYPE> KEY_COMPARER>
    inline auto SortedMapping_Factory<KEY_TYPE, VALUE_TYPE, KEY_COMPARER>::operator() (const KEY_COMPARER& keyComparer) const -> ConstructedType
    {
        return fFactory_.load () (keyComparer);
    }
    template <typename KEY_TYPE, typename VALUE_TYPE, ITotallyOrderingComparer<KEY_TYPE> KEY_COMPARER>
    inline SortedMapping_Factory<KEY_TYPE, VALUE_TYPE, KEY_COMPARER>::SortedMapping_Factory (const SortedMapping_Factory& src)
        : fFactory_{src.fFactory_.load ()}
    {
    }
    template <typename KEY_TYPE, typename VALUE_TYPE, ITotallyOrderingComparer<KEY_TYPE> KEY_COMPARER>
    inline auto SortedMapping_Factory<KEY_TYPE, VALUE_TYPE, KEY_COMPARER>::operator= (const SortedMapping_Factory& rhs) -> SortedMapping_Factory&
    {
        fFactory_.store (rhs.fFactory_.load ());
        return *this;
    }
    template <typename KEY_TYPE, typename VALUE_TYPE, ITotallyOrderingComparer<KEY_TYPE> KEY_COMPARER>
    constinit SortedMapping_Factory<KEY_TYPE, VALUE_TYPE, KEY_COMPARER> SortedMapping_Factory<KEY_TYPE, VALUE_TYPE, KEY_COMPARER>::sThe;

    /*
     ********************************************************************************
     ***************************** DEPRECATED BELOW *********************************
     ********************************************************************************
     */

    template <typename KEY_TYPE, typename VALUE_TYPE, ITotallyOrderingComparer<KEY_TYPE> KEY_COMPARER>
    inline auto SortedMapping_Factory<KEY_TYPE, VALUE_TYPE, KEY_COMPARER>::Default () -> const SortedMapping_Factory&
    {
        return sThe;
    }
    template <typename KEY_TYPE, typename VALUE_TYPE, ITotallyOrderingComparer<KEY_TYPE> KEY_COMPARER>
    void SortedMapping_Factory<KEY_TYPE, VALUE_TYPE, KEY_COMPARER>::Register (const optional<SortedMapping_Factory>& f)
    {
        sThe = f.value_or (SortedMapping_Factory{});
    }

}
