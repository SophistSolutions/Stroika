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

    inline constexpr DateTime::DateTime (const Date& d) noexcept
        : fTimezone_{Timezone::kUnknown}
        , fDate_{d}
    {
    }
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
    inline constexpr DateTime::DateTime (const Date& date, const optional<TimeOfDay>& timeOfDay, const optional<Timezone>& tz) noexcept
        : fTimezone_{tz}
        , fDate_{date}
        , fTimeOfDay_{timeOfDay}
    {
        if (tz == Timezone::kLocalTime) {
            fTimezone_ = LocalTimezoneFor_ (date, timeOfDay); // resolved now - so not in a constant expression
        }
    }
    template <Common::ITimePoint T>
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
    inline constexpr DateTime DateTime::kMin{Date::kMin, optional<TimeOfDay>{TimeOfDay::kMin}, Timezone::kUnknown};
    inline constexpr DateTime DateTime::kMax{Date::kMax, optional<TimeOfDay>{TimeOfDay::kMax}, Timezone::kUnknown};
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
    template <typename T>
    inline T DateTime::As () const
#if !qCompilerAndStdLib_template_requires_doesnt_work_with_specialization_Buggy
        requires (Common::IAnyOf<T, time_t, struct tm, struct timespec, Date, Characters::String
#if qStroika_Platform_Windows
                                 ,
                                 SYSTEMTIME
#endif
                                 > or
                  Common::ITimePoint<T>)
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
        else if constexpr (Common::ITimePoint<T>) {
            return As_TP_<typename T::clock, typename T::duration> ();
        }
    }
    inline Date DateTime::GetToday () noexcept
    {
        return Now ().GetDate ();
    }
    inline constexpr optional<Timezone> DateTime::GetTimezone () const noexcept
    {
        return fTimezone_;
    }
    inline strong_ordering DateTime::operator<=> (const DateTime& rhs) const
    {
        return ThreeWayComparer{}(*this, rhs);
    }
    inline bool DateTime::operator== (const DateTime& rhs) const
    {
        return EqualsComparer{}(*this, rhs);
    }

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
