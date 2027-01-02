/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#ifndef _Stroika_Framework_WebServer_Response_h_
#define _Stroika_Framework_WebServer_Response_h_ 1

#include "Stroika/Frameworks/StroikaPreComp.h"

#include <vector>

#include "Stroika/Foundation/Characters/CodeCvt.h"
#include "Stroika/Foundation/Characters/CodePage.h"
#include "Stroika/Foundation/Characters/SensitiveData.h"
#include "Stroika/Foundation/Characters/String.h"
#include "Stroika/Foundation/Common/Common.h"
#include "Stroika/Foundation/Common/Property.h"
#include "Stroika/Foundation/Cryptography/Digest/Algorithm/MD5.h"
#include "Stroika/Foundation/Cryptography/Digest/Digester.h"
#include "Stroika/Foundation/DataExchange/Compression/Common.h"
#include "Stroika/Foundation/DataExchange/InternetMediaType.h"
#include "Stroika/Foundation/DataExchange/TypedBLOB.h"
#include "Stroika/Foundation/IO/Network/HTTP/Headers.h"
#include "Stroika/Foundation/IO/Network/HTTP/Response.h"
#include "Stroika/Foundation/IO/Network/HTTP/Status.h"
#include "Stroika/Foundation/IO/Network/Socket.h"
#include "Stroika/Foundation/IO/Network/URI.h"
#include "Stroika/Foundation/Memory/BLOB.h"
#include "Stroika/Foundation/Streams/BufferedOutputStream.h"
#include "Stroika/Foundation/Streams/OutputStream.h"
#include "Stroika/Foundation/Streams/SharedMemoryStream.h"

/*
 *  \note Code-Status:  <a href="Code-Status.md#Alpha">Alpha</a>
 *
 * TODO:
 *      @todo   REDO THE HTTPRESPONSE USING A BINARY OUTPUT STREAM.
 *              INTERNALLY - based on code page - construct a TEXTOUTPUTSTREAM wrapping that binary output stream!!!
 *              (partly done - but more todo)
 */

namespace Stroika::Frameworks::WebServer {

    using namespace Stroika::Foundation;
    using namespace Stroika::Foundation::IO::Network;

    using Characters::FormatString;
    using Characters::String;
    using DataExchange::InternetMediaType;
    using DataExchange::TypedBLOB;
    using HTTP::Status;
    using Memory::BLOB;

    /*
     *  \note Set headers (with this->rwHeaders()...) as early as practical (before calling write or Flush).
     *  \note To use chunked transfer encoding, specify automaticTransferChunkSize
     *      \code
     *        response->automaticTransferChunkSize (1024); // will begin chunking when this is exceeded on some write call
     *        ... then do 
     *        response->write (...);
     *      \endcode
     *
     *  \note Satisfies Concepts:
     *      o   not copyable<Response>
     *      o   movable<Response>
     * 
     *  TODO:
     *      @todo Support https://github.com/SophistSolutions/Stroika/issues/861 (STK-727) - HTTP Chunked Transfer Trailers. We do support
     *            chunked transfers, but require all the headers set first.
     * 
     *  \note   When todo compressed responses
     *          
     *          This can be handled a lot of ways:
     *              >   let the user specify by setting header flags
     *              >   automatically (based on accept-encoding headers)
     *              >   Based on the size of the response (no point compressing a single byte response)
     * 
     *          Since this decision requires data from the 'request' (accept-encoding headers) - its not made here. The caller (Connection)
     *          specifies this through the bodyEncoding property.
     * 
     *  \todo   Add API "write-content-encoded" - so caller can pass in pre-content-encoded content (e.g. an existing .zip file data)
     * 
     *  \note   Content-Length is computed as the headers are sent, unless the handler set it itself (headers ().contentLength ()),
     *          which is simpler left to this class. A Content-Length set by the handler describes the body as written, so it may
     *          not be combined with a body encoding that was applied (\pre checked as the headers are sent).
     *
     *          We want NO Content-Length if using chunked transfer:
     *              "The Content-Length header field MUST NOT be sent if these two lengths are different (i.e., if a Transfer-Encoding
     *              header field is present)"
     *                  https://www.w3.org/Protocols/rfc2616/rfc2616-sec4.html#sec4.4
     * 
     *          And if no chunked transfer, we are accumulating all the byte before sending anyhow - so we know the length.
     *
     *  \note   \em Thread-Safety   <a href="Thread-Safety.md#C++-Standard-Thread-Safety">C++-Standard-Thread-Safety</a>
     */
    class Response : public IO::Network::HTTP::Response {
        Stroika_PropertyOwner (Response);

