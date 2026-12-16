/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#include "Stroika/Foundation/Containers/Support/ReserveTweaks.h"
#include "Stroika/Foundation/Debug/Cast.h"
#include "Stroika/Foundation/Execution/NullLock.h"
#include "Stroika/Foundation/Execution/Synchronized.h"
#include "Stroika/Foundation/Execution/Thread.h"
#include "Stroika/Foundation/Memory/BlockAllocated.h"

namespace Stroika::Foundation::Streams::SharedMemoryStream {

    namespace Private_ {
        template <typename ELEMENT_TYPE>
        class IRep_ : public InputOutputStream::IRep<ELEMENT_TYPE> {
        public:
            virtual Options              GetOptions () const = 0;
            virtual vector<ELEMENT_TYPE> AsVector () const   = 0;
            virtual string               AsString () const   = 0;
        };

        /*
         *  What holds a rep's STATE: internally synchronized, a Synchronized whose WriteLock a Read waits on - without the lock -
         *  till a Write or CloseWrite (whose lock's end wakes it) makes data available; else one that locks nothing.
         */
        template <typename STATE, bool INTERNALLY_SYNCHRONIZED>
        using SynchronizedOf_ = conditional_t<INTERNALLY_SYNCHRONIZED, Execution::WaitableSynchronized<STATE>,
                                              Execution::Synchronized<STATE, Execution::SynchronizedSupport::DefaultTraits<Execution::NullLock>>>;

        // what a Read waits for: data to read, or the end of the input
        template <typename STATE>
        inline bool DataOrEnd_ (const STATE& s)
        {
            return s.fReadCursor != s.fData.cend () or s.fClosedForWrites;
        }

        /*
         *  Holding a Read's lock: true once there is data to read, or the end of the input - waiting for that, if blockFlag says
         *  to; false if neither, and not to wait. Only an internally synchronized stream can wait: no other thread writes one
         *  that is not.
         */
        template <bool INTERNALLY_SYNCHRONIZED, typename WRITE_LOCK>
        bool ReadyToRead_ (WRITE_LOCK& state, NoDataAvailableHandling blockFlag)
        {
            if (DataOrEnd_ (state.cref ())) {
                return true;
            }
            if (blockFlag == eDontBlock) {
                return false;
            }
            if constexpr (INTERNALLY_SYNCHRONIZED) {
                state.Wait ([] (const auto& s) { return DataOrEnd_ (s); });
            }
            else {
                RequireNotReached (); // would wait forever: nothing else writes this stream
            }
            return true;
        }

        template <typename ELEMENT_TYPE, bool INTERNALLY_SYNCHRONIZED>
        class SeekableRep_ : public IRep_<ELEMENT_TYPE> {
        public:
            using ElementType = ELEMENT_TYPE;

        public:
            SeekableRep_ ()                                          = default;
            SeekableRep_ (const SeekableRep_&)                       = delete;
            ~SeekableRep_ ()                                         = default;
            nonvirtual SeekableRep_& operator= (const SeekableRep_&) = delete;

