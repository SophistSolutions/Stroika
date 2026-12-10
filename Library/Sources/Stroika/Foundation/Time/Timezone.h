/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#ifndef _Stroika_Foundation_Time_Timezone_h_
#define _Stroika_Foundation_Time_Timezone_h_ 1

#include "Stroika/Foundation/StroikaPreComp.h"

#include <compare>
#include <ctime>
#include <optional>

#include "Stroika/Foundation/Characters/String.h"
#include "Stroika/Foundation/Common/StdCompat.h"
#include "Stroika/Foundation/DataExchange/BadFormatException.h"
#include "Stroika/Foundation/DataExchange/ValidationStrategy.h"
#include "Stroika/Foundation/Traversal/Range.h"

/**
 *  \file
 *
 *  \note Code-Status:  <a href="Code-Status.md#Beta">Beta</a>
 */

namespace Stroika::Foundation::Time {

    using Characters::String;

    class Date;
    class DateTime;
    class TimeOfDay;

    /**
     *  Information about the current system timezone setting.
     *
     *  A timezone contains a name for BOTH 'standard time' - most of the year when you are in the normal
     *  time range - and 'daylight savings time' - a period of the year when you have an alternate timezone name
     *  and offset.
     *
     *  @see http://en.wikipedia.org/wiki/Tz_database
     *  @see http://en.wikipedia.org/wiki/List_of_tz_database_time_zones
     *  @see http://www.iana.org/time-zones
     *  @see http://www.iana.org/time-zones/repository/releases/tzdata2015b.tar.gz (this appears to be where the zones are defined)
     *
     *  e.g:
     *      ID                  STD ABBR    STD NAME                DST ABBR    DST NAME                GMT offset  DST adjustment  DST Start Date rule     Start time  DST End date rule   End time
     *
     *      America/New_York    EST         Eastern Standard Time   EDT         Eastern Daylight Time   -05:00:00   +01:00:00       2;0;3                   +02:00:00   1;0;11              +02:00:00
     *
     *  @see https://github.com/SophistSolutions/Stroika/issues/772 (STK-636)
     */
    struct TimeZoneInformationType {
        struct Details {
            optional<Characters::String> fName;
            optional<Characters::String> fAbbreviation;
            optional<int>                fBiasInMinutesFromUTC; // UTC + bias => local time, so for example, EDT this is -300 (aka -5 hrs)
        };
        Details fStandardTime;
        Details fDaylightSavingsTime;

        /**
         *  This is the 'Olsen database name' (e..g. 'America/New_York').
         *
         *  It is OFTEN not available (on older OSes).
         */
        optional<Characters::String> fID;
    };

    /**
     *  \brief return a summary of information about the currently configured default timezone on this system - the one
     *         Timezone::kLocalTime is (so on Windows, Windows' own setting: TZ is examined only on POSIX)
     */
    [[nodiscard]] TimeZoneInformationType GetCurrentLocaleTimezoneInfo ();

