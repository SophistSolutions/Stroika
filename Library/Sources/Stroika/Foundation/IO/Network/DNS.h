/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#ifndef _Stroika_Foundation_IO_Network_DNS_h_
#define _Stroika_Foundation_IO_Network_DNS_h_ 1

#include "Stroika/Foundation/StroikaPreComp.h"

#include <atomic>
#include <memory>
#include <optional>

#include "Stroika/Foundation/Characters/String.h"
#include "Stroika/Foundation/Common/StdCompat.h"
#include "Stroika/Foundation/Containers/Sequence.h"
#include "Stroika/Foundation/Execution/Exceptions.h"
#include "Stroika/Foundation/Execution/SpinLock.h"
#include "Stroika/Foundation/IO/Network/InternetAddress.h"
#include "Stroika/Foundation/Time/Realtime.h"

/**
 *  \file
 *
 *  \note Code-Status:  <a href="Code-Status.md#Beta">Beta</a>
 *
 */

/**
 *  DNS (Domain Name Service) resolvers: a DNS::Ptr, made by an implementation's New () (NativePlatform::New (), CAres::New ()),
 *  and DNS::sThe, the one Stroika uses.
 *
 *  Every lookup is a cancellation point: aborting the thread doing one (Thread::Abort) ends it at once, with
 *  Thread::AbortException - whatever the operating system's own lookup is doing.
 */
namespace Stroika::Foundation::IO::Network {
    using Characters::String;
    using Containers::Sequence;
}

namespace Stroika::Foundation::IO::Network::DNS {

    /**
     *  \note HostEntry used to return Collection<String>/Collection<InternetAddress> but I noticed that
     *        http://man7.org/linux/man-pages/man3/getaddrinfo.3.html says "the application should try using
     *        the addresses in the order in which they are returned" so i switched to Sequence<> to preserve
     *        the order.
     */
    struct HostEntry {
        Sequence<InternetAddress> fAddressList;
        Sequence<String>          fAliases;
        String                    fCanonicalName; // aka hostname?
    };

    /**
     *  A lookup's answer, or why not - a SystemErrorException: errc::no_such_device for a name (or address) with no answer,
     *  errc::timed_out where it gave up (Options::fTimeout), else the implementation's own error. What the ...Quietly lookups (and
     *  IRep's) return; ThrowIfFailed () throws the why - which is just what the lookups that throw throw.
     */
    template <typename T>
    using Expected = Common::StdCompat::expected<T, Execution::SystemErrorException>;

    /**
     *  What every implementation takes (each implementation's Options adds its own).
     */
    struct Options {
        /**
         *  How long a lookup waits for its answer: then it fails with errc::timed_out.
         */
        Time::DurationSeconds fTimeout{Time::kInfinity};
    };

    /**
     *  What a DNS implementation provides; Ptr builds the rest of its API on these.
     *
     *  Each returns its answer, or why not (@see Expected); each throws only Thread::AbortException, if its thread is aborted -
     *  an abort is not an answer - and in extreme (low memory) circumstances.
     *
     *  \note   \em Thread-Safety   <a href="Thread-Safety.md#Internally-Synchronized-Thread-Safety">Internally-Synchronized-Thread-Safety</a>
     */
    class IRep {
    public:
        virtual ~IRep () = default;

    public:
        /**
         *  \note   ***Cancellation Point***
         */
        virtual Expected<HostEntry> GetHostEntry (const String& hostNameOrAddress) const = 0;

    public:
        /**
         *  The address's name; an address with none fails with errc::no_such_device.
         *
         *  \note   ***Cancellation Point***
         */
        virtual Expected<String> ReverseLookup (const InternetAddress& address) const = 0;
    };

    /**
     *  A DNS resolver: a copy shares its rep.
     *
     *  Each lookup comes in two forms: one that throws if it fails, and a ...Quietly one that returns its answer, or why not
     *  (@see Expected). Both throw Thread::AbortException, if their thread is aborted - an abort is not an error to swallow.
     *
     *  \note   \em Thread-Safety   <a href="Thread-Safety.md#Internally-Synchronized-Thread-Safety">Internally-Synchronized-Thread-Safety</a>
     */
    class Ptr {
    public:
        /**
         *  The default constructed Ptr is the default resolver - NativePlatform::New ()'s, made on first use, and shared.
         */
        constexpr Ptr () = default;
        Ptr (const shared_ptr<IRep>& rep);
        Ptr (const Ptr& src);

