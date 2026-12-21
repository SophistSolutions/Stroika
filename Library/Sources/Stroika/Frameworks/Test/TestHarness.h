/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#ifndef _Stroika_TestHarness_h_
#define _Stroika_TestHarness_h_ 1

#include "Stroika/Foundation/StroikaPreComp.h"

#include <atomic>
#include <functional>
#include <string>
#include <thread>
#include <vector>

#if qStroika_HasComponent_googletest
#define GTEST_DONT_DEFINE_TEST 1
#include <gtest/gtest.h>
#endif

#include "Stroika/Foundation/Characters/ToString.h"
#include "Stroika/Foundation/Common/Common.h"
#include "Stroika/Foundation/Common/CountedValue.h"
#include "Stroika/Foundation/Common/KeyValuePair.h"
#include "Stroika/Foundation/Time/Realtime.h"

#if qStroika_HasComponent_googletest
/*
 *  GoogleTest prints a value - in a failed EXPECT_EQ, say - with a printer it finds for the type, and else as the object's raw
 *  bytes: unreadable, and on MSVC with ASan an abort, since reading the bytes it has poisoned inside a std::string or
 *  std::vector is reported (gtest's no_sanitize_address marking is for GCC and clang only). So a value with a ToString ()
 *  prints that instead - even if its type also has a PrintTo or operator<< (gtest's usual way to print a type).
 *
 *  And a KeyValuePair (a Mapping's element) or CountedValue (a MultiSet's) prints as Characters::ToString writes it - its
 *  parts each by gtest's printer, so one with no ToString () still compiles. A Stroika container itself gtest walks, printing
 *  each element: through Characters::ToString instead, a container of a type it cannot print would not compile.
 *
 *  By specializing UniversalPrinter, which every gtest printing path ends in: gtest's documented hooks (a PrintTo or
 *  operator<<) are found only in the type's own namespace, so would take one per namespace. UniversalPrinter is gtest's
 *  internal, so a gtest that changes it breaks the build here, rather than silently. (const T and T& go to gtest's own
 *  specializations, which come back here for T.)
 */
namespace Stroika::Frameworks::Test::Private_ {
    template <typename T>
    concept IHasToString_ = requires (const T& t) {
        { t.ToString () } -> std::convertible_to<Foundation::Characters::String>;
    };
}
namespace testing::internal {
    template <typename T>
        requires (std::same_as<T, std::remove_cvref_t<T>> and
                  (Stroika::Frameworks::Test::Private_::IHasToString_<T> or Stroika::Foundation::Common::IKeyValuePair<T> or
                   Stroika::Foundation::Common::ICountedValue<T>))
    class UniversalPrinter<T> {
    public:
        static void Print (const T& value, ::std::ostream* os)
        {
            if constexpr (Stroika::Foundation::Common::IKeyValuePair<T>) {
                *os << "{";
                UniversalPrint (value.fKey, os);
                if constexpr (requires { value.fValue; }) { // not a KeyValuePair<KEY_TYPE, void>
                    *os << ": ";
                    UniversalPrint (value.fValue, os);
                }
                *os << "}";
            }
            else if constexpr (Stroika::Foundation::Common::ICountedValue<T>) {
                *os << "{'";
                UniversalPrint (value.fValue, os);
                *os << "': ";
                UniversalPrint (value.fCount, os);
                *os << "}";
            }
            else {
                *os << Stroika::Foundation::Characters::String{value.ToString ()};
            }
        }
    };
}
#endif

namespace Stroika::Frameworks::Test {

