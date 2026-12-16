/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#include "Stroika/Foundation/StroikaPreComp.h"

#if qStroika_HasComponent_OpenSSL
#include <openssl/evp.h>
#include <openssl/ssl.h>
#endif

#include "Stroika/Foundation/Cryptography/Providers/OpenSSL/Certificate.h"
#include "Stroika/Foundation/Cryptography/Providers/OpenSSL/Exception.h"
#include "Stroika/Foundation/Cryptography/Providers/OpenSSL/PrivateKey.h"
#include "Stroika/Foundation/Debug/Assertions.h"
#include "Stroika/Foundation/Execution/Exceptions.h"
#include "Stroika/Foundation/Memory/BlockAllocated.h"

#include "ServerContext.h"

using namespace Stroika::Foundation;
using namespace Stroika::Foundation::Characters;
using namespace Stroika::Foundation::Cryptography;
using namespace Stroika::Foundation::Cryptography::PKI;
using namespace Stroika::Foundation::Cryptography::Providers;
using namespace Stroika::Foundation::Cryptography::Providers::OpenSSL;
using namespace Stroika::Foundation::Debug;

using Memory::MakeSharedPtr;

// Set to 1 to turn on aggressive noisy DbgTrace in this module
#define USE_NOISY_TRACE_IN_THIS_MODULE_ 0

#if qStroika_HasComponent_OpenSSL
namespace {
    using OpenSSL::ServerContext::Options;
    struct Rep_ final : OpenSSL::ServerContext::IRep, Memory::UseBlockAllocationIfAppropriate<Rep_> {
        OpenSSL::ServerContext::LibRepType fCtx_;

        Rep_ (const Options& o)
            : fCtx_{::SSL_CTX_new (o.fMethod)}
        {
            RequireNotNull (get<Cryptography::PKI::Certificate::Ptr> (o.fCertificate));
            OpenSSL::Exception::ThrowLastErrorIfFailed (::SSL_CTX_use_certificate (
                fCtx_.get (), OpenSSL::Certificate::Ptr{get<Cryptography::PKI::Certificate::Ptr> (o.fCertificate)}.Get_X509 ()));
            RequireNotNull (get<PKI::PrivateKey::Ptr> (o.fCertificate));
            OpenSSL::Exception::ThrowLastErrorIfFailed (
                ::SSL_CTX_use_PrivateKey (fCtx_.get (), OpenSSL::PrivateKey::Ptr{get<PKI::PrivateKey::Ptr> (o.fCertificate)}.Get_EVP_PKEY ()));
            // adds to the chain of the certificate set above, so must follow it; the context takes its own reference to each
            for (const PKI::Certificate::Ptr& c : o.fCertificateChain) {
                RequireNotNull (c);
                OpenSSL::Exception::ThrowLastErrorIfFailed (::SSL_CTX_add1_chain_cert (fCtx_.get (), OpenSSL::Certificate::Ptr{c}.Get_X509 ()));
            }
        }
        virtual SSL_CTX* Get_SSL_CTX () const override
        {
            return fCtx_.get ();
        }
    };
}

auto OpenSSL::ServerContext::New (const Options& o) -> Ptr
{
    return MakeSharedPtr<Rep_> (o);
}
#endif
