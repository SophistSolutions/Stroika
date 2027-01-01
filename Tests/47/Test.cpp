/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
//  TEST    Foundation::IO::Network::Transfer
#include "Stroika/Foundation/StroikaPreComp.h"

#include <algorithm>
#include <cctype>
#include <iostream>
#include <random>

#if qStroika_HasComponent_libcurl
// for error codes
#include <curl/curl.h>
#endif
#if qStroika_HasComponent_WinHTTP
// for error codes
#include <Windows.h>
#include <winhttp.h>
#endif

#include "Stroika/Foundation/Characters/ToString.h"
#include "Stroika/Foundation/Containers/Sequence.h"
#include "Stroika/Foundation/Cryptography/Encoding/Algorithm/Base64.h"
#include "Stroika/Foundation/DataExchange/InternetMediaTypeRegistry.h"
#include "Stroika/Foundation/DataExchange/Variant/JSON/Reader.h"
#include "Stroika/Foundation/Debug/Trace.h"
#include "Stroika/Foundation/Debug/Valgrind.h"
#include "Stroika/Foundation/Debug/Visualizations.h"
#include "Stroika/Foundation/Execution/Activity.h"
#include "Stroika/Foundation/Execution/Finally.h"
#include "Stroika/Foundation/Execution/OperationNotSupportedException.h"
#include "Stroika/Foundation/Execution/RequiredComponentMissingException.h"
#include "Stroika/Foundation/Execution/Sleep.h"
#include "Stroika/Foundation/Execution/Thread.h"
#include "Stroika/Foundation/Execution/WaitForIOReady.h"
#include "Stroika/Foundation/IO/Network/ConnectionOrientedMasterSocket.h"
#include "Stroika/Foundation/IO/Network/ConnectionOrientedStreamSocket.h"
#include "Stroika/Foundation/IO/Network/HTTP/Headers.h"
#include "Stroika/Foundation/IO/Network/HTTP/Methods.h"
#include "Stroika/Foundation/IO/Network/InternetAddress.h"
#include "Stroika/Foundation/IO/Network/SocketAddress.h"
#include "Stroika/Foundation/IO/Network/Transfer/Cache.h"
#if qStroika_HasComponent_libcurl
#include "Stroika/Foundation/IO/Network/Transfer/Connection_libcurl.h"
#endif
#if qStroika_HasComponent_WinHTTP
#include "Stroika/Foundation/IO/Network/Transfer/Connection_WinHTTP.h"
#endif
#include "Stroika/Foundation/IO/Network/Transfer/ConnectionPool.h"
#include "Stroika/Foundation/Time/Duration.h"

#include "Stroika/Frameworks/Test/TestHarness.h"

using std::byte;

using namespace Stroika::Foundation;
using namespace Stroika::Foundation::Characters::Literals;
using namespace Stroika::Foundation::DataExchange;
using namespace Stroika::Foundation::Execution;
using namespace Stroika::Foundation::IO;
using namespace Stroika::Foundation::IO::Network;
using namespace Stroika::Foundation::IO::Network::Transfer;

using namespace Stroika::Frameworks;

#if qStroika_HasComponent_googletest
namespace {
    const Connection::Options kDefaultTestOptions_ = [] () {
        Connection::Options o;
        o.fMaxAutomaticRedirects = 2;
        return o;
    }();

    /*
     *  Can the default connection - libcurl's, where Stroika has libcurl - fetch https? Not where libcurl was built without TLS
     *  (configured --openssl no): a check of an https site, or of one that redirects to https, is then skipped - it would show no
     *  bug in Stroika.
     */
    bool DefaultConnectionHasTLS_ ()
    {
#if qStroika_HasComponent_libcurl
        return (curl_version_info (CURLVERSION_NOW)->features & CURL_VERSION_SSL) != 0;
#else
        return true; // WinHTTP: the OS's TLS
#endif
    }

    /*
     *  These tests talk to real servers (google, httpbin, cnn, badssl), so a timeout, a connection refused or dropped
     *  mid-transfer, a name that does not resolve or a network that cannot be reached says something about the server or the
     *  network, not about Stroika's HTTP client - such errors are warned about, not failed.
     */
    bool IsTransientNetworkError_ (const system_error& e)
    {
        // connection_refused: any connect that failed, as libcurl (CURLE_COULDNT_CONNECT) and WinHTTP
        //      (ERROR_WINHTTP_CANNOT_CONNECT) report it - a refused connection, or one that timed out connecting
        // io_error: a failure sending or receiving mid-transfer (as libcurl reports CURLE_SEND_ERROR / CURLE_RECV_ERROR)
        // no_such_device: a name that does not resolve, as libcurl, WinHTTP and Stroika's DNS all report it - DNS down
        for (errc c : {errc::timed_out, errc::connection_refused, errc::connection_reset, errc::connection_aborted, errc::io_error,
                       errc::no_such_device, errc::network_unreachable, errc::host_unreachable}) {
            if (Execution::IsA (e, c)) {
                return true;
            }
        }
        return false;
    }

    /*
     *  httpbin.org answers 429 Too Many Requests past 2 requests a second from one client IP that echo a body (POST, PUT), and
     *  the tests send bursts of those - so wait a moment and ask again, as its answer says to ("retry after 1")
     */
    template <invocable F>
    auto RetryIfTooManyRequests_ (F&& f)
    {
        constexpr unsigned int kMaxTries_{4};
        for (unsigned int tries = 1;; ++tries) {
            try {
                return f ();
            }
            catch (const IO::Network::HTTP::Exception& e) {
                if (e.GetStatus () != IO::Network::HTTP::StatusCodes::kTooManyRequests or tries == kMaxTries_) {
                    ReThrow ();
                }
                Execution::Sleep (1s * tries);
            }
        }
    }

    /*
     *  The fetch failed because the server's certificate was refused (fCheckServerCertificate) - not for some
     *  other reason, as the network's
     */
    bool IsCertificateError_ ([[maybe_unused]] const system_error& e)
    {
#if qStroika_HasComponent_libcurl
        if (e.code () == error_code{CURLE_PEER_FAILED_VERIFICATION, LibCurl::error_category ()}) {
            return true;
        }
#endif
#if qStroika_HasComponent_WinHTTP
        if (Execution::Platform::Windows::IsWin32Error (e.code (), ERROR_WINHTTP_SECURE_FAILURE)) {
            return true;
        }
#endif
        return false;
    }

    /*
     *  badssl.com is unavailable now and then, to any client (curl's command line too), which says nothing of Stroika's HTTP
     *  client: it resets connections, at times many in a row, most often mid-handshake (libcurl's CURLE_SSL_CONNECT_ERROR -
     *  matched by its code, as libcurl's error_category gives it the condition it gives a refused certificate); it may send
     *  a response WinHTTP cannot read (ERROR_WINHTTP_INVALID_SERVER_RESPONSE); it may answer 503 Service Unavailable; and
     *  the network may fail any fetch (IsTransientNetworkError_). Any other failure is Stroika's to explain - a refused
     *  certificate above all, where a check expects none.
     */
    bool IsBadSSLUnavailable_ (const exception_ptr& e)
    {
        try {
            rethrow_exception (e);
        }
        catch (const IO::Network::HTTP::Exception& httpError) {
            return httpError.GetStatus () == IO::Network::HTTP::StatusCodes::kServiceUnavailable;
        }
        catch (const system_error& systemError) {
#if qStroika_HasComponent_libcurl
            if (systemError.code () == error_code{CURLE_SSL_CONNECT_ERROR, LibCurl::error_category ()}) {
                return true;
            }
#endif
#if qStroika_HasComponent_WinHTTP
            if (Execution::Platform::Windows::IsWin32Error (systemError.code (), ERROR_WINHTTP_INVALID_SERVER_RESPONSE)) {
                return true;
            }
#endif
            return IsTransientNetworkError_ (systemError);
        }
        catch (...) {
            return false;
        }
    }

    /*
     *  Fetch from badssl.com, trying again while it is unavailable (IsBadSSLUnavailable_) - soon, and often: at times it resets
     *  half of all connections, however far apart they are, so what helps is one more try, not a longer pause. But not after a
     *  timeout: a connect timeout alone takes minutes
     */
    template <invocable F>
    auto RetryWhileBadSSLUnavailable_ (F&& f)
    {
        constexpr unsigned int kMaxTries_{10};
        for (unsigned int tries = 1;; ++tries) {
            try {
                return f ();
            }
            catch (...) {
                if (not IsBadSSLUnavailable_ (current_exception ()) or Execution::IsA (current_exception (), errc::timed_out) or tries == kMaxTries_) {
                    ReThrow ();
                }
                DbgTrace ("trying again, after: {}"_f, current_exception ());
                Execution::Sleep (0.25s * tries);
            }
        }
    }

    /*
     *  Called in the handler for a badssl.com check's failed fetch: the check is skipped if the site was still unavailable after
     *  RetryWhileBadSSLUnavailable_'s tries, else the test fails. Skipped, not warned of: a warning every few runs, for the same
     *  outside cause, would only hide the warnings that matter. The exception's text is traced, not put in the skip's reason,
     *  which must not say "error:" (SkipTestPart).
     */
    void SkipIfUnavailableElseFail_ (const String& check)
    {
        if (IsBadSSLUnavailable_ (current_exception ())) {
            DbgTrace ("{} - skipped: {}"_f, check, current_exception ());
            SkipTestPart ("{} - skipped: the site was unavailable"_f(check).AsUTF8<std::string> ());
        }
        else {
            ADD_FAILURE () << "{}: {}"_f(check, current_exception ());
        }
    }

    /*
     *  Make all these checks at the same time, each on a thread of its own: for checks that do not depend on each other, and
     *  mostly wait for badssl.com. What a check throws, this throws - once all are done.
     */
    void AllAtOnce_ (const Containers::Sequence<function<void ()>>& checks)
    {
        Containers::Sequence<Execution::Thread::Ptr> threads;
        // however this ends, no check outlives what it refers to
        [[maybe_unused]] auto&& cleanup = Execution::Finally ([&] () noexcept { Execution::Thread::AbortAndWaitForDone (threads); });
        for (const function<void ()>& check : checks) {
            threads += Execution::Thread::New (check, Execution::Thread::eAutoStart);
        }
        Execution::Thread::WaitForDone (threads);
        for (const Execution::Thread::Ptr& t : threads) {
            t.Join (); // throws what its check threw
        }
    }
}

namespace {
    namespace Test_1_SimpleConnnectionTests_ {
        void Test_1_SimpleFetch_Google_C_ (Connection::Ptr c)
        {
            Debug::TraceContextBumper ctx{"{}::...Test_1_SimpleFetch_Google_C_"};
            Response                  r = c.GET (URI{"http://www.google.com"});
            EXPECT_TRUE (r.GetSucceeded ());
            EXPECT_TRUE (r.GetData ().size () > 1);
        }
        void Test_2_SimpleFetch_SSL_Google_C_ (Connection::Ptr c)
        {
            Debug::TraceContextBumper ctx{"{}::...Test_2_SimpleFetch_SSL_Google_C_"};
            try {
                Response r = c.GET (URI{"https://www.google.com"});
                EXPECT_TRUE (r.GetSucceeded ());
                EXPECT_TRUE (r.GetData ().size () > 1);
            }
            catch (const IO::Network::HTTP::Exception& e) {
                if (e.IsServerError () or e.GetStatus () == IO::Network::HTTP::StatusCodes::kTooManyRequests) {
                    Stroika::Frameworks::Test::WarnTestIssue ("Ignoring {}"_f(e));
                }
                else {
                    ReThrow ();
                }
            }
            catch (const system_error& e) {
#if qStroika_HasComponent_libcurl && !qStroika_HasComponent_OpenSSL
                if (e.code () == error_code{CURLE_UNSUPPORTED_PROTOCOL, LibCurl::error_category ()}) {
                    GTEST_SKIP () << "libcurl built without SSL support";
                }
#endif
                if (not IsTransientNetworkError_ (e)) {
                    ReThrow (); // only a network failure (see IsTransientNetworkError_) is tolerated here - real errors must still fail the test
                }
                Stroika::Frameworks::Test::WarnTestIssue ("Ignoring {}"_f(e));
            }
            catch (...) {
                ReThrow ();
            }
        }
        void DoRegressionTests_ForConnectionFactory_ (Connection::Ptr (*factory) ())
        {
            try {
                Test_1_SimpleFetch_Google_C_ (factory ());
                Test_2_SimpleFetch_SSL_Google_C_ (factory ());
            }
            catch (const IO::Network::HTTP::Exception& e) {
                if (e.IsServerError () or e.GetStatus () == IO::Network::HTTP::StatusCodes::kTooManyRequests) {
                    Stroika::Frameworks::Test::WarnTestIssue ("Ignoring {}"_f(e));
                }
                else {
                    ReThrow ();
                }
            }
            catch (const system_error& e) {
                if (not IsTransientNetworkError_ (e)) {
                    ReThrow (); // only a network failure (see IsTransientNetworkError_) is tolerated here - real errors must still fail the test
                }
                Stroika::Frameworks::Test::WarnTestIssue ("Ignoring {}"_f(e));
            }
        }
    }
    GTEST_TEST (Foundation_IO_Network_Transfer, SimpleConnnectionTests_)
    {
        Debug::TraceContextBumper ctx{"{}::SimpleConnnectionTests_"};
        constexpr Activity        kActivity_{"running SimpleConnnectionTests_"sv};
        DeclareActivity           declareActivity{&kActivity_};
        using namespace Test_1_SimpleConnnectionTests_;
        try {
            DoRegressionTests_ForConnectionFactory_ ([] () -> Connection::Ptr { return Connection::New (kDefaultTestOptions_); });
        }
        catch (const RequiredComponentMissingException&) {
#if !qStroika_HasComponent_libcurl && !qStroika_HasComponent_WinHTTP
            // OK to ignore. We don't wnat to call this failing a test, because there is nothing to fix.
            // This is more like the absence of a feature beacuse of the missing component.
            SkipTestPart ("no HTTP client built in (neither libcurl nor WinHTTP)");
#else
            ReThrow ();
#endif
        }

#if qStroika_HasComponent_libcurl
        DoRegressionTests_ForConnectionFactory_ ([] () -> Connection::Ptr { return LibCurl::Connection::New (kDefaultTestOptions_); });
#endif
#if qStroika_HasComponent_WinHTTP
        DoRegressionTests_ForConnectionFactory_ ([] () -> Connection::Ptr { return WinHTTP::Connection::New (kDefaultTestOptions_); });
#endif
    }
}

