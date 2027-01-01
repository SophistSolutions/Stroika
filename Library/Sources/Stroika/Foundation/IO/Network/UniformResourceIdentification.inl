/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#ifndef _Stroika_Foundation_IO_Network_URL_UniformResourceIdentification_
#define _Stroika_Foundation_IO_Network_URL_UniformResourceIdentification_ 1

/*
 ********************************************************************************
 ***************************** Implementation Details ***************************
 ********************************************************************************
 */

#include "Stroika/Foundation/Memory/Optional.h"

namespace Stroika::Foundation::IO::Network::UniformResourceIdentification {

    /*
     ********************************************************************************
     ******************* UniformResourceIdentification::SchemeType ******************
     ********************************************************************************
     */

    template <Characters::IConvertibleToString STRINGISH_T>
    inline SchemeType::SchemeType (STRINGISH_T&& s)
        : inherited{s}
    {
    }
    inline weak_ordering SchemeType::operator<=> (const SchemeType& rhs) const
    {
        return TWC_ (*this, rhs);
    }
    inline bool SchemeType::operator== (const SchemeType& rhs) const
    {
        return TWC_ (*this, rhs) == 0;
    }

    /*
     ********************************************************************************
     ************************************* Host *************************************
     ********************************************************************************
     */

    inline Host::Host (const String& registeredName)
        : fEncodedName_{EncodeAsRawURL_ (registeredName)}
        , fRegisteredName_{registeredName}
    {
        Require (not registeredName.empty ());
    }
    inline Host::Host (const InternetAddress& addr)
        : fEncodedName_{EncodeAsRawURL_ (addr)}
        , fInternetAddress_{addr}
    {
    }
    inline Host Host::Parse (const String& rawURLHostnameText)
    {
        Require (not rawURLHostnameText.empty ());
        pair<optional<String>, optional<InternetAddress>> tmp{ParseRaw_ (rawURLHostnameText)};
        Host                                              h;
        h.fEncodedName_     = rawURLHostnameText;
        h.fRegisteredName_  = tmp.first;
        h.fInternetAddress_ = tmp.second;
        return h;
    }
    inline optional<String> Host::AsRegisteredName () const
    {
        return fRegisteredName_;
    }
    inline optional<InternetAddress> Host::AsInternetAddress () const
    {
        return fInternetAddress_;
    }
    template <typename T>
    inline T Host::As (StringPCTEncodedFlag pctEncoded) const
        requires (same_as<T, String> or same_as<T, string>)
    {
        if constexpr (same_as<T, String>) {
            switch (pctEncoded) {
                case StringPCTEncodedFlag::ePlainText: {
                    if (fRegisteredName_) {
                        return *fRegisteredName_;
                    }
                    Assert (fInternetAddress_);
                    if (fInternetAddress_->GetAddressFamily () == InternetAddress::AddressFamily::V6) {
                        return "["sv + fInternetAddress_->As<String> () + "]"sv;
                    }
                    return fInternetAddress_->As<String> ();
                }
                case StringPCTEncodedFlag::ePCTEncoded:
                    return fEncodedName_;
                default:
                    RequireNotReached ();
                    return {};
            }
        }
        else if constexpr (same_as<T, string>) {
            return As<String> (pctEncoded).AsASCII (); // may throw due to non-ascii characters...
        }
    }
    inline weak_ordering Host::operator<=> (const Host& rhs) const
    {
        return TWC_ (*this, rhs);
    }
    inline bool Host::operator== (const Host& rhs) const
    {
        return TWC_ (*this, rhs) == 0;
    }
    inline weak_ordering Host::TWC_ (const Host& lhs, const Host& rhs)
    {
        if (strong_ordering cmp = Common::StdCompat::compare_three_way{}(lhs.AsInternetAddress (), rhs.AsInternetAddress ());
            cmp != strong_ordering::equal) {
            return cmp;
        }
        return Common::OptionalThreeWayComparer<String, String::ThreeWayComparer>{String::ThreeWayComparer{Characters::eCaseInsensitive}}(
            lhs.AsRegisteredName (), rhs.AsRegisteredName ());
    }

    /*
     ********************************************************************************
     ********************************* UserInfo *************************************
     ********************************************************************************
     */

