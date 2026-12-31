/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#include "Stroika/Foundation/StroikaPreComp.h"

#if qStroika_HasComponent_libcurl
#include <curl/curl.h>
#endif
#if qStroika_HasComponent_libcurl and qStroika_HasComponent_OpenSSL
#include <openssl/bio.h>
#include <openssl/evp.h>
#include <openssl/ssl.h>
#include <openssl/x509.h>
#include <openssl/x509_vfy.h>
#endif
#if qStroika_HasComponent_libcurl and qStroika_HasComponent_OpenSSL and qStroika_Platform_MacOS
#include <CoreFoundation/CoreFoundation.h>
#include <Security/Security.h>
#endif

#include "Stroika/Foundation/Characters/Format.h"
#include "Stroika/Foundation/Common/TemplateUtilities.h"
#include "Stroika/Foundation/Debug/Trace.h"
#include "Stroika/Foundation/Execution/Finally.h"
#if qStroika_Platform_POSIX
#include "Stroika/Foundation/Execution/Platform/POSIX/SignalBlock.h"
#endif
#include "Stroika/Foundation/Execution/Throw.h"
#include "Stroika/Foundation/IO/Network/HTTP/Headers.h"
#include "Stroika/Foundation/IO/Network/HTTP/Methods.h"
#include "Stroika/Foundation/Memory/BlockAllocated.h"

#include "Connection_libcurl.h"

using namespace Stroika::Foundation;
using namespace Stroika::Foundation::Characters;
using namespace Stroika::Foundation::Execution;
using namespace Stroika::Foundation::IO;
using namespace Stroika::Foundation::IO::Network;
using namespace Stroika::Foundation::IO::Network::HTTP;
using namespace Stroika::Foundation::Time;

using Stroika::Foundation::IO::Network::Transfer::Request;
using Stroika::Foundation::IO::Network::Transfer::Response;
using Stroika::Foundation::IO::Network::Transfer::Connection::IRep;
using Stroika::Foundation::IO::Network::Transfer::Connection::Options;

// Set to 1 to turn on aggressive noisy DbgTrace in this module
#define USE_NOISY_TRACE_IN_THIS_MODULE_ 0

// Uncomment this line to enable libcurl to print diagnostics to stderr
//#define       USE_LIBCURL_VERBOSE_    1

CompileTimeFlagChecker_SOURCE (Stroika::Foundation::IO::Network::Transfer, qStroika_HasComponent_libcurl, qStroika_HasComponent_libcurl);

#if qStroika_HasComponent_libcurl
using namespace Stroika::Foundation::IO::Network::Transfer::LibCurl;

namespace {
    void AssureLibCurlInitialized_ ()
    {
        static once_flag sOnceFlag_;
        call_once (sOnceFlag_, [] () {
            atexit ([] () { ::curl_global_cleanup (); });
            /*
             *  @todo review CURL_GLOBAL_SSL
             *
             *   @see http://curl.haxx.se/libcurl/c/curl_global_init.html
             *  not 100% sure what flags to send
             *  CURL_GLOBAL_SSL needed for now, but could interfere with other openssl uses
             */
            Verify (::curl_global_init (CURL_GLOBAL_SSL | CURL_GLOBAL_ACK_EINTR) == 0);
        });
    }

    /*
     *  libcurl's functions that write to a connection, which its peer may have closed: these raise no SIGPIPE, whose default action
     *  would end the program. libcurl keeps most of its writes from raising one, but not all (@see its CURLOPT_NOSIGNAL). For the
     *  rest it would ignore SIGPIPE while it runs - in the whole process, which is not safe with several threads, so Rep_ sets
     *  CURLOPT_NOSIGNAL, which turns that off. This suppresses it in just this thread.
     */
    CURLcode EasyPerform_ (CURL* curlHandle)
    {
#if qStroika_Platform_POSIX
        Execution::Platform::POSIX::ScopedSuppressCurrentThreadSIGPIPE noSIGPIPE;
#endif
        return ::curl_easy_perform (curlHandle);
    }
    void EasyCleanup_ (CURL* curlHandle)
    {
#if qStroika_Platform_POSIX
        Execution::Platform::POSIX::ScopedSuppressCurrentThreadSIGPIPE noSIGPIPE;
#endif
        ::curl_easy_cleanup (curlHandle); // it may tell the peer that the connection is closing (TLS's close_notify)
    }

#if qStroika_HasComponent_OpenSSL
    // one entry of a certificate's name - its common name, say - or empty
    String NameEntry_ (const X509_NAME* name, int nid)
    {
        int i = ::X509_NAME_get_index_by_NID (name, nid, -1);
        if (i < 0) {
            return String{};
        }
        unsigned char* utf8   = nullptr;
        int            length = ::ASN1_STRING_to_UTF8 (&utf8, ::X509_NAME_ENTRY_get_data (::X509_NAME_get_entry (name, i)));
        if (length < 0) {
            return String{};
        }
        [[maybe_unused]] auto&& cleanup = Execution::Finally ([utf8] () noexcept { ::OPENSSL_free (utf8); });
        return String::FromUTF8 (span{reinterpret_cast<const char*> (utf8), static_cast<size_t> (length)});
    }

