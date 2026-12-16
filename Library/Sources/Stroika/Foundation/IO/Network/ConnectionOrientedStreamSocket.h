/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#ifndef _Stroika_Foundation_IO_Network_ConnectionOrientedStreamSocket_h_
#define _Stroika_Foundation_IO_Network_ConnectionOrientedStreamSocket_h_ 1

#include "Stroika/Foundation/StroikaPreComp.h"

#include "Stroika/Foundation/Common/StdCompat.h"
#include "Stroika/Foundation/Streams/EWouldBlock.h"
#include "Stroika/Foundation/Time/Duration.h"

#include "Stroika/Foundation/IO/Network/Socket.h"

namespace Stroika::Foundation::Memory {
    class BLOB;
}

namespace Stroika::Foundation::IO::Network {

    /**
     *  \brief ConnectionOrientedStreamSocket is typically a tcp stream, either setup with Connect, or ConnectionOrientedMasterSocket::Accept ()
     *
     *  \par Example Usage
     *      \code
     *          ConnectionOrientedStreamSocket::Ptr  s = ConnectionOrientedStreamSocket::New (SocketAddress::INET, Socket::STREAM);
     *          s.Connect (someSocketAddress);
     *      \endcode
     *
     *  \par Example Usage
     *      \code
     *          ConnectionOrientedMasterSocket::Ptr ms ConnectionOrientedMasterSocket::New (SocketAddress::INET, Socket::STREAM);
     *          ms.Bind (addr);
     *          ms.Listen (backlog);
     *          ConnectionOrientedStreamSocket::Ptr      newConnection = ms.Accept ();
     *      \endcode
     *
     *  \note   \em Thread-Safety   <a href="Thread-Safety.md#C++-Standard-Thread-Safety-For-Envelope-But-Ambiguous-Thread-Safety-For-Letter">C++-Standard-Thread-Safety-For-Envelope-But-Ambiguous-Thread-Safety-For-Letter</a>
     */
    namespace ConnectionOrientedStreamSocket {
        using namespace Socket;

        class _IRep;

        /**
         */
        struct KeepAliveOptions {
            bool fEnabled{};
#if qStroika_Platform_Linux or qStroika_Platform_Windows
            optional<unsigned int>          fMaxProbesSentBeforeDrop;              // https://linux.die.net/man/7/tcp TCP_KEEPCNT
            optional<Time::DurationSeconds> fTimeIdleBeforeSendingKeepalives;      // https://linux.die.net/man/7/tcp TCP_KEEPIDLE
            optional<Time::DurationSeconds> fTimeBetweenIndividualKeepaliveProbes; // https://linux.die.net/man/7/tcp TCP_KEEPINTVL
#endif
            /**
             *  @see Characters::ToString ();
             */
            nonvirtual Characters::String ToString () const;
        };

        /**
         *  \par Example Usage
         *      \code
         *          ConnectionOrientedStreamSocket::Ptr      s  = ConnectionOrientedStreamSocket::New (SocketAddress::INET, Socket::STREAM);
         *          s.Connect (someSocketAddress);
         *          Sequence<ConnectionOrientedStreamSocket::Ptr> l;
         *          l.push_back (s);
         *      \endcode
         *
         *  \note Since ConnectionOrientedStreamSocket::Ptr is a smart pointer, the constness of the methods depends on whether they modify the smart pointer itself, not
         *        the underlying thread object.
         *
         *  \note   \em Thread-Safety   <a href="Thread-Safety.md#C++-Standard-Thread-Safety-For-Envelope-But-Ambiguous-Thread-Safety-For-Letter">C++-Standard-Thread-Safety-For-Envelope-But-Ambiguous-Thread-Safety-For-Letter</a>
         *          Note that we make Read, ReadNonBlocking, Connect, and Write () all const, so that they can be each called at the same time from different threads as other methods
         *          like GetPeerAddress ().
         *
         *          It is \em NOT however, legal to call Read (or ReadNonBlocking) at the same time from two different threads, nor Write at the same time from two
         *          different threads, nor Connect while already connected, nor Read/ReadNonBlocking/Write while not Connected (and so therefore not legal to call
         *          Connect while calling Read/Write).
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
             *  @see Socket::Close () - plus optionally handles GetAutomaticTCPDisconnectOnClose
             *
             *  \note - you don't have to use this Close () - using the base class close does the same thing,
             *          but these docs are here just to make that more clear - the extra close functionality.
             *
             *  @see GetAutomaticTCPDisconnectOnClose - if set - Close automatically calls Shutdown () for connection-oriented sockets.
             */
            nonvirtual void Close () const;

