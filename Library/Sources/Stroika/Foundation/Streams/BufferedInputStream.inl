/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#include "Stroika/Foundation/Debug/AssertExternallySynchronizedChecker.h"
#include "Stroika/Foundation/Execution/Throw.h"
#include "Stroika/Foundation/Memory/BlockAllocated.h"
#include "Stroika/Foundation/Streams/InternallySynchronizedInputStream.h"
#include "Stroika/Foundation/Streams/StreamReader.h"

namespace Stroika::Foundation::Streams::BufferedInputStream {

    namespace Private_ {

        // this case easy, delegate to StreamReader to do all the work
        template <typename ELEMENT_TYPE>
        class Rep_Seekable_FromSeekable_ : public IRep_<ELEMENT_TYPE> {
        public:
            Rep_Seekable_FromSeekable_ (const typename InputStream::Ptr<ELEMENT_TYPE>& realIn)
                : fRealIn_{realIn}
                , fReader_{realIn}
            {
                Require (realIn.IsSeekable ());
            }
            virtual bool IsSeekable () const override
            {
                return true;
            }
            virtual void CloseRead () override
            {
                if (fRealIn_ != nullptr) {
                    fRealIn_.Close ();
                    fRealIn_ = nullptr;
                }
                Ensure (not IsOpenRead ());
                Assert (fRealIn_ == nullptr);
            }
            virtual bool IsOpenRead () const override
            {
                return fRealIn_ != nullptr;
            }
            virtual SeekOffsetType GetReadOffset () const override
            {
                Require (IsOpenRead ());
                return fReader_.GetOffset ();
            }
            virtual optional<size_t> AvailableToRead () override
            {
                Debug::AssertExternallySynchronizedChecker::WriteContext declareContext{fThisAssertExternallySynchronized_};
                Require (IsOpenRead ());
                return fReader_.AvailableToRead (); // since no actual buffering here yet
            }
            virtual optional<SeekOffsetType> RemainingLength () override
            {
                Debug::AssertExternallySynchronizedChecker::WriteContext declareContext{fThisAssertExternallySynchronized_};
                Require (IsOpenRead ());
                return fReader_.RemainingLength ();
            }
            virtual Common::StdCompat::expected<SeekOffsetType, EWouldBlock> SeekRead (Whence whence, SignedSeekOffsetType offset,
                                                                                       NoDataAvailableHandling blockFlag) override
            {
                Debug::AssertExternallySynchronizedChecker::WriteContext declareContext{fThisAssertExternallySynchronized_};
                Require (IsOpenRead ());
                return fReader_.Seek (whence, offset, blockFlag);
            }
            virtual Common::StdCompat::expected<span<ELEMENT_TYPE>, EWouldBlock> Read (span<ELEMENT_TYPE> intoBuffer, NoDataAvailableHandling blockFlag) override
            {
                Debug::AssertExternallySynchronizedChecker::WriteContext declareContext{fThisAssertExternallySynchronized_};
                Require (IsOpenRead ());
                return fReader_.Read (intoBuffer, blockFlag);
            }

        private:
            typename InputStream::Ptr<ELEMENT_TYPE> fRealIn_;
            StreamReader<ELEMENT_TYPE>              fReader_;
            // last: @see qCompilerAndStdLib_NO_UNIQUE_ADDR_REALLYREALLY_Buggy
            Stroika_ATTRIBUTE_NO_UNIQUE_ADDRESS Debug::AssertExternallySynchronizedChecker fThisAssertExternallySynchronized_;
        };

