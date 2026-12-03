/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#include "Stroika/Foundation/StroikaPreComp.h"

#if qStroika_HasComponent_OpenSSL
#include "Stroika/Foundation/Cryptography/Providers/OpenSSL/SocketStream.h"
#else
#include "Stroika/Foundation/Execution/RequiredComponentMissingException.h"
#endif
#include "SocketStream.h"

using namespace Stroika::Foundation;
using namespace Stroika::Foundation::Cryptography;
using namespace Stroika::Foundation::Execution;
using namespace Stroika::Foundation::IO;
using namespace Stroika::Foundation::IO::Network;
using namespace Stroika::Foundation::Streams;

/*
 ********************************************************************************
 ************************* Cryptography::SSL::SocketStream **********************
 ********************************************************************************
 */

auto Cryptography::SSL::SocketStream::New ([[maybe_unused]] const ConnectionOrientedStreamSocket::Ptr& sd,
                                           [[maybe_unused]] const ClientContext::Options&              o) -> Ptr
{
#if qStroika_HasComponent_OpenSSL
    return Providers::OpenSSL::SocketStream::New (sd, Providers::OpenSSL::ClientContext::Options{o});
#else
    Throw (RequiredComponentMissingException{"SSL providing service"sv});
#endif
}
auto Cryptography::SSL::SocketStream::New ([[maybe_unused]] const ConnectionOrientedStreamSocket::Ptr& sd,
                                           [[maybe_unused]] const ServerContext::Options&              o) -> Ptr
{
#if qStroika_HasComponent_OpenSSL
    return Providers::OpenSSL::SocketStream::New (sd, Providers::OpenSSL::ServerContext::Options{o});
#else
    Throw (RequiredComponentMissingException{"SSL providing service"sv});
#endif
}

auto Cryptography::SSL::SocketStream::New ([[maybe_unused]] const ConnectionOrientedStreamSocket::Ptr& sd,
                                           [[maybe_unused]] const ServerContext::Ptr&                  context) -> Ptr
{
#if qStroika_HasComponent_OpenSSL
    return Providers::OpenSSL::SocketStream::New (sd, Providers::OpenSSL::ServerContext::Ptr{context});
#else
    Throw (RequiredComponentMissingException{"SSL providing service"sv});
#endif
}
