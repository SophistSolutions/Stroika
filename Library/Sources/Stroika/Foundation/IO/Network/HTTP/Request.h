/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#ifndef _Stroika_Foundation_IO_Network_HTTP_Request_h_
#define _Stroika_Foundation_IO_Network_HTTP_Request_h_ 1

#include "Stroika/Foundation/StroikaPreComp.h"

#include <optional>

#include "Stroika/Foundation/Characters/SensitiveData.h"
#include "Stroika/Foundation/Characters/String.h"
#include "Stroika/Foundation/Common/Common.h"
#include "Stroika/Foundation/Common/Property.h"
#include "Stroika/Foundation/DataExchange/InternetMediaType.h"
#include "Stroika/Foundation/Debug/AssertExternallySynchronizedChecker.h"
#include "Stroika/Foundation/IO/Network/HTTP/Headers.h"
#include "Stroika/Foundation/IO/Network/URI.h"

/**
 *  \note Code-Status:  <a href="Code-Status.md#Alpha">Alpha</a>
 */

namespace Stroika::Foundation::IO::Network::HTTP {

    using Characters::String;
    using DataExchange::InternetMediaType;

    /**
     *  HTTP Request object that (shared by HTTP Client and HTTP Server APIs).
     * 
     *  \note Satisfies Concepts:
     *      o   not copyable<Request>
     *      o   movable<Request>
     * 
     *  \note - @todo - KEY MISSING FEATURE is BODY and STREAM - which are just in the Frameworks/WebServer subclass
     *
     *  \note   \em Thread-Safety   <a href="Thread-Safety.md#C++-Standard-Thread-Safety">C++-Standard-Thread-Safety</a>
     */
    class Request {
        Stroika_PropertyOwner (Request);

    public:
        /**
         */
        Request ()               = default;
        Request (const Request&) = delete;
        Request (Request&& src)  = default;

    public:
        nonvirtual Request& operator= (const Request&)         = delete;
        nonvirtual Request& operator= (Request&& src) noexcept = default;

#if qStroika_Foundation_Debug_AssertExternallySynchronizedChecker_Enabled
    public:
        /**
         *  Allow users of the Headers object to have it share a 'assure externally synchronized' context.
         * 
         *  \see AssertExternallySynchronizedChecker::SetAssertExternallySynchronizedCheckerContext
         */
        nonvirtual void SetAssertExternallySynchronizedCheckerContext (const shared_ptr<Debug::AssertExternallySynchronizedChecker::SharedContext>& sharedContext);
#endif

    public:
        /**
         *  This can be given HTTP/1.0, 1.0, HTTP/1.1, or 1.1. Other values are allowed, but surprising.
         *  This typically returns "1.1"
         */
        Stroika_Property (String, httpVersion, GetHTTPVersion_, SetHTTPVersion_);

    public:
        /**
         *  \brief typically HTTP::Methods::kGet
         */
        Stroika_Property (String, httpMethod, GetHTTPMethod_, SetHTTPMethod_);

    public:
        /**
         * This is the relative URL which appears at the start of an HTTP request (no host+schema)
         */
        Stroika_Property (URI, url, GetURL_, SetURL_);

    public:
        /**
         *  Allow readonly access to the HTTP headers embedded in the request object.
         * 
         * \note - this returns an INTERNAL POINTER to the Request, so be SURE to remember this with respect to
         *         thread safety, and lifetime (thread safety checked/enforced in debug builds with SetAssertExternallySynchronizedCheckerContext);
         */
        Stroika_ReadOnlyProperty (const Headers&, headers, GetHeaders_);

    public:
        /**
         *  Allow read/write access to the HTTP headers embedded in the request object: a live non-const reference to the Headers
         *  object, or (the overload taking Headers) replace them all.
         * 
         * \note - this returns an INTERNAL POINTER to the Request, so be SURE to remember this with respect to
         *         thread safety, and lifetime (thread safety checked/enforced in debug builds with SetAssertExternallySynchronizedCheckerContext);
         */
        nonvirtual Headers& rwHeaders ();
        nonvirtual void     rwHeaders (const Headers& newHeaders); ///< \brief replace all the headers

    public:
        /**
         *  Access the HTTP request body Content-Type, if any given
         *  A short-hand, equivalent to fetching headers().contentType(), provided because this is such a commonly accessed part of Request.
         */
        Stroika_ReadOnlyProperty (optional<InternetMediaType>, contentType, GetContentType_);

    public:
        /**
         *  \note SensitiveData: masked by default - passed on to its URL and headers
         *  @see Characters::ToString ()
         */
        nonvirtual String ToString (Characters::SensitiveData sensitiveData = Characters::eMaskSensitiveData) const;

    private:
        nonvirtual String         GetHTTPVersion_ () const;
        nonvirtual void           SetHTTPVersion_ (const String& versionOrVersionLabel);
        nonvirtual String         GetHTTPMethod_ () const;
        nonvirtual void           SetHTTPMethod_ (const String& method);
        nonvirtual URI            GetURL_ () const;
        nonvirtual void           SetURL_ (const URI& newURL);
        nonvirtual const Headers& GetHeaders_ () const;
        nonvirtual optional<InternetMediaType> GetContentType_ () const;

    protected:
        Stroika_ATTRIBUTE_NO_UNIQUE_ADDRESS Debug::AssertExternallySynchronizedChecker _fThisAssertExternallySynchronized;

    private:
        String  fHTTPVersion_;
        String  fMethod_;
        URI     fURL_;
        Headers fHeaders_;
    };

}

/*
 ********************************************************************************
 ***************************** Implementation Details ***************************
 ********************************************************************************
 */
#include "Request.inl"

#endif /*_Stroika_Foundation_IO_Network_HTTP_Request_h_*/
