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
    template <typename DURATION>
    constexpr ZoneNeutralDateTime::ZoneNeutralDateTime (const Common::StdCompat::local_time<DURATION>& clockReading)
        : fDate_{chrono::year_month_day{chrono::sys_days{chrono::floor<chrono::days> (clockReading).time_since_epoch ()}}}
        , fTimeOfDay_{clockReading - chrono::floor<chrono::days> (clockReading)}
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
#if not qCompilerAndStdLib_member_template_defined_after_class_ICE_Buggy
    template <typename T>
    constexpr T ZoneNeutralDateTime::As () const
        requires (Private_::ILocalTime_<T>)
    {
        const Common::StdCompat::local_time<chrono::days> midnight{chrono::sys_days{fDate_.As<chrono::year_month_day> ()}.time_since_epoch ()};
        return chrono::floor<typename T::duration> (midnight + fTimeOfDay_.As<chrono::nanoseconds> ());
    }
#endif

}
