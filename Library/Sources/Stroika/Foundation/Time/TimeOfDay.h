/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#ifndef _Stroika_Foundation_Time_TimeOfDay_h_
#define _Stroika_Foundation_Time_TimeOfDay_h_ 1

#include "Stroika/Foundation/StroikaPreComp.h"

#include <chrono>
#include <climits>
#include <compare>
#include <locale>
#include <string>

#include "Stroika/Foundation/Characters/String.h"
#include "Stroika/Foundation/Common/Common.h"
#include "Stroika/Foundation/Common/Concepts.h"
#include "Stroika/Foundation/Common/Enumeration.h"
#include "Stroika/Foundation/DataExchange/ValidationStrategy.h"
#include "Stroika/Foundation/Execution/Exceptions.h"
#include "Stroika/Foundation/Traversal/Iterable.h"

/**
 *  \file
 *
 *  \note Code-Status:  <a href="Code-Status.md#Release">Release</a>
 *
 * TODO:
 *      @todo   I'm not sure eCurrentLocale_WithZerosStripped is a good idea. Not sure if better
 *              to use separate format print arg or???
 *
 *      @todo   Should we PIN or throw OVERFLOW exception on values/requests which are out of range?
 *
 *      @todo   (medium) Consider using strftime and strptime with %FT%T%z.
 *              Same format
 *              That doesn't use std::locale()
 *              En.cppreference.com/w/cpp/io/manip/get_time
 *              istringstream xxx ('2011-feb')
 *              ss.imbue(std::locale() ('de-DE'));
 *              ss >> std::get_time(&t, '%FT%T%z')
 */

namespace Stroika::Foundation::Time {

    using Characters::String;

    namespace Private_ {
        // std::chrono::hh_mm_ss<D>, and its D - which hh_mm_ss does not name (its precision can differ: seconds, for minutes)
        template <typename T>
        struct IsHHMMSS_ : false_type {};
        template <typename DURATION>
        struct IsHHMMSS_<chrono::hh_mm_ss<DURATION>> : true_type {
            using Duration = DURATION;
        };
        template <typename T>
        concept IHHMMSS_ = IsHHMMSS_<T>::value;
    }

    class Timezone; // forward declare for Now ()

    /**
     * Description:
     *      A time value - which is assumed to be within a given day - e.g 2:30 pm.
     * 
     *      TimeOfDay is precise to the nanosecond: whole seconds since midnight (GetAsSecondsCount ()), and the fraction of a
     *      second, in nanoseconds (GetNanoseconds ()). So a C++ time - a std::chrono duration or time_point, or a timespec -
     *      keeps its fraction of a second when converted to a TimeOfDay (or a DateTime, which holds one) and back.
     *
     *  \note TimeOfDay is similar to std::chrono's hh_mm_ss, except that hh_mm_ss can be negative or 24 hours or more.
     *        TimeOfDay adds:
     *          o   ordering (hh_mm_ss has no comparison operators)
     *          o   one type, not a template over its precision (so simpler to use)
     *          o   text: ISO 8601 and the locale's formats (Format (), Parse ())
     *          o   validation (ValidationStrategy)
     *        It is trivial to convert back and forth (via the TimeOfDay CTOR and As<> methods).
     *
     *  \note Why TimeOfDay holds whole seconds and nanoseconds, two uint32_t:
     *        o Nanoseconds is the finest unit of any time Stroika meets - POSIX's timespec and libstdc++'s system_clock;
     *          Windows' FILETIME is 100ns, libc++'s clock and SQL's timestamps microseconds, JavaScript and BSON
     *          milliseconds - so each converts in and out exactly. It is POSIX's own split (timespec: seconds and
     *          nanoseconds), and the unit of Java's LocalTime and JavaScript's Temporal; .NET counts 100ns ticks, Python
     *          microseconds - integers all.
     *        o Integers, not floating point, so exact: two TimeOfDays read from the same text compare and hash equal, and
     *          write the same text. A double cannot hold 0.1s (12.1 is stored just below it), and a float's steps are
     *          about 8ms apart late in a day.
     *        o One type, not a template: std::chrono's hh_mm_ss makes the precision a template parameter, so every API
     *          that takes a time of day must be a template too, or choose one. TimeOfDay fixes it at the nanosecond, and
     *          is made from any chrono duration.
     *        o Whole seconds kept in their own field, so code that needs only them (hours, minutes, most formats) reads
     *          them directly, rather than dividing a count of nanoseconds by a billion.
     *        The cost: 8 bytes, where whole seconds alone (before Stroika v3.0d26) took 4.
     *
     *  \note this implies NO NOTION of timezone. Its a time relative to midnight of a given day.
     *
     *  \note   \em Thread-Safety   <a href="Thread-Safety.md#C++-Standard-Thread-Safety">C++-Standard-Thread-Safety</a>
     *
     *  \note <a href="Design-Overview.md#Comparisons">Comparisons</a>:
     *        static_assert (totally_ordered<TimeOfDay>);
     */
    class TimeOfDay {
    public:
        /**
         *  \brief the seconds in a day, 86400: a TimeOfDay's whole seconds since midnight are fewer (kMax is 23:59:59.999999999)
         */
        static constexpr uint32_t kSecondsPerDay = 60 * 60 * 24u; // too many for a uint16_t
        [[deprecated ("Since Stroika v3.0d26 - use kSecondsPerDay")]] static constexpr uint32_t kMaxSecondsPerDay = kSecondsPerDay;

