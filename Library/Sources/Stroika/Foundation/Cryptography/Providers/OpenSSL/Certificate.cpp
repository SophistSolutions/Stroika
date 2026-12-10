/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#include "Stroika/Foundation/StroikaPreComp.h"

#if qStroika_HasComponent_OpenSSL
#include <openssl/evp.h>
#include <openssl/pem.h>
#endif

#include "Stroika/Foundation/Characters/Format.h"
#include "Stroika/Foundation/Cryptography/Providers/OpenSSL/Exception.h"
#include "Stroika/Foundation/Cryptography/Providers/OpenSSL/PrivateKey.h"
#include "Stroika/Foundation/Debug/Assertions.h"
#include "Stroika/Foundation/Debug/Trace.h"
#include "Stroika/Foundation/Execution/Exceptions.h"
#include "Stroika/Foundation/Execution/Finally.h"
#include "Stroika/Foundation/Memory/BlockAllocated.h"

#include "Certificate.h"

using namespace Stroika::Foundation;
using namespace Stroika::Foundation::Characters;
using namespace Stroika::Foundation::Containers;
using namespace Stroika::Foundation::Cryptography;
using namespace Stroika::Foundation::Cryptography::PKI::Certificate;
using namespace Stroika::Foundation::Cryptography::Providers;
using namespace Stroika::Foundation::Cryptography::Providers::OpenSSL;
using namespace Stroika::Foundation::Debug;

using Memory::MakeSharedPtr;

// Set to 1 to turn on aggressive noisy DbgTrace in this module
#define USE_NOISY_TRACE_IN_THIS_MODULE_ 0

#if qStroika_HasComponent_OpenSSL
namespace {

    String asn1ToString_ (const ASN1_STRING* asn1_str)
    {
        unsigned char* utf8_out = NULL;
        int            length   = ::ASN1_STRING_to_UTF8 (&utf8_out, asn1_str);
        if (length < 0) {
            return String{};
        }
        [[maybe_unused]] auto&& cleanup = Execution::Finally ([&] () noexcept { ::OPENSSL_free (utf8_out); });
        return String::FromUTF8 ((const char*)utf8_out);
    }

    struct Rep_ : OpenSSL::Certificate::IRep {

        OpenSSL::Certificate::LibRepType fCert_;

        Rep_ ()            = delete;
        Rep_ (const Rep_&) = delete;
        Rep_ (Rep_&&)      = default;
        Rep_ (OpenSSL::Certificate::LibRepType&& p)
            : fCert_{move (p)}
        {
        }
        virtual Range<DateTime> GetValidDates () const override
        {
            using Time::Timezone;
            struct tm from{};
            struct tm to{};
            Exception::ThrowLastErrorIfFailed (::ASN1_TIME_to_tm (X509_get_notBefore (fCert_.get ()), &from));
            Exception::ThrowLastErrorIfFailed (::ASN1_TIME_to_tm (X509_get_notAfter (fCert_.get ()), &to));
            return Range<DateTime>{DateTime{from, Timezone::kUTC}, DateTime{to, Timezone::kUTC}, Traversal::eFullyClosed}; // RFC 5280: both included
        }
        virtual SubjectInfo GetSubject () const override
        {
            SubjectInfo      result;
            const X509_NAME* subject    = ::X509_get_subject_name (fCert_.get ());
            int              numEntries = ::X509_NAME_entry_count (subject);
            for (int i = 0; i < numEntries; ++i) {
                const X509_NAME_ENTRY* entry = ::X509_NAME_get_entry (subject, i);
                const ASN1_OBJECT*     nid   = ::X509_NAME_ENTRY_get_object (entry);
                if (::OBJ_cmp (nid, ::OBJ_nid2obj (NID_commonName)) == 0) {
                    result.fCommonName = asn1ToString_ (::X509_NAME_ENTRY_get_data (entry));
                }
                else if (::OBJ_cmp (nid, ::OBJ_nid2obj (NID_countryName)) == 0) {
                    result.fCountry = asn1ToString_ (::X509_NAME_ENTRY_get_data (entry));
                }
                else if (::OBJ_cmp (nid, ::OBJ_nid2obj (NID_organizationName)) == 0) {
                    result.fOrganization = asn1ToString_ (::X509_NAME_ENTRY_get_data (entry));
                }
            }
            return result;
        }
        virtual X509* Get_X509 () const override
        {
            return fCert_.get ();
        }
    };
}
#endif

#if qStroika_HasComponent_OpenSSL
/*
 ********************************************************************************
 ****************************** OpenSSL::Certificate ****************************
 ********************************************************************************
 */

auto OpenSSL::Certificate::New (LibRepType&& x509) -> Ptr
{
    return MakeSharedPtr<Rep_> (move (x509));
}

auto OpenSSL::Certificate::New (const SelfSignedCertParams& params) -> tuple<OpenSSL::PrivateKey::Ptr, Ptr>
{
    // Code adapted from https://stackoverflow.com/questions/256405/programmatically-create-x509-certificate-using-openssl
    PrivateKey::LibRepType pkey{::EVP_RSA_gen (2048)};

    LibRepType newCert{X509_new ()};

    Exception::ThrowLastErrorIfFailed (::ASN1_INTEGER_set (::X509_get_serialNumber (newCert.get ()), 1));

    ::ASN1_TIME_set (::X509_get_notBefore (newCert.get ()), params.fValidDates.GetLowerBound ().AsUTC ().As<time_t> ());
    ::ASN1_TIME_set (::X509_get_notAfter (newCert.get ()), params.fValidDates.GetUpperBound ().AsUTC ().As<time_t> ());

    // Set public key to be the key we generated earlier
    Exception::ThrowLastErrorIfFailed (::X509_set_pubkey (newCert.get (), pkey.get ()));

    X509_NAME*              name    = X509_NAME_new ();
    [[maybe_unused]] auto&& cleanup = Execution::Finally ([&] () noexcept { ::X509_NAME_free (name); });
    // an empty field is left out of the name: OpenSSL refuses an empty value
    auto addEntry = [&] (const char* field, const String& value) {
        if (not value.empty ()) {
            u8string v = value.AsUTF8 ();
            Exception::ThrowLastErrorIfFailed (
                ::X509_NAME_add_entry_by_txt (name, field, MBSTRING_UTF8, reinterpret_cast<const unsigned char*> (v.c_str ()), -1, -1, 0));
        }
    };
    addEntry ("C", params.fSubject.fCountry);
    addEntry ("O", params.fSubject.fOrganization);
    addEntry ("CN", params.fSubject.fCommonName);
    Exception::ThrowLastErrorIfFailed (::X509_set_subject_name (newCert.get (), name));
    // Since this is a self-signed certificate, we set the name of the issuer to the name of the subject
    Exception::ThrowLastErrorIfFailed (::X509_set_issuer_name (newCert.get (), name));

    // signed with SHA-256: SHA-1 is broken (collisions found), and OpenSSL 3 refuses it in the signatures it checks from security
    // level 1 (its default) up
    Exception::ThrowLastErrorIfFailed (::X509_sign (newCert.get (), pkey.get (), ::EVP_sha256 ()));
    return make_tuple (OpenSSL::PrivateKey::New (move (pkey)), New (move (newCert)));
}
#endif
