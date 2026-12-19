/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#include "Stroika/Foundation/StroikaPreComp.h"

#include <atomic>
#include <concepts>
#include <optional>

#if qStroika_HasComponent_WinHTTP
#include <windows.h>

#include <Winhttp.h>
#include <wincrypt.h>
#endif

#include <list>

#include "Stroika/Foundation/Characters/CString/Utilities.h"
#include "Stroika/Foundation/Characters/Format.h"
#include "Stroika/Foundation/Characters/ToString.h"
#include "Stroika/Foundation/Containers/STL/Utilities.h"
#include "Stroika/Foundation/Execution/ConditionVariable.h"
#include "Stroika/Foundation/Execution/Exceptions.h"
#include "Stroika/Foundation/Execution/Finally.h"
#include "Stroika/Foundation/Execution/Thread.h"
#include "Stroika/Foundation/Execution/Throw.h"
#include "Stroika/Foundation/Execution/Timeout.h"
#include "Stroika/Foundation/IO/Network/HTTP/Exception.h"
#include "Stroika/Foundation/IO/Network/HTTP/Headers.h"
#include "Stroika/Foundation/Memory/BlockAllocated.h"
#include "Stroika/Foundation/Time/Date.h"
#include "Stroika/Foundation/Time/DateTime.h"

#if qStroika_Platform_Windows
#include "Stroika/Foundation/Execution/Platform/Windows/Exception.h"
#include "Stroika/Foundation/Execution/Platform/Windows/HRESULTErrorException.h"
#endif

#include "Connection_WinHTTP.h"

using namespace Stroika::Foundation;
using namespace Stroika::Foundation::Characters;
using namespace Stroika::Foundation::IO;
using namespace Stroika::Foundation::IO::Network;
using namespace Stroika::Foundation::IO::Network::HTTP;
using namespace Stroika::Foundation::IO::Network::Transfer;
using namespace Stroika::Foundation::Memory;
using namespace Stroika::Foundation::Time;

#if qStroika_HasComponent_WinHTTP
using IO::Network::Transfer::WinHTTP::Connection::Options;
#endif
using Memory::BLOB;

using std::byte;

#if qStroika_Platform_Windows
using Stroika::Foundation::Execution::Platform::Windows::ThrowIfZeroGetLastError;
#endif
using Stroika::Foundation::Memory::StackBuffer;

CompileTimeFlagChecker_SOURCE (Stroika::Foundation::IO::Network::Transfer, qStroika_HasComponent_WinHTTP, qStroika_HasComponent_WinHTTP);

// Set to 1 to turn on aggressive noisy DbgTrace in this module
#define USE_NOISY_TRACE_IN_THIS_MODULE_ 0

/*
 *  TODO:
 *
 */

#if qStroika_HasComponent_WinHTTP
// otherwise modules linking with this code will tend to get link errors without explicitly linking
// to this module...
#pragma comment(lib, "Winhttp.lib")
#pragma comment(lib, "Crypt32.lib")
#endif

#if qStroika_HasComponent_WinHTTP
namespace {
    struct AutoWinHINTERNET_ {
        HINTERNET fHandle;
        explicit AutoWinHINTERNET_ (HINTERNET handle)
            : fHandle{handle}
        {
            ThrowIfZeroGetLastError (fHandle);
        }
        AutoWinHINTERNET_ ()                         = delete;
        AutoWinHINTERNET_ (const AutoWinHINTERNET_&) = delete;
        ~AutoWinHINTERNET_ ()
        {
            if (fHandle != nullptr) {
                Verify (::WinHttpCloseHandle (fHandle));
            }
        }
        operator HINTERNET ()
        {
            return fHandle;
        }
        nonvirtual const AutoWinHINTERNET_& operator= (const AutoWinHINTERNET_&) = delete;
    };

    // one of a certificate's names (CertGetNameStringW's type and typePara say which), or empty
    String CertificateName_ (PCCERT_CONTEXT certificate, DWORD type, void* typePara)
    {
        DWORD length = ::CertGetNameStringW (certificate, type, 0, typePara, nullptr, 0); // with its terminating 0: 1 for none
        StackBuffer<wchar_t> name{Memory::eUninitialized, length};
        length = ::CertGetNameStringW (certificate, type, 0, typePara, name.data (), length);
        return length <= 1 ? String{} : String{wstring_view{name.data (), length - 1}};
    }

