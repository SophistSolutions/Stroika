/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
//  TEST    Frameworks::NetworkMonitor
#include "Stroika/Frameworks/StroikaPreComp.h"

#include <iostream>

#if qStroika_Platform_POSIX
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>
#endif

#include "Stroika/Foundation/Characters/ToString.h"
#include "Stroika/Foundation/Debug/Trace.h"
#include "Stroika/Foundation/Execution/Exceptions.h"
#include "Stroika/Foundation/IO/Network/Interface.h"
#include "Stroika/Foundation/IO/Network/InternetAddress.h"
#include "Stroika/Foundation/IO/Network/InternetProtocol/ICMP.h"

#include "Stroika/Frameworks/NetworkMonitor/Ping.h"
#include "Stroika/Frameworks/NetworkMonitor/Traceroute.h"
#include "Stroika/Frameworks/Test/TestHarness.h"

using namespace Stroika::Foundation;
using namespace Stroika::Foundation::Characters;
using namespace Stroika::Foundation::IO::Network;
using namespace Stroika::Foundation::IO::Network::InternetProtocol;

using namespace Stroika::Frameworks;
using namespace Stroika::Frameworks::NetworkMonitor;

#if qStroika_HasComponent_googletest
namespace {
    // an address out on the internet, several hops away, that answers pings: one of Google's public DNS servers
    const InternetAddress kFarAddress_{"8.8.8.8"sv};

    // Whether the OS lets this process ping address - so a Pinger must be made: on POSIX, where it may open an ICMP socket - a raw
    // one (root; Linux: CAP_NET_RAW too), or a datagram one (macOS: anyone; Linux: a member of a group in
    // net.ipv4.ping_group_range) - @see Ping::Pinger. Windows' ICMP API needs no rights.
    bool OSLetsUsPing_ ([[maybe_unused]] const InternetAddress& address)
    {
#if qStroika_Platform_POSIX
        bool v6       = address.GetAddressFamily () == InternetAddress::AddressFamily::V6;
        int  protocol = v6 ? int{IPPROTO_ICMPV6} : int{IPPROTO_ICMP}; // int{}: glibc declares the two in different enums
        for (int type : {SOCK_RAW, SOCK_DGRAM}) {
            if (int s = ::socket (v6 ? AF_INET6 : AF_INET, type, protocol); s >= 0) {
                ::close (s);
                return true;
            }
        }
        return false;
#else
        return true;
#endif
    }

    // A Pinger for address - or nullopt, with a warning, where this process may not ping (@see OSLetsUsPing_)
    optional<Ping::Pinger> MakePinger_ (const InternetAddress& address, const Ping::Options& options = {})
    {
        try {
            return make_optional<Ping::Pinger> (address, options);
        }
        catch (...) {
            if (OSLetsUsPing_ (address)) {
                ADD_FAILURE () << "cannot ping {}, though the OS lets this process: {}"_f(address, current_exception ()).AsNarrowSDKString ();
            }
            else {
                Stroika::Frameworks::Test::WarnTestIssue ("cannot ping {} here (no rights to): {}"_f(address, current_exception ()));
            }
            return nullopt;
        }
    }

    // why pinging address with options got no answer, trying up to tries times (a ping can be lost) - nullptr if one was answered
    exception_ptr PingFailure_ (const InternetAddress& address, const Ping::Options& options, unsigned int tries = 3)
    {
        exception_ptr failure;
        for (unsigned int i = 0; i < tries; ++i) {
            try {
                Ping::Pinger::ResultType r = Ping::Pinger{address, options}.RunOnce ();
                DbgTrace ("ping {} with {}: {}"_f, address, options, r);
                return nullptr;
            }
            catch (...) {
                failure = current_exception ();
            }
        }
        DbgTrace ("ping {} with {} failed: {}"_f, address, options, failure);
        return failure;
    }

