/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */

#include "Stroika/Foundation/Containers/Factory/SequencedMapping_Factory.h"
#include "Stroika/Foundation/Debug/Assertions.h"
#include "Stroika/Foundation/Debug/Cast.h"

namespace Stroika::Foundation::Containers {

    /*
     ********************************************************************************
     *************** SequencedMapping<KEY_TYPE, MAPPED_VALUE_TYPE> ******************
     ********************************************************************************
     */

    template <typename KEY_TYPE, typename MAPPED_VALUE_TYPE>
    inline SequencedMapping<KEY_TYPE, MAPPED_VALUE_TYPE>::SequencedMapping ()
        requires (IEqualsComparer<equal_to<KEY_TYPE>, KEY_TYPE>)
        : SequencedMapping{equal_to<KEY_TYPE>{}}
    {
        _AssertRepValidType ();
    }
    template <typename KEY_TYPE, typename MAPPED_VALUE_TYPE>
    template <IEqualsComparer<KEY_TYPE> KEY_EQUALS_COMPARER>
    inline SequencedMapping<KEY_TYPE, MAPPED_VALUE_TYPE>::SequencedMapping (KEY_EQUALS_COMPARER&& keyEqualsComparer)
        : inherited{Factory::SequencedMapping_Factory<KEY_TYPE, MAPPED_VALUE_TYPE, remove_cvref_t<KEY_EQUALS_COMPARER>>::sThe (
              forward<KEY_EQUALS_COMPARER> (keyEqualsComparer))}
    {
        _AssertRepValidType ();
    }
    template <typename KEY_TYPE, typename MAPPED_VALUE_TYPE>
    inline SequencedMapping<KEY_TYPE, MAPPED_VALUE_TYPE>::SequencedMapping (const initializer_list<KeyValuePair<KEY_TYPE, MAPPED_VALUE_TYPE>>& src)
        requires (IEqualsComparer<equal_to<KEY_TYPE>, KEY_TYPE>)
        : SequencedMapping{}
    {
        this->AddAll (src);
        _AssertRepValidType ();
    }
    template <typename KEY_TYPE, typename MAPPED_VALUE_TYPE>
    template <IEqualsComparer<KEY_TYPE> KEY_EQUALS_COMPARER>
    inline SequencedMapping<KEY_TYPE, MAPPED_VALUE_TYPE>::SequencedMapping (KEY_EQUALS_COMPARER&& keyEqualsComparer,
                                                                            const initializer_list<KeyValuePair<KEY_TYPE, MAPPED_VALUE_TYPE>>& src)
        : SequencedMapping{forward<KEY_EQUALS_COMPARER> (keyEqualsComparer)}
    {
        this->AddAll (src);
        _AssertRepValidType ();
    }
#if not qCompilerAndStdLib_RequiresNotMatchInlineOutOfLineForTemplateClassBeingDefined_Buggy
    template <typename KEY_TYPE, typename MAPPED_VALUE_TYPE>
    template <IIterableOfTo<KeyValuePair<KEY_TYPE, MAPPED_VALUE_TYPE>> ITERABLE_OF_ADDABLE>
    inline SequencedMapping<KEY_TYPE, MAPPED_VALUE_TYPE>::SequencedMapping (ITERABLE_OF_ADDABLE&& src)
        requires (IEqualsComparer<equal_to<KEY_TYPE>, KEY_TYPE> and
                  not derived_from<remove_cvref_t<ITERABLE_OF_ADDABLE>, SequencedMapping<KEY_TYPE, MAPPED_VALUE_TYPE>>)
        : SequencedMapping{}
    {
        _AssertRepValidType ();
        this->AddAll (forward<ITERABLE_OF_ADDABLE> (src));
        _AssertRepValidType ();
    }
#endif
    template <typename KEY_TYPE, typename MAPPED_VALUE_TYPE>
    template <IEqualsComparer<KEY_TYPE> KEY_EQUALS_COMPARER, IIterableOfTo<KeyValuePair<KEY_TYPE, MAPPED_VALUE_TYPE>> ITERABLE_OF_ADDABLE>
    inline SequencedMapping<KEY_TYPE, MAPPED_VALUE_TYPE>::SequencedMapping (KEY_EQUALS_COMPARER&& keyEqualsComparer, ITERABLE_OF_ADDABLE&& src)
        : SequencedMapping{forward<KEY_EQUALS_COMPARER> (keyEqualsComparer)}
    {
        _AssertRepValidType ();
        this->AddAll (forward<ITERABLE_OF_ADDABLE> (src));
        _AssertRepValidType ();
    }
    template <typename KEY_TYPE, typename MAPPED_VALUE_TYPE>
    template <IInputIterator<KeyValuePair<KEY_TYPE, MAPPED_VALUE_TYPE>> ITERATOR_OF_ADDABLE, sentinel_for<remove_cvref_t<ITERATOR_OF_ADDABLE>> ITERATOR_OF_ADDABLE2>
    SequencedMapping<KEY_TYPE, MAPPED_VALUE_TYPE>::SequencedMapping (ITERATOR_OF_ADDABLE&& start, ITERATOR_OF_ADDABLE2&& end)
        requires (IEqualsComparer<equal_to<KEY_TYPE>, KEY_TYPE>)
        : SequencedMapping{}
    {
        this->AddAll (forward<ITERATOR_OF_ADDABLE> (start), forward<ITERATOR_OF_ADDABLE2> (end));
        _AssertRepValidType ();
    }
    template <typename KEY_TYPE, typename MAPPED_VALUE_TYPE>
    template <IEqualsComparer<KEY_TYPE> KEY_EQUALS_COMPARER, IInputIterator<KeyValuePair<KEY_TYPE, MAPPED_VALUE_TYPE>> ITERATOR_OF_ADDABLE,
              sentinel_for<remove_cvref_t<ITERATOR_OF_ADDABLE>> ITERATOR_OF_ADDABLE2>
    SequencedMapping<KEY_TYPE, MAPPED_VALUE_TYPE>::SequencedMapping (KEY_EQUALS_COMPARER&& keyEqualsComparer, ITERATOR_OF_ADDABLE&& start,
                                                                     ITERATOR_OF_ADDABLE2&& end)
        : SequencedMapping{forward<KEY_EQUALS_COMPARER> (keyEqualsComparer)}
    {
        this->AddAll (forward<ITERATOR_OF_ADDABLE> (start), forward<ITERATOR_OF_ADDABLE2> (end));
        _AssertRepValidType ();
    }
    template <typename KEY_TYPE, typename MAPPED_VALUE_TYPE>
    inline SequencedMapping<KEY_TYPE, MAPPED_VALUE_TYPE>::SequencedMapping (const shared_ptr<_IRep>& src) noexcept
        : inherited{(RequireExpression (src != nullptr), src)}
    {
        _AssertRepValidType ();
    }
    template <typename KEY_TYPE, typename MAPPED_VALUE_TYPE>
    inline SequencedMapping<KEY_TYPE, MAPPED_VALUE_TYPE>::SequencedMapping (shared_ptr<_IRep>&& src) noexcept
        : inherited{(RequireExpression (src != nullptr), move (src))}
    {
        _AssertRepValidType ();
    }
    template <typename KEY_TYPE, typename MAPPED_VALUE_TYPE>
    inline void SequencedMapping<KEY_TYPE, MAPPED_VALUE_TYPE>::_AssertRepValidType () const
    {
        if constexpr (qStroika_Foundation_Debug_AssertionsChecked) {
            [[maybe_unused]] _SafeReadRepAccessor<_IRep> ignored{this};
        }
    }
    template <typename KEY_TYPE, typename MAPPED_VALUE_TYPE>
    inline auto SequencedMapping<KEY_TYPE, MAPPED_VALUE_TYPE>::CloneEmptyRep_ () const -> shared_ptr<_IRep>
    {
        // a clone of a SequencedMapping's rep is one too (_AssertRepValidType)
        return Debug::UncheckedDynamicPointerCast<_IRep> (_SafeReadRepAccessor<_IRep>{this}._ConstGetRep ().CloneEmpty ());
    }
    template <typename KEY_TYPE, typename MAPPED_VALUE_TYPE>
    template <typename RESULT_CONTAINER, invocable<KeyValuePair<KEY_TYPE, MAPPED_VALUE_TYPE>> ELEMENT_MAPPER>
    inline RESULT_CONTAINER SequencedMapping<KEY_TYPE, MAPPED_VALUE_TYPE>::Map (ELEMENT_MAPPER&& elementMapper) const
        requires (convertible_to<invoke_result_t<ELEMENT_MAPPER, KeyValuePair<KEY_TYPE, MAPPED_VALUE_TYPE>>, typename RESULT_CONTAINER::value_type> or
                  convertible_to<invoke_result_t<ELEMENT_MAPPER, KeyValuePair<KEY_TYPE, MAPPED_VALUE_TYPE>>, optional<typename RESULT_CONTAINER::value_type>>)
    {
        if constexpr (same_as<RESULT_CONTAINER, SequencedMapping>) {
            // Iterable's: Mapping's Map takes no result container to add to
            return Iterable<KeyValuePair<KEY_TYPE, MAPPED_VALUE_TYPE>>::template Map<RESULT_CONTAINER> (forward<ELEMENT_MAPPER> (elementMapper),
                                                                                                        RESULT_CONTAINER{CloneEmptyRep_ ()});
        }
        else {
            return inherited::template Map<RESULT_CONTAINER> (forward<ELEMENT_MAPPER> (elementMapper));
        }
    }
    template <typename KEY_TYPE, typename MAPPED_VALUE_TYPE>
    template <derived_from<Iterable<KeyValuePair<KEY_TYPE, MAPPED_VALUE_TYPE>>> RESULT_CONTAINER, typename INCLUDE_PREDICATE>
    inline RESULT_CONTAINER SequencedMapping<KEY_TYPE, MAPPED_VALUE_TYPE>::Where (INCLUDE_PREDICATE&& includeIfTrue) const
        requires (predicate<INCLUDE_PREDICATE, KEY_TYPE> or predicate<INCLUDE_PREDICATE, KeyValuePair<KEY_TYPE, MAPPED_VALUE_TYPE>>)
    {
        if constexpr (not same_as<RESULT_CONTAINER, SequencedMapping>) {
            return inherited::template Where<RESULT_CONTAINER> (forward<INCLUDE_PREDICATE> (includeIfTrue));
        }
        else if constexpr (predicate<INCLUDE_PREDICATE, KEY_TYPE>) {
            // recurse once with a KeyValuePair predicate
            return Where<RESULT_CONTAINER> (
                [=] (const ArgByValueType<KeyValuePair<KEY_TYPE, MAPPED_VALUE_TYPE>>& kvp) { return includeIfTrue (kvp.fKey); });
        }
        else {
            // Iterable's: Mapping's Where takes no result container to add to
            return Iterable<KeyValuePair<KEY_TYPE, MAPPED_VALUE_TYPE>>::template Where<RESULT_CONTAINER> (
                forward<INCLUDE_PREDICATE> (includeIfTrue), RESULT_CONTAINER{CloneEmptyRep_ ()});
        }
    }
    template <typename KEY_TYPE, typename MAPPED_VALUE_TYPE>
    template <IIterableOfTo<KEY_TYPE> ITERABLE_OF_KEY_TYPE>
    auto SequencedMapping<KEY_TYPE, MAPPED_VALUE_TYPE>::WithKeys (const ITERABLE_OF_KEY_TYPE& includeKeys) const -> SequencedMapping
    {
        auto keyEqualsComparer = this->GetKeyEqualsComparer ();
        return Where ([&] (const KEY_TYPE& key) -> bool {
#if qCompilerAndStdLib_stdlib_ranges_pretty_broken_Buggy
            for (const KEY_TYPE& k : includeKeys) {
                if (keyEqualsComparer (key, k)) {
                    return true;
                }
            }
            return false;
#else
            return ranges::any_of (includeKeys, [&] (const KEY_TYPE& k) { return keyEqualsComparer (key, k); });
#endif
        });
    }
    template <typename KEY_TYPE, typename MAPPED_VALUE_TYPE>
    inline auto SequencedMapping<KEY_TYPE, MAPPED_VALUE_TYPE>::WithKeys (const initializer_list<KEY_TYPE>& includeKeys) const -> SequencedMapping
    {
        return WithKeys<initializer_list<KEY_TYPE>> (includeKeys);
    }
    template <typename KEY_TYPE, typename MAPPED_VALUE_TYPE>
    template <IIterableOfTo<KEY_TYPE> ITERABLE_OF_KEY_TYPE>
    void SequencedMapping<KEY_TYPE, MAPPED_VALUE_TYPE>::RetainAll (const ITERABLE_OF_KEY_TYPE& items)
    {
        // the keys to keep, in a clone of this rep - so compared, and looked up, as this one's
        SequencedMapping keep{CloneEmptyRep_ ()};
        for (const auto& key : items) {
            if (auto v = this->Lookup (key)) {
                keep.Add (key, *v);
            }
        }
        if (keep.size () != this->size ()) {
            *this = Where ([&] (const KEY_TYPE& key) -> bool { return keep.ContainsKey (key); }); // in this one's order, as Where's
        }
    }

}
