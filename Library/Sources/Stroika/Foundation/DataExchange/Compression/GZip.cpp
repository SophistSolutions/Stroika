/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#include "Stroika/Foundation/StroikaPreComp.h"

#include "Stroika/Foundation/Characters/Format.h"
#include "Stroika/Foundation/Debug/AssertExternallySynchronizedChecker.h"
#include "Stroika/Foundation/Execution/FeatureNotSupportedException.h"
#include "Stroika/Foundation/Memory/BlockAllocated.h"

#if qStroika_HasComponent_zlib
#include "Stroika/Foundation/DataExchange/Compression/Private_/ZLibSupport.h"
#endif

#include "GZip.h"

using std::byte;

using namespace Stroika::Foundation;
using namespace Stroika::Foundation::Characters;
using namespace Stroika::Foundation::DataExchange;
using namespace Stroika::Foundation::DataExchange::Compression;
using namespace Stroika::Foundation::Debug;
using namespace Stroika::Foundation::Streams;

// Set to 1 to turn on aggressive noisy DbgTrace in this module
#define USE_NOISY_TRACE_IN_THIS_MODULE_ 0

#if !qStroika_HasComponent_zlib
namespace {
    const auto kNotSuppExcept_ = Execution::FeatureNotSupportedException{"GZip (ZLIB)"sv};
}
#endif
#if qStroika_HasComponent_zlib
using Compression::Private_::DeflateRep_;
using Compression::Private_::InflateRep_;
#endif

Compression::Ptr GZip::Compress::New ([[maybe_unused]] const GZip::Compress::Options& o)
{
#if qStroika_HasComponent_zlib
    struct MyRep_ final : IRep, public Memory::UseBlockAllocationIfAppropriate<MyRep_> {
        GZip::Compress::Options fOptions_;
        shared_ptr<DeflateRep_> fDelegate2;
        MyRep_ (const GZip::Compress::Options& o)
            : fOptions_{o}
        {
        }
        virtual InputStream::Ptr<byte> Transform (const InputStream::Ptr<byte>& src)
        {
            fDelegate2 = Memory::MakeSharedPtr<Private_::DeflateRep_> (src, fOptions_, true);
            return InputStream::Ptr<byte>{fDelegate2};
        }
        virtual optional<Compression::Stats> GetStats () const
        {
            return nullopt;
        }
    };
    return Compression::Ptr{Memory::MakeSharedPtr<MyRep_> (o)};
#else
    Execution::Throw (kNotSuppExcept_);
#endif
}
Compression::Ptr GZip::Decompress::New ([[maybe_unused]] const GZip::Decompress::Options& o)
{
#if qStroika_HasComponent_zlib
    struct MyRep_ final : IRep, public Memory::UseBlockAllocationIfAppropriate<MyRep_> {
        GZip::Decompress::Options fOptions_;
        shared_ptr<InflateRep_>   fDelegate2;
        MyRep_ (const GZip::Decompress::Options& o)
            : fOptions_{o}
        {
        }
        virtual InputStream::Ptr<byte> Transform (const InputStream::Ptr<byte>& src)
        {
            fDelegate2 = Memory::MakeSharedPtr<InflateRep_> (src, true, fOptions_.fCombineParts);
            return InputStream::Ptr<byte>{fDelegate2};
        }
        virtual optional<Compression::Stats> GetStats () const
        {
            return nullopt;
        }
    };
    return Compression::Ptr{Memory::MakeSharedPtr<MyRep_> (o)};
#else
    Execution::Throw (kNotSuppExcept_);
#endif
}
