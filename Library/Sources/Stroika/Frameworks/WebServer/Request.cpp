/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#include "Stroika/Frameworks/StroikaPreComp.h"

#include <algorithm>
#include <cstdlib>

#include "Stroika/Foundation/Characters/CharacterEncodingException.h"
#include "Stroika/Foundation/Characters/StringBuilder.h"
#include "Stroika/Foundation/Characters/ToString.h"
#include "Stroika/Foundation/Containers/Common.h"
#include "Stroika/Foundation/DataExchange/BadFormatException.h"
#include "Stroika/Foundation/DataExchange/Compression/Deflate.h"
#include "Stroika/Foundation/DataExchange/Compression/GZip.h"
#include "Stroika/Foundation/DataExchange/Compression/ZStd.h"
#include "Stroika/Foundation/DataExchange/InternetMediaTypeRegistry.h"
#include "Stroika/Foundation/DataExchange/Variant/JSON/Reader.h"
#include "Stroika/Foundation/Debug/Assertions.h"
#include "Stroika/Foundation/Debug/Trace.h"
#include "Stroika/Foundation/Execution/Throw.h"
#include "Stroika/Foundation/IO/Network/HTTP/ClientErrorException.h"
#include "Stroika/Foundation/IO/Network/HTTP/Headers.h"
#include "Stroika/Foundation/IO/Network/HTTP/Versions.h"
#include "Stroika/Foundation/Memory/BlockAllocated.h"
#include "Stroika/Foundation/Streams/EOFException.h"
#include "Stroika/Foundation/Streams/InputStreamDelegationHelper.h"
#include "Stroika/Foundation/Streams/InputSubStream.h"
#include "Stroika/Foundation/Streams/MemoryStream.h"

#include "Request.h"

using std::byte;

using namespace Stroika::Foundation;
using namespace Stroika::Foundation::Characters;
using namespace Stroika::Foundation::Containers;
using namespace Stroika::Foundation::Memory;
using namespace Stroika::Foundation::Streams;

using namespace Stroika::Frameworks;
using namespace Stroika::Frameworks::WebServer;

using Debug::AssertExternallySynchronizedChecker;
using IO::Network::HTTP::ClientErrorException;
using IO::Network::HTTP::ContentEncoding;

// Set to 1 to turn on aggressive noisy DbgTrace in this module
#define USE_NOISY_TRACE_IN_THIS_MODULE_ 0

namespace {
    /*
     *  The stream that decodes one of a request body's Content-Encodings, as its readers see it. A body that is not what that
     *  coding says - not data of that coding at all, or corrupt (the decoder throws DataExchange::BadFormatException), or ending
     *  inside the coded data (Streams::EOFException) - is the client's error, so reading it throws a ClientErrorException of
     *  status 400 Bad Request (RFC 9110, section 15.5.1). Without this, the DefaultFaultInterceptor would answer the decoder's
     *  own exception 500 Internal Server Error. Any other exception passes through unchanged.
     *
     *  Each method that reads through the decoder translates; the others just forward. Only a coding actually decoded is
     *  wrapped, so an unencoded body reads as it would without this.
     */
    struct DecodingFailureIsClientError_ final : InputStreamDelegationHelper<byte> {
        using inherited = InputStreamDelegationHelper<byte>;
        DecodingFailureIsClientError_ (const InputStream::Ptr<byte>& decoded, const ContentEncoding& coding)
            : inherited{decoded}
            , fCoding_{coding}
        {
        }
        virtual optional<size_t> AvailableToRead () override
        {
            return Translated_ ([this] () { return inherited::AvailableToRead (); });
        }
        virtual optional<SeekOffsetType> RemainingLength () override
        {
            return Translated_ ([this] () { return inherited::RemainingLength (); });
        }
        virtual Common::StdCompat::expected<SeekOffsetType, EWouldBlock> SeekRead (Whence whence, SignedSeekOffsetType offset,
                                                                                   NoDataAvailableHandling blockFlag) override
        {
            return Translated_ ([&] () { return inherited::SeekRead (whence, offset, blockFlag); });
        }
        virtual Common::StdCompat::expected<span<byte>, EWouldBlock> Read (span<byte> intoBuffer, NoDataAvailableHandling blockFlag) override
        {
            return Translated_ ([&] () { return inherited::Read (intoBuffer, blockFlag); });
        }
        template <invocable FUNCTION>
        invoke_result_t<FUNCTION> Translated_ (FUNCTION&& f) const
        {
            try {
                return forward<FUNCTION> (f) ();
            }
            catch (const DataExchange::BadFormatException& e) {
                Execution::Throw (ClientErrorException{"Request body is not valid for its Content-Encoding ({}): {}"_f(fCoding_, e.As<String> ())});
            }
            catch (const EOFException&) {
                Execution::Throw (
                    ClientErrorException{"Request body is not valid for its Content-Encoding ({}): it ends inside the coded data"_f(fCoding_)});
            }
        }
        ContentEncoding fCoding_;
    };
}

