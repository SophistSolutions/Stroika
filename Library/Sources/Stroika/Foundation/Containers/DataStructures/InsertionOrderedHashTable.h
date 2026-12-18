/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#ifndef _Stroika_Foundation_Containers_DataStructures_InsertionOrderedHashTable_h_
#define _Stroika_Foundation_Containers_DataStructures_InsertionOrderedHashTable_h_

#include "Stroika/Foundation/StroikaPreComp.h"

#include <cstdint>
#include <limits>
#include <vector>

#include "Stroika/Foundation/Common/Common.h"
#include "Stroika/Foundation/Common/Compare.h"
#include "Stroika/Foundation/Common/KeyValuePair.h"
#include "Stroika/Foundation/Containers/Common.h"
#include "Stroika/Foundation/Cryptography/Digest/HashBase.h"
#include "Stroika/Foundation/Debug/AssertExternallySynchronizedChecker.h"

/**
 *  \note Code-Status:  <a href="Code-Status.md#Alpha">Alpha</a>
 */

namespace Stroika::Foundation::Containers::DataStructures {

    using Common::ArgByValueType;

    /**
     *  \brief A hash table that iterates its elements in the order their keys were first added; lookup is hashed
     *
     *  Layout - Python's dict since 3.6, and .NET's Dictionary without its free list (which reuses a removed element's
     *  slot, losing the order):
     *      o   An array of entries, in the order their keys were added. Each holds an element (its key and value), its
     *          key's hash code, and the index of the next entry in the same bucket's chain. Iteration walks this array.
     *      o   An index: a power of two buckets, each the index of the first entry in its chain. A lookup hashes the key,
     *          picks its bucket from the hash code (Fibonacci hashing, so even an identity hash spreads), and walks that
     *          chain comparing hash codes, then keys. Until a table holds more than kMaxUnindexed elements it has no index:
     *          a lookup scans its few entries' hash codes instead - sparing small tables, like most of a JSON document's
     *          objects, the index's allocation.
     *      o   Removing an element leaves a tombstone in its place: its key and value are destroyed at once, and the
     *          other elements keep their positions, and so their order. Once tombstones outnumber the elements, the
     *          array is compacted. So removal is amortized O(1), and iterating walks at most twice the elements.
     *
     *  Rust calls it IndexMap (the indexmap crate): the same idea - the elements in a vector, in the order their keys
     *  were added, and a hash index into it - but its index uses open addressing, not chains, and it keeps no
     *  tombstones: a removal either moves the last element into the gap (swap_remove - O(1), but it changes the order)
     *  or shifts every later element down (shift_remove - O(N)). Java's LinkedHashMap keeps the same order differently:
     *  a list linked through its hash table's nodes.
     *
     *  Memory per element: its entry - sizeof (value_type) plus 8 bytes (a 32-bit hash code and a 32-bit chain link) -
     *  times the array's spare capacity (it grows by half when full); plus one 4-byte bucket for each one or two
     *  elements, once there is an index. The table itself is two std::vectors and two counters.
     *
     *  \note Entries are numbered with 32 bits: a table holds at most kMaxEntries entries, counting tombstones not yet
     *        compacted away - Add throws length_error past that.
     *
     *  \note Runtime performance/complexity:
     *      o   Add, Find, contains, RemoveIf: O(1) on average; O(N) at worst (every key in one bucket)
     *      o   Remove (iterator), Update, size, empty: O(1) (Remove amortized)
     *      o   iteration: O(N)
     *
     *  \note   \em Thread-Safety   <a href="Thread-Safety.md#C++-Standard-Thread-Safety">C++-Standard-Thread-Safety</a>
     */
    template <typename KEY_TYPE, typename MAPPED_TYPE, Cryptography::Digest::IHashFunction<KEY_TYPE> KEY_HASHER = hash<KEY_TYPE>,
              Common::IEqualsComparer<KEY_TYPE> KEY_EQUALS_COMPARER = equal_to<KEY_TYPE>>
    class InsertionOrderedHashTable : public Debug::AssertExternallySynchronizedChecker {
    public:
        /**
         */
        using key_type = KEY_TYPE;

