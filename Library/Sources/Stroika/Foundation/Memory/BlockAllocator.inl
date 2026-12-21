/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#include <algorithm>
#include <cstdint>
#include <limits>
#include <mutex>
#include <new>
#include <vector>

#include "Stroika/Foundation/Debug/Assertions.h"
#include "Stroika/Foundation/Debug/Sanitizer.h"
#include "Stroika/Foundation/Debug/Valgrind.h"
#include "Stroika/Foundation/Execution/Common.h"
#include "Stroika/Foundation/Execution/SpinLock.h"
#include "Stroika/Foundation/Execution/Throw.h"
#include "Stroika/Foundation/Math/Common.h"
#include "Stroika/Foundation/Memory/Common.h"

/**
 *  \brief qStroika_Foundation_Memory_BlockAllocator_UseLockFree_ provides a lock-free 
 *         implementation of BlockAllocator (which should be faster)
 */
//#define qStroika_Foundation_Memory_BlockAllocator_UseLockFree_   0
#if !defined(qStroika_Foundation_Memory_BlockAllocator_UseLockFree_)
#define qStroika_Foundation_Memory_BlockAllocator_UseLockFree_ 1
#endif

/*
 *  qStroika_Foundation_Memory_BlockAllocator_UseThreadCache_ gives each thread a small cache of free blocks of each size,
 *  so threads allocating and freeing blocks of one size seldom meet at that size's shared free list
 *
 *  A thread allocates from, and frees to, its own cache; it moves blocks to and from the shared free list a batch at a time.
 *  When false, every allocation and free uses the shared free list.
 *
 *  The caches make a block's allocation and free several times faster in one thread, and with several threads allocating
 *  blocks of one size at once, hundreds of times faster: from far slower than operator new to a little faster than it
 *  (the measurements are in https://github.com/SophistSolutions/Stroika/issues/1329).
 */
#if !defined(qStroika_Foundation_Memory_BlockAllocator_UseThreadCache_)
#define qStroika_Foundation_Memory_BlockAllocator_UseThreadCache_ 1
#endif

/*
 *  qStroika_Foundation_Memory_BlockAllocator_UseMallocDirectly_ is currently experimental as
 *  a test to see if its faster than calling operator new (for blocks of RAM).
 *
 *  operator new[] does very little for us, and could in principle have call overhead and
 *  overhead to track the number of entries in the array (which would be pointless).
 */
#if !defined(qStroika_Foundation_Memory_BlockAllocator_UseMallocDirectly_)
#define qStroika_Foundation_Memory_BlockAllocator_UseMallocDirectly_ 1
#endif

#if qStroika_Foundation_Memory_BlockAllocator_UseMallocDirectly_
#include <cstdlib>
#endif

namespace Stroika::Foundation::Memory {

    namespace Private_ {

#if qStroika_Foundation_Memory_BlockAllocator_UseLockFree_
        /**
         *  Basic idea is to use a sentinel value to indicate LOCKED - and use atomic exchange, with
         *  the head of list pointer.
         *
         *  If we exchange and get the sentinel, we didnt get the lock so retry.
         *
         *  If don't get the sentinel, we have the lock (and stored the sentinel so nobody else will get the lock)
         *  so go ahead and complete the operation.
         *
         *  \note   I tried to make kLockedsentinel_ constexpr, but this generates errors, apparently because:
         *          http://en.cppreference.com/w/cpp/language/constant_expression
         *
         *          Address constant expression is a prvalue core constant expression (after conversions required by context)
         *          of type nullptr_t or of a pointer type, which points to an object with static storage duration, one past
         *          the end of an array with static storage duration, to a function, or is a null pointer
         *
         *          @todo COULD use UNION to workaround this...
         */
        static void* const kLockedSentinel_ = (void*)1; // any invalid pointer
#else
        /*
         *  kUseSpinLock_ is probaly best true (empirical tests with the
         *  performance regression test indicated that this helped considerably).
         *
         *  It should be generally pretty safe because the locks are very narrow (so threads shoudln't spend much time
         *  spinning. And we could reduce this further during mallocs of new blocks.
         */
        constexpr bool kUseSpinLock_ = !qStroika_Foundation_Memory_BlockAllocator_UseLockFree_ and Execution::kSpinLock_IsFasterThan_mutex;

        using LockType_ = conditional_t<kUseSpinLock_, Execution::SpinLock, mutex>;

        inline LockType_& GetLock_ ()
        {
            static LockType_ sLock_;
            return sLock_;
        }

        void DoDeleteHandlingLocksExceptionsEtc_ (void* p, void** staticNextLinkP, size_t blockSize) noexcept;
#endif