    public:
        /**
         *  \pre no lookup is under way through this Ptr, in any thread. Debug builds check this. A lookup that was given up
         *       (aborted, or timed out) has returned, so it is not under way.
         */
        ~Ptr ();

    public:
        /**
         *  Replaces this resolver with rhs's. Internally synchronized: safe at any time, from any thread, even while others use
         *  this one - a lookup under way finishes with the old resolver.
         */
        nonvirtual Ptr& operator= (const Ptr& rhs);

    public:
        /**
         *  The argument can be either a hostname (following DNS name restrictions - see https://tools.ietf.org/html/rfc1123#page-13.
         *  Also, see https://tools.ietf.org/html/rfc2732 for 'Literal IPv6 Address Format in URL's Syntax'
         *  Or an IP address (e.g. 192.168.2.2, or fe80::3d83:d6d5:3823:33ea). Note - IP addresses (numeric) maybe wrapped in [] (required by SMTP)
         *  and if so, those names are automatically interpretted correctly (as numeric IP addresses).
         *
         *  \note   ***Cancellation Point***
         */
        nonvirtual HostEntry GetHostEntry (const String& hostNameOrAddress) const;
        nonvirtual Expected<HostEntry> GetHostEntryQuietly (const String& hostNameOrAddress) const; ///< \brief the entry, or why not

    public:
        /**
         *  Lookup the dns name associated with the given ip address (DNS PTR records, and whatever else the implementation
         *  consults). nullopt if it has none; throws if the lookup fails.
         *
         *  \note   ***Cancellation Point***
         */
        nonvirtual optional<String> ReverseLookup (const InternetAddress& address) const;

    public:
        /**
         *  The address's name, or why not: an address with none fails with errc::no_such_device.
         *
         *  \par Example Usage
         *      \code
         *          if (Expected<String> name = DNS::sThe.ReverseLookupQuietly (address)) {
         *              use (*name);
         *          }
         *      \endcode
         *
         *  \note   ***Cancellation Point***
         */
        nonvirtual Expected<String> ReverseLookupQuietly (const InternetAddress& address) const;

    public:
        /**
         *  \brief simple wrapper on GetHostEntry - looking up the hostname/ip address and returning the list of associated ip addresses (or the argument ip address).
         *
         *  \note   ***Cancellation Point***
         */
        nonvirtual Sequence<InternetAddress> GetHostAddresses (const String& hostNameOrAddress) const;
        nonvirtual Sequence<InternetAddress> GetHostAddresses (const String& hostNameOrAddress, InternetAddress::AddressFamily family) const; ///< \brief only the addresses of that family
        nonvirtual Expected<Sequence<InternetAddress>> GetHostAddressesQuietly (const String& hostNameOrAddress) const; ///< \brief the addresses, or why not
        nonvirtual Expected<Sequence<InternetAddress>> GetHostAddressesQuietly (const String& hostNameOrAddress,
                                                                                InternetAddress::AddressFamily family) const; ///< \brief the addresses of that family, or why not

    public:
        /**
         *  \brief simple wrapper on GetHostEntry.
         *
         *  Return the primary host address for the given argument hostnameOrAddress. Throws exception if
         *  it somehow cannot (e.g. if there are zero addresses associated with the given argument - errc::no_such_device - or a
         *  network error retrieving the information).
         *
         *  \note   ***Cancellation Point***
         */
        nonvirtual InternetAddress GetHostAddress (const String& hostNameOrAddress) const;
        nonvirtual InternetAddress GetHostAddress (const String& hostNameOrAddress, InternetAddress::AddressFamily family) const; ///< \brief the first address of that family
        nonvirtual Expected<InternetAddress> GetHostAddressQuietly (const String& hostNameOrAddress) const; ///< \brief the address, or why not
        nonvirtual Expected<InternetAddress> GetHostAddressQuietly (const String& hostNameOrAddress, InternetAddress::AddressFamily family) const; ///< \brief the first address of that family, or why not

