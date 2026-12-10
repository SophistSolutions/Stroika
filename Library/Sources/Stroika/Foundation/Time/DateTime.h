/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#ifndef _Stroika_Foundation_Time_DateTime_h_
#define _Stroika_Foundation_Time_DateTime_h_ 1

#include "Stroika/Foundation/StroikaPreComp.h"

#include <climits>
#include <compare>
#include <ctime>
#include <locale>
#include <string>

#if qStroika_Platform_Windows
#include <Windows.h>
#endif

#include "Stroika/Foundation/Characters/String.h"
#include "Stroika/Foundation/Common/Common.h"
#include "Stroika/Foundation/Common/Enumeration.h"
#include "Stroika/Foundation/Math/Common.h"
#include "Stroika/Foundation/Time/Common.h"
#include "Stroika/Foundation/Time/Date.h"
#include "Stroika/Foundation/Time/TimeOfDay.h"
#include "Stroika/Foundation/Time/Timezone.h"
#include "Stroika/Foundation/Traversal/Range.h"

/**
 *  \file
 *
 *  \note Code-Status:  <a href="Code-Status.md#Release">Release</a>
 *
 * TODO:
 *      @todo - https://github.com/SophistSolutions/Stroika/issues/806 (STK-671) - DateTime::Format and Parse () incorrectly handle the format strings %z and %Z (sort of)
 *
 *      @todo   Support various 64bit int (epoch time) types - even if time_t is 32-bit (such as on AIX).
 *              Be careful about overflow in underlying types like Date and TimeOfDay() however.
 *
 *      @todo   I'm not sure eCurrentLocale_WithZerosStripped is a good idea. Not sure if better
 *              to use separate format print arg or???
 *
 *      @todo   Should we PIN or throw OVERFLOW exception on values/requests which are out of range?
 *
 *      @todo   Future directions consider representing as big struct
 *          o   And maybe store cached string reps for common cases as optimization and
 *              store cached second-offset (mutable) for quick compares
 */

namespace Stroika::Foundation::Time {

    using Characters::String;

    class Duration;                // forward declare for Difference ()
    class ZoneNeutralDateTime;     // forward declare for its constructor
    class OptionallyZonedDateTime; // forward declare: it reads text through DateTime's parsers

    namespace Private_ {
        // a time_point of a clock that reads the time - not a local_time, whose local_t (std::chrono's, or HinnantDate's) names no zone
        template <typename T>
        concept IClockTimePoint_ = Common::ITimePoint<T> and not same_as<typename T::clock, chrono::local_t> and
                                   not same_as<typename T::clock, Common::StdCompat::TZDB::local_t>;

        // StdCompat::zoned_time<D>, and its D - which zoned_time does not name (its duration is common_type_t<D, seconds>)
        template <typename T>
        struct IsZonedTime_ : false_type {};
        template <typename DURATION>
        struct IsZonedTime_<Common::StdCompat::zoned_time<DURATION>> : true_type {
            using Duration = DURATION;
        };
        template <typename T>
        concept IZonedTime_ = IsZonedTime_<T>::value;

        // StdCompat::local_time<D> (std::chrono's, or HinnantDate's) - its D is its duration
        template <typename T>
        concept ILocalTime_ = same_as<T, Common::StdCompat::local_time<typename T::duration>>;
    }

    /**
     *  \brief Support for DateTime: the options of its comparers
     */
    namespace DateTimeSupport {

        /**
         *  \brief How DateTime's EqualsComparer and ThreeWayComparer compare two DateTimes in different time zones - in one time
         *         zone, both styles compare the date, then the time of day
         */
        enum class CompareStyle {
            /**
             *  By moment - as if both were converted to UTC (AsUTC ()): 1PM US/Eastern equals 10AM US/Pacific. The default - as
             *  operator<=> and operator== compare.
             */
            eByMoment,

            /**
             *  By what is stored - the date, then the time of day, then the time zone, then (for a reading the clock shows twice, as
             *  daylight saving time ends) which pass - with nothing converted. Cheaper, but between time zones it is not the order
             *  of the moments: 9AM US/Pacific (noon US/Eastern) sorts before 10AM US/Eastern.
             */
            eByMembers,
        };

    }