        /*
         *  What a memory checker is told of a pool's blocks, so it reports a use after free, or a double free, of a block-allocated
         *  object as of any other: a block in a pool's free list is off limits - from when it is freed until it is handed out
         *  again - but for its free-list link, while the pool reads or writes it. Its own allocator never sees these blocks.
         *      o   The address sanitizer: a free block is poisoned, so ASan reports an access to it as use-after-poison.
         *      o   Valgrind's memcheck, configured --valgrind enable: each pool is a memcheck memory pool (named by its head
         *          link's address), whose blocks memcheck tracks as it does malloc's - a use after free reported with where
         *          the block was allocated and freed, a block handed out read as uninitialized, a leak as of the object.
         *  Each is called by the thread a block belongs to at that moment: under the pool's lock for a block on the shared list
         *  (once the lock is released, another thread may be handed it), without it for one in the thread's own cache - so two
         *  threads may be (un)poisoning neighboring blocks at once (@see BlockAllocationPool_::kBlockSize_). With neither tool,
         *  these do nothing.
         */
        inline void ChunkAdded_ ([[maybe_unused]] const void* pool, [[maybe_unused]] void* chunk, [[maybe_unused]] size_t size) noexcept
        {
            // each of its blocks free
#if defined(ASAN_POISON_MEMORY_REGION)
            ASAN_POISON_MEMORY_REGION (chunk, size);
#endif
            // A pool never frees its chunks (by design, not a leak) - and LeakSanitizer, which reads no poisoned memory, cannot
            // follow the free list to a chunk holding only free blocks: so it is told so, of each chunk.
#if not defined(_MSC_VER) // MSVC's address sanitizer has no leak checker (as of MSVC 19.51)
#if defined(__SANITIZE_ADDRESS__)
            __lsan_ignore_object (chunk);
#elif defined(__has_feature)
#if __has_feature(address_sanitizer)
            __lsan_ignore_object (chunk);
#endif
#endif
#endif
#if qStroika_FeatureSupported_Valgrind
            if (not VALGRIND_MEMPOOL_EXISTS (pool)) {
                VALGRIND_CREATE_MEMPOOL (pool, 0, false);
            }
            VALGRIND_MAKE_MEM_NOACCESS (chunk, size);
#endif
        }
        inline void LinkUsable_ ([[maybe_unused]] void* block) noexcept
        {
            // a free block's link, for the pool to read or write
#if defined(ASAN_UNPOISON_MEMORY_REGION)
            ASAN_UNPOISON_MEMORY_REGION (block, sizeof (void*));
#endif
#if qStroika_FeatureSupported_Valgrind
            VALGRIND_MAKE_MEM_DEFINED (block, sizeof (void*));
#endif
        }
        inline void LinkOffLimits_ ([[maybe_unused]] void* block) noexcept
        {
#if defined(ASAN_POISON_MEMORY_REGION)
            ASAN_POISON_MEMORY_REGION (block, sizeof (void*));
#endif
#if qStroika_FeatureSupported_Valgrind
            VALGRIND_MAKE_MEM_NOACCESS (block, sizeof (void*));
#endif
        }
        inline void BlockHandedOut_ ([[maybe_unused]] const void* pool, [[maybe_unused]] void* block, [[maybe_unused]] size_t size) noexcept
        {
            // after its link is read: memcheck then reads the whole block as uninitialized
#if defined(ASAN_UNPOISON_MEMORY_REGION)
            ASAN_UNPOISON_MEMORY_REGION (block, size);
#endif
#if qStroika_FeatureSupported_Valgrind
            VALGRIND_MEMPOOL_ALLOC (pool, block, size);
#endif
        }
        inline void BlockFreed_ ([[maybe_unused]] const void* pool, [[maybe_unused]] void* block, [[maybe_unused]] size_t size) noexcept
        {
            // after its link is written - which, for a block freed already, the tool reports
#if defined(ASAN_POISON_MEMORY_REGION)
            ASAN_POISON_MEMORY_REGION (block, size);
#endif
#if qStroika_FeatureSupported_Valgrind
            VALGRIND_MEMPOOL_FREE (pool, block);
#endif
        }
    }

#if qStroika_Foundation_Memory_BlockAllocator_UseThreadCache_
    namespace Private_ {
        /*
         *  One thread's cache of the free blocks of one size: a list of free blocks, linked as the shared free list's are. Only
         *  its own thread touches it. It is trivially constructible and destructible - a constant-initialized thread_local, so
         *  using it costs a plain TLS access with no initialization guard - and starts unregistered: the first time its thread
         *  needs more than the shared list, it registers with the thread's ThreadCacheFlusher_, which returns its blocks to the
         *  shared list as the thread ends.
         */
        struct ThreadCache_ {
            enum State : uint8_t {
                eUnregistered, // in use by no thread yet; fRoom == 0 and fHead == nullptr send each call to the slow path
                eActive,
                eDisabled // its thread has returned its blocks and is ending: it uses the shared list alone
            };
            void*         fHead; // first free block, or nullptr
            size_t        fRoom; // how many more blocks it may hold (always 0 unless active)
            State         fState;
            ThreadCache_* fNextRegistered;
            void (*fFlushAtThreadExit) (ThreadCache_&) noexcept;
        };

