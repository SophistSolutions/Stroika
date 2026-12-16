/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#ifndef _Stroika_Foundation_Memory_BlockAllocator_h_
#define _Stroika_Foundation_Memory_BlockAllocator_h_ 1

#include "Stroika/Foundation/StroikaPreComp.h"

#include <cstddef>

#include "Stroika/Foundation/Common/Common.h"
#include "Stroika/Foundation/Debug/Assertions.h"

/**
 *  \file
 *
 *  \note Code-Status:  <a href="Code-Status.md#Beta">Beta</a>
 *
 *
 *  @todo   Consider doing GetMem_Util_ code outside of the context of the lock-guard, and if
 *          we get multiple results, just patch them into the linked list. That way in case of
 *          multithreading (when we're paging in free pool) - we'll do less busy waiting. But, this would
 *          be at the cost of possibly allocating too many blocks when two threads both run out of memory
 *          in the same pool at the same time - though that could be undone).
 *
 *  @todo   Compact() method could be smart enough to move items in free pool that are from
 *          mostly used up pools to the head of the free list, and move mostly unused blocks
 *          to the end of the free pool, which over time should probably tend to defragment
 *          the pools.
 *
 *  @todo   BlockAllocator<T> could hugely benefit from some optimistic locking
 *          strategy - like in http://www.open-std.org/jtc1/sc22/wg21/docs/papers/2012/n3341.pdf
 *
 *          Make sure when we experiment with that - we include it here as one of our first
 *          optimization points!
 *
 *          There is now a C++ semi-standard for this, and working implementations (I haven't tried). But my current
 *          lock-free approach maybe better.
 *
 *  @todo   Maybe use TRAITS on BlockAllocator to define some stuff
 *          about strategies (options) - like how to share pools?
 *
 *  @todo   BlockAllocator<>::Compact ()
 *              o   not sure this is useful, or worth the effort, but since
 *                  Sterl wrote it - leave it in for a while - til I get clearer experience.
 *
 *              o   BlockAllocationPool_<SIZE>::Compact () algorithm uses vector, which could fail if
 *                  we are so fragmented we cannot allocate the large contiguous block needed for the vector<>.
 *                  Catch-22. Maybe find a less costly strategy?
 *
 *              o   I make have broken something in Compact() routine when I transcribed it from Sterl's code.
 *                  never tested (by me).
 */

namespace Stroika::Foundation::Memory {

    /**
     *  Low-level tool to allocate and free memory from a fixed size/element pool. Very high performance since
     *  no searching or coalescing ever needed, but at the cost of creating some amount of fragmentation.
     *
     *  \note   \em Thread-Safety   <a href="Thread-Safety.md#Internally-Synchronized-Thread-Safety">Internally-Synchronized-Thread-Safety</a>
     *
     *  Each thread keeps a small cache of free blocks of each size, and moves blocks to and from the free list shared by all threads a
     *  batch at a time: threads allocating and freeing blocks of one size seldom wait for each other.
     *  A block may be freed by a different thread than allocated it.
     *
     *  This API operates at the level of malloc/free - just allocating fixed sized blocks and freeing them.
     *
     *  For easier use, probably the best approach is to @see UseBlockAllocationIfAppropriate (this class ignores qStroika_Foundation_Memory_PreferBlockAllocation)
     *
     *  \note   Built with the address sanitizer, a freed block stays poisoned until it is allocated again, so ASan reports a use
     *          after free, or a double free, of a block-allocated object - as "use-after-poison", without its allocating and
     *          freeing stacks. Configured --valgrind enable, and run under valgrind's memcheck, each block is an allocation of its
     *          own: memcheck reports a use after free or a double free (the address described as inside its pool's chunk), a
     *          read of a block before it is written, and a leak of the object, with where it was allocated. A pool's chunks are
     *          never freed, which Tests/Valgrind-MemCheck-Common.supp tells memcheck. With either tool, one freed block is the
     *          next one of its size allocated, so a use after that is not reported.
     *
     *  \note   Design Note: alignas / alignment of allocated values
     *          https://github.com/SophistSolutions/Stroika/issues/648 (STK-511)
     *          We use sizeof(). We always allocate large blocks which (I think are always) aligned to the largest
     *          alignment required by the system, and we that as an array.
     *
     *          But I think since sizeof(T) is the offset from one element of an array[T] - our allocations will always be aligned
     *          if the first big block is aligned.
     *
     *          To double/triple check, we have an Ensure in BlockAllocator<T>::Allocate () to assure aligned allocations
     *
     *  \note
     *       Assuming the compiler is able to inline the mapping from type T, to which sized pool, there is really no cost in adding more. The reason
     *       to have different type T objects share the same BlockAllocationPool_ is to reduce fragmentation.
     *
     *  \note
     *      To make BlockAllocator more of a plug-replacement for the std-c++ free-pool allocator, neither Allocate nor Deallocate () are cancellation
     *      points.
     *
     *      Making them cancellation points led to too many subtle bugs were very rarely we would have 'terminate' called due to a memory allocation
     *      from a no-except method.
     * 
     *  \note
     *      As of this release (v2.1b14) - we don't support use of BlockAllocator for arrays. We've never needed it
     *      or used it and it seems more likely a bug than a feature. And its easily worked around by wrapping
     *      your array in a struct. And it would have a slight performance overhead/cost. MAYBE revisit
     *      in the future.
     *
     *  But also see:
     *      @see https://en.cppreference.com/w/cpp/named_req/Allocator
     *      @see ManuallyBlockAllocated
     *      @see UseBlockAllocationIfAppropriate
     */
    template <typename T>
    class BlockAllocator {
    public:
        using value_type = T;

    public:
        /**
         */
        constexpr BlockAllocator () = default;
        template <typename U>
        constexpr BlockAllocator (const BlockAllocator<U>&) noexcept;

    public:
        /**
         *  \pre (n == 1)
         *
         *  \note - though this can throw due to memory exhaustion, it will not throw Thread::InterruptionException - it is not a cancellation point.
         */
        nonvirtual [[nodiscard]] T* allocate (std::size_t n);

    public:
        /**
         *  \pre (p allocated by BlockAllocator<T>::Allocate ());
         *  \pre (n == 1)
         *  p can be nullptr
         */
        nonvirtual void deallocate (T* p, std::size_t n) noexcept;

    public:
        /**
          * Return to the free store all deallocated blocks which can be returned.
          *
          * This takes O (N), where N is the total number of extant operator new allocations for this size.
          *
          * It also currently uses a large block of contiguous memory, which could fail.
          *
          * But it might sometimes return memory from a particular data structure (fixed element size pool) to
          * the general free store.
          *
          * Also - beware - this locks out other threads (from allocation/deallocation) during execution (which can take a while).
          *
          * Best effort: each thread keeps a small cache of free blocks of each size.
          * This first returns the calling thread's cache of this size to the shared free list, but cannot reach another thread's: a
          * block in one is not returned (until its thread ends, or next frees enough blocks of this size), and keeps its chunk.
          *
          * \note Similar to shrink_to_fit
          */
        static void Compact ();

    public:
        /**
         */
        nonvirtual bool operator== (const BlockAllocator& rhs) const;

    private:
        // ensure return value is >= sizeof (T), and has legit alignment for T
        static constexpr size_t AdjustSizeForPool_ ();
    };

}

/*
 ********************************************************************************
 ***************************** Implementation Details ***************************
 ********************************************************************************
 */
#include "BlockAllocator.inl"

#endif /*_Stroika_Foundation_Memory_BlockAllocator_h_*/
