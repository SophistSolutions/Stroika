/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#include "Stroika/Foundation/Containers/Concrete/Set_Array.h"
#include "Stroika/Foundation/Containers/Concrete/SortedSet_stdset.h"

namespace Stroika::Foundation::Containers::Concrete {
    // avoid issue with #include deadly embrace
    template <typename T>
    class Set_Array;
}
namespace Stroika::Foundation::Containers::Factory {

    /*
     ********************************************************************************
     ************************ Set_Factory<T, EQUALS_COMPARER> ***********************
     ********************************************************************************
     */

    template <typename T, IEqualsComparer<T> EQUALS_COMPARER>
    constexpr Set_Factory<T, EQUALS_COMPARER>::Set_Factory (FactoryFunctionType f)
        : fFactory_{f}
    {
    }
    template <typename T, IEqualsComparer<T> EQUALS_COMPARER>
    constexpr Set_Factory<T, EQUALS_COMPARER>::Set_Factory ()
        : Set_Factory{Hints{}}
    {
    }
    template <typename T, IEqualsComparer<T> EQUALS_COMPARER>
    constexpr Set_Factory<T, EQUALS_COMPARER>::Set_Factory ([[maybe_unused]] const Hints& hints)
        : Set_Factory{nullptr}
    {
    }
    template <typename T, IEqualsComparer<T> EQUALS_COMPARER>
    inline auto Set_Factory<T, EQUALS_COMPARER>::operator() (const EQUALS_COMPARER& equalsComparer) const -> ConstructedType
    {
        if (FactoryFunctionType f = fFactory_.load (); f == nullptr) [[likely]] {
            if constexpr (same_as<EQUALS_COMPARER, equal_to<T>> and totally_ordered<T>) {
                static const auto kDefault_ = Concrete::SortedSet_stdset<T>{};
                return kDefault_;
            }
            else {
                /*
                 *  Not good for large sets, due to lack of indexing/quick lookup. So issue with realloc not such a biggie
                 *  and probably better than linked list since better locality (and have to walk whole list anyhow to see if present).
                 */
                return Concrete::Set_Array<T>{equalsComparer};
            }
        }
        else {
            return f (equalsComparer);
        }
    }
    template <typename T, IEqualsComparer<T> EQUALS_COMPARER>
    inline Set_Factory<T, EQUALS_COMPARER>::Set_Factory (const Set_Factory& src)
        : fFactory_{src.fFactory_.load ()}
    {
    }
    template <typename T, IEqualsComparer<T> EQUALS_COMPARER>
    inline auto Set_Factory<T, EQUALS_COMPARER>::operator= (const Set_Factory& rhs) -> Set_Factory&
    {
        fFactory_.store (rhs.fFactory_.load ());
        return *this;
    }
    template <typename T, IEqualsComparer<T> EQUALS_COMPARER>
    constinit Set_Factory<T, EQUALS_COMPARER> Set_Factory<T, EQUALS_COMPARER>::sThe;

    /*
     ********************************************************************************
     ***************************** DEPRECATED BELOW *********************************
     ********************************************************************************
     */

    template <typename T, IEqualsComparer<T> EQUALS_COMPARER>
    inline auto Set_Factory<T, EQUALS_COMPARER>::Default () -> const Set_Factory&
    {
        return sThe;
    }
    template <typename T, IEqualsComparer<T> EQUALS_COMPARER>
    void Set_Factory<T, EQUALS_COMPARER>::Register (const optional<Set_Factory>& f)
    {
        sThe = f.value_or (Set_Factory{});
    }

}
