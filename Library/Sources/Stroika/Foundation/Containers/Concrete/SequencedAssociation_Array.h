/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */

// Moved #includes outside #include guard to avoid deadly embrace
#include "Stroika/Foundation/StroikaPreComp.h"

#include "Stroika/Foundation/Containers/Private/ArraySupport.h"
#include "Stroika/Foundation/Containers/SequencedAssociation.h"

#ifndef _Stroika_Foundation_Containers_Concrete_SequencedAssociation_Array_h_
#define _Stroika_Foundation_Containers_Concrete_SequencedAssociation_Array_h_

/**
 *  \file
 *
 *  \note Code-Status:  <a href="Code-Status.md#Alpha">Alpha</a>
 */

namespace Stroika::Foundation::Containers::Concrete {

    /**
     *  \brief   SequencedAssociation_Array<KEY_TYPE, MAPPED_VALUE_TYPE> is a SequencedAssociation - iterating in the order its elements
     *           were added - kept in an array, in that order.
     *
     * \note Runtime performance/complexity:
     *      o   Add (): O(1) amortized (appended)
     *      o   Lookup (), ContainsKey (), OccurrencesOf (), RemoveIf (key): O(N) - each compares the keys one by one, so they suit the
     *          few elements of a form or a request's header lines; with any key comparer
     *      o   Remove (iterator): O(N) - the elements after it move down; Update (): O(1)
     *      o   Iteration walks the array, in order.
     *      o   Memory: sizeof (KeyValuePair<KEY_TYPE, MAPPED_VALUE_TYPE>) an element, times the array's spare capacity. reserve ()
     *          sizes it ahead of adds; shrink_to_fit () trims it.
     *
     *  \note   \em Thread-Safety   <a href="Thread-Safety.md#C++-Standard-Thread-Safety">C++-Standard-Thread-Safety</a>
     */
    template <typename KEY_TYPE, typename MAPPED_VALUE_TYPE>
    class SequencedAssociation_Array
        : public Private_::ArrayBasedContainer<SequencedAssociation_Array<KEY_TYPE, MAPPED_VALUE_TYPE>, SequencedAssociation<KEY_TYPE, MAPPED_VALUE_TYPE>, true> {
    private:
        using inherited =
            Private_::ArrayBasedContainer<SequencedAssociation_Array<KEY_TYPE, MAPPED_VALUE_TYPE>, SequencedAssociation<KEY_TYPE, MAPPED_VALUE_TYPE>, true>;

    public:
        using KeyEqualsCompareFunctionType = typename inherited::KeyEqualsCompareFunctionType;
        using key_type                     = typename inherited::key_type;
        using value_type                   = typename inherited::value_type;
        using mapped_type                  = typename inherited::mapped_type;

    public:
        /**
         *  \brief An empty SequencedAssociation_Array, comparing keys with std::equal_to
         *
         *  \see docs on SequencedAssociation<> constructor. A constructor given elements adds them in the order given, so iterates
         *       them in that order.
         */
        SequencedAssociation_Array ()
            requires (IEqualsComparer<equal_to<KEY_TYPE>, KEY_TYPE>);
        template <IEqualsComparer<KEY_TYPE> KEY_EQUALS_COMPARER>
        explicit SequencedAssociation_Array (KEY_EQUALS_COMPARER&& keyEqualsComparer); ///< \brief Empty, comparing keys with keyEqualsComparer
        SequencedAssociation_Array (SequencedAssociation_Array&&) noexcept = default; ///< \brief Takes the elements, and their order
        SequencedAssociation_Array (const SequencedAssociation_Array&) noexcept = default; ///< \brief Shares the elements (copy on write) - and so their order
        SequencedAssociation_Array (const initializer_list<KeyValuePair<KEY_TYPE, MAPPED_VALUE_TYPE>>& src)
            requires (IEqualsComparer<equal_to<KEY_TYPE>, KEY_TYPE>); ///< \brief src's elements, in its order
        template <IEqualsComparer<KEY_TYPE> KEY_EQUALS_COMPARER>
        SequencedAssociation_Array (KEY_EQUALS_COMPARER&& keyEqualsComparer,
                                    const initializer_list<KeyValuePair<KEY_TYPE, MAPPED_VALUE_TYPE>>& src); ///< \brief src's elements, in its order, comparing keys with keyEqualsComparer
        template <IIterableOfTo<KeyValuePair<KEY_TYPE, MAPPED_VALUE_TYPE>> ITERABLE_OF_ADDABLE>
        explicit SequencedAssociation_Array (ITERABLE_OF_ADDABLE&& src)
            requires (IEqualsComparer<equal_to<KEY_TYPE>, KEY_TYPE> and
                      not derived_from<remove_cvref_t<ITERABLE_OF_ADDABLE>, SequencedAssociation_Array<KEY_TYPE, MAPPED_VALUE_TYPE>>)
#if qCompilerAndStdLib_RequiresNotMatchInlineOutOfLineForTemplateClassBeingDefined_Buggy
            : SequencedAssociation_Array{}
        {
            if constexpr (Common::IHasSizeMethod<ITERABLE_OF_ADDABLE>) {
                this->reserve (src.size ());
            }
            this->AddAll (forward<ITERABLE_OF_ADDABLE> (src));
            AssertRepValidType_ ();
        }
#endif
        ; ///< \brief src's elements, in its iteration order
        template <IEqualsComparer<KEY_TYPE> KEY_EQUALS_COMPARER, IIterableOfTo<KeyValuePair<KEY_TYPE, MAPPED_VALUE_TYPE>> ITERABLE_OF_ADDABLE>
        SequencedAssociation_Array (KEY_EQUALS_COMPARER&& keyEqualsComparer, ITERABLE_OF_ADDABLE&& src); ///< \brief src's elements, in its iteration order, comparing keys with keyEqualsComparer
        template <IInputIterator<KeyValuePair<KEY_TYPE, MAPPED_VALUE_TYPE>> ITERATOR_OF_ADDABLE>
        SequencedAssociation_Array (ITERATOR_OF_ADDABLE&& start, ITERATOR_OF_ADDABLE&& end)
            requires (IEqualsComparer<equal_to<KEY_TYPE>, KEY_TYPE>); ///< \brief The elements from start to end, in that order
        template <IEqualsComparer<KEY_TYPE> KEY_EQUALS_COMPARER, IInputIterator<KeyValuePair<KEY_TYPE, MAPPED_VALUE_TYPE>> ITERATOR_OF_ADDABLE>
        SequencedAssociation_Array (KEY_EQUALS_COMPARER&& keyEqualsComparer, ITERATOR_OF_ADDABLE&& start,
                                    ITERATOR_OF_ADDABLE&& end); ///< \brief The elements from start to end, in that order, comparing keys with keyEqualsComparer

    public:
        /**
         *  \brief Takes rhs's elements, and their order
         */
        nonvirtual SequencedAssociation_Array& operator= (SequencedAssociation_Array&&) noexcept = default;
        nonvirtual SequencedAssociation_Array& operator= (const SequencedAssociation_Array&) = default; ///< \brief Shares rhs's elements (copy on write) - and so their order

    private:
        using IImplRepBase_ = Private_::ArrayBasedContainerIRep<typename SequencedAssociation<KEY_TYPE, MAPPED_VALUE_TYPE>::_IRep>;
        template <qCompilerAndStdLib_ConstraintDiffersInTemplateRedeclaration_BWA (IEqualsComparer<KEY_TYPE>) KEY_EQUALS_COMPARER>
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
#include "SequencedAssociation_Array.inl"

#endif /*_Stroika_Foundation_Containers_Concrete_SequencedAssociation_Array_h_ */
