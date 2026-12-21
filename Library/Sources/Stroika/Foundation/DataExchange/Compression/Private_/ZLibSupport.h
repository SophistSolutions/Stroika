/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#include "Stroika/Foundation/StroikaPreComp.h"

#include "Stroika/Foundation/Characters/Format.h"
#include "Stroika/Foundation/DataExchange/BadFormatException.h"
#include "Stroika/Foundation/Debug/AssertExternallySynchronizedChecker.h"
#include "Stroika/Foundation/Execution/FeatureNotSupportedException.h"
#include "Stroika/Foundation/Streams/EOFException.h"

#include "Stroika/Foundation/DataExchange/Compression/Common.h"

#if qStroika_HasComponent_zlib
// SEE http://www.zlib.net/zlib_how.html
#include <zlib.h>
#endif

using std::byte;

using namespace Stroika::Foundation;
using namespace Stroika::Foundation::Characters;
using namespace Stroika::Foundation::DataExchange;
using namespace Stroika::Foundation::DataExchange::Compression;
using namespace Stroika::Foundation::Debug;
using namespace Stroika::Foundation::Streams;

#if qStroika_HasComponent_zlib
namespace Stroika::Foundation::DataExchange::Compression::Private_ {
    /*
     *  Throws for any err but Z_OK. Z_DATA_ERROR and Z_NEED_DICT say the input is not compressed data zlib can read - corrupt, of
     *  another format, or needing a preset dictionary (none is supported) - so they throw DataExchange::BadFormatException, with
     *  zlib's own description (zlibMsg, the z_stream's msg) where it gave one. The other errors are failures of zlib itself, or
     *  of how it was called.
     */
    inline void ThrowIfZLibErr_ (int err, const char* zlibMsg = nullptr)
    {
        if (err != Z_OK) [[unlikely]] {
            switch (err) {
                case Z_VERSION_ERROR: {
                    static const Execution::Exception<runtime_error> kException_{"ZLIB Z_VERSION_ERROR"sv};
                    Execution::Throw (kException_);
                }
                case Z_DATA_ERROR: {
                    if (zlibMsg != nullptr) {
                        Execution::Throw (DataExchange::BadFormatException{"Not valid compressed data: {}"_f(String::FromNarrowSDKString (zlibMsg))});
                    }
                    static const DataExchange::BadFormatException kException_{"Not valid compressed data (ZLIB Z_DATA_ERROR)"sv};
                    Execution::Throw (kException_);
                }
                case Z_NEED_DICT: {
                    static const DataExchange::BadFormatException kException_{"Not valid compressed data: it needs a preset dictionary"sv};
                    Execution::Throw (kException_);
                }
                case Z_STREAM_ERROR: {
                    static const Execution::Exception<runtime_error> kException_{"ZLIB Z_STREAM_ERROR"sv};
                    Execution::Throw (kException_);
                }
                case Z_ERRNO:
                    Execution::Throw (Execution::Exception<runtime_error>{"ZLIB Z_ERRNO (errno={})"_f(errno)});
                default:
                    Execution::Throw (Execution::Exception<runtime_error>{"ZLIB ERR {}"_f(err)});
            }
        }
    }

    struct BaseRep_ : public InputStream::IRep<byte> {
    private:
        static constexpr size_t CHUNK_ = 16384;
        static_assert (CHUNK_ <= Decompress::kSourceLookBack); // GiveBackUnconsumedInput_ seeks back over what is left of fInBuf_

    public:
        Streams::InputStream::Ptr<byte> fInStream_; // consider wrapping in StreamReader for efficiency sake - maybe unhelpful due to CHUNK logic below
        z_stream                                    fZStream_{};
        Stroika_ATTRIBUTE_INDETERMINATE_MEMBER byte fInBuf_[CHUNK_]; // written before read
        SeekOffsetType                              _fSeekOffset{};
        optional<byte> _fNextOutputByte_; // 'cached' next output byte - if not nullopt - magic needed to make AvailableToRead
        bool _fAtEndOfZLibStream_{false}; // zlib reported Z_STREAM_END: at EOF, whatever bytes follow in the source are left unread
        // not first: @see qCompilerAndStdLib_NO_UNIQUE_ADDR_REALLYREALLY_Buggy
        Stroika_ATTRIBUTE_NO_UNIQUE_ADDRESS Debug::AssertExternallySynchronizedChecker fThisAssertExternallySynchronized_;

        bool _fDecompressing_;      // when true, the source ending before zlib reports Z_STREAM_END is an error (truncated input)
        bool _fCombineMembers_;     // when true, a gzip member ending is followed by the next member, if the bytes after it start one
        bool _fMemberEnded_{false}; // a gzip member ended, and whether another follows is not yet decided

