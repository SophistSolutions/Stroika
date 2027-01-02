/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#include "Stroika/Frameworks/StroikaPreComp.h"

#include <algorithm>
#include <cstdlib>
#include <sstream>

#include "Stroika/Foundation/Characters/CString/Utilities.h"
#include "Stroika/Foundation/Characters/CodeCvt.h"
#include "Stroika/Foundation/Characters/Format.h"
#include "Stroika/Foundation/Characters/StringBuilder.h"
#include "Stroika/Foundation/Characters/ToString.h"
#include "Stroika/Foundation/Containers/Common.h"
#include "Stroika/Foundation/Containers/Support/ReserveTweaks.h"
#include "Stroika/Foundation/DataExchange/BadFormatException.h"
#include "Stroika/Foundation/DataExchange/Compression/Deflate.h"
#include "Stroika/Foundation/DataExchange/Compression/GZip.h"
#include "Stroika/Foundation/DataExchange/InternetMediaTypeRegistry.h"
#include "Stroika/Foundation/Debug/Assertions.h"
#include "Stroika/Foundation/Debug/Trace.h"
#include "Stroika/Foundation/Execution/Finally.h"
#include "Stroika/Foundation/IO/Network/HTTP/ClientErrorException.h"
#include "Stroika/Foundation/IO/Network/HTTP/Exception.h"
#include "Stroika/Foundation/IO/Network/HTTP/Headers.h"

#include "Response.h"

using std::byte;

using namespace Stroika::Foundation;
using namespace Stroika::Foundation::Characters;
using namespace Stroika::Foundation::Containers;
using namespace Stroika::Foundation::DataExchange;
using namespace Stroika::Foundation::Memory;

using namespace Stroika::Frameworks;
using namespace Stroika::Frameworks::WebServer;

using IO::Network::HTTP::ClientErrorException;

using Debug::AssertExternallySynchronizedChecker;
using Memory::BLOB;

// Set to 1 to turn on aggressive noisy DbgTrace in this module
#define USE_NOISY_TRACE_IN_THIS_MODULE_ 0

/*
 ********************************************************************************
 **************************** WebServer::Response *******************************
 ********************************************************************************
 */

namespace {
    /**
     *  Very confused about what is going on here. Only tested with HTTP 1.1, but both chrome and msft edge dont
     *  handle transfer-encoding the way I would have expected.
     * 
     *  This works FINE with curl - decoding the deflate just fine.
     */
    constexpr bool kTransferEncodingCompressionDoesntAppearToWorkWithBrowsers_ = true;
}

namespace {
    constexpr char kCRLF_[] = "\r\n";
}

static_assert (not copyable<Response>); // enforce Satisfies Concepts
static_assert (movable<Response>);

Response::Response (const IO::Network::Socket::Ptr& s, const Streams::OutputStream::Ptr<byte>& outStream, const optional<HTTP::Headers>& initialHeaders)
    : inherited{initialHeaders}
    , fSocket_{s}
    , fProtocolOutputStream_{outStream}
    , fBodyRawStream_{Streams::SharedMemoryStream::New<byte> (Streams::SharedMemoryStream::Options{
          .fInternallySynchronized = Execution::InternallySynchronized::eNotKnownInternallySynchronized, .fSeekable = false})}
    , fUseOutStream_{Streams::BufferedOutputStream::New<byte> (outStream)}
{
}

optional<HTTP::ETag> Response::currentETag () const
{
    AssertExternallySynchronizedChecker::ReadContext declareContext{_fThisAssertExternallySynchronized};
    if (auto e = headers ().ETag ()) {
        return e;
    }
    if (fETagDigester_ and not chunkedTransferMode ()) {
        auto copy = *fETagDigester_; // copy cuz Complete only allowed to be called once, and more may be written
        return HTTP::ETag{copy.Complete ()};
    }
    return nullopt;
}