    private:
        using inherited = IO::Network::HTTP::Response;

    public:
        /**
         */
        Response ()                = delete;
        Response (const Response&) = delete;
        Response (Response&& src)  = default;
        Response (const IO::Network::Socket::Ptr& s, const Streams::OutputStream::Ptr<byte>& outStream,
                  const optional<HTTP::Headers>& initialHeaders = nullopt);

    public:
        /**
         * Response must be completed (OK or Abort ()) before being destroyed
         */
        ~Response () = default;

    public:
        nonvirtual Response& operator= (const Response&)     = delete;
        nonvirtual Response& operator= (Response&&) noexcept = default;

    public:
        /**
         *  As HTTP::Response::rwHeaders (), and in Debug builds checks that the headers can still be set.
         *
         *  \pre this->headersCanBeSet ()
         *
         *  \note This and the status and statusAndOverrideReason properties below hide (are not virtual overrides of) the
         *        HTTP::Response ones: their checks apply when used through a WebServer::Response, not a plain HTTP::Response&.
         */
        nonvirtual HTTP::Headers& rwHeaders ();
        nonvirtual void           rwHeaders (const HTTP::Headers& newHeaders); ///< \brief replace all the headers

    public:
        /**
         *  As HTTP::Response::status.
         *
         *  \pre not this->responseStatusSent () - to set it
         */
        Stroika_Property (Status, status, GetStatus_, SetStatus_);

    public:
        /**
         *  As HTTP::Response::statusAndOverrideReason. The reason is written in the status line with each CR, LF and NUL in it
         *  as a space (RFC 9112, 4: a reason holds none of them) - so a reason quoting the request, as an exception's message
         *  may, cannot end the status line early and add a header of its own (HTTP response splitting).
         *
         *  \pre not this->responseStatusSent () - to set it
         */
        Stroika_Property (_StatusAndOverrideReason, statusAndOverrideReason, GetStatusAndOverrideReason_, SetStatusAndOverrideReason_);

    public:
        /**
         *  \brief the ETag this response will be sent with, if it ended now
         *
         *  This is headers ().ETag () if set. Otherwise, when autoComputeETag () and not chunkedTransferMode (), the digest of the body
         *  written so far. (headers ().ETag () holds the digest only once the status line and headers are sent: nothing computed is put
         *  in the headers before then.)
         */
        nonvirtual optional<HTTP::ETag> currentETag () const;

    public:
        /**
         *  If true, and if possible, and not already present, an eTag value will be automatically added to the response headers
         *  as the status line and headers are sent (so an ETag set explicitly in the headers wins).
         *
         *  Setting an ETag yourself does not turn this off: the explicit ETag wins, but the body is still hashed, so also set
         *  autoComputeETag (false) to save that work.
         * 
         *  As of Stroika 2.1b10, this is not done for 'chunked' transfer responses, because we don't yet support trailers.
         * 
         *  \pre this->state == ePreparingHeaders (before first write to body) to set
         */
        Stroika_Property (bool, autoComputeETag, GetAutoComputeETag_, SetAutoComputeETag_);

    public:
        /**
         *  \brief defaults to automatically chunking responses larger than a modest fixed size.
         *          
         *  When todo chunked encoding?
         *          
         *          You can always do chunked encoding for a response. But when is it best?
         *          
         *          You could do
         *              >   one chunk per write
         *              >   one chunk (not transfer-encoding: chunked) - full-response buffering
         *              >   Some fixed buffer size, and when that's exceeded, chunk
         * 
         *          In Stroika v3.0d7 and later, the caller may specify a target chunk-size, and when writes exceed this size,
         *          the transfer will be chunked automatically. Set this size to kNoChunkedTransfer to prevent chunking (nullopt just means default).
         * 
         *  \note This chunk-size threshold may refer to the compressed size, or uncompressed size as is convenient to the implementer, and is just
         *        a guideline, not strictly followed (except for the kNoChunkedTransfer special case where no chunking takes place).
         * 
         *  \note When combined with compression, due to chunking of the compression algorithm, this may not result in very uniformly
         *        sized chunks.
         * 
         *  \pre this->state == ePreparingHeaders (before first write to body) to set, but can always be read
         * 
         *  \pre value == nullopt or value > 0   (zero chunk size wouldn't make sense)
         */
        Stroika_Property (optional<size_t>, automaticTransferChunkSize, GetAutomaticTransferChunkSize_, SetAutomaticTransferChunkSize_);

