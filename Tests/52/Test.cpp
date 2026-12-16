/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
//  TEST    Foundation::Time
#include "Stroika/Foundation/StroikaPreComp.h"

#include <chrono>
#include <cstdlib>
#include <ctime>
#include <iostream>
#include <sstream>

#include "Stroika/Foundation/Characters/ToString.h"
#include "Stroika/Foundation/Common/Locale.h"
#include "Stroika/Foundation/Containers/SortedMapping.h"
#include "Stroika/Foundation/Debug/Assertions.h"
#include "Stroika/Foundation/Debug/Trace.h"
#include "Stroika/Foundation/Debug/Visualizations.h"
#include "Stroika/Foundation/Execution/CommandLine.h"
#include "Stroika/Foundation/Execution/Module.h"
#include "Stroika/Foundation/Execution/ProcessRunner.h"
#include "Stroika/Foundation/Execution/Sleep.h"
#include "Stroika/Foundation/Math/Common.h"
#include "Stroika/Foundation/Time/Date.h"
#include "Stroika/Foundation/Time/DateTime.h"
#include "Stroika/Foundation/Time/Duration.h"
#include "Stroika/Foundation/Time/OptionallyZonedDateTime.h"
#include "Stroika/Foundation/Time/Realtime.h"
#include "Stroika/Foundation/Time/ZoneNeutralDateTime.h"
#include "Stroika/Foundation/Traversal/DiscreteRange.h"
#include "Stroika/Foundation/Traversal/Range.h"

#include "Stroika/Frameworks/Test/TestHarness.h"

using namespace Stroika::Foundation;
using namespace Stroika::Foundation::Characters::Literals;
using namespace Stroika::Foundation::Time;

using namespace Stroika::Frameworks;

using Stroika::Foundation::Debug::TraceContextBumper;

namespace {
    /*
     *  Test code only: sets TZ (nullptr: removes it) for this object's lifetime, has the C library read it again, then puts it
     *  back. What that does differs by platform, since Stroika examines TZ only on POSIX (@see Timezone):
     *      o   POSIX: TZ is the local time zone - so a test sets it to run in a time zone of its choosing, not the machine's
     *      o   Windows: Stroika never looks at TZ, but the C library's time functions do - so a test sets it to make the C
     *          library disagree with Windows, and checks that Stroika still follows Windows (DateTime_NowIsNowUTC_)
     */
    class ScopedTZ_ {
    public:
        ScopedTZ_ (const char* value)
        {
            DISABLE_COMPILER_MSC_WARNING_START (4996)
            const char* was = std::getenv ("TZ");
            DISABLE_COMPILER_MSC_WARNING_END (4996)
            fSaved_ = was == nullptr ? nullopt : optional<string>{was};
            Set_ (value);
        }
        ScopedTZ_ (const ScopedTZ_&) = delete;
        ~ScopedTZ_ ()
        {
            Set_ (fSaved_ ? fSaved_->c_str () : nullptr);
        }

    private:
        static void Set_ (const char* value)
        {
#if qStroika_Platform_POSIX
            if (value == nullptr) {
                ::unsetenv ("TZ");
            }
            else {
                ::setenv ("TZ", value, 1);
            }
            ::tzset ();
#elif qStroika_Platform_Windows
            ::_putenv_s ("TZ", value == nullptr ? "" : value); // "" removes it
            ::_tzset ();
#endif
        }
        optional<string> fSaved_;
    };
}

#if qCompilerAndStdLib_arm_isConstantEvaluatedInCtor_UnusedValueWarning_Buggy
// Wraps all the tests, not each line: constructing a Date or DateTime triggers it, and there are too many to wrap one by one
DISABLE_COMPILER_GCC_WARNING_START ("GCC diagnostic ignored \"-Wunused-value\"");
#endif

#if qStroika_HasComponent_googletest
namespace {
    GTEST_TEST (Foundation_Time, AssumptionsAboutUnderlyingTimeLocaleLibrary_)
    {
        TraceContextBumper ctx{"AssumptionsAboutUnderlyingTimeLocaleLibrary_"};

        auto test_locale_time_get_date_order_no_order_Buggy = [] (const String& localeName) {
            TraceContextBumper ctx{"test_locale_time_get_date_order_no_order_Buggy"};
            try {
                std::locale              l{localeName.AsNarrowSDKString (Characters::eIgnoreErrors)};
                const time_get<wchar_t>& tmget = use_facet<time_get<wchar_t>> (l);
#if qCompilerAndStdLib_locale_time_get_date_order_no_order_Buggy
                VerifyTestResultWarning (tmget.date_order () == time_base::no_order);
#else
                VerifyTestResultWarning (tmget.date_order () == time_base::mdy);
#endif
            }
            catch (...) {
                // suppress macOS warn here - just not such locale installed
#if !qStroika_Platform_MacOS
                SkipTestPart ("test_locale_time_get_date_order_no_order_Buggy not checked: locale {} not installed"_f(localeName));
#endif
            }
        };
        test_locale_time_get_date_order_no_order_Buggy ("en_US.utf8");
        test_locale_time_get_date_order_no_order_Buggy ("en_US");

        auto localetimeputPCTX_CHECK_StdCPctxTraits1 = [] (const locale& l, bool expect4DigitYear) {
            TraceContextBumper       ctx{"localetimeputPCTX_CHECK_StdCPctxTraits1"};
            const time_put<wchar_t>& tmput = use_facet<time_put<wchar_t>> (l);
            constexpr tm             kOrigDate_{47, 18, 16, 3, 6, 101}; // tm_mon=6, so July
            tm                       when = kOrigDate_;
            wostringstream           oss;
            const wchar_t            kPattern[] = L"%x";
            tmput.put (oss, oss, ' ', &when, begin (kPattern), begin (kPattern) + ::wcslen (kPattern));
            String tmpStringRep = oss.str ();
            if (expect4DigitYear) {
                EXPECT_TRUE (tmpStringRep == "7/3/2001" or tmpStringRep == "07/03/2001");
            }
            else {
                EXPECT_TRUE (tmpStringRep == "7/3/01" or tmpStringRep == "07/03/01");
            }
        };
        auto localetimeputPCTX_CHECK_StdCPctxTraits = [=] () {
            TraceContextBumper ctx{"localetimeputPCTX_CHECK_StdCPctxTraits"};
            localetimeputPCTX_CHECK_StdCPctxTraits1 (locale::classic (), StdCPctxTraits::kLocaleClassic_Write4DigitYear);
            try {
                localetimeputPCTX_CHECK_StdCPctxTraits1 (locale{"en_US"}, StdCPctxTraits::kLocaleENUS_Write4DigitYear);
            }
            catch (...) {
                SkipTestPart ("localetimeputPCTX_CHECK_StdCPctxTraits not checked: en_US locale not installed");
            }
            try {
                localetimeputPCTX_CHECK_StdCPctxTraits1 (locale{"en_US.utf8"}, StdCPctxTraits::kLocaleENUS_Write4DigitYear);
            }
            catch (...) {
                // suppress macos warn here - just not such locale installed
#if !qStroika_Platform_MacOS
                SkipTestPart ("localetimeputPCTX_CHECK_StdCPctxTraits not checked: en_US.utf8 locale not installed");
#endif
            }
        };
        localetimeputPCTX_CHECK_StdCPctxTraits ();

        auto testDateLocaleRoundTripsForDateWithThisLocale_get_put_Lib_ = [] (int tm_Year, int tm_Mon, int tm_mDay, const locale& l) {
            TraceContextBumper ctx{"testDateLocaleRoundTripsForDateWithThisLocale_get_put_Lib_"};
            //DbgTrace (L"year=%d, tm_Mon=%d, tm_mDay=%d", tm_Year, tm_Mon, tm_mDay);
            ::tm origDateTM{};
            origDateTM.tm_year = tm_Year;
            origDateTM.tm_mon  = tm_Mon;
            origDateTM.tm_mday = tm_mDay;

            //const wchar_t kPattern[] = L"%x";
            const wchar_t kPattern[] = L"%Y-%m-%d";

            wstring tmpStringRep;
            {
                const time_put<wchar_t>& tmput = use_facet<time_put<wchar_t>> (l);
                tm                       when  = origDateTM;
                wostringstream           oss;
                tmput.put (oss, oss, ' ', &when, begin (kPattern), begin (kPattern) + ::wcslen (kPattern));
                tmpStringRep = oss.str ();
            }
            //DbgTrace (L"tmpStringRep=%s", tmpStringRep.c_str ());
            tm resultTM{};
            {
                const time_get<wchar_t>&     tmget = use_facet<time_get<wchar_t>> (l);
                ios::iostate                 state = ios::goodbit;
                wistringstream               iss{tmpStringRep};
                istreambuf_iterator<wchar_t> itbegin{iss}; // beginning of iss
                istreambuf_iterator<wchar_t> itend;        // end-of-stream
                tmget.get (itbegin, itend, iss, state, &resultTM, std::begin (kPattern), std::begin (kPattern) + ::wcslen (kPattern));
            }
            //DbgTrace (L"resultTM.tm_year=%d", resultTM.tm_year);
            VerifyTestResultWarning (origDateTM.tm_year == resultTM.tm_year);
            VerifyTestResultWarning (origDateTM.tm_mon == resultTM.tm_mon);
            VerifyTestResultWarning (origDateTM.tm_mday == resultTM.tm_mday);
        };
        // this test doesnt make much sense - revisit!!! --LGP 2021-03-05
        testDateLocaleRoundTripsForDateWithThisLocale_get_put_Lib_ (12, 5, 1, locale::classic ());
        testDateLocaleRoundTripsForDateWithThisLocale_get_put_Lib_ (-148, 10, 19, locale::classic ());
        testDateLocaleRoundTripsForDateWithThisLocale_get_put_Lib_ (121, 2, 4, locale::classic ());
        testDateLocaleRoundTripsForDateWithThisLocale_get_put_Lib_ (105, 5, 1, locale::classic ());

        auto getPCTMRequiresLeadingZeroBug = [] () {
            TraceContextBumper           ctx{"getPCTMRequiresLeadingZeroBug"};
            std::locale                  l     = locale::classic ();
            const time_get<wchar_t>&     tmget = use_facet<time_get<wchar_t>> (l);
            ios::iostate                 state = ios::goodbit;
            wistringstream               iss{L"11/1/2002"};
            istreambuf_iterator<wchar_t> itbegin{iss}; // beginning of iss
            istreambuf_iterator<wchar_t> itend;        // end-of-stream
            tm                           resultTM{};
            wstring                      fmt = String{Date::kMonthDayYearFormat}.As<wstring> ();
            [[maybe_unused]] auto        i   = tmget.get (itbegin, itend, iss, state, &resultTM, fmt.data (), fmt.data () + fmt.length ());
#if qCompilerAndStdLib_locale_time_get_PCTM_RequiresLeadingZero_Buggy
            EXPECT_TRUE ((state & ios::badbit) or (state & ios::failbit));
#else
            EXPECT_TRUE (not((state & ios::badbit) or (state & ios::failbit)));
#endif
        };
        getPCTMRequiresLeadingZeroBug ();

        auto std_get_time_pctxBuggyTest = [] () {
            TraceContextBumper ctx{"std_get_time_pctxBuggyTest"};
            //wstring wRep = L"3pm";   // this works
            wstring                                   wRep = L"3:00";
            locale                                    l    = locale::classic ();
            wistringstream                            iss{wRep};
            [[maybe_unused]] const time_get<wchar_t>& tmget    = use_facet<time_get<wchar_t>> (l);
            [[maybe_unused]] ios::iostate             errState = ios::goodbit;
            tm                                        when{};
            wstring                                   formatPattern = L"%X"; // or %EX, or %T all fail
            istreambuf_iterator<wchar_t>              itbegin (iss);         // beginning of iss
            istreambuf_iterator<wchar_t>              itend;                 // end-of-stream

            istreambuf_iterator<wchar_t> i;
            i = tmget.get (itbegin, itend, iss, errState, &when, formatPattern.c_str (), formatPattern.c_str () + formatPattern.length ());
        };
        std_get_time_pctxBuggyTest ();

        auto tmget_dot_get_locale_date_order_buggy_test_ = [] () {
            TraceContextBumper ctx{"tmget_dot_get_locale_date_order_buggy_test_"};
            try {
                std::locale              l{"en_US.utf8"}; // originally tested with locale {} - which defaulted to C-locale
                const time_get<wchar_t>& tmget = use_facet<time_get<wchar_t>> (l);
                ios::iostate             state = ios::goodbit;
                wistringstream iss{L"03/07/21 16:18:47"}; // qCompilerAndStdLib_locale_time_get_reverses_month_day_with_2digit_year_Buggy ONLY triggered if YEAR 2-digits - 4-digit year fine
                constexpr tm                 kTargetTM_MDY_{47, 18, 16, 7, 2};
                constexpr tm                 kTargetTM_DMY_{47, 18, 16, 3, 6};
                istreambuf_iterator<wchar_t> itbegin{iss}; // beginning of iss
                istreambuf_iterator<wchar_t> itend;        // end-of-stream
                tm                           resultTM{};
                VerifyTestResultWarning (tmget.date_order () == time_base::mdy or qCompilerAndStdLib_locale_time_get_date_order_no_order_Buggy);
                static const wstring  kFmt_ = String{DateTime::kShortLocaleFormatPattern}.As<wstring> ();
                [[maybe_unused]] auto i = tmget.get (itbegin, itend, iss, state, &resultTM, kFmt_.data (), kFmt_.data () + kFmt_.length ());
                if ((state & ios::badbit) or (state & ios::failbit)) {
#if !_LIBCPP_VERSION
                    // Known that _LIBCPP_VERSION (clang libc++) treats this as an error and quite reasonable - so only warn for other cases so I can add exclusions here
                    SkipTestPart ("tmget_dot_get_locale_date_order_buggy_test_ not checked: this library would not parse its test date");
#endif
                }
                else {
                    EXPECT_EQ (resultTM.tm_sec, kTargetTM_MDY_.tm_sec);   // which == kTargetTM_DMY_
                    EXPECT_EQ (resultTM.tm_min, kTargetTM_MDY_.tm_min);   // ..
                    EXPECT_EQ (resultTM.tm_hour, kTargetTM_MDY_.tm_hour); // ..
                    // libstdc++ returns 21, and visual studio 121 - clang libc++ -1879 - all reasonable - DONT CHECK THIS - undefined for 2-digit year -- LGP 2021-03-08
                    if (tmget.date_order () == time_base::mdy or
                        (qCompilerAndStdLib_locale_time_get_date_order_no_order_Buggy and tmget.date_order () == time_base::no_order)) {
#if qCompilerAndStdLib_locale_time_get_reverses_month_day_with_2digit_year_Buggy
                        EXPECT_EQ (resultTM.tm_mday, kTargetTM_DMY_.tm_mday); // sadly wrong values
                        EXPECT_EQ (resultTM.tm_mon, kTargetTM_DMY_.tm_mon);
#else
                        EXPECT_EQ (resultTM.tm_mday, kTargetTM_MDY_.tm_mday);
                        EXPECT_EQ (resultTM.tm_mon, kTargetTM_MDY_.tm_mon);
#endif
                    }
                    else if (tmget.date_order () == time_base::dmy) {
                        EXPECT_EQ (resultTM.tm_mday, kTargetTM_DMY_.tm_mday);
                        EXPECT_EQ (resultTM.tm_mon, kTargetTM_DMY_.tm_mon);
                    }
                }
            }
            catch (...) {
#if !qStroika_Platform_MacOS
                SkipTestPart ("tmget_dot_get_locale_date_order_buggy_test_ not checked: locale not installed");
#endif
            }
        };
        tmget_dot_get_locale_date_order_buggy_test_ ();
    }
}

namespace {
    template <typename DATEORTIME>
    void TestRoundTripFormatThenParseNoChange_ (DATEORTIME startDateOrTime, const locale& l)
    {
        // disable for now cuz fails SO OFTEN
        String     formatByLocale = startDateOrTime.Format (l);
        DATEORTIME andBack        = DATEORTIME::Parse (formatByLocale, l);
        if constexpr (same_as<DATEORTIME, DateTime>) {
            // a locale's formats name no time zone (Parse reads the text in local time): its date and time of day come back
            EXPECT_EQ (ZoneNeutralDateTime{startDateOrTime}, ZoneNeutralDateTime{andBack});
        }
        else {
            EXPECT_EQ (startDateOrTime, andBack);
        }
    }
    template <typename DATEORTIME>
    void TestRoundTripFormatThenParseNoChange_ (DATEORTIME startDateOrTime)
    {
        TestRoundTripFormatThenParseNoChange_ (startDateOrTime, locale{});
        TestRoundTripFormatThenParseNoChange_ (startDateOrTime, locale::classic ());
        try {
            TestRoundTripFormatThenParseNoChange_ (startDateOrTime, Common::FindNamedLocale ("en", "us"));
        }
        catch ([[maybe_unused]] const Common::LocaleNotFoundException& e) {
            SkipTestPart ("en_US locale not installed");
        }
        // should add test like this...
        //EXPECT_TRUE (startDateOrTime == DATEORTIME::Parse (startDateOrTime.Format (DATEORTIME::PrintFormat::eCurrentLocale), DATEORTIME::PrintFormat::ParseFormat::eCurrentLocale));
    }
}

// Skip some locale tests cuz so little works
//////https://github.com/SophistSolutions/Stroika/issues/243 (STK-107) -- BROKEN
#define qSupport_TestRoundTripFormatThenParseNoChange_For_TimeOfDay_ 0
#define qSupport_TestRoundTripFormatThenParseNoChange_For_Date_ 0
#define qSupport_TestRoundTripFormatThenParseNoChange_For_DateTime_ 0

#if !qSupport_TestRoundTripFormatThenParseNoChange_For_TimeOfDay_
namespace {
    template <>
    void TestRoundTripFormatThenParseNoChange_ ([[maybe_unused]] TimeOfDay startDateOrTime)
    {
    }
}
#endif

#if !qSupport_TestRoundTripFormatThenParseNoChange_For_Date_
namespace {
    template <>
    void TestRoundTripFormatThenParseNoChange_ ([[maybe_unused]] Date startDateOrTime)
    {
    }
}
#endif

#if !qSupport_TestRoundTripFormatThenParseNoChange_For_DateTime_
namespace {
    template <>
    void TestRoundTripFormatThenParseNoChange_ ([[maybe_unused]] DateTime startDateOrTime)
    {
    }
}
#endif

namespace {
    GTEST_TEST (Foundation_Time, TestTickCountGrowsMonotonically_)
    {
        TraceContextBumper     ctx{"TestTickCountGrowsMonotonically_"};
        Time::TimePointSeconds start = Time::GetTickCount ();
        Execution::Sleep (100ms);
        EXPECT_TRUE (start <= Time::GetTickCount ());
    }
}

