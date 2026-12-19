/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#ifndef _Stroika_Framework_WebServer_ConnectionManager_h_
#define _Stroika_Framework_WebServer_ConnectionManager_h_ 1

#include "Stroika/Frameworks/StroikaPreComp.h"

#include <atomic>
#include <list>
#include <memory>

#include "Stroika/Foundation/Common/Property.h"
#include "Stroika/Foundation/Containers/Collection.h"
#include "Stroika/Foundation/Containers/KeyedCollection.h"
#include "Stroika/Foundation/Containers/Set.h"
#include "Stroika/Foundation/Cryptography/SSL/ServerContext.h"
#include "Stroika/Foundation/Execution/Synchronized.h"
#include "Stroika/Foundation/Execution/ThreadPool.h"
#include "Stroika/Foundation/Execution/UpdatableWaitForIOReady.h"
#include "Stroika/Foundation/IO/Network/HTTP/Headers.h"
#include "Stroika/Foundation/IO/Network/Listener.h"
#include "Stroika/Foundation/IO/Network/SocketAddress.h"
#include "Stroika/Foundation/Math/Statistics.h"

#include "Stroika/Frameworks/WebServer/CORS.h"
#include "Stroika/Frameworks/WebServer/Connection.h"
#include "Stroika/Frameworks/WebServer/Request.h"
#include "Stroika/Frameworks/WebServer/Response.h"
#include "Stroika/Frameworks/WebServer/Router.h"

/**
 *  \note Code-Status:  <a href="Code-Status.md#Beta">Beta</a>
 */

namespace Stroika::Frameworks::WebServer {

    using namespace Stroika::Foundation;
    using Characters::String;
    using Common::KeyValuePair;
    using Containers::Collection;
    using Containers::Set;
    using IO::Network::HTTP::Headers;
    using Math::CommonStatistics;
    using Time::Duration;
    using Traversal::Iterable;

    /**
     *  This class is a useful helper for managing a set of connections. You can start it and stop it
     *  (it maintains internal threads). And you can hand it Connections, along with a set of handlers,
     *  and it will monitor the connections, and when any is ready with more input, it will assign the
     *  appropriate handler to handle the request, and produce the response.
     *
     *  \note The connection manager supports HTTP keep-alives, to keep the connection open.
     *
     *  \note Default ordering for interceptors:
     *        interceptors += earlyInterceptors;
     *        interceptors += beforeInterceptors;
     *        interceptors += router;
     *        interceptors += afterInterceptors;
     *
     *  \note   \em Thread-Safety   <a href="Thread-Safety.md#Internally-Synchronized-Thread-Safety">Internally-Synchronized-Thread-Safety</a>
     * 
     *  TODO:
     *      @todo We could allow updating most of these parameters. Some easily (like ServerHeader). Some would require stopping the
     *            connections, and rebuilding the list of threads etc (cuz must redo bindings). For now, KISS,
     *            and only allow modifications as needed.
     */
    class ConnectionManager {
        Stroika_PropertyOwner (ConnectionManager);

    public:
        /**
         *  \brief ConnectionManager::Options specify things like default headers, caching policies, binding flags (not bindings), thread count
         */
        struct Options {

            /**
             *  The most TCP connections open at once - each accepted one, handling a request or idle between them. One more makes
             *  room by closing the connection idle longest (only waiting for a request that may never come - a client reconnects as
             *  it needs), or - with every one handling a request - is answered 503 (Service Unavailable) and closed, counted in
             *  Statistics::ConnectionStatistics::fRequestsRejected.
             *
             *  Also the basis of fMaxConcurrentlyHandledConnections's and fTCPBacklog's defaults.
             */
            unsigned int fMaxConnections{kDefault_MaxConnections};

            /**
             *  This is basically the number of threads to use. Defaults to fMaxConnections / 12 - most connections are idle between
             *  requests - but at least 3: with as many waiting, one browser's burst of parallel requests (up to six) without a 503.
             *
             *  As many requests again can wait for a free thread; a request beyond that is answered 503 (Service Unavailable) at once,
             *  and counted in Statistics::ConnectionStatistics::fRequestsRejected.
             */
            optional<unsigned int> fMaxConcurrentlyHandledConnections;

            /**
             *  How the listening sockets bind: by default despite old connections, so a restarted server listens again at once
             */
            ConnectionOrientedMasterSocket::BindFlags fBindFlags{kDefault_BindFlags};