    // a certificate's whole name, as RFC 2253 writes it ("CN=R11,O=Let's Encrypt,C=US"), but in UTF-8
    String NameText_ (const X509_NAME* name)
    {
        unique_ptr<BIO, decltype (&::BIO_free)> bio{::BIO_new (::BIO_s_mem ()), &::BIO_free};
        if (bio == nullptr or ::X509_NAME_print_ex (bio.get (), name, 0, XN_FLAG_RFC2253 & ~ASN1_STRFLGS_ESC_MSB) < 0) {
            return String{};
        }
        char* text   = nullptr;
        long  length = BIO_get_mem_data (bio.get (), &text);
        return String::FromUTF8 (span<const char>{text, static_cast<size_t> (length)});
    }

#if qStroika_Platform_MacOS
    // a Core Foundation reference, released as it goes out of scope
    struct CFRelease_ {
        void operator() (CFTypeRef r) const noexcept
        {
            ::CFRelease (r);
        }
    };
    template <typename REF>
    using CFOwned_ = unique_ptr<remove_pointer_t<REF>, CFRelease_>;

    // macOS's verdict on the certificate chain the server sent, for host: its trust settings - the Keychain's certificate
    // authorities, with any an administrator or user adds - as libcurl's own check ends with (built --with-apple-sectrust)
    Response::SSLResultInfo::ValidationStatus MacOSVerdict_ (SSL* ssl, const URI::Host& host)
    {
        using ValidationStatus = Response::SSLResultInfo::ValidationStatus;
        CFOwned_<CFMutableArrayRef> chain{::CFArrayCreateMutable (nullptr, 0, &kCFTypeArrayCallBacks)};
        STACK_OF (X509)* sentChain = ::SSL_get_peer_cert_chain (ssl); // the server's certificate first, then what it sent with it
        for (int i = 0; sentChain != nullptr and i < sk_X509_num (sentChain); ++i) {
            unsigned char* der       = nullptr;
            int            derLength = ::i2d_X509 (sk_X509_value (sentChain, i), &der);
            if (derLength > 0) {
                CFOwned_<CFDataRef> data{::CFDataCreate (nullptr, der, derLength)};
                ::OPENSSL_free (der);
                if (CFOwned_<SecCertificateRef> certificate{::SecCertificateCreateWithData (nullptr, data.get ())}) {
                    ::CFArrayAppendValue (chain.get (), certificate.get ());
                }
            }
        }
        String hostName = host.AsInternetAddress () ? host.AsInternetAddress ()->As<String> () : host.AsRegisteredName ().value_or (String{});
        CFOwned_<CFStringRef> cfHostName{::CFStringCreateWithCString (nullptr, hostName.AsUTF8<string> ().c_str (), kCFStringEncodingUTF8)};
        CFOwned_<SecPolicyRef> policy{::SecPolicyCreateSSL (true, cfHostName.get ())};
        SecTrustRef            trust = nullptr;
        if (::SecTrustCreateWithCertificates (chain.get (), policy.get (), &trust) != errSecSuccess) {
            return ValidationStatus::eSSLFailure;
        }
        CFOwned_<SecTrustRef> ownedTrust{trust};
        CFErrorRef            error = nullptr;
        if (::SecTrustEvaluateWithError (trust, &error)) {
            return ValidationStatus::eSSLOK;
        }
        CFOwned_<CFErrorRef> ownedError{error};
        switch (error == nullptr ? 0 : ::CFErrorGetCode (error)) {
            case errSecCertificateExpired:
                return ValidationStatus::eCertExpired;
            case errSecCertificateNotValidYet:
                return ValidationStatus::eCertNotYetValid;
            case errSecHostNameMismatch:
                return ValidationStatus::eHostnameMismatch;
            default:
                return ValidationStatus::eSSLFailure; // not from a trusted certificate authority, say
        }
    }
#endif
#endif
}

/*
 ********************************************************************************
 *********************** Transfer::LibCurl::error_category **********************
 ********************************************************************************
 */

const std::error_category& Transfer::LibCurl::error_category () noexcept
{
    class LibCurl_error_category_ : public error_category {
    public:
        virtual const char* name () const noexcept override
        {
            return "LibCurl error";
        }
        virtual error_condition default_error_condition ([[maybe_unused]] int ev) const noexcept override
        {
            switch (ev) {
                // the network itself, or the server at the other end
                case CURLE_OPERATION_TIMEDOUT:
                    return errc::timed_out;
                case CURLE_COULDNT_CONNECT:
                    return errc::connection_refused;
                case CURLE_COULDNT_RESOLVE_HOST:
                case CURLE_COULDNT_RESOLVE_PROXY:
                    return errc::no_such_device; // as DNS maps EAI_NONAME - there is no 'name not found' errc
                case CURLE_GOT_NOTHING:
                    return errc::connection_reset; // the server closed the connection without replying
                case CURLE_SEND_ERROR:
                case CURLE_RECV_ERROR:
                case CURLE_PARTIAL_FILE:
                case CURLE_WRITE_ERROR:
                case CURLE_READ_ERROR:
                    return errc::io_error;
                case CURLE_AGAIN:
                    return errc::resource_unavailable_try_again;
                case CURLE_WEIRD_SERVER_REPLY:
                    return errc::protocol_error;

                // SSL
                case CURLE_SSL_ENGINE_NOTFOUND:
                    return errc::protocol_not_supported; //?
                case CURLE_USE_SSL_FAILED:
                case CURLE_SSL_CONNECT_ERROR:
                case CURLE_PEER_FAILED_VERIFICATION:
                    return errc::protocol_error; //?

                // the request, or what it asked for
                case CURLE_UNSUPPORTED_PROTOCOL:
                    return errc::protocol_not_supported;
                case CURLE_NOT_BUILT_IN:
                    return errc::not_supported;
                case CURLE_URL_MALFORMAT:
                case CURLE_BAD_FUNCTION_ARGUMENT:
                    return errc::invalid_argument;
                case CURLE_AUTH_ERROR:
                case CURLE_LOGIN_DENIED:
                case CURLE_REMOTE_ACCESS_DENIED:
                    return errc::permission_denied;
                case CURLE_REMOTE_FILE_NOT_FOUND:
                    return errc::no_such_file_or_directory;
                case CURLE_FILESIZE_EXCEEDED:
                    return errc::file_too_large;
                case CURLE_ABORTED_BY_CALLBACK:
                    return errc::operation_canceled;

                case CURLE_OUT_OF_MEMORY:
                    return errc::not_enough_memory;
            }
            // @todo - not sure how todo this - except by defining new conditions
            //switch (ev) {
            //}
            return error_condition{errc::bad_message}; // no idea what to return here
        }
        virtual string message (int ccode) const override
        {
            return ::curl_easy_strerror (static_cast<CURLcode> (ccode));
        }
    };
    return Common::Immortalize<LibCurl_error_category_> ();
}

