/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#include "Stroika/Foundation/StroikaPreComp.h"

#include "Stroika/Foundation/Characters/CodeCvt.h"
#include "Stroika/Foundation/Characters/TextConvert.h"
#include "Stroika/Foundation/Containers/Support/ReserveTweaks.h"
#include "Stroika/Foundation/Debug/AssertExternallySynchronizedChecker.h"
#include "Stroika/Foundation/Execution/Common.h"
#include "Stroika/Foundation/Execution/OperationNotSupportedException.h"
#include "Stroika/Foundation/Memory/BlockAllocated.h"
#include "Stroika/Foundation/Memory/InlineBuffer.h"
#include "Stroika/Foundation/Memory/StackBuffer.h"
#include "Stroika/Foundation/Streams/BufferedInputStream.h"
#include "Stroika/Foundation/Streams/IterableToInputStream.h"

#include "TextToBinary.h"

using std::byte;

using namespace Stroika::Foundation;
using namespace Stroika::Foundation::Streams;
using namespace Stroika::Foundation::Streams::TextToBinary;

using Characters::String;
using Debug::AssertExternallySynchronizedChecker;
using Memory::InlineBuffer;
using Memory::StackBuffer;

namespace {
    class Rep_ final : public InputStream::IRep<byte>, public Memory::UseBlockAllocationIfAppropriate<Rep_> {
    public:
        Rep_ (const InputStream::Ptr<Character>& src)
            : fSrc_{src}
        {
        }

    protected:
        virtual bool IsSeekable () const override
        {
            // @todo https://github.com/SophistSolutions/Stroika/issues/1155 (STK-1028) - make optionally seekable
            return false; // avoid seekability at first cuz makes impl much more costly/complex
        }
        virtual void CloseRead () override
        {
            AssertExternallySynchronizedChecker::WriteContext declareContext{fThisAssertExternallySynchronized_};
            if (fSrc_ != nullptr) {
                fSrc_.Close ();
                fSrc_ = nullptr;
            }
            Ensure (not IsOpenRead ());
            Ensure (fSrc_ == nullptr);
        }
        virtual bool IsOpenRead () const override
        {
            return fSrc_ != nullptr;
        }
        virtual optional<size_t> AvailableToRead () override
        {
            Require (IsOpenRead ());
            AssertExternallySynchronizedChecker::WriteContext declareContext{fThisAssertExternallySynchronized_};
            // a count of bytes surely available, which is all AvailableToRead promises: each upstream character converts to at
            // least one byte, so this is exact for ASCII text and an undercount otherwise (as is the buffered bytes' count alone,
            // not counting upstream's). The exact count would mean converting the characters to see - not worth the cost, as a
            // caller reads into a buffer of its own size anyway, and what matters is whether any byte is available
            if (fSrcBufferedSpan_.size () > 0) {
                return fSrcBufferedSpan_.size ();
            }
            return fSrc_.AvailableToRead ();
        }
        virtual optional<SeekOffsetType> RemainingLength () override
        {
            Require (IsOpenRead ());
            return nullopt; // possible, but not easy...
        }
        virtual Common::StdCompat::expected<span<byte>, EWouldBlock> Read (span<byte> intoBuffer, NoDataAvailableHandling blockFlag) override
        {
            // NB: CURRENTLY HARDWIRE CONVERT TO UTF8- but later allow params to specify convert-to
            Require (IsOpenRead ());
            Require (not intoBuffer.empty ());
            AssertExternallySynchronizedChecker::WriteContext declareContext{fThisAssertExternallySynchronized_};
            // first see if any partially translated bytes to return
        Again:
            if (not fSrcBufferedSpan_.empty ()) [[unlikely]] {
                auto copiedIntoSpan = Memory::CopyBytes (fSrcBufferedSpan_.subspan (0, min (fSrcBufferedSpan_.size (), intoBuffer.size ())), intoBuffer);
                Assert (copiedIntoSpan.size () >= 1);
                fSrcBufferedSpan_ = fSrcBufferedSpan_.subspan (copiedIntoSpan.size ()); // skip copied bytes
                _fOffset += copiedIntoSpan.size ();
                return intoBuffer.subspan (0, copiedIntoSpan.size ());
            }
            // more likely - as many characters as surely fit in intoBuffer once converted, converted straight into it: a reader
            // of the bytes (a parser) gets the text in large pieces, not one character at a time. A buffer too small for one
            // character's bytes gets one character, converted into fSrcBufferedRawBytes_, and its bytes as asked (above)
            Assert (fSrcBufferedSpan_.empty ());
            constexpr size_t kMaxBytesPerCharacter_ = Characters::UTFConvert::ComputeTargetBufferSize<char8_t, Character> (1);
            Character        readBuf[2 * 1024];
            const size_t     nCharsToRead = clamp<size_t> (intoBuffer.size () / kMaxBytesPerCharacter_, 1, std::size (readBuf));
            if (auto o = fSrc_.GetRepRWRef ().Read (span{readBuf, nCharsToRead}, blockFlag)) {
                if (o->empty ()) {
                    // if we got here (Read worked, but returned zero characters), nothing in our buf, and nothing upstream - EOF
                    return span<byte>{};
                }
                if (intoBuffer.size () < kMaxBytesPerCharacter_) {
                    Assert (o->size () == 1);
                    fSrcBufferedSpan_ = Memory::SpanBytesCast<span<byte>> (Characters::UTFConvert::kThe.ConvertSpan (
                        Memory::ConstSpan (*o), Memory::SpanBytesCast<span<char8_t>> (span{fSrcBufferedRawBytes_})));
                    Assert (not fSrcBufferedSpan_.empty ()); // cuz at least one character
                    goto Again;                              // cuz it has data it can pull
                }
                span<byte> converted = Memory::SpanBytesCast<span<byte>> (
                    Characters::UTFConvert::kThe.ConvertSpan (Memory::ConstSpan (*o), Memory::SpanBytesCast<span<char8_t>> (intoBuffer)));
                _fOffset += converted.size ();
                return converted;
            }
            else {
                Assert (blockFlag == eDontBlock);
                return Common::StdCompat::unexpected<Streams::EWouldBlock>{Streams::EWouldBlock::kThe}; // nothing pre-read, and nothing available upstream, so nothing yet
            }
        }
        virtual SeekOffsetType GetReadOffset () const override
        {
            AssertExternallySynchronizedChecker::ReadContext declareContext{fThisAssertExternallySynchronized_};
            Require (IsOpenRead ());
            return _fOffset;
        }

