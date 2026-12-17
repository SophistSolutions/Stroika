/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#include "Stroika/Frameworks/StroikaPreComp.h"

#include <algorithm>
#include <cstdlib>

#include "Stroika/Foundation/Characters/StringBuilder.h"
#include "Stroika/Foundation/Characters/ToString.h"
#include "Stroika/Foundation/Containers/Common.h"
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

// Set to 1 to turn on aggressive noisy DbgTrace in this module
#define USE_NOISY_TRACE_IN_THIS_MODULE_ 0

/*
 ********************************************************************************
 *************************** WebServer::Request *********************************
 ********************************************************************************
 */

static_assert (not copyable<Request>); // enforce Satisfies Concepts
static_assert (movable<Request>);

Request::Request (const Streams::InputStream::Ptr<byte>& inStream)
    : keepAliveRequested{[qStroika_Foundation_Common_Property_ExtraCaptureStuff] ([[maybe_unused]] const auto* property) {
        const Request* thisObj = qStroika_Foundation_Common_Property_OuterObjPtr (property, &Request::keepAliveRequested);
        AssertExternallySynchronizedChecker::ReadContext declareContext{thisObj->_fThisAssertExternallySynchronized};
        using ConnectionValue = IO::Network::HTTP::Headers::ConnectionValue;
        if (thisObj->httpVersion == IO::Network::HTTP::Versions::kOnePointZero) {
            return thisObj->headers ().connection ().value_or (ConnectionValue::eClose) == ConnectionValue::eKeepAlive;
        }
        if (thisObj->httpVersion == IO::Network::HTTP::Versions::kOnePointOne) {
            return thisObj->headers ().connection ().value_or (ConnectionValue::eKeepAlive) == ConnectionValue::eKeepAlive;
        }
        return true; // for HTTP 2.0 and later, keep alive is always assumed (double check/reference?)
    }}
    , fInputStream_{inStream}
{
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
            return Variant::JSON::Reader{}.Read (GetBody ());
        }
        static const auto kExcept_ = Execution::Exception<runtime_error>{"Unrecognized content type"sv};
        Execution::Throw (kExcept_);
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
                using IO::Network::HTTP::ContentEncoding;
                using namespace DataExchange;
                const ContentEncoding& ce = (*encodings)[i];
                if (ce == ContentEncoding::kIdentity) {
                    continue;
                }
                else if (ce == ContentEncoding::kDeflate and Compression::Deflate::kSupported) {
                    decoded = Compression::Deflate::Decompress::New ().Transform (decoded);
                }
                else if (ce == ContentEncoding::kGZip and Compression::GZip::kSupported) {
                    decoded = Compression::GZip::Decompress::New ().Transform (decoded);
                }
                else if (ce == ContentEncoding::kZStd and Compression::ZStd::kSupported) {
                    decoded = Compression::ZStd::Decompress::New ().Transform (decoded);
                }
                else {
                    Execution::Throw (IO::Network::HTTP::ClientErrorException{IO::Network::HTTP::StatusCodes::kUnsupportedMediaType,
                                                                              "Unsupported request Content-Encoding ({})"_f(ce)});
                }
            }
        }
        fBodyInputStream_ = decoded;
    }
    return fBodyInputStream_;
}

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