namespace {
    class Rep_ : public Transfer::LibCurl::Connection::IRep {
    private:
        Options fOptions_;

    public:
        Rep_ (const Options& options)
            : fOptions_{options}
        {
            AssureLibCurlInitialized_ ();
        }
        Rep_ (const Rep_&) = delete;
        virtual ~Rep_ ()
        {
            if (fCurlHandle_ != nullptr) {
                EasyCleanup_ (fCurlHandle_);
            }
            if (fSavedHeaders_ != nullptr) {
                ::curl_slist_free_all (fSavedHeaders_);
                fSavedHeaders_ = nullptr;
            }
#if qStroika_HasComponent_OpenSSL
            if (fTrustedCAs_ != nullptr) {
                ::X509_STORE_free (fTrustedCAs_);
            }
#endif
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
            fTimeout_ = timeout;
            if (fCurlHandle_ != nullptr) {
                ApplyTimeout_ ();
            }
        }
        virtual URI GetSchemeAndAuthority () const override
        {
            return fURL_.GetSchemeAndAuthority ();
        }
        virtual void SetSchemeAndAuthority (const URI& schemeAndAuthority) override
        {
            if constexpr (USE_NOISY_TRACE_IN_THIS_MODULE_) {
                DbgTrace ("Connection_LibCurl::Rep_::SetSchemeAndAuthority ('{}')"_f, schemeAndAuthority);
            }
            fURL_.SetScheme (schemeAndAuthority.GetScheme ());
            fURL_.SetAuthority (schemeAndAuthority.GetAuthority ());
            if (fCurlHandle_ != nullptr) {
                ThrowIfError (::curl_easy_setopt (fCurlHandle_, CURLOPT_URL, fURL_.As<string> ().c_str ()));
            }
        }
        virtual void Close () override
        {
            if (fCurlHandle_ != nullptr) {
                EasyCleanup_ (fCurlHandle_);
                fCurlHandle_ = nullptr;
            }
        }
        virtual Response Send (const Request& request) override
        {
#if USE_NOISY_TRACE_IN_THIS_MODULE_
            Debug::TraceContextBumper ctx{"Connection_LibCurl::Rep_::Send", L"method='{}'", request.fMethod};
#endif
            Request useRequest = request;

            SetAuthorityRelativeURL_ (useRequest.fAuthorityRelativeURL);

            IO::Network::Transfer::Cache::EvalContext cacheContext;
            if (fOptions_.fCache != nullptr) {
                if (auto r = fOptions_.fCache->OnBeforeFetch (&cacheContext, fURL_.GetSchemeAndAuthority (), &useRequest)) {
                    // shortcut - we already have a cached answer
                    return *r;
                }
            }

            MakeHandleIfNeeded_ ();
            fUploadData_       = useRequest.fData.As<vector<byte>> ();
            fUploadDataCursor_ = 0;
            fResponseData_.clear ();
            fResponseHeaders_.clear ();
            fCapturedCallbackException_ = nullptr;
            fServerCertificate_         = nullopt;
            fServerCertificateRefused_  = false;

            ThrowIfError (::curl_easy_setopt (fCurlHandle_, CURLOPT_USERAGENT, fOptions_.fUserAgent.AsUTF8 ().c_str ()));

            if (fOptions_.fSupportSessionCookies) {
                //@todo horrible kludge, but I couldnt find a better way. Will need to use soemthing else for windows, probably!
                ThrowIfError (::curl_easy_setopt (fCurlHandle_, CURLOPT_COOKIEFILE, "/dev/null"));
            }

            if (fOptions_.fAuthentication and
                fOptions_.fAuthentication->GetOptions () == Connection::Options::Authentication::Options::eProactivelySendAuthentication) {
                useRequest.fOverrideHeaders.authorization = fOptions_.fAuthentication->GetAuthToken (); // replacing the request's
            }
            // the request's header lines, in order: one name's lines must keep theirs (RFC 9110, 5.3)
            Sequence<KeyValuePair<String, String>> overrideHeaders = useRequest.fOverrideHeaders.As<> ();
            if (fOptions_.fAssumeLowestCommonDenominatorHTTPServer) {
                // silenced, unless the request sets them itself (LookupOne compares names as HTTP does, ignoring case)
                for (string_view name : {HeaderName::kExpect, HeaderName::kTransferEncoding}) {
                    if (not useRequest.fOverrideHeaders.LookupOne (name)) {
                        overrideHeaders.Append ({name, String{}});
                    }
                }
            }

            if (useRequest.fMethod == HTTP::Methods::kGet) {
                if (fDidCustomMethod_) {
                    ThrowIfError (::curl_easy_setopt (fCurlHandle_, CURLOPT_CUSTOMREQUEST, nullptr));
                    fDidCustomMethod_ = false;
                }
                ThrowIfError (::curl_easy_setopt (fCurlHandle_, CURLOPT_HTTPGET, 1));
            }
            else if (useRequest.fMethod == HTTP::Methods::kPost) {
                if (fDidCustomMethod_) {
                    ThrowIfError (::curl_easy_setopt (fCurlHandle_, CURLOPT_CUSTOMREQUEST, nullptr));
                    fDidCustomMethod_ = false;
                }
                ThrowIfError (::curl_easy_setopt (fCurlHandle_, CURLOPT_POST, 1));
                ThrowIfError (::curl_easy_setopt (fCurlHandle_, CURLOPT_POSTFIELDSIZE, fUploadData_.size ()));
            }
            else if (useRequest.fMethod == HTTP::Methods::kPut) {
                if (fDidCustomMethod_) {
                    ThrowIfError (::curl_easy_setopt (fCurlHandle_, CURLOPT_CUSTOMREQUEST, nullptr));
                    fDidCustomMethod_ = false;
                }
                // CURLOPT_UPLOAD 1 even with no body (then INFILESIZE 0 - nothing to read): 0 means 'not an upload', which leaves
                // the handle its default method, so the PUT went out as a GET
                ThrowIfError (::curl_easy_setopt (fCurlHandle_, CURLOPT_UPLOAD, 1));
                ThrowIfError (::curl_easy_setopt (fCurlHandle_, CURLOPT_INFILESIZE, fUploadData_.size ()));
            }
            else {
                // any other method - DELETE, or UPnP's NOTIFY, say - is sent as POST is, by its own name: with its body, if it has one
                ThrowIfError (::curl_easy_setopt (fCurlHandle_, CURLOPT_HTTPGET, 0));
                ThrowIfError (::curl_easy_setopt (fCurlHandle_, CURLOPT_POST, fUploadData_.empty () ? 0 : 1));
                if (not fUploadData_.empty ()) {
                    ThrowIfError (::curl_easy_setopt (fCurlHandle_, CURLOPT_POSTFIELDSIZE, fUploadData_.size ()));
                }
                ThrowIfError (::curl_easy_setopt (fCurlHandle_, CURLOPT_CUSTOMREQUEST, useRequest.fMethod.AsUTF8 ().c_str ()));
                fDidCustomMethod_ = true; // so the next GET, POST or PUT is sent by its own name, not this one
            }

            if (fOptions_.fAuthentication and
                fOptions_.fAuthentication->GetOptions () == Connection::Options::Authentication::Options::eRespondToWWWAuthenticate) {
                ThrowIfError (::curl_easy_setopt (fCurlHandle_, CURLOPT_HTTPAUTH, (long)CURLAUTH_ANY)); // tell libcurl we can use "any" auth, which lets the lib pick one, but it also costs one extra round-trip and possibly sending of all the PUT data twice!
                auto nameAndPassword = *fOptions_.fAuthentication->GetUsernameAndPassword (); // if eRespondToWWWAuthenticate we must have username/password (Options CTOR requirement)
                ThrowIfError (::curl_easy_setopt (fCurlHandle_, CURLOPT_USERNAME, nameAndPassword.first.AsUTF8 ().c_str ()));
                ThrowIfError (::curl_easy_setopt (fCurlHandle_, CURLOPT_PASSWORD, nameAndPassword.second.AsUTF8 ().c_str ()));
            }

            // grab initial headers and do POST/etc based on args in request...
            curl_slist* tmpH = nullptr;
            for (const auto& i : overrideHeaders) {
                tmpH = ::curl_slist_append (tmpH, (i.fKey + ": "sv + i.fValue).AsUTF8<string> ().c_str ());
            }
            AssertNotNull (fCurlHandle_);
            ThrowIfError (::curl_easy_setopt (fCurlHandle_, CURLOPT_HTTPHEADER, tmpH));
            if (fSavedHeaders_ != nullptr) {
                ::curl_slist_free_all (fSavedHeaders_);
                fSavedHeaders_ = nullptr;
            }
            fSavedHeaders_ = tmpH;

            // a callback that threw aborted the transfer itself, so its exception is the error - not whatever libcurl made of being aborted
            CURLcode performResult = EasyPerform_ (fCurlHandle_);
            ThrowIfCapturedCallbackException_ ();
            if (fServerCertificateRefused_) [[unlikely]] {
                // as libcurl reports a certificate it refuses itself
                error_code ec{CURLE_PEER_FAILED_VERIFICATION, Transfer::LibCurl::error_category ()};
                ThrowError (ec, "{}: refused by Connection::Options::fCheckServerCertificate"_f(String::FromNarrowSDKString (ec.message ())));
            }
            if (performResult != CURLE_OK and fErrorBuffer_[0] != '\0') [[unlikely]] {
                // curl's own account of what failed (OpenSSL's reason for a failed handshake, say) - the code's text is generic
                error_code ec{performResult, Transfer::LibCurl::error_category ()};
                ThrowError (ec, "{}: {}"_f(String::FromNarrowSDKString (ec.message ()), String::FromNarrowSDKString (fErrorBuffer_)));
            }
            ThrowIfError (performResult);

            long resultCode = 0;
            ThrowIfError (::curl_easy_getinfo (fCurlHandle_, CURLINFO_RESPONSE_CODE, &resultCode));
            Response result{fResponseData_, static_cast<HTTP::Status> (resultCode), fResponseHeaders_,
                            fOptions_.fReturnSSLInfo ? fServerCertificate_ : nullopt};
            if (fOptions_.fCache != nullptr) {
                fOptions_.fCache->OnAfterFetch (cacheContext, &result);
            }
            if constexpr (USE_NOISY_TRACE_IN_THIS_MODULE_) {
                DbgTrace ("returning status = {}, dataLen = {}"_f, result.GetStatus (), result.GetData ().size ());
            }
            return result;
        }

