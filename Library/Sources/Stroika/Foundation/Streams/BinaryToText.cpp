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
#include "Stroika/Foundation/Memory/BLOB.h"
#include "Stroika/Foundation/Memory/BlockAllocated.h"
#include "Stroika/Foundation/Memory/InlineBuffer.h"
#include "Stroika/Foundation/Memory/StackBuffer.h"
#include "Stroika/Foundation/Streams/IterableToInputStream.h"

#include "BinaryToText.h"

using std::byte;

using namespace Stroika::Foundation;
using namespace Stroika::Foundation::Characters;
using namespace Stroika::Foundation::Execution;
using namespace Stroika::Foundation::Streams;
using namespace Stroika::Foundation::Streams::BinaryToText;

using Debug::AssertExternallySynchronizedChecker;
using Memory::InlineBuffer;
using Memory::StackBuffer;

namespace {
    class FromBinaryStreamBaseRep_ : public InputStream::IRep<Character> {
    public:
        FromBinaryStreamBaseRep_ (const InputStream::Ptr<byte>& src, const Characters::CodeCvt<>& charConverter)
            : _fSource{src}
            , _fCharConverter{charConverter}
        {
        }

    public:
        virtual bool IsSeekable () const override
        {
            return false; // but subclasses may implement seekability
        }
        virtual void CloseRead () override
        {
            if (_fSource != nullptr) {
                _fSource.Close ();
                _fSource = nullptr;
            }
            Ensure (not IsOpenRead ());
            Assert (_fSource == nullptr);
        }
        virtual bool IsOpenRead () const override
        {
            return _fSource != nullptr;
        }
        virtual optional<size_t> AvailableToRead () override
        {
            Require (IsOpenRead ());
            AssertExternallySynchronizedChecker::WriteContext declareContext{fThisAssertExternallySynchronized_};
            // only converting a character shows that one can be read without blocking - so convert one, and keep it for Read
            if (fPendingCharacters_.empty ()) {
                Character c;
                auto      converted = ConvertUpstream_ (span{&c, 1}, eDontBlock);
                if (not converted) {
                    return nullopt;
                }
                if (converted->empty ()) {
                    return 0; // the end of the input
                }
                fPendingCharacters_.Insert (0, c); // before any the conversion had no room for
            }
            return fPendingCharacters_.size ();
        }
        virtual optional<SeekOffsetType> RemainingLength () override
        {
            Require (IsOpenRead ());
            return nullopt; // possible, but not easy...
        }
        virtual Common::StdCompat::expected<span<Character>, EWouldBlock> Read (span<Character> intoBuffer, NoDataAvailableHandling blockFlag) override
        {
            Require (not intoBuffer.empty ());
            Require (IsOpenRead ());
            AssertExternallySynchronizedChecker::WriteContext declareContext{fThisAssertExternallySynchronized_};
            if (fPendingCharacters_.empty ()) {
                auto result = ConvertUpstream_ (intoBuffer, blockFlag);
                if (result) {
                    _fOffset += result->size ();
                }
                return result;
            }
            span<Character> result =
                Memory::CopyBytes (span{fPendingCharacters_}.subspan (0, min (intoBuffer.size (), fPendingCharacters_.size ())), intoBuffer);
            fPendingCharacters_.Remove (0, result.size ());
            _fOffset += result.size ();
            return result;
        }
        virtual SeekOffsetType GetReadOffset () const override
        {
            AssertExternallySynchronizedChecker::ReadContext declareContext{fThisAssertExternallySynchronized_};
            Require (IsOpenRead ());
            return _fOffset;
        }

