/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#include "Stroika/Foundation/Characters/String.h"
#include "Stroika/Foundation/Characters/StringBuilder.h"
#include "Stroika/Foundation/Memory/StackBuffer.h"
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
    optional<size_t> StreamReader<ELEMENT_TYPE>::CacheBlock_::ReadFromCache (SeekOffsetType* actualOffset, span<ElementType> into) const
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
    inline auto StreamReader<ELEMENT_TYPE>::CacheBlock_::CachedFrom (SeekOffsetType actualOffset) const -> span<const ElementType>
    {
        if (fCacheWindowBufStart_ <= actualOffset and actualOffset < GetEnd ()) {
            span<const InlineBufferElementType_> held{fCacheWindowBuf_.data (), fCacheWindowBuf_.size ()};
            // the buffer holds each element as an InlineBufferElementType_ of the same size (e.g. a Character as its char32_t)
            return Memory::SpanBytesCast<span<const ElementType>> (held.subspan (static_cast<size_t> (actualOffset - fCacheWindowBufStart_)));
        }
        return {};
    }
    template <typename ELEMENT_TYPE>
    void StreamReader<ELEMENT_TYPE>::CacheBlock_::FillCacheWith (SeekOffsetType s, span<InlineBufferElementType_> into, size_t maxSize)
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
                fCacheWindowBuf_.reserve (maxSize);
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
                                              StreamReaderSupport::UnreadFlag unread, const StreamReaderSupport::Options& options)
        : fStrm_{underlyingReadFromStreamAdopted}
        , fUnread_{unread}
        , fOptions_{options}
        , fOffset_{underlyingReadFromStreamAdopted.GetOffset ()}
        , fStartOffset_{fOffset_}
        , fMaxBlockSize_{underlyingReadFromStreamAdopted.IsSeekable ()
                             ? kMaxBufferedChunkSize_
                             : clamp<size_t> (options.fLookBack.value_or (numeric_limits<size_t>::max ()) / 4, kMaxBufferedChunkSize_, 16 * kMaxBufferedChunkSize_)}
    {
        Require (underlyingReadFromStreamAdopted.IsSeekable () or unread == eDiscardUnread);
    }
    template <typename ELEMENT_TYPE>
    StreamReader<ELEMENT_TYPE>::~StreamReader ()
    {
        if (fUnread_ == eGiveBackUnread and fStrm_.IsOpen ()) { // a closed stream cannot be sought, and there is nothing left to synchronize
            IgnoreExceptionsForCall (this->SynchronizeToUnderlyingStream ())
        }
    }
    template <typename ELEMENT_TYPE>
    inline StreamReaderSupport::UnreadFlag StreamReader<ELEMENT_TYPE>::GetUnreadFlag () const
    {
        return fUnread_;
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
        // It is nearly always in the block last filled. Looking in just that one lets every compiler make this fast (a loop over the blocks
        // does not); and the full read, below, looks in them all.
        if (auto r = fCacheBlocks_[fCacheBlockLastFilled_].Read1FromCache (&fOffset_)) [[likely]] {
            return r;
        }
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
        while (true) {
            // through the sentinel, or as far as the cache holds the elements before it
            span<const ElementType> run = ReadThrough_ ([=] (const ElementType& e) { return e == upToSentinel; });
            if (run.empty ()) {
                break; // EOF
            }
            intoBuffer->push_back (run); // include the sentinel
            if (run.back () == upToSentinel) {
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
                if (not fStrm_.IsSeekable ()) [[unlikely]] {
                    auto end = FindEndOfUnseekable_ (blockFlag);
                    if (not end) {
                        return end;
                    }
                    target = static_cast<SignedSeekOffsetType> (*end) + offset;
                    break;
                }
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
            return SeekUnseekable_ (static_cast<SeekOffsetType> (target), blockFlag);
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
    Characters::String StreamReader<ELEMENT_TYPE>::ReadAll (size_t upTo)
        requires (same_as<ELEMENT_TYPE, Characters::Character>)
    {
        Require (upTo >= 1);
        Characters::StringBuilder result;
        for (size_t nEltsLeft = upTo; nEltsLeft > 0;) {
            Stroika_ATTRIBUTE_INDETERMINATE Characters::Character buf[16 * 1024];
            size_t                                                n = ReadBlocking (span{buf}.first (min (nEltsLeft, size (buf)))).size ();
            if (n == 0) {
                break; // irrevocable EOF
            }
            Assert (n <= nEltsLeft);
            nEltsLeft -= n;
            result.Append (span{buf, n});
        }
        return result;
    }
    template <typename ELEMENT_TYPE>
    Memory::BLOB StreamReader<ELEMENT_TYPE>::ReadAll (size_t upTo)
        requires (same_as<ELEMENT_TYPE, byte>)
    {
        Require (upTo >= 1);
        Memory::StackBuffer<byte> result;
        for (size_t nEltsLeft = upTo; nEltsLeft > 0;) {
            Stroika_ATTRIBUTE_INDETERMINATE byte buf[64 * 1024];
            size_t                               n = ReadBlocking (span{buf}.first (min (nEltsLeft, size (buf)))).size ();
            if (n == 0) {
                break; // irrevocable EOF
            }
            Assert (n <= nEltsLeft);
            nEltsLeft -= n;
            result.push_back (span{buf, n});
        }
        return Memory::BLOB{result};
    }
    template <typename ELEMENT_TYPE>
    template <typename ELEMENT_TYPE2, size_t EXTENT2_T>
    auto StreamReader<ELEMENT_TYPE>::ReadAll (span<ELEMENT_TYPE2, EXTENT2_T> intoBuffer) -> span<ElementType>
        requires (same_as<ELEMENT_TYPE, ELEMENT_TYPE2>)
    {
        Require (not intoBuffer.empty ());
        // a read may return fewer elements than asked for without prejudice about more being available, so keep reading until the buffer is full or EOF
        size_t elementsRead{};
        while (elementsRead < intoBuffer.size ()) {
            size_t eltsReadThisTime = ReadBlocking (intoBuffer.subspan (elementsRead)).size ();
            if (eltsReadThisTime == 0) {
                break; // irrevocable EOF
            }
            elementsRead += eltsReadThisTime;
        }
        return intoBuffer.subspan (0, elementsRead);
    }
    template <typename ELEMENT_TYPE>
    Characters::String StreamReader<ELEMENT_TYPE>::ReadLine ()
        requires (same_as<ELEMENT_TYPE, Characters::Character>)
    {
        Characters::StringBuilder result;
        while (true) {
            // through the next CR or LF, or as far as the cache holds the characters before it
            span<const Characters::Character> run = ReadThrough_ ([] (Characters::Character c) { return c == '\n' or c == '\r'; });
            if (run.empty ()) {
                break; // EOF
            }
            result.Append (run);
            if (run.back () == '\n') {
                break;
            }
            if (run.back () == '\r') {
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
            if (line.empty ()) [[unlikely]] {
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
        Require (fUnread_ == eGiveBackUnread);
        fStrm_.SeekBlocking (GetOffset ());
    }
    template <typename ELEMENT_TYPE>
    void StreamReader<ELEMENT_TYPE>::SynchronizeFromUnderlyingStream ()
    {
        fOffset_ = fStrm_.GetOffset ();
        // start afresh from there: what is cached may no longer be what the stream holds
        for (CacheBlock_& b : fCacheBlocks_) {
            CacheBlock_ emptied; // not CacheBlock_{}, which would first zero all its inline buffer
            b = std::move (emptied);
        }
        fCacheBlockLastFilled_ = 0;
        fOlderBlocks_.clear ();
        fFarthestReadInUnderlyingStream_ = fOffset_;
        fFarthestOffset_                 = fOffset_;
        fStartOffset_                    = fOffset_; // a stream that cannot seek cannot give back what came before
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
    bool StreamReader<ELEMENT_TYPE>::IsInCache_ (SeekOffsetType offset) const
    {
        for (const CacheBlock_& b : fCacheBlocks_) {
            if (b.GetStart () <= offset and offset < b.GetEnd ()) {
                return true;
            }
        }
        return FindOlderBlock_ (offset) != nullptr;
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
        if (fCacheBlocks_[fCacheBlockLastFilled_].GetEnd () != s or fCacheBlocks_[fCacheBlockLastFilled_].GetSize () + thisFillSize > fMaxBlockSize_) {
            ++fCacheBlockLastFilled_;
            if (fCacheBlockLastFilled_ >= std::size (fCacheBlocks_)) {
                fCacheBlockLastFilled_ = 0;
            }
            if (not fStrm_.IsSeekable ()) [[unlikely]] {
                // what the block about to be refilled holds cannot be read again from the stream
                KeepForLookBack_ (&fCacheBlocks_[fCacheBlockLastFilled_]);
            }
        }
        fCacheBlocks_[fCacheBlockLastFilled_].FillCacheWith (s, into, fMaxBlockSize_);
    }
    template <typename ELEMENT_TYPE>
    optional<size_t> StreamReader<ELEMENT_TYPE>::FillCacheFromStream_ (SeekOffsetType at, NoDataAvailableHandling blockFlag)
    {
        // read the next chunk of the underlying stream, from at, into the cache: the number of elements read (0 at EOF), or
        // nullopt if that would block
        Stroika_ATTRIBUTE_INDETERMINATE ElementType buf[kDefaultReadBufferSize_];
        if (fStrm_.GetOffset () != at) { // reading forward never differs, so a stream that cannot seek is never sought
            fStrm_.SeekBlocking (at);
        }
        auto o = fStrm_.Read (buf, blockFlag);
        if (not o) {
            Assert (blockFlag == NoDataAvailableHandling::eDontBlock); // the upstream read reported would-block
            return nullopt;
        }
        if (not o->empty ()) {
            fFarthestReadInUnderlyingStream_ = max (fFarthestReadInUnderlyingStream_, fStrm_.GetOffset ());
            FillCacheWith_ (at, Memory::SpanBytesCast<span<InlineBufferElementType_>> (*o));
        }
        return o->size ();
    }
    template <typename ELEMENT_TYPE>
    dont_inline optional<size_t> StreamReader<ELEMENT_TYPE>::Read_Slow_Case_ (span<ElementType> into, NoDataAvailableHandling blockFlag)
    {
        // out of line, so Read () - which calls this only when the cache misses - stays small enough to be inlined where it is called
        if (const CacheBlock_* b = FindOlderBlock_ (fOffset_)) [[unlikely]] {
            return b->ReadFromCache (&fOffset_, into); // over a stream that cannot seek, back before the ping-pong blocks
        }
        optional<size_t> n = FillCacheFromStream_ (fOffset_, blockFlag);
        if (not n or *n == 0) {
            return n; // would block, or at EOF: nothing to cache
        }
        return Memory::ValueOf (ReadFromCache_ (into)); // we just cached elements at the right offset so this must succeed
    }
    template <typename ELEMENT_TYPE>
    template <qCompilerAndStdLib_ConstraintDiffersInTemplateRedeclaration_BWA (predicate<ELEMENT_TYPE>) IS_LAST>
    auto StreamReader<ELEMENT_TYPE>::ReadThrough_ (IS_LAST isLast) -> span<const ElementType>
    {
        // the cached elements from the offset on, in the block holding it - looking where a read looks (@see ReadFromCache_ and
        // Read_Slow_Case_): in the ping-pong blocks, the last filled first, then in the look-back's older blocks
        auto cachedFromOffset = [this] () -> span<const ElementType> {
            for (size_t i = 0; i < std::size (fCacheBlocks_); ++i) {
                span<const ElementType> r = fCacheBlocks_[(fCacheBlockLastFilled_ + i) % std::size (fCacheBlocks_)].CachedFrom (fOffset_);
                if (not r.empty ()) {
                    return r;
                }
            }
            const CacheBlock_* b = FindOlderBlock_ (fOffset_);
            return b == nullptr ? span<const ElementType>{} : b->CachedFrom (fOffset_);
        };
        span<const ElementType> cached = cachedFromOffset ();
        if (cached.empty ()) {
            if (not Peek ().has_value ()) {
                return {}; // EOF
            }
            cached = cachedFromOffset (); // Peek () read through the cache, so it holds the offset now
            Assert (not cached.empty ());
        }
        auto last = find_if (cached.begin (), cached.end (), isLast);
        span<const ElementType> run = cached.first (last == cached.end () ? cached.size () : static_cast<size_t> (last - cached.begin ()) + 1);
        fOffset_ += run.size ();
        return run;
    }
    template <typename ELEMENT_TYPE>
    inline SeekOffsetType StreamReader<ELEMENT_TYPE>::LookBackStart_ () const
    {
        // the first offset the look-back must keep: fLookBack before the farthest point read - where the offset is, or was
        // before its last seek back
        SeekOffsetType farthest = max (fFarthestOffset_, fOffset_);
        if (fOptions_.fLookBack and farthest > *fOptions_.fLookBack) {
            return farthest - *fOptions_.fLookBack;
        }
        return 0;
    }
    template <typename ELEMENT_TYPE>
    auto StreamReader<ELEMENT_TYPE>::FindOlderBlock_ (SeekOffsetType offset) const -> const CacheBlock_*
    {
        if (fOlderBlocks_.empty () or offset >= fOlderBlocks_.back ().GetEnd ()) {
            return nullptr; // offset is past them all, as it is when the reader reads on from the farthest point read
        }
        // they are in order, one after another: only the last that starts at or before offset can hold it
        auto i = upper_bound (fOlderBlocks_.begin (), fOlderBlocks_.end (), offset,
                              [] (SeekOffsetType o, const CacheBlock_& b) { return o < b.GetStart (); });
        if (i == fOlderBlocks_.begin () or offset >= prev (i)->GetEnd ()) {
            return nullptr;
        }
        return &*prev (i);
    }
    template <typename ELEMENT_TYPE>
    void StreamReader<ELEMENT_TYPE>::KeepForLookBack_ (CacheBlock_* b)
    {
        // over a stream that cannot seek: b, a ping-pong block about to be refilled, moves to fOlderBlocks_ if the look-back still
        // needs what it holds; the older blocks it no longer needs go (all before b, so if b goes, they do too)
        Require (not fStrm_.IsSeekable ());
        SeekOffsetType keepFrom = LookBackStart_ ();
        fOlderBlocks_.erase (fOlderBlocks_.begin (), find_if (fOlderBlocks_.begin (), fOlderBlocks_.end (),
                                                              [=] (const CacheBlock_& ob) { return ob.GetEnd () > keepFrom; }));
        if (b->GetSize () != 0 and b->GetEnd () > keepFrom) {
            CacheBlock_ emptied; // not CacheBlock_{}, which would first zero all its inline buffer
            fOlderBlocks_.push_back (exchange (*b, std::move (emptied)));
        }
    }
    template <typename ELEMENT_TYPE>
    dont_inline auto StreamReader<ELEMENT_TYPE>::FindEndOfUnseekable_ (NoDataAvailableHandling blockFlag)
        -> Common::StdCompat::expected<SeekOffsetType, EWouldBlock>
    {
        Require (not fStrm_.IsSeekable ());
        if (optional<SeekOffsetType> remaining = fStrm_.RemainingLength ()) {
            return fStrm_.GetOffset () + *remaining;
        }
        // read on to the end, keeping what is read, the offset unchanged - so after EWouldBlock a retry goes on from there
        while (true) {
            optional<size_t> n = FillCacheFromStream_ (fStrm_.GetOffset (), blockFlag);
            if (not n) {
                return Common::StdCompat::unexpected<EWouldBlock>{EWouldBlock::kThe};
            }
            if (*n == 0) {
                return fStrm_.GetOffset ();
            }
        }
    }
    template <typename ELEMENT_TYPE>
    dont_inline auto StreamReader<ELEMENT_TYPE>::SeekUnseekable_ (SeekOffsetType target, NoDataAvailableHandling blockFlag)
        -> Common::StdCompat::expected<SeekOffsetType, EWouldBlock>
    {
        // the underlying stream cannot seek, so this reader goes back over what it kept, or reads on. Out of line (as
        // FindEndOfUnseekable_ is), so Seek () stays small over a stream that can seek
        Require (not fStrm_.IsSeekable ());
        if (target < fStartOffset_) [[unlikely]] {
            Execution::Throw (range_error{"seek"}); // the reader never read what is before where it started
        }
        if (target < fOffset_) {
            Require (target >= LookBackStart_ ());
            Assert (IsInCache_ (target));
            fFarthestOffset_ = max (fFarthestOffset_, fOffset_);
            fOffset_         = target;
            return fOffset_;
        }
        // keep what is read, and move the offset only once at the target: a seek that fails leaves it unchanged, and after
        // EWouldBlock a retry goes on from what was read
        while (fStrm_.GetOffset () < target) {
            optional<size_t> n = FillCacheFromStream_ (fStrm_.GetOffset (), blockFlag);
            if (not n) {
                return Common::StdCompat::unexpected<EWouldBlock>{EWouldBlock::kThe};
            }
            if (*n == 0) {
                Execution::Throw (range_error{"seek"}); // the stream ended before the target
            }
        }
        fOffset_ = target;
        return fOffset_;
    }

    /*
     ********************************************************************************
     ***************************** DEPRECATED BELOW *********************************
     ********************************************************************************
     */

    template <typename ELEMENT_TYPE>
    inline StreamReader<ELEMENT_TYPE>::StreamReader (const typename Streams::InputStream::Ptr<ElementType>& underlyingReadFromStreamAdopted)
        : StreamReader{underlyingReadFromStreamAdopted, eGiveBackUnread}
    {
    }

    template <typename ELEMENT_TYPE>
    inline auto StreamReader<ELEMENT_TYPE>::ReadOrThrow (span<ElementType> intoBuffer, NoDataAvailableHandling blockFlag) -> span<ElementType>
    {
        return Execution::ThrowIfFailed (Read (intoBuffer, blockFlag));
    }
    template <typename ELEMENT_TYPE>
    inline size_t StreamReader<ELEMENT_TYPE>::ReadAll (ElementType* intoStart, ElementType* intoEnd)
    {
        return ReadAll (span{intoStart, intoEnd}).size ();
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
