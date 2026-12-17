/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#include "Stroika/Foundation/Characters/String.h"
#include "Stroika/Foundation/Characters/StringBuilder.h"
#include "Stroika/Foundation/Traversal/Generator.h"
#include "Stroika/Foundation/Traversal/Range.h"

namespace Stroika::Foundation::Streams {

    /*
     ********************************************************************************
     ******************** Streams::StreamReader::CacheBlock_ ************************
     ********************************************************************************
     */

    template <typename ELEMENT_TYPE>
    inline size_t StreamReader<ELEMENT_TYPE>::CacheBlock_::GetSize () const
    {
        return fCacheWindowBuf_.GetSize ();
    }
    template <typename ELEMENT_TYPE>
    inline SeekOffsetType StreamReader<ELEMENT_TYPE>::CacheBlock_::GetStart () const
    {
        return fCacheWindowBufStart_;
    }
    template <typename ELEMENT_TYPE>
    inline SeekOffsetType StreamReader<ELEMENT_TYPE>::CacheBlock_::GetEnd () const
    {
        return fCacheWindowBufStart_ + fCacheWindowBuf_.GetSize ();
    }
    template <typename ELEMENT_TYPE>
    inline auto StreamReader<ELEMENT_TYPE>::CacheBlock_::Peek1FromCache (SeekOffsetType actualOffset) const -> optional<ElementType>
    {
        size_t cacheWindowSize = fCacheWindowBuf_.size ();
        if (fCacheWindowBufStart_ <= actualOffset and actualOffset < fCacheWindowBufStart_ + cacheWindowSize) [[likely]] {
            return fCacheWindowBuf_[static_cast<size_t> (actualOffset - fCacheWindowBufStart_)];
        }
        return nullopt;
    }
    template <typename ELEMENT_TYPE>
    inline auto StreamReader<ELEMENT_TYPE>::CacheBlock_::Read1FromCache (SeekOffsetType* actualOffset) -> optional<ElementType>
    {
        RequireNotNull (actualOffset);
        auto result = Peek1FromCache (*actualOffset);
        if (result) [[likely]] {
            ++(*actualOffset);
        }
        return result;
    }
    template <typename ELEMENT_TYPE>
    optional<size_t> StreamReader<ELEMENT_TYPE>::CacheBlock_::ReadFromCache (SeekOffsetType* actualOffset, span<ElementType> into)
    {
        using namespace Traversal;
        size_t cacheWindowSize = fCacheWindowBuf_.size ();
        if (cacheWindowSize != 0) [[likely]] {
            Range<SignedSeekOffsetType> cacheWindow{
                static_cast<SignedSeekOffsetType> (fCacheWindowBufStart_),
                static_cast<SignedSeekOffsetType> (fCacheWindowBufStart_ + cacheWindowSize),
                Openness::eClosed,
                Openness::eOpen,
            };
            if (cacheWindow.Contains (*actualOffset)) [[likely]] {
                // then we can return at least some data from the cache - do that now
                size_t nToRead = into.size ();
                if (nToRead != 1) {
                    size_t nInBufAvail = static_cast<size_t> (cacheWindow.GetUpperBound () - *actualOffset);
                    nToRead            = min (nToRead, nInBufAvail);
                }
                Assert (nToRead > 0); // because contained _fOffset
                size_t curSeekPosOffsetIntoCache = static_cast<size_t> (*actualOffset - cacheWindow.GetLowerBound ());
                Assert (0 <= curSeekPosOffsetIntoCache and curSeekPosOffsetIntoCache < fCacheWindowBuf_.size ());
                std::copy (fCacheWindowBuf_.data () + curSeekPosOffsetIntoCache,
                           fCacheWindowBuf_.data () + curSeekPosOffsetIntoCache + nToRead, into.data ());
                *actualOffset += nToRead;
                return nToRead;
            }
        }
        return nullopt;
    }
    template <typename ELEMENT_TYPE>
    void StreamReader<ELEMENT_TYPE>::CacheBlock_::FillCacheWith (SeekOffsetType s, span<InlineBufferElementType_> into)
    {
        // adjust so smarter to not make cache too big...
        size_t         oldCacheSize = fCacheWindowBuf_.GetSize ();
        SeekOffsetType currentEnd   = fCacheWindowBufStart_ + oldCacheSize;
        size_t         nToWrite     = into.size ();
        Require (nToWrite > 0);
        if (currentEnd == s) {
            // extend the cache

            // resize_uninitialized showed up a lot in windows profile running 'large-xxx' so figured
            // if we are going to actually allocate memory anyhow, then do it once, by grabbing largest chunk we
            // (are ever likely to) ask for.
            if (oldCacheSize + nToWrite > fCacheWindowBuf_.kMinCapacity) {
                fCacheWindowBuf_.reserve (kMaxBufferedChunkSize_);
            }
            fCacheWindowBuf_.resize_uninitialized (oldCacheSize + nToWrite);
            std::copy (into.begin (), into.end (), fCacheWindowBuf_.begin () + oldCacheSize);
        }
        else {
            fCacheWindowBuf_.resize_uninitialized (nToWrite); // CAN shrink
            fCacheWindowBufStart_ = s;
            std::copy (into.begin (), into.end (), fCacheWindowBuf_.begin ());
        }
    }

