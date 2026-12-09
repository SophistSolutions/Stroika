/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#ifndef _Stroika_Foundation_IO_Network_Interface_h_
#define _Stroika_Foundation_IO_Network_Interface_h_ 1

#include "Stroika/Foundation/StroikaPreComp.h"

#include <exception>
#include <functional>
#include <optional>

#include "Stroika/Foundation/Characters/String.h"
#include "Stroika/Foundation/Common/Common.h"
#include "Stroika/Foundation/Common/Enumeration.h"
#include "Stroika/Foundation/Common/GUID.h"
#include "Stroika/Foundation/Containers/Collection.h"
#include "Stroika/Foundation/Containers/KeyedCollection.h"
#include "Stroika/Foundation/Containers/Set.h"
#include "Stroika/Foundation/IO/Network/CIDR.h"
#include "Stroika/Foundation/IO/Network/InternetAddress.h"
#include "Stroika/Foundation/IO/Network/SocketAddress.h"

/**
 *  \file
 *
 *  \note Code-Status:  <a href="Code-Status.md#Beta">Beta</a>
 *
 * TODO:
 *      @todo   Use http://stackoverflow.com/questions/14264371/how-to-get-nic-details-from-a-c-program to grab ethernet speed
 *              for inteface (bandwidth of network interface)
 *
 *      @todo   Handle case of multiple address bindings to a single interface (groupby).
 *
 *      @todo   Incomplete POSIX IMPL
 *              IPV6 compat for POSIX (already done for windows)
 *
 *      @todo   Fix use of assert - SB exceptions mostly...
 */

namespace Stroika::Foundation::IO::Network {

    using Characters::String;

    /**
     *  Capture details describing a network interface.
     */
    struct Interface {
        /**
         *  The OS's own identity for the interface:
         *      POSIX:      its name - e.g. eth0, en0 (on Linux the device's name - not that of an IPv4 address's label, such as
         *                  eth0:1, whose address belongs to eth0)
         *      Windows:    IP_ADAPTER_ADDRESSES::AdapterName - its GUID (not very printable; @see fFriendlyName)
         *
         *  Unique among the interfaces there at any one moment - the OS ensures that (Linux: within the process's network
         *  namespace) - so it identifies an interface within one listing (@see SystemInterfacesMgr::GetAll).
         *
         *  \note But it is not a lasting identity. On POSIX an interface can be renamed, and once one goes away its name may be
         *        given to another (e.g. a VPN's utun3, or a replugged USB adapter's en5). On Windows the GUID lasts for a real
         *        adapter, but a re-created virtual one (a VPN's, a Hyper-V switch) gets a new one.
         *
         *        So key a collection of Interfaces by it only when they were all there at one moment (one listing). One kept
         *        across time - a history of the networks seen, say - can hold two different interfaces with the same ID, and
         *        the same interface under two IDs, so it needs some other notion of identity (its hardware address, perhaps,
         *        where it has one).
         */
        using SystemIDType = String;

        /**
         * @see SystemIDType
         */
        SystemIDType fInterfaceID;

#if qStroika_Platform_POSIX
        /**
         *  On unix, its the interface name, e.g. eth0, eth1, etc.
         *  On Windows, this is concept doesn't really exist.
         */
        nonvirtual String GetInterfaceName () const;
#endif

        /**
         *  Never a real interface's index - the OS numbers them from 1, and uses 0 for 'none'. Passed where an interface index
         *  is wanted, it means any interface - the OS picks one (as V4::kAddrAny and V6::kAddrAny do for an address).
         */
        static constexpr unsigned int kAnyIndex = 0;

