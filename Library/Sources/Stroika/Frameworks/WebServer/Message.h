/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#ifndef _Stroika_Framework_WebServer_Message_h_
#define _Stroika_Framework_WebServer_Message_h_ 1

#include "Stroika/Frameworks/StroikaPreComp.h"

#include "Stroika/Foundation/Characters/SensitiveData.h"
#include "Stroika/Foundation/Common/Property.h"
#include "Stroika/Foundation/Debug/AssertExternallySynchronizedChecker.h"
#include "Stroika/Foundation/IO/Network/URI.h"

#include "Stroika/Frameworks/WebServer/Request.h"
#include "Stroika/Frameworks/WebServer/Response.h"

/*
 *  \note Code-Status:  <a href="Code-Status.md#Beta">Beta</a>
 */

namespace Stroika::Frameworks::WebServer {

    using namespace Stroika::Foundation;

    using IO::Network::URI;

    /**
     *  A message refers to a single back-and-forth request/response pair exchanged over HTTP.
     *
     *  \note Satisfies Concepts:
     *      o   not copyable<Message>
     *      o   movable<Message>
     *
     *  \note   \em Thread-Safety   <a href="Thread-Safety.md#C++-Standard-Thread-Safety">C++-Standard-Thread-Safety</a>
     */
    class Message {
        Stroika_PropertyOwner (Message);

    public:
        /**
         *  \note that a Message is not copyable (but is movable). Typically its passed around by reference.
         */
        Message ()               = delete;
        Message (const Message&) = delete;
        Message (Message&& src) noexcept;
        Message (Request&& request, Response&& response, const optional<IO::Network::SocketAddress>& peerAddress = nullopt);

    public:
        nonvirtual Message& operator= (const Message&) = delete;
        nonvirtual Message& operator= (Message&& rhs) noexcept;

#if qStroika_Foundation_Debug_AssertExternallySynchronizedChecker_Enabled
    public:
        /**
         *  Allow users of the Connection object to have it share a 'assure externally synchronized' context.
         *
         *  \see AssertExternallySynchronizedChecker::SetAssertExternallySynchronizedCheckerContext
         */
        nonvirtual void SetAssertExternallySynchronizedCheckerContext (const shared_ptr<Debug::AssertExternallySynchronizedChecker::SharedContext>& sharedContext);
#endif

    public:
        /**
         *  This is the network address where the message (request) came from and where the message response is
         *  going to be returned to. This can be sometimes omitted/unknown (HOW UNKNOWN - TBD DOCUMENT)
         *
         *  @see ConnectionOrientedStreamSocket::Ptr::GetPeerAddress
         */
        Stroika_ReadOnlyProperty (optional<IO::Network::SocketAddress>, peerAddress, GetPeerAddress_);

    public:
        /**
         *  Returns a const Request& (so cannot modify the request).
         */
        Stroika_ReadOnlyProperty (const Request&, request, GetRequest_);

    public:
        /**
         *  Returns a Request& (so CAN modify the request).
         *  This should very rarely be used (just perhaps when constructing the original message).
         *  Generally use request instead.
         */
        nonvirtual Request& rwRequest ();

    public:
        /**
         *  Returns a const Response& (so cannot modify the response).
         */
        Stroika_ReadOnlyProperty (const Response&, response, GetResponse_);

    public:
        /**
         *  Returns a Response& (so CAN modify the response).
         *  Typically, users will want to access the 'rwResponse' not the 'response', since the underlying response object is frequently being updated.
         */
        nonvirtual Response& rwResponse ();

    public:
        /**
         *  \note SensitiveData: masked by default - passed on to its request and response
         *  @see Characters::ToString ();
         */
        nonvirtual String ToString (Characters::SensitiveData sensitiveData = Characters::eMaskSensitiveData) const;

    private:
        nonvirtual optional<IO::Network::SocketAddress> GetPeerAddress_ () const;
        nonvirtual const Request&                       GetRequest_ () const;
        nonvirtual const Response&                      GetResponse_ () const;

    private:
        optional<IO::Network::SocketAddress> fPeerAddress_;
        Request                              fRequest_;
        Response                             fResponse_;
        Stroika_ATTRIBUTE_NO_UNIQUE_ADDRESS Debug::AssertExternallySynchronizedChecker fThisAssertExternallySynchronized_;
    };

}

/*
 ********************************************************************************
 ***************************** Implementation Details ***************************
 ********************************************************************************
 */
#include "Message.inl"

#endif /*_Stroika_Framework_WebServer_Message_h_*/
