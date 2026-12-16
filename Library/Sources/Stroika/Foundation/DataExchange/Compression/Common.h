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
         *  A DECOMPRESSING stream ends where the compressed data ends (for GZip, at the end of the first member) - it does not
         *  look at what follows. If the source is seekable, the stream leaves it just after the compressed data once read to its
         *  end, so a caller can go on to read what follows (a second gzip member, say). An unseekable source cannot be given
         *  bytes back: it is left somewhere past the end of the compressed data. To read on from exactly there, pass a seekable
         *  source - Streams::ToSeekableInputStream::New (in), or
         *  Streams::BufferedInputStream::New (in, Streams::SeekableFlag::eSeekable).
         *
         *  Transform (BLOB) transforms a whole buffer, and throws DataExchange::BadFormatException if bytes follow the end of the
         *  compressed data (a decompressor of concatenated frames, as ZStd, takes them all as its data).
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
         */
        struct Options {};
    }

}

/*
 ********************************************************************************
 ***************************** Implementation Details ***************************
 ********************************************************************************
 */
#include "Common.inl"

#endif /*_Stroika_Foundation_DataExchange_Compression_Common_h_*/
