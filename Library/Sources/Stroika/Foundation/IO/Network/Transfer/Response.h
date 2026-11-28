/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#ifndef _Stroika_Foundation_IO_Network_Transfer_Response_h_
#define _Stroika_Foundation_IO_Network_Transfer_Response_h_ 1

#include "Stroika/Foundation/StroikaPreComp.h"

#include "Stroika/Foundation/Characters/Charset.h"
#include "Stroika/Foundation/Characters/SensitiveData.h"
#include "Stroika/Foundation/Characters/String.h"
#include "Stroika/Foundation/Common/Common.h"
#include "Stroika/Foundation/Containers/Mapping.h"
#include "Stroika/Foundation/DataExchange/InternetMediaType.h"
#include "Stroika/Foundation/DataExchange/VariantValue.h"
#include "Stroika/Foundation/Memory/BLOB.h"
#include "Stroika/Foundation/Streams/InputStream.h"
#include "Stroika/Foundation/Time/Realtime.h"

#include "Stroika/Foundation/IO/Network/HTTP/Exception.h"
#include "Stroika/Foundation/IO/Network/HTTP/Headers.h"
#include "Stroika/Foundation/IO/Network/HTTP/Status.h"

#include "Stroika/Foundation/IO/Network/Transfer/Request.h"

/**
 *
 *  \note Code-Status:  <a href="Code-Status.md#Beta">Beta</a>
 *
 * TODO:
 *      @todo   Consider if Response::GetSucceeded () should return true or false for 3xx responses.
 *              I think its correct due to https://developer.mozilla.org/en-US/docs/Web/HTTP/Status 
 *              But maybe add GetFailed () as a return value for 400/500 responses and use that
 *              in Connection::Send()
 * 
 *      @todo   https://github.com/SophistSolutions/Stroika/issues/858 (STK-724) - IO::Network::Transfer::Request/Response should use IO::Network::HTTP::Headers (not mapping)
 */

namespace Stroika::Foundation::IO::Network::Transfer {

    using Characters::Charset;
    using Characters::String;
    using Containers::Mapping;
    using DataExchange::InternetMediaType;
    using Memory::BLOB;

    /**
     *  DESIGN NOTES:
     *      The Response can be constructed with a BLOB of data, or a binary stream. If constructed
     *      with a blob of data, the binary stream returned will be a reference to this data, and can be used
     *      to page out the data.
     *
     *      If constructed with a BinaryStream (NYI) - then the caller (Client::Send) can return before all the data
     *      is available. Any future calls on the Client may block (TBD???) or fail???
     *
     *      But then the data can be paged out without ever being accumulated into a single large buffer.
     *
     *      Note - if the use of a Response calls GetBLOB () - even if constructed with a stream - this will
     *      block reading in the stream.
     *
     *      If the caller gets GetResponseStream() - then calls to GetBLOB() will fail. Note - we COULD have
     *      kept the bytes around from the response stream as it came in, but that could in principle be large,
     *      and your probably using the Stream API to avoid having the entire thing in memory so we don't want
     *      to needlessly thwart that.
     *
     *      NOTE - as of 2014-10-08 - the only case that's implemented is the case of construction with a prefetched
     *      BLOB, and then repsenting THAT as a binary stream if requested.
     *
     *  @todo    NOTE IMPLICATIONS ABOUT COIPYING.
     *          HAVE FLAG CALLED "STREAMED_RESPONSE".
     *
     *          CTOR specifies this value and it cannot change and generally comes from request options.
     *          if streamed response, ILLEGAL to call GETBLOB() (throws IsStreamedResponse).
     *          If streamed response, copy of Response object copies Stream itself, which is (cuz all streams are
     *          logically smart pointers to data) - so multiple readers interfere with one another. threadsafe byt
     *          possibly not the expected behavior).
     * 
     *  @todo Subcalss from/Integrate with IO::Network::HTTP::Response
     */
    class Response {
    public:
        /**
         *  What an HTTPS server's certificate showed, and the operating system's verdict on it (fValidationStatus) - given to a
         *  Connection::Options::fCheckServerCertificate function, and returned with a Response when Connection::Options::fReturnSSLInfo.
         */
        struct SSLResultInfo {
            String fSubjectCommonName; // hostname declared
            String fSubjectCompanyName;
            String fStyleOfValidation; // a string saying how the cert was valid - for example 'Domain Control Validated'
            String fIssuer;
            BLOB   fSHA256Fingerprint; // of the certificate (its DER encoding) - to recognize one certificate, as a browser shows it

            enum class ValidationStatus : uint8_t {
                eNoSSL,
                eSSLOK,
                eCertNotYetValid, // startB date too soon
                eCertExpired,
                eHostnameMismatch,
                eSSLFailure, // generic - typically bad CERT - or bad trust
            };
            friend constexpr Common::EnumBounds<ValidationStatus> EnumBoundsOf (ValidationStatus)
            {
                return {ValidationStatus::eNoSSL, ValidationStatus::eSSLFailure};
            }
            ValidationStatus fValidationStatus{ValidationStatus::eNoSSL};