    private:
        nonvirtual void SetAuthorityRelativeURL_ (const URI& url)
        {
            if constexpr (USE_NOISY_TRACE_IN_THIS_MODULE_) {
                DbgTrace ("Connection_LibCurl::Rep_::SetAuthorityRelativeURL_ ({})"_f, url);
            }
            URI newURL = url; // almost but not quite the same as fURL_.Combine (url)
            newURL.SetScheme (fURL_.GetScheme ());
            newURL.SetAuthority (fURL_.GetAuthority ());
            if (fCurlHandle_ != nullptr) {
                ThrowIfError (::curl_easy_setopt (fCurlHandle_, CURLOPT_URL, newURL.As<string> ().c_str ()));
            }
            fURL_ = newURL;
        }

    private:
        // fTimeout_ bounds the whole transfer, and its connect within it (kInfinity: libcurl's defaults - no limit, and 300 s to
        // connect)
        nonvirtual void ApplyTimeout_ ()
        {
            AssertNotNull (fCurlHandle_);
            // 0 is no limit, so a finite timeout is never 0
            long ms = fTimeout_ == Time::kInfinity ? 0L : static_cast<long> (min<double> (fTimeout_.count () * 1000 + 1, numeric_limits<int>::max ()));
            ThrowIfError (::curl_easy_setopt (fCurlHandle_, CURLOPT_TIMEOUT_MS, ms));
            ThrowIfError (::curl_easy_setopt (fCurlHandle_, CURLOPT_CONNECTTIMEOUT_MS, ms));
        }
        nonvirtual void MakeHandleIfNeeded_ ()
        {
            if (fCurlHandle_ == nullptr) {
                ThrowIfNull (fCurlHandle_ = ::curl_easy_init ());

                /*
                 * Now setup COMMON options we ALWAYS set.
                 */
                ThrowIfError (::curl_easy_setopt (fCurlHandle_, CURLOPT_ERRORBUFFER, fErrorBuffer_)); // curl empties it before each transfer
                ThrowIfError (::curl_easy_setopt (fCurlHandle_, CURLOPT_URL, fURL_.As<string> ().c_str ()));
                ApplyTimeout_ ();

#if USE_LIBCURL_VERBOSE_
                ThrowIfError (::curl_easy_setopt (fCurlHandle_, CURLOPT_VERBOSE, 1));
#endif

                // libcurl leaves signals and their actions alone, as they belong to the whole process (for SIGPIPE, @see EasyPerform_)
                ThrowIfError (::curl_easy_setopt (fCurlHandle_, CURLOPT_NOSIGNAL, 1));

                if (fOptions_.fMaxAutomaticRedirects == 0) {
                    ThrowIfError (::curl_easy_setopt (fCurlHandle_, CURLOPT_FOLLOWLOCATION, 0L));
                }
                else {
                    ThrowIfError (::curl_easy_setopt (fCurlHandle_, CURLOPT_FOLLOWLOCATION, 1L));
                    ThrowIfError (::curl_easy_setopt (fCurlHandle_, CURLOPT_MAXREDIRS, fOptions_.fMaxAutomaticRedirects));
                    // violate dejure standard but follow defacto standard and only senisble behavior
                    // https://curl.haxx.se/libcurl/c/CURLOPT_POSTREDIR.html
                    ThrowIfError (::curl_easy_setopt (fCurlHandle_, CURLOPT_POSTREDIR, CURL_REDIR_POST_301)); // could have used CURL_REDIR_POST_ALL?
                }

                ThrowIfError (::curl_easy_setopt (fCurlHandle_, CURLOPT_READFUNCTION, &s_RequestPayloadReadHandler_));
                ThrowIfError (::curl_easy_setopt (fCurlHandle_, CURLOPT_READDATA, this));
                ThrowIfError (::curl_easy_setopt (fCurlHandle_, CURLOPT_WRITEFUNCTION, &s_ResponseWriteHandler_));
                ThrowIfError (::curl_easy_setopt (fCurlHandle_, CURLOPT_WRITEDATA, this));
                ThrowIfError (::curl_easy_setopt (fCurlHandle_, CURLOPT_HEADERFUNCTION, &s_ResponseHeaderWriteHandler_));
                ThrowIfError (::curl_easy_setopt (fCurlHandle_, CURLOPT_WRITEHEADER, this));
                ThrowIfError (::curl_easy_setopt (fCurlHandle_, CURLOPT_XFERINFOFUNCTION, &s_TransferInfoHandler_));
                ThrowIfError (::curl_easy_setopt (fCurlHandle_, CURLOPT_XFERINFODATA, this));
                ThrowIfError (::curl_easy_setopt (fCurlHandle_, CURLOPT_NOPROGRESS, 0L)); // else libcurl calls no XFERINFOFUNCTION

                // the server's certificate (HTTPS): libcurl checks it itself, or not at all - and PreRequestHandler_ looks at it,
                // for a function to decide (fCheckServerCertificate) or to report it (fReturnSSLInfo)
                const auto* check         = get_if<0> (&fOptions_.fCheckServerCertificate); // true or false; nullptr: a function decides
                bool        libcurlChecks = check != nullptr and *check;
                (void)::curl_easy_setopt (fCurlHandle_, CURLOPT_SSL_VERIFYPEER, libcurlChecks ? 1L : 0L); // ignore error if compiled without ssl
                (void)::curl_easy_setopt (fCurlHandle_, CURLOPT_SSL_VERIFYHOST, libcurlChecks ? 2L : 0L);
                if (check == nullptr or fOptions_.fReturnSSLInfo) {
                    ThrowIfError (::curl_easy_setopt (fCurlHandle_, CURLOPT_PREREQFUNCTION, &s_PreRequestHandler_));
                    ThrowIfError (::curl_easy_setopt (fCurlHandle_, CURLOPT_PREREQDATA, this));
                }

                if (fOptions_.fTCPKeepAlives) {
                    ThrowIfError (::curl_easy_setopt (fCurlHandle_, CURLOPT_TCP_KEEPALIVE, fOptions_.fTCPKeepAlives->fEnabled));
#if qStroika_Platform_Linux
                    if (fOptions_.fTCPKeepAlives->fTimeIdleBeforeSendingKeepalives) {
                        ThrowIfError (::curl_easy_setopt (fCurlHandle_, CURLOPT_TCP_KEEPIDLE, *fOptions_.fTCPKeepAlives->fTimeIdleBeforeSendingKeepalives));
                    }
                    if (fOptions_.fTCPKeepAlives->fTimeBetweenIndividualKeepaliveProbes) {
                        ThrowIfError (::curl_easy_setopt (fCurlHandle_, CURLOPT_TCP_KEEPINTVL,
                                                          *fOptions_.fTCPKeepAlives->fTimeBetweenIndividualKeepaliveProbes));
                    }
#endif
                }
            }
        }

