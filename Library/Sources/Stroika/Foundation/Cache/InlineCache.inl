/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#include <memory>
#include <new>
#include <utility>

namespace Stroika::Foundation::Cache {

    /*
     ********************************************************************************
     ****************************** Cache::InlineCache ******************************
     ********************************************************************************
     */

    template <typename ELEMENT, size_t N>
        requires (N >= 1 and destructible<ELEMENT> and is_nothrow_move_constructible_v<ELEMENT>)
    inline ELEMENT* InlineCache<ELEMENT, N>::Slot_ (size_t i)
    {
        Require (i < N);
        return launder (reinterpret_cast<ELEMENT*> (fStorage_) + i);
    }
    template <typename ELEMENT, size_t N>
        requires (N >= 1 and destructible<ELEMENT> and is_nothrow_move_constructible_v<ELEMENT>)
    inline const ELEMENT* InlineCache<ELEMENT, N>::Slot_ (size_t i) const
    {
        Require (i < N);
        return launder (reinterpret_cast<const ELEMENT*> (fStorage_) + i);
    }
    template <typename ELEMENT, size_t N>
        requires (N >= 1 and destructible<ELEMENT> and is_nothrow_move_constructible_v<ELEMENT>)
    bool InlineCache<ELEMENT, N>::Register_ ()
    {
        fCleanup_.fCache = this;
        fCleanup_.fClear = [] (void* cache) noexcept { static_cast<InlineCache*> (cache)->clear (); };
        if (Private_::RegisterForThreadExit_ (&fCleanup_)) {
            return true;
        }
        fCleanup_.fCache = nullptr;
        return false;
    }
    template <typename ELEMENT, size_t N>
        requires (N >= 1 and destructible<ELEMENT> and is_nothrow_move_constructible_v<ELEMENT>)
    template <predicate<const ELEMENT&> TEST>
    inline const ELEMENT* InlineCache<ELEMENT, N>::Lookup (TEST&& test) const
    {
        for (size_t i = 0; i < fSize_; ++i) {
            if (test (*Slot_ (i))) {
                return Slot_ (i);
            }
        }
        return nullptr;
    }
    template <typename ELEMENT, size_t N>
        requires (N >= 1 and destructible<ELEMENT> and is_nothrow_move_constructible_v<ELEMENT>)
    template <predicate<const ELEMENT&> TEST>
    inline ELEMENT* InlineCache<ELEMENT, N>::Lookup (TEST&& test)
    {
        return const_cast<ELEMENT*> (as_const (*this).Lookup (forward<TEST> (test)));
    }
    template <typename ELEMENT, size_t N>
        requires (N >= 1 and destructible<ELEMENT> and is_nothrow_move_constructible_v<ELEMENT>)
    void InlineCache<ELEMENT, N>::Add (ELEMENT element)
    {
        if constexpr (not is_trivially_destructible_v<ELEMENT>) {
            // a cache not on its thread's cleanup list: not yet - or no longer, the thread exiting, when an element is dropped
            if (fCleanup_.fCache == nullptr and not Register_ ()) [[unlikely]] {
                return;
            }
        }
        ELEMENT* slot = Slot_ (fNext_);
        if (fSize_ < N) {
            ::new (slot) ELEMENT (std::move (element));
            ++fSize_;
        }
        else {
            // The replaced element is destroyed last, with the slot already holding the new one, should its destructor look here
            [[maybe_unused]] ELEMENT replaced (std::move (*slot));
            destroy_at (slot);
            ::new (slot) ELEMENT (std::move (element));
        }
        fNext_ = (fNext_ + 1) % N;
    }
    template <typename ELEMENT, size_t N>
        requires (N >= 1 and destructible<ELEMENT> and is_nothrow_move_constructible_v<ELEMENT>)
    template <predicate<const ELEMENT&> TEST, invocable COMPUTE, invocable<const ELEMENT&> PROJECT>
        requires (same_as<remove_cvref_t<invoke_result_t<COMPUTE>>, ELEMENT> and not is_reference_v<invoke_result_t<PROJECT, const ELEMENT&>>)
    inline auto InlineCache<ELEMENT, N>::LookupValue (TEST&& test, COMPUTE&& compute, PROJECT&& project) -> invoke_result_t<PROJECT, const ELEMENT&>
    {
        if (const ELEMENT* e = Lookup (forward<TEST> (test))) {
            return forward<PROJECT> (project) (*e);
        }
        ELEMENT computed = forward<COMPUTE> (compute) ();
        auto    result   = project (computed);
        Add (std::move (computed));
        return result;
    }
    template <typename ELEMENT, size_t N>
        requires (N >= 1 and destructible<ELEMENT> and is_nothrow_move_constructible_v<ELEMENT>)
    void InlineCache<ELEMENT, N>::clear ()
    {
        // size first: a destructor that looks here finds it empty
        size_t n = fSize_;
        fSize_   = 0;
        fNext_   = 0;
        if constexpr (not is_trivially_destructible_v<ELEMENT>) {
            for (size_t i = 0; i < n; ++i) {
                destroy_at (Slot_ (i));
            }
        }
    }

}