        /*
         *  Flushes the thread's caches when the thread ends. After that (the main thread's destructors run before static
         *  destruction, and another thread_local's destructor can run later still) a block is allocated and freed through the
         *  shared list alone: ThreadCachesFlushed_ () says so, and each cache registered before is disabled.
         */
        inline bool& ThreadCachesFlushed_ () noexcept
        {
            static thread_local bool sFlushed_ = false;
            return sFlushed_;
        }
        struct ThreadCacheFlusher_ {
            ThreadCache_* fRegistered{nullptr};
            ~ThreadCacheFlusher_ ()
            {
                ThreadCachesFlushed_ () = true;
                for (ThreadCache_* c = fRegistered; c != nullptr;) {
                    ThreadCache_* next = c->fNextRegistered;
                    c->fFlushAtThreadExit (*c);
                    c = next;
                }
            }
        };
        inline ThreadCacheFlusher_& ThreadFlusher_ ()
        {
            static thread_local ThreadCacheFlusher_ sFlusher_;
            return sFlusher_;
        }
    }
#endif

    namespace Private_ {
        /*
         *  BlockAllocationPool_ implements the core  logic for allocation/deallocation of a particular pool. These are organized
         *  by size rather than type to reduce fragmentation.
         *
         *  With qStroika_Foundation_Memory_BlockAllocator_UseThreadCache_, a pool is a shared free list (sHeadLink_) and, for
         *  each thread, a ThreadCache_. Blocks move between a thread's cache and the shared list kBlocksPerTransfer_ at a time,
         *  so the shared list's lock is taken once per kBlocksPerTransfer_ blocks allocated or freed, not once per block
         *  (@see kMaxCachedBlocks_ for the rules).
         */
        template <size_t SIZE>
        class BlockAllocationPool_ {
        public:
            // never returns nullptr - throws if memory exhausted
            static void* Allocate (size_t n);
            // require p != nullptr
            static void Deallocate (void* p) noexcept;
            // best effort: returns blocks in the calling thread's cache to the free store, never another thread's
            static void Compact ();

        private:
            alignas (void*) static inline conditional_t<qStroika_Foundation_Memory_BlockAllocator_UseLockFree_, atomic<void*>, void*> sHeadLink_{nullptr};

        private:
            /*
             *  The blocks lie kBlockSize_ apart: SIZE, rounded up so each block's free-list link is aligned - and, built with the
             *  address sanitizer, to its 8-byte shadow granule (a chunk, from malloc, starts on one). ASan records of a granule
             *  only how many bytes from its start are addressable: so two blocks sharing one cannot be poisoned apart, and two
             *  threads (un)poisoning them at once - each in its own thread's cache, no lock held - race on that granule's shadow
             *  byte (__asan_poison_memory_region is not thread-safe, as of g++ 16), which can leave a block in use marked freed.
             *  BlockAllocator<T> rounds a size only to sizeof (void*): 4 bytes, in a 32-bit build.
             */
            static constexpr size_t kBlockSize_ = Math::RoundUpTo (SIZE, Debug::kBuiltWithAddressSanitizer ? size_t{8} : sizeof (void*));

        private:
            static constexpr size_t ComputeChunks_ ();
            static void**           GetMem_Util_ ();

        private:
            // each takes one block from, or gives one to, the shared free list
            static void* AllocateFromSharedList_ ();
            static void  DeallocateToSharedList_ (void* p) noexcept;

#if qStroika_Foundation_Memory_BlockAllocator_UseThreadCache_
        private:
            /*
             *  The rules for a thread's cache of blocks of this SIZE:
             *      o   It holds at most kMaxCachedBlocks_ blocks: as many as fit in kCacheBytes_, but at least 2 and at most 32. So
             *          a thread's caches hold at most kCacheBytes_ per block size in use (two blocks, for a block over half of it),
             *          and a thread that frees what another allocates costs little memory.
             *      o   An allocation from an empty cache takes up to kBlocksPerTransfer_ blocks from the shared list, taking its
             *          lock once (or, if the shared list is empty, makes a new chunk); a free into a full cache gives the shared list
             *          kBlocksPerTransfer_ blocks. Either way the cache is left about half full, so a thread allocating and
             *          freeing around one of those limits does not move blocks back and forth each time.
             *      o   When a thread ends, its caches go back to the shared list.
             */
            static constexpr size_t kCacheBytes_        = 8 * 1024;
            static constexpr size_t kMaxCachedBlocks_   = Math::AtLeast (Math::AtMost (kCacheBytes_ / kBlockSize_, size_t{32}), size_t{2});
            static constexpr size_t kBlocksPerTransfer_ = kMaxCachedBlocks_ / 2;
            static_assert (kBlocksPerTransfer_ >= 1 and kMaxCachedBlocks_ - kBlocksPerTransfer_ >= 1);

