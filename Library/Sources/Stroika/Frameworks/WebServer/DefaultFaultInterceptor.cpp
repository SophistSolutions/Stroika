/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#include "Stroika/Frameworks/StroikaPreComp.h"

#include "Stroika/Foundation/Characters/ToString.h"
#include "Stroika/Foundation/DataExchange/InternetMediaTypeRegistry.h"
#include "Stroika/Foundation/IO/Network/HTTP/Exception.h"
#include "Stroika/Foundation/Memory/BlockAllocated.h"

#include "DefaultFaultInterceptor.h"

using namespace Stroika::Foundation;
using namespace Stroika::Foundation::Characters;
using namespace Stroika::Foundation::Containers;
using namespace Stroika::Foundation::Memory;

using namespace Stroika::Frameworks;
using namespace Stroika::Frameworks::WebServer;

/*
 ********************************************************************************
 ************************* WebServer::Router::Rep_ ******************************
 ********************************************************************************
 */

struct DefaultFaultInterceptor::Rep_ : Interceptor::_IRep {
    Rep_ (SensitiveData exceptionText)
        : fExceptionText_{exceptionText}
    {
    }
    virtual void HandleFault (Message& m, const exception_ptr& e) const noexcept override
    {
        Response& response = m.rwResponse ();
        try {
            try {
                rethrow_exception (e);
            }
            catch (const IO::Network::HTTP::Exception& ee) {
                if (response.responseStatusSent ()) {
                    DbgTrace ("response failed after sending the status: {}"_f, current_exception ()); // else horse has left the barn
                    response.Abort ();
                }
                else {
                    response.statusAndOverrideReason = make_tuple (ee.GetStatus (), ee.GetReason ());
                    response.contentType             = DataExchange::InternetMediaTypes::kText_PLAIN;
                    response.writeln (Characters::ToString (ee));
                }
            }
            catch (...) {
                if (response.responseStatusSent ()) {
                    DbgTrace ("response failed after sending the status: {}"_f, current_exception ()); // else horse has left the barn
                    response.Abort ();
                }
                else {
                    response.status      = IO::Network::HTTP::StatusCodes::kInternalError;
                    response.contentType = DataExchange::InternetMediaTypes::kText_PLAIN;
                    if (fExceptionText_ == eShowSensitiveData) {
                        response.writeln (Characters::ToString (e));
                    }
                    else {
                        DbgTrace ("answering 500 for: {}"_f, e);
                        response.writeln (IO::Network::HTTP::Exception::GetStandardTextForStatus (IO::Network::HTTP::StatusCodes::kInternalError, true));
                    }
                }
            }
        }
        catch (...) {
            DbgTrace ("Oops! - not good, but nothing todo but burry it: {}"_f, current_exception ()); // else horse has left the barn
            response.Abort ();
        }
    }
    virtual void HandleMessage ([[maybe_unused]] Message& m) const override
    {
    }
    virtual String ToString () const override
    {
        return "DefaultFaultInterceptor"sv;
    }
    SensitiveData fExceptionText_;
};

struct DefaultFaultInterceptor::Rep_Explicit_ : Interceptor::_IRep {
    function<void (Message&, const exception_ptr&)> fHandleFault_;
    Rep_Explicit_ (const function<void (Message&, const exception_ptr&)>& handleFault)
        : fHandleFault_{handleFault}
    {
    }
    virtual void HandleFault (Message& m, const exception_ptr& e) const noexcept override
    {
        fHandleFault_ (m, e);
    }
    virtual void HandleMessage ([[maybe_unused]] Message& m) const override
    {
    }
    virtual String ToString () const override
    {
        return "DefaultFaultInterceptor(user-provided)"sv;
    }
};

/*
 ********************************************************************************
 ****************** WebServer::DefaultFaultInterceptor **************************
 ********************************************************************************
 */

DefaultFaultInterceptor::DefaultFaultInterceptor ()
    : DefaultFaultInterceptor{eMaskSensitiveData}
{
}
DefaultFaultInterceptor::DefaultFaultInterceptor (SensitiveData exceptionText)
    : inherited{MakeSharedPtr<Rep_> (exceptionText)}
{
}
DefaultFaultInterceptor::DefaultFaultInterceptor (const function<void (Message&, const exception_ptr&)>& handleFault)
    : inherited{MakeSharedPtr<Rep_Explicit_> (handleFault)}
{
}
DefaultFaultInterceptor::DefaultFaultInterceptor (const function<void (Message*, const exception_ptr&)>& handleFault)
    : DefaultFaultInterceptor{[=] (Message& m, const exception_ptr& e) { handleFault (&m, e); }}
{
}