void Response::SetComputedHeaders_ ()
{
    // A Content-Length the handler set describes the body as written, so it is wrong once a body encoding changed the body sent
    Require (not(headers ().contentLength () and fBodyCompressedStream_ != nullptr and not chunkedTransferMode ()));
    if (not chunkedTransferMode () and not fHeadMode_ and not headers ().contentLength ()) {
        // https://www.rfc-editor.org/rfc/rfc7231#section-4.3.2 - a HEAD response may omit the payload header fields
        // in non-chunked mode, we count on all the 'writes' having been completed
        if (fBodyCompressedStream_ != nullptr) {
            inherited::rwHeaders ().contentLength (fBodyCompressedStream_.GetOffset ());
        }
        else {
            Assert (fBodyRawStream_ != nullptr);
            inherited::rwHeaders ().contentLength (fBodyRawStreamLength_);
        }
    }
    if (not headers ().ETag ()) {
        if (auto e = currentETag ()) {
            inherited::rwHeaders ().ETag (e);
        }
    }
}

void Response::StateTransition_ (State to)
{
#if USE_NOISY_TRACE_IN_THIS_MODULE_
    Debug::TraceContextBumper ctx{"Response::StateTransition_", "from={}, to={}"_f, static_cast<State> (fState_), static_cast<State> (to)};
#endif
    Require (fState_ <= to);
    if (to != fState_) {
        if (fState_ == State::ePreparingHeaders and to == State::eHeadersSent) {
            ApplyBodyEncodingIfNeeded_ ();
            SetComputedHeaders_ ();
            {
                auto   curStatusInfo = this->statusAndOverrideReason ();
                Status curStatus     = get<0> (curStatusInfo);
                String statusMsg =
                    Memory::NullCoalesce (get<1> (curStatusInfo), IO::Network::HTTP::Exception::GetStandardTextForStatus (curStatus, true));
                /*
                 *  A reason holds no CR, LF or NUL (RFC 9112, 4): a CR LF would end the status line early, and what followed it
                 *  would be read as a header (HTTP response splitting). The reason is free text - often an exception's message,
                 *  which may quote the request - written as an error is answered, when throwing could only abort the response;
                 *  so each of them is written as a space.
                 */
                statusMsg = statusMsg.ReplaceAll ([] (Character c) { return c == '\r' or c == '\n' or c == '\0'; }, " "sv);

                wstring  version = L"1.1";
                String   tmp     = "HTTP/{} {} {}\r\n"_f(version, curStatus, statusMsg);
                u8string utf8    = tmp.AsUTF8 ();
                fUseOutStream_.Write (as_bytes (span{utf8}));
            }
            {
                for (const auto& i : this->headers ().As<> ()) {
                    u8string utf8 = "{}: {}\r\n"_f(i.fKey, i.fValue).AsUTF8 ();
                    fUseOutStream_.Write (as_bytes (span{utf8}));
                }
                if constexpr (USE_NOISY_TRACE_IN_THIS_MODULE_) {
                    DbgTrace ("headers: {}"_f, headers ());
                }
            }
            fUseOutStream_.Write (as_bytes (span{kCRLF_, ::strlen (kCRLF_)}));
        }
        fState_ = to;
        if constexpr (qStroika_Foundation_Debug_AssertionsChecked) {
            if (to >= State::eHeadersSent and hasEntityBody ()) {
                Assert (chunkedTransferMode () or this->headers ().contentLength ().has_value ()); // I think is is always required, but double check...
            }
        }
    }
}

