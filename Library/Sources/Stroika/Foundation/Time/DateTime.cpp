/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#include "Stroika/Foundation/StroikaPreComp.h"

#include <algorithm>
#include <ctime>
#include <sstream>

#include "Stroika/Foundation/Characters/Format.h"
#include "Stroika/Foundation/Characters/RegularExpression.h"
#include "Stroika/Foundation/Characters/ToString.h"
#include "Stroika/Foundation/Debug/Assertions.h"
#include "Stroika/Foundation/Execution/Exceptions.h"
#include "Stroika/Foundation/Execution/Throw.h"
#include "Stroika/Foundation/Time/Duration.h"
#include "Stroika/Foundation/Time/ZoneNeutralDateTime.h"

#include "DateTime.h"

using namespace Stroika::Foundation;
using namespace Stroika::Foundation::Characters;
using namespace Stroika::Foundation::Common;
using namespace Stroika::Foundation::Execution;
using namespace Stroika::Foundation::Memory;
using namespace Stroika::Foundation::Time;

// Comment this in to turn on aggressive noisy DbgTrace in this module
//#define   USE_NOISY_TRACE_IN_THIS_MODULE_       1

namespace {
    constexpr int kSecondsPerMinute_ = 60;
    constexpr int kSecondsPerHour_   = 60 * kSecondsPerMinute_;
    constexpr int kSecondsPerDay_    = 24 * kSecondsPerHour_;
}

namespace {
    constexpr int kTM_Year_RelativeToYear_{1900}; // see https://man7.org/linux/man-pages/man3/ctime.3.html
}

namespace {
    constexpr bool kRequireImbueToUseFacet_ =
        false; // example uses it, and code inside windows tmget seems to reference it, but no logic for this, and no clear docs (and works same either way apparently)
}

/*
 *  Subtle implementation note:
 *    http://www.cplusplus.com/reference/ctime/tm/
 *
 *          tm.year is years  since 1900 (kTM_Year_RelativeToYear_)
 */

#if qStroika_Platform_Windows
namespace {
    // its time of day, to the millisecond - and nanoseconds past that, where a FILETIME's 100ns units give them
    TimeOfDay mkTimeOfDay_ (const ::SYSTEMTIME& sysTime, uint32_t subMillisecondNanoseconds = 0)
    {
        ::WORD hour   = max (sysTime.wHour, static_cast<WORD> (0));
        hour          = min (hour, static_cast<WORD> (23));
        ::WORD minute = max (sysTime.wMinute, static_cast<WORD> (0));
        minute        = min (minute, static_cast<WORD> (59));
        ::WORD secs   = max (sysTime.wSecond, static_cast<WORD> (0));
        secs          = min (secs, static_cast<WORD> (59));
        ::WORD millis = min (sysTime.wMilliseconds, static_cast<WORD> (999));
        return TimeOfDay{hour, minute, secs, millis * 1'000'000u + subMillisecondNanoseconds, DataExchange::ValidationStrategy::eThrow};
    }
    Date mkDate_ (const SYSTEMTIME& sysTime)
    {
        return Date{Year (sysTime.wYear), MonthOfYear (sysTime.wMonth), DayOfMonth (sysTime.wDay), DataExchange::ValidationStrategy::eThrow};
    }
}
#endif

namespace {
#if qStroika_Platform_Windows
    ::SYSTEMTIME toSysTime_ (TimeOfDay tod)
    {
        ::SYSTEMTIME t{};
        unsigned int seconds = tod.GetAsSecondsCount ();
        unsigned int minutes = seconds / 60;
        unsigned int hours   = minutes / 60;

        hours   = min (hours, 23U);
        t.wHour = static_cast<WORD> (hours);

        minutes -= hours * 60;
        minutes   = min (minutes, 59U);
        t.wMinute = static_cast<WORD> (minutes);

        seconds -= (60 * 60 * hours + 60 * minutes);
        seconds         = min (seconds, 59U);
        t.wSecond       = static_cast<WORD> (seconds);
        t.wMilliseconds = static_cast<WORD> (tod.GetNanoseconds () / 1'000'000);
        return t;
    }
#endif
}

namespace {
    inline constexpr uint32_t GetSecondCount_ (const optional<TimeOfDay>& tod)
    {
        return tod.has_value () ? tod->GetAsSecondsCount () : 0;
    }
}

namespace {
#if qStroika_Platform_Windows
    ::SYSTEMTIME toSYSTEM_ (const Date& date)
    {
        ::SYSTEMTIME st{};
        st.wMonth = static_cast<::WORD> (static_cast<unsigned int> (date.As<year_month_day> ().month ()));
        st.wDay   = static_cast<::WORD> (static_cast<unsigned int> (date.As<year_month_day> ().day ()));
        st.wYear  = static_cast<::WORD> (static_cast<int> (date.As<year_month_day> ().year ()));
        return st;
    }
#endif
}

namespace {
    // @todo add error checking - so returns -1 outside UNIX EPOCH TIME
    time_t mkgmtime_ (const tm* ptm)
    {
        // On GLIBC systems, could use _mkgmtime64  - https://github.com/leelwh/clib/blob/master/c/mktime64.c
        // Based on https://stackoverflow.com/questions/12353011/how-to-convert-a-utc-date-time-to-a-time-t-in-c
        constexpr int kDaysOfMonth_[12] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};