namespace {
    GTEST_TEST (Foundation_Time, TestTimeOfDay_)
    {
        TraceContextBumper ctx{"TestTimeOfDay_"};
        {
            optional<TimeOfDay> t;
            EXPECT_TRUE (not t.has_value ());
            TimeOfDay t2{2};
            EXPECT_TRUE (t < t2);
            EXPECT_TRUE (not t2.Format (locale{}).empty ());
            EXPECT_EQ (t2.GetHours (), 0);
            EXPECT_EQ (t2.GetMinutes (), 0);
            EXPECT_EQ (t2.GetSeconds (), 2);
            TestRoundTripFormatThenParseNoChange_ (t2);
        }
        {
            TimeOfDay t2{5 * 60 * 60 + 3 * 60 + 49};
            EXPECT_EQ (t2.GetHours (), 5);
            EXPECT_EQ (t2.GetMinutes (), 3);
            EXPECT_EQ (t2.GetSeconds (), 49);
            TestRoundTripFormatThenParseNoChange_ (t2);
        }
        {
            TimeOfDay t2{24 * 60 * 60 - 1};
            EXPECT_EQ (t2.GetHours (), 23);
            EXPECT_EQ (t2.GetMinutes (), 59);
            EXPECT_EQ (t2.GetSeconds (), 59);
            EXPECT_EQ (t2.GetAsSecondsCount (), TimeOfDay::kMax.GetAsSecondsCount ()); // kMax: the last nanosecond of that second
            EXPECT_LT (t2, TimeOfDay::kMax);
            TestRoundTripFormatThenParseNoChange_ (t2);
        }
        {
            EXPECT_EQ (TimeOfDay::Parse ("3pm", locale::classic ()).GetAsSecondsCount (), 15 * 60 * 60u);
            EXPECT_EQ (TimeOfDay::Parse ("3PM", locale::classic ()).GetAsSecondsCount (), 15 * 60 * 60u);
            EXPECT_EQ (TimeOfDay::Parse ("3am", locale::classic ()).GetAsSecondsCount (), 3 * 60 * 60u);
            EXPECT_EQ (TimeOfDay::Parse ("3:00", locale::classic ()).GetAsSecondsCount (), 3 * 60 * 60u);
            EXPECT_EQ (TimeOfDay::Parse ("16:00", locale::classic ()).GetAsSecondsCount (), 16 * 60 * 60u);
        }
        {
            // Not sure these should ALWAYS work in any locale. Probably not. But any locale I'd test in??? Maybe... Good for starters anyhow...
            //      -- LGP 2011-10-08
            EXPECT_EQ (TimeOfDay::Parse ("3pm").GetAsSecondsCount (), 15 * 60 * 60u);
            EXPECT_EQ (TimeOfDay::Parse ("3am").GetAsSecondsCount (), 3 * 60 * 60u);
            EXPECT_EQ (TimeOfDay::Parse ("3:00").GetAsSecondsCount (), 3 * 60 * 60u);
            EXPECT_EQ (TimeOfDay::Parse ("16:00").GetAsSecondsCount (), 16 * 60 * 60u);
        }
        try {
            // set the global C++ locale (used by PrintFormat::eCurrentLocale) to US english, and verify things look right.
            Common::ScopedUseLocale tmpLocale{Common::FindNamedLocale ("en", "us")};
#if qCompilerAndStdLib_locale_en_US_time_24_hour
            // macOS's en_US locale formats time 24-hour (@see qCompilerAndStdLib_locale_en_US_time_24_hour)
            EXPECT_EQ (TimeOfDay{101}.Format (locale{}), "00:01:41");
            EXPECT_EQ (TimeOfDay{60}.Format (TimeOfDay::eCurrentLocale_WithZerosStripped), "0:01");
            EXPECT_EQ (TimeOfDay{60 * 60 + 101}.Format (locale{}), "01:01:41");
            EXPECT_EQ (TimeOfDay{60 * 60 + 101}.Format (TimeOfDay::eCurrentLocale_WithZerosStripped), "1:01:41");
            EXPECT_EQ (TimeOfDay{60 * 60 + 60}.Format (TimeOfDay::eCurrentLocale_WithZerosStripped), "1:01");
#else
            EXPECT_EQ (TimeOfDay{101}.Format (locale{}), "12:01:41 AM");
            EXPECT_EQ (TimeOfDay{60}.Format (TimeOfDay::eCurrentLocale_WithZerosStripped), "12:01 AM");
            EXPECT_TRUE (TimeOfDay{60 * 60 + 101}.Format (locale{}) == "1:01:41 AM" or
                         TimeOfDay{60 * 60 + 101}.Format (locale{}) == "01:01:41 AM");
            EXPECT_EQ (TimeOfDay{60 * 60 + 101}.Format (TimeOfDay::eCurrentLocale_WithZerosStripped), "1:01:41 AM");
            EXPECT_EQ (TimeOfDay{60 * 60 + 60}.Format (TimeOfDay::eCurrentLocale_WithZerosStripped), "1:01 AM");
#endif
        }
        catch ([[maybe_unused]] const Common::LocaleNotFoundException& e) {
            SkipTestPart ("en_US locale not installed");
        }
        {
            EXPECT_EQ (TimeOfDay{101}.Format (locale{}), "00:01:41");
            EXPECT_EQ (TimeOfDay{60}.Format (locale{}), "00:01:00");
            EXPECT_EQ (TimeOfDay{60}.Format (TimeOfDay::eCurrentLocale_WithZerosStripped), "0:01");
            EXPECT_EQ (TimeOfDay{60 * 60 + 101}.Format (locale{}), "01:01:41");
            EXPECT_EQ (TimeOfDay{60 * 60 + 101}.Format (TimeOfDay::eCurrentLocale_WithZerosStripped), "1:01:41");
            EXPECT_EQ (TimeOfDay{60 * 60 + 60}.Format (locale{}), "01:01:00");
        }
        {
            TimeOfDay threePM = TimeOfDay::Parse ("3pm", locale::classic ());
            EXPECT_EQ (threePM.Format (locale::classic ()), "15:00:00"); // UGH!!!
            TestRoundTripFormatThenParseNoChange_ (threePM);
        }
    }
}

namespace {
    GTEST_TEST (Foundation_Time, TestDate_)
    {
        TraceContextBumper ctx{"TestDate_"};
        auto               VERIFY_ROUNDTRIP_XML_ = [] (const Date& d) {
            EXPECT_EQ (Date::Parse (d.Format (Date::kISO8601Format), Date::kISO8601Format), d);
        };
        {
            Date d{1903y, April, 4d};
            TestRoundTripFormatThenParseNoChange_ (d);
            EXPECT_EQ (d.Format (Date::kISO8601Format), "1903-04-04");
            VERIFY_ROUNDTRIP_XML_ (d);
            d = d.Add (4);
            VERIFY_ROUNDTRIP_XML_ (d);
            EXPECT_EQ (d.Format (Date::kISO8601Format), "1903-04-08");
            d = d.Add (-4);
            VERIFY_ROUNDTRIP_XML_ (d);
            EXPECT_EQ (d.Format (Date::kISO8601Format), "1903-04-04");
            TestRoundTripFormatThenParseNoChange_ (d);
        }
        {
            // checked (eThrow), a Date is a day of its month, in Date's range (kMin to kMax)
            using DataExchange::ValidationStrategy;
            EXPECT_THROW ((Date{2026y, November, 31d, ValidationStrategy::eThrow}), Date::FormatException);
            EXPECT_THROW ((Date{2026y, February, 29d, ValidationStrategy::eThrow}), Date::FormatException);
            EXPECT_EQ ((Date{2028y, February, 29d, ValidationStrategy::eThrow}).Format (Date::kISO8601Format), "2028-02-29");
            EXPECT_THROW ((Date{chrono::year{9000}, January, 1d, ValidationStrategy::eThrow}), Date::FormatException);
        }
        try {
            Date d = Date::Parse ("09/14/1752", Date::kMonthDayYearFormat);
            EXPECT_EQ (d, Date::kGregorianCalendarEpoch.fYMD);
            EXPECT_EQ (d.Format (Date::kISO8601Format), "1752-09-14"); // xml cuz otherwise we get confusion over locale - COULD use hardwired US locale at some point?
            TestRoundTripFormatThenParseNoChange_ (d);
        }
        catch (...) {
            EXPECT_TRUE (false);
        }
        {
            optional<Date> d;
            EXPECT_TRUE (d < Date::Now ());
            EXPECT_TRUE (Date::Now () > d);
            //TestRoundTripFormatThenParseNoChange_ (d);
        }
        {
            Date d = Date::kGregorianCalendarEpoch.fYMD;
            EXPECT_TRUE (d < DateTime::Now ().GetDate ());
            EXPECT_TRUE (not(DateTime::Now ().GetDate () < d));
            EXPECT_EQ (d.Format (Date::kISO8601Format), "1752-09-14"); // xml cuz otherwise we get confusion over locale - COULD use hardwired US locale at some point?
            TestRoundTripFormatThenParseNoChange_ (d);
        }
        {
            Date d = Date{300y / January / 3};
            EXPECT_TRUE (d < DateTime::Now ().GetDate ());
            EXPECT_TRUE (not(DateTime::Now ().GetDate () < d));
            EXPECT_EQ (d.Format (Date::kISO8601Format), "0300-01-03");
            TestRoundTripFormatThenParseNoChange_ (d);
        }
        {
            Date d = Date::kMin;
            EXPECT_TRUE (d < DateTime::Now ().GetDate ());
            EXPECT_TRUE (not(DateTime::Now ().GetDate () < d));
            EXPECT_EQ (d.Format (Date::kISO8601Format), "-4712-01-01"); // xml cuz otherwise we get confusion over locale - COULD use hardwired US locale at some point?
            TestRoundTripFormatThenParseNoChange_ (d);
        }
        try {
            EXPECT_EQ (Date::Parse ("11/3/2001", Date::kMonthDayYearFormat), (Date{Year{2001}, Time::November, DayOfMonth (3)}));
            EXPECT_EQ (Date::Parse ("11/3/2001", Date::kMonthDayYearFormat).Format (Date::kMonthDayYearFormat), "11/03/2001");
        }
        catch (...) {
            // See qCompilerAndStdLib_locale_time_get_PCTM_RequiresLeadingZero_Buggy if this is triggered
            DbgTrace ("qCompilerAndStdLib_locale_time_get_PCTM_RequiresLeadingZero_Buggy"_f);
            EXPECT_TRUE (false);
            Execution::ReThrow ();
        }
        {
            EXPECT_TRUE (Date::kMin < Date::kMax);
            EXPECT_TRUE (Date::kMin <= Date::kMax);
            EXPECT_TRUE (not(Date::kMin > Date::kMax));
            EXPECT_TRUE (not(Date::kMin >= Date::kMax));
            TestRoundTripFormatThenParseNoChange_ (Date::kMin);
            TestRoundTripFormatThenParseNoChange_ (Date::kMax);
        }
        try {
            // set the global C++ locale (used by PrintFormat::eCurrentLocale) to US english, and verify things look right.
            Common::ScopedUseLocale tmpLocale{Common::FindNamedLocale ("en", "us")};
            Date                    d = Date{1903y, April, 5d};
            TestRoundTripFormatThenParseNoChange_ (d);
            EXPECT_TRUE (d.Format (locale{}) == "4/5/1903" or d.Format (locale{}) == "04/05/1903");
            EXPECT_EQ (d.Format (Date::eCurrentLocale_WithZerosStripped), "4/5/1903");
        }
        catch ([[maybe_unused]] const Common::LocaleNotFoundException& e) {
            SkipTestPart ("en_US locale not installed");
        }
        {
            Date d = Date{1903y, April, 5d};
            EXPECT_TRUE (d.Format (locale{}) == "4/5/1903" or d.Format (locale{}) == "04/05/1903" or d.Format (locale{}) == "04/05/03");
            EXPECT_TRUE (d.Format (Date::eCurrentLocale_WithZerosStripped) == "4/5/1903" or d.Format (Date::eCurrentLocale_WithZerosStripped) == "4/5/03");
        }
        {
            Date d = Date{Date::JulianDayNumber{2455213}};
            EXPECT_EQ (d.Format (), "1/16/10");
        }
        {
            Date d = Date{2012y / May / 1d};
            EXPECT_EQ (d.GetJulianRep (), 2456049u); //https://aa.usno.navy.mil/data/JulianDate
        }
        {
            EXPECT_EQ (Date::ToJulianRep (Date::FromJulianRep (0)), 0u);
            for (int i = 0; i < 10 * 1000; ++i) {
                // just a random sampling to assure reversible/consistent
                EXPECT_EQ (Date::ToJulianRep (Date::FromJulianRep (i * 300)), i * 300u);
            }
        }
        {
            Date d = 1906y / May / 12d;
            d      = d + 1;
            EXPECT_EQ (d, (1906y / May / 13d));
        }
        {
            Date d1 = 2026y / November / 1d;
            Date d2 = 2026y / November / 9d;
            EXPECT_EQ (DayDifference (d2, d1), 8);
            EXPECT_EQ (DayDifference (d1, d2), -8);
            EXPECT_EQ (DayDifference (d1, d1), 0);
            EXPECT_EQ (DayDifference (Date::kMax, Date::kMin), static_cast<int> (Date::kMax.GetJulianRep () - Date::kMin.GetJulianRep ()));
            EXPECT_EQ (DayDifference (Date::kMin, Date::kMax), -static_cast<int> (Date::kMax.GetJulianRep () - Date::kMin.GetJulianRep ()));
        }
    }
}