void Response::ApplyBodyEncodingIfNeeded_ ()
{
#if USE_NOISY_TRACE_IN_THIS_MODULE_
    Debug::TraceContextBumper ctx{"Response::ApplyBodyEncodingIfNeeded_", "this->bodyEncoding={}"_f, fBodyEncoding_};
#endif
    // An empty body is sent as it is, as compressed it would not be empty. But in chunked mode, more may be written later.
    const bool emptyBody = fBodyRawStreamLength_ == 0 and not chunkedTransferMode ();
    if (fState_ == State::ePreparingHeaders and fBodyEncoding_ and fBodyCompressedStream_ == nullptr and not emptyBody) {
        auto applyBodyEncoding = [this] (HTTP::ContentEncoding ce) {
            if (this->chunkedTransferMode ()) {
                if (kTransferEncodingCompressionDoesntAppearToWorkWithBrowsers_) {
                    rwHeaders ().contentEncoding (ce);
                }
                else {
                    HTTP::TransferEncodings htc = *headers ().transferEncoding ();
                    htc.Prepend (HTTP::TransferEncoding{ce.As<HTTP::TransferEncoding::AtomType> ()});
                    rwHeaders ().transferEncoding (htc);
                }
            }
            else {
                rwHeaders ().contentEncoding (ce);
            }
        };
        Compression::Ptr currentCompression; // @todo could support multiple compression schemes, but I don't see the point - so don't
        if constexpr (Compression::Deflate::kSupported) {
            if (fBodyEncoding_->Contains (HTTP::ContentEncoding::kDeflate)) {
                constexpr auto compressOpts = Compression::Deflate::Compress::Options{.fCompressionLevel = 1.0f}; // @todo config option - passed in - didn't seem to help here
                currentCompression = Compression::Deflate::Compress::New (compressOpts);
                applyBodyEncoding (HTTP::ContentEncoding::kDeflate);
            }
        }
        if constexpr (Compression::GZip::kSupported) {
            if (currentCompression == nullptr and fBodyEncoding_->Contains (HTTP::ContentEncoding::kGZip)) {
                const auto compressOpts = Compression::GZip::Compress::Options{{.fCompressionLevel = 1.0f}}; // @todo config option - passed in - didn't seem to help here
                currentCompression = Compression::GZip::Compress::New (compressOpts);
                applyBodyEncoding (HTTP::ContentEncoding::kGZip);
            }
        }
        if (currentCompression) {
            // compressed stream reads from the raw body stream
            fBodyCompressedStream_ = currentCompression.Transform (fBodyRawStream_);
        }
    }
}

void Response::WriteChunk_ (span<const byte> rawBytes)
{
#if USE_NOISY_TRACE_IN_THIS_MODULE_
    Debug::TraceContextBumper ctx{"Response::WriteChunk_", "rawBytes=byte[{}]{}"_f, rawBytes.size (), rawBytes};
#endif
    // note rawBytes maybe empty - in fact the final chunk is always empty
    string n = CString::Format ("%x\r\n", static_cast<unsigned int> (rawBytes.size ()));
    fUseOutStream_.Write (as_bytes (span{n}));
    fUseOutStream_.Write (rawBytes);
    fUseOutStream_.Write (as_bytes (span{kCRLF_, strlen (kCRLF_)}));
}

InternetMediaType Response::AdjustContentTypeForCodePageIfNeeded_ (const InternetMediaType& ct) const
{
    if (InternetMediaTypeRegistry::sThe.IsA (InternetMediaTypes::Wildcards::kText, ct)) {
        using AtomType = InternetMediaType::AtomType;
        // Don't override already specifed characterset
        Containers::Mapping<String, String> params = ct.GetParameters ();
        params.Add ("charset"sv, Characters::GetCharsetString (fCodePage_), AddReplaceMode::eAddIfMissing);
        return InternetMediaType{ct.GetType<AtomType> (), ct.GetSubType<AtomType> (), ct.GetSuffix (), params};
    }
    return ct;
}

void Response::Flush ()
{
#if USE_NOISY_TRACE_IN_THIS_MODULE_
    Debug::TraceContextBumper ctx{"Response::Flush", "fState_ = {}"_f, static_cast<State> (fState_)};
#endif
    AssertExternallySynchronizedChecker::WriteContext declareContext{_fThisAssertExternallySynchronized};

    if (fState_ == State::ePreparingHeaders) {
        StateTransition_ (State::eHeadersSent); // this flushes the headers
    }
    Assert (fState_ >= State::eHeadersSent);
    fUseOutStream_.Flush ();
}