        time_t secs = 0;
        int    year = ptm->tm_year + kTM_Year_RelativeToYear_;
        for (int y = 1970; y < year; ++y) {
            secs += (chrono::year{y}.is_leap () ? 366 : 365) * kSecondsPerDay_;
        }
        // tm_mon is month from 0..11
        for (int m = 0; m < ptm->tm_mon; ++m) {
            secs += kDaysOfMonth_[m] * kSecondsPerDay_;
            if (m == 1 && chrono::year{year}.is_leap ())
                secs += kSecondsPerDay_;
        }
        secs += (ptm->tm_mday - 1) * kSecondsPerDay_;
        secs += ptm->tm_hour * kSecondsPerHour_;
        secs += ptm->tm_min * kSecondsPerMinute_;
        secs += ptm->tm_sec;
#if qCompilerAndStdLib_Supported_mkgmtime64
        Assert (_mkgmtime64 (const_cast<tm*> (ptm)) == secs);
#endif
        return secs;
    }

    // a time_t's UTC date and time, and nanoseconds past that second - by calendar arithmetic, not gmtime_r, which (glibc's)
    // takes the time zone lock all threads share, though UTC has no time zone to read
    DateTime UTCFromUnixTime_ (time_t unixEpochTime, uint32_t nanoseconds = 0)
    {
        Require (nanoseconds < 1'000'000'000);
        const chrono::sys_seconds t{chrono::seconds{unixEpochTime}};
        const chrono::sys_days    day = chrono::floor<chrono::days> (t);
        return DateTime{Date{chrono::year_month_day{day}, DataExchange::ValidationStrategy::eThrow},
                        TimeOfDay{chrono::seconds{t - day} + chrono::nanoseconds{nanoseconds}}, Timezone::kUTC};
    }

    // a count of a second's units - a timespec's tv_nsec, a timeval's tv_usec - in nanoseconds; checked, as it comes from
    // outside the program
    uint32_t SubsecondNanoseconds_ (long long count, long long unitsPerSecond)
    {
        if (count < 0 or count >= unitsPerSecond) [[unlikely]] {
            Execution::Throw (TimeOfDay::FormatException::kThe);
        }
        return static_cast<uint32_t> (count * (1'000'000'000 / unitsPerSecond));
    }
}

/*
 ********************************************************************************
 ********************** DateTime::FormatException *******************************
 ********************************************************************************
 */

DateTime::FormatException::FormatException ()
    : Execution::Exception<runtime_error>{"Invalid DateTime Format"sv}
{
}

/*
 ********************************************************************************
 *********************************** DateTime ***********************************
 ********************************************************************************
 */

DateTime::DateTime (const ZoneNeutralDateTime& clockReading, const Timezone& tz)
    : DateTime{clockReading.GetDate (), clockReading.GetTimeOfDay (), tz}
{
}

DateTime::DateTime (time_t unixEpochTime)
    : DateTime{UTCFromUnixTime_ (unixEpochTime)}
{
}

DateTime::DateTime (const ::tm& tmTime, const Timezone& tz)
    : fTimezone_{tz}
    , fDate_{Year{tmTime.tm_year + kTM_Year_RelativeToYear_, DataExchange::ValidationStrategy::eThrow},
             MonthOfYear{static_cast<unsigned> (tmTime.tm_mon + 1), DataExchange::ValidationStrategy::eThrow},
             DayOfMonth{static_cast<unsigned> (tmTime.tm_mday), DataExchange::ValidationStrategy::eThrow}, DataExchange::ValidationStrategy::eThrow}
    , fTimeOfDay_{TimeOfDay{static_cast<unsigned> (tmTime.tm_hour), static_cast<unsigned> (tmTime.tm_min),
                            static_cast<unsigned> (tmTime.tm_sec), DataExchange::ValidationStrategy::eThrow}}
{
    if (tz == Timezone::kLocalTime) {
        fTimezone_ = LocalTimezoneFor_ (fDate_, fTimeOfDay_);
    }
}

DateTime::DateTime (const ::timespec& tmTime)
    : DateTime{UTCFromUnixTime_ (tmTime.tv_sec, SubsecondNanoseconds_ (tmTime.tv_nsec, 1'000'000'000))}
{
}

#if qStroika_Platform_POSIX
DateTime::DateTime (const timeval& tmTime)
    : DateTime{UTCFromUnixTime_ (tmTime.tv_sec, SubsecondNanoseconds_ (tmTime.tv_usec, 1'000'000))}
{
}
#endif

#if qStroika_Platform_Windows
DateTime::DateTime (const ::SYSTEMTIME& sysTime, const Timezone& tz)
    : fTimezone_{tz}
    , fDate_{mkDate_ (sysTime)}
    , fTimeOfDay_{mkTimeOfDay_ (sysTime)}
{
    if (tz == Timezone::kLocalTime) {
        fTimezone_ = LocalTimezoneFor_ (fDate_, fTimeOfDay_);
    }
}

DateTime::DateTime (const ::FILETIME& fileTime, const Timezone& tz)
    : fTimezone_{tz}
    , fDate_{Date::kMinJulianRep} // avoid initialization warning
{
    ::SYSTEMTIME sysTime{};
    if (::FileTimeToSystemTime (&fileTime, &sysTime)) {
        // the SYSTEMTIME has milliseconds; the FILETIME's 100ns units past them, the rest of the fraction
        uint64_t ticks = (static_cast<uint64_t> (fileTime.dwHighDateTime) << 32) | fileTime.dwLowDateTime;
        fDate_         = mkDate_ (sysTime);
        fTimeOfDay_    = mkTimeOfDay_ (sysTime, static_cast<uint32_t> (ticks % 10'000 * 100));
    }
    if (tz == Timezone::kLocalTime) {
        fTimezone_ = LocalTimezoneFor_ (fDate_, fTimeOfDay_);
    }
}
#endif

DateTime DateTime::FromUnixTime_ (time_t seconds, uint32_t nanoseconds)
{
    return UTCFromUnixTime_ (seconds, nanoseconds);
}

Common::StdCompat::local_time<chrono::days> DateTime::GetLocalMidnight_ () const
{
    return Common::StdCompat::local_time<chrono::days>{chrono::sys_days{fDate_.As<chrono::year_month_day> ()}.time_since_epoch ()};
}

chrono::nanoseconds DateTime::GetSinceMidnight_ () const
{
    return fTimeOfDay_.has_value () ? fTimeOfDay_->As<chrono::nanoseconds> () : chrono::nanoseconds{0};
}

chrono::system_clock::time_point DateTime::AsSystemClockTimePoint_ () const
{
    // the whole seconds since the Epoch (time_t's), then the fraction - the same in any time zone: offsets are whole minutes
    return chrono::system_clock::from_time_t (As<time_t> ()) +
           chrono::duration_cast<chrono::system_clock::duration> (chrono::nanoseconds{GetNanoseconds_ ()});
}

Timezone DateTime::LocalTimezoneFor_ (const Date& date, const optional<TimeOfDay>& timeOfDay)
{
    if (optional<Timezone> named = Timezone::GetCurrentNamed_ ()) {
        return *named;
    }
    return Timezone{Timezone::kLocalTime.GetBiasInMinutesFromUTC (date, Memory::NullCoalesce (timeOfDay, TimeOfDay{0}))};
}

DateTime DateTime::Parse (const String& rep, LocaleIndependentFormat format)
{
    size_t nCharsConsumed;
    if (auto o = ParseQuietly (rep, format, &nCharsConsumed); o and nCharsConsumed == rep.size ()) {
        return *o;
    }
    Execution::Throw (FormatException::kThe);
}

DateTime DateTime::Parse (const String& rep, const locale& l, const String& formatPattern)
{
    if (rep.empty ()) [[unlikely]] {
        Execution::Throw (FormatException::kThe); // Since this API returns DateTime, not optional<>, no good value to return for empty argument (see ParseQuietly)
    }
    size_t nCharsConsumed;
    if (auto o = ParseQuietly_ (rep.As<wstring> (), use_facet<time_get<wchar_t>> (l), formatPattern, &nCharsConsumed);
        o and nCharsConsumed == rep.size ()) {
        return *o;
    }
    Execution::Throw (FormatException::kThe);
}

DateTime DateTime::Parse (const String& rep, const locale& l, const Traversal::Iterable<String>& formatPatterns)
{
    if (rep.empty ()) [[unlikely]] {
        Execution::Throw (FormatException::kThe);
    }
    wstring                  wRep  = rep.As<wstring> ();
    const time_get<wchar_t>& tmget = use_facet<time_get<wchar_t>> (l);
    for (const auto& formatPattern : formatPatterns) {
        size_t nCharsConsumed;
        if (auto o = ParseQuietly_ (wRep, tmget, formatPattern, &nCharsConsumed); o and nCharsConsumed == rep.size ()) {
            return *o;
        }
    }
    Execution::Throw (FormatException::kThe);
}

DateTime DateTime::Parse (const String& rep, const String& formatPattern)
{
    return Parse (rep, locale{}, formatPattern);
}

namespace {
    /*
     *  A date, time of day or offset from the numbers a parser read - or nullopt where they are out of range, so that text
     *  naming one is quietly not a DateTime: ParseQuietly neither throws nor asserts. The checks are those the checked
     *  (ValidationStrategy::eThrow) constructors make, done first; and for a date, Date's range (kMin to kMax).
     */
    optional<Date> MakeDateQuietly_ (int year, int month, int day)
    {
        // in int's range first: chrono's year, month and day keep only the low bits of a larger number
        if (month < 1 or 12 < month or day < 1 or 31 < day or year < static_cast<int> (Year::eFirstYear) or static_cast<int> (Year::eLastYear) < year) {
            return nullopt;
        }
        chrono::year_month_day ymd{chrono::year{year}, chrono::month{static_cast<unsigned int> (month)}, chrono::day{static_cast<unsigned int> (day)}};
        if (not ymd.ok () or ymd < Date::kMin.As<chrono::year_month_day> () or Date::kMax.As<chrono::year_month_day> () < ymd) {
            return nullopt;
        }
        return Date{ymd, DataExchange::ValidationStrategy::eThrow};
    }
    optional<TimeOfDay> MakeTimeOfDayQuietly_ (int hour, int minute, int second, uint32_t nanoseconds = 0)
    {
        // as TimeOfDay's checked constructor: a second may be 60 (a leap second), but not where that makes midnight
        if (hour < 0 or 24 <= hour or minute < 0 or 60 <= minute or second < 0 or 60 < second or 1'000'000'000 <= nanoseconds or
            static_cast<int> (TimeOfDay::kMaxSecondsPerDay) <= (hour * 60 + minute) * 60 + second) {
            return nullopt;
        }
        return TimeOfDay{static_cast<unsigned int> (hour), static_cast<unsigned int> (minute), static_cast<unsigned int> (second),
                         nanoseconds, DataExchange::ValidationStrategy::eThrow};
    }
    optional<Timezone> MakeOffsetQuietly_ (int64_t minutes)
    {
        using Bias = Timezone::BiasInMinutesFromUTCType;
        if (minutes < numeric_limits<Bias>::min () or numeric_limits<Bias>::max () < minutes or
            not Timezone::kBiasInMinutesFromUTCTypeValidRange.Contains (static_cast<Bias> (minutes))) {
            return nullopt;
        }
        return Timezone{static_cast<Bias> (minutes), DataExchange::ValidationStrategy::eThrow};
    }

    // the month a 3-letter English name names - as RFC 822 and HTTP write them - numbered from 1; or 0
    int MonthNamed_ (const wchar_t* name)
    {
        constexpr wchar_t kMonths_[12][4] = {L"Jan", L"Feb", L"Mar", L"Apr", L"May", L"Jun",
                                             L"Jul", L"Aug", L"Sep", L"Oct", L"Nov", L"Dec"};
        for (size_t i = 0; i < std::size (kMonths_); ++i) {
            if (::wcscmp (name, kMonths_[i]) == 0) {
                return static_cast<int> (i + 1);
            }
        }
        return 0;
    }

    // a 2-digit year (RFC 822's, RFC 850's): the most recent year with those last 2 digits not more than 50 years ahead - as RFC
    // 9110 section 5.6.7 says to read RFC 850's
    int FromTwoDigitYear_ (int yy)
    {
        int thisYear = static_cast<int> (DateTime::NowUTC ().GetDate ().GetYear ());
        int year     = thisYear - thisYear % 100 + yy;
        return year > thisYear + 50 ? year - 100 : year;
    }

    // HTTP's two obsolete date forms (RFC 9110 section 5.6.7), both in GMT:
    //      Sunday, 06-Nov-94 08:49:37 GMT      (RFC 850)
    //      Sun Nov  6 08:49:37 1994            (asctime)
    optional<DateTime> ParseObsoleteHTTPDate_ (const String& rep, size_t* consumedCharacters)
    {
        wstring w = rep.As<wstring> ();
        int     day{};
        int     year{};
        int     hour{};
        int     minute{};
        int     second{};
        int     nConsumed{};
        wchar_t monthStr[4]{};
        wchar_t word[11]{}; // RFC 850's zone, or asctime's day name
        size_t  comma = w.find (L',');
        DISABLE_COMPILER_MSC_WARNING_START (4996) // MSVC SILLY WARNING ABOUT USING swscanf_s
        bool isRFC850  = comma != wstring::npos and
                         ::swscanf (w.c_str () + comma + 1, L" %d-%3ls-%d %d:%d:%d %10ls%n", &day, monthStr, &year, &hour, &minute, &second,
                                    word, &nConsumed) == 7 and
                         ::wcscmp (word, L"GMT") == 0;
        bool isAsctime = not isRFC850 and ::swscanf (w.c_str (), L"%3ls %3ls %d %d:%d:%d %d%n", word, monthStr, &day, &hour, &minute,
                                                     &second, &year, &nConsumed) == 7;
        DISABLE_COMPILER_MSC_WARNING_END (4996)
        int month = MonthNamed_ (monthStr);
        if (not(isRFC850 or isAsctime) or month == 0) {
            return nullopt;
        }
        if (isRFC850) {
            nConsumed += static_cast<int> (comma + 1);
            if (year < 100) {
                year = FromTwoDigitYear_ (year);
            }
        }
        optional<Date>      d = MakeDateQuietly_ (year, month, day);
        optional<TimeOfDay> t = MakeTimeOfDayQuietly_ (hour, minute, second);
        if (not d or not t) {
            return nullopt;
        }
        if (consumedCharacters != nullptr) {
            *consumedCharacters = static_cast<size_t> (nConsumed);
        }
        return DateTime{*d, *t, Timezone::kUTC};
    }
}

auto DateTime::ParseQuietly (const String& rep, LocaleIndependentFormat format, size_t* consumedCharacters)
    -> Common::StdCompat::expected<DateTime, FormatException>
{
    auto parsed = ParseText_ (rep, format, consumedCharacters);
    if (not parsed) [[unlikely]] {
        return Common::StdCompat::unexpected<FormatException>{parsed.error ()};
    }
    // text naming no time zone is read in local time - but an HTTP date in GMT, the only zone HTTP's dates are in
    const Timezone ifNone = format == LocaleIndependentFormat::eHTTPDate ? Timezone::kUTC : Timezone::kLocalTime;
    return DateTime{parsed->fDate, parsed->fTimeOfDay, parsed->fTimezone.value_or (ifNone)};
}

auto DateTime::ParseText_ (const String& rep, LocaleIndependentFormat format, size_t* consumedCharacters)
    -> Common::StdCompat::expected<Parsed_, FormatException>
{
    if (rep.empty ()) [[unlikely]] {
        return Common::StdCompat::unexpected<FormatException>{FormatException::kThe};
    }
    switch (format) {
        case LocaleIndependentFormat::eISO8601: {
            // SEE BNF in https://datatracker.ietf.org/doc/html/rfc3339#section-5.6
            int numCharsConsumed{};
            // full-date part
            optional<Date> d;
            {
                int year{};
                int month{};
                int day{};
                DISABLE_COMPILER_MSC_WARNING_START (4996) // MSVC SILLY WARNING ABOUT USING swscanf_s
                int nItems = ::swscanf (rep.As<wstring> ().c_str (), L"%d-%d-%d%n", &year, &month, &day, &numCharsConsumed);
                DISABLE_COMPILER_MSC_WARNING_END (4996)
                if (nItems < 3 or numCharsConsumed < 8) [[unlikely]] {
                    return Common::StdCompat::unexpected<FormatException>{FormatException::kThe};
                }
                d = MakeDateQuietly_ (year, month, day);
                if (not d) [[unlikely]] {
                    return Common::StdCompat::unexpected<FormatException>{FormatException::kThe};
                }
            }
            Assert (d);
            optional<TimeOfDay> t;
            {
                String                       timePart = rep.SubString (numCharsConsumed);
                Memory::StackBuffer<wchar_t> timePartBuf{};
                const wchar_t*               startOfTimePart = get<0> (timePart.c_str (&timePartBuf));
                // nb: OK to not check strlen cuz string NUL terminated
                // https://www.rfc-editor.org/rfc/rfc822#section-5 says can be upper or lower case T, or even ' ', but 'T' preferred/most common/recommended
                if (*startOfTimePart == 'T' or *startOfTimePart == 't' or *startOfTimePart == ' ') [[likely]] {
                    ++numCharsConsumed;
                    int hour{};
                    int minute{};
                    int second{};
                    int ncc{};
                    DISABLE_COMPILER_MSC_WARNING_START (4996) // MSVC SILLY WARNING ABOUT USING swscanf_s
                    int nItems = ::swscanf (startOfTimePart + 1, L"%d:%d:%d%n", &hour, &minute, &second, &ncc);
                    DISABLE_COMPILER_MSC_WARNING_END (4996)
                    if (not(nItems == 3 and ncc >= 8)) {
                        return Common::StdCompat::unexpected<FormatException>{FormatException::kThe};
                    }
                    const wchar_t* afterSeconds = startOfTimePart + 1 + ncc;
                    uint32_t       nanoseconds  = TimeOfDay::ReadISO8601Fraction_ (afterSeconds); // 0 if no fraction follows
                    numCharsConsumed += static_cast<int> (afterSeconds - (startOfTimePart + 1)); // @todo fix - this is count of wchar_t not necessary full 'char32_t' characters
                    t = MakeTimeOfDayQuietly_ (hour, minute, second, nanoseconds);
                    if (not t) [[unlikely]] {
                        return Common::StdCompat::unexpected<FormatException>{FormatException::kThe};
                    }
                }
            }
            // see about timezone (aka time-offset)
            optional<Timezone> tz;
            if (t) { // only can be present - so only check - if there is a time
                String         tzArea      = rep.SubString (numCharsConsumed);
                wstring        tzAreaW     = tzArea.As<wstring> ();
                const wchar_t* startTZArea = tzAreaW.c_str ();
                if (*startTZArea == 'Z' or *startTZArea == 'z') { // nb: OK to not check strlen cuz string NUL terminated
                    tz = Timezone::kUTC;
                    numCharsConsumed += 1;
                }
                else {
                    int     tzHr{};
                    int     tzMn{};
                    wchar_t plusMinusChar{};
                    int     ncc{};
                    DISABLE_COMPILER_MSC_WARNING_START (4996) // MSVC SILLY WARNING ABOUT USING swscanf_s
                    int nItems = ::swscanf (startTZArea, L"%c%d:%d%n", &plusMinusChar, &tzHr, &tzMn, &ncc);
                    DISABLE_COMPILER_MSC_WARNING_END (4996)
                    if ((nItems == 3) and (plusMinusChar == '+' or plusMinusChar == '-')) {
                        if (plusMinusChar == '-') {
                            tzHr = -tzHr;
                            tzMn = -tzMn;
                        }
                        tz = MakeOffsetQuietly_ (int64_t{tzHr} * 60 + tzMn);
                        if (not tz) [[unlikely]] {
                            return Common::StdCompat::unexpected<FormatException>{FormatException::kThe};
                        }
                        numCharsConsumed += ncc;
                    }
                    else if ((nItems == 2) and (plusMinusChar == '+' or plusMinusChar == '-')) {
                        // TZ can be -400 instead of -4:00
                        DISABLE_COMPILER_MSC_WARNING_START (4996) // MSVC SILLY WARNING ABOUT USING swscanf_s
                        nItems = ::swscanf (startTZArea, L"%c%d%n", &plusMinusChar, &tzMn, &ncc);
                        DISABLE_COMPILER_MSC_WARNING_END (4996)
                        // According to https://en.wikipedia.org/wiki/UTC_offset#:~:text=The%20UTC%20offset%20is%20the,%2C%20or%20%C2%B1%5Bhh%5D a 4 digit timezone
                        // offset means HHMM, so adjust
                        switch (ncc) {
                            case 3:
                                tzMn *= 60;
                                break;
                            case 4:
                            case 5: {
                                int hrs = tzMn / 100;
                                int min = tzMn % 100;
                                tzMn    = hrs * 60 + min;
                            } break;
                            default:
                                return Common::StdCompat::unexpected<FormatException>{FormatException::kThe};
                        }
                        if (plusMinusChar == '-') {
                            tzMn = -tzMn;
                        }
                        tz = MakeOffsetQuietly_ (tzMn);
                        if (not tz) [[unlikely]] {
                            return Common::StdCompat::unexpected<FormatException>{FormatException::kThe};
                        }
                        numCharsConsumed += ncc;
                    }
                    else {
                        // if nItems == 0, this is OK, just means not specified. Else probably an issue, but caught by checking number of characters consumed
                    }
                }
            }
            Assert (0 <= numCharsConsumed and numCharsConsumed <= static_cast<int> (rep.length ()));
            if (consumedCharacters != nullptr) {
                *consumedCharacters = numCharsConsumed;
            }
            return Parsed_{*d, t, tz};
        } break;
        case LocaleIndependentFormat::eRFC1123: {
            /*
             *  From https://tools.ietf.org/html/rfc822#section-5
             *    5.1.  SYNTAX
             *
             *       date-time   =  [ day "," ] date time        ; dd mm yy
             *                                                   ;  hh:mm:ss zzz
             *     
             *       day         =  "Mon"  / "Tue" /  "Wed"  / "Thu"
             *                   /  "Fri"  / "Sat" /  "Sun"
             * 
             *       date        =  1*2DIGIT month 2DIGIT        ; day month year
             *                                                   ;  e.g. 20 Jun 82
             * 
             *       month       =  "Jan"  /  "Feb" /  "Mar"  /  "Apr"
             *                   /  "May"  /  "Jun" /  "Jul"  /  "Aug"
             *                   /  "Sep"  /  "Oct" /  "Nov"  /  "Dec"
             *
             *       time        =  hour zone                    ; ANSI and Military
             * 
             *       hour        =  2DIGIT ":" 2DIGIT [":" 2DIGIT]
             *                                                   ; 00:00:00 - 23:59:59
             *
             *       zone        =  "UT"  / "GMT"                ; Universal Time
             *                                                   ; North American : UT
             *                   /  "EST" / "EDT"                ;  Eastern:  - 5/ - 4
             *                   /  "CST" / "CDT"                ;  Central:  - 6/ - 5
             *                   /  "MST" / "MDT"                ;  Mountain: - 7/ - 6
             *                   /  "PST" / "PDT"                ;  Pacific:  - 8/ - 7
             *                   /  1ALPHA                       ; Military: Z = UT;
             *                                                   ;  A:-1; (J not used)
             *                                                   ;  M:-12; N:+1; Y:+12
             *                   / ( ("+" / "-") 4DIGIT )        ; Local differential
             *                                                   ;  hours+min. (HHMM)
             */
            unsigned int numCharsConsumed{};
            String       tmp = rep;
            if (auto i = tmp.Find (',')) {
                tmp = tmp.SubString (*i + 1).LTrim (); // we can ignore the day of the week (string) since optional and redundant.
                numCharsConsumed += static_cast<unsigned int> (rep.length () - tmp.length ());
            }
            int     year{};
            int     month{};
            int     day{};
            int     hour{};
            int     minute{};
            int     second{};
            wchar_t monthStr[4]{};
            wchar_t tzStr[101]{};
            int     nItems;
            int     yearStart{}; // where the year's digits start and end - to tell a 2-digit year
            int     yearEnd{};
            {
                int ncc{};
                DISABLE_COMPILER_MSC_WARNING_START (4996) // MSVC SILLY WARNING ABOUT USING swscanf_s
                nItems = ::swscanf (tmp.As<wstring> ().c_str (), L"%d %3ls %n%d%n %d:%d:%d %100ls%n", &day, &monthStr, &yearStart, &year,
                                    &yearEnd, &hour, &minute, &second, &tzStr, &ncc);
                DISABLE_COMPILER_MSC_WARNING_END (4996)

                // tzStr captures the first token after the time, but there are often extra (ignored) tokens
                // (e.g. +400 (PST))
                // So just pretend we used the entire string
                if (nItems == 7) {
                    // ncc += 1 + ::wcslen (tzStr);
                    ncc = static_cast<int> (tmp.size ());
                }
                numCharsConsumed += ncc;
            }

            month = MonthNamed_ (monthStr);
            if (nItems < 3) {
                return Common::StdCompat::unexpected<FormatException>{FormatException::kThe};
            }
            if (yearEnd - yearStart == 2) {
                year = FromTwoDigitYear_ (year); // RFC 822's 2-digit year
            }
            optional<Date> d = MakeDateQuietly_ (year, month, day);
            if (not d) [[unlikely]] {
                return Common::StdCompat::unexpected<FormatException>{FormatException::kThe};
            }
            optional<TimeOfDay> t;
            if (nItems >= 5) {
                t = MakeTimeOfDayQuietly_ (hour, minute, second);
                if (not t) [[unlikely]] {
                    return Common::StdCompat::unexpected<FormatException>{FormatException::kThe};
                }
            }
            optional<Timezone>                       tz;
            constexpr pair<const wchar_t*, Timezone> kNamedTimezones_[]{
                {L"Z", Timezone::kUTC},      {L"UT", Timezone::kUTC},     {L"GMT", Timezone::kUTC},    {L"EST", Timezone{-5 * 60}},
                {L"EDT", Timezone{-4 * 60}}, {L"CST", Timezone{-6 * 60}}, {L"CDT", Timezone{-5 * 60}}, {L"MST", Timezone{-7 * 60}},
                {L"MDT", Timezone{-6 * 60}}, {L"PST", Timezone{-8 * 60}}, {L"PDT", Timezone{-7 * 60}}, {L"A", Timezone{-1 * 60}},
                {L"B", Timezone{-2 * 60}},   {L"C", Timezone{-3 * 60}},   {L"D", Timezone{-4 * 60}},   {L"E", Timezone{-5 * 60}},
                {L"F", Timezone{-6 * 60}},   {L"G", Timezone{-7 * 60}},   {L"H", Timezone{-8 * 60}},   {L"I", Timezone{-9 * 60}},
                {L"K", Timezone{-10 * 60}},  {L"L", Timezone{-11 * 60}},  {L"M", Timezone{-12 * 60}},  {L"N", Timezone{1 * 60}},
                {L"O", Timezone{2 * 60}},    {L"P", Timezone{3 * 60}},    {L"Q", Timezone{4 * 60}},    {L"R", Timezone{5 * 60}},
                {L"S", Timezone{6 * 60}},    {L"T", Timezone{7 * 60}},    {L"U", Timezone{8 * 60}},    {L"V", Timezone{9 * 60}},
                {L"W", Timezone{10 * 60}},   {L"X", Timezone{11 * 60}},   {L"Y", Timezone{12 * 60}},
            };
            for (size_t i = 0; i < std::size (kNamedTimezones_); ++i) {
                if (::wcscmp (tzStr, kNamedTimezones_[i].first) == 0) {
                    tz = kNamedTimezones_[i].second;
                    break;
                }
            }
            if (not tz.has_value ()) {
                // ParseTimezoneOffsetString throws on text that is no offset (-0800), or one out of range: here such text is just
                // not RFC 1123's
                try {
                    tz = Timezone::ParseTimezoneOffsetString (tzStr);
                }
                catch (const runtime_error&) {
                    return Common::StdCompat::unexpected<FormatException>{FormatException::kThe};
                }
            }
            Assert (0 <= numCharsConsumed and numCharsConsumed <= rep.length ());
            if (consumedCharacters != nullptr) {
                *consumedCharacters = numCharsConsumed;
            }
            return Parsed_{*d, t, tz};
        } break;
        case LocaleIndependentFormat::eHTTPDate: {
            // IMF-fixdate is RFC 1123's - so whatever kRFC1123Format reads (leniently, its other forms too); else one of HTTP's two
            // obsolete forms
            if (auto r = ParseText_ (rep, LocaleIndependentFormat::eRFC1123, consumedCharacters)) {
                return r;
            }
            if (optional<DateTime> r = ParseObsoleteHTTPDate_ (rep, consumedCharacters)) {
                return Parsed_{r->GetDate (), r->GetTimeOfDay (), r->GetTimezone ()};
            }
            return Common::StdCompat::unexpected<FormatException>{FormatException::kThe};
        } break;
        default: {
            AssertNotReached ();
        } break;
    }
    return Common::StdCompat::unexpected<FormatException>{FormatException::kThe};
}

auto DateTime::ParseQuietly (const String& rep, const locale& l, const Traversal::Iterable<String>& formatPatterns, size_t* consumedCharacters)
    -> Common::StdCompat::expected<DateTime, FormatException>
{
    if (rep.empty ()) [[unlikely]] {
        return Common::StdCompat::unexpected<FormatException>{FormatException::kThe};
    }
    wstring                  wRep  = rep.As<wstring> ();
    const time_get<wchar_t>& tmget = use_facet<time_get<wchar_t>> (l);
    for (const auto& formatPattern : formatPatterns) {
        // @todo tecnhnically, the consumedCharacters may not be 100% right, but so hard to fix  (if wchar_t != char32_t)
        // unless I can use facet for char32_t - not just wchar_t???
        if (auto o = ParseQuietly_ (wRep, tmget, formatPattern, consumedCharacters)) {
            return *o;
        }
    }
    return Common::StdCompat::unexpected<FormatException>{FormatException::kThe};
}

optional<DateTime> DateTime::ParseQuietly_ (const wstring& rep, const time_get<wchar_t>& tmget, const String& formatPattern, size_t* consumedCharacters)
{
    if (optional<Parsed_> parsed = ParseText_ (rep, tmget, formatPattern, consumedCharacters)) {
        return DateTime{parsed->fDate, parsed->fTimeOfDay, Timezone::kLocalTime}; // a locale's formats name no time zone
    }
    return nullopt;
}

auto DateTime::ParseText_ (const wstring& rep, const time_get<wchar_t>& tmget, const String& formatPattern, size_t* consumedCharacters)
    -> optional<Parsed_>
{
    Require (not rep.empty ());

    ios::iostate errState = ios::goodbit;
    tm           when{};
    size_t       nCharsConsumed{};
    {
        wstring                      formatPatternWS = formatPattern.As<wstring> ();
        wistringstream               iss{rep};
        istreambuf_iterator<wchar_t> itbegin{iss}; // beginning of iss
        (void)tmget.get (itbegin, istreambuf_iterator<wchar_t>{}, iss, errState, &when, formatPatternWS.c_str (),
                         formatPatternWS.c_str () + formatPatternWS.length ());
        nCharsConsumed = static_cast<size_t> (static_cast<streamoff> (iss.tellg ()));
    }

    if constexpr (qCompilerAndStdLib_locale_time_get_reverses_month_day_with_2digit_year_Buggy) {
        // Now that I've understood this bug better, I think I can do a better/wider workaround, not just this special case...
        if (formatPattern == "%x %X"sv) {
            // It now appears this MSFT-only issue is that if you have a 2-digit year, their %x-parse code reverses the month and day
            wistringstream               iss{rep};
            istreambuf_iterator<wchar_t> itbegin{iss};
            istreambuf_iterator<wchar_t> itend;
            errState = ios::goodbit;
            (void)tmget.get_date (itbegin, itend, iss, errState, &when); // just overwrite date portion - assume time portion remains unchanged by this
        }
    }

    if ((errState & ios::badbit) or (errState & ios::failbit)) [[unlikely]] {
        return nullopt;
    }
    Assert (0 <= nCharsConsumed and nCharsConsumed <= rep.length ());
    if (consumedCharacters != nullptr) {
        *consumedCharacters = nCharsConsumed;
    }
    // @todo probably could read TIMEZONE (occasionally) from the when output (maybe look at format string to tell if its being set)
    // SEE https://github.com/SophistSolutions/Stroika/issues/806 (STK-671)
    const DateTime clockReading{when, Timezone::kUTC}; // its date and time of day, checked: the zone is not used
    return Parsed_{clockReading.GetDate (), clockReading.GetTimeOfDay (), nullopt};
}

DateTime DateTime::AsLocalTime () const
{
    // that moment in the machine's zone now: by name where the time zone database has it, else by the offset local time has then
    DateTime utc = AsUTC ();
    if (optional<Timezone> named = Timezone::GetCurrentNamed_ ()) {
        return utc.AsTimezone (*named);
    }
    return utc.AsTimezone (Timezone{Timezone::kLocalTime.GetBiasInMinutesAtUTC_ (utc.fDate_, Memory::NullCoalesce (utc.fTimeOfDay_, TimeOfDay{0}))});
}

DateTime DateTime::AsUTC () const
{
    return AsTimezone (Timezone::kUTC);
}

DateTime DateTime::AsTimezone (Timezone tz) const
{
    if (GetTimezone () == tz) {
        return *this;
    }
    if (tz == Timezone::kLocalTime) {
        return AsLocalTime (); // its offset depends on the moment, not on a date and time in it
    }
    // to UTC, by this zone's offset for its date and time (and pass); then to tz, by tz's offset at that moment
    DateTime utc = AddSecondsToClockReading_ (-GetBiasFromUTC_ ());
    Timezone::BiasInMinutesFromUTCType offset = tz.GetBiasInMinutesAtUTC_ (utc.fDate_, Memory::NullCoalesce (utc.fTimeOfDay_, TimeOfDay{0}));
    DateTime tmp = utc.AddSecondsToClockReading_ (60 * offset);
    DateTime result{tmp.GetDate (), tmp.GetTimeOfDay (), tz};
    // a reading tz's clock shows twice is the later pass where the offset in effect is not the first pass's
    result.fLaterPass_ =
        tz.IsNamed_ () and result.fTimeOfDay_.has_value () and tz.GetBiasInMinutesFromUTC (result.fDate_, *result.fTimeOfDay_) != offset;
    return result;
}

make_signed_t<time_t> DateTime::GetBiasFromUTC_ () const
{
    return static_cast<make_signed_t<time_t>> (60) *
           fTimezone_.GetBiasInMinutesFromUTC_ (fDate_, Memory::NullCoalesce (fTimeOfDay_, TimeOfDay{0}), fLaterPass_);
}

// NOLINTBEGIN(bugprone-exception-escape): the clock's time is always in range, so these throw nothing

DateTime DateTime::Now () noexcept
{
    // from the moment, not the local clock's reading (as Windows' GetLocalTime gives it): that reading is ambiguous in the hour
    // daylight saving time's end repeats - which of the two passes is the moment's
    return NowUTC ().AsLocalTime ();
}

DateTime DateTime ::NowUTC () noexcept
{
#if qStroika_Platform_POSIX
    return DateTime{chrono::system_clock::now ()}; // since the Epoch (00:00:00 UTC, January 1, 1970): already UTC
#elif qStroika_Platform_Windows
    ::FILETIME ft{};
    ::GetSystemTimePreciseAsFileTime (&ft); // UTC, in 100ns units
    return DateTime{ft, Timezone::kUTC};
#else
    AssertNotImplemented ();
    return DateTime{};
#endif
}
// NOLINTEND(bugprone-exception-escape)

optional<bool> DateTime::IsDaylightSavingsTime () const
{
    return fTimezone_.IsDaylightSavingsTime_ (GetDate (), GetTimeOfDay (), fLaterPass_);
}

namespace {
    // n (0..99) as two digits, at p
    ASCII* Put2Digits_ (ASCII* p, unsigned int n)
    {
        *p++ = static_cast<ASCII> ('0' + n / 10);
        *p++ = static_cast<ASCII> ('0' + n % 10);
        return p;
    }
}

String DateTime::Format (LocaleIndependentFormat format) const
{
    /*
     *  ISO 8601's and RFC 1123's text is written directly, not through a locale (std::time_put): it is the same in every locale,
     *  and a locale's way is far slower - an HTTP server writes a Date header with each response. Years outside four digits
     *  still go the locale's way (and RFC 1123's, through a tm, throws before 1900).
     */
    const int year = static_cast<int> (fDate_.GetYear ());
    switch (format) {
        case LocaleIndependentFormat::eISO8601: {
            if (1000 <= year and year <= 9999) [[likely]] {
                ASCII  buf[48];
                ASCII* p = Put2Digits_ (Put2Digits_ (buf, year / 100), year % 100);
                *p++     = '-';
                p        = Put2Digits_ (p, static_cast<unsigned int> (fDate_.GetMonth ()));
                *p++     = '-';
                p        = Put2Digits_ (p, static_cast<unsigned int> (fDate_.GetDayOfMonth ()));
                if (fTimeOfDay_.has_value ()) {
                    *p++ = 'T';
                    p    = fTimeOfDay_->WriteISO8601_ (p);
                    if (fTimezone_ == Timezone::kUTC) {
                        *p++ = 'Z';
                    }
                    else {
                        auto tzBias     = GetBiasFromUTC_ ();
                        int  minuteBias = abs (static_cast<int> (tzBias)) / 60;
                        *p++            = tzBias < 0 ? '-' : '+';
                        p               = Put2Digits_ (p, static_cast<unsigned int> (minuteBias / 60));
                        *p++            = ':';
                        p               = Put2Digits_ (p, static_cast<unsigned int> (minuteBias % 60));
                    }
                }
                return String{span<const ASCII> (buf, p)};
            }
            StringBuilder r = fDate_.Format (Date::kISO8601Format);
            if (fTimeOfDay_.has_value ()) {
                String timeStr = fTimeOfDay_->Format (TimeOfDay::kISO8601Format);
                r << "T"sv << timeStr;
                if (fTimezone_ == Timezone::kUTC) {
                    r << "Z"sv;
                }
                else {
                    auto tzBias     = GetBiasFromUTC_ ();
                    int  minuteBias = abs (static_cast<int> (tzBias)) / 60;
                    int  hrs        = minuteBias / 60;
                    int  mins       = minuteBias - hrs * 60;
                    r << ::Format ("{}{:02}:{:02}"_f, (tzBias < 0 ? L"-" : L"+"), hrs, mins);
                }
            }
            return r;
        } break;
        case LocaleIndependentFormat::eRFC1123: {
            if (1900 <= year and year <= 9999) [[likely]] {
                static constexpr ASCII kDays_[7][4]    = {"Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"};
                static constexpr ASCII kMonths_[12][4] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun",
                                                          "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
                ASCII                  buf[40];
                ASCII*                 p = copy_n (kDays_[fDate_.GetDayOfWeek ().c_encoding ()], 3, buf);
                *p++                     = ',';
                *p++                     = ' ';
                p                        = Put2Digits_ (p, static_cast<unsigned int> (fDate_.GetDayOfMonth ()));
                *p++                     = ' ';
                p                        = copy_n (kMonths_[static_cast<unsigned int> (fDate_.GetMonth ()) - 1], 3, p);
                *p++                     = ' ';
                p                        = Put2Digits_ (Put2Digits_ (p, year / 100), year % 100);
                unsigned int s           = fTimeOfDay_.has_value () ? fTimeOfDay_->GetAsSecondsCount () : 0;
                *p++                     = ' ';
                p                        = Put2Digits_ (p, s / (60 * 60));
                *p++                     = ':';
                p                        = Put2Digits_ (p, s / 60 % 60);
                *p++                     = ':';
                p                        = Put2Digits_ (p, s % 60);
                if (fTimezone_ == Timezone::kUTC) {
                    p = copy_n (" GMT", 4, p); // as AsRFC1123 () gives it, for any zone at offset 0
                }
                String result{span<const ASCII> (buf, p)};
                if (fTimezone_ == Timezone::kUTC) {
                    return result;
                }
                return result + " "sv + Timezone::AsRFC1123_ (static_cast<Timezone::BiasInMinutesFromUTCType> (GetBiasFromUTC_ () / 60));
            }
            Stroika_ATTRIBUTE_NEVER_DESTROYED static const String& kFMT_ = *new String{"%a, %d %b %Y %H:%M:%S"_k};
            return Format (locale::classic (), kFMT_) + " "sv +
                   Timezone::AsRFC1123_ (static_cast<Timezone::BiasInMinutesFromUTCType> (GetBiasFromUTC_ () / 60));
        } break;
        case LocaleIndependentFormat::eHTTPDate: {
            return AsUTC ().Format (LocaleIndependentFormat::eRFC1123); // IMF-fixdate: RFC 1123's, in GMT
        } break;
        default: {
            RequireNotReached ();
            return String{};
        }
    }
}

String DateTime::Format (NonStandardPrintFormat pf) const
{
    switch (pf) {
        case eCurrentLocale_WithZerosStripped: {
            /*
             *  Use basic current locale formatting, and then use regexp to find special case 0s to strip.
             */
            String mungedData = Format (locale{});
            {
                // FIX Wed Jan 4 03:... to Wed Jan 4 3:
                Stroika_ATTRIBUTE_NEVER_DESTROYED static const RegularExpression& kZero2StripPattern_ = *new RegularExpression{"\\s0\\d"sv}; // space followed zero and a digit
                size_t startAt = 0;
                while (auto o = mungedData.Find (kZero2StripPattern_, startAt)) {
                    Assert (o->first >= startAt);
                    o->first++;  // dont delete space
                    o->second--; // dont delete digit
                    mungedData = mungedData.RemoveAt (*o);
                }
            }
            {
                // FIX 04/03/01 => 4/3/01
                Stroika_ATTRIBUTE_NEVER_DESTROYED static const RegularExpression& kZero2StripPattern_ = *new RegularExpression{"0\\d/"sv}; // 0 digit slash
                size_t startAt = 0;
                while (auto o = mungedData.Find (kZero2StripPattern_, startAt)) {
                    Assert (o->first >= startAt);
                    mungedData = mungedData.RemoveAt (o->first);
                }
            }
            {
                // FIX 3:00 to 3
                Stroika_ATTRIBUTE_NEVER_DESTROYED static const RegularExpression& kZero2StripPattern_ =
                    *new RegularExpression{":00\\s"sv}; // use \s not \b cuz dont do in middle of 3:00:01
                size_t startAt = 0;
                while (auto o = mungedData.Find (kZero2StripPattern_, startAt)) {
                    Assert (o->first >= startAt);
                    o->second--; // dont delete space
                    mungedData = mungedData.RemoveAt (*o);
                }
            }
            return mungedData.NormalizeSpace (); // sometimes on windows, extra spaces left around
        }
    }
    AssertNotReached ();
    return String{};
}

String DateTime::Format (const locale& l) const
{
    if (GetTimeOfDay ().has_value ()) {
        return Format (l, kLocaleStandardFormat);
    }
    else {
        // otherwise we get a 'datetime' of 'XXX ' - with a space at the end
        return GetDate ().Format (l);
    }
}

String DateTime::Format (const String& formatPattern) const
{
    return Format (locale{}, formatPattern);
}

String DateTime::Format (const locale& l, const String& formatPattern) const
{
    // https://en.cppreference.com/w/cpp/locale/time_put/put
    const time_put<wchar_t>& tmput = use_facet<time_put<wchar_t>> (l);
    wostringstream           oss;

    if constexpr (kRequireImbueToUseFacet_) {
        oss.imbue (l);
    }

    tm when = As<tm> ();

    if constexpr (qCompilerAndStdLib_locale_pctC_returns_numbers_not_alphanames_Buggy) {
        if (l == locale::classic () and formatPattern == kLocaleStandardFormat) {
            // this seems a weird format, but from https://en.cppreference.com/w/cpp/chrono/c/strftime: writes standard date and time string, e.g. Sun Oct 17 04:41:13 2010 (locale dependent)
            static const wstring_view kAltPattern_{L"%a %b %e %T %Y"sv};
            tmput.put (oss, oss, ' ', &when, kAltPattern_.data (), kAltPattern_.data () + kAltPattern_.length ());
            return String{oss.str ()};
        }
    }

    wstring formatPatternWS = formatPattern.As<wstring> ();
    tmput.put (oss, oss, ' ', &when, formatPatternWS.c_str (), formatPatternWS.c_str () + formatPatternWS.length ());
    // docs aren't clear about expectations, but glibc (gcc8) produces trailing whitespace which
    // is not good. Unsure if that's a glibc bug or my correction here makes sense -- LGP 2018-10-16
    return String{oss.str ()}.RTrim ();
}

String DateTime::ToString () const
{
    // @todo - reconsider how we format this cuz unclear if Format() already includes timezone -- LGP 2018-10-16
    StringBuilder tmp = Format ();
    tmp << " "sv << Characters::ToString (fTimezone_);
    return tmp;
}

Date::JulianDayNumber DateTime::DaysSince () const
{
    int r = DayDifference (Date::Now (), As<Date> ());
    if (r < 0) {
        return 0;
    }
    else {
        return r;
    }
}

template <>
time_t DateTime::As_Simple_ () const
{
    DateTime useDT = this->AsUTC (); // time_t defined in UTC
    Date     d     = useDT.GetDate ();

    if (useDT.GetDate ().GetYear () < Year{1970}) [[unlikely]] {
        static const range_error kRangeErrror_{"DateTime cannot be converted to time_t - before 1970"};
        Execution::Throw (kRangeErrror_);
    }

    ::tm tm{};
    tm.tm_year                         = static_cast<int> (d.GetYear ()) - kTM_Year_RelativeToYear_;
    tm.tm_mon                          = static_cast<unsigned int> (d.GetMonth ()) - 1;
    tm.tm_mday                         = static_cast<unsigned int> (d.GetDayOfMonth ());
    unsigned int totalSecondsRemaining = GetSecondCount_ (useDT.GetTimeOfDay ());
    tm.tm_hour                         = totalSecondsRemaining / (60 * 60);
    totalSecondsRemaining -= tm.tm_hour * 60 * 60;
    tm.tm_min = totalSecondsRemaining / 60;
    totalSecondsRemaining -= tm.tm_min * 60;
    tm.tm_sec     = totalSecondsRemaining;
    time_t result = mkgmtime_ (&tm);
    // NB: This CAN return -1 - if outside unix EPOCH time
    return result;
}

template <>
tm DateTime::As_Simple_ () const
{
    if (GetDate ().GetYear () < Year{kTM_Year_RelativeToYear_}) [[unlikely]] {
        static const range_error kRangeErrror_{"DateTime cannot be convered to time_t - before 1900"};
        Execution::Throw (kRangeErrror_);
    }
    tm tm{};
    tm.tm_year                         = static_cast<int> (fDate_.GetYear ()) - kTM_Year_RelativeToYear_;
    tm.tm_mon                          = static_cast<unsigned int> (fDate_.GetMonth ()) - 1;
    tm.tm_mday                         = static_cast<unsigned int> (fDate_.GetDayOfMonth ());
    tm.tm_wday                         = fDate_.GetDayOfWeek ().c_encoding ();
    unsigned int totalSecondsRemaining = fTimeOfDay_.has_value () ? fTimeOfDay_->GetAsSecondsCount () : 0;
    tm.tm_hour                         = totalSecondsRemaining / (60 * 60);
    totalSecondsRemaining -= tm.tm_hour * 60 * 60;
    Assert (0 <= totalSecondsRemaining and totalSecondsRemaining < 60 * 60); // cuz would have gone into hours
    tm.tm_min = totalSecondsRemaining / 60;
    totalSecondsRemaining -= tm.tm_min * 60;
    Assert (0 <= totalSecondsRemaining and totalSecondsRemaining < 60); // cuz would have gone into minutes
    tm.tm_sec   = totalSecondsRemaining;
    tm.tm_isdst = -1;
    Ensure (0 <= tm.tm_hour and tm.tm_hour <= 23);
    Ensure (0 <= tm.tm_min and tm.tm_min <= 59);
    Ensure (0 <= tm.tm_sec and tm.tm_sec <= 59);
    return tm;
}

template <>
timespec DateTime::As_Simple_ () const
{
    timespec tspec;
    tspec.tv_sec  = As<time_t> ();
    tspec.tv_nsec = GetNanoseconds_ (); // the same in any time zone: offsets are whole minutes
    return tspec;
}

#if qStroika_Platform_Windows
::SYSTEMTIME DateTime::AsSYSTEMTIME_ () const
{
    // CAN GET RID OF toSYSTEM_/toSysTime_ and just inline logic here...
    ::SYSTEMTIME d  = toSYSTEM_ (fDate_);
    ::SYSTEMTIME t  = toSysTime_ (Memory::NullCoalesce (fTimeOfDay_, TimeOfDay{0}));
    ::SYSTEMTIME r  = d;
    r.wHour         = t.wHour;
    r.wMinute       = t.wMinute;
    r.wSecond       = t.wSecond;
    r.wMilliseconds = t.wMilliseconds;
    return r;
}
#endif

DateTime DateTime::Add (const Duration& d) const
{
    // its whole seconds as AddSeconds () adds them (elapsed time), then its fraction - carried into the seconds where the two
    // fractions pass one; the fraction itself is the clock reading's in any time zone, as offsets are whole minutes
    const chrono::seconds     whole       = chrono::floor<chrono::seconds> (d);
    const int64_t             nanoseconds = GetNanoseconds_ () + chrono::round<chrono::nanoseconds> (d - whole).count ();
    DateTime                  result      = AddSeconds (whole.count () + nanoseconds / 1'000'000'000);
    const chrono::nanoseconds fraction{nanoseconds % 1'000'000'000};
    if (fraction != chrono::nanoseconds{0} or result.fTimeOfDay_.has_value ()) {
        result.fTimeOfDay_ = TimeOfDay{chrono::seconds{GetSecondCount_ (result.fTimeOfDay_)} + fraction};
    }
    return result;
}

DateTime DateTime::AddDays (int days) const
{
    return DateTime{GetDate ().Add (days), GetTimeOfDay (), GetTimezone ()};
}

DateTime DateTime::AddSeconds (int64_t seconds) const
{
    if (fTimezone_.IsNamed_ ()) {
        // elapsed time: in UTC, where every day has 24 hours - then the zone's clock reading at that moment
        return AsUTC ().AddSecondsToClockReading_ (seconds).AsTimezone (fTimezone_);
    }
    return AddSecondsToClockReading_ (seconds); // the same offset at every moment: the clock moves just that
}

DateTime DateTime::AddSecondsToClockReading_ (int64_t seconds) const
{
    /* @todo - SHOULD BE MORE CAREFUL ABOUT OVERFLOW */
    int64_t n = GetSecondCount_ (GetTimeOfDay ());
    n += seconds;
    int64_t dayDiff = 0;
    if (n < 0) {
        dayDiff = int64_t (-(-n + int64_t (TimeOfDay::kMaxSecondsPerDay) - 1) / int64_t (TimeOfDay::kMaxSecondsPerDay));
        Assert (dayDiff < 0);
    }
    n -= dayDiff * static_cast<int64_t> (TimeOfDay::kMaxSecondsPerDay);
    Assert (n >= 0);

    // Now see if we overflowed
    if (n >= static_cast<int64_t> (TimeOfDay::kMaxSecondsPerDay)) {
        Assert (dayDiff == 0);
        dayDiff = int64_t (n / int64_t (TimeOfDay::kMaxSecondsPerDay));
        n -= dayDiff * static_cast<int64_t> (TimeOfDay::kMaxSecondsPerDay);
    }
    Assert (n >= 0);

    Ensure (0 <= n and n < static_cast<int64_t> (TimeOfDay::kMaxSecondsPerDay));
    Assert (numeric_limits<int>::lowest () <= dayDiff and dayDiff <= numeric_limits<int>::max ());
    if (n == 0 and not fTimeOfDay_.has_value ()) {
        return DateTime{GetDate ().Add (days{dayDiff}), nullopt, GetTimezone ()}; // whole days added to a date alone: still a date alone
    }
    else {
        // whole seconds added: the fraction of a second stays
        return DateTime{GetDate ().Add (days{dayDiff}), TimeOfDay{chrono::seconds{n} + chrono::nanoseconds{GetNanoseconds_ ()}}, GetTimezone ()};
    }
}

Duration DateTime::Difference (const DateTime& rhs) const
{
    // in one time zone with the same offset at every moment, the clock readings' difference; else by their moments, in UTC
    if (GetTimezone () == rhs.GetTimezone () and not fTimezone_.IsNamed_ ()) {
        int64_t dayDiff = static_cast<int64_t> (GetDate ().GetJulianRep ()) - static_cast<int64_t> (rhs.GetDate ().GetJulianRep ());
        Time::DurationSeconds intraDaySecDiff = static_cast<Time::DurationSeconds> (GetSecondCount_ (GetTimeOfDay ())) -
                                                static_cast<Time::DurationSeconds> (GetSecondCount_ (rhs.GetTimeOfDay ()));
        Time::DurationSeconds fractionDiff{(static_cast<double> (GetNanoseconds_ ()) - static_cast<double> (rhs.GetNanoseconds_ ())) / 1e9};
        return Duration{Time::DurationSeconds (kSecondsPerDay_ * dayDiff) + intraDaySecDiff + fractionDiff};
    }
    else {
        return AsUTC ().Difference (rhs.AsUTC ());
    }
}

/*
 ********************************************************************************
 ************************* DateTime::ThreeWayComparer ***************************
 ********************************************************************************
 */

namespace {
    // by what is stored: the date, then the time of day, then the time zone
    strong_ordering CompareConstituents_ (const DateTime& lhs, const DateTime& rhs)
    {
        if (auto cmp = lhs.GetDate () <=> rhs.GetDate (); cmp != strong_ordering::equal) {
            return cmp;
        }
        if (auto cmp = StdCompat::compare_three_way{}(lhs.GetTimeOfDay (), rhs.GetTimeOfDay ()); cmp != strong_ordering::equal) {
            return cmp;
        }
        return StdCompat::compare_three_way{}(lhs.GetTimezone (), rhs.GetTimezone ());
    }
}

weak_ordering DateTime::ThreeWayComparer::operator() (const DateTime& lhs, const DateTime& rhs) const
{
    // in one time zone, the order of the moments too (@see ThreeWayComparer) - but not for a reading the clock shows twice: its
    // later pass is after readings in its first
    if (fCompareStyle == DateTimeSupport::CompareStyle::eByMembers or
        (lhs.GetTimezone () == rhs.GetTimezone () and not lhs.fLaterPass_ and not rhs.fLaterPass_)) {
        if (auto cmp = CompareConstituents_ (lhs, rhs); cmp != strong_ordering::equal) {
            return cmp;
        }
        return lhs.fLaterPass_ <=> rhs.fLaterPass_; // which pass: first, then later
    }
    // by moment: both in UTC. But no two zones' offsets differ by as much as a day and a half (+-16h at most, even historically), so dates 3 or more days apart are in date order whatever
    // their zones, and need no conversion (comparing with DateTime::kMin or kMax, Range<DateTime>'s open bounds, say)
    if (auto daysApart = (lhs.GetDate () - rhs.GetDate ()).count (); daysApart >= 3 or daysApart <= -3) {
        return daysApart < 0 ? strong_ordering::less : strong_ordering::greater;
    }
    return CompareConstituents_ (lhs.AsUTC (), rhs.AsUTC ());
}

/*
 ********************************************************************************
 ************************** DateTime operators  *********************************
 ********************************************************************************
 */

DateTime Time::operator+ (const DateTime& lhs, const Duration& rhs)
{
    // Define in .cpp file to avoid #include Duration in DateTime.h
    return lhs.Add (rhs);
}

DateTime Time::operator- (const DateTime& lhs, const Duration& rhs)
{
    // Define in .cpp file to avoid #include Duration in DateTime.h
    return lhs.Add (-rhs);
}

Duration Time::operator- (const DateTime& lhs, const DateTime& rhs)
{
    // Define in .cpp file to avoid #include Duration in DateTime.h
    return lhs.Difference (rhs);
}

/*
 ********************************************************************************
 ************************** Math::NearlyEquals **********************************
 ********************************************************************************
 */

bool Math::NearlyEquals (Time::DateTime l, Time::DateTime r)
{
    return NearlyEquals (l, r, static_cast<Time::DurationSeconds> (1.0));
}

bool Math::NearlyEquals (Time::DateTime l, Time::DateTime r, Time::DurationSeconds epsilon)
{
    return l == r or Math::NearlyEquals (static_cast<Time::DurationSeconds::rep> (l.As<time_t> ()),
                                         static_cast<Time::DurationSeconds::rep> (r.As<time_t> ()), epsilon.count ());
}