    /*
     *  Description:
     *
     *      A DateTime is a moment: a date, a time of day, and the time zone they are read in (@see Timezone).
     *
     *      The date and the time zone are required (for no value at all, use optional<DateTime>). The time of day may be
     *      missing, in which case the DateTime holds just a date.
     *
     *      For a date and time that are not in any time zone - like the time a wall clock shows, which does not say what
     *      zone it is in - use ZoneNeutralDateTime. For a date and time that may or may not have a time zone - like text
     *      that may or may not name one - use OptionallyZonedDateTime. (Before Stroika v3.0d26, a DateTime could have no
     *      time zone: Timezone::kUnknown.)
     *
     *  \note   Compared with std::chrono's zoned_time: a zoned_time is a moment (a sys_time) and a named zone to read it in. A
     *          DateTime is a date, a time of day and a time zone, and adds:
     *          o   any Timezone: a fixed offset (-05:00), or local time, too
     *          o   a DateTime without a time of day: a date alone
     *          o   ordering by moment, across zones (a zoned_time has only ==, true only within one zone)
     *          o   text: ISO 8601, RFC 1123 and HTTP dates, and the locale's formats (Format (), Parse ())
     *          o   arithmetic: AddDays (), Add (), Difference ()
     *          o   conversions both ways with the C library's and Windows' times (time_t, struct tm, timespec, SYSTEMTIME)
     *          It converts both ways with std::chrono's types too (any clock's time_point, zoned_time, local_time).
     *
     *  \note   DateTime constructors REQUIRE valid inputs, and any operations which might overflow throw range_error
     *          instead of creating invalid values.
     * 
     *  \note   DateTime is precise to the nanosecond (its TimeOfDay's precision).
     *
     *  \note   A DateTime's time zone is UTC, a fixed offset, or a zone from the time zone database, with its daylight saving
     *          time. One made in local time (Timezone::kLocalTime: Now (), AsLocalTime ())
     *          takes the local time zone of when it was made, and keeps it: so its moment never changes, whatever happens to the
     *          machine's time zone later.
     *
     *  \note   Time zones: handling them is complicated, and not quite portable - what local time is on each platform, and where
     *          Stroika's answer can differ from the C and C++ libraries' (TZ on Windows, say): @see Timezone (Timezone.h).
     *
     *  \note   Formats: kISO8601Format, kRFC1123Format and kHTTPDateFormat are LocaleIndependentFormat values - not strftime-style
     *          format strings, as Date's and TimeOfDay's kISO8601Format are - since an ISO 8601 or RFC 1123 date-time has a time zone, which
     *          std::time_put cannot quite write, nor std::time_get read. So DateTime writes and reads them itself (the
     *          LocaleIndependentFormat overloads of Format, Parse and ParseQuietly); call sites read the same either way -
     *          d.Format (Date::kISO8601Format), dt.Format (DateTime::kISO8601Format).
     *
     *  \note   c++20 clocks - and clock_cast etc.
     *          This class roughly corresponds to system_clock. Sadly - for conversions to / from TickCount () - 
     *          clock_cast doesn't work - https://stackoverflow.com/questions/35282308/convert-between-c11-clocks
     *
     *  \note   \em Thread-Safety   <a href="Thread-Safety.md#C++-Standard-Thread-Safety">C++-Standard-Thread-Safety</a>
     *
     *  \note <a href="Design-Overview.md#Comparisons">Comparisons</a>:
     *        o Standard Stroika Comparison support (operator<=>,operator==, etc).
     *        o operator<=> and operator== compare by moment - as if both were converted to UTC - so 1PM US/Eastern equals 10AM
     *          US/Pacific. DateTimeSupport::CompareStyle says how else DateTime's comparers can compare, and when to.
     *        o The order is weak (weak_ordering): DateTimes that compare equivalent - the same moment - can still differ, in
     *          their time zones, and so in their dates and times of day.
     *
     *  \note Satisfies Concepts:
     *      o   static_assert (totally_ordered<DateTime>);
     *      o   static_assert (three_way_comparable<DateTime, weak_ordering> and not three_way_comparable<DateTime, strong_ordering>);
     */
    class DateTime {
    public:
        /**
         *  \brief A moment: a date and time of day, and the time zone they are read in. The constructors:
         *
         *      DateTime (const Date& date, const optional<TimeOfDay>& timeOfDay, const Timezone& tz)
         *          The date and time of day given, read in tz: it records tz, and does not adjust them for it. To change to
         *          another time zone, use AsUTC (), AsLocalTime () or AsTimezone ().
         *
         *      DateTime (const DateTime& dt, const Date& updateDate), DateTime (const DateTime& dt, const TimeOfDay& updateTOD)
         *          dt, with its date, or its time of day, replaced.
         *
         *      DateTime (const ZoneNeutralDateTime& clockReading, const Timezone& tz = Timezone::kLocalTime)
         *          Its date and time of day, read in tz - by default in local time: the machine's time zone now, which the
         *          DateTime keeps (@see Timezone::kLocalTime).
         *
         *      DateTime (time_t unixEpochTime), DateTime (const timespec& tmTime), and on POSIX DateTime (const timeval& tmTime)
         *          A moment since the UNIX Epoch, in UTC.
         *
         *      DateTime (const tm& tmTime, const Timezone& tz)
         *          A tm carries no time zone (of its own), so say which.
         *
         *      DateTime (const SYSTEMTIME& sysTime, const Timezone& tz), on Windows
         *          A SYSTEMTIME carries no time zone, so say which: Timezone::kLocalTime for GetLocalTime's, Timezone::kUTC for
         *          GetSystemTime's.
         *
         *      DateTime (const FILETIME& fileTime, const Timezone& tz = Timezone::kUTC), on Windows
         *          Most Windows APIs return file times in UTC (or so it appears), so by default a FILETIME is read as UTC.
         *          DateTime{ft}.AsLocalTime () gives it in local time.
         *
         *      DateTime (T timePoint)
         *          A clock's time_point (system_clock's, steady_clock's, ... - not a local_time): its moment, in UTC.
         *
         *      DateTime (const zoned_time<DURATION>& zonedTime)
         *          A zoned_time's moment, in its zone - one of the time zone database's (@see Timezone (const time_zone*)):
         *          AsTimezone gives it, so in the hour daylight saving time's end repeats, the pass that moment is in.
         *
         *      DateTime (const local_time<DURATION>& clockReading, const Timezone& tz = Timezone::kLocalTime)
         *          A local_time - a clock reading, in no zone - read in tz (by default the machine's zone, at that moment): the
         *          same as DateTime{ZoneNeutralDateTime{clockReading}, tz}.
         *
         *  \note All DateTime constructors REQUIRE valid (in range) arguments, except those from a C or OS time (time_t, a
         *        time_point, tm, timespec, timeval, SYSTEMTIME, FILETIME), whose values come from outside the program: they throw a
         *        FormatException (Date's or TimeOfDay's) for one out of range.
         *
         *  \note A DateTime is precise to the nanosecond (its TimeOfDay): a time_point, timespec, timeval or FILETIME keeps its
         *        fraction of a second, to the nanosecond (a floating-point one rounded to the nearest, a finer integral one
         *        truncated), a SYSTEMTIME its milliseconds; a time_t and a tm have none.
         *
         *  \note No default constructor: no date and time is a natural default. For no value, use optional<DateTime>.
         *
         *  \note Every DateTime has a time zone, so a constructor from a date (and time of day), or from a tm, takes one - no
         *        default: for a date and time in none, ZoneNeutralDateTime. (Before Stroika v3.0d26 their time zone defaulted to
         *        none: Timezone::kUnknown.)
         */
        constexpr DateTime (const Date& date, const optional<TimeOfDay>& timeOfDay, const Timezone& tz) noexcept;
        constexpr explicit DateTime (const DateTime& dt, const Date& updateDate) noexcept;     ///< \brief dt, with its date replaced
        constexpr explicit DateTime (const DateTime& dt, const TimeOfDay& updateTOD) noexcept; ///< \brief dt, with its time of day replaced
        explicit DateTime (const ZoneNeutralDateTime& clockReading, const Timezone& tz = Timezone::kLocalTime); ///< \brief its date and time of day, read in tz
        explicit DateTime (time_t unixEpochTime);                   ///< \brief a moment since the UNIX Epoch, in UTC
        explicit DateTime (const ::tm& tmTime, const Timezone& tz); ///< \brief a tm, read in tz
        explicit DateTime (const ::timespec& tmTime);               ///< \brief a moment since the UNIX Epoch, in UTC
#if qStroika_Platform_POSIX
        explicit DateTime (const ::timeval& tmTime); ///< \brief a moment since the UNIX Epoch, in UTC
#elif qStroika_Platform_Windows
        explicit DateTime (const ::SYSTEMTIME& sysTime, const Timezone& tz);                 ///< \brief a SYSTEMTIME, read in tz
        explicit DateTime (const ::FILETIME& fileTime, const Timezone& tz = Timezone::kUTC); ///< \brief a FILETIME, read in tz (by default UTC)
#endif
        template <Private_::IClockTimePoint_ T>
        explicit DateTime (T timePoint); ///< \brief a clock's time_point: its moment, in UTC
        template <typename DURATION>
        explicit DateTime (const Common::StdCompat::zoned_time<DURATION>& zonedTime); ///< \brief a zoned_time's moment, in its zone
        template <typename DURATION>
        explicit DateTime (const Common::StdCompat::local_time<DURATION>& clockReading, const Timezone& tz = Timezone::kLocalTime); ///< \brief a local_time, read in tz
        DateTime ()                                  = delete;
        constexpr DateTime (DateTime&& src) noexcept = default;
        constexpr DateTime (const DateTime& src)     = default;

