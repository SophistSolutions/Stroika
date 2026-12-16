/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#ifndef _Stroika_Foundation_DataExchange_Compression_Deflate_h_
#define _Stroika_Foundation_DataExchange_Compression_Deflate_h_ 1

#include "Stroika/Foundation/StroikaPreComp.h"

#include "Stroika/Foundation/DataExchange/Compression/Common.h"

/**
 *  \file
 * 
 *  https://en.wikipedia.org/wiki/Deflate
 *
 *  \note Code-Status:  <a href="Code-Status.md#Beta">Beta</a>
 */

namespace Stroika::Foundation::DataExchange::Compression::Deflate {

    /**
     *  Check at compile time if deflate is supported.
     */
    constexpr bool kSupported =
#if qStroika_HasComponent_zlib
        true
#else
        false
#endif
        ;

    /**
     *  \par Example Usage
     *      \code
     *          Memory::BLOB  kSample1_   =     Memory::BLOB::Hex ("aa1234abcd01010102030405");
     *          Memory::BLOB  compressed  =     Compression::Deflate::Compress::New ().Transform (kSample1_);
     *          Assert (kSample1_ == Compression::Compression::Deflate::Decompress::New ().Transform (compressed));
     *      \endcode
     * 
     *  \note if not kSupported, these 'New ()' functions just throw FeatureNotSupportedException{}
     *
     *  \note A Decompress stream ends where the compressed data ends (its final block) - it reads no further. Read to its end,
     *        it leaves a SEEKABLE source just after the compressed data, so what follows can be read from the source.
     *        An unseekable source cannot be given back what the decompressor read ahead: it is left somewhere past the end. To read on
     *        from exactly there, pass a seekable source - Streams::ToSeekableInputStream::New (in), or
     *        Streams::BufferedInputStream::New (in, Streams::SeekableFlag::eSeekable).
     *        Compression::Ptr::Transform (BLOB) throws DataExchange::BadFormatException when bytes follow the compressed data.
     */
    namespace Compress {
        using Compression::Compress::Options;
        Ptr New (const Options& o = {});
    }
    namespace Decompress {
        using Compression::Decompress::Options;
        Ptr New (const Options& o = {});
    }

}

/*
 ********************************************************************************
 ***************************** Implementation Details ***************************
 ********************************************************************************
 */

#endif /*_Stroika_Foundation_DataExchange_Compression_Deflate_h_*/