/*
 ********************************************************************************
 *************************** WebServer::Request *********************************
 ********************************************************************************
 */

static_assert (not copyable<Request>); // enforce Satisfies Concepts
static_assert (movable<Request>);

Request::Request (const Streams::InputStream::Ptr<byte>& inStream)
    : fInputStream_{inStream}
{
}

bool Request::GetKeepAliveRequested_ () const
{
    AssertExternallySynchronizedChecker::ReadContext declareContext{_fThisAssertExternallySynchronized};
    using ConnectionValue = IO::Network::HTTP::Headers::ConnectionValue;
    if (httpVersion () == IO::Network::HTTP::Versions::kOnePointZero) {
        return headers ().connection ().value_or (ConnectionValue::eClose) == ConnectionValue::eKeepAlive;
    }
    if (httpVersion () == IO::Network::HTTP::Versions::kOnePointOne) {
        return headers ().connection ().value_or (ConnectionValue::eKeepAlive) == ConnectionValue::eKeepAlive;
    }
    return true; // for HTTP 2.0 and later, keep alive is always assumed (double check/reference?)
}

Memory::BLOB Request::GetBody ()
{
#if USE_NOISY_TRACE_IN_THIS_MODULE_
    Debug::TraceContextBumper ctx{"Request::GetBody"};
#endif
    AssertExternallySynchronizedChecker::WriteContext declareContext{_fThisAssertExternallySynchronized};
    if (not fBody_.has_value ()) {
        fBody_ = GetBodyStream ().ReadAll ();
    }
    return *fBody_;
}

DataExchange::VariantValue Request::GetBodyVariantValue ()
{
    using namespace DataExchange;
    if (auto oct = contentType ()) {
        // @todo check 'feature enabled' flag for xml and other types of readers that produce variantvalue - but that reader NYI as of 2024-11-04
        if (InternetMediaTypeRegistry::sThe.IsA (InternetMediaTypes::kJSON, *oct)) {
            Memory::BLOB body = GetBody ();
            // text that does not parse as its Content-Type says - malformed, or not even UTF-8 - is the client's error
            auto clientError = [&] (const Execution::ExceptionStringHelper& e) {
                return ClientErrorException{"Request body is not valid for its Content-Type ({}): {}"_f(*oct, e.As<String> ())};
            };
            try {
                return Variant::JSON::Reader{}.Read (body);
            }
            catch (const BadFormatException& e) {
                Execution::Throw (clientError (e));
            }
            catch (const Characters::CharacterEncodingException& e) {
                Execution::Throw (clientError (e));
            }
        }
        Execution::Throw (ClientErrorException{IO::Network::HTTP::StatusCodes::kUnsupportedMediaType,
                                               "Unsupported request Content-Type ({}): expected JSON"_f(*oct)});
    }
    return VariantValue{};
}