    public:
        /**
         */
        nonvirtual DateTime& operator= (DateTime&& rhs) noexcept = default;
        nonvirtual DateTime& operator= (const DateTime& rhs)     = default;

    public:
        /**
         *  \brief  A date-time format DateTime writes and reads itself, whatever the locale. Use the constants kISO8601Format,
         *          kRFC1123Format and kHTTPDateFormat - the same values, and documented there.
         */
        enum class LocaleIndependentFormat {
            eISO8601,  ///< \brief the value of kISO8601Format
            eRFC1123,  ///< \brief the value of kRFC1123Format
            eHTTPDate, ///< \brief the value of kHTTPDateFormat
        };
        friend constexpr Common::EnumBounds<LocaleIndependentFormat> EnumBoundsOf (LocaleIndependentFormat)
        {
            return {LocaleIndependentFormat::eISO8601, LocaleIndependentFormat::eHTTPDate};
        }

    public:
        /**
         *  \brief ISO 8601's date-time, as RFC 3339 profiles it - the format to prefer for DateTime data you store or exchange:
         *         simple, readable, its sort order works naturally (alphabetical == by time, for times at one offset whose
         *         fractions of a second are written with the same number of digits), and the date-time of JSON APIs, XML
         *         Schema and most formats designed since. (RFC 1123's lives on in older protocols - HTTP, email - for
         *         compatibility.) It is what Stroika itself writes: a VariantValue - so JSON - holds a DateTime in this format.
         *
         *  Format writes the date, then T and the time (if it has one) - with a fraction of a second where there is one, in 3, 6
         *  or 9 digits (milli, micro or nanoseconds, as needed) - then Z for UTC, or the offset (a date alone has none):
         *      2026-10-05T21:30:00Z
         *      2026-10-05T17:30:00.250-04:00
         *      2026-10-05
         *
         *  Parse takes those, with t or a space in place of the T, a fraction after a '.' or ',' in any number of digits (those
         *  past the ninth dropped), and an offset written -0400 or -04 - or none, which DateTime::Parse reads as local time
         *  (OptionallyZonedDateTime::Parse keeps none: a ZoneNeutralDateTime).
         *
         *  See https://datatracker.ietf.org/doc/html/rfc3339
         */
        static constexpr auto kISO8601Format = LocaleIndependentFormat::eISO8601;

    public:
        /**
         *  \brief RFC 1123's date-time (RFC 822's, with a 4-digit year), as in email. HTTP's dates are a stricter form of it: for
         *         those, use kHTTPDateFormat.
         *
         *  Format writes the names of the day and month in English (whatever the locale), the day of the month in 2 digits, then
         *  GMT for UTC, or the offset:
         *      Sun, 06 Nov 1994 08:49:37 GMT
         *      Tue, 06 Nov 2018 06:25:51 -0800
         *
         *  Parse takes those, and RFC 822's other forms: no day name, a 1-digit day of the month, a 2-digit year (read as the most
         *  recent year with those last digits not more than 50 years ahead), a named zone (UT, EST, PDT ..., or a military
         *  letter), extra spaces, and anything after the zone - as in "Tue, 6 Nov 2018 06:25:51 -0800 (PST)", whose (PST) just
         *  repeats the -0800.
         *
         *  See https://tools.ietf.org/html/rfc1123#5.2.14 and https://tools.ietf.org/html/rfc822#section-5
         */
        static constexpr auto kRFC1123Format = LocaleIndependentFormat::eRFC1123;

    public:
        /**
         *  \brief HTTP's date format (RFC 9110 section 5.6.7's HTTP-date): of its Date, Expires, Last-Modified and
         *         If-Modified-Since headers, and a cookie's Expires.
         *
         *  Format writes the one form an HTTP sender may, IMF-fixdate: kRFC1123Format's, always in GMT, whatever the DateTime's
         *  time zone:
         *      Sun, 06 Nov 1994 08:49:37 GMT
         *
         *  Parse takes anything kRFC1123Format reads, and HTTP's two obsolete forms, as an HTTP recipient must - both in GMT, with
         *  RFC 850's 2-digit year read as kRFC1123Format reads one:
         *      Sunday, 06-Nov-94 08:49:37 GMT      (RFC 850)
         *      Sun Nov  6 08:49:37 1994            (asctime)
         *
         *  See https://www.rfc-editor.org/rfc/rfc9110#section-5.6.7
         */
        static constexpr auto kHTTPDateFormat = LocaleIndependentFormat::eHTTPDate;