namespace {
    namespace Test_2_SimpleFetch_httpbin_ {
        void T1_httpbin_SimpleGET_ (Connection::Ptr c)
        {
            Debug::TraceContextBumper ctx{"T1_httpbin_SimpleGET_"};
            Response                  r = c.GET (URI{"http://httpbin.org/get"});
            EXPECT_TRUE (r.GetSucceeded ());
            EXPECT_TRUE (r.GetData ().size () > 1);
            {
                VariantValue                  v  = Variant::JSON::Reader{}.Read (r.GetDataBinaryInputStream ());
                Mapping<String, VariantValue> vv = v.As<Mapping<String, VariantValue>> ();
                EXPECT_TRUE (vv.ContainsKey ("args"));
                EXPECT_TRUE (vv["url"] == "http://httpbin.org/get" or vv["url"] == "https://httpbin.org/get");
            }
        }
        void T2_httpbin_SimplePOST_ (Connection::Ptr c)
        {
            Debug::TraceContextBumper ctx{"T2_httpbin_SimplePOST_"};
            using Memory::BLOB;

            static mt19937 sRNG_;

            c.SetSchemeAndAuthority (URI{"http://httpbin.org"});
            BLOB roundTripTestData = [] () {
                Memory::StackBuffer<byte> buf{Debug::IsRunningUnderValgrind () ? 100u : 1024u};
                for (size_t i = 0; i < buf.GetSize (); ++i) {
                    buf[i] = static_cast<byte> (uniform_int_distribution<unsigned short> () (sRNG_));
                }
                return BLOB{buf.begin (), buf.end ()};
            }();
            optional<Response> optResp;
            [[maybe_unused]] static constexpr int kMaxTryCount_{10}; // for some reason, this fails occasionally, due to network issues or overload of target machine
            [[maybe_unused]] unsigned int tryCount{1};
#if qStroika_HasComponent_libcurl
        again:
#endif
            try {
                optResp = RetryIfTooManyRequests_ (
                    [&] () { return c.POST (URI{"/post"}, TypedBLOB{roundTripTestData, DataExchange::InternetMediaTypes::kOctetStream}); });
            }
#if qStroika_HasComponent_libcurl
            catch (const system_error& lce) {
#if qStroika_HasComponent_OpenSSL
                if (lce.code () == error_code{CURLE_SEND_FAIL_REWIND, LibCurl::error_category ()}) {
                    DbgTrace ("Warning - ignored failure since rewinding of the data stream failed' (status CURLE_SEND_FAIL_REWIND) - "
                              "try again ssl link"_f);
                    c.SetSchemeAndAuthority (URI{"https://httpbin.org/"});
                    if (tryCount < kMaxTryCount_) {
                        tryCount++;
                        Execution::Sleep (500ms * tryCount);
                        goto again;
                    }
                    ReThrow ();
                }
#endif
                if (lce.code () == error_code{CURLE_RECV_ERROR, LibCurl::error_category ()}) {
                    // Not sure why, but we sporadically get this error in regression tests, so try to eliminate it. Probably has todo with overloaded
                    // machine we are targetting.
                    DbgTrace ("Warning - ignored  since CURLE_RECV_ERROR' (status CURLE_RECV_ERROR) - try again "_f);
                    if (tryCount < kMaxTryCount_) {
                        tryCount++;
                        Execution::Sleep (500ms * tryCount);
                        goto again;
                    }
                }
                ReThrow ();
            }
#endif
            catch (...) {
                ReThrow ();
            }
            Response r = *optResp;
            EXPECT_TRUE (r.GetSucceeded ());
            {
                VariantValue                  v  = Variant::JSON::Reader{}.Read (r.GetDataBinaryInputStream ());
                Mapping<String, VariantValue> vv = v.As<Mapping<String, VariantValue>> ();
                DbgTrace ("POST parsed response:"_f);
                for (auto i : vv) {
                    DbgTrace ("{} : {}"_f, i.fKey, i.fValue.As<String> ());
                }
                String dataValueString = Memory::NullCoalesce (vv.Lookup ("data")).As<String> ();
                {
                    size_t i = dataValueString.Find (',').value_or (String::npos);
                    if (i != -1) {
                        dataValueString = dataValueString.SubString (i + 1);
                    }
                }
                BLOB resultBLOB = Cryptography::Encoding::Algorithm::Base64::Decode (dataValueString.AsUTF8 ());
                EXPECT_TRUE (resultBLOB == roundTripTestData);
            }
        }
        void T3_httpbin_SimplePUT_ (Connection::Ptr c)
        {
            Debug::TraceContextBumper ctx{"T3_httpbin_SimplePUT_"};
            using Memory::BLOB;

            static mt19937 sRNG_;

            BLOB roundTripTestData = [] () {
                Memory::StackBuffer<byte> buf{Debug::IsRunningUnderValgrind () ? 100u : 1024u};
                for (size_t i = 0; i < buf.GetSize (); ++i) {
                    buf[i] = static_cast<byte> (uniform_int_distribution<unsigned short> () (sRNG_));
                }
                return BLOB (buf.begin (), buf.end ());
            }();
            Response r = RetryIfTooManyRequests_ ([&] () {
                return c.PUT (URI{"http://httpbin.org/put"}, TypedBLOB{roundTripTestData, DataExchange::InternetMediaTypes::kOctetStream});
            });
            EXPECT_TRUE (r.GetSucceeded ()); // because throws on failure
            {
                VariantValue                  v  = Variant::JSON::Reader{}.Read (r.GetDataBinaryInputStream ());
                Mapping<String, VariantValue> vv = v.As<Mapping<String, VariantValue>> ();
                DbgTrace ("PUT parsed response:"_f);
                for (auto i : vv) {
                    DbgTrace ("{} : {}"_f, i.fKey, i.fValue);
                }
                String dataValueString = Memory::NullCoalesce (vv.Lookup ("data")).As<String> ();
                {
                    size_t i = dataValueString.Find (',').value_or (String::npos);
                    if (i != -1) {
                        dataValueString = dataValueString.SubString (i + 1);
                    }
                }
                BLOB resultBLOB = Cryptography::Encoding::Algorithm::Base64::Decode (dataValueString.AsUTF8 ());
                EXPECT_TRUE (resultBLOB == roundTripTestData);
            }
        }
        void DoRegressionTests_ForConnectionFactory_ (Connection::Ptr (*factory) ())
        {
            Debug::TraceContextBumper ctx{"{}::...DoRegressionTests_ForConnectionFactory_"};
            // Ignore some server-side errors, because this service we use (http://httpbin.org/) sometimes fails
            try {
                {
                    T1_httpbin_SimpleGET_ (factory ());
                    T2_httpbin_SimplePOST_ (factory ());
                }
                {
                    // Connection re-use
                    Connection::Ptr conn = factory ();
                    T1_httpbin_SimpleGET_ (conn);
                    T2_httpbin_SimplePOST_ (conn);
                    T3_httpbin_SimplePUT_ (conn);
                }
            }
            catch (const IO::Network::HTTP::Exception& e) {
                if (e.IsServerError () or e.GetStatus () == IO::Network::HTTP::StatusCodes::kTooManyRequests) {
                    Stroika::Frameworks::Test::WarnTestIssue ("Ignoring {}"_f(e));
                }
                else {
                    ReThrow ();
                }
            }
            catch (const system_error& e) {
#if qStroika_HasComponent_libcurl && !qStroika_HasComponent_OpenSSL
                // NOTE - even though this uses non-ssl URL, it gets redirected to SSL-based url, so we must support that to test this
                if (e.code () == error_code{CURLE_UNSUPPORTED_PROTOCOL, LibCurl::error_category ()}) {
                    DbgTrace ("Warning - ignored exception doing LibCurl/ssl - for now probably just no SSL support with libcurl"_f);
                    return;
                }
#endif
                if (not IsTransientNetworkError_ (e)) {
                    ReThrow (); // only a network failure (see IsTransientNetworkError_) is tolerated here - real errors must still fail the test
                }
                Stroika::Frameworks::Test::WarnTestIssue ("Ignoring {}"_f(e));
            }
            catch (const RequiredComponentMissingException&) {
#if !qStroika_HasComponent_libcurl && !qStroika_HasComponent_WinHTTP
                // OK to ignore. We don't wnat to call this failing a test, because there is nothing to fix.
                // This is more like the absence of a feature beacuse of the missing component.
                SkipTestPart ("no HTTP client built in (neither libcurl nor WinHTTP)");
#else
                Stroika::Frameworks::Test::WarnTestIssue (Characters::ToString (current_exception ()));
#endif
            }
            catch (...) {
                Stroika::Frameworks::Test::WarnTestIssue (Characters::ToString (current_exception ()));
            }
        }
    }
    GTEST_TEST (Foundation_IO_Network_Transfer, SimpleFetch_httpbin_)
    {
        Debug::TraceContextBumper ctx{"{}::SimpleFetch_httpbin_"};
        constexpr Activity        kActivity_{"running SimpleFetch_httpbin_"sv};
        DeclareActivity           declareActivity{&kActivity_};
        using namespace Test_2_SimpleFetch_httpbin_;
        try {
            DoRegressionTests_ForConnectionFactory_ ([] () -> Connection::Ptr { return Connection::New (kDefaultTestOptions_); });
        }
        catch (const RequiredComponentMissingException&) {
#if !qStroika_HasComponent_libcurl && !qStroika_HasComponent_WinHTTP
            // OK to ignore. We don't wnat to call this failing a test, because there is nothing to fix.
            // This is more like the absence of a feature beacuse of the missing component.
            SkipTestPart ("no HTTP client built in (neither libcurl nor WinHTTP)");
#else
            ReThrow ();
#endif
        }
#if qStroika_HasComponent_libcurl
        DoRegressionTests_ForConnectionFactory_ ([] () -> Connection::Ptr { return LibCurl::Connection::New (kDefaultTestOptions_); });
#endif
#if qStroika_HasComponent_WinHTTP
        DoRegressionTests_ForConnectionFactory_ ([] () -> Connection::Ptr { return WinHTTP::Connection::New (kDefaultTestOptions_); });
#endif
    }
}

namespace {
    namespace Test3_TextStreamResponse_ {
        void Test_1_SimpleFetch_Google_C_ (Connection::Ptr c)
        {
            Response r = c.GET (URI{"http://www.google.com"});
            VerifyTestResultWarning (r.GetSucceeded ());
            for (auto i : r.GetHeaders ().As<Containers::Mapping<String, String>> ()) {
                DbgTrace ("{}={}"_f, i.fKey, i.fValue);
            }
            InternetMediaType contentType  = r.GetContentType ().value_or (InternetMediaType{});
            String            responseText = r.GetDataTextInputStream ().ReadAll ();
            DbgTrace ("responseText = {}"_f, responseText);
            // rarely, but sometimes, this returns text that doesn't contain the word google --LGP 2019-04-19
            VerifyTestResultWarning (responseText.Contains ("google", Characters::eCaseInsensitive));
        }
        void DoRegressionTests_ForConnectionFactory_ (Connection::Ptr (*factory) ())
        {
            try {
                Test_1_SimpleFetch_Google_C_ (factory ());
            }
            catch (const IO::Network::HTTP::Exception& e) {
                if (e.IsServerError () or e.GetStatus () == IO::Network::HTTP::StatusCodes::kTooManyRequests) {
                    Stroika::Frameworks::Test::WarnTestIssue ("Ignoring {}"_f(e));
                }
                else {
                    ReThrow ();
                }
            }
            catch (const system_error& e) {
                if (not IsTransientNetworkError_ (e)) {
                    ReThrow (); // only a network failure (see IsTransientNetworkError_) is tolerated here - real errors must still fail the test
                }
                Stroika::Frameworks::Test::WarnTestIssue ("Ignoring {}"_f(e));
            }
        }
    }
    GTEST_TEST (Foundation_IO_Network_Transfer, TextStreamResponse_)
    {
        Debug::TraceContextBumper ctx{"{}::TextStreamResponse_"};
        constexpr Activity        kActivity_{"running TextStreamResponse_"sv};
        DeclareActivity           declareActivity{&kActivity_};
        using namespace Test3_TextStreamResponse_;
        try {
            DoRegressionTests_ForConnectionFactory_ ([] () -> Connection::Ptr { return Connection::New (kDefaultTestOptions_); });
        }
        catch (const RequiredComponentMissingException&) {
#if !qStroika_HasComponent_libcurl && !qStroika_HasComponent_WinHTTP
            // OK to ignore. We don't wnat to call this failing a test, because there is nothing to fix.
            // This is more like the absence of a feature beacuse of the missing component.
            SkipTestPart ("no HTTP client built in (neither libcurl nor WinHTTP)");
#else
            ReThrow ();
#endif
        }

#if qStroika_HasComponent_libcurl
        DoRegressionTests_ForConnectionFactory_ ([] () -> Connection::Ptr { return LibCurl::Connection::New (kDefaultTestOptions_); });
#endif
#if qStroika_HasComponent_WinHTTP
        DoRegressionTests_ForConnectionFactory_ ([] () -> Connection::Ptr { return WinHTTP::Connection::New (kDefaultTestOptions_); });
#endif
    }
}

