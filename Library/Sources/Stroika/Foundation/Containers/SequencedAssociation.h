/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */

// Moved #includes outside #include guard to avoid deadly embrace
#include "Stroika/Foundation/StroikaPreComp.h"

#include "Stroika/Foundation/Common/Concepts.h"
#include "Stroika/Foundation/Containers/Association.h"

#ifndef _Stroika_Foundation_Containers_SequencedAssociation_h_
#define _Stroika_Foundation_Containers_SequencedAssociation_h_ 1

/**
 *
 *  \note Code-Status:  <a href="Code-Status.md#Alpha">Alpha</a>
 *
 */

namespace Stroika::Foundation::Containers {

    /**
     *  \brief A SequencedAssociation is an Association that iterates in the order its elements (key-value pairs) were added - as a
     *         SequencedMapping does, but a key may hold several values.
     *
     *  An Association promises no order; a SequencedAssociation's order is its contract:
     *      o   Iteration - and so Keys (), MappedValues (), As<> (), and anything else walking it - goes in the order the elements were
     *          added, one key's elements among the others' as they came: adding a=1, b=2, a=3 iterates a=1, b=2, a=3.
     *      o   Add (key, value) puts the element last - always, its key already present or not: an Association keeps every pair (it
     *          has no AddReplaceMode). AddAll, operator+= and operator+ add the argument's elements last, in its order.
     *      o   Lookup (key) - and operator[] - gives the key's values in the order they were added; LookupOne (key), LookupOneValue
     *          and LookupOneChecked the first.
     *      o   Remove (key) and RemoveIf (key) remove the key's first element. Every removal - those, Remove (iterator), RemoveAll (...),
     *          operator-= and RetainAll - leaves the others in their order; an element removed and added again goes last.
     *          Update (iterator, value) changes a value in place.
     *      o   A copy keeps the order - so does an Association assigned from a SequencedAssociation, which shares its representation.
     *      o   Built from an iterable, an iterator range or an initializer_list, a SequencedAssociation takes their order. Where (),
     *          Map () and WithKeys () give one in this one's order.
     *
     *  Choose it over an Association where the order is seen - form data (?tag=a&tag=b) or HTTP header lines, read and written
     *  back; and over a SequencedMapping where a key may repeat.
     *
     *  In an API, as with SortedAssociation: return, or hold in a field, a SequencedAssociation where the order is promised to
     *  whoever gets it - its type keeps the promise; take a plain Association where the order given is only kept (a writer
     *  writing in iteration order).
     *
     *  @aliases LinkedListMultimap (Guava), MultiDict (Python's multidict package)
     *
     *  @see    Association<Key,T>
     *  @see    SequencedMapping<Key,T>
     *  @see    SortedAssociation<Key,T>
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
     *      o   @see Concrete::SequencedAssociation_Array<>
     *
     *  \em Factory:
     *      @see SequencedAssociation_Factory<> to see default implementations: a Concrete::SequencedAssociation_Array - an Add
     *      appends; a lookup compares the keys one by one, quick for the few elements of a form or a request's header lines.
     *
     *  \note <a href="Design-Overview.md#Comparisons">Comparisons</a>:
     *      o   operator== is Association's: two are equal if they hold the same key-value pairs, each as many times - in any order.
     *          SequentialEquals (from Iterable) compares their order too.
     *
     *      o   There is no operator<=>: comparing in sequence would disagree with that equality, and the keys need not be ordered.
     */
    template <typename KEY_TYPE, typename MAPPED_VALUE_TYPE>
    class SequencedAssociation : public Association<KEY_TYPE, MAPPED_VALUE_TYPE> {
    private:
        using inherited = Association<KEY_TYPE, MAPPED_VALUE_TYPE>;

    protected:
        class _IRep;

    public:
        /**
         *  Use this typedef in templates to recover the basic functional container pattern of concrete types.
         */
        using ArchetypeContainerType = SequencedAssociation;

