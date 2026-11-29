/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#ifndef _Stroika_TestHarness_h_
#define _Stroika_TestHarness_h_ 1

#include "Stroika/Foundation/StroikaPreComp.h"

#include <atomic>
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
     *  Each is an ordinary hook (Debug::SetAssertionHandler, Debug::RegisterDefaultFatalErrorHandlers,
     *  SignalHandlerRegistry::SetStandardCrashHandlerSignals), so a test can install its own after Setup.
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
