/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#include "Stroika/Foundation/Containers/Private/IteratorImplHelper.h"
#include "Stroika/Foundation/Debug/Cast.h"
#include "Stroika/Foundation/Memory/BlockAllocated.h"

namespace Stroika::Foundation::Containers::Concrete {

    /*
     ********************************************************************************
     ********* Mapping_InsertionOrderedHashTable<KEY_TYPE, MAPPED_VALUE_TYPE>::Rep_ **********
     ********************************************************************************
     */

    template <typename KEY_TYPE, typename MAPPED_VALUE_TYPE>
    template <qCompilerAndStdLib_ConstraintDiffersInTemplateRedeclaration_BWA (Cryptography::Digest::IHashFunction<KEY_TYPE>) KEY_HASHER,
              qCompilerAndStdLib_ConstraintDiffersInTemplateRedeclaration_BWA (IEqualsComparer<KEY_TYPE>) KEY_EQUALS_COMPARER>
    class Mapping_InsertionOrderedHashTable<KEY_TYPE, MAPPED_VALUE_TYPE>::Rep_
        : public Private_::ArrayBasedContainerRepImpl<Rep_<KEY_HASHER, KEY_EQUALS_COMPARER>, IImplRepBase_>,
          public Memory::UseBlockAllocationIfAppropriate<Rep_<KEY_HASHER, KEY_EQUALS_COMPARER>> {
    private:
        using inherited = Private_::ArrayBasedContainerRepImpl<Rep_<KEY_HASHER, KEY_EQUALS_COMPARER>, IImplRepBase_>;

    private:
        using DataStructureImplType_ = DataStructures::InsertionOrderedHashTable<KEY_TYPE, MAPPED_VALUE_TYPE, KEY_HASHER, KEY_EQUALS_COMPARER>;
        using IteratorRep_ = Private_::IteratorImplHelper_<value_type, DataStructureImplType_>;

    public:
        static_assert (not is_reference_v<KEY_HASHER> and not is_reference_v<KEY_EQUALS_COMPARER>);

    public:
        Rep_ (const KEY_HASHER& keyHasher, const KEY_EQUALS_COMPARER& keyEqualsComparer)
            : fData_{keyHasher, keyEqualsComparer}
        {
        }
        Rep_ (DataStructureImplType_&& src)
            : fData_{move (src)}
        {
        }
        Rep_ (const Rep_& from) = default;

    public:
        nonvirtual Rep_& operator= (const Rep_&) = delete;

        // Iterable<KeyValuePair<KEY_TYPE, MAPPED_VALUE_TYPE>>::_IRep overrides
    public:
        virtual shared_ptr<typename Iterable<KeyValuePair<KEY_TYPE, MAPPED_VALUE_TYPE>>::_IRep> Clone () const override
        {
            Debug::AssertExternallySynchronizedChecker::ReadContext declareContext{fData_};
            return Memory::MakeSharedPtr<Rep_> (*this);
        }
        virtual Iterator<value_type> MakeIterator () const override
        {
            Debug::AssertExternallySynchronizedChecker::ReadContext declareContext{fData_};
            return Iterator<value_type>{make_unique<IteratorRep_> (&fData_, &fChangeCounts_)};
        }
        virtual size_t size () const override
        {
            Debug::AssertExternallySynchronizedChecker::ReadContext declareContext{fData_};
            return fData_.size ();
        }
        virtual bool empty () const override
        {
            Debug::AssertExternallySynchronizedChecker::ReadContext declareContext{fData_};
            return fData_.empty ();
        }
        virtual void Apply (const function<void (ArgByValueType<value_type> item)>& doToElement, [[maybe_unused]] Execution::SequencePolicy seq) const override
        {
            Debug::AssertExternallySynchronizedChecker::ReadContext declareContext{fData_};
            fData_.Apply (doToElement); // in order, one at a time: valid for any policy
        }
        virtual Iterator<value_type> Find ([[maybe_unused]] bool findFirst, const function<bool (ArgByValueType<value_type> item)>& that,
                                           [[maybe_unused]] Execution::SequencePolicy seq) const override
        {
            Debug::AssertExternallySynchronizedChecker::ReadContext declareContext{fData_};
            if (auto i = fData_.Find (that)) {
                return Iterator<value_type>{make_unique<IteratorRep_> (&fChangeCounts_, i)};
            }
            return nullptr;
        }

        // Mapping<KEY_TYPE, MAPPED_VALUE_TYPE>::_IRep overrides
    public:
        virtual KeyEqualsCompareFunctionType GetKeyEqualsComparer () const override
        {
            Debug::AssertExternallySynchronizedChecker::ReadContext declareContext{fData_};
            return fData_.key_eq ();
        }
        virtual shared_ptr<typename Mapping<KEY_TYPE, MAPPED_VALUE_TYPE>::_IRep> CloneEmpty () const override
        {
            Debug::AssertExternallySynchronizedChecker::ReadContext declareContext{fData_};
            return Memory::MakeSharedPtr<Rep_> (fData_.hash_function (), fData_.key_eq ()); // keep hasher and comparer, but lose data
        }
        virtual shared_ptr<typename Mapping<KEY_TYPE, MAPPED_VALUE_TYPE>::_IRep> CloneAndPatchIterator (Iterator<value_type>* i) const override
        {
            RequireNotNull (i);
            Debug::AssertExternallySynchronizedChecker::ReadContext declareContext{fData_};
            auto                                                    result = Memory::MakeSharedPtr<Rep_> (*this);
            auto& mir = Debug::UncheckedDynamicCast<const IteratorRep_&> (i->ConstGetRep ());
            result->fData_.MoveIteratorHereAfterClone (&mir.fIterator, &fData_);
            i->Refresh (); // reflect updated rep
            return result;
        }
        virtual bool Lookup (ArgByValueType<KEY_TYPE> key, optional<MAPPED_VALUE_TYPE>* item) const override
        {
            Debug::AssertExternallySynchronizedChecker::ReadContext declareContext{fData_};
            if (auto i = fData_.Find (key)) {
                if (item != nullptr) {
                    *item = i->fValue;
                }
                return true;
            }
            if (item != nullptr) {
                *item = nullopt;
            }
            return false;
        }
        virtual bool Add (ArgByValueType<KEY_TYPE> key, ArgByValueType<MAPPED_VALUE_TYPE> newElt, AddReplaceMode addReplaceMode) override
        {
            Debug::AssertExternallySynchronizedChecker::WriteContext declareContext{fData_};
            bool                                                     result = fData_.Add (key, newElt, addReplaceMode);
            fChangeCounts_.PerformedChange ();
            return result;
        }
        virtual bool RemoveIf (ArgByValueType<KEY_TYPE> key) override
        {
            Debug::AssertExternallySynchronizedChecker::WriteContext declareContext{fData_};
            if (fData_.RemoveIf (key)) {
                fChangeCounts_.PerformedChange ();
                return true;
            }
            return false;
        }
        virtual void Remove (const Iterator<value_type>& i, Iterator<value_type>* nextI) override
        {
            Require (not i.AtEnd ());
            Debug::AssertExternallySynchronizedChecker::WriteContext declareContext{fData_};
            auto& mir = Debug::UncheckedDynamicCast<const IteratorRep_&> (i.ConstGetRep ());
            if (nextI == nullptr) {
                fData_.Remove (mir.fIterator);
                fChangeCounts_.PerformedChange ();
            }
            else {
                typename DataStructureImplType_::ForwardIterator next;
                fData_.Remove (mir.fIterator, &next);
                fChangeCounts_.PerformedChange ();
                *nextI = Iterator<value_type>{make_unique<IteratorRep_> (&fChangeCounts_, next)};
            }
        }
        virtual void Update (const Iterator<value_type>& i, ArgByValueType<mapped_type> newValue, Iterator<value_type>* nextI) override
        {
            Debug::AssertExternallySynchronizedChecker::WriteContext declareWriteContext{fData_};
            auto& mir = Debug::UncheckedDynamicCast<const IteratorRep_&> (i.ConstGetRep ());
            fData_.Update (mir.fIterator, newValue); // moves no entry: the iterator for nextI is at i's element still
            fChangeCounts_.PerformedChange ();
            if (nextI != nullptr) {
                *nextI = Iterator<value_type>{make_unique<IteratorRep_> (&fChangeCounts_, mir.fIterator)};
            }
        }

    private:
        DataStructureImplType_                      fData_;
        Stroika_ATTRIBUTE_NO_UNIQUE_ADDRESS_VCFORCE Private_::ContainerDebugChangeCounts_ fChangeCounts_;

    private:
        friend inherited; // for ArrayBasedContainerRepImpl
    };

