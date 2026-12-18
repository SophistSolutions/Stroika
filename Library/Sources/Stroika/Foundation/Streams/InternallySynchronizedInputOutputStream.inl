/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#include "Stroika/Foundation/Memory/BlockAllocated.h"

namespace Stroika::Foundation::Streams::InternallySynchronizedInputOutputStream {

    namespace Private_ {
        template <typename BASE_REP_TYPE, typename OPTIONS>
        struct Rep_ final : Memory::InheritAndUseBlockAllocationIfAppropriate<Rep_<BASE_REP_TYPE, OPTIONS>, BASE_REP_TYPE> {
            using inherited   = Memory::InheritAndUseBlockAllocationIfAppropriate<Rep_<BASE_REP_TYPE, OPTIONS>, BASE_REP_TYPE>;
            using ElementType = typename BASE_REP_TYPE::ElementType;
            template <typename... ARGS>
            Rep_ (OPTIONS o, ARGS&&... args)
                : inherited{forward<ARGS> (args)...}
                , fOptions_{o}
            {
            }
            Rep_ (const Rep_&) = delete;
            virtual bool IsSeekable () const override
            {
                [[maybe_unused]] BothSidesLock_ critSec = LockBothSides_ ();
                return BASE_REP_TYPE::IsSeekable ();
            }
            virtual void CloseRead () override
            {
                [[maybe_unused]] BothSidesLock_ critSec = LockBothSides_ ();
                BASE_REP_TYPE::CloseRead ();
            }
            virtual bool IsOpenRead () const override
            {
                [[maybe_unused]] lock_guard critSec{fReadSideCriticalSection_};
                return BASE_REP_TYPE::IsOpenRead ();
            }
            virtual SeekOffsetType GetReadOffset () const override
            {
                [[maybe_unused]] lock_guard critSec{fReadSideCriticalSection_};
                Require (IsOpenRead ());
                return BASE_REP_TYPE::GetReadOffset ();
            }
            virtual Common::StdCompat::expected<SeekOffsetType, EWouldBlock> SeekRead (Whence whence, SignedSeekOffsetType offset,
                                                                                       NoDataAvailableHandling blockFlag) override
            {
                [[maybe_unused]] lock_guard critSec{fReadSideCriticalSection_};
                Require (IsOpenRead ());
                return BASE_REP_TYPE::SeekRead (whence, offset, blockFlag);
            }
            virtual optional<size_t> AvailableToRead () override
            {
                [[maybe_unused]] lock_guard critSec{fReadSideCriticalSection_};
                Require (IsOpenRead ());
                return BASE_REP_TYPE::AvailableToRead ();
            }
            virtual optional<SeekOffsetType> RemainingLength () override
            {
                [[maybe_unused]] lock_guard critSec{fReadSideCriticalSection_};
                Require (IsOpenRead ());
                return BASE_REP_TYPE::RemainingLength ();
            }
            virtual Common::StdCompat::expected<span<ElementType>, EWouldBlock> Read (span<ElementType> intoBuffer, NoDataAvailableHandling blockFlag) override
            {
                [[maybe_unused]] lock_guard critSec{fReadSideCriticalSection_};
                Require (IsOpenRead ());
                return BASE_REP_TYPE::Read (intoBuffer, blockFlag);
            }
            virtual void CloseWrite () override
            {
                [[maybe_unused]] BothSidesLock_ critSec = LockBothSides_ ();
                BASE_REP_TYPE::CloseWrite ();
            }
            virtual bool IsOpenWrite () const override
            {
                [[maybe_unused]] lock_guard critSec{WriteSideMutex_ ()};
                return BASE_REP_TYPE::IsOpenWrite ();
            }
            virtual SeekOffsetType GetWriteOffset () const override
            {
                [[maybe_unused]] lock_guard critSec{WriteSideMutex_ ()};
                Require (IsOpenWrite ());
                return BASE_REP_TYPE::GetWriteOffset ();
            }
            virtual SeekOffsetType SeekWrite (Whence whence, SignedSeekOffsetType offset) override
            {
                [[maybe_unused]] lock_guard critSec{WriteSideMutex_ ()};
                Require (IsOpenWrite ());
                return BASE_REP_TYPE::SeekWrite (whence, offset);
            }
            virtual void Write (span<const ElementType> elts) override
            {
                [[maybe_unused]] lock_guard critSec{WriteSideMutex_ ()};
                Require (IsOpenWrite ());
                BASE_REP_TYPE::Write (elts);
            }
            virtual void Flush () override
            {
                [[maybe_unused]] lock_guard critSec{WriteSideMutex_ ()};
                Require (IsOpenWrite ());
                BASE_REP_TYPE::Flush ();
            }

        private:
            using MutexType_ = typename OPTIONS::MutexType;

            // The lock for a call about the whole stream: (full duplex) both sides' mutexes, else the one
            using BothSidesLock_ = conditional_t<OPTIONS::kFullDuplex, scoped_lock<MutexType_, MutexType_>, lock_guard<MutexType_>>;
            BothSidesLock_ LockBothSides_ () const
            {
                if constexpr (OPTIONS::kFullDuplex) {
                    return BothSidesLock_{fReadSideCriticalSection_, fWriteSideCriticalSection_};
                }
                else {
                    return BothSidesLock_{fReadSideCriticalSection_};
                }
            }
            // The mutex for a write-side call: (full duplex) the write side's own, else the read side's, which every call then locks
            MutexType_& WriteSideMutex_ () const
            {
                if constexpr (OPTIONS::kFullDuplex) {
                    return fWriteSideCriticalSection_;
                }
                else {
                    return fReadSideCriticalSection_;
                }
            }

