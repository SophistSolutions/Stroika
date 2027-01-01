/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#include "Stroika/Foundation/StroikaPreComp.h"

#include <cmath>
#include <cstddef>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <random>

#if qStroika_Platform_POSIX
#include <arpa/inet.h>
#include <ifaddrs.h>
#include <net/if.h> // before <linux/...>, so <linux/if.h> defers to it: a second struct ifreq (vs LinkMonitor.cpp's) violates ODR (-Wodr)
#include <net/if_arp.h>
#include <netdb.h>
#include <netinet/in.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <unistd.h>
#if qStroika_Platform_Linux
#include <linux/ethtool.h>
#include <linux/genetlink.h>
#include <linux/if_vlan.h>
#include <linux/netlink.h>
#include <linux/nl80211.h>
#include <linux/sockios.h>
#ifndef ARPHRD_IP6GRE
// the kernel's <linux/if_arp.h> defines it; glibc's <net/if_arp.h> (as of glibc 2.43), which clashes with that, does not
#define ARPHRD_IP6GRE 823
#endif
#elif qStroika_Platform_MacOS
#include <CoreFoundation/CoreFoundation.h>
#include <IOKit/IOKitLib.h>
#include <dlfcn.h>
#include <net/if_dl.h>
#include <net/if_mib.h>
#include <net/if_types.h>
#include <net/route.h>
#include <objc/NSObjCRuntime.h>
#include <objc/message.h>
#include <objc/runtime.h>
#include <sys/sockio.h>
#include <sys/sysctl.h>
#endif
#elif qStroika_Platform_Windows
#include <WinSock2.h>

#include <Windot11.h> // for DOT11_SSID struct
#include <wlanapi.h>

#include <Iphlpapi.h>
#include <WS2tcpip.h>
#include <netioapi.h>
#endif

#include "Stroika/Foundation/Characters/CString/Utilities.h"
#include "Stroika/Foundation/Characters/Format.h"
#include "Stroika/Foundation/Characters/StringBuilder.h"
#include "Stroika/Foundation/Characters/ToString.h"
#include "Stroika/Foundation/Containers/Collection.h"
#include "Stroika/Foundation/Containers/KeyedCollection.h"
#include "Stroika/Foundation/Containers/Mapping.h"
#include "Stroika/Foundation/DataExchange/Variant/CharacterDelimitedLines/Reader.h"
#include "Stroika/Foundation/Debug/Sanitizer.h"
#include "Stroika/Foundation/Execution/Exceptions.h"
#include "Stroika/Foundation/Execution/Finally.h"
#if qStroika_Platform_Windows
#include "Stroika/Foundation/../Foundation/Execution/Platform/Windows/Exception.h"
#endif
#include "Stroika/Foundation/Execution/Synchronized.h"
#include "Stroika/Foundation/Execution/Thread.h"
#include "Stroika/Foundation/IO/FileSystem/FileInputStream.h"
#include "Stroika/Foundation/Memory/Optional.h"

#include "Stroika/Foundation/IO/Network/ConnectionlessSocket.h"
#include "Stroika/Foundation/IO/Network/Socket.h"

#include "Interface.h"

using std::byte;

using namespace Stroika::Foundation;
using namespace Stroika::Foundation::Characters;
using namespace Stroika::Foundation::Containers;
using namespace Stroika::Foundation::Execution;
using namespace Stroika::Foundation::Memory;
using namespace Stroika::Foundation::IO;
using namespace Stroika::Foundation::IO::FileSystem;
using namespace Stroika::Foundation::IO::Network;

// Set to 1 to turn on aggressive noisy DbgTrace in this module
#define USE_NOISY_TRACE_IN_THIS_MODULE_ 0

#if defined(_MSC_VER)
// support use of Iphlpapi - but better to reference here than in lib entry of project file cuz
// easier to see/modularize (and only pulled in if this module is referenced)
#pragma comment(lib, "Iphlpapi.lib")
#endif

namespace {
    // Windows uses '-' as separator, and linux ':'. Pick arbitrarily (more linux machines
    // than windows, or soon will be)
    auto PrintMacAddr_ (const uint8_t* macaddrBytes, [[maybe_unused]] const uint8_t* macaddrBytesEnd) -> String
    {
        Require (macaddrBytesEnd - macaddrBytes == 6);
        Stroika_ATTRIBUTE_INDETERMINATE char buf[100];
        (void)snprintf (buf, sizeof (buf), "%02x:%02x:%02x:%02x:%02x:%02x", macaddrBytes[0], macaddrBytes[1], macaddrBytes[2],
                        macaddrBytes[3], macaddrBytes[4], macaddrBytes[5]);
        Assert (::strlen (buf) < std::size (buf)); // else we must patch in '\0' but I think snprintf always works here
        return String{buf};
    };

#if qStroika_Platform_Linux or qStroika_Platform_MacOS or qStroika_Platform_Windows
    // a Wi-Fi interface's WirelessInfo, with the link rates the OS reports with it - which go in its Interface
    struct WirelessInfoPlus_ : Interface::WirelessInfo {
        optional<uint64_t> fTransmitSpeedBaud;
        optional<uint64_t> fReceiveLinkSpeedBaud;
    };

    /*
     *  Runs query, which asks the OS for some of an interface's optional details (what: the API it calls, for the trace), and
     *  returns whether it succeeded. A failure goes to options.fOnDetailFailure, with interfaceID - nullopt where it concerns every
     *  interface - or, without one, is traced. A thread abort is thrown on, as is anything fOnDetailFailure throws.
     */
    template <invocable QUERY>
    bool QueryDetails_ (const SystemInterfacesMgr::Options& options, const optional<Interface::SystemIDType>& interfaceID, const char* what, QUERY&& query)
    {
        try {
            forward<QUERY> (query) ();
            return true;
        }
        catch (const Execution::Thread::AbortException&) {
            Execution::ReThrow ();
        }
        catch (...) {
            if (options.fOnDetailFailure) {
                options.fOnDetailFailure (interfaceID, current_exception ());
            }
            else {
                DbgTrace ("{} failed - details left out of {}: {}"_f, what, interfaceID ? *interfaceID : "every interface"_k, current_exception ());
            }
            return false;
        }
    }
#endif

#if qStroika_Platform_Linux or qStroika_Platform_Windows
    // An SSID is up to 32 bytes in no declared encoding (IEEE 802.11): nearly always UTF-8 today; otherwise each byte as Latin-1,
    // so none is lost
    String SSIDToString_ (span<const char> ssid)
    {
        try {
            return String::FromUTF8 (ssid);
        }
        catch (...) {
            return String::FromLatin1 (ssid);
        }
    }
#endif

#if qStroika_Platform_Linux or qStroika_Platform_MacOS
    // WirelessInfo::fSignalQuality as Windows gives it, from a signal strength in dBm: linear from -100 dBm (0) to -50 dBm (100)
    constexpr double SignalQuality_ (double dBm)
    {
        return clamp ((dBm + 100) * 2, 0.0, 100.0);
    }
#endif
}

/*
 ********************************************************************************
 ********************** Interface::WirelessInfo *********************************
 ********************************************************************************
 */

String Interface::WirelessInfo::ToString () const
{
    StringBuilder sb;
    sb << "{"sv;
    sb << "SSID: "sv << fSSID;
    sb << ", state: "sv << fState;
    sb << ", connectionMode: "sv << fConnectionMode;
    sb << ", profileName: "sv << fProfileName;
    sb << ", BSSType: "sv << fBSSType;
    sb << ", MACAddress: "sv << fMACAddress;
    sb << ", physicalConnectionType: "sv << fPhysicalConnectionType;
    sb << ", signalQuality: "sv << fSignalQuality;
    sb << ", signalStrength: "sv << fSignalStrength;
    sb << ", securityEnabled: "sv << fSecurityEnabled;
    sb << ", 8021XEnabled: "sv << f8021XEnabled;
    sb << ", authAlgorithm: "sv << fAuthAlgorithm;
    sb << ", cipher: "sv << fCipher;
    sb << "}"sv;
    return sb;
}

/*
 ********************************************************************************
 ****************************** Interface::VLANInfo *****************************
 ********************************************************************************
 */

String Interface::VLANInfo::ToString () const
{
    StringBuilder sb;
    sb << "{"sv;
    sb << "ID: "sv << fID;
    if (fParentInterfaceID) {
        sb << ", parentInterfaceID: "sv << *fParentInterfaceID;
    }
    sb << "}"sv;
    return sb;
}

/*
 ********************************************************************************
 ******************************* Interface::Bindings ****************************
 ********************************************************************************
 */

String Interface::Bindings::ToString () const
{
    StringBuilder sb;
    sb << "{"sv;
    sb << "boundAddressRanges: "sv << fAddressRanges;
    sb << ", boundAddresses: "sv << fAddresses;
    sb << "}"sv;
    return sb;
}
/*
 ********************************************************************************
 *********************************** Interface **********************************
 ********************************************************************************
 */

String Interface::ToString () const
{
    StringBuilder sb;
    sb << "{"sv;
    sb << "interfaceID: "sv << fInterfaceID;
#if qStroika_Platform_POSIX
    sb << ", interfaceName: "sv << GetInterfaceName ();
#endif
    sb << ", friendlyName: "sv << fFriendlyName;
    if (fDescription) {
        sb << ", description: "sv << *fDescription;
    }
    if (fNetworkGUID) {
        sb << ", networkGUID: "sv << *fNetworkGUID;
    }
    if (fType) {
        sb << ", type: "sv << *fType;
    }
    if (fHostInternal) {
        sb << ", hostInternal: "sv << *fHostInternal;
    }
    if (fIndex) {
        sb << ", index: "sv << *fIndex;
    }
    if (fHardwareAddress) {
        sb << ", hardwareAddress: "sv << *fHardwareAddress;
    }
    if (fTransmitSpeedBaud) {
        sb << ", transmitSpeedBaud: "sv << *fTransmitSpeedBaud;
    }
    if (fReceiveLinkSpeedBaud) {
        sb << ", receiveLinkSpeedBaud: "sv << *fReceiveLinkSpeedBaud;
    }
    if (fWirelessInfo) {
        sb << ", wirelessInfo: "sv << fWirelessInfo;
    }
    if (fVLANInfo) {
        sb << ", VLANInfo: "sv << *fVLANInfo;
    }
    sb << ", bindings: "sv << fBindings;

    sb << ", gateways: "sv << fGateways;
    sb << ", DNSServers: "sv << fDNSServers;
    if (fStatus) {
        sb << ", status: "sv << *fStatus;
    }
    sb << "}"sv;
    return sb;
}

/*
 ********************************************************************************
 ************************** Network::GetInterfaces ******************************
 ********************************************************************************
 */

#if qStroika_Platform_POSIX
namespace {

    // a getifaddrs () address, if it is an IPv4 or IPv6 one - copied into the right sockaddr type, so an IPv6 address is read whole
    optional<InternetAddress> GetInternetAddress_ (const sockaddr* sa)
    {
        if (sa != nullptr and sa->sa_family == AF_INET) {
            sockaddr_in a{};
            ::memcpy (&a, sa, sizeof (a));
            return InternetAddress{a.sin_addr};
        }
        if (sa != nullptr and sa->sa_family == AF_INET6) {
            sockaddr_in6 a{};
            ::memcpy (&a, sa, sizeof (a));
            return InternetAddress{a.sin6_addr};
        }
        return nullopt;
    }

    // the prefix length a getifaddrs () netmask encodes - read as the ADDRESS's family: macOS can leave the netmask's own
    // sa_family 0, and its sa_len short of the whole sockaddr (the trailing zero bytes left off)
    optional<unsigned int> GetPrefixLength_ (const sockaddr* netmask, int family)
    {
        if (netmask == nullptr) {
            return nullopt;
        }
        sockaddr_storage ss{};
#if qStroika_Platform_MacOS
        ::memcpy (&ss, netmask, min<size_t> (netmask->sa_len, sizeof (ss)));
#else
        ::memcpy (&ss, netmask, family == AF_INET ? sizeof (sockaddr_in) : sizeof (sockaddr_in6));
#endif
        ss.ss_family                   = static_cast<sa_family_t> (family);
        optional<InternetAddress> mask = GetInternetAddress_ (reinterpret_cast<const sockaddr*> (&ss));
        if (not mask) {
            return nullopt;
        }
        unsigned int prefixLen{};
        for (bool b : mask->As<vector<bool>> ()) {
            if (not b) {
                break;
            }
            ++prefixLen;
        }
        return prefixLen;
    }

#if qStroika_Platform_MacOS
    // a getifaddrs () AF_LINK entry's 6-byte link-layer (MAC) address, if it has one. A sockaddr_dl is often longer than the
    // struct (name and address can exceed sdl_data), so it is copied by sa_len into a buffer that holds all of it
    optional<String> GetHardwareAddress_ (const sockaddr* sa)
    {
        if (sa == nullptr or sa->sa_family != AF_LINK) {
            return nullopt;
        }
        alignas (sockaddr_dl) uint8_t buf[sizeof (sockaddr_storage)]{};
        ::memcpy (buf, sa, min<size_t> (sa->sa_len, sizeof (buf)));
        const sockaddr_dl* sdl = reinterpret_cast<const sockaddr_dl*> (buf);
        if (sdl->sdl_alen != 6 or offsetof (sockaddr_dl, sdl_data) + sdl->sdl_nlen + 6 > sizeof (buf)) {
            return nullopt;
        }
        const uint8_t* mac = reinterpret_cast<const uint8_t*> (LLADDR (sdl));
        return PrintMacAddr_ (mac, mac + 6);
    }
#endif

