/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
//  TEST    Foundation::Execution::Exceptions
#include "Stroika/Foundation/StroikaPreComp.h"

#include <atomic>
#include <iostream>
#include <sstream>

#if qStroika_Platform_Windows
#include <Windows.h>
#include <winerror.h>
#include <wininet.h> // for error codes
#endif

#include "Stroika/Foundation/Characters/RegularExpression.h"
#include "Stroika/Foundation/Characters/ToString.h"
#include "Stroika/Foundation/Debug/BackTrace.h"
#include "Stroika/Foundation/Debug/Sanitizer.h"
#include "Stroika/Foundation/Debug/Trace.h"
#include "Stroika/Foundation/Debug/Visualizations.h"
#include "Stroika/Foundation/Execution/Exceptions.h"
#if qStroika_Platform_Windows
#include "Stroika/Foundation/Execution/Platform/Windows/Exception.h"
#endif
#include "Stroika/Foundation/Execution/Thread.h"

#include "Stroika/Frameworks/Test/TestHarness.h"

using namespace Stroika::Foundation;
using namespace Stroika::Foundation::Characters::Literals;
using namespace Stroika::Foundation::Execution;

using namespace Stroika::Frameworks;

#if qStroika_HasComponent_googletest
namespace {
    GTEST_TEST (Foundation_Execution_Exceptions, ThrowCatchStringException_)
    {
        Debug::TraceContextBumper ctx{"ThrowCatchStringException_"};
        try {
            Throw (Exception{"HiMom"});
            EXPECT_TRUE (false);
        }
        catch (const Exception<>& e) {
            EXPECT_EQ (e.As<wstring> (), L"HiMom");
        }
        try {
            Throw (Exception{"HiMom"});
            EXPECT_TRUE (false);
        }
        catch (const std::exception& e) {
            EXPECT_EQ (strcmp (e.what (), "HiMom"), 0); // IF THIS FAILS SEE qCompilerAndStdLib_Debug32_asan_Poison_Buggy
        }
    }

    // an exception can be assigned - so an expected<T, E> holding one can be (a stream's Read result, reused in a loop)
    GTEST_TEST (Foundation_Execution_Exceptions, ExceptionsCanBeAssigned_)
    {
        Debug::TraceContextBumper ctx{"ExceptionsCanBeAssigned_"};
        static_assert (is_copy_assignable_v<Exception<>>);
        static_assert (is_copy_assignable_v<Common::StdCompat::expected<int, Exception<>>>);
        Exception<> e{"first"};
        EXPECT_EQ (strcmp (e.what (), "first"), 0); // its message built, before it is replaced
        Exception<> other{"second"};
        other.ImbueActivities (Containers::Stack<Activity<>>{});
        e = other;
        EXPECT_EQ (strcmp (e.what (), "second"), 0);
        ASSERT_TRUE (e.GetActivities ().has_value ()); // copied: specified, and empty
        EXPECT_TRUE (e.GetActivities ()->empty ());
        Common::StdCompat::expected<int, Exception<>> r = 1;

        r = Common::StdCompat::unexpected<Exception<>>{other};
        ASSERT_FALSE (r.has_value ());
        EXPECT_EQ (strcmp (r.error ().what (), "second"), 0);
    }
}

namespace {
    namespace Test3_SystemErrorException_ {
        namespace Private_ {
            void T1_system_error_ ()
            {
                static const int kErr2TestFor_ = make_error_code (errc::bad_address).value ();          // any value from errc would do
                static const Characters::String kErr2TestForExpectedMsg_ = "bad address {errno: 14}"sv; // maybe not always right due to locales?
                try {
                    ThrowPOSIXErrNo (kErr2TestFor_);
                }
                catch (const std::system_error& e) {
                    EXPECT_EQ (e.code ().value (), kErr2TestFor_);
                    EXPECT_TRUE (e.code ().category () == system_category () or e.code ().category () == generic_category ());
                    EXPECT_TRUE (Characters::ToString (e).Contains (kErr2TestForExpectedMsg_, Characters::eCaseInsensitive));
                }
                catch (...) {
                    DbgTrace ("err={}"_f, current_exception ());
                    EXPECT_TRUE (false); //oops
                }
                // and test throwing fancy unicode string

                const Characters::String kMsgWithUnicode_ = L"zß水𝄋"; // this works even if using a code page / locale which doesn't support UNICODE/Chinese
                try {
                    Execution::Throw (SystemErrorException{kErr2TestFor_, generic_category (), kMsgWithUnicode_});
                }
                catch (const std::system_error& e) {
                    EXPECT_EQ (e.code ().value (), kErr2TestFor_);
                    EXPECT_EQ (e.code ().category (), generic_category ());
                    EXPECT_TRUE (Characters::ToString (e).Contains (kMsgWithUnicode_, Characters::eCaseInsensitive));
                }
                catch (...) {
                    DbgTrace ("err={}"_f, current_exception ());
                    EXPECT_TRUE (false); //oops
                }
            }
            void T2_TestTimeout_ ()
            {
                try {
                    Execution::ThrowError (errc::timed_out);
                }
                catch (const system_error& e) {
                    EXPECT_TRUE (Execution::IsA (e, errc::timed_out));
                    EXPECT_TRUE (e.code () != errc::already_connected);
                }
                catch (...) {
                    DbgTrace ("err={}"_f, current_exception ());
                    EXPECT_TRUE (false); //oops
                }
                try {
                    Execution::ThrowError (errc::timed_out);
                }
                catch (const Execution::SystemErrorException& e) {
                    EXPECT_EQ (e.code (), errc::timed_out);
                    EXPECT_TRUE (e.code () != errc::already_connected);
                }
                catch (...) {
                    DbgTrace ("err={}"_f, current_exception ());
                    EXPECT_TRUE (false); //oops
                }
                const Characters::String kMsg1_ = L"to abcd 123 zß水𝄋";
                try {
                    Execution::Throw (Execution::SystemErrorException{make_error_code (errc::timed_out), kMsg1_});
                }
                catch (const system_error& e) {
                    EXPECT_EQ (e.code (), errc::timed_out);
                    EXPECT_TRUE (e.code () != errc::already_connected);
                    EXPECT_TRUE (Characters::ToString (e).Contains (kMsg1_));
                }
                catch (...) {
                    DbgTrace ("err={}"_f, current_exception ());
                    EXPECT_TRUE (false); //oops
                }
            }
        }
    }
    GTEST_TEST (Foundation_Execution_Exceptions, SystemErrorException_)
    {
        Debug::TraceContextBumper ctx{"SystemErrorException_"};
        Test3_SystemErrorException_::Private_::T1_system_error_ ();
        Test3_SystemErrorException_::Private_::T2_TestTimeout_ ();
    }
}

