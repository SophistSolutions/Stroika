/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#ifndef _Stroika_Foundation_Cache_InlineCache_h_
#define _Stroika_Foundation_Cache_InlineCache_h_ 1

#include "Stroika/Foundation/StroikaPreComp.h"

#include <concepts>
#include <cstddef>
#include <type_traits>

#include "Stroika/Foundation/Common/Common.h"
#include "Stroika/Foundation/Debug/Assertions.h"

/**
 *  \note Code-Status:    <a href="Code-Status.md#Alpha">Alpha</a>
 */

namespace Stroika::Foundation::Cache {

    namespace Private_ {
        /*
         *  A cache whose elements need destroying (InlineCache) hangs one of these on its thread's cleanup list, which clears the
         *  cache as the thread exits. Trivially destructible.
         */
        struct InlineCacheCleanupNode_ {
            using ClearFunction = void (*) (void*) noexcept;
            ClearFunction            fClear{};
            void*                    fCache{}; // nullptr: not on this thread's list
            InlineCacheCleanupNode_* fNext{};
        };
        /*
         *  Puts node (and its fClear and fCache, set) on the calling thread's cleanup list - run, in InlineCache.cpp, as the
         *  thread exits (on the main thread, before static destructors). False, and does nothing, once that has begun: then a
         *  cache must hold no element. Not in this header, so no thread_local with a destructor is declared here
         *  (@see qCompilerAndStdLib_thread_local_static_inline_twice_Buggy).
         */
        bool RegisterForThreadExit_ (InlineCacheCleanupNode_* node);
    }

    /**
     *  \brief A few recently added elements, held inline (no allocation), found by a test - for a thread to keep what it computed last
     *
     *  Which cache suits which use, side by side: the Cache folder's <a href="ReadMe.md">ReadMe.md</a>. Many elements, or lookup by
     *  key: LRUCache (or TimedCache, where elements expire).
     *
     *  The cache is the N most recently Add ()ed ELEMENTs: Add () replaces the oldest, and a lookup does not change which that is.
     *  A lookup takes a test of an element, not only an exact key - e.g. "this moment is in it", for an element that is a span of time.
     *
     *  It is meant to be a `thread_local constinit` variable (no locking, no allocation, no guard on access) serving a function that
     *  is called often, with a few distinct inputs in a row:
     *      \code
     *          struct LocaleEntry_ {
     *              locale                      fLocale;
     *              shared_ptr<const Converter> fConverter;
     *          };
     *          thread_local constinit Cache::InlineCache<LocaleEntry_, 1> tLastConverter_;
     *
     *          shared_ptr<const Converter> GetConverter_ (const locale& l)
     *          {
     *              return tLastConverter_.LookupValue (
     *                  [&] (const LocaleEntry_& e) { return e.fLocale == l; },    // test
     *                  [&] () { return LocaleEntry_{l, MakeConverter_ (l)}; },    // compute, on a miss
     *                  [] (const LocaleEntry_& e) { return e.fConverter; });      // project: what the caller wants of the element
     *          }
     *      \endcode
     *
     *  The InlineCache itself is trivially destructible - never destroyed, so a thread (or the main thread, running static
     *  destructors) can still use it while its other thread_locals are destroyed. An ELEMENT that needs destroying is destroyed at
     *  its thread's exit, by a per-thread list of the caches that hold one (an ELEMENT that is trivially destructible costs nothing
     *  there). From then on the cache is empty and stays so: LookupValue () computes, without caching, and Add () drops its element.
     *
     *  \note   Use it from one thread only - a thread_local, or a static that only the main thread uses: the thread-exit cleanup
     *          above runs on the thread that first Add ()ed an element needing destroying, with no lock, so even a cache synchronized
     *          by its callers could be cleared while another thread uses it. And an InlineCache holding such an element must outlive
     *          that thread - never an automatic variable, or a member of an object that may be destroyed first.
     *
     *  \note   An ELEMENT's destructor must not use the cache holding it.
     */
    template <typename ELEMENT, size_t N>
        requires (N >= 1 and destructible<ELEMENT> and is_nothrow_move_constructible_v<ELEMENT>)
    class InlineCache {
    public:
        /**
         *  Constant-initializable, so a thread_local one can be `constinit`.
         */
        constexpr InlineCache () noexcept = default;
        InlineCache (const InlineCache&)  = delete;

    public:
        InlineCache& operator= (const InlineCache&) = delete;

    public:
        /**
         *  The first element (of the cache's elements in no particular order) for which test (element) is true, or nullptr.
         *
         *  The pointer is good until the next Add () or clear () on this cache, or the thread's exit - so not across a call that may
         *  use this cache (e.g. a LookupValue ()'s compute). LookupValue () is the safe way to take what is wanted from an element.
         */
        template <predicate<const ELEMENT&> TEST>
        nonvirtual const ELEMENT* Lookup (TEST&& test) const;
        template <predicate<const ELEMENT&> TEST>
        nonvirtual ELEMENT* Lookup (TEST&& test); ///< \brief as above, to change the element found

    public:
        /**
         *  Adds element, replacing the oldest if there are already N. After the thread's exit, does nothing.
         */
        nonvirtual void Add (ELEMENT element);

    public:
        /**
         *  Finds an element for which test (element) is true and returns project (element), else makes one with compute (),
         *  Add ()s it and returns project of that. In either case, the result of project () is returned by value: project takes
         *  from the element what the caller wants (a copy), at once - and must not use the cache, which compute () may.
         *
         *  After the thread's exit nothing is cached: each call returns project (compute ()).
         *
         *  \note An exception from compute () propagates, and nothing is cached.
         */
        template <predicate<const ELEMENT&> TEST, invocable COMPUTE, invocable<const ELEMENT&> PROJECT>
            requires (same_as<remove_cvref_t<invoke_result_t<COMPUTE>>, ELEMENT> and not is_reference_v<invoke_result_t<PROJECT, const ELEMENT&>>)
        nonvirtual auto LookupValue (TEST&& test, COMPUTE&& compute, PROJECT&& project) -> invoke_result_t<PROJECT, const ELEMENT&>;

    public:
        /**
         *  Removes all the elements.
         */
        nonvirtual void clear ();

    private:
        nonvirtual ELEMENT*       Slot_ (size_t i);
        nonvirtual const ELEMENT* Slot_ (size_t i) const;
        nonvirtual bool           Register_ ();

    private:
        alignas (ELEMENT) byte fStorage_[N * sizeof (ELEMENT)]{}; // fSize_ elements, constructed in place
        size_t                            fSize_{};
        size_t                            fNext_{}; // the slot to fill - or replace, once all N are full - next
        Private_::InlineCacheCleanupNode_ fCleanup_{};
    };

}

/*
 ********************************************************************************
 ***************************** Implementation Details ***************************
 ********************************************************************************
 */
#include "InlineCache.inl"

#endif /*_Stroika_Foundation_Cache_InlineCache_h_*/