    /**
     *  The Timezone class represents what one would think of as a timezone - mostly. It supports these:
     *      o   UTC
     *      o   a fixed offset from UTC (-05:00), as ISO 8601 times carry
     *      o   a zone in the IANA time zone database (America/New_York): Parse () - with its rules, so its offset follows daylight
     *          saving time and the zone's history
     *      o   kLocalTime - special: the machine's time zone, resolved when a DateTime is made with it (to one of the above)
     *  A DateTime always has one; a date and time in none is a ZoneNeutralDateTime.
     *
     *  \par Compared with std::chrono's time_zone
     *      A Timezone adds:
     *          o   reading it from text: Parse () a zone's name, ParseTimezoneOffsetString () an offset (-05:00)
     *          o   writing it as text: GetName (), and its offset as ISO 8601 and RFC 1123 write it (AsHHMM (), AsRFC1123 ())
     *          o   value semantics: small, and copied, compared and ordered like a number - where a time_zone, which the database
     *              owns, is used through a pointer
     *      Any time_zone* (from the time zone database) can be used as a Timezone. Any timezone represented in the current
     *      time zone database can be converted to chrono's time_zone* (As<> ()).
     *
     *  \par The time zone database
     *      A named zone comes from the operating system's time zone database (on POSIX, /usr/share/zoneinfo; on Windows, the one
     *      its ICU provides), read through C++20's time zone database - or, where the standard library lacks that, through Howard
     *      Hinnant's date library, which it was standardized from (configure's --HinnantDate): Stroika requires one or the other.
     *      Where the zone files are missing, Parse () finds no zone.
     *
     *  \par Local time
     *      Handling local time is complicated, and not quite portable. Local time is:
     *          o   POSIX: the C library's local time zone (mktime) - the TZ environment variable, else the system's (/etc/localtime)
     *          o   Windows: Windows' own time zone setting, by each year's rules (GetTimeZoneInformationForYear - a year outside
     *              1601-30827 as standard time). TZ is never examined on Windows.
     *      A DateTime made in kLocalTime (DateTime::Now (), AsLocalTime ()) takes the local time zone of then, which it keeps: by
     *      name, where the time zone database has it, so its offset follows that zone's daylight saving time; else as the offset
     *      local time has for its date and time. So a DateTime's moment never changes after it is made - nor does the order of a
     *      sorted container of them - whatever happens to the machine's time zone later.
     *      kLocalTime itself still answers for the local time zone as it is when asked: its offset from UTC depends on the date
     *      and time (daylight saving time), so GetBiasFromUTC () and the like take them.
     *
     *  \par Where Stroika's local time can differ from what other code says
     *      o   Windows, TZ set (Cygwin passes its TZ, an IANA name, to the programs it starts): the C library's time functions
     *          (localtime, mktime, strftime's %z %Z) follow it, reading an IANA name as UTC; Stroika, Windows and
     *          std::chrono::current_zone () (MSVC, as of 19.51) ignore it.
     *      o   Windows, a past year: the C library applies this year's daylight saving rules (and refuses dates before 1970);
     *          Stroika uses each year's own.
     *      o   POSIX, TZ set: std::chrono::current_zone () (libstdc++, as of 16) ignores it - it names /etc/localtime's zone.
     *
     *  @todo Date::As<time_point> (local midnight) and DateTime::Format's %z %Z still take local time from the C library, so on
     *        Windows follow TZ (@see https://github.com/SophistSolutions/Stroika/issues/806).
     *
     *  @see https://msdn.microsoft.com/en-us/library/system.timezone(v=vs.110).aspx
     *
     *  \note <a href="Design-Overview.md#Comparisons">Comparisons</a>:
     *          static_assert (totally_ordered<Timezone>);
     *          o   comparison of < not 100% intuitive, but unambiguous, so these can be compared (by numeric value of flags/offsets).
     */
    class Timezone {
    private:
        enum class TZ_ : uint16_t {
            eLocalTime,
            eUTC,
            eFixedOffsetBias,
            eNamed
        };
        constexpr Timezone (TZ_ tz, int16_t biasOrZone = 0) noexcept;

    public:
        using BiasInMinutesFromUTCType = int16_t;

    public:
        /**
         *  According to https://en.wikipedia.org/wiki/List_of_UTC_time_offsets, these actually vary from -12, to 14. But logically, the only thing really crazy would be > 24 or < -24 hours.
         */
        static constexpr Traversal::Range<BiasInMinutesFromUTCType> kBiasInMinutesFromUTCTypeValidRange{-24 * 60, 24 * 60, Traversal::eFullyClosed};