    public:
        /**
         *  \brief sentinel value for automaticTransferChunkSize property - to disable chunked transfers
         */
        static constexpr size_t kNoChunkedTransfer = numeric_limits<size_t>::max ();

    public:
        /**
         *  \brief default value for automaticTransferChunkSize
         * 
         *  \note dont count on this value. Its subject to change. Maybe compute 'total message size' internally and compare with network FRAG size
         *        to do transfer-coding at a size that is just right to avoid extra packets.
         */
        static constexpr size_t kAutomaticTransferChunkSize_Default = 16 * 1024;

    public:
        /**
         *  \brief this corresponds to either headers().contentEncoding() or the compression part of headers().transferEncoding()
         * 
         *  \note - this is typically NOT set directly by users, and is set by the connection/message, based on the request
         *        'Accept-Encoding' headers.
         * 
         *  \pre this->headersCanBeSet() to set
         *  \pre all provided encodings, the library is built to support (caller should check)
         */
        Stroika_Property (optional<HTTP::ContentEncodings>, bodyEncoding, GetBodyEncoding_, SetBodyEncoding_);

    public:
        /**
         *  \brief returns true iff headers().transferMode().Contains (HTTP::TransferMode::kChunked) - but checks for nulls etc...
         * 
         *  Note - can change depending on other settings, like whether write() has been called, or automaticTransferChunkSize()
         * 
         *  \note CANNOT change after responseStatusSent()
         */
        Stroika_ReadOnlyProperty (bool, chunkedTransferMode, GetChunkedTransferMode_);

    public:
        /**
         *  Conversion applied to String objects to convert to bytes emitted to stream output.
         *  This value depends on the codePage property.
         * 
         *  \see https://github.com/SophistSolutions/Stroika/issues/1115 (STK-983)
         */
        Stroika_ReadOnlyProperty (Characters::CodeCvt<>, codeCvt, GetCodeCvt_);

    public:
        /*
         * Note - the code page is only applied to string/text conversions and content-types which are know text-based content types.
         * For ContentTypes
         *      o   text / * {avoid comment-character}
         *      o   application/json
         *  and any other content type that returns true to InternetMediaType::IsA (InternetMediaTypes::Wildcards::kText) the codepage is added to the content-type as in:
         *          "text/html; charset=UTF-8"
         *
         * codePage (value)
         *      \pre this->headersCanBeSet()
         *      \pre TotalBytesWritten == 0
         * 
         *  \note SEE https://github.com/SophistSolutions/Stroika/issues/1115 (STK-983)
         * 
         * \note - if DataExchange::InternetMediaTypeRegistry::sThe.IsA (InternetMediaTypes::Wildcards::kText, fContentType_), then
         *         the character set will be automatically folded into the used contentType. To avoid this, 
         *         Use UpdateHeader() to modify the contenttype field directly.
         * 
         *  \pre this->headersCanBeSet() to set
         */
        Stroika_Property (Characters::CodePage, codePage, GetCodePage_, SetCodePage_);

    public:
        /*
         * \brief the contentType is a short-hand for headers().contentType (or rwHeaders().contentType);
         *
         *  \pre this->headersCanBeSet() to set
         * 
         *  NOTE - if DataExchange::InternetMediaTypeRegistry::sThe.IsA (InternetMediaTypes::Wildcards::kText, contentType), then
         *  the character set will be automatically folded into the used contentType (on WRITES to the property - not reads).
         *      @todo revisit this - I think I always use character set if you use write API taking strings)--LGP 2024-06-22
         */
        Stroika_Property (optional<InternetMediaType>, contentType, GetContentType_, SetContentType_);

