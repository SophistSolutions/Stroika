/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#include "Stroika/Frameworks/StroikaPreComp.h"

#include "Stroika/Foundation/Characters/StringBuilder.h"
#include "Stroika/Foundation/Common/StdCompat.h"
#include "Stroika/Foundation/Containers/SortedSet.h"
#include "Stroika/Foundation/DataExchange/ObjectVariantMapper.h"
#include "Stroika/Foundation/DataExchange/Variant/JSON/Reader.h"
#include "Stroika/Foundation/IO/Network/Transfer/Connection.h"
#include "Stroika/Foundation/Memory/Optional.h"
#include "Stroika/Foundation/Streams/BinaryToText.h"

#include "Configuration.h"

using namespace Stroika::Foundation;
using namespace Stroika::Foundation::Characters;
using namespace Stroika::Foundation::Containers;
using namespace Stroika::Foundation::DataExchange;
using namespace Stroika::Foundation::Execution;
using namespace Stroika::Foundation::Memory;
using namespace Stroika::Foundation::IO::Network;

using namespace Stroika::Frameworks;
using namespace Stroika::Frameworks::Auth::OAuth;

/*
 ********************************************************************************
 ************************ Auth::OAuth::ProviderConfiguration ********************
 ********************************************************************************
 */

String ProviderConfiguration::ToString () const
{
    StringBuilder sb;
    sb << "{"sv;
    sb << "name: " << name;
    if (openid_configuration_uri) {
        sb << ", openidConfigurationURI: " << *openid_configuration_uri;
    }
    if (auth_uri) {
        sb << ", authURI: " << *auth_uri;
    }
    if (token_uri) {
        sb << ", tokenURI: " << *token_uri;
    }
    if (userinfo_endpoint) {
        sb << ", userinfoEndpoint: " << *userinfo_endpoint;
    }
    if (revocation_endpoint) {
        sb << ", revocationEndpoint: " << *revocation_endpoint;
    }
    if (auth_provider_x509_cert_url) {
        sb << ", authProviderX509CertURL: " << *auth_provider_x509_cert_url;
    }
    if (introspection_endpoint) {
        sb << ", introspectionEndpoint: " << *introspection_endpoint;
    }
    if (tokeninfo_endpoint) {
        sb << ", tokeninfoEndpoint: " << *tokeninfo_endpoint;
    }
    sb << "}"sv;
    return sb;
}

ProviderConfiguration ProviderConfiguration::FetchAdditionsFromOpenIDConfigurationURI () const
{
    static const String kSUFFIX_ = "/.well-known/openid-configuration"sv;
    URI configURI = ValueOfOrThrow (openid_configuration_uri, Execution::Exception<runtime_error>{"no openid_configuration_uri"sv});
    if (not configURI.GetAbsPath<optional<String>> ().value_or (String{}).EndsWith (kSUFFIX_)) {
        configURI = configURI.Combine (URI{nullopt, nullopt, kSUFFIX_});
    }
    auto connection = IO::Network::Transfer::Connection::New ();
    try {
        IO::Network::Transfer::Response r = connection.GET (configURI);
        // empirical - not sure where documented/defined
        struct openid_configuration_ {
            optional<URI> issuer;
            optional<URI> authorization_endpoint;
            optional<URI> device_authorization_endpoint;
            optional<URI> token_endpoint;
            optional<URI> userinfo_endpoint;
            optional<URI> revocation_endpoint;
            // ..more ignored for now
            optional<URI> jwks_uri;
        };
        ObjectVariantMapper mapper;
        mapper.AddCommonType<URI> ();
        mapper.AddCommonType<optional<URI>> ();
        mapper.AddClass<openid_configuration_> ({
            {"issuer", &openid_configuration_::issuer},
            {"authorization_endpoint", &openid_configuration_::authorization_endpoint},
            {"device_authorization_endpoint", &openid_configuration_::device_authorization_endpoint},
            {"token_endpoint", &openid_configuration_::token_endpoint},
            {"userinfo_endpoint", &openid_configuration_::userinfo_endpoint},
            {"revocation_endpoint", &openid_configuration_::revocation_endpoint},
            {"jwks_uri", &openid_configuration_::jwks_uri},
        });
        openid_configuration_ cfgRead = mapper.ToObject<openid_configuration_> (DataExchange::Variant::JSON::Reader{}.Read (r.GetData ()));
        ProviderConfiguration result  = *this;
        if (cfgRead.authorization_endpoint) {
            result.auth_uri = *cfgRead.authorization_endpoint;
        }
        if (cfgRead.token_endpoint) {
            result.token_uri = *cfgRead.token_endpoint;
        }
        if (cfgRead.userinfo_endpoint) {
            result.userinfo_endpoint = *cfgRead.userinfo_endpoint;
        }
        if (cfgRead.revocation_endpoint) {
            result.revocation_endpoint = *cfgRead.revocation_endpoint;
        }
        if (cfgRead.jwks_uri) {
            result.auth_provider_x509_cert_url = *cfgRead.jwks_uri;
        }
        return result;
    }
    catch (...) {
        DbgTrace ("Fetcher::FetchAdditionsFromOpenIDConfigurationURI: exception={}"_f, current_exception ());
        Execution::ReThrow ();
    }
}

/*
 ********************************************************************************
 ************************ Auth::OAuth::ClientConfiguration **********************
 ********************************************************************************
 */

String ClientConfiguration::ToString (SensitiveData sensitiveData) const
{
    StringBuilder sb;
    sb << "{"sv;
    sb << "provider: " << fProvider;
    sb << ", applicationID: " << fApplicationID;
    sb << ", redirectURLs: " << fRedirectURLs;
    sb << ", scopes: " << fScopes;
    sb << ", clientSecret: " << (sensitiveData == eMaskSensitiveData ? "*"_k : Characters::ToString (fClientSecret));
    sb << "}"sv;
    return sb;
}

weak_ordering ClientConfiguration::operator<=> (const ClientConfiguration& rhs) const
{
#if qCompilerAndStdLib_tie_trick_spaceship_impl_Buggy
    if (auto o = fProvider <=> rhs.fProvider; o != strong_ordering::equal) {
        return o;
    }
    if (auto o = fApplicationID <=> rhs.fApplicationID; o != strong_ordering::equal) {
        return o;
    }
    if (auto o = fRedirectURLs <=> rhs.fRedirectURLs; o != strong_ordering::equal) {
        return o;
    }
    if (auto o = Common::StdCompat::compare_three_way{}(fClientSecret, rhs.fClientSecret); o != strong_ordering::equal) {
        return o;
    }
    return SortedSet<String>{fScopes} <=> SortedSet<String>{rhs.fScopes};
#else
    strong_ordering tmp = tie (fProvider, fApplicationID, fRedirectURLs, fClientSecret) <=>
                          std::tie (rhs.fProvider, rhs.fApplicationID, rhs.fRedirectURLs, rhs.fClientSecret);
    if (tmp == strong_ordering::equal) {
        return SortedSet<String>{fScopes} <=> SortedSet<String>{rhs.fScopes};
    }
    return tmp;
#endif
}