            static ThreadCache_& Cache_ () noexcept
            {
                // a function-local thread_local, not a static inline data member: @see qCompilerAndStdLib_thread_local_static_inline_twice_Buggy
                static thread_local ThreadCache_ sCache_{};
                return sCache_;
            }
            static void* AllocateSlow_ ();
            static void  DeallocateSlow_ (void* p) noexcept;
            static void  Register_ (ThreadCache_& c);
            static void  FlushCache_ (ThreadCache_& c) noexcept;
            static void  FlushCacheAtThreadExit_ (ThreadCache_& c) noexcept;

            // The shared list's blocks are one chain of free blocks, each linked to the next, the last to nullptr.
            // Calls f (void*& chain) holding the shared list's lock, with its first block.
            template <typename F>
            static void WithSharedList_ (F&& f) noexcept;
            // Detaches the first n (or fewer, if there are not so many) blocks of chain. Returns how many, and sets *tail to
            // the last of them. The detached blocks are a chain of their own, from the old head.
            static size_t DetachBlocks_ (void*& chain, size_t n, void** tail) noexcept;
            // Gives the shared list a chain of blocks, headed by head and ended by tail.
            static void GiveToSharedList_ (void* head, void* tail) noexcept;
#endif
        };
    }

    /*
     ********************************************************************************
     ***************** Private_::BlockAllocationPool_<SIZE> *************************
     ********************************************************************************
     */

