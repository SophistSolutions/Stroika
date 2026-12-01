/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#ifndef _Stroika_Foundation_IO_Network_ConnectionlessSocket_h_
#define _Stroika_Foundation_IO_Network_ConnectionlessSocket_h_ 1

#include "Stroika/Foundation/StroikaPreComp.h"

#include <variant>

#include "Stroika/Foundation/IO/Network/Socket.h"

/**
 *  \file
 *
 *  \note Code-Status:  <a href="Code-Status.md#Beta">Beta</a>
 */

namespace Stroika::Foundation::IO::Network {

    struct Interface;

    /**
     *  \brief ConnectionlessSocket is typically a UDP socket you use for packet oriented communications (ie not tcp/streams)
     *
     *  \note   \em Thread-Safety   <a href="Thread-Safety.md#C++-Standard-Thread-Safety-For-Envelope-But-Ambiguous-Thread-Safety-For-Letter">C++-Standard-Thread-Safety-For-Envelope-But-Ambiguous-Thread-Safety-For-Letter</a>
     */
    namespace ConnectionlessSocket {
        using namespace Socket;

        class _IRep;

        /**
         *  \brief Where a datagram arrived (from ReceiveFrom, once SetReceivePacketInfo (true)): the interface it came in on, the
         *         address it was sent to - one of that interface's, a multicast group, or a broadcast address - and the hop limit
         *         it arrived with.
         *
         *  What the OS reports with IP_PKTINFO and IP_RECVTTL (IPv4) / IPV6_PKTINFO and IPV6_RECVHOPLIMIT (IPv6).
         */
        struct PacketInfo {
            /**
             *  The interface it arrived on: its Interface::fIndex - which names it only while it exists, so look it up soon, not
             *  later (@see Interface::fIndex).
             */
            unsigned int fInterfaceIndex{};

            /**
             *  The address it was sent to - its IP header's destination.
             */
            InternetAddress fDestination;

            /**
             *  The hop limit it arrived with - IPv4's TTL, IPv6's hop limit: what its sender set, less one for each router it
             *  crossed. nullopt if the OS did not say.
             *
             *  It is how a raw IPv6 socket learns it: unlike IPv4's, it receives no IP header.
             */
            optional<uint8_t> fHopLimit;

            bool operator== (const PacketInfo&) const = default;

            /**
             *  @see Characters::ToString ()
             */
            nonvirtual Characters::String ToString () const;
        };

        /**
         *  \brief How Ptr::Bind binds a connectionless (UDP) socket: what this socket consents to, when the address is not free
         *
         *  Like ConnectionOrientedMasterSocket::BindFlags::fShareWithCooperatingSockets - though UDP has no connections, so no
         *  old ones to bind despite.
         */
        struct BindFlags {
            /**
             *  Share the address with other sockets that ALSO set this - as multicast listeners (SSDP, say) must, to share the
             *  well-known port. Sharing takes BOTH sockets' consent: one that does not set this can neither join, nor be
             *  joined. Multicast and broadcast datagrams reach all of them; a UNICAST datagram reaches just one, which the OS
             *  picks (Linux 7.0: the last bound; macOS 26 and Windows 11: the first). So a socket that must hear unicast should
             *  not share (and one that only sends need not bind at all); and one that wants only multicast should bind the
             *  group's own address where the OS allows it (Linux and macOS do, Windows does not), so it is never sent unicast.
             *
             *  Linux and Windows: SO_REUSEADDR. macOS: SO_REUSEADDR and SO_REUSEPORT - BSD's SO_REUSEADDR alone shares a port
             *  only with sockets bound to a DIFFERENT internet address. Not Linux's SO_REUSEPORT, which would require every
             *  sharing socket to belong to the same user (and spreads unicast datagrams across them).
             *
             *  Not set: no other socket may bind the address while this one holds it (Windows: SO_EXCLUSIVEADDRUSE).
             */
            bool fShareWithCooperatingSockets{false};
        };

