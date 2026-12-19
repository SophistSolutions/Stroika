/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#ifndef _Stroika_Framework_WebServer_Connection_h_
#define _Stroika_Framework_WebServer_Connection_h_ 1

#include "Stroika/Frameworks/StroikaPreComp.h"

#include <optional>

#include "Stroika/Foundation/Characters/String.h"
#include "Stroika/Foundation/Common/Common.h"
#include "Stroika/Foundation/Common/Property.h"
#include "Stroika/Foundation/Cryptography/SSL/ServerContext.h"
#include "Stroika/Foundation/Execution/Synchronized.h"
#include "Stroika/Foundation/IO/Network/HTTP/Exception.h"
#include "Stroika/Foundation/IO/Network/HTTP/KeepAlive.h"
#include "Stroika/Foundation/IO/Network/HTTP/MessageStartTextInputStreamBinaryAdapter.h"
#include "Stroika/Foundation/IO/Network/SocketStream.h"
#include "Stroika/Foundation/Streams/TextToBinary.h"
#include "Stroika/Foundation/Time/DateTime.h"

#include "Stroika/Frameworks/WebServer/InterceptorChain.h"
#include "Stroika/Frameworks/WebServer/Message.h"

/*
 *  \note Code-Status:  <a href="Code-Status.md#Beta">Beta</a>
 */

namespace Stroika::Frameworks::WebServer {

    using namespace Stroika::Foundation;
    using namespace Stroika::Foundation::IO;
    using namespace Stroika::Foundation::IO::Network;

    using Characters::String;
    using Time::TimePointSeconds;

    using Stroika::Foundation::IO::Network::HTTP::Headers;

    /**
     *  Write out files to %TEMP% dir, with logs of the details of the HTTP conversation, for debugging
     *  HTTP conversations.
     */
//#define qStroika_Frameworks_WebServer_Connection_DetailedMessagingLog 1
#ifndef qStroika_Frameworks_WebServer_Connection_DetailedMessagingLog
#if defined(qStroika_Framework_WebServer_Connection_DetailedMessagingLog)
#define qStroika_Frameworks_WebServer_Connection_DetailedMessagingLog qStroika_Framework_WebServer_Connection_DetailedMessagingLog
#else
#define qStroika_Frameworks_WebServer_Connection_DetailedMessagingLog 0
#endif
#endif

    /**
     *  This has a slight cost, so you might want to compile it out of the implementation.
     *  At least useful when debugging.
     */
//#define qStroika_Frameworks_WebServer_Connection_TrackExtraStats 0
#ifndef qStroika_Frameworks_WebServer_Connection_TrackExtraStats
#if defined(qStroika_Framework_WebServer_Connection_TrackExtraStats)
#define qStroika_Frameworks_WebServer_Connection_TrackExtraStats qStroika_Framework_WebServer_Connection_TrackExtraStats
#else
#define qStroika_Frameworks_WebServer_Connection_TrackExtraStats 1
#endif
#endif

// DEPRECATED NAMES - since 3.0d25 (to be removed in v3.0a1): Frameworks, plural, like every other qStroika_Frameworks_ name
#ifndef qStroika_Framework_WebServer_Connection_DetailedMessagingLog
#define qStroika_Framework_WebServer_Connection_DetailedMessagingLog qStroika_Frameworks_WebServer_Connection_DetailedMessagingLog
#endif
#ifndef qStroika_Framework_WebServer_Connection_TrackExtraStats
#define qStroika_Framework_WebServer_Connection_TrackExtraStats qStroika_Frameworks_WebServer_Connection_TrackExtraStats
#endif

