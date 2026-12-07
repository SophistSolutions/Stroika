/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#include <chrono>

#include "Stroika/Foundation/Time/Clock.h"

namespace Stroika::Foundation::Time {

    /*
     ********************************************************************************
     ********************************** DateTime ************************************
     ********************************************************************************
     */

    inline constexpr DateTime::DateTime (const DateTime& dt, const Date& updateDate) noexcept
        : fTimezone_{dt.GetTimezone ()}
        , fDate_{updateDate}
        , fTimeOfDay_{dt.GetTimeOfDay ().has_value () ? optional<TimeOfDay> (*dt.GetTimeOfDay ()) : nullopt}
    {
    }
    inline constexpr DateTime::DateTime (const DateTime& dt, const TimeOfDay& updateTOD) noexcept
        : fTimezone_{dt.GetTimezone ()}
        , fDate_{dt.GetDate ()}
        , fTimeOfDay_{updateTOD}
    {
    }
    inline constexpr DateTime::DateTime (const Date& date, const optional<TimeOfDay>& timeOfDay, const Timezone& tz) noexcept
        : fTimezone_{tz}
        , fDate_{date}
        , fTimeOfDay_{timeOfDay}
    {
        if (tz == Timezone::kLocalTime) {
            fTimezone_ = LocalTimezoneFor_ (date, timeOfDay); // resolved now - so not in a constant expression
        }
    }
    template <Private_::IClockTimePoint_ T>
    DateTime::DateTime (T timePoint)
        : DateTime{[&] () {
            if constexpr (same_as<typename T::clock, chrono::system_clock>) {
                return FromSysTime_ (timePoint); // in its own precision: a floating-point one rounded, not first cast down
            }
            else {
                return FromSysTime_ (Time::clock_cast<chrono::system_clock> (timePoint));
            }
        }()}
    {
    }
    template <typename DURATION>
    DateTime::DateTime (const Common::StdCompat::zoned_time<DURATION>& zonedTime)
        : DateTime{DateTime{zonedTime.get_sys_time ()}.AsTimezone (Timezone{zonedTime.get_time_zone ()})}
    {
    }
    template <typename DURATION>
    DateTime::DateTime (const Common::StdCompat::local_time<DURATION>& clockReading, const Timezone& tz)
        : DateTime{Date{chrono::year_month_day{chrono::sys_days{chrono::floor<chrono::days> (clockReading).time_since_epoch ()}}},
                   TimeOfDay{clockReading - chrono::floor<chrono::days> (clockReading)}, tz}
    {
    }
    template <typename DURATION>
    DateTime DateTime::FromSysTime_ (const time_point<chrono::system_clock, DURATION>& t)
    {
        // split in t's own precision: as nanoseconds since the Epoch it could overflow (beyond 2262)
        const auto          wholeSeconds = chrono::floor<chrono::seconds> (t);
        time_t              seconds      = static_cast<time_t> (wholeSeconds.time_since_epoch ().count ());
        chrono::nanoseconds fraction     = Private_::ToNanoseconds_ (t - wholeSeconds);
        if (fraction >= chrono::seconds{1}) [[unlikely]] {
            ++seconds; // a floating-point t, rounded up to the next second
            fraction -= chrono::seconds{1};
        }
        return FromUnixTime_ (seconds, static_cast<uint32_t> (fraction.count ()));
    }
    inline constexpr DateTime DateTime::kMin{Date::kMin, optional<TimeOfDay>{TimeOfDay::kMin}, Timezone::kUTC};
    inline constexpr DateTime DateTime::kMax{Date::kMax, optional<TimeOfDay>{TimeOfDay::kMax}, Timezone::kUTC};
    inline constexpr Date     DateTime::GetDate () const noexcept
    {
        return fDate_;
    }
    inline constexpr optional<TimeOfDay> DateTime::GetTimeOfDay () const noexcept
    {
        return fTimeOfDay_;
    }
    inline constexpr uint32_t DateTime::GetNanoseconds_ () const
    {
        return fTimeOfDay_.has_value () ? fTimeOfDay_->GetNanoseconds () : 0;
    }
    inline DateTime DateTime::Parse (const String& rep, const locale& l)
    {
        return Parse (rep, l, kDefaultParseFormats);
    }
    inline auto DateTime::ParseQuietly (const String& rep, const String& formatPattern, size_t* consumedCharacters)
        -> Common::StdCompat::expected<DateTime, FormatException>
    {
        return ParseQuietly (rep, locale{}, formatPattern, consumedCharacters);
    }
    inline auto DateTime::ParseQuietly (const String& rep, const locale& l, const String& formatPattern, size_t* consumedCharacters)
        -> Common::StdCompat::expected<DateTime, FormatException>
    {
        if (not rep.empty ()) [[likely]] {
            if (optional<DateTime> r = ParseQuietly_ (rep.As<wstring> (), use_facet<time_get<wchar_t>> (l), formatPattern, consumedCharacters)) {
                return *r;
            }
        }
        return Common::StdCompat::unexpected<FormatException>{FormatException::kThe};
    }
#if !qCompilerAndStdLib_template_requires_doesnt_work_with_specialization_Buggy
    template <>
    time_t DateTime::As_Simple_ () const;
    template <>
    tm DateTime::As_Simple_ () const;
    template <>
    timespec DateTime::As_Simple_ () const;
#endif
    template <>
    inline Date DateTime::As_Simple_ () const
    {
        return fDate_;
    }
    template <>
    inline Characters::String DateTime::As_Simple_ () const
    {
        return this->Format ();
    }
    template <typename CLOCK_T, typename DURATION_T>
    time_point<CLOCK_T, DURATION_T> DateTime::As_TP_ () const
    {
        auto t = Time::clock_cast<CLOCK_T> (AsSystemClockTimePoint_ ());
        if constexpr (same_as<DURATION_T, chrono::system_clock::duration>) {
            return t;
        }
        else {
            return chrono::time_point_cast<DURATION_T> (t);
        }
    }
#if not qCompilerAndStdLib_member_template_defined_after_class_ICE_Buggy
    template <typename T>
    inline T DateTime::As () const
#if !qCompilerAndStdLib_template_requires_doesnt_work_with_specialization_Buggy
        requires (Common::IAnyOf<T, time_t, struct tm, struct timespec, Date, Characters::String
#if qStroika_Platform_Windows
                                 ,
                                 SYSTEMTIME
#endif
                                 > or
                  Private_::IClockTimePoint_<T> or Private_::IZonedTime_<T> or Private_::ILocalTime_<T>)
#endif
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
#endif
    inline constexpr Timezone DateTime::GetTimezone () const noexcept
    {
        return fTimezone_;
    }
    inline weak_ordering DateTime::operator<=> (const DateTime& rhs) const
    {
        return ThreeWayComparer{}(*this, rhs);
    }
    inline bool DateTime::operator== (const DateTime& rhs) const
    {
        return EqualsComparer{}(*this, rhs);
    }
    static_assert (totally_ordered<DateTime>);
    static_assert (three_way_comparable<DateTime, weak_ordering> and not three_way_comparable<DateTime, strong_ordering>);

