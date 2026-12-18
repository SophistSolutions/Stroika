/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#include "Stroika/Foundation/Common/Concepts.h"
#include "Stroika/Foundation/Containers/DataStructures/STLContainerWrapper.h"
#include "Stroika/Foundation/Containers/Private/IteratorImplHelper.h"
#include "Stroika/Foundation/Debug/Cast.h"
#include "Stroika/Foundation/Memory/BlockAllocated.h"

namespace Stroika::Foundation::Containers::Concrete {

    /*
     ********************************************************************************
     *********** KeyedCollection_HashTable<T, KEY_TYPE, TRAITS>::Rep_ ***************
     ********************************************************************************
     */

    template <typename T, typename KEY_TYPE, typename TRAITS>
    template <qCompilerAndStdLib_ConstraintDiffersInTemplateRedeclaration_BWA (KeyedCollection_HashTableSupport::ITraits<T, KEY_TYPE>) HASH_TABLE_TRAITS>
    class KeyedCollection_HashTable<T, KEY_TYPE, TRAITS>::Rep_
        : public Private_::HashTableBasedContainerRepImpl<KeyedCollection_HashTable<T, KEY_TYPE, TRAITS>::Rep_<HASH_TABLE_TRAITS>, IImplRepBase_>,
          public Memory::UseBlockAllocationIfAppropriate<Rep_<HASH_TABLE_TRAITS>> {

    private:
        using inherited =
            Private_::HashTableBasedContainerRepImpl<typename KeyedCollection_HashTable<T, KEY_TYPE, TRAITS>::template Rep_<HASH_TABLE_TRAITS>, IImplRepBase_>;

    public:
        Rep_ (const KeyExtractorType& keyExtractor, HASHTABLE<HASH_TABLE_TRAITS>&& src)
            : fKeyExtractor_{keyExtractor}
            , fData_{move (src)}
        {
        }
        Rep_ (const Rep_& from) = default;

    public:
        nonvirtual Rep_& operator= (const Rep_&) = delete;

        // Iterable<T>::_IRep overrides
    public:
        virtual shared_ptr<typename Iterable<T>::_IRep> Clone () const override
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
        virtual void Apply (const function<void (ArgByValueType<value_type> item)>& doToElement, Execution::SequencePolicy seq) const override
        {
            Debug::AssertExternallySynchronizedChecker::ReadContext declareContext{fData_};
            fData_.Apply ([&] (auto i) { doToElement (i.fKey); }, seq); // the 'fKey' part of the hash-table elements contain our entire object - there is no fValue
        }
        virtual Iterator<T> Find (bool findFirst, const function<bool (ArgByValueType<value_type> item)>& that, Execution::SequencePolicy seq) const override
        {
            Debug::AssertExternallySynchronizedChecker::ReadContext declareContext{fData_};
            return this->inherited::Find (findFirst, that, seq); // @todo rewrite to use fData
        }
        virtual Iterator<value_type> Find_equal_to (const ArgByValueType<value_type>& v, [[maybe_unused]] Execution::SequencePolicy seq) const override
        {
            // if doing a find by 'equals-to' - we already have this indexed
            auto found = fData_.find (v);
            Ensure ((found == fData_.end () and this->inherited::Find_equal_to (v, seq) == Iterator<value_type>{nullptr}) or
                    (found == Debug::UncheckedDynamicCast<const IteratorRep_&> (this->inherited::Find_equal_to (v, seq).ConstGetRep ()).fIterator));
            return Iterator<value_type>{make_unique<IteratorRep_> (&fData_, &fChangeCounts_, found.GetUnderlyingIteratorRep ())};
        }

        // KeyedCollection<T, KEY_TYPE, TRAITS>::_IRep overrides
    public:
        virtual KeyExtractorType GetKeyExtractor () const override
        {
            Debug::AssertExternallySynchronizedChecker::ReadContext declareContext{fData_};
            return fKeyExtractor_;
        }
        virtual KeyEqualityComparerType GetKeyEqualityComparer () const override
        {
            Debug::AssertExternallySynchronizedChecker::ReadContext declareContext{fData_};
            return fData_.key_eq ().fKeyComparer;
        }
        virtual shared_ptr<typename KeyedCollection<T, KEY_TYPE, TRAITS>::_IRep> CloneEmpty () const override
        {
            Debug::AssertExternallySynchronizedChecker::ReadContext declareContext{fData_};
            // lose data but keep compare/extractor functions
            return Memory::MakeSharedPtr<Rep_> (this->fKeyExtractor_, HASHTABLE<HASH_TABLE_TRAITS>{fData_.hash_function (), fData_.key_eq ()});
        }
        virtual shared_ptr<typename KeyedCollection<T, KEY_TYPE, TRAITS>::_IRep> CloneAndPatchIterator (Iterator<value_type>* i) const override
        {
            RequireNotNull (i);
            Debug::AssertExternallySynchronizedChecker::ReadContext declareContext{fData_};
            auto                                                    result = Memory::MakeSharedPtr<Rep_> (*this);
            const IteratorRep_& iteratorRep = Debug::UncheckedDynamicCast<const IteratorRep_&> (i->ConstGetRep ());
            result->fData_.MoveIteratorHereAfterClone (&iteratorRep.fIterator, &fData_);
            i->Refresh (); // reflect updated rep
            return result;
        }
        virtual bool Lookup (ArgByValueType<KeyType> key, optional<value_type>* item) const override
        {
            Debug::AssertExternallySynchronizedChecker::ReadContext declareContext{fData_};
            static_assert (same_as<value_type, typename DataStructureImplType_::key_type>);
            auto i = fData_.find (key); // using AlternateFindType overload of find()
            if (i == fData_.end ()) {
                if (item != nullptr) {
                    *item = nullopt;
                }
                return false;
            }
            else {
                if (item != nullptr) {
                    *item = i->fKey; // the key in the HashTable is the whole object because of how we declared it
                }
                return true;
            }
            return false;
        }
        virtual bool Add (ArgByValueType<value_type> item) override
        {
            Debug::AssertExternallySynchronizedChecker::WriteContext declareContext{fData_};
            size_t                                                   oldSize = this->size ();
            static_assert (DataStructureImplType_::TraitsType::kAddOrExtendOrReplace == AddOrExtendOrReplaceMode::eAddReplaces); // here we count on this setting
            (void)fData_.Add (item); // returns if there was a change, but this KeyedCollection returns true iff collection changed size
            bool newItemAdded = this->size () != oldSize;
            fChangeCounts_.PerformedChange ();
            return newItemAdded;
        }
        virtual void Remove (const Iterator<value_type>& i, Iterator<value_type>* nextI) override
        {
            Debug::AssertExternallySynchronizedChecker::WriteContext declareContext{fData_};
            const IteratorRep_& iteratorRep = Debug::UncheckedDynamicCast<const IteratorRep_&> (i.ConstGetRep ());
            auto                nextStdI    = fData_.erase (iteratorRep.fIterator.GetUnderlyingIteratorRep ());
            fChangeCounts_.PerformedChange ();
            if (nextI != nullptr) {
                *nextI = Iterator<value_type>{make_unique<IteratorRep_> (&fData_, &fChangeCounts_, nextStdI)};
            }
        }
        virtual bool RemoveIf (ArgByValueType<KEY_TYPE> key) override
        {
            Debug::AssertExternallySynchronizedChecker::WriteContext declareContext{fData_};
            auto                                                     i = fData_.find (key);
            if (i != fData_.end ()) {
                fData_.erase (i);
                return true;
            }
            return false;
        }

    private:
        static_assert (same_as<value_type, remove_cvref_t<value_type>>);
        using DataStructureImplType_ = HASHTABLE<HASH_TABLE_TRAITS>;
        struct IterTraits_ : Private_::IteratorImplHelper_DefaultTraits<value_type, DataStructureImplType_> {
            static_assert (same_as<typename DataStructureImplType_::value_type, Common::KeyValuePair<value_type, void>>);
            static constexpr value_type ConvertDataStructureIterationResult2ContainerIteratorResult (const typename DataStructureImplType_::value_type& t)
            {
                return t.fKey;
            }
        };
        using IteratorRep_ = Private_::IteratorImplHelper_<value_type, DataStructureImplType_, IterTraits_>;

    private:
        // fKeyExtractor_ is stored inside fData_ too (often zero sized so no matter) - but if not zero sized - @todo just re-use the space inside fData_
#if qCompilerAndStdLib_NO_UNIQUE_ADDR_REALLYREALLY_Buggy
        DataStructureImplType_                                     fData_;
        Stroika_ATTRIBUTE_NO_UNIQUE_ADDRESS const KeyExtractorType fKeyExtractor_;
#else
        Stroika_ATTRIBUTE_NO_UNIQUE_ADDRESS const KeyExtractorType fKeyExtractor_;
        DataStructureImplType_                                     fData_;
#endif
        // last: @see qCompilerAndStdLib_NO_UNIQUE_ADDR_REALLYREALLY_Buggy
        Stroika_ATTRIBUTE_NO_UNIQUE_ADDRESS Private_::ContainerDebugChangeCounts_ fChangeCounts_;

    private:
        friend inherited; // for HashTableBasedContainerRepImpl
    };