    template <size_t SIZE>
    inline void* Private_::BlockAllocationPool_<SIZE>::Allocate ([[maybe_unused]] size_t n)
    {
        static_assert (SIZE >= sizeof (void*), "SIZE >= sizeof (void*)");
        Require (n <= SIZE);
#if qStroika_Foundation_Memory_BlockAllocator_UseThreadCache_
        ThreadCache_& cache = Cache_ ();
        if (void* result = cache.fHead; result != nullptr) [[likely]] {
            LinkUsable_ (result);
            cache.fHead = *static_cast<void**> (result);
            ++cache.fRoom;
            BlockHandedOut_ (&sHeadLink_, result, SIZE);
            return result;
        }
        return AllocateSlow_ ();
#else
        return AllocateFromSharedList_ ();
#endif
    }
    template <size_t SIZE>
    inline void* Private_::BlockAllocationPool_<SIZE>::AllocateFromSharedList_ ()
    {
#if qStroika_Foundation_Memory_BlockAllocator_UseLockFree_
        /*
        */
        constexpr bool kTryMemoryOrderOptimizations_ = true; // experiment as of 2023-09-26

        /*
         *  Note - once we have stored Private_::kLockedSentinel_ in the sHeadLink_ and gotten back something other than that, we
         *  effectively have a lock for the scope below (because nobody else can get other than Private_::kLockedSentinel_ from exchange).
         */
        void* p{};
        {
        again:
            p = sHeadLink_.exchange (Private_::kLockedSentinel_, memory_order_acq_rel);
            if (p == Private_::kLockedSentinel_) [[unlikely]] {
                // we stored and retrieved a sentinel. So no lock. Try again!
                this_thread::yield (); // nb: until Stroika v2.0a209, this called Execution::Yield (), making this a cancellation point.
                goto again;
            }
        }
        // if we got here, p contains the real head, and have a pseudo lock
        if (p == nullptr) [[unlikely]] {
            try {
                p = GetMem_Util_ ();
            }
            catch (...) {
                // no chunk (bad_alloc): unlock the list - still empty - or every allocation of this size would wait for good
                Verify (sHeadLink_.exchange (nullptr, memory_order_release) == Private_::kLockedSentinel_);
                throw;
            }
        }
        void* result = p;
        AssertNotNull (result);
        Private_::LinkUsable_ (result);
        /*
         *  Treat this as a linked list, and make head point to next member.
         *
         *  Use atomic_load to guarantee the value not loaded from cache line not shared across threads.
         */
        static_assert (sizeof (void*) == sizeof (atomic<void*>), "atomic doesn't change size");
        // even though we have 'acquired' a logical lock, the memory at address 'p' may not be syned to our local processor/thread
        void* next = reinterpret_cast<const atomic<void*>*> (p)->load (memory_order_acquire);
        Private_::BlockHandedOut_ (&sHeadLink_, result, SIZE);
        if constexpr (kTryMemoryOrderOptimizations_) {
            Verify (sHeadLink_.exchange (next, memory_order_release) == Private_::kLockedSentinel_); // must return Private_::kLockedSentinel_ cuz we owned lock, so Private_::kLockedSentinel_ must be there
        }
        else {
            Verify (sHeadLink_.exchange (next, memory_order_acq_rel) == Private_::kLockedSentinel_); // must return Private_::kLockedSentinel_ cuz we owned lock, so Private_::kLockedSentinel_ must be there
        }
        return result;
#else
        [[maybe_unused]] lock_guard critSec{Private_::GetLock_ ()};
        /*
         * To implement linked list of BlockAllocated(T)'s before they are
         * actually alloced, re-use the begining of this as a link pointer.
         */
        if (sHeadLink_ == nullptr) [[unlikely]] {
            sHeadLink_ = GetMem_Util_ ();
        }
        void* result = sHeadLink_;
        AssertNotNull (result);
        Private_::LinkUsable_ (result);
        /*
         * treat this as a linked list, and make head point to next member
         */
        sHeadLink_ = (*(void**)sHeadLink_);
        Private_::BlockHandedOut_ (&sHeadLink_, result, SIZE);
        return result;
#endif
    }
    template <size_t SIZE>
    inline void Private_::BlockAllocationPool_<SIZE>::Deallocate (void* p) noexcept
    {
        static_assert (SIZE >= sizeof (void*), "SIZE >= sizeof (void*)");
        RequireNotNull (p);
#if qStroika_Foundation_Memory_BlockAllocator_UseThreadCache_
        ThreadCache_& cache = Cache_ ();
        if (cache.fRoom != 0) [[likely]] {
            *static_cast<void**> (p) = cache.fHead;
            BlockFreed_ (&sHeadLink_, p, SIZE); // after its link is written
            cache.fHead = p;
            --cache.fRoom;
            return;
        }
        DeallocateSlow_ (p);
#else
        DeallocateToSharedList_ (p);
#endif
    }
    template <size_t SIZE>
    inline void Private_::BlockAllocationPool_<SIZE>::DeallocateToSharedList_ (void* p) noexcept
    {
#if qStroika_Foundation_Memory_BlockAllocator_UseLockFree_

        constexpr bool kTryMemoryOrderOptimizations_ = true; // experiment as of 2023-09-26

        /*
         *  Note - once we have stored Private_::kLockedSentinel_ in the sHeadLink_ and gotten back something other than that, we
         *  effectively have a lock for the scope below (because nobody else can get other than Private_::kLockedSentinel_ from exchange).
         */
        void* prevHead{};
        {
        again:
            prevHead = sHeadLink_.exchange (Private_::kLockedSentinel_, memory_order_acq_rel);
            if (prevHead == Private_::kLockedSentinel_) [[unlikely]] {
                // we stored and retrieved a sentinel. So no lock. Try again!
                this_thread::yield (); // nb: until Stroika v2.0a209, this called Execution::Yield (), making this a cancellation point.
                goto again;
            }
        }
        /*
         *  Push p onto the head of linked free list.
         *
         *  Use atomic to guarantee the value not pushed to RAM so shared across threads.
         */
        static_assert (sizeof (void*) == sizeof (atomic<void*>), "atomic doesn't change size");
        void* newHead = p;
        reinterpret_cast<atomic<void*>*> (newHead)->store (prevHead, memory_order_release);
        Private_::BlockFreed_ (&sHeadLink_, newHead, SIZE); // before the exchange below lets another thread take it
        if constexpr (kTryMemoryOrderOptimizations_) {
            Verify (sHeadLink_.exchange (newHead, memory_order_release) == Private_::kLockedSentinel_); // must return Private_::kLockedSentinel_ cuz we owned lock, so Private_::kLockedSentinel_ must be there
        }
        else {
            Verify (sHeadLink_.exchange (newHead, memory_order_acq_rel) == Private_::kLockedSentinel_); // must return Private_::kLockedSentinel_ cuz we owned lock, so Private_::kLockedSentinel_ must be there
        }
#else
        Private_::DoDeleteHandlingLocksExceptionsEtc_ (p, &sHeadLink_, SIZE);
#endif
    }
#if qStroika_Foundation_Memory_BlockAllocator_UseThreadCache_
    template <size_t SIZE>
    template <typename F>
    inline void Private_::BlockAllocationPool_<SIZE>::WithSharedList_ (F&& f) noexcept
    {
#if qStroika_Foundation_Memory_BlockAllocator_UseLockFree_
        // as AllocateFromSharedList_: the sentinel in sHeadLink_ is the lock
        void* chain{};
        while ((chain = sHeadLink_.exchange (Private_::kLockedSentinel_, memory_order_acq_rel)) == Private_::kLockedSentinel_) [[unlikely]] {
            this_thread::yield ();
        }
        f (chain);
        Verify (sHeadLink_.exchange (chain, memory_order_release) == Private_::kLockedSentinel_);
#else
        [[maybe_unused]] lock_guard critSec{Private_::GetLock_ ()};
        f (sHeadLink_);
#endif
    }
    template <size_t SIZE>
    inline size_t Private_::BlockAllocationPool_<SIZE>::DetachBlocks_ (void*& chain, size_t n, void** tail) noexcept
    {
        RequireNotNull (chain);
        Require (n >= 1);
        RequireNotNull (tail);
        void*  last  = nullptr;
        void*  cur   = chain;
        size_t count = 0;
        while (cur != nullptr and count < n) {
            last = cur;
            LinkUsable_ (last);
            cur = *static_cast<void**> (last);
            LinkOffLimits_ (last);
            ++count;
        }
        LinkUsable_ (last);
        *static_cast<void**> (last) = nullptr; // the detached chain ends here
        LinkOffLimits_ (last);
        chain = cur;
        *tail = last;
        return count;
    }
    template <size_t SIZE>
    inline void Private_::BlockAllocationPool_<SIZE>::GiveToSharedList_ (void* head, void* tail) noexcept
    {
        RequireNotNull (head);
        RequireNotNull (tail);
        WithSharedList_ ([&] (void*& chain) {
            LinkUsable_ (tail);
            *static_cast<void**> (tail) = chain;
            LinkOffLimits_ (tail);
            chain = head;
        });
    }
    template <size_t SIZE>
    void Private_::BlockAllocationPool_<SIZE>::Register_ (ThreadCache_& c)
    {
        Require (c.fState == ThreadCache_::eUnregistered);
        if (ThreadCachesFlushed_ ()) {
            c.fState = ThreadCache_::eDisabled;
            return;
        }
        ThreadCacheFlusher_& flusher = ThreadFlusher_ ();
        c.fFlushAtThreadExit         = &FlushCacheAtThreadExit_;
        c.fNextRegistered            = flusher.fRegistered;
        flusher.fRegistered          = &c;
        c.fState                     = ThreadCache_::eActive;
        c.fRoom                      = kMaxCachedBlocks_;
    }
    template <size_t SIZE>
    void Private_::BlockAllocationPool_<SIZE>::FlushCache_ (ThreadCache_& c) noexcept
    {
        if (c.fHead != nullptr) {
            void* tail = c.fHead;
            for (;;) {
                LinkUsable_ (tail);
                void* next = *static_cast<void**> (tail);
                LinkOffLimits_ (tail);
                if (next == nullptr) {
                    break;
                }
                tail = next;
            }
            GiveToSharedList_ (c.fHead, tail);
            c.fHead = nullptr;
        }
        if (c.fState == ThreadCache_::eActive) {
            c.fRoom = kMaxCachedBlocks_;
        }
    }
    template <size_t SIZE>
    void Private_::BlockAllocationPool_<SIZE>::FlushCacheAtThreadExit_ (ThreadCache_& c) noexcept
    {
        FlushCache_ (c);
        c.fState = ThreadCache_::eDisabled;
        c.fRoom  = 0;
    }
    template <size_t SIZE>
    dont_inline void* Private_::BlockAllocationPool_<SIZE>::AllocateSlow_ ()
    {
        static_assert (kBlocksPerTransfer_ < ComputeChunks_ ());
        ThreadCache_& cache = Cache_ ();
        Assert (cache.fHead == nullptr);
        if (cache.fState == ThreadCache_::eUnregistered) {
            Register_ (cache);
        }
        if (cache.fState == ThreadCache_::eDisabled) {
            return AllocateFromSharedList_ ();
        }
        // Refill with a batch from the shared list - or, if it has none, from a new chunk (made while holding no lock), giving
        // the shared list what the batch leaves of it.
        void*  batch{};
        void*  batchTail{};
        size_t got = 0;
        WithSharedList_ ([&] (void*& chain) {
            if (chain != nullptr) {
                batch = chain;
                got   = DetachBlocks_ (chain, kBlocksPerTransfer_, &batchTail);
            }
        });
        if (got == 0) {
            void* chunk = GetMem_Util_ ();
            void* rest  = chunk;
            batch       = chunk;
            got         = DetachBlocks_ (rest, kBlocksPerTransfer_, &batchTail);
            AssertNotNull (rest);
            GiveToSharedList_ (rest, reinterpret_cast<byte*> (chunk) + (ComputeChunks_ () - 1) * kBlockSize_);
        }
        Assert (got >= 1);
        void* result = batch;
        LinkUsable_ (result);
        cache.fHead = *static_cast<void**> (result);
        cache.fRoom = kMaxCachedBlocks_ - (got - 1);
        BlockHandedOut_ (&sHeadLink_, result, SIZE);
        return result;
    }
    template <size_t SIZE>
    dont_inline void Private_::BlockAllocationPool_<SIZE>::DeallocateSlow_ (void* p) noexcept
    {
        ThreadCache_& cache = Cache_ ();
        if (cache.fState == ThreadCache_::eUnregistered) {
            Register_ (cache);
        }
        if (cache.fState == ThreadCache_::eDisabled) {
            DeallocateToSharedList_ (p);
            return;
        }
        if (cache.fRoom == 0) {
            // full: give the shared list the newest kBlocksPerTransfer_ blocks
            void*  rest = cache.fHead;
            void*  tail{};
            size_t n = DetachBlocks_ (rest, kBlocksPerTransfer_, &tail);
            GiveToSharedList_ (cache.fHead, tail);
            cache.fHead = rest;
            cache.fRoom += n;
        }
        *static_cast<void**> (p) = cache.fHead;
        BlockFreed_ (&sHeadLink_, p, SIZE); // after its link is written
        cache.fHead = p;
        --cache.fRoom;
    }
#endif
    template <size_t SIZE>
    void Private_::BlockAllocationPool_<SIZE>::Compact ()
    {
#if qStroika_Foundation_Memory_BlockAllocator_UseLockFree_
        // cannot compact lock-free - no biggie
#else
#if qStroika_Foundation_Memory_BlockAllocator_UseThreadCache_
        FlushCache_ (Cache_ ()); // other threads' caches are theirs alone, so their blocks stay out of reach
#endif
        [[maybe_unused]] lock_guard critSec{Private_::GetLock_ ()};

        // step one: put all the links into a single, sorted vector
        const size_t kChunks = ComputeChunks_ ();
        Assert (kChunks >= 1);
        vector<void*> links;
        try {
            links.reserve (kChunks * 2);
            void* link = sHeadLink_;
            while (link != nullptr) {
                // probably should use Containers::ReserveSpeedTweekAddN - but want to avoid embrace of dependencies
                if (links.size () == links.capacity ()) {
                    links.reserve (links.size () * 2);
                }
                links.push_back (link);
                LinkUsable_ (link); // read here, and perhaps rewritten below - off limits again at the end
                link = *(void**)link;
            }
        }
        catch (...) {
            return;
        }

        sort (links.begin (), links.end ());

        // now look for unused memory blocks. Since the vector is sorted by pointer value, the first pointer encountered is potentially the start of a block.
        // Look at the next N vector elements, where N is the amount of elements that would have been alloced (the chunk size). If they are all there, then the
        // block is unused can can be freed. Otherwise do the same thing to the first element found outside of the block.
        size_t originalSize = links.size ();
        size_t index        = 0;
        while (index < links.size ()) {
            byte*  deleteCandidate = (byte*)links[index];
            bool   canDelete       = true;
            size_t i               = 1;
            for (; i < kChunks; ++i) {
                if ((index + i) >= links.size ())
                    break;
                byte* next = (byte*)links[index + i];
                byte* prev = (byte*)links[index + i - 1];
                if (canDelete and ((next - prev) != kBlockSize_)) {
                    canDelete = false; // don't break here, as have to find end up this block, which could be further on
                }
                if (static_cast<size_t> (abs (next - deleteCandidate) / kBlockSize_) >= kChunks) {
                    Assert (not canDelete);
                    break;
                }
            }
            if (canDelete) {
                links.erase (links.begin () + index, links.begin () + index + kChunks);
                if constexpr (qStroika_Foundation_Memory_BlockAllocator_UseMallocDirectly_) {
                    ::free ((void*)deleteCandidate);
                }
                else {
                    delete static_cast<byte*> ((void*)deleteCandidate);
                }
            }
            else {
                index += i;
            }
        }

        // finally, clean up the pool. The head link is probably wrong, and the elements are no longer linked up correctly
        sHeadLink_ = (links.size () == 0) ? nullptr : links[0];
        if (links.size () != originalSize and links.size () > 0) {
            // we delete some, which means that the next pointers are bad
            void** curLink = (void**)sHeadLink_;
            for (size_t i = 1; i < links.size (); ++i) {
                *curLink = links[i];
                curLink  = (void**)*curLink;
            }
            *curLink = nullptr;
        }
        for (void* block : links) {
            LinkOffLimits_ (block);
        }
#endif
    }
    template <size_t SIZE>
    constexpr size_t Private_::BlockAllocationPool_<SIZE>::ComputeChunks_ ()
    {
        /*
         * Picked particular kTargetMallocSize since with malloc overhead likely to turn out to be
         * a chunk which memory allocator can do a good job on.
         */
        constexpr size_t kTargetMallocSize_ = 16360; // 16384 = 16K - leave a few bytes sluff...

        return Math::AtLeast (static_cast<size_t> (kTargetMallocSize_ / kBlockSize_), static_cast<size_t> (10));
    }
    template <size_t SIZE>
#if qStroika_FeatureSupported_Valgrind
    // out of line, so valgrind's stacks name it: valgrind 3.22 names an LTO-inlined frame UnknownInlinedFun, and the
    // suppression of the pools' never-freed chunks (Tests/Valgrind-MemCheck-Common.supp) matches GetMem_Util_
    dont_inline void** Private_::BlockAllocationPool_<SIZE>::GetMem_Util_ ()
#else
    void** Private_::BlockAllocationPool_<SIZE>::GetMem_Util_ ()
#endif
    {
        Require (SIZE >= sizeof (void*));

        constexpr size_t kChunks = ComputeChunks_ ();
        Assert (kChunks >= 1);

        /*
         * Please note that the following line is NOT a memory leak. @see BlockAllocator<>
         */
        void** newLinks;
        if constexpr (kChunks * kBlockSize_ > static_cast<size_t> (numeric_limits<ptrdiff_t>::max ())) {
            // No object may be larger than PTRDIFF_MAX, so no allocation of this size can succeed: fail as an allocator
            // refusing it would. Stated here, the compiler is not left to find a constant size no allocation function
            // accepts (g++ warns, -Walloc-size-larger-than, where it sees one: a 32-bit target, a pool of huge blocks).
            Execution::Throw (bad_alloc{});
        }
        else if constexpr (qStroika_Foundation_Memory_BlockAllocator_UseMallocDirectly_) {
            newLinks = (void**)::malloc (kChunks * kBlockSize_);
            Execution::ThrowIfNull (newLinks);
        }
        else {
            newLinks = (void**)new char[kChunks * kBlockSize_];
        }
        AssertNotNull (newLinks);
        /*
         *  Create a 'linked list' of blocks - kBlockSize_ apart. The first element of each block is a pointer to the next
         *  block. The last block must be NULL-terminated.
         * 
         *      @todo MAYBE make this a member of the class, and use it elsewhere for the linked-list logic
         */
        {
            struct linkedListElt {
                linkedListElt* fNext;
            };
            auto nextLinkAlias = reinterpret_cast<linkedListElt*> (newLinks);
            // the first kChunk-1 links point to the next guy
            for (size_t i = 1; i < kChunks; ++i) {
                auto nextNextLink    = reinterpret_cast<linkedListElt*> (reinterpret_cast<byte*> (nextLinkAlias) + kBlockSize_);
                nextLinkAlias->fNext = nextNextLink;
                nextLinkAlias        = nextNextLink;
            }
            // The FINAL link must be NULL-terminated
            nextLinkAlias->fNext = nullptr;
        }
        ChunkAdded_ (&sHeadLink_, newLinks, kChunks * kBlockSize_);
        return newLinks;
    }