    // this host's loopback interface - the one holding 127.0.0.1 - if listed
    optional<Interface> LoopbackInterface_ ()
    {
        return SystemInterfacesMgr{}.GetAll ().First ([] (const Interface& i) {
            return i.fType == Interface::Type::eLoopback and i.fIndex and i.fBindings.fAddresses.Contains (V4::kLocalhost);
        });
    }
}

GTEST_TEST (Frameworks_NetworkMonitor, PingLoopback_)
{
    Debug::TraceContextBumper ctx{"PingLoopback_"};
    // the loopback address answers a ping - unless the network stack is set to ignore pings, a firewall drops them, or (IPv6) it
    // has no IPv6: so no answer only warns
    for (const InternetAddress& a : {IO::Network::V4::kLocalhost, IO::Network::V6::kLocalhost}) {
        if (optional<Ping::Pinger> pinger = MakePinger_ (a)) {
            try {
                Ping::Pinger::ResultType r = pinger->RunOnce ();
                DbgTrace ("ping {}: {}"_f, a, r);
            }
            catch (...) {
                Stroika::Frameworks::Test::WarnTestIssue ("ping {} got no answer: {}"_f(a, current_exception ()));
            }
        }
    }
}

GTEST_TEST (Frameworks_NetworkMonitor, PingTTLExpired_)
{
    Debug::TraceContextBumper ctx{"PingTTLExpired_"};
    // A ping whose TTL runs out before its target gets a time exceeded message from the router where it ran out - so with TTL
    // 1, from the first router on the way (#1335: on Windows, none came, the firewall dropping it). No network, or a first router
    // sending none, only warns.
    optional<Ping::Pinger> pinger = MakePinger_ (kFarAddress_, Ping::Options{.fTimeout = 2.0s});
    if (not pinger) {
        GTEST_SKIP () << "cannot ping here";
    }
    try {
        Ping::Pinger::ResultType r = pinger->RunOnce (1);
        Stroika::Frameworks::Test::WarnTestIssue ("a TTL 1 ping of {} got an echo reply ({}): it is no hop away"_f(kFarAddress_, r));
    }
    catch (const ICMP::TTLExpiredException& e) {
        DbgTrace ("ping {} with TTL 1: time exceeded from {}"_f, kFarAddress_, e.GetUnreachedIP ());
        EXPECT_NE (e.GetUnreachedIP (), kFarAddress_);
        EXPECT_TRUE (e.GetUnreachedIP ().GetAddressFamily () == InternetAddress::AddressFamily::V4);
    }
    catch (...) {
        Stroika::Frameworks::Test::WarnTestIssue ("a TTL 1 ping of {} got no time exceeded message (no network, or a first router sending none): {}"_f(
            kFarAddress_, current_exception ()));
    }
}

GTEST_TEST (Frameworks_NetworkMonitor, Traceroute_)
{
    Debug::TraceContextBumper ctx{"Traceroute_"};
    // Traceroute names the routers on the way - each that answers. No network, or none answering, only warns.
    if (not MakePinger_ (kFarAddress_)) {
        GTEST_SKIP () << "cannot ping here";
    }
    constexpr unsigned int kMaxHops = 5;
    Containers::Sequence<Traceroute::Hop> hops = Traceroute::Run (kFarAddress_, Traceroute::Options{.fMaxHops = kMaxHops, .fTimeout = 1.0s});
    DbgTrace ("traceroute {}: {}"_f, kFarAddress_, hops);
    EXPECT_GE (hops.size (), 1u);
    EXPECT_LE (hops.size (), kMaxHops);
    if (not hops.Any ([] (const Traceroute::Hop& h) { return not h.fAddress.empty () and h.fAddress != kFarAddress_; })) {
        Stroika::Frameworks::Test::WarnTestIssue ("traceroute {} found no router (no network, or none answering): {}"_f(kFarAddress_, hops));
    }
}