    // what the certificate the server sent on hRequest shows, and Windows' verdict on it: its chain checked against Windows'
    // certificate store, for the host the request went to
    Response::SSLResultInfo ServerCertificateInfo_ (HINTERNET hRequest)
    {
        using ValidationStatus     = Response::SSLResultInfo::ValidationStatus;
        PCCERT_CONTEXT certificate = nullptr;
        DWORD          size        = sizeof (certificate);
        ThrowIfZeroGetLastError (::WinHttpQueryOption (hRequest, WINHTTP_OPTION_SERVER_CERT_CONTEXT, &certificate, &size));
        [[maybe_unused]] auto&& cleanupCertificate =
            Execution::Finally ([certificate] () noexcept { ::CertFreeCertificateContext (certificate); });

        Response::SSLResultInfo result;
        result.fSubjectCommonName  = CertificateName_ (certificate, CERT_NAME_ATTR_TYPE, const_cast<char*> (szOID_COMMON_NAME));
        result.fSubjectCompanyName = CertificateName_ (certificate, CERT_NAME_ATTR_TYPE, const_cast<char*> (szOID_ORGANIZATION_NAME));
        {
            constexpr DWORD      kNameFormat_ = CERT_X500_NAME_STR | CERT_NAME_STR_REVERSE_FLAG; // CN=R11, O=Let's Encrypt, C=US
            CERT_NAME_BLOB*      issuer       = &certificate->pCertInfo->Issuer;
            DWORD                length       = ::CertNameToStrW (X509_ASN_ENCODING, issuer, kNameFormat_, nullptr, 0);
            StackBuffer<wchar_t> name{Memory::eUninitialized, length};
            length         = ::CertNameToStrW (X509_ASN_ENCODING, issuer, kNameFormat_, name.data (), length);
            result.fIssuer = length <= 1 ? String{} : String{wstring_view{name.data (), length - 1}};
        }
        BYTE  digest[32];
        DWORD digestLength = sizeof (digest);
        if (::CertGetCertificateContextProperty (certificate, CERT_SHA256_HASH_PROP_ID, digest, &digestLength)) {
            result.fSHA256Fingerprint = BLOB{as_bytes (span{digest, digestLength})};
        }

        // the host the request went to - a redirect's, after one
        wstring host;
        {
            DWORD urlSize = 0;
            (void)::WinHttpQueryOption (hRequest, WINHTTP_OPTION_URL, nullptr, &urlSize); // its size, in bytes
            StackBuffer<wchar_t> url{Memory::eUninitialized, urlSize / sizeof (wchar_t) + 1};
            ThrowIfZeroGetLastError (::WinHttpQueryOption (hRequest, WINHTTP_OPTION_URL, url.data (), &urlSize));
            optional<URI::Authority> authority = URI::Parse (String{wstring_view{url.data (), urlSize / sizeof (wchar_t)}}).GetAuthority ();
            optional<URI::Host>      h         = authority ? authority->GetHost () : nullopt;
            if (optional<InternetAddress> address = h ? h->AsInternetAddress () : nullopt) {
                host = address->As<String> ().As<wstring> ();
            }
            else if (optional<String> name = h ? h->AsRegisteredName () : nullopt) {
                host = name->As<wstring> ();
            }
            else {
                static const Execution::Exception<runtime_error> kException_{"Cannot check the server's certificate without its host"sv};
                Execution::Throw (kException_);
            }
        }

        CERT_CHAIN_PARA chainParameters{};
        chainParameters.cbSize                                    = sizeof (chainParameters);
        LPSTR serverAuthentication[]                              = {const_cast<LPSTR> (szOID_PKIX_KP_SERVER_AUTH)};
        chainParameters.RequestedUsage.dwType                     = USAGE_MATCH_TYPE_AND;
        chainParameters.RequestedUsage.Usage.cUsageIdentifier     = 1;
        chainParameters.RequestedUsage.Usage.rgpszUsageIdentifier = serverAuthentication;
        PCCERT_CHAIN_CONTEXT chain                                = nullptr;
        // certificate->hCertStore holds the intermediate certificates the server sent with it
        ThrowIfZeroGetLastError (::CertGetCertificateChain (nullptr, certificate, nullptr, certificate->hCertStore, &chainParameters, 0, nullptr, &chain));
        [[maybe_unused]] auto&&          cleanupChain = Execution::Finally ([chain] () noexcept { ::CertFreeCertificateChain (chain); });
        SSL_EXTRA_CERT_CHAIN_POLICY_PARA sslParameters{};
        sslParameters.cbSize         = sizeof (sslParameters);
        sslParameters.dwAuthType     = AUTHTYPE_SERVER;
        sslParameters.pwszServerName = host.data ();
        CERT_CHAIN_POLICY_PARA policyParameters{};
        policyParameters.cbSize            = sizeof (policyParameters);
        policyParameters.pvExtraPolicyPara = &sslParameters;
        CERT_CHAIN_POLICY_STATUS policyStatus{};
        policyStatus.cbSize = sizeof (policyStatus);
        ThrowIfZeroGetLastError (::CertVerifyCertificateChainPolicy (CERT_CHAIN_POLICY_SSL, chain, &policyParameters, &policyStatus));
        switch (static_cast<HRESULT> (policyStatus.dwError)) {
            case S_OK:
                result.fValidationStatus = ValidationStatus::eSSLOK;
                break;
            case CERT_E_EXPIRED: { // outside its dates, either way
                FILETIME now;
                ::GetSystemTimeAsFileTime (&now);
                result.fValidationStatus = ::CompareFileTime (&now, &certificate->pCertInfo->NotBefore) < 0 ? ValidationStatus::eCertNotYetValid
                                                                                                            : ValidationStatus::eCertExpired;
            } break;
            case CERT_E_CN_NO_MATCH:
                result.fValidationStatus = ValidationStatus::eHostnameMismatch;
                break;
            default:
                result.fValidationStatus = ValidationStatus::eSSLFailure; // not from a trusted certificate authority, say
                break;
        }
        return result;
    }

    /*
     *  A request on an asynchronous WinHTTP session (WINHTTP_FLAG_ASYNC), owning its handle. Run () starts each operation on it -
     *  send, receive, query, read - and waits for WinHTTP to report it done, to StatusCallback_ (on one of WinHTTP's threads, or
     *  inside the call). That wait sees a thread abort however it is timed, where a synchronous WinHTTP call cannot be
     *  interrupted at all: it went on till WinHTTP's own timeout (#1195).
     *
     *  On an abort - or any exception - while an operation is pending, the request is closed, which cancels it, and the wait goes
     *  on till WinHTTP lets go of the request (WINHTTP_CALLBACK_STATUS_HANDLE_CLOSING): till then WinHTTP may still write into the
     *  operation's buffer, and call StatusCallback_ with this object.
     *
     *  With Options::fCheckServerCertificate a function (fAccept), WinHTTP checks no certificate itself: on
     *  WINHTTP_CALLBACK_STATUS_SENDING_REQUEST - the connection made, the request not yet sent - fAccept is given what the
     *  server's certificate shows. Refused, the request is closed there, so nothing is sent, and the send fails.
     */
    class AsyncRequest_ {
    public:
        // takes hRequest, from WinHttpOpenRequest on an asynchronous session
        explicit AsyncRequest_ (HINTERNET hRequest)
            : fHandle_{hRequest}
        {
            ThrowIfZeroGetLastError (fHandle_);
            try {
                DWORD_PTR context = GetContext ();
                ThrowIfZeroGetLastError (::WinHttpSetOption (fHandle_, WINHTTP_OPTION_CONTEXT_VALUE, &context, sizeof (context)));
                constexpr DWORD kNotifications_ = WINHTTP_CALLBACK_FLAG_ALL_COMPLETIONS | WINHTTP_CALLBACK_FLAG_HANDLES | WINHTTP_CALLBACK_FLAG_SEND_REQUEST;
                if (::WinHttpSetStatusCallback (fHandle_, &StatusCallback_, kNotifications_, 0) == WINHTTP_INVALID_STATUS_CALLBACK) {
                    Execution::ThrowSystemErrNo (::GetLastError ());
                }
            }
            catch (...) {
                Verify (::WinHttpCloseHandle (fHandle_)); // with no status callback, nothing to wait for
                throw;
            }
        }
        AsyncRequest_ (const AsyncRequest_&) = delete;
        ~AsyncRequest_ ()
        {
            CloseAndWaitTillReleased_ ();
        }
        nonvirtual AsyncRequest_& operator= (const AsyncRequest_&) = delete;

