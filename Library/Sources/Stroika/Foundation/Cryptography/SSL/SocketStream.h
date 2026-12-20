/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#ifndef _Stroika_Foundation_Cryptography_SSL_SocketStream_h_
#define _Stroika_Foundation_Cryptography_SSL_SocketStream_h_ 1

#include "Stroika/Foundation/StroikaPreComp.h"

#include "Stroika/Foundation/Cryptography/SSL/ClientContext.h"
#include "Stroika/Foundation/Cryptography/SSL/ServerContext.h"
#include "Stroika/Foundation/IO/Network/SocketStream.h"

/**
 *  \file
 *
 *      TODO:
 *
 */

namespace Stroika::Foundation::Cryptography::SSL::SocketStream {

    /**
     */
    using IRep = IO::Network::SocketStream::IRep;

    /**
     *  A TLS stream: an InputOutputStream of what the TLS session carries, decrypted - no more than IO::Network::SocketStream::Ptr.
     *  Its input ends at the peer's close_notify, or when the peer drops the connection without one: EndedCleanly () tells which.
     *  The session's details (the peer's certificate, the protocol version) are reached only through OpenSSL's own
     *  Providers::OpenSSL::SocketStream::Ptr::Get_SSL ().
     */
    using Ptr = IO::Network::SocketStream::Ptr;

    /**
     *  \brief A TLS stream over sd: the client's end (ClientContext::Options) or the server's (ServerContext::Options)
     *
     *  The stream takes over sd while it lives: read and write sd only through it - TLS data sent or read around it
     *  corrupts the connection. It keeps sd open, so the caller need not hold sd too. sd is in blocking mode, as Stroika's
     *  sockets always are.
     *
     *  Destroying the stream while sd is still open tells the peer that this end is done (close_notify), where that takes no
     *  waiting, so the peer reads the end of the stream, not a truncated one. So a caller ending a connection releases the stream
     *  before it closes sd: once sd is closed, the stream sends nothing.
     *
     *  \note ***Cancellation Point*** - the handshake (in New) and each Read and Write: a thread abort ends one waiting for
     *        the peer. So each call makes sd non-blocking while it runs, and blocking again after.
     *
     *  \note The client's end verifies nothing of the server - neither its certificate nor its name - and sends no SNI: it
     *        encrypts the connection, but a man-in-the-middle goes unnoticed. @see https://github.com/SophistSolutions/Stroika/issues/1362
     */
    Ptr New (const IO::Network::ConnectionOrientedStreamSocket::Ptr& sd, const ClientContext::Options& o);
    Ptr New (const IO::Network::ConnectionOrientedStreamSocket::Ptr& sd, const ServerContext::Options& o); ///< \brief The server's end of a TLS stream over sd
    Ptr New (const IO::Network::ConnectionOrientedStreamSocket::Ptr& sd,
             const ServerContext::Ptr& context); ///< \brief The server's end, its context (ServerContext::New) shared by many connections - the certificate and key loaded once

}

/*
 ********************************************************************************
 ***************************** Implementation Details ***************************
 ********************************************************************************
 */
#include "SocketStream.inl"

#endif /*_Stroika_Foundation_IO_Network_SSL_SocketStream_h_*/