            // InputOutputStream::IRep<ELEMENT_TYPE> overrides
            virtual bool IsSeekable () const override
            {
                return true;
            }
            virtual void CloseWrite () override
            {
                fState_.rwget ()->fClosedForWrites = true; // the lock's end wakes a waiting Read, to see the end
                Ensure (not IsOpenWrite ());
            }
            virtual bool IsOpenWrite () const override
            {
                return not fState_.cget ()->fClosedForWrites;
            }
            virtual void CloseRead () override
            {
                fIsOpenForRead_ = false;
                Ensure (not IsOpenRead ());
            }
            virtual bool IsOpenRead () const override
            {
                return fIsOpenForRead_;
            }
            virtual optional<size_t> AvailableToRead () override
            {
                Require (IsOpenRead ());
                typename SynchronizedState_::ReadLock state{fState_};
                const State_&                         s                = state.cref ();
                size_t                                nDefinitelyAvail = distance (s.fReadCursor, s.fData.cend ());
                if (nDefinitelyAvail > 0) {
                    return nDefinitelyAvail;
                }
                else if (s.fClosedForWrites) {
                    return 0;
                }
                else {
                    return nullopt; // if nothing available, but not closed for write, no idea if more to come
                }
            }
            virtual optional<SeekOffsetType> RemainingLength () override
            {
                Require (IsOpenRead ());
                return nullopt; // pretty easy but @todo
            }
            virtual Common::StdCompat::expected<span<ELEMENT_TYPE>, EWouldBlock> Read (span<ELEMENT_TYPE> intoBuffer, NoDataAvailableHandling blockFlag) override
            {
                Require (not intoBuffer.empty ());
                Require (IsOpenRead ());
                Execution::Thread::CheckForInterruption (); // a cancellation point (@see InputStream::Ptr::Read) - even with data ready
                typename SynchronizedState_::WriteLock state{fState_};
                if (not ReadyToRead_<INTERNALLY_SYNCHRONIZED> (state, blockFlag)) {
                    return Common::StdCompat::unexpected<Streams::EWouldBlock>{Streams::EWouldBlock::kThe};
                }
                State_& s = state.rwref ();
                Assert ((s.fData.begin () <= s.fReadCursor) and (s.fReadCursor <= s.fData.end ()));
                size_t nCopied = min<size_t> (distance (s.fReadCursor, s.fData.cend ()), intoBuffer.size ());
                copy (s.fReadCursor, s.fReadCursor + nCopied, intoBuffer.data ());
                s.fReadCursor += nCopied;
                return intoBuffer.subspan (0, nCopied); // this can be empty on EOF
            }
            virtual void Write (span<const ELEMENT_TYPE> elts) override
            {
                Require (not elts.empty ());
                Require (IsOpenWrite ());
                typename SynchronizedState_::WriteLock state{fState_}; // the lock's end wakes a waiting Read
                State_&                                s            = state.rwref ();
                size_t                                 roomLeft     = distance (s.fWriteCursor, s.fData.end ());
                size_t                                 roomRequired = elts.size ();
                if (roomLeft < roomRequired) {
                    size_t       curReadOffset  = distance (s.fData.cbegin (), s.fReadCursor);
                    size_t       curWriteOffset = distance (s.fData.begin (), s.fWriteCursor);
                    const size_t kChunkSize_    = 128; // WAG: @todo tune number...
                    Containers::Support::ReserveTweaks::Reserve4AddN (s.fData, roomRequired - roomLeft, kChunkSize_);
                    s.fData.resize (curWriteOffset + roomRequired);
                    s.fReadCursor  = s.fData.begin () + curReadOffset;
                    s.fWriteCursor = s.fData.begin () + curWriteOffset;
                    Assert (s.fWriteCursor < s.fData.end ());
                }
                copy (elts.data (), elts.data () + roomRequired, s.fWriteCursor);
                s.fWriteCursor += roomRequired;
                Assert (s.fReadCursor <= s.fData.end ()); // the read cursor may be at the end: after reading everything, an overwrite of part of it
                Assert (s.fWriteCursor <= s.fData.end ());
            }
            virtual void Flush () override
            {
                // nothing todo - write 'writes thru'
            }
            virtual SeekOffsetType GetReadOffset () const override
            {
                Require (IsOpenRead ());
                typename SynchronizedState_::ReadLock state{fState_};
                return distance (state->fData.begin (), state->fReadCursor);
            }
            virtual Common::StdCompat::expected<SeekOffsetType, EWouldBlock> SeekRead (Whence whence, SignedSeekOffsetType offset,
                                                                                       [[maybe_unused]] NoDataAvailableHandling blockFlag) override
            {
                Require (IsOpenRead ());
                typename SynchronizedState_::WriteLock state{fState_}; // the lock's end wakes a waiting Read: data may be there now
                State_&                                s = state.rwref ();
                switch (whence) {
                    case eFromStart: {
                        if (offset < 0) [[unlikely]] {
                            Execution::Throw (kSeekException_);
                        }
                        SeekOffsetType uOffset = static_cast<SeekOffsetType> (offset);
                        if (uOffset > s.fData.size ()) [[unlikely]] {
                            Execution::Throw (kSeekException_);
                        }
                        s.fReadCursor = s.fData.begin () + static_cast<size_t> (uOffset);
                    } break;
                    case eFromCurrent: {
                        Streams::SeekOffsetType       curOffset = distance (s.fData.cbegin (), s.fReadCursor);
                        Streams::SignedSeekOffsetType newOffset = curOffset + offset;
                        if (newOffset < 0) [[unlikely]] {
                            Execution::Throw (kSeekException_);
                        }
                        SeekOffsetType uNewOffset = static_cast<SeekOffsetType> (newOffset);
                        if (uNewOffset > s.fData.size ()) [[unlikely]] {
                            Execution::Throw (kSeekException_);
                        }
                        s.fReadCursor = s.fData.begin () + static_cast<size_t> (uNewOffset);
                    } break;
                    case eFromEnd: {
                        Streams::SignedSeekOffsetType newOffset = s.fData.size () + offset;
                        if (newOffset < 0) [[unlikely]] {
                            Execution::Throw (kSeekException_);
                        }
                        SeekOffsetType uNewOffset = static_cast<SeekOffsetType> (newOffset);
                        if (uNewOffset > s.fData.size ()) [[unlikely]] {
                            Execution::Throw (kSeekException_);
                        }
                        s.fReadCursor = s.fData.begin () + static_cast<size_t> (uNewOffset);
                    } break;
                }
                Ensure ((s.fData.begin () <= s.fReadCursor) and (s.fReadCursor <= s.fData.end ()));
                return distance (s.fData.cbegin (), s.fReadCursor);
            }
            virtual SeekOffsetType GetWriteOffset () const override
            {
                Require (IsOpenWrite ());
                typename SynchronizedState_::ReadLock state{fState_};
                return distance (state->fData.begin (), static_cast<typename vector<ElementType>::const_iterator> (state->fWriteCursor));
            }
            virtual SeekOffsetType SeekWrite (Whence whence, SignedSeekOffsetType offset) override
            {
                Require (IsOpenWrite ());
                typename SynchronizedState_::WriteLock state{fState_}; // the lock's end wakes a waiting Read: data may be there now
                State_&                                s = state.rwref ();
                switch (whence) {
                    case eFromStart: {
                        if (offset < 0) [[unlikely]] {
                            Execution::Throw (kSeekException_);
                        }
                        if (static_cast<SeekOffsetType> (offset) > s.fData.size ()) [[unlikely]] {
                            Execution::Throw (kSeekException_);
                        }
                        s.fWriteCursor = s.fData.begin () + static_cast<size_t> (offset);
                    } break;
                    case eFromCurrent: {
                        Streams::SeekOffsetType       curOffset = distance (s.fData.begin (), s.fWriteCursor);
                        Streams::SignedSeekOffsetType newOffset = curOffset + offset;
                        if (newOffset < 0) [[unlikely]] {
                            Execution::Throw (kSeekException_);
                        }
                        if (static_cast<size_t> (newOffset) > s.fData.size ()) [[unlikely]] {
                            Execution::Throw (kSeekException_);
                        }
                        s.fWriteCursor = s.fData.begin () + static_cast<size_t> (newOffset);
                    } break;
                    case eFromEnd: {
                        Streams::SignedSeekOffsetType newOffset = s.fData.size () + offset;
                        if (newOffset < 0) [[unlikely]] {
                            Execution::Throw (kSeekException_);
                        }
                        if (static_cast<size_t> (newOffset) > s.fData.size ()) [[unlikely]] {
                            Execution::Throw (kSeekException_);
                        }
                        s.fWriteCursor = s.fData.begin () + static_cast<size_t> (newOffset);
                    } break;
                }
                Ensure ((s.fData.begin () <= s.fWriteCursor) and (s.fWriteCursor <= s.fData.end ()));
                return distance (s.fData.begin (), s.fWriteCursor);
            }
            // Private_::IRep_ overrides
            virtual Options GetOptions () const override
            {
                return Options{.fInternallySynchronized = INTERNALLY_SYNCHRONIZED ? Execution::InternallySynchronized::eInternallySynchronized
                                                                                  : Execution::InternallySynchronized::eNotKnownInternallySynchronized,
                               .fSeekable = true};
            }
            virtual vector<ElementType> AsVector () const override
            {
                return fState_.cget ()->fData;
            }
            virtual string AsString () const override
            {
                typename SynchronizedState_::ReadLock state{fState_};
                return string{reinterpret_cast<const char*> (Containers::Start (state->fData)),
                              reinterpret_cast<const char*> (Containers::End (state->fData))};
            }