    public:
        /**
         * some responses will not have an entity body, like a response to a HEAD, method for example. A Stroika 
         * response has an entityBody iff the user has called a 'write' method on response?? _ NO WAHT ABOUT HEAD
         * 
         * roughly:
         *   (not fHeadMode_ and this->status () != HTTP::StatusCodes::kNotModified and contentLength() > 0)
         * 
         *   \see https://www.w3.org/Protocols/rfc2616/rfc2616-sec7.html#sec7
         */
        Stroika_ReadOnlyProperty (bool, hasEntityBody, GetHasEntityBody_);

    public:
        /**
         *  Check this (readonly) property before updating headers. For now, this is the same as this->state == ePreparingHeaders
         * 
         *  \note - even HTTP 1.1 allows for headers to be sent AFTER we've started sending chunks, so this interpretation MAY
         *        change over time, but the current implementation only allows setting headers while in the preparingHeaders state
         *        (so in other words, before any calls to Flush or write).
         */
        Stroika_ReadOnlyProperty (bool, headersCanBeSet, GetHeadersCanBeSet_);

    public:
        /**
         *  Once set to true, this cannot be set false. It defaults to false;
         * 
         *  \pre not this->responseStatusSent()
         */
        Stroika_Property (bool, headMode, GetHeadMode_, SetHeadMode_);

    public:
        /**
         *  \brief rarely used, but used in 'Created' 201 responses, and redirects
         */
        Stroika_Property (optional<URI>, location, GetLocation_, SetLocation_);

    public:
        /**
         *  Returns true iff the response has been aborted with a call to response.Abort ()
         *  \note - responseAborted() implies responseCompleted();
         */
        Stroika_ReadOnlyProperty (bool, responseAborted, GetResponseAborted_);

    public:
        /**
         *  Returns true once the response has been completed and fully flushed. No further calls to write() are allowed at that point.
         *  \note -  responseCompleted() doesn't mean correctly - could be responseAborted too.
         */
        Stroika_ReadOnlyProperty (bool, responseCompleted, GetResponseCompleted_);

    public:
        /**
         *  Returns true once the response status code has been sent (so most things cannot be changed after this); note responseStatus and
         *  the initial bunch of headers (excluding trailers) all set at the same time (so this also checks for all non-trial headers being sent).
         */
        Stroika_ReadOnlyProperty (bool, responseStatusSent, GetResponseStatusSent_);

    public:
        /**
         *  \note about states - certain properties (declared here and inherited) - like rwHeaders, and writes to properties like (XXX) cannot be done
         *        unless the current state is ePreparingHeaders; and these are generally checked with assertions.
         * 
         *  \note state ordering corresponds to a progression - so new states always correspond to larger numbers, and states
         *        never go backwards
         */
        enum class State : uint8_t {
            ePreparingHeaders, // A newly constructed Response starts out ePreparingHeaders state
            eHeadersSent,      // headers have now been sent over the wire
            eCompleted,        // and finally to Completed
        };
        friend constexpr Foundation::Common::EnumBounds<State> EnumBoundsOf (State)
        {
            return {State::ePreparingHeaders, State::eCompleted};
        }

    public:
        /**
         *  The state may be changed by calls to Abort (), End (), Flush (), Redirect (), and more...
         *  
         *  \note as the design of the HTTP server changes, the list of States may change, so better to check properties
         *        like headersCanBeSet, or responseStatusSent, rather than checking the state explicitly.
         */
        Stroika_ReadOnlyProperty (State, state, GetState_);

    public:
        /**
         * This begins sending the parts of the message which have already been accumulated to the client.
         * Its illegal to modify anything in the headers etc - after this - but additional writes can happen
         * IFF you first set the respose.transferEncoding mode to TransferEncoding::kChunked, or because of automaticTransferChunkSize
         *
         * This does NOT End the response, and it CAN be called arbitrarily many times (even after the response has completed - though
         * its pointless then).
         * 
         * This can be called in any state.
         * 
         *  \note some of this restriction on headers is due to lack of support for trailers - which maybe supported by this class at some point --LGP 2024-06-29
         */
        nonvirtual void Flush ();

    public:
        /**
         * This method enforces that the given request has been handled. Its illegal to write to this request object again, or modify
         * any aspect of it (except for calling Abort on it).
         * 
         *  End () does nothing if it was already completed.
         * 
         *  This returns true if the response was ended normally (even if it ended prior to this call) and false if the response was
         *  aborted (abort this->Abort() called) - even if the abort was after the response status was sent.
         * 
         *  \note An internal failure in End (say because the outgoing socket was closed) will internally mark the Response
         *        as aborted (and completed), as if a call to Abort() had been done
         *
         *  \post this->responseCompleted ()      (even if exiting the routine via exception)
         */
        nonvirtual bool End ();