    inline UserInfo::UserInfo (const String& decodedUserInfo)
        : fEncodedUserInfo_{EncodeAsRawURL_ (decodedUserInfo)}
        , fUserInfo_{decodedUserInfo}
    {
        Require (not decodedUserInfo.empty ());
    }
    inline UserInfo UserInfo::Parse (const String& rawURLUserInfo)
    {
        Require (not rawURLUserInfo.empty ());
        UserInfo h;
        h.fEncodedUserInfo_ = rawURLUserInfo;
        h.fUserInfo_        = ParseRaw_ (rawURLUserInfo);
        return h;
    }
    template <typename T>
    inline T UserInfo::As (StringPCTEncodedFlag pctEncoded) const
        requires (same_as<T, String> or same_as<T, string>)
    {
        if constexpr (same_as<T, String>) {
            switch (pctEncoded) {
                case StringPCTEncodedFlag::ePlainText:
                    return fUserInfo_;
                case StringPCTEncodedFlag::ePCTEncoded:
                    return fEncodedUserInfo_;
                default:
                    RequireNotReached ();
                    return {};
            }
        }
        else if constexpr (same_as<T, string>) {
            return As<String> (pctEncoded).AsASCII (); // may throw due to non-ascii characters...
        }
    }
    inline weak_ordering UserInfo::operator<=> (const UserInfo& rhs) const
    {
        return TWC_ (*this, rhs);
    }
    inline bool UserInfo::operator== (const UserInfo& rhs) const
    {
        return As (ePlainText) == rhs.As (ePlainText);
    }
    inline weak_ordering UserInfo::TWC_ (const UserInfo& lhs, const UserInfo& rhs)
    {
        return lhs.As (ePlainText) <=> rhs.As (ePlainText);
    }

    /*
     ********************************************************************************
     ********************************* Authority ************************************
     ********************************************************************************
     */

    inline Authority::Authority (const optional<Host>& h, const optional<PortType>& port, const optional<UserInfo>& userInfo)
        : fHost_{h}
        , fPort_{port}
        , fUserInfo_{userInfo}
    {
    }
    inline optional<Host> Authority::GetHost () const
    {
        return fHost_;
    }
    inline void Authority::SetHost (const optional<Host>& host)
    {
        fHost_ = host;
    }
    inline optional<PortType> Authority::GetPort () const
    {
        return fPort_;
    }
    inline void Authority::SetPort (const optional<PortType>& port)
    {
        fPort_ = port;
    }
    inline optional<UserInfo> Authority::GetUserInfo () const
    {
        return fUserInfo_;
    }
    inline void Authority::SetUserInfo (const optional<UserInfo>& userInfo)
    {
        fUserInfo_ = userInfo;
    }
    inline weak_ordering Authority::operator<=> (const Authority& rhs) const
    {
        return TWC_ (*this, rhs);
    }
    inline bool Authority::operator== (const Authority& rhs) const
    {
        return TWC_ (*this, rhs) == 0;
    }
    inline weak_ordering Authority::TWC_ (const Authority& lhs, const Authority& rhs)
    {
        if (auto cmp = Common::StdCompat::compare_three_way{}(lhs.GetHost (), rhs.GetHost ()); cmp != strong_ordering::equal) {
            return cmp;
        }
        if (auto cmp = Common::StdCompat::compare_three_way{}(lhs.GetUserInfo (), rhs.GetUserInfo ()); cmp != strong_ordering::equal) {
            return cmp;
        }
        return Common::StdCompat::compare_three_way{}(lhs.GetPort (), rhs.GetPort ());
    }

    /*
     ********************************************************************************
     ************************************ Query *************************************
     ********************************************************************************
     */

    inline Containers::SequencedAssociation<String, String> Query::GetFields () const
    {
        return fFields_;
    }
    inline String Query::operator() (const String& name) const
    {
        return Memory::NullCoalesce (Lookup (name));
    }
    inline String Query::operator() (const u8string& name) const
    {
        return operator() (Characters::String::FromUTF8 (name));
    }
    inline bool Query::HasField (const String& name) const
    {
        return fFields_.ContainsKey (name);
    }
    inline bool Query::HasField (const u8string& name) const
    {
        return HasField (Characters::String::FromUTF8 (name));
    }
    inline optional<String> Query::Lookup (const String& name) const
    {
        return fFields_.LookupOne (name);
    }
    inline Traversal::Iterable<String> Query::LookupAll (const String& name) const
    {
        return fFields_.Lookup (name);
    }
    inline void Query::AddField (const String& name, const String& value)
    {
        fFields_.Add (name, value);
    }
    inline void Query::RemoveFieldIfAny (const u8string& name)
    {
        RemoveFieldIfAny (Characters::String::FromUTF8 (name));
    }
    inline bool Query::operator== (const Query& rhs) const
    {
        return fFields_.SequentialEquals (rhs.fFields_); // SequencedAssociation's operator== ignores the order
    }

    //////////////////////////// DEPRECATED BELOW.../////////////////////////////
    inline Containers::SequencedMapping<String, String> Query::GetMap () const
    {
        return Containers::SequencedMapping<String, String>{fFields_};
    }

}

#endif /*_Stroika_Foundation_IO_Network_URL_UniformResourceIdentification_*/
