/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#include "Stroika/Foundation/StroikaPreComp.h"

#include <array>
#include <atomic>
#include <chrono>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <limits>

#if qStroika_Platform_POSIX
#include <time.h>
#endif

#include "Stroika/Foundation/Characters/Format.h"
#include "Stroika/Foundation/Characters/String.h"
#include "Stroika/Foundation/Common/Common.h"
#include "Stroika/Foundation/Containers/Mapping.h"
#include "Stroika/Foundation/Debug/Assertions.h"
#include "Stroika/Foundation/Debug/Trace.h"
#include "Stroika/Foundation/Execution/Exceptions.h"
#include "Stroika/Foundation/IO/FileSystem/FileInputStream.h"
#include "Stroika/Foundation/Streams/BinaryToText.h"

#include "Stroika/Foundation/Time/DateTime.h"
#include "Stroika/Foundation/Time/Duration.h"

#include "Timezone.h"

using namespace Stroika::Foundation;
using namespace Stroika::Foundation::Characters;
using namespace Stroika::Foundation::Time;

// Comment this in to turn on aggressive noisy DbgTrace in this module
//#define   USE_NOISY_TRACE_IN_THIS_MODULE_       1

// The time zone database named zones come from: C++20's - or, where the standard library lacks it (configure's NeedsHinnantDate_),
// Howard Hinnant's date library, which it was standardized from, with the same names
namespace TZDB_ = Common::StdCompat::TZDB;

namespace {
    /*
     *  The time zone database, as first loaded. Code run by static destructors reads it too - a trace begun at exit, a Logger's
     *  DateTime::Now () - but it is a static object itself, destroyed at exit like any other, and not after Stroika's:
     *  libstdc++'s, where linked statically (as Stroika's Linux Release builds link it), before every static of Stroika's;
     *  Hinnant's, made when first used, before every static made earlier. (Microsoft's is never destroyed.)
     *
     *  So with libstdc++, a reference never destroyed keeps it: a tzdb_list::const_iterator holds its list's node. Nothing keeps
     *  Hinnant's, so sHinnantDatabaseGone_ says when it goes - set by a static made just after it, so destroyed just before it -
     *  and from then local time is resolved by its offset, without the database (@see Timezone::GetCurrentNamed_); a named
     *  zone still needs it.
     */
#if qStroika_HasComponent_HinnantDate
    atomic<bool> sHinnantDatabaseGone_{false};
#endif
    const TZDB_::tzdb& Database_ ()
    {
#if qStroika_HasComponent_HinnantDate
        static const TZDB_::tzdb& sDatabase_ = TZDB_::get_tzdb ();
        static struct GoneDetector_ {
            ~GoneDetector_ ()
            {
                sHinnantDatabaseGone_ = true;
            }
        } sGoneDetector_;
        return sDatabase_;
#elif defined(_GLIBCXX_RELEASE)
        static const auto* const sKeptNode_ = new TZDB_::tzdb_list::const_iterator{TZDB_::get_tzdb_list ().begin ()};
        return **sKeptNode_;
#else
        static const TZDB_::tzdb& sDatabase_ = TZDB_::get_tzdb ();
        return sDatabase_;
#endif
    }
    // a named zone, by its index among the database's zones (which a Timezone holds)
    const TZDB_::time_zone* ZoneAt_ (int16_t index)
    {
        const auto& zones = Database_ ().zones;
        Require (0 <= index and static_cast<size_t> (index) < zones.size ());
        return &zones[static_cast<size_t> (index)];
    }
    int16_t IndexOf_ (const TZDB_::time_zone* zone)
    {
        const auto& zones = Database_ ().zones;
        if (not(zones.data () <= zone and zone < zones.data () + zones.size ())) [[unlikely]] {
            zone = Database_ ().locate_zone (zone->name ()); // a zone of a database reloaded since (reload_tzdb ()): this one's, by name
        }
        return static_cast<int16_t> (zone - zones.data ());
    }
    chrono::seconds SinceEpoch_ (const Date& date, const TimeOfDay& tod)
    {
        return chrono::sys_days{date.As<chrono::year_month_day> ()}.time_since_epoch () + chrono::seconds{tod.GetAsSecondsCount ()};
    }
    /*
     *  The spans of named zones this thread converted in lately - each a stretch of time with one offset (the database's
     *  sys_info) - so that a moment inside one, or a clock reading well inside it, needs no lookup in the database: its
     *  lookups are slow, and far slower when threads look up at once, as they share state inside the standard library - on
     *  paths such as DateTime::Now (). Keyed by the zone's index, so that a hit does not touch the database at all. Trivially
     *  destructible, so a thread can still use it while its other thread_locals are destroyed.
     */
    class RecentSpans_ {
    public:
        struct Info {
            chrono::seconds fOffset;
            chrono::minutes fSave; // daylight saving time's part of fOffset: 0 outside it
        };
        // at a moment - seconds since the epoch, UTC
        Info AtUTC (int16_t zone, chrono::seconds utc)
        {
            int64_t t = utc.count ();
            for (const Span_& s : fSpans_) {
                if (s.fZone == zone and s.fBegin <= t and t < s.fEnd) {
                    return {chrono::seconds{s.fOffset}, chrono::minutes{s.fSave}};
                }
            }
            return Remember_ (zone, ZoneAt_ (zone)->get_info (TZDB_::sys_seconds{utc}));
        }
        // for a clock reading - seconds since the epoch, read in the zone. Where daylight saving time changes: for a reading the
        // clock shows twice, the first's offset - with laterPass, the second's; for one it skips, the offset before the change
        Info AtLocal (int16_t zone, chrono::seconds local, bool laterPass = false)
        {
            int64_t t = local.count ();
            for (const Span_& s : fSpans_) {
                // well inside the span's own clock readings: no change in offset reaches 2 days, so no other span's come so far
                if (s.fZone == zone and Add_ (s.fBegin, s.fOffset + k2Days_) <= t and t < Add_ (s.fEnd, s.fOffset - k2Days_)) {
                    return {chrono::seconds{s.fOffset}, chrono::minutes{s.fSave}};
                }
            }
            auto info = ZoneAt_ (zone)->get_info (TZDB_::local_seconds{local});
            return Remember_ (zone, laterPass and info.result == TZDB_::local_info::ambiguous ? info.second : info.first);
        }