GTEST_TEST (Frameworks_NetworkMonitor, PingThroughLoopback_)
{
    Debug::TraceContextBumper ctx{"PingThroughLoopback_"};
    // 127.0.0.1 through the loopback interface - named by its index, by the address 127.0.0.1, or both - answers wherever a ping
    // of it with no interface chosen does (#1337)
    if (not MakePinger_ (V4::kLocalhost)) {
        GTEST_SKIP () << "cannot ping here";
    }
    if (exception_ptr e = PingFailure_ (V4::kLocalhost, {})) {
        Stroika::Frameworks::Test::WarnTestIssue ("ping {} got no answer: {}"_f(V4::kLocalhost, e));
        GTEST_SKIP () << "no answer from 127.0.0.1";
    }
    optional<Interface> loopback = LoopbackInterface_ ();
    if (not loopback) {
        Stroika::Frameworks::Test::WarnTestIssue ("no loopback interface listed, holding 127.0.0.1");
        GTEST_SKIP () << "no loopback interface listed";
    }
    for (const Ping::Options& o : {Ping::Options{.fInterfaceIndex = *loopback->fIndex}, Ping::Options{.fSourceAddress = V4::kLocalhost},
                                   Ping::Options{.fInterfaceIndex = *loopback->fIndex, .fSourceAddress = V4::kLocalhost}}) {
        if (exception_ptr e = PingFailure_ (V4::kLocalhost, o)) {
            ADD_FAILURE () << "ping {} with {} got no answer: {}"_f(V4::kLocalhost, o, e).AsNarrowSDKString ();
        }
    }
}

GTEST_TEST (Frameworks_NetworkMonitor, PingThroughMissingInterface_)
{
    Debug::TraceContextBumper ctx{"PingThroughMissingInterface_"};
    // A Pinger through an interface there is not - an index none has, an address not this host's, or one not of the interface
    // named - fails as it is made, saying why (#1337)
    if (not MakePinger_ (V4::kLocalhost)) {
        GTEST_SKIP () << "cannot ping here";
    }
    auto makeFailure = [] (const Ping::Options& o) -> exception_ptr {
        try {
            Ping::Pinger pinger{V4::kLocalhost, o};
            return nullptr;
        }
        catch (...) {
            DbgTrace ("Pinger with {}: {}"_f, o, current_exception ());
            return current_exception ();
        }
    };
    static constexpr InterfaceIndex kUnusedIndex_{999'999'999};
    EXPECT_FALSE (SystemInterfacesMgr{}.GetAll ().Any ([] (const Interface& i) { return i.fIndex == kUnusedIndex_; }));
    exception_ptr e = makeFailure (Ping::Options{.fInterfaceIndex = kUnusedIndex_});
    EXPECT_TRUE (Execution::IsA (e, errc::no_such_device)) << "{}"_f(e).AsNarrowSDKString ();
    const InternetAddress kNoHostsAddress_{"192.0.2.1"sv}; // in TEST-NET-1 (RFC 5737), for documentation only
    e = makeFailure (Ping::Options{.fSourceAddress = kNoHostsAddress_});
    EXPECT_TRUE (Execution::IsA (e, errc::address_not_available)) << "{}"_f(e).AsNarrowSDKString ();
    // an address of this host's, but not of the loopback interface
    optional<Interface>       loopback   = LoopbackInterface_ ();
    optional<InternetAddress> lanAddress = GetLocalAddressToReach (SocketAddress{kFarAddress_});
    if (loopback and lanAddress and not loopback->fBindings.fAddresses.Contains (*lanAddress)) {
        e = makeFailure (Ping::Options{.fInterfaceIndex = *loopback->fIndex, .fSourceAddress = *lanAddress});
        EXPECT_TRUE (Execution::IsA (e, errc::address_not_available)) << "{}"_f(e).AsNarrowSDKString ();
    }
}

