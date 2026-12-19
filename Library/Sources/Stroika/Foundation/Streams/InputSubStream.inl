/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#include "Stroika/Foundation/Debug/AssertExternallySynchronizedChecker.h"
#include "Stroika/Foundation/Memory/BlockAllocated.h"
#include "Stroika/Foundation/Memory/StackBuffer.h"
#include "Stroika/Foundation/Streams/InternallySynchronizedInputStream.h"

namespace Stroika::Foundation::Streams::InputSubStream {

    namespace Private_ {
        template <typename ELEMENT_TYPE>
        class Rep_ : public InputStream::IRep<ELEMENT_TYPE> {
        public:
            Rep_ (const typename InputStream::Ptr<ELEMENT_TYPE>& realIn, const optional<SeekOffsetType>& start, const optional<SeekOffsetType>& end)
                : fRealIn_{realIn}
                , fSeekable_{realIn.IsSeekable ()}
                , fOffsetMine2Real_{start.value_or (realIn.GetOffset ())}
                , fForcedEndInReal_{end}
            {
                if (fForcedEndInReal_ and *fForcedEndInReal_ < fOffsetMine2Real_) {
                    fForcedEndInReal_ = fOffsetMine2Real_; // an end before start makes an empty stream (@see New) - its offset 0 at its end
                }
                // a start realIn cannot get to throws range_error (@see New)
                if (start) {
                    // seek up to zero point, to begin with, avoiding ambiguity about when this gets done (could be done lazily as well, but I think behavior less clear then)
                    if (fRealIn_.IsSeekable ()) {
                        fRealIn_.SeekBlocking (Whence::eFromStart, *start); // a start past its end throws range_error (@see InputStream::Ptr::Seek)
                    }
                    else {
                        // else read up to start - a buffer at a time, however far that is - and drop what is read
                        SeekOffsetType realSeekOffset = realIn.GetOffset ();
                        if (realSeekOffset > *start) [[unlikely]] {
                            Execution::Throw (range_error{"InputSubStream: the stream it reads cannot seek, and is already past start"});
                        }
                        Stroika_ATTRIBUTE_INDETERMINATE ELEMENT_TYPE buf[Memory::StackBufferSupport::DefaultInlineSize<ELEMENT_TYPE> ()];
                        for (SeekOffsetType toSkip = *start - realSeekOffset; toSkip > 0;) {
                            size_t n = realIn.ReadAll (span{buf}.first (static_cast<size_t> (min<SeekOffsetType> (toSkip, size (buf))))).size ();
                            if (n == 0) [[unlikely]] {
                                Execution::Throw (range_error{"InputSubStream: start past the end of the stream it reads"});
                            }
                            toSkip -= n;
                        }
                    }
                }
            }
            Rep_ (const Rep_&) = delete;
            Rep_ ()            = delete;
            virtual bool IsSeekable () const override
            {
                return fSeekable_;
            }
            virtual void CloseRead () override
            {
                Debug::AssertExternallySynchronizedChecker::WriteContext declareContext{fThisAssertExternallySynchronized_};
                if (IsOpenRead ()) {
                    fRealIn_.Close ();
                    fRealIn_ = nullptr;
                }
                Assert (fRealIn_ == nullptr);
                Ensure (not IsOpenRead ());
            }
            virtual bool IsOpenRead () const override
            {
                return fRealIn_ != nullptr;
            }
            virtual SeekOffsetType GetReadOffset () const override
            {
                Require (IsOpenRead ());
                SeekOffsetType realOffset = fRealIn_.GetOffset ();
                ValidateRealOffset_ (realOffset);
                return realOffset - fOffsetMine2Real_;
            }
            // the real stream's seeks are the same kind (blockFlag passed on)
            virtual Common::StdCompat::expected<SeekOffsetType, EWouldBlock> SeekRead (Whence whence, SignedSeekOffsetType offset,
                                                                                       NoDataAvailableHandling blockFlag) override
            {
                Require (IsOpenRead ());
                auto realSeek = [&] (Whence w, SignedSeekOffsetType o) { return fRealIn_.Seek (w, o, blockFlag); };
                // our offsets are relative to fOffsetMine2Real_, so work in the real stream's offsets, with an absolute seek
                SignedSeekOffsetType effectiveRealTarget;
                switch (whence) {
                    case eFromCurrent:
                        effectiveRealTarget = static_cast<SignedSeekOffsetType> (fRealIn_.GetOffset ()) + offset;
                        break;
                    case eFromStart:
                        effectiveRealTarget = static_cast<SignedSeekOffsetType> (fOffsetMine2Real_) + offset;
                        break;
                    case eFromEnd:
                        if (fForcedEndInReal_) {
                            // the end given - or the real stream's end, where it knows its length, and that comes first
                            SeekOffsetType myEndInReal = *fForcedEndInReal_;
                            if (optional<SeekOffsetType> realRemaining = fRealIn_.RemainingLength ()) {
                                myEndInReal = min (myEndInReal, fRealIn_.GetOffset () + *realRemaining);
                            }
                            effectiveRealTarget = static_cast<SignedSeekOffsetType> (myEndInReal) + offset;
                        }
                        else {
                            // without a forced end, the end of the real stream is ours - and a Seek that throws leaves its offset alone
                            SeekOffsetType realOffset = fRealIn_.GetOffset ();
                            auto           realEnd    = realSeek (eFromEnd, 0);
                            if (not realEnd) {
                                return realEnd; // would wait for the real stream's end: our offset is as it was
                            }
                            effectiveRealTarget = static_cast<SignedSeekOffsetType> (*realEnd) + offset;
                            fRealIn_.SeekBlocking (eFromStart, realOffset); // back within what the real stream holds: cannot wait
                        }
                        break;
                    default:
                        effectiveRealTarget = 0; // silence warning
                        RequireNotReached ();
                }
                ValidateRealOffset_ (effectiveRealTarget);
                auto result = realSeek (eFromStart, effectiveRealTarget);
                if (not result) {
                    return result;
                }
                ValidateRealOffset_ (*result);
                return *result - fOffsetMine2Real_;
            }
            virtual optional<size_t> AvailableToRead () override
            {
                Debug::AssertExternallySynchronizedChecker::WriteContext declareContext{fThisAssertExternallySynchronized_};
                Require (IsOpenRead ());
                SeekOffsetType myOffset = fRealIn_.GetOffset ();
                if (fForcedEndInReal_ and myOffset >= *fForcedEndInReal_) { // could be past end if through another non-substream Ptr we read past
                    return 0;
                }
                // otherwise, our answer is same as answer from underlying stream (since we do no buffering)
                return fRealIn_.AvailableToRead (); // @todo nechnically maybe wrong, in may suggest we can read more than we have but not worth fix cuz can cause no problems I'm aware of
            }
            virtual optional<SeekOffsetType> RemainingLength () override
            {
                Require (IsOpenRead ());
                optional<SeekOffsetType> realRemaining = fRealIn_.RemainingLength ();
                if (fForcedEndInReal_ and realRemaining) {
                    SeekOffsetType realOffset = fRealIn_.GetOffset ();
                    return min (*realRemaining, realOffset < *fForcedEndInReal_ ? *fForcedEndInReal_ - realOffset : 0); // could be past end if through another non-substream Ptr we read past
                }
                return fForcedEndInReal_ ? nullopt : realRemaining; // with a forced end, but the real stream's length unknown, we cannot say if it reaches that end
            }
            virtual Common::StdCompat::expected<span<ELEMENT_TYPE>, EWouldBlock> Read (span<ELEMENT_TYPE> intoBuffer, NoDataAvailableHandling blockFlag) override
            {
                Require (not intoBuffer.empty ());
                Debug::AssertExternallySynchronizedChecker::WriteContext declareContext{fThisAssertExternallySynchronized_};
                Require (IsOpenRead ());
                if (fForcedEndInReal_) {
                    // @todo clean this code up for switch to spans - simplify!
                    // adjust intoEnd to accomodate shortened stream
                    SeekOffsetType curReal    = fRealIn_.GetOffset ();
                    SeekOffsetType maxNewReal = curReal + intoBuffer.size ();
                    if (maxNewReal > *fForcedEndInReal_) {
                        if (curReal == *fForcedEndInReal_) {
                            return span<ELEMENT_TYPE>{}; // EOF
                        }
                        else {
                            ELEMENT_TYPE* newIntoEnd{intoBuffer.data () + *fForcedEndInReal_ - curReal};
                            Assert (newIntoEnd < intoBuffer.data () + intoBuffer.size ());
                            return fRealIn_.Read (span{intoBuffer.data (), newIntoEnd}, blockFlag);
                        }
                    }
                }
                return fRealIn_.Read (intoBuffer, blockFlag);
            }

