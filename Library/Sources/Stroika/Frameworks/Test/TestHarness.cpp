/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#include "Stroika/Foundation/StroikaPreComp.h"

#include <cstdlib>
#include <iostream>
#if qStroika_Platform_POSIX
#include <cerrno>
#include <signal.h>
#include <sys/resource.h>
#include <unistd.h>
#elif qStroika_Platform_Windows
#include <io.h>
#endif

#include "Stroika/Foundation/Characters/CodePage.h"
#include "Stroika/Foundation/Characters/Format.h"
#include "Stroika/Foundation/Characters/ToString.h"
#include "Stroika/Foundation/Containers/Common.h"
#include "Stroika/Foundation/Debug/Assertions.h"
#include "Stroika/Foundation/Debug/BackTrace.h"
#include "Stroika/Foundation/Debug/Debugger.h"
#include "Stroika/Foundation/Debug/Fatal.h"
#include "Stroika/Foundation/Debug/Trace.h"
#include "Stroika/Foundation/Execution/Exceptions.h"
#include "Stroika/Foundation/Execution/SignalHandlers.h"
#include "Stroika/Foundation/Execution/Sleep.h"
#include "Stroika/Foundation/Execution/Thread.h"
#include "Stroika/Foundation/Execution/WaitForIOReady.h"
#include "Stroika/Foundation/Time/Realtime.h"

#include "TestHarness.h"

using namespace Stroika::Foundation;
using namespace Stroika::Frameworks;

using namespace Stroika::Foundation::Characters::Literals;

using namespace Stroika::Frameworks::Test;

namespace {
    // These handlers replace Stroika's defaults - why, and how they differ: Setup's docs (TestHarness.h)

    // A failed assertion or fatal error ends the test here. On POSIX by abort (), as assert does - so a core file, where the
    // environment allows one, shows the state at the failure. On Windows by _Exit (1): no core files there (a crash dump comes from
    // Windows Error Reporting), and a Debug build's abort () would stop an unattended run with a dialog
    [[noreturn]] void FailTest_ () noexcept
    {
#if qStroika_Platform_POSIX
        abort ();
#else
        _Exit (EXIT_FAILURE);
#endif
    }