    public:
        /**
         *  \brief A time within one day, from: t (seconds since midnight); hour:minute:seconds, and nanoseconds into that second;
         *         sinceMidnight, any std::chrono::duration (a Duration too); or std::chrono's hh_mm_ss
         *
         *      o   Hour 0 is the hour after midnight, so TimeOfDay{2, 0} is 2am, and TimeOfDay{14, 30, 15, 250'000'000}
         *          is 2:30:15.25pm.
         *      o   A duration or hh_mm_ss is kept to the nanosecond: a floating-point one rounded to the nearest (a Duration's
         *          12.1 seconds is stored just below 12.1), a finer integral one truncated.
         *
         *  \pre the time is within one day - unless validationStrategy is eThrow, which throws a FormatException instead:
         *          o   t < kSecondsPerDay
         *          o   hour < 24, minute < 60, seconds <= 60 (60, a leap second, is read as 59), nanoseconds < 1,000,000,000
         *          o   0 <= sinceMidnight < 24 hours
         *          o   0 <= hms < 24 hours
         *
         *  \note A second of 60 - a leap second, which ISO 8601, a tm and strftime's %S allow - is read as 59, so 23:59:60 is
         *        23:59:59: a TimeOfDay, like POSIX time and std::chrono's system_clock, counts no leap seconds. Every reader
         *        does the same - ISO 8601 and RFC 1123 text, the locale's formats, a tm, a Windows SYSTEMTIME.
         */
        constexpr explicit TimeOfDay (uint32_t t);
        explicit TimeOfDay (uint32_t t, DataExchange::ValidationStrategy validationStrategy); ///< \brief checked as validationStrategy says
        explicit constexpr TimeOfDay (unsigned int hour, unsigned int minute, unsigned int seconds = 0,
                                      unsigned int nanoseconds = 0); ///< \brief hour:minute:seconds, and nanoseconds into that second
        TimeOfDay (unsigned int hour, unsigned int minute, unsigned int seconds, unsigned int nanoseconds,
                   DataExchange::ValidationStrategy validationStrategy); ///< \brief checked as validationStrategy says
        TimeOfDay (unsigned int hour, unsigned int minute, unsigned int seconds, DataExchange::ValidationStrategy validationStrategy); ///< \brief checked as validationStrategy says
        template <typename REP, typename PERIOD>
        constexpr explicit TimeOfDay (const chrono::duration<REP, PERIOD>& sinceMidnight); ///< \brief the time since midnight, to the nanosecond
        template <typename REP, typename PERIOD>
        TimeOfDay (const chrono::duration<REP, PERIOD>& sinceMidnight, DataExchange::ValidationStrategy validationStrategy); ///< \brief checked as validationStrategy says
        template <typename DURATION>
        constexpr explicit TimeOfDay (const chrono::hh_mm_ss<DURATION>& hms); ///< \brief std::chrono's hh_mm_ss, to the nanosecond
        constexpr TimeOfDay (TimeOfDay&& src) noexcept = default;
        constexpr TimeOfDay (const TimeOfDay&)         = default;