        /**
         *  \par Example Usage
         *      \code
         *          ConnectionlessSocket::Ptr cs  = ConnectionlessSocket::New (Socket::INET, Socket::DGRAM);
         *      \endcode
         *
         *  \note Since ConnectionlessSocket::Ptr is a smart pointer, the constness of the methods depends on whether they modify the smart pointer itself, not
         *        the underlying thread object.
         *
         *  \note   \em Thread-Safety   <a href="Thread-Safety.md#C++-Standard-Thread-Safety-For-Envelope-But-Ambiguous-Thread-Safety-For-Letter">C++-Standard-Thread-Safety-For-Envelope-But-Ambiguous-Thread-Safety-For-Letter</a>
         */
        class Ptr : public Socket::Ptr {
        private:
            using inherited = Socket::Ptr;

        public:
            /**
             */
            Ptr () = delete;
            Ptr (nullptr_t);
            Ptr (const Ptr& src) = default;
            Ptr (Ptr&& src)      = default;
            Ptr (shared_ptr<_IRep>&& rep);
            Ptr (const shared_ptr<_IRep>& rep);

        public:
            /**
             */
            nonvirtual Ptr& operator= (const Ptr& rhs) = default;
            nonvirtual Ptr& operator= (Ptr&& rhs)      = default;

        public:
            /**
             *  Associate this socket with the given local address - to receive what is sent there (a socket that only sends
             *  need not bind).
             *
             *  @see POSIX bind()
             */
            nonvirtual void Bind (const SocketAddress& sockAddr, BindFlags bindFlags = BindFlags{});

        public:
            /**
             *  Join the multicast group iaddr (IPv4 or IPv6) - so this socket receives what is sent to it - on one interface: best
             *  given as an Interface (its index is looked up - by Interface::fInterfaceID - at the call), else by one of its
             *  addresses, or by its index (Interface::fIndex). V4::kAddrAny, V6::kAddrAny or Interface::kAnyIndex: the OS picks one.
             *
             *  \note RACE: the OS's multicast calls name the interface by its index, so this API takes one too. But an index is
             *        inherently racy: it names an interface only while that interface exists, and may later name another (@see
             *        Interface::fIndex). So prefer the Interface overload: it looks the index up at the last possible moment - in
             *        the call - which makes the race unlikely, though it cannot rule it out.
             *
             *  \note For IPv6, give an Interface (or index) rather than an address - a link-local address can be on more than one
             *        interface.
             *
             *  \note macOS (as of 26.5) cannot pick the interface for a link-local-scope IPv6 group (ff02::...): it has no route
             *        to choose one by, so the join fails (EADDRNOTAVAIL) - name the interface.
             */
            nonvirtual void JoinMulticastGroup (const InternetAddress& iaddr, const Interface& onInterface) const;
            nonvirtual void JoinMulticastGroup (const InternetAddress& iaddr, const InternetAddress& onInterface = V4::kAddrAny) const; ///< \brief join group iaddr on the interface with this address (V4::kAddrAny or V6::kAddrAny: the OS picks one)
            nonvirtual void JoinMulticastGroup (const InternetAddress& iaddr, unsigned int onInterfaceIndex) const; ///< \brief join group iaddr on the interface whose Interface::fIndex this is (Interface::kAnyIndex: the OS picks one)

        public:
            /**
             *  Leave a group this socket joined (JoinMulticastGroup), on the interface it joined it on - best given as an Interface.
             *  Fails if there is no such membership.
             *
             *  \note RACE: as for JoinMulticastGroup, prefer the Interface overload, which looks the index up in the call. An
             *        index kept since the join may by now name another interface.
             *
             *  \note The exception is an interface gone since the join. Linux keeps the membership - counted against the socket's
             *        cap (for IPv4 net.ipv4.igmp_max_memberships, 20 by default) - and the index the join used is then the only
             *        way to leave it (looking the Interface up finds nothing). Another OS may drop the membership with the
             *        interface, and the leave then fails.
             */
            nonvirtual void LeaveMulticastGroup (const InternetAddress& iaddr, const Interface& onInterface) const;
            nonvirtual void LeaveMulticastGroup (const InternetAddress& iaddr, const InternetAddress& onInterface = V4::kAddrAny) const; ///< \brief leave group iaddr on the interface with this address
            nonvirtual void LeaveMulticastGroup (const InternetAddress& iaddr, unsigned int onInterfaceIndex) const; ///< \brief leave group iaddr on the interface whose Interface::fIndex this is (Interface::kAnyIndex: the one the OS picked)

