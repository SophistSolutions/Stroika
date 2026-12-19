/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */

namespace Stroika::Frameworks::WebServer {

    /*
     ********************************************************************************
     ***************************** WebServer::Connection ****************************
     ********************************************************************************
     */

    inline ConnectionOrientedStreamSocket::Ptr Connection::GetSocket_ () const
    {
        Debug::AssertExternallySynchronizedChecker::ReadContext declareContext{*this};
        return fSocket_;
    }
    inline const Request& Connection::GetRequest_ () const
    {
        Debug::AssertExternallySynchronizedChecker::ReadContext declareContext{*this};
        return fMessage_->request ();
    }
    inline const Response& Connection::GetResponse_ () const
    {
        Debug::AssertExternallySynchronizedChecker::ReadContext declareContext{*this};
        return fMessage_->response ();
    }
    inline Response& Connection::rwResponse ()
    {
        Debug::AssertExternallySynchronizedChecker::WriteContext declareContext{*this};
        return fMessage_->rwResponse ();
    }
    inline optional<HTTP::KeepAlive> Connection::GetRemainingConnectionLimits_ () const
    {
        Debug::AssertExternallySynchronizedChecker::ReadContext declareContext{*this};
        return fRemaining_;
    }
    inline void Connection::SetRemainingConnectionLimits_ (const optional<HTTP::KeepAlive>& newRemainingConnectionLimits)
    {
        Debug::AssertExternallySynchronizedChecker::WriteContext declareContext{*this};
        fRemaining_ = newRemainingConnectionLimits;
    }

}
#if qStroika_Frameworks_WebServer_Connection_TrackExtraStats
namespace Stroika::Frameworks::WebServer {
    Foundation::Common::StroikaNaming EnumNamingRule (Connection::Stats::State);
}
#endif