        // a StreamReader that does not synchronize does the work: over a source that cannot seek, it keeps what it read - all of it,
        // or as far back as Options::fLookBack says. The reader's offsets are the source's; this stream's count from 0 where the
        // source was when wrapped, where the reader started
        template <typename ELEMENT_TYPE>
        class Rep_Seekable_FromUnSeekable_ : public IRep_<ELEMENT_TYPE> {
        public:
            Rep_Seekable_FromUnSeekable_ (const typename InputStream::Ptr<ELEMENT_TYPE>& realIn, const Options& options)
                : fRealIn_{realIn}
                , fReader_{realIn, StreamReaderSupport::Options{.fSynchronizeToUnderlyingStream = false, .fLookBack = options.fLookBack}}
                , fStart_{fReader_.GetOffset ()}
            {
                Require (not realIn.IsSeekable ());
            }
            virtual bool IsSeekable () const override
            {
                return true;
            }
            virtual void CloseRead () override
            {
                if (fRealIn_ != nullptr) {
                    fRealIn_.Close ();
                    fRealIn_ = nullptr;
                }
                Ensure (not IsOpenRead ());
                Assert (fRealIn_ == nullptr);
            }
            virtual bool IsOpenRead () const override
            {
                return fRealIn_ != nullptr;
            }
            virtual SeekOffsetType GetReadOffset () const override
            {
                Require (IsOpenRead ());
                return fReader_.GetOffset () - fStart_;
            }
            virtual optional<size_t> AvailableToRead () override
            {
                Debug::AssertExternallySynchronizedChecker::WriteContext declareContext{fThisAssertExternallySynchronized_};
                Require (IsOpenRead ());
                return fReader_.AvailableToRead ();
            }
            virtual optional<SeekOffsetType> RemainingLength () override
            {
                Debug::AssertExternallySynchronizedChecker::WriteContext declareContext{fThisAssertExternallySynchronized_};
                Require (IsOpenRead ());
                return fReader_.RemainingLength ();
            }
            virtual Common::StdCompat::expected<SeekOffsetType, EWouldBlock> SeekRead (Whence whence, SignedSeekOffsetType offset,
                                                                                       NoDataAvailableHandling blockFlag) override
            {
                Debug::AssertExternallySynchronizedChecker::WriteContext declareContext{fThisAssertExternallySynchronized_};
                Require (IsOpenRead ());
                // the reader throws range_error for a target before where it started - this stream's 0
                auto r = fReader_.Seek (whence, whence == Whence::eFromStart ? static_cast<SignedSeekOffsetType> (fStart_) + offset : offset, blockFlag);
                if (not r) {
                    return r;
                }
                return *r - fStart_;
            }
            virtual Common::StdCompat::expected<span<ELEMENT_TYPE>, EWouldBlock> Read (span<ELEMENT_TYPE> intoBuffer, NoDataAvailableHandling blockFlag) override
            {
                Debug::AssertExternallySynchronizedChecker::WriteContext declareContext{fThisAssertExternallySynchronized_};
                Require (IsOpenRead ());
                return fReader_.Read (intoBuffer, blockFlag);
            }

        private:
            typename InputStream::Ptr<ELEMENT_TYPE> fRealIn_;
            StreamReader<ELEMENT_TYPE>              fReader_;
            SeekOffsetType                          fStart_; // the source's offset when wrapped: this stream's 0
            // last: @see qCompilerAndStdLib_NO_UNIQUE_ADDR_REALLYREALLY_Buggy
            Stroika_ATTRIBUTE_NO_UNIQUE_ADDRESS Debug::AssertExternallySynchronizedChecker fThisAssertExternallySynchronized_;
        };

