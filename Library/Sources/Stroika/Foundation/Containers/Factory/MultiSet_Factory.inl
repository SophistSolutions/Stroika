/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#include "Stroika/Foundation/Containers/Concrete/MultiSet_Array.h"
#include "Stroika/Foundation/Containers/Concrete/MultiSet_LinkedList.h"
#include "Stroika/Foundation/Containers/Concrete/SortedMultiSet_stdmap.h"

namespace Stroika::Foundation::Containers::Concrete {
    // avoid issue with #include deadly embrace
    template <typename T, typename TRAITS>
    class MultiSet_Array;
    template <typename T, typename TRAITS>
    class MultiSet_LinkedList;
}
namespace Stroika::Foundation::Containers::Factory {

    /*
     ********************************************************************************
     **************** MultiSet_Factory<T, TRAITS, EQUALS_COMPARER> ******************
     ********************************************************************************
     */

    template <typename T, typename TRAITS, IEqualsComparer<T> EQUALS_COMPARER>
    constexpr MultiSet_Factory<T, TRAITS, EQUALS_COMPARER>::MultiSet_Factory (FactoryFunctionType f)
        : fFactory_{f}
    {
    }
    template <typename T, typename TRAITS, IEqualsComparer<T> EQUALS_COMPARER>
    constexpr MultiSet_Factory<T, TRAITS, EQUALS_COMPARER>::MultiSet_Factory ()
        : MultiSet_Factory{Hints{}}
    {
    }
    DISABLE_COMPILER_CLANG_WARNING_START ("clang diagnostic ignored \"-Wunused-lambda-capture\"");
    template <typename T, typename TRAITS, IEqualsComparer<T> EQUALS_COMPARER>
    constexpr MultiSet_Factory<T, TRAITS, EQUALS_COMPARER>::MultiSet_Factory ([[maybe_unused]] const Hints& hints)
        : MultiSet_Factory{[hints] () -> FactoryFunctionType {
            if constexpr (same_as<EQUALS_COMPARER, equal_to<T>> and totally_ordered<T>) {
                return [] ([[maybe_unused]] const EQUALS_COMPARER& equalsComparer) -> ConstructedType {
                    return Concrete::SortedMultiSet_stdmap<T, TRAITS>{};
                };
            }
            else {
                if (hints.fOptimizeForLookupSpeedOverUpdateSpeed.value_or (true)) {
                    // array has better memory locality properties so lookups faster
                    return [] (const EQUALS_COMPARER& equalsComparer) -> ConstructedType {
                        return Concrete::MultiSet_Array<T, TRAITS>{equalsComparer};
                    };
                }
                else {
                    return [] (const EQUALS_COMPARER& equalsComparer) -> ConstructedType {
                        return Concrete::MultiSet_LinkedList<T, TRAITS>{equalsComparer};
                    };
                }
            }
        }()}
    {
    }
    DISABLE_COMPILER_CLANG_WARNING_END ("clang diagnostic ignored \"-Wunused-lambda-capture\"");
    template <typename T, typename TRAITS, IEqualsComparer<T> EQUALS_COMPARER>
    inline auto MultiSet_Factory<T, TRAITS, EQUALS_COMPARER>::operator() (const EQUALS_COMPARER& equalsComparer) const -> ConstructedType
    {
        return fFactory_.load () (equalsComparer);
    }
    template <typename T, typename TRAITS, IEqualsComparer<T> EQUALS_COMPARER>
    inline MultiSet_Factory<T, TRAITS, EQUALS_COMPARER>::MultiSet_Factory (const MultiSet_Factory& src)
        : fFactory_{src.fFactory_.load ()}
    {
    }
    template <typename T, typename TRAITS, IEqualsComparer<T> EQUALS_COMPARER>
    inline auto MultiSet_Factory<T, TRAITS, EQUALS_COMPARER>::operator= (const MultiSet_Factory& rhs) -> MultiSet_Factory&
    {
        fFactory_.store (rhs.fFactory_.load ());
        return *this;
    }
    template <typename T, typename TRAITS, IEqualsComparer<T> EQUALS_COMPARER>
    constinit MultiSet_Factory<T, TRAITS, EQUALS_COMPARER> MultiSet_Factory<T, TRAITS, EQUALS_COMPARER>::sThe;

    /*
     ********************************************************************************
     ***************************** DEPRECATED BELOW *********************************
     ********************************************************************************
     */

    template <typename T, typename TRAITS, IEqualsComparer<T> EQUALS_COMPARER>
    inline auto MultiSet_Factory<T, TRAITS, EQUALS_COMPARER>::Default () -> const MultiSet_Factory&
    {
        return sThe;
    }
    template <typename T, typename TRAITS, IEqualsComparer<T> EQUALS_COMPARER>
    void MultiSet_Factory<T, TRAITS, EQUALS_COMPARER>::Register (const optional<MultiSet_Factory>& f)
    {
        sThe = f.value_or (MultiSet_Factory{});
    }

}
