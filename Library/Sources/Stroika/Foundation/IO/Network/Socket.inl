/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */

namespace Stroika::Foundation::IO::Network {

    /*
     ********************************************************************************
     ********************* Foundation::IO::Network::Socket::Ptr *********************
     ********************************************************************************
     */

    inline Socket::Ptr::Ptr (nullptr_t)
    {
    }
    inline Socket::Ptr::Ptr (const shared_ptr<_IRep>& rep)
        : fRep_{rep}
    {
    }
    inline Socket::Ptr::Ptr (shared_ptr<_IRep>&& rep)
        : fRep_{move (rep)}
    {
    }
    inline Socket::Ptr& Socket::Ptr::operator= (Ptr&& s) noexcept
    {
        fRep_ = move (s.fRep_);
        return *this;
    }
    inline Socket::Ptr& Socket::Ptr::operator= (const Ptr& s)
    {
        fRep_ = s.fRep_;
        return *this;
    }
    inline void Socket::Ptr::reset () noexcept
    {
        fRep_ = nullptr;
    }
    inline shared_ptr<Socket::_IRep> Socket::Ptr::_GetSharedRep () const
    {
        Debug::AssertExternallySynchronizedChecker::ReadContext declareContext{_fThisAssertExternallySynchronized};
        return fRep_;
    }
    inline Socket::_IRep& Socket::Ptr::_ref () const
    {
        RequireNotNull (fRep_);
        return *fRep_;
    }
    inline const Socket::_IRep& Socket::Ptr::_cref () const
    {
        RequireNotNull (fRep_);
        return *fRep_;
    }
    inline Socket::PlatformNativeHandle Socket::Ptr::GetNativeSocket () const
    {
        Debug::AssertExternallySynchronizedChecker::ReadContext declareContext{_fThisAssertExternallySynchronized};
        return _cref ().GetNativeSocket ();
    }
    inline optional<IO::Network::SocketAddress> Socket::Ptr::GetLocalAddress () const
    {
        Debug::AssertExternallySynchronizedChecker::ReadContext declareContext{_fThisAssertExternallySynchronized};
        return _cref ().GetLocalAddress ();
    }
    inline SocketAddress::FamilyType Socket::Ptr::GetAddressFamily () const
    {
        Debug::AssertExternallySynchronizedChecker::ReadContext declareContext{_fThisAssertExternallySynchronized};
        return _cref ().GetAddressFamily ();
    }
    inline void Socket::Ptr::Shutdown (ShutdownTarget shutdownTarget)
    {
        // not important to null-out, but may as well...
        if (fRep_ != nullptr) {
            _ref ().Shutdown (shutdownTarget);
        }
    }
    inline void Socket::Ptr::Close () const
    {
        Debug::AssertExternallySynchronizedChecker::ReadContext declareContext{_fThisAssertExternallySynchronized};
        // not important to null-out, but may as well...
        if (fRep_ != nullptr) {
            fRep_->Close ();
        }
    }
    template <typename RESULT_TYPE>
    inline RESULT_TYPE Socket::Ptr::getsockopt (int level, int optname) const
    {
        Debug::AssertExternallySynchronizedChecker::ReadContext declareContext{_fThisAssertExternallySynchronized};
        RESULT_TYPE                                             r{};
        socklen_t                                               roptlen = sizeof (r);
        _cref ().getsockopt (level, optname, &r, &roptlen);
        return r;
    }
    template <typename ARG_TYPE>
    inline void Socket::Ptr::setsockopt (int level, int optname, ARG_TYPE arg) const
    {
        Debug::AssertExternallySynchronizedChecker::ReadContext declareContext{_fThisAssertExternallySynchronized};
        socklen_t                                               optvallen = sizeof (arg);
        _ref ().setsockopt (level, optname, &arg, optvallen);
    }
    inline bool Socket::Ptr::operator== (const Ptr& rhs) const
    {
        Debug::AssertExternallySynchronizedChecker::ReadContext declareContext{_fThisAssertExternallySynchronized}; // nb: not deadlock risk cuz these aren't really mutexes, just checks
        Debug::AssertExternallySynchronizedChecker::ReadContext declareContext2{rhs._fThisAssertExternallySynchronized};
        return _GetSharedRep () == rhs._GetSharedRep ();
    }
    inline strong_ordering Socket::Ptr::operator<=> (const Ptr& rhs) const
    {
        Debug::AssertExternallySynchronizedChecker::ReadContext declareContext{_fThisAssertExternallySynchronized}; // nb: not deadlock risk cuz these aren't really mutexes, just checks
        Debug::AssertExternallySynchronizedChecker::ReadContext declareContext2{rhs._fThisAssertExternallySynchronized};
        return Common::StdCompat::compare_three_way{}(_GetSharedRep (), rhs._GetSharedRep ());
    }

#if qStroika_Platform_Windows
    /*
     ********************************************************************************
     ******************* ThrowWSASystemErrorIfNegative ******************************
     ********************************************************************************
     */

    template <typename INT_TYPE>
    inline INT_TYPE ThrowWSASystemErrorIfSOCKET_ERROR (INT_TYPE returnCode)
        requires (is_signed_v<INT_TYPE>)
    {
        if (returnCode == SOCKET_ERROR) {
            Execution::ThrowSystemErrNo (::WSAGetLastError ());
        }
        return returnCode;
    }
    // this overload is needed because the winsock type for SOCKET is UNSIGNED so < 0 test doesn't work
    inline IO::Network::Socket::PlatformNativeHandle ThrowWSASystemErrorIfSOCKET_ERROR (IO::Network::Socket::PlatformNativeHandle returnCode)
    {
        // see docs for https://docs.microsoft.com/en-us/windows/desktop/api/winsock2/nf-winsock2-accept
        if (returnCode == INVALID_SOCKET) {
            Execution::ThrowSystemErrNo (::WSAGetLastError ());
        }
        return returnCode;
    }
#endif

    /// <summary>
    //////////////////////////// DEPRECATED BELOW.../////////////////////////////
    /// </summary>

    namespace ConnectionOrientedMasterSocket {
        struct BindFlags;
    }
    namespace ConnectionlessSocket {
        struct BindFlags;
    }
    namespace Socket {
        DISABLE_COMPILER_MSC_WARNING_START (4996);
        DISABLE_COMPILER_GCC_WARNING_START ("GCC diagnostic ignored \"-Wdeprecated-declarations\"");
        DISABLE_COMPILER_CLANG_WARNING_START ("clang diagnostic ignored \"-Wdeprecated-declarations\"");
        struct [[deprecated ("Since Stroika v3.0d26 use ConnectionOrientedMasterSocket::BindFlags or ConnectionlessSocket::BindFlags")]] BindFlags {
            bool fSO_REUSEADDR{false};
            // a listening socket now always binds despite old connections (the default), whatever fSO_REUSEADDR says
            constexpr operator ConnectionOrientedMasterSocket::BindFlags () const;
            // fSO_REUSEADDR is fShareWithCooperatingSockets
            constexpr operator ConnectionlessSocket::BindFlags () const;
        };
        DISABLE_COMPILER_MSC_WARNING_END (4996);
        DISABLE_COMPILER_GCC_WARNING_END ("GCC diagnostic ignored \"-Wdeprecated-declarations\"");
        DISABLE_COMPILER_CLANG_WARNING_END ("clang diagnostic ignored \"-Wdeprecated-declarations\"");
    }

}