    private:
        /**
         *  Call one of the handlers below from a libcurl callback. They can throw - ResponseHeaderWriteHandler_ does, on a
         *  header that is not valid UTF-8 - and the exception must not escape into libcurl, whose frames lie between here
         *  and curl_easy_perform. libcurl is C, so its functions are nounwind, and with -flto the unwind tables for them go
         *  away: the unwinder then finds no handler at all and terminates. So catch it here, tell libcurl to give up on the
         *  transfer, and rethrow once its frames are gone.
         *
         *  abortResult is what tells libcurl to abort the transfer: from a write callback, fewer bytes than it was handed; from
         *  the transfer-info callback, anything but 0.
         */
        template <typename CALL_HANDLER>
        static size_t Invoke_ (void* userP, size_t abortResult, CALL_HANDLER&& callHandler) noexcept
        {
            Rep_* rep = reinterpret_cast<Rep_*> (userP);
            if (rep->fCapturedCallbackException_ == nullptr) [[likely]] {
                try {
                    return callHandler (*rep);
                }
                catch (...) {
                    rep->fCapturedCallbackException_ = current_exception ();
                }
            }
            return abortResult;
        }
        nonvirtual void ThrowIfCapturedCallbackException_ ()
        {
            if (fCapturedCallbackException_ != nullptr) [[unlikely]] {
                rethrow_exception (fCapturedCallbackException_);
            }
        }

