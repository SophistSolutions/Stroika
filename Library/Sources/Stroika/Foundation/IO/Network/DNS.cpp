/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#include "Stroika/Foundation/StroikaPreComp.h"

#include <condition_variable>
#include <cstdio>
#include <cstring>
#include <deque>
#include <functional>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#if qStroika_Platform_POSIX
#include <netdb.h>
#include <sys/socket.h>
#include <unistd.h>
#elif qStroika_Platform_Windows
#include <WinSock2.h>

#include <WS2tcpip.h>
#endif

#include "Stroika/Foundation/Characters/Format.h"
#include "Stroika/Foundation/Common/TemplateUtilities.h"
#include "Stroika/Foundation/Execution/ConditionVariable.h"
#include "Stroika/Foundation/Execution/Exceptions.h"
#include "Stroika/Foundation/Execution/Thread.h"
#if qStroika_Platform_Windows
#include "Stroika/Foundation/Execution/Platform/Windows/Exception.h"
#include "Stroika/Foundation/IO/Network/Platform/Windows/WinSock.h"
#endif
#include "Stroika/Foundation/IO/Network/SocketAddress.h"

#include "DNS.h"

using namespace Stroika::Foundation;
using namespace Stroika::Foundation::Characters;
using namespace Stroika::Foundation::Containers;
using namespace Stroika::Foundation::Execution;
using namespace Stroika::Foundation::Memory;
using namespace Stroika::Foundation::IO;
using namespace Stroika::Foundation::IO::Network;

#if qStroika_Platform_Windows
// API should return char* but MSFT returns WIDECHARS sometimes - undo that
#undef gai_strerror
#define gai_strerror gai_strerrorA
#endif // qW

namespace {
    // @todo - somewhat rough draft - not sure if we need better default_error_condition, or equivilant() overrides
    class getaddrinfo_error_category_ : public error_category { // categorize an error
    public:
        virtual const char* name () const noexcept override
        {
            return "DNS error"; // used to return return "getaddrinfo"; - but the name DNS is more widely recognized, and even though this could be from another source, this name is more clear
        }
        virtual error_condition default_error_condition (int ev) const noexcept override
        {
            switch (ev) {
#if EAI_ADDRFAMILY
                case EAI_ADDRFAMILY:
                    return std::error_condition{errc::address_family_not_supported}; // best approximartion I can find
#endif
#if EAI_NONAME
                case EAI_NONAME:
                    return error_condition{errc::no_such_device}; // best approximartion I can find
#endif
#if EAI_MEMORY
                case EAI_MEMORY:
                    return error_condition{errc::not_enough_memory};
#endif
            }
            return error_condition{errc::bad_message}; // no idea what to return here
        }
        virtual string message (int _Errval) const override
        {
            // On visual studio - vs2k17 - we get a spurrious space at the end of the message. This
            // isn't called for by the spec - http://pubs.opengroup.org/onlinepubs/007904875/functions/gai_strerror.html
            // but isn't prohibited either. Strip it.
            const char* result = ::gai_strerror (_Errval);
            while (isspace (*result)) {
                ++result;
            }
            const char* e = result + ::strlen (result);
            while (result < e and isspace (*(e - 1))) {
                e--;
            }
            return string{result, e};
        }
    };
    const error_category& DNS_error_category_ () noexcept
    {
        return Common::Immortalize<getaddrinfo_error_category_> ();
    }

    using Unexpected_ = Common::StdCompat::unexpected<SystemErrorException>;
}

namespace {
    /*
     *  The operating system's answers, as getaddrinfo and getnameinfo give them - in standard types only, as they are made on
     *  the pool's threads (@see LookupPool_).
     */
    struct RawHostEntry_ {
        int                                    fErrCode{0}; // getaddrinfo's result
        string                                 fCanonicalName;
        vector<string>                         fAliases;
        vector<pair<sockaddr_storage, size_t>> fAddresses; // each with its length
    };
    RawHostEntry_ GetAddrInfo_ (const string& host, bool numericOnly)
    {
        addrinfo hints{};
        hints.ai_family   = AF_UNSPEC;
        hints.ai_socktype = SOCK_STREAM;
        hints.ai_flags    = AI_CANONNAME | (numericOnly ? AI_NUMERICHOST : 0);
#if defined(AI_IDN)
        hints.ai_flags |= AI_IDN;
#endif
#if defined(AI_CANONIDN)
        hints.ai_flags |= AI_CANONIDN;
#endif
        RawHostEntry_ result;
        addrinfo*     res = nullptr;
        result.fErrCode   = ::getaddrinfo (host.c_str (), nullptr, &hints, &res);
        if (result.fErrCode == 0) {
            for (addrinfo* i = res; i != nullptr; i = i->ai_next) {
                if (i == res) {
                    if (i->ai_canonname != nullptr) {
                        result.fCanonicalName = i->ai_canonname;
                    }
                }
                else if (i->ai_canonname != nullptr and i->ai_canonname[0] != '\0') {
                    result.fAliases.push_back (i->ai_canonname);
                }
                sockaddr_storage sa{};
                ::memcpy (&sa, i->ai_addr, min<size_t> (i->ai_addrlen, sizeof (sa)));
                result.fAddresses.push_back ({sa, i->ai_addrlen});
            }
            ::freeaddrinfo (res);
        }
        return result;
    }