    // everything about one interface except its addresses - GetInterfaces_POSIX_ adds those, one per getifaddrs () entry
#if qStroika_Platform_Linux or qStroika_Platform_MacOS
    // each interface's IPv4 default gateway (its first, if it has several), by interface name - read once for a listing
    Containers::Mapping<String, InternetAddress> GetDefaultGateways_ ()
    {
        Containers::Mapping<String, InternetAddress> result;
        try {
#if qStroika_Platform_Linux
            DataExchange::Variant::CharacterDelimitedLines::Reader reader{
                {.fColumnDelimiters = {' ', '\t'}, .fMergeDelimiters = true, .fQuoteCharacter = nullopt}};
            static const filesystem::path kFileName_{"/proc/net/route"};
            /*
             * EXAMPLE OUTPUT:
             *        cat /proc/net/route
             *        Iface   Destination     Gateway         Flags   RefCnt  Use     Metric  Mask            MTU     Window  IRTT
             *        eth0    00000000        010011AC        0003    0       0       0       00000000        0       0       0
             *        eth0    000011AC        00000000        0001    0       0       0       0000FFFF        0       0       0
             */
            // Note - /procfs files always unseekable
            for (const Sequence<String>& line : reader.ReadMatrix (FileInputStream::New (kFileName_, IO::FileSystem::FileInputStream::eNotSeekable))) {
                if (line.size () >= 3 and line[1] == "00000000"sv and not result.ContainsKey (line[0])) {
                    int tmp[4]{};
                    swscanf (line[2].As<wstring> ().c_str (), L"%02x%02x%02x%02x", &tmp[3], &tmp[2], &tmp[1], &tmp[0]);
                    result.Add (line[0], InternetAddress{static_cast<byte> (tmp[0]), static_cast<byte> (tmp[1]), static_cast<byte> (tmp[2]),
                                                         static_cast<byte> (tmp[3])});
                }
            }
#elif qStroika_Platform_MacOS
            // the kernel's routing table - the routes with a gateway - as netstat -rn shows it. (Not 'route get default', as until
            // v3.0d25: a process per interface - most of a listing's time - finding only the primary default route, its gateway
            // given as a DNS name to look up again.)
            int          mib[] = {CTL_NET, PF_ROUTE, 0, AF_INET, NET_RT_FLAGS, RTF_GATEWAY};
            vector<byte> buf;
            size_t       len = 0;
            for (int tries = 0;; ++tries) {
                Execution::ThrowPOSIXErrNoIfNegative (::sysctl (mib, static_cast<u_int> (std::size (mib)), nullptr, &len, nullptr, 0));
                buf.resize (len + len / 8 + 1024); // room for routes added meanwhile
                len = buf.size ();
                if (::sysctl (mib, static_cast<u_int> (std::size (mib)), buf.data (), &len, nullptr, 0) == 0) {
                    break;
                }
                if (errno != ENOMEM or tries == 3) {
                    Execution::ThrowPOSIXErrNo ();
                }
            }
            // each route a routing message: a header, then its addresses - one per bit set in rtm_addrs, in RTAX_ order, each
            // padded to 4 bytes. Copied out, never cast in place: they are packed (as LinkMonitor's are)
            for (size_t offset = 0; offset + sizeof (rt_msghdr) <= len;) {
                rt_msghdr rtm;
                ::memcpy (&rtm, buf.data () + offset, sizeof (rtm));
                if (rtm.rtm_msglen == 0) {
                    break;
                }
                size_t            end = min<size_t> (offset + rtm.rtm_msglen, len);
                optional<in_addr> dst;
                optional<in_addr> gateway;
                optional<in_addr> mask;
                for (size_t i = 0, a = offset + sizeof (rtm); i < RTAX_MAX and a < end; ++i) {
                    if (not(rtm.rtm_addrs & (1 << i))) {
                        continue;
                    }
                    uint8_t saLen = static_cast<uint8_t> (buf[a]);
                    if (i == RTAX_DST or i == RTAX_GATEWAY or i == RTAX_NETMASK) {
                        // by sa_len - a netmask's is often short, its trailing zero bytes left off (or 0: all zero)
                        sockaddr_in sin{};
                        ::memcpy (&sin, buf.data () + a, min (min<size_t> (saLen, sizeof (sin)), end - a));
                        if (i == RTAX_NETMASK) {
                            mask = sin.sin_addr; // (its family is not always set)
                        }
                        else if (sin.sin_family == AF_INET) {
                            (i == RTAX_DST ? dst : gateway) = sin.sin_addr;
                        }
                    }
                    a += saLen > 0 ? (1 + ((saLen - 1) | (sizeof (uint32_t) - 1))) : sizeof (uint32_t);
                }
                // a default route: to 0.0.0.0, with a zero mask (not, say, a VPN's 0.0.0.0/1)
                char name[IF_NAMESIZE]{};
                if (dst and dst->s_addr == INADDR_ANY and not(rtm.rtm_flags & RTF_HOST) and (not mask or mask->s_addr == 0) and gateway and
                    ::if_indextoname (rtm.rtm_index, name) != nullptr) {
                    String interfaceName = String::FromNarrowSDKString (name);
                    if (not result.ContainsKey (interfaceName)) {
                        result.Add (interfaceName, InternetAddress{*gateway});
                    }
                }
                offset += rtm.rtm_msglen;
            }
#endif
        }
        catch (...) {
            // lot's of reasons this could fail, including running WSL on Windows (2018-12-03)
        }
        return result;
    }
#endif

    // a (non-loopback) interface's link layer, and whether its network stays inside this host (@see Interface::fHostInternal)
    struct Kind_ {
        Interface::Type fType;
        optional<bool>  fHostInternal;
    };

#if qStroika_Platform_Linux
    // the DEVTYPE in an interface's /sys/class/net/<name>/uevent - the kind of virtual interface it is (vlan, vxlan, wwan, ...),
    // if it says - else empty
    string GetInterfaces_Linux_DevType_ (const string& name)
    {
        ifstream in{filesystem::path{"/sys/class/net"} / name / "uevent"};
        for (string line; getline (in, line);) {
            if (line.starts_with ("DEVTYPE=")) {
                return line.substr (sizeof ("DEVTYPE=") - 1);
            }
        }
        return string{};
    }

    /*
     *  A VLAN interface's VLAN ID and the interface it is tagged on, by the SIOCGIFVLAN ioctl, which any user may make (unlike
     *  reading /proc/net/vlan/config, root's alone). Made only for an interface whose DEVTYPE is vlan: made for any other, the
     *  kernel loads its VLAN module (8021q), if it is not loaded already, just to answer no.
     */
    optional<Interface::VLANInfo> GetInterfaces_Linux_VLANInfo_ (int sd, const char* name)
    {
        if (GetInterfaces_Linux_DevType_ (name) != "vlan") {
            return nullopt;
        }
        vlan_ioctl_args args{};
        args.cmd = GET_VLAN_VID_CMD;
        CString::Copy (args.device1, std::size (args.device1), name);
        if (::ioctl (sd, SIOCGIFVLAN, &args) != 0) {
            return nullopt;
        }
        Interface::VLANInfo result{.fID = static_cast<uint16_t> (args.u.VID)};
        args     = {};
        args.cmd = GET_VLAN_REALDEV_NAME_CMD;
        CString::Copy (args.device1, std::size (args.device1), name);
        if (::ioctl (sd, SIOCGIFVLAN, &args) == 0) {
            result.fParentInterfaceID = String::FromSDKString (args.u.device2);
        }
        return result;
    }

    /*
     *  An interface's Kind_, from what sysfs says of it in /sys/class/net/<name>/. The first of these that applies decides:
     *      o   No such directory (no sysfs to ask): Ethernet - a guess - and where it leads unknown.
     *      o   A phy80211 or wireless/ entry: Wi-Fi. (Not the SIOCGIWNAME ioctl, which a newer card's driver fails - rtw89, a
     *          Wi-Fi 7 card's, as of kernel 7.0.)
     *      o   DEVTYPE=wwan in its uevent: a cellular modem - whose link layer (below) may be Ethernet or none, as the modem
     *          is set up.
     *      o   type - the link layer, as an ARPHRD_* number - other than Ethernet: PPP, a tunnel (a VPN's tun, WireGuard, an
     *          IP tunnel), or eOther for any other link layer (InfiniBand, CAN).
     *      Each of those leads off the host. The rest are Ethernet, and the question is where they lead:
     *      o   DEVTYPE=vxlan or geneve: an overlay network's interface (flannel's, Cilium's, OVN's), carrying Ethernet frames
     *          to other hosts - off the host.
     *      o   A device entry: a NIC, physical or a VM's (virtio) - off the host.
     *      o   lower_* entries: stacked on other interfaces - a bridge on its ports, a VLAN or bond on its NICs. Off the host
     *          if any of those leads off it, by this same judgment or by holding a default gateway (as a container's eth0
     *          does): so br0, a bridge over the host's NIC holding the host's LAN address, does.
     *      o   Otherwise internal: a bridge over only containers' and VMs' links (docker0, virbr0), a container's or VM's end
     *          of such a link (a veth, a tap), a dummy. So too, wrongly, a GRE-tap or ERSPAN interface, which leads off the
     *          host: sysfs does not tell those apart (no DEVTYPE; netlink's link kind would).
     *  (Then SystemInterfacesMgr::GetAll counts one holding a default gateway as leading off the host, whatever it is - a
     *  container's own eth0, a VPN's tap.) depth bounds the recursion through lower_* (a stack is a few levels at most).
     */
    Kind_ GetInterfaces_Linux_Kind_ (const string& name, const Containers::Mapping<String, InternetAddress>& defaultGateways, unsigned int depth = 0)
    {
        const filesystem::path dir = filesystem::path{"/sys/class/net"} / name;
        auto                   has = [&] (const char* entry) {
            error_code ec;
            return filesystem::exists (dir / entry, ec);
        };
        error_code ec;
        if (not filesystem::is_directory (dir, ec)) {
            return {Interface::Type::eEthernet, nullopt};
        }
        const string devType = GetInterfaces_Linux_DevType_ (name);
        if (has ("phy80211") or has ("wireless")) {
            return {Interface::Type::eWiFi, false};
        }
        if (devType == "wwan") {
            return {Interface::Type::eCellular, false};
        }
        unsigned long linkLayer = ARPHRD_ETHER;
        if (ifstream in{dir / "type"}; not(in >> linkLayer)) {
            linkLayer = ARPHRD_ETHER;
        }
        switch (linkLayer) {
            case ARPHRD_ETHER:
                break;
            case ARPHRD_PPP:
                return {Interface::Type::ePPP, false};
            case ARPHRD_NONE:
            case ARPHRD_TUNNEL:
            case ARPHRD_TUNNEL6:
            case ARPHRD_SIT:
            case ARPHRD_IPGRE:
            case ARPHRD_IP6GRE:
                return {Interface::Type::eTunnel, false};
            default:
                return {Interface::Type::eOther, false};
        }
        if (devType == "vxlan" or devType == "geneve") {
            return {Interface::Type::eEthernet, false};
        }
        if (has ("device")) {
            return {Interface::Type::eEthernet, false};
        }
        for (const filesystem::directory_entry& e : filesystem::directory_iterator{dir, ec}) {
            string entry = e.path ().filename ().string ();
            if (entry.starts_with ("lower_") and depth < 4) {
                string lower = entry.substr (sizeof ("lower_") - 1);
                if (defaultGateways.ContainsKey (String::FromNarrowSDKString (lower)) or
                    GetInterfaces_Linux_Kind_ (lower, defaultGateways, depth + 1).fHostInternal == false) {
                    return {Interface::Type::eEthernet, false};
                }
            }
        }
        return {Interface::Type::eEthernet, true};
    }

    /*
     *  Wi-Fi details come from nl80211 - the kernel's Wi-Fi API - over generic netlink, by a plain netlink socket (no libnl),
     *  asking only what any user may. (Not the wireless-extensions ioctls - SIOCGIWESSID, SIOCGIWAP, SIOCGIWRATE - nor
     *  /proc/net/wireless: deprecated, they give no receive rate, and a newer card's driver fails them - rtw89, as of kernel 7.0.)
     */

    // a T (an integer, or a struct the kernel's headers define) read from the start of a netlink payload - nullopt if too short
    template <typename T>
    optional<T> NetlinkPayloadAs_ (span<const byte> payload)
    {
        if (payload.size () < sizeof (T)) {
            return nullopt;
        }
        T result;
        ::memcpy (&result, payload.data (), sizeof (T));
        return result;
    }