GTEST_TEST (Frameworks_NetworkMonitor, PingThroughEachInterface_)
{
    Debug::TraceContextBumper ctx{"PingThroughEachInterface_"};
    // 8.8.8.8 through each interface with an IPv4 address and a route out (a gateway) - named by its index, and by that address
    // - answers: so a host with two links to one network (wired and Wi-Fi) can measure each (#1337). Through the interface
    // the OS routes 8.8.8.8 by, it answers wherever a ping with no interface chosen does; through another, whose gateway may
    // lead elsewhere (a VPN's), no answer only warns. No network, or no answer at all, only warns.
    if (not MakePinger_ (kFarAddress_)) {
        GTEST_SKIP () << "cannot ping here";
    }
    const Ping::Options kOptions_{.fTimeout = 2.0s};
    if (exception_ptr e = PingFailure_ (kFarAddress_, kOptions_)) {
        Stroika::Frameworks::Test::WarnTestIssue ("ping {} got no answer (no network?): {}"_f(kFarAddress_, e));
        GTEST_SKIP () << "no answer from 8.8.8.8";
    }
    optional<InternetAddress> routedFrom = GetLocalAddressToReach (SocketAddress{kFarAddress_});
    auto                      isV4 = [] (const InternetAddress& a) { return a.GetAddressFamily () == InternetAddress::AddressFamily::V4; };
    unsigned int              linksOut = 0;
    for (const Interface& i : SystemInterfacesMgr{}.GetAll ()) {
        if (i.fType == Interface::Type::eLoopback or not i.fIndex or not i.fGateways or not i.fGateways->Any (isV4) or
            (i.fStatus and not i.fStatus->Contains (Interface::Status::eRunning))) {
            continue;
        }
        bool                      routedHere = routedFrom and i.fBindings.fAddresses.Contains (*routedFrom);
        optional<InternetAddress> address    = routedHere ? routedFrom : i.fBindings.fAddresses.First (isV4);
        if (not address) {
            continue;
        }
        ++linksOut;
        Ping::Options byIndex    = kOptions_;
        byIndex.fInterfaceIndex  = *i.fIndex;
        Ping::Options byAddress  = kOptions_;
        byAddress.fSourceAddress = *address;
        for (const Ping::Options& o : {byIndex, byAddress}) {
            if (exception_ptr e = PingFailure_ (kFarAddress_, o)) {
                String problem = "ping {} through {} ({}) with {} got no answer: {}"_f(kFarAddress_, i.fFriendlyName, *i.fIndex, o, e);
                if (routedHere) {
                    ADD_FAILURE () << problem.AsNarrowSDKString ();
                }
                else {
                    Stroika::Frameworks::Test::WarnTestIssue (problem);
                }
            }
        }
    }
    if (linksOut < 2) {
        Stroika::Frameworks::Test::WarnTestIssue ("{} interface(s) with an IPv4 route out: no two links to measure side by side"_f(linksOut));
    }
    // Through the loopback interface - by its index, or from 127.0.0.1 - 8.8.8.8 is out of reach: no answer shows the interface
    // chosen is the one used
    if (optional<Interface> loopback = LoopbackInterface_ ()) {
        Ping::Options byIndex    = kOptions_;
        byIndex.fTimeout         = 1.0s;
        byIndex.fInterfaceIndex  = *loopback->fIndex;
        Ping::Options byAddress  = kOptions_;
        byAddress.fTimeout       = 1.0s;
        byAddress.fSourceAddress = V4::kLocalhost;
        for (const Ping::Options& o : {byIndex, byAddress}) {
            exception_ptr e = PingFailure_ (kFarAddress_, o, 1);
            EXPECT_TRUE (e != nullptr) << "ping {} with {} got an answer, through the loopback interface"_f(kFarAddress_, o).AsNarrowSDKString ();
            DbgTrace ("ping {} with {}: {}"_f, kFarAddress_, o, e);
        }
    }
}
#endif

int main (int argc, const char* argv[])
{
    Test::Setup (argc, argv);
#if qStroika_HasComponent_googletest
    return RUN_ALL_TESTS ();
#else
    cerr << "[  SKIPPED ] every test - Stroika regression tests require building with google test feature" << endl;
#endif
}
