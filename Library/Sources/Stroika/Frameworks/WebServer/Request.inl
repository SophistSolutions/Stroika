/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */

namespace Stroika::Frameworks::WebServer {

    /*
     ********************************************************************************
     ***************************** WebServer::Request *******************************
     ********************************************************************************
     */

    inline Request::Request (Request&& src)
        : Request{src.fInputStream_}
    {
        fRawBodyInputStream_ = move (src.fRawBodyInputStream_);
        fBodyInputStream_    = move (src.fBodyInputStream_);
        fBody_               = move (src.fBody_);
    }
    inline Request& Request::operator= (Request&& rhs) noexcept
    {
        inherited::operator= (move (rhs));
        fRawBodyInputStream_ = move (rhs.fRawBodyInputStream_);
        fBodyInputStream_    = move (rhs.fBodyInputStream_);
        fBody_               = move (rhs.fBody_);
        return *this;
    }
    inline Streams::InputStream::Ptr<byte> Request::GetInputStream ()
    {
        Debug::AssertExternallySynchronizedChecker::WriteContext declareContext{this->_fThisAssertExternallySynchronized};
        return fInputStream_;
    }

}
