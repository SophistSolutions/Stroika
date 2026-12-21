/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#ifndef _Stroika_Foundation_IO_Network_HTTP_Headers_h_
#define _Stroika_Foundation_IO_Network_HTTP_Headers_h_ 1

#include "Stroika/Foundation/StroikaPreComp.h"

#include "Stroika/Foundation/Characters/SensitiveData.h"
#include "Stroika/Foundation/Characters/String.h"
#include "Stroika/Foundation/Common/Common.h"
#include "Stroika/Foundation/Common/Property.h"
#include "Stroika/Foundation/Containers/Association.h"
#include "Stroika/Foundation/Containers/Collection.h"
#include "Stroika/Foundation/Containers/Mapping.h"
#include "Stroika/Foundation/Containers/Sequence.h"
#include "Stroika/Foundation/Containers/SequencedAssociation.h"
#include "Stroika/Foundation/Containers/Set.h"
#include "Stroika/Foundation/DataExchange/InternetMediaType.h"
#include "Stroika/Foundation/Debug/AssertExternallySynchronizedChecker.h"
#include "Stroika/Foundation/IO/Network/HTTP/CacheControl.h"
#include "Stroika/Foundation/IO/Network/HTTP/ContentEncoding.h"
#include "Stroika/Foundation/IO/Network/HTTP/Cookie.h"
#include "Stroika/Foundation/IO/Network/HTTP/ETag.h"
#include "Stroika/Foundation/IO/Network/HTTP/IfNoneMatch.h"
#include "Stroika/Foundation/IO/Network/HTTP/KeepAlive.h"
#include "Stroika/Foundation/IO/Network/HTTP/TransferEncoding.h"
#include "Stroika/Foundation/IO/Network/URI.h"
#include "Stroika/Foundation/Memory/Optional.h"

/**
 */
namespace Stroika::Foundation::IO::Network::HTTP {

    using Characters::String;
    using Common::KeyValuePair;
    using Containers::Association;
    using Containers::Collection;
    using Containers::Mapping;
    using Containers::Sequence;
    using Containers::Set;
    using DataExchange::InternetMediaType;
    using Traversal::Iterable;

    /** 
     * standard HTTP headers one might want to access/retrieve
     */
    namespace HeaderName {

        constexpr string_view kAcceptEncoding                = "Accept-Encoding"sv;
        constexpr string_view kAccessControlAllowCredentials = "Access-Control-Allow-Credentials"sv;
        constexpr string_view kAccessControlAllowOrigin      = "Access-Control-Allow-Origin"sv;
        constexpr string_view kAccessControlAllowHeaders     = "Access-Control-Allow-Headers"sv;
        constexpr string_view kAccessControlAllowMethods     = "Access-Control-Allow-Methods"sv;
        constexpr string_view kAccessControlRequestHeaders   = "Access-Control-Request-Headers"sv;
        constexpr string_view kAccessControlMaxAge           = "Access-Control-Max-Age"sv;
        constexpr string_view kAge                           = "Age"sv;
        constexpr string_view kAllow                         = "Allow"sv;
        constexpr string_view kAuthorization                 = "Authorization"sv;
        constexpr string_view kCacheControl                  = "Cache-Control"sv;
        constexpr string_view kContentDisposition            = "Content-Disposition"sv;
        constexpr string_view kContentEncoding               = "Content-Encoding"sv;
        constexpr string_view kContentLength                 = "Content-Length"sv;
        constexpr string_view kContentType                   = "Content-Type"sv;
        constexpr string_view kConnection                    = "Connection"sv;
        constexpr string_view kCookie                        = "Cookie"sv;
        constexpr string_view kDate                          = "Date"sv;
        constexpr string_view kETag                          = "ETag"sv;
        constexpr string_view kExpect                        = "Expect"sv;
        constexpr string_view kExpires                       = "Expires"sv;
        constexpr string_view kHost                          = "Host"sv;
        constexpr string_view kIfNoneMatch                   = "If-None-Match"sv;
        constexpr string_view kIfModifiedSince               = "If-Modified-Since"sv;
        constexpr string_view kKeepAlive                     = "Keep-Alive"sv;
        constexpr string_view kLastModified                  = "Last-Modified"sv;
        constexpr string_view kLocation                      = "Location"sv;
        constexpr string_view kOrigin                        = "Origin"sv;
        constexpr string_view kReferrer                      = "Referer"sv; // intentionally spelled this way - misspelled in the HTTP RFC
        constexpr string_view kRetryAfter                    = "Retry-After"sv;
        constexpr string_view kServer                        = "Server"sv;
        constexpr string_view kSetCookie                     = "Set-Cookie"sv;
        constexpr string_view kSOAPAction                    = "SOAPAction"sv;
        constexpr string_view kTransferEncoding              = "Transfer-Encoding"sv;
        constexpr string_view kUserAgent                     = "User-Agent"sv;
        constexpr string_view kVary                          = "Vary"sv;

    }