namespace {
    GTEST_TEST (Foundation_Execution_Exceptions, Test4_Activities_)
    {
        Debug::TraceContextBumper ctx{"Test4_Activities_"};
        {
            using Characters::String;
            String argument;

            [[maybe_unused]] static constexpr Activity kBuildingThingy1_{"Building thingy"sv};
            [[maybe_unused]] static constexpr Activity kBuildingThingy2{"Building thingy"sv};
            [[maybe_unused]] static constexpr Activity kBuildingThingy3_{"Building thingy"};
            [[maybe_unused]] static constexpr Activity kBuildingThingy4_{"Building thingy"};

            // constexpr only works if we lose the virtual in ~AsStringObj_ ()
            static constexpr const auto kA1_{Activity<wstring_view>{L"a1"sv}};

            static const auto kOtherActivity = Activity<String>{L"kOtherActivity"};

            // automatic variable activity OK as long as it's lifetime longer than reference in DeclareActivity
            auto otherActivity = Activity<String>{"otherActivity" + argument}; // activities can be stack based, but these cost more to define

            auto lazyEvalActivity = LazyEvalActivity{[&] () -> String { return argument.Repeat (5) + "xxx"; }};

            DeclareActivity active1{&kA1_};
            DeclareActivity active2{&kOtherActivity};
            DeclareActivity active3{&otherActivity};
            DeclareActivity active4{&lazyEvalActivity};
            static_assert (not is_copy_assignable_v<decltype (active1)>); // assigning one would corrupt the thread's activity stack

            try {
                // something that will throw
                Execution::Throw (Exception<> ("testing 123"));
            }
            catch (...) {
                String msg = Characters::ToString (current_exception ());
                EXPECT_TRUE (msg.Contains ("testing 123"));
                EXPECT_TRUE (msg.Contains ("a1"));
                EXPECT_TRUE (msg.Contains ("kOtherActivity"));
                EXPECT_TRUE (msg.Contains ("otherActivity"));
                EXPECT_TRUE (msg.Contains ("xxx"));
            }
        }
        {
            [[maybe_unused]] static const Activity test1{"performing sqlite document db employees sample on"sv};
            static const Activity test2{"performing sqlite document db employees sample on {}"}; // before Stroika 3.0d21 had trouble compiling this
            EXPECT_EQ (test2.AsString (), "performing sqlite document db employees sample on {}");
        }
    }
}

namespace {
    namespace Test4b_ActivitiesImbuedAtThrowPoint_ {
        namespace Private_ {

            static const Activity kParsingConfig_{"parsing the config file"sv};
            static const Activity kServingRequest_{"serving an HTTP request"sv};

            [[noreturn]] void ThrowTheSharedStatic_ ()
            {
                // deliberately a shared static: constructed ONCE, thrown many times. This is a common Stroika
                // idiom, and before v3.0d25 it froze whatever Activity stack was live at the FIRST throw.
                static const Exception<> kException_{"Invalid Version String"sv};
                Throw (kException_);
            }
            Characters::String ThrowAndDescribe_ ()
            {
                try {
                    ThrowTheSharedStatic_ ();
                }
                catch (...) {
                    return Characters::ToString (current_exception ());
                }
                return "DID-NOT-THROW"sv;
            }

            /*
             *  Activities are imbued at the THROW point (@see Throw), so every throw of the same shared object
             *  reports its own context. The 'second' case below is the actual regression: it used to report the
             *  first throw's context, confidently and wrongly.
             */
            void EachThrowReportsItsOwnContext_ ()
            {
                Characters::String first;
                {
                    DeclareActivity a{&kParsingConfig_};
                    first = ThrowAndDescribe_ ();
                }
                Characters::String second;
                {
                    DeclareActivity a{&kServingRequest_};
                    second = ThrowAndDescribe_ ();
                }
                Characters::String third = ThrowAndDescribe_ (); // no activity declared at all

                EXPECT_TRUE (first.Contains ("Invalid Version String"));
                EXPECT_TRUE (first.Contains ("parsing the config file"));
                EXPECT_TRUE (not first.Contains ("serving an HTTP request"));

                EXPECT_TRUE (second.Contains ("serving an HTTP request"));
                EXPECT_TRUE (not second.Contains ("parsing the config file")); // <- the regression

                EXPECT_TRUE (third.Contains ("Invalid Version String"));
                EXPECT_TRUE (not third.Contains ("parsing the config file"));
                EXPECT_TRUE (not third.Contains ("serving an HTTP request"));
            }