    /*
     ********************************************************************************
     ******************************** BlockAllocator<T> *****************************
     ********************************************************************************
     */

    template <typename T>
    template <typename U>
    constexpr BlockAllocator<T>::BlockAllocator (const BlockAllocator<U>&) noexcept
    {
    }
    template <typename T>
    [[nodiscard]] inline T* BlockAllocator<T>::allocate ([[maybe_unused]] size_t n)
    {
        using Private_::BlockAllocationPool_;
        Require (n == 1);
        T* result = reinterpret_cast<T*> (BlockAllocationPool_<AdjustSizeForPool_ ()>::Allocate (sizeof (T)));
        EnsureNotNull (result);
        Ensure (reinterpret_cast<ptrdiff_t> (result) % alignof (T) == 0); // see https://github.com/SophistSolutions/Stroika/issues/648 (STK-511) - assure aligned
        return result;
    }
    template <typename T>
    inline void BlockAllocator<T>::deallocate (T* p, [[maybe_unused]] size_t n) noexcept
    {
        Require (n == 1);
        using Private_::BlockAllocationPool_;
        if (p != nullptr) [[likely]] {
            BlockAllocationPool_<AdjustSizeForPool_ ()>::Deallocate (p);
        }
    }
    template <typename T>
    void BlockAllocator<T>::Compact ()
    {
        using Private_::BlockAllocationPool_;
        BlockAllocationPool_<AdjustSizeForPool_ ()>::Compact ();
    }
    template <typename T>
    constexpr size_t BlockAllocator<T>::AdjustSizeForPool_ ()
    {
        return Math::RoundUpTo (sizeof (T), sizeof (void*));
    }
    template <typename T>
    inline bool BlockAllocator<T>::operator== (const BlockAllocator& rhs) const
    {
        return true;
    }

}