    /**
     *  \note from https://www.ietf.org/rfc/rfc2616.txt
     *      The field-names given are not limited to the set of standard
     *      request-header fields defined by this specification. Field names are
     *      case-insensitive.
     */
    constexpr auto kHeaderNameEqualsComparer  = String::EqualsComparer{Characters::eCaseInsensitive};
    constexpr auto kHeaderNameInOrderComparer = String::LessComparer{Characters::eCaseInsensitive};

    /**
     * \brief roughly equivalent to Association<String,String>, except that the class is smart about certain
     *        keys and will automatically fold them together.
     * 
     *  \note A header is written as one line, "name: value", so neither its name nor its value may hold a CR, LF or NUL
     *        (RFC 9110, 5.1 and 5.5). Written anyway, a CR LF would end the line early, and what followed it would be read as
     *        another header, or as a second message (HTTP response splitting). So Add, Set and each property's setter throw
     *        DataExchange::BadFormatException, changing nothing, when given a name or value that would be written with one of
     *        them. Text from outside the program - from a request, or a user - must have them removed or encoded first.
     *
     *  \note From https://www.rfc-editor.org/rfc/rfc7230#section-3.2.2
     * 
     *      The order in which header fields with differing field names are
     *      received is not significant.  However, it is good practice to send
     *      header fields that contain control data first, such as Host on
     *      requests and Date on responses, so that implementations can decide
     *      when not to handle a message as early as possible.  A server MUST NOT
     *      apply a request to the target resource until the entire request
     *      header section is received, since later header fields might include
     *      conditionals, authentication credentials, or deliberately misleading
     *      duplicate header fields that would impact request processing.
     *
     *      A sender MUST NOT generate multiple header fields with the same field
     *      name in a message unless either the entire field value for that
     *      header field is defined as a comma-separated list [i.e., #(values)]
     *      or the header field is a well-known exception (as noted below).
     *
     *      A recipient MAY combine multiple header fields with the same field
     *      name into one "field-name: field-value" pair, without changing the
     *      semantics of the message, by appending each subsequent field value to
     *      the combined field value in order, separated by a comma.  The order
     *      in which header fields with the same field name are received is
     *      therefore significant to the interpretation of the combined field
     *      value; a proxy MUST NOT change the order of these field values when
     *      forwarding a message.
     *
     *          Note: In practice, the "Set-Cookie" header field ([RFC6265]) often
     *          appears multiple times in a response message and does not use the
     *          list syntax, violating the above requirements on multiple header
     *          fields with the same name.  Since it cannot be combined into a
     *          single field-value, recipients ought to handle "Set-Cookie" as a
     *          special case while processing header fields.  (See Appendix A.2.3
     *          of [Kri2001] for details.)
     */
    class Headers {
        Stroika_PropertyOwner (Headers);

    public:
        /**
         *  Each well-known header is a property (Stroika_Property): \c h.date () or \c h.date reads it, \c h.date = when or
         *  \c h.date (when) sets it - nullopt, for an optional one, removes it. Copying (and moving) a Headers copies its values.
         */
        Headers ()                   = default;
        Headers (Headers&& src)      = default;
        Headers (const Headers& src) = default;
        explicit Headers (const Iterable<pair<String, String>>& src);
        explicit Headers (const Iterable<KeyValuePair<String, String>>& src);