    private:
        static constexpr int64_t k2Days_ = 2 * 24 * 60 * 60;
        static int64_t           Add_ (int64_t a, int64_t b) // saturating: a span can reach the clock's limits
        {
            if (b > 0 and a > numeric_limits<int64_t>::max () - b) {
                return numeric_limits<int64_t>::max ();
            }
            if (b < 0 and a < numeric_limits<int64_t>::min () - b) {
                return numeric_limits<int64_t>::min ();
            }
            return a + b;
        }
        Info Remember_ (int16_t zone, const TZDB_::sys_info& info)
        {
            Span_ s{info.begin.time_since_epoch ().count (), info.end.time_since_epoch ().count (),
                    static_cast<int32_t> (chrono::duration_cast<chrono::seconds> (info.offset).count ()),
                    static_cast<int16_t> (chrono::duration_cast<chrono::minutes> (info.save).count ()), zone};
            fSpans_[fNext_] = s;
            fNext_          = (fNext_ + 1) % fSpans_.size ();
            return {chrono::seconds{s.fOffset}, chrono::minutes{s.fSave}};
        }
        struct Span_ {
            int64_t fBegin{};
            int64_t fEnd{};
            int32_t fOffset{};
            int16_t fSave{};
            int16_t fZone{-1}; // none yet
        };
        array<Span_, 4> fSpans_{};
        size_t          fNext_{};
    };
    thread_local RecentSpans_ tRecentSpans_;
    static_assert (is_trivially_destructible_v<RecentSpans_>);
}

#if qStroika_Platform_POSIX
namespace {
    tm Date2TM_ (const Date& d, const optional<TimeOfDay>& tod)
    {
        struct tm tm{};
        tm.tm_year                         = static_cast<int> (d.GetYear ()) - 1900;
        tm.tm_mon                          = static_cast<unsigned int> (d.GetMonth ()) - 1;
        tm.tm_mday                         = static_cast<unsigned int> (d.GetDayOfMonth ());
        unsigned int totalSecondsRemaining = tod.has_value () ? tod->GetAsSecondsCount () : 0;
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
}
#endif

#if qStroika_Platform_POSIX
/*
 ********************************************************************************
 ******************************* ThisYearsBiases_ *******************************
 ********************************************************************************
 */

namespace {
    /*
     *  This year's bias from UTC in standard time, and in daylight saving time (the same, in a zone without it): wherever
     *  daylight saving time is used, it is in effect in one of January and July, and not in the other.
     */
    struct ThisYearsBiases_ {
        Timezone::BiasInMinutesFromUTCType fStandardTime;
        Timezone::BiasInMinutesFromUTCType fDaylightSavingsTime;
    };
    ThisYearsBiases_ GetThisYearsBiases_ ()
    {
        time_t now = ::time (nullptr);
        ::tm   today{};
        (void)::localtime_r (&now, &today);
        ThisYearsBiases_ result{static_cast<Timezone::BiasInMinutesFromUTCType> (today.tm_gmtoff / 60),
                                static_cast<Timezone::BiasInMinutesFromUTCType> (today.tm_gmtoff / 60)};
        for (int month : {0, 6}) {
            ::tm t{};
            t.tm_year  = today.tm_year;
            t.tm_mon   = month;
            t.tm_mday  = 1;
            t.tm_hour  = 12;
            t.tm_isdst = -1; // the C library decides whether daylight saving time is in effect then
            t.tm_wday  = -1; // mktime sets it only on success - (time_t)-1 is also a valid result
            (void)::mktime (&t);
            if (t.tm_wday != -1) {
                (t.tm_isdst > 0 ? result.fDaylightSavingsTime : result.fStandardTime) =
                    static_cast<Timezone::BiasInMinutesFromUTCType> (t.tm_gmtoff / 60);
            }
        }
        return result;
    }
}
#endif

/*
 ********************************************************************************
 ********************************* GetLocalTime_ ********************************
 ********************************************************************************
 */

namespace {
    /*
     *  At a local date and time, by the rules in effect then: the bias from UTC, and whether daylight saving time is in effect.
     *
     *  POSIX: the C library's local time zone - TZ, else /etc/localtime.
     *
     *  Windows: Windows' own time zone - which GetLocalTime (so DateTime::Now ()) reads - and never TZ: no Windows API reads
     *  TZ, only the C library's time functions, and those only in the old POSIX form (EST5EDT) - the IANA names Cygwin sets
     *  (America/New_York) they read as UTC (as of UCRT 10.0.26100).
     */
    struct LocalTime_ {
        Timezone::BiasInMinutesFromUTCType fBiasInMinutesFromUTC;
        bool                               fDaylightSavingsTime;

        bool operator== (const LocalTime_&) const = default;
    };

#if qStroika_Platform_POSIX
    // the C library's answer for a local date and time (mktime) - nullopt for one it cannot convert (with a 32-bit time_t,
    // before 1901 or after 2038)
    optional<LocalTime_> CLibraryLocalTime_ (const Date& date, const optional<TimeOfDay>& tod)
    {
        ::tm t    = Date2TM_ (date, tod);
        t.tm_wday = -1; // mktime sets it only on success - (time_t)-1 is also a valid result
        (void)::mktime (&t);
        if (t.tm_wday == -1) {
            return nullopt;
        }
        return LocalTime_{static_cast<Timezone::BiasInMinutesFromUTCType> (t.tm_gmtoff / 60), t.tm_isdst > 0};
    }

