/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#include <type_traits>

#include "Stroika/Foundation/Containers/Concrete/Mapping_Array.h"
#include "Stroika/Foundation/Containers/Concrete/Mapping_HashTable.h"
#include "Stroika/Foundation/Containers/Concrete/Mapping_LinkedList.h"
#include "Stroika/Foundation/Containers/Concrete/SortedMapping_stdmap.h"

namespace Stroika::Foundation::Containers::Concrete {
    // avoid issue with #include deadly embrace
    template <typename KEY_TYPE, typename MAPPED_VALUE_TYPE>
    class Mapping_Array;
    template <typename KEY_TYPE, typename MAPPED_VALUE_TYPE>
    class Mapping_HashTable;
    template <typename KEY_TYPE, typename MAPPED_VALUE_TYPE>
    class Mapping_LinkedList;
}
namespace Stroika::Foundation::Containers::Factory {

    /*
     ********************************************************************************
     ****** Mapping_Factory<KEY_TYPE, VALUE_TYPE, KEY_EQUALS_COMPARER> **************
     ********************************************************************************
     */

    template <typename KEY_TYPE, typename VALUE_TYPE, IEqualsComparer<KEY_TYPE> KEY_EQUALS_COMPARER>
    constexpr Mapping_Factory<KEY_TYPE, VALUE_TYPE, KEY_EQUALS_COMPARER>::Mapping_Factory (FactoryFunctionType f)
        : fFactory_{f}
    {
    }
    template <typename KEY_TYPE, typename VALUE_TYPE, IEqualsComparer<KEY_TYPE> KEY_EQUALS_COMPARER>
    constexpr Mapping_Factory<KEY_TYPE, VALUE_TYPE, KEY_EQUALS_COMPARER>::Mapping_Factory ()
        : Mapping_Factory{Hints{}}
    {
    }
    template <typename KEY_TYPE, typename VALUE_TYPE, IEqualsComparer<KEY_TYPE> KEY_EQUALS_COMPARER>
    constexpr Mapping_Factory<KEY_TYPE, VALUE_TYPE, KEY_EQUALS_COMPARER>::Mapping_Factory (const Hints& hints)
        : fFactory_{hints.fOptimizeForLookupSpeedOverUpdateSpeed.value_or (true) ? nullptr : &MakeDefault_<false>}
    {
    }
    template <typename KEY_TYPE, typename VALUE_TYPE, IEqualsComparer<KEY_TYPE> KEY_EQUALS_COMPARER>
    inline auto Mapping_Factory<KEY_TYPE, VALUE_TYPE, KEY_EQUALS_COMPARER>::operator() (const KEY_EQUALS_COMPARER& keyEqualsComparer) const -> ConstructedType
    {
        if (FactoryFunctionType f = fFactory_.load (); f != nullptr) [[unlikely]] {
            return f (keyEqualsComparer);
        }
        return MakeDefault_<true> (keyEqualsComparer);
    }
    template <typename KEY_TYPE, typename VALUE_TYPE, IEqualsComparer<KEY_TYPE> KEY_EQUALS_COMPARER>
    template <bool OPTIMIZE_FOR_LOOKUP_SPEED_OVER_UPDATE_SPEED>
    auto Mapping_Factory<KEY_TYPE, VALUE_TYPE, KEY_EQUALS_COMPARER>::MakeDefault_ (const KEY_EQUALS_COMPARER& keyEqualsComparer) -> ConstructedType
    {
        if constexpr (same_as<KEY_EQUALS_COMPARER, equal_to<KEY_TYPE>> and default_initializable<Concrete::Mapping_HashTable<KEY_TYPE, VALUE_TYPE>>) {
            static const auto kDefault_ = Concrete::Mapping_HashTable<KEY_TYPE, VALUE_TYPE>{};
            return kDefault_;
        }
        else if constexpr (same_as<KEY_EQUALS_COMPARER, equal_to<KEY_TYPE>> and
                           default_initializable<Concrete::SortedMapping_stdmap<KEY_TYPE, VALUE_TYPE>>) {
            static const auto kDefault_ = Concrete::SortedMapping_stdmap<KEY_TYPE, VALUE_TYPE>{};
            return kDefault_;
        }
        else if constexpr (OPTIMIZE_FOR_LOOKUP_SPEED_OVER_UPDATE_SPEED) {
            // array has better memory locality properties so lookups faster
            return Concrete::Mapping_Array<KEY_TYPE, VALUE_TYPE>{keyEqualsComparer};
        }
        else {
            return Concrete::Mapping_LinkedList<KEY_TYPE, VALUE_TYPE>{keyEqualsComparer};
        }
    }
    template <typename KEY_TYPE, typename VALUE_TYPE, IEqualsComparer<KEY_TYPE> KEY_EQUALS_COMPARER>
    inline Mapping_Factory<KEY_TYPE, VALUE_TYPE, KEY_EQUALS_COMPARER>::Mapping_Factory (const Mapping_Factory& src)
        : fFactory_{src.fFactory_.load ()}
    {
    }
    template <typename KEY_TYPE, typename VALUE_TYPE, IEqualsComparer<KEY_TYPE> KEY_EQUALS_COMPARER>
    inline auto Mapping_Factory<KEY_TYPE, VALUE_TYPE, KEY_EQUALS_COMPARER>::operator= (const Mapping_Factory& rhs) -> Mapping_Factory&
    {
        fFactory_.store (rhs.fFactory_.load ());
        return *this;
    }
    template <typename KEY_TYPE, typename VALUE_TYPE, IEqualsComparer<KEY_TYPE> KEY_EQUALS_COMPARER>
    constinit Mapping_Factory<KEY_TYPE, VALUE_TYPE, KEY_EQUALS_COMPARER> Mapping_Factory<KEY_TYPE, VALUE_TYPE, KEY_EQUALS_COMPARER>::sThe;

    /*
     ********************************************************************************
     ***************************** DEPRECATED BELOW *********************************
     ********************************************************************************
     */

    template <typename KEY_TYPE, typename VALUE_TYPE, IEqualsComparer<KEY_TYPE> KEY_EQUALS_COMPARER>
    inline auto Mapping_Factory<KEY_TYPE, VALUE_TYPE, KEY_EQUALS_COMPARER>::Default () -> const Mapping_Factory&
    {
        return sThe;
    }
    template <typename KEY_TYPE, typename VALUE_TYPE, IEqualsComparer<KEY_TYPE> KEY_EQUALS_COMPARER>
    void Mapping_Factory<KEY_TYPE, VALUE_TYPE, KEY_EQUALS_COMPARER>::Register (const optional<Mapping_Factory>& f)
    {
        sThe = f.value_or (Mapping_Factory{});
    }

}