    public:
        nonvirtual Headers& operator= (Headers&& rhs) noexcept = default;
        nonvirtual Headers& operator= (const Headers& rhs)     = default;

#if qStroika_Foundation_Debug_AssertExternallySynchronizedChecker_Enabled
    public:
        /**
         *  Allow users of the Headers object to have it share a 'assure externally synchronized' context.
         */
        void SetAssertExternallySynchronizedCheckerContext (const shared_ptr<Debug::AssertExternallySynchronizedChecker::SharedContext>& sharedContext);
#endif

    public:
        /**
         *  For now - this returns 0 or one value.
         *  @todo - this should return ALL matching if there are multiple.
         */
        nonvirtual optional<String> LookupOne (const String& name) const;

    public:
        /**
         *  Every line of the given name, in the order added. Some headers can appear more than once (such as Set-Cookie and
         *  WWW-Authenticate), and the order of one name's lines matters (RFC 9110, 5.3) - so a Sequence.
         */
        nonvirtual Sequence<String> LookupAll (const String& name) const;

    public:
        /**
         *  Add (or sometimes replace) the given header name/value pair. Whether this replaces
         *  or adds depends on the particular headerName. Some which are recognized to appear just once
         *  are replaced (such as Cookie); Some are recognized as appearing multiple times (such as Set-Cookie)
         *  and these are appended. Use Set/Remove to avoid ambiguity.
         *
         *  Throws DataExchange::BadFormatException if headerName or value holds a CR, LF or NUL (the class's note says why), and
         *  whatever reading value as that header throws (e.g. ClientErrorException for a Content-Length that is not a number).
         */
        nonvirtual void Add (const String& headerName, const String& value);
        nonvirtual void Add (const KeyValuePair<String, String>& hrdAndValue);
        nonvirtual void Add (const pair<String, String>& hrdAndValue);

    public:
        /**
         *  \brief not the same as assignment - only for headers set in argument, replace those in this header object.
         */
        nonvirtual void AddAll (const Headers& headers);

    public:
        /**
         */
        nonvirtual void operator+= (const pair<String, String>& hrdAndValue);
        nonvirtual void operator+= (const KeyValuePair<String, String>& hrdAndValue);
        nonvirtual void operator+= (const Headers& headers);

    public:
        /**
         *  Remove ALL occurrences of the given header name.
         *  For the two-arg overload, remove the given header with teh given value.
         * 
         *  Returns the number of items removed.
         */
        nonvirtual size_t Remove (const String& headerName);
        nonvirtual size_t Remove (const String& headerName, const String& value);

    public:
        /**
         *  Set to any string value, or to nullopt to clear the option.
         *
         *  Throws DataExchange::BadFormatException if headerName or value holds a CR, LF or NUL (the class's note says why).
         */
        nonvirtual void Set (const String& headerName, const optional<String>& value);

    public:
        /**
         *  \see https://www.w3.org/Protocols/rfc2616/rfc2616-sec14.html#sec14.3
         */
        Stroika_Property (optional<ContentEncodings>, acceptEncoding, GetAcceptEncoding_, SetAcceptEncoding_);

    public:
        /**
         *  The optional<String> value of the Access-Control-Allow-Origin header.
         *  \see https://developer.mozilla.org/en-US/docs/Web/HTTP/Headers/Access-Control-Allow-Origin
         *
         *  This can be nullopt (meaning not present), "*", or a hostname[:port] 
         */
        Stroika_Property (optional<String>, accessControlAllowOrigin, GetAccessControlAllowOrigin_, SetAccessControlAllowOrigin_);

    public:
        /**
         *  The optional<CacheControl> value of the Allow header.
         *  \see https://developer.mozilla.org/en-US/docs/Web/HTTP/Headers/Allow
         *
         *  This property automatically parses the header into an set of strings (because order here doesn't matter) 
         */
        Stroika_Property (optional<Containers::Set<String>>, allow, GetAllow_, SetAllow_);

    public:
        /**
         * \brief typically, the value will be missing, or "Bearer xxx"
         *  \see https://datatracker.ietf.org/doc/html/rfc7235 (not great reference)
         *  \note confusing name authorization due to HTTP authorization name - really refers to mix of authentication/authorization (AUTH)
         */
        Stroika_Property (optional<String>, authorization, GetAuthorization_, SetAuthorization_);