        /**
         *  The operating system's number for the interface - how IPv6 names an interface (in its multicast APIs, and in a
         *  link-local address's scope). Called its index, but NOT its position in the list SystemInterfacesMgr::GetAll ()
         *  returns. POSIX: if_nametoindex (); Windows: IP_ADAPTER_ADDRESSES::IfIndex (Ipv6IfIndex when the interface has no
         *  IPv4). Never kAnyIndex.
         *
         *  \note RACE: an index looks like a lasting identity, but is not one - and unlike an address or a name changing, which
         *        is expected (other programs add and remove interfaces), this is easy to miss. An index names an interface only
         *        while that interface exists: no OS promises not to reuse it, so once an interface goes away, its index may be
         *        given to a DIFFERENT interface, and code still holding it silently acts on the wrong one. And an interface that
         *        goes away and comes back (an adapter disabled and re-enabled, a VPN reconnecting, a USB adapter replugged) may
         *        come back with a different index; none survives a reboot.
         *
         *        So rather than keep an index, pass the Interface itself where an API takes one (as ConnectionlessSocket's
         *        multicast calls do), which looks its index up - by fInterfaceID - at the call; else re-read the interface
         *        (SystemInterfacesMgr::GetById) just before using its index. In particular, to undo what was done by index
         *        (leave a multicast group, say), look the index up again rather than reuse the number it was done with - unless
         *        the interface is gone, when that number is all there is (Linux keeps a socket's membership of an interface that
         *        is gone: @see ConnectionlessSocket::Ptr::LeaveMulticastGroup). And redo whatever was done by index when the
         *        interfaces change (LinkMonitor) - a socket keeps the multicast interface it was given, say. For a longer-lasting
         *        name, use fInterfaceID.
         */
        optional<unsigned int> fIndex;

        /**
         *  This is a generally good display name to describe a network interface.
         *
         *      WINDOWS:
         *          IP_ADAPTER_ADDRESSES::FriendlyName
         *
         *          A user-friendly name for the adapter. For example: "Local Area Connection 1." This name appears
         *          in contexts such as the ipconfig command line program and the Connection folder.
         *
         *          Note this name is often user-editable
         */
        String fFriendlyName;

        /**
         *  This description of the adpapter is typically a short string describing the hardware, such as
         *      "Intel(R) Dual Band Wireless-AC 7260"
         */
        optional<String> fDescription;

        /**
         *  Network GUID
         *      @see https://docs.microsoft.com/en-us/windows/desktop/api/iptypes/ns-iptypes-_ip_adapter_addresses_lh "NetworkGuid"
         *
         *  I can find no documentation on what this means, and all the network interfaces appear to have the same value (e.g. fake networks and real ones).
         *  VERGING on deprecating this. It doesn't appear to have any use. But leave for now... -- LGP 2018-12-16
         */
        optional<Common::GUID> fNetworkGUID;

        /**
         *  The interface's link layer - how it carries packets, as the OS reports it. Whether its network stays inside this
         *  host is a separate question, answered by fHostInternal.
         *
         *  \note Before Stroika v3.0d26, one enum answered both questions: eDeviceVirtualInternalNetwork for a network inside
         *        the host (when Windows could tell), eWiredEthernet for nearly everything else (on Linux, every interface but
         *        loopback).
         */
        enum class Type {
            eLoopback,
            eEthernet, ///< Ethernet framing: a NIC, or a virtual one (a VM's NIC, a veth, a bridge, a VLAN, an overlay network's VXLAN)
            eWiFi,
            eCellular, ///< a mobile broadband (WWAN) modem
            ePPP,      ///< PPP: a dial-up or PPPoE link, or a VPN built on it (Windows' own VPN client; pppd's L2TP, PPTP or SSTP)
            eTunnel,   ///< IP with no link layer of its own: a VPN (tun, utun, WireGuard, Wintun), an IP-in-IP or 6to4 tunnel
            eOther,

            eDeviceVirtualInternalNetwork [[deprecated ("Since Stroika v3.0d26 never reported - use fHostInternal")]],
            eWiredEthernet [[deprecated ("Since Stroika v3.0d26 use eEthernet (and fHostInternal)")]] = eEthernet,
            eWIFI [[deprecated ("Since Stroika v3.0d26 use eWiFi")]]                                  = eWiFi,
        };
        friend constexpr Common::EnumBounds<Type> EnumBoundsOf (Type)
        {
            return {Type::eLoopback, Type::eOther};
        }

        /**
         */
        optional<Type> fType;

