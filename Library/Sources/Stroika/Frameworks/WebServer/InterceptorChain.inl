/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */

namespace Stroika::Frameworks::WebServer {

    /*
     ********************************************************************************
     *************************** WebServer::InterceptorChain ************************
     ********************************************************************************
     */

    inline InterceptorChain::InterceptorChain (const InterceptorChain& src)
        : InterceptorChain{src.fRep_.load ()}
    {
    }
    inline InterceptorChain::InterceptorChain (InterceptorChain&& src)
        : InterceptorChain{src.fRep_.load ()}
    {
    }
    inline void InterceptorChain::HandleMessage (Message& m) const
    {
        fRep_.load ()->HandleMessage (m); // the interceptors run holding no lock (@see fRep_)
    }
    inline bool InterceptorChain::operator== (const InterceptorChain& rhs) const
    {
        return fRep_.load ()->GetInterceptors () == rhs.fRep_.load ()->GetInterceptors (); // one lock at a time - never both
    }

}
