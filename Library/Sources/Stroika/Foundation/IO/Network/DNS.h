/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#ifndef _Stroika_Foundation_IO_Network_DNS_h_
#define _Stroika_Foundation_IO_Network_DNS_h_ 1

#include "Stroika/Foundation/StroikaPreComp.h"

#include <optional>

#include "Stroika/Foundation/Characters/String.h"
#include "Stroika/Foundation/Containers/Sequence.h"
#include "Stroika/Foundation/IO/Network/InternetAddress.h"

/**
 *  \file
 *
 *  \note Code-Status:  <a href="Code-Status.md#Alpha">Alpha</a>
 *
 * TODO:
 *      @todo   DNS::Default() vs DNS::kThe???
 * 
 *      @todo   How to add/integrate alternate dns implementations (maybe rename this to network-name-resolver???)
 * 
 *      @todo   add CTOR args for DNS resolve instances with params like timeouts.
 *
 *      @todo   add ctor params for prefer IPV4, IPV6 or both
 *
 *      @todo   Possibly support async lookup - getaddrinfo_a() or Windows variation doing async lookup
 */

namespace Stroika::Foundation::IO::Network {

    using Characters::String;
    using Containers::Sequence;

    /**
     *  DNS (Domain Name Service) Resolver.
     *
     *  \note This code used to return Collection<String>/Collection<InternetAddress> but I noticed that
     *        http://man7.org/linux/man-pages/man3/getaddrinfo.3.html says "the application should try using
     *        the addresses in the order in which they are returned" so i switched to Sequence<> to preserve
     *        the order.
     *
     *  \note   \em Thread-Safety   <a href="Thread-Safety.md#Internally-Synchronized-Thread-Safety">Internally-Synchronized-Thread-Safety</a>
     */
    class DNS {
    public:
        /**
         *  The default DNS resolver. Assigning to it replaces it - internally synchronized: safe at any time, from any thread,
         *  even while others use it (a lookup under way finishes with the old resolver).
         *
         *  \note NOTE - future versions of Stroika may allow specification
         *  of alternate DNS resolvers, somehow, probably by just constructing them and using a backend rep.
         */
        static DNS sThe;

    public:
        constexpr DNS () = default;

    public:
        /**
         */
        struct HostEntry {
            Sequence<InternetAddress> fAddressList;
            Sequence<String>          fAliases;
            String                    fCanonicalName; // aka hostname?
        };

    public:
        /**
         *  The argument can be either a hostname (following DNS name restrictions - see https://tools.ietf.org/html/rfc1123#page-13.
         *  Also, see https://tools.ietf.org/html/rfc2732 for 'Literal IPv6 Address Format in URL's Syntax'
         *  Or an IP address (e.g. 192.168.2.2, or fe80::3d83:d6d5:3823:33ea). Note - IP addresses (numeric) maybe wrapped in [] (required by SMTP)
         *  and if so, those names are automatically interpretted correctly (as numeric IP addresses).
         */
        nonvirtual HostEntry GetHostEntry (const String& hostNameOrAddress) const;

    public:
        /**
         *  Lookup the dns name associated with the given ip address. This uses internet
         *  DNS PTR records.
         */
        nonvirtual optional<String> ReverseLookup (const InternetAddress& address) const;

    public:
        /**
         *  Lookup the dns name associated with the given ip address. This uses internet
         *  DNS PTR records, but don't through except in extreme (low memory) circumstances. Just return missing.
         */
        nonvirtual optional<String> QuietReverseLookup (const InternetAddress& address) const;

    public:
        /**
         *  \brief simple wrapper on GetHostEntry - looking up the hostname/ip address and returning the list of associated ip addresses (or the argument ip address).
         */
        nonvirtual Sequence<InternetAddress> GetHostAddresses (const String& hostNameOrAddress) const;
        nonvirtual Sequence<InternetAddress> GetHostAddresses (const String& hostNameOrAddress, InternetAddress::AddressFamily family) const;

    public:
        /**
         *  \brief simple wrapper on GetHostEntry.
         *
         *  Return the primary host address for the given argument hostnameOrAddress. Throws exception if
         *  it somehow cannot (e.g. if there are zero addresses associated with the given argument or a network
         *  error retrieving the information).
         */
        nonvirtual InternetAddress GetHostAddress (const String& hostNameOrAddress) const;
        nonvirtual InternetAddress GetHostAddress (const String& hostNameOrAddress, InternetAddress::AddressFamily family) const;

    public:
        // DEPRECATED - kept only so code written for older Stroika versions keeps compiling
        [[deprecated ("Since Stroika v3.0d26 - use DNS::sThe")]] static const DNS kThe;
        [[deprecated ("Since Stroika v3.0d26 - use DNS::sThe")]] static DNS       Default ();
    };
    inline constinit DNS DNS::sThe;
    inline const DNS     DNS::kThe{};

}

/*
 ********************************************************************************
 ***************************** Implementation Details ***************************
 ********************************************************************************
 */
#include "DNS.inl"

#endif /*_Stroika_Foundation_IO_Network_DNS_h_*/
