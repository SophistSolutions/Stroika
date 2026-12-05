/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */

namespace Stroika::Foundation::Time {

    /*
     ********************************************************************************
     ***************************** ZoneNeutralDateTime ******************************
     ********************************************************************************
     */

    inline constexpr ZoneNeutralDateTime::ZoneNeutralDateTime (const Date& date, const TimeOfDay& timeOfDay) noexcept
        : fDate_{date}
        , fTimeOfDay_{timeOfDay}
    {
    }
    inline constexpr ZoneNeutralDateTime::ZoneNeutralDateTime (const DateTime& dateTime) noexcept
        : fDate_{dateTime.GetDate ()}
        , fTimeOfDay_{dateTime.GetTimeOfDay ().value_or (TimeOfDay{0})}
    {
    }
    inline constexpr Date ZoneNeutralDateTime::GetDate () const noexcept
    {
        return fDate_;
    }
    inline constexpr TimeOfDay ZoneNeutralDateTime::GetTimeOfDay () const noexcept
    {
        return fTimeOfDay_;
    }
    inline Characters::String ZoneNeutralDateTime::ToString () const
    {
        return DateTime{fDate_, fTimeOfDay_}.ToString (); // as a DateTime with no time zone shows
    }

}