    struct RawName_ {
        int    fErrCode{0}; // getnameinfo's result
        string fName;
    };
    RawName_ GetNameInfo_ (const sockaddr_storage& sa, socklen_t saLength)
    {
        char hbuf[NI_MAXHOST];
        int  flags = NI_NAMEREQD;
#if defined(NI_IDN)
        flags |= NI_IDN;
#endif
        RawName_ result;
        result.fErrCode = ::getnameinfo (reinterpret_cast<const sockaddr*> (&sa), saLength, hbuf, sizeof (hbuf), nullptr, 0, flags);
        if (result.fErrCode == 0) {
            result.fName = hbuf;
        }
        return result;
    }
}

namespace {
    /*
     *  A small, fixed pool of threads, each doing one blocking lookup at a time - for callers who wait for its answer elsewhere
     *  (@see Lookup_).
     *
     *  Plain std::threads, detached, running no Stroika code: a thread blocked in getaddrinfo or getnameinfo cannot be made to
     *  stop, so one may still be running as the program exits - when Stroika requires its own Threads gone (AllThreadsDeadDetector_),
     *  and its statics may be destroyed. Each thread holds the state it shares with the pool, so a pool let go while one of its
     *  threads is still blocked leaves that state to the thread.
     */
    class LookupPool_ {
    public:
        LookupPool_ (unsigned int threadCount)
            : fThreadCount_{threadCount}
        {
            Require (threadCount >= 1);
        }
        LookupPool_ (const LookupPool_&) = delete;
        ~LookupPool_ ()
        {
            {
                lock_guard critSec{fShared_->fMutex};
                fShared_->fStopping = true; // a job not yet started is dropped: its caller is gone (it held the pool)
            }
            fShared_->fChanged.notify_all ();
        }

    public:
        // Runs job on a pool thread - so job, and what it captures, must use no Stroika code; the threads start with the first
        void Add (function<void ()>&& job)
        {
            call_once (fStarted_, [this] () {
                for (unsigned int i = 0; i < fThreadCount_; ++i) {
                    thread{[shared = fShared_] () { RunJobs_ (*shared); }}.detach ();
                }
            });
            {
                lock_guard critSec{fShared_->fMutex};
                fShared_->fJobs.push_back (move (job));
            }
            fShared_->fChanged.notify_one ();
        }

    private:
        struct Shared_ {
            mutex                    fMutex;
            condition_variable       fChanged; // a job added, or stopping
            deque<function<void ()>> fJobs;
            bool                     fStopping{false};
        };

    private:
        static void RunJobs_ (Shared_& shared)
        {
            while (true) {
                function<void ()> job;
                {
                    unique_lock lock{shared.fMutex};
                    shared.fChanged.wait (lock, [&] () { return shared.fStopping or not shared.fJobs.empty (); });
                    if (shared.fStopping) {
                        return;
                    }
                    job = move (shared.fJobs.front ());
                    shared.fJobs.pop_front ();
                }
                job ();
            }
        }

    private:
        unsigned int fThreadCount_;
        once_flag    fStarted_;
        // std's make_shared, not Memory::MakeSharedPtr: a pool thread may be the one to free it, and runs no Stroika code
        shared_ptr<Shared_> fShared_{make_shared<Shared_> ()};
    };

