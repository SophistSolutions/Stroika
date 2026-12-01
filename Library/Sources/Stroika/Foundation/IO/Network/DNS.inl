/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#include "Stroika/Foundation/Execution/Throw.h"

namespace Stroika::Foundation::IO::Network::DNS {

    /*
     ********************************************************************************
     ********************************** DNS::Ptr ************************************
     ********************************************************************************
     */

    inline Ptr::Ptr (const shared_ptr<IRep>& rep)
        : fRep_{rep}
    {
    }
    inline HostEntry Ptr::GetHostEntry (const String& hostNameOrAddress) const
    {
        return Execution::ThrowIfFailed (GetHostEntryQuietly (hostNameOrAddress));
    }
    inline Expected<HostEntry> Ptr::GetHostEntryQuietly (const String& hostNameOrAddress) const
    {
        return GetRep_ ()->GetHostEntry (hostNameOrAddress);
    }
    inline Expected<String> Ptr::ReverseLookupQuietly (const InternetAddress& address) const
    {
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