    /*
     *  Every message the harness writes to stderr goes through here, as UTF-8 text. Not through cerr and wcerr: both write to C's
     *  stderr, whose orientation (narrow or wide) the first write fixes - with glibc, once anything has been written to wcerr, cerr
     *  writes nothing (as of glibc 2.43) - so a test that printed a warning would lose the "FAILED: SIGNAL= ..." line of its crash.
     *  A raw write () to the file descriptor has no orientation, and is async-signal-safe, as the signal handlers need (they
     *  accept formatting their text, which is not: @see TimeLimitSignalHandler_). RunTest and Build/Scripts/RegressionTests look
     *  for lines starting "FAILED: ", so a failure's line must keep that start.
     */
    void WriteToStderr_ (string_view utf8Text) noexcept
    {
        while (not utf8Text.empty ()) {
#if qStroika_Platform_POSIX
            ssize_t written = ::write (STDERR_FILENO, utf8Text.data (), utf8Text.size ());
            if (written < 0 and errno == EINTR) {
                continue;
            }
#elif qStroika_Platform_Windows
            int written = ::_write (2, utf8Text.data (), static_cast<unsigned int> (min<size_t> (utf8Text.size (), 1u << 20)));
#endif
            if (written <= 0) {
                return; // nowhere to say it
            }
            utf8Text.remove_prefix (static_cast<size_t> (written)); // a write to a pipe may take only part of it
        }
    }
    /*
     *  Writes a line, formatted here, inside the try: the handlers calling this are noexcept, so a failure to make the text (out of
     *  memory, or a std::format_error) must cost only the message - not end the test with std::terminate ().
     */
    template <Characters::IFormatLiteral FORMAT_LITERAL, typename... ARGS>
    void WriteLineToStderr_ (const FORMAT_LITERAL& format, ARGS&&... args) noexcept
    {
        try {
            Characters::String line = Characters::Format (format, forward<ARGS> (args)...);
            WriteToStderr_ (line.AsUTF8<string> () + "\n");
        }
        catch (...) {
            // nothing better to do
        }
    }
    void ASSERT_HANDLER_ (const wchar_t* assertCategory, const wchar_t* assertionText, const wchar_t* fileName, int lineNum, const wchar_t* functionName) noexcept
    {
        if (assertCategory == nullptr) {
            assertCategory = L"Unknown assertion";
        }
        if (assertionText == nullptr) {
            assertionText = L"";
        }
        if (fileName == nullptr) {
            fileName = L"";
        }
        if (functionName == nullptr) {
            functionName = L"";
        }
        WriteLineToStderr_ ("FAILED: {}; {};{};{}: {}"_f, assertCategory, assertionText, functionName, fileName, lineNum);
        DbgTrace ("FAILED: {}; {}; {}; {}; {}"_f, assertCategory, assertionText, functionName, fileName, lineNum);

        Debug::DropIntoDebuggerIfPresent ();

        FailTest_ ();
    }
    void WEAK_ASSERT_HANDLER_ (const wchar_t* assertCategory, const wchar_t* assertionText, const wchar_t* fileName, int lineNum,
                               const wchar_t* functionName) noexcept
    {
        if (assertCategory == nullptr) {
            assertCategory = L"Unknown assertion";
        }
        if (assertionText == nullptr) {
            assertionText = L"";
        }
        if (fileName == nullptr) {
            fileName = L"";
        }
        if (functionName == nullptr) {
            functionName = L"";
        }
        WriteLineToStderr_ ("WARNING: weak assertion  {}; {};{};{}: {}"_f, assertCategory, assertionText, functionName, fileName, lineNum);
        DbgTrace ("WARNING: weak assertion  {}; {}; {}; {}; {}"_f, assertCategory, assertionText, functionName, fileName, lineNum);
    }
    void FatalErrorHandler_ (const Characters::SDKChar* msg) noexcept
    {
        WriteLineToStderr_ ("FAILED: {}"_f, Characters::String::FromSDKString (msg));
        Debug::DropIntoDebuggerIfPresent ();
        FailTest_ ();
    }
    void FatalSignalHandler_ (Execution::SignalID signal) noexcept
    {
        WriteLineToStderr_ ("FAILED: SIGNAL= {}"_f, Execution::SignalToName (signal));
        DbgTrace ("FAILED: SIGNAL= {}"_f, Execution::SignalToName (signal));
        Debug::DropIntoDebuggerIfPresent ();
#if qStroika_Platform_POSIX
        // Die of the signal, as with no handler, so a core file - where the environment allows one - shows the crash itself: the
        // signal stays blocked while this runs, so the raise arrives as this returns
        (void)::signal (signal, SIG_DFL);
        (void)::raise (signal);
#else
        FailTest_ ();
#endif
    }
#if qStroika_Platform_POSIX
    /*
     *  Tests/Scripts/RunTest stops a test still running at its time limit with SIGTERM. This says where the test was - the
     *  googletest test it was running, and the stack of the thread the signal interrupted (usually the main thread, which runs
     *  the tests) - then ends the test by abort (), as a failure does: so a core file, where the environment allows one, shows
     *  every thread. SIGTERM's own default action writes none.
     *
     *  Like FatalSignalHandler_, it is not async-signal-safe - googletest takes a lock to name the running test, and the
     *  backtrace allocates memory - which is accepted for a process about to die: should either deadlock, RunTest's SIGKILL, 30
     *  seconds later, ends the test. It prints no "FAILED: " line, as RunTest reports the failure - the time limit - itself.
     */
    void TimeLimitSignalHandler_ (Execution::SignalID signal) noexcept
    {
        string where = "outside any test";
#if qStroika_HasComponent_googletest
        if (const ::testing::TestInfo* test = ::testing::UnitTest::GetInstance ()->current_test_info ()) {
            where = "in test "s + test->test_suite_name () + "." + test->name ();
        }
#endif
        string stopped = Execution::SignalToName (signal).AsNarrowSDKString () + ": stopped " + where + " - the stack of the thread it interrupted:";
        WriteToStderr_ (stopped + "\n"); // first, in case the backtrace never returns
        wstring stackTrace = Debug::BackTrace::Capture (Debug::BackTrace::Options{.fIncludeSourceLines = true});
        WriteToStderr_ (Characters::String{stackTrace}.AsNarrowSDKString (Characters::eIgnoreErrors));
        DbgTrace ("{}\n{}"_f, stopped, stackTrace);
        Debug::DropIntoDebuggerIfPresent ();
        FailTest_ ();
    }
#endif
}