    public:
        /**
         *  \brief A fixed offset from UTC, in minutes; or a zone of the time zone database (StdCompat::time_zone: std::chrono's,
         *         or HinnantDate's), as a named zone - as Parse () gives, so Timezone{chrono::locate_zone ("America/New_York")} ==
         *         Timezone::Parse ("America/New_York"). For UTC and local time: kUTC and kLocalTime.
         *
         *  \pre kBiasInMinutesFromUTCTypeValidRange.Contains (biasInMinutesFromUTC) - unless validationStrategy is eThrow, which
         *       throws a runtime_error instead
         *  \pre zone is one of the database's (locate_zone (), current_zone (), get_tzdb ().zones), not a copy
         *
         *  \note zone is read only here: a Timezone keeps which zone of the database it is (its index there), not the pointer -
         *        so zone need not outlive it. The database's zones live as long as the program anyway (reload_tzdb () adds a
         *        newer database, leaving the old one).
         *
         *  \note No default constructor: no time zone is a natural default. For none, use optional<Timezone>.
         */
        constexpr explicit Timezone (BiasInMinutesFromUTCType biasInMinutesFromUTC) noexcept;
        constexpr Timezone (BiasInMinutesFromUTCType biasInMinutesFromUTC, DataExchange::ValidationStrategy validationStrategy); ///< \brief checked as validationStrategy says
        explicit Timezone (const Common::StdCompat::time_zone* zone); ///< \brief a zone of the time zone database, as a named zone
        constexpr Timezone (const Timezone& src)     = default;
        constexpr Timezone (Timezone&& src) noexcept = default;
        Timezone ()                                  = delete;

    public:
        /**
         */
        nonvirtual Timezone& operator= (Timezone&& rhs) noexcept = default;
        nonvirtual Timezone& operator= (const Timezone& rhs)     = default;

    public:
        static const Timezone kUTC; // defined constexpr

    public:
        /**
         *  \brief Local time: the machine's time zone - resolved when a DateTime is made with it, which then keeps that zone
         *
         *  A DateTime made in kLocalTime (DateTime{date, timeOfDay, kLocalTime}, DateTime::Now (), AsLocalTime ()) takes the local
         *  time zone of then: by its name in the time zone database where it has one there - and that zone agrees with local time
         *  (below), now and half a year from now - so following that zone's daylight saving time; else (the zone files missing; on
         *  POSIX, a TZ that names no zone, as a POSIX rule string - CET-1CEST,M3.5.0,M10.5.0/3) as the offset local time has for
         *  that date and time. So its GetTimezone () is never kLocalTime, and its moment never changes - nor the order of a sorted
         *  container of them - after the machine's time zone (or, on POSIX, TZ) does.
         *
         *  Asked itself (GetBiasFromUTC (), AsHHMM ()...), kLocalTime answers for the local time zone as it is when asked.
         *
         *  The local time zone is, on POSIX, the C library's (TZ, else /etc/localtime); on Windows, Windows' own setting (TZ is
         *  never examined there).
         *
         *  \note A DateTime cannot be made in kLocalTime in a constant expression: it is resolved when made, at run time.
         *
         *  @see Timezone - how each platform defines local time, and where Stroika's can differ from what the C and C++ libraries say
         *  @see GetCurrentLocaleTimezoneInfo () - its names and offsets
         */
        static const Timezone kLocalTime; // defined constexpr

    public:
#if qCompilerAndStdLib_reflection_static_member_type_instantiated_while_incomplete_Buggy
        [[deprecated ("Since Stroika v3.0d26 - a DateTime always has a time zone: for a date and time in none, ZoneNeutralDateTime; "
                      "for text that may name one, OptionallyZonedDateTime")]] static const optional<Timezone>& kUnknown; // defined constexpr
#else
        [[deprecated ("Since Stroika v3.0d26 - a DateTime always has a time zone: for a date and time in none, ZoneNeutralDateTime; "
                      "for text that may name one, OptionallyZonedDateTime")]] static const optional<Timezone> kUnknown; // defined constexpr
#endif