    public:
        operator HINTERNET () const
        {
            return fHandle_;
        }

    public:
        // the context value WinHTTP passes StatusCallback_ (given WinHttpSendRequest too)
        nonvirtual DWORD_PTR GetContext () const
        {
            return reinterpret_cast<DWORD_PTR> (this);
        }

    public:
        /*
         *  Starts an operation on the request - start () makes the WinHTTP call - and returns what WinHTTP reports when it is
         *  done: for WinHttpQueryDataAvailable the bytes available, for WinHttpReadData the bytes read. Its failure throws, as a
         *  synchronous call's did (system_error, with WinHTTP's error code).
         */
        template <invocable START>
        nonvirtual DWORD Run (START&& start)
        {
            Execution::Thread::CheckForInterruption ();
            {
                Execution::ConditionVariable<>::LockType lock{fCV_.fMutex};
                fCompletion_ = nullopt;
            }
            ThrowIfZeroGetLastError (start ()); // failed at once: WinHTTP reports no completion for it
            Completion_ completion;
            {
                Execution::ConditionVariable<>::LockType lock{fCV_.fMutex};
                try {
                    (void)fCV_.wait_until (lock, Time::TimePointSeconds{Time::kInfinity}, [this] () { return fCompletion_ or fReleased_; });
                }
                catch (...) {
                    lock.unlock ();
                    CloseAndWaitTillReleased_ ();
                    throw;
                }
                // closed with no completion reported: by the certificate check, say
                completion = fCompletion_.value_or (Completion_{.fError = ERROR_WINHTTP_OPERATION_CANCELLED});
            }
            if (completion.fError != ERROR_SUCCESS) {
                Execution::ThrowSystemErrNo (completion.fError);
            }
            return completion.fResult;
        }

    public:
        // where the send failed: if the certificate check closed the request, the failure is fAccept's exception, or its refusal
        nonvirtual void ThrowIfCertificateRefused ()
        {
            exception_ptr exception;
            bool          refused;
            {
                Execution::ConditionVariable<>::LockType lock{fCV_.fMutex};
                exception = fException_;
                refused   = fRefused_;
            }
            if (exception != nullptr) {
                rethrow_exception (exception);
            }
            if (refused) {
                error_code ec{ERROR_WINHTTP_SECURE_FAILURE, system_category ()}; // as WinHTTP reports a certificate it refuses itself
                Execution::ThrowError (ec, "{}: refused by Connection::Options::fCheckServerCertificate"_f(String::FromNarrowSDKString (ec.message ())));
            }
        }

    public:
        // the certificate as given fAccept, if it was
        nonvirtual optional<Response::SSLResultInfo> GetServerCertificate () const
        {
            Execution::ConditionVariable<>::LockType lock{fCV_.fMutex};
            return fServerCertificate_;
        }

    public:
        function<bool (const Response::SSLResultInfo&)> fAccept; // set before the request is sent, or nullptr: no check of ours

    private:
        struct Completion_ {
            DWORD fResult{0};
            DWORD fError{ERROR_SUCCESS};
        };