namespace {
    namespace Test_4_RefDocsTests_ {
        void T1_get_ ()
        {
            Connection::Ptr c = IO::Network::Transfer::Connection::New (kDefaultTestOptions_);
            Response        r = c.GET (URI{"http://www.google.com"});
            VerifyTestResultWarning (r.GetSucceeded ());
            VerifyTestResultWarning (r.GetData ().size () > 1);
        }
    }
    GTEST_TEST (Foundation_IO_Network_Transfer, RefDocsTests_)
    {
        Debug::TraceContextBumper ctx{"{}::RefDocsTests_"};
        constexpr Activity        kActivity_{"running RefDocsTests_"sv};
        DeclareActivity           declareActivity{&kActivity_};
        try {
            Test_4_RefDocsTests_::T1_get_ ();
        }
        catch (const IO::Network::HTTP::Exception& e) {
            if (e.IsServerError () or e.GetStatus () == IO::Network::HTTP::StatusCodes::kTooManyRequests) {
                Stroika::Frameworks::Test::WarnTestIssue ("Ignoring {}"_f(e));
            }
            else {
                ReThrow ();
            }
        }
        catch (const system_error& e) {
            if (not IsTransientNetworkError_ (e)) {
                ReThrow (); // only a network failure (see IsTransientNetworkError_) is tolerated here - real errors must still fail the test
            }
            Stroika::Frameworks::Test::WarnTestIssue ("Ignoring {}"_f(e));
        }
        catch (const RequiredComponentMissingException&) {
#if !qStroika_HasComponent_libcurl && !qStroika_HasComponent_WinHTTP
            // OK to ignore. We don't wnat to call this failing a test, because there is nothing to fix.
            // This is more like the absence of a feature beacuse of the missing component.
            SkipTestPart ("no HTTP client built in (neither libcurl nor WinHTTP)");
#else
            ReThrow ();
#endif
        }
    }
}

namespace {
    // Note, this code used to use https://testssl-valid.disig.sk/index.en.html, but that site started failing (bad cert) around 2020-02-01,
    // so switched to https://badssl.com/ (which seems to have good and bad ssl certs)
    void T1_get_ignore_SSLNotConfigured (Connection::Options o, const URI& uri)
    {
        Connection::Ptr c = IO::Network::Transfer::Connection::New (o);
        try {
            Response r = c.GET (uri);
            VerifyTestResultWarning (r.GetData ().size () > 1);
        }
        catch ([[maybe_unused]] const system_error& lce) {
#if qStroika_HasComponent_libcurl && !qStroika_HasComponent_OpenSSL
            if (lce.code () == error_code{CURLE_UNSUPPORTED_PROTOCOL, Transfer::LibCurl::error_category ()}) {
                DbgTrace ("Warning - ignored exception doing LibCurl/ssl - for now probably just no SSL support with libcurl"_f);
                return;
            }
#endif
            ReThrow ();
        }
        catch (const RequiredComponentMissingException&) {
#if !qStroika_HasComponent_libcurl && !qStroika_HasComponent_WinHTTP
            // OK to ignore. We don't want to call this failing a test, because there is nothing to fix.
            // This is more like the absence of a feature beacuse of the missing component.
            SkipTestPart ("no HTTP client built in (neither libcurl nor WinHTTP)");
#else
            ReThrow ();
#endif
        }
        catch (...) {
            ReThrow ();
        }
    }

    GTEST_TEST (Foundation_IO_Network_Transfer, SSLCertCheckTests_)
    {
        Debug::TraceContextBumper ctx{"{}::SSLCertCheckTests_"};
        if (not DefaultConnectionHasTLS_ ()) {
            GTEST_SKIP () << "libcurl built without TLS: no https";
        }

        constexpr Activity kActivity_{"running Test_5_SSLCertCheckTests_"sv};
        DeclareActivity    declareActivity{&kActivity_};

        // GOOD SSL SITE
        const URI kGoodSite_{"https://badssl.com/"}; // ironically this is a site with good SSL cert
        auto      goodVerified = [&] () {
            try {
                Connection::Options o     = kDefaultTestOptions_;
                o.fCheckServerCertificate = true;
                RetryWhileBadSSLUnavailable_ ([&] () { T1_get_ignore_SSLNotConfigured (o, kGoodSite_); });
            }
            catch (const RequiredComponentMissingException&) {
#if !qStroika_HasComponent_libcurl && !qStroika_HasComponent_WinHTTP
                // OK to ignore. We don't want to call this failing a test, because there is nothing to fix.
                // This is more like the absence of a feature beacuse of the missing component.
                SkipTestPart ("no HTTP client built in (neither libcurl nor WinHTTP)");
#endif
            }
            catch (...) {
                SkipIfUnavailableElseFail_ ("badssl.com, verifying its good certificate"sv);
            }
        };
        auto goodNotVerified = [&] () {
            try {
                Connection::Options o     = kDefaultTestOptions_;
                o.fCheckServerCertificate = false;
                RetryWhileBadSSLUnavailable_ ([&] () { T1_get_ignore_SSLNotConfigured (o, kGoodSite_); });
            }
            catch (const RequiredComponentMissingException&) {
#if !qStroika_HasComponent_libcurl && !qStroika_HasComponent_WinHTTP
                // OK to ignore. We don't want to call this failing a test, because there is nothing to fix.
                // This is more like the absence of a feature beacuse of the missing component.
                SkipTestPart ("no HTTP client built in (neither libcurl nor WinHTTP)");
#endif
            }
            catch (...) {
                SkipIfUnavailableElseFail_ ("badssl.com, not verifying its certificate"sv);
            }
        };

        // BAD SSL SITE
        const URI kBad_Expired_Site_{"https://expired.badssl.com/"}; // see https://badssl.com/ - there are several other bads I could try

        auto expiredRefused = [&] () {
            try {
                Connection::Options o     = kDefaultTestOptions_;
                o.fCheckServerCertificate = true;
                RetryWhileBadSSLUnavailable_ ([&] () { T1_get_ignore_SSLNotConfigured (o, kBad_Expired_Site_); });
                EXPECT_TRUE (false); // getting here means our check for invalid cert didn't work, so thats bad
            }
            catch (const system_error& e) {
                // refused for its certificate, as it should be
                if (IsCertificateError_ (e)) {
#if qStroika_HasComponent_libcurl
                    // with curl's own account of why, not just its error code's generic text - and not merely the URL: OpenSSL's
                    // words, or on macOS SecTrust's, which curl built --with-apple-sectrust reports when it refuses too (as of curl 8.24)
                    if (e.code ().category () == LibCurl::error_category ()) {
                        String why = String::FromNarrowSDKString (e.what ());
                        EXPECT_TRUE (why.Contains ("certificate has expired") or why.Contains ("certificate is expired")) << e.what ();
                    }
#endif
                }
                else {
                    SkipIfUnavailableElseFail_ ("expired.badssl.com, refusing its expired certificate"sv);
                }
            }
            catch (const IO::Network::HTTP::Exception& e) {
                // an answer at all - even an error status - means the connection was made: its expired certificate accepted
                ADD_FAILURE () << "expired.badssl.com, refusing its expired certificate: it answered {}"_f(e.GetStatus ());
            }
            catch (const RequiredComponentMissingException&) {
#if not qStroika_HasComponent_libcurl and not qStroika_HasComponent_WinHTTP
                SkipTestPart ("no HTTP client built in (neither libcurl nor WinHTTP)");
#endif
            }
            catch (...) {
                SkipIfUnavailableElseFail_ ("expired.badssl.com, refusing its expired certificate"sv);
            }
        };
        auto expiredAccepted = [&] () {
            try {
                Connection::Options o     = kDefaultTestOptions_;
                o.fCheckServerCertificate = false;
                RetryWhileBadSSLUnavailable_ ([&] () { T1_get_ignore_SSLNotConfigured (o, kBad_Expired_Site_); });
                // Getting here is fine - we should be able to ignore the invalid CERT
            }
            catch (const RequiredComponentMissingException&) {
#if !qStroika_HasComponent_libcurl && !qStroika_HasComponent_WinHTTP
                // OK to ignore. We don't want to call this failing a test, because there is nothing to fix.
                // This is more like the absence of a feature beacuse of the missing component.
                SkipTestPart ("no HTTP client built in (neither libcurl nor WinHTTP)");
#endif
            }
            catch (...) {
                SkipIfUnavailableElseFail_ ("expired.badssl.com, accepting its expired certificate"sv);
            }
        };

        // refused by default too - with every backend
        auto expiredRefusedByDefault = [&] () {
            try {
                RetryWhileBadSSLUnavailable_ ([&] () { T1_get_ignore_SSLNotConfigured (kDefaultTestOptions_, kBad_Expired_Site_); });
                ADD_FAILURE () << "expired.badssl.com, refusing its expired certificate by default: accepted it";
            }
            catch (const system_error& e) {
                if (not IsCertificateError_ (e)) {
                    SkipIfUnavailableElseFail_ ("expired.badssl.com, refusing its expired certificate by default"sv);
                }
            }
            catch (const IO::Network::HTTP::Exception& e) {
                ADD_FAILURE () << "expired.badssl.com, refusing its expired certificate by default: it answered {}"_f(e.GetStatus ());
            }
            catch (const RequiredComponentMissingException&) {
#if not qStroika_HasComponent_libcurl and not qStroika_HasComponent_WinHTTP
                SkipTestPart ("no HTTP client built in (neither libcurl nor WinHTTP)");
#endif
            }
            catch (...) {
                SkipIfUnavailableElseFail_ ("expired.badssl.com, refusing its expired certificate by default"sv);
            }
        };

        AllAtOnce_ ({goodVerified, goodNotVerified, expiredRefused, expiredAccepted, expiredRefusedByDefault});
    }

