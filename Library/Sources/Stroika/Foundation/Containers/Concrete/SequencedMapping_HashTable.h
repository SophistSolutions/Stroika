/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */

// Moved #includes outside #include guard to avoid deadly embrace
#include "Stroika/Foundation/StroikaPreComp.h"

#include "Stroika/Foundation/Common/Compare.h"
#include "Stroika/Foundation/Containers/DataStructures/InsertionOrderedHashTable.h"
#include "Stroika/Foundation/Containers/Private/ArraySupport.h"
#include "Stroika/Foundation/Containers/SequencedMapping.h"
#include "Stroika/Foundation/Cryptography/Digest/HashBase.h"

#ifndef _Stroika_Foundation_Containers_Concrete_SequencedMapping_HashTable_h_
#define _Stroika_Foundation_Containers_Concrete_SequencedMapping_HashTable_h_

/**
 *  \file
 *
 *  \note Code-Status:  <a href="Code-Status.md#Alpha">Alpha</a>
 */

namespace Stroika::Foundation::Containers::Concrete {

    /**
     *  \brief   SequencedMapping_HashTable<KEY_TYPE, MAPPED_VALUE_TYPE> is a SequencedMapping - iterating in the order its keys were
     *           added - with hashed lookup (a DataStructures::InsertionOrderedHashTable).
     *
     * \note Runtime performance/complexity:
     *      o   Lookup (), ContainsKey (), Add () and RemoveIf (): O(1) on average (hashed)
     *      o   Remove (iterator), Update (), size (): O(1); Remove amortized (a removed element leaves a tombstone, compacted
     *          away once tombstones outnumber the elements)
     *      o   Iteration walks an array, in order.
     *      o   Memory: sizeof (KeyValuePair<KEY_TYPE, MAPPED_VALUE_TYPE>) + 8 bytes an element, times the array's spare capacity;
     *          plus 4 to 8 bytes an element for the hashed index, past 8 elements (\see DataStructures::InsertionOrderedHashTable).
     *          reserve () sizes both ahead of adds; shrink_to_fit () trims them.
     *
     *  \note   \em Thread-Safety   <a href="Thread-Safety.md#C++-Standard-Thread-Safety">C++-Standard-Thread-Safety</a>
     */
    template <typename KEY_TYPE, typename MAPPED_VALUE_TYPE>
    class SequencedMapping_HashTable
        : public Private_::ArrayBasedContainer<SequencedMapping_HashTable<KEY_TYPE, MAPPED_VALUE_TYPE>, SequencedMapping<KEY_TYPE, MAPPED_VALUE_TYPE>, true> {
    private:
        using inherited =
            Private_::ArrayBasedContainer<SequencedMapping_HashTable<KEY_TYPE, MAPPED_VALUE_TYPE>, SequencedMapping<KEY_TYPE, MAPPED_VALUE_TYPE>, true>;

    public:
        using KeyEqualsCompareFunctionType = typename inherited::KeyEqualsCompareFunctionType;
        using key_type                     = typename inherited::key_type;
        using value_type                   = typename inherited::value_type;
        using mapped_type                  = typename inherited::mapped_type;

    public:
        /**
         *  \brief The DataStructures::InsertionOrderedHashTable a SequencedMapping_HashTable holds: build one directly - an Add with no
         *         virtual call - and move it into a SequencedMapping_HashTable
         */
        template <Cryptography::Digest::IHashFunction<KEY_TYPE> KEY_HASHER = hash<KEY_TYPE>, IEqualsComparer<KEY_TYPE> KEY_EQUALS_COMPARER = equal_to<KEY_TYPE>>
        using INSERTION_ORDERED_HASHTABLE = DataStructures::InsertionOrderedHashTable<KEY_TYPE, MAPPED_VALUE_TYPE, KEY_HASHER, KEY_EQUALS_COMPARER>;

    public:
        /**
         *  \brief An empty SequencedMapping_HashTable, hashing keys with std::hash and comparing them with std::equal_to
         *
         *  \see docs on SequencedMapping<> constructor - except that a key hasher comes with each key equals comparer, and
         *       SequencedMapping_HashTable (INSERTION_ORDERED_HASHTABLE<>&& src) is added. A constructor given elements adds
         *       them in the order given, so iterates them in that order.
         */
        SequencedMapping_HashTable ()
            requires (Cryptography::Digest::IHashFunction<std::hash<KEY_TYPE>, KEY_TYPE> and IEqualsComparer<std::equal_to<KEY_TYPE>, KEY_TYPE>);
        template <Cryptography::Digest::IHashFunction<KEY_TYPE> KEY_HASHER, IEqualsComparer<KEY_TYPE> KEY_EQUALS_COMPARER>
        SequencedMapping_HashTable (DataStructures::InsertionOrderedHashTable<KEY_TYPE, MAPPED_VALUE_TYPE, KEY_HASHER, KEY_EQUALS_COMPARER>&& src); ///< \brief Takes the elements - and their order - of a table built directly
        template <Cryptography::Digest::IHashFunction<KEY_TYPE> KEY_HASHER, IEqualsComparer<KEY_TYPE> KEY_EQUALS_COMPARER>
        explicit SequencedMapping_HashTable (KEY_HASHER&& keyHasher, KEY_EQUALS_COMPARER&& keyEqualsComparer); ///< \brief Empty, hashing keys with keyHasher and comparing them with keyEqualsComparer
        SequencedMapping_HashTable (SequencedMapping_HashTable&&) noexcept = default; ///< \brief Takes the elements, and their order
        SequencedMapping_HashTable (const SequencedMapping_HashTable&) noexcept = default; ///< \brief Shares the elements (copy on write) - and so their order
        SequencedMapping_HashTable (const initializer_list<KeyValuePair<KEY_TYPE, MAPPED_VALUE_TYPE>>& src)
#if not qCompilerAndStdLib_requires_breaks_sometimes_but_static_assert_ok_Buggy
            requires (default_initializable<SequencedMapping_HashTable>)
#endif
        ; ///< \brief src's elements, in its order (a key given twice keeps its first place, with its last value)
        template <typename KEY_HASHER, IEqualsComparer<KEY_TYPE> KEY_EQUALS_COMPARER>
            requires (Cryptography::Digest::IHashFunction<KEY_HASHER, KEY_TYPE>)
        SequencedMapping_HashTable (KEY_HASHER&& keyHasher, KEY_EQUALS_COMPARER&& keyEqualsComparer,
                                    const initializer_list<KeyValuePair<KEY_TYPE, MAPPED_VALUE_TYPE>>& src); ///< \brief src's elements, in its order, with this hasher and comparer
        template <IIterableOfTo<KeyValuePair<KEY_TYPE, MAPPED_VALUE_TYPE>> ITERABLE_OF_ADDABLE>
            requires (
#if qCompilerAndStdLib_default_initializable_broken_Buggy
                is_default_constructible_v<SequencedMapping_HashTable<KEY_TYPE, MAPPED_VALUE_TYPE>>
#else
                default_initializable<SequencedMapping_HashTable<KEY_TYPE, MAPPED_VALUE_TYPE>>
#endif
                and not derived_from<remove_cvref_t<ITERABLE_OF_ADDABLE>, SequencedMapping_HashTable<KEY_TYPE, MAPPED_VALUE_TYPE>>)
        explicit SequencedMapping_HashTable (ITERABLE_OF_ADDABLE&& src)
#if qCompilerAndStdLib_RequiresNotMatchInlineOutOfLineForTemplateClassBeingDefined_Buggy
            : SequencedMapping_HashTable{}
        {
            if constexpr (Common::IHasSizeMethod<ITERABLE_OF_ADDABLE>) {
                this->reserve (src.size ());
            }
            this->AddAll (forward<ITERABLE_OF_ADDABLE> (src));
            AssertRepValidType_ ();
        }
#endif
        ; ///< \brief src's elements, in its iteration order
        template <typename KEY_HASHER, IEqualsComparer<KEY_TYPE> KEY_EQUALS_COMPARER, IIterableOfTo<KeyValuePair<KEY_TYPE, MAPPED_VALUE_TYPE>> ITERABLE_OF_ADDABLE>
        SequencedMapping_HashTable (KEY_HASHER&& keyHasher, KEY_EQUALS_COMPARER&& keyEqualsComparer, ITERABLE_OF_ADDABLE&& src)
            requires (Cryptography::Digest::IHashFunction<KEY_HASHER, KEY_TYPE> and
                      not derived_from<remove_cvref_t<ITERABLE_OF_ADDABLE>, SequencedMapping_HashTable<KEY_TYPE, MAPPED_VALUE_TYPE>>)
#if qCompilerAndStdLib_RequiresNotMatchInlineOutOfLineForTemplateClassBeingDefined_Buggy
            : SequencedMapping_HashTable{forward<KEY_HASHER> (keyHasher), forward<KEY_EQUALS_COMPARER> (keyEqualsComparer)}
        {
            if constexpr (Common::IHasSizeMethod<ITERABLE_OF_ADDABLE>) {
                this->reserve (src.size ());
            }
            this->AddAll (forward<ITERABLE_OF_ADDABLE> (src));
            AssertRepValidType_ ();
        }
#endif
        ; ///< \brief src's elements, in its iteration order, with this hasher and comparer
        template <IInputIterator<KeyValuePair<KEY_TYPE, MAPPED_VALUE_TYPE>> ITERATOR_OF_ADDABLE>
        SequencedMapping_HashTable (ITERATOR_OF_ADDABLE&& start, ITERATOR_OF_ADDABLE&& end)
#if not qCompilerAndStdLib_requires_breaks_sometimes_but_static_assert_ok_Buggy
            requires (default_initializable<SequencedMapping_HashTable>)
#endif
        ; ///< \brief The elements from start to end, in that order
        template <typename KEY_HASHER, IEqualsComparer<KEY_TYPE> KEY_EQUALS_COMPARER, IInputIterator<KeyValuePair<KEY_TYPE, MAPPED_VALUE_TYPE>> ITERATOR_OF_ADDABLE>
        SequencedMapping_HashTable (KEY_HASHER&& keyHasher, KEY_EQUALS_COMPARER&& keyEqualsComparer, ITERATOR_OF_ADDABLE&& start, ITERATOR_OF_ADDABLE&& end)
            requires (Cryptography::Digest::IHashFunction<KEY_HASHER, KEY_TYPE>)
        ; ///< \brief The elements from start to end, in that order, with this hasher and comparer

    public:
        /**
         *  \brief Takes rhs's elements, and their order
         */
        nonvirtual SequencedMapping_HashTable& operator= (SequencedMapping_HashTable&&) noexcept = default;
        nonvirtual SequencedMapping_HashTable& operator= (const SequencedMapping_HashTable&) = default; ///< \brief Shares rhs's elements (copy on write) - and so their order

    private:
        using IImplRepBase_ = Private_::ArrayBasedContainerIRep<typename SequencedMapping<KEY_TYPE, MAPPED_VALUE_TYPE>::_IRep>;
        template <qCompilerAndStdLib_ConstraintDiffersInTemplateRedeclaration_BWA (Cryptography::Digest::IHashFunction<KEY_TYPE>) KEY_HASHER,
                  qCompilerAndStdLib_ConstraintDiffersInTemplateRedeclaration_BWA (IEqualsComparer<KEY_TYPE>) KEY_EQUALS_COMPARER>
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
#include "SequencedMapping_HashTable.inl"

#endif /*_Stroika_Foundation_Containers_Concrete_SequencedMapping_HashTable_h_ */