    private:
        // closes the request, unless closed already, and waits - not interruptibly - till WinHTTP lets go of it
        nonvirtual void CloseAndWaitTillReleased_ () noexcept
        {
            Close_ ();
            Execution::ConditionVariable<>::LockType lock{fCV_.fMutex};
            fCV_.fConditionVariable.wait (lock, [this] () { return fReleased_; }); // the std wait: an aborted thread waits on too
        }
        // once only - by Run's caller, or the certificate check (on WinHTTP's thread); never holding fCV_.fMutex, as the
        // HANDLE_CLOSING callback may come inside the call
        nonvirtual void Close_ () noexcept
        {
            if (not fClosed_.exchange (true)) {
                Verify (::WinHttpCloseHandle (fHandle_));
            }
        }
        // notifies while holding the lock: once fReleased_ is seen, this object may be destroyed at once
        template <invocable UPDATE>
        nonvirtual void Update_ (UPDATE&& update) noexcept
        {
            Execution::ConditionVariable<>::LockType lock{fCV_.fMutex};
            update ();
            fCV_.notify_all ();
        }
        nonvirtual void CheckServerCertificate_ (HINTERNET hRequest) noexcept
        {
            bool refuse = false;
            {
                Execution::ConditionVariable<>::LockType lock{fCV_.fMutex};
                if (fAccept == nullptr) {
                    return;
                }
                try {
                    fServerCertificate_ = ServerCertificateInfo_ (hRequest);
                    fRefused_           = not fAccept (*fServerCertificate_);
                }
                catch (...) {
                    fException_ = current_exception ();
                }
                refuse = fRefused_ or fException_ != nullptr;
            }
            if (refuse) {
                Close_ ();
            }
        }
        static void CALLBACK StatusCallback_ (HINTERNET hRequest, DWORD_PTR context, DWORD status, LPVOID statusInformation, DWORD statusInformationLength) noexcept
        {
            auto* r = reinterpret_cast<AsyncRequest_*> (context);
            if (r == nullptr) {
                return;
            }
            switch (status) {
                case WINHTTP_CALLBACK_STATUS_SENDING_REQUEST:
                    r->CheckServerCertificate_ (hRequest);
                    break;
                case WINHTTP_CALLBACK_STATUS_SENDREQUEST_COMPLETE:
                case WINHTTP_CALLBACK_STATUS_HEADERS_AVAILABLE:
                    r->Update_ ([r] () { r->fCompletion_ = Completion_{}; });
                    break;
                case WINHTTP_CALLBACK_STATUS_DATA_AVAILABLE: {
                    DWORD available = *static_cast<const DWORD*> (statusInformation);
                    r->Update_ ([r, available] () { r->fCompletion_ = Completion_{.fResult = available}; });
                } break;
                case WINHTTP_CALLBACK_STATUS_READ_COMPLETE:
                    r->Update_ ([r, statusInformationLength] () { r->fCompletion_ = Completion_{.fResult = statusInformationLength}; });
                    break;
                case WINHTTP_CALLBACK_STATUS_REQUEST_ERROR: {
                    DWORD error = static_cast<const WINHTTP_ASYNC_RESULT*> (statusInformation)->dwError;
                    r->Update_ ([r, error] () { r->fCompletion_ = Completion_{.fError = error}; });
                } break;
                case WINHTTP_CALLBACK_STATUS_HANDLE_CLOSING: // the last call for this request: r may be gone once it is seen
                    r->Update_ ([r] () { r->fReleased_ = true; });
                    break;
            }
        }

    private:
        HINTERNET                              fHandle_;
        atomic<bool>                           fClosed_{false};
        mutable Execution::ConditionVariable<> fCV_;         // guards the fields below
        optional<Completion_>                  fCompletion_; // of the operation Run started last
        bool                                   fReleased_{false};
        optional<Response::SSLResultInfo>      fServerCertificate_; // as given fAccept
        bool                                   fRefused_{false};
        exception_ptr                          fException_; // fAccept's, or from looking at the certificate
    };

    class Rep_ : public Connection::IRep {
    public:
        Rep_ (const Connection::Options& options)
            : fOptions_{options}
        {
        }
        Rep_ (const Rep_&) = delete;
        virtual ~Rep_ ()
        {
            fConnectionHandle_ = nullptr;
            fSessionHandle_    = nullptr;
        }

    public:
        nonvirtual Rep_& operator= (const Rep_&) = delete;

