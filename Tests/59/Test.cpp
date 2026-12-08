/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
//  TEST    Frameworks::NetworkMonitor
#include "Stroika/Frameworks/StroikaPreComp.h"

#include <iostream>

#include "Stroika/Foundation/Characters/ToString.h"
#include "Stroika/Foundation/Debug/Trace.h"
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

    // A Pinger for address - or nullopt, with a warning, where this process may not ping (POSIX: a raw socket needs CAP_NET_RAW,
    // or root)
    optional<Ping::Pinger> MakePinger_ (const InternetAddress& address, const Ping::Options& options = {})
    {
        try {
            return make_optional<Ping::Pinger> (address, options);
        }
        catch (...) {
            Stroika::Frameworks::Test::WarnTestIssue ("cannot ping {} here (no rights to?): {}"_f(address, current_exception ()));
            return nullopt;
        }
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