    public:
        /**
         * This can be called anytime, but has no effect if the status = eCompleted. It has the effect of throwing away all
         * unsent data, and closing the associated socket.
         *
         *  Can be called in any state.
         *  \post this->responseCompleted ()
         */
        nonvirtual void Abort ();

    public:
        /**
         * \brief End processing of this response, and direct the client to retry the request at the given url.
         *
         *  This sends status 301 (Moved Permanently), which a browser may remember. To send another status, such as 302 or 307, set the
         *  properties status and location instead, and return from the handler.
         *
         *  Anything already written is sent as the body of the response. Browsers go to the url without showing it.
         *
         *  \pre this->headersCanBeSet ()
         *  \post this->responseCompleted ()
         */
        nonvirtual void Redirect (const URI& url);

    public:
        /**
         *  Depending on modes, write MAY or MAY NOT call Flush () sending the headers. So callers
         *  should set any headers before calling write (or printf which calls write).
         * 
         *  Note for string and wchar_t* writes, this uses this->codePage to encode the characters.
         * 
         *  write (TypedBLOB) is short-hand for setting the contentType, and then writing the BLOB.
         * 
         *  \pre not this->responseCompleted ()
         *  \pre not this->responseStatusSent () or (this->headers ().transferEncoding ()->Contains (HTTP::TransferEncoding::kChunked)))
         */
        nonvirtual void write (const span<const byte>& b);
        nonvirtual void write (const TypedBLOB& b);
        template <Characters::IConvertibleToString T>
        nonvirtual void write (T&& s);
        template <typename CHAR_T, typename... ARGS>
        nonvirtual void write (const FormatString<CHAR_T>& f, ARGS&&... args);
        template <Characters::IFormatLiteral FORMAT_LITERAL, typename... ARGS>
        nonvirtual void write (const FORMAT_LITERAL& f, ARGS&&... args); ///< \brief f "..."_f: args checked at compile time

    public:
        // @todo deprecate lowercase write() - lowercase implies stdC++ like functionality and not true here
        template <typename T>
        nonvirtual void Write (T t)
        {
            write (t);
        }

    public:
        // @todo deprecate lowercase write() - lowercase implies stdC++ like functionality and not true here
        template <typename T>
        nonvirtual void WriteLn (T t)
        {
            writeln (t);
        }

    public:
        /**
         *  writeln () does a write, followed by writing a CRLF
         *      @todo add overloads like write()
         */
        nonvirtual void writeln (const String& e);

    public:
        /**
         *  \note SensitiveData: masked by default - passed on to its headers
         *  @see Characters::ToString ();
         */
        nonvirtual String ToString (Characters::SensitiveData sensitiveData = Characters::eMaskSensitiveData) const;

    private:
        nonvirtual bool GetChunkedTransferMode_ () const;
        nonvirtual Characters::CodeCvt<>    GetCodeCvt_ () const;
        nonvirtual bool                     GetHasEntityBody_ () const;
        nonvirtual bool                     GetHeadersCanBeSet_ () const;
        nonvirtual bool                     GetResponseAborted_ () const;
        nonvirtual bool                     GetResponseCompleted_ () const;
        nonvirtual bool                     GetResponseStatusSent_ () const;
        nonvirtual State                    GetState_ () const;
        nonvirtual Status                   GetStatus_ () const;
        nonvirtual void                     SetStatus_ (Status newStatus);
        nonvirtual _StatusAndOverrideReason GetStatusAndOverrideReason_ () const;
        nonvirtual void                     SetStatusAndOverrideReason_ (const _StatusAndOverrideReason& newStatusAndOverrideReason);
        nonvirtual bool                     GetAutoComputeETag_ () const;
        nonvirtual void                     SetAutoComputeETag_ (bool autoComputeETagValue);
        nonvirtual optional<size_t> GetAutomaticTransferChunkSize_ () const;
        nonvirtual void             SetAutomaticTransferChunkSize_ (const optional<size_t>& automaticTransferChunkSizeValue);
        nonvirtual optional<HTTP::ContentEncodings> GetBodyEncoding_ () const;
        nonvirtual void                             SetBodyEncoding_ (const optional<HTTP::ContentEncodings>& bodyEncodingValue);
        nonvirtual Characters::CodePage GetCodePage_ () const;
        nonvirtual void                 SetCodePage_ (const Characters::CodePage& codePageValue);
        nonvirtual optional<InternetMediaType> GetContentType_ () const;
        nonvirtual void                        SetContentType_ (const optional<InternetMediaType>& contentTypeValue);
        nonvirtual bool                        GetHeadMode_ () const;
        nonvirtual void                        SetHeadMode_ (bool headModeValue);
        nonvirtual optional<URI> GetLocation_ () const;
        nonvirtual void          SetLocation_ (const optional<URI>& locationValue);