        /**
         *  Whether this interface's network lies wholly inside this host: loopback, or a network linking the host only to its own
         *  containers and VMs (docker0, virbr0, Hyper-V's internal and Default switches, VirtualBox's host-only network, a macOS
         *  VM's vmenet). False for one that leads off the host - a virtual adapter included, where it does (br0, a bridge over the
         *  host's NIC; a container's own eth0; a VPN; an overlay network's VXLAN). nullopt where it cannot be told (a bridge or
         *  bond on macOS, or an adapter of a kind not recognized).
         *
         *  An interface holding a default gateway always leads off the host: that is the host's way out, whatever carries it.
         *  Otherwise it is a judgment, made from what the OS shows:
         *      o   Linux (sysfs): a NIC, a Wi-Fi card, a cellular modem, PPP, a tunnel, or an overlay network's VXLAN or Geneve
         *          interface leads off the host. A bridge, VLAN or bond does if an interface beneath it does. Any other (a bridge
         *          over only containers' and VMs' links, a veth, a tap, a dummy) does not.
         *      o   macOS: Wi-Fi, cellular, PPP, a tunnel, and an Ethernet interface with hardware behind it (a port, a USB or
         *          Thunderbolt adapter) lead off the host. The link to one of the Mac's own coprocessors (the T2 chip), and any other
         *          Ethernet interface (a VM's vmenet), do not. A VLAN leads where the interface it is tagged on does. Where a
         *          bridge or bond leads is not known: macOS has no public API for the interfaces beneath one.
         *      o   Windows: Hyper-V's and VirtualBox's virtual Ethernet adapters do not lead off the host - but for the one a Hyper-V
         *          external switch gives the host, which holds its LAN address and gateway (and is described just as an internal
         *          switch's is). Every other adapter of a known type does.
         */
        optional<bool> fHostInternal;

        /**
         *  This - if present - is typically an ethernet macaddr (6 bytes in hex separated by :)
         */
        optional<String> fHardwareAddress;

        /**
         *  bits per second - for a Wi-Fi interface, the rate of the frames last sent (@see WirelessInfo), which changes from moment
         *  to moment
         */
        optional<uint64_t> fTransmitSpeedBaud;

        /**
         *  bits per second - for a Wi-Fi interface, the rate of the frames last received (@see WirelessInfo): not on macOS, whose
         *  Wi-Fi API does not say
         */
        optional<uint64_t> fReceiveLinkSpeedBaud;

        /**
         *  A Wi-Fi interface's connection: the network it is on (or joining), and the access point it reaches - as each OS's Wi-Fi
         *  API reports them:
         *      o   Windows:    the WLAN API (WlanQueryInterface's current connection). Since Windows 11 24H2 it gives the connection
         *                      (and the signal strength) only to an app with location access - which a service cannot prompt the
         *                      user for: without it, an app gets fState alone, the failure reported to
         *                      SystemInterfacesMgr::Options::fOnDetailFailure.
         *      o   Linux:      nl80211, the kernel's Wi-Fi API, which any user may ask: the interface's mode and SSID, and in client
         *                      mode its access point - the one station it has (a peer reached directly, by TDLS, aside) - with that
         *                      station's signal, and the rates of the frames last sent to it and received from it. Not who set
         *                      up the connection, nor its security: wpa_supplicant, or NetworkManager, keeps that.
         *      o   macOS:      CoreWLAN. Since macOS 14, fSSID and fMACAddress are missing unless the process has Location
         *                      Services permission - which a launchd daemon cannot ask for: a service gets the signal and the rate,
         *                      not the names. CoreWLAN gives no error for that, so none is reported.
         *
         *  \note intentionally omitted fields 'Description' because included in parent object, connectionInfo state (cuz same as wireless adapater info state),
         *        and....
         */
        struct WirelessInfo {
            /**
             *  The network's name. Linux: its bytes read as UTF-8, or where they are not UTF-8, each byte as one character (an SSID
             *  is up to 32 bytes, of any value).
             *
             *  \note macOS 14 and later: missing, even while connected, unless the process has Location Services permission - with
             *        no failure reported (@see WirelessInfo).
             */
            optional<String> fSSID;