    private:
        /*
         *  Read bytes from _fSource and convert them - at least one character, into intoBuffer: reporting would-block (the unexpected
         *  EWouldBlock) if that would block (with eDontBlock), and an empty span at the end of the input.
         *
         *  It reads no more bytes than intoBuffer has room for characters (each takes at least one), but to finish a character
         *  begun - one byte at a time. So it takes from _fSource nothing past the characters it converts but the first bytes of the
         *  next, which wait in fUnconvertedBytes_. Finishing a character into a buffer smaller than its bytes can make more
         *  characters than the buffer holds (an invalid byte and the one after it, each a character, with a replacement character
         *  set): those wait in fPendingCharacters_.
         *
         *  Input ending inside a character: its bytes are one more invalid character - a replacement character, or the exception
         *  CodeCvt throws (@see CodeCvt::Options::fInvalidCharacterReplacement).
         */
        Common::StdCompat::expected<span<Character>, EWouldBlock> ConvertUpstream_ (span<Character> intoBuffer, NoDataAvailableHandling blockFlag)
        {
            Require (fPendingCharacters_.empty ());
            // the bytes left over are this conversion's now; any it leaves go back
            StackBuffer<byte, 8 * 1024> bytes{span{fUnconvertedBytes_}};
            fUnconvertedBytes_.clear ();
            while (true) {
                size_t had = bytes.size ();
                bytes.GrowToSize_uninitialized (max (intoBuffer.size (), had + 1));
                auto read = _fSource.Read (span{bytes}.subspan (had), blockFlag);
                bytes.resize_uninitialized (had + (read ? read->size () : 0));
                if (not read) {
                    fUnconvertedBytes_.push_back (span{bytes});
                    return Common::StdCompat::unexpected<EWouldBlock>{EWouldBlock::kThe};
                }
                // into intoBuffer - but where finishing a character needed more bytes than that has room for characters, into one
                // with room for them all
                const bool             intoCallers = bytes.size () <= intoBuffer.size ();
                StackBuffer<Character> overflow;
                if (not intoCallers) {
                    overflow.resize_uninitialized (_fCharConverter.ComputeTargetCharacterBufferSize (bytes.size ()));
                }
                span<Character> target = intoCallers ? intoBuffer : span{overflow};
                Assert (_fCharConverter.ComputeTargetCharacterBufferSize (bytes.size ()) <= target.size ());
                span<Character> converted;
                if (read->empty ()) {
                    if (bytes.empty ()) {
                        return intoBuffer.subspan (0, 0); // the end of the input
                    }
                    converted = _fCharConverter.Bytes2Characters (span<const byte>{bytes}, target); // input ending inside a character
                }
                else {
                    span<const byte> remaining{bytes};
                    converted = _fCharConverter.Bytes2Characters (&remaining, target);
                    if (converted.empty ()) {
                        continue; // all part of one character, not yet whole
                    }
                    fUnconvertedBytes_.push_back (remaining);
                }
                if (intoCallers) {
                    return converted;
                }
                span<Character> result = Memory::CopyBytes (converted.subspan (0, min (intoBuffer.size (), converted.size ())), intoBuffer);
                fPendingCharacters_.push_back (converted.subspan (result.size ()));
                return result;
            }
        }

    protected:
        InputStream::Ptr<byte>               _fSource;
        const Characters::CodeCvt<Character> _fCharConverter;
        SeekOffsetType                       _fOffset{0};
        // not first: @see qCompilerAndStdLib_NO_UNIQUE_ADDR_REALLYREALLY_Buggy
        Stroika_ATTRIBUTE_NO_UNIQUE_ADDRESS Debug::AssertExternallySynchronizedChecker fThisAssertExternallySynchronized_;

    private:
        // bytes read from _fSource, not yet converted: the start of a character whose remaining bytes have not been read
        InlineBuffer<byte, 8> fUnconvertedBytes_;
        // characters converted, not yet returned - Read returns these first (@see ConvertUpstream_ and AvailableToRead)
        InlineBuffer<Character, 4> fPendingCharacters_;
    };

    class UnseekableBinaryStreamRep_ final : public FromBinaryStreamBaseRep_ {
        using inherited = FromBinaryStreamBaseRep_;

    public:
        UnseekableBinaryStreamRep_ (const InputStream::Ptr<byte>& src, const Characters::CodeCvt<char32_t>& charConverter)
            : inherited{src, charConverter}
        {
        }
    };