        private:
            struct State_ {
                vector<ElementType>                          fData; // before the cursors, which point into it
                typename vector<ElementType>::const_iterator fReadCursor{fData.begin ()};
                typename vector<ElementType>::iterator       fWriteCursor{fData.begin ()};
                bool                                         fClosedForWrites{false};

                State_ ()              = default;
                State_ (const State_&) = delete; // a copy's cursors would point into this one's fData
            };
            using SynchronizedState_ = SynchronizedOf_<State_, INTERNALLY_SYNCHRONIZED>;

        private:
            static inline const auto kSeekException_ = range_error{"seek"};
            bool                     fIsOpenForRead_{true};
            SynchronizedState_       fState_;
        };

        // @todo re-implement for  saving memory - since not seekable
        template <typename ELEMENT_TYPE, bool INTERNALLY_SYNCHRONIZED>
        class UnseekableRep_ : public IRep_<ELEMENT_TYPE> {
        public:
            using ElementType = ELEMENT_TYPE;

        public:
            UnseekableRep_ ()                                            = default;
            UnseekableRep_ (const UnseekableRep_&)                       = delete;
            ~UnseekableRep_ ()                                           = default;
            nonvirtual UnseekableRep_& operator= (const UnseekableRep_&) = delete;

            // InputOutputStream::IRep<ELEMENT_TYPE> overrides
            virtual bool IsSeekable () const override
            {
                return false;
            }
            virtual void CloseWrite () override
            {
                fState_.rwget ()->fClosedForWrites = true; // the lock's end wakes a waiting Read, to see the end
                Ensure (not IsOpenWrite ());
            }
            virtual bool IsOpenWrite () const override
            {
                return not fState_.cget ()->fClosedForWrites;
            }
            virtual void CloseRead () override
            {
                fIsOpenForRead_ = false;
                Ensure (not IsOpenRead ());
            }
            virtual bool IsOpenRead () const override
            {
                return fIsOpenForRead_;
            }
            virtual optional<size_t> AvailableToRead () override
            {
                Require (IsOpenRead ());
                typename SynchronizedState_::ReadLock state{fState_};
                const State_&                         s                = state.cref ();
                size_t                                nDefinitelyAvail = distance (s.fReadCursor, s.fData.cend ());
                if (nDefinitelyAvail > 0) {
                    return nDefinitelyAvail;
                }
                else if (s.fClosedForWrites) {
                    return 0;
                }
                else {
                    return nullopt; // if nothing available, but not closed for write, no idea if more to come
                }
            }
            virtual optional<SeekOffsetType> RemainingLength () override
            {
                Require (IsOpenRead ());
                return nullopt; // pretty easy but @todo
            }
            virtual Common::StdCompat::expected<span<ELEMENT_TYPE>, EWouldBlock> Read (span<ELEMENT_TYPE> intoBuffer, NoDataAvailableHandling blockFlag) override
            {
                Require (not intoBuffer.empty ());
                Require (IsOpenRead ());
                Execution::Thread::CheckForInterruption (); // a cancellation point (@see InputStream::Ptr::Read) - even with data ready
                typename SynchronizedState_::WriteLock state{fState_};
                if (not ReadyToRead_<INTERNALLY_SYNCHRONIZED> (state, blockFlag)) {
                    return Common::StdCompat::unexpected<Streams::EWouldBlock>{Streams::EWouldBlock::kThe};
                }
                State_& s = state.rwref ();
                Assert ((s.fData.begin () <= s.fReadCursor) and (s.fReadCursor <= s.fData.end ()));
                size_t nCopied = min<size_t> (distance (s.fReadCursor, s.fData.cend ()), intoBuffer.size ());
                copy (s.fReadCursor, s.fReadCursor + nCopied, intoBuffer.data ());
                s.fReadCursor += nCopied;
                FreeUpSpaceIfNeeded_ (s);
                return intoBuffer.subspan (0, nCopied); // this can be empty on EOF
            }
            virtual void Write (span<const ELEMENT_TYPE> elts) override
            {
                Require (not elts.empty ());
                Require (IsOpenWrite ());
                typename SynchronizedState_::WriteLock state{fState_}; // the lock's end wakes a waiting Read
                State_&                                s            = state.rwref ();
                size_t                                 roomLeft     = distance (s.fWriteCursor, s.fData.end ());
                size_t                                 roomRequired = elts.size ();
                if (roomLeft < roomRequired) {
                    size_t       curReadOffset  = distance (s.fData.cbegin (), s.fReadCursor);
                    size_t       curWriteOffset = distance (s.fData.begin (), s.fWriteCursor);
                    const size_t kChunkSize_    = 128; // WAG: @todo tune number...
                    Containers::Support::ReserveTweaks::Reserve4AddN (s.fData, roomRequired - roomLeft, kChunkSize_);
                    s.fData.resize (curWriteOffset + roomRequired);
                    s.fReadCursor  = s.fData.begin () + curReadOffset;
                    s.fWriteCursor = s.fData.begin () + curWriteOffset;
                    Assert (s.fWriteCursor < s.fData.end ());
                }
                copy (elts.data (), elts.data () + roomRequired, s.fWriteCursor);
                s.fWriteCursor += roomRequired;
                Assert (s.fReadCursor < s.fData.end ()); // < because we wrote at least one byte and that didnt move read cursor
                Assert (s.fWriteCursor <= s.fData.end ());
            }
            virtual void Flush () override
            {
                // nothing todo - write 'writes thru'
            }
            virtual SeekOffsetType GetReadOffset () const override
            {
                Require (IsOpenRead ());
                return ReadOffset_ (fState_.cget ().cref ());
            }
            virtual Common::StdCompat::expected<SeekOffsetType, EWouldBlock> SeekRead ([[maybe_unused]] Whence               whence,
                                                                                       [[maybe_unused]] SignedSeekOffsetType offset,
                                                                                       [[maybe_unused]] NoDataAvailableHandling blockFlag) override
            {
                RequireNotReached ();
                return 0;
            }
            virtual SeekOffsetType GetWriteOffset () const override
            {
                Require (IsOpenWrite ());
                return WriteOffset_ (fState_.cget ().cref ());
            }
            virtual SeekOffsetType SeekWrite ([[maybe_unused]] Whence whence, [[maybe_unused]] SignedSeekOffsetType offset) override
            {
                RequireNotReached ();
                return 0;
            }
            // Private_::IRep_ overrides
            virtual Options GetOptions () const override
            {
                return Options{.fInternallySynchronized = INTERNALLY_SYNCHRONIZED ? Execution::InternallySynchronized::eInternallySynchronized
                                                                                  : Execution::InternallySynchronized::eNotKnownInternallySynchronized,
                               .fSeekable = false};
            }
            virtual vector<ElementType> AsVector () const override
            {
                RequireNotReached ();
                return {};
            }
            virtual string AsString () const override
            {
                RequireNotReached ();
                return {};
            }