bool Response::End ()
{
#if USE_NOISY_TRACE_IN_THIS_MODULE_
    Debug::TraceContextBumper ctx{"Response::End()"};
    DbgTrace ("*this={}"_f, ToString ());
#endif
    AssertExternallySynchronizedChecker::WriteContext declareContext{_fThisAssertExternallySynchronized};
    if (fState_ != State::eCompleted) {
        try {
            fBodyRawStream_.CloseWrite (); // if any avail to read, must write that chunk...

            ApplyBodyEncodingIfNeeded_ (); // normally done in flush, but that would be too late

            // If NOT in chunked mode, Accumulate the body we will write before our initial flush, so that we have the right contentLength header
            // Note this is needed even for HEAD Method, since we may need to emit the right Content-Length header even if there is
            // no body
            optional<BLOB> body2Write;
            if (not chunkedTransferMode ()) {
                if (fBodyCompressedStream_ != nullptr) {
                    body2Write = fBodyCompressedStream_.ReadAll ();
                }
                else {
                    body2Write = fBodyRawStream_.ReadAll ();
                }
            }
            if (fState_ == State::ePreparingHeaders) {
                StateTransition_ (State::eHeadersSent); // this flushes the headers
            }
            Assert (fState_ >= State::eHeadersSent);

            if (chunkedTransferMode () and not fHeadMode_) {
                if (fBodyCompressedStream_ != nullptr) {
                    auto b = fBodyCompressedStream_.ReadAll ();
                    if (not b.empty ()) {
                        WriteChunk_ (b);
                    }
                }
                else {
                    auto b = fBodyRawStream_.ReadAll ();
                    if (not b.empty ()) {
                        WriteChunk_ (b);
                    }
                }
                WriteChunk_ (span<const byte>{}); // an empty chunk marks the end of transfer encoding
            }

            if (fState_ == State::ePreparingHeaders) {
                StateTransition_ (State::eHeadersSent); // this flushes the headers
            }
            if (body2Write) {
                Assert (not chunkedTransferMode ());
                Assert (fState_ != State::eCompleted); // We PREVENT any writes when completed
                // See https://www.w3.org/Protocols/rfc2616/rfc2616-sec10.html - body must not be sent for not-modified, HEAD, etc
                if (this->hasEntityBody ()) {
                    fUseOutStream_.Write (*body2Write);
                }
            }
            Assert (fState_ >= State::eHeadersSent);
            fUseOutStream_.Flush (); // before completing - Abort, below, does nothing once completed
            StateTransition_ (State::eCompleted);
        }
        catch (...) {
            DbgTrace ("Exception during Response::End () automaticaly triggers Response::Abort()"_f);
            Abort ();
            Ensure (this->responseAborted ());
            Execution::ReThrow (); // but still rethrow so caller can see failure
        }
    }
    Ensure (fState_ == State::eCompleted);
    return not fAborted_;
}

void Response::Abort ()
{
#if USE_NOISY_TRACE_IN_THIS_MODULE_
    Debug::TraceContextBumper ctx{"Response::Abort()"};
#endif
    AssertExternallySynchronizedChecker::WriteContext declareContext{_fThisAssertExternallySynchronized};
    if (fState_ != State::eCompleted) {
        fState_   = State::eCompleted;
        fAborted_ = true;
        fUseOutStream_.Abort ();
        fSocket_.Close ();
        if (fBodyRawStream_ != nullptr) {
            fBodyRawStream_.Close ();
        }
    }
    Ensure (fState_ == State::eCompleted);
}

void Response::Redirect (const URI& url)
{
    AssertExternallySynchronizedChecker::WriteContext declareContext{_fThisAssertExternallySynchronized};
    Require (this->headersCanBeSet ());
    if (fBodyRawStream_ != nullptr) {
        fBodyRawStream_.Close ();
    }

    // PERHAPS should clear some header values???
    auto& updatableHeaders = this->rwHeaders ();
    updatableHeaders.connection (IO::Network::HTTP::Headers::eClose);
    updatableHeaders.location (url);
    this->status (HTTP::StatusCodes::kMovedPermanently);
    if (fState_ == State::ePreparingHeaders) {
        StateTransition_ (State::eHeadersSent); // this flushes the headers
    }
    Assert (fState_ >= State::eHeadersSent);
    StateTransition_ (State::eCompleted);
}