    public:
        /**
         */
        nonvirtual TimeOfDay& operator= (TimeOfDay&&) noexcept = default;
        nonvirtual TimeOfDay& operator= (const TimeOfDay&)     = default;

    public:
        /**
         *  \note https://en.cppreference.com/w/cpp/locale/time_get/get and https://en.cppreference.com/w/cpp/locale/time_put/put
         *        equivalent to "%H:%M:%S" - but Format () and Parse () given kISO8601Format also write and read a fraction of a
         *        second, as ISO 8601 allows: written where a TimeOfDay has one, in 3, 6 or 9 digits (milli, micro or nanoseconds,
         *        as needed), after a '.'; read after a '.' or ',', in any number of digits (those past the ninth dropped)
         *
         *  \note leading zeros in hours, minutes, seconds, required, not optional
         *  \note this is locale-independent
         */
        static constexpr string_view kISO8601Format = "%T"sv;

    public:
        /**
         *  \note https://en.cppreference.com/w/cpp/locale/time_get/get and https://en.cppreference.com/w/cpp/locale/time_put/put
         */
        static constexpr string_view kLocaleStandardFormat = "%X"sv;

    public:
        /**
         *  \note https://en.cppreference.com/w/cpp/locale/time_get/get and https://en.cppreference.com/w/cpp/locale/time_put/put
         */
        static constexpr string_view kLocaleStandardAlternateFormat = "%EX"sv;

    public:
        /**
         *  Default formats used by TimeOfDay::Parse () to parse time strings. The first of these - %X, is
         *  the locale-specific time format.
         *
         *  \note https://en.cppreference.com/w/cpp/locale/time_get/get and https://en.cppreference.com/w/cpp/locale/time_put/put
         */
        static const Traversal::Iterable<String> kDefaultParseFormats;

    public:
        /**
         *  Always produces a valid legal TimeOfDay, or throws an exception.
         *
         *  \note an empty string produces FormatException exception (whereas before 2.1d11 it produced an empty TimeOfDay object (TimeOfDay {}).
         *
         *  \note the 2 argument locale overload uses each of kDefaultParseFormats formats to try to 
         *        parse the time string, but the default is locale specific standard time format.
         * 
         *  \note overloads with the locale missing, default to locale{} - the default locale.
         *
         *  \note format strings defined by https://en.cppreference.com/w/cpp/locale/time_get/get and https://en.cppreference.com/w/cpp/locale/time_put/put
         *
         *  \see https://en.cppreference.com/w/cpp/locale/time_get/get for allowed formatPatterns
         *
         *  The overload which takes a locale but no explicit format strings, defaults to trying
         *  each of kDefaultParseFormats strings in order, and returns the first match.
         *
         *  The overload taking an iterable of formats, tries each, and returns the timeofday for the first that succeeds, or throws
         *  FormatException if none succeed.
         */
        static TimeOfDay Parse (const String& rep, const locale& l = locale{});
        static TimeOfDay Parse (const String& rep, const String& formatPattern);
        static TimeOfDay Parse (const String& rep, const locale& l, const String& formatPattern);
        static TimeOfDay Parse (const String& rep, const locale& l, const Traversal::Iterable<String>& formatPatterns);

    public:
        class FormatException;