    public:
        /**
         *  Parse string of the form:
         *      [+-]?HHMM, or [+-]?HH:MM, so for example -0500 is Timezone (-5*60), or -04:00 would be Timezone (-4*60).
         *
         *  On empty string, return nullopt, but on ill-formed timezone offset string (including out of range), 
         *  throw (even if the string is EST, or some such - this requires numeric offset).
         * 
         *  This parse function ignores any bad data at the end of tzStr (perhaps future version will be optionally more picky).
         */
        static optional<Timezone> ParseTimezoneOffsetString (const char* tzStr);
        static optional<Timezone> ParseTimezoneOffsetString (const wchar_t* tzStr);
        static optional<Timezone> ParseTimezoneOffsetString (const Characters::String& tzStr);

    public:
        /**
         *  \brief The zone of that name in the IANA time zone database ("America/New_York", "Europe/Paris") - with its rules, so
         *         its offset from UTC follows daylight saving time and the zone's history (@see Timezone, "The time zone database")
         *
         *  Parse throws a DataExchange::BadFormatException where there is no zone of that name - or the zone files are missing.
         *  GetName () gives the name back.
         *
         *  \par Example Usage
         *      \code
         *          Timezone newYork = Timezone::Parse ("America/New_York");
         *          DateTime meeting{Date{2026y, December, 4d}, TimeOfDay{14, 30, 0}, newYork}; // 14:30 EST (-05:00)
         *          DateTime inParis = meeting.AsTimezone (Timezone::Parse ("Europe/Paris"));   // 20:30 CET: the same moment
         *          DateTime inJune  = meeting.AddDays (180);                                   // June 2, 14:30 EDT (-04:00)
         *          Assert (meeting.GetTimezone ().GetName () == "America/New_York"sv);
         *
         *          // a name read from a file, which may be wrong: UTC instead
         *          Timezone tz = Timezone::ParseQuietly (nameFromFile).value_or (Timezone::kUTC);
         *      \endcode
         *
         *  For an offset from UTC (-05:00): ParseTimezoneOffsetString.
         */
        static Timezone Parse (const Characters::String& name);
        static Common::StdCompat::expected<Timezone, DataExchange::BadFormatException> ParseQuietly (const Characters::String& name); ///< \brief the zone, or why not

    public:
        /**
         *  \brief The name of a zone from the IANA time zone database ("America/New_York"); nullopt for any other kind of Timezone
         */
        nonvirtual optional<Characters::String> GetName () const;

    public:
        /**
         *  \brief As<const StdCompat::time_zone*> (): the time zone database's zone (std::chrono's, or HinnantDate's) - a named
         *         zone's own; for kUTC, the database's "UTC"; for kLocalTime, the machine's zone now
         *
         *  A fixed offset (-05:00) is no zone of the database: that throws a domain_error - as does kLocalTime where the database
         *  cannot name the machine's zone (@see kLocalTime). As<optional<const StdCompat::time_zone*>> () returns nullopt there
         *  instead.
         *
         *  The zone is the database's own, which lives as long as the program: so the pointer stays valid.
         */
        template <typename T>
        nonvirtual T As () const
            requires (same_as<T, const Common::StdCompat::time_zone*> or same_as<T, optional<const Common::StdCompat::time_zone*>>);

    public:
        /**
         *  generate a string of the form:
         *      [+-]?HHMM, or [+-]?HH:MM, so for example -0500 is Timezone (-5*60), or -04:00 would be Timezone (-4*60).
         *
         *  \note Date/Time required in case Timezone is 'localtime' to determine DST
         */
        nonvirtual String AsHHMM (const Date& date, const TimeOfDay& tod, bool insertColon) const;

    public:
        /**
         *  @see https://tools.ietf.org/html/rfc822#section-5
         *
         *  Can generate "GMT" or AsHMM(false) above.
         *
         *  \note Date/Time required in case Timezone is 'localtime' to determine DST
         *
         *  @aliases AsRFC822 ()
         */
        nonvirtual String AsRFC1123 (const Date& date, const TimeOfDay& tod) const;

