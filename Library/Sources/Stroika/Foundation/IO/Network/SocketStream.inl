/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */

namespace Stroika::Foundation::IO::Network::SocketStream {

    /*
     ********************************************************************************
     ************************ IO::Network::SocketStream::Ptr ************************
     ********************************************************************************
     */

    inline Ptr::Ptr (nullptr_t)
        : inherited{nullptr}
    {
    }
    inline Ptr::Ptr (const shared_ptr<IRep>& from)
        : inherited{from}
    {
    }
    inline bool Ptr::EndedCleanly () const
    {
        Require (this->IsOpenRead ());
        return GetRepConstRef_ ().EndedCleanly ();
    }
    inline auto Ptr::GetRepConstRef_ () const -> const IRep&
    {
        return *Debug::UncheckedDynamicCast<const IRep*> (&inherited::GetRepConstRef ());
    }

}