    /*
     *  fCheckServerCertificate a function: given what each server's certificate shows, with the operating system's verdict on
     *  it, it decides whether the request is made
     */
    GTEST_TEST (Foundation_IO_Network_Transfer, CheckServerCertificateFunction_)
    {
        Debug::TraceContextBumper ctx{"{}::CheckServerCertificateFunction_"};
        if (not DefaultConnectionHasTLS_ ()) {
            GTEST_SKIP () << "libcurl built without TLS: no https";
        }
        using ValidationStatus = Response::SSLResultInfo::ValidationStatus;

        // a lambda that captures nothing - so converts to bool, through its function pointer - is taken as the function
        {
            Connection::Options o;
            o.fCheckServerCertificate = [] (const Response::SSLResultInfo&) { return false; };
            EXPECT_TRUE (get_if<1> (&o.fCheckServerCertificate) != nullptr);
            o.fCheckServerCertificate = false;
            ASSERT_TRUE (get_if<0> (&o.fCheckServerCertificate) != nullptr);
            EXPECT_FALSE (get<0> (o.fCheckServerCertificate));
        }

        // what it is given, for each kind of certificate - and accepting each, the request is made, and fReturnSSLInfo says the same
        struct Site_ {
            URI              fURI;
            ValidationStatus fVerdict;
        };
        Containers::Sequence<function<void ()>> checks;
        for (const Site_& site : initializer_list<Site_>{{URI{"https://badssl.com/"}, ValidationStatus::eSSLOK},
                                                         {URI{"https://expired.badssl.com/"}, ValidationStatus::eCertExpired},
                                                         {URI{"https://wrong.host.badssl.com/"}, ValidationStatus::eHostnameMismatch},
                                                         {URI{"https://self-signed.badssl.com/"}, ValidationStatus::eSSLFailure}}) {
            checks += [site] () {
                const String                      check = "{}, accepted by a function"_f(site.fURI);
                optional<Response::SSLResultInfo> given;
                Connection::Options               o = kDefaultTestOptions_;
                o.fReturnSSLInfo                    = true;
                o.fCheckServerCertificate           = [&] (const Response::SSLResultInfo& serverCertificate) {
                    given = serverCertificate;
                    return true;
                };
                try {
                    Response r = RetryWhileBadSSLUnavailable_ ([&] () { return Connection::New (o).GET (site.fURI); });
                    if (given) {
                        EXPECT_EQ (given->fValidationStatus, site.fVerdict) << check << ": " << Characters::ToString (*given);
                        EXPECT_EQ (given->fSHA256Fingerprint.size (), 32u) << check;
                        EXPECT_FALSE (given->fSubjectCommonName.empty ()) << check;
                        EXPECT_TRUE (r.GetSSLResultInfo () and r.GetSSLResultInfo ()->fSHA256Fingerprint == given->fSHA256Fingerprint) << check;
                    }
                    else {
                        ADD_FAILURE () << check << ": the function was not called";
                    }
                }
                catch (const RequiredComponentMissingException&) {
#if not qStroika_HasComponent_libcurl and not qStroika_HasComponent_WinHTTP
                    SkipTestPart ("no HTTP client built in (neither libcurl nor WinHTTP)");
                    return;
#else
                    ReThrow ();
#endif
                }
                catch (...) {
                    SkipIfUnavailableElseFail_ (check);
                }
            };
        }

        // refused, the request fails as for a bad certificate - though this one is good
        checks += [] () {
            const String        check = "badssl.com, refused by a function"sv;
            Connection::Options o     = kDefaultTestOptions_;
            o.fCheckServerCertificate = [] (const Response::SSLResultInfo&) { return false; };
            try {
                RetryWhileBadSSLUnavailable_ ([&] () { Connection::New (o).GET (URI{"https://badssl.com/"}); });
                ADD_FAILURE () << check << ": the request was made";
            }
            catch (const system_error& e) {
                if (not IsCertificateError_ (e)) {
                    SkipIfUnavailableElseFail_ (check);
                }
            }
            catch (const RequiredComponentMissingException&) {
#if not qStroika_HasComponent_libcurl and not qStroika_HasComponent_WinHTTP
                SkipTestPart ("no HTTP client built in (neither libcurl nor WinHTTP)");
#else
                ReThrow ();
#endif
            }
            catch (...) {
                SkipIfUnavailableElseFail_ (check);
            }
        };

        // its exception is the request's
        checks += [] () {
            struct Refused_ {};
            const String        check = "badssl.com, refused by a function's exception"sv;
            Connection::Options o     = kDefaultTestOptions_;
            o.fCheckServerCertificate = [] (const Response::SSLResultInfo&) -> bool { throw Refused_{}; };
            try {
                RetryWhileBadSSLUnavailable_ ([&] () { Connection::New (o).GET (URI{"https://badssl.com/"}); });
                ADD_FAILURE () << check << ": the request was made";
            }
            catch (const Refused_&) {
            }
            catch (const RequiredComponentMissingException&) {
#if not qStroika_HasComponent_libcurl and not qStroika_HasComponent_WinHTTP
                SkipTestPart ("no HTTP client built in (neither libcurl nor WinHTTP)");
#else
                ReThrow ();
#endif
            }
            catch (...) {
                SkipIfUnavailableElseFail_ (check);
            }
        };

        AllAtOnce_ (checks);
    }
}

namespace {
    namespace Test_6_TestWithCache_ {
        void SimpleGetFetch_T1 (Connection::Ptr c)
        {
            Debug::TraceContextBumper ctx{"{}::...SimpleGetFetch_T1"};
            for (URI u : initializer_list<URI>{URI{"http://httpbin.org/get"}, URI{"http://www.google.com"}, URI{"http://www.cnn.com"}}) {
                try {
                    Response r = c.GET (u);
                    EXPECT_TRUE (not r.GetHeaders ().LookupOne (Cache::Options::kCachedResultHeaderDefault).has_value ());
                    EXPECT_TRUE (r.GetSucceeded ());
                    EXPECT_TRUE (r.GetData ().size () > 1);
                    Response r2           = c.GET (u);
                    bool     wasFromCache = r2.GetHeaders ().LookupOne (Cache::Options::kCachedResultHeaderDefault).has_value ();
                    EXPECT_TRUE (r.GetData () == r2.GetData () or not wasFromCache); // if not from cache, sources can give different answers
                    DbgTrace ("2nd lookup ({}) wasFromCache={}"_f, Characters::ToString (u),
                              Characters::ToString (wasFromCache)); // cannot assert cuz some servers cachable, others not
                }
                catch (const IO::Network::HTTP::Exception& e) {
                    if (e.IsServerError () or e.GetStatus () == IO::Network::HTTP::StatusCodes::kTooManyRequests) {
                        Stroika::Frameworks::Test::WarnTestIssue ("Ignoring {}"_f(e));
                    }
                    else {
                        ReThrow ();
                    }
                }
                catch (const system_error& e) {
                    if (not IsTransientNetworkError_ (e)) {
                        ReThrow (); // only a network failure (see IsTransientNetworkError_) is tolerated here - real errors must still fail the test
                    }
                    Stroika::Frameworks::Test::WarnTestIssue ("Ignoring {}"_f(e));
                }
            }
        }
        void DoRegressionTests_ForConnectionFactory_ (function<Connection::Ptr ()> factory)
        {
            SimpleGetFetch_T1 (factory ());
        }
    }
    GTEST_TEST (Foundation_IO_Network_Transfer, TestWithCache_)
    {
        Debug::TraceContextBumper ctx{"{}::TestWithCache_"};
        if (not DefaultConnectionHasTLS_ ()) {
            GTEST_SKIP () << "libcurl built without TLS: no https";
        }
#if not qStroika_HasComponent_libcurl and not qStroika_HasComponent_WinHTTP
        GTEST_SKIP () << "no HTTP client built in (neither libcurl nor WinHTTP)";
#endif
        constexpr Activity kActivity_{"running TestWithCache_"sv};
        DeclareActivity    declareActivity{&kActivity_};
        using namespace Test_6_TestWithCache_;
#if qStroika_HasComponent_libcurl
        DoRegressionTests_ForConnectionFactory_ ([=] () -> Connection::Ptr {
            Connection::Options options = kDefaultTestOptions_;
            options.fCache              = Cache::New ({.fDefaultResourceTTL = 300s});
            return LibCurl::Connection::New (options);
        });
#endif
#if qStroika_HasComponent_WinHTTP
        DoRegressionTests_ForConnectionFactory_ ([=] () -> Connection::Ptr {
            Connection::Options options = kDefaultTestOptions_;
            options.fCache              = Cache::New ({.fDefaultResourceTTL = 300s});
            return WinHTTP::Connection::New (options);
        });
#endif
    }

    /*
     *  A cached response gone stale is asked for again conditionally: with If-Modified-Since its Last-Modified - an HTTP date, so
     *  not in quotes - and If-None-Match its ETag (in quotes). No network: the cache's IRep, driven directly.
     */
    GTEST_TEST (Foundation_IO_Network_Transfer, Cache_StaleIsAskedForConditionally_)
    {
        Debug::TraceContextBumper ctx{"Cache_StaleIsAskedForConditionally_"};
        Cache::Ptr                cache = Cache::New ();
        URI                       site{"http://www.example.com"sv};
        Request                   request;
        request.fMethod               = HTTP::Methods::kGet;
        request.fAuthorityRelativeURL = URI{"/a"sv};
        {
            Cache::EvalContext context;
            EXPECT_FALSE (cache->OnBeforeFetch (&context, site, &request)); // nothing cached yet
            Response response{Memory::BLOB{}, HTTP::StatusCodes::kOK,
                              Containers::Mapping<String, String>{{String{HTTP::HeaderName::kLastModified}, "Wed, 09 Jun 2021 10:18:14 GMT"sv},
                                                                  {String{HTTP::HeaderName::kETag}, "\"v1\""sv},
                                                                  {String{HTTP::HeaderName::kExpires}, "Wed, 09 Jun 2021 10:18:14 GMT"sv}}};
            cache->OnAfterFetch (context, &response);
        }
        // expired, so not answered from the cache - but asked for only if changed
        Cache::EvalContext context;
        EXPECT_FALSE (cache->OnBeforeFetch (&context, site, &request));
        EXPECT_EQ (request.fOverrideHeaders.LookupOne (String{HTTP::HeaderName::kIfModifiedSince}), "Wed, 09 Jun 2021 10:18:14 GMT"sv);
        EXPECT_EQ (request.fOverrideHeaders.LookupOne (String{HTTP::HeaderName::kIfNoneMatch}), "\"v1\""sv);
    }

    /*
     *  A response's Cache-Control directives, each counted wherever it is in the list ("private, no-store"). max-age says how
     *  long the response stays fresh; one that is not a number reads as 0 - stale, as RFC 9111 (4.2.1) encourages.
     */
    GTEST_TEST (Foundation_IO_Network_Transfer, Cache_ElementCacheControl_)
    {
        auto element = [] (const String& cacheControl) {
            return Cache::Element{Response{Memory::BLOB{}, HTTP::StatusCodes::kOK,
                                           Containers::Mapping<String, String>{{String{HTTP::HeaderName::kCacheControl}, cacheControl}}}};
        };
        Time::DateTime           before = Time::DateTime::Now ();
        optional<Time::DateTime> fresh  = element ("public, max-age=60"sv).IsValidUntil ();
        Time::DateTime           after  = Time::DateTime::Now ();
        ASSERT_TRUE (fresh.has_value ());
        EXPECT_TRUE (before + Time::Duration{60} <= *fresh and *fresh <= after + Time::Duration{60});
        optional<Time::DateTime> stale = element ("max-age=abc"sv).IsValidUntil ();
        ASSERT_TRUE (stale.has_value ());
        EXPECT_TRUE (*stale <= Time::DateTime::Now ());
        EXPECT_TRUE (element ("public, max-age=60"sv).IsCachable ());
        EXPECT_FALSE (element ("private, no-store"sv).IsCachable ());
        optional<Time::DateTime> noCache = element ("private, no-cache"sv).IsValidUntil ();
        ASSERT_TRUE (noCache.has_value ());
        EXPECT_TRUE (*noCache <= Time::DateTime::Now ());
    }

    /*
     *  How long a response stays fresh: by its max-age, where it has one, not its Expires (RFC 9111, 5.3); and with no-cache, not
     *  at all - each use is revalidated first (RFC 9111, 5.2.2.4) - whatever its max-age or Expires say.
     */
    GTEST_TEST (Foundation_IO_Network_Transfer, Cache_ElementFreshness_)
    {
        auto validUntil = [] (const Containers::Mapping<String, String>& headers) {
            return Cache::Element{Response{Memory::BLOB{}, HTTP::StatusCodes::kOK, headers}}.IsValidUntil ();
        };
        const String expires{HTTP::HeaderName::kExpires};
        const String cacheControl{HTTP::HeaderName::kCacheControl};
        const String past{"Wed, 09 Jun 2021 10:18:14 GMT"sv};
        const String future = (Time::DateTime::Now () + Time::Duration{3600}).Format (Time::DateTime::kHTTPDateFormat);

        optional<Time::DateTime> maxAgeOverPastExpires = validUntil ({{expires, past}, {cacheControl, "max-age=60"sv}});
        ASSERT_TRUE (maxAgeOverPastExpires.has_value ());
        EXPECT_TRUE (*maxAgeOverPastExpires > Time::DateTime::Now ());

        optional<Time::DateTime> maxAgeOverFutureExpires = validUntil ({{expires, future}, {cacheControl, "max-age=0"sv}});
        ASSERT_TRUE (maxAgeOverFutureExpires.has_value ());
        EXPECT_TRUE (*maxAgeOverFutureExpires <= Time::DateTime::Now ());

        optional<Time::DateTime> noCacheOverMaxAge = validUntil ({{cacheControl, "no-cache, max-age=60"sv}});
        ASSERT_TRUE (noCacheOverMaxAge.has_value ());
        EXPECT_TRUE (*noCacheOverMaxAge <= Time::DateTime::Now ());

        optional<Time::DateTime> noCacheOverExpires = validUntil ({{expires, future}, {cacheControl, "no-cache"sv}});
        ASSERT_TRUE (noCacheOverExpires.has_value ());
        EXPECT_TRUE (*noCacheOverExpires <= Time::DateTime::Now ());

        optional<Time::DateTime> expiresAlone = validUntil ({{expires, future}});
        ASSERT_TRUE (expiresAlone.has_value ());
        EXPECT_TRUE (*expiresAlone > Time::DateTime::Now ());
    }

