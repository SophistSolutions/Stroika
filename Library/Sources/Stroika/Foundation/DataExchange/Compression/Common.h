/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#ifndef _Stroika_Foundation_DataExchange_Compression_Common_h_
#define _Stroika_Foundation_DataExchange_Compression_Common_h_ 1

#include "Stroika/Foundation/StroikaPreComp.h"

#include "Stroika/Foundation/DataExchange/BadFormatException.h"
#include "Stroika/Foundation/Execution/Throw.h"
#include "Stroika/Foundation/Memory/BLOB.h"
#include "Stroika/Foundation/Streams/InputStream.h"

/**
 *  \file
 */

namespace Stroika::Foundation::DataExchange::Compression {

    using namespace Streams;
    using Memory::BLOB;

    /**
     */
    struct Stats {
        /**
         *  \brief compressed size / src data size
         *  
         *      0 is complete compression, and 1.0 is same size as original (can possibly be > 1.0)
         */
        optional<float> fCompression;
    };

    /**
     *  API NOT internally synchronized - use one at a time
     * 
     *  Reason Transform API not re-entrant is so you can optionally accumulate state, and return it only at the end.
     *  Would need to hook that state into Stream - or into instance of compressor - and that's intrinsically non-re-entrant.
     * 
     *  Could have done API so that inputStream was passed into New(). Didn't see any strong reason one way or the other.
     *  Could have named 'Transform' operator()() or used std::function - but again - no strong reasons one way or the other.
     * 
     *  \note - this API properly respects Stream 'blocking' - so if its upstream 'src' is not at EOF, attempts to read the
     *        result input stream may block or throw, or return nullopt (depending on which input stream api is called on the
     *        transformed stream).
     */
    struct IRep {
        virtual ~IRep () = default;
        /**
         *  \pre not ongoing transform on this instance. 
         *  If re-used, last transform must be completed, meaning EOF returned, or exception thrown.
         */
        virtual InputStream::Ptr<byte> Transform (const InputStream::Ptr<byte>& src) = 0;
        /**
         * return null (depends on implementation) or stats about current ongoing or last completed transformation.
         */
        virtual optional<Stats> GetStats () const = 0;
    };

    /**
     */
    struct Ptr : shared_ptr<IRep> {
        Ptr ()               = default;
        Ptr (const Ptr&)     = default;
        Ptr (Ptr&&) noexcept = default;
        Ptr (const shared_ptr<IRep>& s);
        Ptr (shared_ptr<IRep>&& s) noexcept;

        Ptr& operator= (const Ptr&) = default;
        Ptr& operator= (Ptr&&)      = default;

        /**
         *  \brief Transform (InputStream) returns a stream of the transformed data.
         *
         *  A DECOMPRESSING stream ends where the compressed data ends: after its last part - or its first, without
         *  Decompress::Options::fCombineParts. If the source is seekable, the stream leaves it just after the compressed data
         *  once read to its end, so a caller can go on to read what follows. An unseekable source cannot be given bytes back:
         *  it is left somewhere past the end of the compressed data. To read on from exactly there, make the source seekable:
         *  Streams::ToSeekableInputStream::New (in, {.fLookBack = Decompress::kSourceLookBack}) keeps only what a decompressor
         *  may give back, so reading part after part from a socket takes bounded memory.
         *
         *  Reading a decompressing stream throws DataExchange::BadFormatException where its source is not valid compressed data
         *  (corrupt, or of another format), and Streams::EOFException where the source ends inside the compressed data.
         *
         *  Transform (BLOB) transforms a whole buffer, and throws DataExchange::BadFormatException if bytes follow the end of the
         *  compressed data.
         *
         *  \par Example Usage - a whole .gz file, however many parts it has
         *      \code
         *          BLOB log = GZip::Decompress::New ().Transform (IO::FileSystem::FileInputStream::New ("app.log.gz")).ReadAll ();
         *      \endcode
         *
         *  \par Example Usage - separately compressed things, one after another: one BLOB each
         *      \code
         *          InputStream::Ptr<byte> in = Streams::ToSeekableInputStream::New<byte> (socketStream, {.fLookBack = Decompress::kSourceLookBack});
         *          while (not in.IsAtEOF ()) {
         *              BLOB thing = GZip::Decompress::New ({{.fCombineParts = false}}).Transform (in).ReadAll ();
         *          }
         *      \endcode
         */
        nonvirtual InputStream::Ptr<byte> Transform (const InputStream::Ptr<byte>& src);
        nonvirtual BLOB                   Transform (const BLOB& src); ///< \brief whole buffer; throws if bytes follow the data

        /**
         */
        nonvirtual optional<Stats> GetStats () const;
    };

    namespace Compress {
        /**
         */
        struct Options {
            /**
             * 0 is least, and 1.0 is most compression/highest compression
             */
            optional<float> fCompressionLevel;
        };
    }
    namespace Decompress {
        /**
         *  Each format's Decompress::Options derives from this one; to set its fields with designated initializers, give them
         *  their own level of braces: GZip::Decompress::New ({{.fCombineParts = false}}).
         */
        struct Options {
            /**
             *  \brief Read each part of the compressed data - gzip's members, zstd's frames - into one stream, as gunzip does;
             *         else end the stream with the first part.
             *
             *  A gzip file is a series of members (RFC 1952), a zstd file a series of frames (RFC 8878), so 'cat a.gz b.gz' makes
             *  one gzip file, which decompresses to a's data, then b's. A part follows the one before it directly. With
             *  fCombineParts, the stream goes on into a part that follows, and ends where the source does, or at bytes that do not
             *  start another part of its format, which it leaves in the source (@see Ptr::Transform).
             *
             *  Set it false where each part is a separate thing - read them one Transform each (@see Ptr::Transform's example).
             *
             *  Pitfalls of fCombineParts:
             *      o   Junk after the last part that happens to start as a part would (gzip's 2 bytes 1f 8b, zstd's 4) is read
             *          as one: the stream throws, after returning all of the real data.
             *      o   It reads past the last part, to see if another follows: from a source that does not end (a socket kept
             *          open), the stream ends only when more bytes arrive, or the source ends.
             *
             *  A zstd skippable frame (metadata, no data) is no part of its own: it is read with the frame after it. Deflate's
             *  data (RFC 1950) is a single part, so this changes nothing there.
             */
            bool fCombineParts{true};
        };

        /**
         *  \brief The furthest a decompressor seeks its source back - so a source made seekable with
         *         Streams::ToSeekableInputStream::New (in, {.fLookBack = kSourceLookBack}) serves it, in bounded memory
         *
         *  A decompressor reads its source a buffer at a time; where the compressed data ends inside a buffer, it gives back the
         *  bytes after it by seeking the source back over them (@see Ptr::Transform). So this must be at least each
         *  decompressor's input buffer: zlib's, for GZip and Deflate (Private_/ZLibSupport.h's CHUNK_, static_assert-ed against
         *  this), and zstd's (ZSTD_DStreamInSize (), which ZStd.cpp caps at this). It is the power of two above the larger,
         *  zstd's, for headroom.
         *
         *  It is a limit, not an allocation: nothing holds this much unless a caller asks it to. A source that cannot seek, made
         *  seekable with fLookBack = kSourceLookBack, holds about this much of what it read (plus the block or two it read last),
         *  where without fLookBack it would keep all it read.
         */
        inline constexpr size_t kSourceLookBack = 256 * 1024;
    }

}

/*
 ********************************************************************************
 ***************************** Implementation Details ***************************
 ********************************************************************************
 */
#include "Common.inl"

#endif /*_Stroika_Foundation_DataExchange_Compression_Common_h_*/