        private:
            struct State_ {
                size_t                                       fSpaceClearedFromStreamHead{0};
                vector<ElementType>                          fData; // before the cursors, which point into it
                typename vector<ElementType>::const_iterator fReadCursor{fData.begin ()};
                typename vector<ElementType>::iterator       fWriteCursor{fData.begin ()};
                bool                                         fClosedForWrites{false};

                State_ ()              = default;
                State_ (const State_&) = delete; // a copy's cursors would point into this one's fData
            };
            using SynchronizedState_ = SynchronizedOf_<State_, INTERNALLY_SYNCHRONIZED>;

            static SeekOffsetType ReadOffset_ (const State_& s)
            {
                return s.fSpaceClearedFromStreamHead + distance (s.fData.begin (), s.fReadCursor);
            }
            static SeekOffsetType WriteOffset_ (const State_& s)
            {
                return s.fSpaceClearedFromStreamHead +
                       distance (s.fData.begin (), static_cast<typename vector<ElementType>::const_iterator> (s.fWriteCursor));
            }

            /*
             * Since the read stream is not seekable, anything before its read offset can be thrown away. Just adjust the reported 'seek offsets' so its not
             * clear to anyone this has happened.
             *
             * Also - given current data structures (could replace with ChunkedArray - maybe better) - costly to throw stuff away. So for now
             * only do if would save significant space.
             *
             * Called holding the lock on s.
             */
            nonvirtual void FreeUpSpaceIfNeeded_ (State_& s)
            {
                Assert ((s.fData.begin () <= s.fReadCursor) and (s.fReadCursor <= s.fData.end ()));
                Assert (s.fReadCursor <= s.fWriteCursor); // cuz cannot seek, and cannot read past where we've written so far
                constexpr size_t kMinData2Reclaim_ = 16 * 1024;
                size_t           elts2Reclaim      = distance (s.fData.cbegin (), s.fReadCursor);
                if (elts2Reclaim * sizeof (ELEMENT_TYPE) >= kMinData2Reclaim_ and IsOpenRead () and not s.fClosedForWrites) [[unlikely]] {
                    SeekOffsetType readOffset  = ReadOffset_ (s);
                    SeekOffsetType writeOffset = WriteOffset_ (s);
                    s.fData.erase (s.fData.begin (), s.fData.begin () + elts2Reclaim);
                    s.fSpaceClearedFromStreamHead += elts2Reclaim;
                    Assert (readOffset == s.fSpaceClearedFromStreamHead); // cuz always wrote more than read, and clear all that read
                    s.fReadCursor  = s.fData.begin () + static_cast<size_t> (readOffset - s.fSpaceClearedFromStreamHead);
                    s.fWriteCursor = s.fData.begin () + static_cast<size_t> (writeOffset - s.fSpaceClearedFromStreamHead);
                    Assert (readOffset == ReadOffset_ (s));
                    Assert (writeOffset == WriteOffset_ (s));
                }
            }