        // pretty easy/efficient case cuz we can throw away data as we go, and since not seekable, not many cases to analyze
        template <typename ELEMENT_TYPE, size_t INLINE_BUF_SIZE>
        class Rep_UnSeekable_ : public IRep_<ELEMENT_TYPE> {
        public:
            Rep_UnSeekable_ (const typename InputStream::Ptr<ELEMENT_TYPE>& realIn)
                : fRealIn_{realIn}
            {
            }
            virtual bool IsSeekable () const override
            {
                return false;
            }
            virtual void CloseRead () override
            {
                if (fRealIn_ != nullptr) {
                    fRealIn_.Close ();
                    fRealIn_ = nullptr;
                }
                Ensure (not IsOpenRead ());
                Assert (fRealIn_ == nullptr);
            }
            virtual bool IsOpenRead () const override
            {
                return fRealIn_ != nullptr;
            }
            virtual SeekOffsetType GetReadOffset () const override
            {
                Require (IsOpenRead ());
                // fRealIn_ has typically pre-read PAST what the caller has consumed, so back out
                // whatever is still sitting unread in fIntermediateBuffer_
                Assert (fRealIn_.GetOffset () >= GetNEltsAlreadyBufferedFromUpstream_ ());
                return fRealIn_.GetOffset () - GetNEltsAlreadyBufferedFromUpstream_ ();
            }
            virtual optional<size_t> AvailableToRead () override
            {
                Debug::AssertExternallySynchronizedChecker::WriteContext declareContext{fThisAssertExternallySynchronized_};
                Require (IsOpenRead ());
                size_t n = GetNEltsAlreadyBufferedFromUpstream_ ();
                if (auto o = fRealIn_.AvailableToRead ()) {
                    // if we KNOW what's available upstream, add to what we've pre-read
                    return *o + n;
                }
                else if (n != 0) {
                    return n; // if zero buffered, and nothing KNOWN about upstream, return nullopt
                }
                return nullopt; // if nothing upstream available (but not zero/eof)
            }
            virtual optional<SeekOffsetType> RemainingLength () override
            {
                Debug::AssertExternallySynchronizedChecker::WriteContext declareContext{fThisAssertExternallySynchronized_};
                Require (IsOpenRead ());
                if (auto o = fRealIn_.RemainingLength ()) {
                    return *o + GetNEltsAlreadyBufferedFromUpstream_ ();
                }
                return nullopt; // if nothing upstream available (but not zero/eof)
            }
            virtual Common::StdCompat::expected<span<ELEMENT_TYPE>, EWouldBlock> Read (span<ELEMENT_TYPE> intoBuffer, NoDataAvailableHandling blockFlag) override
            {
                Debug::AssertExternallySynchronizedChecker::WriteContext declareContext{fThisAssertExternallySynchronized_};
                Require (IsOpenRead ());
                auto n = GetNEltsAlreadyBufferedFromUpstream_ ();
                if (n == 0) [[unlikely]] {
                    // read a big chunk upstream (not into intoBuffer, which may be tiny) - OK to
                    // overwrite what we had cuz no seeking allowed, so we never re-examine it.
                    //  NB: read via a local buffer, NOT span{fIntermediateBuffer_}: an InlineBuffer's
                    //  size () starts out ZERO (INLINE_BUF_SIZE is only its inline CAPACITY), so that
                    //  span would be empty - which is a precondition violation in Read (). Going
                    //  through a local also means fIntermediateBuffer_ is only touched once the read
                    //  has actually succeeded.
                    Stroika_ATTRIBUTE_INDETERMINATE ELEMENT_TYPE buf[INLINE_BUF_SIZE];
                    if (auto bufR = fRealIn_.Read (span{buf}, blockFlag)) {
                        // we filled buffer (possibly with zero elements)
                        fIntermediateBuffer_.resize_uninitialized (0);
                        fIntermediateBuffer_.push_back (*bufR);
                        fReadOffsetIntoIntermediateBuf_ = 0;
                        n                               = bufR->size ();
                    }
                    else {
                        return Common::StdCompat::unexpected<Streams::EWouldBlock>{Streams::EWouldBlock::kThe}; // no new information, don't change state so can Read again
                    }
                }
                // if we get here, and n = 0, really EOF, cuz return above on NOT-AVAIL case
                //  nb: IsAtEOF () peeks - read then seek back - so it can only be asked of a
                //  seekable stream, and fRealIn_ here often is not one
                Assert (n != 0 or not fRealIn_.IsSeekable () or fRealIn_.IsAtEOF ());
                size_t n2Read = Math::AtMost (n, intoBuffer.size ());
                auto   t = Memory::CopySpanData (span{fIntermediateBuffer_}.subspan (fReadOffsetIntoIntermediateBuf_, n2Read), intoBuffer);
                Assert (t.size () == n2Read);
                fReadOffsetIntoIntermediateBuf_ += n2Read;
                return t;
            }

        private:
            nonvirtual size_t GetNEltsAlreadyBufferedFromUpstream_ () const
            {
                Assert (fReadOffsetIntoIntermediateBuf_ <= fIntermediateBuffer_.size ());
                return fIntermediateBuffer_.size () - fReadOffsetIntoIntermediateBuf_;
            }

        private:
            typename InputStream::Ptr<ELEMENT_TYPE>             fRealIn_;
            Memory::InlineBuffer<ELEMENT_TYPE, INLINE_BUF_SIZE> fIntermediateBuffer_;
            size_t                                              fReadOffsetIntoIntermediateBuf_{0};
            // last: @see qCompilerAndStdLib_NO_UNIQUE_ADDR_REALLYREALLY_Buggy
            Stroika_ATTRIBUTE_NO_UNIQUE_ADDRESS Debug::AssertExternallySynchronizedChecker fThisAssertExternallySynchronized_;
        };
    }

    /*
     ********************************************************************************
     ********************* Streams::BufferedInputStream::New ************************
     ********************************************************************************
     */