            /*
             *  Activities specified deliberately are never overwritten: @see Throw imbues only when
             *  GetActivities () == nullopt, which is what makes nullopt ("not specified") meaningfully different
             *  from an empty stack ("specified, and there were none").
             */
            void DeliberatelySpecifiedActivitiesSurviveThrow_ ()
            {
                static const Activity         kExplicit_{"an explicitly recorded activity"sv};
                Containers::Stack<Activity<>> explicitStack;
                {
                    DeclareActivity a{&kExplicit_};
                    explicitStack = CaptureCurrentActivities ();
                }
                try {
                    DeclareActivity a{&kParsingConfig_}; // current context - must NOT win
                    Exception<>     e{"boom"sv};
                    e.ImbueActivities (explicitStack);
                    EXPECT_TRUE (e.GetActivities () != nullopt);
                    Throw (e);
                }
                catch (...) {
                    Characters::String msg = Characters::ToString (current_exception ());
                    EXPECT_TRUE (msg.Contains ("an explicitly recorded activity"));
                    EXPECT_TRUE (not msg.Contains ("parsing the config file"));
                }
            }
        }
    }
    GTEST_TEST (Foundation_Execution_Exceptions, Test4b_ActivitiesImbuedAtThrowPoint_)
    {
        Debug::TraceContextBumper ctx{"Test4b_ActivitiesImbuedAtThrowPoint_"};
        Test4b_ActivitiesImbuedAtThrowPoint_::Private_::EachThrowReportsItsOwnContext_ ();
        Test4b_ActivitiesImbuedAtThrowPoint_::Private_::DeliberatelySpecifiedActivitiesSurviveThrow_ ();
    }
}