    // f (type, payload) for each netlink attribute in attributes: each a struct nlattr, then its payload, padded to 4 bytes
    template <typename F>
    void ForEachNetlinkAttribute_ (span<const byte> attributes, F&& f)
    {
        while (attributes.size () >= NLA_HDRLEN) {
            nlattr a;
            ::memcpy (&a, attributes.data (), sizeof (a));
            if (a.nla_len < NLA_HDRLEN or a.nla_len > attributes.size ()) {
                return; // malformed: the rest unread
            }
            f (static_cast<uint16_t> (a.nla_type & NLA_TYPE_MASK), attributes.subspan (NLA_HDRLEN, a.nla_len - NLA_HDRLEN));
            attributes = attributes.subspan (min<size_t> (NLA_ALIGN (a.nla_len), attributes.size ()));
        }
    }

    /*
     *  One generic netlink request - family's command cmd, with one attribute - and its reply: onReply is called with the
     *  attributes of each of the reply's messages (one, or a dump's several). Throws the error the kernel replies with, if any.
     */
    void GenericNetlinkRequest_ (const ConnectionlessSocket::Ptr& s, uint16_t family, uint8_t cmd, uint16_t flags, uint16_t attributeType,
                                 span<const byte> attribute, const function<void (span<const byte>)>& onReply)
    {
        static atomic<uint32_t> sLastSequence_{0};
        const uint32_t          sequence        = ++sLastSequence_;
        const size_t            attributeLength = NLA_HDRLEN + attribute.size ();
        vector<byte>            buffer (NLMSG_HDRLEN + GENL_HDRLEN + NLA_ALIGN (attributeLength));
        {
            const nlmsghdr   header{.nlmsg_len   = static_cast<uint32_t> (buffer.size ()),
                                    .nlmsg_type  = family,
                                    .nlmsg_flags = static_cast<uint16_t> (NLM_F_REQUEST | flags),
                                    .nlmsg_seq   = sequence,
                                    .nlmsg_pid   = 0};
            const genlmsghdr genl{.cmd = cmd, .version = 1, .reserved = 0};
            const nlattr     a{.nla_len = static_cast<uint16_t> (attributeLength), .nla_type = attributeType};
            ::memcpy (buffer.data (), &header, sizeof (header));
            ::memcpy (buffer.data () + NLMSG_HDRLEN, &genl, sizeof (genl));
            ::memcpy (buffer.data () + NLMSG_HDRLEN + GENL_HDRLEN, &a, sizeof (a));
            ::memcpy (buffer.data () + NLMSG_HDRLEN + GENL_HDRLEN + NLA_HDRLEN, attribute.data (), attribute.size ());
        }
        Execution::Handle_ErrNoResultInterruption ([&] () { return ::send (s.GetNativeSocket (), buffer.data (), buffer.size (), 0); });
        buffer.resize (32 * 1024); // room for a datagram of reply messages: each is far smaller
        while (true) {
            // MSG_TRUNC: the datagram's whole length, even where it did not fit
            size_t len = static_cast<size_t> (Execution::Handle_ErrNoResultInterruption (
                [&] () { return ::recv (s.GetNativeSocket (), buffer.data (), buffer.size (), MSG_TRUNC); }));
            if (len > buffer.size ()) {
                Execution::Throw (Execution::Exception{"netlink reply too large"sv});
            }
            for (size_t offset = 0; offset + NLMSG_HDRLEN <= len;) {
                nlmsghdr reply;
                ::memcpy (&reply, buffer.data () + offset, sizeof (reply));
                if (reply.nlmsg_len < NLMSG_HDRLEN or reply.nlmsg_len > len - offset) {
                    Execution::Throw (Execution::Exception{"malformed netlink reply"sv});
                }
                span<const byte> payload{buffer.data () + offset + NLMSG_HDRLEN, reply.nlmsg_len - NLMSG_HDRLEN};
                offset += NLMSG_ALIGN (reply.nlmsg_len);
                if (reply.nlmsg_seq != sequence) {
                    continue; // not the reply to this request
                }
                if (reply.nlmsg_type == NLMSG_ERROR or reply.nlmsg_type == NLMSG_DONE) {
                    // each starts with an error, a negated errno - 0 for none (an acknowledgement, a dump's end)
                    if (optional<int> error = NetlinkPayloadAs_<int> (payload); error and *error < 0) {
                        Execution::ThrowPOSIXErrNo (-*error);
                    }
                    return;
                }
                if (payload.size () >= GENL_HDRLEN) {
                    onReply (payload.subspan (GENL_HDRLEN));
                }
                if (not(reply.nlmsg_flags & NLM_F_MULTI)) {
                    return;
                }
            }
        }
    }

    // NL80211_RATE_INFO_EHT_MCS (Wi-Fi 7), by number: an older kernel's <linux/nl80211.h> does not name it (Linux 5.15's - Ubuntu
    // 22.04's). The kernel never renumbers nl80211's attributes.
    constexpr uint16_t kRateInfoEHTMCS_ = 19;