    public:
        /**
         *  \brief HTTP Response header controlling how clients will cache this response.
         * 
         *  The optional<CacheControl> value of the Cache-Control header.
         * 
         *   From https://tools.ietf.org/html/rfc7234#page-5
         * 
         *      Although caching is an entirely OPTIONAL feature
         *      of HTTP, it can be assumed that reusing a cached response is
         *      desirable and that such reuse is the default behavior when no
         *      requirement or local configuration prevents it.  Therefore, HTTP
         *      cache requirements are focused on preventing a cache from either
         *      storing a non-reusable response or reusing a stored response
         *      inappropriately, rather than mandating that caches always store and
         *      reuse particular responses.
         * 
         *  https://tools.ietf.org/html/rfc2616#section-13.4
         * 
         *      Unless specifically constrained by a cache-control (section 14.9)
         *      directive, a caching system MAY always store a successful response
         *      (see section 13.8) as a cache entry, MAY return it without validation
         *      if it is fresh, and MAY return it after successful validation. If
         *      there is neither a cache validator nor an explicit expiration time
         *      associated with a response, we do not expect it to be cached, but
         *      certain caches MAY violate this expectation (for example, when little
         *      or no network connectivity is available).
         * 
         * But then contradicting the above
         * https://tools.ietf.org/html/rfc2616#section-9.5
         *      (about POST)
         *      Responses to this method are not cacheable, unless the response
         *      includes appropriate Cache-Control or Expires header fields
         * 
         *  similarly for PUT/POST/DELETE (from same document) - those appear to not be cacheable.
         */
        Stroika_Property (optional<CacheControl>, cacheControl, GetCacheControl_, SetCacheControl_);

    public:
        /**
         *  Value of the HTTP 1.1 and earlier Connection header (connection property).
         */
        enum ConnectionValue {
            eKeepAlive,
            eClose,
        };

    public:
        /**
         *  The optional<ConnectionValue> value of the Connection header.
         *
         *  Header mostly just used for HTTP 1.1 and earlier.
         */
        Stroika_Property (optional<ConnectionValue>, connection, GetConnection_, SetConnection_);

    public:
        /**
         *  \see https://www.w3.org/Protocols/rfc2616/rfc2616-sec14.html#sec14.11
         * 
         *  \note - docs not super clear, but it appears there CAN be more than one encoding, and they are done in order, one after the other
         */
        Stroika_Property (optional<ContentEncodings>, contentEncoding, GetContentEncoding_, SetContentEncoding_);

    public:
        /**
         *  The optional<uint64_t> value of the Content-Length header: read with contentLength (), set with contentLength = v or
         *  contentLength (v) (nullopt removes it).
         *  \note this refers to the (possibly encoded) size in bytes of the HTTP payload body (so if zipped its the size of the zipfile not the size after unzip).
         *  \note Set from text (Add, Set), a value that is not digits - or a list of different values - throws ClientErrorException:
         *        RFC 9112 (6.3) makes it an unrecoverable error.
         *
         *  \par Example Usage
         *      \code
         *          optional<uint64_t> contentLength = fHeaders_.contentLength ();
         *          fHeaders_.contentLength = 1024;
         *      \endcode
         */
        Stroika_Property (optional<uint64_t>, contentLength, GetContentLength_, SetContentLength_);

    public:
        /**
         *  The optional<InternetMediaType> value of the Content-Type header.
         *
         *  \par Example Usage
         *      \code
         *          optional<InternetMediaType> contentType = fHeaders_.contentType ();
         *          fHeaders_.contentType (nullopt); // remove the content-type header
         *      \endcode         
         */
        Stroika_Property (optional<InternetMediaType>, contentType, GetContentType_, SetContentType_);

    public:
        /**
         *  \brief The HTTP Content-Disposition header indicates whether content should be displayed inline in the browser as a web page or part of a web page or downloaded as an attachment locally
         *
         *  \par Example Usage
         *      \code
         *          fHeaders_.contentDisposition ("inline");        // default value
         *          fHeaders_.contentDisposition ("attachment");    // file should be downloaded
         *          fHeaders_.contentDisposition ("attachment; filename=\"foo.jpg\"");
         *      \endcode         
         */
        Stroika_Property (optional<String>, contentDisposition, GetContentDisposition_, SetContentDisposition_);