        public:
            /**
             *  \brief Connects to the argument sockAddr;
             *
             *  If explicit timeout given, and the connection doesn't complete in time, a timeout exception results (@see Execution::ThrowError (errc::timed_out)).
             *  A timeout of zero or less allows no wait - only a connection that completes at once succeeds - so a caller may pass
             *  what is left of a deadline, even once it has passed.
             *  If no explicit timeout is given, the OS default setting for timeouts will be used.
             * 
             *  \note ***Cancellation Point***
             */
            nonvirtual void Connect (const SocketAddress& sockAddr) const;
            nonvirtual void Connect (const SocketAddress& sockAddr, const Time::Duration& timeout) const;

        public:
            /**
             *  Waits for data as long as it takes, or as SetReceiveTimeout () allows.
             *
             *  \note Though Read () is a const method, can be done concurrently with most other const ConnectionOrientedStreamSocket methods,
             *        It is illegal (because useless and confusing) to do two reads (or ReadNonBlocking) at the same time. Read and Write maybe
             *        done simultaneously, from different threads.
             *
             *  \note ***Cancellation Point***
             */
            nonvirtual span<byte> Read (span<byte> into) const;

        public:
            /**
             *  \brief Non-blocking read: cross between AvailableToRead () and Read(): read as many bytes into 'into' bytes as will fit and are available
             *
             *  Returns the unexpected Streams::EWouldBlock if no data is available (and the socket is not at EOF), and else the bytes
             *  read: an empty span is EOF. As with Streams::InputStream::Ptr::ReadNonBlocking (), no activity stack is captured in
             *  that EWouldBlock, until Execution::ThrowIfFailed throws it.
             *
             *  \note Though ReadNonBlocking () is a const method, can be done concurrently with most other const ConnectionOrientedStreamSocket methods,
             *        it is illegal (because useless and confusing) to do two reads (or ReadNonBlocking) at the same time. Read and Write maybe
             *        done simultaneously, from different threads.
             *
             *  \pre into.size () >= 1
             */
            nonvirtual Common::StdCompat::expected<span<byte>, Streams::EWouldBlock> ReadNonBlocking (span<byte> into) const;

        public:
            /**
             *  \brief Non-blocking: return nullopt if no data available, 0 on known EOF, or number of bytes known available
             */
            nonvirtual optional<size_t> AvailableToRead () const;

        public:
            /**
             *  Waits for room as long as it takes, or as SetSendTimeout () allows.
             *
             *  A write to a connection the peer has closed throws (EPIPE, or ECONNRESET) - it raises no SIGPIPE, so a program need
             *  not ignore SIGPIPE for its sockets.
             *
             *  \note ***Cancellation Point***
             *        But on Windows, a Write bigger than the room left in the socket's send buffer can block part way through,
             *        in a send that an abort does not end: it waits for the room it needs first, then sends.
             */
            nonvirtual void Write (span<const byte> data) const;

        public:
            /**
             *  If there is a socket connected to the other side, return that peer's socket address.
             */
            nonvirtual optional<IO::Network::SocketAddress> GetPeerAddress () const;

        public:
            /**
             *  Automatically call Shutdown () when closing socket, and Wait this number of seconds to receive the
             *  peer's close acknowledgment. If missing, don't automatically call Shutdown, nor do any waiting for the acknowledgment.
             *
             *  @see SetAutomaticTCPDisconnectOnClose ()
             */
            nonvirtual optional<Time::DurationSeconds> GetAutomaticTCPDisconnectOnClose () const;

        public:
            /**
             *  @see GetAutomaticTCPDisconnectOnClose ()
             */
            nonvirtual void SetAutomaticTCPDisconnectOnClose (const optional<Time::DurationSeconds>& waitFor) const;

        public:
            /**
             *  See http://man7.org/linux/man-pages/man7/socket.7.html - option SO_LINGER
             *
             *  If MISSING, then SO_LINGER is disabled - the default. This means a socket close
             *  will make best effort delivery, but close wont BLOCK until data delivered.
             *
             *  If PRESENT, then the value is the number of seconds close will wait to finish
             *  delivering data.
             *
             *  \note   If you see (netstat -an) lots of TIME_WAIT state sockets, you can generally
             *          eliminate them with SetLinger (0); However, this is generally not advisable,
             *          as close() will send a  RST (connection reset) which indicates an error condition.
             *          (see http://stackoverflow.com/questions/3757289/tcp-option-so-linger-zero-when-its-required)
             *
             *  @see SetLinger ()
             */
            nonvirtual optional<int> GetLinger () const;

