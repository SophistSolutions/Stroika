/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#include <algorithm>
#include <bit>
#include <memory>
#include <stdexcept>

#include "Stroika/Foundation/Debug/Assertions.h"
#include "Stroika/Foundation/Execution/Exceptions.h"
#include "Stroika/Foundation/Execution/Throw.h"

namespace Stroika::Foundation::Containers::DataStructures {

    /*
     ********************************************************************************
     ****** InsertionOrderedHashTable<KEY_TYPE, MAPPED_TYPE, KEY_HASHER, KEY_EQUALS_COMPARER>::Entry_ *******
     ********************************************************************************
     */

    template <typename KEY_TYPE, typename MAPPED_TYPE, Cryptography::Digest::IHashFunction<KEY_TYPE> KEY_HASHER, Common::IEqualsComparer<KEY_TYPE> KEY_EQUALS_COMPARER>
    inline InsertionOrderedHashTable<KEY_TYPE, MAPPED_TYPE, KEY_HASHER, KEY_EQUALS_COMPARER>::Entry_::Entry_ (ArgByValueType<key_type> key,
                                                                                                              ArgByValueType<mapped_type> value,
                                                                                                              uint32_t hash)
        : fKVP{key, value}
        , fHash{hash}
        , fNext{kNoEntry_}
    {
    }
    template <typename KEY_TYPE, typename MAPPED_TYPE, Cryptography::Digest::IHashFunction<KEY_TYPE> KEY_HASHER, Common::IEqualsComparer<KEY_TYPE> KEY_EQUALS_COMPARER>
    inline InsertionOrderedHashTable<KEY_TYPE, MAPPED_TYPE, KEY_HASHER, KEY_EQUALS_COMPARER>::Entry_::Entry_ (const Entry_& src)
        : fHash{src.fHash}
        , fNext{src.fNext}
    {
        if (not src.IsTombstone ()) {
            construct_at (&fKVP, src.fKVP);
        }
    }
    template <typename KEY_TYPE, typename MAPPED_TYPE, Cryptography::Digest::IHashFunction<KEY_TYPE> KEY_HASHER, Common::IEqualsComparer<KEY_TYPE> KEY_EQUALS_COMPARER>
    inline InsertionOrderedHashTable<KEY_TYPE, MAPPED_TYPE, KEY_HASHER, KEY_EQUALS_COMPARER>::Entry_::Entry_ (Entry_&& src) noexcept (
        is_nothrow_move_constructible_v<KEY_TYPE> and is_nothrow_move_constructible_v<MAPPED_TYPE>)
        : fHash{src.fHash}
        , fNext{src.fNext}
    {
        if (not src.IsTombstone ()) {
            construct_at (&fKVP, move (src.fKVP));
        }
    }
    template <typename KEY_TYPE, typename MAPPED_TYPE, Cryptography::Digest::IHashFunction<KEY_TYPE> KEY_HASHER, Common::IEqualsComparer<KEY_TYPE> KEY_EQUALS_COMPARER>
    inline InsertionOrderedHashTable<KEY_TYPE, MAPPED_TYPE, KEY_HASHER, KEY_EQUALS_COMPARER>::Entry_::~Entry_ ()
    {
        if (not IsTombstone ()) {
            destroy_at (&fKVP);
        }
    }
    template <typename KEY_TYPE, typename MAPPED_TYPE, Cryptography::Digest::IHashFunction<KEY_TYPE> KEY_HASHER, Common::IEqualsComparer<KEY_TYPE> KEY_EQUALS_COMPARER>
    inline bool InsertionOrderedHashTable<KEY_TYPE, MAPPED_TYPE, KEY_HASHER, KEY_EQUALS_COMPARER>::Entry_::IsTombstone () const
    {
        return fNext == kTombstone_;
    }
    template <typename KEY_TYPE, typename MAPPED_TYPE, Cryptography::Digest::IHashFunction<KEY_TYPE> KEY_HASHER, Common::IEqualsComparer<KEY_TYPE> KEY_EQUALS_COMPARER>
    inline void InsertionOrderedHashTable<KEY_TYPE, MAPPED_TYPE, KEY_HASHER, KEY_EQUALS_COMPARER>::Entry_::MakeTombstone ()
    {
        Require (not IsTombstone ());
        destroy_at (&fKVP);
        fNext = kTombstone_;
    }

    /*
     ********************************************************************************
     ****** InsertionOrderedHashTable<KEY_TYPE, MAPPED_TYPE, KEY_HASHER, KEY_EQUALS_COMPARER> ***************
     ********************************************************************************
     */

