/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */

namespace Stroika::Foundation::Cryptography::Providers::OpenSSL {

#if qStroika_HasComponent_OpenSSL

    /*
     ********************************************************************************
     ***************************** OpenSSL::DigestAlgorithm *************************
     ********************************************************************************
     */

    inline DigestAlgorithm::operator const EVP_MD*() const
    {
        return fDigester_;
    }
    inline auto DigestAlgorithm::operator<=> (const DigestAlgorithm& rhs) const
    {
        return fDigester_ <=> rhs.fDigester_;
    }
    inline bool DigestAlgorithm::operator== (const DigestAlgorithm& rhs) const
    {
        return fDigester_ == rhs.fDigester_;
    }
    inline String DigestAlgorithm::GetName_ () const
    {
        AssertNotNull (::EVP_MD_name (fDigester_));
        return String{::EVP_MD_name (fDigester_)};
    }
    inline String DigestAlgorithm::ToString () const
    {
        return String{::EVP_MD_name (fDigester_)};
    }
#endif

}
