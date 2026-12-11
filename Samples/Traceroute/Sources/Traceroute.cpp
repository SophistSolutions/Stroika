/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#include "Stroika/Frameworks/StroikaPreComp.h"

#include <iostream>

#include "Stroika/Foundation/Characters/ToString.h"
#include "Stroika/Foundation/Containers/Collection.h"
#include "Stroika/Foundation/Debug/Visualizations.h"
#include "Stroika/Foundation/Execution/CommandLine.h"
#include "Stroika/Foundation/IO/Network/DNS.h"
#include "Stroika/Foundation/IO/Network/InterfaceIndex.h"

#include "Stroika/Frameworks/NetworkMonitor/Ping.h"
#include "Stroika/Frameworks/NetworkMonitor/Traceroute.h"

using namespace std;

using namespace Stroika::Foundation;
using namespace Stroika::Foundation::Characters;
using namespace Stroika::Foundation::IO::Network;
using namespace Stroika::Foundation::IO::Network::InternetProtocol;
using namespace Stroika::Foundation::Time;
using namespace Stroika::Frameworks;
using namespace Stroika::Frameworks::NetworkMonitor;

using Containers::Collection;
using Containers::Sequence;

int main (int argc, const char* argv[])
{
    try {
        Execution::CommandLine    cmdLine{argc, argv};
        Debug::TraceContextBumper ctx{"main", "argv={}"_f, cmdLine};
        String                    targetAddress;
        enum class MajorOp {
            ePing,
            eTraceroute,
        };
        MajorOp                              majorOp = MajorOp::eTraceroute;
        unsigned int                         maxHops{};                   // from --maxHops
        unsigned int                         sampleCount{};               // from --sampleCount
        static const Duration                kInterSampleTime_{"PT0.1S"}; // a tenth of a second
        size_t                               packetSize{};                // from --packetSize
        optional<InterfaceIndex>             interfaceIndex;              // from --interfaceIndex
        optional<InternetAddress>            sourceAddress;               // from --sourceAddress
        const Execution::CommandLine::Option kPingO_{.fLongName = "ping"sv, .fHelpOptionText = "Ping the target address"sv};
        const Execution::CommandLine::Option kTraceRtO_{.fLongName = "traceroute"sv, .fHelpOptionText = "Trace the route to the target address"sv};
        const Execution::CommandLine::Option kPacketSizeO_{
            .fLongName         = "packetSize"sv,
            .fSupportsArgument = true,
            // historically, the app ping has measured this including ICMP packet header, but not ip packet header size
            .fDefaultArgument = "{}"_f(Ping::Options::kDefaultPayloadSize + sizeof (ICMP::V4::PacketHeader)),
            .fHelpArgName     = "N",
            .fHelpOptionText  = "Number of bytes to send in each test packet"sv};
        const Execution::CommandLine::Option kMaxHopsO_{.fLongName         = "maxHops"sv,
                                                        .fSupportsArgument = true,
                                                        .fDefaultArgument  = "{}"_f(Ping::Options::kDefaultMaxHops),
                                                        .fHelpArgName      = "N",
                                                        .fHelpOptionText   = "Max number of hops to get to the target address"sv};
        const Execution::CommandLine::Option kSampleCntO_{
            .fLongName         = "sampleCount"sv,
            .fSupportsArgument = true,
            .fDefaultArgument  = "3"sv,
            .fHelpArgName      = "N"sv,
            .fHelpOptionText   = "If sampleCount is 1, exception details shown, otherwise just summary of number of exceptions"sv};
        const Execution::CommandLine::Option kInterfaceIndexO_{
            .fLongName         = "interfaceIndex"sv,
            .fSupportsArgument = true,
            .fHelpArgName      = "N"sv,
            .fHelpOptionText = "Send through the network interface with this index (as ip link, ifconfig -v or Get-NetIPInterface show it)"sv};
        const Execution::CommandLine::Option kSourceAddressO_{.fLongName         = "sourceAddress"sv,
                                                              .fSupportsArgument = true,
                                                              .fHelpArgName      = "address"sv,
                                                              .fHelpOptionText = "Send from this address of this host's - so through the interface holding it"sv};
        const Execution::CommandLine::Option kTargetAddress_{.fSupportsArgument = true, .fRequired = true, .fHelpArgName = "target-address"sv};

        using namespace Execution::StandardCommandLineOptions;

        const initializer_list<Execution::CommandLine::Option> kAllOptions_{
            kHelp, kPingO_, kTraceRtO_, kPacketSizeO_, kMaxHopsO_, kSampleCntO_, kInterfaceIndexO_, kSourceAddressO_, kTargetAddress_};

        auto usage = [&] (const optional<String>& extraArg = {}) {
            if (extraArg) {
                cerr << *extraArg << endl;
            }
            cerr << cmdLine.GenerateUsage (kAllOptions_);
        };

        try {
            Execution::CommandLine::OptionValues args = cmdLine.ApplyOptions (kAllOptions_);
            if (args.Has (kHelp)) {
                usage ();
                return EXIT_SUCCESS;
            }
            if (args.Has (kPingO_)) {
                majorOp = MajorOp::ePing;
            }
            if (args.Has (kTraceRtO_)) {
                majorOp = MajorOp::eTraceroute;
            }
            packetSize  = args.GetArgumentValue<size_t> (kPacketSizeO_);
            maxHops     = args.GetArgumentValue<unsigned int> (kMaxHopsO_);
            sampleCount = args.GetArgumentValue<unsigned int> (kSampleCntO_);
            if (optional<unsigned int> n = args.GetArgument<unsigned int> (kInterfaceIndexO_)) {
                interfaceIndex = InterfaceIndex{*n}; // made explicitly: no number converts to one by accident
            }
            if (optional<String> a = args.GetArgument (kSourceAddressO_)) {
                sourceAddress = InternetAddress{*a};
            }
            targetAddress = args.GetArgumentValue (kTargetAddress_); // fRequired, and no kHelp
        }
        catch (const Execution::InvalidCommandLineArgument& e) {
            usage (Characters::ToString (e));
            return EXIT_FAILURE;
        }

        Collection<InternetAddress> addrList = IO::Network::DNS::sThe.GetHostAddresses (targetAddress);
        if (addrList.empty ()) {
            Execution::Throw (Execution::Exception{"whoops no addrs"sv});
        }
        // one of the source address's family, where one is given
        auto ofSourceFamily = [&] (const InternetAddress& a) {
            return not sourceAddress or a.GetAddressFamily () == sourceAddress->GetAddressFamily ();
        };
        InternetAddress addr = addrList.First (ofSourceFamily).value_or (addrList.Nth (0));

        switch (majorOp) {
            case MajorOp::ePing: {
                Ping::Options options{};
                options.fPacketPayloadSize = Ping::Options::kAllowedICMPPayloadSizeRange.Clamp (packetSize - sizeof (ICMP::V4::PacketHeader));
                options.fMaxHops        = maxHops;
                options.fInterfaceIndex = interfaceIndex;
                options.fSourceAddress  = sourceAddress;
                //   options.fSampleInfo                   = Ping::Options::SampleInfo{kInterSampleTime_, sampleCount};
                NetworkMonitor::Ping::SampleResults t =
                    NetworkMonitor::Ping::Sample (addr, Ping::SampleOptions{kInterSampleTime_, sampleCount}, options);
                cout << "Ping to " << addr.ToString () << ": " << Characters::ToString (t) << endl;
            } break;
            case MajorOp::eTraceroute: {
                Traceroute::Options options{};
                options.fPacketPayloadSize = Traceroute::Options::kAllowedICMPPayloadSizeRange.Clamp (packetSize - sizeof (ICMP::V4::PacketHeader));
                options.fMaxHops        = maxHops;
                options.fInterfaceIndex = interfaceIndex;
                options.fSourceAddress  = sourceAddress;

                cout << "Tracing Route to " << targetAddress << " [" << Characters::ToString (addr) << "] over a maximum of " << maxHops
                     << " hops." << endl;
                cout << endl;

                // quickie - weak attempt at formatting the output
                cout << "Hop\tTime\t\tAddress" << endl;
                unsigned int hopIdx{1};
                auto         perHopCallback = [&] (Traceroute::Hop h) {
                    String hopName = [=] () -> String {
                        if (h.fAddress.empty ()) {
                            return "*"sv;
                        }
                        String addrStr = h.fAddress.As<String> ();
                        if (auto rdnsName = DNS::sThe.ReverseLookupQuietly (h.fAddress)) {
                            return *rdnsName + " ["_k + addrStr + "]"_k;
                        }
                        else {
                            return addrStr;
                        }
                    }();
                    String timeStr = h.fTime ? h.fTime->Format () : "timeout\t"_k;
                    cout << hopIdx++ << "\t" << timeStr << "\t" << hopName << endl;
                };
                // can call without callback, and just get all the hops in a list, which is simpler. But using the callback allows you to see
                // per hop progress as its accumulated, which is more typical for traceroute UI
                Traceroute::Run (addr, perHopCallback, options);
            } break;
        }
        return EXIT_SUCCESS;
    }
    catch (...) {
        IgnoreExceptionsForCall (cerr << endl << "EXCEPTION: {}"_f(current_exception ()) << endl);
        return EXIT_FAILURE;
    }
}