    public:
        /**
         */
        using mapped_type = MAPPED_TYPE;

    public:
        /**
         */
        using value_type = Common::KeyValuePair<KEY_TYPE, MAPPED_TYPE>;

    public:
        /**
         */
        using KeyHasherType = KEY_HASHER;

    public:
        /**
         */
        using KeyEqualsComparerType = KEY_EQUALS_COMPARER;

    public:
        /**
         *  Basic (mostly internal) element used by ForwardIterator: the index of its entry. Abstract name so can be referenced
         *  generically across 'DataStructure' objects.
         */
        using UnderlyingIteratorRep = size_t;

    public:
        /**
         *  \brief Until a table holds more elements than this, it has no index: a lookup scans the entries' hash codes
         */
        static constexpr size_t kMaxUnindexed = 8;

    public:
        /**
         *  \brief The most entries a table can hold, counting tombstones not yet compacted away (entries are numbered with 32 bits)
         */
        static constexpr size_t kMaxEntries = numeric_limits<uint32_t>::max () - 2;

    public:
        /**
         *  \brief An empty table, hashing keys with keyHasher and comparing them with keyEqualsComparer
         */
        InsertionOrderedHashTable (const KeyHasherType& keyHasher = {}, const KeyEqualsComparerType& keyEqualsComparer = {});
        InsertionOrderedHashTable (InsertionOrderedHashTable&& src) noexcept; ///< \brief Takes src's elements, leaving src empty
        InsertionOrderedHashTable (const InsertionOrderedHashTable& src) = default; ///< \brief Keeps each entry at its index - tombstones too - so an iterator on src can be moved to the copy (MoveIteratorHereAfterClone)

    public:
        /**
         *  \brief Replaces this table's elements, hasher and comparer with rhs's (a copy of rhs's entries, each at its index)
         */
        nonvirtual InsertionOrderedHashTable& operator= (const InsertionOrderedHashTable& rhs);
        nonvirtual InsertionOrderedHashTable& operator= (InsertionOrderedHashTable&& rhs) noexcept; ///< \brief Takes rhs's elements, leaving rhs empty

    public:
        /**
         * \note this name mimics the name used in https://en.cppreference.com/w/cpp/container/unordered_map/hash_function
         */
        nonvirtual KeyHasherType hash_function () const;

    public:
        /**
         * \note this name mimics the name used in https://en.cppreference.com/w/cpp/container/unordered_map/key_eq
         */
        nonvirtual KeyEqualsComparerType key_eq () const;

    public:
        class ForwardIterator;

    public:
        /**
         *  \brief an iterator at the first element - in the order the keys were added
         */
        nonvirtual ForwardIterator begin () const;

    public:
        /**
         */
        constexpr static ForwardIterator end ();

    public:
        /**
         *  \note Runtime performance/complexity:
         *      Always: constant
         */
        nonvirtual size_t size () const;

    public:
        /**
         *  \note Runtime performance/complexity:
         *      Always: constant
         */
        nonvirtual bool empty () const;

    public:
        /**
         *  \brief How many entries the array holds before it must grow - tombstones (removed elements not yet compacted
         *         away) take their places too
         */
        nonvirtual size_t capacity () const;

    public:
        /**
         *  \brief Make room for slotsAlloced elements: no array growth, and no index growth, until there are more
         *
         *  Never shrinks - use shrink_to_fit () for that.
         *
         *  \pre slotsAlloced >= size ()
         *  \post capacity () >= slotsAlloced
         */
        nonvirtual void reserve (size_t slotsAlloced);

    public:
        /**
         *  \brief Compact away any tombstones, and shrink the array, and the index, to fit the elements
         */
        nonvirtual void shrink_to_fit ();