    /**
     *  \brief  A Connection object represents the state (and socket) for an ongoing, active, HTTP Connection, managed by the ConnectionManager class
     *
     *  This tends to get used internally by the ConnectionManager, but you can use it directly. For example:
     *
     *  \par Example Usage
     *      \code
     *          Connection conn{acceptedSocketConnection,
     *                       Connection::Options{.fInterceptorChain = Sequence<Interceptor>{
     *                          Interceptor{
     *                              [=](Message* m) {
     *                                  Response& response = m->rwResponse ();
     *                                  response.rwHeaders ().server = "stroika-ssdp-server-demo";
     *                                  response.write (Stroika::Frameworks::UPnP::Serialize (d, dd));
     *                                  response.contentType = DataExchange::InternetMediaTypes::kXML;
     *                               }}}}};
     *          conn.SetRemainingConnectionMessages (Connection::Remaining{0, 0}); // disable keep-alives
     *          conn.ReadAndProcessMessage ();
     *      \endcode
     * 
     *  \note   \em Thread-Safety   <a href="Thread-Safety.md#C++-Standard-Thread-Safety">C++-Standard-Thread-Safety</a>
     */
    class Connection : Debug::AssertExternallySynchronizedChecker {
        Stroika_PropertyOwner (Connection);

    public:
        struct Options {
            /**
             *  This is largely required (though can be provided later). Without it, you don't get notified about progress of the HTTP connection.
             */
            InterceptorChain fInterceptorChain;

            /**
             *  These are the default/baseline response headers which will be provided on all responses (except possibly GET)
             */
            Headers fDefaultResponseHeaders;

            /**
             *  These are the default response headers for GET requests (if not provided, defaults to fDefaultResponseHeaders)
             */
            optional<Headers> fDefaultGETResponseHeaders;

            /**
             *  \see WebServer::Response::autoComputeETagResponse
             */
            optional<bool> fAutoComputeETagResponse;

            /**
             *  \see WebServer::Response::automaticTransferChunkSize (default is usually fine)
             */
            optional<size_t> fAutomaticTransferChunkSize;

            /**
             *  \see WebServer::Request::bodyEncoding;
             *  This set is intersected with REQUEST.acceptEncoding headers to select encoding to use in Response bodyEncoding
             *  (if nullopt, auto-computed based on what is supported in Stroika)
             */
            optional<Containers::Set<HTTP::ContentEncoding>> fSupportedCompressionEncodings;

            /**
             *  How long the connection may stay idle between requests before it is closed (ConnectionManager's
             *  Options::fIdleConnectionTimeout). A kept-alive response says so, in its Keep-Alive header (timeout=), so a client
             *  can stop using the connection before it is closed. Time::kInfinity: nothing said.
             */
            Time::DurationSeconds fIdleConnectionTimeout{Time::kInfinity};

            /**
             *  Given, the connection is HTTPS: TLS, with this context (ConnectionManager makes it once, from its Options::fTLS). Its
             *  handshake, as any read or write, waits at most the socket's own timeouts (ConnectionManager's
             *  Options::fClientStallTimeout) for each part of it.
             */
            Cryptography::SSL::ServerContext::Ptr fTLS;
        };

    public:
        /**
         */
        Connection ()                  = delete;
        Connection (const Connection&) = delete;
        Connection (const ConnectionOrientedStreamSocket::Ptr& s, const Options& options);

    public:
        ~Connection ();

    public:
        nonvirtual Connection& operator= (const Connection&) = delete;

    public:
        /**
         *  This returns the (two way) connection oriented stream socket (ptr) used by this connection.
         */
        Stroika_ReadOnlyProperty (ConnectionOrientedStreamSocket::Ptr, socket, GetSocket_);

    public:
        /**
         *  Access a (read-only) reference of the underlying connection request
         */
        Stroika_ReadOnlyProperty (const Request&, request, GetRequest_);

    public:
        /**
         *  Access a (read-only) reference of the underlying connection response
         */
        Stroika_ReadOnlyProperty (const Response&, response, GetResponse_);

    public:
        /**
         *  Access a reference to the underlying (modifiable) connection response
         */
        nonvirtual Response& rwResponse ();

    public:
        /**
         *  Mostly for debugging, but also for ongoing operational diagnostics (late season debugging ;-)).
         * 
         *  \note these are stats about the state of this connection, not connections in general
         */
        struct Stats {
            /**
             *  Unique (at a given time) 'ID' which can be used to track the connection stats across calls to get stats.
             *      (note fUniqueID is opaque integer)
             */
            Socket::PlatformNativeHandle fSocketID;