    public:
        /**
         *  \brief like Parse(), but returns its FormatException on a parse error, not throwing it: Parse (...) is ThrowIfFailed (ParseQuietly
         *  (...)). (Before Stroika v3.0d26 it returned optional, nullopt on a parse error.)
         * if locale is missing, and formatPattern is not locale independent, the current locale (locale{}) is used.
         *  if rep is empty, this returns a FormatException
         */
        static Common::StdCompat::expected<TimeOfDay, FormatException> ParseQuietly (const String& rep, const String& formatPattern);
        static Common::StdCompat::expected<TimeOfDay, FormatException> ParseQuietly (const String& rep, const locale& l, const String& formatPattern);

    public:
        /**
         *  \brief the checked constructor's TimeOfDay - or, if hour, minute, seconds and nanoseconds make no time of day (its
         *         \pre), the FormatException it would throw: TimeOfDay{h, m, s, ns, eThrow} is ThrowIfFailed (MakeQuietly (h, m, s, ns))
         */
        static Common::StdCompat::expected<TimeOfDay, FormatException> MakeQuietly (unsigned int hour, unsigned int minute,
                                                                                    unsigned int seconds, unsigned int nanoseconds = 0);

    private:
        // this requires rep!= ""
        static optional<TimeOfDay> ParseQuietly_ (const wstring& rep, const String& formatPattern);
        static optional<TimeOfDay> ParseQuietly_ (const wstring& rep, const time_get<wchar_t>& tmget, const String& formatPattern);

    public:
        /**
         *  kMin is the first date this TimeOfDay class supports representing.
         */
        static const TimeOfDay kMin; // defined constexpr

    public:
        /**
         *  kMax is the last date this TimeOfDay class supports representing. This is a legal TimeOfDay, and
         *  not like 'end' - one past the last legal value.
         */
        static const TimeOfDay kMax; // defined constexpr

    public:
        /**
         *  \brief The time of day now: on the local clock, or, given a time zone, on a clock in that zone
         *
         *  Now () is the same as DateTime::Now ().GetTimeOfDay (), and Now (tz) the same as
         *  DateTime::Now ().AsTimezone (tz).GetTimeOfDay ().
         *
         *  \note Two overloads rather than a default argument, because only Now () is noexcept.
         */
        static TimeOfDay Now () noexcept;
        static TimeOfDay Now (const Timezone& tz); ///< \brief the time of day on a clock in time zone tz, now

    public:
        /**
         *  \brief whole seconds since midnight - the fraction of the last is GetNanoseconds ()
         *
         *  \post {return} < kSecondsPerDay
         */
        nonvirtual constexpr uint32_t GetAsSecondsCount () const;

    public:
        /**
         *  \brief the fraction of the second, in nanoseconds - 0..999,999,999 - after GetAsSecondsCount ()'s whole seconds
         */
        nonvirtual constexpr uint32_t GetNanoseconds () const;

    public:
        /**
         *  \brief As<D> (), for any std::chrono::duration D: the time since midnight (As<chrono::nanoseconds> () exactly; a
         *         coarser D rounded down). As<chrono::hh_mm_ss<D>> (): its hours, minutes, seconds and fraction, in D's precision
         */
        template <typename T>
        constexpr T As () const
            requires (Common::IDuration<T> or Private_::IHHMMSS_<T>);

    public:
        /**
         *  \brief the seconds field set to 0 - and so the fraction of a second too
         */
        nonvirtual void ClearSecondsField ();

    public:
        /**
         * returns 0..23
         */
        nonvirtual constexpr uint8_t GetHours () const;

    public:
        /**
         *  returns 0..59
         */
        nonvirtual constexpr uint8_t GetMinutes () const;

    public:
        /**
         *  returns 0..59
         */
        nonvirtual constexpr uint8_t GetSeconds () const;