    /*
     *  A Wi-Fi interface's WirelessInfo, from nl80211 - nullopt where nl80211 cannot be asked about it. Each failure to ask (ENODEV,
     *  say, for an interface with no cfg80211 driver) goes to options (@see QueryDetails_), with interfaceID, and leaves out what that
     *  request would have given: all of it, or the access point's details.
     *      o   NL80211_CMD_GET_INTERFACE: its mode, and while it is on a network, the SSID.
     *      o   NL80211_CMD_GET_STATION, a dump: in client mode the access point is a station - and so is any peer reached directly
     *          (by TDLS), not counted. The station's MAC address, its signal, the rates of the frames last sent to it and received
     *          from it (with their encoding, which says the PHY), and how far its connection has got.
     */
    optional<WirelessInfoPlus_> GetInterfaces_Linux_WirelessInfo_ (const SystemInterfacesMgr::Options& options,
                                                                   const Interface::SystemIDType& interfaceID, InterfaceIndex ifIndex)
    {
        using WirelessInfo           = Interface::WirelessInfo;
        using PhysicalConnectionType = WirelessInfo::PhysicalConnectionType;

        const uint32_t                      index          = ifIndex.GetNumber ();
        const span<const byte>              indexAttribute = as_bytes (span{&index, 1});
        optional<ConnectionlessSocket::Ptr> s;
        uint16_t                            family = 0; // nl80211's number: generic netlink numbers each family as it registers
        WirelessInfoPlus_                   result;
        optional<nl80211_iftype>            mode;
        if (not QueryDetails_ (options, interfaceID, "nl80211", [&] () {
                s = ConnectionlessSocket::New (static_cast<SocketAddress::FamilyType> (PF_NETLINK), Socket::RAW, NETLINK_GENERIC);
                static constexpr char kFamilyName_[] = NL80211_GENL_NAME; // with its NUL, as the kernel wants it
                GenericNetlinkRequest_ (*s, GENL_ID_CTRL, CTRL_CMD_GETFAMILY, 0, CTRL_ATTR_FAMILY_NAME, as_bytes (span{kFamilyName_}),
                                        [&] (span<const byte> reply) {
                                            ForEachNetlinkAttribute_ (reply, [&] (uint16_t type, span<const byte> payload) {
                                                if (type == CTRL_ATTR_FAMILY_ID) {
                                                    family = NetlinkPayloadAs_<uint16_t> (payload).value_or (0);
                                                }
                                            });
                                        });
                if (family == 0) {
                    return;
                }
                GenericNetlinkRequest_ (*s, family, NL80211_CMD_GET_INTERFACE, 0, NL80211_ATTR_IFINDEX, indexAttribute, [&] (span<const byte> reply) {
                    ForEachNetlinkAttribute_ (reply, [&] (uint16_t type, span<const byte> payload) {
                        if (type == NL80211_ATTR_IFTYPE) {
                            if (optional<uint32_t> m = NetlinkPayloadAs_<uint32_t> (payload)) {
                                mode = static_cast<nl80211_iftype> (*m);
                            }
                        }
                        else if (type == NL80211_ATTR_SSID and not payload.empty ()) {
                            result.fSSID = SSIDToString_ (span{reinterpret_cast<const char*> (payload.data ()), payload.size ()});
                        }
                    });
                });
            })) {
            return nullopt;
        }
        if (family == 0) {
            return nullopt; // never seen: the kernel replies with an error where it has no such family
        }
        if (mode == NL80211_IFTYPE_ADHOC) {
            result.fBSSType = WirelessInfo::BSSType::eIndependent;
        }
        if (mode != NL80211_IFTYPE_STATION and mode != NL80211_IFTYPE_P2P_CLIENT) {
            return result; // not a client of an access point: its SSID, if it has one (an access point's own, say)
        }
        result.fBSSType = WirelessInfo::BSSType::eInfrastructure;

        struct Rate_ {
            optional<uint64_t>               fBitsPerSecond;
            optional<PhysicalConnectionType> fPHY; // as the rate's encoding says
        };
        auto readRate = [] (span<const byte> rateInfo) {
            Rate_ r;
            ForEachNetlinkAttribute_ (rateInfo, [&] (uint16_t type, span<const byte> payload) {
                switch (type) {
                    case NL80211_RATE_INFO_BITRATE32:
                        if (optional<uint32_t> rate = NetlinkPayloadAs_<uint32_t> (payload)) {
                            r.fBitsPerSecond = *rate * uint64_t{100'000}; // in units of 100 kbit/s
                        }
                        break;
                    case NL80211_RATE_INFO_MCS:
                        r.fPHY = PhysicalConnectionType::e80211n;
                        break;
                    case NL80211_RATE_INFO_VHT_MCS:
                        r.fPHY = PhysicalConnectionType::e80211ac;
                        break;
                    case NL80211_RATE_INFO_HE_MCS:
                        r.fPHY = PhysicalConnectionType::e80211ax;
                        break;
                    case kRateInfoEHTMCS_:
                        r.fPHY = PhysicalConnectionType::e80211be;
                        break;
                }
            });
            return r;
        };
        struct Station_ {
            optional<String>        fMACAddress;
            optional<int8_t>        fSignal; // dBm
            Rate_                   fTransmit;
            Rate_                   fReceive;
            nl80211_sta_flag_update fFlags{}; // a flag means something only where its bit is set in fFlags.mask
        };
        // one of a station's flags (NL80211_STA_FLAG_*) - nullopt where the driver does not say
        auto flag = [] (const Station_& station, unsigned int f) -> optional<bool> {
            if (not(station.fFlags.mask & (1u << f))) {
                return nullopt;
            }
            return (station.fFlags.set & (1u << f)) != 0;
        };
        optional<Station_> accessPoint;
        (void)QueryDetails_ (options, interfaceID, "nl80211's stations", [&] () {
            GenericNetlinkRequest_ (*s, family, NL80211_CMD_GET_STATION, NLM_F_DUMP, NL80211_ATTR_IFINDEX, indexAttribute, [&] (span<const byte> reply) {
                Station_ station;
                ForEachNetlinkAttribute_ (reply, [&] (uint16_t type, span<const byte> payload) {
                    if (type == NL80211_ATTR_MAC and payload.size () == 6) {
                        const uint8_t* mac  = reinterpret_cast<const uint8_t*> (payload.data ());
                        station.fMACAddress = PrintMacAddr_ (mac, mac + 6);
                    }
                    else if (type == NL80211_ATTR_STA_INFO) {
                        ForEachNetlinkAttribute_ (payload, [&] (uint16_t infoType, span<const byte> info) {
                            switch (infoType) {
                                case NL80211_STA_INFO_SIGNAL:
                                    station.fSignal = NetlinkPayloadAs_<int8_t> (info);
                                    break;
                                case NL80211_STA_INFO_TX_BITRATE:
                                    station.fTransmit = readRate (info);
                                    break;
                                case NL80211_STA_INFO_RX_BITRATE:
                                    station.fReceive = readRate (info);
                                    break;
                                case NL80211_STA_INFO_STA_FLAGS:
                                    station.fFlags = NetlinkPayloadAs_<nl80211_sta_flag_update> (info).value_or (nl80211_sta_flag_update{});
                                    break;
                            }
                        });
                    }
                });
                if (not accessPoint and flag (station, NL80211_STA_FLAG_TDLS_PEER) != true) {
                    accessPoint = station;
                }
            });
        });
        if (accessPoint) {
            result.fMACAddress = accessPoint->fMACAddress;
            if (accessPoint->fSignal) {
                result.fSignalStrength = *accessPoint->fSignal;
                result.fSignalQuality  = SignalQuality_ (*accessPoint->fSignal);
            }
            result.fTransmitSpeedBaud              = accessPoint->fTransmit.fBitsPerSecond;
            result.fReceiveLinkSpeedBaud           = accessPoint->fReceive.fBitsPerSecond;
            optional<PhysicalConnectionType> txPHY = accessPoint->fTransmit.fPHY;
            optional<PhysicalConnectionType> rxPHY = accessPoint->fReceive.fPHY;
            result.fPhysicalConnectionType         = txPHY and rxPHY ? optional{max (*txPHY, *rxPHY)} : NullCoalesce (txPHY, rxPHY);
            // associated, where the driver does not say, once cfg80211 knows its network
            if (not flag (*accessPoint, NL80211_STA_FLAG_ASSOCIATED).value_or (result.fSSID.has_value ())) {
                result.fState = WirelessInfo::State::eAssociating;
            }
            else if (flag (*accessPoint, NL80211_STA_FLAG_AUTHORIZED) == false) {
                result.fState = WirelessInfo::State::eAuthenticating;
            }
            else {
                result.fState = WirelessInfo::State::eConnected;
            }
        }
        else {
            // not on a network - or on one (cfg80211 knows it) whose stations could not be listed
            result.fState = result.fSSID ? WirelessInfo::State::eConnected : WirelessInfo::State::eDisconnected;
        }
        return result;
    }
#elif qStroika_Platform_MacOS
    // what the SIOCGIFVLAN ioctl fills in - xnu's struct vlanreq, from <net/if_vlan_var.h>, which the macOS SDK does not ship (as
    // of the macOS 26 SDK), though Apple's own ifconfig uses it
    struct VLANRequest_ {
        char    fParent[IFNAMSIZ];
        u_short fTag;
    };

    /*
     *  A VLAN interface's VLAN ID and the interface it is tagged on, by the SIOCGIFVLAN ioctl - nullopt for any other interface,
     *  or a VLAN not yet given either. (Not SystemConfiguration's SCVLANInterface API, which lists only the VLANs set up in
     *  System Settings, not those made by ifconfig.)
     */
    optional<Interface::VLANInfo> GetInterfaces_MacOS_VLANInfo_ (int sd, const char* name)
    {
        VLANRequest_ vlr{};
        ifreq        req{};
        CString::Copy (req.ifr_name, std::size (req.ifr_name), name);
        req.ifr_data = reinterpret_cast<caddr_t> (&vlr);
        if (::ioctl (sd, SIOCGIFVLAN, &req) != 0 or vlr.fParent[0] == '\0') {
            return nullopt;
        }
        return Interface::VLANInfo{.fID = vlr.fTag, .fParentInterfaceID = String::FromSDKString (vlr.fParent)};
    }

    /*
     *  An interface's Kind_, from its interface type (if_data's ifi_type, an IFT_* number), its functional type
     *  (SIOCGIFFUNCTIONALTYPE), and IOKit. The first of these that applies decides:
     *      o   No interface type to be had: Ethernet - a guess - and where it leads unknown.
     *      o   An interface type of PPP; of gif or stf, IP tunnels; or of a VPN's utun or ipsec interface (IFT_OTHER,
     *          point-to-point). These come before the functional type, which for a VPN is that of the interface carrying it
     *          (Wi-Fi, say).
     *      o   A functional type of Wi-Fi (AWDL, Apple's peer-to-peer Wi-Fi, included) or cellular.
     *      Each of those leads off the host.
     *      o   An interface type other than Ethernet, a bridge, a VLAN or a bond: eOther, where it leads unknown.
     *      The rest are Ethernet, and the question is where they lead. The functional type's "wired" cannot say: it is every
     *      Ethernet interface, a bridge included.
     *      o   A VLAN: where the interface it is tagged on leads - off the host if that holds a default gateway.
     *      o   A bridge or bond: unknown - macOS has no public API for the interfaces beneath one (a Thunderbolt Bridge leads off
     *          the host; a bridge over VMs' links does not).
     *      o   A functional type of INTCOPROC: a link to one of the Mac's own coprocessors (the T2 chip) - internal.
     *      o   One IOKit lists as a network interface, so with hardware behind it (a port, a USB or Thunderbolt adapter) - off the
     *          host.
     *      o   Otherwise internal: a VM's vmenet, a feth - interfaces the kernel alone makes.
     *  (Then SystemInterfacesMgr::GetAll counts one holding a default gateway as leading off the host, whatever it is.)
     */
    Kind_ GetInterfaces_MacOS_Kind_ (int sd, const char* name, unsigned int flags, const Containers::Mapping<String, InternetAddress>& defaultGateways)
    {
        int       mib[] = {CTL_NET, PF_LINK, NETLINK_GENERIC, IFMIB_IFDATA, static_cast<int> (::if_nametoindex (name)), IFDATA_GENERAL};
        ifmibdata ifData{};
        size_t    len = sizeof (ifData);
        if (::sysctl (mib, static_cast<u_int> (std::size (mib)), &ifData, &len, nullptr, 0) != 0) {
            return {Interface::Type::eEthernet, nullopt};
        }
        const u_char ifType = ifData.ifmd_data.ifi_type;
        switch (ifType) {
            case IFT_PPP:
                return {Interface::Type::ePPP, false};
            case IFT_GIF:
            case IFT_STF:
                return {Interface::Type::eTunnel, false};
            case IFT_OTHER:
                if (flags & IFF_POINTOPOINT) {
                    return {Interface::Type::eTunnel, false};
                }
                break;
        }
        ifreq req{};
        CString::Copy (req.ifr_name, std::size (req.ifr_name), name);
        const uint32_t functionalType = ::ioctl (sd, SIOCGIFFUNCTIONALTYPE, &req) == 0 ? req.ifr_ifru.ifru_functional_type : IFRTYPE_FUNCTIONAL_UNKNOWN;
        switch (functionalType) {
            case IFRTYPE_FUNCTIONAL_WIFI_INFRA:
            case IFRTYPE_FUNCTIONAL_WIFI_AWDL:
                return {Interface::Type::eWiFi, false};
            case IFRTYPE_FUNCTIONAL_CELLULAR:
                return {Interface::Type::eCellular, false};
        }
        switch (ifType) {
            case IFT_ETHER:
                break;
            case IFT_L2VLAN:
                // its parent is Ethernet or a bond - never a VLAN, nor an interface whose flags matter here
                if (optional<Interface::VLANInfo> vlan = GetInterfaces_MacOS_VLANInfo_ (sd, name); vlan and vlan->fParentInterfaceID) {
                    if (defaultGateways.ContainsKey (*vlan->fParentInterfaceID)) {
                        return {Interface::Type::eEthernet, false};
                    }
                    return {Interface::Type::eEthernet,
                            GetInterfaces_MacOS_Kind_ (sd, vlan->fParentInterfaceID->AsNarrowSDKString ().c_str (), 0, defaultGateways).fHostInternal};
                }
                return {Interface::Type::eEthernet, nullopt};
            case IFT_BRIDGE:
            case IFT_IEEE8023ADLAG:
                return {Interface::Type::eEthernet, nullopt};
            default:
                return {Interface::Type::eOther, nullopt};
        }
        if (functionalType == IFRTYPE_FUNCTIONAL_INTCOPROC) {
            return {Interface::Type::eEthernet, true};
        }
        // IOServiceGetMatchingService consumes the matching dictionary; a disk too has a BSD name, so check the class
        io_service_t service     = ::IOServiceGetMatchingService (kIOMainPortDefault, ::IOBSDNameMatching (kIOMainPortDefault, 0, name));
        bool         hasHardware = service != IO_OBJECT_NULL and ::IOObjectConformsTo (service, "IONetworkInterface");
        if (service != IO_OBJECT_NULL) {
            ::IOObjectRelease (service);
        }
        return {Interface::Type::eEthernet, not hasHardware};
    }

    /*
     *  Wi-Fi details come from CoreWLAN, which is Objective-C: called here through the Objective-C runtime, so Stroika's builds
     *  compile no Objective-C. Its constants by number, as its headers (Objective-C) cannot be included here. It is loaded the
     *  first time it is needed, not linked: a program that never asks for Wi-Fi details never loads it, and one that asks gets
     *  them however it was linked - Stroika is a static library, so each application's own link line would have to name it.
     */

    // receiver's method selector, called: objc_msgSend cast to the method's own type - its result, and its arguments after the
    // receiver and the selector - as the runtime requires
    template <typename RESULT, typename... ARGS>
    RESULT ObjCSend_ (const void* receiver, const char* selector, ARGS... args)
    {
        return reinterpret_cast<RESULT (*) (const void*, SEL, ARGS...)> (::objc_msgSend) (receiver, ::sel_registerName (selector), args...);
    }

    /*
     *  A Wi-Fi interface's WirelessInfo, from CoreWLAN - nullopt for one CoreWLAN does not list as its own (awdl0, Apple's
     *  peer-to-peer Wi-Fi). Throws where CoreWLAN cannot be loaded (never seen).
     */
    optional<WirelessInfoPlus_> GetInterfaces_MacOS_WirelessInfo_ (const char* name)
    {
        using WirelessInfo           = Interface::WirelessInfo;
        using PhysicalConnectionType = WirelessInfo::PhysicalConnectionType;
        using AuthAlgorithm          = WirelessInfo::AuthAlgorithm;
        // CoreWLAN loaded once, and kept: a system framework, which since macOS 11 is only in the dyld shared cache - where
        // dlopen still finds it by this path
        static const void* const sClientClass = [] () -> const void* {
            if (::dlopen ("/System/Library/Frameworks/CoreWLAN.framework/CoreWLAN", RTLD_LAZY | RTLD_LOCAL) == nullptr) {
                return nullptr;
            }
            return ::objc_getClass ("CWWiFiClient");
        }();
        if (sClientClass == nullptr) {
            Execution::Throw (Execution::Exception{"CoreWLAN could not be loaded"sv});
        }
        // what CoreWLAN returns is autoreleased: released here, so none builds up on a thread that lives on
        const void* pool = ObjCSend_<const void*> (ObjCSend_<const void*> (::objc_getClass ("NSAutoreleasePool"), "alloc"), "init");
        [[maybe_unused]] auto&& cleanup = Execution::Finally ([pool] () noexcept { ObjCSend_<void> (pool, "drain"); });
        CFStringRef             cfName  = ::CFStringCreateWithCString (nullptr, name, kCFStringEncodingUTF8);
        if (cfName == nullptr) {
            return nullopt;
        }
        [[maybe_unused]] auto&& cleanupName = Execution::Finally ([cfName] () noexcept { ::CFRelease (cfName); });
        const void*             client      = ObjCSend_<const void*> (sClientClass, "sharedWiFiClient");
        const void*             names       = ObjCSend_<const void*> (client, "interfaceNames");
        if (names == nullptr or not ObjCSend_<BOOL> (names, "containsObject:", cfName)) {
            return nullopt;
        }
        const void* wifi = ObjCSend_<const void*> (client, "interfaceWithName:", cfName);
        if (wifi == nullptr) {
            return nullopt;
        }
        // an NSString - which is a CFString ("toll-free bridged") - as a String; nullopt for nil
        auto asString = [] (const void* nsString) -> optional<String> {
            if (nsString == nullptr) {
                return nullopt;
            }
            CFStringRef s    = static_cast<CFStringRef> (nsString);
            CFIndex     size = ::CFStringGetMaximumSizeForEncoding (::CFStringGetLength (s), kCFStringEncodingUTF8) + 1;
            string      buf (static_cast<size_t> (size), '\0');
            if (not ::CFStringGetCString (s, buf.data (), size, kCFStringEncodingUTF8)) {
                return nullopt;
            }
            return String::FromUTF8 (buf.c_str ());
        };

        WirelessInfoPlus_ result;
        // CWPHYMode: kCWPHYModeNone (0) while not on a network; 802.11a, b, g, n, ac, ax, be (1 to 7)
        const NSInteger phyMode = ObjCSend_<NSInteger> (wifi, "activePHYMode");
        if (phyMode == 0) {
            result.fState = WirelessInfo::State::eDisconnected;
            return result;
        }
        result.fState = WirelessInfo::State::eConnected;
        switch (phyMode) {
            case 1:
                result.fPhysicalConnectionType = PhysicalConnectionType::e80211a;
                break;
            case 2:
                result.fPhysicalConnectionType = PhysicalConnectionType::e80211b;
                break;
            case 3:
                result.fPhysicalConnectionType = PhysicalConnectionType::e80211g;
                break;
            case 4:
                result.fPhysicalConnectionType = PhysicalConnectionType::e80211n;
                break;
            case 5:
                result.fPhysicalConnectionType = PhysicalConnectionType::e80211ac;
                break;
            case 6:
                result.fPhysicalConnectionType = PhysicalConnectionType::e80211ax;
                break;
            case 7:
                result.fPhysicalConnectionType = PhysicalConnectionType::e80211be;
                break;
            default:
                result.fPhysicalConnectionType = PhysicalConnectionType::eUnknown;
                break;
        }
        // CWInterfaceMode: kCWInterfaceModeStation (1), kCWInterfaceModeIBSS (2)
        switch (ObjCSend_<NSInteger> (wifi, "interfaceMode")) {
            case 1:
                result.fBSSType = WirelessInfo::BSSType::eInfrastructure;
                break;
            case 2:
                result.fBSSType = WirelessInfo::BSSType::eIndependent;
                break;
        }
        result.fSSID = asString (ObjCSend_<const void*> (wifi, "ssid"));
        if (optional<String> bssid = asString (ObjCSend_<const void*> (wifi, "bssid"))) {
            // as the other systems write it: two hex digits each
            unsigned int b[6]{};
            if (::sscanf (bssid->AsUTF8<string> ().c_str (), "%x:%x:%x:%x:%x:%x", &b[0], &b[1], &b[2], &b[3], &b[4], &b[5]) == 6) {
                const uint8_t mac[6]{static_cast<uint8_t> (b[0]), static_cast<uint8_t> (b[1]), static_cast<uint8_t> (b[2]),
                                     static_cast<uint8_t> (b[3]), static_cast<uint8_t> (b[4]), static_cast<uint8_t> (b[5])};
                result.fMACAddress = PrintMacAddr_ (std::begin (mac), std::end (mac));
            }
        }
        if (NSInteger rssi = ObjCSend_<NSInteger> (wifi, "rssiValue"); rssi != 0) {
            result.fSignalStrength = static_cast<double> (rssi);
            result.fSignalQuality  = SignalQuality_ (static_cast<double> (rssi));
        }
        if (double rate = ObjCSend_<double> (wifi, "transmitRate"); rate > 0) {
            result.fTransmitSpeedBaud = static_cast<uint64_t> (llround (rate * 1'000'000)); // in Mbit/s
        }
        /*
         *  CWSecurity: kCWSecurityNone (0), WEP (1), WPAPersonal (2), WPAPersonalMixed (3), WPA2Personal (4), Personal (5), DynamicWEP
         *  (6), WPAEnterprise (7), WPAEnterpriseMixed (8), WPA2Enterprise (9), Enterprise (10), WPA3Personal (11), WPA3Enterprise (12),
         *  WPA3Transition (13), OWE (14), OWETransition (15); kCWSecurityUnknown (NSIntegerMax). An authentication algorithm only
         *  where it says one.
         */
        if (NSInteger security = ObjCSend_<NSInteger> (wifi, "security"); 0 <= security and security <= 15) {
            result.fSecurityEnabled = security != 0;
            result.f8021XEnabled    = (6 <= security and security <= 10) or security == 12;
            switch (security) {
                case 0:
                    result.fAuthAlgorithm = AuthAlgorithm::eOpen;
                    break;
                case 2:
                    result.fAuthAlgorithm = AuthAlgorithm::eWPA_PSK;
                    break;
                case 4:
                    result.fAuthAlgorithm = AuthAlgorithm::eRSNA_PSK;
                    break;
                case 7:
                    result.fAuthAlgorithm = AuthAlgorithm::eWPA;
                    break;
                case 9:
                    result.fAuthAlgorithm = AuthAlgorithm::eRSNA;
                    break;
                case 11:
                    result.fAuthAlgorithm = AuthAlgorithm::eWPA3_SAE;
                    break;
                case 12:
                    result.fAuthAlgorithm = AuthAlgorithm::eWPA3_ENT;
                    break;
                case 14:
                    result.fAuthAlgorithm = AuthAlgorithm::eOWE;
                    break;
            }
        }
        return result;
    }
#endif

    Interface GetInterfaces_POSIX_mkInterface_ (int sd, const char* name, unsigned int flags,
                                                [[maybe_unused]] const Containers::Mapping<String, InternetAddress>& defaultGateways,
                                                [[maybe_unused]] const SystemInterfacesMgr::Options&                 options)
    {
        Interface newInterface;
        newInterface.fInterfaceID  = String::FromSDKString (name);
        newInterface.fFriendlyName = newInterface.fInterfaceID; // not great - maybe find better name - but this will do for now...
        if (unsigned int index = ::if_nametoindex (name); index != 0) {
            newInterface.fIndex = InterfaceIndex{index};
        }
        if (flags & IFF_LOOPBACK) {
            newInterface.fType         = Interface::Type::eLoopback;
            newInterface.fHostInternal = true;
        }
        else {
#if qStroika_Platform_Linux
            const Kind_ kind = GetInterfaces_Linux_Kind_ (name, defaultGateways);
#elif qStroika_Platform_MacOS
            const Kind_ kind = GetInterfaces_MacOS_Kind_ (sd, name, flags, defaultGateways);
#else
            const Kind_ kind{Interface::Type::eEthernet, nullopt}; // a guess: this system's kinds are not told apart
#endif
            newInterface.fType         = kind.fType;
            newInterface.fHostInternal = kind.fHostInternal;
#if qStroika_Platform_Linux
            newInterface.fVLANInfo = GetInterfaces_Linux_VLANInfo_ (sd, name);
#elif qStroika_Platform_MacOS
            newInterface.fVLANInfo = GetInterfaces_MacOS_VLANInfo_ (sd, name);
#endif
        }

#if qStroika_Platform_Linux
        {
            ifreq tmp{};
            CString::Copy (tmp.ifr_name, std::size (tmp.ifr_name), name);
            if (::ioctl (sd, SIOCGIFHWADDR, &tmp) == 0 and tmp.ifr_hwaddr.sa_family == ARPHRD_ETHER) {
                newInterface.fHardwareAddress = PrintMacAddr_ (reinterpret_cast<const uint8_t*> (tmp.ifr_hwaddr.sa_data),
                                                               reinterpret_cast<const uint8_t*> (tmp.ifr_hwaddr.sa_data) + 6);
            }
        }
#endif

#if qStroika_Platform_Linux or qStroika_Platform_MacOS
        if (optional<InternetAddress> gw = defaultGateways.Lookup (String::FromNarrowSDKString (name))) {
            newInterface.fGateways = Containers::Sequence<InternetAddress>{*gw};
        }
#endif

#if qStroika_Platform_Linux
        auto getSpeed = [] (int sd, const char* name) -> optional<uint64_t> {
            ifreq ifreq{};
            CString::Copy (ifreq.ifr_name, std::size (ifreq.ifr_name), name);
            ethtool_cmd edata{};
            ifreq.ifr_data = reinterpret_cast<caddr_t> (&edata);
            edata.cmd      = ETHTOOL_GSET;
            int r          = ioctl (sd, SIOCETHTOOL, &ifreq);
            if (r != 0) {
                if constexpr (USE_NOISY_TRACE_IN_THIS_MODULE_) {
                    DbgTrace ("No speed for interface {}, errno={}"_f, name, errno); // typicall errno=22{EINVAL} on linux
                }
                return nullopt;
            }
            constexpr uint64_t kMegabit_ = 1000 * 1000;
            switch (ethtool_cmd_speed (&edata)) {
                case SPEED_10:
                    return 10 * kMegabit_;
                case SPEED_100:
                    return 100 * kMegabit_;
                case SPEED_1000:
                    return 1000 * kMegabit_;
                case SPEED_2500:
                    return 2500 * kMegabit_;
                case SPEED_10000:
                    return 10000 * kMegabit_;
                default:
                    return nullopt;
            }
        };
        newInterface.fTransmitSpeedBaud    = getSpeed (sd, name);
        newInterface.fReceiveLinkSpeedBaud = newInterface.fTransmitSpeedBaud;
        if (newInterface.fType == Interface::Type::eWiFi and newInterface.fIndex) {
            if (optional<WirelessInfoPlus_> wifi = GetInterfaces_Linux_WirelessInfo_ (options, newInterface.fInterfaceID, *newInterface.fIndex)) {
                newInterface.fWirelessInfo = *wifi;
                // its link rates are the Wi-Fi API's (ethtool has none for Wi-Fi)
                newInterface.fTransmitSpeedBaud    = NullCoalesce (wifi->fTransmitSpeedBaud, newInterface.fTransmitSpeedBaud);
                newInterface.fReceiveLinkSpeedBaud = NullCoalesce (wifi->fReceiveLinkSpeedBaud, newInterface.fReceiveLinkSpeedBaud);
            }
        }
#elif qStroika_Platform_MacOS
        if (newInterface.fType == Interface::Type::eWiFi) {
            optional<WirelessInfoPlus_> wifi;
            if (QueryDetails_ (options, newInterface.fInterfaceID, "CoreWLAN", [&] () { wifi = GetInterfaces_MacOS_WirelessInfo_ (name); }) and wifi) {
                newInterface.fWirelessInfo      = *wifi;
                newInterface.fTransmitSpeedBaud = wifi->fTransmitSpeedBaud;
            }
        }
#endif

        {
            Containers::Set<Interface::Status> status;
            if (flags & IFF_RUNNING) {
                // see https://stackoverflow.com/questions/11679514/what-is-the-difference-between-iff-up-and-iff-running for difference between IFF_UP and IFF_RUNNING
                status.Add (Interface::Status::eConnected);
                status.Add (Interface::Status::eRunning);
            }
            else {
                // see if we can check if physical cable plugged in - https://stackoverflow.com/questions/808560/how-to-detect-the-physical-connected-state-of-a-network-cable-connector
#if qStroika_Platform_Linux
                auto checkCarrierKnownSet = [] (const char* id) -> bool {
#if !USE_NOISY_TRACE_IN_THIS_MODULE_
                    Debug::TraceContextSuppressor suppressTraceInThisBlock; // needlessly noisy on linux systems (due to frequent throw), and more heat than light
#endif
                    try {
                        auto fs = FileInputStream::New (filesystem::path{"/sys/class/net"} / id / "carrier", IO::FileSystem::FileInputStream::eNotSeekable);
                        Memory::BLOB b = fs.ReadAll ();
                        if (b.size () >= 1 and b[0] == static_cast<byte> ('1')) {
                            return true;
                        }
                    }
                    catch (...) {
                    }
                    return false; // unknown if this fails
                };
                if (checkCarrierKnownSet (name)) {
                    status.Add (Interface::Status::eConnected);
                }
#endif
            }
            newInterface.fStatus = status;
        }
        if constexpr (USE_NOISY_TRACE_IN_THIS_MODULE_) {
            DbgTrace ("GetInterfaces_POSIX_mkInterface_ returns {}"_f, newInterface);
        }
        return newInterface;
    }

    InterfacesByID GetInterfaces_POSIX_ (const SystemInterfacesMgr::Options& options)
    {
        ifaddrs* ifa = nullptr;
        if (::getifaddrs (&ifa) != 0) {
            ThrowPOSIXErrNo ();
        }
        [[maybe_unused]] auto&& cleanupIfa = Execution::Finally ([ifa] () noexcept { ::freeifaddrs (ifa); });

        int sd = ::socket (PF_INET, SOCK_STREAM, 0); // for the per-interface ioctls
        Assert (sd >= 0);
        [[maybe_unused]] auto&& cleanup = Execution::Finally ([sd] () noexcept { ::close (sd); });

        /*
         *  getifaddrs () has one entry per (interface, address) - and for each interface one more, with no internet address
         *  (AF_PACKET on Linux, AF_LINK on macOS) - so an interface with no IP address is listed too.
         *
         *  Not SIOCGIFCONF, which this used until v3.0d25: on Linux it reports IPv4 addresses only (so interfaces with
         *  no IPv4 address went missing); on macOS its records are packed (misaligned), each holds just a struct sockaddr
         *  (too small for an IPv6 address), and link-local addresses come with the scope id embedded in them.
         */
        const Containers::Mapping<String, InternetAddress> defaultGateways =
#if qStroika_Platform_Linux or qStroika_Platform_MacOS
            GetDefaultGateways_ ();
#else
            {};
#endif
        InterfacesByID results;
        for (const ifaddrs* p = ifa; p != nullptr; p = p->ifa_next) {
            if constexpr (USE_NOISY_TRACE_IN_THIS_MODULE_) {
                DbgTrace ("interface: ifa_name={}; ifa_addr.sa_family = {}"_f, p->ifa_name, p->ifa_addr == nullptr ? -1 : p->ifa_addr->sa_family);
            }
            // the interface the entry is for - on Linux, an IPv4 address with a label (eth0:1, from ifconfig or 'ip addr add ...
            // label') comes named by its label, but belongs to its device: eth0 (a device's name cannot contain ':')
            string deviceName{p->ifa_name};
#if qStroika_Platform_Linux
            if (size_t colon = deviceName.find (':'); colon != string::npos) {
                deviceName.erase (colon);
            }
#endif
            String              interfaceName = String::FromSDKString (deviceName);
            optional<Interface> prev          = results.Lookup (interfaceName);
            Interface newInterface = prev ? *prev : GetInterfaces_POSIX_mkInterface_ (sd, deviceName.c_str (), p->ifa_flags, defaultGateways, options);
            if (optional<InternetAddress> ia = GetInternetAddress_ (p->ifa_addr)) {
                newInterface.fBindings.fAddressRanges.Add (CIDR{*ia, GetPrefixLength_ (p->ifa_netmask, p->ifa_addr->sa_family)});
                newInterface.fBindings.fAddresses.Add (*ia);
            }
#if qStroika_Platform_MacOS
            // macOS has no SIOCGIFHWADDR (as Linux uses above): the hardware address is the interface's AF_LINK entry
            if (optional<String> mac = GetHardwareAddress_ (p->ifa_addr)) {
                newInterface.fHardwareAddress = mac;
            }
#endif
            results.Add (newInterface);
        }
        return results;
    }
}
#endif

#if qStroika_Platform_Windows
namespace {
    /* 
     * This DLL is apparently only available if the Wireless Lan Service feature is installed
     *  (see https://forum.kodi.tv/showthread.php?tid=333721&pid=2751888#pid2751888)
     * It is also missing from the docker image mcr.microsoft.com/windows/servercore:ltsc2019.
     * So don't statically link since that caused the whole app to not load. Instead, load the DLL conditionally.
     *
     *      \note switched to this helper class from #pragma comment(lib, "wlanapi.lib") in Stroika v2.1a6, to avoid dependency on
     *            that DLL (not met by simple docker containers).
     */
    struct WLANAPI_ {
        WLANAPI_ ()
            : fDLL{::LoadLibrary (_T ("wlanapi.dll"))}
        {
            Execution::ThrowIfNull (fDLL);
            fWlanOpenHandle = (DWORD (WINAPI*) (_In_ DWORD dwClientVersion, _Reserved_ PVOID pReserved, _Out_ PDWORD pdwNegotiatedVersion,
                                                _Out_ PHANDLE phClientHandle)) (::GetProcAddress (fDLL, "WlanOpenHandle"));
            fWlanCloseHandle =
                (DWORD (WINAPI*) (_In_ HANDLE hClientHandle, _Reserved_ PVOID pReserved)) (::GetProcAddress (fDLL, "WlanCloseHandle"));
            fWlanFreeMemory = (DWORD (WINAPI*) (_In_ PVOID pMemory)) (::GetProcAddress (fDLL, "WlanFreeMemory"));
            fWlanEnumInterfaces =
                (DWORD (WINAPI*) (_In_ HANDLE hClientHandle, _Reserved_ PVOID pReserved,
                                  _Outptr_ PWLAN_INTERFACE_INFO_LIST * ppInterfaceList)) (::GetProcAddress (fDLL, "WlanEnumInterfaces"));
            fWlanQueryInterface =
                (DWORD (WINAPI*) (_In_ HANDLE hClientHandle, _In_ CONST ::GUID * pInterfaceGuid, _In_ WLAN_INTF_OPCODE OpCode,
                                  _Reserved_ PVOID pReserved, _Out_ PDWORD pdwDataSize, _Outptr_result_bytebuffer_ (*pdwDataSize) PVOID * ppData,
                                  _Out_opt_ PWLAN_OPCODE_VALUE_TYPE pWlanOpcodeValueType)) (::GetProcAddress (fDLL, "WlanQueryInterface"));
            fWlanGetNetworkBssList =
                (DWORD (WINAPI*) (_In_ HANDLE hClientHandle, _In_ CONST ::GUID * pInterfaceGuid, _In_opt_ CONST PDOT11_SSID pDot11Ssid,
                                  _In_ DOT11_BSS_TYPE dot11BssType, _In_ BOOL bSecurityEnabled, _Reserved_ PVOID pReserved,
                                  _Outptr_ PWLAN_BSS_LIST * ppWlanBssList)) (::GetProcAddress (fDLL, "WlanGetNetworkBssList"));
        }
        WLANAPI_ (const WLANAPI_&) = delete;
        ~WLANAPI_ ()
        {
            if (fDLL != nullptr) {
                Verify (::FreeLibrary (fDLL));
            }
        }
        HINSTANCE fDLL;
        DWORD (WINAPI* fWlanOpenHandle)
        (_In_ DWORD dwClientVersion, _Reserved_ PVOID pReserved, _Out_ PDWORD pdwNegotiatedVersion, _Out_ PHANDLE phClientHandle) = nullptr;
        DWORD (WINAPI* fWlanCloseHandle)
        (_In_ HANDLE hClientHandle, _Reserved_ PVOID pReserved) = nullptr;
        DWORD (WINAPI* fWlanFreeMemory)
        (_In_ PVOID pMemory) = nullptr;
        DWORD (WINAPI* fWlanEnumInterfaces)
        (_In_ HANDLE hClientHandle, _Reserved_ PVOID pReserved, _Outptr_ PWLAN_INTERFACE_INFO_LIST* ppInterfaceList) = nullptr;
        DWORD (WINAPI* fWlanQueryInterface)
        (_In_ HANDLE hClientHandle, _In_ CONST ::GUID* pInterfaceGuid, _In_ WLAN_INTF_OPCODE OpCode, _Reserved_ PVOID pReserved, _Out_ PDWORD pdwDataSize,
         _Outptr_result_bytebuffer_ (*pdwDataSize) PVOID* ppData, _Out_opt_ PWLAN_OPCODE_VALUE_TYPE pWlanOpcodeValueType) = nullptr;
        DWORD (WINAPI* fWlanGetNetworkBssList)
        (_In_ HANDLE hClientHandle, _In_ CONST ::GUID* pInterfaceGuid, _In_opt_ CONST PDOT11_SSID pDot11Ssid, _In_ DOT11_BSS_TYPE dot11BssType,
         _In_ BOOL bSecurityEnabled, _Reserved_ PVOID pReserved, _Outptr_ PWLAN_BSS_LIST* ppWlanBssList) = nullptr;
    };