            /**
             *  Connection being processed, with data present (if false, then connection in list of polled connections waiting for data to be available)
             */
            optional<bool> fActive;

            /**
             *  When the connection object was created
             */
            TimePointSeconds fCreatedAt;

#if qStroika_Frameworks_WebServer_Connection_TrackExtraStats
            /**
             * A given connection can be used for mutliple messages. Track what message number this is on this connection.
             *
             *  \note for weird cases (pathological?) - this can be larger than the actual message number. If you have several
             *        failed calls to ReadHeaders(), for example, which should basically never happen (except for abuse).
             */
            unsigned int fReadAndProcessMessageNumber{0};

            /**
             * @brief Experimental state information - dont count on details or names. Subject to change.
             *        This is intended to be used for debugging and diagnostics.
             */
            enum class State : uint8_t {
                /**
                 *  This means the socket was created in response to an Accept() returning, but we never got any bytes of data
                 *  available on the socket (so far).
                 */
                eNew,

                /**
                 *  In the middle of reading/parsing headers (data available, actively processing)
                 */
                eReadingHeaders,

                /**
                 *
                 */
                ePausedIncompleteHeaders,

                /**
                 * @brief done reading (header part), now processing the message (interceptor chain)
                 */
                eProcessingInterceptorChain,

                /**
                 * @brief Finished processing message, and in process of flushing response, and checking/updating response headers.
                 */
                eFlushing,

                /**
                 * @brief Re-using connection for next message (keep-alive).
                 */
                eReadyForNextMessage,

                /**
                 * @brief Done with connection and ready to close it down (maybe cleanly closing, or maybe with exception)
                 */
                eClosing,
            };
            friend constexpr Foundation::Common::EnumBounds<State> EnumBoundsOf (State)
            {
                return {State::eNew, State::eClosing};
            }
            State fState{State::eNew};

            /**
             */
            optional<Traversal::Range<TimePointSeconds>> fMostRecentMessage;

            /**
             */
            optional<thread::id> fHandlingThread;

            /**
             *  \brief the address of the client which is talking to the server
             */
            optional<SocketAddress> fRemotePeerAddress;

            /**
             *  \brief last request
             */
            optional<String> fRequestWebMethod;

            /**
             *  \brief last requested URI (always relative uri)
             */
            optional<URI> fRequestURI;
#endif

            /**
             *  @see Characters::ToString ();
             */
            nonvirtual String ToString () const;
        };

    public:
        /**
          * \brief retrieve stats about this connection, like threads used, start/end times. NB: INTERNALLY SYNCRONIZED
          * 
          *     \note   \em Thread-Safety   <a href='#Internally-Synchronized-Thread-Safety'>Internally-Synchronized-Thread-Safety</a>
          */
        Stroika_ReadOnlyProperty (Stats, stats, GetStats_);

    public:
        /**
         *  \brief When this connection last went idle: its most recent ReadAndProcessMessage () returned - or, before the first, it was made.
         *
         *  ConnectionManager closes a connection idle longer than its Options::fIdleConnectionTimeout.
         */
        nonvirtual TimePointSeconds GetIdleSince () const;

    public:
        /**
         *  \brief When the request now being read began to come - while its header has come only in part; nullopt otherwise.
         *
         *  ConnectionManager closes a connection whose request's header is not all here Options::fRequestHeaderTimeout after it began.
         */
        nonvirtual optional<TimePointSeconds> GetIncompleteHeaderSince () const;

    public:
        /**
         */
        enum ReadAndProcessResult {
            eTryAgainLater, // Could mean success or some kinds of failure (like incomplete header/data), but try again later (so keep-alive results in this)
            eClose,
        };

    public:
        /**
         *  Return eTryAgainLater if 'keep alive' (or otherwise should try again - like incomplete input).
         *
         *  Over TLS (Options::fTLS), the first call does the handshake - on its caller's thread, as the constructor runs where
         *  connections are accepted - and returns eClose if that fails.
         */
        nonvirtual ReadAndProcessResult ReadAndProcessMessage () noexcept;