    public:
        /**
         *  \note https://en.cppreference.com/w/cpp/locale/time_get/get and https://en.cppreference.com/w/cpp/locale/time_put/put
         */
        static constexpr string_view kLocaleStandardFormat = "%c"sv;

    public:
        /**
         *  \note https://en.cppreference.com/w/cpp/locale/time_get/get and https://en.cppreference.com/w/cpp/locale/time_put/put
         */
        static constexpr string_view kLocaleStandardAlternateFormat = "%Ec"sv;

    public:
        /**
         *  Format patterns defined in:
         *      https://en.cppreference.com/w/cpp/locale/time_get/get
         *      https://en.cppreference.com/w/cpp/locale/time_put/put
         *
         *  The default is locale-dependent DATE format followed by space and locale-dependent TIME.
         *
         *  Note - there were two good choices here (all locale dependent):
         *      o   %c                  - writes standard date and time string
         *      o   %x %X               - writes localized date representation / writes localized time representation
         * 
         *  \note   VERY UNRELIABLE for year handling - @see Time::StdCPctxTraits
         */
        static constexpr string_view kShortLocaleFormatPattern = "%x %X"sv;

    public:
        /**
         *  Format patterns defined in:
         *      https://en.cppreference.com/w/cpp/locale/time_get/get
         *      https://en.cppreference.com/w/cpp/locale/time_put/put
         *
         *  Default formats used by Date::Parse () to parse DateTime strings. The first of these - %c and %x %X, are
         *  locale-specific time formats.
         */
        static const Traversal::Iterable<String> kDefaultParseFormats;

    public:
        class FormatException;

    public:
        /**
         *  Parse will throw if the argument cannot be parsed as a valid DateTime.
         *
         *  \note Text that names no time zone - any locale format, and ISO 8601 or RFC 1123 text with no offset - is read in local
         *        time (Timezone::kLocalTime); an HTTP date, in GMT. To tell whether the text named one, or to read it in another
         *        zone, use OptionallyZonedDateTime::Parse - OptionallyZonedDateTime::Parse (text).ReadIn (tz).
         * 
         *  \note for Parse () overloads which don't specify a locale, the default locale (locale{}) is used (unless the formatPattern is locale independent)
         *
         *  For formatPattern, see https://en.cppreference.com/w/cpp/locale/time_get/get, and defaults to kLocaleStandardFormat
         *
         *  \note A locale has no associated timezone (despite somewhat confusing documentation relating to this).
         *        @see https://stackoverflow.com/questions/52839648/does-a-c-locale-have-an-associated-timezone-and-if-yes-how-do-you-access-it
         *
         *  \note an empty string produces BadFormat exception (whereas before 2.1d11 it produced an empty DateTime object (DateTime {}).
         *
         *  \note   @todo - https://github.com/SophistSolutions/Stroika/issues/806 (STK-671) - DateTime::Format and Parse () incorrectly handle the format strings %z and %Z (sort of)
         * 
         *  \note   Handling of extra junk (including whitespace) at the start or end of the date MAY or MAY not be tollerated, depending on the
         *          format parameters given. But generally this API is struct, and will treat junk at the start or end of the date as a format
         *          exception. To get looser interpretation, use ParseQuietly().
         */
        static DateTime Parse (const String& rep, LocaleIndependentFormat format);
        static DateTime Parse (const String& rep, const locale& l = locale{});
        static DateTime Parse (const String& rep, const locale& l, const String& formatPattern);
        static DateTime Parse (const String& rep, const locale& l, const Traversal::Iterable<String>& formatPatterns);
        static DateTime Parse (const String& rep, const String& formatPattern);

    public:
        /**
         *  \brief like Parse(), but returns its FormatException on a parse error, not throwing it: Parse (...) is ThrowIfFailed (ParseQuietly
         *  (...)). (Before Stroika v3.0d26 it returned optional, nullopt on a parse error.)
         *
         *  if locale is missing, and formatPattern is not locale independent, the current locale (locale{}) is used.
         *  if rep is empty, this returns a FormatException
         * 
         *  if argument consumedCharacters != nullptr, and if ParseQuietly returns has_value (), then *consumedCharacters will contain
         *  the number of characters consumed from rep.
         */
        static Common::StdCompat::expected<DateTime, FormatException> ParseQuietly (const String& rep, LocaleIndependentFormat format,
                                                                                    size_t* consumedCharacters = nullptr);
        static Common::StdCompat::expected<DateTime, FormatException> ParseQuietly (const String& rep, const String& formatPattern,
                                                                                    size_t* consumedCharacters = nullptr);
        static Common::StdCompat::expected<DateTime, FormatException> ParseQuietly (const String& rep, const locale& l, const String& formatPattern,
                                                                                    size_t* consumedCharacters = nullptr);
        static Common::StdCompat::expected<DateTime, FormatException> ParseQuietly (const String& rep, const locale& l,
                                                                                    const Traversal::Iterable<String>& formatPatterns = kDefaultParseFormats,
                                                                                    size_t* consumedCharacters = nullptr);

    private:
        // this requires rep!= ""
        static optional<DateTime> ParseQuietly_ (const wstring& rep, const time_get<wchar_t>& tmget, const String& formatPattern, size_t* consumedCharacters);

