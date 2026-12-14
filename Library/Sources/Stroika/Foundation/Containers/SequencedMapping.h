/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */

// Moved #includes outside #include guard to avoid deadly embrace
#include "Stroika/Foundation/StroikaPreComp.h"

#include "Stroika/Foundation/Common/Concepts.h"
#include "Stroika/Foundation/Containers/Mapping.h"

#ifndef _Stroika_Foundation_Containers_SequencedMapping_h_
#define _Stroika_Foundation_Containers_SequencedMapping_h_ 1

/**
 *
 *  \note Code-Status:  <a href="Code-Status.md#Alpha">Alpha</a>
 *
 */

namespace Stroika::Foundation::Containers {

    /**
     *  \brief A SequencedMapping is a Mapping that iterates in the order its keys were added - as a SortedMapping iterates in its
     *         keys' order.
     *
     *  A Mapping promises no order; a SequencedMapping's order is its contract:
     *      o   Iteration - and so Keys (), MappedValues (), and anything else walking it - goes in the order the keys were added.
     *      o   Add of a key not present puts it last.
     *      o   Add of a key already present changes its value in place (AddReplaceMode::eAddReplaces, Add's default): the key keeps
     *          its position. AddReplaceMode::eAddIfMissing leaves the key, and its value, alone.
     *      o   Remove, RemoveIf, RemoveAll (...) and RetainAll leave the others in their order; a key removed and added again
     *          goes last. Update (iterator, value) changes a value in place.
     *      o   A copy keeps the order - so does a Mapping assigned from a SequencedMapping, which shares its representation.
     *      o   Built from an iterable, an iterator range or an initializer_list, a SequencedMapping takes their order (a key given
     *          twice keeps its first place, with its last value). Where (), Map () and WithKeys () give one in this one's order.
     *
     *  Choose it over a Mapping where the order is seen - by a person, or by a peer: a file, a query string, a document read and
     *  written back; and over a SortedMapping where that order is the writer's, not the keys'.
     *
     *  In an API, as with SortedMapping: return, or hold in a field, a SequencedMapping where the order is promised to whoever
     *  gets it - its type keeps the promise, where a Mapping field, assigned a hashed Mapping, silently loses the order; take a
     *  plain Mapping where the order given is only kept (a writer writing in iteration order).
     *
     *  @aliases LinkedHashMap and SequencedMap (Java), dict (Python 3.7 and later), IndexMap (Rust)
     *
     *  @see    Mapping<Key,T>
     *  @see    SequencedAssociation<Key,T> - a key may hold several values
     *  @see    SortedMapping<Key,T>
     *
     *  \note   \em Thread-Safety   <a href="Thread-Safety.md#C++-Standard-Thread-Safety">C++-Standard-Thread-Safety</a>
     *
     *  \note   See <a href="./ReadMe.md">ReadMe.md</a> for common features of all Stroika containers (especially
     *          constructors, iterators, etc)
     *
     *  \note   TODO: no re-ordering or access by position yet (an O(1) Last, GetAt/IndexOf, MoveToEnd, insert before) - deferred until a
     *          caller needs one: @see https://github.com/SophistSolutions/Stroika/issues/1350
     *
     *  \em Concrete Implementations:
     *      o   @see Concrete::SequencedMapping_HashTable<>
     *
     *  \em Factory:
     *      @see SequencedMapping_Factory<> to see default implementations: a Concrete::SequencedMapping_HashTable (hashed lookup).
     *
     *  \note <a href="Design-Overview.md#Comparisons">Comparisons</a>:
     *      o   operator== is Mapping's: two are equal if they hold the same keys, each with the same value - in any order (as
     *          Java's LinkedHashMap and Python's dict compare). SequentialEquals (from Iterable) compares their order too.
     *
     *      o   There is no operator<=>: comparing in sequence would disagree with that equality, and the keys need not be ordered.
     */
    template <typename KEY_TYPE, typename MAPPED_VALUE_TYPE>
    class SequencedMapping : public Mapping<KEY_TYPE, MAPPED_VALUE_TYPE> {
    private:
        using inherited = Mapping<KEY_TYPE, MAPPED_VALUE_TYPE>;

    protected:
        class _IRep;

    public:
        /**
         *  Use this typedef in templates to recover the basic functional container pattern of concrete types.
         */
        using ArchetypeContainerType = SequencedMapping;

