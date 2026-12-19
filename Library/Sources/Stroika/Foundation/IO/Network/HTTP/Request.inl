/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */

namespace Stroika::Foundation::IO::Network::HTTP {

    /*
     ********************************************************************************
     ********************************* HTTP::Request ********************************
     ********************************************************************************
     */

    inline Headers& Request::rwHeaders ()
    {
        Debug::AssertExternallySynchronizedChecker::WriteContext declareContext{_fThisAssertExternallySynchronized}; // not ReadContext cuz rw object returned
        return fHeaders_;
    }
    inline void Request::rwHeaders (const Headers& newHeaders)
    {
        Debug::AssertExternallySynchronizedChecker::WriteContext declareContext{_fThisAssertExternallySynchronized};
        fHeaders_ = newHeaders;
    }
    inline String Request::GetHTTPVersion_ () const
    {
        Debug::AssertExternallySynchronizedChecker::ReadContext declareContext{_fThisAssertExternallySynchronized};
        return fHTTPVersion_;
    }
    inline String Request::GetHTTPMethod_ () const
    {
        Debug::AssertExternallySynchronizedChecker::ReadContext declareContext{_fThisAssertExternallySynchronized};
        return fMethod_;
    }
    inline void Request::SetHTTPMethod_ (const String& method)
    {
        Debug::AssertExternallySynchronizedChecker::WriteContext declareContext{_fThisAssertExternallySynchronized};
        fMethod_ = method;
    }
    inline URI Request::GetURL_ () const
    {
        Debug::AssertExternallySynchronizedChecker::ReadContext declareContext{_fThisAssertExternallySynchronized};
        return fURL_;
    }
    inline void Request::SetURL_ (const URI& newURL)
    {
        Debug::AssertExternallySynchronizedChecker::WriteContext declareContext{_fThisAssertExternallySynchronized};
        fURL_ = newURL;
    }
    inline const Headers& Request::GetHeaders_ () const
    {
        Debug::AssertExternallySynchronizedChecker::ReadContext declareContext{_fThisAssertExternallySynchronized};
        return fHeaders_;
    }
    inline optional<InternetMediaType> Request::GetContentType_ () const
    {
        Debug::AssertExternallySynchronizedChecker::ReadContext declareContext{_fThisAssertExternallySynchronized};
        return fHeaders_.contentType ();
    }

}