    public:
        virtual Options GetOptions () const override
        {
            return fOptions_;
        }
        virtual Time::DurationSeconds GetTimeout () const override
        {
            return fTimeout_;
        }
        virtual void SetTimeout (Time::DurationSeconds timeout) override
        {
            fTimeout_ = timeout; // affects subsequent calls to send...
        }
        virtual URI GetSchemeAndAuthority () const override
        {
            return fURL_.GetSchemeAndAuthority ();
        }
        virtual void SetSchemeAndAuthority (const URI& schemeAndAuthority) override
        {
            if constexpr (USE_NOISY_TRACE_IN_THIS_MODULE_) {
                DbgTrace ("Connection_WinHTTP::Rep_::SetSchemeAndAuthority ('{}')"_f, schemeAndAuthority);
            }
            URI newURL = fURL_;
            newURL.SetScheme (schemeAndAuthority.GetScheme ());
            newURL.SetAuthority (schemeAndAuthority.GetAuthority ());
            if (fURL_ != newURL) {
                fConnectionHandle_ = nullptr;
                fURL_              = newURL;
            }
        }
        virtual void Close () override
        {
            fConnectionHandle_ = nullptr;
            fSessionHandle_    = nullptr;
        }
        virtual Response Send (const Request& request) override
        {
#if USE_NOISY_TRACE_IN_THIS_MODULE_
            Debug::TraceContextBumper ctx{"Connection_WinHTTP::Rep_::Send", "request={}"_f, request};
#endif
            Request useRequest = request;

            SetAuthorityRelativeURL_ (useRequest.fAuthorityRelativeURL);

            BLOB                              data; // usually empty, but provided for some methods like POST
            Mapping<String, String>           headers;
            HTTP::Status                      status{};
            optional<Response::SSLResultInfo> serverEndpointSSLInfo;

            Time::TimePointSeconds startOfSendAt = Time::GetTickCount ();
            Time::TimePointSeconds endBy = fTimeout_ == Time::kInfinity ? Time::TimePointSeconds{Time::kInfinity} : (startOfSendAt + fTimeout_);

            /*
             * Though we could create a DIFFERENT API - that managed a session object - like the WinHTTP session object, for now,
             * just KISS. We DON'T cache a single session, because this code could be used by multiple 'users' -
             * when called within HealthFrameWorks - for example.
             *
             */
            String             userAgent = fOptions_.fUserAgent;
            Cache::EvalContext cacheContext;
            if (fOptions_.fCache != nullptr) {
                if (auto r = fOptions_.fCache->OnBeforeFetch (&cacheContext, fURL_.GetSchemeAndAuthority (), &useRequest)) {
                    // shortcut - we already have a cached answer
                    return *r;
                }
            }
            // after OnBeforeFetch, which may add the cache's revalidation headers (If-None-Match, If-Modified-Since); each header
            // set below replaces the request's of that name, in any case (Headers compares names as HTTP does, ignoring case)
            if (auto ua = useRequest.fOverrideHeaders.LookupOne (HeaderName::kUserAgent)) {
                userAgent = *ua; // the session's, not a header line
                useRequest.fOverrideHeaders.Remove (HeaderName::kUserAgent);
            }
            // We must have an empty 'accept-encoding' to prevent being sent stuff in gzip/deflate format, which WinHTTP
            // appears to not decode (and neither do I) - so it is added, empty, below.
            useRequest.fOverrideHeaders.acceptEncoding = nullopt;
            if (fOptions_.fAuthentication and
                fOptions_.fAuthentication->GetOptions () == Connection::Options::Authentication::Options::eProactivelySendAuthentication) {
                useRequest.fOverrideHeaders.authorization = fOptions_.fAuthentication->GetAuthToken ();
            }
            // the request's header lines, in order: one name's lines must keep theirs (RFC 9110, 5.3)
            Sequence<KeyValuePair<String, String>> headerLines = useRequest.fOverrideHeaders.As<> ();
            headerLines.Append ({HeaderName::kAcceptEncoding, String{}});
            StringBuilder useHeaderStrBuf;
            for (const KeyValuePair<String, String>& i : headerLines) {
                useHeaderStrBuf += i.fKey + ": "sv + i.fValue + "\r\n"sv;
            }
            const wstring useHeaders = useHeaderStrBuf.As<wstring> (); // kept till the send is done

            AssureHasSessionHandle_ (userAgent);
            Assert (fSessionHandle_ != nullptr);
            AssureHasConnectionHandle_ ();
            Assert (fConnectionHandle_ != nullptr);

            if (fOptions_.fTCPKeepAlives) {
                // https://msdn.microsoft.com/en-us/library/windows/desktop/aa384066(v=vs.85).aspx - MSFT says must be > 30 seconds, and cannot be disabled, so just set to long timeout before sending keepalive
                // MSFT docs appear to indicate this wont work with a handle so I'm not really sure how to use/or if to use
                //DWORD dwOptionsTimeout = fOptions_.fTCPKeepAlives->fEnabled ? 30000 : 1000 * 1000;
                //Verify (::WinHttpSetOption (*fConnectionHandle_, WINHTTP_OPTION_WEB_SOCKET_KEEPALIVE_INTERVAL, &dwOptionsTimeout, sizeof (dwOptionsTimeout)));
            }

            bool useSecureHTTP = fURL_.GetScheme () and fURL_.GetScheme ()->IsSecure ();

            // the server's certificate (HTTPS): WinHTTP checks it itself, or not at all - or a function decides
            // (fCheckServerCertificate), given the certificate by hRequest before the request is sent
            const auto* check = get_if<0> (&fOptions_.fCheckServerCertificate); // true or false; nullptr: a function decides

            AsyncRequest_ hRequest{::WinHttpOpenRequest (*fConnectionHandle_, useRequest.fMethod.As<wstring> ().c_str (),
                                                         fURL_.GetAuthorityRelativeResource ().As<wstring> ().c_str (), nullptr, WINHTTP_NO_REFERER,
                                                         WINHTTP_DEFAULT_ACCEPT_TYPES, useSecureHTTP ? WINHTTP_FLAG_SECURE : 0)};

            // WinHTTP's own timeouts bound each step - name lookup, connect, send, the wait for each piece of the answer - so
            // before each, all are set to what is left of fTimeout_ (kInfinity: WinHTTP's own defaults apply)
            auto limitNextStepToTimeLeft = [&] () {
                Execution::ThrowTimeoutExceptionAfter (endBy); // never, for kInfinity
                if (fTimeout_ != Time::kInfinity) {
                    Time::DurationSeconds timeLeft = endBy - Time::GetTickCount ();
                    int ms = static_cast<int> (clamp<double> (timeLeft.count () * 1000, 1, numeric_limits<int>::max ())); // at least 1: 0 is no timeout
                    ThrowIfZeroGetLastError (::WinHttpSetTimeouts (hRequest, ms, ms, ms, ms));
                }
            };

            // See https://github.com/SophistSolutions/Stroika/issues/576 (STK-442) - we pre-set to avoid double try on failure, but
            // we cannot IF we want to know if SSL connect failed (until I figure out how)
            if (check == nullptr or (not *check and not fOptions_.fReturnSSLInfo)) {
                DWORD dwOptions = SECURITY_FLAG_IGNORE_CERT_CN_INVALID | SECURITY_FLAG_IGNORE_CERT_DATE_INVALID |
                                  SECURITY_FLAG_IGNORE_UNKNOWN_CA | SECURITY_FLAG_IGNORE_CERT_WRONG_USAGE;
                Verify (::WinHttpSetOption (hRequest, WINHTTP_OPTION_SECURITY_FLAGS, &dwOptions, sizeof (dwOptions)));
            }
            if (check == nullptr and useSecureHTTP) {
                hRequest.fAccept = get<1> (fOptions_.fCheckServerCertificate);
            }
            if (not fOptions_.fSupportSessionCookies) {
                /*
                 *  From https://msdn.microsoft.com/en-us/library/windows/desktop/aa384066(v=vs.85).aspx
                 *      Be aware that this feature should only be passed to WinHttpSetOption on request handles after the request handle is created with WinHttpOpenRequest, and before the request is sent with WinHttpSendRequest.
                 */
                DWORD dwOptions = WINHTTP_DISABLE_COOKIES;
                Verify (::WinHttpSetOption (hRequest, WINHTTP_OPTION_DISABLE_FEATURE, &dwOptions, sizeof (dwOptions)));
            }

            bool got401 = false; // if we get one, we add credentials, but if we get two, its time to give up

            bool sslExceptionProblem = false;
        RetryWithNoCERTCheck:

            //
            // REALLY - don't want these flags here - but have a CALLBACK whcih checks arbitrary rules and THROWS if unhappy - and doesn't do rest of fetch...
            //      TODO!!!
            //
            // See https://github.com/SophistSolutions/Stroika/issues/576 (STK-442)
            //
            if (fOptions_.fReturnSSLInfo and check != nullptr and not *check and sslExceptionProblem) {
                DWORD dwOptions = SECURITY_FLAG_IGNORE_CERT_CN_INVALID | SECURITY_FLAG_IGNORE_CERT_DATE_INVALID |
                                  SECURITY_FLAG_IGNORE_UNKNOWN_CA | SECURITY_FLAG_IGNORE_CERT_WRONG_USAGE;
                Verify (::WinHttpSetOption (hRequest, WINHTTP_OPTION_SECURITY_FLAGS, &dwOptions, sizeof (dwOptions)));
            }

        RetryWithAuth:
            try {
                if (useRequest.fData.size () > numeric_limits<DWORD>::max ()) {
                    Throw (Execution::Exception{"Too large a message to send using WinHTTP"sv});
                }
                limitNextStepToTimeLeft ();
                (void)hRequest.Run ([&] () {
                    return ::WinHttpSendRequest (hRequest, useHeaders.c_str (), static_cast<DWORD> (-1),
                                                 useRequest.fData.empty () ? nullptr : const_cast<byte*> (useRequest.fData.begin ()),
                                                 static_cast<DWORD> (useRequest.fData.size ()),
                                                 static_cast<DWORD> (useRequest.fData.size ()), hRequest.GetContext ());
                });

                // this must be called before the 'body' goes out of scope!
                limitNextStepToTimeLeft ();
                (void)hRequest.Run ([&] () { return ::WinHttpReceiveResponse (hRequest, nullptr); });
            }
            catch (const system_error& e) {
                hRequest.ThrowIfCertificateRefused ();
                if (fOptions_.fReturnSSLInfo) {
                    bool looksLikeSSLError = Execution::Platform::Windows::IsWin32Error (e.code (), ERROR_WINHTTP_SECURE_FAILURE);
                    if (looksLikeSSLError and not sslExceptionProblem) {
                        DbgTrace ("Got {} ssl error so retrying with flags to disable cert checking"_f, e.code ().value ());
                        sslExceptionProblem = true;
                        goto RetryWithNoCERTCheck;
                    }
                }
                Execution::ReThrow ();
            }

            list<vector<byte>> bytesRead;
            unsigned int       totalBytes = 0;
            {
                // Keep reading data til all done
                DWORD dwSize = 0;
                do {
                    limitNextStepToTimeLeft ();

                    // Check for available data (asynchronous: the counts come from the status callback, so the pointers are nullptr)
                    dwSize = hRequest.Run ([&] () { return ::WinHttpQueryDataAvailable (hRequest, nullptr); });
                    StackBuffer<byte> outBuffer{Memory::eUninitialized, dwSize};
                    DWORD             dwDownloaded =
                        dwSize == 0 ? 0 : hRequest.Run ([&] () { return ::WinHttpReadData (hRequest, outBuffer.data (), dwSize, nullptr); });
                    Assert (dwDownloaded <= dwSize);
                    totalBytes += dwDownloaded;
                    bytesRead.push_back (vector<byte>{outBuffer.begin (), outBuffer.begin () + dwDownloaded});
                } while (dwSize > 0);
            }

            // Here - we must convert the chunks of bytes to a big blob and a string
            // This API assumes the HTTP-result is a string
            //
            // probably should check header content-type for codepage, but this SB OK for now...
            {
                StackBuffer<byte> bytesArray{Memory::eUninitialized, totalBytes};
                size_t            iii = 0;
                for (auto i = bytesRead.begin (); i != bytesRead.end (); ++i) {
                    auto v2 = *i;
                    for (auto ii = v2.begin (); ii != v2.end (); ++ii) {
                        bytesArray[iii] = *ii;
                        ++iii;
                    }
                }
                Assert (iii == totalBytes);
                data = BLOB{bytesArray.begin (), bytesArray.end ()};
            }

            // don't throw here - record the bad status in the response. The reason is we often wish to read the whole body of the response.
            // It can contain an explanation of the error (such as soap fault) more detailed than the status line response
            {
                wstring statusStr = Extract_WinHttpHeader_ (hRequest, WINHTTP_QUERY_STATUS_CODE, WINHTTP_HEADER_NAME_BY_INDEX, WINHTTP_NO_HEADER_INDEX);
                wstring statusText = Extract_WinHttpHeader_ (hRequest, WINHTTP_QUERY_STATUS_TEXT, WINHTTP_HEADER_NAME_BY_INDEX, WINHTTP_NO_HEADER_INDEX);
                status = static_cast<HTTP::Status> (_wtoi (statusStr.c_str ()));
                if constexpr (USE_NOISY_TRACE_IN_THIS_MODULE_) {
                    DbgTrace ("Status = {}"_f, status);
                }
            }

            if (status == 401 and not got401 and fOptions_.fAuthentication and
                fOptions_.fAuthentication->GetOptions () == Connection::Options::Authentication::Options::eRespondToWWWAuthenticate) {
                got401 = true;
                DWORD dwSupportedSchemes{};
                DWORD dwFirstScheme{};
                DWORD dwTarget{};
                if (::WinHttpQueryAuthSchemes (hRequest, &dwSupportedSchemes, &dwFirstScheme, &dwTarget)) {
                    auto chooseAuthScheme = [] (DWORD supportedSchemes) -> DWORD {
                        // see https://msdn.microsoft.com/en-us/library/windows/desktop/aa383144(v=vs.85).aspx
                        // ChooseAuthScheme
                        if (supportedSchemes & WINHTTP_AUTH_SCHEME_NEGOTIATE)
                            return WINHTTP_AUTH_SCHEME_NEGOTIATE;
                        else if (supportedSchemes & WINHTTP_AUTH_SCHEME_NTLM)
                            return WINHTTP_AUTH_SCHEME_NTLM;
                        else if (supportedSchemes & WINHTTP_AUTH_SCHEME_PASSPORT)
                            return WINHTTP_AUTH_SCHEME_PASSPORT;
                        else if (supportedSchemes & WINHTTP_AUTH_SCHEME_DIGEST)
                            return WINHTTP_AUTH_SCHEME_DIGEST;
                        else if (supportedSchemes & WINHTTP_AUTH_SCHEME_BASIC)
                            return WINHTTP_AUTH_SCHEME_BASIC;
                        else
                            return 0;
                    };
                    DWORD dwSelectedScheme = chooseAuthScheme (dwSupportedSchemes);
                    if (dwSelectedScheme != 0) {
                        auto nameAndPassword = *fOptions_.fAuthentication->GetUsernameAndPassword (); // if eRespondToWWWAuthenticate we must have username/password (Options CTOR requirement)
                        Verify (::WinHttpSetCredentials (hRequest, dwTarget, dwSelectedScheme, nameAndPassword.first.AsSDKString ().c_str (),
                                                         nameAndPassword.second.AsSDKString ().c_str (), nullptr));
                        goto RetryWithAuth;
                    }
                }
            }

            /*
             * We COULD check (and this code does if enabled) check to see if the cert was valid - expired - or whatever,
             * but in an advisory fasion. If we want to provide some kind of optional arg to this function to optionally
             * return that info - we could use this. BUT - we need to manually figure out if its expired or
             * whatever.
             */
            if (optional<Response::SSLResultInfo> given = hRequest.GetServerCertificate (); given and fOptions_.fReturnSSLInfo) {
                serverEndpointSSLInfo = given; // as the function was given it
            }
            else if (useSecureHTTP and fOptions_.fReturnSSLInfo) {
                WINHTTP_CERTIFICATE_INFO certInfo{};
                DWORD                    dwCertInfoSize = sizeof (certInfo);
                certInfo.dwKeySize                      = sizeof (certInfo);
                ThrowIfZeroGetLastError (::WinHttpQueryOption (hRequest, WINHTTP_OPTION_SECURITY_CERTIFICATE_STRUCT, &certInfo, &dwCertInfoSize));
                [[maybe_unused]] auto&& cleanup = Execution::Finally ([certInfo] () noexcept {
                    if (certInfo.lpszSubjectInfo != nullptr) {
                        ::LocalFree (certInfo.lpszSubjectInfo);
                    }
                    if (certInfo.lpszIssuerInfo != nullptr) {
                        ::LocalFree (certInfo.lpszIssuerInfo);
                    }
                    if (certInfo.lpszEncryptionAlgName != nullptr) {
                        ::LocalFree (certInfo.lpszEncryptionAlgName);
                    }
                    if (certInfo.lpszProtocolName != nullptr) {
                        ::LocalFree (certInfo.lpszProtocolName);
                    }
                    if (certInfo.lpszSignatureAlgName != nullptr) {
                        ::LocalFree (certInfo.lpszSignatureAlgName);
                    }
                });

                Response::SSLResultInfo resultSSLInfo;
                resultSSLInfo.fValidationStatus = sslExceptionProblem ? Response::SSLResultInfo::ValidationStatus::eSSLFailure
                                                                      : Response::SSLResultInfo::ValidationStatus::eSSLOK;
                if (certInfo.lpszSubjectInfo != nullptr) {
                    wstring subject                  = certInfo.lpszSubjectInfo;
                    resultSSLInfo.fSubjectCommonName = subject;
                    {
                        size_t i = subject.find ('\r');
                        if (i != wstring::npos) {
                            resultSSLInfo.fSubjectCommonName = resultSSLInfo.fSubjectCommonName.substr (0, i);
                        }
                    }
                }
                if (certInfo.lpszIssuerInfo != nullptr) {
                    resultSSLInfo.fIssuer = certInfo.lpszIssuerInfo;
                }
                // check dates
                Date startCertDate = DateTime{certInfo.ftStart}.GetDate ();
                Date endCertDate   = DateTime{certInfo.ftExpiry}.GetDate ();
                Date now           = Date::Now ();
                if (now < startCertDate) {
                    resultSSLInfo.fValidationStatus = Response::SSLResultInfo::ValidationStatus::eCertNotYetValid;
                }
                else if (endCertDate < now) {
                    resultSSLInfo.fValidationStatus = Response::SSLResultInfo::ValidationStatus::eCertExpired;
                }

                if (not fURL_.GetAuthority () or not fURL_.GetAuthority ()->GetHost () or not fURL_.GetAuthority ()->GetHost ()->AsRegisteredName ()) {
                    static const Execution::Exception<runtime_error> kException_{"Cannot validate TLS without a host name"sv};
                    Execution::Throw (kException_);
                }
                auto equalsComparer = String::EqualsComparer{eCaseInsensitive};
                if (not equalsComparer (*fURL_.GetAuthority ()->GetHost ()->AsRegisteredName (), resultSSLInfo.fSubjectCommonName) and
                    not equalsComparer (*fURL_.GetAuthority ()->GetHost ()->AsRegisteredName (), "www."sv + resultSSLInfo.fSubjectCommonName)) {
                    resultSSLInfo.fValidationStatus = Response::SSLResultInfo::ValidationStatus::eHostnameMismatch;
                }

                serverEndpointSSLInfo = resultSSLInfo;
            }

            // copy/fill in result.fHeaders....
            {
                wstring rr = Extract_WinHttpHeader_ (hRequest, WINHTTP_QUERY_RAW_HEADERS_CRLF, WINHTTP_HEADER_NAME_BY_INDEX, WINHTTP_NO_HEADER_INDEX);
                // now break into lines
                for (size_t i = 0; i < rr.length ();) {
                    size_t endOfRegion = rr.find_first_of (L"\r\n", i);
                    if (endOfRegion == wstring::npos) {
                        endOfRegion = rr.length ();
                    }
                    wstring thisLine = rr.substr (i, endOfRegion - i);
                    // now parse thisLine
                    if (thisLine.length () > 5) { // apx min useful length - not real magic here - just optimization - avoid blank lines (cuz of how we parse crlf)
                        // stuff  before the colon is the key, and stuff after the colon (both trimmed) is the value
                        size_t colonI = thisLine.find (':');
                        if (colonI != wstring::npos) {
                            wstring key = Characters::CString::Trim (thisLine.substr (0, colonI));
                            wstring val = Characters::CString::Trim (thisLine.substr (colonI + 1));
                            if (not key.empty ()) {
                                headers.Add (key, val);
                            }
                        }
                    }
                    i = endOfRegion + 1;
                }
            }

            Response result{data, status, headers, serverEndpointSSLInfo};
            if (fOptions_.fCache != nullptr) {
                fOptions_.fCache->OnAfterFetch (cacheContext, &result);
            }

            return result;
        }