namespace {
    namespace Test5_error_code_condition_compares_ {
        namespace Private_ {
            void Bug1_ ()
            {
                try {
                    throw std::system_error (ENOENT, std::system_category ());
                }
                catch (std::system_error const& e) {
                    //  Deliberately raw comparisons here - this is the test that DEMONSTRATES the difference,
                    //  so it must not be written with Execution::IsA ().
                    //  Both pass, but only the second is the form to copy. Comparing .value () to a number asks
                    //  how the error is REPRESENTED, and is right only if you guessed the category; it survives
                    //  here purely because ENOENT and ERROR_FILE_NOT_FOUND are both 2. Comparing to a CONDITION
                    //  asks what the error MEANS, and holds whatever category it arrived in.
                    EXPECT_TRUE (e.code ().value () == static_cast<int> (std::errc::no_such_file_or_directory));
                    EXPECT_TRUE (e.code () == std::errc::no_such_file_or_directory);
                }
                catch (...) {
                    EXPECT_TRUE (false);
                }
            }
#if qStroika_Platform_Windows
            /*
             *  @see Platform::Windows::Win32_error_category, and https://github.com/SophistSolutions/Stroika/issues/1192 for
             *  why: std's system_category maps none of these first rows onto a portable condition.
             */
            void Win32_error_category_ ()
            {
                using Execution::Platform::Windows::IsWin32Error;
                using Execution::Platform::Windows::Win32_error_category;
                struct Mapping_ {
                    int         fCode;
                    errc        fCondition;
                    const char* fName;
                };
                for (const Mapping_& i : initializer_list<Mapping_>{
                         // WinINet - WinHTTP's ERROR_WINHTTP_* share these numbers
                         {ERROR_INTERNET_TIMEOUT, errc::timed_out, "ERROR_INTERNET_TIMEOUT"},
                         {ERROR_INTERNET_CANNOT_CONNECT, errc::connection_refused, "ERROR_INTERNET_CANNOT_CONNECT"},
                         {ERROR_INTERNET_CONNECTION_ABORTED, errc::connection_aborted, "ERROR_INTERNET_CONNECTION_ABORTED"},
                         {ERROR_INTERNET_CONNECTION_ABORTED, errc::connection_reset, "ERROR_INTERNET_CONNECTION_ABORTED (one-to-many)"},
                         {ERROR_INTERNET_CONNECTION_RESET, errc::connection_reset, "ERROR_INTERNET_CONNECTION_RESET"},
                         {ERROR_INTERNET_NAME_NOT_RESOLVED, errc::no_such_device, "ERROR_INTERNET_NAME_NOT_RESOLVED"}, // as DNS maps EAI_NONAME
                         {ERROR_HTTP_INVALID_SERVER_RESPONSE, errc::protocol_error, "ERROR_HTTP_INVALID_SERVER_RESPONSE"},
                         // winerror.h's own - std maps only their Winsock twins
                         {ERROR_CONNECTION_REFUSED, errc::connection_refused, "ERROR_CONNECTION_REFUSED"},
                         {ERROR_PORT_UNREACHABLE, errc::connection_refused, "ERROR_PORT_UNREACHABLE"}, // as Boost.Asio maps it
                         {ERROR_NETWORK_UNREACHABLE, errc::network_unreachable, "ERROR_NETWORK_UNREACHABLE"},
                         {ERROR_HOST_UNREACHABLE, errc::host_unreachable, "ERROR_HOST_UNREACHABLE"},
                         {ERROR_CONNECTION_ABORTED, errc::connection_aborted, "ERROR_CONNECTION_ABORTED"},
                         {ERROR_NETNAME_DELETED, errc::connection_reset, "ERROR_NETNAME_DELETED"},
                         {ERROR_NETNAME_DELETED, errc::connection_aborted, "ERROR_NETNAME_DELETED (one-to-many)"},
                         {ERROR_CANCELLED, errc::operation_canceled, "ERROR_CANCELLED"},
                         // ... and what std's system_category already maps must still work
                         {WAIT_TIMEOUT, errc::timed_out, "WAIT_TIMEOUT"},
                         {ERROR_ACCESS_DENIED, errc::permission_denied, "ERROR_ACCESS_DENIED"},
                     }) {
                    EXPECT_TRUE ((error_code{i.fCode, Win32_error_category ()} == i.fCondition)) << i.fName;
                    // the same number in std::system_category () - from the standard library, say - matches when asked via IsA ()
                    EXPECT_TRUE (IsA (error_code{i.fCode, system_category ()}, i.fCondition)) << i.fName << " in system_category";
                    // and a thrown one keeps its raw value and category, answering both forms of the question
                    try {
                        ThrowSystemErrNo (i.fCode);
                        EXPECT_TRUE (false) << i.fName << ": nothing thrown";
                    }
                    catch (const system_error& e) {
                        EXPECT_TRUE (IsA (e, i.fCondition)) << i.fName;
                        EXPECT_TRUE (e.code () == i.fCondition) << i.fName;
                        EXPECT_EQ (e.code ().value (), i.fCode) << i.fName;
                        EXPECT_TRUE (e.code ().category () == Win32_error_category ()) << i.fName;
                        EXPECT_TRUE (IsWin32Error (e.code (), i.fCode)) << i.fName;
                    }
                }
                // an unmapped code stays unmapped
                EXPECT_FALSE ((error_code{ERROR_GEN_FAILURE, Win32_error_category ()} == errc::timed_out));
                EXPECT_FALSE (IsA (error_code{ERROR_GEN_FAILURE, system_category ()}, errc::timed_out));

                // the accepted cost: a RAW compare of a std::system_category () code does not get the extra mappings
                if ((error_code{ERROR_INTERNET_TIMEOUT, system_category ()} == errc::timed_out)) {
                    DbgTrace ("std's system_category now maps ERROR_INTERNET_TIMEOUT - revisit issue 1192"_f);
                }

                // same name as Microsoft's, but a real message where theirs says "unknown error"
                EXPECT_STREQ (Win32_error_category ().name (), system_category ().name ());
                string m = Win32_error_category ().message (ERROR_INTERNET_TIMEOUT);
                EXPECT_TRUE (not m.empty () and m != system_category ().message (ERROR_INTERNET_TIMEOUT)) << m;
                EXPECT_EQ (Win32_error_category ().message (ERROR_ACCESS_DENIED), system_category ().message (ERROR_ACCESS_DENIED));

                // IsWin32Error: either category, exact value only
                EXPECT_TRUE (IsWin32Error (error_code{ERROR_SHARING_VIOLATION, system_category ()}, ERROR_SHARING_VIOLATION));
                EXPECT_TRUE (IsWin32Error (error_code{ERROR_SHARING_VIOLATION, Win32_error_category ()}, ERROR_SHARING_VIOLATION));
                EXPECT_FALSE (IsWin32Error (error_code{ERROR_SHARING_VIOLATION, system_category ()}, ERROR_ACCESS_DENIED));
                EXPECT_FALSE (IsWin32Error (error_code{ERROR_SHARING_VIOLATION, generic_category ()}, ERROR_SHARING_VIOLATION));
            }
            void Bug2_Windows_Errors_Mapped_To_Conditions_ ()
            {
                EXPECT_TRUE ((error_code{ERROR_NOT_ENOUGH_MEMORY, system_category ()} == errc::not_enough_memory));
                EXPECT_TRUE ((error_code{ERROR_OUTOFMEMORY, system_category ()} == errc::not_enough_memory));
                EXPECT_TRUE ((error_code{WAIT_TIMEOUT, system_category ()} == errc::timed_out)); // std maps this one (every supported MSVC)
                // ... but not ERROR_INTERNET_TIMEOUT - @see Win32_error_category_ () above, and issue 1192

                try {
                    ThrowSystemErrNo (ERROR_NOT_ENOUGH_MEMORY);
                }
                catch (const bad_alloc&) {
                    // Good
                }
                catch (...) {
                    EXPECT_TRUE (false);
                }
                try {
                    ThrowSystemErrNo (ERROR_OUTOFMEMORY);
                }
                catch (const bad_alloc&) {
                    // Good
                }
                catch (...) {
                    EXPECT_TRUE (false);
                }
                try {
                    ThrowSystemErrNo (WAIT_TIMEOUT);
                }
                catch (const system_error& e) {
                    EXPECT_TRUE (e.code () == errc::timed_out); // the point of the test: the WIN32 code maps to the CONDITION
                }
                catch (...) {
                    EXPECT_TRUE (false);
                }
                try {
                    ThrowSystemErrNo (ERROR_INTERNET_TIMEOUT);
                }
                catch (const system_error& e) {
                    EXPECT_TRUE (e.code () == errc::timed_out); // the point of the test: the WIN32 code maps to the CONDITION
                }
                catch (...) {
                    EXPECT_TRUE (false);
                }
            }
#endif
            void IsA_overloads_ ()
            {
                //  Execution::IsA () is the recommended way to ask the question the rest of this test is about.
                const error_code kTimedOutCode_ = make_error_code (errc::timed_out);
                EXPECT_TRUE (IsA (kTimedOutCode_, errc::timed_out));
                EXPECT_FALSE (IsA (kTimedOutCode_, errc::permission_denied));

                const system_error kTimedOut_{kTimedOutCode_};
                EXPECT_TRUE (IsA (kTimedOut_, errc::timed_out));
                EXPECT_FALSE (IsA (kTimedOut_, errc::permission_denied));

                //  ... via the base-class overload, which must find the system_error inside
                const exception& asException = kTimedOut_;
                EXPECT_TRUE (IsA (asException, errc::timed_out));
                EXPECT_FALSE (IsA (runtime_error{"carries no error code"}, errc::timed_out));

                //  ... and the overload that is more than sugar: the standard gives no way to interrogate an
                //  exception_ptr without rethrowing it.
                EXPECT_TRUE (IsA (make_exception_ptr (kTimedOut_), errc::timed_out));
                EXPECT_FALSE (IsA (make_exception_ptr (kTimedOut_), errc::permission_denied));
                EXPECT_FALSE (IsA (make_exception_ptr (runtime_error{"no code"}), errc::timed_out));
                EXPECT_FALSE (IsA (exception_ptr{}, errc::timed_out)); // null - must answer false, not crash

                //  A code arriving in the PLATFORM's category still answers to the portable condition - which is
                //  the entire point, and what comparing .value () to a number would get wrong.
                EXPECT_TRUE (IsA (error_code{ENOENT, generic_category ()}, errc::no_such_file_or_directory));
            }
        }
    }
    GTEST_TEST (Foundation_Execution_Exceptions, Test5_error_code_condition_compares_)
    {
        Debug::TraceContextBumper ctx{"Test5_error_code_condition_compares_"};
        Test5_error_code_condition_compares_::Private_::Bug1_ ();
        Test5_error_code_condition_compares_::Private_::IsA_overloads_ ();
#if qStroika_Platform_Windows
        Test5_error_code_condition_compares_::Private_::Bug2_Windows_Errors_Mapped_To_Conditions_ ();
        Test5_error_code_condition_compares_::Private_::Win32_error_category_ ();
#endif
    }
}