        private:
            nonvirtual void ValidateRealOffset_ (SignedSeekOffsetType offset) const
            {
                if (offset < static_cast<SignedSeekOffsetType> (fOffsetMine2Real_)) [[unlikely]] {
                    Execution::Throw (range_error ("offset before beginning"));
                }
                if (fForcedEndInReal_) {
                    if (offset > static_cast<SignedSeekOffsetType> (*fForcedEndInReal_)) [[unlikely]] {
                        Execution::Throw (range_error ("offset past end"));
                    }
                }
            }
            typename InputStream::Ptr<ELEMENT_TYPE> fRealIn_;
            bool                     fSeekable_; // fRealIn_'s - still what IsSeekable () reports once it is closed (and fRealIn_ null)
            SeekOffsetType           fOffsetMine2Real_; // subtract from real offset to get our offset
            optional<SeekOffsetType> fForcedEndInReal_;
            // last: @see qCompilerAndStdLib_NO_UNIQUE_ADDR_REALLYREALLY_Buggy
            Stroika_ATTRIBUTE_NO_UNIQUE_ADDRESS Debug::AssertExternallySynchronizedChecker fThisAssertExternallySynchronized_;
        };
    }

    /*
     ********************************************************************************
     ********************* Streams::InputSubStream::New *****************************
     ********************************************************************************
     */

    template <typename ELEMENT_TYPE>
    inline auto New (const typename InputStream::Ptr<ELEMENT_TYPE>& realIn, const optional<SeekOffsetType>& start,
                     const optional<SeekOffsetType>& end) -> Ptr<ELEMENT_TYPE>
    {
        return Ptr<ELEMENT_TYPE>{Memory::MakeSharedPtr<Private_::Rep_<ELEMENT_TYPE>> (realIn, start, end)};
    }
    template <typename ELEMENT_TYPE>
    inline auto New (Execution::InternallySynchronized internallySynchronized, const typename InputStream::Ptr<ELEMENT_TYPE>& realIn,
                     const optional<SeekOffsetType>& start, const optional<SeekOffsetType>& end) -> Ptr<ELEMENT_TYPE>
    {
        switch (internallySynchronized) {
            case Execution::eInternallySynchronized:
                return InternallySynchronizedInputStream::New<Private_::Rep_<ELEMENT_TYPE>> ({}, realIn, start, end);
            case Execution::eNotKnownInternallySynchronized:
                return New<ELEMENT_TYPE> (realIn, start, end);
            default:
                RequireNotReached ();
                return Ptr<ELEMENT_TYPE>{};
        }
    }

}
