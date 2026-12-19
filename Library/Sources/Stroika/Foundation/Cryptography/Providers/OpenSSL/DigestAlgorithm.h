/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#ifndef _Stroika_Foundation_Cryptography_OpenSSL_DigestAlgorithm_h_
#define _Stroika_Foundation_Cryptography_OpenSSL_DigestAlgorithm_h_ 1

#include "Stroika/Foundation/StroikaPreComp.h"

#if qStroika_HasComponent_OpenSSL
#include <openssl/evp.h>
#endif

#include "Stroika/Foundation/Common/Common.h"
#include "Stroika/Foundation/Common/Property.h"
#include "Stroika/Foundation/Execution/Exceptions.h"
#include "Stroika/Foundation/Execution/LazyInitialized.h"
#include "Stroika/Foundation/Memory/Common.h"

/**
 *  \file
 *
 *  TODO:
 *      @todo   document/enforce thread safety checks
 */

namespace Stroika::Foundation::Cryptography::Providers::OpenSSL {

    using Characters::String;

#if qStroika_HasComponent_OpenSSL

    /**
     *  \brief object oriented wrapper on OpenSSL digest algorithms (const EVP_MD*)
     */
    class DigestAlgorithm {
        Stroika_PropertyOwner (DigestAlgorithm);

    public:
        /**
         */
        DigestAlgorithm (const ::EVP_MD* digester);
        DigestAlgorithm (const DigestAlgorithm& src) = default;

    public:
        nonvirtual DigestAlgorithm& operator= (const DigestAlgorithm& src) = default;

    public:
        /**
         *  Wrapper on DigestAlgorithm
         * 
         *  @see https://linux.die.net/man/3/evp_get_digestbyname
         */
        static DigestAlgorithm           GetByName (const String& digestName);
        static optional<DigestAlgorithm> GetByNameQuietly (const String& digestName);

    public:
        nonvirtual operator const ::EVP_MD*() const;

    public:
        /**
         */
        Stroika_ReadOnlyProperty (String, name, GetName_);

    public:
        nonvirtual auto operator<=> (const DigestAlgorithm& rhs) const;
        nonvirtual bool operator== (const DigestAlgorithm& rhs) const;

    public:
        /**
         */
        nonvirtual String ToString () const;

    private:
        nonvirtual String GetName_ () const;

    private:
        const ::EVP_MD* fDigester_;
    };

    /**
     *      @see https://wiki.openssl.org/index.php/OpenSSL_3.0 section 9.3.3
     */
    namespace DigestAlgorithms {
        /**
         *  very widely used, but not secure
         */
        extern const Execution::LazyInitialized<DigestAlgorithm> kMD5;

        /**
         *  very widely used, but not secure
         */
        extern const Execution::LazyInitialized<DigestAlgorithm> kSHA1;

        /**
         *  kSHA224, kSHA256, kSHA384, and kSHA512 are generally a good (secure) choice
         */
        extern const Execution::LazyInitialized<DigestAlgorithm> kSHA1_224;
        extern const Execution::LazyInitialized<DigestAlgorithm> kSHA1_256;
        extern const Execution::LazyInitialized<DigestAlgorithm> kSHA1_384;
        extern const Execution::LazyInitialized<DigestAlgorithm> kSHA1_512;

        /**
         *  https://www.veracode.com/blog/research/message-digests-aka-hashing-functions
         */
        extern const Execution::LazyInitialized<DigestAlgorithm> kSHA3_224;
        extern const Execution::LazyInitialized<DigestAlgorithm> kSHA3_256;
        extern const Execution::LazyInitialized<DigestAlgorithm> kSHA3_384;
        extern const Execution::LazyInitialized<DigestAlgorithm> kSHA3_512;
    }

#endif

}

/*
 ********************************************************************************
 ***************************** Implementation Details ***************************
 ********************************************************************************
 */
#include "DigestAlgorithm.inl"

#endif /*_Stroika_Foundation_Cryptography_OpenSSL_DigestAlgorithm_h_*/