            enum class State {
                eNotReady,           // WLAN_INTERFACE_STATE::wlan_interface_state_not_ready,
                eConnected,          // WLAN_INTERFACE_STATE::wlan_interface_state_connected,
                eAdHocNetworkFormed, // WLAN_INTERFACE_STATE::wlan_interface_state_ad_hoc_network_formed - First node in a ad hoc network
                eDisconnecting,      // WLAN_INTERFACE_STATE::wlan_interface_state_disconnecting,
                eDisconnected,       // WLAN_INTERFACE_STATE::wlan_interface_state_disconnected,
                eAssociating,        // WLAN_INTERFACE_STATE::wlan_interface_state_associating  - Attempting to associate with a network
                eDiscovering, // WLAN_INTERFACE_STATE::wlan_interface_state_discovering  - Auto configuration is discovering settings for the network
                eAuthenticating, // WLAN_INTERFACE_STATE::wlan_interface_state_authenticating
                eUnknown,
            };
            friend constexpr Common::EnumBounds<State> EnumBoundsOf (State)
            {
                return {State::eNotReady, State::eUnknown};
            }

            /**
             *  How far the interface's connection to an access point has got - present where it is, or can be, an access point's
             *  client.
             *      o   Windows:    as the WLAN API says.
             *      o   Linux:      eConnected once associated with the access point, and authorized (its keys agreed: the WPA
             *                      handshake, or 802.1X, done); eAuthenticating while associated but not yet authorized;
             *                      eAssociating while it has the access point as a station, not yet associated; else eDisconnected.
             *                      Missing in any other mode (an access point itself, a monitor).
             *      o   macOS:      eConnected or eDisconnected: CoreWLAN shows no step between.
             *
             *  The other fields describing the connection - fMACAddress, the signal, the PHY - are present only while it is
             *  connected (Linux: also while associating and authenticating).
             */
            optional<State> fState;

            enum class ConnectionMode {
                eProfile, // _WLAN_CONNECTION_MODE::wlan_connection_mode_profile- A profile is used to make the connection
                eTemporaryProfile, // _WLAN_CONNECTION_MODE::wlan_connection_mode_temporary_profile - A temporary profile is used to make the connection
                eDiscoverSecure, // _WLAN_CONNECTION_MODE::wlan_connection_mode_discovery_secure - Secure discovery is used to make the connection
                eDiscoverSecrure [[deprecated ("Since Stroika v3.0d26 use eDiscoverSecure")]] = eDiscoverSecure,
                eDiscoverInsecure, // _WLAN_CONNECTION_MODE::wlan_connection_mode_discovery_unsecure,
                eAuto, // _WLAN_CONNECTION_MODE::wlan_connection_mode_auto - connection initiated by wireless service automatically using a persistent profile
                eInvalid, // _WLAN_CONNECTION_MODE::wlan_connection_mode_invalid
                eUnknown,
            };
            friend constexpr Common::EnumBounds<ConnectionMode> EnumBoundsOf (ConnectionMode)
            {
                return {ConnectionMode::eProfile, ConnectionMode::eUnknown};
            }
            optional<ConnectionMode> fConnectionMode;

            optional<String> fProfileName;

            enum class BSSType {
                eInfrastructure, // DOT11_BSS_TYPE::dot11_BSS_type_infrastructure
                eIndependent,    // DOT11_BSS_TYPE::dot11_BSS_type_independent
                eAny,            // DOT11_BSS_TYPE::dot11_BSS_type_any
                eUnknown,
            };
            friend constexpr Common::EnumBounds<BSSType> EnumBoundsOf (BSSType)
            {
                return {BSSType::eInfrastructure, BSSType::eUnknown};
            }
            optional<BSSType> fBSSType;

            /**
             *  The access point's MAC address - its BSSID.
             *
             *  Linux: for a Wi-Fi 7 multi-link (MLO) connection, the access point's MLD address - one address for it, across the
             *  links it is reached on, which each have a BSSID of their own - as nl80211 names the station. So it stays the same
             *  when the connection moves from one band to another.
             *
             *  \note macOS 14 and later: missing, even while connected, unless the process has Location Services permission - with
             *        no failure reported (@see WirelessInfo).
             */
            optional<String> fMACAddress;