    public:
        /**
         *  \brief The Date header: when the message was sent (RFC 9110 section 6.6.1), held in UTC (a DateTime assigned is converted).
         *
         *  The header is read and written with DateTime::kHTTPDateFormat - written as "Sun, 06 Nov 1994 08:49:37 GMT", and read in
         *  any of HTTP's date forms. One that cannot be read is taken as no Date header.
         */
        Stroika_Property (optional<Time::DateTime>, date, GetDate_, SetDate_);

    public:
        /**
         *  @see https://developer.mozilla.org/en-US/docs/Web/HTTP/Headers/Cookie
         * 
         *  if the list is empty, this corresponds to no header present
         *
         *  The cookies are in order: the browser lists cookies of one name longest path first (RFC 6265, 5.4), and servers commonly
         *  take the first (@see CookieList).
         */
        Stroika_Property (CookieList, cookie, GetCookie_, SetCookie_);

    public:
        /**
         *  The optional<ETag> value of the ETag header: read with ETag (), set with ETag = v or ETag (v) (nullopt removes it).
         */
        Stroika_Property (optional<HTTP::ETag>, ETag, GetETag_, SetETag_);

    public:
        /**
         *  The optional<String> value of the Host header.
         *  @see https://developer.mozilla.org/en-US/docs/Web/HTTP/Headers/Host
         *  This is a request-only Header.
         */
        Stroika_Property (optional<String>, host, GetHost_, SetHost_);

    public:
        /**
         *  The optional<IfNoneMatch> value of the IF-None-Match header.
         */
        Stroika_Property (optional<IfNoneMatch>, ifNoneMatch, GetIfNoneMatch_, SetIfNoneMatch_);

    public:
        /**
         *  https://tools.ietf.org/html/rfc2068#section-19.7.1.1
         *  https://developer.mozilla.org/en-US/docs/Web/HTTP/Headers/Keep-Alive
         */
        Stroika_Property (optional<HTTP::KeepAlive>, keepAlive, GetKeepAlive_, SetKeepAlive_);

    public:
        /**
         *  The optional<URI> value of the Location header.
         *  https://developer.mozilla.org/en-US/docs/Web/HTTP/Headers/Location
         */
        Stroika_Property (optional<URI>, location, GetLocation_, SetLocation_);

    public:
        /**
         *  The optional<URI> value of the Origin header.
         *  @see https://developer.mozilla.org/en-US/docs/Web/HTTP/Headers/Origin
         *  This is a request-only Header sent with CORS requests, as well as with POST requests
         */
        Stroika_Property (optional<URI>, origin, GetOrigin_, SetOrigin_);

    public:
        /**
         *  The optional<String> value of the Server header.
         *  https://developer.mozilla.org/en-US/docs/Web/HTTP/Headers/Server
         */
        Stroika_Property (optional<String>, server, GetServer_, SetServer_);

    public:
        /**
         * Encoded in HTTP as a SEQUENCE of separate HTTP Headers;
         * empty list amounts to no headers present
         *  @see https://developer.mozilla.org/en-US/docs/Web/HTTP/Headers/Set-Cookie
         *
         *  The cookies are in the order added, one Set-Cookie line each: the browser processes the lines in order, and a later
         *  cookie with the same name, domain and path replaces an earlier one (RFC 6265, 5.3; @see CookieList).
         */
        Stroika_Property (CookieList, setCookie, GetSetCookie_, SetSetCookie_);

    public:
        /**
         *  The optional<Set<TransferEncoding>> value of the Transfer-Encoding header.
         *
         *  This is very typically OMITTED, and when present in a Response Header, its typically value will just be TransferEncoding::kChunked
         *  because the default - TransferEncoding::eIdentity is understood when the header is missing.
         * 
         *  \note - this is generally NOT to be used for compression (though it can be).
         * 
         *  \note because a TransferEncodings object with the single entry eIdentity is the default, that state is treated as equivalent to missing (so assign of such an array to this property results in it being missing)
         */
        Stroika_Property (optional<TransferEncodings>, transferEncoding, GetTransferEncoding_, SetTransferEncoding_);

    public:
        /**
         *  @see https://developer.mozilla.org/en-US/docs/Web/HTTP/Headers/Vary
         *  This is a response-only Header.
         */
        Stroika_Property (optional<Containers::Set<String>>, vary, GetVary_, SetVary_);

