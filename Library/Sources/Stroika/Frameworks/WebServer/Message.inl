/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */

namespace Stroika::Frameworks::WebServer {

    /*
     ********************************************************************************
     ******************************** WebServer::Message ****************************
     ********************************************************************************
     */

    inline Message::Message (Message&& src) noexcept
        : Message{move (src.fRequest_), move (src.fResponse_), src.fPeerAddress_}
    {
    }
    inline Message& Message::operator= (Message&& rhs) noexcept
    {
        this->fPeerAddress_ = rhs.fPeerAddress_;
        this->fRequest_     = move (rhs.fRequest_);
        this->fResponse_    = move (rhs.fResponse_);
        return *this;
    }
    inline Request& Message::rwRequest ()
    {
        Debug::AssertExternallySynchronizedChecker::WriteContext declareContext{fThisAssertExternallySynchronized_};
        return fRequest_;
    }
    inline Response& Message::rwResponse ()
    {
        Debug::AssertExternallySynchronizedChecker::WriteContext declareContext{fThisAssertExternallySynchronized_};
        return fResponse_;
    }
    inline optional<IO::Network::SocketAddress> Message::GetPeerAddress_ () const
    {
        Debug::AssertExternallySynchronizedChecker::ReadContext readLock{fThisAssertExternallySynchronized_};
        return fPeerAddress_;
    }
    inline const Request& Message::GetRequest_ () const
    {
        Debug::AssertExternallySynchronizedChecker::ReadContext readLock{fThisAssertExternallySynchronized_};
        return fRequest_;
    }
    inline const Response& Message::GetResponse_ () const
    {
        Debug::AssertExternallySynchronizedChecker::ReadContext readLock{fThisAssertExternallySynchronized_};
        return fResponse_;
    }

}