            enum class PhysicalConnectionType {
                eFHSS,       // DOT11_PHY_TYPE::dot11_phy_type_fhss = 1,   Frequency-hopping spread-spectrum
                eDSSS,       // DOT11_PHY_TYPE:: dot11_phy_type_dsss = 2,   Direct sequence spread spectrum
                eIRBaseBand, // DOT11_PHY_TYPE::dot11_phy_type_irbaseband = 3,Infrared (IR) baseband
                e80211a,     // DOT11_PHY_TYPE::dot11_phy_type_ofdm = 4,                    // 11a
                e80211b,     // DOT11_PHY_TYPE::dot11_phy_type_hrdsss = 5,                  // 11b
                e80211g,     // DOT11_PHY_TYPE::dot11_phy_type_erp = 6,                     // 11g
                e80211n,     // DOT11_PHY_TYPE:: dot11_phy_type_ht = 7,                     // 11n
                e80211ac,    // DOT11_PHY_TYPE::dot11_phy_type_vht = 8,                     // 11ac
                e80211ad,    // DOT11_PHY_TYPE::dot11_phy_type_dmg = 9,                     // 11ad
                e80211ax,    // DOT11_PHY_TYPE::dot11_phy_type_he = 10,                     // 11ax
                e80211be,    // DOT11_PHY_TYPE::dot11_phy_type_eht = 11,                    // 11be
                eUnknown,    // DOT11_PHY_TYPE::dot11_phy_type_unknown = 0,
            };
            friend constexpr Common::EnumBounds<PhysicalConnectionType> EnumBoundsOf (PhysicalConnectionType)
            {
                return {PhysicalConnectionType::eFHSS, PhysicalConnectionType::eUnknown};
            }

            /**
             *  The connection's PHY - which 802.11 generation it speaks.
             *      o   Windows:    as the WLAN API says.
             *      o   Linux:      the newer of the encodings of the rates last sent and received (HT, VHT, HE, EHT: 802.11n, ac, ax,
             *                      be). Missing where neither has one: a legacy (802.11a, b, g) rate, or a driver that gives the
             *                      bitrate alone (brcmfmac, a Raspberry Pi's, as of Linux 5.10).
             *      o   macOS:      CoreWLAN's activePHYMode.
             */
            optional<PhysicalConnectionType> fPhysicalConnectionType;

            /**
             * A percentage value that represents the signal quality of the network.
             * This member contains a value between 0 and 100. A value of 0 implies an actual RSSI signal strength of -100 dbm.
             * A value of 100 implies an actual RSSI signal strength of -50 dbm. You can calculate the RSSI signal
             * strength value for wlanSignalQuality values between 1 and 99 using linear interpolation.
             *
             * https://stackoverflow.com/questions/15797920/how-to-convert-wifi-signal-strength-from-quality-percent-to-rssi-dbm
             *
             *  Linux and macOS: from fSignalStrength, on that line (clamped to 0 to 100).
             */
            optional<double> fSignalQuality;

            /**
             *  The access point's signal, as received here, in dBm: -30 is very strong, -67 enough for most uses, -90 hardly usable.
             *      o   Windows:    WlanGetNetworkBssList's lRssi, for the access point's BSSID.
             *      o   Linux:      the station's signal (NL80211_STA_INFO_SIGNAL: of the frames last received from it).
             *      o   macOS:      CoreWLAN's rssiValue.
             */
            optional<double> fSignalStrength;

            optional<bool> fSecurityEnabled; // any wireless security enabled (versus open)  // NOT SURE HOW DIFFERS FROM _DOT11_AUTH_ALGORITHM::DOT11_AUTH_ALGO_80211_OPEN
            optional<bool> f8021XEnabled; // 802.1X