    public:
        /**
         *  Depending on the form of the timezone, the offset from UTC could depend on the date (cuz of daylight savings time)
         *
         *  This offset (number of minutes) - is added to a UTC time to get the time in that local timezone.
         *
         *  date and tod are in this time zone - for kLocalTime, a local date and time.
         *
         *  \post  (kBiasInMinutesFromUTCTypeValidRange.Contains (result));
         */
        nonvirtual BiasInMinutesFromUTCType GetBiasInMinutesFromUTC (const Date& date, const TimeOfDay& tod) const;

    public:
        /**
         *  Depending on the form of the timezone, the offset from UTC could depend on the date (cuz of daylight savings time)
         *
         *  This offset (number of seconds) - is added to a UTC time to get the time in that local timezone.
         */
        nonvirtual make_signed_t<time_t> GetBiasFromUTC (const Date& date, const TimeOfDay& tod) const;

    public:
        /**
         *  For some kinds of timezones, there is no way to know (e.g. +4:00), but return true if known true, and false if known false.
         */
        nonvirtual optional<bool> IsDaylightSavingsTime (const Date& date, const optional<TimeOfDay>& tod);

    public:
        /**
         */
        nonvirtual constexpr auto operator<=> (const Timezone& rhs) const = default;

    public:
        /**
         *  @see Characters::ToString ();
         */
        nonvirtual Characters::String ToString () const;

    private:
        // the offset in effect at a moment, given as a UTC date and time - what DateTime converts to this zone by (where
        // GetBiasInMinutesFromUTC takes a date and time in this zone)
        nonvirtual BiasInMinutesFromUTCType GetBiasInMinutesAtUTC_ (const Date& utcDate, const TimeOfDay& utcTimeOfDay) const;
        // GetBiasInMinutesFromUTC's and IsDaylightSavingsTime's work - for a date and time this zone's clock shows twice (as
        // daylight saving time ends), with laterPass the later of the two moments', else the first's
        nonvirtual BiasInMinutesFromUTCType GetBiasInMinutesFromUTC_ (const Date& date, const TimeOfDay& tod, bool laterPass) const;
        nonvirtual optional<bool> IsDaylightSavingsTime_ (const Date& date, const optional<TimeOfDay>& tod, bool laterPass) const;
        // AsRFC1123's text for an offset: GMT for 0, else +HHMM
        static String AsRFC1123_ (BiasInMinutesFromUTCType minutes);
        // As<const StdCompat::time_zone*> ()'s work, and As<optional<const StdCompat::time_zone*>> ()'s
        nonvirtual const Common::StdCompat::time_zone* AsTimeZone_ () const;
        nonvirtual optional<const Common::StdCompat::time_zone*> AsTimeZoneQuietly_ () const;
        // a zone from the time zone database - whose offset changes with the moment (daylight saving time)
        nonvirtual constexpr bool IsNamed_ () const noexcept;
        // the machine's time zone now, as the time zone database names it - nullopt where it has no name there (the zone files
        // missing; on POSIX, a TZ that names no zone), or that zone disagrees with local time, or (Hinnant's database) the
        // program's exit has destroyed the database: what kLocalTime is resolved to, where it has one
        static optional<Timezone> GetCurrentNamed_ ();
        friend class DateTime;

    private:
        TZ_ fTZ_ : 16;
        // eFixedOffsetBias: the offset, in minutes; eNamed: the zone's index among the time zone database's zones (they stay put
        // while the program runs); otherwise 0
        int16_t fBiasOrZone_ : 16;
    };
    namespace {
        struct _HACK_2_TEST_4_static_assert_ {
            uint32_t a;
        };
    }
    static_assert (sizeof (Timezone) <= sizeof (_HACK_2_TEST_4_static_assert_),
                   "Timezone can/should be packed as much as practical since we could use a single uint16_ probably"); // make sure full struct as small as possible
    static_assert (totally_ordered<Timezone>);

}

/*
 ********************************************************************************
 ***************************** Implementation Details ***************************
 ********************************************************************************
 */
#include "Timezone.inl"

#endif /*_Stroika_Foundation_Time_Timezone_h_*/