    private:
        // what text says - a date, perhaps a time of day, and the time zone, where it names one: what Parse and
        // OptionallyZonedDateTime::Parse read, which differ only in what text naming no zone becomes
        struct Parsed_ {
            Date                fDate;
            optional<TimeOfDay> fTimeOfDay;
            optional<Timezone>  fTimezone;
        };
        static Common::StdCompat::expected<Parsed_, FormatException> ParseText_ (const String& rep, LocaleIndependentFormat format,
                                                                                 size_t* consumedCharacters);
        static optional<Parsed_> ParseText_ (const wstring& rep, const time_get<wchar_t>& tmget, const String& formatPattern,
                                             size_t* consumedCharacters); ///< \pre rep != ""
        friend class OptionallyZonedDateTime;

    public:
        /**
         *  \brief Return the current DateTime, in local time (Timezone::kLocalTime: the machine's time zone now, which it keeps) - on
         *         Windows, Windows' own time zone (TZ is examined only on POSIX)
         *
         *  To the system clock's precision: on POSIX the nanosecond, on Windows 100ns. NowUTC ().AsLocalTime (): so in the hour
         *  daylight saving time's end repeats, it is the pass the moment is in (@see AsTimezone).
         */
        static DateTime Now () noexcept;

    public:
        /**
         *  \brief Return the current DateTime in UTC
         *
         *  Prefer it wherever UTC is wanted (an HTTP Date header, say): Now ().AsUTC () works out the local time zone's offset
         *  twice, and is ambiguous in the hour that repeats when daylight saving time ends.
         *
         *  To the system clock's precision: on POSIX the nanosecond, on Windows 100ns.
         */
        static DateTime NowUTC () noexcept;

    public:
        /**
         *  DateTime::kMin is the first date this DateTime class supports representing.
         */
        static const DateTime kMin; // defined constexpr

    public:
        /**
         * DateTime::kMax is the last date this DateTime class supports representing.
         */
        static const DateTime kMax; // defined constexpr

    public:
        /**
         *  \brief Its time zone - never Timezone::kLocalTime: one made in local time keeps the machine's zone of then
         *
         *  \note Before Stroika v3.0d26 this returned an optional<Timezone>: a DateTime could have none.
         */
        nonvirtual constexpr Timezone GetTimezone () const noexcept;

    public:
        /**
         *  \brief The same moment in local time - the machine's time zone now (Timezone::kLocalTime), which the result keeps
         *
         *  \post result.GetTimezone () != Timezone::kLocalTime: it is resolved (by name, where the time zone database has the
         *        machine's zone; else as the offset local time has at that moment)
         */
        nonvirtual DateTime AsLocalTime () const;

    public:
        /**
         *  \brief The same moment in UTC
         *
         *  \post result.GetTimezone () == Timezone::kUTC
         *
         *  @see AsTimezone ()
         */
        nonvirtual DateTime AsUTC () const;

    public:
        /**
         *  \brief The same moment in tz - its date and time of day are tz's clock reading then
         *
         *  \note In the hour daylight saving time's end repeats, tz's clock shows each reading twice. A DateTime made from that
         *        date and time (DateTime{d, t, tz}) is the first pass; AsTimezone keeps which pass the moment is in - so it, and
         *        Now (), convert back to that moment, and its ISO 8601 and RFC 1123 text has that pass's offset.
         *
         *  \post result.GetTimezone () == tz
         */
        nonvirtual DateTime AsTimezone (Timezone tz) const;

    public:
        /**
         *  return true if known true, and false if known false, and {} otherwise.
         */
        nonvirtual optional<bool> IsDaylightSavingsTime () const;

    public:
        /**
         *  \brief  NonStandardPrintFormat is a representation which a datetime can be transformed into
         *
         *  eCurrentLocale_WithZerosStripped
         *      eCurrentLocale_WithZerosStripped is eCurrentLocale, but with many cases of trailing zero's,
         *      and sometimes leading zeros, stripped, so for example, 01:03:05 PM will become 1:03:05 PM,
         *      and 04:06:00 PM will become 4:06 PM.
         * 
         *      This also may normalize extra space characters to a single space.
         */
        enum class NonStandardPrintFormat : uint8_t {
            eCurrentLocale_WithZerosStripped,

            eDEFAULT = eCurrentLocale_WithZerosStripped,
        };
        friend constexpr Common::EnumBounds<NonStandardPrintFormat> EnumBoundsOf (NonStandardPrintFormat)
        {
            return {NonStandardPrintFormat::eCurrentLocale_WithZerosStripped, NonStandardPrintFormat::eCurrentLocale_WithZerosStripped};
        }

    public:
        static constexpr NonStandardPrintFormat eCurrentLocale_WithZerosStripped = NonStandardPrintFormat::eCurrentLocale_WithZerosStripped;

    public:
        /**
         *  For formatPattern, see http://en.cppreference.com/w/cpp/locale/time_put/put and defaults to kLocaleStandardFormat
         *  If only formatPattern specified, and no locale, use default (global) locale.
         *
         *  \note A locale has no associated timezone (despite somewhat confusing documentation relating to this).
         *        @see https://stackoverflow.com/questions/52839648/does-a-c-locale-have-an-associated-timezone-and-if-yes-how-do-you-access-it
         * 
         *  \note for APIs with the locale not specified, its assumed to be the default (locale{}), except (perhaps) where the formatString is locale-independent.
         * 
         *  \note the default for Format() with no arguments is to use the default locale, but with the eCurrentLocale_WithZerosStripped flag set.
         *
         *  \note   @todo - https://github.com/SophistSolutions/Stroika/issues/806 (STK-671) - DateTime::Format and Parse () incorrectly handle the format strings %z and %Z (sort of)
         * 
         *  \par Example Usage
         *      \code
         *          // note example assumes current locale is 'C'
         *          DateTime d{Date{January / 4 / 2017y}, TimeOfDay{3, 3, 0}};
         *          EXPECT_EQ (d.Format (locale{}).NormalizeSpace (), "Wed Jan 4 03:03:00 2017");   // locale{} on windows adds extra space...
         *          EXPECT_EQ (d.Format (DateTime::eCurrentLocale_WithZerosStripped), d.Format ());
         *          EXPECT_EQ (d.Format (DateTime::eCurrentLocale_WithZerosStripped), "Wed Jan 4 3:03 2017");    // zeros stripped
         *      \endcode
         * 
         *  \par Example Usage
         *      \code
         *          DateTime d{Date (Year{1903}, April, DayOfMonth{5})};
         *          EXPECT_EQ (d.Format (DateTime::eCurrentLocale_WithZerosStripped), "4/5/03");
         *      \endcode
         */
        nonvirtual String Format (NonStandardPrintFormat pf = NonStandardPrintFormat::eDEFAULT) const;
        nonvirtual String Format (LocaleIndependentFormat format) const;
        nonvirtual String Format (const locale& l) const;
        nonvirtual String Format (const locale& l, const String& formatPattern) const;
        nonvirtual String Format (const String& formatPattern) const;