            /**
             *  fDefaultResponseHeaders may be used to specify initial{default} values for some HTTP Response headers.
             *  It can be used for specifying any non-standard HTTP headers to add to all responded (like X-Foobar: value).
             *  It can be used to specify a default 'Server' header - by default, kDefault_Headers's.
             *  This is equivalent to adding an interceptor early in the interceptor chain, and calling
             *      response.rwHeaders (fDefaultResponseHeaders);
             * 
             *  Probably not a good idea to specify things like contentLength, etc here. That may produce bad results.
             *  @todo consider listing a stronger set of requirements for what headings can and cannot be set?)
             * 
             * This is also a good place to add defaults like:
             *      "Content-Type": DataExchange::InternetMediaTypes::kOctetStream (which was done automatically by Stroika before 2.1b10)
             */
            Headers fDefaultResponseHeaders{kDefault_Headers};

            /**
             *  fDefaultGETResponseHeaders - like fDefaultResponseHeaders - may be used to specify initial{default} values for some HTTP headers,
             *  but it is only applied to GET requests (in addition to those applied from fDefaultResponseHeaders which applied to all responses).
             * 
             *  An example of something that makes sense to apply here would be Cache-Control settings (since these are unneeded on other HTTP methods
             *  typically).
             */
            optional<Headers> fDefaultGETResponseHeaders;

            /**
             *  Options for how the HTTP Server handles CORS (mostly HTTP OPTIONS requests)
             */
            CORSOptions fCORS;

            /**
             *  \brief sets the initial value for each Response. Harmless except for the slight performance cost (wont always work) - see Response::autoComputeETag
             */
            bool fAutoComputeETagResponse{kDefault_AutoComputeETagResponse};

            /**
             *  This feature causes sockets to automatically flush their data - and avoid connection reset - when possible.
             *  This makes the closing socket process more costly and slow, so is optional, but is on by default because it makes
             *  communications more reliable.
             *
             *  Turn this on - especially - if you see connection reset when clients talk to the Stroika web-server (TCP RST sent).
             */
            Duration fAutomaticTCPDisconnectOnClose{kDefault_AutomaticTCPDisconnectOnClose};

            /**
             *  A connection with no request in progress - kept alive after one, or yet to send its first - is closed once idle this
             *  long (within half again, or 15 seconds, whichever is less). Clients reopen a closed keep-alive connection when they
             *  need one; a client that vanishes without closing its end (asleep, off the network) would otherwise hold its socket
             *  until the ConnectionManager is destroyed. Time::kInfinity: never. A request's Keep-Alive header (timeout) can make
             *  it shorter for its connection (@see Connection::remainingConnectionLimits). Kept-alive responses say what it is
             *  (Keep-Alive: timeout=), so a client can stop using the connection first.
             *
             *  The default is nginx's (keepalive_timeout, 75 seconds): like nginx, this server holds an idle connection in a poller,
             *  not a thread, so keeping one costs little - unlike Apache, whose 5 seconds suits a worker held per connection.
             *
             *  \pre fIdleConnectionTimeout > 0s
             */
            Time::DurationSeconds fIdleConnectionTimeout{75s};

            /**
             *  All of a request's header must be received within this long of its first byte - its arrival, not its processing,
             *  which starts only once all of it is here. A connection whose header has not all come by then is closed, with no
             *  response. A client sending its header a byte now and then is never idle, so fIdleConnectionTimeout alone would
             *  leave it open. Checked as fIdleConnectionTimeout is: within half again, or 15 seconds, whichever is less.
             *  Time::kInfinity: no limit.
             *
             *  The default is nginx's (client_header_timeout, 60 seconds).
             *
             *  \pre fRequestHeaderTimeout > 0s
             */
            Time::DurationSeconds fRequestHeaderTimeout{60s};

