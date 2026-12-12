/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#include "Stroika/Foundation/Containers/Concrete/SequencedMapping_HashTable.h"

namespace Stroika::Foundation::Containers::Concrete {
    template <typename KEY_TYPE, typename MAPPED_VALUE_TYPE>
    class SequencedMapping_HashTable; // avoid issue with #include deadly embrace
}
namespace Stroika::Foundation::Containers::Factory {

    /*
     ********************************************************************************
     ****** SequencedMapping_Factory<KEY_TYPE, VALUE_TYPE, KEY_EQUALS_COMPARER> *****
     ********************************************************************************
     */

    template <typename KEY_TYPE, typename VALUE_TYPE, IEqualsComparer<KEY_TYPE> KEY_EQUALS_COMPARER>
    constexpr SequencedMapping_Factory<KEY_TYPE, VALUE_TYPE, KEY_EQUALS_COMPARER>::SequencedMapping_Factory (FactoryFunctionType f)
        : fFactory_{f}
    {
    }
    template <typename KEY_TYPE, typename VALUE_TYPE, IEqualsComparer<KEY_TYPE> KEY_EQUALS_COMPARER>
    constexpr SequencedMapping_Factory<KEY_TYPE, VALUE_TYPE, KEY_EQUALS_COMPARER>::SequencedMapping_Factory ()
        : SequencedMapping_Factory{Hints{}}
    {
    }
    template <typename KEY_TYPE, typename VALUE_TYPE, IEqualsComparer<KEY_TYPE> KEY_EQUALS_COMPARER>
    constexpr SequencedMapping_Factory<KEY_TYPE, VALUE_TYPE, KEY_EQUALS_COMPARER>::SequencedMapping_Factory ([[maybe_unused]] const Hints& hints)
        : SequencedMapping_Factory{[] () -> FactoryFunctionType {
            return [] (const KEY_EQUALS_COMPARER& keyEqualsComparer) -> ConstructedType {
                if constexpr (same_as<KEY_EQUALS_COMPARER, equal_to<KEY_TYPE>> and
                              default_initializable<Concrete::SequencedMapping_HashTable<KEY_TYPE, VALUE_TYPE>>) {
                    return Concrete::SequencedMapping_HashTable<KEY_TYPE, VALUE_TYPE>{};
                }
                else {
                    return Concrete::SequencedMapping_HashTable<KEY_TYPE, VALUE_TYPE>{HashesAllAlike_{}, keyEqualsComparer};
                }
            };
        }()}
    {
    }
    template <typename KEY_TYPE, typename VALUE_TYPE, IEqualsComparer<KEY_TYPE> KEY_EQUALS_COMPARER>
    inline auto SequencedMapping_Factory<KEY_TYPE, VALUE_TYPE, KEY_EQUALS_COMPARER>::operator() (const KEY_EQUALS_COMPARER& keyEqualsComparer) const
        -> ConstructedType
    {
        return fFactory_.load () (keyEqualsComparer);
    }
    template <typename KEY_TYPE, typename VALUE_TYPE, IEqualsComparer<KEY_TYPE> KEY_EQUALS_COMPARER>
    inline SequencedMapping_Factory<KEY_TYPE, VALUE_TYPE, KEY_EQUALS_COMPARER>::SequencedMapping_Factory (const SequencedMapping_Factory& src)
        : fFactory_{src.fFactory_.load ()}
    {
    }
    template <typename KEY_TYPE, typename VALUE_TYPE, IEqualsComparer<KEY_TYPE> KEY_EQUALS_COMPARER>
    inline auto SequencedMapping_Factory<KEY_TYPE, VALUE_TYPE, KEY_EQUALS_COMPARER>::operator= (const SequencedMapping_Factory& rhs)
        -> SequencedMapping_Factory&
    {
        fFactory_.store (rhs.fFactory_.load ());
        return *this;
    }
    template <typename KEY_TYPE, typename VALUE_TYPE, IEqualsComparer<KEY_TYPE> KEY_EQUALS_COMPARER>
    constinit SequencedMapping_Factory<KEY_TYPE, VALUE_TYPE, KEY_EQUALS_COMPARER> SequencedMapping_Factory<KEY_TYPE, VALUE_TYPE, KEY_EQUALS_COMPARER>::sThe;

}