    /*
     *  Freshness counts from when the response was received, by this machine's clock, less the age it came with (RFC 9111, 4.2):
     *  its Age - time spent in caches upstream - or the time since its Date, whichever is more. And Expires is taken relative to
     *  the response's Date, so a server clock that runs fast or slow does not move it.
     */
    GTEST_TEST (Foundation_IO_Network_Transfer, Cache_ElementFreshnessCountsAge_)
    {
        const String date{HTTP::HeaderName::kDate};
        const String age{HTTP::HeaderName::kAge};
        const String expires{HTTP::HeaderName::kExpires};
        const String cacheControl{HTTP::HeaderName::kCacheControl};
        auto httpDate = [] (Time::Duration fromNow) { return (Time::DateTime::Now () + fromNow).Format (Time::DateTime::kHTTPDateFormat); };
        // seconds from now that a response with these headers stays fresh
        auto freshFor = [] (const Containers::Mapping<String, String>& headers) {
            Time::DateTime           now   = Time::DateTime::Now ();
            optional<Time::DateTime> until = Cache::Element{Response{Memory::BLOB{}, HTTP::StatusCodes::kOK, headers}}.IsValidUntil ();
            return until ? (*until - now).As<double> () : numeric_limits<double>::quiet_NaN ();
        };
        auto around = [] (double seconds, double expected) { return std::abs (seconds - expected) < 5; }; // an HTTP date is to the second
        EXPECT_TRUE (around (freshFor ({{cacheControl, "max-age=60"sv}, {age, "50"sv}}), 10));
        EXPECT_TRUE (freshFor ({{cacheControl, "max-age=60"sv}, {age, "100"sv}}) <= 0);                  // older than its max-age
        EXPECT_TRUE (around (freshFor ({{cacheControl, "max-age=60"sv}, {age, "50, 70"sv}}), 10));       // of a list, the first
        EXPECT_TRUE (around (freshFor ({{cacheControl, "max-age=60"sv}, {age, "abc"sv}}), 60));          // not a number: ignored
        EXPECT_TRUE (around (freshFor ({{cacheControl, "max-age=60"sv}, {date, httpDate (-50s)}}), 10)); // sent 50 seconds ago
        // a server clock an hour fast: an Expires a minute after its Date is a minute from now
        EXPECT_TRUE (around (freshFor ({{date, httpDate (3600s)}, {expires, httpDate (3660s)}}), 60));
    }

    /*
     *  A weak ETag (W/"...") is a validator like a strong one: the response is cached, and asked for again with the ETag as it
     *  came - If-None-Match compares weakly (RFC 9110, 13.1.2).
     */
    GTEST_TEST (Foundation_IO_Network_Transfer, Cache_WeakETag_)
    {
        const String                        etag{HTTP::HeaderName::kETag};
        Containers::Mapping<String, String> headers{{etag, "W/\"v1\""sv}};
        Response                            weakResponse{Memory::BLOB{}, HTTP::StatusCodes::kOK, headers};
        EXPECT_EQ (Cache::Element{weakResponse}.GetCombinedHeaders ().LookupValue (etag), "W/\"v1\""sv);

        Cache::Ptr cache = Cache::New ();
        URI        site{"http://www.example.com"sv};
        Request    request;
        request.fMethod               = HTTP::Methods::kGet;
        request.fAuthorityRelativeURL = URI{"/a"sv};
        {
            Cache::EvalContext context;
            EXPECT_FALSE (cache->OnBeforeFetch (&context, site, &request)); // nothing cached yet
            Response response{Memory::BLOB{}, HTTP::StatusCodes::kOK, headers};
            cache->OnAfterFetch (context, &response);
        }
        // no expiry given, so stale at once - and asked for only if changed
        Cache::EvalContext context;
        EXPECT_FALSE (cache->OnBeforeFetch (&context, site, &request));
        EXPECT_EQ (request.fOverrideHeaders.LookupOne (String{HTTP::HeaderName::kIfNoneMatch}), "W/\"v1\""sv);
    }

    /*
     *  A 304 (Not Modified) renews what the cache holds by what the 304 says - here a max-age - so the next use is answered from
     *  the cache, not asked for again (RFC 9111, 4.3.4).
     */
    GTEST_TEST (Foundation_IO_Network_Transfer, Cache_NotModifiedRenewsFreshness_)
    {
        const String       etag{HTTP::HeaderName::kETag};
        const String       cacheControl{HTTP::HeaderName::kCacheControl};
        const Memory::BLOB body{initializer_list<uint8_t>{1, 2, 3}};
        Cache::Ptr         cache = Cache::New ();
        URI                site{"http://www.example.com"sv};
        auto               newRequest = [] () {
            Request r;
            r.fMethod               = HTTP::Methods::kGet;
            r.fAuthorityRelativeURL = URI{"/a"sv};
            return r;
        };
        {
            Request            request = newRequest ();
            Cache::EvalContext context;
            EXPECT_FALSE (cache->OnBeforeFetch (&context, site, &request)); // nothing cached yet
            Response response{body, HTTP::StatusCodes::kOK, Containers::Mapping<String, String>{{etag, "\"v1\""sv}, {cacheControl, "max-age=0"sv}}};
            cache->OnAfterFetch (context, &response);
        }
        {
            // stale (max-age=0), so asked for only if changed: not modified, says the server - and fresh for a minute now
            Request            request = newRequest ();
            Cache::EvalContext context;
            EXPECT_FALSE (cache->OnBeforeFetch (&context, site, &request));
            Response response{Memory::BLOB{}, HTTP::StatusCodes::kNotModified, Containers::Mapping<String, String>{{cacheControl, "max-age=60"sv}}};
            cache->OnAfterFetch (context, &response);
            EXPECT_EQ (response.GetStatus (), HTTP::StatusCodes::kOK);
            EXPECT_TRUE (response.GetData () == body);
        }
        Request            request = newRequest ();
        Cache::EvalContext context;
        optional<Response> fromCache = cache->OnBeforeFetch (&context, site, &request);
        ASSERT_TRUE (fromCache.has_value ());
        EXPECT_TRUE (fromCache->GetData () == body);
    }

    /*
     *  A response that came already older than its max-age (its Age) is stale at once, so asked for again; the 304 that renews
     *  it brings its own age - none, here: from the origin server - so the stored response's Age no longer counts.
     */
    GTEST_TEST (Foundation_IO_Network_Transfer, Cache_NotModifiedRenewsAge_)
    {
        const String       cacheControl{HTTP::HeaderName::kCacheControl};
        const Memory::BLOB body{initializer_list<uint8_t>{1, 2, 3}};
        Cache::Ptr         cache = Cache::New ();
        URI                site{"http://www.example.com"sv};
        auto               fetch = [&] (const optional<Response>& answer) {
            Request r;
            r.fMethod               = HTTP::Methods::kGet;
            r.fAuthorityRelativeURL = URI{"/a"sv};
            Cache::EvalContext context;
            optional<Response> fromCache = cache->OnBeforeFetch (&context, site, &r);
            if (not fromCache and answer) {
                Response response = *answer;
                cache->OnAfterFetch (context, &response);
            }
            return fromCache.has_value ();
        };
        Containers::Mapping<String, String> headers{
            {String{HTTP::HeaderName::kETag}, "\"v1\""sv}, {cacheControl, "max-age=60"sv}, {String{HTTP::HeaderName::kAge}, "100"sv}};
        EXPECT_FALSE (fetch (Response{body, HTTP::StatusCodes::kOK, headers})); // nothing cached yet
        EXPECT_FALSE (fetch (Response{Memory::BLOB{}, HTTP::StatusCodes::kNotModified,
                                      Containers::Mapping<String, String>{{cacheControl, "max-age=60"sv}}})); // stale by its Age
        EXPECT_TRUE (fetch (nullopt)); // fresh for a minute, from the 304
    }

    /*
     *  A 304's header fields replace the stored response's of the same name (RFC 9111, 3.2), whatever the case of either name -
     *  header names are case-insensitive (RFC 9110, 5.1), and an HTTP/2 server sends them lowercase.
     */
    GTEST_TEST (Foundation_IO_Network_Transfer, Cache_NotModifiedReplacesHeadersIgnoringCase_)
    {
        const String       xVersion{"X-Version"sv};
        const Memory::BLOB body{initializer_list<uint8_t>{1, 2, 3}};
        Cache::Ptr         cache = Cache::New ();
        URI                site{"http://www.example.com"sv};
        auto               fetch = [&] (const Response& answer) {
            Request r;
            r.fMethod               = HTTP::Methods::kGet;
            r.fAuthorityRelativeURL = URI{"/a"sv};
            Cache::EvalContext context;
            EXPECT_FALSE (cache->OnBeforeFetch (&context, site, &r)); // nothing fresh in the cache
            Response response = answer;
            cache->OnAfterFetch (context, &response);
            return context.fFullURI;
        };
        (void)fetch (Response{body, HTTP::StatusCodes::kOK,
                              Containers::Mapping<String, String>{{String{HTTP::HeaderName::kETag}, "\"v1\""sv},
                                                                  {String{HTTP::HeaderName::kCacheControl}, "max-age=0"sv},
                                                                  {xVersion, "1"sv}}});
        optional<URI> url = fetch (Response{Memory::BLOB{}, HTTP::StatusCodes::kNotModified,
                                            Containers::Mapping<String, String>{{"cache-control"sv, "max-age=60"sv}, {"x-version"sv, "2"sv}}});
        ASSERT_TRUE (url.has_value ());
        optional<Cache::Element> element = cache->Lookup (*url);
        ASSERT_TRUE (element.has_value ());
        size_t nVersions{};
        String version;
        for (const auto& [name, value] : element->fOtherHeaders) {
            if (HTTP::kHeaderNameEqualsComparer (name, xVersion)) {
                ++nVersions;
                version = value;
            }
        }
        EXPECT_EQ (nVersions, 1u); // the 304's, not beside the stored one
        EXPECT_EQ (version, "2"sv);
        // fresh by the 304's max-age, not the stored max-age=0
        optional<Time::DateTime> validUntil = element->IsValidUntil ();
        ASSERT_TRUE (validUntil.has_value ());
        EXPECT_TRUE (*validUntil > Time::DateTime::Now ());
    }

    /*
     *  What Lookup returns keeps the freshness the cache gave a response that says nothing of its own - its default TTL
     *  (Options::fDefaultResourceTTL).
     */
    GTEST_TEST (Foundation_IO_Network_Transfer, Cache_LookupKeepsDefaultTTL_)
    {
        Cache::Ptr cache = Cache::New ({.fDefaultResourceTTL = 300s});
        URI        site{"http://www.example.com"sv};
        Request    request;
        request.fMethod               = HTTP::Methods::kGet;
        request.fAuthorityRelativeURL = URI{"/a"sv};
        Cache::EvalContext context;
        EXPECT_FALSE (cache->OnBeforeFetch (&context, site, &request)); // nothing cached yet
        Response response{Memory::BLOB{}, HTTP::StatusCodes::kOK, Containers::Mapping<String, String>{}};
        cache->OnAfterFetch (context, &response);
        ASSERT_TRUE (context.fFullURI.has_value ());
        optional<Cache::Element> element = cache->Lookup (*context.fFullURI);
        ASSERT_TRUE (element.has_value ());
        optional<Time::DateTime> validUntil = element->IsValidUntil ();
        ASSERT_TRUE (validUntil.has_value ());
        EXPECT_TRUE (*validUntil > Time::DateTime::Now ());
    }

    /*
     *  HTTP header names are case-insensitive (RFC 9110, 5.1): a server may send "etag", "cache-control" or "content-type" - the
     *  same headers as ETag, Cache-Control and Content-Type
     */
    GTEST_TEST (Foundation_IO_Network_Transfer, HeaderNamesIgnoreCase_)
    {
        Containers::Mapping<String, String> headers{{"etag"sv, "\"v1\""sv}, {"cache-control"sv, "max-age=300"sv}, {"content-type"sv, "text/plain"sv}};
        Response response{Memory::BLOB{}, HTTP::StatusCodes::kOK, headers};
        EXPECT_EQ (response.GetHeaders ().LookupOne (String{HTTP::HeaderName::kETag}), "\"v1\""sv);
        EXPECT_TRUE (response.GetContentType () == InternetMediaType{"text/plain"sv});

        Cache::Element element{response};
        EXPECT_EQ (element.fETag.value_or (String{}), "v1"sv);
        optional<Time::DateTime> validUntil = element.IsValidUntil (); // by its max-age
        ASSERT_TRUE (validUntil.has_value ());
        EXPECT_TRUE (*validUntil > Time::DateTime::Now ());
    }

    /*
     *  A response's headers are whatever a server sent, so a malformed value - a Content-Type that is no media type - does not
     *  make the Response, or a question about it, throw: that header reads as absent, and the rest - a weak ETag among them - are kept
     */
    GTEST_TEST (Foundation_IO_Network_Transfer, ResponseWithMalformedHeader_)
    {
        Containers::Mapping<String, String> headers{
            {HTTP::HeaderName::kContentType, "not a media type"sv}, {HTTP::HeaderName::kETag, "W/\"v1\""sv}, {"X-Other"sv, "kept"sv}};
        optional<Response> response;
        EXPECT_NO_THROW (response.emplace (Memory::BLOB{}, HTTP::StatusCodes::kOK, headers));
        ASSERT_TRUE (response.has_value ());
        optional<InternetMediaType> contentType;
        EXPECT_NO_THROW (contentType = response->GetContentType ());
        EXPECT_FALSE (contentType.has_value ());
        EXPECT_EQ (response->GetHeaders ().LookupOne (String{HTTP::HeaderName::kETag}), "W/\"v1\""sv);
        EXPECT_EQ (response->GetHeaders ().LookupOne ("x-other"sv), "kept"sv);
    }

    /*
     *  A response's charset comes from its Content-Type's charset parameter
     */
    GTEST_TEST (Foundation_IO_Network_Transfer, ResponseCharset_)
    {
        Response response{Memory::BLOB{}, HTTP::StatusCodes::kOK,
                          Containers::Mapping<String, String>{{HTTP::HeaderName::kContentType, "text/plain; charset=utf-8"sv}}};
        EXPECT_EQ (response.GetCharset (), Characters::Charset{"utf-8"sv});
    }
}

