/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#ifndef _Stroika_Framework_WebServer_Request_h_
#define _Stroika_Framework_WebServer_Request_h_ 1

#include "Stroika/Frameworks/StroikaPreComp.h"

#include <optional>

#include "Stroika/Foundation/Characters/SensitiveData.h"
#include "Stroika/Foundation/Characters/String.h"
#include "Stroika/Foundation/Common/Common.h"
#include "Stroika/Foundation/Common/Property.h"
#include "Stroika/Foundation/DataExchange/InternetMediaType.h"
#include "Stroika/Foundation/DataExchange/VariantValue.h"
#include "Stroika/Foundation/IO/Network/HTTP/Request.h"
#include "Stroika/Foundation/IO/Network/URI.h"
#include "Stroika/Foundation/Streams/InputStream.h"

/**
 *  \note Code-Status:  <a href="Code-Status.md#Beta">Beta</a>
 */

namespace Stroika::Frameworks::WebServer {

    using namespace Stroika::Foundation;
    using Characters::String;
    using DataExchange::InternetMediaType;

    /**
     *  \brief this represents a HTTP request object for the WebServer module
     * 
     *  \note Satisfies Concepts:
     *      o   not copyable<Request>
     *      o   movable<Request>
     * 
     *  TODO:
     *      @todo Probably/possibly hide the fInputStream and other public
     *      @todo Maybe associated TextStream, and maybe readline method goes here
     *      @todo https://github.com/SophistSolutions/Stroika/issues/860 (STK-726) - support Transfer-Encoding: chunked (as we do for response)
     *
     *  \note   \em Thread-Safety   <a href="Thread-Safety.md#C++-Standard-Thread-Safety">C++-Standard-Thread-Safety</a>
     */
    class Request : public IO::Network::HTTP::Request {
        Stroika_PropertyOwner (Request);

    private:
        using inherited = IO::Network::HTTP::Request;

    public:
        /**
         */
        Request ()               = delete;
        Request (const Request&) = delete;
        Request (Request&& src)  = default;
        Request (const Streams::InputStream::Ptr<byte>& inStream);

    public:
        nonvirtual Request& operator= (const Request&)     = delete;
        nonvirtual Request& operator= (Request&&) noexcept = default;

    public:
        /**
         * Quicky impl. Need to improve this significantly.
         * Can call multiple times - but first time it blocks fetching data
         */
        nonvirtual Memory::BLOB GetBody ();

    public:
        /**
         *  Check the content-type of the argument (with InternetMediaTypesRegistry::IsA - so matches sub-types) and select 
         *  the appropriate parser to return the body as a VariantValue. 
         * 
         *  \note - this will block (calls GetBody()).
         *
         *  A body that cannot be read as its headers say is the client's error, so this throws a ClientErrorException, which the
         *  DefaultFaultInterceptor answers with its status:
         *      o   400 Bad Request where the body's text does not parse as its Content-Type says (e.g. malformed JSON, or text
         *          that is not UTF-8)
         *      o   415 Unsupported Media Type where its Content-Type is not one of those below
         *      o   as GetBodyStream () says, where the body is not what its Content-Encoding says
         *
         *  \note Supported InternetMediaTypes for message body content type:
         *      o   IsA (InternetMediaTypes::kJSON)       (uses Variant::JSON::Reader to interpret the content)
         * 
         *  \note if content type is missing, an empty VariantValue will be returned.
         * 
         *  @todo support more content types - for now just supports JSON (xml, and string for plain text)
         */
        nonvirtual DataExchange::VariantValue GetBodyVariantValue ();

    public:
        /**
         *  \brief mostly looks at Connection: ARG header, but if not there takes into account HTTP-version specific defaults.
         */
        Stroika_ReadOnlyProperty (bool, keepAliveRequested, GetKeepAliveRequested_);

    public:
        /**
         *  @todo unclear if this SB const?
         */
        nonvirtual Streams::InputStream::Ptr<byte> GetInputStream ();

    public:
        /**
         *  This returns a (generally unseekable) stream of bytes. 
         *  In most cases, this stream will be artificially narrowed to just the body part of the request.
         *  When a Content-Length is known, that is used to limit the stream. When a Transfer-Coding is used, that will return the apparent (decoded) bytes (NYI).
         *
         *  A request's Content-Encoding is decoded (RFC 9110, section 8.4): of its listed codings, applied in that order, the stream
         *  undoes the last first - so it gives the bytes as the sender had them before encoding. The codings decoded are deflate,
         *  gzip and zstd (each where its Compression::XXX::kSupported); "identity" is no coding. A body of no bytes
         *  is empty whatever its Content-Encoding. Headers' contentLength () still counts the bytes as sent - the encoded ones.
         *  A coding not decoded (any other, or one not built in) throws a ClientErrorException of status 415 Unsupported Media Type;
         *  the Connection checks this before a request's handler runs, and answers 415 itself.
         *
         *  \pre This may ONLY be called after the headers have been set (read) -- TODO DOCUMENT HOW THIS CAN BE CHECKED AND VERIFIED - I THINK ANSWER RESIDES IN CONNECTION OBJECT
         *
         *  \note GetBody () and GetBodyVariantValue () read this stream, so they too give the decoded bytes.
         *  \note A body that is not what its Content-Encoding says - not data of that coding at all, corrupt, or ending inside the
         *        coded data - is the client's error: reading it throws a ClientErrorException of status 400 Bad Request (RFC 9110,
         *        section 15.5.1). Other failures reading the body (e.g. of the connection) are thrown as they come.
         */
        nonvirtual Streams::InputStream::Ptr<byte> GetBodyStream ();

    public:
        /**
         *  \brief the Content-Encodings GetBodyStream () decodes: deflate, gzip and zstd, each where its Compression::XXX::kSupported
         *
         *  "identity" - no coding - is not listed, but is always accepted. A 415 answered for a coding not decoded lists these in its
         *  Accept-Encoding header (RFC 9110, section 15.5.16).
         *
         *  \pre Debug::AppearsDuringMainLifetime () - a ContentEncodings is not constexpr, so this is made during static initialization
         */
        static const IO::Network::HTTP::ContentEncodings kDecodedContentEncodings;

    public:
        /**
         *  \brief the body's bytes as sent: bounded as GetBodyStream () is, but with any Content-Encoding NOT decoded
         *
         *  \pre As for GetBodyStream ()
         */
        nonvirtual Streams::InputStream::Ptr<byte> GetRawBodyStream ();

    public:
        /**
         *  \note SensitiveData: masked by default - passed on to its URL and headers
         *  @see Characters::ToString ()
         */
        nonvirtual String ToString (Characters::SensitiveData sensitiveData = Characters::eMaskSensitiveData) const;

    private:
        nonvirtual bool GetKeepAliveRequested_ () const;

    private:
        Streams::InputStream::Ptr<byte> fInputStream_;
        Streams::InputStream::Ptr<byte> fRawBodyInputStream_; // the body as sent (limited by its Content-Length)
        Streams::InputStream::Ptr<byte> fBodyInputStream_;    // fRawBodyInputStream_, its Content-Encoding decoded
        optional<Memory::BLOB>          fBody_;
    };

}

/*
 ********************************************************************************
 ***************************** Implementation Details ***************************
 ********************************************************************************
 */
#include "Request.inl"

#endif /*_Stroika_Framework_WebServer_Request_h_*/
