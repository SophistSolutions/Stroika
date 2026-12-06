/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#include "Stroika/Foundation/StroikaPreComp.h"

#include "Stroika/Foundation/Characters/StringBuilder.h"
#include "Stroika/Foundation/Time/OptionallyZonedDateTime.h"

#include "ZoneNeutralDateTime.h"

using namespace Stroika::Foundation;
using namespace Stroika::Foundation::Characters;
using namespace Stroika::Foundation::Time;

/*
 ********************************************************************************
 ***************************** ZoneNeutralDateTime ******************************
 ********************************************************************************
 */

ZoneNeutralDateTime ZoneNeutralDateTime::Now () noexcept
{
    return ZoneNeutralDateTime{DateTime::Now ()};
}

ZoneNeutralDateTime ZoneNeutralDateTime::Now (const Timezone& tz)
{
    return ZoneNeutralDateTime{DateTime::Now ().AsTimezone (tz)};
}

ZoneNeutralDateTime ZoneNeutralDateTime::Parse (const String& rep, DateTime::LocaleIndependentFormat format)
{
    return OptionallyZonedDateTime::Parse (rep, format).GetClockReading ();
}

ZoneNeutralDateTime ZoneNeutralDateTime::Parse (const String& rep, const locale& l)
{
    return OptionallyZonedDateTime::Parse (rep, l).GetClockReading ();
}

ZoneNeutralDateTime ZoneNeutralDateTime::Parse (const String& rep, const locale& l, const String& formatPattern)
{
    return OptionallyZonedDateTime::Parse (rep, l, formatPattern).GetClockReading ();
}

ZoneNeutralDateTime ZoneNeutralDateTime::Parse (const String& rep, const String& formatPattern)
{
    return Parse (rep, locale{}, formatPattern);
}

auto ZoneNeutralDateTime::ParseQuietly (const String& rep, DateTime::LocaleIndependentFormat format)
    -> Common::StdCompat::expected<ZoneNeutralDateTime, DateTime::FormatException>
{
    auto r = OptionallyZonedDateTime::ParseQuietly (rep, format);
    if (not r) [[unlikely]] {
        return Common::StdCompat::unexpected<DateTime::FormatException>{r.error ()};
    }
    return r->GetClockReading ();
}

auto ZoneNeutralDateTime::ParseQuietly (const String& rep, const locale& l, const String& formatPattern)
    -> Common::StdCompat::expected<ZoneNeutralDateTime, DateTime::FormatException>
{
    auto r = OptionallyZonedDateTime::ParseQuietly (rep, l, formatPattern);
    if (not r) [[unlikely]] {
        return Common::StdCompat::unexpected<DateTime::FormatException>{r.error ()};
    }
    return r->GetClockReading ();
}

String ZoneNeutralDateTime::Format (DateTime::LocaleIndependentFormat format) const
{
    switch (format) {
        case DateTime::LocaleIndependentFormat::eISO8601: {
            StringBuilder r = fDate_.Format (Date::kISO8601Format);
            r << "T"sv << fTimeOfDay_.Format (TimeOfDay::kISO8601Format);
            return r;
        }
        case DateTime::LocaleIndependentFormat::eRFC1123: {
            // its date and time as a DateTime writes them (in English, whatever the locale) - with no zone after them
            static const String kFormat_{"%a, %d %b %Y %H:%M:%S"sv};
            return DateTime{fDate_, fTimeOfDay_, Timezone::kUTC}.Format (locale::classic (), kFormat_);
        }
        default: {
            RequireNotReached (); // an HTTP date is a moment, in GMT
            return String{};
        }
    }
}

String ZoneNeutralDateTime::Format (const locale& l) const
{
    // its date and time of day as a DateTime writes them - unconverted, in UTC: a locale's formats name no time zone
    return DateTime{fDate_, fTimeOfDay_, Timezone::kUTC}.Format (l);
}

String ZoneNeutralDateTime::Format (const locale& l, const String& formatPattern) const
{
    return DateTime{fDate_, fTimeOfDay_, Timezone::kUTC}.Format (l, formatPattern);
}

String ZoneNeutralDateTime::ToString () const
{
    return DateTime{fDate_, fTimeOfDay_, Timezone::kUTC}.Format (); // as DateTime's ToString (), without its time zone
}