    /*
     ********************************************************************************
     *************************** Streams::StreamReader ******************************
     ********************************************************************************
     */

    template <typename ELEMENT_TYPE>
    StreamReader<ELEMENT_TYPE>::StreamReader (const typename Streams::InputStream::Ptr<ElementType>& underlyingReadFromStreamAdopted,
                                              const StreamReaderSupport::Options&                    options)
        : fStrm_{underlyingReadFromStreamAdopted}
        , fOptions_{options}
        , fOffset_{underlyingReadFromStreamAdopted.GetOffset ()}
    {
        Require (underlyingReadFromStreamAdopted.IsSeekable () or not options.fSynchronizeToUnderlyingStream);
    }
    template <typename ELEMENT_TYPE>
    StreamReader<ELEMENT_TYPE>::~StreamReader ()
    {
        if (fOptions_.fSynchronizeToUnderlyingStream and fStrm_.IsOpen ()) { // a closed stream cannot be sought, and there is nothing left to synchronize
            IgnoreExceptionsForCall (this->SynchronizeToUnderlyingStream ())
        }
    }
    template <typename ELEMENT_TYPE>
    inline const StreamReaderSupport::Options& StreamReader<ELEMENT_TYPE>::GetOptions () const
    {
        return fOptions_;
    }
    template <typename ELEMENT_TYPE>
    inline auto StreamReader<ELEMENT_TYPE>::Read (span<ElementType> intoBuffer, NoDataAvailableHandling blockFlag)
        -> Common::StdCompat::expected<span<ElementType>, EWouldBlock>
    {
        Require (not intoBuffer.empty ());
        // if already cached, return from cache. Note - even if only one element is in the Cache, that's enough to return
        // and not say 'eof'
        if (optional<size_t> o = ReadFromCache_ (intoBuffer)) {
            return intoBuffer.subspan (0, *o);
        }
        if (auto osz = Read_Slow_Case_ (intoBuffer, blockFlag)) {
            return intoBuffer.subspan (0, *osz);
        }
        Assert (blockFlag == NoDataAvailableHandling::eDontBlock); // Read_Slow_Case_ only returns nullopt (would block) in this case - if no data available
        return Common::StdCompat::unexpected<EWouldBlock>{EWouldBlock::kThe};
    }
    template <typename ELEMENT_TYPE>
    inline auto StreamReader<ELEMENT_TYPE>::ReadBlocking () -> optional<ElementType>
    {
        ElementType       e{};
        span<ElementType> r = ReadBlocking (span{&e, 1});
        return r.empty () ? optional<ElementType>{} : e;
    }
    template <typename ELEMENT_TYPE>
    inline auto StreamReader<ELEMENT_TYPE>::ReadBlocking (span<ElementType> intoBuffer) -> span<ElementType>
    {
        auto r = Read (intoBuffer, NoDataAvailableHandling::eBlockIfNoDataAvailable);
        Assert (r.has_value ()); // blocking reads never report would-block
        return *r;
    }
    template <typename ELEMENT_TYPE>
    auto StreamReader<ELEMENT_TYPE>::ReadBlocking (Memory::InlineBuffer<ElementType>* intoBuffer, ElementType upToSentinel) -> span<ElementType>
    {
        Require (intoBuffer->size () == 0);
        while (auto oe = ReadBlocking ()) {
            intoBuffer->push_back (*oe); // include the sentinel
            if (*oe == upToSentinel) {
                return span{intoBuffer->data (), intoBuffer->size () - 1}; // dont include the sentinel
            }
        }
        return span{intoBuffer->data (), intoBuffer->size ()};
    }
    template <typename ELEMENT_TYPE>
    inline auto StreamReader<ELEMENT_TYPE>::ReadNonBlocking (span<ElementType> intoBuffer)
        -> Common::StdCompat::expected<span<ElementType>, EWouldBlock>
    {
        // Debug::AssertExternallySynchronizedChecker::ReadContext declareContext{this->_fThisAssertExternallySynchronized};
        //        Require (IsOpen ()); // note - its OK for Write() side of input stream to be closed
        Require (not intoBuffer.empty ());
        return Read (intoBuffer, NoDataAvailableHandling::eDontBlock);
    }
    template <typename ELEMENT_TYPE>
    inline auto StreamReader<ELEMENT_TYPE>::Peek () -> optional<ElementType>
    {
        if (auto p = Peek1FromCache_ ()) [[likely]] { // usually will get hit - else default to standard algorithm
            return p;
        }
        SeekOffsetType saved  = fOffset_;
        auto           result = this->ReadBlocking ();
        fOffset_              = saved;
        return result;
    }
    template <typename ELEMENT_TYPE>
    inline auto StreamReader<ELEMENT_TYPE>::Peek (span<ElementType> intoBuffer) -> span<ElementType>
    {
        // @todo maybe able to better optimize this with peeks, and avoid seek
        SeekOffsetType saved  = fOffset_;
        auto           result = this->ReadBlocking (intoBuffer);
        fOffset_              = saved;
        return result;
    }
    template <typename ELEMENT_TYPE>
    inline SeekOffsetType StreamReader<ELEMENT_TYPE>::GetOffset () const
    {
        return fOffset_;
    }
    template <typename ELEMENT_TYPE>
    inline auto StreamReader<ELEMENT_TYPE>::Seek (SeekOffsetType offset, NoDataAvailableHandling blockFlag)
        -> Common::StdCompat::expected<SeekOffsetType, EWouldBlock>
    {
        if (offset > static_cast<SeekOffsetType> (numeric_limits<SignedSeekOffsetType>::max ())) [[unlikely]] {
            Execution::Throw (range_error{"seek"}); // no stream is that long
        }
        return Seek (Whence::eFromStart, static_cast<SignedSeekOffsetType> (offset), blockFlag);
    }
    template <typename ELEMENT_TYPE>
    inline SeekOffsetType StreamReader<ELEMENT_TYPE>::SeekBlocking (SeekOffsetType offset)
    {
        auto r = Seek (offset, NoDataAvailableHandling::eBlockIfNoDataAvailable);
        Assert (r.has_value ()); // a blocking seek never reports would-block
        return *r;
    }
    template <typename ELEMENT_TYPE>
    inline SeekOffsetType StreamReader<ELEMENT_TYPE>::SeekBlocking (Whence whence, SignedSeekOffsetType offset)
    {
        auto r = Seek (whence, offset, NoDataAvailableHandling::eBlockIfNoDataAvailable);
        Assert (r.has_value ()); // a blocking seek never reports would-block
        return *r;
    }
    template <typename ELEMENT_TYPE>
    inline auto StreamReader<ELEMENT_TYPE>::SeekNonBlocking (SeekOffsetType offset) -> Common::StdCompat::expected<SeekOffsetType, EWouldBlock>
    {
        return Seek (offset, NoDataAvailableHandling::eDontBlock);
    }
    template <typename ELEMENT_TYPE>
    inline auto StreamReader<ELEMENT_TYPE>::SeekNonBlocking (Whence whence, SignedSeekOffsetType offset)
        -> Common::StdCompat::expected<SeekOffsetType, EWouldBlock>
    {
        return Seek (whence, offset, NoDataAvailableHandling::eDontBlock);
    }
    template <typename ELEMENT_TYPE>
    auto StreamReader<ELEMENT_TYPE>::Seek (Whence whence, SignedSeekOffsetType offset, NoDataAvailableHandling blockFlag)
        -> Common::StdCompat::expected<SeekOffsetType, EWouldBlock>
    {
        // the underlying stream's seek is the same kind (blocking, or not) as this one
        auto                 seekUnderlying = [&] (Whence w, SignedSeekOffsetType o) { return fStrm_.Seek (w, o, blockFlag); };
        SignedSeekOffsetType target{};
        switch (whence) {
            case eFromCurrent:
                target = static_cast<SignedSeekOffsetType> (fOffset_) + offset;
                break;
            case eFromStart:
                target = offset;
                break;
            case eFromEnd:
                Require (fStrm_.IsSeekable ()); // on a stream that cannot seek the end is known only once the peer closes: finding it may wait indefinitely
                if (auto r = seekUnderlying (eFromEnd, offset); not r) { // throws, leaving this reader where it is, for an offset outside the stream
                    return r;
                }
                fOffset_ = fStrm_.GetOffset ();
                return fOffset_;
        }
        if (target < 0) [[unlikely]] {
            Execution::Throw (range_error{"seek"});
        }
        if (not fStrm_.IsSeekable ()) [[unlikely]] {
            // the underlying stream cannot seek, so this reader reads on, or goes back over what it cached
            auto seekTo = static_cast<SeekOffsetType> (target);
            if (seekTo < fOffset_) {
                Require (IsInCache_ (seekTo));
                fOffset_ = seekTo;
                return fOffset_;
            }
            SeekOffsetType                              savedOffset = fOffset_;
            Stroika_ATTRIBUTE_INDETERMINATE ElementType skipped[kDefaultReadBufferSize_];
            while (fOffset_ < seekTo) {
                auto r = Read (span{skipped, static_cast<size_t> (min<SeekOffsetType> (seekTo - fOffset_, kDefaultReadBufferSize_))}, blockFlag);
                if (not r) {
                    fOffset_ = savedOffset; // what was read stays cached, so a retry continues from there
                    return Common::StdCompat::unexpected<EWouldBlock>{EWouldBlock::kThe};
                }
                if (r->empty ()) {
                    fOffset_ = savedOffset;
                    Execution::Throw (range_error{"seek"}); // the stream ended before the target
                }
            }
            return fOffset_;
        }
        if (static_cast<SeekOffsetType> (target) > fFarthestReadInUnderlyingStream_) {
            // beyond what this reader has read, the underlying stream says whether the target is in it (it throws if not)
            if (auto r = seekUnderlying (eFromStart, target); not r) {
                return r;
            }
        }
        fOffset_ = static_cast<SeekOffsetType> (target);
        return fOffset_;
    }
    template <typename ELEMENT_TYPE>
    size_t StreamReader<ELEMENT_TYPE>::ReadAll (ElementType* intoStart, ElementType* intoEnd)
    {
        size_t elementsRead{};
        for (ElementType* readCursor = intoStart; readCursor < intoEnd;) {
            size_t eltsReadThisTime = ReadBlocking (span{readCursor, intoEnd}).size ();
            Assert (eltsReadThisTime <= static_cast<size_t> (intoEnd - readCursor));
            if (eltsReadThisTime == 0) {
                // irrevocable EOF
                break;
            }
            elementsRead += eltsReadThisTime;
            readCursor += eltsReadThisTime;
        }
        return elementsRead;
    }
    template <typename ELEMENT_TYPE>
    Characters::String StreamReader<ELEMENT_TYPE>::ReadLine ()
        requires (same_as<ELEMENT_TYPE, Characters::Character>)
    {
        Characters::StringBuilder result;
        while (optional<Characters::Character> c = ReadBlocking ()) {
            result.push_back (*c);
            if (*c == '\n') {
                break;
            }
            if (*c == '\r') {
                // if CR is followed by LF, that is part of the terminator too
                if (Peek () == Characters::Character{'\n'}) {
                    result.push_back (Memory::ValueOf (ReadBlocking ()));
                }
                break;
            }
        }
        return result.str ();
    }
    template <typename ELEMENT_TYPE>
    Traversal::Iterable<Characters::String> StreamReader<ELEMENT_TYPE>::ReadLines ()
        requires (same_as<ELEMENT_TYPE, Characters::Character>)
    {
        return Traversal::CreateGenerator<Characters::String> ([this] () -> optional<Characters::String> {
            Characters::String line = ReadLine ();
            if (line.empty ()) {
                return nullopt;
            }
            return line;
        });
    }
    template <typename ELEMENT_TYPE>
    inline optional<size_t> StreamReader<ELEMENT_TYPE>::AvailableToRead () const
    {
        if (fFarthestReadInUnderlyingStream_ > fOffset_) {
            return static_cast<size_t> (fFarthestReadInUnderlyingStream_ - fOffset_);
        }
        return fStrm_.AvailableToRead ();
    }
    template <typename ELEMENT_TYPE>
    inline optional<SeekOffsetType> StreamReader<ELEMENT_TYPE>::RemainingLength () const
    {
        if (auto underlyingRemaining = fStrm_.RemainingLength ()) {
            // the end, found from where the underlying stream is, which may be before or after fOffset_
            SeekOffsetType end = fStrm_.GetOffset () + *underlyingRemaining;
            return fOffset_ < end ? end - fOffset_ : 0;
        }
        return nullopt;
    }
    template <typename ELEMENT_TYPE>
    inline void StreamReader<ELEMENT_TYPE>::SynchronizeToUnderlyingStream ()
    {
        Require (fOptions_.fSynchronizeToUnderlyingStream);
        fStrm_.SeekBlocking (GetOffset ());
    }
    template <typename ELEMENT_TYPE>
    inline void StreamReader<ELEMENT_TYPE>::SynchronizeFromUnderlyingStream ()
    {
        fOffset_ = fStrm_.GetOffset ();
    }
    template <typename ELEMENT_TYPE>
    inline bool StreamReader<ELEMENT_TYPE>::IsAtEOF ()
    {
        if (fOffset_ < fFarthestReadInUnderlyingStream_) [[likely]] {
            return false; // not logically needed, but optimization
        }
        return not Peek ().has_value ();
    }
    template <typename ELEMENT_TYPE>
    inline optional<bool> StreamReader<ELEMENT_TYPE>::IsAtEOF (NoDataAvailableHandling blockFlag)
    {
        if (fOffset_ < fFarthestReadInUnderlyingStream_) [[likely]] {
            return false;
        }
        switch (blockFlag) {
            case NoDataAvailableHandling::eBlockIfNoDataAvailable:
                return not Peek ().has_value ();
            case NoDataAvailableHandling::eDontBlock:
                if (fStrm_.GetOffset () != fOffset_) {
                    fStrm_.SeekBlocking (fOffset_); // the underlying stream is not necessarily where this reader is
                }
                return fStrm_.IsAtEOF (NoDataAvailableHandling::eDontBlock);
            default:
                AssertNotReached ();
                return nullopt;
        }
    }
    template <typename ELEMENT_TYPE>
    inline auto StreamReader<ELEMENT_TYPE>::Peek1FromCache_ () const -> optional<ElementType>
    {
        // first try last filled - generally will be the right one
        for (size_t i = fCacheBlockLastFilled_; i < std::size (fCacheBlocks_); ++i) {
            if (auto r = fCacheBlocks_[i].Peek1FromCache (this->fOffset_)) [[likely]] {
                return r;
            }
        }
        for (size_t i = 0; i < fCacheBlockLastFilled_; ++i) {
            if (auto r = fCacheBlocks_[i].Peek1FromCache (this->fOffset_)) {
                return r;
            }
        }
        return nullopt;
    }
    template <typename ELEMENT_TYPE>
    inline bool StreamReader<ELEMENT_TYPE>::IsInCache_ (SeekOffsetType offset) const
    {
        for (const CacheBlock_& b : fCacheBlocks_) {
            if (b.GetStart () <= offset and offset < b.GetEnd ()) {
                return true;
            }
        }
        return false;
    }
    template <typename ELEMENT_TYPE>
    inline auto StreamReader<ELEMENT_TYPE>::Read1FromCache_ () -> optional<ElementType>
    {
        // first try last filled - generally will be the right one
        for (size_t i = fCacheBlockLastFilled_; i < std::size (fCacheBlocks_); ++i) {
            if (auto r = fCacheBlocks_[i].Read1FromCache (&this->fOffset_)) [[likely]] {
                return r;
            }
        }
        for (size_t i = 0; i < fCacheBlockLastFilled_; ++i) {
            if (auto r = fCacheBlocks_[i].Read1FromCache (&this->fOffset_)) {
                return r;
            }
        }
        return nullopt;
    }
    template <typename ELEMENT_TYPE>
    optional<size_t> StreamReader<ELEMENT_TYPE>::ReadFromCache_ (span<ElementType> into)
    {
        // first try last filled - generally will be the right one
        for (size_t i = fCacheBlockLastFilled_; i < std::size (fCacheBlocks_); ++i) {
            if (auto r = fCacheBlocks_[i].ReadFromCache (&this->fOffset_, into)) {
                return r;
            }
        }
        for (size_t i = 0; i < fCacheBlockLastFilled_; ++i) {
            if (auto r = fCacheBlocks_[i].ReadFromCache (&this->fOffset_, into)) {
                return r;
            }
        }
        return nullopt;
    }
    template <typename ELEMENT_TYPE>
    void StreamReader<ELEMENT_TYPE>::FillCacheWith_ (SeekOffsetType s, span<InlineBufferElementType_> into)
    {
        // pingpong buffers
        // try not to overfill any one cache block, but if the amount being read will fit, append to the current cache block
        // dont start a new one
        size_t thisFillSize = into.size ();
        if (fCacheBlocks_[fCacheBlockLastFilled_].GetEnd () != this->fOffset_ or
            fCacheBlocks_[fCacheBlockLastFilled_].GetSize () + thisFillSize > kMaxBufferedChunkSize_) {
            ++fCacheBlockLastFilled_;
            if (fCacheBlockLastFilled_ >= std::size (fCacheBlocks_)) {
                fCacheBlockLastFilled_ = 0;
            }
        }
        fCacheBlocks_[fCacheBlockLastFilled_].FillCacheWith (s, into);
    }
    template <typename ELEMENT_TYPE>
    optional<size_t> StreamReader<ELEMENT_TYPE>::Read_Slow_Case_ (span<ElementType> into, NoDataAvailableHandling blockFlag)
    {
        Stroika_ATTRIBUTE_INDETERMINATE ElementType buf[kDefaultReadBufferSize_];
        if (fStrm_.GetOffset () != fOffset_) { // reading forward never differs, so a stream that cannot seek is never sought
            fStrm_.SeekBlocking (fOffset_);
        }
        if (auto o = fStrm_.Read (buf, blockFlag)) {
            size_t nRecordsRead = o->size ();
            if (nRecordsRead == 0) {
                // not much point in caching - at eof
                return 0;
            }
            fFarthestReadInUnderlyingStream_ = max (fFarthestReadInUnderlyingStream_, fStrm_.GetOffset ());
            FillCacheWith_ (fOffset_, Memory::SpanBytesCast<span<InlineBufferElementType_>> (span{buf, nRecordsRead}));
            return Memory::ValueOf (ReadFromCache_ (into)); // we just cached bytes a the right offset so this must succeed
        }
        // the upstream read reported would-block
        Assert (blockFlag == NoDataAvailableHandling::eDontBlock);
        return nullopt;
    }

    /*
     ********************************************************************************
     ***************************** DEPRECATED BELOW *********************************
     ********************************************************************************
     */

    template <typename ELEMENT_TYPE>
    inline auto StreamReader<ELEMENT_TYPE>::ReadOrThrow (span<ElementType> intoBuffer, NoDataAvailableHandling blockFlag) -> span<ElementType>
    {
        return Execution::ThrowIfFailed (Read (intoBuffer, blockFlag));
    }
    template <typename ELEMENT_TYPE>
    inline SeekOffsetType StreamReader<ELEMENT_TYPE>::Seek (SeekOffsetType offset)
    {
        return SeekBlocking (offset);
    }
    template <typename ELEMENT_TYPE>
    inline SeekOffsetType StreamReader<ELEMENT_TYPE>::Seek (Whence whence, SignedSeekOffsetType offset)
    {
        return SeekBlocking (whence, offset);
    }

}