            /**
             *  While a request is handled - its body read, its response sent - how long the client may go without moving any
             *  bytes: sending none of the body being waited for, or taking none of the response waiting to go. Not a limit on
             *  the whole transfer: an upload or download of gigabytes, taking hours, is fine while bytes keep moving. One stalled
             *  longer has its connection closed, freeing the thread handling it. Time::kInfinity: no limit.
             *
             *  Each blocking read and write of the connection's socket is bounded so (SO_RCVTIMEO, SO_SNDTIMEO). A write on Windows
             *  copies a whole chunk of the response (@see fAutomaticTransferChunkSize) before returning, so there the client must
             *  take less than a chunk in this time to count as stalled.
             *
             *  The default is Apache's (Timeout) and nginx's (client_body_timeout, send_timeout): 60 seconds. Shorter frees a
             *  thread sooner; longer forgives a link that stalls a while, as mobile and radio links can, recovering.
             *
             *  \pre fClientStallTimeout > 0s
             */
            Time::DurationSeconds fClientStallTimeout{60s};

            /**
             * @see Socket::SetLinger () - SO_LINGER
             */
            optional<int> fLinger;

            /**
             *  Sets TCP_NODELAY: turns off Nagle's algorithm, which holds back a small write to send it with the next - so lower
             *  latency, for more packets.
             * 
             *  See https://brooker.co.za/blog/2024/05/09/nagle.html for hints about if its right for you?
             */
            bool fTCPNoDelay{kDefault_TCPNoDelay};

            /**
             * mostly for debugging - so easier to segregate names of threads if you have 
             * multiple thread pools/connection managers
             */
            optional<String> fThreadPoolName;

            /**
             *  Statistics are available (from the statistics()) property whether this is true or false. But this
             *  controls whether or not extra statistics are collected and made available.
             * 
             *  Note collecting statistics costs a modest amount of memory and time.
             */
            bool fCollectStatistics{false};

            /**
             *  This controls the time used to compute field statistics().fConnections.fConnectionsPiningForTheFjords
             */
            Duration fConnectionPiningForTheFjordsDelay{5s};

            /**
             *  The number of new TCP connections the kernel will buffer before the application has a chance to accept.
             *
             *  This can typically be left unset: it defaults to fMaxConnections / 4 (at least 3) - a burst of new connections a
             *  quarter of the limit. What makes sense depends on how fast connections arrive, against how long each lasts: often,
             *  make this larger; seldom, smaller.
             *
             *  @see http://man7.org/linux/man-pages/man2/listen.2.html
             */
            optional<unsigned int> fTCPBacklog;

            /**
             *  \brief controls whether to use Transfer-Coding: chunked or not
             * 
             *  \see WebServer::Connection::Options::fAutomaticTransferChunkSize
             *  \see WebServer::Response::automaticTransferChunkSize
             */
            optional<size_t> fAutomaticTransferChunkSize;

            /**
             *  \brief override the set of compression encodings the WebServer supports (default is all the Stroika implementation is built to support)
             * 
             *  \see WebServer::Connection::Options::fSupportedCompressionEncodings
             */
            optional<Containers::Set<HTTP::ContentEncoding>> fSupportedCompressionEncodings;

            /**
             *  \brief Given, every connection is HTTPS: TLS, with this private key and certificate
             *
             *  The context they make is made once, as the ConnectionManager is constructed - which throws if Stroika has no TLS
             *  provider (built without OpenSSL). Each connection's handshake is done as its first request is read, on the thread
             *  that handles it - not the one accepting connections.
             *
             *  To serve both http and https, use two ConnectionManagers - one on each port - with the same routes.
             */
            optional<Cryptography::SSL::ServerContext::Options> fTLS;

            static constexpr unsigned int                              kDefault_MaxConnections{64};
            static constexpr ConnectionOrientedMasterSocket::BindFlags kDefault_BindFlags{};
            static inline const Headers kDefault_Headers{Iterable<KeyValuePair<String, String>>{{IO::Network::HTTP::HeaderName::kServer, "Stroika/3.0"sv}}};
            // its own (dynamic) initialization uses it: compilers warn there, not just at uses
            DISABLE_COMPILER_MSC_WARNING_START (4996);
            DISABLE_COMPILER_GCC_WARNING_START ("GCC diagnostic ignored \"-Wdeprecated-declarations\"");
            DISABLE_COMPILER_CLANG_WARNING_START ("clang diagnostic ignored \"-Wdeprecated-declarations\"");
            [[deprecated ("Since Stroika v3.0d26 use CORSOptions{}")]] static inline const CORSOptions kDefault_CORS{};
            DISABLE_COMPILER_CLANG_WARNING_END ("clang diagnostic ignored \"-Wdeprecated-declarations\"");
            DISABLE_COMPILER_GCC_WARNING_END ("GCC diagnostic ignored \"-Wdeprecated-declarations\"");
            DISABLE_COMPILER_MSC_WARNING_END (4996);
            static constexpr bool          kDefault_AutoComputeETagResponse{true};
            static constexpr Duration      kDefault_AutomaticTCPDisconnectOnClose{2.0s};
            static constexpr optional<int> kDefault_Linger{nullopt}; // intentionally optional-valued
            static constexpr bool kDefault_TCPNoDelay{true}; // https://brooker.co.za/blog/2024/05/09/nagle.html (defaults to NO DELAY - disable Nagle - because we are careful to only write once when the response is fully read)
        };
        static const Options kDefaultOptions;

