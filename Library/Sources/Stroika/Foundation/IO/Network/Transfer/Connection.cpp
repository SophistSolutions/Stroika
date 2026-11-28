/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#include "Stroika/Foundation/StroikaPreComp.h"

#include "Stroika/Foundation/Characters/Format.h"
#include "Stroika/Foundation/Characters/StringBuilder.h"
#include "Stroika/Foundation/Cryptography/Encoding/Algorithm/Base64.h"
#include "Stroika/Foundation/Execution/Activity.h"
#include "Stroika/Foundation/Execution/RequiredComponentMissingException.h"
#include "Stroika/Foundation/Execution/Throw.h"
#include "Stroika/Foundation/IO/Network/HTTP/Headers.h"
#include "Stroika/Foundation/IO/Network/HTTP/Methods.h"

#include "Connection.h"

#if qStroika_HasComponent_libcurl
#include "Stroika/Foundation/IO/Network/Transfer/Connection_libcurl.h"
#endif
#if qStroika_HasComponent_WinHTTP
#include "Stroika/Foundation/IO/Network/Transfer/Connection_WinHTTP.h"
#endif

using namespace Stroika::Foundation;
using namespace Stroika::Foundation::Characters;
using namespace Stroika::Foundation::Execution;
using namespace Stroika::Foundation::IO;
using namespace Stroika::Foundation::IO::Network;
using namespace Stroika::Foundation::IO::Network::Transfer;
using namespace Stroika::Foundation::Memory;

using Stroika::Foundation::IO::Network::UniformResourceIdentification::UserInfo;

/*
 ********************************************************************************
 ********************* Connection::Options::Authentication **********************
 ********************************************************************************
 */
String Connection::Options::Authentication::GetAuthToken () const
{
    if (fExplicitAuthToken_) {
        return *fExplicitAuthToken_;
    }
    else if (fUsernamePassword_) {
        // HTTP Basic authentication - https://www.rfc-editor.org/rfc/rfc7617#section-2: its scheme, then the base64 of
        // username:password in UTF-8 (RFC 7617's charset="UTF-8").
        u8string tmp{fUsernamePassword_->first.AsUTF8 () + u8":" + fUsernamePassword_->second.AsUTF8 ()};
        using namespace Stroika::Foundation::Cryptography::Encoding::Algorithm;
        return "Basic "sv +
               String{Base64::Encode (BLOB::FromRaw (tmp.c_str (), tmp.length ()), Base64::Options{.fLineBreak = Base64::LineBreak::eNone_LB})};
    }
    AssertNotReached ();
    return String{};
}

String Connection::Options::Authentication::ToString () const
{
    StringBuilder sb;
    sb << "{"sv;
    sb << "options: "sv << fOptions_;
    if (fExplicitAuthToken_) {
        sb << ", explicitAuthToken: "sv << *fExplicitAuthToken_;
    }
    else if (fUsernamePassword_) {
        sb << ", username: "sv << fUsernamePassword_->first;
        sb << ", password: "sv << fUsernamePassword_->second;
    }
    sb << "}"sv;
    return sb;
}

namespace {
    /*
     */
    String SendingActivity_ (const String& method, URI url)
    {
        // hide potentially sensitive parts of the url in the activity message (which may be logged, or reach a client): its query
        // params, and the password in its user info (user:password@host) - keeping the user name
        url.SetQuery (optional<String>{});
        if (optional<URI::Authority> authority = url.GetAuthority (); authority and authority->GetUserInfo ()) {
            // split as encoded, where a ':' in the user name is %-encoded
            String userInfo = authority->GetUserInfo ()->As<String> (UserInfo::ePCTEncoded);
            if (optional<size_t> colon = userInfo.Find (':')) {
                optional<UserInfo> user;
                if (*colon != 0) {
                    user = UserInfo::Parse (userInfo.SubString (0, *colon));
                }
                authority->SetUserInfo (user);
                url.SetAuthority (authority);
            }
        }
        return "sending '"sv + method + "' request to "sv + Characters::ToString (url);
    }
}

/*
 ********************************************************************************
 ************************ Transfer::Connection::Ptr *****************************
 ********************************************************************************
 */
Response Connection::Ptr::GET (const URI& l, const Mapping<String, String>& extraHeaders)
{
    if (URI schemeAndAuthority = l.GetSchemeAndAuthority ()) {
        SetSchemeAndAuthority (schemeAndAuthority);
    }
    Request r;
    r.fAuthorityRelativeURL = l.GetAuthorityRelativeResource<URI> ();
    r.fMethod               = HTTP::Methods::kGet;
    r.fOverrideHeaders      = HTTP::Headers{extraHeaders};
    return SendAndThrowOnFailure (r);
}