    public:
        /**
         *  \brief True if input has come that is read off the socket but not yet handled - so a poller of the socket is not woken
         *         by it: over TLS, a request pipelined behind the last, decrypted with it
         *
         *  Call it only from the thread that calls ReadAndProcessMessage, once that returns eTryAgainLater: if true, call it again.
         */
        nonvirtual bool HasInputBuffered () const;

    public:
        /**
         *  \brief What is left of this connection's keep-alive limits (@see HTTP::KeepAlive) - nullopt (or an unset field): none
         *
         *      o   fMessages: the requests it may yet serve, counting the one being handled - at 1 (or 0), that one is its last,
         *          answered "Connection: close". Each request counts it down.
         *      o   fTimeout: how long it may stay idle between requests - ConnectionManager closes it then, if its
         *          Options::fIdleConnectionTimeout would not first.
         *
         *  A request's Keep-Alive header (max, timeout) can lower these - each the smaller of the two (@see HTTP::KeepAlive::Merge).
         *
         *  \par Example Usage
         *      \code
         *          conn.remainingConnectionLimits = KeepAlive{0, 0}; // disable keep-alives
         *      \endcode
         */
        Stroika_Property (optional<HTTP::KeepAlive>, remainingConnectionLimits, GetRemainingConnectionLimits_, SetRemainingConnectionLimits_);

    private:
        nonvirtual ConnectionOrientedStreamSocket::Ptr GetSocket_ () const;
        nonvirtual const Request&                      GetRequest_ () const;
        nonvirtual const Response&                     GetResponse_ () const;
        nonvirtual Stats                               GetStats_ () const;
        nonvirtual optional<HTTP::KeepAlive> GetRemainingConnectionLimits_ () const;
        nonvirtual void                      SetRemainingConnectionLimits_ (const optional<HTTP::KeepAlive>& newRemainingConnectionLimits);

#if qStroika_Frameworks_WebServer_Connection_DetailedMessagingLog
    private:
        nonvirtual void WriteLogConnectionMsg_ (const String& msg) const;
#endif

    public:
        /**
         *  @see Characters::ToString ();
         */
        nonvirtual String ToString (bool abbreviatedOutput = true) const;

    private:
        struct MyMessage_ : Message {
            MyMessage_ (const ConnectionOrientedStreamSocket::Ptr& socket, const Streams::InputOutputStream::Ptr<byte>& socketStream,
                        const Headers& defaultResponseHeaders, const optional<bool> autoComputeETagResponse,
                        const optional<size_t>& automaticTransferChunkSize);

            // Only valid until the end of a successful ReadHeaders
            HTTP::MessageStartTextInputStreamBinaryAdapter::Ptr fMsgHeaderInTextStream;

            // If result bad, throw exception
            enum ReadHeadersResult {
                eIncompleteButMoreMayBeAvailable,
                eIncompleteDeadEnd,
                eCompleteGood
            };
            nonvirtual ReadHeadersResult ReadHeaders ();
        };

    private:
        // makes fSocketStream_ over fSocket_ - over TLS (fTLS_), the handshake - and wraps it in the messaging log where compiled in
        nonvirtual void OpenSocketStream_ ();

    private:
        // ReadAndProcessMessage's steps, in order - each called within its WriteContext
        nonvirtual MyMessage_::ReadHeadersResult ReadHeaders_ (); // MyMessage_::ReadHeaders, its result logged
        // when reading its header rejects the request (malformed, say): answers it with e's status, and "Connection: close"
        nonvirtual void AnswerRejectedRequest_ (const IO::Network::HTTP::Exception& e) noexcept;
        nonvirtual void ApplyDefaultResponseHeaders_ ();
        nonvirtual bool ApplyKeepAlive_ (); // whether the connection stays open after this message
        // the extension point: routes and other interceptors build the response here
        nonvirtual void InvokeInterceptorChain_ ();
        // reads, and drops, whatever of the request's body the handler did not read
        nonvirtual void DiscardUnreadRequestBody_ ();
        // answers 304 (Not Modified) where the request's If-None-Match names the response's ETag, and ends the response: returns
        // keepAlive, unless the response could not be ended
        nonvirtual bool EndResponse_ (bool keepAlive);