    /*
     *  Each Wi-Fi interface's WirelessInfo, by its GUID, from the WLAN API - none where there is no WLAN API to ask: no wlanapi.dll
     *  (as in a Windows Server Core docker image), or the WLAN service (WLAN AutoConfig) not running. Each failure to ask it goes to
     *  options (@see QueryDetails_) - with the interface's ID, or nullopt where the WLAN API cannot list its interfaces - and leaves
     *  out what it would have given.
     */
    Mapping<Common::GUID, WirelessInfoPlus_> GetInterfaces_Windows_WirelessInfo_ (const SystemInterfacesMgr::Options& options)
    {
        using WirelessInfo = Interface::WirelessInfo;
        Mapping<Common::GUID, WirelessInfoPlus_> results;

        static unique_ptr<WLANAPI_> sWlanAPI_;
        static once_flag            sOnceFlag_;
        call_once (sOnceFlag_, [&] () { IgnoreExceptionsForCall (sWlanAPI_ = make_unique<WLANAPI_> ()) });

        if (sWlanAPI_) {
            HANDLE                  hClient      = nullptr;
            DWORD                   dwCurVersion = 0;
            DWORD                   opened       = sWlanAPI_->fWlanOpenHandle (2, nullptr, &dwCurVersion, &hClient);
            [[maybe_unused]] auto&& cleanup1     = Execution::Finally ([&] () noexcept {
                if (hClient != nullptr) {
                    sWlanAPI_->fWlanCloseHandle (hClient, nullptr);
                }
            });
            if (opened == ERROR_SERVICE_NOT_ACTIVE) {
                return results; // the WLAN service is not running (normal on a server): no WLAN API to ask
            }

            PWLAN_INTERFACE_INFO_LIST pIfList  = nullptr;
            [[maybe_unused]] auto&&   cleanup2 = Execution::Finally ([&] () noexcept {
                if (pIfList != nullptr) {
                    sWlanAPI_->fWlanFreeMemory (pIfList);
                }
            });
            if (not QueryDetails_ (options, nullopt, "WlanOpenHandle or WlanEnumInterfaces", [&] () {
                    Execution::Platform::Windows::ThrowIfNotERROR_SUCCESS (opened);
                    Execution::Platform::Windows::ThrowIfNotERROR_SUCCESS (sWlanAPI_->fWlanEnumInterfaces (hClient, nullptr, &pIfList));
                })) {
                return results;
            }

            //
            // pConnectInfo lives outside the loop, as in the example in
            //      https://docs.microsoft.com/en-us/windows/win32/api/wlanapi/nf-wlanapi-wlanqueryinterface
            // (scoped inside the loop, ASAN reported errors on Windows). Each WlanQueryInterface call allocates a new buffer
            // into it, so the last one is freed before each call, and the final one at the end.
            //
            PWLAN_CONNECTION_ATTRIBUTES pConnectInfo{};
            [[maybe_unused]] auto&&     cleanup3 = Execution::Finally ([&] () noexcept {
                if (pConnectInfo != nullptr) {
                    sWlanAPI_->fWlanFreeMemory (pConnectInfo);
                }
            });

            for (DWORD i = 0; i < pIfList->dwNumberOfItems; ++i) {
                PWLAN_INTERFACE_INFO pIfInfo = (WLAN_INTERFACE_INFO*)&pIfList->InterfaceInfo[i];
                WirelessInfoPlus_    wInfo;
                Common::GUID         interfaceGUID{pIfInfo->InterfaceGuid};
                // as the listing names the interface: Interface::fInterfaceID is its AdapterName - the GUID, upper case, in braces
                const Interface::SystemIDType interfaceID = "{"sv + interfaceGUID.As<String> ().ToUpperCase () + "}"sv;

                auto mapState = [] (WLAN_INTERFACE_STATE s) -> WirelessInfo::State {
                    switch (s) {
                        case wlan_interface_state_not_ready:
                            return WirelessInfo::State::eNotReady;
                        case wlan_interface_state_connected:
                            return WirelessInfo::State::eConnected;
                        case wlan_interface_state_ad_hoc_network_formed:
                            return WirelessInfo::State::eAdHocNetworkFormed;
                        case wlan_interface_state_disconnecting:
                            return WirelessInfo::State::eDisconnecting;
                        case wlan_interface_state_disconnected:
                            return WirelessInfo::State::eDisconnected;
                        case wlan_interface_state_associating:
                            return WirelessInfo::State::eAssociating;
                        case wlan_interface_state_discovering:
                            return WirelessInfo::State::eDiscovering;
                        case wlan_interface_state_authenticating:
                            return WirelessInfo::State::eAuthenticating;
                        default:
                            DbgTrace ("Unknown state {}"_f, static_cast<int> (s));
                            return WirelessInfo::State::eUnknown;
                    }
                };

                wInfo.fState = mapState (pIfInfo->isState);

                // If interface state is connected, call WlanQueryInterface to get current connection attributes - which since
                // Windows 11 24H2 it gives only an app with location access
                if (pIfInfo->isState == wlan_interface_state_connected and QueryDetails_ (options, interfaceID, "WlanQueryInterface", [&] () {
                        if (pConnectInfo != nullptr) {
                            sWlanAPI_->fWlanFreeMemory (pConnectInfo);
                            pConnectInfo = nullptr;
                        }
                        DWORD                  connectInfoSize = sizeof (WLAN_CONNECTION_ATTRIBUTES);
                        WLAN_OPCODE_VALUE_TYPE opCode          = wlan_opcode_value_type_invalid;
                        Execution::Platform::Windows::ThrowIfNotERROR_SUCCESS (
                            sWlanAPI_->fWlanQueryInterface (hClient, &pIfInfo->InterfaceGuid, wlan_intf_opcode_current_connection, nullptr,
                                                            &connectInfoSize, (PVOID*)&pConnectInfo, &opCode));
                    })) {
                    if (pConnectInfo->isState != pIfInfo->isState) {
                        DbgTrace ("Not sure how these can differ (except for race condition) - but if they do, maybe worth looking into"_f);
                    }

                    auto mapConnectionMode = [] (WLAN_CONNECTION_MODE s) -> WirelessInfo::ConnectionMode {
                        switch (s) {
                            case wlan_connection_mode_profile:
                                return WirelessInfo::ConnectionMode::eProfile;
                            case wlan_connection_mode_temporary_profile:
                                return WirelessInfo::ConnectionMode::eTemporaryProfile;
                            case wlan_connection_mode_discovery_secure:
                                return WirelessInfo::ConnectionMode::eDiscoverSecure;
                            case wlan_connection_mode_discovery_unsecure:
                                return WirelessInfo::ConnectionMode::eDiscoverInsecure;
                            case wlan_connection_mode_auto:
                                return WirelessInfo::ConnectionMode::eAuto;
                            case wlan_connection_mode_invalid:
                                return WirelessInfo::ConnectionMode::eInvalid;
                            default:
                                DbgTrace ("Unknown connection mode {}"_f, static_cast<int> (s));
                                return WirelessInfo::ConnectionMode::eUnknown;
                        }
                    };
                    wInfo.fConnectionMode = mapConnectionMode (pConnectInfo->wlanConnectionMode);
                    wInfo.fProfileName    = pConnectInfo->strProfileName;

                    //Association Attributes for this connection
                    if (pConnectInfo->wlanAssociationAttributes.dot11Ssid.uSSIDLength != 0) {
                        wInfo.fSSID = SSIDToString_ (span{reinterpret_cast<const char*> (pConnectInfo->wlanAssociationAttributes.dot11Ssid.ucSSID),
                                                          pConnectInfo->wlanAssociationAttributes.dot11Ssid.uSSIDLength});
                    }

                    auto mapBSSType = [] (DOT11_BSS_TYPE s) -> WirelessInfo::BSSType {
                        switch (s) {
                            case dot11_BSS_type_infrastructure:
                                return WirelessInfo::BSSType::eInfrastructure;
                            case dot11_BSS_type_independent:
                                return WirelessInfo::BSSType::eIndependent;
                            case dot11_BSS_type_any:
                                return WirelessInfo::BSSType::eAny;
                            default:
                                DbgTrace ("Unknown BSS mode {}"_f, static_cast<int> (s));
                                return WirelessInfo::BSSType::eUnknown;
                        }
                    };
                    wInfo.fBSSType = mapBSSType (pConnectInfo->wlanAssociationAttributes.dot11BssType);

                    wInfo.fMACAddress = PrintMacAddr_ (std::begin (pConnectInfo->wlanAssociationAttributes.dot11Bssid),
                                                       std::end (pConnectInfo->wlanAssociationAttributes.dot11Bssid));

                    // the access point's signal strength: its BSSID's entry in the interface's list of the network's access points -
                    // which, like the connection, needs location access
                    PWLAN_BSS_LIST          bssList  = nullptr;
                    [[maybe_unused]] auto&& cleanup4 = Execution::Finally ([&] () noexcept {
                        if (bssList != nullptr) {
                            sWlanAPI_->fWlanFreeMemory (bssList);
                        }
                    });
                    if (sWlanAPI_->fWlanGetNetworkBssList != nullptr and QueryDetails_ (options, interfaceID, "WlanGetNetworkBssList", [&] () {
                            Execution::Platform::Windows::ThrowIfNotERROR_SUCCESS (sWlanAPI_->fWlanGetNetworkBssList (
                                hClient, &pIfInfo->InterfaceGuid, &pConnectInfo->wlanAssociationAttributes.dot11Ssid,
                                pConnectInfo->wlanAssociationAttributes.dot11BssType, pConnectInfo->wlanSecurityAttributes.bSecurityEnabled,
                                nullptr, &bssList));
                        })) {
                        const WLAN_BSS_ENTRY* entries = bssList->wlanBssEntries; // dwNumberOfItems of them
                        for (DWORD b = 0; b < bssList->dwNumberOfItems; ++b) {
                            if (::memcmp (entries[b].dot11Bssid, pConnectInfo->wlanAssociationAttributes.dot11Bssid, sizeof (DOT11_MAC_ADDRESS)) == 0) {
                                wInfo.fSignalStrength = entries[b].lRssi;
                                break;
                            }
                        }
                    }

                    auto mapPhysicalConnectionType = [] (DOT11_PHY_TYPE s) -> WirelessInfo::PhysicalConnectionType {
                        // Wi-Fi 7's value by number: only newer Windows SDKs name it (10.0.26100 on)
                        switch (static_cast<int> (s)) {
                            case dot11_phy_type_unknown:
                                return WirelessInfo::PhysicalConnectionType::eUnknown;
                            case dot11_phy_type_fhss:
                                return WirelessInfo::PhysicalConnectionType::eFHSS;
                            case dot11_phy_type_dsss:
                                return WirelessInfo::PhysicalConnectionType::eDSSS;
                            case dot11_phy_type_irbaseband:
                                return WirelessInfo::PhysicalConnectionType::eIRBaseBand;
                            case dot11_phy_type_ofdm:
                                return WirelessInfo::PhysicalConnectionType::e80211a;
                            case dot11_phy_type_hrdsss:
                                return WirelessInfo::PhysicalConnectionType::e80211b;
                            case dot11_phy_type_erp:
                                return WirelessInfo::PhysicalConnectionType::e80211g;
                            case dot11_phy_type_ht:
                                return WirelessInfo::PhysicalConnectionType::e80211n;
                            case dot11_phy_type_vht:
                                return WirelessInfo::PhysicalConnectionType::e80211ac;
                            case dot11_phy_type_dmg:
                                return WirelessInfo::PhysicalConnectionType::e80211ad;
                            case dot11_phy_type_he:
                                return WirelessInfo::PhysicalConnectionType::e80211ax;
                            case 11: // dot11_phy_type_eht
                                return WirelessInfo::PhysicalConnectionType::e80211be;
                            default:
                                DbgTrace ("Unknown DOT11_PHY_TYPE {}"_f, static_cast<int> (s));
                                return WirelessInfo::PhysicalConnectionType::eUnknown;
                        }
                    };
                    wInfo.fPhysicalConnectionType = mapPhysicalConnectionType (pConnectInfo->wlanAssociationAttributes.dot11PhyType);

                    wInfo.fSignalQuality = pConnectInfo->wlanAssociationAttributes.wlanSignalQuality;

                    {
                        const ULONG kMagicFactor_{1000}; // empirical, so we get same answers from IP_ADAPTER_ADDRESSES_LH::TransmitLinkSpeed
                        wInfo.fTransmitSpeedBaud    = pConnectInfo->wlanAssociationAttributes.ulTxRate * kMagicFactor_;
                        wInfo.fReceiveLinkSpeedBaud = pConnectInfo->wlanAssociationAttributes.ulRxRate * kMagicFactor_;
                    }

                    wInfo.fSecurityEnabled = pConnectInfo->wlanSecurityAttributes.bSecurityEnabled;
                    wInfo.f8021XEnabled    = pConnectInfo->wlanSecurityAttributes.bOneXEnabled;
                    auto mapAuthAlgorithm  = [] (DOT11_AUTH_ALGORITHM s) -> WirelessInfo::AuthAlgorithm {
                        // WPA3's values by number: only newer Windows SDKs name them (10.0.19041 on; DOT11_AUTH_ALGO_WPA3_ENT
                        // only for NTDDI_WIN10_FE on)
                        switch (static_cast<int> (s)) {
                            case DOT11_AUTH_ALGO_80211_OPEN:
                                return WirelessInfo::AuthAlgorithm::eOpen;
                            case DOT11_AUTH_ALGO_80211_SHARED_KEY:
                                return WirelessInfo::AuthAlgorithm::ePresharedKey;
                            case DOT11_AUTH_ALGO_WPA:
                                return WirelessInfo::AuthAlgorithm::eWPA;
                            case DOT11_AUTH_ALGO_WPA_PSK:
                                return WirelessInfo::AuthAlgorithm::eWPA_PSK;
                            case DOT11_AUTH_ALGO_WPA_NONE:
                                return WirelessInfo::AuthAlgorithm::eWPA_NONE;
                            case DOT11_AUTH_ALGO_RSNA:
                                return WirelessInfo::AuthAlgorithm::eRSNA;
                            case DOT11_AUTH_ALGO_RSNA_PSK:
                                return WirelessInfo::AuthAlgorithm::eRSNA_PSK;
                            case 8: // DOT11_AUTH_ALGO_WPA3
                                return WirelessInfo::AuthAlgorithm::eWPA3_ENT_192;
                            case 9: // DOT11_AUTH_ALGO_WPA3_SAE
                                return WirelessInfo::AuthAlgorithm::eWPA3_SAE;
                            case 10: // DOT11_AUTH_ALGO_OWE
                                return WirelessInfo::AuthAlgorithm::eOWE;
                            case 11: // DOT11_AUTH_ALGO_WPA3_ENT
                                return WirelessInfo::AuthAlgorithm::eWPA3_ENT;
                            default:
                                DbgTrace ("Unknown AuthAlgorithm {}"_f, static_cast<int> (s));
                                return WirelessInfo::AuthAlgorithm::eUnknown;
                        }
                    };
                    wInfo.fAuthAlgorithm = mapAuthAlgorithm (pConnectInfo->wlanSecurityAttributes.dot11AuthAlgorithm);

                    auto mapCipher = [] (DOT11_CIPHER_ALGORITHM s) -> String {
                        switch (s) {
                            case DOT11_CIPHER_ALGO_NONE:
                                return "None"sv;
                            case DOT11_CIPHER_ALGO_WEP40:
                                return "WEP-40"sv;
                            case DOT11_CIPHER_ALGO_TKIP:
                                return "TKIP"sv;
                            case DOT11_CIPHER_ALGO_CCMP:
                                return "CCMP"sv;
                            case DOT11_CIPHER_ALGO_WEP104:
                                return "WEP-104"sv;
                            case DOT11_CIPHER_ALGO_WEP:
                                return "WEP"sv;
                            default:
                                return "{}"_f(static_cast<int> (s));
                        }
                    };
                    wInfo.fCipher = mapCipher (pConnectInfo->wlanSecurityAttributes.dot11CipherAlgorithm);
                }
                results.Add (interfaceGUID, wInfo);
            }
        }

        return results;
    }