        public:
            /**
             *  Choose the interface multicast datagrams sent from this socket go out of - else the OS picks one, on a machine with
             *  several networks often not the one wanted. Best given as an Interface - looked up at the call: for an IPv6 socket
             *  its current index (by Interface::fInterfaceID), for an IPv4 socket one of its IPv4 addresses; else by one of
             *  its addresses, or (for an IPv6 socket) by its index (Interface::fIndex) - there is no portable way to choose an IPv4
             *  socket's by index.
             *
             *  \note RACE: the socket keeps the choice as given - set it again when the interfaces change - @see Interface::fIndex
             */
            nonvirtual void SetMulticastInterface (const Interface& i) const;
            nonvirtual void SetMulticastInterface (const InternetAddress& interfaceAddress) const; ///< \brief the interface with this address
            nonvirtual void SetMulticastInterface (unsigned int interfaceIndex) const; ///< \brief IPv6 socket: the interface whose Interface::fIndex this is (Interface::kAnyIndex: the OS's default again)

        public:
            /**
             *  This specifies the number of networks to traverse in sending the multicast message.
             *  It defaults to 1.
             */
            nonvirtual uint8_t GetMulticastTTL () const;

        public:
            /**
             *  This specifies the number of networks to traverse in sending the multicast message.
             *  It defaults to 1.
             */
            nonvirtual void SetMulticastTTL (uint8_t ttl) const;

        public:
            /**
             *  This determines whether the data sent will be looped back to sender host or not.
             */
            nonvirtual bool GetMulticastLoopMode () const;

        public:
            /**
             *  This determines whether the data sent will be looped back to sender host or not.
             */
            nonvirtual void SetMulticastLoopMode (bool loopMode) const;

        public:
            /**
             *  Send the argument data to the argument socket address.
             *
             *  It waits for room in the socket's send buffer, if need be, as long as it takes or as the socket's SO_SNDTIMEO allows.
             *
             *  @see https://linux.die.net/man/2/sendto
             *
             *  \note ***Cancelation Point***
             */
            nonvirtual void SendTo (span<const byte> data, const SocketAddress& sockAddr) const;

        public:
            /**
             *  \brief Whether ReceiveFrom says where each datagram arrived (@see SetReceivePacketInfo)
             */
            nonvirtual bool GetReceivePacketInfo () const;

        public:
            /**
             *  \brief Have ReceiveFrom say where each datagram arrived (@see PacketInfo) - each arriving from now on - or stop. Off
             *         by default.
             */
            nonvirtual void SetReceivePacketInfo (bool on) const;

        public:
            /**
             *  Read the next message (typically a full packet) from the socket.
             *
             *  @see https://linux.die.net/man/2/recvfrom
             *
             *  if fromAddress != nullptr (legal to pass nullptr) - then it it is filled in with the source address the packet came from.
             *
             *  returns a subspan (initial segment) of into, of length number of bytes read in packet.
             *
             *  It waits up to timeout for a packet, then throws a timed_out error; a timeout of zero or less waits for none - only a
             *  packet already arrived is read - so a caller may pass what is left of a deadline, even once it has passed.
             *
             *  @todo DOCUMENT WHAT HAPPENS IF PACKET DOESNT FIT IN BUF!????
             *
             *  @todo Let SendTo pick the interface (and source address) a datagram goes out of -
             *        https://github.com/SophistSolutions/Stroika/issues/1202
             *
             *  \note ***Cancelation Point***
             */
            nonvirtual span<byte> ReceiveFrom (span<byte> into, int flag, SocketAddress* fromAddress, Time::DurationSeconds timeout = Time::kInfinity) const;
            nonvirtual span<byte> ReceiveFrom (span<byte> into, int flag, SocketAddress* fromAddress, optional<PacketInfo>* packetInfo,
                                               Time::DurationSeconds timeout = Time::kInfinity) const; ///< \brief ... and, if packetInfo != nullptr, where it arrived: nullopt unless SetReceivePacketInfo (true) came before it did

        protected:
            /**
             */
            nonvirtual shared_ptr<_IRep> _GetSharedRep () const;

        protected:
            /**
             * \pre fRep_ != nullptr
             */
            nonvirtual _IRep& _ref () const;