        BaseRep_ (const Streams::InputStream::Ptr<byte>& in, bool decompressing, bool combineMembers = false)
            : fInStream_{in}
            , _fDecompressing_{decompressing}
            , _fCombineMembers_{combineMembers}
        {
        }
        virtual ~BaseRep_ () = default;
        virtual bool IsSeekable () const override
        {
            return false; // SHOULD allow seekable IFF src is seekable, but tricky because of internal state in compress/decompress library - not sure how to update/manage
        }
        virtual void CloseRead () override
        {
            AssertExternallySynchronizedChecker::WriteContext declareContext{fThisAssertExternallySynchronized_};
            if (fInStream_ != nullptr) {
                fInStream_.Close ();
                fInStream_ = nullptr;
            }
            Assert (fInStream_ == nullptr);
            Ensure (not IsOpenRead ());
        }
        virtual bool IsOpenRead () const override
        {
            AssertExternallySynchronizedChecker::ReadContext declareContext{fThisAssertExternallySynchronized_};
            return fInStream_ != nullptr;
        }
        virtual SeekOffsetType GetReadOffset () const override
        {
            Require (IsOpenRead ());
            AssertExternallySynchronizedChecker::ReadContext declareContext{fThisAssertExternallySynchronized_};
            return _fSeekOffset;
        }
        // The compressed data ended inside fInBuf_: leave a seekable source just after it. An unseekable source cannot take them back,
        // so it is left somewhere past the end (see Compression/Common.h).
        void GiveBackUnconsumedInput_ ()
        {
            if (fZStream_.avail_in != 0 and fInStream_.IsSeekable ()) {
                fInStream_.SeekBlocking (Whence::eFromCurrent, -static_cast<SignedSeekOffsetType> (fZStream_.avail_in));
                fZStream_.avail_in = 0;
            }
        }
        // A gzip member ended: see if the bytes after it start another (1f 8b). If so zlib goes on with it, else the stream ends there,
        // leaving the bytes (a seekable source is sought back over them). Returns false if it would block (eDontBlock) - call again.
        bool DecideNextMember_ (NoDataAvailableHandling blockFlag)
        {
            Assert (_fMemberEnded_ and not _fAtEndOfZLibStream_);
            if (fZStream_.avail_in < 2) {
                // gather at least 2 bytes into the start of fInBuf_, keeping what zlib has not consumed
                if (fZStream_.avail_in != 0 and fZStream_.next_in != reinterpret_cast<Bytef*> (begin (fInBuf_))) {
                    ::memmove (begin (fInBuf_), fZStream_.next_in, fZStream_.avail_in);
                }
                fZStream_.next_in = reinterpret_cast<Bytef*> (begin (fInBuf_));
                while (fZStream_.avail_in < 2) {
                    if (blockFlag == NoDataAvailableHandling::eDontBlock and fInStream_.AvailableToRead () == nullopt) {
                        return false;
                    }
                    size_t n = fInStream_.ReadBlocking (span{fInBuf_}.subspan (fZStream_.avail_in)).size ();
                    if (n == 0) {
                        break; // source at EOF
                    }
                    fZStream_.avail_in += static_cast<uInt> (n);
                }
            }
            _fMemberEnded_ = false;
            if (fZStream_.avail_in >= 2 and fZStream_.next_in[0] == 0x1f and fZStream_.next_in[1] == 0x8b) {
                ThrowIfZLibErr_ (::inflateReset (&fZStream_));
            }
            else {
                _fAtEndOfZLibStream_ = true;
                GiveBackUnconsumedInput_ ();
            }
            return true;
        }
        // return number of bytes definitely copied into intoBuffer, else nullopt on would-block
        template <invocable<bool> PROCESS>
        optional<size_t> PullEnufForDeflate1Byte_ (NoDataAvailableHandling blockFlag, span<byte> intoBuffer, PROCESS processInputZLibFunction)
        {
            Assert (_fNextOutputByte_ == nullopt); // already handled
            AssertExternallySynchronizedChecker::WriteContext declareContext{fThisAssertExternallySynchronized_};
            if (_fAtEndOfZLibStream_) {
                return 0;
            }
        Again:
            if (_fMemberEnded_) {
                if (not DecideNextMember_ (blockFlag)) {
                    return nullopt;
                }
                if (_fAtEndOfZLibStream_) {
                    return 0;
                }
            }
            if (blockFlag == NoDataAvailableHandling::eDontBlock and fZStream_.avail_in == 0 and fInStream_.AvailableToRead () == nullopt) {
                // if non-blocking call, no data pre-available in zstream, and nothing in upstream, NoDataAvailable!
                // note MAY not be enuf in zbuf to read a full byte of output, but OK - will come back here
                return nullopt;
            }
            if (fZStream_.avail_in == 0) {
                Assert (std::size (fInBuf_) < numeric_limits<uInt>::max ());
                fZStream_.avail_in = static_cast<uInt> (fInStream_.ReadBlocking (span{fInBuf_}).size ()); // blocking read always OK by the time we get here
                fZStream_.next_in = reinterpret_cast<Bytef*> (begin (fInBuf_));
            }
            bool isAtSrcEOF = fZStream_.avail_in == 0;

            ptrdiff_t outBufSize = intoBuffer.size ();

            fZStream_.avail_out = static_cast<uInt> (outBufSize);
            fZStream_.next_out  = reinterpret_cast<Bytef*> (intoBuffer.data ());
            int ret;
            switch (ret = processInputZLibFunction (isAtSrcEOF)) {
                case Z_OK:
                    break;
                case Z_STREAM_END:
                    if (_fCombineMembers_) {
                        _fMemberEnded_ = true;
                    }
                    else {
                        _fAtEndOfZLibStream_ = true;
                        GiveBackUnconsumedInput_ ();
                    }
                    break;
                case Z_BUF_ERROR:
                    if (_fDecompressing_ and isAtSrcEOF) {
                        Execution::Throw (Streams::EOFException{Streams::ePartialRead}); // source ended inside the compressed data
                    }
                    [[fallthrough]];
                default:
                    ThrowIfZLibErr_ (ret, fZStream_.msg);
            }
            ptrdiff_t pulledOut = outBufSize - fZStream_.avail_out;
            Assert (pulledOut <= outBufSize);
            if (pulledOut == 0 and _fMemberEnded_) {
                goto Again; // nothing produced by that member's end: decide now about the next
            }
            if (pulledOut == 0 and not isAtSrcEOF and not _fAtEndOfZLibStream_) {
                goto Again;
            }
            if (pulledOut == 0 and isAtSrcEOF and not _fAtEndOfZLibStream_ and _fDecompressing_) {
                Execution::Throw (Streams::EOFException{Streams::ePartialRead}); // source ended inside the compressed data
            }
            return pulledOut;
        }
        template <invocable<bool> PROCESS>
        optional<size_t> _Available2Read (PROCESS processInputZLibFunction)
        {
            Require (IsOpenRead ());
            AssertExternallySynchronizedChecker::WriteContext declareContext{fThisAssertExternallySynchronized_};
            if (_fNextOutputByte_) {
                return 1;
            }
            byte tmp;
            auto pulledButMustCache = PullEnufForDeflate1Byte_ (NoDataAvailableHandling::eDontBlock, span{&tmp, 1}, processInputZLibFunction);
            if (pulledButMustCache) {
                if (*pulledButMustCache == 0) {
                    return 0;
                }
                else {
                    Assert (*pulledButMustCache == 1);
                    _fNextOutputByte_ = tmp;
                    return 1;
                }
            }
            else {
                return nullopt;
            }
        }
        template <invocable<bool> PROCESS>
        Common::StdCompat::expected<span<byte>, Streams::EWouldBlock> _Read (span<byte> intoBuffer, NoDataAvailableHandling blockFlag,
                                                                             PROCESS processInputZLibFunction)
        {
            Require (not intoBuffer.empty ()); // API rule for streams
            Require (IsOpenRead ());
            AssertExternallySynchronizedChecker::WriteContext declareContext{fThisAssertExternallySynchronized_};
            if (_fNextOutputByte_) {
                intoBuffer[0]     = *_fNextOutputByte_;
                _fNextOutputByte_ = nullopt;
                // OK to just return now, but see if we can be more efficient, and grab a bit more
                if (intoBuffer.size () > 1) {
                    if (auto o = PullEnufForDeflate1Byte_ (NoDataAvailableHandling::eDontBlock, intoBuffer.subspan (1), processInputZLibFunction)) {
                        size_t pulledOut = *o + 1;
                        _fSeekOffset += pulledOut;
                        return intoBuffer.subspan (0, pulledOut);
                    }
                }
                _fSeekOffset++;
                return intoBuffer.subspan (0, 1);
            }
            if (auto o = PullEnufForDeflate1Byte_ (blockFlag, intoBuffer, processInputZLibFunction)) {
                size_t pulledOut = *o;
                _fSeekOffset += pulledOut;
                return intoBuffer.subspan (0, pulledOut);
            }
            else {
                return Common::StdCompat::unexpected<Streams::EWouldBlock>{Streams::EWouldBlock::kThe};
            }
        }
    };
    struct DeflateRep_ final : BaseRep_, Memory::UseBlockAllocationIfAppropriate<DeflateRep_> {
        Compress::Options fOptions_;
        DeflateRep_ (const Streams::InputStream::Ptr<byte>& in, Compress::Options o, bool useGZip)
            : BaseRep_{in, false}
            , fOptions_{o}
        {
            Require (not o.fCompressionLevel.has_value () or (0 <= o.fCompressionLevel and o.fCompressionLevel <= 1));
            int level = o.fCompressionLevel ? Z_BEST_SPEED + Math::Round<int> (*o.fCompressionLevel * (Z_BEST_COMPRESSION - Z_BEST_SPEED))
                                            : Z_DEFAULT_COMPRESSION;
            Assert (level == Z_DEFAULT_COMPRESSION or (Z_BEST_SPEED <= level and level <= Z_BEST_COMPRESSION));
            if (useGZip) {
                constexpr int kWindowBits = 15 + 16; // 16 => gzip - https://zlib.net/manual.html#Advanced
                constexpr int kMemLevel   = 8;       // default
                ThrowIfZLibErr_ (::deflateInit2 (&fZStream_, level, Z_DEFLATED, kWindowBits, kMemLevel, Z_DEFAULT_STRATEGY));
            }
            else {
                ThrowIfZLibErr_ (::deflateInit (&fZStream_, level));
            }
        }
        virtual ~DeflateRep_ ()
        {
            // deflateEnd reports Z_DATA_ERROR when the stream is freed before all its input was consumed and output drained, which is fine here
            int rc = ::deflateEnd (&fZStream_);
            Verify (rc == Z_OK or rc == Z_DATA_ERROR);
        }
        virtual optional<size_t> AvailableToRead () override
        {
            AssertExternallySynchronizedChecker::WriteContext declareContext{fThisAssertExternallySynchronized_};
            return _Available2Read ([this] (bool isEOF) { return DoProcess_ (isEOF); });
        }
        virtual optional<SeekOffsetType> RemainingLength () override
        {
            return nullopt; // generally cannot tell without side-effects on input stream
        }
        virtual Common::StdCompat::expected<span<byte>, Streams::EWouldBlock> Read (span<byte> intoBuffer, NoDataAvailableHandling blockFlag) override
        {
            AssertExternallySynchronizedChecker::WriteContext declareContext{fThisAssertExternallySynchronized_};
            return _Read (intoBuffer, blockFlag, [this] (bool isEOF) { return DoProcess_ (isEOF); });
        }
        int DoProcess_ (bool isEOF)
        {
            AssertExternallySynchronizedChecker::WriteContext declareContext{fThisAssertExternallySynchronized_};
            return ::deflate (&fZStream_, isEOF ? Z_FINISH : Z_NO_FLUSH);
        }
    };
    struct InflateRep_ final : BaseRep_, Memory::UseBlockAllocationIfAppropriate<InflateRep_> {
        InflateRep_ (const Streams::InputStream::Ptr<byte>& in, bool gzip, bool combineMembers)
            : BaseRep_{in, true, combineMembers}
        {
            // see http://zlib.net/manual.html  for meaning of params and http://www.lemoda.net/c/zlib-open-read/ for example
            constexpr int windowBits       = 15;
            constexpr int ENABLE_ZLIB_GZIP = 32;
            ThrowIfZLibErr_ (::inflateInit2 (&fZStream_, windowBits | (gzip ? ENABLE_ZLIB_GZIP : 0)));
        }
        virtual ~InflateRep_ ()
        {
            AssertExternallySynchronizedChecker::WriteContext declareContext{fThisAssertExternallySynchronized_};
            Verify (::inflateEnd (&fZStream_) == Z_OK);
        }
        virtual optional<size_t> AvailableToRead () override
        {
            AssertExternallySynchronizedChecker::WriteContext declareContext{fThisAssertExternallySynchronized_};
            return _Available2Read ([this] (bool isEOF) { return DoProcess_ (isEOF); });
        }
        virtual optional<SeekOffsetType> RemainingLength () override
        {
            return nullopt; // generally cannot tell without side-effects on input stream
        }
        virtual Common::StdCompat::expected<span<byte>, Streams::EWouldBlock> Read (span<byte> intoBuffer, NoDataAvailableHandling blockFlag) override
        {
            AssertExternallySynchronizedChecker::WriteContext declareContext{fThisAssertExternallySynchronized_};
            return _Read (intoBuffer, blockFlag, [this] (bool isEOF) { return DoProcess_ (isEOF); });
        }
        int DoProcess_ ([[maybe_unused]] bool isEOF)
        {
            return ::inflate (&fZStream_, Z_NO_FLUSH);
        }
    };
}
#endif