    /*
     *  Note this CAN be used with either a seekable or unseekable byte stream.
     *  But this always produces a SEEKABLE TextStream, so can be used to produce
     *  a seekable TextStream from a non-seekable binary stream.
     * 
     *  But note - it does this at the cost of KEEPING a copy of the entire stream in memory.
     */
    class CachingSeekableBinaryStreamRep_ final : public FromBinaryStreamBaseRep_ {
        using inherited = FromBinaryStreamBaseRep_;

    public:
        CachingSeekableBinaryStreamRep_ (const InputStream::Ptr<byte>& src, const Characters::CodeCvt<char32_t>& charConverter, Reader::ReadAhead readAhead)
            : FromBinaryStreamBaseRep_{src, charConverter}
            , fReadAheadAllowed_{readAhead == Reader::ReadAhead::eReadAheadAllowed}
        {
        }

    protected:
        virtual bool IsSeekable () const override
        {
            return true;
        }
        virtual optional<size_t> AvailableToRead () override
        {
            AssertExternallySynchronizedChecker::WriteContext declareContext{fThisAssertExternallySynchronized_};
            Require (IsOpenRead ());
            if (_fOffset < fCache_.size ()) {
                return static_cast<size_t> (fCache_.size () - _fOffset); // sought back over characters already read
            }
            return inherited::AvailableToRead ();
        }
        virtual Common::StdCompat::expected<span<Character>, EWouldBlock> Read (span<Character> intoBuffer, NoDataAvailableHandling blockFlag) override
        {
            Require (not intoBuffer.empty ());
            AssertExternallySynchronizedChecker::WriteContext declareContext{fThisAssertExternallySynchronized_};
            Require (IsOpenRead ());

            // if already cached, return from cache. Note - even if only one element is in the Cache, thats enough to return
            // and not say 'eof'
            if (_fOffset < fCache_.size ()) {
                // return data from cache
                size_t nToRead     = intoBuffer.size ();
                size_t nInBufAvail = fCache_.size () - static_cast<size_t> (_fOffset);
                nToRead            = min (nToRead, nInBufAvail);
                Assert (nToRead > 0);
                for (size_t i = 0; i < nToRead; ++i) {
                    intoBuffer[i] = fCache_[i + static_cast<size_t> (_fOffset)];
                }
                _fOffset += nToRead;
                return intoBuffer.subspan (0, nToRead);
            }

            // if not already cached, add to cache, and then return the data
            SeekOffsetType origOffset       = _fOffset;
            auto           pushIntoCacheBuf = [origOffset, this] (Character* bufStart, Character* bufEnd) {
                size_t n            = bufEnd - bufStart;
                size_t newCacheSize = static_cast<size_t> (origOffset + n);
                Assert (fCache_.size () == static_cast<size_t> (origOffset));
                Assert (newCacheSize > fCache_.size ());
                Containers::Support::ReserveTweaks::Reserve4AddN (fCache_, n);
                fCache_.resize_uninitialized (newCacheSize);
                for (size_t i = 0; i < n; ++i) {
                    fCache_[i + static_cast<size_t> (origOffset)] = bufStart[i];
                }
            };
            // if not a cache hit, use inherited Read (), and fill the cache.
            // If the calling read big enough, re-use that buffer.
            constexpr size_t kMinCachedReadSize_{512};
            if (intoBuffer.size () >= kMinCachedReadSize_ or not fReadAheadAllowed_) {
                auto result = inherited::Read (intoBuffer, blockFlag);
                if (not result) {
                    return result; // nothing available without blocking (@see InputStream::IRep::Read)
                }
                if (result->size () != 0) {
                    if (origOffset + result->size () > numeric_limits<size_t>::max ()) [[unlikely]] {
                        // size_t can be less bits than SeekOffsetType, in which case we cannot cahce all in RAM
                        Throw (range_error{"seek past max size for size_t"});
                    }
                    pushIntoCacheBuf (intoBuffer.data (), intoBuffer.data () + result->size ());
                }
                return result;
            }
            else {
                // if argument buffer not big enough, read into a temporary buffer
                constexpr size_t kUseCacheSize_ = 8 * kMinCachedReadSize_;
                Character        buf[kUseCacheSize_]; // use wchar_t and cast to Character* so we get this array uninitialized
                auto             readIntoBuf =
                    inherited::Read (span{reinterpret_cast<Character*> (std::begin (buf)), reinterpret_cast<Character*> (std::end (buf))}, blockFlag);
                if (not readIntoBuf) {
                    return Common::StdCompat::unexpected<EWouldBlock>{EWouldBlock::kThe}; // nothing available without blocking (@see InputStream::IRep::Read)
                }
                size_t n = min (intoBuffer.size (), readIntoBuf->size ());
                if (n != 0) {
                    if (origOffset + readIntoBuf->size () > numeric_limits<size_t>::max ()) [[unlikely]] {
                        // size_t can be less bits than SeekOffsetType, in which case we cannot cache all in RAM
                        Throw (range_error{"seek past max size for size_t"});
                    }
                    pushIntoCacheBuf (std::begin (buf), std::begin (buf) + readIntoBuf->size ());
                    (void)::memcpy (intoBuffer.data (), std::begin (buf), n * sizeof (Character));
                    _fOffset = origOffset + n;
                }
                return intoBuffer.subspan (0, n); // the caller's buffer: buf is local
            }
        }
        // on would-block, the characters read ahead stay cached and the offset is as it was
        virtual Common::StdCompat::expected<SeekOffsetType, EWouldBlock> SeekRead (Whence whence, SignedSeekOffsetType offset,
                                                                                   NoDataAvailableHandling blockFlag) override
        {
            static const auto                                 kException_ = range_error{"seek"};
            AssertExternallySynchronizedChecker::WriteContext declareContext{fThisAssertExternallySynchronized_};
            Require (IsOpenRead ());
            switch (whence) {
                case eFromStart: {
                    if (offset < 0) [[unlikely]] {
                        Throw (kException_);
                    }
                    if (auto r = SeekTo_ (static_cast<SeekOffsetType> (offset), blockFlag); not r) {
                        return r;
                    }
                } break;
                case eFromCurrent: {
                    Streams::SeekOffsetType       curOffset = _fOffset;
                    Streams::SignedSeekOffsetType newOffset = curOffset + offset;
                    if (newOffset < 0) [[unlikely]] {
                        Throw (kException_);
                    }
                    SeekOffsetType uNewOffset = static_cast<SeekOffsetType> (newOffset);
                    if (auto r = SeekTo_ (static_cast<size_t> (uNewOffset), blockFlag); not r) {
                        return r;
                    }
                } break;
                case eFromEnd: {
                    SeekOffsetType origOffset = _fOffset;
                    Character      c;
                    while (true) {
                        auto o = Read (span{&c, 1}, blockFlag);
                        if (not o) {
                            SeekBackwardTo_ (origOffset); // the characters read stay cached, the offset is as it was
                            return Common::StdCompat::unexpected<EWouldBlock>{EWouldBlock::kThe};
                        }
                        if (o->size () == 0) {
                            break; // read til EOF
                        }
                    }
                    Streams::SignedSeekOffsetType newOffset = static_cast<Streams::SignedSeekOffsetType> (_fOffset) + offset;
                    if (newOffset < 0 or newOffset > static_cast<Streams::SignedSeekOffsetType> (_fOffset)) [[unlikely]] {
                        SeekBackwardTo_ (origOffset);
                        Throw (kException_);
                    }
                    if (auto r = SeekTo_ (static_cast<SeekOffsetType> (newOffset), blockFlag); not r) {
                        return r; // cannot happen: the end was reached above, so seeking within what is cached
                    }
                } break;
            }
            return _fOffset;
        }

