/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#ifndef _Stroika_Foundation_Time_ZoneNeutralDateTime_h_
#define _Stroika_Foundation_Time_ZoneNeutralDateTime_h_ 1

#include "Stroika/Foundation/StroikaPreComp.h"

#include <compare>

#include "Stroika/Foundation/Characters/String.h"
#include "Stroika/Foundation/Time/Date.h"
#include "Stroika/Foundation/Time/DateTime.h"
#include "Stroika/Foundation/Time/TimeOfDay.h"

/**
 *  \file
 *
 *  \note Code-Status:  <a href="Code-Status.md#Alpha">Alpha</a>
 */

namespace Stroika::Foundation::Time {

    /**
     *  \brief A date and time of day in no time zone - a clock reading ("the store opens at 09:00 on December 24"), which names
     *         a moment only once read in a time zone
     *
     *  DateTime{zoneNeutral, tz} reads it in tz - by default in local time, the machine's time zone at that moment
     *  (Timezone::kLocalTime): iCalendar's (RFC 5545) "floating" time. ZoneNeutralDateTime{dateTime} drops a DateTime's time zone.
     *
     *  Ordered by date, then time of day: nothing converted, so the order never changes. It does not compare with a DateTime,
     *  which is a moment - read it in the time zone meant first.
     *
     *  For data whose time zone may be known or not - text, mostly - OptionallyZonedDateTime holds a DateTime or a ZoneNeutralDateTime.
     *
     *  \note Compared with std::chrono's local_time: the same idea, held as a Date and a TimeOfDay rather than a count of D since
     *        1970-01-01 00:00. It adds:
     *          o   its parts as Stroika's Date and TimeOfDay (GetDate (), GetTimeOfDay ())
     *          o   the nanosecond over Date's whole range (years -4712 to 8099), where a local_time<nanoseconds> holds 1677 to 2262
     *          o   one type, the same on every build - a local_time is std::chrono's or HinnantDate's (StdCompat::local_time)
     *          o   a name that cannot be taken for Stroika's local time (Timezone::kLocalTime, the machine's zone)
     *          o   text: ISO 8601 (with no offset) and RFC 1123 (with no zone), and the locale's formats (Format (), Parse ())
     *        It lacks local_time's arithmetic. It converts both ways with local_time (As<> ()), and DateTime{zoneNeutral, tz} reads
     *        it in any Timezone.
     *
     *  \note Java's LocalDateTime is the same idea, Java's "local" meaning in no zone, where Stroika's local time is the
     *        machine's zone. Unlike it, ZoneNeutralDateTime has no Now (): the current time is a moment - DateTime::Now ().
     *
     *  \note <a href="Design-Overview.md#Comparisons">Comparisons</a>:
     *        o Standard Stroika Comparison support (operator<=>,operator==, etc);
     */
    class ZoneNeutralDateTime {
    public:
        /**
         *  \brief The date and time of day given
         */
        constexpr ZoneNeutralDateTime (const Date& date, const TimeOfDay& timeOfDay) noexcept;
        constexpr explicit ZoneNeutralDateTime (const DateTime& dateTime) noexcept; ///< \brief A DateTime's date and time of day (midnight, where it has none), its time zone dropped
        template <typename DURATION>
        constexpr explicit ZoneNeutralDateTime (const Common::StdCompat::local_time<DURATION>& clockReading); ///< \brief std::chrono's local_time (StdCompat's) - the same idea - to the nanosecond (a floating-point one rounded, a finer integral one truncated)

    public:
        /**
         *  \brief The date and time a clock shows now: the local clock, or, given a time zone, a clock in that zone - with no
         *         time zone kept
         *
         *  A clock reading is not a moment: in the hour that repeats when daylight saving time ends, a clock shows each reading
         *  twice, and the readings of clocks in different time zones do not compare as moments. For the moment now, use
         *  DateTime::Now ().
         *
         *  \note Two overloads rather than a default argument, because only Now () is noexcept.
         */
        static ZoneNeutralDateTime Now () noexcept;
        static ZoneNeutralDateTime Now (const Timezone& tz); ///< \brief what a clock in time zone tz shows now

    public:
        /**
         */
        nonvirtual constexpr Date GetDate () const noexcept;

    public:
        /**
         */
        nonvirtual constexpr TimeOfDay GetTimeOfDay () const noexcept;

    public:
        /**
         *  \brief As<StdCompat::local_time<D>> (): as std::chrono's local_time (or HinnantDate's) - in D's precision, rounded down
         */
        template <typename T>
        constexpr T As () const
            requires (Private_::ILocalTime_<T>)
#if qCompilerAndStdLib_member_template_defined_after_class_ICE_Buggy
        {
            const Common::StdCompat::local_time<chrono::days> midnight{chrono::sys_days{fDate_.As<chrono::year_month_day> ()}.time_since_epoch ()};
            return chrono::floor<typename T::duration> (midnight + fTimeOfDay_.As<chrono::nanoseconds> ());
        }
#else
        ;
#endif

    public:
        /**
         *  \brief Text's date and time of day - in the formats DateTime::Parse reads - a time zone the text names dropped (as
         *         ZoneNeutralDateTime{dateTime} drops one), a date alone read as that day's midnight
         *
         *  To keep whether the text named a time zone, OptionallyZonedDateTime::Parse.
         */
        static ZoneNeutralDateTime Parse (const Characters::String& rep, DateTime::LocaleIndependentFormat format);
        static ZoneNeutralDateTime Parse (const Characters::String& rep, const locale& l = locale{});
        static ZoneNeutralDateTime Parse (const Characters::String& rep, const locale& l, const Characters::String& formatPattern);
        static ZoneNeutralDateTime Parse (const Characters::String& rep, const Characters::String& formatPattern);

    public:
        /**
         *  \brief like Parse (), but returns its DateTime::FormatException on a parse error, not throwing it
         */
        static Common::StdCompat::expected<ZoneNeutralDateTime, DateTime::FormatException> ParseQuietly (const Characters::String& rep,
                                                                                                         DateTime::LocaleIndependentFormat format);
        static Common::StdCompat::expected<ZoneNeutralDateTime, DateTime::FormatException>
        ParseQuietly (const Characters::String& rep, const locale& l, const Characters::String& formatPattern); ///< \brief in a locale's format

    public:
        /**
         *  \brief As text, naming no time zone: kISO8601Format with no offset (2026-12-24T09:00:00), kRFC1123Format with no zone
         *         (Thu, 24 Dec 2026 09:00:00); or a locale's format, as DateTime's Format writes it
         *
         *  \pre format != DateTime::kHTTPDateFormat: an HTTP date is a moment, in GMT
         */
        nonvirtual Characters::String Format (DateTime::LocaleIndependentFormat format) const;
        nonvirtual Characters::String Format (const locale& l = locale{}) const;
        nonvirtual Characters::String Format (const locale& l, const Characters::String& formatPattern) const;

    public:
        /**
         */
        constexpr strong_ordering operator<=> (const ZoneNeutralDateTime& rhs) const = default;

    public:
        /**
         *  @see Characters::ToString ();
         */
        nonvirtual Characters::String ToString () const;

    private:
        Date      fDate_;
        TimeOfDay fTimeOfDay_;
    };

}

/*
 ********************************************************************************
 ***************************** Implementation Details ***************************
 ********************************************************************************
 */
#include "ZoneNeutralDateTime.inl"

#endif /*_Stroika_Foundation_Time_ZoneNeutralDateTime_h_*/
