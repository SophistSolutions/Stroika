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

#if qStroika_HasComponent_cares
#include <ares.h>
#endif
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
        Stroika_ATTRIBUTE_INDETERMINATE char hbuf[NI_MAXHOST];
        int                                  flags = NI_NAMEREQD;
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
     *  Plain std::threads, running no Stroika code: a thread blocked in getaddrinfo or getnameinfo cannot be made to stop, so one
     *  whose caller gave up (aborted, or timed out) may still be running as the program exits - when Stroika requires its own
     *  Threads gone (AllThreadsDeadDetector_), and its statics may be destroyed. The destructor leaves such a thread to end by
     *  itself (it holds the state it shares with the pool), and waits for each of the others to end. A thread woken as the
     *  program exits, but not waited for, could still be ending when LeakSanitizer checks, which would then report the memory
     *  the C library had yet to free for it.
     *
     *  So this is not a ThreadPool: that has Stroika Threads, waits for every one of them to end, and may be used only while main
     *  runs. And the state shared with the threads is guarded by std's mutex and condition_variable, not a Synchronized: a thread
     *  left to end by itself may use that state as Stroika's statics are being destroyed.
     */
    class LookupPool_ {
    public:
        // Does a lookup, blocking until it is done, and returns what delivers its answer
        using Job_ = function<function<void ()> ()>;

    public:
        LookupPool_ (unsigned int threadCount)
            : fThreadCount_{threadCount}
        {
            Require (threadCount >= 1);
            fShared_->fInLookup.resize (threadCount);
        }
        LookupPool_ (const LookupPool_&) = delete;
        // No caller is still waiting for an answer: each holds the resolver, and so this pool, until its lookup returns
        ~LookupPool_ ()
        {
            {
                lock_guard critSec{fShared_->fMutex};
                fShared_->fStopping = true; // a job not yet started is dropped: its caller gave up
                for (size_t i = 0; i < fThreads_.size (); ++i) {
                    if (fShared_->fInLookup[i]) {
                        fThreads_[i].detach (); // its caller gave up, and its lookup may take many seconds more
                    }
                }
            }
            fShared_->fChanged.notify_all ();
            for (thread& t : fThreads_) {
                if (t.joinable ()) {
                    t.join (); // in no lookup, so it ends at once
                }
            }
        }

    public:
        // Runs job, then what it returns, on a pool thread - so they, and what they capture, must use no Stroika code; the threads
        // start with the first
        void Add (Job_&& job)
        {
            call_once (fStarted_, [this] () {
                while (fThreads_.size () < fThreadCount_) {
                    fThreads_.emplace_back ([shared = fShared_, i = fThreads_.size ()] () { RunJobs_ (*shared, i); });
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
            mutex              fMutex;
            condition_variable fChanged; // a job added, or stopping
            deque<Job_>        fJobs;
            vector<bool>       fInLookup; // for each thread: is it in a lookup (which cannot be made to stop)?
            bool               fStopping{false};
        };

    private:
        static void RunJobs_ (Shared_& shared, size_t threadIndex)
        {
            while (true) {
                Job_ job;
                {
                    unique_lock lock{shared.fMutex};
                    shared.fChanged.wait (lock, [&] () { return shared.fStopping or not shared.fJobs.empty (); });
                    if (shared.fStopping) {
                        return;
                    }
                    job = move (shared.fJobs.front ());
                    shared.fJobs.pop_front ();
                    shared.fInLookup[threadIndex] = true;
                }
                function<void ()> deliverAnswer = job ();
                {
                    // before its caller has the answer, and may let the pool go: this thread is then one to wait for
                    lock_guard critSec{shared.fMutex};
                    shared.fInLookup[threadIndex] = false;
                }
                deliverAnswer ();
            }
        }

    private:
        unsigned int   fThreadCount_;
        once_flag      fStarted_;
        vector<thread> fThreads_;
        // std's make_shared, not Memory::MakeSharedPtr: a pool thread may be the one to free it, and runs no Stroika code
        shared_ptr<Shared_> fShared_{make_shared<Shared_> ()};
    };

    /*
     *  A lookup's answer, as its caller waits for it from its answerer - a pool thread (@see LookupPool_), or c-ares's own. Made
     *  with std's make_shared, as the answerer may be the one to free it; and Set () uses no Stroika code.
     */
    template <typename RESULT>
    struct Answer_ {
        Execution::ConditionVariable<> fChanged; // its notify_all is std's
        optional<RESULT>               fResult;
        exception_ptr                  fException;

        // by the answerer: its answer, or what it threw
        void Set (optional<RESULT>&& result, exception_ptr e) noexcept
        {
            {
                lock_guard critSec{fChanged.fMutex};
                fResult    = move (result);
                fException = e;
            }
            fChanged.notify_all ();
        }

        // by the caller: waits interruptibly - an abort throws Thread::AbortException - for the answer (rethrowing what the answerer
        // threw), and until timeout: then nullopt
        optional<RESULT> Wait (Time::DurationSeconds timeout)
        {
            Time::TimePointSeconds                   timeoutAt = Time::GetTickCount () + timeout;
            Execution::ConditionVariable<>::LockType lock{fChanged.fMutex};
            if (not fChanged.wait_until (lock, timeoutAt, [&] () { return fResult or fException; })) {
                return nullopt;
            }
            if (fException) {
                rethrow_exception (fException);
            }
            return move (fResult);
        }
    };

    /*
     *  Runs work on pool, and waits for its answer (@see Answer_::Wait): an abort, or a timeout, leaves work - once started - to
     *  finish on its pool thread, its answer dropped.
     *
     *  work, and RESULT, use no Stroika code (@see LookupPool_).
     */
    template <typename RESULT>
    optional<RESULT> Lookup_ (LookupPool_& pool, Time::DurationSeconds timeout, function<RESULT ()>&& work)
    {
        auto answer = make_shared<Answer_<RESULT>> ();
        pool.Add ([answer, work = move (work)] () noexcept -> function<void ()> {
            optional<RESULT> result;
            exception_ptr    e;
            try {
                result = work ();
            }
            catch (...) {
                e = current_exception ();
            }
            return [answer, result = move (result), e] () mutable noexcept { answer->Set (move (result), e); };
        });
        return answer->Wait (timeout);
    }

    // What a lookup found, in Stroika's types - on the caller's thread
    DNS::HostEntry ToHostEntry_ (const RawHostEntry_& raw)
    {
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

    // a hostname as getaddrinfo wants it: UTF-8, and no [] around a numeric address
    string HostForLookup_ (const String& hostNameOrAddress)
    {
        string host = hostNameOrAddress.AsUTF8<string> (); // BAD - SB tstring - or??? not sure what... - I think need to map to Punycode
        if (not host.empty () and host[0] == '[' and host[host.size () - 1] == ']' and isdigit (host[1])) {
            // only allowed [] around numeric ip addresses
            host = host.substr (1, host.size () - 2);
        }
        return host;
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
            string host = HostForLookup_ (hostNameOrAddress);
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
            return ToHostEntry_ (raw);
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
    Expected<String> name = ReverseLookupQuietly (address);
    if (name) {
        return *name;
    }
    if (IsA (name.error (), errc::no_such_device)) {
        return nullopt; // no name
    }
    Throw (name.error ());
}

auto DNS::Ptr::GetHostAddressesQuietly (const String& hostNameOrAddress) const -> Expected<Sequence<InternetAddress>>
{
    Expected<HostEntry> e = GetHostEntryQuietly (hostNameOrAddress);
    if (not e) {
        return Unexpected_{e.error ()};
    }
    return e->fAddressList;
}

auto DNS::Ptr::GetHostAddressesQuietly (const String& hostNameOrAddress, InternetAddress::AddressFamily family) const
    -> Expected<Sequence<InternetAddress>>
{
    Expected<Sequence<InternetAddress>> all = GetHostAddressesQuietly (hostNameOrAddress);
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

auto DNS::Ptr::GetHostAddressQuietly (const String& hostNameOrAddress) const -> Expected<InternetAddress>
{
    return First_ (GetHostAddressesQuietly (hostNameOrAddress));
}

auto DNS::Ptr::GetHostAddressQuietly (const String& hostNameOrAddress, InternetAddress::AddressFamily family) const -> Expected<InternetAddress>
{
    return First_ (GetHostAddressesQuietly (hostNameOrAddress, family));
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

#if qStroika_HasComponent_cares
namespace {
    class cares_error_category_ : public error_category {
    public:
        virtual const char* name () const noexcept override
        {
            return "c-ares";
        }
        virtual error_condition default_error_condition (int ev) const noexcept override
        {
            switch (ev) {
                case ARES_ENOTFOUND:
                case ARES_ENODATA:
                case ARES_ENONAME:
                    return error_condition{errc::no_such_device}; // as the DNS category maps EAI_NONAME
                case ARES_ETIMEOUT:
                    return error_condition{errc::timed_out};
                case ARES_ECONNREFUSED:
                    return error_condition{errc::connection_refused};
                case ARES_ENOMEM:
                    return error_condition{errc::not_enough_memory};
                case ARES_ECANCELLED:
                case ARES_EDESTRUCTION:
                    return error_condition{errc::operation_canceled};
            }
            return error_category::default_error_condition (ev);
        }
        virtual string message (int ev) const override
        {
            return ::ares_strerror (ev);
        }
    };
    const error_category& CAres_error_category_ () noexcept
    {
        return Common::Immortalize<cares_error_category_> ();
    }

    // ares_library_init (), once per process: c-ares requires it before any other call
    void AssureCAresInitialized_ ()
    {
        [[maybe_unused]] static const bool kInitialized_ = [] () {
            if (int r = ::ares_library_init (ARES_LIB_INIT_ALL); r != ARES_SUCCESS) {
                ThrowError (error_code{r, CAres_error_category_ ()});
            }
            return true;
        }();
        Assert (kInitialized_);
    }

    /*
     *  A c-ares channel with its own event thread (ARES_OPT_EVENT_THREAD), which runs each lookup's callback: the callback copies
     *  its answer into an Answer_, in standard types (as a pool thread does - @see LookupPool_), for its caller waiting.
     */
    struct CAresRep_ final : DNS::IRep {
        CAresRep_ (const DNS::CAres::Options& options)
            : fTimeout_{options.fTimeout}
        {
#if qStroika_Platform_Windows
            IO::Network::Platform::Windows::WinSock::AssureStarted ();
#endif
            AssureCAresInitialized_ ();
            ares_options o{};
            o.evsys = ARES_EVSYS_DEFAULT;
            if (int r = ::ares_init_options (&fChannel_, &o, ARES_OPT_EVENT_THREAD); r != ARES_SUCCESS) {
                ThrowError (error_code{r, CAres_error_category_ ()});
            }
            if (options.fServers) {
                string servers; // as ares_set_servers_csv wants them: "192.0.2.1,[2001:db8::1]"
                for (const InternetAddress& a : *options.fServers) {
                    string addr = a.As<String> ().AsASCII<string> ();
                    servers += (servers.empty () ? "" : ",") + (a.GetAddressFamily () == InternetAddress::AddressFamily::V6 ? "[" + addr + "]" : addr);
                }
                if (int r = ::ares_set_servers_csv (fChannel_, servers.c_str ()); r != ARES_SUCCESS) {
                    ::ares_destroy (fChannel_);
                    ThrowError (error_code{r, CAres_error_category_ ()});
                }
            }
        }
        CAresRep_ (const CAresRep_&) = delete;
        virtual ~CAresRep_ ()
        {
            ::ares_destroy (fChannel_); // ends its lookups still going: each answered ARES_EDESTRUCTION, its answer dropped
        }
        virtual DNS::Expected<DNS::HostEntry> GetHostEntry (const String& hostNameOrAddress) const override
        {
            string              host = HostForLookup_ (hostNameOrAddress);
            ares_addrinfo_hints hints{};
            hints.ai_family   = AF_UNSPEC;
            hints.ai_socktype = SOCK_STREAM;
            hints.ai_flags    = ARES_AI_CANONNAME;
            auto answer       = make_shared<Answer_<RawHostEntry_>> ();
            // the callback's arg holds the answer, so it stays till the callback, though its caller is gone; and frees it
            ::ares_getaddrinfo (fChannel_, host.c_str (), nullptr, &hints, &OnAddrInfo_, new shared_ptr<Answer_<RawHostEntry_>>{answer});
            optional<RawHostEntry_> raw = answer->Wait (fTimeout_);
            if (not raw) {
                return Unexpected_{SystemErrorException{make_error_code (errc::timed_out)}};
            }
            if (raw->fErrCode != ARES_SUCCESS) {
                return Unexpected_{SystemErrorException{raw->fErrCode, CAres_error_category_ ()}};
            }
            return ToHostEntry_ (*raw);
        }
        virtual DNS::Expected<String> ReverseLookup (const InternetAddress& address) const override
        {
            SocketAddress    sa{address, 0};
            sockaddr_storage saData = sa.As<sockaddr_storage> ();
            auto             answer = make_shared<Answer_<RawName_>> ();
            ::ares_getnameinfo (fChannel_, reinterpret_cast<const sockaddr*> (&saData), static_cast<ares_socklen_t> (sa.GetRequiredSize ()),
                                ARES_NI_LOOKUPHOST | ARES_NI_NAMEREQD, &OnNameInfo_, new shared_ptr<Answer_<RawName_>>{answer});
            optional<RawName_> raw = answer->Wait (fTimeout_);
            if (not raw) {
                return Unexpected_{SystemErrorException{make_error_code (errc::timed_out)}};
            }
            if (raw->fErrCode != ARES_SUCCESS) {
                return Unexpected_{SystemErrorException{raw->fErrCode, CAres_error_category_ ()}}; // ARES_ENOTFOUND, for no name: errc::no_such_device
            }
            return String::FromUTF8 (raw->fName);
        }
        static void OnAddrInfo_ (void* arg, int status, [[maybe_unused]] int timeouts, ares_addrinfo* result) noexcept
        {
            unique_ptr<shared_ptr<Answer_<RawHostEntry_>>> answer{static_cast<shared_ptr<Answer_<RawHostEntry_>>*> (arg)};
            optional<RawHostEntry_>                        raw;
            exception_ptr                                  e;
            try {
                raw.emplace ().fErrCode = status;
                if (status == ARES_SUCCESS and result != nullptr) {
                    if (result->name != nullptr) {
                        raw->fCanonicalName = result->name;
                    }
                    for (ares_addrinfo_cname* c = result->cnames; c != nullptr; c = c->next) {
                        if (c->alias != nullptr and c->alias[0] != '\0') {
                            raw->fAliases.push_back (c->alias);
                        }
                    }
                    for (ares_addrinfo_node* n = result->nodes; n != nullptr; n = n->ai_next) {
                        sockaddr_storage sa{};
                        ::memcpy (&sa, n->ai_addr, min<size_t> (n->ai_addrlen, sizeof (sa)));
                        raw->fAddresses.push_back ({sa, n->ai_addrlen});
                    }
                }
            }
            catch (...) {
                e = current_exception ();
            }
            ::ares_freeaddrinfo (result);
            (*answer)->Set (move (raw), e);
        }
        static void OnNameInfo_ (void* arg, int status, [[maybe_unused]] int timeouts, char* node, [[maybe_unused]] char* service) noexcept
        {
            unique_ptr<shared_ptr<Answer_<RawName_>>> answer{static_cast<shared_ptr<Answer_<RawName_>>*> (arg)};
            optional<RawName_>                        raw;
            exception_ptr                             e;
            try {
                raw.emplace ().fErrCode = status;
                if (status == ARES_SUCCESS and node != nullptr) {
                    raw->fName = node;
                }
            }
            catch (...) {
                e = current_exception ();
            }
            (*answer)->Set (move (raw), e);
        }
        Time::DurationSeconds fTimeout_;
        ares_channel_t*       fChannel_{nullptr};
    };
}

/*
 ********************************************************************************
 ******************************* DNS::CAres::New ********************************
 ********************************************************************************
 */

DNS::Ptr DNS::CAres::New (const Options& options)
{
    return Ptr{MakeSharedPtr<CAresRep_> (options)};
}
#endif