    private:
        nonvirtual void FlushNextChunkIfNeeded_ ();

    private:
        /*
         *  Adds to the headers, just before they are sent, the ones this class computes: Content-Length (unless chunked, or a HEAD
         *  response, or already set) and ETag (when autoComputeETag, and not already set).
         */
        nonvirtual void SetComputedHeaders_ ();

    private:
        nonvirtual void StateTransition_ (State to);

    private:
        nonvirtual void ApplyBodyEncodingIfNeeded_ ();

    private:
        /*
         * argument rawBytes already compressed if appropriate - just emits/flushes the chunk
         */
        nonvirtual void WriteChunk_ (span<const byte> rawBytes);

    private:
        nonvirtual InternetMediaType AdjustContentTypeForCodePageIfNeeded_ (const InternetMediaType& ct) const;

    private:
        using ETagDigester_ = Cryptography::Digest::IncrementalDigester<Cryptography::Digest::Algorithm::MD5, String>;

    private:
        IO::Network::Socket::Ptr         fSocket_;
        Streams::OutputStream::Ptr<byte> fProtocolOutputStream_; // socket stream - either regular socket, or SSL socket stream
#if !qCompilerAndStdLib_enum_with_bitLength_opequals_Buggy
        State fState_ : 3 {State::ePreparingHeaders};
        bool  fHeadMode_ : 1 {false};
        bool  fAborted_ : 1 {false};
#else
        State fState_{State::ePreparingHeaders};
        bool  fHeadMode_{false};
        bool  fAborted_{false};
#endif
        optional<size_t>                      fAutoTransferChunkSize_{nullopt};
        optional<HTTP::ContentEncodings>      fBodyEncoding_;  // either contentEncoding or transferEncodings for compression
        Streams::InputOutputStream::Ptr<byte> fBodyRawStream_; // write (span<const byte>) appends to this
        size_t fBodyRawStreamLength_{}; // same as fBodyRawStream_.GetWriteOffset (), but accessible after fBodyRawStream_.CloseWrite ()
        size_t fBodyRowStreamLengthWhenLastChunkGenerated_{};
        Streams::InputStream::Ptr<byte> fBodyCompressedStream_; // if not null, implies a bodyEncoding, and this is a typically smaller compressed version of fBodyRawStream_
        Streams::BufferedOutputStream::Ptr<byte> fUseOutStream_; // wrapper on fProtocolOutputStream_ to provide buffering
        Characters::CodePage                     fCodePage_{Characters::WellKnownCodePages::kUTF8};
        mutable optional<Characters::CodeCvt<>>  fCodeCvt_;      // for now, cache derived from fCodePage_ --LGP 2024-06-30
        optional<ETagDigester_>                  fETagDigester_; // dual use - if present, then flag for autoComputeETag mode as well

    public:
        // DEPRECATED - kept only so code written for older Stroika versions keeps compiling
        [[deprecated ("Since Stroika v3.0d6 - use write with _f strings")]] void printf (const wchar_t* format, ...);
        [[deprecated ("Since Stroika v3.0d7 use span overload)")]] void          write (const byte* s, const byte* e)
        {
            Require (s <= e);
            write (span<const byte>{s, e});
        }
        [[deprecated ("Since Stroika v3.0d6 - use write with _f strings")]] void write (const wchar_t* s, const wchar_t* e)
        {
            write (span<const wchar_t>{s, e});
        }
    };
    template <>
    void Response::write (const String& e);

}

/*
 ********************************************************************************
 ***************************** Implementation Details ***************************
 ********************************************************************************
 */
#include "Response.inl"

#endif /*_Stroika_Framework_WebServer_Response_h_*/