    public:
        /**
         *  \brief Add the key, with its value, at the end of the iteration order - or, if the key is already present, act
         *         as addReplaceMode says. Returns true iff an element was added (so size () grew).
         *
         *  \note AddReplaceMode::eAddReplaces replaces a present key's value IN PLACE: the key keeps its position in the
         *        iteration order. eAddIfMissing leaves it, and its value, alone.
         *
         *  \note Invalidates all iterators.
         *
         *  \note Runtime performance/complexity:
         *      Average:    O(1)
         *      Worst:      O(N)
         */
        nonvirtual bool Add (ArgByValueType<key_type> key, ArgByValueType<mapped_type> value, AddReplaceMode addReplaceMode = AddReplaceMode::eAddReplaces);

    public:
        /**
         *  \brief An iterator at the element with the given key, or at the end if there is none
         *
         *  \note Runtime performance/complexity:
         *      overload: (key_type)
         *          Average/Worst:  O(1) ; O(N)
         *      overload: (FUNCTION&& firstThat)
         *          Average/Worst:  O(N)
         */
        nonvirtual ForwardIterator Find (ArgByValueType<key_type> key) const;
        template <predicate<Common::KeyValuePair<KEY_TYPE, MAPPED_TYPE>> FUNCTION>
        nonvirtual ForwardIterator Find (FUNCTION&& firstThat) const; ///< \brief An iterator at the first element (in iteration order) firstThat is true of, or at the end

    public:
        /**
         *  \see https://en.cppreference.com/w/cpp/container/unordered_map/contains
         *
         *  \note Runtime performance/complexity:
         *      Average/Worst:  O(1) ; O(N)
         */
        nonvirtual bool contains (ArgByValueType<key_type> key) const;

    public:
        /**
         *  \brief Remove the element i is at - leaving the others in their order; if nextI is not null, set it to an iterator
         *         at the element after it (or at the end)
         *
         *  \pre not i.AtEnd (), and i is an iterator on this table, valid since its last change
         *
         *  \note Invalidates all iterators (but the one nextI is set to).
         */
        nonvirtual void Remove (const ForwardIterator& i, ForwardIterator* nextI = nullptr);

    public:
        /**
         *  \brief Remove the element with the given key, if there is one - leaving the others in their order. Returns true iff
         *         one was removed.
         *
         *  \note Invalidates all iterators.
         */
        nonvirtual bool RemoveIf (ArgByValueType<key_type> key);

    public:
        /**
         *  \brief Replace the value of the element i is at, in place
         *
         *  \pre not i.AtEnd ()
         *
         *  \note Unlike the other changes, this leaves every iterator valid (it moves no entry), i included.
         */
        nonvirtual void Update (const ForwardIterator& i, ArgByValueType<mapped_type> newValue);

    public:
        /**
         *  \brief Remove every element (keeping the array's capacity, and the index)
         */
        nonvirtual void clear ();

    public:
        /**
         *  \brief Call doToElement on each element, in iteration order (the order the keys were added)
         *
         *  \note Runtime performance/complexity:
         *      Always: O(N)
         */
        template <invocable<Common::KeyValuePair<KEY_TYPE, MAPPED_TYPE>> FUNCTION>
        nonvirtual void Apply (FUNCTION&& doToElement) const;

    public:
        /*
         *  Support for COW (CopyOnWrite):
         *
         *  Take iterator 'pi' which is originally a valid iterator from 'movedFrom' - and replace *pi with a valid
         *  iterator from 'this' - which points at the same logical position. This requires that this container
         *  was just 'copied' from 'movedFrom' - and is used to produce an equivalent iterator (since iterators are tied to
         *  the container they were iterating over).
         */
        nonvirtual void MoveIteratorHereAfterClone (ForwardIterator* pi, const InsertionOrderedHashTable* movedFrom) const;

    public:
        /**
         */
        constexpr void Invariant () const noexcept;

#if qStroika_Foundation_Debug_AssertionsChecked
    private:
        nonvirtual void Invariant_ () const noexcept;
#endif