        public:
            /**
             *  @see GetLinger ()
             */
            nonvirtual void SetLinger (const optional<int>& linger) const;

        public:
            /**
             *  \brief How long a blocking Read waits for data before failing - nullopt (the default): as long as it takes
             *
             *  A Read that waits longer throws (errc::timed_out). It bounds each wait for data, not a whole exchange: a Read that
             *  gets any returns it. ReadNonBlocking and AvailableToRead never wait, so it does not touch them.
             *
             *  \note On Windows, a socket whose Read or Write timed out is left in an undefined state - close it (@see
             *        https://learn.microsoft.com/en-us/windows/win32/api/winsock/nf-winsock-setsockopt, SO_RCVTIMEO).
             *
             *  @see SetReceiveTimeout ()
             *  @see http://man7.org/linux/man-pages/man7/socket.7.html - option SO_RCVTIMEO
             */
            nonvirtual optional<Time::Duration> GetReceiveTimeout () const;

        public:
            /**
             *  \pre timeout == nullopt or *timeout > 0s
             *
             *  @see GetReceiveTimeout ()
             */
            nonvirtual void SetReceiveTimeout (const optional<Time::Duration>& timeout) const;

        public:
            /**
             *  \brief How long a blocking Write waits for room - the peer taking none of what was sent - before failing - nullopt
             *         (the default): as long as it takes
             *
             *  A Write that waits longer throws (errc::timed_out). It bounds each wait for room, not a whole Write, which may take
             *  longer while the peer keeps taking data. On Windows a Write's data must all be buffered within it, so there it
             *  fails when the peer takes too little in that time.
             *
             *  \note On Windows, a socket whose Read or Write timed out is left in an undefined state - close it.
             *
             *  @see SetSendTimeout ()
             *  @see http://man7.org/linux/man-pages/man7/socket.7.html - option SO_SNDTIMEO
             */
            nonvirtual optional<Time::Duration> GetSendTimeout () const;

        public:
            /**
             *  \pre timeout == nullopt or *timeout > 0s
             *
             *  @see GetSendTimeout ()
             */
            nonvirtual void SetSendTimeout (const optional<Time::Duration>& timeout) const;

        public:
            /**
             *  \brief Is this socket configured to use TCP keepalives (SO_KEEPALIVE)
             *
             *  @see https://linux.die.net/man/3/setsockopt (SO_KEEPALIVE)
             */
            nonvirtual KeepAliveOptions GetKeepAlives () const;

        public:
            /**
             *  @see GetKeepAlives
             *  @see KeepAliveOptions
             */
            nonvirtual void SetKeepAlives (const KeepAliveOptions& keepalive) const;

        public:
            /**
             *  Is the TCP_NODELAY algorithm being used? Generally - this increases latency, for the benefit of better bandwidth utilization.
             * 
             *  See https://brooker.co.za/blog/2024/05/09/nagle.html for hints about if its right for you?
             */
            nonvirtual bool GetTCPNoDelay () const;

        public:
            /**
             */
            nonvirtual void SetTCPNoDelay (bool noDelay) const;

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
            [[deprecated ("Since Stroika v3.0d15 use span{} overload")]] size_t Read (byte* intoStart, byte* intoEnd) const
            {
                return Read (span{intoStart, intoEnd}).size ();
            }
            [[deprecated ("Since Stroika v3.0d15 - use span overload")]] void Write (const byte* start, const byte* end) const
            {
                Write (span{start, end});
            }
            [[deprecated ("Since Stroika v3.0d15 - use span overload")]] optional<size_t> ReadNonBlocking (byte* intoStart, byte* intoEnd) const
            {
                if (intoStart == nullptr) {
                    return this->AvailableToRead ();
                }
                if (auto o = ReadNonBlocking (span{intoStart, intoEnd})) {
                    return o->size ();
                }
                return nullopt;
            }
        };

