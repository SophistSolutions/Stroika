/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */

namespace Stroika::Foundation::IO::Network::HTTP {

    /*
     ********************************************************************************
     ************************ IO::Network::HTTP::Response ***************************
     ********************************************************************************
     */

    inline const IO::Network::HTTP::Headers& Response::GetHeaders_ () const
    {
        Debug::AssertExternallySynchronizedChecker::ReadContext declareContext{_fThisAssertExternallySynchronized};
        return fHeaders_;
    }
    inline IO::Network::HTTP::Headers& Response::rwHeaders ()
    {
        Debug::AssertExternallySynchronizedChecker::WriteContext declareContext{_fThisAssertExternallySynchronized}; // not ReadContext cuz rw object returned
        return fHeaders_;
    }
    inline void Response::rwHeaders (const IO::Network::HTTP::Headers& newHeaders)
    {
        Debug::AssertExternallySynchronizedChecker::WriteContext declareContext{_fThisAssertExternallySynchronized};
        fHeaders_ = newHeaders;
    }
    inline Status Response::GetStatus_ () const
    {
        Debug::AssertExternallySynchronizedChecker::ReadContext declareContext{_fThisAssertExternallySynchronized};
        return get<0> (fStatusAndOverrideReason_);
    }
    inline void Response::SetStatus_ (Status newStatus)
    {
        Debug::AssertExternallySynchronizedChecker::WriteContext declareContext{_fThisAssertExternallySynchronized};
        fStatusAndOverrideReason_ = make_tuple (newStatus, optional<String>{}); // if setting status, clear override string
    }
    inline tuple<Status, optional<String>> Response::GetStatusAndOverrideReason_ () const
    {
        Debug::AssertExternallySynchronizedChecker::ReadContext declareContext{_fThisAssertExternallySynchronized};
        return fStatusAndOverrideReason_;
    }
    inline void Response::SetStatusAndOverrideReason_ (const tuple<Status, optional<String>>& newStatusAndOverrideReason)
    {
        Debug::AssertExternallySynchronizedChecker::WriteContext declareContext{_fThisAssertExternallySynchronized};
        fStatusAndOverrideReason_ = newStatusAndOverrideReason;
    }
    inline optional<InternetMediaType> Response::GetContentType_ () const
    {
        Debug::AssertExternallySynchronizedChecker::ReadContext declareContext{_fThisAssertExternallySynchronized};
        return fHeaders_.contentType ();
    }
    inline void Response::SetContentType_ (const optional<InternetMediaType>& newContentType)
    {
        Debug::AssertExternallySynchronizedChecker::WriteContext declareContext{_fThisAssertExternallySynchronized};
        fHeaders_.contentType (newContentType);
    }
}