Streams::InputStream::Ptr<byte> Request::GetBodyStream ()
{
#if USE_NOISY_TRACE_IN_THIS_MODULE_
    Debug::TraceContextBumper ctx{"Request::GetBodyStream"};
#endif
    AssertExternallySynchronizedChecker::WriteContext declareContext{_fThisAssertExternallySynchronized};
    if (fBodyInputStream_ == nullptr) {
        Streams::InputStream::Ptr<byte> decoded = GetRawBodyStream ();
        // a body with no bytes - including one with no Content-Length, read as empty - has nothing to decode (a decompressor
        // would take it for truncated)
        if (auto encodings = headers ().contentEncoding (); encodings and headers ().contentLength ().value_or (0) != 0) {
            // the codings are listed in the order applied, so are undone in reverse; (RFC 9110, section 8.4)
            for (size_t i = encodings->size (); i-- > 0;) {
                using namespace DataExchange;
                const ContentEncoding& ce = (*encodings)[i];
                Compression::Ptr       decompressor;
                if (ce == ContentEncoding::kIdentity) {
                    continue;
                }
                else if (ce == ContentEncoding::kDeflate and Compression::Deflate::kSupported) {
                    decompressor = Compression::Deflate::Decompress::New ();
                }
                else if (ce == ContentEncoding::kGZip and Compression::GZip::kSupported) {
                    decompressor = Compression::GZip::Decompress::New ();
                }
                else if (ce == ContentEncoding::kZStd and Compression::ZStd::kSupported) {
                    decompressor = Compression::ZStd::Decompress::New ();
                }
                else {
                    Execution::Throw (ClientErrorException{IO::Network::HTTP::StatusCodes::kUnsupportedMediaType,
                                                           "Unsupported request Content-Encoding ({})"_f(ce)});
                }
                decoded = InputStream::Ptr<byte>{Memory::MakeSharedPtr<DecodingFailureIsClientError_> (decompressor.Transform (decoded), ce)};
            }
        }
        fBodyInputStream_ = decoded;
    }
    return fBodyInputStream_;
}

const IO::Network::HTTP::ContentEncodings Request::kDecodedContentEncodings = [] () -> IO::Network::HTTP::ContentEncodings {
    using namespace DataExchange;
    Sequence<ContentEncoding> result;
    if constexpr (Compression::Deflate::kSupported) {
        result += ContentEncoding::kDeflate;
    }
    if constexpr (Compression::GZip::kSupported) {
        result += ContentEncoding::kGZip;
    }
    if constexpr (Compression::ZStd::kSupported) {
        result += ContentEncoding::kZStd;
    }
    return result;
}();

Streams::InputStream::Ptr<byte> Request::GetRawBodyStream ()
{
    AssertExternallySynchronizedChecker::WriteContext declareContext{_fThisAssertExternallySynchronized};
    if (fRawBodyInputStream_ == nullptr) {
        /*
         *  According to https://www.w3.org/Protocols/rfc2616/rfc2616-sec4.html:
         *      The presence of a message-body in a request is signaled by the inclusion of
         *      a Content-Length or Transfer-Encoding header field in the request's message-headers
         */
        // if we have a content-length, read that many bytes.
        if (optional<uint64_t> cl = headers ().contentLength ()) {
            fRawBodyInputStream_ = InputSubStream::New<byte> (fInputStream_, {}, fInputStream_.GetOffset () + static_cast<size_t> (*cl));
        }
        else {
            /*
             *  @todo FIX - WRONG!!!! - MUST SUPPORT TRANSFER ENCODING IN THIS CASE OR NOTHING
             *
             *  https://www.w3.org/Protocols/rfc2616/rfc2616-sec4.html
             *      The rules for when a message-body is allowed in a message differ for requests and responses.
             *
             *      The presence of a message-body in a request is signaled by the inclusion of a Content-Length 
             *      or Transfer-Encoding header field in the request's message-headers/
             *
             *  For now - EMPTY is a better failure mode than reading everything and hanging...
             */
            fRawBodyInputStream_ = MemoryStream::New<byte> ();
        }
    }
    return fRawBodyInputStream_;
}

String Request::ToString (SensitiveData sensitiveData) const
{
    AssertExternallySynchronizedChecker::ReadContext declareContext{_fThisAssertExternallySynchronized};
    StringBuilder                                    sb = inherited::ToString (sensitiveData).SubString (0, -1); // strip trialing '{'
    // @todo add stuff about body
    sb << "}"sv;
    return sb;
}