    template <typename ELEMENT_TYPE>
    inline auto New (const typename InputStream::Ptr<ELEMENT_TYPE>& realIn, optional<SeekableFlag> seekable, const Options& options)
        -> Ptr<ELEMENT_TYPE>
    {
        using PTR                        = Ptr<ELEMENT_TYPE>;
        SeekableFlag     srcSeekable     = realIn.GetSeekability ();
        SeekableFlag     useSeekable     = seekable.value_or (srcSeekable);
        constexpr size_t INLINE_BUF_SIZE = 4 * 1024;
        if (useSeekable == SeekableFlag::eSeekable) {
            return (srcSeekable == SeekableFlag::eSeekable)
                       ? PTR{Memory::MakeSharedPtr<Private_::Rep_Seekable_FromSeekable_<ELEMENT_TYPE>> (realIn)}
                       : PTR{Memory::MakeSharedPtr<Private_::Rep_Seekable_FromUnSeekable_<ELEMENT_TYPE>> (realIn, options)};
        }
        else {
            return PTR{Memory::MakeSharedPtr<Private_::Rep_UnSeekable_<ELEMENT_TYPE, INLINE_BUF_SIZE>> (realIn)};
        }
    }
    template <typename ELEMENT_TYPE>
    inline auto New (Execution::InternallySynchronized internallySynchronized, const typename InputStream::Ptr<ELEMENT_TYPE>& realIn,
                     optional<SeekableFlag> seekable, const Options& options) -> Ptr<ELEMENT_TYPE>
    {
        using PTR                        = Ptr<ELEMENT_TYPE>;
        constexpr size_t INLINE_BUF_SIZE = 4 * 1024;
        switch (internallySynchronized) {
            case Execution::eInternallySynchronized: {
                SeekableFlag srcSeekable = realIn.GetSeekability ();
                SeekableFlag useSeekable = seekable.value_or (srcSeekable);
                if (useSeekable == SeekableFlag::eSeekable) {
                    return (srcSeekable == SeekableFlag::eSeekable)
                               ? PTR{InternallySynchronizedInputStream::NewRep<Private_::Rep_Seekable_FromSeekable_<ELEMENT_TYPE>> ({}, realIn)}
                               : PTR{InternallySynchronizedInputStream::NewRep<Private_::Rep_Seekable_FromUnSeekable_<ELEMENT_TYPE>> ({}, realIn, options)};
                }
                else {
                    return PTR{InternallySynchronizedInputStream::NewRep<Private_::Rep_UnSeekable_<ELEMENT_TYPE, INLINE_BUF_SIZE>> ({}, realIn)};
                }
            }
            case Execution::eNotKnownInternallySynchronized:
                return New<ELEMENT_TYPE> (realIn, seekable, options);
            default:
                RequireNotReached ();
                return PTR{};
        }
    }

    /*
     ********************************************************************************
     ******************* BufferedInputStream::Ptr<ELEMENT_TYPE> *********************
     ********************************************************************************
     */

    template <typename ELEMENT_TYPE>
    inline Ptr<ELEMENT_TYPE>::Ptr (const shared_ptr<Private_::IRep_<ELEMENT_TYPE>>& from)
        : inherited{from}
    {
    }

    template <typename ELEMENT_TYPE>
    [[deprecated ("Since Stroika v3.0d19 use Seekability overload")]] Ptr<ELEMENT_TYPE> New (const typename InputStream::Ptr<ELEMENT_TYPE>& realIn,
                                                                                             optional<bool> seekable)
    {
        optional<SeekableFlag> sf;
        if (seekable) {
            sf = *seekable ? SeekableFlag::eSeekable : SeekableFlag::eNotSeekable;
        }
        return New (realIn, sf);
    }
    template <typename ELEMENT_TYPE>
    [[deprecated ("Since Stroika v3.0d19 use Seekability overload")]] Ptr<ELEMENT_TYPE>
    New (Execution::InternallySynchronized internallySynchronized, const typename InputStream::Ptr<ELEMENT_TYPE>& realIn, optional<bool> seekable)
    {
        optional<SeekableFlag> sf;
        if (seekable) {
            sf = *seekable ? SeekableFlag::eSeekable : SeekableFlag::eNotSeekable;
        }
        return New (internallySynchronized, realIn, sf);
    }
}