namespace {
    GTEST_TEST (Foundation_Time, TestDateTime_)
    {
        TraceContextBumper ctx{"TestDateTime_"};
        {
            DateTime d{Date{1903y, April, 4d}, nullopt, Timezone::kUTC};
            EXPECT_EQ (d.Format (DateTime::kISO8601Format), "1903-04-04");
            TestRoundTripFormatThenParseNoChange_ (d);
        }
        {
            optional<DateTime> d;
            EXPECT_TRUE (d < DateTime::Now ());
            EXPECT_TRUE (DateTime::Now () > d);
            //TestRoundTripFormatThenParseNoChange_ (d);
        }
        {
            DbgTrace ("DateTime::Now()={}"_f, Characters::ToString (DateTime::Now ()));
            DbgTrace ("DateTime::Now().AsUTC ()={}"_f, Characters::ToString (DateTime::Now ().AsUTC ()));
            DbgTrace ("DateTime::Now().AsLocalTime ()={}"_f, Characters::ToString (DateTime::Now ().AsLocalTime ()));
            DbgTrace ("Timezone::kLocalTime.GetBiasFromUTC (fDate_, TimeOfDay{{0}})={}"_f,
                      Timezone::kLocalTime.GetBiasFromUTC (DateTime::Now ().GetDate (), TimeOfDay{0}));
            {
                DateTime regTest{time_t (1598992961)};
                EXPECT_TRUE (regTest.GetTimezone () == Timezone::kUTC);
                EXPECT_TRUE ((regTest.GetDate () == Date{Year{2020}, September, DayOfMonth{1}}));
                EXPECT_TRUE ((regTest.GetTimeOfDay () == TimeOfDay{20, 42, 41}));
                if (Timezone::kLocalTime.GetBiasFromUTC (regTest.GetDate (), *regTest.GetTimeOfDay ()) == -4 * 60 * 60) {
                    DbgTrace ("Eastern US timezone"_f);
                    EXPECT_TRUE ((regTest.AsLocalTime () ==
                                  DateTime{Date{Year{2020}, September, DayOfMonth{1}}, TimeOfDay{20 - 4, 42, 41}, Timezone::kLocalTime}));
                }
                else {
                    DbgTrace ("other timezone: offset={}"_f, Timezone::kLocalTime.GetBiasFromUTC (regTest.GetDate (), *regTest.GetTimeOfDay ()));
                }
            }
        }
        {
            DateTime d = {Date::kGregorianCalendarEpoch.fYMD, TimeOfDay{0}, Timezone::kUTC};
            EXPECT_TRUE (d < DateTime::Now ());
            EXPECT_TRUE (DateTime::Now () > d);
            d = DateTime{d.GetDate (), d.GetTimeOfDay (), Timezone::kUTC}; // so that compare works - cuz we don't know timezone we'll run test with...
            EXPECT_EQ (d.Format (DateTime::kISO8601Format), "1752-09-14T00:00:00Z"); // xml cuz otherwise we get confusion over locale - COULD use hardwired US locale at some point?
            TestRoundTripFormatThenParseNoChange_ (d);
        }
        {
            DateTime d = DateTime::kMin;
            EXPECT_TRUE (d < DateTime::Now ());
            EXPECT_TRUE (DateTime::Now () > d);
            d = DateTime{d.GetDate (), d.GetTimeOfDay (), Timezone::kUTC}; // so that compare works - cuz we don't know timezone we'll run test with...
            EXPECT_EQ (d.Format (DateTime::kISO8601Format), "-4712-01-01T00:00:00Z"); // xml cuz otherwise we get confusion over locale - COULD use hardwired US locale at some point?
            TestRoundTripFormatThenParseNoChange_ (d);
        }
        //// TODO - FIX FOR PrintFormat::eCurrentLocale_WITHZEROESTRIPPED!!!!
        try {
            // set the global C++ locale (used by PrintFormat::eCurrentLocale) to US english, and verify things look right.
            Common::ScopedUseLocale tmpLocale{Common::FindNamedLocale ("en", "us")};
            Date                    d = Date{1903y, April, 5d};
            DateTime                dt{d, TimeOfDay{101}, Timezone::kUTC};

            {
                String tmp = dt.Format (locale{});
#if qCompilerAndStdLib_locale_pctC_returns_numbers_not_alphanames_Buggy
                EXPECT_TRUE (tmp == "4/5/1903 12:01:41 AM" or tmp == "04/05/1903 12:01:41 AM");
#else
#if qCompilerAndStdLib_locale_en_US_time_24_hour
                EXPECT_EQ (tmp, "Sun Apr  5 00:01:41 1903");
#else
                EXPECT_EQ (tmp, "Sun 05 Apr 1903 12:01:41 AM");
#endif
#endif
            }
            DateTime dt2{d, TimeOfDay{60}, Timezone::kUTC};
            //TOFIX!EXPECT_TRUE (dt2.Format (DateTime::PrintFormat::eCurrentLocale) == "4/4/1903 12:01 AM");
        }
        catch ([[maybe_unused]] const Common::LocaleNotFoundException& e) {
            SkipTestPart ("en_US locale not installed");
        }
        {
            Date d = Date{1903y, April, 6d};
            TestRoundTripFormatThenParseNoChange_ (d);
            DateTime dt{d, TimeOfDay{101}, Timezone::kUTC};
            TestRoundTripFormatThenParseNoChange_ (dt);
            String tmp = dt.Format (locale{});
            EXPECT_EQ (tmp, "Mon Apr  6 00:01:41 1903"); // see qCompilerAndStdLib_locale_pctC_returns_numbers_not_alphanames_Buggy if fails
            DateTime dt2{d, TimeOfDay{60}, Timezone::kUTC};
            TestRoundTripFormatThenParseNoChange_ (dt2);
            // want a variant that does this formatting!
            //EXPECT_TRUE (dt2.Format (DateTime::PrintFormat::eCurrentLocale) == "4/4/1903 12:01 AM");
        }
        EXPECT_TRUE (DateTime::Parse ("2010-01-01", DateTime::kISO8601Format).GetDate ().GetYear () == Time::Year{2010});
        {
            DateTime now = DateTime::Now ();
            TestRoundTripFormatThenParseNoChange_ (now);
            // the short locale form names no time zone - Parse reads it in local time, as now is - and has whole seconds
            const DateTime nowInWholeSeconds{now.GetDate (), TimeOfDay{now.GetTimeOfDay ()->GetAsSecondsCount ()}, Timezone::kLocalTime};

            constexpr bool kLocaleDateTimeFormatMaybeLossy_{true}; // 2 digit date - 03/04/05 parsed as 2005 on windows, and 1905 of glibc (neither wrong) - see StdCPctxTraits, but cannot consult it cuz we could be using any locale
            if (kLocaleDateTimeFormatMaybeLossy_) {
                String   nowShortLocaleForm = now.Format (locale{}, DateTime::kShortLocaleFormatPattern);
                DateTime dt                 = DateTime::Parse (nowShortLocaleForm, DateTime::kShortLocaleFormatPattern);
                // This roundtrip can be lossy, becaue the date 2016 could be represented as '16' and then when mapped the other way as
                // 1916 (locale::classic ()). So fixup the year before comparing
                Time::Year nYear = now.GetDate ().GetYear ();
                Date       d     = dt.GetDate ();
                if (d.GetYear () != nYear) {
                    EXPECT_TRUE (((nYear - d.GetYear ()).count () % 100) == 0);
                    d  = Date{nYear, d.GetMonth (), d.GetDayOfMonth ()};
                    dt = DateTime{dt, d};
                }
                EXPECT_EQ (nowInWholeSeconds, dt); // if this fails, look at qCompilerAndStdLib_locale_time_get_reverses_month_day_with_2digit_year_Buggy
            }
            else {
                EXPECT_EQ (nowInWholeSeconds, DateTime::Parse (now.Format (DateTime::kShortLocaleFormatPattern), DateTime::kShortLocaleFormatPattern));
            }
        }
        {
            const DateTime kProblemBaseDT_ = DateTime{Date{2023y / February / 18}, TimeOfDay{10, 35, 59}, Timezone::kLocalTime};
            const DateTime kProblemDT_     = DateTime{Date{2023y / March / 2d}, TimeOfDay{10, 35, 59}, Timezone::kLocalTime};
            Duration       diff            = kProblemDT_ - kProblemBaseDT_;
            EXPECT_TRUE (diff == days{12}); // note not a leap year
        }
        {
            Time::TimePointSeconds now = Time::GetTickCount ();

            for (Time::DurationSeconds dso : initializer_list<Time::DurationSeconds>{3s, 995s, 3.4s, 3004.5s, 1055646.4s, 60s * 60 * 24 * 300}) {
                // test going back and forth between TimePointSeconds and DateTime...
                Time::TimePointSeconds ds = dso + now;
                DateTime               dt{ds};
                EXPECT_NEAR (ds.time_since_epoch ().count (), dt.As<Time::TimePointSeconds> ().time_since_epoch ().count (), 1.1);
            }
        }
        {
            auto roundTripD = [] (DateTime dt) {
                String   s   = dt.Format (DateTime::kRFC1123Format);
                DateTime dt2 = DateTime::Parse (s, DateTime::kRFC1123Format);
                EXPECT_TRUE (dt == dt2);
            };
            auto roundTripS = [] (String s) {
                DateTime dt = DateTime::Parse (s, DateTime::kRFC1123Format);
                EXPECT_EQ (dt.Format (DateTime::kRFC1123Format), s);
            };

            // Parse eRFC1123
            EXPECT_TRUE (DateTime::Parse ("Wed, 09 Jun 2021 10:18:14 GMT", DateTime::kRFC1123Format) ==
                         (DateTime{Date{Time::Year{2021}, June, 9d}, TimeOfDay{10, 18, 14}, Timezone::kUTC}));
            // from https://www.feedvalidator.org/docs/error/InvalidRFC2822Date.html
            EXPECT_TRUE (DateTime::Parse ("Wed, 02 Oct 2002 08:00:00 EST", DateTime::kRFC1123Format) ==
                         (DateTime{Date{Time::Year{2002}, October, 2d}, TimeOfDay{8, 0, 0}, Timezone (-5 * 60)}));
            EXPECT_TRUE (DateTime::Parse ("Wed, 02 Oct 2002 13:00:00 GMT", DateTime::kRFC1123Format) ==
                         (DateTime{Date{Time::Year{2002}, October, 2d}, TimeOfDay{8, 0, 0}, Timezone (-5 * 60)}));
            EXPECT_TRUE (DateTime::Parse ("Wed, 02 Oct 2002 15:00:00 +0200", DateTime::kRFC1123Format) ==
                         (DateTime{Date{Time::Year{2002}, October, 2d}, TimeOfDay{8, 0, 0}, Timezone (-5 * 60)}));

            EXPECT_TRUE (DateTime::Parse ("Tue, 6 Nov 2018 06:25:51 -0800 (PST)", DateTime::kRFC1123Format) ==
                         (DateTime{Date{Time::Year{2018}, November, 6d}, TimeOfDay{6, 25, 51}, Timezone (-8 * 60)}));

            roundTripD (DateTime{Date{Time::Year{2021}, June, 9d}, TimeOfDay{10, 18, 14}, Timezone::kUTC});

            // Careful with these, because there are multiple valid string representations for a given date
            roundTripS ("Wed, 02 Oct 2002 13:00:00 GMT");
            roundTripS ("Wed, 02 Oct 2002 15:00:00 +0200");
            roundTripS ("Wed, 02 Oct 2002 15:00:00 -0900");
        }
        // clang-format off
        {
            // difference
            {
                constexpr Date kDate_{Time::Year {2016}, Time::MonthOfYear{9}, 29d};
                constexpr TimeOfDay kTOD_{10, 21, 32};
                constexpr TimeOfDay kTOD2_{10, 21, 35};
                EXPECT_TRUE ((DateTime {kDate_, kTOD_, Timezone::kUTC} - DateTime {kDate_, kTOD2_, Timezone::kUTC}).As<Time::DurationSeconds::rep> () == -3);
                EXPECT_TRUE ((DateTime {kDate_, kTOD2_, Timezone::kUTC} - DateTime {kDate_, kTOD_, Timezone::kUTC}).As<Time::DurationSeconds::rep> () == 3);
                EXPECT_TRUE ((DateTime {kDate_.Add (1), kTOD_, Timezone::kUTC} - DateTime {kDate_, kTOD_, Timezone::kUTC}).As<Time::DurationSeconds::rep> () == 24 * 60 * 60);
                EXPECT_TRUE ((DateTime {kDate_, kTOD_, Timezone::kUTC} - DateTime {kDate_.Add (1), kTOD_, Timezone::kUTC}).As<Time::DurationSeconds::rep> () == -24 * 60 * 60);
            }
            {
                EXPECT_TRUE ((DateTime::Now () - DateTime::kMin) > "P200Y"_duration);
            }
        }
        {
            // https://github.com/SophistSolutions/Stroika/issues/691 (STK-555) - Improve Timezone object so that we can read time with +500, and respect that
            {
                constexpr Date      kDate_{2016y, Time::MonthOfYear {9}, 29d};
                constexpr TimeOfDay kTOD_{10, 21, 32};
                DateTime            td  = DateTime::Parse ("2016-09-29T10:21:32-04:00", DateTime::kISO8601Format);
                DateTime            tdu = td.AsUTC ();
                EXPECT_EQ (tdu, (DateTime{kDate_, TimeOfDay{kTOD_.GetHours () + 4, kTOD_.GetMinutes (), kTOD_.GetSeconds ()}, Timezone::kUTC}));
            }
            {
                constexpr Date      kDate_ = Date {2016y, Time::MonthOfYear {9}, 29d};
                constexpr TimeOfDay kTOD_{10, 21, 32};
                DateTime            td  = DateTime::Parse ("2016-09-29T10:21:32-0400", DateTime::kISO8601Format);
                DateTime            tdu = td.AsUTC ();
                EXPECT_EQ (tdu, ( DateTime{kDate_, TimeOfDay{kTOD_.GetHours () + 4, kTOD_.GetMinutes (), kTOD_.GetSeconds ()}, Timezone::kUTC}));
            }
            {
                constexpr Date      kDate_{2016y, Time::MonthOfYear {9}, 29d};
                constexpr TimeOfDay kTOD_{10, 21, 32};
                DateTime            td  = DateTime::Parse ("2016-09-29T10:21:32-04", DateTime::kISO8601Format);
                DateTime            tdu = td.AsUTC ();
                EXPECT_EQ (tdu, ( DateTime{kDate_, TimeOfDay{kTOD_.GetHours () + 4, kTOD_.GetMinutes (), kTOD_.GetSeconds ()}, Timezone::kUTC}));
            }
        }
        {
            // https://github.com/SophistSolutions/Stroika/issues/1082 (STK-950)
            try {
                [[maybe_unused]]DateTime dt = DateTime::Parse ("1906-05-12x12:00:00+00", DateTime::kISO8601Format);
                EXPECT_TRUE (false);
            }
            catch (const DateTime::FormatException&) {
                // good
            }
            catch (...) {
                EXPECT_TRUE (false);
            }
            try {
                DateTime dt = DateTime::Parse ("1906-05-12 12:00:00+00", DateTime::kISO8601Format);    //allowed to use space or 't'
                EXPECT_EQ (dt.GetDate (), (Date{1906y, May, 12d}));
                EXPECT_EQ (dt.GetTimeOfDay () ,(TimeOfDay {12, 0, 0}));
                EXPECT_EQ (dt.GetTimezone ().GetBiasFromUTC (dt.GetDate (), *dt.GetTimeOfDay ()) , 0);
            }
            catch (...) {
                EXPECT_TRUE (false);
            }
            try {
                DateTime dt = DateTime::Parse ("1906-05-12T12:00:00+00", DateTime::kISO8601Format);
                EXPECT_TRUE ((dt.GetDate () == Date{1906y, May, 12d}));
                EXPECT_TRUE ((1906y/May/12d == Date{1906y, May, 12d}));
                EXPECT_TRUE ((dt.GetTimeOfDay () == TimeOfDay {12, 0, 0}));
                EXPECT_TRUE (dt.GetTimezone ().GetBiasFromUTC (dt.GetDate (), *dt.GetTimeOfDay ()) == 0);
            }
            catch (...) {
                EXPECT_TRUE (false);
            }
         }
    }
}
// clang-format on

namespace {
    GTEST_TEST (Foundation_Time, DateTime_time_t_)
    {
        TraceContextBumper ctx{"DateTime_time_t_"};
        {
            DateTime d{Date{2000y, April, DayOfMonth{20}}, nullopt, Timezone::kUTC};
            EXPECT_EQ (d.As<time_t> (), 956188800); // source - http://www.onlineconversion.com/unix_time.htm
        }
        {
            DateTime d = DateTime{Date{1995y, June, 4d}, TimeOfDay::Parse ("3pm", locale{}), Timezone::kUTC};
            EXPECT_EQ (d.As<time_t> (), 802278000); // source - http://www.onlineconversion.com/unix_time.htm
        }
        {
            DateTime d = DateTime{Date{1995y, June, 4d}, TimeOfDay::Parse ("3pm"), Timezone::kUTC};
            EXPECT_EQ (d.As<time_t> (), 802278000); // source - http://www.onlineconversion.com/unix_time.htm
        }
        {
            DateTime d = DateTime{Date{1995y, June, 4d}, TimeOfDay::Parse ("3am"), Timezone::kUTC};
            EXPECT_EQ (d.As<time_t> (), 802234800); // source - http://www.onlineconversion.com/unix_time.htm
        }
        {
            DateTime d = DateTime{Date{1995y, June, 4d}, TimeOfDay::Parse ("3:00"), Timezone::kUTC};
            EXPECT_EQ (d.As<time_t> (), 802234800); // source - http://www.onlineconversion.com/unix_time.htm
        }
        {
            const time_t kTEST = 802234800;
            DateTime     d     = DateTime{kTEST};
            EXPECT_EQ (d.As<time_t> (), kTEST); // source - http://www.onlineconversion.com/unix_time.htm
        }
    }

    /*
     *  NowUTC () is UTC - between two readings of time () - and Now () local time
     */
    GTEST_TEST (Foundation_Time, DateTime_NowUTC_)
    {
        TraceContextBumper ctx{"DateTime_NowUTC_"};
        DateTime           before{::time (nullptr)};
        DateTime           utc = DateTime::NowUTC ();
        DateTime           after{::time (nullptr)};
        EXPECT_EQ (utc.GetTimezone (), Timezone::kUTC);
        EXPECT_LE (before, utc);
        // time () has whole seconds (NowUTC (), on Windows, milliseconds), and glibc's reads a coarse clock - which, just past a
        // second, can still give the one before
        EXPECT_LE (utc, after.AddSeconds (2));
        EXPECT_NE (DateTime::Now ().GetTimezone (), Timezone::kLocalTime); // resolved when made: the local time zone of then
    }

    /*
     *  Now () and NowUTC () are the same moment, whatever TZ says: America/New_York (as Cygwin sets it - which Windows' C library
     *  reads as UTC), and India's +05:30 - between them, a zone other than the machine's own, wherever it is
     */
    GTEST_TEST (Foundation_Time, DateTime_NowIsNowUTC_)
    {
        TraceContextBumper ctx{"DateTime_NowIsNowUTC_"};
        for (const char* tz : {"America/New_York", "IST-5:30"}) {
            ScopedTZ_ setTZ{tz};
            EXPECT_LT (std::abs ((DateTime::Now () - DateTime::NowUTC ()).count ()), 2) << "TZ=" << tz;
        }
    }

    /*
     *  A timespec (and on POSIX a timeval) is a moment since the UNIX epoch, as a time_t is: the DateTime made from one is in
     *  UTC - so in local time it is still the same moment
     */
    GTEST_TEST (Foundation_Time, DateTime_FromTimespec_)
    {
        TraceContextBumper ctx{"DateTime_FromTimespec_"};
        ScopedTZ_          setTZ{"IST-5:30"}; // so on POSIX local time is surely not UTC (Windows' own zone may be)
        constexpr time_t   kWhen = 1234567890;
        const DateTime     fromTimeT{kWhen};
        ::timespec         ts{};
        ts.tv_sec = kWhen;
        EXPECT_EQ (DateTime{ts}.GetTimezone (), Timezone::kUTC);
        EXPECT_EQ (DateTime{ts}.AsLocalTime ().AsUTC (), fromTimeT);
#if qStroika_Platform_POSIX
        ::timeval tv{};
        tv.tv_sec = kWhen;
        EXPECT_EQ (DateTime{tv}.GetTimezone (), Timezone::kUTC);
        EXPECT_EQ (DateTime{tv}.AsLocalTime ().AsUTC (), fromTimeT);
#endif
    }