    /*
     *  Runs work on pool, and waits for its answer - interruptibly, and until timeout: an abort throws Thread::AbortException, a
     *  timeout returns nullopt. Either way, work - once started - finishes on its pool thread, and its answer is dropped.
     *
     *  work, and RESULT, use no Stroika code (@see LookupPool_).
     */
    template <typename RESULT>
    optional<RESULT> Lookup_ (LookupPool_& pool, Time::DurationSeconds timeout, function<RESULT ()>&& work)
    {
        // What the caller and the pool thread share: std's make_shared, as the pool thread may be the one to free it
        struct Answer_ {
            Execution::ConditionVariable<> fChanged; // its notify_all is std's
            optional<RESULT>               fResult;
            exception_ptr                  fException;
        };
        Time::TimePointSeconds timeoutAt = Time::GetTickCount () + timeout;
        auto                   answer    = make_shared<Answer_> ();
        pool.Add ([answer, work = move (work)] () noexcept {
            optional<RESULT> result;
            exception_ptr    e;
            try {
                result = work ();
            }
            catch (...) {
                e = current_exception ();
            }
            {
                lock_guard critSec{answer->fChanged.fMutex};
                answer->fResult    = move (result);
                answer->fException = e;
            }
            answer->fChanged.notify_all ();
        });
        Execution::ConditionVariable<>::LockType lock{answer->fChanged.fMutex};
        if (not answer->fChanged.wait_until (lock, timeoutAt, [&] () { return answer->fResult or answer->fException; })) {
            return nullopt;
        }
        if (answer->fException) {
            rethrow_exception (answer->fException);
        }
        return move (*answer->fResult);
    }

    constexpr unsigned int kNativePlatformDefaultThreadCount_{2};

    struct NativeRep_ final : DNS::IRep {
        NativeRep_ (const DNS::NativePlatform::Options& options)
            : fTimeout_{options.fTimeout}
            , fPool_{options.fThreadCount.value_or (kNativePlatformDefaultThreadCount_)}
        {
        }
        virtual DNS::Expected<DNS::HostEntry> GetHostEntry (const String& hostNameOrAddress) const override
        {
#if qStroika_Platform_Windows
            IO::Network::Platform::Windows::WinSock::AssureStarted ();
#endif
            string host = hostNameOrAddress.AsUTF8<string> (); // BAD - SB tstring - or??? not sure what... - I think need to map to Punycode
            if (not host.empty () and host[0] == '[' and host[host.size () - 1] == ']' and isdigit (host[1])) {
                // only allowed [] around numeric ip addresses
                host = host.substr (1, host.size () - 2);
            }
            // a numeric address is answered at once - getaddrinfo looks nothing up for it; anything else on a pool thread
            RawHostEntry_ raw = GetAddrInfo_ (host, true);
            if (raw.fErrCode == EAI_NONAME) {
                optional<RawHostEntry_> looked = Lookup_<RawHostEntry_> (fPool_, fTimeout_, [host] () { return GetAddrInfo_ (host, false); });
                if (not looked) {
                    return Unexpected_{SystemErrorException{make_error_code (errc::timed_out)}};
                }
                raw = move (*looked);
            }
            if (raw.fErrCode != 0) {
                // @todo - I think we need to capture erron as well if errCode == EAI_SYSTEM (see http://man7.org/linux/man-pages/man3/getaddrinfo.3.html)
                return Unexpected_{SystemErrorException{raw.fErrCode, DNS_error_category_ ()}};
            }
            // @todo proplerly support http://www.ietf.org/rfc/rfc3987.txt and UTF8 etc.
            // See http://linux.die.net/man/3/getaddrinfo for info on glibc support for AI_IDN etc..
            // and how todo on windows (or do myself portably?)
            //
            //  NI_IDN -- If this flag is used, then the name found in the lookup process is converted from IDN format
            //  to the locale's encoding if necessary. ASCII-only names are not affected by the conversion, which makes
            //  this flag usable in existing programs and environments.
            DNS::HostEntry result;
            result.fCanonicalName = String::FromUTF8 (raw.fCanonicalName); // utf8 part a WAG
            for (const string& a : raw.fAliases) {
                result.fAliases += String::FromUTF8 (a);
            }
            for (const auto& [sa, length] : raw.fAddresses) {
                SocketAddress s{reinterpret_cast<const sockaddr*> (&sa), length};
                if (s.IsInternetAddress ()) {
                    result.fAddressList += s.GetInternetAddress ();
                }
            }
            return result;
        }
        virtual DNS::Expected<String> ReverseLookup (const InternetAddress& address) const override
        {
#if qStroika_Platform_Windows
            IO::Network::Platform::Windows::WinSock::AssureStarted ();
#endif
            SocketAddress    sa{address, 0};
            sockaddr_storage saData   = sa.As<sockaddr_storage> ();
            socklen_t        saLength = static_cast<socklen_t> (sa.GetRequiredSize ());
            optional<RawName_> raw = Lookup_<RawName_> (fPool_, fTimeout_, [saData, saLength] () { return GetNameInfo_ (saData, saLength); });
            if (not raw) {
                return Unexpected_{SystemErrorException{make_error_code (errc::timed_out)}};
            }
            if (raw->fErrCode != 0) {
                return Unexpected_{SystemErrorException{raw->fErrCode, DNS_error_category_ ()}}; // EAI_NONAME, for no name: errc::no_such_device
            }
            //@todo handle I18N more carefully (NI_IDN)
            return String::FromUTF8 (raw->fName);
        }
        Time::DurationSeconds fTimeout_;
        mutable LookupPool_   fPool_;
    };
}