    public:
        /**
         */
        ConnectionManager (const SocketAddress& bindAddress, const Sequence<Route>& routes, const Options& options = kDefaultOptions);
        ConnectionManager (const Traversal::Iterable<SocketAddress>& bindAddresses, const Sequence<Route>& routes, const Options& options = kDefaultOptions);
        ConnectionManager (const ConnectionManager&) = delete;
        /**
         *  \pre not called from one of its own handlers (a Route's, or an interceptor's): they run on its threads, which destroying
         *       it aborts, then waits for - and a thread never waits for itself (Thread asserts it).
         */
#if qStroika_Foundation_Debug_DefaultTracingOn
        ~ConnectionManager ();
#else
        ~ConnectionManager () = default;
#endif

    public:
        nonvirtual ConnectionManager& operator= (const ConnectionManager&) = delete;

    private:
        // a named key extractor: a lambda's type here has internal linkage on clang, MSVC and g++ before 15, and ConnectionStats_,
        // whose type uses it, is called from other .cpp files (inline, by the connections property)
        struct StatsSocketID_ {
            auto operator() (const Connection::Stats& t) const
            {
                return t.fSocketID;
            }
        };
        using My_Traits_ = Containers::KeyedCollectionSupport::DefaultTraits<Connection::Stats, Socket::PlatformNativeHandle, StatsSocketID_>;

    public:
        using ConnectionStatsCollection = Containers::KeyedCollection<Connection::Stats, Socket::PlatformNativeHandle, My_Traits_>;

    public:
        /**
         *  Get the list of interceptors after the private ConnectionManager interceptors (e.g. router).
         * @see beforeInterceptors
         * 
         *  @see earlyInterceptors, beforeInterceptors, AddInterceptor, RemoveInterceptor to maintain the list of interceptors
         * 
         *  \note ordering is  earlyInterceptors => beforeInterceptors => router => afterInterceptors;
         */
        Stroika_Property (Sequence<Interceptor>, afterInterceptors, GetAfterInterceptors_, SetAfterInterceptors_);

    public:
        /**
         *  Get the list of interceptors before the private ConnectionManager interceptors (e.g. router).
         * 
         *  @see earlyInterceptors, afterInterceptors, AddInterceptor, RemoveInterceptor to maintain the list of interceptors
         * 
         *  \note ordering is  earlyInterceptors => beforeInterceptors => router => afterInterceptors;
         */
        Stroika_Property (Sequence<Interceptor>, beforeInterceptors, GetBeforeInterceptors_, SetBeforeInterceptors_);

    public:
        /**
         *  \brief Return the socket addresses the webserver (connection manager) is listening on (to serve web content) - as
         *         bound: with the port the OS chose, where SocketAddress::kAnyPort was given (@see IO::Network::Listener::GetBindings).
         */
        Stroika_ReadOnlyProperty (Traversal::Iterable<SocketAddress>, bindings, GetBindings_);

    public:
        /**
         *  Each connection maybe active (currently engaged in the threadpool processing) or inactive (waited on via select/epoll).
         *  To see just summary statistics, use the statistics() property () of this class.
         */
        Stroika_ReadOnlyProperty (ConnectionStatsCollection, connections, ConnectionStats_);

    public:
        /**
         *  \brief The interceptor that turns an exception from handling a request into its response: DefaultFaultInterceptor{},
         *         unless set to another, or to none (nullopt)
         *
         *  Every interceptor can engage in fault handling (Interceptor::HandleFault); this is one place to say how faults are
         *  handled. It is among the early interceptors (@see earlyInterceptors).
         */
        Stroika_Property (optional<Interceptor>, defaultFaultInterceptor, GetDefaultFaultInterceptor_, SetDefaultFaultInterceptor_);

