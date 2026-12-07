/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */

#ifndef _Stroika_Foundation_Containers_Concrete_SortedKeyedCollection_SkipList_h_
#define _Stroika_Foundation_Containers_Concrete_SortedKeyedCollection_SkipList_h_

#include "Stroika/Foundation/StroikaPreComp.h"

#include "Stroika/Foundation/Containers/DataStructures/SkipList.h"
#include "Stroika/Foundation/Containers/Private/SkipListSupport.h"
#include "Stroika/Foundation/Containers/SortedKeyedCollection.h"

/**
 *  \file
 *
 *  \note Code-Status:  <a href="Code-Status.md#Beta">Beta</a>
 *
 */
namespace Stroika::Foundation::Containers::Concrete {

    using Common::IThreeWayComparer;

    /**
     *  \brief   SortedKeyedCollection_SkipList<T, KEY_TYPE, TRAITS> is an SkipList-based concrete implementation of the SortedKeyedCollection<T, KEY_TYPE, TRAITS> container pattern.
     *
     * \note Runtime performance/complexity:
     *      Very good low overhead implementation
     *
     *      o   size () is constant complexity
     *
     *  \note   \em Thread-Safety   <a href="Thread-Safety.md#C++-Standard-Thread-Safety">C++-Standard-Thread-Safety</a>
     */
    template <typename T, typename KEY_TYPE, typename TRAITS = KeyedCollectionSupport::DefaultTraits<T, KEY_TYPE>>
    class SortedKeyedCollection_SkipList
        : public Private_::SkipListBasedContainer<SortedKeyedCollection_SkipList<T, KEY_TYPE, TRAITS>, SortedKeyedCollection<T, KEY_TYPE, TRAITS>, true> {
    private:
        using inherited =
            Private_::SkipListBasedContainer<SortedKeyedCollection_SkipList<T, KEY_TYPE, TRAITS>, SortedKeyedCollection<T, KEY_TYPE, TRAITS>, true>;

    public:
        using TraitsType              = typename inherited::TraitsType;
        using KeyExtractorType        = typename inherited::KeyExtractorType;
        using KeyEqualityComparerType = typename inherited::KeyEqualityComparerType;
        using KeyThreeWayComparerType = typename inherited::KeyThreeWayComparerType;
        using KeyType                 = typename inherited::KeyType;
        using key_type                = typename inherited::key_type;
        using value_type              = typename inherited::value_type;

    public:
        template <IThreeWayComparer<KEY_TYPE> KEY_COMPARER = compare_three_way>
        struct SKIPLIST_ELT_COMPARER {
            SKIPLIST_ELT_COMPARER (const KeyExtractorType& keyExtractor, const KEY_COMPARER& keyComparer = KEY_COMPARER{})
                : fKeyExtractor{keyExtractor}
                , fKeyComparer{keyComparer}
            {
            }
            constexpr auto operator() (const T& l, const T& r) const
            {
                return fKeyComparer (fKeyExtractor (l), fKeyExtractor (r));
            }
            constexpr auto operator() (const KEY_TYPE& l, const T& r) const
            {
                return fKeyComparer (l, fKeyExtractor (r));
            }
            constexpr auto operator() (const T& l, const KEY_TYPE& r) const
            {
                return fKeyComparer (fKeyExtractor (l), r);
            }
            constexpr auto operator() (const KEY_TYPE& l, const KEY_TYPE& r) const
            {
                return fKeyComparer (l, r);
            }
            Stroika_ATTRIBUTE_NO_UNIQUE_ADDRESS KeyExtractorType fKeyExtractor;
            Stroika_ATTRIBUTE_NO_UNIQUE_ADDRESS KEY_COMPARER     fKeyComparer;
        };

        /**
         *  AddOrExtendOrReplaceMode::eAddReplaces makes sense cuz KeyedCollection<>::Add () will REPLACE the value.
         */
        template <IThreeWayComparer<KEY_TYPE> KEY_COMPARER = compare_three_way>
        using SKIPLISTTRAITS =
            DataStructures::SkipListSupport::DefaultTraits<T, SKIPLIST_ELT_COMPARER<KEY_COMPARER>, AddOrExtendOrReplaceMode::eAddReplaces, KEY_TYPE>;

        /**
         *  \brief SKIPLIST is SkipList that can be used inside SortedMapping_SkipList
         */
        template <IThreeWayComparer<KEY_TYPE> KEY_COMPARER = compare_three_way>
        using SKIPLIST = DataStructures::SkipList<T, void, SKIPLISTTRAITS<KEY_COMPARER>>;

    public:
        template <IThreeWayComparer<KEY_TYPE> COMPARER = compare_three_way>
        SortedKeyedCollection_SkipList (COMPARER&& keyComparer = COMPARER{})
            requires (KeyedCollectionSupport::IExtractorCanBeDefaulted<T, KEY_TYPE, TRAITS>);
        SortedKeyedCollection_SkipList (SortedKeyedCollection_SkipList&&) noexcept      = default;
        SortedKeyedCollection_SkipList (const SortedKeyedCollection_SkipList&) noexcept = default;
        template <IThreeWayComparer<KEY_TYPE> COMPARER = compare_three_way>
        SortedKeyedCollection_SkipList (const KeyExtractorType& keyExtractor, COMPARER&& keyComparer = COMPARER{});
        template <IIterableOfTo<T> ITERABLE_OF_ADDABLE, IThreeWayComparer<KEY_TYPE> COMPARER = equal_to<KEY_TYPE>>
            requires (KeyedCollectionSupport::IExtractorCanBeDefaulted<T, KEY_TYPE, TRAITS> and
                      not derived_from<remove_cvref_t<ITERABLE_OF_ADDABLE>, SortedKeyedCollection_SkipList<T, KEY_TYPE, TRAITS>>)
        SortedKeyedCollection_SkipList (ITERABLE_OF_ADDABLE&& src)
#if qCompilerAndStdLib_RequiresNotMatchInlineOutOfLineForTemplateClassBeingDefined_Buggy
            : SortedKeyedCollection_SkipList{KeyExtractorType{}, COMPARER{}}
        {
            this->AddAll (src);
            AssertRepValidType_ ();
        }
#endif
        ;
        template <IIterableOfTo<T> ITERABLE_OF_ADDABLE, IThreeWayComparer<KEY_TYPE> COMPARER = compare_three_way>
        SortedKeyedCollection_SkipList (COMPARER&& keyComparer, ITERABLE_OF_ADDABLE&& src)
            requires (KeyedCollectionSupport::IExtractorCanBeDefaulted<T, KEY_TYPE, TRAITS>);
        template <IThreeWayComparer<KEY_TYPE> COMPARER, IIterableOfTo<T> ITERABLE_OF_ADDABLE>
        SortedKeyedCollection_SkipList (const KeyExtractorType& keyExtractor, COMPARER&& keyComparer, ITERABLE_OF_ADDABLE&& src);
        template <IInputIterator<T> ITERATOR_OF_ADDABLE, IThreeWayComparer<KEY_TYPE> COMPARER = compare_three_way>
        SortedKeyedCollection_SkipList (ITERATOR_OF_ADDABLE&& start, ITERATOR_OF_ADDABLE&& end)
            requires (KeyedCollectionSupport::IExtractorCanBeDefaulted<T, KEY_TYPE, TRAITS>);
        template <IInputIterator<T> ITERATOR_OF_ADDABLE, IThreeWayComparer<KEY_TYPE> COMPARER = compare_three_way>
        SortedKeyedCollection_SkipList (COMPARER&& keyComparer, ITERATOR_OF_ADDABLE&& start, ITERATOR_OF_ADDABLE&& end)
            requires (KeyedCollectionSupport::IExtractorCanBeDefaulted<T, KEY_TYPE, TRAITS>);
        template <IThreeWayComparer<KEY_TYPE> COMPARER, IInputIterator<T> ITERATOR_OF_ADDABLE>
        SortedKeyedCollection_SkipList (const KeyExtractorType& keyExtractor, COMPARER&& keyComparer, ITERATOR_OF_ADDABLE&& start,
                                        ITERATOR_OF_ADDABLE&& end);

    public:
        /**
         */
        nonvirtual SortedKeyedCollection_SkipList& operator= (SortedKeyedCollection_SkipList&&) noexcept = default;
        nonvirtual SortedKeyedCollection_SkipList& operator= (const SortedKeyedCollection_SkipList&)     = default;

    private:
        using IImplRepBase_ = Private_::SkipListBasedContainerIRep<typename SortedKeyedCollection<T, KEY_TYPE, TRAITS>::_IRep>;
        template <qCompilerAndStdLib_ConstraintDiffersInTemplateRedeclaration_BWA (IThreeWayComparer<KEY_TYPE>) COMPARER>
        class Rep_;

    private:
        nonvirtual void AssertRepValidType_ () const;

    private:
        friend inherited;
    };

}

/*
 ********************************************************************************
 ******************************* Implementation Details *************************
 ********************************************************************************
 */
#include "SortedKeyedCollection_SkipList.inl"

#endif /*_Stroika_Foundation_Containers_Concrete_SortedKeyedCollection_SkipList_h_ */