    private:
        Common::StdCompat::expected<SeekOffsetType, EWouldBlock> SeekFowardTo_ (SeekOffsetType offset, NoDataAvailableHandling blockFlag)
        {
            static const auto kException_ = range_error{"seek"};
            SeekOffsetType    origOffset  = _fOffset;
            // easy - keep reading
            while (_fOffset < offset) {
                Character c;
                auto      o = Read (span{&c, 1}, blockFlag);
                if (not o) {
                    SeekBackwardTo_ (origOffset); // the characters read stay cached, the offset is as it was
                    return Common::StdCompat::unexpected<EWouldBlock>{EWouldBlock::kThe};
                }
                if (o->size () == 0) [[unlikely]] {
                    SeekBackwardTo_ (origOffset); // the stream ends before offset: the characters read stay cached, the offset is as it was
                    Throw (kException_);
                }
            }
            Ensure (_fOffset == offset);
            return _fOffset;
        }
        void SeekBackwardTo_ (SeekOffsetType offset)
        {
            _fOffset = offset;
            // no need to adjust seekpos of base FromBinaryStreamBaseRep_ readpos, because that is always left at end of cache
        }
        Common::StdCompat::expected<SeekOffsetType, EWouldBlock> SeekTo_ (SeekOffsetType offset, NoDataAvailableHandling blockFlag)
        {
            if (offset > _fOffset) {
                if (auto r = SeekFowardTo_ (offset, blockFlag); not r) {
                    return r;
                }
            }
            else if (offset < _fOffset) {
                SeekBackwardTo_ (offset);
            }
            Ensure (_fOffset == offset);
            return _fOffset;
        }