        private:
            bool               fIsOpenForRead_{true};
            SynchronizedState_ fState_;
        };
    }

    /*
     ********************************************************************************
     ********************** SharedMemoryStream<ELEMENT_TYPE> ************************
     ********************************************************************************
     */

    template <typename ELEMENT_TYPE>
    inline auto New (Options options) -> Ptr<ELEMENT_TYPE>
    {
        // @todo - could do better on NullLock stuff \see https://github.com/SophistSolutions/Stroika/issues/720 (STK-584)
        if (options.fSeekable) {
            return options.fInternallySynchronized == Execution::InternallySynchronized::eInternallySynchronized
                       ? Ptr<ELEMENT_TYPE>{Memory::MakeSharedPtr<Private_::SeekableRep_<ELEMENT_TYPE, true>> ()}
                       : Ptr<ELEMENT_TYPE>{Memory::MakeSharedPtr<Private_::SeekableRep_<ELEMENT_TYPE, false>> ()};
        }
        else {
            return options.fInternallySynchronized == Execution::InternallySynchronized::eInternallySynchronized
                       ? Ptr<ELEMENT_TYPE>{Memory::MakeSharedPtr<Private_::UnseekableRep_<ELEMENT_TYPE, true>> ()}
                       : Ptr<ELEMENT_TYPE>{Memory::MakeSharedPtr<Private_::UnseekableRep_<ELEMENT_TYPE, false>> ()};
        }
    }
    template <typename ELEMENT_TYPE, typename COPY_FROM>
    inline auto New (const COPY_FROM& copyFrom, Options options) -> Ptr<ELEMENT_TYPE>
        requires (same_as<ELEMENT_TYPE, byte> and Common::IAnyOf<COPY_FROM, Memory::BLOB, span<const ELEMENT_TYPE>>)
    {
        auto p = New<ELEMENT_TYPE> (options);
        p.Write (copyFrom);
        return p;
    }