            enum class AuthAlgorithm {
                eOpen,         // DOT11_AUTH_ALGORITHM::DOT11_AUTH_ALGO_80211_OPEN = 1,
                ePresharedKey, // DOT11_AUTH_ALGORITHM::DOT11_AUTH_ALGO_80211_SHARED_KEY = 2,
                eWPA,          // DOT11_AUTH_ALGORITHM:: DOT11_AUTH_ALGO_WPA = 3,
                eWPA_PSK,      // DOT11_AUTH_ALGORITHM::DOT11_AUTH_ALGO_WPA_PSK = 4,
                eWPA_NONE,     // DOT11_AUTH_ALGORITHM::DOT11_AUTH_ALGO_WPA_NONE = 5,               // used in NatSTA only
                eRSNA,         // DOT11_AUTH_ALGORITHM::DOT11_AUTH_ALGO_RSNA = 6,
                eRSNA_PSK,     // DOT11_AUTH_ALGORITHM::DOT11_AUTH_ALGO_RSNA_PSK = 7,
                eWPA3_ENT_192, // DOT11_AUTH_ALGORITHM::DOT11_AUTH_ALGO_WPA3 = 8,                   // WPA3-Enterprise 192-bit
                eWPA3_SAE,     // DOT11_AUTH_ALGORITHM::DOT11_AUTH_ALGO_WPA3_SAE = 9,               // WPA3-Personal
                eOWE,          // DOT11_AUTH_ALGORITHM::DOT11_AUTH_ALGO_OWE = 10,                   // Enhanced Open
                eWPA3_ENT,     // DOT11_AUTH_ALGORITHM::DOT11_AUTH_ALGO_WPA3_ENT = 11,              // WPA3-Enterprise
                eUnknown,
            };
            friend constexpr Common::EnumBounds<AuthAlgorithm> EnumBoundsOf (AuthAlgorithm)
            {
                return {AuthAlgorithm::eOpen, AuthAlgorithm::eUnknown};
            }
            optional<AuthAlgorithm> fAuthAlgorithm;

            optional<String> fCipher;

            /**
             *  @see Characters::ToString ();
             */
            nonvirtual String ToString () const;
        };

        /**
         *  A Wi-Fi interface's connection (so only where fType is eWiFi): present for each one the OS's Wi-Fi API knows - not, say,
         *  a Windows Wi-Fi Direct adapter, or macOS's AWDL interface. Linux: each with a cfg80211 driver (every Wi-Fi driver the
         *  kernel has now). Other POSIX systems: none.
         *
         *  Where asking the Wi-Fi API fails (each failure reported to SystemInterfacesMgr::Options::fOnDetailFailure), what it
         *  would have given is left out:
         *      o   Windows:    the WLAN API cannot list its interfaces (WlanOpenHandle, WlanEnumInterfaces) - no WirelessInfo, for any
         *                      interface; WlanQueryInterface - all but fState; WlanGetNetworkBssList - fSignalStrength.
         *      o   Linux:      nl80211 - no WirelessInfo; its list of stations - the access point's details (fMACAddress, the signal,
         *                      the PHY, the link rates), and fState then says only whether there is a network.
         *      o   macOS:      CoreWLAN - no WirelessInfo.
         */
        optional<WirelessInfo> fWirelessInfo;

        /**
         *  An interface's VLAN: the 802.1Q VLAN ID its frames are tagged with, and the interface they are tagged on.
         */
        struct VLANInfo {
            /**
             *  The VLAN ID: 1-4094, or 0 where the frames are tagged with a priority alone (as a Linux VLAN interface can be made).
             */
            uint16_t fID{};

            /**
             *  The interface the tagged frames go out on (eth0, for eth0.10) - itself a VLAN, for the inner VLAN of an 802.1ad
             *  (QinQ) pair. nullopt where there is none: on Windows, the adapter's own driver tags its frames.
             */
            optional<SystemIDType> fParentInterfaceID;

            /**
             *  @see Characters::ToString ();
             */
            nonvirtual String ToString () const;
        };

        /**
         *  Present for an interface whose frames are tagged with a VLAN ID, as each OS shows that:
         *      o   Linux: a VLAN interface (ip link add ... type vlan), 802.1Q or 802.1ad (QinQ).
         *      o   macOS: a VLAN interface (vlanN, made in System Settings or by ifconfig).
         *      o   Windows: an adapter whose driver tags its frames - its "VLAN ID" advanced property (as Get-NetAdapter shows
         *          it), where the adapter's "Packet Priority & VLAN" property has VLAN tagging on. Not a VLAN a Hyper-V switch
         *          tags on a VM's or the host's port (Set-VMNetworkAdapterVlan): only Hyper-V's own management API shows that.
         */
        optional<VLANInfo> fVLANInfo;