        /**
         */
        class _IRep : public Socket::_IRep {
        public:
            virtual ~_IRep () = default;
            // return true on success, and false on failure (if e != nullptr) - if e == nullptr - just throws as normal
            virtual void       Connect (const SocketAddress& sockAddr, const optional<Time::Duration>& timeout) const       = 0;
            virtual span<byte> Read (span<byte> into) const                                                                 = 0;
            virtual Common::StdCompat::expected<span<byte>, Streams::EWouldBlock> ReadNonBlocking (span<byte> into) const   = 0;
            virtual optional<size_t>                                              AvailableToRead () const                  = 0;
            virtual void                                                          Write (span<const byte> data) const       = 0;
            virtual optional<IO::Network::SocketAddress>                          GetPeerAddress () const                   = 0;
            virtual optional<Time::DurationSeconds>                               GetAutomaticTCPDisconnectOnClose () const = 0;
            virtual void             SetAutomaticTCPDisconnectOnClose (const optional<Time::DurationSeconds>& waitFor)      = 0;
            virtual KeepAliveOptions GetKeepAlives () const                                                                 = 0;
            virtual void             SetKeepAlives (const KeepAliveOptions& keepAliveOptions)                               = 0;
            virtual bool             GetTCPNoDelay () const                                                                 = 0;
            virtual void             SetTCPNoDelay (bool noDelay)                                                           = 0;
        };

        /**
         */
        Ptr New (SocketAddress::FamilyType family, Type socketKind = Type::STREAM, const optional<IPPROTO>& protocol = {});

        /**
         *  \brief create a ConnectionOrientedStreamSocket::Ptr, and connect to the given address.
         *
         *  Shorthand for:
         *          ConnectionOrientedStreamSocket::Ptr  s = ConnectionOrientedStreamSocket::New (sockAddr.GetAddressFamily (), Socket::STREAM);
         *          s.Connect (someSocketAddress);
         *          return s;
         */
        Ptr NewConnection (const SocketAddress& sockAddr);

        /**
         * \brief Create a pair of sockets which talk locally, directly to one another (both endpoints on this machine)
         * 
         * 
         *  \see https://man7.org/linux/man-pages/man2/socketpair.2.html
         * 
         *  \par Example Usage:
         *      \code
         *          // both pairs equal - and can use EITHER as from and either as 'to'
         *          auto [fromRawSocket, toRawSocket] = ConnectionOrientedStreamSocket::NewPair (SocketAddress::INET);
         *          auto fromStrm = TextToBinary::Writer::New (SocketStream::New (fromRawSocket));
         *          auto toStrm   = BinaryToText::Reader::New (SocketStream::New (toRawSocket));
         *          fromStrm.Write ("Hello");
         *          fromStrm.Flush ();
         *          fromStrm.Close ();          // Close socket, so ReadAll gets ALL
         *          auto readData = toStrm.ReadAll ();
         *          EXPECT_EQ (readData, "Hello");
         * 
         *  note could be implemented with ::socketpair() API, or equivalent to
         *      \code
         *          // Create a Listening master socket, bind it, and get it listening
         *          // Just needed temporarily to create the socketpair, then it can be closed when it goes out of scope
         *          auto connectionOrientedMaster = ConnectionOrientedMasterSocket::New (family, socketKind, protocol);
         *          connectionOrientedMaster.Bind (SocketAddress{LocalHost (family)});
         *          connectionOrientedMaster.Listen (1);
         *          // now make a NEW socket, with the bound address and connect;
         *          auto one = ConnectionOrientedStreamSocket::NewConnection (*connectionOrientedMaster.GetLocalAddress ());
         *          auto two = connectionOrientedMaster.Accept ();
         *          return make_tuple (one, two);         
         *      \endcode
         */
        tuple<Ptr, Ptr> NewPair (SocketAddress::FamilyType family = SocketAddress::INET, Type socketKind = STREAM,
                                 const optional<IPPROTO>& protocol = {});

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

namespace Stroika::Foundation::Execution::WaitForIOReadySupport {

    // Specialize to override GetSDKPollable
    template <typename T>
    struct DefaultTraits;
    template <>
    struct DefaultTraits<IO::Network::ConnectionOrientedStreamSocket::Ptr> {
        using HighLevelType = IO::Network::ConnectionOrientedStreamSocket::Ptr;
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
#include "ConnectionOrientedStreamSocket.inl"

#endif /*_Stroika_Foundation_IO_Network_ConnectionOrientedStreamSocket_h_*/