    template <typename KEY_TYPE, typename MAPPED_TYPE, Cryptography::Digest::IHashFunction<KEY_TYPE> KEY_HASHER, Common::IEqualsComparer<KEY_TYPE> KEY_EQUALS_COMPARER>
    inline InsertionOrderedHashTable<KEY_TYPE, MAPPED_TYPE, KEY_HASHER, KEY_EQUALS_COMPARER>::InsertionOrderedHashTable (const KeyHasherType& keyHasher,
                                                                                                                         const KeyEqualsComparerType& keyEqualsComparer)
        : fKeyHasher_{keyHasher}
        , fKeyEqualsComparer_{keyEqualsComparer}
    {
    }
    template <typename KEY_TYPE, typename MAPPED_TYPE, Cryptography::Digest::IHashFunction<KEY_TYPE> KEY_HASHER, Common::IEqualsComparer<KEY_TYPE> KEY_EQUALS_COMPARER>
    InsertionOrderedHashTable<KEY_TYPE, MAPPED_TYPE, KEY_HASHER, KEY_EQUALS_COMPARER>::InsertionOrderedHashTable (InsertionOrderedHashTable&& src) noexcept
        : fEntries_{move (src.fEntries_)} // which leaves src.fEntries_ empty (as vector's move constructor promises)
        , fBuckets_{move (src.fBuckets_)}
        , fTombstones_{exchange (src.fTombstones_, 0)}
        , fBucketShift_{exchange (src.fBucketShift_, 0)}
        , fKeyHasher_{move (src.fKeyHasher_)}
        , fKeyEqualsComparer_{move (src.fKeyEqualsComparer_)}
    {
        Invariant ();
        src.Invariant ();
    }
    template <typename KEY_TYPE, typename MAPPED_TYPE, Cryptography::Digest::IHashFunction<KEY_TYPE> KEY_HASHER, Common::IEqualsComparer<KEY_TYPE> KEY_EQUALS_COMPARER>
    auto InsertionOrderedHashTable<KEY_TYPE, MAPPED_TYPE, KEY_HASHER, KEY_EQUALS_COMPARER>::operator= (const InsertionOrderedHashTable& rhs)
        -> InsertionOrderedHashTable&
    {
        if (this != &rhs) {
            *this = InsertionOrderedHashTable{rhs}; // copy, then move it here: an Entry_ is not assignable
        }
        return *this;
    }
    template <typename KEY_TYPE, typename MAPPED_TYPE, Cryptography::Digest::IHashFunction<KEY_TYPE> KEY_HASHER, Common::IEqualsComparer<KEY_TYPE> KEY_EQUALS_COMPARER>
    auto InsertionOrderedHashTable<KEY_TYPE, MAPPED_TYPE, KEY_HASHER, KEY_EQUALS_COMPARER>::operator= (InsertionOrderedHashTable&& rhs) noexcept
        -> InsertionOrderedHashTable&
    {
        if (this != &rhs) {
            Debug::AssertExternallySynchronizedChecker::operator= (move (rhs));
            fEntries_ = move (rhs.fEntries_);
            fBuckets_ = move (rhs.fBuckets_);
            rhs.fEntries_.clear (); // vector's move assignment promises only a valid state
            rhs.fBuckets_.clear ();
            fTombstones_        = exchange (rhs.fTombstones_, 0);
            fBucketShift_       = exchange (rhs.fBucketShift_, 0);
            fKeyHasher_         = move (rhs.fKeyHasher_);
            fKeyEqualsComparer_ = move (rhs.fKeyEqualsComparer_);
        }
        Invariant ();
        rhs.Invariant ();
        return *this;
    }
    template <typename KEY_TYPE, typename MAPPED_TYPE, Cryptography::Digest::IHashFunction<KEY_TYPE> KEY_HASHER, Common::IEqualsComparer<KEY_TYPE> KEY_EQUALS_COMPARER>
    inline auto InsertionOrderedHashTable<KEY_TYPE, MAPPED_TYPE, KEY_HASHER, KEY_EQUALS_COMPARER>::hash_function () const -> KeyHasherType
    {
        return fKeyHasher_;
    }
    template <typename KEY_TYPE, typename MAPPED_TYPE, Cryptography::Digest::IHashFunction<KEY_TYPE> KEY_HASHER, Common::IEqualsComparer<KEY_TYPE> KEY_EQUALS_COMPARER>
    inline auto InsertionOrderedHashTable<KEY_TYPE, MAPPED_TYPE, KEY_HASHER, KEY_EQUALS_COMPARER>::key_eq () const -> KeyEqualsComparerType
    {
        return fKeyEqualsComparer_;
    }
    template <typename KEY_TYPE, typename MAPPED_TYPE, Cryptography::Digest::IHashFunction<KEY_TYPE> KEY_HASHER, Common::IEqualsComparer<KEY_TYPE> KEY_EQUALS_COMPARER>
    inline auto InsertionOrderedHashTable<KEY_TYPE, MAPPED_TYPE, KEY_HASHER, KEY_EQUALS_COMPARER>::begin () const -> ForwardIterator
    {
        return ForwardIterator{this};
    }
    template <typename KEY_TYPE, typename MAPPED_TYPE, Cryptography::Digest::IHashFunction<KEY_TYPE> KEY_HASHER, Common::IEqualsComparer<KEY_TYPE> KEY_EQUALS_COMPARER>
    constexpr auto InsertionOrderedHashTable<KEY_TYPE, MAPPED_TYPE, KEY_HASHER, KEY_EQUALS_COMPARER>::end () -> ForwardIterator
    {
        return ForwardIterator{};
    }
    template <typename KEY_TYPE, typename MAPPED_TYPE, Cryptography::Digest::IHashFunction<KEY_TYPE> KEY_HASHER, Common::IEqualsComparer<KEY_TYPE> KEY_EQUALS_COMPARER>
    inline size_t InsertionOrderedHashTable<KEY_TYPE, MAPPED_TYPE, KEY_HASHER, KEY_EQUALS_COMPARER>::size () const
    {
        Debug::AssertExternallySynchronizedChecker::ReadContext declareContext{*this};
        return fEntries_.size () - fTombstones_;
    }
    template <typename KEY_TYPE, typename MAPPED_TYPE, Cryptography::Digest::IHashFunction<KEY_TYPE> KEY_HASHER, Common::IEqualsComparer<KEY_TYPE> KEY_EQUALS_COMPARER>
    inline bool InsertionOrderedHashTable<KEY_TYPE, MAPPED_TYPE, KEY_HASHER, KEY_EQUALS_COMPARER>::empty () const
    {
        Debug::AssertExternallySynchronizedChecker::ReadContext declareContext{*this};
        return fEntries_.empty (); // the last entry is never a tombstone
    }
    template <typename KEY_TYPE, typename MAPPED_TYPE, Cryptography::Digest::IHashFunction<KEY_TYPE> KEY_HASHER, Common::IEqualsComparer<KEY_TYPE> KEY_EQUALS_COMPARER>
    inline size_t InsertionOrderedHashTable<KEY_TYPE, MAPPED_TYPE, KEY_HASHER, KEY_EQUALS_COMPARER>::capacity () const
    {
        Debug::AssertExternallySynchronizedChecker::ReadContext declareContext{*this};
        return fEntries_.capacity ();
    }
    template <typename KEY_TYPE, typename MAPPED_TYPE, Cryptography::Digest::IHashFunction<KEY_TYPE> KEY_HASHER, Common::IEqualsComparer<KEY_TYPE> KEY_EQUALS_COMPARER>
    void InsertionOrderedHashTable<KEY_TYPE, MAPPED_TYPE, KEY_HASHER, KEY_EQUALS_COMPARER>::reserve (size_t slotsAlloced)
    {
        Debug::AssertExternallySynchronizedChecker::WriteContext declareContext{*this};
        Require (slotsAlloced >= size ());
        if (slotsAlloced > kMaxEntries) [[unlikely]] {
            static const auto kException_ = Execution::Exception<length_error>{"InsertionOrderedHashTable holds at most kMaxEntries entries"sv};
            Execution::Throw (kException_);
        }
        if (slotsAlloced > fEntries_.capacity ()) {
            if (fTombstones_ == 0) {
                fEntries_.reserve (slotsAlloced);
            }
            else {
                (void)Compact_ (slotsAlloced, fEntries_.size ());
            }
        }
        if (size_t buckets = BucketsFor_ (slotsAlloced); buckets > fBuckets_.size ()) {
            RebuildIndex_ (buckets);
        }
        Invariant ();
    }
    template <typename KEY_TYPE, typename MAPPED_TYPE, Cryptography::Digest::IHashFunction<KEY_TYPE> KEY_HASHER, Common::IEqualsComparer<KEY_TYPE> KEY_EQUALS_COMPARER>
    void InsertionOrderedHashTable<KEY_TYPE, MAPPED_TYPE, KEY_HASHER, KEY_EQUALS_COMPARER>::shrink_to_fit ()
    {
        Debug::AssertExternallySynchronizedChecker::WriteContext declareContext{*this};
        if (fTombstones_ != 0 or fEntries_.capacity () != fEntries_.size ()) {
            (void)Compact_ (size (), fEntries_.size ()); // also rebuilds the index for size () elements
        }
        else if (BucketsFor_ (size ()) != fBuckets_.size ()) {
            RebuildIndex_ (BucketsFor_ (size ()));
        }
        Invariant ();
    }
    template <typename KEY_TYPE, typename MAPPED_TYPE, Cryptography::Digest::IHashFunction<KEY_TYPE> KEY_HASHER, Common::IEqualsComparer<KEY_TYPE> KEY_EQUALS_COMPARER>
    bool InsertionOrderedHashTable<KEY_TYPE, MAPPED_TYPE, KEY_HASHER, KEY_EQUALS_COMPARER>::Add (ArgByValueType<key_type>    key,
                                                                                                 ArgByValueType<mapped_type> value,
                                                                                                 AddReplaceMode              addReplaceMode)
    {
        Debug::AssertExternallySynchronizedChecker::WriteContext declareContext{*this};
        uint32_t                                                 hash = Hash_ (key);
        if (uint32_t i = FindEntry_ (key, hash); i != kNoEntry_) {
            switch (addReplaceMode) {
                case AddReplaceMode::eAddReplaces:
                    fEntries_[i].fKVP.fValue = value; // in place, so the key keeps its position
                    break;
                case AddReplaceMode::eAddIfMissing:
                    break;
                default:
                    AssertNotReached ();
            }
            return false;
        }
        if (fEntries_.size () == fEntries_.capacity ()) {
            if (fEntries_.size () >= kMaxEntries) [[unlikely]] {
                static const auto kException_ = Execution::Exception<length_error>{"InsertionOrderedHashTable holds at most kMaxEntries entries"sv};
                Execution::Throw (kException_);
            }
            if (fTombstones_ == 0) {
                fEntries_.reserve (GrowCapacity_ (fEntries_.size () + 1)); // indexes unchanged, so the index stays valid
            }
            else {
                (void)Compact_ (GrowCapacity_ (size () + 1), fEntries_.size ());
            }
        }
        fEntries_.emplace_back (key, value, hash);
        if (size () > fBuckets_.size ()) {
            // the index is outgrown (load factor over 1), or there is none: rebuild it - linking the new entry - if it is needed now
            if (size_t buckets = BucketsFor_ (size ()); buckets != 0) {
                RebuildIndex_ (buckets);
            }
        }
        else {
            uint32_t& chainHead     = fBuckets_[Bucket_ (hash)];
            fEntries_.back ().fNext = chainHead;
            chainHead               = static_cast<uint32_t> (fEntries_.size () - 1);
        }
        Invariant ();
        return true;
    }
    template <typename KEY_TYPE, typename MAPPED_TYPE, Cryptography::Digest::IHashFunction<KEY_TYPE> KEY_HASHER, Common::IEqualsComparer<KEY_TYPE> KEY_EQUALS_COMPARER>
    auto InsertionOrderedHashTable<KEY_TYPE, MAPPED_TYPE, KEY_HASHER, KEY_EQUALS_COMPARER>::Find (ArgByValueType<key_type> key) const -> ForwardIterator
    {
        Debug::AssertExternallySynchronizedChecker::ReadContext declareContext{*this};
        if (uint32_t i = FindEntry_ (key, Hash_ (key)); i != kNoEntry_) {
            return ForwardIterator{this, i};
        }
        return end ();
    }
    template <typename KEY_TYPE, typename MAPPED_TYPE, Cryptography::Digest::IHashFunction<KEY_TYPE> KEY_HASHER, Common::IEqualsComparer<KEY_TYPE> KEY_EQUALS_COMPARER>
    template <predicate<Common::KeyValuePair<KEY_TYPE, MAPPED_TYPE>> FUNCTION>
    auto InsertionOrderedHashTable<KEY_TYPE, MAPPED_TYPE, KEY_HASHER, KEY_EQUALS_COMPARER>::Find (FUNCTION&& firstThat) const -> ForwardIterator
    {
        Debug::AssertExternallySynchronizedChecker::ReadContext declareContext{*this};
        for (size_t i = 0; i < fEntries_.size (); ++i) {
            if (not fEntries_[i].IsTombstone () and forward<FUNCTION> (firstThat) (fEntries_[i].fKVP)) {
                return ForwardIterator{this, i};
            }
        }
        return end ();
    }
    template <typename KEY_TYPE, typename MAPPED_TYPE, Cryptography::Digest::IHashFunction<KEY_TYPE> KEY_HASHER, Common::IEqualsComparer<KEY_TYPE> KEY_EQUALS_COMPARER>
    inline bool InsertionOrderedHashTable<KEY_TYPE, MAPPED_TYPE, KEY_HASHER, KEY_EQUALS_COMPARER>::contains (ArgByValueType<key_type> key) const
    {
        Debug::AssertExternallySynchronizedChecker::ReadContext declareContext{*this};
        return FindEntry_ (key, Hash_ (key)) != kNoEntry_;
    }
    template <typename KEY_TYPE, typename MAPPED_TYPE, Cryptography::Digest::IHashFunction<KEY_TYPE> KEY_HASHER, Common::IEqualsComparer<KEY_TYPE> KEY_EQUALS_COMPARER>
    void InsertionOrderedHashTable<KEY_TYPE, MAPPED_TYPE, KEY_HASHER, KEY_EQUALS_COMPARER>::Remove (const ForwardIterator& i, ForwardIterator* nextI)
    {
        Debug::AssertExternallySynchronizedChecker::WriteContext declareContext{*this};
        Require (not i.AtEnd ());
        i.AssertDataMatches (this);
        size_t idx = i.fIndex_;
        Assert (not fEntries_[idx].IsTombstone ());
        Unlink_ (idx);
        size_t next; // the element after idx's (or the end), for nextI
        if (idx + 1 == fEntries_.size ()) {
            // the last entry: drop it - and any tombstones before it - leaving none at the end
            fEntries_.pop_back ();
            while (not fEntries_.empty () and fEntries_.back ().IsTombstone ()) {
                fEntries_.pop_back ();
                --fTombstones_;
            }
            next = fEntries_.size ();
        }
        else {
            fEntries_[idx].MakeTombstone ();
            ++fTombstones_;
            next = SkipTombstones_ (idx + 1);
        }
        if (fTombstones_ > size ()) {
            next = Compact_ (GrowCapacity_ (size ()), next);
        }
        if (nextI != nullptr) {
            *nextI = ForwardIterator{this, next};
        }
        Invariant ();
    }
    template <typename KEY_TYPE, typename MAPPED_TYPE, Cryptography::Digest::IHashFunction<KEY_TYPE> KEY_HASHER, Common::IEqualsComparer<KEY_TYPE> KEY_EQUALS_COMPARER>
    bool InsertionOrderedHashTable<KEY_TYPE, MAPPED_TYPE, KEY_HASHER, KEY_EQUALS_COMPARER>::RemoveIf (ArgByValueType<key_type> key)
    {
        Debug::AssertExternallySynchronizedChecker::WriteContext declareContext{*this};
        if (uint32_t i = FindEntry_ (key, Hash_ (key)); i != kNoEntry_) {
            Remove (ForwardIterator{this, i});
            return true;
        }
        return false;
    }
    template <typename KEY_TYPE, typename MAPPED_TYPE, Cryptography::Digest::IHashFunction<KEY_TYPE> KEY_HASHER, Common::IEqualsComparer<KEY_TYPE> KEY_EQUALS_COMPARER>
    inline void InsertionOrderedHashTable<KEY_TYPE, MAPPED_TYPE, KEY_HASHER, KEY_EQUALS_COMPARER>::Update (const ForwardIterator& i,
                                                                                                           ArgByValueType<mapped_type> newValue)
    {
        Debug::AssertExternallySynchronizedChecker::WriteContext declareContext{*this};
        Require (not i.AtEnd ());
        i.AssertDataMatches (this);
        fEntries_[i.fIndex_].fKVP.fValue = newValue;
    }
    template <typename KEY_TYPE, typename MAPPED_TYPE, Cryptography::Digest::IHashFunction<KEY_TYPE> KEY_HASHER, Common::IEqualsComparer<KEY_TYPE> KEY_EQUALS_COMPARER>
    void InsertionOrderedHashTable<KEY_TYPE, MAPPED_TYPE, KEY_HASHER, KEY_EQUALS_COMPARER>::clear ()
    {
        Debug::AssertExternallySynchronizedChecker::WriteContext declareContext{*this};
        fEntries_.clear ();
        fTombstones_ = 0;
        std::fill (fBuckets_.begin (), fBuckets_.end (), kNoEntry_);
        Invariant ();
    }
    template <typename KEY_TYPE, typename MAPPED_TYPE, Cryptography::Digest::IHashFunction<KEY_TYPE> KEY_HASHER, Common::IEqualsComparer<KEY_TYPE> KEY_EQUALS_COMPARER>
    template <invocable<Common::KeyValuePair<KEY_TYPE, MAPPED_TYPE>> FUNCTION>
    inline void InsertionOrderedHashTable<KEY_TYPE, MAPPED_TYPE, KEY_HASHER, KEY_EQUALS_COMPARER>::Apply (FUNCTION&& doToElement) const
    {
        Debug::AssertExternallySynchronizedChecker::ReadContext declareContext{*this};
        for (const Entry_& e : fEntries_) {
            if (not e.IsTombstone ()) {
                forward<FUNCTION> (doToElement) (e.fKVP);
            }
        }
    }
    template <typename KEY_TYPE, typename MAPPED_TYPE, Cryptography::Digest::IHashFunction<KEY_TYPE> KEY_HASHER, Common::IEqualsComparer<KEY_TYPE> KEY_EQUALS_COMPARER>
    inline void InsertionOrderedHashTable<KEY_TYPE, MAPPED_TYPE, KEY_HASHER, KEY_EQUALS_COMPARER>::MoveIteratorHereAfterClone (
        ForwardIterator* pi, const InsertionOrderedHashTable* movedFrom) const
    {
        Debug::AssertExternallySynchronizedChecker::ReadContext declareContext{*this};
        RequireNotNull (pi);
        RequireNotNull (movedFrom);
        Require (pi->fData_ == movedFrom);
        Require (fEntries_.size () == movedFrom->fEntries_.size ()); // a copy keeps each entry at its index, so pi's index is right here too
        pi->fData_ = this;
    }
    template <typename KEY_TYPE, typename MAPPED_TYPE, Cryptography::Digest::IHashFunction<KEY_TYPE> KEY_HASHER, Common::IEqualsComparer<KEY_TYPE> KEY_EQUALS_COMPARER>
    constexpr void InsertionOrderedHashTable<KEY_TYPE, MAPPED_TYPE, KEY_HASHER, KEY_EQUALS_COMPARER>::Invariant () const noexcept
    {
#if qStroika_Foundation_Debug_AssertionsChecked
        Invariant_ ();
#endif
    }
#if qStroika_Foundation_Debug_AssertionsChecked
    template <typename KEY_TYPE, typename MAPPED_TYPE, Cryptography::Digest::IHashFunction<KEY_TYPE> KEY_HASHER, Common::IEqualsComparer<KEY_TYPE> KEY_EQUALS_COMPARER>
    void InsertionOrderedHashTable<KEY_TYPE, MAPPED_TYPE, KEY_HASHER, KEY_EQUALS_COMPARER>::Invariant_ () const noexcept
    {
        size_t nElements = fEntries_.size () - fTombstones_;
        Assert (fTombstones_ <= nElements); // more would have been compacted away
        Assert (fEntries_.empty () or not fEntries_.back ().IsTombstone ());
        Assert (fEntries_.size () <= kMaxEntries);
        if (fBuckets_.empty ()) {
            Assert (nElements <= kMaxUnindexed);
        }
        else {
            Assert (has_single_bit (fBuckets_.size ()) and fBuckets_.size () >= kMinBuckets_);
            Assert (cmp_equal (fBucketShift_, 32 - countr_zero (fBuckets_.size ())));
            Assert (nElements <= fBuckets_.size ()); // load factor at most 1
        }
        // the rest walks every entry and chain - O(N) on each change - so only while the table is small: a Debug build stays O(1) a change on big ones
        constexpr size_t kMaxEntriesWalked_ = 64;
        if (fEntries_.size () <= kMaxEntriesWalked_) {
            size_t nTombstones = 0;
            for (const Entry_& e : fEntries_) {
                if (e.IsTombstone ()) {
                    ++nTombstones;
                }
                else if (fBuckets_.empty ()) {
                    Assert (e.fNext == kNoEntry_);
                }
            }
            Assert (nTombstones == fTombstones_);
            if (not fBuckets_.empty ()) {
                size_t nLinked = 0;
                for (size_t b = 0; b < fBuckets_.size (); ++b) {
                    for (uint32_t i = fBuckets_[b]; i != kNoEntry_; i = fEntries_[i].fNext) {
                        Assert (i < fEntries_.size () and not fEntries_[i].IsTombstone ());
                        Assert (Bucket_ (fEntries_[i].fHash) == b);
                        ++nLinked;
                        Assert (nLinked <= nElements); // so no cycle
                    }
                }
                Assert (nLinked == nElements); // every element is in its bucket's chain
            }
        }
    }
#endif
    template <typename KEY_TYPE, typename MAPPED_TYPE, Cryptography::Digest::IHashFunction<KEY_TYPE> KEY_HASHER, Common::IEqualsComparer<KEY_TYPE> KEY_EQUALS_COMPARER>
    inline uint32_t InsertionOrderedHashTable<KEY_TYPE, MAPPED_TYPE, KEY_HASHER, KEY_EQUALS_COMPARER>::Hash_ (ArgByValueType<key_type> key) const
    {
        uint64_t h = static_cast<size_t> (fKeyHasher_ (key));
        return static_cast<uint32_t> (h ^ (h >> 32));
    }
    template <typename KEY_TYPE, typename MAPPED_TYPE, Cryptography::Digest::IHashFunction<KEY_TYPE> KEY_HASHER, Common::IEqualsComparer<KEY_TYPE> KEY_EQUALS_COMPARER>
    inline size_t InsertionOrderedHashTable<KEY_TYPE, MAPPED_TYPE, KEY_HASHER, KEY_EQUALS_COMPARER>::Bucket_ (uint32_t hash) const
    {
        Require (not fBuckets_.empty ());
        return static_cast<uint32_t> (hash * 0x9E3779B9u) >> fBucketShift_; // 2^32 divided by the golden ratio: Knuth's multiplicative hashing
    }
    template <typename KEY_TYPE, typename MAPPED_TYPE, Cryptography::Digest::IHashFunction<KEY_TYPE> KEY_HASHER, Common::IEqualsComparer<KEY_TYPE> KEY_EQUALS_COMPARER>
    inline uint32_t InsertionOrderedHashTable<KEY_TYPE, MAPPED_TYPE, KEY_HASHER, KEY_EQUALS_COMPARER>::FindEntry_ (ArgByValueType<key_type> key,
                                                                                                                   uint32_t hash) const
    {
        if (fBuckets_.empty ()) {
            for (size_t i = 0; i < fEntries_.size (); ++i) {
                const Entry_& e = fEntries_[i];
                if (e.fHash == hash and not e.IsTombstone () and fKeyEqualsComparer_ (e.fKVP.fKey, key)) {
                    return static_cast<uint32_t> (i);
                }
            }
        }
        else {
            for (uint32_t i = fBuckets_[Bucket_ (hash)]; i != kNoEntry_; i = fEntries_[i].fNext) {
                const Entry_& e = fEntries_[i];
                if (e.fHash == hash and fKeyEqualsComparer_ (e.fKVP.fKey, key)) {
                    return i;
                }
            }
        }
        return kNoEntry_;
    }
    template <typename KEY_TYPE, typename MAPPED_TYPE, Cryptography::Digest::IHashFunction<KEY_TYPE> KEY_HASHER, Common::IEqualsComparer<KEY_TYPE> KEY_EQUALS_COMPARER>
    inline size_t InsertionOrderedHashTable<KEY_TYPE, MAPPED_TYPE, KEY_HASHER, KEY_EQUALS_COMPARER>::SkipTombstones_ (size_t i) const
    {
        while (i < fEntries_.size () and fEntries_[i].IsTombstone ()) {
            ++i;
        }
        return i;
    }
    template <typename KEY_TYPE, typename MAPPED_TYPE, Cryptography::Digest::IHashFunction<KEY_TYPE> KEY_HASHER, Common::IEqualsComparer<KEY_TYPE> KEY_EQUALS_COMPARER>
    void InsertionOrderedHashTable<KEY_TYPE, MAPPED_TYPE, KEY_HASHER, KEY_EQUALS_COMPARER>::Unlink_ (size_t i)
    {
        if (not fBuckets_.empty ()) {
            uint32_t* link = &fBuckets_[Bucket_ (fEntries_[i].fHash)];
            while (*link != i) {
                Assert (*link != kNoEntry_); // i is in its bucket's chain
                link = &fEntries_[*link].fNext;
            }
            *link = fEntries_[i].fNext;
        }
    }
    template <typename KEY_TYPE, typename MAPPED_TYPE, Cryptography::Digest::IHashFunction<KEY_TYPE> KEY_HASHER, Common::IEqualsComparer<KEY_TYPE> KEY_EQUALS_COMPARER>
    inline size_t InsertionOrderedHashTable<KEY_TYPE, MAPPED_TYPE, KEY_HASHER, KEY_EQUALS_COMPARER>::GrowCapacity_ (size_t n)
    {
        return std::min (kMaxEntries, std::max (kMinCapacity_, n + n / 2));
    }
    template <typename KEY_TYPE, typename MAPPED_TYPE, Cryptography::Digest::IHashFunction<KEY_TYPE> KEY_HASHER, Common::IEqualsComparer<KEY_TYPE> KEY_EQUALS_COMPARER>
    size_t InsertionOrderedHashTable<KEY_TYPE, MAPPED_TYPE, KEY_HASHER, KEY_EQUALS_COMPARER>::Compact_ (size_t newCapacity, size_t i)
    {
        Require (newCapacity >= size ());
        // allocate everything first, so running out of memory changes nothing
        vector<Entry_> entries;
        entries.reserve (newCapacity);
        vector<uint32_t> buckets (BucketsFor_ (size ()), kNoEntry_);
        size_t           newI = 0;
        for (size_t e = 0; e < fEntries_.size (); ++e) {
            if (e == i) {
                newI = entries.size ();
            }
            if (not fEntries_[e].IsTombstone ()) {
                entries.push_back (move_if_noexcept (fEntries_[e]));
            }
        }
        if (i >= fEntries_.size ()) {
            newI = entries.size ();
        }
        fEntries_    = move (entries);
        fTombstones_ = 0;
        fBuckets_    = move (buckets);
        Relink_ ();
        return newI;
    }
    template <typename KEY_TYPE, typename MAPPED_TYPE, Cryptography::Digest::IHashFunction<KEY_TYPE> KEY_HASHER, Common::IEqualsComparer<KEY_TYPE> KEY_EQUALS_COMPARER>
    void InsertionOrderedHashTable<KEY_TYPE, MAPPED_TYPE, KEY_HASHER, KEY_EQUALS_COMPARER>::RebuildIndex_ (size_t bucketCount)
    {
        fBuckets_ = vector<uint32_t> (bucketCount, kNoEntry_); // the only step that can throw: before anything changes
        Relink_ ();
    }
    template <typename KEY_TYPE, typename MAPPED_TYPE, Cryptography::Digest::IHashFunction<KEY_TYPE> KEY_HASHER, Common::IEqualsComparer<KEY_TYPE> KEY_EQUALS_COMPARER>
    void InsertionOrderedHashTable<KEY_TYPE, MAPPED_TYPE, KEY_HASHER, KEY_EQUALS_COMPARER>::Relink_ () noexcept
    {
        Require (fBuckets_.empty () or (has_single_bit (fBuckets_.size ()) and fBuckets_.size () >= kMinBuckets_));
        Require (std::all_of (fBuckets_.begin (), fBuckets_.end (), [] (uint32_t head) { return head == kNoEntry_; }));
        fBucketShift_ = fBuckets_.empty () ? 0 : static_cast<uint32_t> (32 - countr_zero (fBuckets_.size ()));
        for (size_t i = 0; i < fEntries_.size (); ++i) {
            Entry_& e = fEntries_[i];
            if (not e.IsTombstone ()) {
                if (fBuckets_.empty ()) {
                    e.fNext = kNoEntry_;
                }
                else {
                    uint32_t& chainHead = fBuckets_[Bucket_ (e.fHash)];
                    e.fNext             = chainHead;
                    chainHead           = static_cast<uint32_t> (i);
                }
            }
        }
    }
    template <typename KEY_TYPE, typename MAPPED_TYPE, Cryptography::Digest::IHashFunction<KEY_TYPE> KEY_HASHER, Common::IEqualsComparer<KEY_TYPE> KEY_EQUALS_COMPARER>
    inline size_t InsertionOrderedHashTable<KEY_TYPE, MAPPED_TYPE, KEY_HASHER, KEY_EQUALS_COMPARER>::BucketsFor_ (size_t n)
    {
        // at least one bucket an element (a load factor of at most 1); never past 2^31 buckets, so a 32-bit size_t holds the count
        return n <= kMaxUnindexed ? 0 : std::max (kMinBuckets_, bit_ceil (std::min (n, size_t{1} << 31)));
    }