    /*
     *  The VLAN ID each network adapter's driver tags its frames with, by the adapter's GUID (its AdapterName) - for those whose
     *  driver does. GetAdaptersAddresses does not say; each adapter's driver settings in the registry do, as Get-NetAdapter shows
     *  them (and any user may read them):
     *      o   VlanID ("VLAN ID" among the adapter's advanced properties) - 0 for none.
     *      o   *PriorityVLANTag ("Packet Priority & VLAN"), where the driver has it: 2 or 3 if VLAN tagging is on.
     */
    Mapping<Common::GUID, uint16_t> GetInterfaces_Windows_VLANIDs_ ()
    {
        Mapping<Common::GUID, uint16_t> results;
        // the network adapters' device class: a subkey for each adapter's driver settings (0000, 0001, ...)
        HKEY adapters{};
        if (::RegOpenKeyExW (HKEY_LOCAL_MACHINE, LR"(SYSTEM\CurrentControlSet\Control\Class\{4d36e972-e325-11ce-bfc1-08002be10318})", 0,
                             KEY_READ, &adapters) != ERROR_SUCCESS) {
            return results;
        }
        [[maybe_unused]] auto&& cleanup = Execution::Finally ([adapters] () noexcept { ::RegCloseKey (adapters); });
        // a value in one adapter's subkey, as a number: an advanced property is a string ("10"), but a driver may keep a DWORD
        auto readNumber = [&] (const wchar_t* subKey, const wchar_t* valueName) -> optional<unsigned long> {
            DWORD   type{};
            wchar_t buf[32]{};
            DWORD   bufSize = sizeof (buf); // RegGetValueW NUL-terminates a string it returns
            if (::RegGetValueW (adapters, subKey, valueName, RRF_RT_REG_SZ | RRF_RT_REG_DWORD, &type, buf, &bufSize) != ERROR_SUCCESS) {
                return nullopt;
            }
            if (type == REG_DWORD) {
                DWORD n;
                ::memcpy (&n, buf, sizeof (n));
                return n;
            }
            wchar_t*      end = nullptr;
            unsigned long n   = ::wcstoul (buf, &end, 10);
            return end != buf ? optional<unsigned long>{n} : nullopt;
        };
        try {
            Stroika_ATTRIBUTE_INDETERMINATE wchar_t subKey[256];
            for (DWORD i = 0;; ++i) {
                DWORD   subKeyLen = static_cast<DWORD> (std::size (subKey));
                LSTATUS r         = ::RegEnumKeyExW (adapters, i, subKey, &subKeyLen, nullptr, nullptr, nullptr, nullptr);
                if (r == ERROR_NO_MORE_ITEMS) {
                    break;
                }
                if (r != ERROR_SUCCESS) {
                    continue;
                }
                optional<unsigned long> vlanID = readNumber (subKey, L"VlanID");
                if (not vlanID or *vlanID == 0 or *vlanID > 4094) {
                    continue;
                }
                if (optional<unsigned long> tagging = readNumber (subKey, L"*PriorityVLANTag"); tagging and *tagging != 2 and *tagging != 3) {
                    continue;
                }
                wchar_t adapterGUID[64]{};
                DWORD   adapterGUIDSize = sizeof (adapterGUID);
                if (::RegGetValueW (adapters, subKey, L"NetCfgInstanceId", RRF_RT_REG_SZ, nullptr, adapterGUID, &adapterGUIDSize) == ERROR_SUCCESS) {
                    results.Add (Common::GUID{String{adapterGUID}}, static_cast<uint16_t> (*vlanID));
                }
            }
        }
        catch (...) {
            // a NetCfgInstanceId that is not a GUID - never seen: the VLANs not yet found are left unknown
            DbgTrace ("GetInterfaces_Windows_VLANIDs_: {}"_f, current_exception ());
        }
        return results;
    }