    /*
     ********************************************************************************
     ************* Mapping_InsertionOrderedHashTable<KEY_TYPE, MAPPED_VALUE_TYPE> ************
     ********************************************************************************
     */

    template <typename KEY_TYPE, typename MAPPED_VALUE_TYPE>
    inline Mapping_InsertionOrderedHashTable<KEY_TYPE, MAPPED_VALUE_TYPE>::Mapping_InsertionOrderedHashTable ()
        requires (Cryptography::Digest::IHashFunction<std::hash<KEY_TYPE>, KEY_TYPE> and IEqualsComparer<std::equal_to<KEY_TYPE>, KEY_TYPE>)
        : Mapping_InsertionOrderedHashTable{std::hash<KEY_TYPE>{}, std::equal_to<KEY_TYPE>{}}
    {
        AssertRepValidType_ ();
    }
    template <typename KEY_TYPE, typename MAPPED_VALUE_TYPE>
    template <Cryptography::Digest::IHashFunction<KEY_TYPE> KEY_HASHER, IEqualsComparer<KEY_TYPE> KEY_EQUALS_COMPARER>
    inline Mapping_InsertionOrderedHashTable<KEY_TYPE, MAPPED_VALUE_TYPE>::Mapping_InsertionOrderedHashTable (
        DataStructures::InsertionOrderedHashTable<KEY_TYPE, MAPPED_VALUE_TYPE, KEY_HASHER, KEY_EQUALS_COMPARER>&& src)
        : inherited{Memory::MakeSharedPtr<Rep_<KEY_HASHER, KEY_EQUALS_COMPARER>> (move (src))}
    {
        AssertRepValidType_ ();
    }
    template <typename KEY_TYPE, typename MAPPED_VALUE_TYPE>
    template <Cryptography::Digest::IHashFunction<KEY_TYPE> KEY_HASHER, IEqualsComparer<KEY_TYPE> KEY_EQUALS_COMPARER>
    inline Mapping_InsertionOrderedHashTable<KEY_TYPE, MAPPED_VALUE_TYPE>::Mapping_InsertionOrderedHashTable (KEY_HASHER&& keyHasher,
                                                                                                              KEY_EQUALS_COMPARER&& keyEqualsComparer)
        : inherited{Memory::MakeSharedPtr<Rep_<remove_cvref_t<KEY_HASHER>, remove_cvref_t<KEY_EQUALS_COMPARER>>> (
              forward<KEY_HASHER> (keyHasher), forward<KEY_EQUALS_COMPARER> (keyEqualsComparer))}
    {
        AssertRepValidType_ ();
    }
    template <typename KEY_TYPE, typename MAPPED_VALUE_TYPE>
    inline Mapping_InsertionOrderedHashTable<KEY_TYPE, MAPPED_VALUE_TYPE>::Mapping_InsertionOrderedHashTable (
        const initializer_list<KeyValuePair<KEY_TYPE, MAPPED_VALUE_TYPE>>& src)
#if not qCompilerAndStdLib_requires_breaks_sometimes_but_static_assert_ok_Buggy
        requires (default_initializable<Mapping_InsertionOrderedHashTable>)
#endif
        : Mapping_InsertionOrderedHashTable{}
    {
#if qCompilerAndStdLib_requires_breaks_sometimes_but_static_assert_ok_Buggy
        static_assert (default_initializable<Mapping_InsertionOrderedHashTable>);
#endif
        this->reserve (src.size ());
        this->AddAll (src);
        AssertRepValidType_ ();
    }
    template <typename KEY_TYPE, typename MAPPED_VALUE_TYPE>
    template <typename KEY_HASHER, IEqualsComparer<KEY_TYPE> KEY_EQUALS_COMPARER>
        requires (Cryptography::Digest::IHashFunction<KEY_HASHER, KEY_TYPE>)
    inline Mapping_InsertionOrderedHashTable<KEY_TYPE, MAPPED_VALUE_TYPE>::Mapping_InsertionOrderedHashTable (
        KEY_HASHER&& keyHasher, KEY_EQUALS_COMPARER&& keyEqualsComparer, const initializer_list<KeyValuePair<KEY_TYPE, MAPPED_VALUE_TYPE>>& src)
        : Mapping_InsertionOrderedHashTable{forward<KEY_HASHER> (keyHasher), forward<KEY_EQUALS_COMPARER> (keyEqualsComparer)}
    {
        this->reserve (src.size ());
        this->AddAll (src);
        AssertRepValidType_ ();
    }
#if not qCompilerAndStdLib_RequiresNotMatchInlineOutOfLineForTemplateClassBeingDefined_Buggy
    template <typename KEY_TYPE, typename MAPPED_VALUE_TYPE>
    template <IIterableOfTo<KeyValuePair<KEY_TYPE, MAPPED_VALUE_TYPE>> ITERABLE_OF_ADDABLE>
        requires (
#if qCompilerAndStdLib_default_initializable_broken_Buggy
            is_default_constructible_v<Mapping_InsertionOrderedHashTable<KEY_TYPE, MAPPED_VALUE_TYPE>>
#else
            default_initializable<Mapping_InsertionOrderedHashTable<KEY_TYPE, MAPPED_VALUE_TYPE>>
#endif
            and not derived_from<remove_cvref_t<ITERABLE_OF_ADDABLE>, Mapping_InsertionOrderedHashTable<KEY_TYPE, MAPPED_VALUE_TYPE>>)
    inline Mapping_InsertionOrderedHashTable<KEY_TYPE, MAPPED_VALUE_TYPE>::Mapping_InsertionOrderedHashTable (ITERABLE_OF_ADDABLE&& src)
        : Mapping_InsertionOrderedHashTable{}
    {
        if constexpr (Common::IHasSizeMethod<ITERABLE_OF_ADDABLE>) {
            this->reserve (src.size ());
        }
        this->AddAll (forward<ITERABLE_OF_ADDABLE> (src));
        AssertRepValidType_ ();
    }
#endif
#if not qCompilerAndStdLib_RequiresNotMatchInlineOutOfLineForTemplateClassBeingDefined_Buggy
    template <typename KEY_TYPE, typename MAPPED_VALUE_TYPE>
    template <typename KEY_HASHER, IEqualsComparer<KEY_TYPE> KEY_EQUALS_COMPARER, IIterableOfTo<KeyValuePair<KEY_TYPE, MAPPED_VALUE_TYPE>> ITERABLE_OF_ADDABLE>
    inline Mapping_InsertionOrderedHashTable<KEY_TYPE, MAPPED_VALUE_TYPE>::Mapping_InsertionOrderedHashTable (KEY_HASHER&& keyHasher,
                                                                                                              KEY_EQUALS_COMPARER&& keyEqualsComparer,
                                                                                                              ITERABLE_OF_ADDABLE&& src)
        requires (Cryptography::Digest::IHashFunction<KEY_HASHER, KEY_TYPE> and
                  not derived_from<remove_cvref_t<ITERABLE_OF_ADDABLE>, Mapping_InsertionOrderedHashTable<KEY_TYPE, MAPPED_VALUE_TYPE>>)
        : Mapping_InsertionOrderedHashTable{forward<KEY_HASHER> (keyHasher), forward<KEY_EQUALS_COMPARER> (keyEqualsComparer)}
    {
        if constexpr (Common::IHasSizeMethod<ITERABLE_OF_ADDABLE>) {
            this->reserve (src.size ());
        }
        this->AddAll (forward<ITERABLE_OF_ADDABLE> (src));
        AssertRepValidType_ ();
    }
#endif
    template <typename KEY_TYPE, typename MAPPED_VALUE_TYPE>
    template <IInputIterator<KeyValuePair<KEY_TYPE, MAPPED_VALUE_TYPE>> ITERATOR_OF_ADDABLE>
    Mapping_InsertionOrderedHashTable<KEY_TYPE, MAPPED_VALUE_TYPE>::Mapping_InsertionOrderedHashTable (ITERATOR_OF_ADDABLE&& start,
                                                                                                       ITERATOR_OF_ADDABLE&& end)
#if not qCompilerAndStdLib_requires_breaks_sometimes_but_static_assert_ok_Buggy
        requires (default_initializable<Mapping_InsertionOrderedHashTable>)
#endif
        : Mapping_InsertionOrderedHashTable{}
    {
#if qCompilerAndStdLib_requires_breaks_sometimes_but_static_assert_ok_Buggy
        static_assert (default_initializable<Mapping_InsertionOrderedHashTable>);
#endif
        if constexpr (random_access_iterator<remove_cvref_t<ITERATOR_OF_ADDABLE>>) {
            if (start != end) {
                this->reserve (end - start);
            }
        }
        this->AddAll (forward<ITERATOR_OF_ADDABLE> (start), forward<ITERATOR_OF_ADDABLE> (end));
        AssertRepValidType_ ();
    }
    template <typename KEY_TYPE, typename MAPPED_VALUE_TYPE>
    template <typename KEY_HASHER, IEqualsComparer<KEY_TYPE> KEY_EQUALS_COMPARER, IInputIterator<KeyValuePair<KEY_TYPE, MAPPED_VALUE_TYPE>> ITERATOR_OF_ADDABLE>
    Mapping_InsertionOrderedHashTable<KEY_TYPE, MAPPED_VALUE_TYPE>::Mapping_InsertionOrderedHashTable (KEY_HASHER&& keyHasher,
                                                                                                       KEY_EQUALS_COMPARER&& keyEqualsComparer,
                                                                                                       ITERATOR_OF_ADDABLE&& start,
                                                                                                       ITERATOR_OF_ADDABLE&& end)
        requires (Cryptography::Digest::IHashFunction<KEY_HASHER, KEY_TYPE>)
        : Mapping_InsertionOrderedHashTable{forward<KEY_HASHER> (keyHasher), forward<KEY_EQUALS_COMPARER> (keyEqualsComparer)}
    {
        if constexpr (random_access_iterator<remove_cvref_t<ITERATOR_OF_ADDABLE>>) {
            if (start != end) {
                this->reserve (end - start);
            }
        }
        this->AddAll (forward<ITERATOR_OF_ADDABLE> (start), forward<ITERATOR_OF_ADDABLE> (end));
        AssertRepValidType_ ();
    }
    template <typename KEY_TYPE, typename MAPPED_VALUE_TYPE>
    inline void Mapping_InsertionOrderedHashTable<KEY_TYPE, MAPPED_VALUE_TYPE>::AssertRepValidType_ () const
    {
        if constexpr (qStroika_Foundation_Debug_AssertionsChecked) {
            typename inherited::template _SafeReadRepAccessor<IImplRepBase_> tmp{this}; // for side-effect of AssertMember
        }
    }

}