    /*
     ********************************************************************************
     * InsertionOrderedHashTable<KEY_TYPE, MAPPED_TYPE, KEY_HASHER, KEY_EQUALS_COMPARER>::ForwardIterator *
     ********************************************************************************
     */

    template <typename KEY_TYPE, typename MAPPED_TYPE, Cryptography::Digest::IHashFunction<KEY_TYPE> KEY_HASHER, Common::IEqualsComparer<KEY_TYPE> KEY_EQUALS_COMPARER>
    inline InsertionOrderedHashTable<KEY_TYPE, MAPPED_TYPE, KEY_HASHER, KEY_EQUALS_COMPARER>::ForwardIterator::ForwardIterator (const InsertionOrderedHashTable* data) noexcept
        : fData_{data}
        , fIndex_{(RequireExpression (data != nullptr), data->SkipTombstones_ (0))}
    {
    }
    template <typename KEY_TYPE, typename MAPPED_TYPE, Cryptography::Digest::IHashFunction<KEY_TYPE> KEY_HASHER, Common::IEqualsComparer<KEY_TYPE> KEY_EQUALS_COMPARER>
    inline InsertionOrderedHashTable<KEY_TYPE, MAPPED_TYPE, KEY_HASHER, KEY_EQUALS_COMPARER>::ForwardIterator::ForwardIterator (
        const InsertionOrderedHashTable* data, UnderlyingIteratorRep startAt) noexcept
        : fData_{data}
        , fIndex_{startAt}
    {
        RequireNotNull (data);
        Require (startAt == data->fEntries_.size () or (startAt < data->fEntries_.size () and not data->fEntries_[startAt].IsTombstone ()));
    }
    template <typename KEY_TYPE, typename MAPPED_TYPE, Cryptography::Digest::IHashFunction<KEY_TYPE> KEY_HASHER, Common::IEqualsComparer<KEY_TYPE> KEY_EQUALS_COMPARER>
    inline InsertionOrderedHashTable<KEY_TYPE, MAPPED_TYPE, KEY_HASHER, KEY_EQUALS_COMPARER>::ForwardIterator::operator bool () const
    {
        return not AtEnd ();
    }
    template <typename KEY_TYPE, typename MAPPED_TYPE, Cryptography::Digest::IHashFunction<KEY_TYPE> KEY_HASHER, Common::IEqualsComparer<KEY_TYPE> KEY_EQUALS_COMPARER>
    inline bool InsertionOrderedHashTable<KEY_TYPE, MAPPED_TYPE, KEY_HASHER, KEY_EQUALS_COMPARER>::ForwardIterator::AtEnd () const noexcept
    {
        Assert (fData_ == nullptr or fIndex_ <= fData_->fEntries_.size ());
        return fData_ == nullptr or fIndex_ == fData_->fEntries_.size ();
    }
    template <typename KEY_TYPE, typename MAPPED_TYPE, Cryptography::Digest::IHashFunction<KEY_TYPE> KEY_HASHER, Common::IEqualsComparer<KEY_TYPE> KEY_EQUALS_COMPARER>
    inline auto InsertionOrderedHashTable<KEY_TYPE, MAPPED_TYPE, KEY_HASHER, KEY_EQUALS_COMPARER>::ForwardIterator::operator* () const
        -> const value_type&
    {
        Require (not AtEnd ());
        Assert (not fData_->fEntries_[fIndex_].IsTombstone ());
        return fData_->fEntries_[fIndex_].fKVP;
    }
    template <typename KEY_TYPE, typename MAPPED_TYPE, Cryptography::Digest::IHashFunction<KEY_TYPE> KEY_HASHER, Common::IEqualsComparer<KEY_TYPE> KEY_EQUALS_COMPARER>
    inline auto InsertionOrderedHashTable<KEY_TYPE, MAPPED_TYPE, KEY_HASHER, KEY_EQUALS_COMPARER>::ForwardIterator::operator->() const
        -> const value_type*
    {
        return &operator* ();
    }
    template <typename KEY_TYPE, typename MAPPED_TYPE, Cryptography::Digest::IHashFunction<KEY_TYPE> KEY_HASHER, Common::IEqualsComparer<KEY_TYPE> KEY_EQUALS_COMPARER>
    inline bool InsertionOrderedHashTable<KEY_TYPE, MAPPED_TYPE, KEY_HASHER, KEY_EQUALS_COMPARER>::ForwardIterator::operator== (const ForwardIterator& rhs) const
    {
        Require (fData_ == rhs.fData_ or fData_ == nullptr or rhs.fData_ == nullptr); // nullptr used for sentinel end else must refer to same container
        bool done  = AtEnd ();
        bool rDone = rhs.AtEnd ();
        if (done or rDone) {
            return done and rDone;
        }
        return fIndex_ == rhs.fIndex_;
    }
    template <typename KEY_TYPE, typename MAPPED_TYPE, Cryptography::Digest::IHashFunction<KEY_TYPE> KEY_HASHER, Common::IEqualsComparer<KEY_TYPE> KEY_EQUALS_COMPARER>
    inline auto InsertionOrderedHashTable<KEY_TYPE, MAPPED_TYPE, KEY_HASHER, KEY_EQUALS_COMPARER>::ForwardIterator::GetUnderlyingIteratorRep () const
        -> UnderlyingIteratorRep
    {
        return fIndex_;
    }
    template <typename KEY_TYPE, typename MAPPED_TYPE, Cryptography::Digest::IHashFunction<KEY_TYPE> KEY_HASHER, Common::IEqualsComparer<KEY_TYPE> KEY_EQUALS_COMPARER>
    inline void InsertionOrderedHashTable<KEY_TYPE, MAPPED_TYPE, KEY_HASHER, KEY_EQUALS_COMPARER>::ForwardIterator::SetUnderlyingIteratorRep (UnderlyingIteratorRep l)
    {
        RequireNotNull (fData_);
        Require (l == fData_->fEntries_.size () or (l < fData_->fEntries_.size () and not fData_->fEntries_[l].IsTombstone ()));
        fIndex_ = l;
    }
    template <typename KEY_TYPE, typename MAPPED_TYPE, Cryptography::Digest::IHashFunction<KEY_TYPE> KEY_HASHER, Common::IEqualsComparer<KEY_TYPE> KEY_EQUALS_COMPARER>
    inline auto InsertionOrderedHashTable<KEY_TYPE, MAPPED_TYPE, KEY_HASHER, KEY_EQUALS_COMPARER>::ForwardIterator::operator++ () -> ForwardIterator&
    {
        Require (not AtEnd ());
        fIndex_ = fData_->SkipTombstones_ (fIndex_ + 1);
        return *this;
    }
    template <typename KEY_TYPE, typename MAPPED_TYPE, Cryptography::Digest::IHashFunction<KEY_TYPE> KEY_HASHER, Common::IEqualsComparer<KEY_TYPE> KEY_EQUALS_COMPARER>
    inline auto InsertionOrderedHashTable<KEY_TYPE, MAPPED_TYPE, KEY_HASHER, KEY_EQUALS_COMPARER>::ForwardIterator::operator++ (int) -> ForwardIterator
    {
        ForwardIterator result = *this;
        operator++ ();
        return result;
    }
    template <typename KEY_TYPE, typename MAPPED_TYPE, Cryptography::Digest::IHashFunction<KEY_TYPE> KEY_HASHER, Common::IEqualsComparer<KEY_TYPE> KEY_EQUALS_COMPARER>
    constexpr void InsertionOrderedHashTable<KEY_TYPE, MAPPED_TYPE, KEY_HASHER, KEY_EQUALS_COMPARER>::ForwardIterator::AssertDataMatches (
        [[maybe_unused]] const InsertionOrderedHashTable* data) const
    {
        Require (data == fData_);
    }
    template <typename KEY_TYPE, typename MAPPED_TYPE, Cryptography::Digest::IHashFunction<KEY_TYPE> KEY_HASHER, Common::IEqualsComparer<KEY_TYPE> KEY_EQUALS_COMPARER>
    constexpr void InsertionOrderedHashTable<KEY_TYPE, MAPPED_TYPE, KEY_HASHER, KEY_EQUALS_COMPARER>::ForwardIterator::Invariant () const noexcept
    {
#if qStroika_Foundation_Debug_AssertionsChecked
        Invariant_ ();
#endif
    }
#if qStroika_Foundation_Debug_AssertionsChecked
    template <typename KEY_TYPE, typename MAPPED_TYPE, Cryptography::Digest::IHashFunction<KEY_TYPE> KEY_HASHER, Common::IEqualsComparer<KEY_TYPE> KEY_EQUALS_COMPARER>
    void InsertionOrderedHashTable<KEY_TYPE, MAPPED_TYPE, KEY_HASHER, KEY_EQUALS_COMPARER>::ForwardIterator::Invariant_ () const noexcept
    {
        // nothing of fData_'s is checked: an iterator may outlive a change to its table (it is just never used after one)
    }
#endif

}
