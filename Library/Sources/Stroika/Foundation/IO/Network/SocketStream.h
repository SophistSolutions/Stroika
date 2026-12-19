/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#ifndef _Stroika_Foundation_IO_Network_SocketStream_h_
#define _Stroika_Foundation_IO_Network_SocketStream_h_ 1

#include "Stroika/Foundation/StroikaPreComp.h"

#include "Stroika/Foundation/Common/Common.h"
#include "Stroika/Foundation/Execution/Synchronized.h"
#include "Stroika/Foundation/IO/Network/ConnectionOrientedStreamSocket.h"
#include "Stroika/Foundation/Streams/InputOutputStream.h"

/**
 *  \file
 */

namespace Stroika::Foundation::IO::Network::SocketStream {

    /**
     */
    using IRep = Streams::InputOutputStream::IRep<byte>;

    /**
     *  A SocketStream wraps a socket (a ConnectionOrientedStreamSocket::Ptr) as an InputOutputStream - two separate but related
     *  streams, its input and its output.
     *
     *  The only real connection between the two is the socket they share: once that ConnectionOrientedStreamSocket::Ptr is
     *  closed - by any of its holders, not only through this stream - the whole SocketStream stops working.
     *
     *      \note   SocketStream adopts its owned ConnectionOrientedStreamSocket, so that a Close () on SocketStream
     *              will Close that socket as well.
     *
     *              But SocketStream is an InputOutputStream - so you can close the input and output sides separately.
     *              If you call close on only one side of the input stream, Shutdown () will be used to shutdown
     *              just that end of the stream.
     * 
     *              Closing both sides of the stream (calling Close on the InputOutputStream) closes both sides and
     *              ShutDowns both sides of the socket.
     *
     *  \par Example Usage
     *      \code
     *            ConnectionOrientedStreamSocket::Ptr connectionSocket = from_somewhere;
     *            SocketStream::Ptr                   inOut = SocketStream::New (connectionSocket);
     *      \endcode
     */
    using Ptr = Streams::InputOutputStream::Ptr<byte>;

    /**
     *  To copy a SocketStream, use SocketStream<T>::Ptr
     *
     *  \par Example Usage
     *      \code
     *           ConnectionOrientedStreamSocket::Ptr connectionSocket = from_somewhere;
     *           SocketStream::Ptr                   socketStream = SocketStream::New (connectionSocket);
     *           InputStream::Ptr<byte>              in  = BufferedInputStream::New<byte> (socketStream);  // not important, but a good idea, to avoid excessive read/write calls
     *           OutputStream::Ptr<byte>             out = BufferedOutputStream::New<byte> (socketStream); // more important so we don't write multiple packets
     *      \endcode
     *
     *  \note Made eInternallySynchronized, the stream is full duplex: one thread can Write while another's Read waits for data.
     *        Closing it (CloseRead, CloseWrite) waits for a Read or Write under way. @see InternallySynchronizedInputOutputStream::FullDuplexOptions
     */
    Ptr New (Execution::InternallySynchronized internallySynchronized, const ConnectionOrientedStreamSocket::Ptr& sd);
    Ptr New (const ConnectionOrientedStreamSocket::Ptr& sd);

}

/*
 ********************************************************************************
 ***************************** Implementation Details ***************************
 ********************************************************************************
 */
#include "SocketStream.inl"

#endif /*_Stroika_Foundation_IO_Network_SocketStream_h_*/