        static size_t s_RequestPayloadReadHandler_ (char* buffer, size_t size, size_t nitems, void* userP)
        {
            return Invoke_ (userP, CURL_READFUNC_ABORT,
                            [&] (Rep_& rep) { return rep.RequestPayloadReadHandler_ (reinterpret_cast<byte*> (buffer), size * nitems); });
        }

        nonvirtual size_t RequestPayloadReadHandler_ (byte* buffer, size_t bufSize)
        {
#if USE_NOISY_TRACE_IN_THIS_MODULE_
            Debug::TraceContextBumper ctx{"Connection_LibCurl::Rep_::RequestPayloadReadHandler_"};
#endif
            size_t bytes2Copy = fUploadData_.size () - fUploadDataCursor_;
            bytes2Copy        = min (bytes2Copy, bufSize);
            ::memcpy (buffer, Traversal::Iterator2Pointer (begin (fUploadData_)) + fUploadDataCursor_, bytes2Copy);
            fUploadDataCursor_ += bytes2Copy;
            if constexpr (USE_NOISY_TRACE_IN_THIS_MODULE_) {
                DbgTrace ("bufSize = {}, bytes2Copy={}"_f, bufSize, bytes2Copy);
            }
            return bytes2Copy;
        }

    private:
        static size_t s_ResponseWriteHandler_ (char* ptr, size_t size, size_t nmemb, void* userP)
        {
#if qStroika_FeatureSupported_Valgrind
            VALGRIND_MAKE_MEM_DEFINED (ptr, size * nmemb); // Handle OpenSSL if not built with purify
#endif
            return Invoke_ (userP, 0,
                            [&] (Rep_& rep) { return rep.ResponseWriteHandler_ (reinterpret_cast<const byte*> (ptr), size * nmemb); });
        }

        nonvirtual size_t ResponseWriteHandler_ (const byte* ptr, size_t nBytes)
        {
            fResponseData_.insert (fResponseData_.end (), ptr, ptr + nBytes);
            return nBytes;
        }