    private:
        nonvirtual void SetAuthorityRelativeURL_ (const URI& url)
        {
            URI newURL = url; // almost but not quite the same as fURL_.Combine (url)
            newURL.SetScheme (fURL_.GetScheme ());
            newURL.SetAuthority (fURL_.GetAuthority ());
            if (fURL_ != url) {
                fConnectionHandle_ = nullptr;
                fURL_              = newURL;
            }
        }

    private:
        nonvirtual void AssureHasSessionHandle_ (const String& userAgent)
        {
            if (fSessionHandle_UserAgent_ != userAgent) {
                fConnectionHandle_ = nullptr;
                fSessionHandle_    = nullptr;
            }
            if (fSessionHandle_ == nullptr) {
                // asynchronous, so a thread abort can end a request waiting on its server (@see AsyncRequest_)
                fSessionHandle_ =
                    Memory::MakeSharedPtr<AutoWinHINTERNET_> (::WinHttpOpen (userAgent.As<wstring> ().c_str (), WINHTTP_ACCESS_TYPE_NO_PROXY,
                                                                             WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, WINHTTP_FLAG_ASYNC));
                fSessionHandle_UserAgent_ = userAgent;
                if (fOptions_.fMaxAutomaticRedirects == 0) {
                    DWORD dwOptions = WINHTTP_OPTION_REDIRECT_POLICY_NEVER;
                    Verify (::WinHttpSetOption (*fSessionHandle_, WINHTTP_OPTION_REDIRECT_POLICY, &dwOptions, sizeof (dwOptions)));
                }
                else {
                    DWORD dwOptions = WINHTTP_OPTION_REDIRECT_POLICY_DISALLOW_HTTPS_TO_HTTP; // sb WINHTTP_OPTION_REDIRECT_POLICY_ALWAYS?
                    Verify (::WinHttpSetOption (*fSessionHandle_, WINHTTP_OPTION_REDIRECT_POLICY, &dwOptions, sizeof (dwOptions)));
                    // According to https://msdn.microsoft.com/en-us/library/windows/desktop/aa384066%28v=vs.85%29.aspx?f=255&MSPPError=-2147217396,
                    // WINHTTP_OPTION_MAX_HTTP_AUTOMATIC_REDIRECTS is obsolete
                }
            }
        }
        nonvirtual void AssureHasConnectionHandle_ ()
        {
            RequireNotNull (fSessionHandle_);
            if (fConnectionHandle_ == nullptr) {
                if (not fURL_.GetAuthority () or not fURL_.GetAuthority ()->GetHost ()) {
                    static const Execution::Exception<runtime_error> kException_{"Cannot connect without a host"sv};
                    Execution::Throw (kException_);
                }
                // NOT SURE - for IPv6 address - if we want to pass encoded value here?
                fConnectionHandle_ = Memory::MakeSharedPtr<AutoWinHINTERNET_> (::WinHttpConnect (
                    *fSessionHandle_, fURL_.GetAuthority ()->GetHost ()->As<String> (URI::StringPCTEncodedFlag::ePCTEncoded).As<wstring> ().c_str (),
                    fURL_.GetPortValue (), 0));
            }
        }