    /*
     ********************************************************************************
     *************************** DateTime::EqualsComparer ***************************
     ********************************************************************************
     */

    constexpr DateTime::EqualsComparer::EqualsComparer (DateTimeSupport::CompareStyle compareStyle) noexcept
        : fCompareStyle{compareStyle}
    {
    }
    inline bool DateTime::EqualsComparer::operator() (const DateTime& lhs, const DateTime& rhs) const
    {
        if (fCompareStyle == DateTimeSupport::CompareStyle::eByMoment and lhs.GetTimezone () != rhs.GetTimezone ()) {
            return ThreeWayComparer{}(lhs, rhs) == 0; // both converted to UTC
        }
        return lhs.GetDate () == rhs.GetDate () and lhs.GetTimeOfDay () == rhs.GetTimeOfDay () and
               lhs.GetTimezone () == rhs.GetTimezone () and lhs.fLaterPass_ == rhs.fLaterPass_;
    }

    /*
     ********************************************************************************
     ************************* DateTime::ThreeWayComparer ***************************
     ********************************************************************************
     */

    constexpr DateTime::ThreeWayComparer::ThreeWayComparer (DateTimeSupport::CompareStyle compareStyle) noexcept
        : fCompareStyle{compareStyle}
    {
    }

}

namespace Stroika::Foundation::Time {
    Common::StroikaNaming          EnumNamingRule (DateTime::LocaleIndependentFormat);
    constexpr Common::EnumNameText EnumeratorName (DateTime::LocaleIndependentFormat e, Common::EnumNameText byRule)
    {
        switch (e) {
            case DateTime::LocaleIndependentFormat::eHTTPDate:
                return "HTTP-date";
            default:
                return byRule;
        }
    }
    constexpr Common::EnumNameText EnumeratorName (DateTime::NonStandardPrintFormat e, Common::EnumNameText byRule)
    {
        switch (e) {
            case DateTime::NonStandardPrintFormat::eCurrentLocale_WithZerosStripped:
                return "CurrentLocaleWithZerosStripped";
            default:
                return byRule;
        }
    }
}

namespace Stroika::Foundation::Traversal::RangeSupport {
    inline constexpr Time::DateTime DefaultTraits<Time::DateTime>::kLowerBound{Time::DateTime::kMin};
    inline constexpr Time::DateTime DefaultTraits<Time::DateTime>::kUpperBound{Time::DateTime::kMax};
}