vector<string> Test::Setup ([[maybe_unused]] int argc, [[maybe_unused]] const char* argv[])
{
#if qStroika_Foundation_Debug_AssertionsChecked
    Stroika::Foundation::Debug::SetAssertionHandler (ASSERT_HANDLER_);
    Stroika::Foundation::Debug::SetWeakAssertionHandler (WEAK_ASSERT_HANDLER_);
#endif
    Debug::RegisterDefaultFatalErrorHandlers (FatalErrorHandler_);
    using namespace Execution;
    SignalHandlerRegistry::sThe.SetStandardCrashHandlerSignals (SignalHandler{FatalSignalHandler_, SignalHandler::eInSignalHandler});
#if qStroika_Platform_POSIX
    SignalHandlerRegistry::sThe.SetSignalHandlers (SIGTERM, SignalHandler{TimeLimitSignalHandler_, SignalHandler::eInSignalHandler});
    SignalHandlerRegistry::InstallAlternateSignalStack (); // so a stack overflow in a test (on its main thread) still reports
#endif
#if qStroika_Platform_POSIX
    // A death test's child dies on purpose: no core file for that, which would only crowd out a real crash's (Ubuntu's apport keeps
    // the newest 5 per user). The threadsafe style starts each by running the test program again, with this argument
    for (int i = 1; i < argc; ++i) {
        if (string_view{argv[i]}.starts_with ("--gtest_internal_run_death_test=")) {
            rlimit noCoreFile{};
            (void)::setrlimit (RLIMIT_CORE, &noCoreFile);
        }
    }
#endif
#if qStroika_HasComponent_googletest
    // A death test's child: googletest's default style, "fast", forks the process, which is unsafe once it has threads - as most
    // tests do; "threadsafe" runs the test program again instead. A --gtest_death_test_style on the command line still wins
    GTEST_FLAG_SET (death_test_style, "threadsafe");
    // @todo fix to COPY so safe...
    testing::InitGoogleTest (&argc, const_cast<char**> (argv));
#endif
    vector<string> v;
    for (int i = 0; i < argc; ++i) {
#if not qStroika_HasComponent_googletest
        // googletest's own, which InitGoogleTest would have taken (@see Setup's docs)
        if (string_view{argv[i]}.starts_with ("--gtest_")) {
            continue;
        }
#endif
        v.push_back (argv[i]);
    }
    return v;
}

int Test::PrintPassOrFail (void (*regressionTest) ())
{
    try {
        (*regressionTest) ();
        cout << "Succeeded" << endl;
        DbgTrace ("Succeeded"_f);
    }
    catch (...) {
        auto exc = current_exception ();
        WriteLineToStderr_ ("FAILED: REGRESSION TEST DUE TO EXCEPTION: '{}'"_f, Characters::ToString (exc));
        cout << "Failed" << endl;
        DbgTrace ("FAILED: REGRESSION TEST (Exception): '{}"_f, Characters::ToString (exc));
        Debug::DropIntoDebuggerIfPresent ();
        return EXIT_FAILURE;
    }
    return EXIT_SUCCESS;
}

void Test::Private_::Test_ (bool failIfFalse, bool isFailureElseWarning, const wchar_t* regressionTestText, const wchar_t* fileName, int lineNum)
{
    if (not failIfFalse) {
        if (isFailureElseWarning) {
            ASSERT_HANDLER_ (L"RegressionTestFailure", regressionTestText, fileName, lineNum, nullptr);
        }
        else {
            WriteLineToStderr_ ("WARNING: REGRESSION TEST ISSUE: {};{}: {}"_f, regressionTestText, fileName, lineNum);
            DbgTrace ("WARNING: REGRESSION TEST ISSUE: ; {}; {}; {}"_f, regressionTestText, fileName, lineNum);
            // OK to continue
        }
    }
}

void Test::Private_::VerifyTestResultWarning_ (bool failIfFalse, bool isFailureElseWarning, const wchar_t* regressionTestText,
                                               const wchar_t* fileName, int lineNum)
{
    if (not failIfFalse) {
        if (isFailureElseWarning) {
            ASSERT_HANDLER_ (L"RegressionTestFailure", regressionTestText, fileName, lineNum, nullptr);
        }
        else {
            WriteLineToStderr_ ("WARNING: REGRESSION TEST ISSUE: {};{}: {}"_f, regressionTestText, fileName, lineNum);
            DbgTrace ("WARNING: REGRESSION TEST ISSUE: ; {}; {}; {}"_f, regressionTestText, fileName, lineNum);
            // OK to continue
        }
    }
}