    private:
        static wstring Extract_WinHttpHeader_ (HINTERNET hRequest, DWORD dwInfoLevel, LPCWSTR pwszName, LPDWORD lpdwIndex)
        {
            DWORD size = 0;
            (void)::WinHttpQueryHeaders (hRequest, dwInfoLevel, pwszName, WINHTTP_NO_OUTPUT_BUFFER, &size, lpdwIndex);
            DWORD error = GetLastError ();
            if (error == ERROR_INSUFFICIENT_BUFFER) {
                StackBuffer<wchar_t> buf{Memory::eUninitialized, size + 1};
                (void)::memset (buf.data (), 0, buf.GetSize ());
                ThrowIfZeroGetLastError (::WinHttpQueryHeaders (hRequest, dwInfoLevel, pwszName, buf.data (), &size, lpdwIndex));
                return buf.begin ();
            }
            else {
                Execution::ThrowSystemErrNo (error);
                return wstring{};
            }
        }

    private:
        Connection::Options           fOptions_;
        Time::DurationSeconds         fTimeout_{Time::kInfinity};
        URI                           fURL_;
        shared_ptr<AutoWinHINTERNET_> fSessionHandle_;
        String                        fSessionHandle_UserAgent_;
        shared_ptr<AutoWinHINTERNET_> fConnectionHandle_;
    };

}

/*
 ********************************************************************************
 ********************** Transfer::WinHTTP::Connection ***************************
 ********************************************************************************
 */

Connection::Ptr Transfer::WinHTTP::Connection::New (const Options& options)
{
    return Connection::Ptr{Memory::MakeSharedPtr<Rep_> (options)};
}
#endif