    public:
        /**
         *  @see Characters::ToString ()
         */
        nonvirtual String ToString () const;

    public:
        /**
         *  Returns number of days since this point - relative to NOW. Never less than zero.
         */
        nonvirtual Date::JulianDayNumber DaysSince () const;

    public:
        /**
         * Defined for
         *      time_t
         *      struct tm
         *      struct timespec
         *      SYSTEMTIME                              (WINDOWS ONLY)
         *      Date
         *      String                                  (Format () - so in the current locale, zeros stripped)
         *      chrono::time_point<CLOCK,DURATION>      (of a clock that reads the time: satisfies Common::ITimePoint, not local_time)
         *      StdCompat::zoned_time<DURATION>         (its moment in its zone - in a fixed offset (-05:00), which is no zone of the
         *                                              time zone database, throws a domain_error)
         *      StdCompat::local_time<DURATION>         (its clock reading: its date and time of day, its zone dropped)
         *
         *  NB: Intentionally NOT defined for TimeOfDay () - cuz it wouldn't make sense. A DateTime IS a Date, but its not a TimeOfDay. Time of day just
         *  logically extends Date with extra (TOD) information.
         *
         *  \note  As<time_t> Returns seconds since midnight 1970 UTC (UNIX 'Epoch time')
         *
         *  \note  As<struct tm> Returns a struct tm record without paying attention to timezone (in whatever timezone *this is) - but will throw if the date is before 1900
         *
         *  \note  As<struct timespec> inherits the limitations (UTC since 1970 - since it uses time_t internally)
         *
         *  \note  As<Date> ignores timezone, and returns the date object in this DateTime's timezone
         *
         *  \note As<> will throw range_error() if it cannot perform the required conversions and produce a valid value.
         */
        template <typename T>
        nonvirtual T As () const
        // new bug define for clang/XCode? cannot do requires and tmeplate specialize?
#if !qCompilerAndStdLib_template_requires_doesnt_work_with_specialization_Buggy
            requires (Common::IAnyOf<T, time_t, struct tm, struct timespec, Date, Characters::String
#if qStroika_Platform_Windows
                                     ,
                                     SYSTEMTIME
#endif
                                     > or
                      Private_::IClockTimePoint_<T> or Private_::IZonedTime_<T> or Private_::ILocalTime_<T>)
#endif
#if qCompilerAndStdLib_member_template_defined_after_class_ICE_Buggy
        {
            if constexpr (Common::IAnyOf<T, time_t, struct tm, struct timespec, Date, Characters::String>) {
                return As_Simple_<T> ();
            }
#if qStroika_Platform_Windows
            else if constexpr (same_as<T, SYSTEMTIME>) {
                return AsSYSTEMTIME_ ();
            }
#endif
            else if constexpr (Private_::IZonedTime_<T>) {
                // its moment, in its zone as the database has it
                return T{fTimezone_.As<const Common::StdCompat::time_zone*> (),
                         As_TP_<chrono::system_clock, typename Private_::IsZonedTime_<T>::Duration> ()};
            }
            else if constexpr (Private_::ILocalTime_<T>) {
                // its clock reading
                return chrono::floor<typename T::duration> (GetLocalMidnight_ () + GetSinceMidnight_ ());
            }
            else if constexpr (Private_::IClockTimePoint_<T>) {
                return As_TP_<typename T::clock, typename T::duration> ();
            }
        }
#else
            ;
#endif

    public:
        /**
         *  returns the Date part of the DateTime object (in this datetime's timezone).
         */
        nonvirtual constexpr Date GetDate () const noexcept;

    public:
        /**
         *  returns the TimeOfDay part of the DateTime object (in this datetime's timezone). It returns 'missing' if there
         *  is no TimeOfDay associated with this DateTime object.
         *
         *  \post (not result.has_value () or not result->empty ())
         *
         *  \note Operations on a DateTime which require a 'TimeOfDay' will implicitly create a '0' time of day. So for example,
         *        if you AddSeconds (1) to a DateTime with a missing TimeOfDay it creates a TimeOfDay with value 12:00:01.
         */
        nonvirtual constexpr optional<TimeOfDay> GetTimeOfDay () const noexcept;

    public:
        /**
         *  \brief That much time later (earlier, for a negative Duration): elapsed time, as AddSeconds - in the same time zone
         *
         *  Add doesn't modify *this.
         *
         *  \note This function will throw range_error() if it cannot perform the required conversions and produce a valid value.
         */
        nonvirtual DateTime Add (const Duration& d) const;

    public:
        /**
         *  \brief The same time of day, that many days later (earlier, for a negative count) on the calendar - in the same time zone
         *
         *  So where daylight saving time changes in between, the time elapsed is an hour more or less than that many days: the
         *  clock reads the same. For an elapsed time, Add () or AddSeconds ().
         *
         *  AddDays doesn't modify this.
         *
         *  \note This function will throw range_error() if it cannot perform the required conversions and produce a valid value.
         */
        nonvirtual DateTime AddDays (int days) const;