void Test::WarnTestIssue (const char* issue)
{
    using namespace Characters;
    WarnTestIssue (NarrowSDK2Wide (issue).c_str ());
}

void Test::WarnTestIssue (const wchar_t* issue)
{
    WriteLineToStderr_ ("WARNING: REGRESSION TEST ISSUE: '{}'"_f, issue);
    DbgTrace ("WARNING: REGRESSION TEST ISSUE: '{}"_f, issue);
}

void Test::WarnTestIssue (const Foundation::Characters::String& issue)
{
    WarnTestIssue (issue.As<wstring> ().c_str ());
}

#if qStroika_HasComponent_googletest
/*
 ********************************************************************************
 ***************************** Test::ExpectAbortEnds ****************************
 ********************************************************************************
 */

void Test::ExpectAbortEnds (const function<void ()>& io, const function<void ()>& stop, IfTheCallReturns ifTheCallReturns)
{
    atomic<bool>           running{false};
    atomic<bool>           returned{false};
    Execution::Thread::Ptr t = Execution::Thread::New (
        [&] () {
#if qStroika_Platform_POSIX and qStroika_Foundation_Execution_WaitForIOReady_UseStopTokenAbortWakeup
            // Lose the abort's signal, as #1195's race does, so only the stop_token can end io (@see the docs in TestHarness.h)
            sigset_t interruptSignal;
            sigemptyset (&interruptSignal); // not ::sigemptyset - a macro on macOS
            sigaddset (&interruptSignal, Execution::Thread::SignalUsedForThreadInterrupt ());
            Verify (::pthread_sigmask (SIG_BLOCK, &interruptSignal, nullptr) == 0);
#endif
            running = true;
            io ();
            returned = true;
        },
        Execution::Thread::eAutoStart);
    while (not running) {
        this_thread::yield ();
    }
    // Give io time to block. An abort that comes before io blocks is seen before the call is made, and tests nothing
    Execution::Sleep (250ms);
    t.Abort ();
    try {
        t.WaitForDone (5s);
    }
    catch (...) {
        ADD_FAILURE () << "the call did not see the abort";
        // io is still blocked: stop () ends it, so the test program goes on instead of hanging (@see the docs in TestHarness.h)
        stop ();
        t.WaitForDone ();
        return;
    }
    try {
        // Throws only an exception other than the abort: a thread that Thread::AbortException ended keeps no exception
        t.ThrowIfDoneWithException ();
    }
    catch (const exception& e) {
        ADD_FAILURE () << "the call ended by another exception, not the abort: " << e.what ();
    }
    catch (...) {
        ADD_FAILURE () << "the call ended by another exception, not the abort";
    }
    if (returned) {
        switch (ifTheCallReturns) {
            case IfTheCallReturns::eFail:
                ADD_FAILURE () << "the call returned, so it never blocked: the test checked nothing";
                break;
            case IfTheCallReturns::eSkipWithWarning:
                WarnTestIssue ("ExpectAbortEnds: the call returned, so it never blocked: on this machine the test checks nothing");
                SkipTestPart ("the call never blocked on this machine");
                break;
        }
    }
}
#endif

/*
 ********************************************************************************
 ******************* Test::ClockContinuitySampler *******************************
 ********************************************************************************
 */

Test::ClockContinuitySampler::ClockContinuitySampler (Time::DurationSeconds sampleEvery)
    : fSampler_{[this, sampleEvery] () {
        Time::TimePointSeconds prev = Time::GetTickCount ();
        while (not fDone_.load ()) {
            this_thread::sleep_for (sampleEvery);
            Time::TimePointSeconds now = Time::GetTickCount ();
            double                 gap = (now - prev).count ();
            prev                       = now;
            // no compare_exchange loop needed - single writer
            if (gap > fMaxGapSeconds_.load ()) {
                fMaxGapSeconds_.store (gap);
            }
        }
    }}
{
}

Test::ClockContinuitySampler::~ClockContinuitySampler ()
{
    fDone_.store (true);
    fSampler_.join ();
}

Time::DurationSeconds Test::ClockContinuitySampler::GetMaxObservedGap () const
{
    return Time::DurationSeconds{fMaxGapSeconds_.load ()};
}