    /*
     ********************************************************************************
     ****************** SharedMemoryStream::Ptr<ELEMENT_TYPE> ***********************
     ********************************************************************************
     */

    template <typename ELEMENT_TYPE>
    inline Ptr<ELEMENT_TYPE>::Ptr (const shared_ptr<Private_::IRep_<ELEMENT_TYPE>>& from)
        : inherited{from}
    {
    }
    template <typename ELEMENT_TYPE>
    inline auto Ptr<ELEMENT_TYPE>::GetRepConstRef_ () const -> const Private_::IRep_<ELEMENT_TYPE>&
    {
        return *Debug::UncheckedDynamicCast<const Private_::IRep_<ELEMENT_TYPE>*> (&inherited::GetRepConstRef ());
    }
    template <typename ELEMENT_TYPE>
    inline Options Ptr<ELEMENT_TYPE>::GetOptions () const
    {
        return GetRepConstRef_ ().GetOptions ();
    }
    template <typename ELEMENT_TYPE>
    template <typename T>
    inline T Ptr<ELEMENT_TYPE>::As () const
        requires (same_as<T, vector<ELEMENT_TYPE>> or (same_as<ELEMENT_TYPE, byte> and Common::IAnyOf<T, Memory::BLOB, string>) or
                  (same_as<ELEMENT_TYPE, Characters::Character> and same_as<T, Characters::String>))
    {
        using Characters::Character;
        using Characters::String;
        using Memory::BLOB;
        if constexpr (same_as<T, vector<ELEMENT_TYPE>>) {
            return GetRepConstRef_ ().AsVector ();
        }
        else if constexpr (same_as<T, Memory::BLOB>) {
            return GetRepConstRef_ ().AsVector ();
        }
        else if constexpr (same_as<T, string>) {
            return GetRepConstRef_ ().AsString ();
        }
        else if constexpr (same_as<T, String>) {
            auto tmp = GetRepConstRef_ ().AsVector ();
            return String{span{tmp}};
        }
    }

    /// deprecated
    template <typename ELEMENT_TYPE>
    [[deprecated ("Since Stroika v3.0d5 - use span overload")]] inline auto New (const ELEMENT_TYPE* start, const ELEMENT_TYPE* end)
        -> Ptr<ELEMENT_TYPE>
    {
        return New (span<ELEMENT_TYPE>{start, end});
    }

}