Response Connection::Ptr::PATCH (const URI& l, const TypedBLOB& body, const Mapping<String, String>& extraHeaders)
{
    if (URI schemeAndAuthority = l.GetSchemeAndAuthority ()) {
        SetSchemeAndAuthority (schemeAndAuthority);
    }
    Request r;
    r.fAuthorityRelativeURL = l.GetAuthorityRelativeResource<URI> ();
    r.fMethod               = HTTP::Methods::kPatch;
    r.fOverrideHeaders      = HTTP::Headers{extraHeaders};
    r.SetTypedBLOB (body);
    return SendAndThrowOnFailure (r);
}

Response Connection::Ptr::POST (const URI& l, const TypedBLOB& body, const Mapping<String, String>& extraHeaders)
{
    if (URI schemeAndAuthority = l.GetSchemeAndAuthority ()) {
        SetSchemeAndAuthority (schemeAndAuthority);
    }
    Request r;
    r.fAuthorityRelativeURL = l.GetAuthorityRelativeResource<URI> ();
    r.fMethod               = HTTP::Methods::kPost;
    r.fOverrideHeaders      = HTTP::Headers{extraHeaders};
    r.SetTypedBLOB (body);
    return SendAndThrowOnFailure (r);
}

Response Connection::Ptr::DELETE (const URI& l, const Mapping<String, String>& extraHeaders)
{
    if (URI schemeAndAuthority = l.GetSchemeAndAuthority ()) {
        SetSchemeAndAuthority (schemeAndAuthority);
    }
    Request r;
    r.fAuthorityRelativeURL = l.GetAuthorityRelativeResource<URI> ();
    r.fMethod               = HTTP::Methods::kDelete;
    r.fOverrideHeaders      = HTTP::Headers{extraHeaders};
    return SendAndThrowOnFailure (r);
}

Response Connection::Ptr::PUT (const URI& l, const TypedBLOB& body, const Mapping<String, String>& extraHeaders)
{
    if (URI schemeAndAuthority = l.GetSchemeAndAuthority ()) {
        SetSchemeAndAuthority (schemeAndAuthority);
    }
    Request r;
    r.fMethod               = HTTP::Methods::kPut;
    r.fAuthorityRelativeURL = l.GetAuthorityRelativeResource<URI> ();
    r.fOverrideHeaders      = HTTP::Headers{extraHeaders};
    r.SetTypedBLOB (body);
    return SendAndThrowOnFailure (r);
}

Response Connection::Ptr::OPTIONS (const URI& l, const Mapping<String, String>& extraHeaders)
{
    if (URI schemeAndAuthority = l.GetSchemeAndAuthority ()) {
        SetSchemeAndAuthority (schemeAndAuthority);
    }
    Request r;
    r.fMethod               = HTTP::Methods::kOptions;
    r.fAuthorityRelativeURL = l.GetAuthorityRelativeResource<URI> ();
    r.fOverrideHeaders      = HTTP::Headers{extraHeaders};
    return SendAndThrowOnFailure (r);
}

Response Connection::Ptr::Send (const Request& r)
{
    const LazyEvalActivity activity{
        [&] () { return SendingActivity_ (r.fMethod, GetSchemeAndAuthority ().Combine (r.fAuthorityRelativeURL)); }};
    DeclareActivity declaredActivity{GetOptions ().fDeclareActivities ? &activity : nullptr};
    return fRep_->Send (r);
}

Response Connection::Ptr::SendAndThrowOnFailure (const Request& r)
{
    const LazyEvalActivity activity{
        [&] () { return SendingActivity_ (r.fMethod, GetSchemeAndAuthority ().Combine (r.fAuthorityRelativeURL)); }};
    DeclareActivity declaredActivity{GetOptions ().fDeclareActivities ? &activity : nullptr};
    Response        response = fRep_->Send (r);
    if (not response.GetSucceeded ()) [[unlikely]] {
        Throw (Exception{response});
    }
    Ensure (response.GetSucceeded ());
    return response;
}

/*
 ********************************************************************************
 **************************** Transfer::Connection ******************************
 ********************************************************************************
 */
Connection::Ptr Transfer::Connection::New ([[maybe_unused]] const Connection::Options& options)
{
#if qStroika_HasComponent_libcurl
    return LibCurl::Connection::New (options);
#endif
#if qStroika_HasComponent_WinHTTP
    return WinHTTP::Connection::New (options);
#endif
    Execution::Throw (Execution::RequiredComponentMissingException{Execution::RequiredComponentMissingException::kIONetworkClientFactory});
}