    /**
     *  \par Example Usage
     *      \code
     *          int main (int argc, const char* argv[])
     *          {
     *              Test::Setup (argc, argv);
     *              return Test::PrintPassOrFail (DoRegressionTests_);
     *          }
     *      \endcode
     * 
     *  Setup returns argv less googletest's own arguments (those starting --gtest_): with qStroika_HasComponent_googletest,
     *  testing::InitGoogleTest() takes them; built without googletest, Setup drops them - so a test that parses its own command
     *  line sees the same arguments either way (the regression scripts pass --gtest_brief to every test). No character-set
     *  mapping is done: each is a copy of argv's raw string.
     *
     *  Setup replaces Stroika's default handlers - for a failed assertion and weak assertion, a fatal error (std::terminate) and a
     *  crash signal (SIGSEGV ...) - with the test harness's own. The defaults (Debug/Assertions.cpp, Debug/Fatal.cpp,
     *  SignalHandlerRegistry::DefaultCrashSignalHandler) suit any application; these suit a regression test run:
     *      o   Each failure prints a line to stderr, on every platform, starting "FAILED: " ("WARNING: " for a weak assertion): the
     *          marker the regression scripts count (Build/Scripts/RegressionTests, Tests/Scripts/RunTest). The defaults write to the
     *          trace log (an assertion to stderr too, on POSIX only), without that marker.
     *      o   On POSIX a failure ends the test with abort (), as the defaults do - a crash by its own signal, re-raised - so a core
     *          file, where the environment allows one, shows the failure. On Windows it ends with _Exit (1): a Debug build's
     *          abort () would stop an unattended run with a dialog.
     *      o   Either way nothing runs after a failure - no static destructors, on a broken state.
     *  On POSIX Setup also handles SIGTERM, which Tests/Scripts/RunTest sends a test still running at its time limit: it prints
     *  the googletest test running and the stack of the thread the signal interrupted, then ends the test with abort (), as a
     *  failure does - so the log says where the test hung.
     *  Each is an ordinary hook (Debug::SetAssertionHandler, Debug::RegisterDefaultFatalErrorHandlers,
     *  SignalHandlerRegistry::SetStandardCrashHandlerSignals, SignalHandlerRegistry::SetSignalHandlers), so a test can install its
     *  own after Setup.
     *
     *  Setup also makes googletest's death tests run in its "threadsafe" style (a --gtest_death_test_style on the command line
     *  still wins), and on POSIX a death test's child - which dies on purpose - writes no core file.
     */
    vector<string> Setup (int argc, const char* argv[]);

    namespace Private_ {
        /**
         * LIKE calling Assert but it will ALSO trigger a failure in NODEBUG builds
         */
        void Test_ (bool failIfFalse, bool isFailureElseWarning, const wchar_t* regressionTestText, const wchar_t* fileName, int lineNum);
        void VerifyTestResultWarning_ (bool failIfFalse, bool isFailureElseWarning, const wchar_t* regressionTestText,
                                       const wchar_t* fileName, int lineNum);
    }