/*
 ********************************************************************************
 *********************************** DNS::Ptr ***********************************
 ********************************************************************************
 */
DNS::Ptr::Ptr (const Ptr& src)
    : fRep_{[&] () {
        lock_guard critSec{src.fLock_};
        return src.fRep_;
    }()}
{
}

auto DNS::Ptr::operator= (const Ptr& rhs) -> Ptr&
{
    // rhs's rep copied before taking this one's lock - else self-assignment deadlocks; and this one's old rep let go after
    shared_ptr<IRep> rep;
    {
        lock_guard critSec{rhs.fLock_};
        rep = rhs.fRep_;
    }
    {
        lock_guard critSec{fLock_};
        swap (fRep_, rep);
    }
    return *this;
}

auto DNS::Ptr::GetRep_ () const -> shared_ptr<IRep>
{
    {
        lock_guard critSec{fLock_};
        if (fRep_ != nullptr) {
            return fRep_;
        }
    }
    static const shared_ptr<IRep> kDefault_ = MakeSharedPtr<NativeRep_> (NativePlatform::Options{}); // made on first use
    return kDefault_;
}

optional<String> DNS::Ptr::ReverseLookup (const InternetAddress& address) const
{
    Expected<String> name = QuietReverseLookup (address);
    if (name) {
        return *name;
    }
    if (IsA (name.error (), errc::no_such_device)) {
        return nullopt; // no name
    }
    Throw (name.error ());
}

auto DNS::Ptr::QuietGetHostAddresses (const String& hostNameOrAddress) const -> Expected<Sequence<InternetAddress>>
{
    Expected<HostEntry> e = QuietGetHostEntry (hostNameOrAddress);
    if (not e) {
        return Unexpected_{e.error ()};
    }
    return e->fAddressList;
}

auto DNS::Ptr::QuietGetHostAddresses (const String& hostNameOrAddress, InternetAddress::AddressFamily family) const
    -> Expected<Sequence<InternetAddress>>
{
    Expected<Sequence<InternetAddress>> all = QuietGetHostAddresses (hostNameOrAddress);
    if (not all) {
        return all;
    }
    Sequence<InternetAddress> result;
    for (const InternetAddress& a : *all) {
        if (a.GetAddressFamily () == family) {
            result += a;
        }
    }
    return result;
}

namespace {
    DNS::Expected<InternetAddress> First_ (const DNS::Expected<Sequence<InternetAddress>>& addresses)
    {
        if (not addresses) {
            return Unexpected_{addresses.error ()};
        }
        if (addresses->empty ()) {
            return Unexpected_{SystemErrorException{make_error_code (errc::no_such_device), "No associated addresses"sv}};
        }
        return (*addresses)[0];
    }
}

auto DNS::Ptr::QuietGetHostAddress (const String& hostNameOrAddress) const -> Expected<InternetAddress>
{
    return First_ (QuietGetHostAddresses (hostNameOrAddress));
}

auto DNS::Ptr::QuietGetHostAddress (const String& hostNameOrAddress, InternetAddress::AddressFamily family) const -> Expected<InternetAddress>
{
    return First_ (QuietGetHostAddresses (hostNameOrAddress, family));
}

/*
 ********************************************************************************
 ************************** DNS::NativePlatform::New ****************************
 ********************************************************************************
 */
DNS::Ptr DNS::NativePlatform::New (const Options& options)
{
    Require (options.fThreadCount.value_or (1) >= 1);
    return Ptr{MakeSharedPtr<NativeRep_> (options)};
}