    private:
        // marks the end of a chain, or an empty bucket, in place of an entry index
        static constexpr uint32_t kNoEntry_ = numeric_limits<uint32_t>::max ();
        // an Entry_'s fNext when it is a tombstone (its element removed)
        static constexpr uint32_t kTombstone_ = numeric_limits<uint32_t>::max () - 1;
        // the least capacity the array grows to (from empty)
        static constexpr size_t kMinCapacity_ = 4;
        // the fewest buckets an index has
        static constexpr size_t kMinBuckets_ = 16;
        static_assert (kMaxEntries < kTombstone_);
        static_assert (kMinBuckets_ > kMaxUnindexed);

    private:
        /*
         *  An element, with its key's hash code - so growing the index, and compacting, never hash a key again - and the next
         *  entry in its bucket's chain. fKVP is a union member so a tombstone (fNext == kTombstone_) holds no element: removing
         *  one destroys its key and value at once, not at the next compaction.
         */
        struct Entry_ {
            Entry_ (ArgByValueType<key_type> key, ArgByValueType<mapped_type> value, uint32_t hash);
            Entry_ (const Entry_& src);
            Entry_ (Entry_&& src) noexcept (is_nothrow_move_constructible_v<KEY_TYPE> and is_nothrow_move_constructible_v<MAPPED_TYPE>);
            ~Entry_ ();

            nonvirtual Entry_& operator= (const Entry_&) = delete;

            nonvirtual bool IsTombstone () const;

            // destroys fKVP, leaving a tombstone
            nonvirtual void MakeTombstone ();

            union {
                value_type fKVP;
            };
            uint32_t fHash;
            uint32_t fNext; // the next entry in this one's chain (or kNoEntry_); kTombstone_ if a tombstone
        };

    private:
        // the key's hash code, as kept in an Entry_ - all of KEY_HASHER's bits folded into 32
        nonvirtual uint32_t Hash_ (ArgByValueType<key_type> key) const;

    private:
        // the bucket a hash code's chain is in - its top bits, once scrambled (Fibonacci hashing); \pre there is an index
        nonvirtual size_t Bucket_ (uint32_t hash) const;

    private:
        // the index of the element with this key (and hash code), or kNoEntry_
        nonvirtual uint32_t FindEntry_ (ArgByValueType<key_type> key, uint32_t hash) const;

    private:
        // the index of the first element at or after entry i (or fEntries_.size ())
        nonvirtual size_t SkipTombstones_ (size_t i) const;

    private:
        // take entry i out of its bucket's chain (if there is an index)
        nonvirtual void Unlink_ (size_t i);

    private:
        // the capacity to grow the array to, to hold n entries
        static size_t GrowCapacity_ (size_t n);

    private:
        // move the elements to a new array of newCapacity entries, dropping the tombstones, and rebuild the index for
        // them; returns the new index of the element at or after entry i (or the new end)
        nonvirtual size_t Compact_ (size_t newCapacity, size_t i);

    private:
        // rebuild the index with bucketCount buckets (a power of two; 0 for none)
        nonvirtual void RebuildIndex_ (size_t bucketCount);

    private:
        // link each element into its bucket's chain - \pre fBuckets_ holds only empty chains
        nonvirtual void Relink_ () noexcept;

    private:
        // how many buckets an index for n elements starts with (0: none)
        static size_t BucketsFor_ (size_t n);

    private:
        vector<Entry_>   fEntries_;        // elements and tombstones, in the order their keys were added
        vector<uint32_t> fBuckets_;        // the index: empty, or a power of two chain heads (entry indexes, or kNoEntry_)
        uint32_t         fTombstones_{0};  // how many of fEntries_ are tombstones
        uint32_t         fBucketShift_{0}; // 32 - log2 (fBuckets_.size ()), for Bucket_

        // not first: @see qCompilerAndStdLib_NO_UNIQUE_ADDR_REALLYREALLY_Buggy
        Stroika_ATTRIBUTE_NO_UNIQUE_ADDRESS KeyHasherType         fKeyHasher_;
        Stroika_ATTRIBUTE_NO_UNIQUE_ADDRESS KeyEqualsComparerType fKeyEqualsComparer_;
    };