        protected:
            /**
             * \pre fRep_ != nullptr
             */
            nonvirtual const _IRep& _cref () const;

        public:
            // DEPRECATED - kept only so code written for older Stroika versions keeps compiling
            [[deprecated ("Since Stroika 3.0d15 use span{} overload")]] size_t ReceiveFrom (byte* intoStart, byte* intoEnd, int flag,
                                                                                            SocketAddress* fromAddress,
                                                                                            Time::DurationSeconds timeout = Time::kInfinity) const
            {
                return ReceiveFrom (span{intoStart, intoEnd}, flag, fromAddress, timeout).size ();
            }
            [[deprecated ("Since Stroika v3.0d15 use span overload")]] void SendTo (const byte* start, const byte* end, const SocketAddress& sockAddr) const
            {
                SendTo (span<const byte>{start, end}, sockAddr);
            }
        };

        /**
         */
        class _IRep : public Socket::_IRep {
        public:
            virtual ~_IRep () = default;

            virtual void   SendTo (const byte* start, const byte* end, const SocketAddress& sockAddr)    = 0;
            virtual size_t ReceiveFrom (byte* intoStart, byte* intoEnd, int flag, SocketAddress* fromAddress,
                                        optional<PacketInfo>* packetInfo, Time::DurationSeconds timeout) = 0;
            virtual bool   GetReceivePacketInfo () const                                                 = 0;
            virtual void   SetReceivePacketInfo (bool on)                                                = 0;
            // the interface: by address or by index (as the Ptr's overloads take it)
            virtual void JoinMulticastGroup (const InternetAddress& iaddr, const variant<InternetAddress, unsigned int>& onInterface)  = 0;
            virtual void LeaveMulticastGroup (const InternetAddress& iaddr, const variant<InternetAddress, unsigned int>& onInterface) = 0;
            virtual void SetMulticastInterface (const variant<InternetAddress, unsigned int>& onInterface)                             = 0;
            virtual uint8_t GetMulticastTTL () const                                                                                   = 0;
            virtual void    SetMulticastTTL (uint8_t ttl)                                                                              = 0;
            virtual bool    GetMulticastLoopMode () const                                                                              = 0;
            virtual void    SetMulticastLoopMode (bool loopMode)                                                                       = 0;
        };

        /**
         *  \par Example Usage
         *      \code
         *          ConnectionlessSocket::Ptr   s  = ConnectionlessSocket::New (SocketAddress::INET, Socket::DGRAM);
         *      \endcode
         *
         *  \pre socketKind != SOCK_STREAM
         *
         *  \note unless you call @Detach() - socket is CLOSED in DTOR of rep, so when final reference goes away
         *
         *  \note ConnectionlessSocket is not copyable, but it can be copied into a ConnectionlessSocket::Ptr or
         *        Socket::Ptr.  This is critical to save them in a container, for example.
         */
        ConnectionlessSocket::Ptr New (SocketAddress::FamilyType family, Type socketKind, const optional<IPPROTO>& protocol = nullopt);

        /**
         *  This function associates a Platform native socket handle with a Stroika wrapper object.
         *
         *  Once a PlatformNativeHandle is attached to Socket object, it will be automatically closed
         *  when the last reference to the socket disappears (or when someone calls close).
         *
         *  To prevent that behavior, you can Detach the PlatformNativeHandle before destroying
         *  the associated Socket object.
         */
        Ptr Attach (PlatformNativeHandle sd);

    };

}

namespace Stroika::Foundation::Execution::WaitForIOReady_Support {

    // Specialize to override GetSDKPollable
    template <typename T>
    struct WaitForIOReady_Traits;
    template <>
    struct WaitForIOReady_Traits<IO::Network::ConnectionlessSocket::Ptr> {
        using HighLevelType = IO::Network::ConnectionlessSocket::Ptr;
        static inline auto GetSDKPollable (const HighLevelType& t)
        {
            return t.GetNativeSocket ();
        }
    };

}

/*
 ********************************************************************************
 ***************************** Implementation Details ***************************
 ********************************************************************************
 */
#include "ConnectionlessSocket.inl"

#endif /*_Stroika_Foundation_IO_Network_ConnectionlessSocket_h_*/
