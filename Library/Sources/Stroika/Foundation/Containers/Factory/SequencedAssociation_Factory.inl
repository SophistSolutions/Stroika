/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#include "Stroika/Foundation/Containers/Concrete/SequencedAssociation_Array.h"

namespace Stroika::Foundation::Containers::Concrete {
    template <typename KEY_TYPE, typename MAPPED_VALUE_TYPE>
    class SequencedAssociation_Array; // avoid issue with #include deadly embrace
}
namespace Stroika::Foundation::Containers::Factory {

    /*
     ********************************************************************************
     **** SequencedAssociation_Factory<KEY_TYPE, VALUE_TYPE, KEY_EQUALS_COMPARER> ****
     ********************************************************************************
     */

    template <typename KEY_TYPE, typename VALUE_TYPE, IEqualsComparer<KEY_TYPE> KEY_EQUALS_COMPARER>
    constexpr SequencedAssociation_Factory<KEY_TYPE, VALUE_TYPE, KEY_EQUALS_COMPARER>::SequencedAssociation_Factory (FactoryFunctionType f)
        : fFactory_{f}
    {
    }
    template <typename KEY_TYPE, typename VALUE_TYPE, IEqualsComparer<KEY_TYPE> KEY_EQUALS_COMPARER>
    constexpr SequencedAssociation_Factory<KEY_TYPE, VALUE_TYPE, KEY_EQUALS_COMPARER>::SequencedAssociation_Factory ()
        : SequencedAssociation_Factory{Hints{}}
    {
    }
    template <typename KEY_TYPE, typename VALUE_TYPE, IEqualsComparer<KEY_TYPE> KEY_EQUALS_COMPARER>
    constexpr SequencedAssociation_Factory<KEY_TYPE, VALUE_TYPE, KEY_EQUALS_COMPARER>::SequencedAssociation_Factory ([[maybe_unused]] const Hints& hints)
        : SequencedAssociation_Factory{[] () -> FactoryFunctionType {
            return [] (const KEY_EQUALS_COMPARER& keyEqualsComparer) -> ConstructedType {
                return Concrete::SequencedAssociation_Array<KEY_TYPE, VALUE_TYPE>{keyEqualsComparer};
            };
        }()}
    {
    }
    template <typename KEY_TYPE, typename VALUE_TYPE, IEqualsComparer<KEY_TYPE> KEY_EQUALS_COMPARER>
    inline auto SequencedAssociation_Factory<KEY_TYPE, VALUE_TYPE, KEY_EQUALS_COMPARER>::operator() (const KEY_EQUALS_COMPARER& keyEqualsComparer) const
        -> ConstructedType
    {
        return fFactory_.load () (keyEqualsComparer);
    }
    template <typename KEY_TYPE, typename VALUE_TYPE, IEqualsComparer<KEY_TYPE> KEY_EQUALS_COMPARER>
    inline SequencedAssociation_Factory<KEY_TYPE, VALUE_TYPE, KEY_EQUALS_COMPARER>::SequencedAssociation_Factory (const SequencedAssociation_Factory& src)
        : fFactory_{src.fFactory_.load ()}
    {
    }
    template <typename KEY_TYPE, typename VALUE_TYPE, IEqualsComparer<KEY_TYPE> KEY_EQUALS_COMPARER>
    inline auto SequencedAssociation_Factory<KEY_TYPE, VALUE_TYPE, KEY_EQUALS_COMPARER>::operator= (const SequencedAssociation_Factory& rhs)
        -> SequencedAssociation_Factory&
    {
        fFactory_.store (rhs.fFactory_.load ());
        return *this;
    }
    template <typename KEY_TYPE, typename VALUE_TYPE, IEqualsComparer<KEY_TYPE> KEY_EQUALS_COMPARER>
    constinit SequencedAssociation_Factory<KEY_TYPE, VALUE_TYPE, KEY_EQUALS_COMPARER> SequencedAssociation_Factory<KEY_TYPE, VALUE_TYPE, KEY_EQUALS_COMPARER>::sThe;

}