    public:
        // DEPRECATED - kept only so code written for older Stroika versions keeps compiling
        [[deprecated ("Since Stroika v3.0d26 - use ReverseLookupQuietly")]] Expected<String> QuietReverseLookup (const InternetAddress& address) const;

    private:
        // The rep - copied under fLock_, so it stays while used, if this is assigned to meanwhile
        nonvirtual shared_ptr<IRep> GetRep_ () const;

    private:
        // Made for the length of a lookup, to count it in fLookupsUnderWay_
        struct LookupUnderWay_;

    private:
        mutable Execution::SpinLock fLock_; // for fRep_
        shared_ptr<IRep>            fRep_;  // null for the default resolver
#if qStroika_Foundation_Debug_AssertionsChecked
        mutable atomic<unsigned int> fLookupsUnderWay_{0};
#endif
    };

    /**
     *  The default DNS resolver - the one Stroika uses. Assigning to it replaces it - internally synchronized: safe at any time,
     *  from any thread, even while others use it (a lookup under way finishes with the old resolver).
     *
     *  \par Example Usage
     *      \code
     *          DNS::sThe = DNS::NativePlatform::New ({{.fTimeout = 5s}});   // lookups give up after 5 seconds
     *      \endcode
     *
     *  \note It may be used before main () - by a static's constructor, for example: it is constinit, so it exists before any code
     *        runs.
     *
     *        It must NOT be used after main () returns: it is then destroyed, and so may be other statics a lookup uses. So every
     *        lookup must have returned before main () does. That is up to the application: it ends each thread that does lookups
     *        (e.g. with Thread::AbortAndWaitForDone) before main () returns. Debug builds check that no lookup is under way
     *        through sThe as it is destroyed (@see Ptr::~Ptr).
     *
     *        So this asks a little less than Debug::AppearsDuringMainLifetime (), which is false before main () too.
     */
    inline constinit Ptr sThe;

    /**
     *  The operating system's resolver (getaddrinfo, getnameinfo) - so it gives every name the system resolves: DNS, the hosts
     *  file, and (where the system does them) mDNS, NetBIOS and LLMNR.
     *
     *  Those calls block, and cannot be interrupted, so each lookup runs on one of a small, fixed pool of threads, while its
     *  caller waits for the answer - interruptibly, and for at most fTimeout. A lookup given up (aborted, or timed out) finishes
     *  on its pool thread in the background, its answer dropped; while every pool thread is busy, lookups wait their turn.
     *  A numeric address is answered at once, with no thread.
     */
    namespace NativePlatform {
        struct Options : DNS::Options {
            /**
             *  How many lookups can run at once - the pool's threads, made by its first lookup. Unset, the number is the
             *  implementation's choice (2, today), and may differ from machine to machine, and release to release: set it if you
             *  care.
             */
            optional<unsigned int> fThreadCount;
        };

        /**
         */
        Ptr New (const Options& options = {});
    }

#if qStroika_HasComponent_cares
    /**
     *  c-ares (https://c-ares.org), an asynchronous DNS client: it asks DNS servers, and reads the hosts file - but does no
     *  mDNS, NetBIOS or LLMNR, so it finds no name for a device on the local network that has only those (NativePlatform's
     *  lookups do).
     *
     *  Its lookups are waited for interruptibly too, and for at most fTimeout; one given up keeps going inside c-ares until c-ares's
     *  own timeout, its answer dropped.
     */
    namespace CAres {
        struct Options : DNS::Options {
            /**
             *  The DNS servers to ask (on port 53); unset, the system's.
             */
            optional<Sequence<InternetAddress>> fServers;
        };

        /**
         */
        Ptr New (const Options& options = {});
    }
#endif

    // DEPRECATED - kept only so code written for older Stroika versions keeps compiling
    [[deprecated ("Since Stroika v3.0d26 - use DNS::sThe")]] inline const Ptr& kThe = sThe;
    [[deprecated ("Since Stroika v3.0d26 - use DNS::sThe")]] Ptr               Default ();

}

/*
 ********************************************************************************
 ***************************** Implementation Details ***************************
 ********************************************************************************
 */
#include "DNS.inl"

#endif /*_Stroika_Foundation_IO_Network_DNS_h_*/