        private:
#if qCompilerAndStdLib_NO_UNIQUE_ADDR_REALLYREALLY_Buggy
            // last: the two members that can be empty - fWriteSideCriticalSection_ (empty unless full duplex), then fOptions_
            // (types and constants only), which is empty in either case
            mutable MutexType_ fReadSideCriticalSection_; // full duplex: the read side's; otherwise every call's
            Stroika_ATTRIBUTE_NO_UNIQUE_ADDRESS mutable conditional_t<OPTIONS::kFullDuplex, MutexType_, monostate> fWriteSideCriticalSection_; // full duplex: the write side's
            Stroika_ATTRIBUTE_NO_UNIQUE_ADDRESS OPTIONS fOptions_;
#else
            Stroika_ATTRIBUTE_NO_UNIQUE_ADDRESS OPTIONS fOptions_;
            mutable MutexType_                          fReadSideCriticalSection_; // full duplex: the read side's; otherwise every call's
            Stroika_ATTRIBUTE_NO_UNIQUE_ADDRESS mutable conditional_t<OPTIONS::kFullDuplex, MutexType_, monostate> fWriteSideCriticalSection_; // full duplex: the write side's
#endif
        };
        template <typename ELEMENT_TYPE, typename OPTIONS>
        struct Rep2_ : InputOutputStream::IRep<ELEMENT_TYPE> {
            using ElementType = ELEMENT_TYPE;
            Rep2_ ([[maybe_unused]] const OPTIONS& o, const InputOutputStream::Ptr<ELEMENT_TYPE>& stream2Wrap)
                : fStream2Wrap{stream2Wrap}
            {
            }
            virtual bool IsSeekable () const override
            {
                [[maybe_unused]] lock_guard critSec{fCriticalSection_};
                return fStream2Wrap.IsSeekable ();
            }
            virtual void CloseRead () override
            {
                [[maybe_unused]] lock_guard critSec{fCriticalSection_};
                if (IsOpenRead ()) {
                    fStream2Wrap.CloseRead ();
                }
                Ensure (not IsOpenRead ());
            }
            virtual bool IsOpenRead () const override
            {
                [[maybe_unused]] lock_guard critSec{fCriticalSection_};
                return fStream2Wrap.IsOpenRead ();
            }
            virtual SeekOffsetType GetReadOffset () const override
            {
                [[maybe_unused]] lock_guard critSec{fCriticalSection_};
                Require (IsOpenRead ());
                return fStream2Wrap.GetReadOffset ();
            }
            virtual Common::StdCompat::expected<SeekOffsetType, EWouldBlock> SeekRead (Whence whence, SignedSeekOffsetType offset,
                                                                                       NoDataAvailableHandling blockFlag) override
            {
                [[maybe_unused]] lock_guard critSec{fCriticalSection_};
                Require (IsOpenRead ());
                if (blockFlag == NoDataAvailableHandling::eDontBlock) {
                    return fStream2Wrap.SeekNonBlocking (whence, offset);
                }
                return fStream2Wrap.SeekRead (whence, offset);
            }
            virtual optional<size_t> AvailableToRead () override
            {
                [[maybe_unused]] lock_guard critSec{fCriticalSection_};
                Require (IsOpenRead ());
                return fStream2Wrap.AvailableToRead ();
            }
            virtual optional<SeekOffsetType> RemainingLength () override
            {
                [[maybe_unused]] lock_guard critSec{fCriticalSection_};
                Require (IsOpenRead ());
                return fStream2Wrap.RemainingLength ();
            }
            virtual Common::StdCompat::expected<span<ElementType>, EWouldBlock> Read (span<ElementType> intoBuffer, NoDataAvailableHandling blockFlag) override
            {
                [[maybe_unused]] lock_guard critSec{fCriticalSection_};
                Require (IsOpenRead ());
                return fStream2Wrap.Read (intoBuffer, blockFlag);
            }

        private:
            InputOutputStream::Ptr<ELEMENT_TYPE> fStream2Wrap;
            mutable typename OPTIONS::MutexType  fCriticalSection_;
        };
    }

    /*
     ********************************************************************************
     ******** InternallySynchronizedInputOutputStream<BASE_REP_TYPE>::New ***********
     ********************************************************************************
     */

    template <typename BASE_REP_TYPE, typename OPTIONS, typename... ARGS>
    inline shared_ptr<BASE_REP_TYPE> NewRep (const OPTIONS& o, ARGS&&... args)
    {
        return Memory::MakeSharedPtr<Private_::Rep_<BASE_REP_TYPE, OPTIONS>> (o, forward<ARGS> (args)...);
    }
    template <typename BASE_REP_TYPE, typename OPTIONS, typename... ARGS>
    inline auto New (const OPTIONS& o, ARGS&&... args) -> Ptr<typename BASE_REP_TYPE::ElementType>
    {
        return Ptr<typename BASE_REP_TYPE::ElementType>{NewRep<BASE_REP_TYPE, OPTIONS> (o, forward<ARGS> (args)...)};
    }
    template <typename ELEMENT_TYPE, typename OPTIONS>
    inline Ptr<ELEMENT_TYPE> New (const OPTIONS& o, const InputOutputStream::Ptr<ELEMENT_TYPE>& stream2Wrap)
    {
        return Ptr<ELEMENT_TYPE>{Memory::MakeSharedPtr<Private_::Rep2_<ELEMENT_TYPE, OPTIONS>> (o, stream2Wrap)};
    }

}