        /**
         */
        struct Bindings {
            /**
             *  until Stroika 2.1b9, this was called Network::fBindings
             *  These are the ranges of addresses (bindings?) associated with this network interface.
             *  Except for special cases (e.g. promiscuous mode) these are the only addreses expected to be one hop away on this
             *  network interface
             */
            Containers::Collection<CIDR> fAddressRanges; // can be IPv4 or IPv6

            /**
             *  Very similar to fAddressRanges, but these addresses are the ones we listen to, as targetted for this
             *  machine.
             */
            Containers::Collection<InternetAddress> fAddresses; // can be IPv4 or IPv6

            /**
             *  @see Characters::ToString ();
             */
            nonvirtual String ToString () const;
        };

        /**
         *  until Stroika 2.1b9, this was Containers::Collection<CIDR>: now fBindings.fAddressRanges
         */
        Bindings fBindings;

        /**
         *  Typically there will be zero or one, and if one, this is the default gateway. This maybe missing if it couldn't be retrieved from the operating system.
         */
        optional<Containers::Sequence<InternetAddress>> fGateways;

        /**
         *  The default set of (per adapter) dns servers. This maybe missing if it couldn't be retrieved from the operating system.
         */
        optional<Containers::Sequence<InternetAddress>> fDNSServers;

        enum class Status {

            /**
             *  This tells if the low level network interface is powered on, and physically connected (e.g. cable plugged in).
             *
             *  This is always present if eRunning, but may also be present in the set of states if it can be determed that the interface is plugged in but disabled
             *  for reasons of software state (e.g. disabled interface, or testing mode).
             */
            eConnected,

            /**
             *  This tells if the network interface is ready to send and recieve packets.
             *
             *  \note see https://tools.ietf.org/html/rfc2020 and https://tools.ietf.org/html/rfc2863 - IfAdminStatus and IfOperStatus
             *        Corresponds to IfOperStatus==IfOperStatusUp
             */
            eRunning,
        };
        friend constexpr Common::EnumBounds<Status> EnumBoundsOf (Status)
        {
            return {Status::eConnected, Status::eRunning};
        }

        /**
         *  The state of the interface (@see Status) if known.
         *
         *  \note not has_value () if IfOperStatusUnknown
         */
        optional<Containers::Set<Status>> fStatus;

        /**
         *  @see Characters::ToString ();
         */
        nonvirtual String ToString () const;

        /**
         *  An Interface's fInterfaceID - the key of InterfacesByID. (A struct, not a lambda: a lambda's type in a header
         *  would be an ODR violation.)
         */
        struct IDExtractor {
            SystemIDType operator() (const Interface& i) const noexcept
            {
                return i.fInterfaceID;
            }
        };
    };

    /**
     *  \brief Interfaces seen at one moment (e.g. one SystemInterfacesMgr::GetAll ()), keyed by fInterfaceID.
     *
     *  \note fInterfaceID is unique only among the interfaces there at one moment (@see Interface::SystemIDType) - so
     *        interfaces kept across time (a history of the networks seen, say) do not belong in one of these.
     */
    using InterfacesByID =
        Containers::KeyedCollection<Interface, Interface::SystemIDType, Containers::KeyedCollectionSupport::DefaultTraits<Interface, Interface::SystemIDType, Interface::IDExtractor>>;

