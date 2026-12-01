/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#include "Stroika/Frameworks/StroikaPreComp.h"

#include "Stroika/Foundation/Characters/Format.h"
#include "Stroika/Foundation/Memory/BlockAllocated.h"

#include "Interceptor.h"

using namespace Stroika::Foundation;
using namespace Stroika::Foundation::Characters;

using Memory::MakeSharedPtr;

using namespace Stroika::Frameworks;
using namespace Stroika::Frameworks::WebServer;

/*
 ********************************************************************************
 ***************************** Interceptor::MyRep_ ******************************
 ********************************************************************************
 */

class Interceptor::MyRep_ : public Interceptor::_IRep {
    function<void (Message&)>                         fHandleMessage_;
    function<void (Message&, const exception_ptr& e)> fHandleFault_;

public:
    MyRep_ (const function<void (Message&)>& handleMessage, const function<void (Message&, const exception_ptr&)>& handleFault)
        : fHandleMessage_{handleMessage}
        , fHandleFault_{handleFault}
    {
    }
    virtual void HandleFault (Message& m, const exception_ptr& e) const noexcept override
    {
        fHandleFault_ (m, e);
    }
    virtual void HandleMessage (Message& m) const override
    {
        fHandleMessage_ (m);
    }
};

/*
 ********************************************************************************
 ***************************** WebServer::Interceptor ***************************
 ********************************************************************************
 */

Interceptor::Interceptor (const function<void (Message&)>& handleMessage, const function<void (Message&, const exception_ptr&)>& handleFault)
    : Interceptor{MakeSharedPtr<MyRep_> (handleMessage, handleFault)}
{
}

/*
 ********************************************************************************
 *********************** WebServer::Interceptor::_IRep **************************
 ********************************************************************************
 */

void Interceptor::_IRep::HandleFault ([[maybe_unused]] Message& m, [[maybe_unused]] const exception_ptr& e) const noexcept
{
}

void Interceptor::_IRep::CompleteNormally ([[maybe_unused]] Message& m) const
{
}

Characters::String Interceptor::_IRep::ToString () const
{
    return "{}"_f(reinterpret_cast<const void*> (this)); // ptr representation
}