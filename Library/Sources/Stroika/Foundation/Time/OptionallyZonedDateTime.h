/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#ifndef _Stroika_Foundation_Time_OptionallyZonedDateTime_h_
#define _Stroika_Foundation_Time_OptionallyZonedDateTime_h_ 1

#include "Stroika/Foundation/StroikaPreComp.h"

#include <locale>
#include <optional>
#include <variant>

#include "Stroika/Foundation/Characters/String.h"
#include "Stroika/Foundation/Common/StdCompat.h"
#include "Stroika/Foundation/Time/DateTime.h"
#include "Stroika/Foundation/Time/Timezone.h"
#include "Stroika/Foundation/Time/ZoneNeutralDateTime.h"

/**
 *  \file
 *
 *  \note Code-Status:  <a href="Code-Status.md#Alpha">Alpha</a>
 */

namespace Stroika::Foundation::Time {

    /**
     *  \brief A date and time of day whose time zone may be known or not: a DateTime - a moment - where it is, a
     *         ZoneNeutralDateTime - a clock reading - where it is not; for data that may name a time zone or not, as text does
     *
     *  EXIF's date taken, say, carries an offset only where the camera knew one; ISO 8601 text has one or not. DateTime::Parse
     *  reads text naming no time zone in local time; OptionallyZonedDateTime::Parse keeps the difference, for its caller to decide -
     *  ReadIn (tz) gives the moment, reading a clock reading in tz.
     *
     *  \par Example Usage
     *      \code
     *          OptionallyZonedDateTime taken = OptionallyZonedDateTime::Parse ("1964-07-04T14:30:00"sv, DateTime::kISO8601Format);
     *          Assert (not taken.GetDateTime ().has_value ());   // no offset: a clock reading
     *          DateTime inNewYork = taken.ReadIn (Timezone::Parse ("America/New_York"sv));
     *      \endcode
     *
     *  \note <a href="Design-Overview.md#Comparisons">Comparisons</a>:
     *        o operator== only: the same kind, equal as that kind compares (a DateTime by moment). It is not always a moment, so
     *          it has no order: for one, ReadIn () first.
     */
    class OptionallyZonedDateTime {
    public:
        /**
         *  \brief A DateTime - its time zone known - or a ZoneNeutralDateTime: a date and time of day in no known time zone
         */
        OptionallyZonedDateTime (const DateTime& dateTime);
        OptionallyZonedDateTime (const ZoneNeutralDateTime& clockReading); ///< \brief a date and time of day in no known time zone

    public:
        /**
         *  \brief Text that may name a time zone or not - in the formats DateTime::Parse reads: a DateTime where it names one,
         *         else a ZoneNeutralDateTime
         *
         *  A locale's formats name none; ISO 8601 and RFC 1123 text may name one; an HTTP date is in GMT. A date alone, naming no
         *  zone, is that day's midnight (a ZoneNeutralDateTime always has a time of day).
         */
        static OptionallyZonedDateTime Parse (const Characters::String& rep, DateTime::LocaleIndependentFormat format);
        static OptionallyZonedDateTime Parse (const Characters::String& rep, const locale& l = locale{});
        static OptionallyZonedDateTime Parse (const Characters::String& rep, const locale& l, const Characters::String& formatPattern);
        static OptionallyZonedDateTime Parse (const Characters::String& rep, const Characters::String& formatPattern);

    public:
        /**
         *  \brief like Parse (), but returns its DateTime::FormatException on a parse error, not throwing it
         */
        static Common::StdCompat::expected<OptionallyZonedDateTime, DateTime::FormatException> ParseQuietly (const Characters::String& rep,
                                                                                                             DateTime::LocaleIndependentFormat format);
        static Common::StdCompat::expected<OptionallyZonedDateTime, DateTime::FormatException>
        ParseQuietly (const Characters::String& rep, const locale& l, const Characters::String& formatPattern); ///< \brief in a locale's format: a ZoneNeutralDateTime

    public:
        /**
         *  \brief The DateTime - the moment - where the time zone is known; else nullopt
         */
        nonvirtual optional<DateTime> GetDateTime () const;

    public:
        /**
         *  \brief Its date and time of day, in no time zone - a known one dropped, as ZoneNeutralDateTime{dateTime} drops it
         */
        nonvirtual ZoneNeutralDateTime GetClockReading () const;

    public:
        /**
         *  \brief The moment: the DateTime, where the time zone is known - else the clock reading read in tz (DateTime{clockReading,
         *         tz})
         */
        nonvirtual DateTime ReadIn (const Timezone& tz) const;

    public:
        /**
         *  \brief As text - the DateTime's, or the ZoneNeutralDateTime's: so kISO8601Format with its offset, or with none
         *
         *  \pre a ZoneNeutralDateTime's format is not DateTime::kHTTPDateFormat: an HTTP date is a moment, in GMT
         */
        nonvirtual Characters::String Format (DateTime::LocaleIndependentFormat format) const;

    public:
        /**
         *  @see Characters::ToString ();
         */
        nonvirtual Characters::String ToString () const;

    public:
        /**
         *  \brief The same kind, and equal as that kind compares - a DateTime by moment
         */
        nonvirtual bool operator== (const OptionallyZonedDateTime& rhs) const = default;

    private:
        // what text that may name a time zone or not reads as (@see Parse)
        static OptionallyZonedDateTime FromParsed_ (const DateTime::Parsed_& parsed);

    private:
        variant<DateTime, ZoneNeutralDateTime> fValue_;
    };

}

/*
 ********************************************************************************
 ***************************** Implementation Details ***************************
 ********************************************************************************
 */
#include "OptionallyZonedDateTime.inl"

#endif /*_Stroika_Foundation_Time_OptionallyZonedDateTime_h_*/