    public:
        /**
         *  Returns the header lines (Key:Value pairs): first the well-known ones held as properties (Host and Date - control
         *  data - leading, as RFC 9110 5.3 suggests), each as its property writes it - so not always exactly as added; then the
         *  others, in the order added. Lines of one name keep the order added (RFC 9110, 5.3): of two Set-Cookie lines for one
         *  cookie, a client keeps the later.
         *
         *  Supported T types:
         *      o   Sequence<KeyValuePair<String,String>> - the default: the lines in that order, as a message sends them
         *      o   Iterable<KeyValuePair<String,String>> - the same lines, in the same order
         *      o   Collection<KeyValuePair<String,String>> - the same lines, in no order
         *      o   Association<String,String> - the same lines, by name (compared as kHeaderNameEqualsComparer does)
         *      o   Mapping<String,String> - one line per name: of lines of one name (such as Set-Cookie's), the last
         */
        template <Common::IAnyOf<Sequence<KeyValuePair<String, String>>, Iterable<KeyValuePair<String, String>>,
                                 Collection<KeyValuePair<String, String>>, Association<String, String>, Mapping<String, String>>
                      T = Sequence<KeyValuePair<String, String>>>
        nonvirtual T As () const;

    public:
        /**
         *  \note SensitiveData: masked by default - the values of Authorization, Proxy-Authorization, Cookie and Set-Cookie
         *        (credentials, and the session cookies that stand for them) as '*'
         *  @see Characters::ToString ();
         */
        nonvirtual String ToString (Characters::SensitiveData sensitiveData = Characters::eMaskSensitiveData) const;

    public:
        /**
         *  Equal when both hold the same headers - names compared as HTTP compares them, ignoring case (kHeaderNameEqualsComparer),
         *  values exactly. The order of lines of different names does not matter, but the order of one name's lines does
         *  (RFC 9110, 5.3) - among Set-Cookie's lines, only the order of cookies of one name (@see CookieList).
         */
        nonvirtual bool operator== (const Headers& rhs) const;

    private:
        nonvirtual optional<ContentEncodings> GetAcceptEncoding_ () const;
        nonvirtual void                       SetAcceptEncoding_ (const optional<ContentEncodings>& acceptEncodingValue);
        nonvirtual optional<String> GetAccessControlAllowOrigin_ () const;
        nonvirtual void             SetAccessControlAllowOrigin_ (const optional<String>& accessControlAllowOriginValue);
        nonvirtual optional<Containers::Set<String>> GetAllow_ () const;
        nonvirtual void                              SetAllow_ (const optional<Containers::Set<String>>& allowValue);
        nonvirtual optional<String> GetAuthorization_ () const;
        nonvirtual void             SetAuthorization_ (const optional<String>& authorizationValue);
        nonvirtual optional<CacheControl> GetCacheControl_ () const;
        nonvirtual void                   SetCacheControl_ (const optional<CacheControl>& cacheControlValue);
        nonvirtual optional<ConnectionValue> GetConnection_ () const;
        nonvirtual void                      SetConnection_ (const optional<ConnectionValue>& connectionValue);
        nonvirtual optional<ContentEncodings> GetContentEncoding_ () const;
        nonvirtual void                       SetContentEncoding_ (const optional<ContentEncodings>& contentEncodingValue);
        nonvirtual optional<uint64_t> GetContentLength_ () const;
        nonvirtual void               SetContentLength_ (const optional<uint64_t>& contentLengthValue);
        nonvirtual optional<InternetMediaType> GetContentType_ () const;
        nonvirtual void                        SetContentType_ (const optional<InternetMediaType>& contentTypeValue);
        nonvirtual optional<String> GetContentDisposition_ () const;
        nonvirtual void             SetContentDisposition_ (const optional<String>& contentDispositionValue);
        nonvirtual optional<Time::DateTime> GetDate_ () const;
        nonvirtual void                     SetDate_ (const optional<Time::DateTime>& dateValue);
        nonvirtual CookieList               GetCookie_ () const;
        nonvirtual void                     SetCookie_ (const CookieList& cookieValue);
        nonvirtual optional<HTTP::ETag> GetETag_ () const;
        nonvirtual void                 SetETag_ (const optional<HTTP::ETag>& ETagValue);
        nonvirtual optional<String> GetHost_ () const;
        nonvirtual void             SetHost_ (const optional<String>& hostValue);
        nonvirtual optional<IfNoneMatch> GetIfNoneMatch_ () const;
        nonvirtual void                  SetIfNoneMatch_ (const optional<IfNoneMatch>& ifNoneMatchValue);
        nonvirtual optional<HTTP::KeepAlive> GetKeepAlive_ () const;
        nonvirtual void                      SetKeepAlive_ (const optional<HTTP::KeepAlive>& keepAliveValue);
        nonvirtual optional<URI> GetLocation_ () const;
        nonvirtual void          SetLocation_ (const optional<URI>& locationValue);
        nonvirtual optional<URI> GetOrigin_ () const;
        nonvirtual void          SetOrigin_ (const optional<URI>& originValue);
        nonvirtual optional<String> GetServer_ () const;
        nonvirtual void             SetServer_ (const optional<String>& serverValue);
        nonvirtual CookieList       GetSetCookie_ () const;
        nonvirtual void             SetSetCookie_ (const CookieList& setCookieValue);
        nonvirtual optional<TransferEncodings> GetTransferEncoding_ () const;
        nonvirtual void                        SetTransferEncoding_ (const optional<TransferEncodings>& transferEncodingValue);
        nonvirtual optional<Containers::Set<String>> GetVary_ () const;
        nonvirtual void                              SetVary_ (const optional<Containers::Set<String>>& varyValue);