    public:
        /**
         *  This constructor creates a concrete sequenced mapping object, either empty, or initialized with any argument values -
         *  added in their order, so iterated in it.
         *
         *  The underlying data structure of the SequencedMapping is chosen by @see Factory::SequencedMapping_Factory<>
         *
         *  \par Example Usage
         *      \code
         *          SequencedMapping<String, int> m{{"zebra", 1}, {"apple", 2}};
         *          m.Add ("mango", 3);
         *          EXPECT_EQ (m.Keys ().As<vector<String>> (), (vector<String>{"zebra", "apple", "mango"}));
         *      \endcode
         *
         *  \note   <a href="ReadMe.md#Container Constructors">See general information about container constructors that applies here</a>
         */
        SequencedMapping ()
            requires (IEqualsComparer<equal_to<KEY_TYPE>, KEY_TYPE>);
        template <IEqualsComparer<KEY_TYPE> KEY_EQUALS_COMPARER>
        explicit SequencedMapping (KEY_EQUALS_COMPARER&& keyEqualsComparer); ///< \brief Empty, comparing keys with keyEqualsComparer
        SequencedMapping (SequencedMapping&&) noexcept      = default;       ///< \brief Takes the elements, and their order
        SequencedMapping (const SequencedMapping&) noexcept = default; ///< \brief Shares the elements (copy on write) - and so their order
        SequencedMapping (const initializer_list<KeyValuePair<KEY_TYPE, MAPPED_VALUE_TYPE>>& src)
            requires (IEqualsComparer<equal_to<KEY_TYPE>, KEY_TYPE>); ///< \brief src's elements, in its order
        template <IEqualsComparer<KEY_TYPE> KEY_EQUALS_COMPARER>
        SequencedMapping (KEY_EQUALS_COMPARER&& keyEqualsComparer, const initializer_list<KeyValuePair<KEY_TYPE, MAPPED_VALUE_TYPE>>& src); ///< \brief src's elements, in its order, comparing keys with keyEqualsComparer
        template <IIterableOfTo<KeyValuePair<KEY_TYPE, MAPPED_VALUE_TYPE>> ITERABLE_OF_ADDABLE>
        explicit SequencedMapping (ITERABLE_OF_ADDABLE&& src)
            requires (IEqualsComparer<equal_to<KEY_TYPE>, KEY_TYPE> and
                      not derived_from<remove_cvref_t<ITERABLE_OF_ADDABLE>, SequencedMapping<KEY_TYPE, MAPPED_VALUE_TYPE>>)
#if qCompilerAndStdLib_RequiresNotMatchInlineOutOfLineForTemplateClassBeingDefined_Buggy
            : SequencedMapping{}
        {
            _AssertRepValidType ();
            this->AddAll (forward<ITERABLE_OF_ADDABLE> (src));
            _AssertRepValidType ();
        }
#endif
        ; ///< \brief src's elements, in its iteration order
        template <IEqualsComparer<KEY_TYPE> KEY_EQUALS_COMPARER, IIterableOfTo<KeyValuePair<KEY_TYPE, MAPPED_VALUE_TYPE>> ITERABLE_OF_ADDABLE>
        SequencedMapping (KEY_EQUALS_COMPARER&& keyEqualsComparer, ITERABLE_OF_ADDABLE&& src); ///< \brief src's elements, in its iteration order, comparing keys with keyEqualsComparer
        template <IInputIterator<KeyValuePair<KEY_TYPE, MAPPED_VALUE_TYPE>> ITERATOR_OF_ADDABLE, sentinel_for<remove_cvref_t<ITERATOR_OF_ADDABLE>> ITERATOR_OF_ADDABLE2>
        SequencedMapping (ITERATOR_OF_ADDABLE&& start, ITERATOR_OF_ADDABLE2&& end)
            requires (IEqualsComparer<equal_to<KEY_TYPE>, KEY_TYPE>); ///< \brief The elements from start to end, in that order
        template <IEqualsComparer<KEY_TYPE> KEY_EQUALS_COMPARER, IInputIterator<KeyValuePair<KEY_TYPE, MAPPED_VALUE_TYPE>> ITERATOR_OF_ADDABLE,
                  sentinel_for<remove_cvref_t<ITERATOR_OF_ADDABLE>> ITERATOR_OF_ADDABLE2>
        SequencedMapping (KEY_EQUALS_COMPARER&& keyEqualsComparer, ITERATOR_OF_ADDABLE&& start,
                          ITERATOR_OF_ADDABLE2&& end); ///< \brief The elements from start to end, in that order, comparing keys with keyEqualsComparer

    protected:
        /**
         *  \brief Wraps a rep that keeps SequencedMapping's contract (a concrete SequencedMapping's)
         */
        explicit SequencedMapping (shared_ptr<_IRep>&& src) noexcept;
        explicit SequencedMapping (const shared_ptr<_IRep>& src) noexcept; ///< \brief Wraps a rep that keeps SequencedMapping's contract (a concrete SequencedMapping's)