// Three real frames with findable names, for BackTrace_SkipFrames_: external linkage (so even dladdr-based symbolizers can
// name them), dont_inline, and each does something after its call so it cannot become a tail call
namespace Stroika_ExceptionsTest_BackTraceFrames {
    volatile size_t     sSink;
    dont_inline wstring Level1 ()
    {
        wstring r = Debug::BackTrace::Capture ({.fSkipFrames = 0u});
        sSink     = r.size ();
        return r;
    }
    dont_inline wstring Level2 ()
    {
        wstring r = Level1 ();
        sSink     = r.size ();
        return r;
    }
    dont_inline wstring Level3 ()
    {
        wstring r = Level2 ();
        sSink     = r.size ();
        return r;
    }
}

// A frame with internal linkage, for BackTrace_NamesInternalFunctions_: no dynamic symbol table holds it, -rdynamic or not
namespace {
    namespace BackTraceInternalFrames_ {
        volatile size_t     sSink_;
        dont_inline wstring InAnonymousNamespace_ ()
        {
            wstring r = Debug::BackTrace::Capture ({.fSkipFrames = 0u});
            sSink_    = r.size ();
            return r;
        }
    }
}

namespace {
    namespace Test6_Throw_Logging_with_and_without_srclines_in_stack_backtrace_ {
        namespace Private_ {
            void ThrowCatchStringException_ ()
            {
                Debug::TraceContextBumper ctx{"ThrowCatchStringException_"};
                {
                    try {
                        Throw (Exception ("HiMom"));
                        EXPECT_TRUE (false);
                    }
                    catch (const Exception<>& e) {
                        EXPECT_TRUE (e.As<wstring> () == L"HiMom");
                    }
                }
                {
                    try {
                        Throw (Exception ("HiMom"));
                        EXPECT_TRUE (false);
                    }
                    catch (const std::exception& e) {
                        EXPECT_TRUE (strcmp (e.what (), "HiMom") == 0);
                    }
                }
            }
        }
    }
    GTEST_TEST (Foundation_Execution_Exceptions, Throw_Logging_with_and_without_srclines_in_stack_backtrace_)
    {
        using namespace Test6_Throw_Logging_with_and_without_srclines_in_stack_backtrace_;
        Debug::TraceContextBumper ctx{"Test6_Throw_Logging_with_and_without_srclines_in_stack_backtrace_"};
        auto                      prevValue = Debug::BackTrace::Options::sDefault_IncludeSourceLines;
        DbgTrace ("sDefault_IncludeSourceLines = true"_f);
        Debug::BackTrace::Options::sDefault_IncludeSourceLines = true;
        Private_::ThrowCatchStringException_ ();
        DbgTrace ("sDefault_IncludeSourceLines = false"_f);
        Debug::BackTrace::Options::sDefault_IncludeSourceLines = false;
        Private_::ThrowCatchStringException_ ();
        DbgTrace ("sDefault_IncludeSourceLines = <<default>>"_f);
        Debug::BackTrace::Options::sDefault_IncludeSourceLines = prevValue;
        Private_::ThrowCatchStringException_ ();
    }
    GTEST_TEST (Foundation_Execution_Exceptions, BackTrace_MaxFrames_)
    {
        Debug::TraceContextBumper ctx{"BackTrace_MaxFrames_"};
        // One frame per line, per BackTrace.h; a "..." line (where skipped frames were) is not a frame
        auto frames = [] (const wstring& bt) {
            return Characters::String{bt}.AsLines ().Where ([] (const Characters::String& l) { return l != "..."sv; }).size ();
        };
        if (frames (Debug::BackTrace::Capture ()) == 0) {
            GTEST_SKIP () << "BackTrace::Capture () returns nothing in this build";
        }
        // Only the limit: how many frames a walk finds depends on how the code was built (inlining, omitted frame pointers -
        // see BackTrace.h - sanitizers), and on x86 Release even differs from one call site to the next
        for (unsigned int maxFrames : {1u, 2u}) {
            EXPECT_LE (frames (Debug::BackTrace::Capture ({.fMaxFrames = maxFrames})), maxFrames);
        }
    }
    GTEST_TEST (Foundation_Execution_Exceptions, BackTrace_SkipFrames_)
    {
        Debug::TraceContextBumper ctx{"BackTrace_SkipFrames_"};
        // fSkipFrames = 0 starts at Capture's caller: Capture's own frames skipped, and nothing more
        wstring bt    = Stroika_ExceptionsTest_BackTraceFrames::Level3 ();
        auto    lines = Characters::String{bt}.AsLines ().Where ([] (const Characters::String& l) { return l != "..."sv; });
        if (not lines.Any ([] (const Characters::String& l) { return l.Contains ("Level3"); })) {
            GTEST_SKIP () << "BackTrace does not show Level3 in this build (no symbol names, or the walk stopped early)";
        }
        EXPECT_TRUE (lines.First ().value_or (Characters::String{}).Contains ("Level1")) << Characters::String{bt}.AsUTF8<string> ();
    }
    GTEST_TEST (Foundation_Execution_Exceptions, BackTrace_EveryFrameSaysWhere_)
    {
        Debug::TraceContextBumper ctx{"BackTrace_EveryFrameSaysWhere_"};
#if qStroika_Platform_POSIX
        // A frame with no name (a Release build's own functions) shows its module and offset (BackTrace.h) - never an
        // empty "N# ;"
        wstring bt    = Stroika_ExceptionsTest_BackTraceFrames::Level3 ();
        auto    lines = Characters::String{bt}.AsLines ().Where ([] (const Characters::String& l) { return l != "..."sv; });
        if (lines.empty ()) {
            GTEST_SKIP () << "BackTrace::Capture () returns nothing in this build";
        }
        for (const Characters::String& l : lines) {
            EXPECT_FALSE (l.Matches ("\\s*([0-9]+# *)?;"_RegEx)) << Characters::String{bt}.AsUTF8<string> ();
        }
#else
        GTEST_SKIP () << "only UNIX promises a frame with no name its module and offset";
#endif
    }
    GTEST_TEST (Foundation_Execution_Exceptions, BackTrace_NamesInternalFunctions_)
    {
        Debug::TraceContextBumper ctx{"BackTrace_NamesInternalFunctions_"};
#if qStroika_HasComponent_libbacktrace
        if constexpr (Debug::kBuiltWithThreadSanitizer) {
            GTEST_SKIP () << "BackTrace does not use libbacktrace with the thread sanitizer (BackTrace.h)";
        }
        // libbacktrace reads the program's whole symbol table and debug information (BackTrace.h): a function with internal
        // linkage is named too - in Release as in Debug - where the dynamic symbol table names none
        wstring bt = BackTraceInternalFrames_::InAnonymousNamespace_ ();
        EXPECT_TRUE (Characters::String{bt}.Contains ("InAnonymousNamespace_")) << Characters::String{bt}.AsUTF8<string> ();
#else
        GTEST_SKIP () << "only with libbacktrace (Linux, where the compiler finds it) is a function with internal linkage named";
#endif
    }
}