    private:
        enum class AddOrSet {
            eAdd,
            eSet,
            eRemove
        };
        // UpdateBuiltin_ returns true iff headerName was a parsed/builtin type, and false for 'extra' headers: to find out # elts changed, use nChanges optional parameter
        nonvirtual bool UpdateBuiltin_ (AddOrSet flag, const String& headerName, const optional<String>& value, size_t* nRemovals = nullptr);
        nonvirtual void SetExtras_ (const String& headerName, const optional<String>& value);
        // throws DataExchange::BadFormatException if headerName or value (the text a line would hold) holds a CR, LF or NUL
        static void ThrowIfLineBreakOrNUL_ (const String& headerName, const String& value);

    private:
        // Could have properties lookup once when loading and store here. Or could have
        // them dynamically lookup in fExtraHeaders_. Just put the ones here in special variables
        // that are very commonly checked for, so their check/update will be a bit quicker.
        // The others in the order added, which lines of one name must keep (RFC 9110, 5.3); names compared as HTTP compares them.
        Containers::SequencedAssociation<String, String> fExtraHeaders_{kHeaderNameEqualsComparer};
        optional<String>                                 fAuthorization_;
        optional<ContentEncodings>                       fAcceptEncodings_; // a request's; also a 415 response's (RFC 9110, 15.5.16)
        optional<CacheControl>                           fCacheControl_;
        optional<ContentEncodings>                       fContentEncoding_;
        optional<uint64_t>                               fContentLength_;
        optional<InternetMediaType>                      fContentType_;
        optional<CookieList>                             fCookieList_; // store optional cuz often missing, and faster init
        optional<Time::DateTime>                         fDate_;
        optional<HTTP::ETag>                             fETag_;
        optional<String>                                 fHost_;
        optional<IfNoneMatch>                            fIfNoneMatch_;
        optional<CookieList>                             fSetCookieList_; // store optional cuz often missing, and faster init
        optional<TransferEncodings>                      fTransferEncoding_;
        optional<Containers::Set<String>>                fVary_;
        Stroika_ATTRIBUTE_NO_UNIQUE_ADDRESS Debug::AssertExternallySynchronizedChecker fThisAssertExternallySynchronized_;
    };
    template <>
    Sequence<KeyValuePair<String, String>> Headers::As () const;
    template <>
    Iterable<KeyValuePair<String, String>> Headers::As () const;
    template <>
    Collection<KeyValuePair<String, String>> Headers::As () const;
    template <>
    Association<String, String> Headers::As () const;
    template <>
    Mapping<String, String> Headers::As () const;

}

/*
 ********************************************************************************
 ***************************** Implementation Details ***************************
 ********************************************************************************
 */
#include "Headers.inl"

#endif /*_Stroika_Foundation_IO_Network_HTTP_Headers_h_*/
