/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#ifndef _Stroika_Framework_WebServer_DefaultFaultInterceptor_h_
#define _Stroika_Framework_WebServer_DefaultFaultInterceptor_h_ 1

#include "Stroika/Frameworks/StroikaPreComp.h"

#include "Stroika/Foundation/Characters/SensitiveData.h"

#include "Stroika/Frameworks/WebServer/Interceptor.h"

/*
 *  \note Code-Status:  <a href="Code-Status.md#Alpha">Alpha</a>
 */

namespace Stroika::Frameworks::WebServer {

    using namespace Stroika::Foundation;

    /**
     *  \brief ConnectionManager's default fault handler: an exception from handling a request becomes its response
     *
     *  An HTTP::Exception (a ClientErrorException, say) answers with its status, and its text - written for the client. Any
     *  other exception answers 500 (Internal Server Error) - by default (eMaskSensitiveData) with no more than that, its text
     *  going to DbgTrace: it may name files, hosts or an SQL query, for no client to see. Given eShowSensitiveData, the 500's
     *  body is the exception's text - for development, or a client of the server's own whose user is shown it.
     *
     *  \note Before Stroika v3.0d26 a 500's body was always the exception's text.
     */
    class DefaultFaultInterceptor : public Interceptor {
    private:
        using inherited = Interceptor;

    public:
        DefaultFaultInterceptor ();
        explicit DefaultFaultInterceptor (Characters::SensitiveData exceptionText); ///< eShowSensitiveData: a 500's body is the exception's text
        DefaultFaultInterceptor (const function<void (Message&, const exception_ptr&)>& handleFault); ///< handleFault handles each fault, in place of this

    private:
        struct Rep_;
        struct Rep_Explicit_;

    public:
        // DEPRECATED - kept only so code written for older Stroika versions keeps compiling
        [[deprecated ("Since Stroika v3.0d12 use Message&")]] DefaultFaultInterceptor (const function<void (Message*, const exception_ptr&)>& handleFault);
    };

}

/*
 ********************************************************************************
 ***************************** Implementation Details ***************************
 ********************************************************************************
 */
#include "DefaultFaultInterceptor.inl"

#endif /*_Stroika_Framework_WebServer_DefaultFaultInterceptor_h_*/