    private:
        static size_t s_ResponseHeaderWriteHandler_ (char* ptr, size_t size, size_t nmemb, void* userP)
        {
#if qStroika_FeatureSupported_Valgrind
            VALGRIND_MAKE_MEM_DEFINED (ptr, size * nmemb); // Handle OpenSSL if not built with purify
#endif
            return Invoke_ (userP, 0,
                            [&] (Rep_& rep) { return rep.ResponseHeaderWriteHandler_ (reinterpret_cast<const byte*> (ptr), size * nmemb); });
        }

        nonvirtual size_t ResponseHeaderWriteHandler_ (const byte* ptr, size_t nBytes)
        {
            String from = String::FromUTF8 (span{reinterpret_cast<const char*> (ptr), nBytes});
            String to;
            size_t i = from.find (':');
            if (i != string::npos) {
                to   = from.SubString (i + 1);
                from = from.SubString (0, i);
            }
            from = from.Trim ();
            to   = to.Trim ();
            fResponseHeaders_.Add (from, to);
            return nBytes;
        }

    private:
        // libcurl calls it all through a transfer, about once a second even while waiting - so an abort is noticed here, not
        // only when the transfer ends or times out
        static int s_TransferInfoHandler_ (void* userP, [[maybe_unused]] curl_off_t dlTotal, [[maybe_unused]] curl_off_t dlNow,
                                           [[maybe_unused]] curl_off_t ulTotal, [[maybe_unused]] curl_off_t ulNow)
        {
            return static_cast<int> (Invoke_ (userP, 1, [] ([[maybe_unused]] Rep_& rep) -> size_t {
                Execution::Thread::CheckForInterruption ();
                return 0;
            }));
        }

    private:
        // libcurl calls it once a connection is made - its TLS handshake done - and before a request is sent on it: so a server
        // whose certificate is refused here is sent nothing. Called again for each connection a redirect makes.
        static int s_PreRequestHandler_ (void* userP, [[maybe_unused]] char* connPrimaryIP, [[maybe_unused]] char* connLocalIP,
                                         [[maybe_unused]] int connPrimaryPort, [[maybe_unused]] int connLocalPort)
        {
            return static_cast<int> (Invoke_ (userP, CURL_PREREQFUNC_ABORT, [] (Rep_& rep) -> size_t { return rep.PreRequestHandler_ (); }));
        }

        nonvirtual size_t PreRequestHandler_ ()
        {
            const char* scheme = nullptr;
            ThrowIfError (::curl_easy_getinfo (fCurlHandle_, CURLINFO_SCHEME, &scheme));
            if (scheme == nullptr or not String::EqualsComparer{eCaseInsensitive}(String::FromUTF8 (scheme), "https"sv)) {
                return CURL_PREREQFUNC_OK; // no TLS, so no certificate
            }
            optional<Response::SSLResultInfo> serverCertificate;
#if qStroika_HasComponent_OpenSSL
            const curl_tlssessioninfo* tls = nullptr;
            ThrowIfError (::curl_easy_getinfo (fCurlHandle_, CURLINFO_TLS_SSL_PTR, &tls));
            if (tls != nullptr and tls->backend == CURLSSLBACKEND_OPENSSL and tls->internals != nullptr) {
                serverCertificate = ServerCertificateInfo_ (static_cast<SSL*> (tls->internals));
            }
#endif
            if (const auto* accept = get_if<1> (&fOptions_.fCheckServerCertificate)) {
                // libcurl checks nothing here: the function decides - so with no certificate to give it, the request fails
                if (not serverCertificate) {
                    static const Execution::Exception<runtime_error> kException_{
                        "Cannot look at the server's certificate, for fCheckServerCertificate: libcurl's TLS is not OpenSSL"sv};
                    Execution::Throw (kException_);
                }
                if (not(*accept) (*serverCertificate)) {
                    fServerCertificateRefused_ = true;
                    return CURL_PREREQFUNC_ABORT;
                }
            }
            fServerCertificate_ = serverCertificate;
            return CURL_PREREQFUNC_OK;
        }

#if qStroika_HasComponent_OpenSSL
        // what the certificate the server sent shows, and the operating system's verdict on it, for the host the request went to:
        // on macOS its trust settings (the Keychain), as libcurl's own check ends with; else OpenSSL's, with libcurl's CA bundle
        nonvirtual Response::SSLResultInfo ServerCertificateInfo_ (SSL* ssl)
        {
            X509* certificate = ::SSL_get1_peer_certificate (ssl); // one more reference, which the Finally drops
            if (certificate == nullptr) {
                static const Execution::Exception<runtime_error> kException_{"The server sent no certificate"sv};
                Execution::Throw (kException_);
            }
            [[maybe_unused]] auto&& cleanup = Execution::Finally ([certificate] () noexcept { ::X509_free (certificate); });

            Response::SSLResultInfo result;
            result.fSubjectCommonName  = NameEntry_ (::X509_get_subject_name (certificate), NID_commonName);
            result.fSubjectCompanyName = NameEntry_ (::X509_get_subject_name (certificate), NID_organizationName);
            result.fIssuer             = NameText_ (::X509_get_issuer_name (certificate));
            unsigned char digest[EVP_MAX_MD_SIZE];
            unsigned int  digestLength = 0;
            if (::X509_digest (certificate, ::EVP_sha256 (), digest, &digestLength) == 1) {
                result.fSHA256Fingerprint = Memory::BLOB{as_bytes (span{digest, digestLength})};
            }
#if qStroika_Platform_MacOS
            result.fValidationStatus = MacOSVerdict_ (ssl, RequestHost_ ());
#else
            result.fValidationStatus = OpenSSLVerdict_ (ssl, certificate, RequestHost_ ());
#endif
            return result;
        }