namespace {
    namespace Test7_ThrowError_promotions_and_conditions_ {
        namespace Private_ {

            /*
             *  A third-party-style error_category: its own numbering, mapped onto std::errc through
             *  default_error_condition () - exactly what the LibCurl and getaddrinfo/DNS categories do.
             *  ThrowError () promises that ANY such category participates automatically; these tests pin that
             *  promise without dragging IO::Network into an Execution::Exceptions test. The real libcurl
             *  category is checked where it belongs, in the networking regression tests.
             */
            constexpr int kFakeTimedOut_ = 101;
            constexpr int kFakeNoMemory_ = 102;
            constexpr int kFakeOther_    = 103;

            const error_category& Fake_error_category_ () noexcept
            {
                class FakeCategory_ : public error_category {
                public:
                    virtual const char* name () const noexcept override
                    {
                        return "Stroika-ExceptionsTest-third-party-ish";
                    }
                    virtual string message (int ev) const override
                    {
                        return "fake error " + to_string (ev);
                    }
                    virtual error_condition default_error_condition (int ev) const noexcept override
                    {
                        switch (ev) {
                            case kFakeTimedOut_:
                                return make_error_condition (errc::timed_out);
                            case kFakeNoMemory_:
                                return make_error_condition (errc::not_enough_memory);
                        }
                        return error_condition{ev, *this};
                    }
                };
                static const FakeCategory_ kInstance_;
                return kInstance_;
            }