    public:
        /**
         *  \brief  NonStandardPrintFormat is a representation which a TimeOfDay can be transformed into
         *
         *  eCurrentLocale_WithZerosStripped
         *      eCurrentLocale_WithZerosStripped is eCurrentLocale, but with many cases of trailing zero's,
         *      and sometimes leading zeros, stripped, so for example, 01:03:05 PM will become 1:03:05 PM,
         *      and 04:06:00 PM will become 4:06 PM.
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
        using NonStandardPrintFormat::eCurrentLocale_WithZerosStripped;

    public:
        /**
         *  For formatPattern, see http://en.cppreference.com/w/cpp/locale/time_put/put
         *  If only formatPattern specified, and no locale, use default (global) locale.
         * 
         * \note if locale is missing (not specified as argument) the default locale (locale{}) is used.
         */
        nonvirtual String Format (NonStandardPrintFormat pf = NonStandardPrintFormat::eDEFAULT) const;
        nonvirtual String Format (const locale& l) const;
        nonvirtual String Format (const locale& l, const String& formatPattern) const;
        nonvirtual String Format (const String& formatPattern) const;

    public:
        /**
         */
        constexpr strong_ordering operator<=> (const TimeOfDay& rhs) const = default;

    public:
        /**
         *  @see Characters::ToString ()
         */
        nonvirtual String ToString () const;

    private:
        // for DateTime (a friend) too: ISO 8601's text - HH:MM:SS, then the fraction of a second where there is one, in 3, 6 or 9
        // digits after a '.' - written at p (at most 18 characters); returns the end
        nonvirtual Characters::ASCII* WriteISO8601_ (Characters::ASCII* p) const;

        // for DateTime (a friend) too: ISO 8601's fraction of a second at p - a '.' or ',', then digits - moving p past it; its
        // nanoseconds (digits past the ninth dropped), or 0 where p has none
        static uint32_t ReadISO8601Fraction_ (const wchar_t*& p);

        // Parse (rep, kISO8601Format)'s work, locale-independent: HH:MM[:SS[.fraction]]
        static optional<TimeOfDay> LocaleIndependent_Parse_iso8601_ (const String& rep);

        friend class DateTime;

    private:
        uint32_t fSeconds_{};     // since midnight: < kSecondsPerDay
        uint32_t fNanoseconds_{}; // the fraction of that second: < 1,000,000,000
    };

    class TimeOfDay::FormatException : public Execution::Exception<runtime_error> {
    public:
        FormatException ();

    public:
        /**
         */
        static const FormatException kThe;
    };
    static_assert (totally_ordered<TimeOfDay>);

    inline const TimeOfDay::FormatException TimeOfDay::FormatException::kThe;

    //%t        Any white space.
    //%T        The time as %H : %M : %S. (iso8601 format)
    //%r        is the time as %I:%M:%S %p
    //%M        The minute [00,59]; leading zeros are permitted but not required.
    //%p        Either 'AM' or 'PM' according to the given time value, or the corresponding strings for the current locale. Noon is treated as 'pm' and midnight as 'am'.
    //%P        Like %p but in lowercase: 'am' or 'pm' or a corresponding string for the current locale. (GNU)
    //%S        The seconds [00,60]; leading zeros are permitted but not required.
    inline const Traversal::Iterable<String> TimeOfDay::kDefaultParseFormats{
        kLocaleStandardFormat,
        kLocaleStandardAlternateFormat,
        kISO8601Format,
        "%r"sv,
        "%H:%M"sv,
        "%I%p"sv,
        "%I%P"sv,
        "%I%t%p"sv,
        "%I%t%P"sv,
        "%I:%M%t%p"sv,
        "%I:%M%t%P"sv,
        "%I:%M:%S%t%p"sv,
        "%I:%M:%S%t%P"sv,
        "%I:%M:%S"sv,
        "%I:%M"sv,
    };

}

/*
 ********************************************************************************
 ***************************** Implementation Details ***************************
 ********************************************************************************
 */
#include "TimeOfDay.inl"

#endif /*_Stroika_Foundation_Time_TimeOfDay_h_*/