    /*
     ********************************************************************************
     ************ KeyedCollection_HashTable<KEY_TYPE,MAPPED_VALUE_TYPE> *************
     ********************************************************************************
     */

    template <typename T, typename KEY_TYPE, typename TRAITS>
    KeyedCollection_HashTable<T, KEY_TYPE, TRAITS>::KeyedCollection_HashTable ()
        requires (KeyedCollectionSupport::IExtractorCanBeDefaulted<T, KEY_TYPE, TRAITS> and
                  Cryptography::Digest::IHashFunction<hash<KEY_TYPE>, KEY_TYPE> and IEqualsComparer<std::equal_to<KEY_TYPE>, KEY_TYPE>)
        : KeyedCollection_HashTable{DEFAULT_HASHTABLE<>{}}
    {
    }
    template <typename T, typename KEY_TYPE, typename TRAITS>
    template <KeyedCollection_HashTableSupport::ITraits<T, KEY_TYPE> HASH_TABLE_TRAITS>
    KeyedCollection_HashTable<T, KEY_TYPE, TRAITS>::KeyedCollection_HashTable (const KeyExtractorType& keyExtractor, HASHTABLE<HASH_TABLE_TRAITS>&& src)
        : inherited{Memory::MakeSharedPtr<Rep_<HASH_TABLE_TRAITS>> (keyExtractor, move (src))}
    {
    }
    template <typename T, typename KEY_TYPE, typename TRAITS>
    template <KeyedCollection_HashTableSupport::ITraits<T, KEY_TYPE> HASH_TABLE_TRAITS>
    KeyedCollection_HashTable<T, KEY_TYPE, TRAITS>::KeyedCollection_HashTable (HASHTABLE<HASH_TABLE_TRAITS>&& src)
#if !qCompilerAndStdLib_template_ConstraintDiffersInTemplateRedeclaration_Buggy
        requires (KeyedCollectionSupport::IExtractorCanBeDefaulted<T, KEY_TYPE, TRAITS>)
#endif
        : KeyedCollection_HashTable{KeyExtractorType{}, move (src)}
    {
    }
    template <typename T, typename KEY_TYPE, typename TRAITS>
    template <Cryptography::Digest::IHashFunction<KEY_TYPE> KEY_HASH, IEqualsComparer<KEY_TYPE> KEY_EQUALS_COMPARER>
    KeyedCollection_HashTable<T, KEY_TYPE, TRAITS>::KeyedCollection_HashTable (const KeyExtractorType& keyExtractor, KEY_HASH&& keyHasher,
                                                                               KEY_EQUALS_COMPARER&& keyComparer)
        : KeyedCollection_HashTable{keyExtractor, DataStructures::HashTable<T, void, DefaultTraits<KEY_HASH, KEY_EQUALS_COMPARER>>{
                                                      ElementHash<KEY_HASH>{keyExtractor, keyHasher},
                                                      ElementEqualsComparer<KEY_EQUALS_COMPARER>{keyExtractor, keyComparer}}}
    {
    }
    template <typename T, typename KEY_TYPE, typename TRAITS>
    inline void KeyedCollection_HashTable<T, KEY_TYPE, TRAITS>::AssertRepValidType_ () const
    {
        if constexpr (qStroika_Foundation_Debug_AssertionsChecked) {
            typename inherited::template _SafeReadRepAccessor<IImplRepBase_> tmp{this}; // for side-effect of AssertMember
        }
    }

    /*
     ********************************************************************************
     ***************************** DEPRECATED BELOW *********************************
     ********************************************************************************
     */

    namespace KeyedCollection_HashTable_Support {
        // DEPRECATED since Stroika v3.0d26 - use KeyedCollection_HashTableSupport::ITraits (a concept cannot be marked [[deprecated]], so this one does not warn)
        template <typename TRAITS, typename T, typename KEY_TYPE>
        concept IValidHashTableTraits = KeyedCollection_HashTableSupport::ITraits<TRAITS, T, KEY_TYPE>;
    }

}