    private:
        bool fReadAheadAllowed_{false};
        InlineBuffer<Character> fCache_; // Cache uses wchar_t instead of Character so can use resize_uninitialized () - requires is_trivially_constructible
        // @todo for larger streams, a different data structure than InlineBuffer would be appropriate - E.G. ChunkedArray! probably best.
    };
}

/*
 ********************************************************************************
 ********************** Streams::BinaryToText::Reader::New **********************
 ********************************************************************************
 */

namespace {
    auto New_ (const InputStream::Ptr<byte>& src, const Characters::CodeCvt<>& codeConverter, SeekableFlag seekable, Reader::ReadAhead readAhead)
        -> InputStream::Ptr<Character>
    {
        using Ptr = InputStream::Ptr<Character>;
        Ptr p = (seekable == SeekableFlag::eSeekable) ? Ptr{Memory::MakeSharedPtr<CachingSeekableBinaryStreamRep_> (src, codeConverter, readAhead)}
                                                      : Ptr{Memory::MakeSharedPtr<UnseekableBinaryStreamRep_> (src, codeConverter)};
        Ensure (p.IsSeekable () == (seekable == SeekableFlag::eSeekable));
        return p;
    }
}

namespace {
    // as src's byte order mark says, where src can seek and has one - leaving src past it; else ifNone
    Characters::CodeCvt<> CodeCvtFromByteOrderMarkOr_ (const InputStream::Ptr<byte>& src, const Characters::CodeCvt<>& ifNone)
    {
        using namespace Characters;
        if (src.IsSeekable ()) {
            const auto savedSeek = src.GetOffset ();
            byte       bomData[kMaxBOMSize];
            // whatever is there, up to the longest byte order mark: a text shorter than that may still begin with a shorter one
            if (optional<tuple<UnicodeExternalEncodings, size_t>> bomInfo = ReadByteOrderMark (src.ReadAll (span{bomData}))) {
                src.SeekBlocking (savedSeek + get<size_t> (*bomInfo));
                return CodeCvt<>{get<UnicodeExternalEncodings> (*bomInfo)};
            }
            src.SeekBlocking (savedSeek);
        }
        return ifNone;
    }
}

auto BinaryToText::Reader::New (const InputStream::Ptr<byte>& src, optional<SeekableFlag> seekable, ReadAhead readAhead) -> InputStream::Ptr<Character>
{
    return New (src, ByteOrderMarkOr{Characters::CodeCvt<>{Characters::UnicodeExternalEncodings::eUTF8}}, seekable, readAhead);
}

