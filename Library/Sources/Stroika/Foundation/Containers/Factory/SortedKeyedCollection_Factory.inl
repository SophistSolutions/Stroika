/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#include "Stroika/Foundation/Containers/Concrete/SortedKeyedCollection_stdset.h"

namespace Stroika::Foundation::Containers::Factory {

    /*
     ********************************************************************************
     ********** SortedKeyedCollection_Factory<KEY_TYPE, VALUE_TYPE, TRAITS> *********
     ********************************************************************************
     */

    template <typename T, typename KEY_TYPE, typename TRAITS, ITotallyOrderingComparer<KEY_TYPE> KEY_COMPARER>
    constexpr SortedKeyedCollection_Factory<T, KEY_TYPE, TRAITS, KEY_COMPARER>::SortedKeyedCollection_Factory (FactoryFunctionType f)
        : fFactory_{f}
    {
    }
    template <typename T, typename KEY_TYPE, typename TRAITS, ITotallyOrderingComparer<KEY_TYPE> KEY_COMPARER>
    constexpr SortedKeyedCollection_Factory<T, KEY_TYPE, TRAITS, KEY_COMPARER>::SortedKeyedCollection_Factory ()
        : SortedKeyedCollection_Factory{Hints{}}
    {
    }
    template <typename T, typename KEY_TYPE, typename TRAITS, ITotallyOrderingComparer<KEY_TYPE> KEY_COMPARER>
    constexpr SortedKeyedCollection_Factory<T, KEY_TYPE, TRAITS, KEY_COMPARER>::SortedKeyedCollection_Factory ([[maybe_unused]] const Hints& hints)
        : SortedKeyedCollection_Factory{[] () -> FactoryFunctionType {
            return [] (const KeyExtractorType& keyExtractor, const KEY_COMPARER& keyComparer) -> ConstructedType {
                if constexpr (Common::IInOrderComparer<KEY_TYPE, KEY_COMPARER>) {
                    return Concrete::SortedKeyedCollection_stdset<T, KEY_TYPE, TRAITS>{keyExtractor, keyComparer};
                }
                else {
                    return Concrete::SortedKeyedCollection_stdset<T, KEY_TYPE, TRAITS>{
                        keyExtractor, Common::InOrderComparerAdapter<KEY_TYPE, KEY_COMPARER>{keyComparer}};
                }
            };
        }()}
    {
    }
    template <typename T, typename KEY_TYPE, typename TRAITS, ITotallyOrderingComparer<KEY_TYPE> KEY_COMPARER>
    inline auto SortedKeyedCollection_Factory<T, KEY_TYPE, TRAITS, KEY_COMPARER>::operator() (const KeyExtractorType& keyExtractor,
                                                                                              const KEY_COMPARER& keyComparer) const -> ConstructedType
    {
        return fFactory_.load () (keyExtractor, keyComparer);
    }
    template <typename T, typename KEY_TYPE, typename TRAITS, ITotallyOrderingComparer<KEY_TYPE> KEY_COMPARER>
    inline SortedKeyedCollection_Factory<T, KEY_TYPE, TRAITS, KEY_COMPARER>::SortedKeyedCollection_Factory (const SortedKeyedCollection_Factory& src)
        : fFactory_{src.fFactory_.load ()}
    {
    }
    template <typename T, typename KEY_TYPE, typename TRAITS, ITotallyOrderingComparer<KEY_TYPE> KEY_COMPARER>
    inline auto SortedKeyedCollection_Factory<T, KEY_TYPE, TRAITS, KEY_COMPARER>::operator= (const SortedKeyedCollection_Factory& rhs)
        -> SortedKeyedCollection_Factory&
    {
        fFactory_.store (rhs.fFactory_.load ());
        return *this;
    }
    template <typename T, typename KEY_TYPE, typename TRAITS, ITotallyOrderingComparer<KEY_TYPE> KEY_COMPARER>
    constinit SortedKeyedCollection_Factory<T, KEY_TYPE, TRAITS, KEY_COMPARER> SortedKeyedCollection_Factory<T, KEY_TYPE, TRAITS, KEY_COMPARER>::sThe;

    /*
     ********************************************************************************
     ***************************** DEPRECATED BELOW *********************************
     ********************************************************************************
     */

    template <typename T, typename KEY_TYPE, typename TRAITS, ITotallyOrderingComparer<KEY_TYPE> KEY_COMPARER>
    inline auto SortedKeyedCollection_Factory<T, KEY_TYPE, TRAITS, KEY_COMPARER>::Default () -> const SortedKeyedCollection_Factory&
    {
        return sThe;
    }
    template <typename T, typename KEY_TYPE, typename TRAITS, ITotallyOrderingComparer<KEY_TYPE> KEY_COMPARER>
    void SortedKeyedCollection_Factory<T, KEY_TYPE, TRAITS, KEY_COMPARER>::Register (const optional<SortedKeyedCollection_Factory>& f)
    {
        sThe = f.value_or (SortedKeyedCollection_Factory{});
    }

}
