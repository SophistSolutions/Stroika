/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#include "Stroika/Foundation/StroikaPreComp.h"

#if qStroika_Platform_Windows
#include <io.h>
#elif qStroika_Platform_POSIX
#include <unistd.h>
#endif
#include <atomic>
#include <cstdlib>

#include "Stroika/Foundation/Execution/OperationNotSupportedException.h"
#include "Stroika/Foundation/Memory/BlockAllocated.h"
#include "Stroika/Foundation/Streams/InternallySynchronizedInputOutputStream.h"

#include "SocketStream.h"

using namespace Stroika::Foundation;
using namespace Stroika::Foundation::Streams;
using namespace Stroika::Foundation::IO;
using namespace Stroika::Foundation::IO::Network;

using std::byte;

namespace {
    class Rep_ : public SocketStream::IRep {
    public:
        bool           fOpenForRead_{true};
        bool           fOpenForWrite_{true};
        SeekOffsetType fReadSeekOffset_{};
        Rep_ (const ConnectionOrientedStreamSocket::Ptr& sd)
            : fSD_{sd}
        {
        }
        virtual bool IsSeekable () const override
        {
            return false;
        }
        virtual void CloseWrite () override
        {
            if (IsOpenWrite ()) {
                fSD_.Shutdown (Socket::ShutdownTarget::eWrites);
                if (not fOpenForRead_) { // if Both closed
                    fSD_.Close ();
                    fSD_ = nullptr;
                }
                fOpenForWrite_ = false;
            }
            Ensure (not IsOpenWrite ());
        }
        virtual bool IsOpenWrite () const override
        {
            return fOpenForWrite_;
        }
        virtual void CloseRead () override
        {
            if (fOpenForRead_) {
                fSD_.Shutdown (Socket::ShutdownTarget::eReads);
                if (not fOpenForWrite_) { // if Both closed
                    fSD_.Close ();
                    fSD_ = nullptr;
                }
                fOpenForRead_ = false;
            }
            Ensure (not IsOpenRead ());
        }
        virtual bool IsOpenRead () const override
        {
            return fOpenForRead_;
        }
        virtual SeekOffsetType GetReadOffset () const override
        {
            Require (IsOpenRead ());
            return fReadSeekOffset_;
        }
        virtual optional<size_t> AvailableToRead () override
        {
            Require (IsOpenRead ());
            return fSD_.AvailableToRead ();
        }
        virtual optional<SeekOffsetType> RemainingLength () override
        {
            Require (IsOpenRead ());
            return nullopt; // maybe in some cases we can answer this like closed, but not generally
        }
        virtual Common::StdCompat::expected<span<byte>, Streams::EWouldBlock> Read (span<byte> intoBuffer, NoDataAvailableHandling blockFlag) override
        {
            Require (IsOpenRead ());
            span<byte> result;
            switch (blockFlag) {
                case NoDataAvailableHandling::eBlockIfNoDataAvailable:
                    result = fSD_.Read (intoBuffer);
                    break;
                case NoDataAvailableHandling::eDontBlock: {
                    auto r = fSD_.ReadNonBlocking (intoBuffer);
                    if (not r) {
                        return r; // nothing available without blocking (@see InputStream::IRep::Read)
                    }
                    result = *r;
                } break;
                default:
                    RequireNotReached ();
            }
            if (result.empty () and not intoBuffer.empty ()) {
                fInputEnded_ = true; // the peer's FIN: a TCP connection's only end (a reset throws from fSD_'s Read)
            }
            fReadSeekOffset_ += result.size ();
            return result;
        }
        virtual bool EndedCleanly () const override
        {
            Require (IsOpenRead ());
            return fInputEnded_;
        }
        virtual SeekOffsetType GetWriteOffset () const override
        {
            RequireNotReached (); // not seekable
            Require (IsOpenWrite ());
            return 0;
        }
        virtual SeekOffsetType SeekWrite (Whence /*whence*/, SignedSeekOffsetType /*offset*/) override
        {
            RequireNotReached (); // not seekable
            Require (IsOpenWrite ());
            return 0;
        }
        virtual void Write (span<const byte> elts) override
        {
            Require (IsOpenWrite ());
            fSD_.Write (elts);
        }
        virtual void Flush () override
        {
            Require (IsOpenWrite ());
            // socket has no flush API, so write must do the trick...
        }

    private:
        ConnectionOrientedStreamSocket::Ptr fSD_;
        atomic<bool> fInputEnded_{false}; // atomic: EndedCleanly () takes no lock, even in New (eInternallySynchronized, ...)'s rep
    };
}

/*
 ********************************************************************************
 **************************** IO::Network::SocketStream *************************
 ********************************************************************************
 */

auto SocketStream::New (const ConnectionOrientedStreamSocket::Ptr& sd) -> Ptr
{
    return Ptr{Memory::MakeSharedPtr<Rep_> (sd)};
}

auto SocketStream::New (Execution::InternallySynchronized internallySynchronized, const ConnectionOrientedStreamSocket::Ptr& sd) -> Ptr
{
    switch (internallySynchronized) {
        case Execution::eInternallySynchronized:
            // full duplex: a socket's reads and writes are independent, so one thread may write while another waits to read
            return Ptr{InternallySynchronizedInputOutputStream::NewRep<Rep_> (InternallySynchronizedInputOutputStream::FullDuplexOptions{}, sd)};
        case Execution::eNotKnownInternallySynchronized:
            return New (sd);
        default:
            RequireNotReached ();
            return nullptr;
    }
}