    /*
     *  A TimeOfDay - so a DateTime - is precise to the nanosecond: a C++ time keeps its fraction of a second through one, as does
     *  ISO 8601 text, and arithmetic and comparisons count it
     */
    GTEST_TEST (Foundation_Time, DateTime_SubSecond_)
    {
        TraceContextBumper ctx{"DateTime_SubSecond_"};
        {
            const TimeOfDay t{1500ms};
            EXPECT_EQ (t.GetAsSecondsCount (), 1u);
            EXPECT_EQ (t.GetNanoseconds (), 500'000'000u);
            EXPECT_LT (TimeOfDay{1s}, TimeOfDay{1s + 1ns});
            EXPECT_EQ (TimeOfDay::kMax.GetAsSecondsCount (), TimeOfDay::kSecondsPerDay - 1);
            EXPECT_EQ (TimeOfDay::kMax.GetNanoseconds (), 999'999'999u);
            EXPECT_EQ (TimeOfDay{Duration{0.25}}.GetNanoseconds (), 250'000'000u);
            // a floating-point duration rounded to the nanosecond: a Duration's 12.1 seconds is stored just below 12.1
            EXPECT_EQ (TimeOfDay{Duration{12.1}}.GetNanoseconds (), 100'000'000u);
            EXPECT_EQ (TimeOfDay{Duration{12.1}}.Format (TimeOfDay::kISO8601Format), "00:00:12.100"sv);
            EXPECT_EQ (TimeOfDay{chrono::duration<double>{86'399.9999999999}}, TimeOfDay::kMax); // rounded up no further than the day's last nanosecond
            EXPECT_EQ ((TimeOfDay{chrono::duration<int64_t, std::pico>{1'999}}.GetNanoseconds ()), 1u); // an integral one finer than that: truncated
            EXPECT_THROW ((TimeOfDay{24h, DataExchange::ValidationStrategy::eThrow}), TimeOfDay::FormatException);
            // from hour, minute, seconds and nanoseconds
            static_assert (TimeOfDay{14, 30, 15, 250'000'000}.GetNanoseconds () == 250'000'000u);
            EXPECT_EQ ((TimeOfDay{14, 30, 15, 250'000'000}), (TimeOfDay{14h + 30min + 15s + 250ms}));
            EXPECT_EQ ((TimeOfDay{23, 59, 59, 999'999'999}), TimeOfDay::kMax);
            EXPECT_EQ ((TimeOfDay{14, 30, 15, 250'000'000, DataExchange::ValidationStrategy::eThrow}), (TimeOfDay{14, 30, 15, 250'000'000}));
            EXPECT_THROW ((TimeOfDay{14, 30, 15, 1'000'000'000, DataExchange::ValidationStrategy::eThrow}), TimeOfDay::FormatException);
            EXPECT_EQ (TimeOfDay::MakeQuietly (14, 30, 15, 250'000'000).value (), (TimeOfDay{14, 30, 15, 250'000'000}));
            EXPECT_FALSE (TimeOfDay::MakeQuietly (24, 0, 0));
            EXPECT_FALSE (TimeOfDay::MakeQuietly (14, 60, 0));
            EXPECT_FALSE (TimeOfDay::MakeQuietly (14, 30, 61));
            EXPECT_FALSE (TimeOfDay::MakeQuietly (14, 30, 15, 1'000'000'000));
            EXPECT_THROW ((TimeOfDay{23, 59, 61, DataExchange::ValidationStrategy::eThrow}), TimeOfDay::FormatException); // past a leap second (@see LeapSecond_)
        }
        {
            const chrono::seconds kHMS = 12h + 34min + 56s;
            EXPECT_EQ (TimeOfDay{kHMS}.Format (TimeOfDay::kISO8601Format), "12:34:56"sv);
            EXPECT_EQ (TimeOfDay{kHMS + 250ms}.Format (TimeOfDay::kISO8601Format), "12:34:56.250"sv);
            EXPECT_EQ (TimeOfDay{kHMS + 1us}.Format (TimeOfDay::kISO8601Format), "12:34:56.000001"sv);
            EXPECT_EQ (TimeOfDay{kHMS + 1ns}.Format (TimeOfDay::kISO8601Format), "12:34:56.000000001"sv);
            EXPECT_EQ (TimeOfDay::Parse ("12:34:56,5"sv, TimeOfDay::kISO8601Format), TimeOfDay{kHMS + 500ms});
            EXPECT_EQ (TimeOfDay::Parse ("12:34:56.1234567891"sv, TimeOfDay::kISO8601Format), TimeOfDay{kHMS + 123'456'789ns}); // past the ninth digit, dropped
            // a field out of range is no time, as DateTime's reader finds too
            for (string_view s : {"25:00"sv, "24:00"sv, "10:60"sv, "10:30:61"sv, "-1:00"sv}) {
                EXPECT_FALSE (TimeOfDay::ParseQuietly (String{s}, TimeOfDay::kISO8601Format)) << s;
            }
        }
        const Date oct5{Time::Year{2026}, October, 5d};
        {
            for (chrono::nanoseconds f : {123'456'789ns, chrono::nanoseconds{1us}, chrono::nanoseconds{1ns}}) {
                DateTime d{oct5, TimeOfDay{21h + 30min + f}, Timezone::kUTC};
                EXPECT_EQ (DateTime::Parse (d.Format (DateTime::kISO8601Format), DateTime::kISO8601Format), d) << d.Format (DateTime::kISO8601Format);
            }
            EXPECT_EQ ((DateTime{oct5, TimeOfDay{21h + 30min + 123'456'789ns}, Timezone::kUTC}.Format (DateTime::kISO8601Format)),
                       "2026-10-05T21:30:00.123456789Z"sv);
        }
        {
            // a time_point, to the system clock's precision (libc++'s: microseconds; Windows': 100ns), and a timespec, to the
            // nanosecond, both ways
            const auto tp = chrono::time_point_cast<chrono::system_clock::duration> (
                chrono::sys_time<chrono::nanoseconds>{chrono::nanoseconds{1'700'000'000'123'456'789}});
            EXPECT_EQ (DateTime{tp}.GetTimeOfDay ()->GetNanoseconds (),
                       static_cast<uint32_t> (chrono::duration_cast<chrono::nanoseconds> (tp.time_since_epoch () % 1s).count ()));
            EXPECT_EQ (DateTime{tp}.As<chrono::system_clock::time_point> (), tp);
            const chrono::time_point<chrono::system_clock, chrono::duration<double>> floatingTP{chrono::duration<double>{12.1}};
            EXPECT_EQ (DateTime{floatingTP}.GetTimeOfDay ()->GetNanoseconds (), 100'000'000u); // rounded too, as a duration is
            ::timespec ts{};
            ts.tv_sec             = 1'234'567'890;
            ts.tv_nsec            = 987'654'321;
            const ::timespec back = DateTime{ts}.As<::timespec> ();
            EXPECT_EQ (back.tv_sec, ts.tv_sec);
            EXPECT_EQ (back.tv_nsec, ts.tv_nsec);
            ts.tv_nsec = 1'000'000'000;
            EXPECT_THROW (DateTime{ts}, TimeOfDay::FormatException); // from outside the program: checked
        }
        {
            // arithmetic: a fraction carried into the seconds, and counted in a difference; zones keep it
            const DateTime d{oct5, TimeOfDay{10s + 900ms}, Timezone::kUTC};
            EXPECT_EQ (d.Add (Duration{0.2}), (DateTime{oct5, TimeOfDay{11s + 100ms}, Timezone::kUTC}));
            EXPECT_NEAR ((d.Add (Duration{1.25}) - d).count (), 1.25, 1e-9);
            EXPECT_LT (d, d.Add (Duration{1e-9}));
            const DateTime edt{oct5, TimeOfDay{17h + 30min + 123ns}, Timezone{-4 * 60}};
            EXPECT_EQ (edt.AsUTC ().GetTimeOfDay ()->GetNanoseconds (), 123u);
            EXPECT_EQ (edt.AsUTC ().AsTimezone (Timezone{-4 * 60}), edt);
        }
#if qStroika_Platform_Windows
        {
            // a FILETIME's 100ns units, and a SYSTEMTIME's milliseconds
            const time_t     unixSeconds = DateTime{oct5, TimeOfDay{21, 30, 0}, Timezone::kUTC}.As<time_t> ();
            const uint64_t   ticks       = (static_cast<uint64_t> (unixSeconds) + 11'644'473'600ull) * 10'000'000 + 1'234'567;
            const ::FILETIME ft{static_cast<::DWORD> (ticks), static_cast<::DWORD> (ticks >> 32)};
            EXPECT_EQ (DateTime{ft}.GetTimeOfDay ()->GetNanoseconds (), 123'456'700u);
            EXPECT_EQ (DateTime{ft}.As<::SYSTEMTIME> ().wMilliseconds, 123);
        }
#endif
    }

    /*
     *  Every half hour of 2026, UTC to local time and back, against the platform's own conversion: the local offset is the one
     *  in effect at that moment - in the hours either side of a daylight saving change too, and on POSIX in zones whose offset
     *  has changed since 1970 (London: +01:00 all year then; Kathmandu: +05:30)
     */
    GTEST_TEST (Foundation_Time, DateTime_LocalTimeAtEachMoment_)
    {
        TraceContextBumper ctx{"DateTime_LocalTimeAtEachMoment_"};
        auto               platformLocal = [] (time_t t) -> DateTime {
#if qStroika_Platform_POSIX
            ::tm local{};
            (void)::localtime_r (&t, &local);
            return DateTime{local, Timezone::kLocalTime};
#elif qStroika_Platform_Windows
            ::DYNAMIC_TIME_ZONE_INFORMATION zone{};
            (void)::GetDynamicTimeZoneInformation (&zone);
            ::SYSTEMTIME utc = DateTime{t}.As<::SYSTEMTIME> ();
            ::SYSTEMTIME local{};
            EXPECT_TRUE (::SystemTimeToTzSpecificLocalTimeEx (&zone, &utc, &local));
            return DateTime{local, Timezone::kLocalTime};
#endif
        };
        auto sameClock = [] (const DateTime& a, const DateTime& b) {
            return a.GetDate () == b.GetDate () and a.GetTimeOfDay () == b.GetTimeOfDay ();
        };
        auto check = [&] (const char* zoneName) {
            const time_t kStart   = DateTime{Date{2026y, January, 1d}, TimeOfDay{0}, Timezone::kUTC}.As<time_t> ();
            unsigned     failures = 0;
            for (time_t t = kStart; t < kStart + 365 * 24 * 60 * 60 and failures < 3; t += 30 * 60) {
                DateTime utc{t};
                DateTime local = utc.AsLocalTime ();
                if (not sameClock (local, platformLocal (t))) {
                    ++failures;
                    ADD_FAILURE () << "AsLocalTime of time_t " << t << " in " << zoneName;
                }
                // and back - but a local time in the hour that repeats is ambiguous, the platform picking either moment
                bool ambiguous = sameClock (local, platformLocal (t - 3600)) or sameClock (local, platformLocal (t + 3600));
                if (not ambiguous and local.AsUTC () != utc) {
                    ++failures;
                    ADD_FAILURE () << "AsUTC of AsLocalTime of time_t " << t << " in " << zoneName;
                }
            }
        };
#if qStroika_Platform_POSIX
        for (const char* tz : {"America/New_York", "Europe/London", "Australia/Sydney", "Asia/Kathmandu"}) {
            ScopedTZ_ setTZ{tz};
            check (tz);
        }
#endif
        check ("the machine's own time zone");
    }

#if qStroika_Platform_POSIX
    /*
     *  Local times converted to UTC, and UTC times to local, again and again - which come from the hours a thread converted
     *  lately, not each from the C library (#1315) - as the C library has them: in a time zone that changes mid-hour, each
     *  side of the change keeps its own offset; and once TZ changes, so does the offset.
     */
    GTEST_TEST (Foundation_Time, Timezone_LocalTimeConvertedAgain_)
    {
        TraceContextBumper ctx{"Timezone_LocalTimeConvertedAgain_"};
        const Date         kDay{2026y, April, 5d}; // the first Sunday in April
        auto               bias = [&] (unsigned int hour, unsigned int minute) {
            return Timezone::kLocalTime.GetBiasInMinutesFromUTC (kDay, TimeOfDay{hour, minute, 0});
        };
        auto local = [&] (unsigned int utcHour, unsigned int utcMinute) {
            return DateTime{kDay, TimeOfDay{utcHour, utcMinute, 0}, Timezone::kUTC}.AsLocalTime ().GetTimeOfDay ();
        };
        {
            // standard time 3 hours behind UTC; daylight saving time 2:30 behind, from 00:15 (03:15 UTC) on the first Sunday in April
            ScopedTZ_ setTZ{"XST3XDT2:30,M4.1.0/0:15,M10.5.0/0:15"};
            for (int i = 0; i < 3; ++i) {
                EXPECT_EQ (bias (0, 10), -180) << i;
                EXPECT_EQ (bias (0, 50), -150) << i;
                EXPECT_EQ (bias (5, 0), -150) << i;
                EXPECT_EQ (local (3, 10), (TimeOfDay{0, 10, 0})) << i;
                EXPECT_EQ (local (3, 20), (TimeOfDay{0, 50, 0})) << i;
                EXPECT_EQ (local (8, 0), (TimeOfDay{5, 30, 0})) << i;
            }
        }
        {
            ScopedTZ_ setTZ{"IST-5:30"};
            for (int i = 0; i < 3; ++i) {
                EXPECT_EQ (bias (5, 0), 330) << i;
                EXPECT_EQ (local (8, 0), (TimeOfDay{13, 30, 0})) << i;
            }
        }
    }
#endif

    /*
     *  AddSeconds to exactly midnight gives midnight; whole days added to a date alone leave it a date alone
     */
    GTEST_TEST (Foundation_Time, DateTime_AddSecondsToMidnight_)
    {
        TraceContextBumper ctx{"DateTime_AddSecondsToMidnight_"};
        const Date         d{2026y, January, 1d};
        EXPECT_EQ ((DateTime{d, TimeOfDay{5, 0, 0}, Timezone::kUTC}.AddSeconds (-5 * 60 * 60).GetTimeOfDay ()), (TimeOfDay{0}));
        EXPECT_EQ ((DateTime{d, TimeOfDay{19, 0, 0}, Timezone::kUTC}.AddSeconds (5 * 60 * 60)), (DateTime{d.Add (1), TimeOfDay{0}, Timezone::kUTC}));
        EXPECT_EQ ((DateTime{d, nullopt, Timezone::kUTC}.AddSeconds (2 * 24 * 60 * 60)), (DateTime{d.Add (2), nullopt, Timezone::kUTC}));
        EXPECT_FALSE ((DateTime{d, nullopt, Timezone::kUTC}.AddSeconds (2 * 24 * 60 * 60).GetTimeOfDay ().has_value ()));
    }

    /*
     *  AsTimezone gives the same moment in another time zone - UTC, a fixed offset, or local time
     */
    GTEST_TEST (Foundation_Time, DateTime_AsTimezone_)
    {
        TraceContextBumper ctx{"DateTime_AsTimezone_"};
        const DateTime     noonUTC{Date{2026y, November, 16d}, TimeOfDay{12, 0, 0}, Timezone::kUTC};
        for (Timezone tz : {Timezone::kUTC, Timezone{5 * 60}, Timezone{-(3 * 60 + 30)}, Timezone::kLocalTime}) {
            DateTime d = noonUTC.AsTimezone (tz);
            if (tz == Timezone::kLocalTime) {
                EXPECT_NE (d.GetTimezone (), Timezone::kLocalTime); // resolved when made: the local time zone of then
            }
            else {
                EXPECT_EQ (d.GetTimezone (), tz);
            }
            EXPECT_EQ (d, noonUTC) << tz.ToString ().AsNarrowSDKString ();
            EXPECT_EQ (d.AsTimezone (Timezone{5 * 60}), noonUTC) << tz.ToString ().AsNarrowSDKString ();
        }
        EXPECT_EQ (noonUTC.AsTimezone (Timezone{5 * 60}).GetTimeOfDay (), (TimeOfDay{17, 0, 0}));
        // a clock reading, in no time zone, read in one: its date and time, in that zone
        EXPECT_EQ ((DateTime{ZoneNeutralDateTime{Date{2026y, November, 16d}, TimeOfDay{12, 0, 0}}, Timezone{5 * 60}}.GetTimeOfDay ()),
                   (TimeOfDay{12, 0, 0}));
    }

    /*
     *  DateTime's comparisons - by moment (the default), or by date, time of day and time zone (CompareStyle eByMembers):
     *  each a consistent order, its EqualsComparer equal exactly where its ThreeWayComparer returns equal
     */
    GTEST_TEST (Foundation_Time, DateTime_Compare_)
    {
        TraceContextBumper ctx{"DateTime_Compare_"};
        const Date         day{2026y, December, 4d};
        // US/Eastern and US/Pacific in winter, as fixed offsets - so these do not depend on the machine's time zone
        const Timezone eastern{-5 * 60};
        const Timezone pacific{-8 * 60};
        const DateTime onePMEastern{day, TimeOfDay{13, 0, 0}, eastern}; // 18:00 UTC
        const DateTime tenAMPacific{day, TimeOfDay{10, 0, 0}, pacific}; // 18:00 UTC: the same moment
        const DateTime tenAMEastern{day, TimeOfDay{10, 0, 0}, eastern}; // 15:00 UTC
        const DateTime nineAMPacific{day, TimeOfDay{9, 0, 0}, pacific}; // 17:00 UTC

        // by moment (operator<=>, operator==): the same moment in another time zone is equal - so a Range contains it at its bound
        EXPECT_EQ (onePMEastern, tenAMPacific);
        EXPECT_LT (tenAMEastern, nineAMPacific);
        EXPECT_TRUE ((Traversal::Range<DateTime>{onePMEastern, DateTime{day, TimeOfDay{14, 0, 0}, eastern}, Traversal::eFullyClosed}.Contains (tenAMPacific)));
        // without converting: not equal in another time zone; ordered by time of day, though 9AM US/Pacific is the later moment
        EXPECT_FALSE ((DateTime::EqualsComparer{DateTimeSupport::CompareStyle::eByMembers}(onePMEastern, tenAMPacific)));
        EXPECT_EQ ((DateTime::ThreeWayComparer{DateTimeSupport::CompareStyle::eByMembers}(nineAMPacific, tenAMEastern)), weak_ordering::less);

        // DateTimes in different time zones order by moment, so Ranges' bounds stay in order - and the union's too
        // (https://github.com/SophistSolutions/Stroika/issues/1324)
        {
            const DateTime nineAMEastern{day, TimeOfDay{9, 0, 0}, eastern}; // 14:00 UTC
            const DateTime tenUTC{day, TimeOfDay{10, 0, 0}, Timezone::kUTC};
            const DateTime onePMUTC{day, TimeOfDay{13, 0, 0}, Timezone::kUTC};
            EXPECT_LT (tenUTC, onePMUTC);
            EXPECT_LT (onePMUTC, nineAMEastern);
            EXPECT_LT (tenUTC, nineAMEastern);
            Traversal::Range<DateTime> a{DateTime{day, TimeOfDay{8, 0, 0}, eastern}, nineAMEastern, Traversal::eFullyClosed}; // 13:00-14:00 UTC
            Traversal::Range<DateTime> b{tenUTC, DateTime{day, TimeOfDay{13, 30, 0}, Timezone::kUTC}, Traversal::eFullyClosed};
            Traversal::Range<DateTime> u = a.UnionBounds (b);
            EXPECT_EQ (u.GetLowerBound (), tenUTC);
            EXPECT_EQ (u.GetUpperBound (), nineAMEastern);
        }

        // each a consistent order - antisymmetric and transitive - equal exactly where its EqualsComparer says so; and
        // operator<=> and operator== are the defaults. Local times at hours no daylight saving change is near
        {
            vector<DateTime> samples;
            for (const Timezone& tz : {Timezone::kUTC, eastern, pacific, Timezone::kLocalTime}) {
                for (unsigned int hour : {9u, 10u, 12u, 13u, 15u, 18u}) {
                    samples.push_back (DateTime{day, TimeOfDay{hour, 0, 0}, tz});
                }
            }
            for (DateTimeSupport::CompareStyle style : {DateTimeSupport::CompareStyle::eByMoment, DateTimeSupport::CompareStyle::eByMembers}) {
                DateTime::EqualsComparer   equal{style};
                DateTime::ThreeWayComparer compare{style};
                for (const DateTime& a : samples) {
                    for (const DateTime& b : samples) {
                        weak_ordering ab = compare (a, b);
                        EXPECT_EQ (equal (a, b), ab == 0);
                        EXPECT_TRUE ((ab == (0 <=> compare (b, a))));
                        for (const DateTime& c : samples) {
                            if (ab <= 0 and compare (b, c) <= 0 and not(compare (a, c) <= 0)) {
                                ADD_FAILURE () << "not transitive: " << Characters::ToString (a).AsNarrowSDKString () << ", "
                                               << Characters::ToString (b).AsNarrowSDKString () << ", "
                                               << Characters::ToString (c).AsNarrowSDKString ();
                            }
                        }
                    }
                }
            }
            for (const DateTime& a : samples) {
                for (const DateTime& b : samples) {
                    EXPECT_EQ (a == b, DateTime::EqualsComparer{}(a, b));
                    EXPECT_EQ (a <=> b, DateTime::ThreeWayComparer{}(a, b));
                }
            }
        }

        // compared without converting - cheaper, but not by moment
        {
            Containers::SortedMapping<DateTime, int> m{DateTime::ThreeWayComparer{DateTimeSupport::CompareStyle::eByMembers}};
            m.Add (DateTime{day, TimeOfDay{12, 0, 0}, Timezone::kLocalTime}, 1);
            m.Add (DateTime{day, TimeOfDay{12, 0, 0}, Timezone::kUTC}, 2);
            m.Add (DateTime{day, TimeOfDay{12, 0, 0}, Timezone{5 * 60 + 45}}, 3); // +05:45 - not the machine's zone, surely
            EXPECT_EQ (m.size (), 3u);
            EXPECT_EQ (m.Lookup (DateTime{day, TimeOfDay{12, 0, 0}, Timezone::kUTC}), optional<int>{2});
        }
    }

    /*
     *  A zone from the IANA time zone database, with its rules: its offset follows daylight saving time - AddSeconds counting
     *  elapsed time across a change, AddDays the calendar
     */
    GTEST_TEST (Foundation_Time, Timezone_Named_)
    {
        TraceContextBumper ctx{"Timezone_Named_"};
        auto               newYork = Timezone::ParseQuietly ("America/New_York"sv);
        if (not newYork) {
            GTEST_SKIP () << "no time zone database";
        }
        EXPECT_EQ (newYork->GetName (), "America/New_York"sv);
        EXPECT_EQ (Timezone::Parse ("America/New_York"sv), *newYork);
        EXPECT_FALSE (Timezone::ParseQuietly ("Not/A_Zone"sv).has_value ());
        EXPECT_FALSE (Timezone{-5 * 60}.GetName ().has_value ());

        // its offset follows daylight saving time
        const Date winter{2026y, January, 15d};
        const Date summer{2026y, July, 15d};
        EXPECT_EQ (newYork->GetBiasInMinutesFromUTC (winter, TimeOfDay{12, 0, 0}), -5 * 60);
        EXPECT_EQ (newYork->GetBiasInMinutesFromUTC (summer, TimeOfDay{12, 0, 0}), -4 * 60);
        EXPECT_EQ (newYork->IsDaylightSavingsTime (winter, TimeOfDay{12, 0, 0}), false);
        EXPECT_EQ (newYork->IsDaylightSavingsTime (summer, TimeOfDay{12, 0, 0}), true);
        EXPECT_EQ ((DateTime{summer, TimeOfDay{12, 0, 0}, *newYork}.Format (DateTime::kISO8601Format)), "2026-07-15T12:00:00-04:00"sv);

        // to and from UTC, by the offset at that moment
        EXPECT_EQ ((DateTime{summer, TimeOfDay{16, 0, 0}, Timezone::kUTC}.AsTimezone (*newYork).GetTimeOfDay ()), (TimeOfDay{12, 0, 0}));
        EXPECT_EQ ((DateTime{winter, TimeOfDay{12, 0, 0}, *newYork}.AsUTC ().GetTimeOfDay ()), (TimeOfDay{17, 0, 0}));
        EXPECT_EQ ((DateTime{winter, TimeOfDay{12, 0, 0}, *newYork}), (DateTime{winter, TimeOfDay{17, 0, 0}, Timezone::kUTC}));
        EXPECT_LT ((DateTime{summer, TimeOfDay{12, 0, 0}, *newYork}), (DateTime{summer, TimeOfDay{16, 30, 0}, Timezone::kUTC}));

        // where the clocks skip from 02:00 to 03:00 (March 8, 2026): an hour after 01:30 is 03:30 - and a day after 09:00 the
        // day before is 09:00 again, 23 hours later
        const DateTime oneThirty{Date{2026y, March, 8d}, TimeOfDay{1, 30, 0}, *newYork};
        EXPECT_EQ (oneThirty.AddSeconds (60 * 60).GetTimeOfDay (), (TimeOfDay{3, 30, 0}));
        EXPECT_EQ (oneThirty.AddSeconds (60 * 60).Difference (oneThirty), Duration{"PT1H"});
        const DateTime nineAM{Date{2026y, March, 7d}, TimeOfDay{9, 0, 0}, *newYork};
        EXPECT_EQ (nineAM.AddDays (1).GetTimeOfDay (), (TimeOfDay{9, 0, 0}));
        EXPECT_EQ (nineAM.AddDays (1).Difference (nineAM), Duration{"PT23H"});
    }

    /*
     *  A named zone the time zone database lacks fails gracefully - Parse throws a BadFormatException, ParseQuietly returns it
     *  - and so does every named zone where the database's files are missing (a minimal Linux image, without tzdata): the rest
     *  of Timezone, which needs no database - UTC, local time, an offset from UTC - works as ever
     */
    GTEST_TEST (Foundation_Time, Timezone_NoSuchZone_)
    {
        TraceContextBumper ctx{"Timezone_NoSuchZone_"};
        EXPECT_FALSE (Timezone::ParseQuietly ("Not/A_Zone"sv).has_value ());
        EXPECT_THROW (Timezone::Parse ("Not/A_Zone"sv), DataExchange::BadFormatException);
        if (Timezone::ParseQuietly ("America/New_York"sv)) {
            return; // the database is there (Timezone_Named_ tests its zones)
        }
        Stroika::Frameworks::Test::WarnTestIssue ("no time zone database: a named zone fails, gracefully"sv);
        EXPECT_THROW (Timezone::Parse ("America/New_York"sv), DataExchange::BadFormatException);
        const Date july{2026y, July, 15d};
        EXPECT_EQ ((DateTime{july, TimeOfDay{12, 0, 0}, Timezone{-5 * 60}}.AsUTC ().GetTimeOfDay ()), (TimeOfDay{17, 0, 0}));
        EXPECT_EQ ((DateTime{july, TimeOfDay{12, 0, 0}, Timezone::kUTC}.Format (DateTime::kISO8601Format)), "2026-07-15T12:00:00Z"sv);
        EXPECT_NO_THROW ((void)DateTime::Now ().AsLocalTime ());
        EXPECT_NO_THROW ((void)Timezone::kLocalTime.GetBiasInMinutesFromUTC (july, TimeOfDay{12, 0, 0}));
    }

    /*
     *  Where daylight saving time ends (November 1, 2026 in New York), the clock shows 01:00-01:59 twice: 05:30 UTC is 01:30
     *  EDT, 06:30 UTC 01:30 EST. A DateTime keeps which pass it is, so each converts back to its own moment, its text has its own
     *  offset, and the two are an hour apart
     */
    GTEST_TEST (Foundation_Time, DateTime_RepeatedHour_)
    {
        TraceContextBumper ctx{"DateTime_RepeatedHour_"};
        auto               newYork = Timezone::ParseQuietly ("America/New_York"sv);
        if (not newYork) {
            GTEST_SKIP () << "no time zone database";
        }
        const Date     nov1{2026y, November, 1d};
        const DateTime firstUTC{nov1, TimeOfDay{5, 30, 0}, Timezone::kUTC};
        const DateTime laterUTC{nov1, TimeOfDay{6, 30, 0}, Timezone::kUTC};
        const DateTime first = firstUTC.AsTimezone (*newYork);
        const DateTime later = laterUTC.AsTimezone (*newYork);
        EXPECT_EQ (first.GetTimeOfDay (), (TimeOfDay{1, 30, 0}));
        EXPECT_EQ (later.GetTimeOfDay (), (TimeOfDay{1, 30, 0}));
        EXPECT_EQ (first.AsUTC (), firstUTC);
        EXPECT_EQ (later.AsUTC (), laterUTC);
        EXPECT_EQ (first.Format (DateTime::kISO8601Format), "2026-11-01T01:30:00-04:00"sv);
        EXPECT_EQ (later.Format (DateTime::kISO8601Format), "2026-11-01T01:30:00-05:00"sv);
        EXPECT_EQ (later.Format (DateTime::kRFC1123Format), "Sun, 01 Nov 2026 01:30:00 -0500"sv);
        EXPECT_EQ (first.IsDaylightSavingsTime (), true);
        EXPECT_EQ (later.IsDaylightSavingsTime (), false);
        EXPECT_NE (first, later);
        EXPECT_LT (first, later);
        EXPECT_LT ((DateTime{nov1, TimeOfDay{1, 45, 0}, *newYork}), later); // 01:45 EDT is before 01:30 EST
        EXPECT_EQ (later.Difference (first), Duration{"PT1H"});
        EXPECT_EQ (later.AddSeconds (-60 * 60), first);
        // made from the date and time, it is the first pass
        EXPECT_EQ ((DateTime{nov1, TimeOfDay{1, 30, 0}, *newYork}), first);
        // by members: the same date, time and zone - then which pass
        EXPECT_FALSE (DateTime::EqualsComparer{DateTimeSupport::CompareStyle::eByMembers}(first, later));
        EXPECT_TRUE (DateTime::ThreeWayComparer{DateTimeSupport::CompareStyle::eByMembers}(first, later) < 0); // an ordering compares only with a literal 0
    }

    /*
     *  To and from std::chrono's types (StdCompat's - std::chrono's, or HinnantDate's where the standard library lacks the time zone
     *  database), both ways: TimeOfDay - durations and hh_mm_ss; ZoneNeutralDateTime and DateTime - local_time; Timezone -
     *  time_zone; DateTime - zoned_time
     */
    GTEST_TEST (Foundation_Time, ChronoConversions_)
    {
        TraceContextBumper ctx{"ChronoConversions_"};
        using Common::StdCompat::local_time;
        using Common::StdCompat::time_zone;
        using Common::StdCompat::zoned_time;
        {
            const TimeOfDay t{12h + 34min + 56s + 789ms};
            EXPECT_TRUE (t.As<chrono::nanoseconds> () == 12h + 34min + 56s + 789ms);
            EXPECT_TRUE (t.As<chrono::seconds> () == 12h + 34min + 56s); // rounded down
            const chrono::hh_mm_ss<chrono::milliseconds> hms = t.As<chrono::hh_mm_ss<chrono::milliseconds>> ();
            EXPECT_TRUE (hms.hours () == 12h and hms.minutes () == 34min and hms.seconds () == 56s and hms.subseconds () == 789ms);
            EXPECT_EQ (TimeOfDay{hms}, t);
        }
        const Date oct5{Time::Year{2026}, October, 5d};
        {
            // a local_time - a clock reading - for a DateTime its date and time, its zone dropped
            const local_time<chrono::milliseconds> clockReading{chrono::sys_days{oct5.As<chrono::year_month_day> ()}.time_since_epoch () +
                                                                17h + 30min + 250ms};
            const ZoneNeutralDateTime              zoneNeutral{clockReading};
            EXPECT_EQ (zoneNeutral, (ZoneNeutralDateTime{oct5, TimeOfDay{17h + 30min + 250ms}}));
            EXPECT_TRUE (zoneNeutral.As<local_time<chrono::milliseconds>> () == clockReading);
            const DateTime edt{clockReading, Timezone{-4 * 60}};
            EXPECT_EQ (edt, (DateTime{oct5, TimeOfDay{17h + 30min + 250ms}, Timezone{-4 * 60}}));
            EXPECT_TRUE (edt.As<local_time<chrono::milliseconds>> () == clockReading);
        }
        auto newYork = Timezone::ParseQuietly ("America/New_York"sv);
        if (not newYork) {
            GTEST_SKIP () << "no time zone database";
        }
        {
            const time_zone* nyZone = newYork->As<const time_zone*> ();
            EXPECT_EQ (nyZone, Common::StdCompat::TZDB::locate_zone ("America/New_York"));
            EXPECT_EQ (Timezone{nyZone}, *newYork);
            EXPECT_EQ (Timezone::kUTC.As<const time_zone*> (), Common::StdCompat::TZDB::locate_zone ("UTC"));
            EXPECT_THROW (Timezone{-5 * 60}.As<const time_zone*> (), domain_error);            // a fixed offset is no zone of the database
            EXPECT_EQ (newYork->As<optional<const time_zone*>> ().value_or (nullptr), nyZone); // the quiet form: nullopt, not a throw
            EXPECT_FALSE (Timezone{-5 * 60}.As<optional<const time_zone*>> ().has_value ());
        }
        {
            // the moment, in its zone - in the hour daylight saving time's end repeats too, the pass it is (here 01:30 EST)
            const DateTime later = DateTime{Date{2026y, November, 1d}, TimeOfDay{6, 30, 0}, Timezone::kUTC}.AsTimezone (*newYork);
            const zoned_time<chrono::seconds> zt = later.As<zoned_time<chrono::seconds>> ();
            EXPECT_EQ (zt.get_time_zone (), Common::StdCompat::TZDB::locate_zone ("America/New_York"));
            EXPECT_TRUE (zt.get_sys_time () == chrono::sys_days{2026y / November / 1d} + 6h + 30min);
            EXPECT_EQ (DateTime{zt}, later);
            EXPECT_EQ (DateTime{zt}.Format (DateTime::kISO8601Format), "2026-11-01T01:30:00-05:00"sv);
            EXPECT_THROW ((DateTime{oct5, TimeOfDay{12, 0, 0}, Timezone{-5 * 60}}.As<zoned_time<chrono::seconds>> ()), domain_error);
        }
    }

    /*
     *  kLocalTime is resolved when a DateTime is made - to the machine's zone then, by name where the time zone database has it
     *  (on POSIX, TZ's) - so a DateTime keeps its moment, and a sorted container its order, after the machine's zone changes
     */
    GTEST_TEST (Foundation_Time, DateTime_LocalTimeResolvedWhenMade_)
    {
        TraceContextBumper ctx{"DateTime_LocalTimeResolvedWhenMade_"};
        const Date         day{2026y, July, 15d};
        const TimeOfDay    noon{12, 0, 0};
        EXPECT_NE ((DateTime{day, noon, Timezone::kLocalTime}.GetTimezone ()), Timezone::kLocalTime);
        EXPECT_NE (DateTime::NowUTC ().AsLocalTime ().GetTimezone (), Timezone::kLocalTime);
#if qStroika_Platform_POSIX
        if (not Timezone::ParseQuietly ("America/New_York"sv)) {
            GTEST_SKIP () << "no time zone database";
        }
        optional<DateTime>                       newYorkNoon;
        Containers::SortedMapping<DateTime, int> byMoment;
        {
            ScopedTZ_ setTZ{"America/New_York"};
            newYorkNoon = DateTime{day, noon, Timezone::kLocalTime}; // 16:00 UTC, in July
            EXPECT_EQ (newYorkNoon->GetTimezone ().GetName (), "America/New_York"sv);
            byMoment.Add (*newYorkNoon, 1);
            byMoment.Add (DateTime{day, TimeOfDay{17, 0, 0}, Timezone::kUTC}, 2);
        }
        {
            // were it still read in the machine's zone, New York's noon would now be 06:30 UTC - before both the others
            ScopedTZ_ setTZ{"Asia/Kolkata"};
            EXPECT_EQ (newYorkNoon->AsUTC ().GetTimeOfDay (), (TimeOfDay{16, 0, 0}));
            byMoment.Add (DateTime{day, TimeOfDay{16, 30, 0}, Timezone::kUTC}, 3);
            vector<int> order;
            for (const auto& kv : byMoment) {
                order.push_back (kv.fValue);
            }
            EXPECT_EQ (order, (vector<int>{1, 3, 2}));
            EXPECT_EQ (byMoment.Lookup (*newYorkNoon), optional<int>{1});
        }
        {
            // a TZ that names no zone in the database (a POSIX rule string): the offset local time has for that date and time
            ScopedTZ_ setTZ{"IST-5:30"};
            DateTime  d{day, noon, Timezone::kLocalTime};
            EXPECT_EQ (d.GetTimezone (), Timezone{5 * 60 + 30});
        }
#endif
    }

    /*
     *  ZoneNeutralDateTime: a date and time of day in no time zone, ordered by them - a DateTime made of one reads it in the
     *  zone given, by default local time
     */
    GTEST_TEST (Foundation_Time, ZoneNeutralDateTime_)
    {
        TraceContextBumper        ctx{"ZoneNeutralDateTime_"};
        const Date                day{2026y, December, 24d};
        const ZoneNeutralDateTime opens{day, TimeOfDay{9, 0, 0}};
        EXPECT_LT (opens, (ZoneNeutralDateTime{day, TimeOfDay{10, 0, 0}}));
        EXPECT_EQ (opens, (ZoneNeutralDateTime{DateTime{day, TimeOfDay{9, 0, 0}, Timezone{-5 * 60}}}));
        EXPECT_EQ ((DateTime{opens, Timezone{-5 * 60}}.AsUTC ().GetTimeOfDay ()), (TimeOfDay{14, 0, 0}));
        const DateTime local{opens}; // local time: resolved now
        EXPECT_NE (local.GetTimezone (), Timezone::kLocalTime);
        EXPECT_EQ (local.GetTimeOfDay (), (TimeOfDay{9, 0, 0}));
        EXPECT_EQ (ZoneNeutralDateTime{local}, opens);
#if qStroika_Platform_POSIX
        {
            ScopedTZ_ setTZ{"IST-5:30"};
            EXPECT_EQ ((DateTime{opens}.AsUTC ().GetTimeOfDay ()), (TimeOfDay{3, 30, 0}));
        }
#endif
        // its own text: ISO 8601 with no offset - a time zone the text names dropped - and RFC 1123 with no zone
        EXPECT_EQ (opens.Format (DateTime::kISO8601Format), "2026-12-24T09:00:00"sv);
        EXPECT_EQ (opens.Format (DateTime::kRFC1123Format), "Thu, 24 Dec 2026 09:00:00"sv);
        EXPECT_EQ (ZoneNeutralDateTime::Parse ("2026-12-24T09:00:00"sv, DateTime::kISO8601Format), opens);
        EXPECT_EQ (ZoneNeutralDateTime::Parse ("2026-12-24T09:00:00-05:00"sv, DateTime::kISO8601Format), opens);
        EXPECT_EQ (ZoneNeutralDateTime::Parse ("2026-12-24 09:00:00"sv, locale::classic (), "%Y-%m-%d %H:%M:%S"sv), opens);
    }

    /*
     *  Date::Now (), TimeOfDay::Now () and ZoneNeutralDateTime::Now (): what a clock shows now - the local clock, or, given a
     *  time zone, a clock in that zone. Each is checked against DateTime::Now () read just before and just after it, where
     *  neither midnight nor a clock change came between.
     */
    GTEST_TEST (Foundation_Time, Now_)
    {
        TraceContextBumper ctx{"Now_"};
        for (const optional<Timezone>& tz : initializer_list<optional<Timezone>>{nullopt, Timezone::kUTC, Timezone{-5 * 60}}) {
            auto readClock = [&] () { return ZoneNeutralDateTime{tz ? DateTime::Now ().AsTimezone (*tz) : DateTime::Now ()}; };
            const ZoneNeutralDateTime before = readClock ();
            const Date                date   = tz ? Date::Now (*tz) : Date::Now ();
            const TimeOfDay           time   = tz ? TimeOfDay::Now (*tz) : TimeOfDay::Now ();
            const ZoneNeutralDateTime both   = tz ? ZoneNeutralDateTime::Now (*tz) : ZoneNeutralDateTime::Now ();
            const ZoneNeutralDateTime after  = readClock ();
            if (before.GetDate () == after.GetDate () and before <= after) {
                EXPECT_EQ (date, before.GetDate ());
                EXPECT_TRUE (before.GetTimeOfDay () <= time and time <= after.GetTimeOfDay ());
                EXPECT_TRUE (before <= both and both <= after);
            }
        }
    }

    /*
     *  OptionallyZonedDateTime: what text that may name a time zone, or not, says - a DateTime where it names one, a
     *  ZoneNeutralDateTime where not; DateTime::Parse reads text naming none in local time
     */
    GTEST_TEST (Foundation_Time, OptionallyZonedDateTime_)
    {
        TraceContextBumper ctx{"OptionallyZonedDateTime_"};
        const Date         day{2026y, December, 24d};
        const TimeOfDay    nine{9, 0, 0};
        const Timezone     eastern{-5 * 60};
        // with an offset: the moment
        const OptionallyZonedDateTime withOffset = OptionallyZonedDateTime::Parse ("2026-12-24T09:00:00-05:00"sv, DateTime::kISO8601Format);
        ASSERT_TRUE (withOffset.GetDateTime ().has_value ());
        EXPECT_EQ (*withOffset.GetDateTime (), (DateTime{day, nine, eastern}));
        EXPECT_EQ (withOffset.ReadIn (Timezone::kUTC), (DateTime{day, nine, eastern})); // a known time zone is kept
        EXPECT_EQ (withOffset.GetClockReading (), (ZoneNeutralDateTime{day, nine}));
        // with none: a clock reading, read in whatever time zone its caller says - DateTime::Parse reads it in local time
        const OptionallyZonedDateTime noOffset = OptionallyZonedDateTime::Parse ("2026-12-24T09:00:00"sv, DateTime::kISO8601Format);
        EXPECT_FALSE (noOffset.GetDateTime ().has_value ());
        EXPECT_EQ (noOffset.GetClockReading (), (ZoneNeutralDateTime{day, nine}));
        EXPECT_EQ (noOffset.ReadIn (eastern), (DateTime{day, nine, eastern}));
        EXPECT_EQ (DateTime::Parse ("2026-12-24T09:00:00"sv, DateTime::kISO8601Format), noOffset.ReadIn (Timezone::kLocalTime));
        EXPECT_NE (withOffset, noOffset); // a moment is no clock reading, though they read the same
        // written as read: with its offset, or with none
        EXPECT_EQ (withOffset.Format (DateTime::kISO8601Format), "2026-12-24T09:00:00-05:00"sv);
        EXPECT_EQ (noOffset.Format (DateTime::kISO8601Format), "2026-12-24T09:00:00"sv);
        // a locale's formats name no time zone; an HTTP date is in GMT
        EXPECT_FALSE ((OptionallyZonedDateTime::Parse ("2026-12-24 09:00:00"sv, locale::classic (), "%Y-%m-%d %H:%M:%S"sv).GetDateTime ().has_value ()));
        const OptionallyZonedDateTime httpDate = OptionallyZonedDateTime::Parse ("Thu, 24 Dec 2026 14:00:00 GMT"sv, DateTime::kHTTPDateFormat);
        ASSERT_TRUE (httpDate.GetDateTime ().has_value ());
        EXPECT_EQ (httpDate.GetDateTime ()->GetTimezone (), Timezone::kUTC);
        EXPECT_EQ (*httpDate.GetDateTime (), (DateTime{day, nine, eastern}));
        EXPECT_THROW (OptionallyZonedDateTime::Parse ("not a date"sv, DateTime::kISO8601Format), DateTime::FormatException);
        EXPECT_FALSE (OptionallyZonedDateTime::ParseQuietly ("not a date"sv, DateTime::kISO8601Format).has_value ());
    }

    /*
     *  Date::As<time_point> is the date's local midnight - in summer too, when daylight saving time is in effect
     */
    GTEST_TEST (Foundation_Time, Date_AsTimePoint_)
    {
        TraceContextBumper ctx{"Date_AsTimePoint_"};
        auto               check = [] (const char* zoneName) {
            for (Date d : {Date{2026y, January, 15d}, Date{2026y, July, 15d}}) {
                time_t viaDate = chrono::system_clock::to_time_t (d.As<chrono::system_clock::time_point> ());
                EXPECT_EQ (viaDate, (DateTime{d, TimeOfDay{0}, Timezone::kLocalTime}.As<time_t> ()))
                    << d.ToString ().AsNarrowSDKString () << " in " << zoneName;
            }
        };
#if qStroika_Platform_POSIX
        for (const char* tz : {"America/New_York", "Australia/Sydney"}) {
            ScopedTZ_ setTZ{tz};
            check (tz);
        }
        check ("the machine's own time zone");
#elif qStroika_Platform_Windows
        // Date::As<time_point> takes local time from the C library (@see Timezone's @todo), which follows TZ where it is set
        DISABLE_COMPILER_MSC_WARNING_START (4996)
        const bool tzSet = std::getenv ("TZ") != nullptr;
        DISABLE_COMPILER_MSC_WARNING_END (4996)
        if (not tzSet) {
            check ("the machine's own time zone");
        }
#endif
    }
}

namespace {
    GTEST_TEST (Foundation_Time, DateTime_eCurrentLocale_WithZerosStripped)
    {
        TraceContextBumper ctx{"DateTime_eCurrentLocale_WithZerosStripped"};
        {
            DateTime d{static_cast<time_t> (1735412914)};
            EXPECT_EQ (d.Format (DateTime::eCurrentLocale_WithZerosStripped), d.Format ());
            EXPECT_EQ (d.Format (DateTime::eCurrentLocale_WithZerosStripped), "Sat Dec 28 19:08:34 2024");
        }
        {
            DateTime d{static_cast<time_t> (1733684914)};
            EXPECT_EQ (d.Format (DateTime::eCurrentLocale_WithZerosStripped), d.Format ());
            EXPECT_EQ (d.Format (DateTime::eCurrentLocale_WithZerosStripped), "Sun Dec 8 19:08:34 2024");
        }
        {
            DateTime d{Date{January / 4 / 2017y}, TimeOfDay{3, 3, 0}, Timezone::kUTC};
            EXPECT_EQ (d.Format (locale{}).NormalizeSpace (), "Wed Jan 4 03:03:00 2017"); // locale{} on windows adds extra space...
            EXPECT_EQ (d.Format (DateTime::eCurrentLocale_WithZerosStripped), d.Format ());
            EXPECT_EQ (d.Format (DateTime::eCurrentLocale_WithZerosStripped), "Wed Jan 4 3:03 2017");
        }
        {
            DateTime d{Date (Year{1903}, April, 5d), nullopt, Timezone::kUTC};
            EXPECT_EQ (d.Format (DateTime::eCurrentLocale_WithZerosStripped), "4/5/03");
        }
    }
}

namespace {
    GTEST_TEST (Foundation_Time, DateTimeStructTM_)
    {
        TraceContextBumper ctx{"DateTimeStructTM_"};
        {
            struct tm x{};
            x.tm_hour    = 3;
            x.tm_min     = 30;
            x.tm_year    = 80;
            x.tm_mon     = 3;
            x.tm_mday    = 15;
            DateTime  d  = DateTime{x, Timezone::kUTC};
            struct tm x2 = d.As<struct tm> ();
            EXPECT_EQ (x.tm_hour, x2.tm_hour);
            EXPECT_EQ (x.tm_min, x2.tm_min);
            EXPECT_EQ (x.tm_sec, x2.tm_sec);
            EXPECT_EQ (x.tm_year, x2.tm_year);
            EXPECT_EQ (x.tm_mday, x2.tm_mday);
        }
    }
}

namespace {
    GTEST_TEST (Foundation_Time, ParseConsumedCharacters_)
    {
        TraceContextBumper ctx{"ParseConsumedCharacters_"};
        // the count of characters consumed is how far the parse got - whether or not that is the whole string
        const Date     kDate{Year{2026}, Time::September, DayOfMonth{26}};
        const DateTime kDateTime{kDate, TimeOfDay{10, 11, 12}, Timezone::kLocalTime}; // as Parse reads text naming no time zone
        for (const String& rep : initializer_list<String>{"2026-09-26 and more"sv, "2026-09-26"sv}) {
            size_t consumed = 99;
            EXPECT_EQ (Date::Parse (rep, locale::classic (), String{Date::kISO8601Format}, &consumed), kDate);
            EXPECT_EQ (consumed, 10u) << rep;
        }
        for (const String& rep : initializer_list<String>{"2026-09-26 10:11:12 and more"sv, "2026-09-26 10:11:12"sv}) {
            size_t consumed = 99;
            EXPECT_EQ (Execution::ThrowIfFailed (DateTime::ParseQuietly (rep, locale::classic (), "%Y-%m-%d %H:%M:%S"sv, &consumed)), kDateTime);
            EXPECT_EQ (consumed, 19u) << rep;
        }
    }
}

namespace {
    template <typename A, typename B>
    concept IMultipliable_ = requires (A a, B b) { a * b; };

    GTEST_TEST (Foundation_Time, Duration_)
    {
        TraceContextBumper ctx{"Duration_"};
        {
            EXPECT_EQ (Duration{0}.As<time_t> (), 0);
            EXPECT_EQ (Duration{0}.As<String> (), "PT0S");
            EXPECT_EQ (Duration{0}.Format (), "0 seconds");
        }
        {
            EXPECT_EQ (Duration{3}.As<time_t> (), 3);
            EXPECT_EQ (Duration{3}.As<String> (), "PT3S");
            EXPECT_EQ (Duration{3}.Format (), "3 seconds");
        }
        const int kSecondsPerDay = TimeOfDay::kSecondsPerDay;
        {
            const Duration k30Days = Duration{"P30D"};
            EXPECT_EQ (k30Days.As<time_t> (), 30 * kSecondsPerDay);
        }
        {
            const Duration k6Months = Duration{"P6M"};
            EXPECT_EQ (k6Months.As<time_t> (), 6 * 30 * kSecondsPerDay);
        }
        {
            const Duration kP1Y = Duration{"P1Y"};
            EXPECT_EQ (kP1Y.As<time_t> (), 365 * kSecondsPerDay);
        }
        {
            const Duration kP2Y = Duration{"P2Y"};
            EXPECT_EQ (kP2Y.As<time_t> (), 2 * 365 * kSecondsPerDay);
            EXPECT_EQ (Duration{2 * 365 * kSecondsPerDay}.As<String> (), "P2Y");
        }
        {
            const Duration kHalfMinute = Duration{"PT0.5M"};
            EXPECT_EQ (kHalfMinute.As<time_t> (), 30);
        }
        {
            const Duration kD = Duration{"PT0.1S"};
            EXPECT_EQ (kD.As<time_t> (), 0);
            EXPECT_EQ (kD.As<double> (), 0.1);
        }
        {
            const Duration kHalfMinute = Duration{"PT0.5M"};
            EXPECT_EQ (kHalfMinute.Format (), "30 seconds");
        }
        {
            const Duration k3MS = Duration{"PT0.003S"};
            EXPECT_EQ (k3MS.Format (), "3 ms");
        }
        {
            const Duration kD = Duration{"PT1.003S"};
            EXPECT_EQ (kD.Format (), "1.003 seconds");
        }
        {
            const Duration kD = Duration{"PT0.000045S"};
            //EXPECT_TRUE (kD.Format () == L"45 µs");   // SAD - but L"45 µs" 'works' but doesn't provide the RIGHT string portably
            EXPECT_EQ (kD.Format (), L"45 \u00b5s");
        }
        {
            // todo use constexpr
            const Duration kD = Duration{}; // zero
            EXPECT_EQ (kD, Duration{0});
            EXPECT_EQ (kD.As<String> (), "PT0S");
            EXPECT_EQ (kD.As<double> (), 0);
            EXPECT_EQ (kD.Format (), "0 seconds");
        }
        {
            // todo use constexpr
            const Duration kD = Duration{1.6e-6};
            EXPECT_EQ (kD.Format (), L"1.6 \u00b5s");
        }
        {
            // todo use constexpr
            const Duration kD{33us};
            EXPECT_EQ (kD.Format (), L"33 \u00b5s");
        }
        {
            const Duration kD = Duration{"PT0.000045S"};
            EXPECT_TRUE (kD.Format () == L"45 \u00b5s");
            EXPECT_TRUE ((-kD).Format () == L"-45 \u00b5s");
            EXPECT_TRUE ((-kD).As<String> () == "-PT0.000045S");
        }
        EXPECT_TRUE (Duration{"PT30S"}.As<time_t> () == 30);
        EXPECT_TRUE (Duration{"PT30S"}.As<time_t> () == 30);
        EXPECT_TRUE (Duration{60}.As<String> () == "PT1M");
        EXPECT_EQ (Duration{"-PT1H1S"}.As<time_t> (), -3601);
        EXPECT_EQ (-Duration{"-PT1H1S"}.As<time_t> (), 3601);
        {
            // What Parse reads: the number of seconds, or nullopt for a FormatException
            struct Case {
                const char*      fText;
                optional<double> fSeconds;
            };
            const double kDay     = kSecondsPerDay;
            const double kInf     = numeric_limits<double>::infinity ();
            const Case   kCases[] = {
                // ISO 8601
                {"PT0S", 0},
                {"P1Y2M3DT4H5M6.5S", 365 * kDay + 60 * kDay + 3 * kDay + 4 * 3600 + 5 * 60 + 6.5},
                {"-PT1H1S", -3601},
                {"P2W", 14 * kDay},
                {"P0,5D", kDay / 2},
                // not read: what Stroika before v3.0d26 also read (ParseOptions)
                {" PT1S ", nullopt},
                {"\t PT1S\r\n", nullopt},
                {"P30S", nullopt},
                {"PT1D", nullopt},
                {"PT1S1M", nullopt},
                {"PT1S1S", nullopt},
                {"P1W1D", nullopt},
                {"P0.5DT1H", nullopt},
                {"PT.5S", nullopt},
                {"PT5.S", nullopt},
                {"PT1e3S", nullopt},
                {"- P 1D T 1S", nullopt},
                // not read: malformed
                {"", nullopt},
                {" ", nullopt},
                {"P", nullopt},
                {"P1DT", nullopt},
                {"PT1HT1S", nullopt},
                {"P5X", nullopt},
                {"PT1", nullopt},
                {"PT1.2.3S", nullopt},
                {"PT-1S", nullopt}, // ISO 8601-2's negative element (ParseOptions)
                // not ISO 8601: infinity, as Number::Parse reads a floating point one (ParseOptions::fAcceptInfinity)
                {"inf", kInf},
                {"-inf", -kInf},
                {"Infinity", kInf},
                {"INF", kInf},
                {"+inf", nullopt},
                {"infinite", nullopt},
                {"inf ", nullopt},
                {"PinfY", nullopt},
            };
            auto seconds = [] (const auto& parsed) { return parsed ? optional<double>{parsed->template As<double> ()} : nullopt; };
            for (const Case& c : kCases) {
                EXPECT_EQ (seconds (Duration::ParseQuietly (String{c.fText})), c.fSeconds) << c.fText;
            }
            // the constructor (and so "..."_duration) reads as Parse does, throwing the FormatException - which says what is wrong
            EXPECT_EQ ((Duration{"PT30S", {}}.As<time_t> ()), 30);
            EXPECT_THROW ((void)Duration{"P30S"}, Duration::FormatException);
            EXPECT_TRUE (String::FromNarrowSDKString (Duration::ParseQuietly ("P30S"sv).error ().what ()).Contains ("S before the T"sv));
            // Parse is ThrowIfFailed (ParseQuietly)
            EXPECT_EQ (Duration::Parse ("PT30S"sv).As<time_t> (), 30);
            EXPECT_THROW ((void)Duration::Parse ("P30S"sv), Duration::FormatException);
            EXPECT_THROW ((void)Duration{string{"PT1\xc3\xa9S"}}, Duration::FormatException); // a std::string is not checked for ASCII first
            EXPECT_FALSE (Duration::ParseQuietly ("inf"sv, Duration::ParseOptions{.fAcceptInfinity = false}));
            // an infinite Duration is written as a floating point one is, and read back
            EXPECT_EQ (Duration{kInfinity}.As<String> (), "inf");
            EXPECT_EQ (Duration{-kInfinity}.As<String> (), "-inf");
            EXPECT_EQ (Duration{Duration{-kInfinity}.As<String> ()}, Duration{-kInfinity});
            EXPECT_THROW ((void)Duration{kInfinity}.As<String> (Duration::AsStringOptions{.fWriteInfinity = false}), range_error);
            // and in words
            EXPECT_EQ (Duration{kInfinity}.Format (), "infinity");
            EXPECT_EQ (Duration{-kInfinity}.Format (), "-infinity");
            {
                Duration::FormatOptions options;
                options.fLabels.fInfinity = "forever";
                EXPECT_EQ (Duration{kInfinity}.Format (options), "forever");
            }
            EXPECT_EQ (Duration{kInfinity}.FormatAge (), "infinity from now");
            EXPECT_EQ (Duration{-kInfinity}.FormatAge (), "infinity ago");
            // negating keeps every digit, and the text
            EXPECT_EQ ((-Duration{1.23456789}).As<double> (), -1.23456789);
            EXPECT_EQ ((-Duration{"P1DT2H"}).As<String> (), "-P1DT2H");
            EXPECT_EQ ((-Duration{"-P1DT2H"}).As<String> (), "P1DT2H");
        }

        {
            static const size_t K = Debug::IsRunningUnderValgrind () ? 100 : 1;
            for (time_t i = -45; i < 60 * 3 * 60 + 99; i += K) {
                EXPECT_EQ (Duration{Duration{i}.As<String> ()}.As<time_t> (), i);
            }
        }
        {
            static const size_t K = Debug::IsRunningUnderValgrind () ? 2630 : 263;
            for (time_t i = 60 * 60 * 24 * 365 - 40; i < 3 * 60 * 60 * 24 * 365; i += K) {
                EXPECT_EQ (Duration{Duration{i}.As<String> ()}.As<time_t> (), i);
            }
        }
        EXPECT_TRUE (Duration::min () < Duration::max ());
        EXPECT_TRUE (Duration::min () != Duration::max ());
        EXPECT_TRUE (Duration::min () < Duration{"PT30S"} and Duration{"PT30S"} < Duration::max ());
        {
            EXPECT_EQ (Duration::max ().AsSaturated<chrono::seconds> (), chrono::seconds::max ());
            EXPECT_EQ (Duration::min ().AsSaturated<chrono::seconds> (), chrono::seconds::min ());
            EXPECT_EQ (Duration{1e30}.AsSaturated<int> (), numeric_limits<int>::max ());
            EXPECT_EQ (Duration{-1e30}.AsSaturated<int> (), numeric_limits<int>::min ());
            EXPECT_EQ (Duration{30}.AsSaturated<int> (), 30);
            // a floating point T saturates only past its lowest and greatest values: zero and negative values come back as they are
            EXPECT_EQ (Duration{0}.AsSaturated<double> (), 0.0);
            EXPECT_EQ (Duration{-5}.AsSaturated<double> (), -5.0);
            EXPECT_EQ (Duration{-5}.AsSaturated<float> (), -5.0f);
            EXPECT_EQ (Duration{1e300}.AsSaturated<float> (), numeric_limits<float>::max ());
            EXPECT_EQ (Duration{-1e300}.AsSaturated<float> (), numeric_limits<float>::lowest ());
        }
        {
            // a Duration plus or minus another, or a chrono::duration either way round, is a Duration; a Duration times a Duration
            // (seconds squared) does not compile
            const Duration                 d{3};
            constexpr chrono::seconds      s{2};
            constexpr chrono::milliseconds ms{500};
            static_assert (same_as<decltype (d + d), Duration>);
            static_assert (same_as<decltype (d - d), Duration>);
            static_assert (same_as<decltype (d + s), Duration>);
            static_assert (same_as<decltype (s + d), Duration>);
            static_assert (same_as<decltype (d - s), Duration>);
            static_assert (same_as<decltype (s - d), Duration>);
            static_assert (same_as<decltype (d - ms), Duration>);
            static_assert (not IMultipliable_<Duration, Duration>);
            EXPECT_EQ (d - Duration{1}, Duration{2});
            EXPECT_EQ (d + s, Duration{5});
            EXPECT_EQ (s - d, Duration{-1});
            EXPECT_EQ (d - ms, Duration{2.5});
            EXPECT_EQ ((Duration{"PT3S"} - Duration{"PT1S"}).As<String> (), "PT2S");
        }
        {
            Duration d = Duration{"PT0.1S"};
            EXPECT_EQ (d, "PT0.1S"_duration);
            d += chrono::milliseconds{30};
            EXPECT_TRUE (Math::NearlyEquals (d.As<DurationSeconds::rep> (), static_cast<DurationSeconds::rep> (.130)));
        }
        {
            // a Duration times or divided by a number, of any arithmetic type, either way round, is a Duration; divided by a
            // Duration, a number
            const Duration d{3};
            static_assert (same_as<decltype (2.0L * d), Duration> and same_as<decltype (2.0 * d), Duration> and
                           same_as<decltype (2.0f * d), Duration> and same_as<decltype (2 * d), Duration>);
            static_assert (same_as<decltype (d * 2.0), Duration> and same_as<decltype (d * 2), Duration> and same_as<decltype (d / 2.0), Duration> and
                           same_as<decltype (d / 2), Duration> and same_as<decltype (d / d), Duration::rep>);
            EXPECT_EQ (2.0L * d, Duration{6});
            EXPECT_EQ (2.0 * d, Duration{6});
            EXPECT_EQ (2 * d, Duration{6});
            EXPECT_EQ (d * 2.5f, Duration{7.5});
            EXPECT_EQ (d / 2, Duration{1.5});
            EXPECT_EQ ((Duration{"PT3S"} * 0.5).As<String> (), "PT1.5S");
            EXPECT_EQ (Duration{6} / d, 2.0);
        }
        {
            // changed in place, a Duration read from text writes its new value, not that text
            Duration d1{"PT3S"};
            d1 *= 2;
            EXPECT_EQ (d1.As<String> (), "PT6S");
            Duration d2{"PT3S"};
            d2 /= 2;
            EXPECT_EQ (d2.As<String> (), "PT1.5S");
            Duration d3{"PT3S"};
            ++d3;
            EXPECT_EQ (d3.As<String> (), "PT4S");
            Duration d4{"PT3S"};
            Duration d4Before = d4++;
            EXPECT_EQ (d4Before.As<String> (), "PT3S");
            EXPECT_EQ (d4.As<String> (), "PT4S");
            Duration d5{"PT3S"};
            --d5;
            EXPECT_EQ (d5.As<String> (), "PT2S");
            Duration d6{"PT3S"};
            d6--;
            EXPECT_EQ (d6.As<String> (), "PT2S");
        }
        {
            EXPECT_EQ (Duration{"PT1.4S"}.FormatAge (), "now");
            EXPECT_EQ (Duration{"-PT9M"}.FormatAge (), "now");
            EXPECT_EQ (Duration{"-PT20M"}.FormatAge (), "20 minutes ago");
            EXPECT_EQ (Duration{"PT20M"}.FormatAge (), "20 minutes from now");
            EXPECT_EQ (Duration{"PT4H"}.FormatAge (), "4 hours from now");
            EXPECT_EQ (Duration{"PT4.4H"}.FormatAge (), "4 hours from now");
            EXPECT_EQ (Duration{"P2Y"}.FormatAge (), "2 years from now");
            EXPECT_EQ (Duration{"P2.4Y"}.FormatAge (), "2 years from now");
            EXPECT_EQ (Duration{"P2.6Y"}.FormatAge (), "3 years from now");
            EXPECT_EQ (Duration{"-P1M"}.FormatAge (), "1 month ago");
            EXPECT_EQ (Duration{"-P2M"}.FormatAge (), "2 months ago");
            EXPECT_EQ (Duration{"-P1Y"}.FormatAge (), "1 year ago");
            EXPECT_EQ (Duration{"-P2Y"}.FormatAge (), "2 years ago");
        }
        {
            // options other than the defaults
            Duration::FormatOptions options;
            options.fLabels.fSeconds = "secs";
            EXPECT_EQ (Duration{3}.Format (options), "3 secs");
            EXPECT_EQ (Duration{"-PT9M"}.FormatAge (Duration::AgeFormatOptions{.fNowThreshold = 60}), "9 minutes ago");
            options.fLabels.fMinutes = "mins";
            EXPECT_EQ (Duration{"PT20M"}.FormatAge (Duration::AgeFormatOptions{.fLabels = {.fFromNow = "hence"}}, options),
                       "20 mins hence");
        }
        {
            // Support precision of duration reps
            using Characters::Number::Precision;
            auto withDigits = [] (const Duration& d, unsigned int n) {
                return d.As<String> (Duration::AsStringOptions{.fSecondsPrecision = Precision::MaxSignificantDigits (n)});
            };
            {
                const Duration d1 = Duration{"PT1.4S"};
                EXPECT_EQ (d1.As<String> (), "PT1.4S");
                EXPECT_EQ (withDigits (d1, 1), "PT1S");
            }
            {
                const Duration d1 = Duration{numbers::pi};
                EXPECT_EQ (withDigits (d1, 1), "PT3S");
                EXPECT_EQ (withDigits (d1, 3), "PT3.14S");
                EXPECT_EQ (withDigits (d1, 6), "PT3.14159S");
                EXPECT_EQ (withDigits (d1, 7), "PT3.141593S");
                EXPECT_EQ (withDigits (d1, 8), "PT3.1415927S");
                EXPECT_EQ (d1.As<String> (Duration::AsStringOptions{.fSecondsPrecision = Precision::ShortestRoundTrip ()}),
                           "PT3.141592653589793S");
                EXPECT_EQ (d1.As<String> (Duration::AsStringOptions{.fSecondsPrecision = Precision::FixedFraction (3)}), "PT3.142S");
                EXPECT_EQ (Characters::ToString (d1, Precision::MaxSignificantDigits (3)), "PT3.14S");
            }
            {
                const Duration d1 = Duration{0.000001};
                EXPECT_EQ (withDigits (d1, 1), "PT0.000001S");
                EXPECT_EQ (withDigits (d1, 3), "PT0.000001S");
            }
            {
                // a per thread default - nesting, and ending with its scope
                const Duration d1 = Duration{numbers::pi};
                EXPECT_EQ (d1.As<String> (), "PT3.14159S");
                {
                    Duration::AsStringOptions::ScopedThreadDefault exact{{.fSecondsPrecision = Precision::ShortestRoundTrip ()}};
                    EXPECT_EQ (d1.As<String> (), "PT3.141592653589793S");
                    EXPECT_EQ (Duration{d1.As<String> ()}, d1);
                    {
                        Duration::AsStringOptions::ScopedThreadDefault two{{.fSecondsPrecision = Precision::MaxSignificantDigits (2)}};
                        EXPECT_EQ (d1.As<String> (), "PT3.1S");
                    }
                    EXPECT_EQ (d1.As<String> (), "PT3.141592653589793S");
                    // another thread has its own
                    String onAnotherThread;
                    thread{[&] () { onAnotherThread = d1.As<String> (); }}.join ();
                    EXPECT_EQ (onAnotherThread, "PT3.14159S");
                }
                EXPECT_EQ (d1.As<String> (), "PT3.14159S");
            }
        }
    }
}

namespace {
    GTEST_TEST (Foundation_Time, DateTimeWithDuration_)
    {
        TraceContextBumper ctx{"DateTimeWithDuration_"};
        {
            DateTime d = DateTime{Date{1995y, June, 4d}, TimeOfDay::Parse ("3:00"), Timezone::kUTC};
            EXPECT_EQ (d.As<time_t> (), 802234800); // source - http://www.onlineconversion.com/unix_time.htm
            const Duration k30Days = Duration{"P30D"};
            DateTime       d2      = d + k30Days;
            EXPECT_EQ (d2.GetDate ().GetYear (), 1995y);
            EXPECT_EQ (d2.GetDate ().GetMonth (), July);
            EXPECT_EQ (d2.GetDate ().GetDayOfMonth (), 4d);
            EXPECT_EQ (d2.GetTimeOfDay (), d.GetTimeOfDay ());
        }
        {
            // in UTC a Duration moves the clock by just that: 100 years of whole days keep the time of day
            DateTime n1 = DateTime{Date{2015y, June, 9d}, TimeOfDay{19, 18, 42}, Timezone::kUTC};
            DateTime n2 = n1 - Duration{"P100Y"};
            EXPECT_EQ (n2.GetDate ().GetYear (), Year{(int)n1.GetDate ().GetYear () - 100});
#if 0
            // @todo - Improve - increment by 100 years not as exact as one might like @todo --LGP 2015-06-09
            EXPECT_TRUE (n2.GetDate ().GetMonth () == n1.GetDate ().GetMonth ());
            EXPECT_TRUE (n2.GetDate ().GetDayOfMonth () == n1.GetDate ().GetDayOfMonth ());
#endif
            EXPECT_EQ (n2.GetTimeOfDay (), n1.GetTimeOfDay ());
            // in local time it is elapsed time - so where the zone's offset then differs (New York had no daylight saving time
            // in 1915), so does the clock: exactly 100 years elapse
            DateTime l1 = DateTime{Date{2015y, June, 9d}, TimeOfDay{19, 18, 42}, Timezone::kLocalTime};
            EXPECT_EQ (l1.Difference (l1 - Duration{"P100Y"}), Duration{"P100Y"});
        }
    }
}

namespace {
    GTEST_TEST (Foundation_Time, TZOffsetAndDaylightSavingsTime_)
    {
        TraceContextBumper ctx{"TZOffsetAndDaylightSavingsTime_"};
        /*
         * I cannot think if any good way to test this stuff - since it depends on the current timezone and I cannot
         * see any good portable way to change that (setenv (TZ) does't work on visual studio.net 2010).
         *
         * This test wont always work, but at least for now seems to work on the systems i test on.
         *
         *  @see https://github.com/SophistSolutions/Stroika/issues/770 (STK-634)
         */
        {
            DateTime n = DateTime{Date{Year{2011}, December, 30d}, TimeOfDay::Parse ("1 pm", locale::classic ()), Timezone::kLocalTime};
            [[maybe_unused]] optional<bool> isDst = n.IsDaylightSavingsTime ();
            DateTime                        n2    = n.AddDays (180);
            // This verify was wrong. Consider a system on GMT! Besides that - its still not reliable because DST doesnt end 180 days exactly apart.
            //EXPECT_TRUE (IsDaylightSavingsTime (n) != IsDaylightSavingsTime (n2));
            if (n.IsDaylightSavingsTime () != n2.IsDaylightSavingsTime ()) {
            }
        }
        {
            DateTime                        n     = DateTime::Now ();
            [[maybe_unused]] optional<bool> isDst = n.IsDaylightSavingsTime ();
            DateTime                        n2    = n.AddDays (60);
            if (n.IsDaylightSavingsTime () == n2.IsDaylightSavingsTime ()) {
            }
        }
    }
}

namespace {
    GTEST_TEST (Foundation_Time, LocalTimezoneOffsetText_)
    {
        TraceContextBumper ctx{"LocalTimezoneOffsetText_"};
        const Date         d{2020y, January, 15d};
        const TimeOfDay    t{12, 0, 0};
        // Timezone::kLocalTime's offset as text is the local offset, in whatever zone this machine is in: read back, the same moment
        const DateTime local{d, t, Timezone::kLocalTime};
        EXPECT_EQ (DateTime::Parse (local.Format (DateTime::kRFC1123Format), DateTime::kRFC1123Format).AsUTC (), local.AsUTC ());
#if qStroika_Platform_POSIX
        // and where local time is surely not UTC: India's, +05:30 (no daylight saving time), set with TZ - which only POSIX examines
        ScopedTZ_ setTZ{"IST-5:30"};
        EXPECT_EQ (Timezone::kLocalTime.GetBiasInMinutesFromUTC (d, t), 5 * 60 + 30);
        EXPECT_EQ (Timezone::kLocalTime.AsHHMM (d, t, true), "+05:30");
        EXPECT_EQ (Timezone::kLocalTime.AsHHMM (d, t, false), "+0530");
        EXPECT_EQ ((DateTime{d, t, Timezone::kLocalTime}.Format (DateTime::kRFC1123Format)), "Wed, 15 Jan 2020 12:00:00 +0530");
#endif
    }
}

namespace {
    GTEST_TEST (Foundation_Time, std_duration_)
    {
        TraceContextBumper ctx{"std_duration_"};
        const Duration     k30Seconds = Duration{30.0};
        EXPECT_EQ (k30Seconds.As<time_t> (), 30);
        EXPECT_EQ (k30Seconds.As<String> (), "PT30S");
        EXPECT_EQ (k30Seconds.As<chrono::duration<double>> (), chrono::duration<double>{30.0});
        EXPECT_EQ (Duration{chrono::duration<double> (4)}.As<time_t> (), 4);
        EXPECT_TRUE (Math::NearlyEquals (Duration{chrono::milliseconds{50}}.As<Time::DurationSeconds::rep> (), 0.050));
        EXPECT_TRUE (Math::NearlyEquals (Duration{chrono::microseconds{50}}.As<Time::DurationSeconds::rep> (), 0.000050));
        EXPECT_TRUE (Math::NearlyEquals (Duration{chrono::nanoseconds{50}}.As<Time::DurationSeconds::rep> (), 0.000000050));
        EXPECT_TRUE (Math::NearlyEquals (Duration{chrono::nanoseconds{1}}.As<Time::DurationSeconds::rep> (), 0.000000001));
        EXPECT_EQ (Duration{5.0}.As<chrono::milliseconds> (), chrono::milliseconds{5000});
        EXPECT_EQ (Duration{-5.0}.As<chrono::milliseconds> (), chrono::milliseconds{-5000});
        EXPECT_EQ (Duration{1.0}.As<chrono::nanoseconds> (), chrono::nanoseconds{1000 * 1000 * 1000});
        EXPECT_EQ (Duration{1}, Duration{chrono::seconds{1}});
    }
}

namespace {
    GTEST_TEST (Foundation_Time, DurationRange_)
    {
        TraceContextBumper ctx{"DurationRange_"};
        using Traversal::Range;
        Range<Duration> d1;
        Range<Duration> d2 = Range<Duration>::FullRange (Traversal::eFullyClosed);
        EXPECT_TRUE (d1.empty ());
        EXPECT_TRUE (not d2.empty ());
        EXPECT_EQ (d2.GetLowerBound (), Duration::min ());
        EXPECT_EQ (d2.GetUpperBound (), Duration::max ());
    }
}

namespace {
    GTEST_TEST (Foundation_Time, DateRange_)
    {
        TraceContextBumper ctx{"DateRange_"};
        using Traversal::DiscreteRange;
        {
            DiscreteRange<Date> d1;
            DiscreteRange<Date> d2 = DiscreteRange<Date>::FullRange ();
            EXPECT_TRUE (d1.empty ());
            EXPECT_TRUE (not d2.empty ());
            EXPECT_EQ (d2.GetLowerBound (), Date::kMin);
            EXPECT_EQ (d2.GetUpperBound (), Date::kMax);
        }
        {
            static_assert (Year{1903} == 1903y);
            DiscreteRange<Date> dr{Date{1903y, April, 5d}, Date{1903y, April, 6d}};
            unsigned int        i = 0;
            for (Date d : dr) {
                ++i;
                EXPECT_EQ (d.GetYear (), 1903y);
                EXPECT_EQ (d.GetMonth (), April);
                if (i == 1) {
                    EXPECT_EQ (d.GetDayOfMonth (), 5d);
                }
                else {
                    EXPECT_EQ (d.GetDayOfMonth (), 6d);
                }
            }
            EXPECT_EQ (i, 2u);
        }
        {
            DiscreteRange<Date> dr{Date{1903y, April, 5d}, Date{1903y, April, 6d}};
            unsigned int        i = 0;
            for (Date d : dr.Elements ()) {
                ++i;
                EXPECT_EQ (d.GetYear (), 1903y);
                EXPECT_EQ (d.GetMonth (), April);
                if (i == 1) {
                    EXPECT_EQ (d.GetDayOfMonth (), 5d);
                }
                else {
                    EXPECT_EQ (d.GetDayOfMonth (), 6d);
                }
            }
            EXPECT_EQ (i, 2u);
        }
        {
            DiscreteRange<Date> dr{DateTime::Now ().GetDate () - 1, DateTime::Now ().GetDate () + 1};
            EXPECT_TRUE (dr.Contains (dr.GetMidpoint ()));
        }
    }
}

namespace {
    GTEST_TEST (Foundation_Time, DateTimeRange_)
    {
        TraceContextBumper ctx{"DateTimeRange_"};
        using Traversal::Range;
        {
            Range<DateTime> d1;
            Range<DateTime> d2 = Range<DateTime>::FullRange (Traversal::eFullyClosed);
            EXPECT_TRUE (d1.empty ());
            EXPECT_TRUE (not d2.empty ());
            EXPECT_EQ (d2.GetLowerBound (), DateTime::kMin);
            EXPECT_EQ (d2.GetUpperBound (), DateTime::kMax);
        }
        {
            Range<DateTime> d1{DateTime{Date{2000y, April, DayOfMonth{20}}, nullopt, Timezone::kUTC},
                               DateTime{Date{2000y, April, DayOfMonth{22}}, nullopt, Timezone::kUTC}, Traversal::eFullyClosed};
            EXPECT_EQ (d1.GetDistanceSpanned () / 2, Duration{"P1D"});
            // SEE https://github.com/SophistSolutions/Stroika/issues/651 (STK-514) for accuracy of compare (sb .1 or less)
            EXPECT_TRUE (Math::NearlyEquals (d1.GetMidpoint (), DateTime{Date{2000y, April, DayOfMonth{21}}, nullopt, Timezone::kUTC},
                                             DurationSeconds{2}));
        }

        {
            DateTime        d{Date{January / 4 / 2017y}, TimeOfDay{3, 3, 0}, Timezone::kUTC};
            Range<DateTime> d1{d, nullopt, Traversal::eFullyClosed};

            DbgTrace ("d1={}"_f, d1);
            auto t = Characters::ToString (d1);
            DbgTrace ("t={}"_f, t);
            auto t1 = Characters::ToString (d1);
            // EXPECT_EQ (d.Format (DateTime::eCurrentLocale_WithZerosStripped), d.Format ());
            // EXPECT_EQ (d.Format (DateTime::eCurrentLocale_WithZerosStripped), "Wed Jan 4 3:03:00 2017");

            ////String aa= d.Format ();
            // DbgTrace ("aa={}"_f,aa);
        }

        //        Sun Jun 04, 2017
    }
}

namespace {
    GTEST_TEST (Foundation_Time, timepoint_)
    {
        TraceContextBumper ctx{"timepoint_"};
        // @see https://github.com/SophistSolutions/Stroika/issues/755 (STK-619) - EXPECT_TRUE (Time::DurationSeconds2time_point (Time::GetTickCount () + Time::kInfinity) == time_point<chrono::steady_clock>::max ());
        EXPECT_TRUE (Time::GetTickCount () + Time::kInfinity > chrono::steady_clock::now () + chrono::seconds (10000));
    }
}

namespace {
#if qCompilerAndStdLib_template_template_argument_as_different_template_paramters_Buggy or qCompilerAndStdLib_template_template_auto_deduced_Buggy
    template <typename X>
    using RANGE_TEMPLATE_BWA = Traversal::Range<X>;
#endif
    GTEST_TEST (Foundation_Time, ClockCast)
    {
        TraceContextBumper ctx{"ClockCast"};
        {
            [[maybe_unused]] TimePointSeconds tickCount = Time::GetTickCount (); // tick count not zero-based (zero at app start)
            [[maybe_unused]] DisplayedRealtimeClock::time_point secondsSinceAppStart = Time::clock_cast<DisplayedRealtimeClock> (tickCount);
        }
        {
            using Traversal::Range;
            TimePointSeconds start = Time::GetTickCount ();
            Execution::Sleep (20ms);
            TimePointSeconds now = Time::GetTickCount ();
#if qCompilerAndStdLib_template_template_argument_as_different_template_paramters_Buggy or qCompilerAndStdLib_template_template_auto_deduced_Buggy
            [[maybe_unused]] Range<DisplayedRealtimeClock::time_point> taken =
                Time::clock_cast<DisplayedRealtimeClock, RANGE_TEMPLATE_BWA> (Range{start, now, Traversal::eClosedOpen});
#else
            [[maybe_unused]] Range<DisplayedRealtimeClock::time_point> taken =
                Time::clock_cast<DisplayedRealtimeClock> (Range{start, now, Traversal::eClosedOpen});
#endif
        }
        {
            // a Range keeps its openness: a closed one-moment Range stays one
            using Traversal::Range;
            TimePointSeconds t = Time::GetTickCount ();
#if qCompilerAndStdLib_template_template_argument_as_different_template_paramters_Buggy or qCompilerAndStdLib_template_template_auto_deduced_Buggy
            Range<DisplayedRealtimeClock::time_point> moment =
                Time::clock_cast<DisplayedRealtimeClock, RANGE_TEMPLATE_BWA> (Range{t, t, Traversal::eFullyClosed});
#else
            Range<DisplayedRealtimeClock::time_point> moment = Time::clock_cast<DisplayedRealtimeClock> (Range{t, t, Traversal::eFullyClosed});
#endif
            EXPECT_TRUE (moment.GetOpenness () == Traversal::eFullyClosed);
        }
        {
            // to the same clock: exact, every time - not an estimate off by nanoseconds either way
            const chrono::system_clock::time_point tp{chrono::seconds{1768435200}};
            for (int i = 0; i < 1000; ++i) {
                ASSERT_EQ (Time::clock_cast<chrono::system_clock> (tp), tp);
            }
        }
    }

    /*
     *  What DateTime.h says kISO8601Format, kRFC1123Format and kHTTPDateFormat write, and read: each of its examples
     */
    GTEST_TEST (Foundation_Time, DateTime_LocaleIndependentFormats_)
    {
        TraceContextBumper ctx{"DateTime_LocaleIndependentFormats_"};
        {
            const Date     oct5{Time::Year{2026}, October, 5d};
            const DateTime edt{oct5, TimeOfDay{17, 30, 0}, Timezone{-4 * 60}};
            EXPECT_EQ ((DateTime{oct5, TimeOfDay{21, 30, 0}, Timezone::kUTC}.Format (DateTime::kISO8601Format)), "2026-10-05T21:30:00Z"sv);
            EXPECT_EQ (edt.Format (DateTime::kISO8601Format), "2026-10-05T17:30:00-04:00"sv);
            EXPECT_EQ ((DateTime{oct5, nullopt, Timezone::kUTC}.Format (DateTime::kISO8601Format)), "2026-10-05"sv); // a date alone: no offset
            for (string_view s : {"2026-10-05T17:30:00-04:00"sv, "2026-10-05t17:30:00-04:00"sv, "2026-10-05 17:30:00-04:00"sv,
                                  "2026-10-05T17:30:00-0400"sv, "2026-10-05T17:30:00-04"sv}) {
                EXPECT_EQ (DateTime::Parse (String{s}, DateTime::kISO8601Format), edt) << s;
            }
            // with a fraction of a second, written in as few groups of 3 digits as hold it
            const DateTime edtAndAQuarter = edt.Add (Duration{0.25});
            EXPECT_EQ (edtAndAQuarter.Format (DateTime::kISO8601Format), "2026-10-05T17:30:00.250-04:00"sv);
            for (string_view s : {"2026-10-05T17:30:00.25-04:00"sv, "2026-10-05T17:30:00,25-04:00"sv, "2026-10-05T17:30:00.250000-04:00"sv}) {
                EXPECT_EQ (DateTime::Parse (String{s}, DateTime::kISO8601Format), edtAndAQuarter) << s;
            }
        }
        {
            EXPECT_EQ ((DateTime{Date{Time::Year{1994}, November, 6d}, TimeOfDay{8, 49, 37}, Timezone::kUTC}.Format (DateTime::kRFC1123Format)),
                       "Sun, 06 Nov 1994 08:49:37 GMT"sv);
            const DateTime pst{Date{Time::Year{2018}, November, 6d}, TimeOfDay{6, 25, 51}, Timezone{-8 * 60}};
            EXPECT_EQ (pst.Format (DateTime::kRFC1123Format), "Tue, 06 Nov 2018 06:25:51 -0800"sv);
            for (string_view s : {"Tue, 06 Nov 2018 06:25:51 -0800"sv, "06 Nov 2018 06:25:51 -0800"sv, "Tue, 6 Nov 2018 06:25:51 PST"sv,
                                  "Tue,  6 Nov 2018  06:25:51 -0800"sv, "Tue, 6 Nov 2018 06:25:51 -0800 (PST)"sv}) {
                EXPECT_EQ (DateTime::Parse (String{s}, DateTime::kRFC1123Format), pst) << s;
            }
            // but not HTTP's two obsolete forms - kHTTPDateFormat reads those
            EXPECT_FALSE (DateTime::ParseQuietly ("Sunday, 06-Nov-94 08:49:37 GMT"sv, DateTime::kRFC1123Format));
            EXPECT_FALSE (DateTime::ParseQuietly ("Sun Nov  6 08:49:37 1994"sv, DateTime::kRFC1123Format));
        }
        // a 2-digit year reads as the most recent year with those last digits not more than 50 years ahead - so (until 2044) 94 is 1994
        auto readAsTwoDigitYear = [] (const DateTime& d, int yy) {
            int y        = static_cast<int> (d.GetDate ().GetYear ());
            int thisYear = static_cast<int> (DateTime::NowUTC ().GetDate ().GetYear ());
            return y % 100 == yy and thisYear - 50 < y and y <= thisYear + 50;
        };
        {
            DateTime d = DateTime::Parse ("Sun, 06 Nov 94 08:49:37 GMT"sv, DateTime::kRFC1123Format);
            EXPECT_TRUE (readAsTwoDigitYear (d, 94)) << Characters::ToString (d);
        }
        {
            const DateTime sun1994{Date{Time::Year{1994}, November, 6d}, TimeOfDay{8, 49, 37}, Timezone::kUTC};
            EXPECT_EQ (sun1994.Format (DateTime::kHTTPDateFormat), "Sun, 06 Nov 1994 08:49:37 GMT"sv);
            // in GMT, whatever its time zone
            const DateTime pst{Date{Time::Year{2018}, November, 6d}, TimeOfDay{6, 25, 51}, Timezone{-8 * 60}};
            EXPECT_EQ (pst.Format (DateTime::kHTTPDateFormat), "Tue, 06 Nov 2018 14:25:51 GMT"sv);
            EXPECT_EQ (DateTime::Parse (pst.Format (DateTime::kHTTPDateFormat), DateTime::kHTTPDateFormat), pst);
            // reads IMF-fixdate - and leniently, all kRFC1123Format reads - and HTTP's two obsolete forms
            EXPECT_EQ (DateTime::Parse ("Sun, 06 Nov 1994 08:49:37 GMT"sv, DateTime::kHTTPDateFormat), sun1994);
            EXPECT_EQ (DateTime::Parse ("Tue, 6 Nov 2018 06:25:51 -0800 (PST)"sv, DateTime::kHTTPDateFormat), pst);
            EXPECT_EQ (DateTime::Parse ("Sun Nov  6 08:49:37 1994"sv, DateTime::kHTTPDateFormat), sun1994);
            DateTime rfc850 = DateTime::Parse ("Sunday, 06-Nov-94 08:49:37 GMT"sv, DateTime::kHTTPDateFormat);
            EXPECT_TRUE (readAsTwoDigitYear (rfc850, 94)) << Characters::ToString (rfc850);
            EXPECT_EQ (rfc850, (DateTime{Date{rfc850.GetDate ().GetYear (), November, 6d}, TimeOfDay{8, 49, 37}, Timezone::kUTC}));
            EXPECT_FALSE (DateTime::ParseQuietly ("Sunday, 06-Nov-94 08:49:37 EST"sv, DateTime::kHTTPDateFormat)); // RFC 850's is only GMT
        }
    }
    GTEST_TEST (Foundation_Time, DateTime_ParseQuietlyOutOfRange_)
    {
        TraceContextBumper ctx{"DateTime_ParseQuietlyOutOfRange_"};
        // text naming a date, time of day or offset out of range is not a DateTime: ParseQuietly says so, neither throwing nor
        // asserting, and Parse throws DateTime's FormatException
        auto notADateTime = [] (string_view s, DateTime::LocaleIndependentFormat format) {
            bool threw = false;
            try {
                EXPECT_FALSE (DateTime::ParseQuietly (String{s}, format)) << s;
            }
            catch (...) {
                threw = true;
            }
            EXPECT_FALSE (threw) << s;
            EXPECT_THROW (DateTime::Parse (String{s}, format), DateTime::FormatException) << s;
        };
        for (string_view s : {"2026-12-06T25:00:00Z"sv, "2026-12-06T10:60:00Z"sv, "2026-12-06T10:00:00+25:00"sv, "2026-12-06T10:00:00+2500"sv}) {
            notADateTime (s, DateTime::kISO8601Format);
        }
        for (string_view s : {"Sun, 06 Nov 1994 25:49:37 GMT"sv, "Wed, 31 Nov 1994 08:49:37 GMT"sv, "Sun, 06 Nov 1994 08:49:37 XYZ"sv}) {
            notADateTime (s, DateTime::kRFC1123Format);
        }
        for (string_view s : {"Sunday, 06-Nov-94 25:49:37 GMT"sv, "Sun Nov 31 08:49:37 1994"sv}) {
            notADateTime (s, DateTime::kHTTPDateFormat);
        }
        // last, as these asserted in a Debug build: a month, day or year no calendar has
        for (string_view s : {"2026-13-06T10:00:00Z"sv, "2026-02-30T10:00:00Z"sv, "9999-01-01T10:00:00Z"sv}) {
            notADateTime (s, DateTime::kISO8601Format);
        }
        for (string_view s : {"Sun, 06 Foo 1994 08:49:37 GMT"sv, "Sun, 45 Nov 1994 08:49:37 GMT"sv}) {
            notADateTime (s, DateTime::kRFC1123Format);
        }
    }
    GTEST_TEST (Foundation_Time, LeapSecond_)
    {
        TraceContextBumper ctx{"LeapSecond_"};
        // a second of 60 - a leap second, as 2016-12-31T23:59:60Z was - is read as 59, by every reader
        const DateTime kLastSecond = DateTime::Parse ("2016-12-31T23:59:59Z"sv, DateTime::kISO8601Format);
        EXPECT_EQ ((TimeOfDay{12, 30, 60, DataExchange::ValidationStrategy::eThrow}), (TimeOfDay{12, 30, 59}));
        EXPECT_EQ (TimeOfDay::Parse ("23:59:60"sv, TimeOfDay::kISO8601Format), (TimeOfDay{23, 59, 59}));
        EXPECT_THROW ((TimeOfDay{12, 30, 61, DataExchange::ValidationStrategy::eThrow}), TimeOfDay::FormatException);
        EXPECT_EQ ((TimeOfDay{23, 59, 60, DataExchange::ValidationStrategy::eThrow}), (TimeOfDay{23, 59, 59}));
        EXPECT_EQ (TimeOfDay::MakeQuietly (23, 59, 60).value (), (TimeOfDay{23, 59, 59}));
        EXPECT_EQ (DateTime::Parse ("2016-12-31T23:59:60Z"sv, DateTime::kISO8601Format), kLastSecond);
        EXPECT_EQ (DateTime::Parse ("Sat, 31 Dec 2016 23:59:60 GMT"sv, DateTime::kRFC1123Format), kLastSecond);
        ::tm leapSecond{};
        leapSecond.tm_year = 2016 - 1900;
        leapSecond.tm_mon  = 11;
        leapSecond.tm_mday = 31;
        leapSecond.tm_hour = 23;
        leapSecond.tm_min  = 59;
        leapSecond.tm_sec  = 60;
        EXPECT_EQ ((DateTime{leapSecond, Timezone::kUTC}), kLastSecond);
        // last, as these asserted in a Debug build: the locale's %S reads 60, and the unchecked constructor
        EXPECT_EQ (TimeOfDay::Parse ("12:30:60"sv, locale::classic (), "%H:%M:%S"sv), (TimeOfDay{12, 30, 59}));
        EXPECT_EQ ((TimeOfDay{23, 59, 60, 500'000'000}), (TimeOfDay{23, 59, 59, 500'000'000}));
    }
}
#endif

namespace {
    // given kTimeAtExitChild_, main runs as TimeAtExit_'s child: it reads and writes the time (so the time zone database, and
    // what writing it uses), then exits - and sTimeAtExit_, made before main, does so again as it is destroyed, after statics
    // made since
    constexpr string_view kTimeAtExitChild_ = "--Stroika-Tests-Time-At-Exit-Child"sv;
    // the time written in each form - Format ()'s, the locale's with zeros stripped, is how a trace's first line writes it
    void WriteTheTimeEachWay_ ()
    {
        for (const DateTime& t : {DateTime::Now (), DateTime::NowUTC ()}) {
            (void)t.Format ();
            (void)t.Format (DateTime::kISO8601Format);
            (void)t.Format (DateTime::kRFC1123Format);
            (void)t.GetDate ().Format ();
            (void)Characters::ToString (t.GetTimezone ());
        }
    }
    struct TimeAtExit_ {
        bool fChild{false};
        ~TimeAtExit_ ()
        {
            if (fChild) {
                try {
                    WriteTheTimeEachWay_ ();
                    // far from now, so that nothing looked up in main, and cached, answers it
                    (void)DateTime{Date{2001y / January / 1d}, TimeOfDay{12, 0, 0}, Timezone::kLocalTime}.Format (DateTime::kISO8601Format);
                }
                catch (...) {
                    std::_Exit (EXIT_FAILURE); // a destructor must not throw: the parent, TimeAtExit_, sees this child fail
                }
            }
        }
    } sTimeAtExit_;
}

#if qStroika_HasComponent_googletest
namespace {
    GTEST_TEST (Foundation_Time, TimeAtExit_)
    {
        TraceContextBumper ctx{"TimeAtExit_"};
        // code run by static destructors reads and writes the time too - a trace begun at exit, a Logger's - though the time zone
        // database, and what writing the time uses, are static objects themselves, perhaps destroyed already: so this program,
        // run again as kTimeAtExitChild_'s child, must exit cleanly
        Execution::ProcessRunner pr{Execution::CommandLine{Containers::Sequence<String>{String{Execution::GetEXEPath ()}, String{kTimeAtExitChild_}}}};
        EXPECT_NO_THROW (pr.Run ());
    }
}
#endif

#if qCompilerAndStdLib_arm_isConstantEvaluatedInCtor_UnusedValueWarning_Buggy
DISABLE_COMPILER_GCC_WARNING_END ("GCC diagnostic ignored \"-Wunused-value\"");
#endif

int main (int argc, const char* argv[])
{
    if (argc == 2 and argv[1] == kTimeAtExitChild_) {
#if qStroika_Platform_POSIX
        ::setenv ("TZ", "America/New_York", 1); // local time in a named zone, whatever the machine's
#endif
        WriteTheTimeEachWay_ ();
        sTimeAtExit_.fChild = true;
        return 0;
    }
    Stroika::Frameworks::Test::Setup (argc, argv);
#if qStroika_HasComponent_googletest
    return RUN_ALL_TESTS ();
#else
    cerr << "[  SKIPPED ] every test - Stroika regression tests require building with google test feature" << endl;
#endif
}