    public:
        /**
         *  This constructor creates a concrete sequenced association object, either empty, or initialized with any argument values -
         *  added in their order, so iterated in it.
         *
         *  The underlying data structure of the SequencedAssociation is chosen by @see Factory::SequencedAssociation_Factory<>
         *
         *  \par Example Usage
         *      \code
         *          SequencedAssociation<String, String> form{{"tag", "b"}, {"q", "x"}};
         *          form.Add ("tag", "a");
         *          EXPECT_EQ (form.Keys ().As<vector<String>> (), (vector<String>{"tag", "q", "tag"}));
         *          EXPECT_EQ (form.Lookup ("tag").As<vector<String>> (), (vector<String>{"b", "a"}));
         *      \endcode
         *
         *  \note   <a href="ReadMe.md#Container Constructors">See general information about container constructors that applies here</a>
         */
        SequencedAssociation ()
            requires (IEqualsComparer<equal_to<KEY_TYPE>, KEY_TYPE>);
        template <IEqualsComparer<KEY_TYPE> KEY_EQUALS_COMPARER>
        explicit SequencedAssociation (KEY_EQUALS_COMPARER&& keyEqualsComparer); ///< \brief Empty, comparing keys with keyEqualsComparer
        SequencedAssociation (SequencedAssociation&&) noexcept = default;        ///< \brief Takes the elements, and their order
        SequencedAssociation (const SequencedAssociation&) noexcept = default; ///< \brief Shares the elements (copy on write) - and so their order
        SequencedAssociation (const initializer_list<KeyValuePair<KEY_TYPE, MAPPED_VALUE_TYPE>>& src)
            requires (IEqualsComparer<equal_to<KEY_TYPE>, KEY_TYPE>); ///< \brief src's elements, in its order
        template <IEqualsComparer<KEY_TYPE> KEY_EQUALS_COMPARER>
        SequencedAssociation (KEY_EQUALS_COMPARER&& keyEqualsComparer, const initializer_list<KeyValuePair<KEY_TYPE, MAPPED_VALUE_TYPE>>& src); ///< \brief src's elements, in its order, comparing keys with keyEqualsComparer
        template <IIterableOfTo<KeyValuePair<KEY_TYPE, MAPPED_VALUE_TYPE>> ITERABLE_OF_ADDABLE>
        explicit SequencedAssociation (ITERABLE_OF_ADDABLE&& src)
            requires (IEqualsComparer<equal_to<KEY_TYPE>, KEY_TYPE> and
                      not derived_from<remove_cvref_t<ITERABLE_OF_ADDABLE>, SequencedAssociation<KEY_TYPE, MAPPED_VALUE_TYPE>>)
#if qCompilerAndStdLib_RequiresNotMatchInlineOutOfLineForTemplateClassBeingDefined_Buggy
            : SequencedAssociation{}
        {
            _AssertRepValidType ();
            this->AddAll (forward<ITERABLE_OF_ADDABLE> (src));
            _AssertRepValidType ();
        }
#endif
        ; ///< \brief src's elements, in its iteration order
        template <IEqualsComparer<KEY_TYPE> KEY_EQUALS_COMPARER, IIterableOfTo<KeyValuePair<KEY_TYPE, MAPPED_VALUE_TYPE>> ITERABLE_OF_ADDABLE>
        SequencedAssociation (KEY_EQUALS_COMPARER&& keyEqualsComparer, ITERABLE_OF_ADDABLE&& src); ///< \brief src's elements, in its iteration order, comparing keys with keyEqualsComparer
        template <IInputIterator<KeyValuePair<KEY_TYPE, MAPPED_VALUE_TYPE>> ITERATOR_OF_ADDABLE, sentinel_for<remove_cvref_t<ITERATOR_OF_ADDABLE>> ITERATOR_OF_ADDABLE2>
        SequencedAssociation (ITERATOR_OF_ADDABLE&& start, ITERATOR_OF_ADDABLE2&& end)
            requires (IEqualsComparer<equal_to<KEY_TYPE>, KEY_TYPE>); ///< \brief The elements from start to end, in that order
        template <IEqualsComparer<KEY_TYPE> KEY_EQUALS_COMPARER, IInputIterator<KeyValuePair<KEY_TYPE, MAPPED_VALUE_TYPE>> ITERATOR_OF_ADDABLE,
                  sentinel_for<remove_cvref_t<ITERATOR_OF_ADDABLE>> ITERATOR_OF_ADDABLE2>
        SequencedAssociation (KEY_EQUALS_COMPARER&& keyEqualsComparer, ITERATOR_OF_ADDABLE&& start,
                              ITERATOR_OF_ADDABLE2&& end); ///< \brief The elements from start to end, in that order, comparing keys with keyEqualsComparer