auto BinaryToText::Reader::New (const InputStream::Ptr<byte>& src, const ByteOrderMarkOr& ifNoByteOrderMark,
                                optional<SeekableFlag> seekable, ReadAhead readAhead) -> InputStream::Ptr<Character>
{
    return New (src, CodeCvtFromByteOrderMarkOr_ (src, ifNoByteOrderMark.fIfNone), seekable, readAhead);
}

auto BinaryToText::Reader::New (const InputStream::Ptr<byte>& src, const Characters::CodeCvt<>& codeConverter,
                                optional<SeekableFlag> seekable, ReadAhead readAhead) -> InputStream::Ptr<Character>
{
    if (seekable == nullopt) {
        seekable = src.IsSeekable () ? SeekableFlag::eSeekable : SeekableFlag::eNotSeekable;
    }
    return New_ (src, codeConverter, *seekable, readAhead);
}

DISABLE_COMPILER_MSC_WARNING_START (4996)
DISABLE_COMPILER_GCC_WARNING_START ("GCC diagnostic ignored \"-Wdeprecated-declarations\"");
DISABLE_COMPILER_CLANG_WARNING_START ("clang diagnostic ignored \"-Wdeprecated-declarations\"");
auto BinaryToText::Reader::New (const InputStream::Ptr<byte>& src, const optional<AutomaticCodeCvtFlags> codeCvtFlags,
                                optional<SeekableFlag> seekable, ReadAhead readAhead) -> InputStream::Ptr<Character>
{
    using namespace Characters;
    return New (src,
                ByteOrderMarkOr{codeCvtFlags == AutomaticCodeCvtFlags::eReadBOMAndIfNotPresentUseCurrentLocale
                                    ? CodeCvt<>{locale{}}
                                    : CodeCvt<>{UnicodeExternalEncodings::eUTF8}},
                seekable, readAhead);
}
DISABLE_COMPILER_MSC_WARNING_END (4996)
DISABLE_COMPILER_GCC_WARNING_END ("GCC diagnostic ignored \"-Wdeprecated-declarations\"");
DISABLE_COMPILER_CLANG_WARNING_END ("clang diagnostic ignored \"-Wdeprecated-declarations\"");

auto BinaryToText::Reader::New (const Traversal::Iterable<Character>& src) -> InputStream::Ptr<Character>
{
    InputStream::Ptr<Character> p = IterableToInputStream::New<Character> (src);
    Ensure (p.IsSeekable ());
    return p;
}

/*
 ********************************************************************************
 ************************* Streams::BinaryToText::Convert ***********************
 ********************************************************************************
 */

String BinaryToText::Convert (const Memory::BLOB& src)
{
    return BinaryToText::Reader::New (src).ReadAll ();
}
String BinaryToText::Convert (const Memory::BLOB& src, const ByteOrderMarkOr& ifNoByteOrderMark)
{
    return BinaryToText::Reader::New (src, ifNoByteOrderMark).ReadAll ();
}
String BinaryToText::Convert (const Memory::BLOB& src, const Characters::CodeCvt<>& codeConverter)
{
    return BinaryToText::Reader::New (src, codeConverter).ReadAll ();
}
DISABLE_COMPILER_MSC_WARNING_START (4996)
DISABLE_COMPILER_GCC_WARNING_START ("GCC diagnostic ignored \"-Wdeprecated-declarations\"");
DISABLE_COMPILER_CLANG_WARNING_START ("clang diagnostic ignored \"-Wdeprecated-declarations\"");
String BinaryToText::Convert (const Memory::BLOB& src, optional<AutomaticCodeCvtFlags> codeCvtFlags)
{
    return BinaryToText::Reader::New (src, codeCvtFlags).ReadAll ();
}
DISABLE_COMPILER_MSC_WARNING_END (4996)
DISABLE_COMPILER_GCC_WARNING_END ("GCC diagnostic ignored \"-Wdeprecated-declarations\"");
DISABLE_COMPILER_CLANG_WARNING_END ("clang diagnostic ignored \"-Wdeprecated-declarations\"");