    public:
        /**
         *  \brief That many seconds later (earlier, for a negative count): elapsed time - in the same time zone
         *
         *  So where daylight saving time changes in between, in a zone from the time zone database (Timezone::Parse), the clock
         *  moves an hour more or less than that: an hour after 01:30 is 03:30, where the clocks skip from 02:00 to 03:00. In UTC, a
         *  fixed offset, or none, it moves by just that.
         *
         *  AddSeconds doesn't modify this.
         *
         *  \note This function will throw range_error() if it cannot perform the required conversions and produce a valid value.
         *
         *  \note Operations on a DateTime which require a 'TimeOfDay' will implicitly create a '0' time of day. So for example,
         *        if you AddSeconds (1) to a DateTime with a missing TimeOfDay it creates a TimeOfDay with value 12:00:01.
         */
        nonvirtual DateTime AddSeconds (int64_t seconds) const;

    public:
        /**
         *  \brief The time elapsed from rhs to this - by their moments, so the same whatever their time zones, and across a
         *         daylight saving change
         */
        nonvirtual Duration Difference (const DateTime& rhs) const;

    public:
        /**
         *  \brief By moment: ThreeWayComparer{} (it has the details)
         */
        nonvirtual weak_ordering operator<=> (const DateTime& rhs) const;

    public:
        /**
         *  \brief The same moment: EqualsComparer{}
         */
        nonvirtual bool operator== (const DateTime& rhs) const;

    public:
        struct EqualsComparer;

    public:
        struct ThreeWayComparer;

    private:
        // the clock reading moved that many seconds, in the same time zone: AddSeconds, but for a zone with daylight saving time
        nonvirtual DateTime AddSecondsToClockReading_ (int64_t seconds) const;

    private:
        // Timezone::kLocalTime resolved, for a date and time read in it: the machine's zone now, by name where the time zone
        // database has it - else the offset local time has for that date and time
        static Timezone LocalTimezoneFor_ (const Date& date, const optional<TimeOfDay>& timeOfDay);

    private:
        // a moment, in UTC: seconds since the Epoch (UNIX time), and nanoseconds past that second (\pre < 1,000,000,000)
        static DateTime FromUnixTime_ (time_t seconds, uint32_t nanoseconds);
        template <typename DURATION>
        static DateTime FromSysTime_ (const time_point<chrono::system_clock, DURATION>& t);

    private:
        // the fraction of a second, in nanoseconds - 0 for no time of day
        nonvirtual constexpr uint32_t GetNanoseconds_ () const;

    private:
        // the moment, as a system_clock time - what As<time_point> converts from, to any clock
        nonvirtual chrono::system_clock::time_point AsSystemClockTimePoint_ () const;

    private:
        // its time zone's offset from UTC, in seconds, for its date and time - for a reading the clock shows twice, the offset of
        // the pass it is
        nonvirtual make_signed_t<time_t> GetBiasFromUTC_ () const;

    private:
        template <typename T>
        nonvirtual T As_Simple_ () const
#if !qCompilerAndStdLib_template_requires_doesnt_work_with_specialization_Buggy
            requires (same_as<T, time_t> or same_as<T, struct tm> or same_as<T, struct timespec> or same_as<T, Date> or same_as<T, Characters::String>)
#endif
        ;
#if qStroika_Platform_Windows
        nonvirtual SYSTEMTIME AsSYSTEMTIME_ () const;
#endif
        template <typename CLOCK_T, typename DURATION_T>
        nonvirtual time_point<CLOCK_T, DURATION_T> As_TP_ () const;

    private:
        // its clock reading's date, as a local_time; its time of day since midnight - 0 for none
        nonvirtual Common::StdCompat::local_time<chrono::days> GetLocalMidnight_ () const;
        nonvirtual chrono::nanoseconds GetSinceMidnight_ () const;

    private:
        Timezone            fTimezone_;
        Date                fDate_;
        bool                fLaterPass_{}; // in a named zone, a reading its clock shows twice (daylight saving time ending): the later
        optional<TimeOfDay> fTimeOfDay_;   // empty for a date alone

    public:
        // DEPRECATED - kept only so code written for older Stroika versions keeps compiling
        [[deprecated ("Since Stroika v3.0d5  - just use AsLocalTime ().As<Time::TimePointSeconds> ()")]] Time::TimePointSeconds ToTickCount () const
        {
            return AsLocalTime ().As<Time::TimePointSeconds> ();
        }
        [[deprecated ("Since Stroika v3.0d5  - just construct the DateTime with the value of GetTickCount()")]] static DateTime
        FromTickCount (Time::TimePointSeconds tickCount)
        {
            return DateTime{tickCount};
        }
        [[deprecated ("Since Stroika v3.0d26 - use Date::Now ()")]] static Date GetToday () noexcept
        {
            return Date::Now ();
        }
        [[deprecated ("Since Stroika v3.0d26 - a timespec is a moment, so the DateTime is in UTC: DateTime{ts}, then AsLocalTime () or "
                      "AsTimezone () for another time zone")]] explicit DateTime (const ::timespec& tmTime, const optional<Timezone>&)
            : DateTime{tmTime}
        {
        }
#if qStroika_Platform_POSIX
        [[deprecated ("Since Stroika v3.0d26 - a timeval is a moment, so the DateTime is in UTC: DateTime{tv}, then AsLocalTime () or "
                      "AsTimezone () for another time zone")]] explicit DateTime (const ::timeval& tmTime, const optional<Timezone>&)
            : DateTime{tmTime}
        {
        }
#elif qStroika_Platform_Windows
        [[deprecated ("Since Stroika v3.0d26 - a SYSTEMTIME carries no time zone, so say which: Timezone::kLocalTime (as this "
                      "did) for GetLocalTime's, Timezone::kUTC for GetSystemTime's")]] explicit DateTime (const ::SYSTEMTIME& sysTime)
            : DateTime{sysTime, Timezone::kLocalTime}
        {
        }
#endif
        [[deprecated ("Since Stroika v3.0d26 - a DateTime always has a time zone: say which, DateTime{d, nullopt, tz} (this gives "
                      "UTC, as AsUTC () read a DateTime with none)")]] constexpr explicit DateTime (const Date& d) noexcept
            : DateTime{d, nullopt, Timezone::kUTC}
        {
        }
        [[deprecated (
            "Since Stroika v3.0d26 - a DateTime always has a time zone: say which, DateTime{d, t, tz} - or, for a date and "
            "time in none, ZoneNeutralDateTime{d, t} (this gives UTC, as AsUTC () read a DateTime with none)")]] constexpr DateTime (const Date& date,
                                                                                                                                     const optional<TimeOfDay>& timeOfDay) noexcept
            : DateTime{date, timeOfDay, Timezone::kUTC}
        {
        }
        [[deprecated ("Since Stroika v3.0d26 - a DateTime always has a time zone: say which, DateTime{tm, tz} (this gives UTC, as "
                      "AsUTC () read a DateTime with none)")]] explicit DateTime (const ::tm& tmTime)
            : DateTime{tmTime, Timezone::kUTC}
        {
        }
    };