            /**
             *  @see Characters::ToString ();
             */
            nonvirtual String ToString () const;
        };

    public:
        /**
         *  The headers are what a server sent, so given as a Mapping, each is added to an HTTP::Headers (GetHeaders) - and one whose
         *  value Headers cannot read (a Content-Type that is no media type, say) is left out, with a trace line, rather than
         *  making this throw.
         */
        Response (const BLOB& data, HTTP::Status status, const Mapping<String, String>& headers,
                  const optional<SSLResultInfo>& sslInfo = optional<SSLResultInfo>{});
        Response (const BLOB& data, HTTP::Status status, const HTTP::Headers& headers,
                  const optional<SSLResultInfo>& sslInfo = optional<SSLResultInfo>{}); ///< \brief headers already read

    public:
        /**
         *  Returns true iff response is in the 200 range - indicating success. Even 3xx responses return false.
         *
         *  \note - for 300 and 100 responses, both GetSucceeded and GetFailed return false.
         */
        nonvirtual bool GetSucceeded () const;

    public:
        /**
         *  Returns true iff response is in the 4xx-5xxx range - indicating failure.
         *
         *  \note - for 300 and 100 responses, both GetSucceeded and GetFailed return false.
         */
        nonvirtual bool GetFailed () const;

    public:
        /**
         *  \see GetTypedData ()
         */
        nonvirtual BLOB GetData () const;

    public:
        /**
         *  Check the content-type of the argument (so far just JSON supported) and select the appropriate parser to return
         *  the body/GetData as a VariantValue.
         */
        nonvirtual DataExchange::VariantValue GetBodyVariantValue ();

    public:
        /**
         *  \brief combine the 'body' data with a content-type indicator into a combined structure.
         */
        nonvirtual TypedBLOB GetTypedData () const;

    public:
        /**
         *  TBD how this will work - use with caution. Unclear if you call twice you get same stream. Want to eventually
         *  support delayed read (so return before all data read.
         *
         *  \par Example Usage
         *      \code
         *          Response r = clientConn.GET ();
         *          VariantValue v = JSON::Reader{}.Read (r.GetDataBinaryInputStream ());
         *      \endcode
         */
        nonvirtual Streams::InputStream::Ptr<byte> GetDataBinaryInputStream () const;

    public:
        /**
         *  This is layered on top of GetDataBinaryInputStream(), but uses any Response headers, such as
         *  content type/charset, to help decode the text stream as best as possible (using CodeCvt).
         *
         *  \par Example Usage
         *      \code
         *          Response r = clientConn.GET ();
         *          String answer = r.GetDataTextInputStream ().ReadAll ();
         *      \endcode
         */
        nonvirtual Streams::InputStream::Ptr<Characters::Character> GetDataTextInputStream () const;

    public:
        /**
         */
        nonvirtual HTTP::Status GetStatus () const;

    public:
        /**
         */
        nonvirtual optional<SSLResultInfo> GetSSLResultInfo () const;

    public:
        /**
         *  An HTTP::Headers, so names compare ignoring case, as HTTP's do (a server may send "etag" or "content-type"), and the
         *  well-known headers read as typed properties (contentType, ETag, cacheControl ...). As<Mapping<String, String>> () gives
         *  them as a Mapping.
         */
        nonvirtual HTTP::Headers GetHeaders () const;

    public:
        /**
         * scans headers
         */
        nonvirtual optional<InternetMediaType> GetContentType () const; // scans headers

    public:
        /**
         * scans headers (Content-Type: xxx; charset=yyy)
         *
         *  Can be any name registered in https://www.iana.org/assignments/character-sets/character-sets.xhtml
         */
        nonvirtual optional<Charset> GetCharset () const;

    public:
        /**
         *  \note SensitiveData: masked by default - passed on to its headers
         *  @see Characters::ToString ();
         */
        nonvirtual String ToString (Characters::SensitiveData sensitiveData = Characters::eMaskSensitiveData) const;

    private:
        BLOB fData_;                                                               // usually empty, but provided for some methods like POST
        mutable optional<Streams::InputStream::Ptr<byte>> fDataBinaryInputStream_; // store so subsequent calls to GetBinaryStream() returns same offset/pointer
        mutable optional<Streams::InputStream::Ptr<Characters::Character>> fDataTextInputStream_;
        HTTP::Headers                                                      fHeaders_;
        HTTP::Status                                                       fStatus_{};
        optional<SSLResultInfo>                                            fServerEndpointSSLInfo_;
    };

}

/*
 ********************************************************************************
 ***************************** Implementation Details ***************************
 ********************************************************************************
 */
#include "Response.inl"

#endif /*_Stroika_Foundation_IO_Network_Transfer_Response_h_*/
