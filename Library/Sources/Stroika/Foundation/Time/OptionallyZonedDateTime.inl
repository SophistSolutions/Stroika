/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */

namespace Stroika::Foundation::Time {

    /*
     ********************************************************************************
     ************************** OptionallyZonedDateTime *****************************
     ********************************************************************************
     */

    inline OptionallyZonedDateTime::OptionallyZonedDateTime (const DateTime& dateTime)
        : fValue_{dateTime}
    {
    }
    inline OptionallyZonedDateTime::OptionallyZonedDateTime (const ZoneNeutralDateTime& clockReading)
        : fValue_{clockReading}
    {
    }
    inline optional<DateTime> OptionallyZonedDateTime::GetDateTime () const
    {
        if (const DateTime* dateTime = get_if<DateTime> (&fValue_)) {
            return *dateTime;
        }
        return nullopt;
    }
    inline ZoneNeutralDateTime OptionallyZonedDateTime::GetClockReading () const
    {
        if (const DateTime* dateTime = get_if<DateTime> (&fValue_)) {
            return ZoneNeutralDateTime{*dateTime};
        }
        return get<ZoneNeutralDateTime> (fValue_);
    }
    inline DateTime OptionallyZonedDateTime::ReadIn (const Timezone& tz) const
    {
        if (const DateTime* dateTime = get_if<DateTime> (&fValue_)) {
            return *dateTime;
        }
        return DateTime{get<ZoneNeutralDateTime> (fValue_), tz};
    }

}