    /**
     */
#define VerifyTestResult(c)                                                                                                                \
    Stroika::Frameworks::Test::Private_::Test_ (!!(c), true, Stroika_Foundation_Debug_Widen (#c), Stroika_Foundation_Debug_Widen (__FILE__), __LINE__)

    /**
     */
#define VerifyTestResultWarning(c)                                                                                                         \
    Stroika::Frameworks::Test::Private_::VerifyTestResultWarning_ (!!(c), false, Stroika_Foundation_Debug_Widen (#c),                      \
                                                                   Stroika_Foundation_Debug_Widen (__FILE__), __LINE__)

    /**
     *  Unlike most Stroika APIs, here 'char' refers to 'narrow SDK-char' codepage.
     */
    void WarnTestIssue (const char* issue);
    void WarnTestIssue (const wchar_t* issue);
    void WarnTestIssue (const Foundation::Characters::String& issue);

#if qStroika_HasComponent_googletest
    /**
     *  \brief Report that PART of the current test cannot run here, and why - so gtest reports the test SKIPPED, not PASSED
     *
     *  A check that silently does not run looks just like one that passed. To skip a whole test, use GTEST_SKIP () << reason,
     *  which returns. To skip just part of one, use this: it does NOT return, so the rest of the test still runs. Either way the
     *  test is reported SKIPPED, with the file:line and reason, and counted in gtest's '[  SKIPPED ] N tests' summary - and it
     *  is still reported FAILED if any of its checks fail.
     *
     *  \note Keep the reason clear of the words "failed", "error:" and "warning": Build/Scripts/RegressionTests counts every
     *        log line containing them. Put variable detail, such as an exception's text, in a WarnTestIssue () instead.
     *
     *  \par Example Usage
     *      \code
     *          #if qStroika_HasComponent_OpenSSL
     *              ... checks needing OpenSSL ...
     *          #else
     *              SkipTestPart ("built without OpenSSL");
     *          #endif
     *      \endcode
     */
// reason is passed in, not captured - clang++-15 cannot capture a structured binding
#define SkipTestPart(reason) [] (const auto& reason_) { GTEST_SKIP () << reason_; }(reason)

    /**
     *  \brief What ExpectAbortEnds does when io returns: the call never blocked, so the test checked nothing
     *
     *  eFail suits a setup that makes the call block on any machine: e.g. a Read where nothing is ever sent, or a Write to a pipe
     *  filled to its last byte. eSkipWithWarning suits a setup where the machine decides whether the call blocks: e.g. a Write
     *  to a socket whose buffers were filled, which blocks only while the OS does not grow them - and Windows resizes a socket's
     *  send buffer as it sends. A call that returns there says nothing about Stroika, so the test warns (WarnTestIssue) and is
     *  reported SKIPPED (SkipTestPart), rather than FAILED.
     */
    enum class IfTheCallReturns {
        eFail,
        eSkipWithWarning,
    };

    /**
     *  \brief Fails the current test unless Thread::Abort () ends a call that the aborted thread is blocked in
     *
     *  A thread blocked in I/O - a socket Read with nothing to read, an Accept with no one connecting, a Write to a full pipe -
     *  must still end when it is aborted: Thread::Abort () makes the blocked call throw Thread::AbortException. This checks
     *  that for one such call.
     *
     *  io makes the call, which the test has set up so that it blocks - a Read where nothing will ever be sent, say.
     *  ExpectAbortEnds runs io on a new thread, waits 250 milliseconds so that io is surely blocked, aborts that thread, and
     *  waits up to 5 seconds for it to end. The current test then fails (by gtest's ADD_FAILURE, so the test goes on running) if:
     *      o   the thread has not ended: the abort did not stop the call;
     *      o   io ended by an exception other than Thread::AbortException: the call failed some other way;
     *      o   io returned: the call never blocked, so the test checked nothing. With IfTheCallReturns::eSkipWithWarning, the
     *          test instead warns and is reported SKIPPED (@see IfTheCallReturns).
     *
     *  So io makes only the call, and the test sets up everything else before ExpectAbortEnds (a large buffer to write, say):
     *  time io spends before the call puts off the call till after the abort - leaving only its check for an abort on entry
     *  tested - and time spent after it, unwinding, counts against the 5 seconds.
     *
     *  stop is for when the test fails, and is called only then: in a passing run it is never called. If the abort does not end
     *  io, io's thread stays blocked, and nothing ExpectAbortEnds can do will end it - aborting it is what just failed. Waiting
     *  for that thread would hang the whole test program, losing every later test's result; returning without waiting would
     *  leave the thread using the test's local variables (its sockets, say) after the test has destroyed them - a likely crash.
     *  So ExpectAbortEnds then calls stop, which must make io end (return, or fail), and waits for the thread to end. The test
     *  is reported FAILED, and the test program goes on to the next test.
     *
     *  stop must end io from the other end of what io waits on - by sending what io waits for, or by closing the peer's socket.
     *  It must not close the socket or file that io itself is using: io's thread is still in a call on it, and closing it under
     *  that call is a race of its own.
     *
     *  On POSIX, Thread::Abort () reaches a thread blocked in a system call in one of two ways:
     *      o   A signal (Thread::SignalUsedForThreadInterrupt ()), which interrupts the system call. But a signal that arrives
     *          just BEFORE the call starts interrupts nothing, and the call then blocks as if there had been no abort (#1195).
     *          No test can reliably time an abort to land in that gap.
     *      o   The thread's stop_token, where the standard library has std::jthread. WaitForIOReady then also waits on a
     *          descriptor that the abort makes readable, so it sees an abort whenever it comes - before its wait starts, or
     *          during it.
     *
     *  Where WaitForIOReady uses the stop_token (qStroika_Foundation_Execution_WaitForIOReady_UseStopTokenAbortWakeup),
     *  ExpectAbortEnds blocks the abort signal in io's thread, so the signal never arrives - just as if it had come too early
     *  and been lost. The test then passes only if io waits in a way the stop_token ends (in WaitForIOReady, or on a
     *  ConditionVariable), and fails if io is a plain blocking system call. So it catches the #1195 race every time, not just
     *  when the timing happens to hit it.
     *
     *  Everywhere else - Windows, and POSIX where WaitForIOReady does not use the stop_token - ExpectAbortEnds blocks nothing,
     *  and checks the plain case: an abort that comes while io is blocked. On Linux without std::jthread (libc++ before LLVM 20,
     *  say), WaitForIOReady waits in ppoll (), and the signal is the only thing that ends that wait: blocking it would fail a
     *  test of correct code. ppoll () closes the #1195 gap itself, by holding the signal back until its wait has begun.
     *
     *  \par Example Usage
     *      \code
     *          // A thread blocked in server.Read (nothing is ever sent) must end when aborted. If it does not, closing the
     *          // client's end makes the Read return.
     *          // Use the full name: inside a GTEST_TEST, Test:: alone means gtest's testing::Test.
     *          Stroika::Frameworks::Test::ExpectAbortEnds ([&] () { byte buf[10]; (void)server.Read (span{buf}); },
     *                                                      [&] () { client.Close (); });
     *      \endcode
     */
    void ExpectAbortEnds (const function<void ()>& io, const function<void ()>& stop, IfTheCallReturns ifTheCallReturns = IfTheCallReturns::eFail);
#endif

    /**
     *  Samples a steady clock on its own thread for this object's lifetime, and reports the largest
     *  gap it saw between consecutive samples.
     *
     *  A gap far larger than the sampling interval means the PROCESS did not run for that long - so
     *  any timing measured across it says nothing about the code under test. Use it to tell "this
     *  wait misbehaved" apart from "this machine stopped for half a minute", which look identical
     *  from a single elapsed-time number. CI runners do the latter routinely, ~30s at a stretch.
     *
     *  Deliberately std::thread, not Execution::Thread: this is used to judge Stroika's own
     *  thread/wait machinery, so it must not depend on it.
     *
     *  
ote It cannot say WHY the time was lost - VM paused, host oversubscribed, process
     *        descheduled all read the same. For deciding whether a measurement is trustworthy that
     *        distinction does not matter.
     *
     *  \par Example Usage
     *      \code
     *          ClockContinuitySampler clockCheck;
     *          ... time something ...
     *          if (clockCheck.GetMaxObservedGap () > 2s) {  // host stalled; measurement is junk
     *      \endcode
     */
    class ClockContinuitySampler {
    public:
        ClockContinuitySampler (Foundation::Time::DurationSeconds sampleEvery = Foundation::Time::DurationSeconds{0.05});
        ClockContinuitySampler (const ClockContinuitySampler&) = delete;
        ~ClockContinuitySampler ();
        ClockContinuitySampler& operator= (const ClockContinuitySampler&) = delete;

    public:
        /**
         *  Largest gap between consecutive samples so far. Safe to call while still running.
         */
        nonvirtual Foundation::Time::DurationSeconds GetMaxObservedGap () const;

    private:
        atomic<bool>   fDone_{false};
        atomic<double> fMaxGapSeconds_{0};
        thread         fSampler_;
    };

}

/*
 ********************************************************************************
 ******************************** DEPRECATED ************************************
 ********************************************************************************
 *
 *  Kept only so code written for older Stroika versions keeps compiling - each says what replaces it.
 */
namespace Stroika::Frameworks::Test {
    [[deprecated ("Since Strokka v3.0d5 - just use gtest")]] int PrintPassOrFail (void (*regressionTest) ());
}

#endif /*_Stroika_TestHarness_h_*/