    // the C library's offset of local time from UTC, in seconds, at a moment given as a UTC date and time (localtime_r) -
    // nullopt for one it cannot convert
    optional<long> CLibraryLocalTimeOffsetAtUTC_ (const Date& date, const optional<TimeOfDay>& tod)
    {
        time_t t = chrono::system_clock::to_time_t (chrono::sys_days{date.As<chrono::year_month_day> ()} +
                                                    chrono::seconds{tod ? tod->GetAsSecondsCount () : 0});
        ::tm   local{};
        if (::localtime_r (&t, &local) == nullptr) {
            return nullopt;
        }
        return local.tm_gmtoff;
    }

    /*
     *  The hours this thread converted lately - each with its answer from CONVERT, the C library's conversion of a date and
     *  time in that hour (a local hour's by mktime, or a UTC hour's by localtime_r), where that is the same all through the
     *  hour.
     *
     *  The C library's conversions take a lock all threads share (glibc's and macOS's, for the time zone), and with TZ unset
     *  glibc's mktime checks /etc/localtime each call - so many conversions (comparing local times with UTC ones; reading the
     *  time with DateTime::Now ()) are slow, and the more threads make them, the slower each. But a time zone's rules change at
     *  most once in an hour, so where the hour's first and last seconds agree, every time between does. An hour is checked so
     *  when converted a second time: one converted only once costs a single conversion, as with no cache.
     *
     *  The hours are kept for the value TZ had - a change to it empties the cache, and calls tzset, so that localtime_r (which
     *  need not, as mktime must) reads it too - and for a second at most, so a change to the system's time zone
     *  (/etc/localtime) takes effect within a second. Trivially destructible, so a thread can still use it while its other
     *  thread_locals are destroyed.
     */
    template <typename VALUE, optional<VALUE> (*CONVERT) (const Date&, const optional<TimeOfDay>&)>
    class RecentHours_ {
    public:
        // the answer for the date and time, if this thread converted its hour lately (and it is the same through the hour) -
        // else nullopt, for CONVERT to find
        optional<VALUE> Lookup (const Date& date, const optional<TimeOfDay>& tod)
        {
            const char* tz = ::getenv ("TZ");
            if (tz != nullptr and ::strlen (tz) >= size (fTZ_)) [[unlikely]] {
                return nullopt; // too long to keep: this TZ is not cached
            }
            if ((tz == nullptr) != fTZUnset_ or (tz != nullptr and ::strcmp (tz, fTZ_) != 0)) [[unlikely]] {
                ::tzset ();
                fHours_   = {};
                fTZUnset_ = tz == nullptr;
                (void)::strcpy (fTZ_, tz == nullptr ? "" : tz);
            }
            const auto    now  = chrono::steady_clock::now ();
            const uint8_t hour = static_cast<uint8_t> (tod ? tod->GetAsSecondsCount () / (60 * 60) : 0);
            for (optional<Hour_>& h : fHours_) {
                if (h and h->fDate == date and h->fHour == hour) {
                    if (now - h->fSince >= 1s) {
                        h = Hour_{date, hour, Hour_::eSeenOnce, {}, now}; // too old to trust: start again
                        return nullopt;
                    }
                    if (h->fState == Hour_::eSeenOnce) {
                        optional<VALUE> first = CONVERT (date, TimeOfDay{hour, 0, 0});
                        optional<VALUE> last  = CONVERT (date, TimeOfDay{hour, 59, 59});
                        h->fState             = first and first == last ? Hour_::eSame : Hour_::eChanges;
                        h->fValue             = first.value_or (VALUE{});
                    }
                    return h->fState == Hour_::eSame ? optional<VALUE>{h->fValue} : nullopt;
                }
            }
            fHours_[fNext_] = Hour_{date, hour, Hour_::eSeenOnce, {}, now};
            fNext_          = (fNext_ + 1) % size (fHours_);
            return nullopt;
        }

    private:
        struct Hour_ {
            Date    fDate;
            uint8_t fHour;
            enum : uint8_t {
                eSeenOnce,
                eSame,
                eChanges
            } fState;
            VALUE                            fValue; // where eSame
            chrono::steady_clock::time_point fSince;
        };
        char                      fTZ_[128]{}; // TZ's value when these hours were converted ("" while it is unset)
        bool                      fTZUnset_{};
        array<optional<Hour_>, 4> fHours_{};
        size_t                    fNext_{};
    };
    thread_local RecentHours_<LocalTime_, CLibraryLocalTime_>      tLocalHours_; // by local hour
    thread_local RecentHours_<long, CLibraryLocalTimeOffsetAtUTC_> tUTCHours_;   // by UTC hour
    static_assert (is_trivially_destructible_v<decltype (tLocalHours_)> and is_trivially_destructible_v<decltype (tUTCHours_)>);
#endif