    public:
        // DEPRECATED - kept only so code written for older Stroika versions keeps compiling
        [[deprecated ("Since Stroika v3.0d26 use defaultFaultInterceptor")]] decltype (defaultFaultInterceptor)& defaultErrorHandler{defaultFaultInterceptor};

    public:
        /**
         *  Get/Set the list of interceptors early interceptors. These default to:
         *      earlyInterceptors += ServerHeadersInterceptor_{serverHeader, corsSupportMode};
         *      if (defaultFaultInterceptor) {
         *          earlyInterceptors += *defaultFaultInterceptor;
         *      }
         * 
         *  @see beforeInterceptors, afterInterceptors, AddInterceptor, RemoveInterceptor to maintain the list of interceptors
         * 
         *  \note ordering is  earlyInterceptors => beforeInterceptors => router => afterInterceptors;
         */
        Stroika_Property (Sequence<Interceptor>, earlyInterceptors, GetEarlyInterceptors_, SetEarlyInterceptors_);

    public:
        /**
         *  Returns the 'effective' options after applying defaults, not (generally) the original options.
         */
        Stroika_ReadOnlyProperty (const Options&, options, GetOptions_);

    public:
        /**
         *  Basic statistics about the state of the ConnectionManager (webserver).
         */
        struct Statistics {
            /**
             */
            struct ThreadPool : Execution::ThreadPool::Statistics {
                size_t fThreadEntryCount{};

                /**
                 *  See Characters::ToString ()
                 */
                nonvirtual Characters::String ToString () const;
            };
            ThreadPool fThreadPool;

            /**
             * NOTE - call 'connections' property to get full details... - not summary stats
             */
            struct ConnectionStatistics {
                /**
                 *  Number of sockets with TCP connections between the server web server clients.
                 */
                size_t fNumberOfOpenConnections{};

                /**
                 *  The subset of open connections where there is current activity, such as reading headers,
                 *  or processing the body of the request, or sending the response (a thread allocated to doing work for this connection).
                 */
                size_t fNumberOfActiveConnections{};

                /**
                 *  Each connection that still exists has been open for a given amount of time. Median of those.
                 */
                CommonStatistics<Duration> fDurationOfOpenConnections;

                /**
                 *  Each connection will in general serve many requests (due to connection keep-alives). This computes 
                 *  the median duration of currently open requests.   @todo CLARIFY
                 * 
                 *  \note REQUIRES qStroika_Frameworks_WebServer_Connection_TrackExtraStats (maybe @todo use options.fCollectStats)
                 */
                CommonStatistics<Duration> fDurationOfOpenConnectionsRequests;

                /**
                 *  Each connection will in general serve many requests (due to connection keep-alives). This computes 
                 *  the median duration of currently active connection requests.
                 * 
                 *  \note REQUIRES qStroika_Frameworks_WebServer_Connection_TrackExtraStats (maybe @todo use options.fCollectStats)
                 */
                CommonStatistics<Duration> fDurationOfActiveConnectionsRequests;

                /**
                 *  Count the number of currently running requests which have taken longer than options.fConnectionPiningForTheFjordsDelay
                 * 
                 *  This can help to detect deadlocked/or problematically slow web service APIs.
                 * 
                 *  If this number is non-zero, try the connections () property, and look through for connections with problematic times.
                 * 
                 *  \note REQUIRES qStroika_Frameworks_WebServer_Connection_TrackExtraStats (maybe @todo use options.fCollectStats)
                 */
                size_t fConnectionsPiningForTheFjords{};

                /**
                 *  Requests answered 503 (Service Unavailable) since the ConnectionManager was made, because every handler thread was
                 *  busy and as many requests again were waiting for one, or because Options::fMaxConnections were open and none was
                 *  idle. Not zero says the server fell behind: more handler threads (Options::fMaxConcurrentlyHandledConnections), or
                 *  a higher Options::fMaxConnections, may help.
                 */
                size_t fRequestsRejected{};

                /**
                 *  See Characters::ToString ()
                 */
                nonvirtual Characters::String ToString () const;
            };

            /*
             *  \brief statistics about current and recent connections and request durations.
             * 
             *  \see connections() property for more details about currently connected sockets.
             */
            ConnectionStatistics fConnections;

            /**
             *  See Characters::ToString ()
             */
            nonvirtual Characters::String ToString () const;
        };