    public:
        /**
         *  \brief Takes rhs's elements, and their order
         */
        nonvirtual SequencedMapping& operator= (SequencedMapping&&) noexcept = default;
        nonvirtual SequencedMapping& operator= (const SequencedMapping&) = default; ///< \brief Shares rhs's elements (copy on write) - and so their order

    public:
        /**
         * \brief 'override' Iterable<>::Map () function so RESULT_CONTAINER defaults to SequencedMapping - a clone of this rep (its
         *        backend and comparer), given the mapped elements in this one's order.
         */
        template <typename RESULT_CONTAINER = SequencedMapping<KEY_TYPE, MAPPED_VALUE_TYPE>, invocable<KeyValuePair<KEY_TYPE, MAPPED_VALUE_TYPE>> ELEMENT_MAPPER>
        nonvirtual RESULT_CONTAINER Map (ELEMENT_MAPPER&& elementMapper) const
            requires (convertible_to<invoke_result_t<ELEMENT_MAPPER, KeyValuePair<KEY_TYPE, MAPPED_VALUE_TYPE>>, typename RESULT_CONTAINER::value_type> or
                      convertible_to<invoke_result_t<ELEMENT_MAPPER, KeyValuePair<KEY_TYPE, MAPPED_VALUE_TYPE>>, optional<typename RESULT_CONTAINER::value_type>>)
        ;

    public:
        /**
         *  \brief subset of this SequencedMapping matching filter-function (on the key, or the key and value), in this one's order
         *
         *  As Mapping's Where, but RESULT_CONTAINER defaults to SequencedMapping - a clone of this rep (its backend and comparer).
         */
        template <derived_from<Iterable<KeyValuePair<KEY_TYPE, MAPPED_VALUE_TYPE>>> RESULT_CONTAINER = SequencedMapping<KEY_TYPE, MAPPED_VALUE_TYPE>, typename INCLUDE_PREDICATE>
        nonvirtual RESULT_CONTAINER Where (INCLUDE_PREDICATE&& includeIfTrue) const
            requires (predicate<INCLUDE_PREDICATE, KEY_TYPE> or predicate<INCLUDE_PREDICATE, KeyValuePair<KEY_TYPE, MAPPED_VALUE_TYPE>>);

    public:
        /**
         *  \brief subset of this SequencedMapping whose keys are in includeKeys, in this one's order
         *
         *  As Mapping's WithKeys, but a SequencedMapping - a clone of this rep (its backend and comparer).
         */
        template <IIterableOfTo<KEY_TYPE> ITERABLE_OF_KEY_TYPE>
        nonvirtual SequencedMapping WithKeys (const ITERABLE_OF_KEY_TYPE& includeKeys) const;
        nonvirtual SequencedMapping WithKeys (const initializer_list<KEY_TYPE>& includeKeys) const; ///< \brief subset of this SequencedMapping whose keys are in includeKeys, in this one's order

    public:
        /**
         *  \brief As Mapping's RetainAll - removes the elements whose keys are not in items - and those kept keep their order
         */
        template <IIterableOfTo<KEY_TYPE> ITERABLE_OF_KEY_TYPE>
        nonvirtual void RetainAll (const ITERABLE_OF_KEY_TYPE& items);

    protected:
        /**
         */
        template <typename T2>
        using _SafeReadRepAccessor = typename inherited::template _SafeReadRepAccessor<T2>;

    protected:
        /**
         */
        template <typename T2>
        using _SafeReadWriteRepAccessor = typename inherited::template _SafeReadWriteRepAccessor<T2>;

    protected:
        nonvirtual void _AssertRepValidType () const;

    private:
        nonvirtual shared_ptr<_IRep> CloneEmptyRep_ () const;
    };

    /**
     *  \brief  Implementation detail for SequencedMapping<T> implementors.
     *
     *  Protected abstract interface to support concrete implementations of the SequencedMapping<T> container API. It adds no
     *  methods to Mapping's: what it adds is the promise - iteration in the order the keys were added, as SequencedMapping
     *  describes - which each implementation keeps.
     */
    template <typename KEY_TYPE, typename MAPPED_VALUE_TYPE>
    class SequencedMapping<KEY_TYPE, MAPPED_VALUE_TYPE>::_IRep : public Mapping<KEY_TYPE, MAPPED_VALUE_TYPE>::_IRep {
    private:
        using inherited = typename Mapping<KEY_TYPE, MAPPED_VALUE_TYPE>::_IRep;
    };

}

/*
 ********************************************************************************
 ******************************* Implementation Details *************************
 ********************************************************************************
 */
#include "SequencedMapping.inl"

#endif /*_Stroika_Foundation_Containers_SequencedMapping_h_ */