        // the host the request went to - a redirect's, after one
        nonvirtual URI::Host RequestHost_ () const
        {
            char* effectiveURL = nullptr;
            ThrowIfError (::curl_easy_getinfo (fCurlHandle_, CURLINFO_EFFECTIVE_URL, &effectiveURL));
            optional<URI::Authority> authority = URI::Parse (String::FromUTF8 (effectiveURL)).GetAuthority ();
            if (optional<URI::Host> host = authority ? authority->GetHost () : nullopt) {
                return *host;
            }
            static const Execution::Exception<runtime_error> kException_{"Cannot check the server's certificate without its host"sv};
            Execution::Throw (kException_);
        }

        // OpenSSL's verdict on certificate (with the chain the server sent), for host: checked against the CA bundle libcurl trusts
        // (TrustedCAs_)
        nonvirtual Response::SSLResultInfo::ValidationStatus OpenSSLVerdict_ (SSL* ssl, X509* certificate, const URI::Host& host)
        {
            using ValidationStatus = Response::SSLResultInfo::ValidationStatus;
            unique_ptr<X509_STORE_CTX, decltype (&::X509_STORE_CTX_free)> context{::X509_STORE_CTX_new (), &::X509_STORE_CTX_free};
            if (context == nullptr or ::X509_STORE_CTX_init (context.get (), TrustedCAs_ (), certificate, ::SSL_get_peer_cert_chain (ssl)) != 1) {
                Execution::Throw (bad_alloc{});
            }
            (void)::X509_STORE_CTX_set_default (context.get (), "ssl_server");
            X509_VERIFY_PARAM* param = ::X509_STORE_CTX_get0_param (context.get ());
            if (optional<InternetAddress> address = host.AsInternetAddress ()) {
                (void)::X509_VERIFY_PARAM_set1_ip_asc (param, address->As<String> ().AsUTF8<string> ().c_str ());
            }
            else if (optional<String> name = host.AsRegisteredName ()) {
                (void)::X509_VERIFY_PARAM_set1_host (param, name->AsUTF8<string> ().c_str (), 0);
            }
            if (::X509_verify_cert (context.get ()) == 1) {
                return ValidationStatus::eSSLOK;
            }
            switch (::X509_STORE_CTX_get_error (context.get ())) {
                case X509_V_ERR_CERT_HAS_EXPIRED:
                    return ValidationStatus::eCertExpired;
                case X509_V_ERR_CERT_NOT_YET_VALID:
                    return ValidationStatus::eCertNotYetValid;
                case X509_V_ERR_HOSTNAME_MISMATCH:
                case X509_V_ERR_IP_ADDRESS_MISMATCH:
                    return ValidationStatus::eHostnameMismatch;
                default:
                    return ValidationStatus::eSSLFailure; // not from a trusted certificate authority, say
            }
        }

        // the certificate authorities libcurl trusts: the CA bundle it was built to read - read once, as first needed
        nonvirtual X509_STORE* TrustedCAs_ ()
        {
            if (fTrustedCAs_ == nullptr) {
                X509_STORE* store = ::X509_STORE_new ();
                if (store == nullptr) {
                    Execution::Throw (bad_alloc{});
                }
                char* caFile = nullptr;
                char* caPath = nullptr;
#if LIBCURL_VERSION_NUM >= 0x075400 // CURLINFO_CAINFO and CURLINFO_CAPATH are libcurl 7.84's
                (void)::curl_easy_getinfo (fCurlHandle_, CURLINFO_CAINFO, &caFile);
                (void)::curl_easy_getinfo (fCurlHandle_, CURLINFO_CAPATH, &caPath);
#endif
                if (caFile == nullptr and caPath == nullptr) {
                    (void)::X509_STORE_set_default_paths (store); // as libcurl does then
                }
                else {
                    (void)::X509_STORE_load_locations (store, caFile, caPath); // none read: none trusted, as for libcurl
                }
                fTrustedCAs_ = store;
            }
            return fTrustedCAs_;
        }
#endif

    private:
        Time::DurationSeconds   fTimeout_{Time::kInfinity};
        void*                   fCurlHandle_{nullptr};
        char                    fErrorBuffer_[CURL_ERROR_SIZE]{};
        URI                     fURL_;
        bool                    fDidCustomMethod_{false};
        vector<byte>            fUploadData_;
        size_t                  fUploadDataCursor_{};
        vector<byte>            fResponseData_;
        Mapping<String, String> fResponseHeaders_;
        curl_slist*             fSavedHeaders_{nullptr};
        // a callback's exception, as thrown - so rethrown whole: a throw of *pointer-to-base would slice it
        exception_ptr fCapturedCallbackException_;
        // the server's certificate in this transfer, as PreRequestHandler_ saw it, and whether fCheckServerCertificate refused it
        optional<Response::SSLResultInfo> fServerCertificate_;
        bool                              fServerCertificateRefused_{false};
#if qStroika_HasComponent_OpenSSL
        X509_STORE* fTrustedCAs_{nullptr};
#endif
    };
}

/*
 ********************************************************************************
 ****************** Transfer::LibCurl::Connection::New **************************
 ********************************************************************************
 */

Connection::Ptr Transfer::LibCurl::Connection::New (const Options& options)
{
    return Connection::Ptr{Memory::MakeSharedPtr<Rep_> (options)};
}
#endif