    public:
        /**
         *  Then this can be used to fetch the current thread pool statistics.
         * 
         *  \note set options.fCollectStatistics = true to use this most effectively - some information maybe missing if this is not set.
         */
        Stroika_ReadOnlyProperty (Statistics, statistics, ComputeStatistics_);

    private:
        // can be expensive: consider caching, so recomputed at most every 30 seconds or so (controlled by an Options field)
        nonvirtual Statistics ComputeStatistics_ () const;

    private:
        nonvirtual Sequence<Interceptor> GetAfterInterceptors_ () const;
        nonvirtual void                  SetAfterInterceptors_ (const Sequence<Interceptor>& newAfterInterceptors);
        nonvirtual Sequence<Interceptor> GetBeforeInterceptors_ () const;
        nonvirtual void                  SetBeforeInterceptors_ (const Sequence<Interceptor>& newBeforeInterceptors);
        nonvirtual Traversal::Iterable<SocketAddress> GetBindings_ () const;
        nonvirtual optional<Interceptor> GetDefaultFaultInterceptor_ () const;
        nonvirtual void                  SetDefaultFaultInterceptor_ (const optional<Interceptor>& newDefaultFaultInterceptor);
        nonvirtual Sequence<Interceptor> GetEarlyInterceptors_ () const;
        nonvirtual void                  SetEarlyInterceptors_ (const Sequence<Interceptor>& newEarlyInterceptors);
        nonvirtual const Options&        GetOptions_ () const;

    public:
        /**
         *  These 'before' and 'after' values are relative to the router, which towards the end of the chain.
         * 
         *  \note ordering is  earlyInterceptors => beforeInterceptors => router => afterInterceptors;
         */
        enum class InterceptorAddRelativeTo {
            ePrependsToEarly,
            ePrepend,
            eAppend,
            eAfterBeforeInterceptors,
        };
        using InterceptorAddRelativeTo::eAfterBeforeInterceptors;
        using InterceptorAddRelativeTo::eAppend;
        using InterceptorAddRelativeTo::ePrepend;
        using InterceptorAddRelativeTo::ePrependsToEarly;

    public:
        /**
         *  \brief Add i to the interceptor chain, where relativeTo says.
         *
         *  Only connections accepted after this returns call it: each connection keeps the chain it was made with, for its life
         *  (a kept-alive one too).
         */
        nonvirtual void AddInterceptor (const Interceptor& i, InterceptorAddRelativeTo relativeTo);

    public:
        /**
         *  \brief Remove i from the interceptor chain - wherever it was added (by AddInterceptor, or earlyInterceptors,
         *         beforeInterceptors or afterInterceptors).
         *
         *  As with AddInterceptor, only connections accepted after this returns are affected: an existing connection keeps
         *  calling i, for its life, and a call to i already under way is not waited for.
         *
         *  \pre i is in the chain
         */
        nonvirtual void RemoveInterceptor (const Interceptor& i);

    public:
        /**
         */
        nonvirtual void AbortConnection (const shared_ptr<Connection>& conn);

    private:
        // the interceptor chain's parts, and the Connection::Options new connections get, derived from them: one Synchronized
        // value (fInterceptors_), so each change - and the options it implies - is one critical section
        struct Interceptors_ {
            optional<Interceptor> fDefaultFaultInterceptor; // also in fEarly
            Sequence<Interceptor> fEarly;
            Sequence<Interceptor> fBefore;
            Sequence<Interceptor> fAfter;
            // @see DeriveConnectionOptions_; shared, so onConnect_ copies it cheaply
            shared_ptr<const Connection::Options> fConnectionOptions;
        };

    private:
        /*
         *  Each open connection is in one place at a time, and moves from one to another only under fState_'s WriteLock:
         *      o   fActive: a handler (fActiveConnectionThreads_) is reading its request, or answering it;
         *      o   fInactive: waiting for its next request (or its close) - and so also in fInactiveSockSetPoller_, which
         *          fWaitForReadyConnectionThread_ waits on, holding no lock of ours: each change to fInactive changes the poller
         *          to match, under the lock (AddInactive_, RemoveInactive_);
         *      o   fToClose: taken from the poller by onConnect_, to make room - closed by fWaitForReadyConnectionThread_, the
         *          thread that polls, so no wait is left with a closed (or reused) descriptor.
         */
        struct State_ {
            Collection<shared_ptr<Connection>> fActive;
            Set<shared_ptr<Connection>>        fInactive;
            Collection<shared_ptr<Connection>> fToClose;
        };