    protected:
        /**
         *  \brief Wraps a rep that keeps SequencedAssociation's contract (a concrete SequencedAssociation's)
         */
        explicit SequencedAssociation (shared_ptr<_IRep>&& src) noexcept;
        explicit SequencedAssociation (const shared_ptr<_IRep>& src) noexcept; ///< \brief Wraps a rep that keeps SequencedAssociation's contract (a concrete SequencedAssociation's)

    public:
        /**
         *  \brief Takes rhs's elements, and their order
         */
        nonvirtual SequencedAssociation& operator= (SequencedAssociation&&) noexcept = default;
        nonvirtual SequencedAssociation& operator= (const SequencedAssociation&) = default; ///< \brief Shares rhs's elements (copy on write) - and so their order

    public:
        /**
         * \brief 'override' Iterable<>::Map () function so RESULT_CONTAINER defaults to SequencedAssociation - a clone of this rep (its
         *        backend and comparer), given the mapped elements in this one's order.
         */
        template <typename RESULT_CONTAINER = SequencedAssociation<KEY_TYPE, MAPPED_VALUE_TYPE>, invocable<KeyValuePair<KEY_TYPE, MAPPED_VALUE_TYPE>> ELEMENT_MAPPER>
        nonvirtual RESULT_CONTAINER Map (ELEMENT_MAPPER&& elementMapper) const
            requires (convertible_to<invoke_result_t<ELEMENT_MAPPER, KeyValuePair<KEY_TYPE, MAPPED_VALUE_TYPE>>, typename RESULT_CONTAINER::value_type> or
                      convertible_to<invoke_result_t<ELEMENT_MAPPER, KeyValuePair<KEY_TYPE, MAPPED_VALUE_TYPE>>, optional<typename RESULT_CONTAINER::value_type>>)
        ;

    public:
        /**
         *  \brief subset of this SequencedAssociation matching filter-function (on the key, or the key and value), in this one's order
         *
         *  As Association's Where, but RESULT_CONTAINER defaults to SequencedAssociation - a clone of this rep (its backend and comparer).
         */
        template <derived_from<Iterable<KeyValuePair<KEY_TYPE, MAPPED_VALUE_TYPE>>> RESULT_CONTAINER = SequencedAssociation<KEY_TYPE, MAPPED_VALUE_TYPE>, typename INCLUDE_PREDICATE>
        nonvirtual RESULT_CONTAINER Where (INCLUDE_PREDICATE&& includeIfTrue) const
            requires (predicate<INCLUDE_PREDICATE, KEY_TYPE> or predicate<INCLUDE_PREDICATE, KeyValuePair<KEY_TYPE, MAPPED_VALUE_TYPE>>);

    public:
        /**
         *  \brief subset of this SequencedAssociation whose keys are in includeKeys, in this one's order
         *
         *  As Association's WithKeys, but a SequencedAssociation - a clone of this rep (its backend and comparer).
         */
        template <IIterableOfTo<KEY_TYPE> ITERABLE_OF_KEY_TYPE>
        nonvirtual SequencedAssociation WithKeys (const ITERABLE_OF_KEY_TYPE& includeKeys) const;
        nonvirtual SequencedAssociation WithKeys (const initializer_list<KEY_TYPE>& includeKeys) const; ///< \brief subset of this SequencedAssociation whose keys are in includeKeys, in this one's order

    public:
        /**
         *  \brief As Association's RetainAll - removes the elements whose keys are not in items - and those kept keep their order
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
     *  \brief  Implementation detail for SequencedAssociation<T> implementors.
     *
     *  Protected abstract interface to support concrete implementations of the SequencedAssociation<T> container API. It adds no
     *  methods to Association's: what it adds is the promise - iteration in the order the elements were added, as
     *  SequencedAssociation describes - which each implementation keeps.
     */
    template <typename KEY_TYPE, typename MAPPED_VALUE_TYPE>
    class SequencedAssociation<KEY_TYPE, MAPPED_VALUE_TYPE>::_IRep : public Association<KEY_TYPE, MAPPED_VALUE_TYPE>::_IRep {
    private:
        using inherited = typename Association<KEY_TYPE, MAPPED_VALUE_TYPE>::_IRep;
    };

}

/*
 ********************************************************************************
 ******************************* Implementation Details *************************
 ********************************************************************************
 */
#include "SequencedAssociation.inl"

#endif /*_Stroika_Foundation_Containers_SequencedAssociation_h_ */