namespace {
    namespace Test_7_TestWithConnectionPool_ {
        void SimpleGetFetch_T1 (function<Connection::Ptr (const URI& uriHint)> factory)
        {
            Debug::TraceContextBumper ctx{"{}::...SimpleGetFetch_T1"};
            for (URI u : initializer_list<URI>{URI{"http://httpbin.org/get"}, URI{"http://www.google.com"}, URI{"http://www.cnn.com"}}) {
                Connection::Ptr c = factory (u);
                Response        r = c.GET (u);
                EXPECT_TRUE (r.GetSucceeded ());
                EXPECT_TRUE (r.GetData ().size () > 1);
                Response r2           = c.GET (u);
                bool     wasFromCache = r2.GetHeaders ().LookupOne (Cache::Options::kCachedResultHeaderDefault).has_value ();
                EXPECT_TRUE (r.GetData () == r2.GetData () or not wasFromCache); // if not from cache, sources can give different answers
                DbgTrace ("2nd lookup ({}) wasFromCache={}"_f, Characters::ToString (u),
                          Characters::ToString (wasFromCache)); // cannot assert cuz some servers cachable, others not
            }
        }
        void DoRegressionTests_ForConnectionFactory_ (function<Connection::Ptr (const URI& uriHint)> factory)
        {
            SimpleGetFetch_T1 (factory);
            SimpleGetFetch_T1 (factory);
        }
    }
    GTEST_TEST (Foundation_IO_Network_Transfer, TestWithConnectionPool_)
    {
        Debug::TraceContextBumper ctx{"{}::TestWithConnectionPool_"};
        if (not DefaultConnectionHasTLS_ ()) {
            GTEST_SKIP () << "libcurl built without TLS: no https";
        }
        constexpr Activity kActivity_{"running TestWithConnectionPool_"sv};
        DeclareActivity    declareActivity{&kActivity_};
        using namespace Test_7_TestWithConnectionPool_;

        Cache::Ptr cache = Cache::New ({.fDefaultResourceTTL = 300s});

        try {
            ConnectionPool connectionPoolWithCache{ConnectionPool::Options{3, [&] () -> Connection::Ptr {
                                                                               Connection::Options connOpts = kDefaultTestOptions_;
                                                                               connOpts.fCache              = cache;
                                                                               return Connection::New (connOpts);
                                                                           }}};
            ConnectionPool connectionPoolWithoutCache{
                ConnectionPool::Options{3, [] () -> Connection::Ptr { return Connection::New (kDefaultTestOptions_); }}};

            DoRegressionTests_ForConnectionFactory_ (
                [&] (const URI& uriHint) -> Connection::Ptr { return connectionPoolWithoutCache.New (uriHint); });
            DoRegressionTests_ForConnectionFactory_ (
                [&] (const URI& uriHint) -> Connection::Ptr { return connectionPoolWithCache.New (uriHint); });
        }
        catch (const IO::Network::HTTP::Exception& e) {
            if (e.IsServerError () or e.GetStatus () == IO::Network::HTTP::StatusCodes::kTooManyRequests) {
                Stroika::Frameworks::Test::WarnTestIssue ("Ignoring {}"_f(e));
            }
            else {
                ReThrow ();
            }
        }
        catch (const system_error& e) {
            if (not IsTransientNetworkError_ (e)) {
                ReThrow (); // only a network failure (see IsTransientNetworkError_) is tolerated here - real errors must still fail the test
            }
            Stroika::Frameworks::Test::WarnTestIssue ("Ignoring {}"_f(e));
        }
        catch (const RequiredComponentMissingException&) {
#if !qStroika_HasComponent_libcurl && !qStroika_HasComponent_WinHTTP
            // OK to ignore. We don't wnat to call this failing a test, because there is nothing to fix.
            // This is more like the absence of a feature beacuse of the missing component.
            SkipTestPart ("no HTTP client built in (neither libcurl nor WinHTTP)");
#else
            ReThrow ();
#endif
        }
    }
}

namespace {
    // a Connection to nothing - enough to see what a ConnectionPool hands out, without a network or an HTTP client
    struct FakeConnectionRep_ : Connection::IRep {
        URI                         fSchemeAndAuthority;
        virtual Connection::Options GetOptions () const override
        {
            return {};
        }
        virtual URI GetSchemeAndAuthority () const override
        {
            return fSchemeAndAuthority;
        }
        virtual void SetSchemeAndAuthority (const URI& schemeAndAuthority) override
        {
            fSchemeAndAuthority = schemeAndAuthority;
        }
        virtual Time::DurationSeconds GetTimeout () const override
        {
            return 1s;
        }
        virtual void SetTimeout (Time::DurationSeconds) override
        {
        }
        virtual void Close () override
        {
        }
        virtual Response Send (const Request&) override
        {
            Execution::Throw (Execution::OperationNotSupportedException{"FakeConnectionRep_::Send"sv});
        }
    };
    GTEST_TEST (Foundation_IO_Network_Transfer, ConnectionPoolLimits_)
    {
        Debug::TraceContextBumper ctx{"{}::ConnectionPoolLimits_"};
        unsigned int              made    = 0; // called under the pool's lock
        auto                      factory = [&made] () -> Connection::Ptr {
            ++made;
            return Connection::Ptr{Memory::MakeSharedPtr<FakeConnectionRep_> ()};
        };
        {
            // with no limit given, as many as are asked for
            ConnectionPool            pool{ConnectionPool::Options{nullopt, factory}};
            optional<Connection::Ptr> a;
            optional<Connection::Ptr> b;
            EXPECT_NO_THROW (a = pool.New ()) << "no limit given, yet none handed out";
            EXPECT_NO_THROW (b = pool.New ());
            EXPECT_EQ (made, 2u);
        }
        made = 0;
        {
            // at its limit, New () waits for one to come back - and gets that one, not a new one
            ConnectionPool            pool{ConnectionPool::Options{1, factory}};
            optional<Connection::Ptr> first    = pool.New ();
            Thread::Ptr               giveBack = Thread::New (
                [&first] () {
                    Execution::Sleep (200ms);
                    first = nullopt;
                },
                Thread::eAutoStart);
            optional<Connection::Ptr> second;
            EXPECT_NO_THROW (second = pool.New (10s)) << "waited for none to come back";
            giveBack.Join ();
            EXPECT_EQ (made, 1u);
        }
        made = 0;
        {
            // and if none comes back in time, it waits that long, then throws timed_out - or, if asked, hands out one from outside
            ConnectionPool         pool{ConnectionPool::Options{1, factory}};
            Connection::Ptr        held  = pool.New ();
            Time::TimePointSeconds start = Time::GetTickCount ();
            try {
                [[maybe_unused]] Connection::Ptr c = pool.New (300ms);
                ADD_FAILURE () << "a second connection from a pool of one";
            }
            catch (const system_error& e) {
                EXPECT_TRUE (Execution::IsA (e, errc::timed_out)) << e.what ();
            }
            EXPECT_GE (Time::GetTickCount () - start, 250ms) << "did not wait";
            Connection::Ptr outside = pool.New (ConnectionPool::eAllocateGloballyIfTimeout, 100ms);
            EXPECT_EQ (made, 2u);
        }
    }
}

namespace {
    GTEST_TEST (Foundation_IO_Network_Transfer, ErrTest)
    {
        Debug::TraceContextBumper ctx{"{}::ErrTest"};
        if (not DefaultConnectionHasTLS_ ()) {
            GTEST_SKIP () << "libcurl built without TLS: no https";
        }
        constexpr Activity kActivity_{"running ErrTest"sv};
        DeclareActivity    declareActivity{&kActivity_};

        try {
            using namespace Memory;
            Connection::Ptr       conn = Connection::New ();
            [[maybe_unused]] auto r =
                conn.POST (URI{"https://oauth2.googleapis.com/token"}, TypedBLOB{"aaa=bbb"_blob, InternetMediaTypes::kWWWFormURLEncoded});
        }
        catch (const IO::Network::HTTP::Exception& e) {
            DbgTrace ("e={}"_f, e);
        }
        catch (const system_error& e) {
            if (not IsTransientNetworkError_ (e)) {
                ReThrow (); // only a network failure (see IsTransientNetworkError_) is tolerated here - real errors must still fail the test
            }
            Stroika::Frameworks::Test::WarnTestIssue ("Ignoring {}"_f(e));
        }
        catch (const RequiredComponentMissingException&) {
#if !qStroika_HasComponent_libcurl && !qStroika_HasComponent_WinHTTP
            // OK to ignore. We don't wnat to call this failing a test, because there is nothing to fix.
            // This is more like the absence of a feature beacuse of the missing component.
            SkipTestPart ("no HTTP client built in (neither libcurl nor WinHTTP)");
#else
            ReThrow ();
#endif
        }
    }

    /*
     *  A failed request's exception names it - but without the URL's query, or a password in its user info, where a
     *  request's secrets (an API key, a token, a password) usually go
     */
    GTEST_TEST (Foundation_IO_Network_Transfer, ErrorMessageMasksSecrets_)
    {
        Debug::TraceContextBumper ctx{"{}::ErrorMessageMasksSecrets_"};
        try {
            [[maybe_unused]] auto r = Connection::New (kDefaultTestOptions_).GET (URI{"http://user:PASSWORD@localhost:1/x?apiKey=SECRET"});
            GTEST_SKIP () << "something answered on localhost port 1";
        }
        catch (const RequiredComponentMissingException&) {
#if not qStroika_HasComponent_libcurl and not qStroika_HasComponent_WinHTTP
            SkipTestPart ("no HTTP client built in (neither libcurl nor WinHTTP)");
#else
            ReThrow ();
#endif
        }
        catch (...) {
            String message = Characters::ToString (current_exception ());
            EXPECT_TRUE (message.Contains ("http://user:*@localhost:1/x?apiKey=*"sv)) << message; // the request is named, its secrets masked
            EXPECT_FALSE (message.Contains ("SECRET"sv)) << message;
            EXPECT_FALSE (message.Contains ("PASSWORD"sv)) << message;
        }
    }

    /*
     *  Authentication::ToString masks its password and token by default (Characters::SensitiveData)
     */
    GTEST_TEST (Foundation_IO_Network_Transfer, AuthenticationToStringMasksSecrets_)
    {
        Connection::Options::Authentication userAndPassword{"Mr-Smith"sv, "Super-Secret"sv};
        EXPECT_TRUE (userAndPassword.ToString ().Contains ("Mr-Smith"sv)) << userAndPassword.ToString ();
        EXPECT_FALSE (userAndPassword.ToString ().Contains ("Super-Secret"sv)) << userAndPassword.ToString ();
        EXPECT_TRUE (userAndPassword.ToString (Characters::eShowSensitiveData).Contains ("Super-Secret"sv));
        Connection::Options::Authentication token{"Bearer TOKEN"sv};
        EXPECT_FALSE (Characters::ToString (token).Contains ("TOKEN"sv)) << Characters::ToString (token);
        EXPECT_TRUE (Characters::ToString (token, Characters::eShowSensitiveData).Contains ("TOKEN"sv));
    }
}