    private:
        // sets interceptors.fConnectionOptions, from its lists, fRouter_ and fEffectiveOptions_
        nonvirtual void DeriveConnectionOptions_ (Interceptors_& interceptors) const;

    private:
        nonvirtual void onConnect_ (const ConnectionOrientedStreamSocket::Ptr& s);

    private:
        nonvirtual void WaitForReadyConnectionLoop_ ();
        // closes the connections idle past Options::fIdleConnectionTimeout, and those whose request's header is past its
        // Options::fRequestHeaderTimeout - both waiting in the poller, held by no thread
        nonvirtual void CloseIdleConnections_ ();

    private:
        // c into state.fInactive, or out of it - and into or out of the poller with it; state is fState_'s, under its WriteLock
        nonvirtual void AddInactive_ (State_& state, const shared_ptr<Connection>& c);
        nonvirtual void RemoveInactive_ (State_& state, const shared_ptr<Connection>& c);

    private:
        // Debug builds: assert State_'s invariants - its fInactive is just what the poller holds, and no connection is in two places
        nonvirtual void AssertStateValid_ (const State_& state) const;

    private:
        // each open connection's stats - the active ones, and the inactive
        nonvirtual ConnectionStatsCollection ConnectionStats_ () const;

    private:
        nonvirtual void ReplaceInEarlyInterceptor_ (Interceptors_& interceptors, const optional<Interceptor>& oldValue,
                                                    const optional<Interceptor>& newValue) const;

    private:
        const Options                               fEffectiveOptions_;
        const Router                                fRouter_;     // before fInterceptors_, whose connection options are derived from it
        const Cryptography::SSL::ServerContext::Ptr fTLSContext_; // from fEffectiveOptions_.fTLS (null: http); before fInterceptors_ too
        Execution::Synchronized<Interceptors_>      fInterceptors_;

        Execution::Synchronized<State_> fState_;

        struct MyWaitForIOReady_Traits_ {
            using HighLevelType = shared_ptr<Connection>;
            static inline auto GetSDKPollable (const HighLevelType& t)
            {
                return t->socket ().GetNativeSocket ();
            }
        };
        // fState_'s inactive connections, which fWaitForReadyConnectionThread_ waits on: internally synchronized, so waited on
        // holding no lock of ours (@see State_)
        Execution::UpdatableWaitForIOReady<shared_ptr<Connection>, MyWaitForIOReady_Traits_> fInactiveSockSetPoller_{};

        atomic<size_t> fRequestsRejected_{0}; // see Statistics::ConnectionStatistics::fRequestsRejected

        /*
         *  SUBTLE DATA MEMBER ORDERING NOTE!
         *      We count on the THREADS that run and manipulate all the above data members are all listed AFTER those data
         *      members in this object. This is just for the convenient ordering that imposes on construction and destruction:
         *      the threads (declared below) are automatically shutdown on destruction before the data they reference (above)
         * 
         *      Same with the listener, as this is basically a thread invoking calls on the above data members.
         */

        // we may eventually want two thread pools - one for managing bookkeeping/monitoring harvests, and one for actually handling
        // connections. Or maybe a single thread for the bookkeeping, and the pool for handling ongoing connections?
        //
        // But for now - KISS
        //
        // Note - for now - we don't even handle 'accepting' connections in the threadpool!!! - just one thread
        Execution::ThreadPool fActiveConnectionThreads_;

        Execution::Thread::CleanupPtr fWaitForReadyConnectionThread_{Execution::Thread::CleanupPtr::eAbortBeforeWaiting};

        // Note: this must be declared after the threadpool so its shutdown on destruction before the thread pool, and doesn't try to launch
        // new tasks into an already destroyed threadpool.
        // And last: it accepts - its thread calling onConnect_ - from the moment it is constructed, so everything onConnect_ reads is
        // set up by the initializers of the members before it, never in the constructor body.
        const IO::Network::Listener fListener_;
    };

    inline const ConnectionManager::Options ConnectionManager::kDefaultOptions;

}

/*
 ********************************************************************************
 ***************************** Implementation Details ***************************
 ********************************************************************************
 */
#include "ConnectionManager.inl"

#endif /*_Stroika_Framework_WebServer_ConnectionManager_h_*/