    LocalTime_ GetLocalTime_ (const Date& date, const optional<TimeOfDay>& tod)
    {
#if qStroika_Platform_POSIX
        if (optional<LocalTime_> r = tLocalHours_.Lookup (date, tod)) {
            return *r;
        }
        if (optional<LocalTime_> r = CLibraryLocalTime_ (date, tod)) {
            return *r;
        }
        // a time the C library cannot convert (with a 32-bit time_t, one before 1901 or after 2038): standard time, by this year's rules
        return {GetThisYearsBiases_ ().fStandardTime, false};
#elif qStroika_Platform_Windows
        ::DYNAMIC_TIME_ZONE_INFORMATION zone{};
        (void)::GetDynamicTimeZoneInformation (&zone);
        int                     year = static_cast<int> (date.GetYear ());
        ::TIME_ZONE_INFORMATION thatYears{};
        if (1601 <= year and year <= 30827 and ::GetTimeZoneInformationForYear (static_cast<::USHORT> (year), &zone, &thatYears)) {
            ::SYSTEMTIME local = DateTime{date, tod, Timezone::kUTC}.As<::SYSTEMTIME> (); // its fields, unconverted
            ::SYSTEMTIME utc{};
            if (::TzSpecificLocalTimeToSystemTime (&thatYears, &local, &utc)) {
                // both read as plain clock values - both in UTC, so nothing converted - so their difference is plain arithmetic
                auto bias =
                    static_cast<Timezone::BiasInMinutesFromUTCType> ((DateTime{local, Timezone::kUTC} - DateTime{utc, Timezone::kUTC}).count () / 60);
                return {bias, bias != -(thatYears.Bias + thatYears.StandardBias)};
            }
        }
        // a year Windows has no rules for (a SYSTEMTIME's are 1601-30827): standard time, by today's rules
        return {static_cast<Timezone::BiasInMinutesFromUTCType> (-(zone.Bias + zone.StandardBias)), false};
#endif
    }
}

/*
 ********************************************************************************
 ******************** Time::Private_::GetLocalTimeOffsetAtUTC_ ******************
 ********************************************************************************
 */

optional<int> Time::Private_::GetLocalTimeOffsetAtUTC_ (const Date& utcDate, const TimeOfDay& utcTimeOfDay)
{
#if qStroika_Platform_POSIX
    if (optional<long> r = tUTCHours_.Lookup (utcDate, utcTimeOfDay)) {
        return static_cast<int> (*r);
    }
    if (optional<long> r = CLibraryLocalTimeOffsetAtUTC_ (utcDate, utcTimeOfDay)) {
        return static_cast<int> (*r);
    }
#elif qStroika_Platform_Windows
    int year = static_cast<int> (utcDate.GetYear ());
    if (1601 <= year and year <= 30827) {
        ::DYNAMIC_TIME_ZONE_INFORMATION zone{};
        (void)::GetDynamicTimeZoneInformation (&zone);
        ::SYSTEMTIME utc = DateTime{utcDate, utcTimeOfDay, Timezone::kUTC}.As<::SYSTEMTIME> (); // its fields, unconverted
        ::SYSTEMTIME local{};
        if (::SystemTimeToTzSpecificLocalTimeEx (&zone, &utc, &local)) {
            // both read as plain clock values - both in UTC, so nothing converted - so their difference is plain arithmetic
            return static_cast<int> ((DateTime{local, Timezone::kUTC} - DateTime{utc, Timezone::kUTC}).count ());
        }
    }
#endif
    return nullopt;
}

/*
 ********************************************************************************
 ********************************* Time::Timezone *******************************
 ********************************************************************************
 */

optional<Timezone> Timezone::ParseTimezoneOffsetString (const char* tzStr)
{
    RequireNotNull (tzStr);
    if (*tzStr == '\0') {
        return nullopt;
    }
    else {
        int         tzHr    = 0;
        int         tzMn    = 0;
        const char* tStrPtr = tzStr;
        bool        isNeg   = (*tStrPtr == '-');
        if (*tStrPtr == '+' or *tStrPtr == '-') {
            ++tStrPtr;
        }
        DISABLE_COMPILER_MSC_WARNING_START (4996) // MSVC SILLY WARNING ABOUT USING sscanf_s
        int nTZItems = ::sscanf (tStrPtr, "%2d%2d", &tzHr, &tzMn);
        if (nTZItems == 1) {
            nTZItems = ::sscanf (tStrPtr, "%2d:%2d", &tzHr, &tzMn);
        }
        DISABLE_COMPILER_MSC_WARNING_END (4996)
        if (nTZItems == 2) {
            int16_t n = (isNeg ? -1 : 1) * static_cast<int16_t> (tzHr * 60 + tzMn);
            return Timezone{n, DataExchange::ValidationStrategy::eThrow};
        }
        static const Execution::Exception<runtime_error> kException_{"invalid timezone offset"sv};
        Execution::Throw (kException_);
    }
}

optional<Timezone> Timezone::ParseTimezoneOffsetString (const wchar_t* tzStr)
{
    RequireNotNull (tzStr);
    if (*tzStr == '\0') {
        return nullopt;
    }
    else {
        int            tzHr    = 0;
        int            tzMn    = 0;
        const wchar_t* tStrPtr = tzStr;
        bool           isNeg   = (*tStrPtr == '-');
        if (*tStrPtr == '+' or *tStrPtr == '-') {
            ++tStrPtr;
        }
        DISABLE_COMPILER_MSC_WARNING_START (4996) // MSVC SILLY WARNING ABOUT USING swscanf_s
        int nTZItems = ::swscanf (tStrPtr, L"%2d%2d", &tzHr, &tzMn);
        if (nTZItems == 1) {
            nTZItems = ::swscanf (tStrPtr, L"%2d:%2d", &tzHr, &tzMn);
        }
        DISABLE_COMPILER_MSC_WARNING_END (4996)
        if (nTZItems == 2) {
            int16_t n = (isNeg ? -1 : 1) * static_cast<int16_t> (tzHr * 60 + tzMn);
            return Timezone{n, DataExchange::ValidationStrategy::eThrow};
        }
        static const Execution::Exception<runtime_error> kException_{"invalid timezone offset"sv};
        Execution::Throw (kException_);
    }
}

optional<Timezone> Timezone::ParseTimezoneOffsetString (const Characters::String& tzStr)
{
    return ParseTimezoneOffsetString (tzStr.As<wstring> ().c_str ());
}

String Timezone::AsHHMM (const Date& date, const TimeOfDay& tod, bool insertColon) const
{
    int          minutes    = GetBiasInMinutesFromUTC (date, tod);
    bool         isNeg      = minutes < 0;
    unsigned int nMinOffset = abs (minutes);
    return "{}{:02}{}{:02}"_f(isNeg ? L"-" : L"+", nMinOffset / 60, insertColon ? L":" : L"", nMinOffset % 60);
}

String Timezone::AsRFC1123 (const Date& date, const TimeOfDay& tod) const
{
    return AsRFC1123_ (GetBiasInMinutesFromUTC (date, tod));
}

String Timezone::AsRFC1123_ (BiasInMinutesFromUTCType minutes)
{
    if (minutes == 0) {
        static const String kUTC_ = "GMT"sv; // UT or GMT for UTC in  https://tools.ietf.org/html/rfc822#section-5
        return kUTC_;
    }
    unsigned int nMinOffset = abs (minutes);
    return "{}{:02}{:02}"_f(minutes < 0 ? L"-" : L"+", nMinOffset / 60, nMinOffset % 60); // as AsHHMM, without its colon
}

Timezone::BiasInMinutesFromUTCType Timezone::GetBiasInMinutesFromUTC (const Date& date, const TimeOfDay& tod) const
{
    return GetBiasInMinutesFromUTC_ (date, tod, false);
}

Timezone::BiasInMinutesFromUTCType Timezone::GetBiasInMinutesFromUTC_ (const Date& date, const TimeOfDay& tod, bool laterPass) const
{
    switch (fTZ_) {
        case TZ_::eUTC:
            return 0;
        case TZ_::eFixedOffsetBias:
            Ensure (kBiasInMinutesFromUTCTypeValidRange.Contains (fBiasOrZone_));
            return fBiasOrZone_;
        case TZ_::eLocalTime: {
            auto result = GetLocalTime_ (date, tod).fBiasInMinutesFromUTC;
            Ensure (kBiasInMinutesFromUTCTypeValidRange.Contains (result));
            return result;
        }
        case TZ_::eNamed:
            // where daylight saving time changes: for a time the clock shows twice, the first's offset (laterPass: the second's);
            // for one it skips, the offset before the change, as though the clock had not yet changed
            return static_cast<BiasInMinutesFromUTCType> (
                chrono::duration_cast<chrono::minutes> (tRecentSpans_.AtLocal (fBiasOrZone_, SinceEpoch_ (date, tod), laterPass).fOffset).count ());
        default:
            AssertNotReached ();
            return 0;
    }
}

Timezone::BiasInMinutesFromUTCType Timezone::GetBiasInMinutesAtUTC_ (const Date& utcDate, const TimeOfDay& utcTimeOfDay) const
{
    switch (fTZ_) {
        case TZ_::eLocalTime:
            if (optional<int> r = Private_::GetLocalTimeOffsetAtUTC_ (utcDate, utcTimeOfDay)) {
                return static_cast<BiasInMinutesFromUTCType> (*r / 60);
            }
            // the platform cannot say (@see GetLocalTimeOffsetAtUTC_): the offset at these UTC fields read as local time - wrong
            // only near a daylight saving change
            return GetBiasInMinutesFromUTC (utcDate, utcTimeOfDay);
        case TZ_::eNamed:
            return static_cast<BiasInMinutesFromUTCType> (
                chrono::duration_cast<chrono::minutes> (tRecentSpans_.AtUTC (fBiasOrZone_, SinceEpoch_ (utcDate, utcTimeOfDay)).fOffset).count ());
        default:
            return GetBiasInMinutesFromUTC (utcDate, utcTimeOfDay); // UTC, or a fixed offset: the same at every moment
    }
}

optional<bool> Timezone::IsDaylightSavingsTime (const Date& date, const optional<TimeOfDay>& tod)
{
    return IsDaylightSavingsTime_ (date, tod, false);
}

optional<bool> Timezone::IsDaylightSavingsTime_ (const Date& date, const optional<TimeOfDay>& tod, bool laterPass) const
{
    if (fTZ_ == TZ_::eLocalTime) {
        return GetLocalTime_ (date, tod).fDaylightSavingsTime;
    }
    if (fTZ_ == TZ_::eNamed) {
        return tRecentSpans_.AtLocal (fBiasOrZone_, SinceEpoch_ (date, tod.value_or (TimeOfDay{0})), laterPass).fSave != chrono::minutes{0};
    }
    return nullopt; // UTC, or a fixed offset: no daylight saving time to be in or not
}

Common::StdCompat::expected<Timezone, DataExchange::BadFormatException> Timezone::ParseQuietly (const String& name)
{
    try {
        return Timezone{TZ_::eNamed, IndexOf_ (Database_ ().locate_zone (name.AsUTF8<string> ()))};
    }
    catch (...) {
        // no zone of that name - or the zone files missing
    }
    return Common::StdCompat::unexpected<DataExchange::BadFormatException>{
        DataExchange::BadFormatException{"no time zone named {} in the time zone database"_f(name)}};
}

optional<Timezone> Timezone::GetCurrentNamed_ ()
{
#if qStroika_HasComponent_HinnantDate
    if (sHinnantDatabaseGone_) [[unlikely]] {
        return nullopt; // the program exiting, its database destroyed: local time by its offset (@see Database_)
    }
#endif
    /*
     *  Asked of the database again (it reads the system's setting: a file, or the registry) after a second at most, in case
     *  the setting changed - and, on POSIX, whenever TZ changes. Trivially destructible, so a thread can still use it while
     *  its other thread_locals are destroyed.
     */
    struct Recent_ {
        char                             fTZ[128]; // TZ's value when asked ("" while unset) - POSIX only
        bool                             fTZUnset;
        bool                             fValid;
        optional<Timezone>               fZone;
        chrono::steady_clock::time_point fAsOf;
    };
    static thread_local Recent_ tRecent_{};
    const auto                  now = chrono::steady_clock::now ();
#if qStroika_Platform_POSIX
    const char* tz     = ::getenv ("TZ");
    bool        sameTZ = (tz == nullptr) == tRecent_.fTZUnset and (tz == nullptr or ::strcmp (tz, tRecent_.fTZ) == 0);
#else
    constexpr bool sameTZ = true;
#endif
    if (tRecent_.fValid and sameTZ and now - tRecent_.fAsOf < chrono::seconds{1}) {
        return tRecent_.fZone;
    }
    optional<Timezone> result;
    try {
#if qStroika_Platform_POSIX
        // TZ, where set, as the C library reads it: the zone it names (with or without a leading ':'), or UTC where it is empty.
        // std::chrono::current_zone () (libstdc++, as of 16) does not look at TZ - it names /etc/localtime's zone
        if (tz != nullptr) {
            string_view name{tz};
            if (name.starts_with (':')) {
                name.remove_prefix (1);
            }
            result = name.empty () ? kUTC : Timezone{TZ_::eNamed, IndexOf_ (Database_ ().locate_zone (string{name}))};
        }
        else {
            result = Timezone{TZ_::eNamed, IndexOf_ (Database_ ().current_zone ())};
        }
#else
        result = Timezone{TZ_::eNamed, IndexOf_ (Database_ ().current_zone ())};
#endif
    }
    catch (...) {
        // no zone of that name - TZ a POSIX rule string, say - or the zone files missing: no name for the machine's zone
    }
    /*
     *  The name is trusted only where its zone agrees with local time as Stroika has it (on POSIX, the C library's; on Windows,
     *  Windows' own setting) - now, and half a year from now, so in daylight saving time too. A name can say otherwise: a
     *  container whose /etc/localtime names Etc/UTC but holds another zone's rules (which the C library reads); on Windows, a
     *  zone ICU maps Windows' setting to, but with automatic daylight saving time turned off there. Where it does not, local
     *  time is resolved to its offset instead.
     */
    auto agreesWithLocalTime = [] (const Timezone& named) {
        const time_t now = ::time (nullptr);
        for (time_t t : {now, now + 182 * 24 * 60 * 60}) {
            DateTime  utc{t};
            TimeOfDay tod = Memory::NullCoalesce (utc.GetTimeOfDay (), TimeOfDay{0});
            if (optional<int> localOffset = Private_::GetLocalTimeOffsetAtUTC_ (utc.GetDate (), tod)) {
                if (60 * named.GetBiasInMinutesAtUTC_ (utc.GetDate (), tod) != *localOffset) {
                    return false;
                }
            }
        }
        return true;
    };
    if (result and result->IsNamed_ () and not agreesWithLocalTime (*result)) {
        result = nullopt;
    }
    tRecent_.fZone  = result;
    tRecent_.fAsOf  = now;
    tRecent_.fValid = true;
#if qStroika_Platform_POSIX
    tRecent_.fTZUnset = tz == nullptr;
    if (tz != nullptr and ::strlen (tz) >= size (tRecent_.fTZ)) {
        tRecent_.fValid = false; // too long to keep: asked again next time
    }
    else {
        (void)::strcpy (tRecent_.fTZ, tz == nullptr ? "" : tz);
    }
#endif
    return result;
}

optional<String> Timezone::GetName () const
{
    if (fTZ_ == TZ_::eNamed) {
        return String::FromUTF8 (string{ZoneAt_ (fBiasOrZone_)->name ()});
    }
    return nullopt;
}

Timezone::Timezone (const Common::StdCompat::time_zone* zone)
    : Timezone{TZ_::eNamed, IndexOf_ (zone)}
{
}

const Common::StdCompat::time_zone* Timezone::AsTimeZone_ () const
{
    if (optional<const Common::StdCompat::time_zone*> zone = AsTimeZoneQuietly_ ()) [[likely]] {
        return *zone;
    }
    if (fTZ_ == TZ_::eLocalTime) {
        Execution::Throw (Execution::Exception<domain_error>{"the time zone database has no name for the machine's time zone"sv});
    }
    Execution::Throw (Execution::Exception<domain_error>{"a fixed offset from UTC is no zone of the time zone database"sv});
}

optional<const Common::StdCompat::time_zone*> Timezone::AsTimeZoneQuietly_ () const
{
    switch (fTZ_) {
        case TZ_::eNamed:
            return ZoneAt_ (fBiasOrZone_);
        case TZ_::eUTC:
            return Database_ ().locate_zone ("UTC");
        case TZ_::eLocalTime:
            if (optional<Timezone> named = GetCurrentNamed_ ()) {
                return named->AsTimeZoneQuietly_ ();
            }
            return nullopt; // the database has no name for the machine's zone
        default:
            return nullopt; // a fixed offset
    }
}

Characters::String Timezone::ToString () const
{
    // This format is just comsetic and for information (debugging) purposes, and follows no standards
    static const String kUTC_{"UTC"sv};
    static const String kLocaltime_{"localtime"sv};
    switch (fTZ_) {
        case TZ_::eUTC:
            return kUTC_;
        case TZ_::eFixedOffsetBias: {
            Ensure (kBiasInMinutesFromUTCTypeValidRange.Contains (fBiasOrZone_));
            bool         isNeg      = fBiasOrZone_ < 0;
            unsigned int nMinOffset = abs (fBiasOrZone_);
            return "{}{:02}:{:02}"_f(isNeg ? L"-" : L"+", nMinOffset / 60, nMinOffset % 60);
        } break;
        case TZ_::eLocalTime: {
            return kLocaltime_;
        } break;
        case TZ_::eNamed: {
            return *GetName ();
        } break;
        default:
            AssertNotReached ();
            return String{};
    }
}

/*
 ********************************************************************************
 ********************** Time::GetCurrentLocaleTimezoneInfo **********************
 ********************************************************************************
 */

TimeZoneInformationType Time::GetCurrentLocaleTimezoneInfo ()
{
    TimeZoneInformationType result;
#if qStroika_Platform_POSIX
    try {
        result.fID = Streams::BinaryToText::Reader::New (IO::FileSystem::FileInputStream::New ("/etc/timezone"sv)).ReadAll ().Trim ();
    }
    catch (...) {
        DbgTrace ("Ignoring missing ID from /etc/timezone"_f);
    }
    if (not result.fID.has_value ()) {
        // We could look to see if /etc/localtime is a symlink or a copy of any named file from /usr/share/zoneinfo, but
        // hope thats not needed!
    }
    ThisYearsBiases_ biases = GetThisYearsBiases_ (); // first: it calls mktime, which sets tzname (as tzset does)
    // @see http://pubs.opengroup.org/onlinepubs/7908799/xsh/tzset.html
    result.fStandardTime.fAbbreviation                = String::FromNarrowSDKString (tzname[0]);
    result.fStandardTime.fName                        = String::FromNarrowSDKString (tzname[0]);
    result.fStandardTime.fBiasInMinutesFromUTC        = biases.fStandardTime;
    result.fDaylightSavingsTime.fAbbreviation         = String::FromNarrowSDKString (tzname[1]);
    result.fDaylightSavingsTime.fName                 = String::FromNarrowSDKString (tzname[1]);
    result.fDaylightSavingsTime.fBiasInMinutesFromUTC = biases.fDaylightSavingsTime;
#elif qStroika_Platform_Windows
    using Common::KeyValuePair;
    using Containers::Mapping;
    // Table from Stering around 2015-05-01
    static const Mapping<String, String> kWinDoze2OlsonName_ = {
        KeyValuePair<String, String>{"Afghanistan Standard Time"sv, "Asia/Kabul"sv},
        KeyValuePair<String, String>{"Alaskan Standard Time"sv, "America/Juneau"sv},
        KeyValuePair<String, String>{"Arab Standard Time"sv, "Asia/Riyadh"sv},
        KeyValuePair<String, String>{"Arabian Standard Time"sv, "Asia/Muscat"sv},
        KeyValuePair<String, String>{"Arabic Standard Time"sv, "Asia/Baghdad"sv},
        KeyValuePair<String, String>{"Argentina Standard Time"sv, "America/Rosario"sv},
        KeyValuePair<String, String>{"Atlantic Standard Time"sv, "America/Halifax"sv},
        KeyValuePair<String, String>{"AUS Central Standard Time"sv, "Australia/Darwin"sv},
        KeyValuePair<String, String>{"AUS Eastern Standard Time"sv, "Australia/Sydney"sv},
        KeyValuePair<String, String>{"Azerbaijan Standard Time"sv, "Asia/Baku"sv},
        KeyValuePair<String, String>{"Azores Standard Time"sv, "Atlantic/Azores"sv},
        KeyValuePair<String, String>{"Bahia Standard Time"sv, "America/Maceio"sv},
        KeyValuePair<String, String>{"Bangladesh Standard Time"sv, "Asia/Dhaka"sv},
        KeyValuePair<String, String>{"Canada Central Standard Time"sv, "America/Swift_Current"sv},
        KeyValuePair<String, String>{"Cape Verde Standard Time"sv, "Atlantic/Cape_Verde"sv},
        KeyValuePair<String, String>{"Caucasus Standard Time"sv, "Asia/Yerevan"sv},
        KeyValuePair<String, String>{"Cen. Australia Standard Time"sv, "Australia/Adelaide"sv},
        KeyValuePair<String, String>{"Central America Standard Time"sv, "America/Tegucigalpa"sv},
        KeyValuePair<String, String>{"Central Asia Standard Time"sv, "Asia/Almaty"sv},
        KeyValuePair<String, String>{"Central Brazilian Standard Time"sv, "America/Cuiaba"sv},
        KeyValuePair<String, String>{"Central Europe Standard Time"sv, "Europe/Prague"sv},
        KeyValuePair<String, String>{"Central European Standard Time"sv, "Europe/Skopje"sv},
        KeyValuePair<String, String>{"Central Pacific Standard Time"sv, "Pacific/Guadalcanal"sv},
        KeyValuePair<String, String>{"Central Standard Time"sv, "America/Chicago"sv},
        KeyValuePair<String, String>{"Central Standard Time (Mexico)"sv, "America/Monterrey"sv},
        KeyValuePair<String, String>{"China Standard Time"sv, "Asia/Urumqi"sv},
        KeyValuePair<String, String>{"E. Africa Standard Time"sv, "Africa/Nairobi"sv},
        KeyValuePair<String, String>{"E. Australia Standard Time"sv, "Australia/Brisbane"sv},
        KeyValuePair<String, String>{"E. Europe Standard Time"sv, "Europe/Bucharest"sv},
        KeyValuePair<String, String>{"E. South America Standard Time"sv, "America/Sao_Paulo"sv},
        KeyValuePair<String, String>{"Eastern Standard Time"sv, "America/New_York"sv},
        KeyValuePair<String, String>{"Egypt Standard Time"sv, "Africa/Cairo"sv},
        KeyValuePair<String, String>{"Ekaterinburg Standard Time"sv, "Asia/Yekaterinburg"sv},
        KeyValuePair<String, String>{"Fiji Standard Time"sv, "Pacific/Fiji"sv},
        KeyValuePair<String, String>{"FLE Standard Time"sv, "Europe/Helsinki"sv},
        KeyValuePair<String, String>{"Georgian Standard Time"sv, "Asia/Tbilisi"sv},
        KeyValuePair<String, String>{"GMT Standard Time"sv, "Europe/London"sv},
        KeyValuePair<String, String>{"Greenland Standard Time"sv, "America/Godthab"sv},
        KeyValuePair<String, String>{"Greenwich Standard Time"sv, "Atlantic/Reykjavik"sv},
        KeyValuePair<String, String>{"GTB Standard Time"sv, "Europe/Bucharest"sv},
        KeyValuePair<String, String>{"Hawaiian Standard Time"sv, "Pacific/Honolulu"sv},
        KeyValuePair<String, String>{"India Standard Time"sv, "Asia/Calcutta"sv},
        KeyValuePair<String, String>{"Iran Standard Time"sv, "Asia/Tehran"sv},
        KeyValuePair<String, String>{"Jerusalem Standard Time"sv, "Asia/Jerusalem"sv},
        KeyValuePair<String, String>{"Jordan Standard Time"sv, "Asia/Amman"sv},
        KeyValuePair<String, String>{"Kaliningrad Standard Time"sv, "Europe/Kaliningrad"sv},
        KeyValuePair<String, String>{"Korea Standard Time"sv, "Asia/Seoul"sv},
        KeyValuePair<String, String>{"Libya Standard Time"sv, "Africa/Tripoli"sv},
        KeyValuePair<String, String>{"Magadan Standard Time"sv, "Asia/Magadan"sv},
        KeyValuePair<String, String>{"Mauritius Standard Time"sv, "Indian/Mauritius"sv},
        KeyValuePair<String, String>{"Middle East Standard Time"sv, "Asia/Beirut"sv},
        KeyValuePair<String, String>{"Montevideo Standard Time"sv, "America/Montevideo"sv},
        KeyValuePair<String, String>{"Morocco Standard Time"sv, "Africa/Casablanca"sv},
        KeyValuePair<String, String>{"Mountain Standard Time"sv, "America/Denver"sv},
        KeyValuePair<String, String>{"Mountain Standard Time (Mexico)"sv, "America/Mazatlan"sv},
        KeyValuePair<String, String>{"Myanmar Standard Time"sv, "Asia/Rangoon"sv},
        KeyValuePair<String, String>{"N. Central Asia Standard Time"sv, "Asia/Novosibirsk"sv},
        KeyValuePair<String, String>{"Namibia Standard Time"sv, "Africa/Windhoek"sv},
        KeyValuePair<String, String>{"Nepal Standard Time"sv, "Asia/Katmandu"sv},
        KeyValuePair<String, String>{"New Zealand Standard Time"sv, "Pacific/Auckland"sv},
        KeyValuePair<String, String>{"Newfoundland Standard Time"sv, "America/St_Johns"sv},
        KeyValuePair<String, String>{"North Asia East Standard Time"sv, "Asia/Irkutsk"sv},
        KeyValuePair<String, String>{"North Asia Standard Time"sv, "Asia/Krasnoyarsk"sv},
        KeyValuePair<String, String>{"Pacific SA Standard Time"sv, "America/Santiago"sv},
        KeyValuePair<String, String>{"Pacific Standard Time"sv, "America/Los_Angeles"sv},
        KeyValuePair<String, String>{"Pacific Standard Time (Mexico)"sv, "America/Tijuana"sv},
        KeyValuePair<String, String>{"Pakistan Standard Time"sv, "Asia/Karachi"sv},
        KeyValuePair<String, String>{"Paraguay Standard Time"sv, "America/Asuncion"sv},
        KeyValuePair<String, String>{"Romance Standard Time"sv, "Europe/Paris"sv},
        KeyValuePair<String, String>{"Russian Standard Time"sv, "Europe/Moscow"sv},
        KeyValuePair<String, String>{"SA Eastern Standard Time"sv, "America/Cayenne"sv},
        KeyValuePair<String, String>{"SA Pacific Standard Time"sv, "America/Lima"sv},
        KeyValuePair<String, String>{"SA Western Standard Time"sv, "America/La_Paz"sv},
        KeyValuePair<String, String>{"SE Asia Standard Time"sv, "Asia/Jakarta"sv},
        KeyValuePair<String, String>{"Malay Peninsula Standard Time"sv, "Asia/Singapore"sv},
        KeyValuePair<String, String>{"South Africa Standard Time"sv, "Africa/Harare"sv},
        KeyValuePair<String, String>{"Syria Standard Time"sv, "Asia/Damascus"sv},
        KeyValuePair<String, String>{"Taipei Standard Time"sv, "Asia/Taipei"sv},
        KeyValuePair<String, String>{"Tasmania Standard Time"sv, "Australia/Hobart"sv},
        KeyValuePair<String, String>{"Tokyo Standard Time"sv, "Asia/Tokyo"sv},
        KeyValuePair<String, String>{"Tonga Standard Time"sv, "Pacific/Tongatapu"sv},
        KeyValuePair<String, String>{"Turkey Standard Time"sv, "Asia/Istanbul"sv},
        KeyValuePair<String, String>{"Ulaanbaatar Standard Time"sv, "Asia/Ulaanbaatar"sv},
        KeyValuePair<String, String>{"US Eastern Standard Time"sv, "America/Indianapolis"sv},
        KeyValuePair<String, String>{"US Mountain Standard Time"sv, "America/Denver"sv},
        KeyValuePair<String, String>{"Venezuela Standard Time"sv, "America/Caracas"sv},
        KeyValuePair<String, String>{"Vladivostok Standard Time"sv, "Asia/Vladivostok"sv},
        KeyValuePair<String, String>{"W. Australia Standard Time"sv, "Australia/Perth"sv},
        KeyValuePair<String, String>{"W. Central Africa Standard Time"sv, "Africa/Brazzaville"sv},
        KeyValuePair<String, String>{"W. Europe Standard Time"sv, "Europe/Vienna"sv},
        KeyValuePair<String, String>{"West Asia Standard Time"sv, "Asia/Tashkent"sv},
        KeyValuePair<String, String>{"West Pacific Standard Time"sv, "Pacific/Port_Moresby"sv},
        KeyValuePair<String, String>{"Yakutsk Standard Time"sv, "Asia/Yakutsk"sv},
    };
    TIME_ZONE_INFORMATION tzInfo{};
    (void)::GetTimeZoneInformation (&tzInfo);
    result.fStandardTime.fAbbreviation                = String{tzInfo.StandardName};
    result.fStandardTime.fName                        = String{tzInfo.StandardName};
    result.fStandardTime.fBiasInMinutesFromUTC        = -(tzInfo.StandardBias + tzInfo.Bias);
    result.fDaylightSavingsTime.fAbbreviation         = String{tzInfo.DaylightName};
    result.fDaylightSavingsTime.fName                 = String{tzInfo.DaylightName};
    result.fDaylightSavingsTime.fBiasInMinutesFromUTC = -(tzInfo.DaylightBias + tzInfo.Bias);
    result.fID                                        = kWinDoze2OlsonName_.LookupValue (tzInfo.StandardName, tzInfo.StandardName);
#else
    AssertNotImplemented ();
#endif
    return result;
}
