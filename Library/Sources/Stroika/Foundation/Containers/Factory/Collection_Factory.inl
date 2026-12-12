/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#include "Stroika/Foundation/Containers/Concrete/Collection_Array.h"
#include "Stroika/Foundation/Containers/Concrete/Collection_LinkedList.h"
#include "Stroika/Foundation/Containers/Concrete/SortedCollection_stdmultiset.h"

namespace Stroika::Foundation::Containers::Concrete {
    // avoid issue with #include deadly embrace
    template <typename T>
    class Collection_Array;
    template <typename T>
    class Collection_LinkedList;
}
namespace Stroika::Foundation::Containers::Factory {

    /*
     ********************************************************************************
     ****************************** Collection_Factory<T> ***************************
     ********************************************************************************
     */

    template <typename T>
    constexpr Collection_Factory<T>::Collection_Factory (FactoryFunctionType f)
        : fFactory_{f}
    {
    }
    template <typename T>
    constexpr Collection_Factory<T>::Collection_Factory ()
        : Collection_Factory{Hints{}}
    {
    }
    template <typename T>
    constexpr Collection_Factory<T>::Collection_Factory (const Hints& hints)
        : fFactory_{hints.fOptimizeForLookupSpeedOverUpdateSpeed.value_or (true) ? nullptr : &MakeDefault_<false>}
    {
    }
    template <typename T>
    inline auto Collection_Factory<T>::operator() () const -> ConstructedType
    {
        if (FactoryFunctionType f = fFactory_.load (); f != nullptr) [[unlikely]] {
            return f ();
        }
        return MakeDefault_<true> ();
    }
    template <typename T>
    template <bool OPTIMIZE_FOR_LOOKUP_SPEED_OVER_UPDATE_SPEED>
    auto Collection_Factory<T>::MakeDefault_ () -> ConstructedType
    {
        if constexpr (totally_ordered<T>) {
            if constexpr (OPTIMIZE_FOR_LOOKUP_SPEED_OVER_UPDATE_SPEED) {
                /*
                 *  The default, and measurement says it is the right one - see the performance test's probes
                 *  ("Contains () each PRESENT/ABSENT, Collection_Array<...> vs sorted default").
                 *  Recorded HERE, rather than in a TODO, so it does not get re-litigated. All
                 *  3.0d24, Windows x86_64 release, 500 elements, versus Collection_Array:
                 *      COSTS   adding one at a time ~8x more; AddAll () of a contiguous range ~200x
                 *              more - every element pays a tree insertion, which batching the
                 *              _IRep::Add () span cannot remove
                 *      BUYS    Contains () ~10x faster on a hit and 23x (int) / 34x (String) faster
                 *              on a miss, since Find_equal_to () is overridden to descend the tree
                 *              instead of scanning
                 *  Net: building 500 elements costs ~21us more, one 500-lookup sweep saves ~130us,
                 *  so a single lookup pass repays construction ~6x. Only a Collection that is
                 *  essentially never searched wants the array - which is what the hint below is for.
                 */
                static const auto kDefault_ = Concrete::SortedCollection_stdmultiset<T>{};
                return kDefault_;
            }
            else {
                /*
                 *  Asked for update speed, so give up the O(log n) lookup for the array: AddAll ()
                 *  of a contiguous range hands the whole span to Array::Insert (), which reserves
                 *  once - measured ~20-30x cheaper per element than the per-element path, and ~200x
                 *  cheaper than doing it through the sorted multiset above.
                 *
                 *  Before this, the totally_ordered branch ignored the hint entirely, so a caller
                 *  asking for update speed was silently given the sorted multiset anyway.
                 */
                static const auto kDefault_ = Concrete::Collection_Array<T>{};
                return kDefault_;
            }
        }
        else {
            if constexpr (OPTIMIZE_FOR_LOOKUP_SPEED_OVER_UPDATE_SPEED) {
                // questionable choice. For smaller sizes, probably faster, due to better locality.
                // but adds can occasionally be slow (realloc/O(N)) instead of O(1).
                static const auto kDefault_ = Concrete::Collection_Array<T>{};
                return kDefault_;
            }
            else {
                // This generally performs well, so long as you don't call 'size'
                static const auto kDefault_ = Concrete::Collection_LinkedList<T>{};
                return kDefault_;
            }
        }
    }
    template <typename T>
    inline Collection_Factory<T>::Collection_Factory (const Collection_Factory& src)
        : fFactory_{src.fFactory_.load ()}
    {
    }
    template <typename T>
    inline auto Collection_Factory<T>::operator= (const Collection_Factory& rhs) -> Collection_Factory&
    {
        fFactory_.store (rhs.fFactory_.load ());
        return *this;
    }
    template <typename T>
    constinit Collection_Factory<T> Collection_Factory<T>::sThe;

    /*
     ********************************************************************************
     ***************************** DEPRECATED BELOW *********************************
     ********************************************************************************
     */

    template <typename T>
    inline auto Collection_Factory<T>::Default () -> const Collection_Factory&
    {
        return sThe;
    }
    template <typename T>
    void Collection_Factory<T>::Register (const optional<Collection_Factory>& f)
    {
        sThe = f.value_or (Collection_Factory{});
    }

}