    class DateTime::FormatException : public Execution::Exception<runtime_error> {
    public:
        FormatException ();

    public:
        /**
         *  just a predefined instance of the FormatException you can use, to avoid creating your own.
         */
        static const FormatException kThe;
    };
    inline const DateTime::FormatException DateTime::FormatException::kThe;

    inline const Traversal::Iterable<String> DateTime::kDefaultParseFormats{
        kLocaleStandardFormat,
        kLocaleStandardAlternateFormat,
        "%x %X"sv,
        "%Ex %EX"sv,
        "%Y-%b-%d %H:%M:%S"sv, // no obvious reference for this so maybe not a good idea
        "%D%t%T"sv,            // no obvious reference for this so maybe not a good idea
        "%D%t%r"sv,            // no obvious reference for this so maybe not a good idea
        "%D%t%R"sv,            // no obvious reference for this so maybe not a good idea
        "%a %b %e %T %Y"sv,    // no obvious reference for this so maybe not a good idea
    };

    /**
     *  \brief Whether two DateTimes are equal - by default, whether they are the same moment
     *
     *  It agrees with a ThreeWayComparer given the same CompareStyle: equal exactly where that returns equal.
     */
    struct DateTime::EqualsComparer : Common::ComparisonRelationDeclarationBase<Common::ComparisonRelationType::eEquals> {
        constexpr EqualsComparer (DateTimeSupport::CompareStyle compareStyle = DateTimeSupport::CompareStyle::eByMoment) noexcept;

        nonvirtual bool operator() (const DateTime& lhs, const DateTime& rhs) const;

        DateTimeSupport::CompareStyle fCompareStyle;
    };

    /**
     *  \brief Orders two DateTimes - by default by moment (DateTimeSupport::CompareStyle says how else)
     *
     *  By moment (eByMoment, the default, as operator<=> uses), two at the same moment are equivalent, whatever their time
     *  zones - a weak order. By members (eByMembers) the order is strong, but one result type serves both styles, so it is
     *  weak_ordering either way.
     *
     *  Either way, two DateTimes in the same time zone compare by date and time of day, as that is the order of their moments -
     *  except for a clock reading that no moment has, in the hour skipped when daylight saving time starts.
     *
     *  Either way, the order of two DateTimes never changes: each keeps its moment, whatever happens to the machine's time zone
     *  later (a local time takes the local time zone of when it was made: @see Timezone::kLocalTime).
     *
     *  It agrees with an EqualsComparer given the same CompareStyle: it returns equal exactly where that says equal.
     */
    struct DateTime::ThreeWayComparer : Common::ComparisonRelationDeclarationBase<Common::ComparisonRelationType::eThreeWayCompare> {
        constexpr ThreeWayComparer (DateTimeSupport::CompareStyle compareStyle = DateTimeSupport::CompareStyle::eByMoment) noexcept;
        [[deprecated ("Since Stroika v3.0d26 - use DateTimeSupport::CompareStyle: eByMoment for true, "
                      "eByMembers for false")]] constexpr ThreeWayComparer (bool coerceToCommonTimezone) noexcept
            : ThreeWayComparer{coerceToCommonTimezone ? DateTimeSupport::CompareStyle::eByMoment : DateTimeSupport::CompareStyle::eByMembers}
        {
        }

        nonvirtual weak_ordering operator() (const DateTime& lhs, const DateTime& rhs) const;

        DateTimeSupport::CompareStyle fCompareStyle;
    };

    /**
     *  Syntactic sugar on Add()
     */
    DateTime operator+ (const DateTime& lhs, const Duration& rhs);

    /**
     *  Syntactic sugar on Difference()
     */
    Duration operator- (const DateTime& lhs, const DateTime& rhs);

    /**
     *  Syntactic sugar on Add() or Difference()
     */
    DateTime operator- (const DateTime&, const Duration& rhs);
    Duration operator- (const DateTime&, const DateTime& rhs);

}

namespace Stroika::Foundation::Math {
    bool NearlyEquals (Time::DateTime l, Time::DateTime r);
    bool NearlyEquals (Time::DateTime l, Time::DateTime r, Time::DurationSeconds epsilon);
}

namespace Stroika::Foundation::Time {
    class Duration;
}

namespace Stroika::Foundation::Traversal::RangeSupport {

    // closed - the openness the deprecated Range constructors give it (verging on deprecated: @see RangeSupport::ExplicitOpenness)
    template <>
    struct DefaultOpenness<Time::DateTime> : ExplicitOpenness<RangeOpenness::eFullyClosed> {};
    template <>
    struct DefaultDifferenceTypes<Time::DateTime> : ExplicitDifferenceTypes<Time::Duration> {};
    /**
     *  \note   DefaultTraits<Time::DateTime> properties (kLowerBound/kUpperBound) can only be used after static initialization, and before
     *          static de-initialization.
     */
    template <>
    struct DefaultTraits<Time::DateTime> : ExplicitOpennessAndDifferenceType<Time::DateTime> {
        static const Time::DateTime kLowerBound;
        static const Time::DateTime kUpperBound;
    };

}

/*
 ********************************************************************************
 ***************************** Implementation Details ***************************
 ********************************************************************************
 */
#include "DateTime.inl"

#endif /*_Stroika_Foundation_Time_DateTime_h_*/