            /*
             *  Why the documented advice is "catch system_error, never SystemErrorException": Stroika adds its
             *  UNICODE-string/Activity support to a std exception type by deriving Exception<THAT_TYPE> from it,
             *  and any two of those meet only at their common std base. That is not academic -
             *  IO::FileSystem::Exception is an Exception<filesystem_error>, so a caller catching
             *  SystemErrorException silently misses every filesystem error.
             *  (std::ios_base::failure stands in for filesystem_error here purely to avoid dragging <filesystem>
             *  into this test; they are the only two subclasses of system_error the standard defines.)
             */
            static_assert (is_base_of_v<system_error, SystemErrorException>);
            static_assert (is_base_of_v<system_error, Execution::Exception<ios_base::failure>>);
            static_assert (not is_base_of_v<SystemErrorException, Execution::Exception<ios_base::failure>>);

            template <typename THROWER>
            void CheckIsTimeout_ (THROWER&& thrower, const char* label)
            {
                try {
                    thrower ();
                    EXPECT_TRUE (false) << label << ": expected an exception";
                }
                catch (const system_error& e) {
                    EXPECT_TRUE (Execution::IsA (e, errc::timed_out)) << label << ": got " << e.code ().message ();
                }
                catch (...) {
                    EXPECT_TRUE (false) << label << ": threw something which is not a system_error";
                }
            }

            /*
             *  THE regression test for the defect all of this exists to prevent. Before v3.0d25 a libcurl
             *  timeout was a plain system_error in libcurl's own category, so catch (const TimeOutException&)
             *  never matched it - which cost two release-validation re-runs before anyone noticed the
             *  tolerance code was catching the wrong thing. However a timeout is produced, it must answer to
             *  ONE portable test.
             */
            void TimeoutsFromEverySourceMatchTheCondition_ ()
            {
                CheckIsTimeout_ ([] () { ThrowError (error_code{kFakeTimedOut_, Fake_error_category_ ()}); },
                                 "ThrowError (third-party category)");
                CheckIsTimeout_ ([] () { ThrowError (errc::timed_out); }, "ThrowError (errc::timed_out)");
                CheckIsTimeout_ ([] () { ThrowError (errc::timed_out, "with a message"sv); }, "ThrowError (errc, message)");
                CheckIsTimeout_ ([] () { ThrowPOSIXErrNo (ETIMEDOUT); }, "ThrowPOSIXErrNo (ETIMEDOUT)");
#if qStroika_Platform_Windows
                CheckIsTimeout_ ([] () { ThrowSystemErrNo (WAIT_TIMEOUT); }, "ThrowSystemErrNo (WAIT_TIMEOUT)");
                CheckIsTimeout_ ([] () { ThrowSystemErrNo (ERROR_INTERNET_TIMEOUT); }, "ThrowSystemErrNo (ERROR_INTERNET_TIMEOUT)");
#else
                CheckIsTimeout_ ([] () { ThrowSystemErrNo (ETIMEDOUT); }, "ThrowSystemErrNo (ETIMEDOUT)");
#endif
            }

            /*
             *  bad_alloc is the one promotion which changes what a caller must CATCH, since it does not derive
             *  from system_error. Before v3.0d25 OS errors did this but third-party-category errors did not.
             */
            void OutOfMemoryAlwaysBecomesBadAlloc_ ()
            {
                auto check = [] (auto&& thrower, const char* label) {
                    try {
                        thrower ();
                        EXPECT_TRUE (false) << label << ": expected an exception";
                    }
                    catch (const bad_alloc&) {
                        // Good
                    }
                    catch (...) {
                        EXPECT_TRUE (false) << label << ": expected bad_alloc";
                    }
                };
                check ([] () { ThrowError (error_code{kFakeNoMemory_, Fake_error_category_ ()}); }, "ThrowError (third-party category)");
                check ([] () { ThrowPOSIXErrNo (ENOMEM); }, "ThrowPOSIXErrNo (ENOMEM)");
            }

            /*
             *  Promotion changes the TYPE thrown, never the code carried - so e.code () still names where the
             *  error actually came from. The single documented exception is the Windows WAIT_TIMEOUT
             *  workaround, whose entire purpose is to substitute a code which compares equal.
             */
            void PromotionPreservesTheOriginalErrorCode_ ()
            {
                try {
                    ThrowError (error_code{kFakeTimedOut_, Fake_error_category_ ()});
                    EXPECT_TRUE (false);
                }
                catch (const system_error& e) {
                    EXPECT_TRUE (Execution::IsA (e, errc::timed_out));
                    EXPECT_TRUE (e.code ().value () == kFakeTimedOut_);
                    EXPECT_TRUE (e.code ().category () == Fake_error_category_ ());
                }
            }

