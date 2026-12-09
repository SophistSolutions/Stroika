/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#include "Stroika/Frameworks/StroikaPreComp.h"

#include <random>

#include "Stroika/Foundation/Characters/StringBuilder.h"
#include "Stroika/Foundation/Characters/ToString.h"
#include "Stroika/Foundation/Containers/Collection.h"
#include "Stroika/Foundation/Debug/Trace.h"
#include "Stroika/Foundation/Execution/Sleep.h"
#include "Stroika/Foundation/IO/Network/Listener.h"
#include "Stroika/Foundation/IO/Network/Socket.h"

#include "Stroika/Frameworks/NetworkMonitor/Ping.h"

#include "Traceroute.h"

using namespace Stroika::Foundation;
using namespace Stroika::Foundation::Characters;
using namespace Stroika::Foundation::Containers;
using namespace Stroika::Foundation::Debug;
using namespace Stroika::Foundation::Execution;
using namespace Stroika::Foundation::Memory;
using namespace Stroika::Foundation::IO;
using namespace Stroika::Foundation::IO::Network;
using namespace Stroika::Foundation::IO::Network::InternetProtocol;
using namespace Stroika::Foundation::Traversal;

using namespace Stroika::Frameworks;
using namespace Stroika::Frameworks::NetworkMonitor;
using namespace Stroika::Frameworks::NetworkMonitor::Traceroute;

// Set to 1 to turn on aggressive noisy DbgTrace in this module
#define USE_NOISY_TRACE_IN_THIS_MODULE_ 0

/*
 ********************************************************************************
 ************ NetworkMonitor::Traceroute::Options::SampleInfo *******************
 ********************************************************************************
 */

Characters::String Traceroute::Options::SampleInfo::ToString () const
{
    StringBuilder sb;
    sb << "{"sv;
    sb << "interval: "sv << fInterval;
    sb << ", count: "sv << fSampleCount;
    sb << "}"sv;
    return sb;
}

/*
 ********************************************************************************
 ***************** NetworkMonitor::Traceroute::Options **************************
 ********************************************************************************
 */

String Traceroute::Options::ToString () const
{
    StringBuilder sb;
    sb << "{"sv;
    sb << "maxHops: "sv << fMaxHops;
    sb << ", timeout: "sv << fTimeout;
    sb << ", packetPayloadSize: "sv << fPacketPayloadSize;
    if (fInterfaceIndex != Interface::kAnyIndex) {
        sb << ", interfaceIndex: "sv << fInterfaceIndex;
    }
    if (fSourceAddress) {
        sb << ", sourceAddress: "sv << *fSourceAddress;
    }
    if (fSampleInfo) {
        sb << ", sample: "sv << *fSampleInfo;
    }
    sb << "}"sv;
    return sb;
}

/*
 ********************************************************************************
 ******************** NetworkMonitor::Traceroute::Hop ***************************
 ********************************************************************************
 */

String Hop::ToString () const
{
    StringBuilder sb;
    sb << "{"sv;
    sb << "time: "sv << fTime;
    sb << ", address: "sv << fAddress;
    sb << "}"sv;
    return sb;
}

/*
 ********************************************************************************
 *********************** NetworkMonitor::Traceroute *****************************
 ********************************************************************************
 */

Sequence<Hop> NetworkMonitor::Traceroute::Run (const InternetAddress& addr, const Options& options)
{
    Sequence<Hop> results;
    Run (addr, [&results] (const Hop& h) { results += h; }, options);
    return results;
}

void NetworkMonitor::Traceroute::Run (const InternetAddress& addr, function<void (Hop)> perHopCallback, const Options& options)
{
    Debug::TraceContextBumper ctx{"Frameworks::NetworkMonitor::Traceroute::Run", "addr={}, options={}"_f, addr, options};
    unsigned int              maxTTL = options.fMaxHops;

    Ping::Options pingOptions{};
    pingOptions.fTimeout           = options.fTimeout;
    pingOptions.fPacketPayloadSize = options.fPacketPayloadSize;
    pingOptions.fInterfaceIndex    = options.fInterfaceIndex;
    pingOptions.fSourceAddress     = options.fSourceAddress;
    Ping::Pinger pinger{addr, pingOptions};

    for (unsigned int ttl = 1; ttl <= maxTTL; ++ttl) {
#if 0
        if (options.fSampleInfo) {
            pingOptions.fSampleInfo = Ping::Options::SampleInfo{options.fSampleInfo->fInterval, options.fSampleInfo->fSampleCount};
        }
#endif
        Time::TimePointSeconds startOfPingRequest = Time::GetTickCount ();
        try {
            Ping::Pinger::ResultType r = pinger.RunOnce (ttl);
            perHopCallback (Hop{r.fPingTime, addr});
            break;
        }
        catch (const ICMP::TTLExpiredException& ttlExpiredException) {
            if constexpr (USE_NOISY_TRACE_IN_THIS_MODULE_) {
                DbgTrace ("exception {} - ipaddr = {}"_f, ttlExpiredException, ttlExpiredException.GetUnreachedIP ());
            }
            // totally normal - this is how we find out the hops
            perHopCallback (Hop{Duration{Time::GetTickCount () - startOfPingRequest}, ttlExpiredException.GetUnreachedIP ()});
        }
        catch (const ICMP::DestinationUnreachableException& destinationUnreachableException) {
            if constexpr (USE_NOISY_TRACE_IN_THIS_MODULE_) {
                DbgTrace ("exception {} - ipaddr = {}"_f, destinationUnreachableException, destinationUnreachableException.GetUnreachedIP ());
            }
            // Not sure how normal this is? @todo - research - maybe abandon ping when this happens... -- LGP 2017-03-27
            perHopCallback (Hop{Duration{Time::GetTickCount () - startOfPingRequest}, destinationUnreachableException.GetUnreachedIP ()});
        }
        catch (...) {
            if constexpr (USE_NOISY_TRACE_IN_THIS_MODULE_) {
                DbgTrace ("exception {}"_f, current_exception ());
            }
            perHopCallback (Hop{});
        }
    }
}