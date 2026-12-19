/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#ifndef _Stroika_Foundation_Cryptography_OpenSSL_SocketStream_h_
#define _Stroika_Foundation_Cryptography_OpenSSL_SocketStream_h_ 1

#include "Stroika/Foundation/StroikaPreComp.h"

#include "Stroika/Foundation/Cryptography/Providers/OpenSSL/ClientContext.h"
#include "Stroika/Foundation/Cryptography/Providers/OpenSSL/LibraryContext.h"
#include "Stroika/Foundation/Cryptography/Providers/OpenSSL/ServerContext.h"
#include "Stroika/Foundation/Cryptography/SSL/SocketStream.h"

/**
 *  \file
 *
 */

namespace Stroika::Foundation::Cryptography::Providers::OpenSSL::SocketStream {

#if qStroika_HasComponent_OpenSSL

    /**
     */
    struct LibRepType : unique_ptr<::SSL, decltype (&::SSL_free)> {
        using inherited = unique_ptr<::SSL, decltype (&::SSL_free)>;

        LibRepType (nullptr_t);
        LibRepType (LibRepType&&) = default;
        LibRepType (::SSL* p);

        LibRepType& operator= (LibRepType&&) noexcept = default;
    };

    /**
     */
    struct IRep : SSL::SocketStream::IRep {
        virtual ::SSL* Get_SSL () const = 0;
    };

    /**
    * logically a combo of shared_ptr<IRep> - current rep - and 'subclass' of SSL::SocketStream::Ptr
     */
    struct Ptr : shared_ptr<IRep> {
        using inherited = shared_ptr<IRep>;
        /**
         *  (1) normal shared_ptr constructors supported
         *  (2) copy from const shared_ptr<IRep>&, to clarify overload avoid ambiguity
         *  (3) shared_ptr<SSL::SocketStream::IRep>& - a dynamic_pointer_cast - which only works - which throws if not the right type
         */
        using inherited::inherited;
        //Ptr (const shared_ptr<IRep>& p);
        Ptr (const shared_ptr<SSL::SocketStream::IRep>& p);

        operator SSL::SocketStream::Ptr () const;

        /**
         */
        nonvirtual ::SSL* Get_SSL () const;
    };

    /**
     *  \brief A TLS stream over sd: the client's end (ClientContext::Options) or the server's (ServerContext::Options)
     *
     *  The stream takes over sd while it lives: read and write sd only through it - TLS data sent or read around it
     *  corrupts the connection. sd is in blocking mode, as Stroika's sockets always are.
     *
     *  \note ***Cancellation Point*** - the handshake (in New) and each Read and Write: a thread abort ends one waiting for
     *        the peer. So each call makes sd non-blocking while it runs, and blocking again after.
     */
    Ptr New (const IO::Network::ConnectionOrientedStreamSocket::Ptr& sd, const ClientContext::Options& o);
    Ptr New (const IO::Network::ConnectionOrientedStreamSocket::Ptr& sd, const ServerContext::Options& o); ///< \brief The server's end of a TLS stream over sd
    Ptr New (const IO::Network::ConnectionOrientedStreamSocket::Ptr& sd,
             const ServerContext::Ptr& context); ///< \brief The server's end, its context shared by many connections - the certificate and key loaded once
    Ptr New (LibRepType&& r);                    ///< \brief A stream over an OpenSSL connection the caller has made already (r)
#endif

}

/*
 ********************************************************************************
 ***************************** Implementation Details ***************************
 ********************************************************************************
 */
#include "SocketStream.inl"

#endif /*_Stroika_Foundation_Cryptography_OpenSSL_SocketStream_h_*/