            void UnpromotedCodesPassThroughUnchanged_ ()
            {
                try {
                    ThrowError (error_code{kFakeOther_, Fake_error_category_ ()});
                    EXPECT_TRUE (false);
                }
                catch (const system_error& e) {
                    EXPECT_TRUE (e.code ().value () == kFakeOther_);
                    EXPECT_TRUE (e.code ().category () == Fake_error_category_ ());
                    EXPECT_TRUE (e.code () != errc::timed_out);
                    EXPECT_TRUE (e.code () != errc::not_enough_memory);
                }
            }

            /*
             *  Documentation-as-test. Comparing against a specific error_code matches only the ONE source which
             *  produced it; comparing against a CONDITION matches every source. Getting this wrong is the
             *  code-level twin of the type-level mistake (catch (const TimeOutException&)) which hid the
             *  original defect - it compiles, it reads fine, and it silently misses.
             */
            void TestTheConditionNotTheCode_ ()
            {
                const error_code kFromThirdParty_ = error_code{kFakeTimedOut_, Fake_error_category_ ()};
                EXPECT_TRUE (kFromThirdParty_ == errc::timed_out);                             // RIGHT
                EXPECT_FALSE (kFromThirdParty_ == error_code (ETIMEDOUT, system_category ())); // the trap
            }

            /*
             *  Catching the BASE must not cost you the Stroika half of the exception - which is the thing that
             *  makes the "catch system_error, not SystemErrorException" advice safe to give. Both the UNICODE
             *  message and the Activity stack come back, because Characters::ToString () cross-casts to
             *  ExceptionStringHelper and returns GetFullErrorMessage (). Reading e.what () instead is the lossy
             *  path, and is what this test exists to discourage.
             */
            void UnicodeAndActivitiesSurviveABaseClassCatch_ ()
            {
                static const Activity    kDoingTheThing_{"doing the thing"sv};
                const Characters::String kMsg_ = L"context zß水𝄋";
                try {
                    DeclareActivity declareActivity{&kDoingTheThing_};
                    ThrowError (error_code{kFakeTimedOut_, Fake_error_category_ ()}, kMsg_);
                    EXPECT_TRUE (false);
                }
                catch (const system_error& e) { // deliberately the BASE, not SystemErrorException
                    const Characters::String kGot_ = Characters::ToString (e);
                    EXPECT_TRUE (kGot_.Contains (kMsg_));              // the UNICODE message survived
                    EXPECT_TRUE (kGot_.Contains ("doing the thing"));  // ... and so did the Activity
                    EXPECT_TRUE (Execution::IsA (e, errc::timed_out)); // ... and it is still a timeout
                }
                catch (...) {
                    EXPECT_TRUE (false);
                }
            }
        }
    }
    GTEST_TEST (Foundation_Execution_Exceptions, Test7_ThrowError_promotions_and_conditions_)
    {
        using namespace Test7_ThrowError_promotions_and_conditions_;
        Debug::TraceContextBumper ctx{"Test7_ThrowError_promotions_and_conditions_"};
        Private_::TimeoutsFromEverySourceMatchTheCondition_ ();
        Private_::OutOfMemoryAlwaysBecomesBadAlloc_ ();
        Private_::PromotionPreservesTheOriginalErrorCode_ ();
        Private_::UnpromotedCodesPassThroughUnchanged_ ();
        Private_::TestTheConditionNotTheCode_ ();
        Private_::UnicodeAndActivitiesSurviveABaseClassCatch_ ();
    }
}

namespace {
    GTEST_TEST (Foundation_Execution_Exceptions, Handle_ErrNoResultInterruption_AbortBeforeCall_)
    {
        Debug::TraceContextBumper ctx{"Handle_ErrNoResultInterruption_AbortBeforeCall_"};
        // an abort already requested is thrown before call - so call never runs
        atomic<bool> running{false};
        atomic<bool> aborted{false};
        atomic<bool> called{false};
        Thread::Ptr  t = Thread::New (
            [&] () {
                running = true;
                while (not aborted) {
                    this_thread::yield ();
                }
                (void)Handle_ErrNoResultInterruption ([&] () {
                    called = true;
                    return 0;
                });
            },
            Thread::eAutoStart);
        while (not running) {
            this_thread::yield ();
        }
        t.Abort ();
        aborted = true;
        t.WaitForDone ();
        EXPECT_FALSE (called);
    }
    GTEST_TEST (Foundation_Execution_Exceptions, Handle_ErrNoResultInterruption_AbortDuringCall_)
    {
        Debug::TraceContextBumper ctx{"Handle_ErrNoResultInterruption_AbortDuringCall_"};
        // an abort that comes while call runs, and does not interrupt it, leaves call's result to its caller - who sees the abort
        // at its next cancellation point: thrown on the way out, it would lose what call did (data read, a descriptor made)
        atomic<bool> inCall{false};
        atomic<bool> aborted{false};
        atomic<int>  result{0};
        Thread::Ptr  t = Thread::New (
            [&] () {
                result = Handle_ErrNoResultInterruption ([&] () {
                    inCall = true;
                    while (not aborted) {
                        this_thread::yield ();
                    }
                    return 42;
                });
                Thread::CheckForInterruption ();
            },
            Thread::eAutoStart);
        while (not inCall) {
            this_thread::yield ();
        }
        t.Abort ();
        aborted = true;
        t.WaitForDone ();
        EXPECT_EQ (result, 42);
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