namespace {
    /*
     *  Pins the libcurl end of the error_code -> exception contract. Deliberately needs NO network: what is
     *  being tested is the CATEGORY's mapping onto std::errc, which is what lets a libcurl error answer to a
     *  portable condition test.
     *
     *  This is the regression test for the defect that cost two release-validation re-runs in 3.0d24.
     *  CURLE_OPERATION_TIMEDOUT surfaced as a system_error in libcurl's own category, so the timeout tolerance
     *  elsewhere in THIS file - which caught Execution::TimeOutException - never matched it, and the runs
     *  failed on an unreachable www.cnn.com rather than warning. @see Execution::ThrowError.
     */
    GTEST_TEST (Foundation_IO_Network_Transfer, LibCurlErrors_MapOntoPortableConditions_)
    {
        Debug::TraceContextBumper ctx{"LibCurlErrors_MapOntoPortableConditions_"};
#if qStroika_HasComponent_libcurl
        // the category must map libcurl's own numbering onto the portable conditions ...
        EXPECT_TRUE ((error_code{CURLE_OPERATION_TIMEDOUT, LibCurl::error_category ()} == errc::timed_out));
        EXPECT_TRUE ((error_code{CURLE_OUT_OF_MEMORY, LibCurl::error_category ()} == errc::not_enough_memory));
        // ... including the network failures a caller may want to treat as transient (@see IsTransientNetworkError_)
        EXPECT_TRUE ((error_code{CURLE_SEND_ERROR, LibCurl::error_category ()} == errc::io_error));
        EXPECT_TRUE ((error_code{CURLE_RECV_ERROR, LibCurl::error_category ()} == errc::io_error));
        EXPECT_TRUE ((error_code{CURLE_GOT_NOTHING, LibCurl::error_category ()} == errc::connection_reset));
        EXPECT_TRUE ((error_code{CURLE_COULDNT_CONNECT, LibCurl::error_category ()} == errc::connection_refused));
        EXPECT_TRUE ((error_code{CURLE_COULDNT_RESOLVE_HOST, LibCurl::error_category ()} == errc::no_such_device)); // as DNS maps EAI_NONAME
        EXPECT_TRUE ((error_code{CURLE_COULDNT_RESOLVE_PROXY, LibCurl::error_category ()} == errc::no_such_device));
        EXPECT_TRUE ((error_code{CURLE_PARTIAL_FILE, LibCurl::error_category ()} == errc::io_error));
        EXPECT_TRUE ((error_code{CURLE_AGAIN, LibCurl::error_category ()} == errc::resource_unavailable_try_again));
        // ... and the rest of what has a sensible portable meaning
        EXPECT_TRUE ((error_code{CURLE_UNSUPPORTED_PROTOCOL, LibCurl::error_category ()} == errc::protocol_not_supported));
        EXPECT_TRUE ((error_code{CURLE_NOT_BUILT_IN, LibCurl::error_category ()} == errc::not_supported));
        EXPECT_TRUE ((error_code{CURLE_URL_MALFORMAT, LibCurl::error_category ()} == errc::invalid_argument));
        EXPECT_TRUE ((error_code{CURLE_BAD_FUNCTION_ARGUMENT, LibCurl::error_category ()} == errc::invalid_argument));
        EXPECT_TRUE ((error_code{CURLE_WEIRD_SERVER_REPLY, LibCurl::error_category ()} == errc::protocol_error));
        EXPECT_TRUE ((error_code{CURLE_PEER_FAILED_VERIFICATION, LibCurl::error_category ()} == errc::protocol_error));
        EXPECT_TRUE ((error_code{CURLE_REMOTE_ACCESS_DENIED, LibCurl::error_category ()} == errc::permission_denied));
        EXPECT_TRUE ((error_code{CURLE_REMOTE_FILE_NOT_FOUND, LibCurl::error_category ()} == errc::no_such_file_or_directory));
        EXPECT_TRUE ((error_code{CURLE_FILESIZE_EXCEEDED, LibCurl::error_category ()} == errc::file_too_large));
        EXPECT_TRUE ((error_code{CURLE_WRITE_ERROR, LibCurl::error_category ()} == errc::io_error));
        EXPECT_TRUE ((error_code{CURLE_READ_ERROR, LibCurl::error_category ()} == errc::io_error));
        EXPECT_TRUE ((error_code{CURLE_ABORTED_BY_CALLBACK, LibCurl::error_category ()} == errc::operation_canceled));

        // ... and throwing one must surface as something a caller can test portably, WITHOUT knowing it came
        // from libcurl. Note e.code () still reports the original libcurl code and category.
        try {
            ThrowError (error_code{CURLE_OPERATION_TIMEDOUT, LibCurl::error_category ()});
            EXPECT_TRUE (false);
        }
        catch (const system_error& e) {
            EXPECT_TRUE (Execution::IsA (e, errc::timed_out));
            EXPECT_TRUE (e.code ().value () == CURLE_OPERATION_TIMEDOUT);
            EXPECT_TRUE (e.code ().category () == LibCurl::error_category ());
        }
        catch (...) {
            EXPECT_TRUE (false);
        }

        // out-of-memory promotes clear out of the system_error hierarchy - see the ThrowError promotion table
        try {
            ThrowError (error_code{CURLE_OUT_OF_MEMORY, LibCurl::error_category ()});
            EXPECT_TRUE (false);
        }
        catch (const bad_alloc&) {
            // Good
        }
        catch (...) {
            EXPECT_TRUE (false);
        }

        // an unmapped libcurl code must NOT masquerade as a timeout (or as any of the network failures above)
        EXPECT_FALSE ((error_code{CURLE_TOO_MANY_REDIRECTS, LibCurl::error_category ()} == errc::timed_out));
        EXPECT_FALSE ((error_code{CURLE_TOO_MANY_REDIRECTS, LibCurl::error_category ()} == errc::io_error));
        EXPECT_FALSE ((error_code{CURLE_UNSUPPORTED_PROTOCOL, LibCurl::error_category ()} == errc::timed_out));
#else
        GTEST_SKIP () << "libcurl not built in - these are its error codes";
#endif
    }
}

namespace {
    /*
     *  A transfer waiting on a server that never answers ends once its thread is aborted - not only when it times out
     */
    GTEST_TEST (Foundation_IO_Network_Transfer, AbortWhileWaiting_)
    {
        Debug::TraceContextBumper ctx{"AbortWhileWaiting_"};
#if qStroika_HasComponent_libcurl or qStroika_HasComponent_WinHTTP
        auto check = [] (Connection::Ptr c) {
            ConnectionOrientedMasterSocket::Ptr listener = ConnectionOrientedMasterSocket::New (SocketAddress::INET, Socket::STREAM);
            listener.Bind (SocketAddress{V4::kLocalhost, 0});
            listener.Listen (5); // never accepted: the connection is made (from the backlog), and the request sent, but never answered
            c.SetSchemeAndAuthority (URI{"http://127.0.0.1:{}"_f(listener.GetLocalAddress ()->GetPort ())});
            c.SetTimeout (20s);
            Thread::Ptr t = Thread::New ([&] () { (void)c.GET (URI{"/"sv}); }, Thread::eAutoStart);
            Execution::Sleep (500ms); // for it to be waiting for the answer
            Time::TimePointSeconds abortedAt = Time::GetTickCount ();
            t.Abort ();
            EXPECT_TRUE (t.WaitForDoneUntilQuietly (abortedAt + 30s));
            EXPECT_LT (Time::GetTickCount () - abortedAt, 10s) << "the abort waited for the transfer's timeout";
        };
#if qStroika_HasComponent_libcurl
        check (LibCurl::Connection::New (kDefaultTestOptions_));
#endif
#if qStroika_HasComponent_WinHTTP
        check (WinHTTP::Connection::New (kDefaultTestOptions_));
#endif
#else
        GTEST_SKIP () << "no HTTP client built in (neither libcurl nor WinHTTP)";
#endif
    }
}

namespace {
    /*
     *  A connection's timeout bounds the whole Send - the wait for the answer too, so a server that never answers is given up
     *  on once it passes. Before Stroika v3.0d26 WinHTTP's was checked only between reads of the answer's body, so the wait
     *  for an answer lasted WinHTTP's own receive timeout, 30 seconds.
     */
    GTEST_TEST (Foundation_IO_Network_Transfer, TimeoutBoundsTheWaitForAnAnswer_)
    {
        Debug::TraceContextBumper           ctx{"TimeoutBoundsTheWaitForAnAnswer_"};
        ConnectionOrientedMasterSocket::Ptr listener = ConnectionOrientedMasterSocket::New (SocketAddress::INET, Socket::STREAM);
        listener.Bind (SocketAddress{V4::kLocalhost, 0});
        listener.Listen (5); // never accepted: the connection is made (from the backlog), and the request sent, but never answered
        [[maybe_unused]] auto check = [&] (Connection::Ptr c) {
            c.SetSchemeAndAuthority (URI{"http://127.0.0.1:{}"_f(listener.GetLocalAddress ()->GetPort ())});
            c.SetTimeout (1s);
            Time::TimePointSeconds startedAt = Time::GetTickCount ();
            try {
                (void)c.GET (URI{"/"sv});
                ADD_FAILURE () << "a server that never answers answered";
            }
            catch (...) {
                EXPECT_TRUE (Execution::IsA (current_exception (), errc::timed_out)) << "{}"_f(current_exception ());
            }
            EXPECT_LT (Time::GetTickCount () - startedAt, 10s) << "the timeout did not bound the wait for the answer";
        };
#if qStroika_HasComponent_libcurl
        check (LibCurl::Connection::New (kDefaultTestOptions_));
#endif
#if qStroika_HasComponent_WinHTTP
        check (WinHTTP::Connection::New (kDefaultTestOptions_));
#endif
#if not qStroika_HasComponent_libcurl and not qStroika_HasComponent_WinHTTP
        GTEST_SKIP () << "no HTTP client built in";
#endif
    }
}

namespace {
    /*
     *  A server on loopback answering each request with its method, a newline, and its body - one request to a connection.
     *  With fEchoHeaders, it answers instead with the request's header block (its request line, then each header line, each
     *  ending in CRLF); fExtraResponseHeaders (lines, each ending in CRLF) go in each response's header.
     */
    struct EchoMethodAndBodyServer_ {
        ConnectionOrientedMasterSocket::Ptr fListener{[] () {
            ConnectionOrientedMasterSocket::Ptr l = ConnectionOrientedMasterSocket::New (SocketAddress::INET, Socket::STREAM);
            l.Bind (SocketAddress{V4::kLocalhost, 0});
            l.Listen (5);
            return l;
        }()};
        URI                                 fSite{"http://127.0.0.1:{}"_f(fListener.GetLocalAddress ()->GetPort ())};
        bool                                fEchoHeaders{false};
        string                              fExtraResponseHeaders;
        static void Serve_ (const ConnectionOrientedMasterSocket::Ptr& listener, bool echoHeaders, const string& extraResponseHeaders)
        {
            while (true) {
                Thread::CheckForInterruption ();
                // accept only once a request is waiting: a thread blocked in Accept cannot be aborted on Windows
                if (WaitForIOReady<ConnectionOrientedMasterSocket::Ptr>{listener}.WaitQuietly (100ms).empty ()) {
                    continue;
                }
                ConnectionOrientedStreamSocket::Ptr s = listener.Accept ();
                string                              request;
                byte                                buf[4096];
                auto                                readMore = [&] () {
                    span<byte> got = s.Read (span{buf});
                    request.append (reinterpret_cast<const char*> (got.data ()), got.size ());
                    return not got.empty ();
                };
                while (request.find ("\r\n\r\n") == string::npos and readMore ()) {
                }
                const size_t headersEnd = request.find ("\r\n\r\n");
                if (headersEnd == string::npos) {
                    continue;
                }
                size_t length = 0;
                for (const string& h : {"\r\nContent-Length:"s, "\r\ncontent-length:"s}) {
                    if (size_t at = request.find (h); at != string::npos and at < headersEnd) {
                        length = static_cast<size_t> (std::stoul (request.substr (at + h.size ())));
                    }
                }
                while (request.size () < headersEnd + 4 + length and readMore ()) {
                }
                const string answer = echoHeaders ? request.substr (0, headersEnd + 2)
                                                  : request.substr (0, request.find (' ')) + "\n" + request.substr (headersEnd + 4, length);
                const string response = "HTTP/1.1 200 OK\r\nContent-Type: text/plain\r\n" + extraResponseHeaders +
                                        "Content-Length: " + std::to_string (answer.size ()) + "\r\nConnection: close\r\n\r\n" + answer;
                s.Write (as_bytes (span{response}));
                s.Close ();
            }
        }
#if qCompilerAndStdLib_lambda_initcapture_in_dmi_aggregate_init_leaks_Buggy
        Thread::CleanupPtr fServer{Thread::CleanupPtr::eAbortBeforeWaiting,
                                   Thread::New ([this] () { Serve_ (fListener, fEchoHeaders, fExtraResponseHeaders); }, Thread::eAutoStart)};
#else
        Thread::CleanupPtr fServer{
            Thread::CleanupPtr::eAbortBeforeWaiting,
            Thread::New ([listener = fListener, echoHeaders = fEchoHeaders,
                          extraResponseHeaders = fExtraResponseHeaders] () { Serve_ (listener, echoHeaders, extraResponseHeaders); },
                         Thread::eAutoStart)};
#endif
    };

    /*
     *  GetTimeout says what SetTimeout set - kInfinity until then - and a transfer works under each. Before Stroika v3.0d26
     *  libcurl's GetTimeout was not implemented (an assertion failed), and its SetTimeout (kInfinity) converted infinity to
     *  an int.
     */
    GTEST_TEST (Foundation_IO_Network_Transfer, GetTimeoutSaysWhatSetTimeoutSet_)
    {
        Debug::TraceContextBumper ctx{"GetTimeoutSaysWhatSetTimeoutSet_"};
#if not qStroika_HasComponent_libcurl and not qStroika_HasComponent_WinHTTP
        GTEST_SKIP () << "no HTTP client built in (neither libcurl nor WinHTTP)";
#endif
        EchoMethodAndBodyServer_ server;
        [[maybe_unused]] auto    check = [&] (Connection::Ptr c) {
            c.SetSchemeAndAuthority (server.fSite);
            EXPECT_TRUE (c.GetTimeout () == Time::kInfinity);
            c.SetTimeout (30s);
            EXPECT_TRUE (c.GetTimeout () == 30s);
            EXPECT_EQ (c.GET (URI{"/"sv}).GetData ().As<string> (), "GET\n");
            c.SetTimeout (Time::kInfinity);
            EXPECT_TRUE (c.GetTimeout () == Time::kInfinity);
            EXPECT_EQ (c.GET (URI{"/"sv}).GetData ().As<string> (), "GET\n");
        };
#if qStroika_HasComponent_libcurl
        check (LibCurl::Connection::New (kDefaultTestOptions_));
#endif
#if qStroika_HasComponent_WinHTTP
        check (WinHTTP::Connection::New (kDefaultTestOptions_));
#endif
    }