    /**
     *  ForwardIterator allows you to iterate over an InsertionOrderedHashTable, in the order its keys were added. It is not
     *  safe to use a ForwardIterator after any change to the table, but Update ().
     */
    template <typename KEY_TYPE, typename MAPPED_TYPE, Cryptography::Digest::IHashFunction<KEY_TYPE> KEY_HASHER, Common::IEqualsComparer<KEY_TYPE> KEY_EQUALS_COMPARER>
    class InsertionOrderedHashTable<KEY_TYPE, MAPPED_TYPE, KEY_HASHER, KEY_EQUALS_COMPARER>::ForwardIterator {
    public:
        // stuff STL requires you to set to look like an iterator
        using iterator_category = forward_iterator_tag;
        using value_type        = InsertionOrderedHashTable::value_type;
        using difference_type   = ptrdiff_t;
        using pointer           = const value_type*;
        using reference         = const value_type&;

    public:
        /**
         *  /0 overload: sets iterator to 'end' - sentinel
         *  /1 (data) overload: sets iterator to begin
         *  /2 (data,startAt) overload: sets iterator to startAt
         *
         *  \pre for /2: startAt is an element's entry, or data->fEntries_.size () (the end)
         */
        constexpr ForwardIterator () noexcept = default;
        explicit ForwardIterator (const InsertionOrderedHashTable* data) noexcept; ///< \brief at data's first element (or its end)
        explicit ForwardIterator (const InsertionOrderedHashTable* data, UnderlyingIteratorRep startAt) noexcept; ///< \brief at entry startAt
        constexpr ForwardIterator (const ForwardIterator&) noexcept = default; ///< \brief at the same element
        constexpr ForwardIterator (ForwardIterator&&) noexcept      = default; ///< \brief at the same element

    public:
        /**
         *  \brief now at rhs's element
         */
        nonvirtual ForwardIterator& operator= (const ForwardIterator&)     = default;
        nonvirtual ForwardIterator& operator= (ForwardIterator&&) noexcept = default; ///< \brief now at rhs's element

    public:
        /**
         *  return true if iterator not AtEnd
         */
        explicit operator bool () const;

    public:
        /**
         */
        nonvirtual bool AtEnd () const noexcept;

    public:
        /**
         *  \pre not AtEnd ()
         */
        nonvirtual const value_type& operator* () const;

    public:
        /**
         *  \pre not AtEnd ()
         */
        nonvirtual const value_type* operator->() const;

    public:
        /**
         *  \pre both iterate the same table - or one is the default-constructed end sentinel
         */
        nonvirtual bool operator== (const ForwardIterator& rhs) const;

    public:
        /**
         */
        nonvirtual UnderlyingIteratorRep GetUnderlyingIteratorRep () const;

    public:
        /**
         *  \pre l is an element's entry, or the end
         */
        nonvirtual void SetUnderlyingIteratorRep (UnderlyingIteratorRep l);

    public:
        /**
         *  \pre not AtEnd ()
         */
        nonvirtual ForwardIterator& operator++ ();
        nonvirtual ForwardIterator  operator++ (int); ///< \brief postfix: advance, returning the iterator's old position

    public:
        /**
         *  For debugging, assert the iterator data matches argument data
         */
        constexpr void AssertDataMatches (const InsertionOrderedHashTable* data) const;

    public:
        /**
         */
        constexpr void Invariant () const noexcept;

#if qStroika_Foundation_Debug_AssertionsChecked
    private:
        nonvirtual void Invariant_ () const noexcept;
#endif

    private:
        const InsertionOrderedHashTable* fData_{nullptr}; // sentinel value indicating DONE
        size_t                           fIndex_{0};      // an element's entry, or fData_->fEntries_.size () at the end

    private:
        friend class InsertionOrderedHashTable;
    };

    static_assert (ranges::input_range<InsertionOrderedHashTable<int, int>>); // smoke test - make sure basic iteration etc should work (allows formattable to work)

}

/*
 ********************************************************************************
 ***************************** Implementation Details ***************************
 ********************************************************************************
 */
#include "InsertionOrderedHashTable.inl"

#endif /*_Stroika_Foundation_Containers_DataStructures_InsertionOrderedHashTable_h_ */