    protected:
        InputStream::Ptr<Character> fSrc_;
        byte                        fSrcBufferedRawBytes_[4]; // not used directly, but always through fSrcBufferedSpan_
        span<byte>                  fSrcBufferedSpan_;
        SeekOffsetType              _fOffset{0};
        // last: @see qCompilerAndStdLib_NO_UNIQUE_ADDR_REALLYREALLY_Buggy
        Stroika_ATTRIBUTE_NO_UNIQUE_ADDRESS Debug::AssertExternallySynchronizedChecker fThisAssertExternallySynchronized_;
    };
}

/*
 ********************************************************************************
 *********************** Streams::TextToBinary::Reader::New *********************
 ********************************************************************************
 */

auto TextToBinary::Reader::New (const InputStream::Ptr<Character>& srcStream, optional<SeekableFlag> seekable) -> InputStream::Ptr<byte>
{
    auto result = InputStream::Ptr<byte>{Memory::MakeSharedPtr<Rep_> (srcStream)};
    // @todo - this could be more efficient by working embedding some of this logic into Rep_
    if (seekable == SeekableFlag::eSeekable) {
        result = BufferedInputStream::New (result, SeekableFlag::eSeekable);
        Ensure (result.IsSeekable ());
    }
    return result;
}

auto TextToBinary::Reader::New (const Traversal::Iterable<Character>& srcText) -> InputStream::Ptr<byte>
{
    // @todo - Could make this more efficient (by combining into one object) - but for now KISS
    auto result = New (IterableToInputStream::New<Character> (srcText), SeekableFlag::eSeekable);
    Ensure (result.IsSeekable ());
    return result;
}