    /*
     *  A request whose method is neither GET, POST nor PUT - UPnP's NOTIFY, say - sends its body too, and the connection's next
     *  request is sent with its own method. Before Stroika v3.0d25 libcurl's sent no body (so a GENA NOTIFY arrived empty), and
     *  sent the next GET by the name of the method before it; WinHTTP's did both right.
     */
    GTEST_TEST (Foundation_IO_Network_Transfer, OtherMethodsSendTheirBody_)
    {
        Debug::TraceContextBumper ctx{"OtherMethodsSendTheirBody_"};
#if not qStroika_HasComponent_libcurl and not qStroika_HasComponent_WinHTTP
        GTEST_SKIP () << "no HTTP client built in (neither libcurl nor WinHTTP)";
#endif
        EchoMethodAndBodyServer_ server;
        [[maybe_unused]] auto    check = [&] (Connection::Ptr c) {
            using namespace Memory::Literals;
            c.SetSchemeAndAuthority (server.fSite);
            Request notify;
            notify.fMethod               = "NOTIFY"sv;
            notify.fAuthorityRelativeURL = URI{"/events"sv};
            notify.fOverrideHeaders = HTTP::Headers{Containers::Mapping<String, String>{{HTTP::HeaderName::kContentType, "text/xml"sv}}};
            notify.fData            = "<e:propertyset/>"_blob;
            EXPECT_EQ (c.Send (notify).GetData ().As<string> (), "NOTIFY\n<e:propertyset/>");
            EXPECT_EQ (c.GET (URI{"/after"sv}).GetData ().As<string> (), "GET\n"); // the same connection's next request: a GET
        };
#if qStroika_HasComponent_libcurl
        check (LibCurl::Connection::New (kDefaultTestOptions_));
#endif
#if qStroika_HasComponent_WinHTTP
        check (WinHTTP::Connection::New (kDefaultTestOptions_));
#endif
    }

    /*
     *  A request with no body is still sent by its own method: a PUT with none is a PUT. Before Stroika v3.0d25 libcurl's went out
     *  as a GET - CURLOPT_UPLOAD 0 means 'not an upload', leaving the handle its default method; WinHTTP's was right.
     */
    GTEST_TEST (Foundation_IO_Network_Transfer, MethodsWithNoBody_)
    {
        Debug::TraceContextBumper ctx{"MethodsWithNoBody_"};
#if not qStroika_HasComponent_libcurl and not qStroika_HasComponent_WinHTTP
        GTEST_SKIP () << "no HTTP client built in (neither libcurl nor WinHTTP)";
#endif
        EchoMethodAndBodyServer_ server;
        [[maybe_unused]] auto    check = [&] (Connection::Ptr c) {
            using namespace Memory::Literals;
            c.SetSchemeAndAuthority (server.fSite);
            auto sent = [&] (const String& method, const Memory::BLOB& body) {
                Request r;
                r.fMethod               = method;
                r.fAuthorityRelativeURL = URI{"/x"sv};
                r.fData                 = body;
                return c.Send (r).GetData ().As<string> ();
            };
            EXPECT_EQ (sent (IO::Network::HTTP::Methods::kPut, {}), "PUT\n");
            EXPECT_EQ (sent (IO::Network::HTTP::Methods::kPut, "hi"_blob), "PUT\nhi"); // with one, as before
            EXPECT_EQ (sent (IO::Network::HTTP::Methods::kDelete, {}), "DELETE\n");
            EXPECT_EQ (sent (IO::Network::HTTP::Methods::kPost, {}), "POST\n");
            EXPECT_EQ (sent (IO::Network::HTTP::Methods::kGet, {}), "GET\n"); // the connection's next request: not still an upload
        };
#if qStroika_HasComponent_libcurl
        check (LibCurl::Connection::New (kDefaultTestOptions_));
#endif
#if qStroika_HasComponent_WinHTTP
        check (WinHTTP::Connection::New (kDefaultTestOptions_));
#endif
    }

    // the values of the header lines of this name - compared ignoring case - in a request's header block, as
    // EchoMethodAndBodyServer_'s fEchoHeaders answers it
    std::vector<string> HeaderValues_ (const string& headerBlock, std::string_view name)
    {
        auto equalsIgnoringCase = [] (std::string_view a, std::string_view b) {
            return a.size () == b.size () and std::equal (a.begin (), a.end (), b.begin (), [] (char x, char y) {
                       return std::tolower (static_cast<unsigned char> (x)) == std::tolower (static_cast<unsigned char> (y));
                   });
        };
        std::vector<string> result;
        // each header line follows a CRLF: the first line is the request line
        for (size_t at = headerBlock.find ("\r\n"); at != string::npos and at + 2 < headerBlock.size ();) {
            size_t           lineEnd = headerBlock.find ("\r\n", at + 2);
            std::string_view line{headerBlock.data () + at + 2, (lineEnd == string::npos ? headerBlock.size () : lineEnd) - (at + 2)};
            if (size_t colon = line.find (':'); colon != std::string_view::npos and equalsIgnoringCase (line.substr (0, colon), name)) {
                std::string_view value = line.substr (colon + 1);
                while (not value.empty () and value.front () == ' ') {
                    value.remove_prefix (1);
                }
                result.emplace_back (value);
            }
            at = lineEnd;
        }
        return result;
    }

    /*
     *  Header names compare ignoring case in a request too (RFC 9110, 5.1): a Content-Type set under another case of the name is
     *  found, and replaced - however fOverrideHeaders got it
     */
    GTEST_TEST (Foundation_IO_Network_Transfer, RequestHeaderNamesIgnoreCase_)
    {
        auto check = [] (Request request) {
            EXPECT_TRUE (request.GetContentType () == InternetMediaType{"text/plain"sv});
            request.SetContentType (InternetMediaType{"application/json"sv});
            EXPECT_EQ (request.fOverrideHeaders.LookupAll (String{HTTP::HeaderName::kContentType}).size (), 1u);
            size_t nHeaders = request.fOverrideHeaders.As<Containers::Collection<Common::KeyValuePair<String, String>>> ().size ();
            EXPECT_EQ (nHeaders, 1u); // the one Content-Type, and nothing else
            EXPECT_TRUE (request.GetContentType () == InternetMediaType{"application/json"sv});
        };
        {
            Request request;
            request.fOverrideHeaders.Add (String{"content-type"sv}, String{"text/plain"sv});
            check (request);
        }
        {
            Request request;
            request.fOverrideHeaders = HTTP::Headers{Containers::Mapping<String, String>{{"content-type"sv, "text/plain"sv}}};
            check (request);
        }
    }

    /*
     *  And so on the wire: a caller's "content-type" and the one its body's type sets go as one Content-Type (the body's), and a
     *  caller's "user-agent" as the one User-Agent
     */
    GTEST_TEST (Foundation_IO_Network_Transfer, RequestHeaderNamesIgnoreCaseOnTheWire_)
    {
        Debug::TraceContextBumper ctx{"RequestHeaderNamesIgnoreCaseOnTheWire_"};
#if not qStroika_HasComponent_libcurl and not qStroika_HasComponent_WinHTTP
        GTEST_SKIP () << "no HTTP client built in (neither libcurl nor WinHTTP)";
#endif
        EchoMethodAndBodyServer_ server{.fEchoHeaders = true};
        [[maybe_unused]] auto    check = [&] (Connection::Ptr c) {
            using namespace Memory::Literals;
            c.SetSchemeAndAuthority (server.fSite);
            string sent = c.POST (URI{"/x"sv}, TypedBLOB{.fData = "{}"_blob, .fType = InternetMediaType{"application/json"sv}},
                                  Containers::Mapping<String, String>{{"content-type"sv, "text/plain"sv}})
                              .GetData ()
                              .As<string> ();
            EXPECT_EQ (HeaderValues_ (sent, HTTP::HeaderName::kContentType), (std::vector<string>{"application/json"})) << sent;
            sent = c.GET (URI{"/y"sv}, Containers::Mapping<String, String>{{"user-agent"sv, "probe"sv}}).GetData ().As<string> ();
            EXPECT_EQ (HeaderValues_ (sent, HTTP::HeaderName::kUserAgent), (std::vector<string>{"probe"})) << sent;
        };
#if qStroika_HasComponent_libcurl
        check (LibCurl::Connection::New (kDefaultTestOptions_));
#endif
#if qStroika_HasComponent_WinHTTP
        check (WinHTTP::Connection::New (kDefaultTestOptions_));
#endif
    }

    /*
     *  A request goes to the URL given: its path and query as percent-encoded as that was - neither decoded nor encoded again - so
     *  the server reads the path, and the query's fields, as they were meant
     */
    GTEST_TEST (Foundation_IO_Network_Transfer, RequestURLPercentEncoded_)
    {
        Debug::TraceContextBumper ctx{"RequestURLPercentEncoded_"};
#if not qStroika_HasComponent_libcurl and not qStroika_HasComponent_WinHTTP
        GTEST_SKIP () << "no HTTP client built in (neither libcurl nor WinHTTP)";
#endif
        EchoMethodAndBodyServer_ server{.fEchoHeaders = true};
        [[maybe_unused]] auto    check = [&] (Connection::Ptr c) {
            c.SetSchemeAndAuthority (server.fSite);
            for (const string& target : {"/a%20page?name=%C3%A9&x=a%26b"s, "/what%3F%23?q=a+b%2Bc&r=100%25"s, "/caf%C3%A9"s}) {
                string sent = c.GET (server.fSite.Combine (URI{target})).GetData ().As<string> ();
                EXPECT_EQ (sent.substr (0, sent.find ("\r\n")), "GET " + target + " HTTP/1.1");
            }
        };
#if qStroika_HasComponent_libcurl
        check (LibCurl::Connection::New (kDefaultTestOptions_));
#endif
#if qStroika_HasComponent_WinHTTP
        check (WinHTTP::Connection::New (kDefaultTestOptions_));
#endif
    }

    /*
     *  A connection with a cache asks for a stale response only if it changed: its second GET of a URL whose response had an
     *  ETag (and no expiry - so stale at once) sends If-None-Match with it (RFC 9111, 4.3.1)
     */
    GTEST_TEST (Foundation_IO_Network_Transfer, CacheRevalidates_)
    {
        Debug::TraceContextBumper ctx{"CacheRevalidates_"};
#if not qStroika_HasComponent_libcurl and not qStroika_HasComponent_WinHTTP
        GTEST_SKIP () << "no HTTP client built in (neither libcurl nor WinHTTP)";
#endif
        EchoMethodAndBodyServer_ server{.fEchoHeaders = true, .fExtraResponseHeaders = "ETag: \"v1\"\r\n"};
        [[maybe_unused]] auto    withCache = [] () {
            Connection::Options o = kDefaultTestOptions_;
            o.fCache              = Cache::New (); // each connection its own, so neither sees what the other cached
            return o;
        };
        [[maybe_unused]] auto check = [&] (Connection::Ptr c) {
            c.SetSchemeAndAuthority (server.fSite);
            (void)c.GET (URI{"/cached"sv});
            string sent = c.GET (URI{"/cached"sv}).GetData ().As<string> ();
            EXPECT_EQ (HeaderValues_ (sent, HTTP::HeaderName::kIfNoneMatch), (std::vector<string>{"\"v1\""})) << sent;
        };
#if qStroika_HasComponent_libcurl
        check (LibCurl::Connection::New (withCache ()));
#endif
#if qStroika_HasComponent_WinHTTP
        check (WinHTTP::Connection::New (withCache ()));
#endif
    }
}

namespace {
    /*
     *  A username and password sent proactively go as HTTP Basic authentication (RFC 7617): "Basic ", then the base64 of
     *  username:password, on one line - the Authorization header's value, which each Connection sends as is. Before Stroika
     *  v3.0d25 it was the base64 alone, with a CRLF every 76 characters, so long credentials broke the header too.
     */
    GTEST_TEST (Foundation_IO_Network_Transfer, BasicAuthentication_)
    {
        Debug::TraceContextBumper ctx{"BasicAuthentication_"};
        using Authentication        = Connection::Options::Authentication;
        constexpr auto kProactively = Authentication::Options::eProactivelySendAuthentication;
        EXPECT_EQ ((Authentication{"Aladdin"sv, "open sesame"sv, kProactively}.GetAuthToken ()), "Basic QWxhZGRpbjpvcGVuIHNlc2FtZQ=="sv); // RFC 7617's example
        // an API token as the password, say: base64 longer than 76 characters
        const String password = "0123456789abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789abcdefghij"sv;
        const String token    = Authentication{"someone"sv, password, kProactively}.GetAuthToken ();
        EXPECT_FALSE (token.Contains ("\r"sv) or token.Contains ("\n"sv)) << token.AsNarrowSDKString ();
        ASSERT_TRUE (token.StartsWith ("Basic "sv)) << token.AsNarrowSDKString ();
        EXPECT_EQ (Cryptography::Encoding::Algorithm::Base64::Decode (token.SubString (6)).As<string> (), "someone:" + password.AsUTF8<string> ());
    }
}

#endif

int main (int argc, const char* argv[])
{
    Test::Setup (argc, argv);
#if qStroika_HasComponent_googletest
    return RUN_ALL_TESTS ();
#else
    cerr << "[  SKIPPED ] every test - Stroika regression tests require building with google test feature" << endl;
#endif
}