    private:
        enum class State_Flag_ : uint8_t {
            eNew,
            eReadingHeaders_Started,
            eFinishedReadingHeaders_Success,
            eFinishedReadingHeaders_Incomplete,
            eFinishedReadingHeaders_Failed,
            eInterceptorChain_Start,
            eInterceptorChain_Complete,
            eFlushing_Start,
            eFlushing_Done,
            eAborting,
        };
        // the state, for Stats - kept only with qStroika_Frameworks_WebServer_Connection_TrackExtraStats
        nonvirtual void SetState_ (State_Flag_ s);
        // writes makeMsg () - a String - to the qStroika_Frameworks_WebServer_Connection_DetailedMessagingLog log; calls it only
        // when that log is compiled in
        template <typename MAKE_MSG>
        nonvirtual void LogMsg_ (const MAKE_MSG& makeMsg) const;

    private:
        const InterceptorChain                                 fInterceptorChain_;
        const Headers                                          fDefaultResponseHeaders_;
        const optional<Headers>                                fDefaultGETResponseHeaders_;
        const optional<bool>                                   fAutoComputeETagResponse_;
        const optional<size_t>                                 fAutomaticTransferChunkSize_;
        const optional<Containers::Set<HTTP::ContentEncoding>> fSupportedCompressionEncodings_;
        const Time::DurationSeconds                            fIdleConnectionTimeout_;
        const Cryptography::SSL::ServerContext::Ptr            fTLS_;
        const ConnectionOrientedStreamSocket::Ptr              fSocket_;
        // fSocket_'s native socket, as the connection was made: what stats reports - on any thread, so without using fSocket_,
        // whose rep this connection's own thread changes (sets options, shuts down, closes)
        const Socket::PlatformNativeHandle    fSocketID_;
        Streams::InputOutputStream::Ptr<byte> fSocketStream_; // over TLS, null till the first ReadAndProcessMessage (the handshake)
        const TimePointSeconds                fConnectionStartedAt_{};
        TimePointSeconds                      fIdleSince_{};
        optional<TimePointSeconds>            fIncompleteHeaderSince_; // @see GetIncompleteHeaderSince
        // replaced for each request - but kept, between ReadAndProcessMessage calls, while its header has come only in part (so
        // its response is not completed): it holds what was read of it
        unique_ptr<MyMessage_>    fMessage_;
        optional<HTTP::KeepAlive> fRemaining_;
#if qStroika_Frameworks_WebServer_Connection_TrackExtraStats
        atomic<State_Flag_> fState_{State_Flag_::eNew}; // always increases during a single ReadHeaders invocation (but it reversts between).
        atomic<unsigned int> fReadAndProcessMessageNumber_{0};
        atomic<bool>         fKeepAlive_{true};
        struct Stats2Capture_ {
            optional<TimePointSeconds> fMessageStart;
            optional<TimePointSeconds> fMessageCompleted;
            optional<SocketAddress>    fPeer;
            optional<String>           fWebMethod;
            optional<URI>              fRequestURI;
            optional<thread::id>       fHandlingThread;
        };
        static_assert (is_default_constructible_v<Stats2Capture_>);
        Execution::Synchronized<Stats2Capture_> fExtraStats_;
#endif
#if qStroika_Frameworks_WebServer_Connection_DetailedMessagingLog
        Streams::OutputStream::Ptr<Characters::Character> fLogConnectionState_;
#endif

    public:
        // DEPRECATED - kept only so code written for older Stroika versions keeps compiling
        [[deprecated ("Since Stroika v3.0d7 - use the Options object with basically the same values")]] explicit Connection (
            const ConnectionOrientedStreamSocket::Ptr& s, const InterceptorChain& interceptorChain = {}, const Headers& defaultResponseHeaders = {},
            const optional<Headers>& defaultGETResponseHeaders = nullopt, const optional<bool> autoComputeETagResponse = nullopt);
    };

}

/*
 ********************************************************************************
 ***************************** Implementation Details ***************************
 ********************************************************************************
 */
#include "Connection.inl"

#endif /*_Stroika_Framework_WebServer_Connection_h_*/