    InterfacesByID GetInterfaces_Windows_ (const SystemInterfacesMgr::Options& options)
    {
        const Mapping<Common::GUID, uint16_t>          vlanIDs            = GetInterfaces_Windows_VLANIDs_ ();
        const Mapping<Common::GUID, WirelessInfoPlus_> wirelessInfo2Merge = GetInterfaces_Windows_WirelessInfo_ (options);

        InterfacesByID            results;
        ULONG                     flags  = GAA_FLAG_INCLUDE_PREFIX | GAA_FLAG_INCLUDE_GATEWAYS;
        ULONG                     family = AF_UNSPEC; // Both IPv4 and IPv6 addresses
        Memory::StackBuffer<byte> buf;
    Again:
        ULONG                 ulOutBufLen = static_cast<ULONG> (buf.GetSize ());
        PIP_ADAPTER_ADDRESSES pAddresses  = reinterpret_cast<PIP_ADAPTER_ADDRESSES> (buf.begin ());
        // NB: we use GetAdapaterAddresses () instead of GetInterfaceInfo  () so we get non-ipv4 addresses
        //
        // Note also: calling GetAdaptersAddresses () produces about 10 "Invalid parameter passed to C runtime function" lines in the debugger.
        //      @see https://developercommunity.visualstudio.com/content/problem/363323/getadaptersaddresses-invalid-parameter-passed-to-c.html
        //
        DWORD dwRetVal = ::GetAdaptersAddresses (family, flags, nullptr, pAddresses, &ulOutBufLen);
        if (dwRetVal == NO_ERROR) {
            for (PIP_ADAPTER_ADDRESSES currAddresses = pAddresses; currAddresses != nullptr; currAddresses = currAddresses->Next) {
                String    adapterName{String::FromNarrowSDKString (currAddresses->AdapterName)};
                Interface newInterface     = results.LookupValue (adapterName);
                newInterface.fInterfaceID  = adapterName;
                newInterface.fFriendlyName = currAddresses->FriendlyName;
                newInterface.fDescription  = currAddresses->Description;

                static constexpr Common::GUID kZeroGUID_{};
                if (memcmp (&currAddresses->NetworkGuid, &kZeroGUID_, sizeof (kZeroGUID_)) != 0) {
                    newInterface.fNetworkGUID = currAddresses->NetworkGuid;
                }
                switch (currAddresses->IfType) {
                    case IF_TYPE_SOFTWARE_LOOPBACK:
                        newInterface.fType = Interface::Type::eLoopback;
                        break;
                    case IF_TYPE_ETHERNET_CSMACD:
                        newInterface.fType = Interface::Type::eEthernet;
                        break;
                    case IF_TYPE_IEEE80211:
                        newInterface.fType = Interface::Type::eWiFi;
                        break;
                    case IF_TYPE_WWANPP:
                    case IF_TYPE_WWANPP2:
                        newInterface.fType = Interface::Type::eCellular;
                        break;
                    case IF_TYPE_PPP: // a connection of Windows' own VPN client, PPPoE, dial-up
                        newInterface.fType = Interface::Type::ePPP;
                        break;
                    case IF_TYPE_PROP_VIRTUAL: // an IP-only adapter, as Wintun's (WireGuard's, Tailscale's) are
                        newInterface.fType = Interface::Type::eTunnel;
                        break;
                    default:
                        DbgTrace ("Treating unknown currAddresses->IfType = {} type as eOther"_f, currAddresses->IfType);
                        newInterface.fType = Interface::Type::eOther;
                        break;
                }
                if (currAddresses->TunnelType != TUNNEL_TYPE_NONE) {
                    if (newInterface.fType) {
                        DbgTrace ("overwriting type {} with tunneltype"_f, newInterface.fType);
                    }
                    newInterface.fType = Interface::Type::eTunnel;
                }
                switch (currAddresses->OperStatus) {
                    case IfOperStatusUp:
                        newInterface.fStatus = Memory::NullCoalesce (newInterface.fStatus) +
                                               Set<Interface::Status> ({Interface::Status::eConnected, Interface::Status::eRunning});
                        break;
                    case IfOperStatusDown:
                        newInterface.fStatus = Memory::NullCoalesce (newInterface.fStatus); // keep any existing status values, but don't leave unknown
                        break;
                    case IfOperStatusDormant:
                    case IfOperStatusLowerLayerDown:
                        // Not sure about either of these - based on docs in https://msdn.microsoft.com/en-us/library/windows/hardware/ff553790(v=vs.85).aspx - not super clear
                        newInterface.fStatus = Memory::NullCoalesce (newInterface.fStatus) + Set<Interface::Status> ({Interface::Status::eConnected});
                        break;
                    default:
                        // Don't know how to interpret the other status states
                        DbgTrace ("ignoring unrecognized status: {}"_f, static_cast<int> (currAddresses->OperStatus));
                        break;
                }
                for (PIP_ADAPTER_UNICAST_ADDRESS pu = currAddresses->FirstUnicastAddress; pu != nullptr; pu = pu->Next) {
                    SocketAddress sa{pu->Address};
                    if (sa.IsInternetAddress ()) {
                        newInterface.fBindings.fAddressRanges.Add (
                            pu->OnLinkPrefixLength == 255 ? sa.GetInternetAddress () : CIDR{sa.GetInternetAddress (), pu->OnLinkPrefixLength});
                        newInterface.fBindings.fAddresses.Add (sa.GetInternetAddress ());
                    }
                }
                for (PIP_ADAPTER_ANYCAST_ADDRESS pa = currAddresses->FirstAnycastAddress; pa != nullptr; pa = pa->Next) {
                    SocketAddress sa{pa->Address};
                    if (sa.IsInternetAddress ()) {
                        newInterface.fBindings.fAddressRanges.Add (sa.GetInternetAddress ());
                        newInterface.fBindings.fAddresses.Add (sa.GetInternetAddress ());
                    }
                }
                // not FirstMulticastAddress: those are the groups joined (by any process), not this interface's addresses
                for (PIP_ADAPTER_GATEWAY_ADDRESS_LH pa = currAddresses->FirstGatewayAddress; pa != nullptr; pa = pa->Next) {
                    SocketAddress sa{pa->Address};
                    if (sa.IsInternetAddress ()) {
                        auto gws = newInterface.fGateways.value_or (Containers::Sequence<InternetAddress>{});
                        if (not gws.Contains (sa.GetInternetAddress ())) {
                            gws += sa.GetInternetAddress ();
                            newInterface.fGateways = gws;
                        }
                    }
                }
                for (PIP_ADAPTER_DNS_SERVER_ADDRESS_XP pa = currAddresses->FirstDnsServerAddress; pa != nullptr; pa = pa->Next) {
                    SocketAddress sa{pa->Address};
                    if (sa.IsInternetAddress ()) {
                        auto ds = newInterface.fDNSServers.value_or (Containers::Sequence<InternetAddress>{});
                        if (not ds.Contains (sa.GetInternetAddress ())) {
                            ds += sa.GetInternetAddress ();
                            newInterface.fDNSServers = ds;
                        }
                    }
                }
                // where it leads (@see Interface::fHostInternal): Hyper-V's and VirtualBox's virtual Ethernet adapters link the host
                // to its own VMs and containers (but for a Hyper-V external switch's, described just as an internal switch's is:
                // GetAll counts it as leading off the host, by the default gateway it holds)
                if (newInterface.fType == Interface::Type::eLoopback) {
                    newInterface.fHostInternal = true;
                }
                else if (newInterface.fType == Interface::Type::eEthernet and
                         (newInterface.fDescription->Contains ("VirtualBox Host-Only Ethernet Adapter"sv) or
                          newInterface.fDescription->Contains ("Hyper-V Virtual Ethernet Adapter"sv))) {
                    newInterface.fHostInternal = true;
                }
                else if (newInterface.fType != Interface::Type::eOther) {
                    newInterface.fHostInternal = false;
                }
                if (currAddresses->IfIndex != 0) {
                    newInterface.fIndex = InterfaceIndex{static_cast<unsigned int> (currAddresses->IfIndex)};
                }
                else if (currAddresses->Ipv6IfIndex != 0) {
                    newInterface.fIndex = InterfaceIndex{static_cast<unsigned int> (currAddresses->Ipv6IfIndex)}; // an interface with no IPv4
                }
                if (currAddresses->PhysicalAddressLength == 6) {
                    newInterface.fHardwareAddress = PrintMacAddr_ (currAddresses->PhysicalAddress, currAddresses->PhysicalAddress + 6);
                }
                if (optional<uint16_t> vlanID = vlanIDs.Lookup (newInterface.fInterfaceID)) {
                    newInterface.fVLANInfo = Interface::VLANInfo{.fID = *vlanID};
                }

#if (NTDDI_VERSION >= NTDDI_WIN6)
                newInterface.fTransmitSpeedBaud    = currAddresses->TransmitLinkSpeed;
                newInterface.fReceiveLinkSpeedBaud = currAddresses->ReceiveLinkSpeed;
#endif

                if (newInterface.fType == Interface::Type::eWiFi) {
                    if (auto owinfo = wirelessInfo2Merge.Lookup (newInterface.fInterfaceID)) {
                        newInterface.fWirelessInfo = *owinfo;
                        // GetAdaptersAddresses' speeds where it has them; the two need not agree - each is a snapshot of a rate
                        // the driver changes from moment to moment, and the WLAN API's was read moments earlier
                        newInterface.fTransmitSpeedBaud = Memory::NullCoalesce (newInterface.fTransmitSpeedBaud, owinfo->fTransmitSpeedBaud);
                        newInterface.fReceiveLinkSpeedBaud = Memory::NullCoalesce (newInterface.fReceiveLinkSpeedBaud, owinfo->fReceiveLinkSpeedBaud);
                    }
                    else {
                        // This happens for down/wifi-direct interfaces
                        // no biggie.
                        // DbgTrace ("Oops - didn't find wireless interface we should have: {}, avail-keys={}"_f, newInterface.fInterfaceID, wirelessInfo2Merge.Keys ());
                    }
                }
                else {
                    WeakAssert (not wirelessInfo2Merge.ContainsKey (newInterface.fInterfaceID));
                }
                if constexpr (USE_NOISY_TRACE_IN_THIS_MODULE_) {
                    DbgTrace ("newInterface={}"_f, newInterface);
                }
                results.Add (newInterface);
            }
        }
        else if (dwRetVal == ERROR_BUFFER_OVERFLOW) {
            buf.GrowToSize_uninitialized (ulOutBufLen);
            goto Again;
        }
        else if (dwRetVal == ERROR_NO_DATA) {
            DbgTrace ("There are no network adapters enabled on the local system"_f);
        }
        else {
            Execution::ThrowSystemErrNo (dwRetVal);
        }

        if constexpr (USE_NOISY_TRACE_IN_THIS_MODULE_) {
            DbgTrace ("returning {}"_f, results);
        }
        return results;
    }
}
#endif

/*
 ********************************************************************************
 ************************* Network::SystemInterfacesMgr *************************
 ********************************************************************************
 */

InterfacesByID SystemInterfacesMgr::GetAll ()
{
#if USE_NOISY_TRACE_IN_THIS_MODULE_
    Debug::TraceContextBumper ctx{"SystemInterfacesMgr::GetAll"};
#endif
#if qStroika_Platform_POSIX
    InterfacesByID results = GetInterfaces_POSIX_ (fOptions_);
#elif qStroika_Platform_Windows
    InterfacesByID results = GetInterfaces_Windows_ (fOptions_);
#else
    AssertNotImplemented ();
#endif
    // an interface holding a default gateway is the host's way out, whatever carries it (@see Interface::fHostInternal)
    for (Interface i : InterfacesByID{results}) {
        if (i.fGateways and i.fHostInternal != false) {
            i.fHostInternal = false;
            results.Add (i);
        }
    }
    if constexpr (USE_NOISY_TRACE_IN_THIS_MODULE_) {
        DbgTrace ("returning {}"_f, results);
    }
    return results;
}

optional<Interface> SystemInterfacesMgr::GetById (const Interface::SystemIDType& interfaceID)
{
    // @todo - a much more efficent implementation - maybe good enuf to use caller staleness cache with a few seconds staleness
    return GetAll ().Lookup (interfaceID);
}

optional<Interface> SystemInterfacesMgr::GetContainingAddress (const InternetAddress& ia)
{
#if USE_NOISY_TRACE_IN_THIS_MODULE_
    Debug::TraceContextBumper ctx{"Network::GetContainingAddress"};
#endif
    // @todo - a much more efficent implementation - maybe good enuf to use caller staleness cache with a few seconds staleness
    for (const Interface& i : GetAll ()) {
        if (i.fBindings.fAddressRanges.Any ([&ia] (CIDR c) { return c.GetRange ().Contains (ia); })) {
            if constexpr (USE_NOISY_TRACE_IN_THIS_MODULE_) {
                DbgTrace ("found interface {}"_f, i.fInterfaceID);
            }
            return i;
        }
    }
    if constexpr (USE_NOISY_TRACE_IN_THIS_MODULE_) {
        DbgTrace ("no interface contains {}"_f, ia);
    }
    return nullopt;
}

/*
 ********************************************************************************
 ********************** Network::GetLocalAddressToReach *************************
 ********************************************************************************
 */

optional<InternetAddress> Network::GetLocalAddressToReach (const SocketAddress& peer)
{
    Require (peer.IsInternetAddress ());
    // connect () needs a port (Windows refuses 0), but any will do: connecting a UDP socket sends nothing - it only looks up
    // the route, which fixes the local address. Keep an IPv6 peer's scope id (needed for a link-local one).
    SocketAddress usePeer = peer;
    if (peer.GetPort () == 0) {
        constexpr PortType kAnyPort_ = 9; // 'discard'
        if (peer.GetAddressFamily () == SocketAddress::INET6) {
            sockaddr_in6 withPort  = SocketAddress{peer.GetInternetAddress (), kAnyPort_}.As<sockaddr_in6> ();
            withPort.sin6_scope_id = peer.As<sockaddr_in6> ().sin6_scope_id;
            usePeer                = SocketAddress{withPort};
        }
        else {
            usePeer = SocketAddress{peer.GetInternetAddress (), kAnyPort_};
        }
    }
    try {
        ConnectionlessSocket::Ptr s  = ConnectionlessSocket::New (usePeer.GetAddressFamily (), Socket::DGRAM);
        sockaddr_storage          ss = usePeer.As<sockaddr_storage> ();
        if (::connect (s.GetNativeSocket (), reinterpret_cast<const sockaddr*> (&ss), static_cast<int> (usePeer.GetRequiredSize ())) != 0) {
            return nullopt; // no route to peer
        }
        if (optional<SocketAddress> local = s.GetLocalAddress (); local and local->IsInternetAddress ()) {
            return local->GetInternetAddress ();
        }
    }
    catch (...) {
        DbgTrace ("GetLocalAddressToReach ({}) failed: {}"_f, peer, current_exception ());
    }
    return nullopt;
}