    /**
     *  The interfaces the operating system has, and their status.
     *
     *  Its methods throw only where they cannot list the interfaces at all - where the OS's own list of its interfaces cannot be
     *  had. An interface's optional details come from other OS APIs (its Wi-Fi details, Interface::fWirelessInfo): a failure to
     *  get them leaves them out of the listing, and goes to Options::fOnDetailFailure.
     *
     *  \todo   @todo https://github.com/SophistSolutions/Stroika/issues/844 (STK-710)
     *          add some level of caching to this object, possible with arguments to CTOR saying
     *          allowed latency for fetch from OS
     *
     *          IF I can do with netlink or something similar, probably at least optionally do this statically so that
     *          all instances can easily leverage the cache.
     */
    class SystemInterfacesMgr {
    public:
        /**
         *  How it lists the interfaces.
         */
        struct Options {
            /**
             *  Told of each failure to get an interface's optional details - today its Wi-Fi details (Interface::fWirelessInfo says
             *  what each failure leaves out) - with that interface's ID, as the listing gives it (Interface::fInterfaceID), or
             *  nullopt where the failure concerns them all (on Windows, the WLAN API cannot list its interfaces). The listing then
             *  goes on without those details. Called during the listing, on its thread: whatever it throws, the listing (GetAll,
             *  GetById, GetContainingAddress) throws. Missing (the default): each failure is DbgTraced.
             *
             *  Such a failure can be normal, and lasting: since Windows 11 24H2, Windows gives a Wi-Fi interface's connection only
             *  to an app with location access - which a service cannot prompt the user for. Never reported, as not failures: that
             *  there is no Wi-Fi API to ask (Windows: no WLAN service, as on a server), or that it does not know an interface. Nor
             *  is a thread abort: that is thrown.
             *
             *  \note Before Stroika v3.0d26, GetAll threw such a failure on Windows (Linux and macOS dropped it). To fail the listing
             *        so, rethrow it:
             *        \code
             *            SystemInterfacesMgr mgr{SystemInterfacesMgr::Options{
             *                .fOnDetailFailure = [] (const optional<Interface::SystemIDType>&, const exception_ptr& failure) { rethrow_exception (failure); }}};
             *        \endcode
             */
            function<void (const optional<Interface::SystemIDType>& interfaceID, const exception_ptr& failure)> fOnDetailFailure;
        };

    public:
#if qCompilerAndStdLib_default_member_initializer_needed_within_enclosing_class_Buggy
        SystemInterfacesMgr ();
        SystemInterfacesMgr (const Options& options); ///< \brief Listing the interfaces as options says
#else
        SystemInterfacesMgr (const Options& options = {}); ///< \brief Listing the interfaces as options says
#endif

    public:
        /**
         *  Collect all the interfaces (and their status) from the operating system - keyed by their fInterfaceID.
         *
         *  Throws only where it cannot list the interfaces at all: a failure to get an interface's optional details goes to
         *  Options::fOnDetailFailure.
         *
         *  \note An Interface's position in this list means nothing - its index is Interface::fIndex (@see its RACE note).
         */
        nonvirtual InterfacesByID GetAll ();

    public:
        /**
         *  Find the interface object with the given ID - in a listing, as GetAll's: it throws, and reports to
         *  Options::fOnDetailFailure, as GetAll does.
         *
         *  @see Interface::fInterfaceID
         */
        nonvirtual optional<Interface> GetById (const Interface::SystemIDType& interfaceID);

    public:
        /**
         *  A given address should be found in at most one interface.
         *  Note this doesnt check  fBoundAddresses, but fBoundAddressRanges, so what addresses are listened for, not
         *  actually associated with the interface
         */
        nonvirtual optional<Interface> GetContainingAddress (const InternetAddress& ia);

    private:
        Options fOptions_;
    };

    /**
     *  \brief This machine's address for reaching peer - the local address a datagram sent to peer would carry, so the address
     *         peer can reach this machine at, on the network between them.
     *
     *  Asks the routing table (via a UDP socket connected to peer - which sends nothing). peer's port does not matter. A
     *  link-local IPv6 peer must carry its scope id - as the sender's address from ConnectionlessSocket::Ptr::ReceiveFrom does.
     *
     *  Returns nullopt if there is no route to peer.
     *
     *  \note peer is a SocketAddress, not an InternetAddress, only because an InternetAddress cannot hold the scope id a
     *        link-local IPv6 peer needs. Once it can, this should take an InternetAddress -
     *        https://github.com/SophistSolutions/Stroika/issues/1201
     */
    optional<InternetAddress> GetLocalAddressToReach (const SocketAddress& peer);

}

/*
 ********************************************************************************
 ***************************** Implementation Details ***************************
 ********************************************************************************
 */
#include "Interface.inl"

#endif /*_Stroika_Foundation_IO_Network_Interface_h_*/
