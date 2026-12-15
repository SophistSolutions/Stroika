/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#include "Stroika/Foundation/Debug/AssertExternallySynchronizedChecker.h"
#include "Stroika/Foundation/Memory/BlockAllocated.h"
#include "Stroika/Foundation/Streams/InputStreamDelegationHelper.h"

namespace Stroika::Foundation::Streams::ToSeekableInputStream {

    /*
     ********************************************************************************
     ****************** Streams::ToSeekableInputStream::New *************************
     ********************************************************************************
     */

    template <typename ELEMENT_TYPE>
    auto New (const Ptr<ELEMENT_TYPE>& in) -> Ptr<ELEMENT_TYPE>
    {
        using Debug::AssertExternallySynchronizedChecker;
        struct seekableWrapper final : InputStreamDelegationHelper<ELEMENT_TYPE> {

            using inherited = InputStreamDelegationHelper<ELEMENT_TYPE>;
            seekableWrapper (const Ptr<ELEMENT_TYPE>& in)
                : inherited{in}
                , fOffset_{in.GetOffset ()}
                , fCacheBaseOffset_{fOffset_}
            {
                Assert (not this->fRealIn.IsSeekable ()); // just to document that's why we're here!
            }
            virtual bool IsSeekable () const override
            {
                return true;
            }
            virtual optional<size_t> AvailableToRead () override
            {
                SeekOffsetType cacheEnd = fCacheBaseOffset_ + fCachedData_.size ();
                if (fCacheBaseOffset_ <= fOffset_ and fOffset_ < cacheEnd) [[unlikely]] {
                    Ensure (cacheEnd > fOffset_);
                    return static_cast<size_t> (cacheEnd - fOffset_);
                }
                return this->fRealIn.AvailableToRead ();
            }
            virtual optional<SeekOffsetType> RemainingLength () override
            {
                auto baseRemaining = this->fRealIn.RemainingLength ();
                if (baseRemaining) {
                    SeekOffsetType cacheEnd = fCacheBaseOffset_ + fCachedData_.size ();
                    Assert (fOffset_ <= cacheEnd);
                    baseRemaining = *baseRemaining + (cacheEnd - fOffset_); // if we have some cached data past current seek offset, add it too
                }
                return baseRemaining;
            }
            virtual optional<span<ELEMENT_TYPE>> Read (span<ELEMENT_TYPE> intoBuffer, NoDataAvailableHandling blockFlag) override
            {
                Require (not intoBuffer.empty ());
                AssertExternallySynchronizedChecker::WriteContext declareContext{fThisAssertExternallySynchronized_};
                /*
                 *  See if the request can be serviced from the cached data. If so, do so.
                 */
                SeekOffsetType cacheEnd = fCacheBaseOffset_ + fCachedData_.size ();
                if (fCacheBaseOffset_ <= fOffset_ and fOffset_ < cacheEnd) [[unlikely]] {
                    // copyCnt: both of these are upper bounds (elements cached from fOffset_ forward, and room in
                    // intoBuffer); so take the lesser
                    size_t copyCnt = min<size_t> (static_cast<size_t> (cacheEnd - fOffset_), intoBuffer.size ());
                    auto r = Memory::CopyBytes (span{fCachedData_}.subspan (static_cast<size_t> (fOffset_ - fCacheBaseOffset_), copyCnt), intoBuffer);
                    fOffset_ += copyCnt;
                    return r;
                }
                /*
                 *  If it cannot, accumulate any read data into the cache so it can be re-read.
                 */
                Assert (fOffset_ == inherited::fRealIn.GetOffset ()); // could be bug with this code or somebody else playing fast and loose, but use assert
                optional<span<ELEMENT_TYPE>> r = this->fRealIn.Read (intoBuffer, blockFlag);
                if (not r) {
                    return nullopt; // nothing available without blocking (@see InputStream::IRep::Read)
                }
                // cache it, and update our data structures; note easy, cuz fRealIn must be at matching seek offset
                fCachedData_.push_back (*r);
                fOffset_ += r->size ();
                return r;
            }
            virtual SeekOffsetType GetReadOffset () const override
            {
                AssertExternallySynchronizedChecker::ReadContext declareContext{fThisAssertExternallySynchronized_};
                return fOffset_;
            }
            virtual SeekOffsetType SeekRead (Whence whence, SignedSeekOffsetType offset) override
            {
                static const auto                                 kException_ = range_error{"seek"};
                AssertExternallySynchronizedChecker::WriteContext declareContext{fThisAssertExternallySynchronized_};
                switch (whence) {
                    case Whence::eFromStart: {
                        if (offset < 0) [[unlikely]] {
                            Execution::Throw (kException_);
                        }
                        SeekOffsetType newOffset = static_cast<SeekOffsetType> (offset);
                        Require (newOffset >= fCacheBaseOffset_); // as documented in New() code that creates this, we cannot seek back past where we started from
                        SeekOffsetType cacheEnd = fCacheBaseOffset_ + fCachedData_.size ();
                        while (newOffset > cacheEnd) {
                            // we must read and buffer/accumulate in the cache; note - because of how this code works, the
                            // fRealIn is always seeked to the end cached data.
                            byte someBuf[1024];
                            auto r = this->fRealIn.ReadBlocking (span{someBuf});
                            if (r.empty ()) [[unlikely]] {
                                // upstream is exhausted, so newOffset is past the end of the stream: no
                                // further data can ever arrive, and looping again would spin forever
                                Execution::Throw (kException_);
                            }
                            fCachedData_.push_back (r); // nb: an exception in this copy would cause fRealIn offset to be out of sync, but not sure what todo about it
                            cacheEnd = fCacheBaseOffset_ + fCachedData_.size ();
                        }
                        Assert (newOffset <= cacheEnd);
                        fOffset_ = newOffset;
                        return newOffset;
                    } break;
                    case eFromCurrent: {
                        return this->SeekRead (eFromStart, fOffset_ + offset);
                    } break;
                    case eFromEnd: {
                        if (auto remainingLength = this->RemainingLength ()) {
                            return this->SeekRead (eFromStart, fOffset_ + *remainingLength + offset);
                        }
                        else {
                            // implies seeking (fRealIn) to the end, and so reading everything, and then performing the desired seek
                            while (true) {
                                byte someBuf[8 * 1024];
                                auto r = this->fRealIn.ReadBlocking (span{someBuf});
                                fCachedData_.push_back (r); // nb: an exception in this copy would cause fRealIn offset to be out of sync, but not sure what todo about it
                                if (r.empty ()) {
                                    break;
                                }
                            }
                            SeekOffsetType realEnd = fCacheBaseOffset_ + fCachedData_.size ();
                            Assert (realEnd == this->fRealIn.GetOffset ());
                            return this->SeekRead (eFromStart, realEnd + offset);
                        }
                    } break;
                    default:
                        RequireNotReached ();
                        return 0;
                }
            }

        private:
            Memory::InlineBuffer<ELEMENT_TYPE>          fCachedData_;
            SeekOffsetType                              fOffset_{0}; // this rep's seek offset (as oppsed to that in fRealIn)
            SeekOffsetType                              fCacheBaseOffset_{0};
            Stroika_ATTRIBUTE_NO_UNIQUE_ADDRESS_VCFORCE Debug::AssertExternallySynchronizedChecker fThisAssertExternallySynchronized_;
        };
        if (in.IsSeekable ()) {
            return in;
        }
        else {
            return Ptr<ELEMENT_TYPE>{Memory::MakeSharedPtr<seekableWrapper> (in)};
        }
        return in;
    }

}