void Response::write (const span<const byte>& bytes)
{
#if USE_NOISY_TRACE_IN_THIS_MODULE_
    Debug::TraceContextBumper ctx{"Response::write()", "bytes=byte[{}]{}"_f, bytes.size (), bytes};
#endif
    AssertExternallySynchronizedChecker::WriteContext declareContext{_fThisAssertExternallySynchronized};
    Require (not this->responseCompleted ());
    Require (not this->responseStatusSent () or chunkedTransferMode ());
    if (fETagDigester_) {
        fETagDigester_->Write (bytes); // @todo - FIX - To send ETAG - we must use a trailer!!! - maybe other things as well!
    }
    fBodyRawStream_.Write (bytes);
    fBodyRawStreamLength_ += bytes.size ();
    Assert (fBodyRawStreamLength_ == fBodyRawStream_.GetWriteOffset ());

    size_t thisChunkSize = fBodyRawStreamLength_ - fBodyRowStreamLengthWhenLastChunkGenerated_; // compute when to chunk based on raw write size not compressed size cuz easier - for now --LGP 2024-06-26
    if (thisChunkSize > fAutoTransferChunkSize_.value_or (kAutomaticTransferChunkSize_Default) and not chunkedTransferMode ()) {
        rwHeaders ().transferEncoding (HTTP::TransferEncodings{HTTP::TransferEncoding::kChunked});
    }

    if (fState_ == State::ePreparingHeaders and chunkedTransferMode ()) {
        // must send first draft of headers before we can begin chunked transfer emitting
        // but cannot flush if not chunked transfer mode, cuz then we would be freezing content-length (unless we were handed it
        // externally, but we don't currently have an API for that -- LGP 2024-06-25 - could add promisedContentLength property(but that would disallow our compression)
        // maybe if/when we support trailers we wont need to worry about this.
        StateTransition_ (State::eHeadersSent); // this sends the headers (not necessarily all the way out over wire but through our pipeline)
        Assert (fState_ >= State::eHeadersSent);
    }

    FlushNextChunkIfNeeded_ ();
}

template <>
void Response::write (const String& s)
{
    Memory::StackBuffer<Character> maybeIgnoreBuf1;
    span<const Character>          thisData = s.GetData (&maybeIgnoreBuf1);
    string                         cpStr    = codeCvt ().String2Bytes<string> (thisData);
    if (not cpStr.empty ()) {
        write (as_bytes (span{cpStr.c_str (), cpStr.length ()}));
    }
}

void Response::printf (const wchar_t* format, ...)
{
    ////DEPRECATED
    AssertExternallySynchronizedChecker::WriteContext declareContext{_fThisAssertExternallySynchronized};
    va_list                                           argsList;
    va_start (argsList, format);
    String tmp = Characters::FormatV (format, argsList);
    va_end (argsList);
    write (tmp);
}

void Response::FlushNextChunkIfNeeded_ ()
{
    if (not fHeadMode_ and chunkedTransferMode ()) {
        size_t thisChunkSize = fBodyRawStreamLength_ - fBodyRowStreamLengthWhenLastChunkGenerated_; // compute when to chunk based on raw write size not compressed size cuz easier - for now --LGP 2024-06-26
        if (thisChunkSize > fAutoTransferChunkSize_.value_or (kAutomaticTransferChunkSize_Default)) {
            BLOB data2Write;
            if (this->fBodyCompressedStream_ != nullptr) {
                if (auto o = fBodyCompressedStream_.ReadAllAvailable ()) {
                    data2Write = *o;
                }
            }
            else {
                optional<Memory::InlineBuffer<byte>> aa = fBodyRawStream_.ReadAllAvailable ();
                if (aa.has_value ()) {
                    data2Write = BLOB{*aa};
                }
            }
            // Don't write empty chunks as they would mark the end of the response
            if (not data2Write.empty ()) {
                WriteChunk_ (data2Write);
                fBodyRowStreamLengthWhenLastChunkGenerated_ = fBodyRawStreamLength_;
            }
        }
    }
}

String Response::ToString (SensitiveData sensitiveData) const
{
    AssertExternallySynchronizedChecker::ReadContext declareContext{_fThisAssertExternallySynchronized};
    StringBuilder                                    sb = inherited::ToString (sensitiveData).SubString (0, -1); // strip trailing '}'
    sb << "Socket: "sv << fSocket_;
    sb << ", chunkedTransferMode: "sv << this->chunkedTransferMode ();
    sb << ", hasEntityBody: "sv << this->hasEntityBody ();
    sb << ", state: "sv << fState_;
    sb << ", codePage: "sv << fCodePage_;
    //sb << ", bodyRawStream_: "sv << fBodyRawStream_ ;       // @todo write seek pos, non-null etc
    //sb << ", protocolOutputStream: "sv << fProtocolOutputStream_ ;       // @todo write seek pos, non-null etc
    //sb << ", bodyCompressedStream_: "sv << fBodyCompressedStream_ ;       // @todo write seek pos, non-null etc
    sb << ", headMode: "sv << fHeadMode_;
    sb << ", ETagDigester: "sv << fETagDigester_.has_value ();
    sb << "}"sv;
    return sb;
}
