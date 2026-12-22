/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#include "Stroika/Foundation/Debug/Assertions.h"
#include "Stroika/Foundation/Execution/Throw.h"

namespace Stroika::Foundation::IO::Network::DNS {

    /*
     ********************************************************************************
     ********************************** DNS::Ptr ************************************
     ********************************************************************************
     */

    struct Ptr::LookupUnderWay_ {
#if qStroika_Foundation_Debug_AssertionsChecked
        LookupUnderWay_ (const Ptr& p)
            : fPtr{p}
        {
            ++fPtr.fLookupsUnderWay_;
        }
        LookupUnderWay_ (const LookupUnderWay_&) = delete;
        ~LookupUnderWay_ ()
        {
            --fPtr.fLookupsUnderWay_;
        }
        const Ptr& fPtr;
#else
        LookupUnderWay_ ([[maybe_unused]] const Ptr& p)
        {
        }
#endif
    };

    inline Ptr::Ptr (const shared_ptr<IRep>& rep)
        : fRep_{rep}
    {
    }
    inline Ptr::~Ptr ()
    {
#if qStroika_Foundation_Debug_AssertionsChecked
        Require (fLookupsUnderWay_ == 0);
#endif
    }
    inline HostEntry Ptr::GetHostEntry (const String& hostNameOrAddress) const
    {
        return Execution::ThrowIfFailed (GetHostEntryQuietly (hostNameOrAddress));
    }
    inline Expected<HostEntry> Ptr::GetHostEntryQuietly (const String& hostNameOrAddress) const
    {
        [[maybe_unused]] LookupUnderWay_ underWay{*this};
        return GetRep_ ()->GetHostEntry (hostNameOrAddress);
    }
    inline Expected<String> Ptr::ReverseLookupQuietly (const InternetAddress& address) const
    {
        [[maybe_unused]] LookupUnderWay_ underWay{*this};
        return GetRep_ ()->ReverseLookup (address);
    }
    inline Sequence<InternetAddress> Ptr::GetHostAddresses (const String& hostNameOrAddress) const
    {
        return GetHostEntry (hostNameOrAddress).fAddressList;
    }
    inline Sequence<InternetAddress> Ptr::GetHostAddresses (const String& hostNameOrAddress, InternetAddress::AddressFamily family) const
    {
        return Execution::ThrowIfFailed (GetHostAddressesQuietly (hostNameOrAddress, family));
    }
    inline InternetAddress Ptr::GetHostAddress (const String& hostNameOrAddress) const
    {
        return Execution::ThrowIfFailed (GetHostAddressQuietly (hostNameOrAddress));
    }
    inline InternetAddress Ptr::GetHostAddress (const String& hostNameOrAddress, InternetAddress::AddressFamily family) const
    {
        return Execution::ThrowIfFailed (GetHostAddressQuietly (hostNameOrAddress, family));
    }

    /*
     ********************************************************************************
     ***************************** DEPRECATED BELOW *********************************
     ********************************************************************************
     */

    inline Ptr Default ()
    {
        return sThe;
    }
    inline Expected<String> Ptr::QuietReverseLookup (const InternetAddress& address) const
    {
        return ReverseLookupQuietly (address);
    }

}
