/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */

namespace Stroika::Foundation::Time {

    namespace Private_ {
        /*
         *  d to the nanosecond: a floating-point duration rounded to the nearest - a Duration's 12.1 seconds is stored just
         *  below 12.1, so flooring it would give 12.099999999 - and an integral one finer than a nanosecond floored (the rest
         *  dropped)
         */
        template <typename REP, typename PERIOD>
        constexpr chrono::nanoseconds ToNanoseconds_ (const chrono::duration<REP, PERIOD>& d)
        {
            if constexpr (chrono::treat_as_floating_point_v<REP>) {
                return chrono::round<chrono::nanoseconds> (d);
            }
            else {
                return chrono::floor<chrono::nanoseconds> (d);
            }
        }
        /*
         *  sinceMidnight to the nanosecond (ToNanoseconds_), the day's last nanosecond at most: a floating-point sinceMidnight
         *  within half a nanosecond of 24 hours rounds up to 24 hours
         */
        template <typename REP, typename PERIOD>
        constexpr chrono::nanoseconds NanosecondsSinceMidnight_ (const chrono::duration<REP, PERIOD>& sinceMidnight)
        {
            const chrono::nanoseconds ns = ToNanoseconds_ (sinceMidnight);
            return ns < chrono::hours{24} ? ns : chrono::nanoseconds{chrono::hours{24}} - chrono::nanoseconds{1};
        }
    }

    /*
     ********************************************************************************
     ************************************ TimeOfDay *********************************
     ********************************************************************************
     */

    inline constexpr TimeOfDay::TimeOfDay (uint32_t t)
        : fSeconds_{t}
    {
        Require (t < kSecondsPerDay);
        Assert (fSeconds_ < kSecondsPerDay);
    }
    inline constexpr TimeOfDay::TimeOfDay (unsigned int hour, unsigned int minute, unsigned int seconds, unsigned int nanoseconds)
        : fSeconds_{static_cast<uint32_t> (((hour * 60) + minute) * 60 + min (seconds, 59u))} // 60, a leap second, read as 59
        , fNanoseconds_{nanoseconds}
    {
        Require (hour < 24 and minute < 60 and seconds <= 60 and nanoseconds < 1'000'000'000);
        Ensure (fSeconds_ < kSecondsPerDay and fNanoseconds_ < 1'000'000'000);
    }
    // its work in the member-initializer list: VS2022 (MSVC 19.44) crashes (C1001) compiling it in this constexpr constructor's body
    template <typename REP, typename PERIOD>
    constexpr TimeOfDay::TimeOfDay (const chrono::duration<REP, PERIOD>& sinceMidnight)
        : fSeconds_{static_cast<uint32_t> (chrono::floor<chrono::seconds> (Private_::NanosecondsSinceMidnight_ (sinceMidnight)).count ())}
        , fNanoseconds_{static_cast<uint32_t> ((Private_::NanosecondsSinceMidnight_ (sinceMidnight) % chrono::seconds{1}).count ())}
    {
        Require (sinceMidnight.count () >= 0 and sinceMidnight < chrono::hours{24});
        Ensure (fSeconds_ < kSecondsPerDay and fNanoseconds_ < 1'000'000'000);
    }
    template <typename REP, typename PERIOD>
    TimeOfDay::TimeOfDay (const chrono::duration<REP, PERIOD>& sinceMidnight, DataExchange::ValidationStrategy validationStrategy)
        : TimeOfDay{0u}
    {
        if (not(sinceMidnight.count () >= 0 and sinceMidnight < chrono::hours{24})) [[unlikely]] {
            if (validationStrategy == DataExchange::ValidationStrategy::eThrow) {
                Execution::Throw (FormatException::kThe);
            }
            Require (false);
        }
        *this = TimeOfDay{sinceMidnight};
    }
    template <typename DURATION>
    constexpr TimeOfDay::TimeOfDay (const chrono::hh_mm_ss<DURATION>& hms)
        : TimeOfDay{hms.to_duration ()}
    {
    }
    inline constexpr TimeOfDay    TimeOfDay::kMin{0};
    inline constexpr TimeOfDay    TimeOfDay::kMax{chrono::nanoseconds{chrono::hours{24}} - chrono::nanoseconds{1}};
    inline constexpr unsigned int TimeOfDay::GetAsSecondsCount () const
    {
        Ensure (fSeconds_ < kSecondsPerDay);
        return fSeconds_;
    }
    inline constexpr uint32_t TimeOfDay::GetNanoseconds () const
    {
        Ensure (fNanoseconds_ < 1'000'000'000);
        return fNanoseconds_;
    }
    template <typename T>
    constexpr T TimeOfDay::As () const
        requires (Common::IDuration<T> or Private_::IHHMMSS_<T>)
    {
        const chrono::nanoseconds sinceMidnight = chrono::seconds{fSeconds_} + chrono::nanoseconds{fNanoseconds_};
        if constexpr (Common::IDuration<T>) {
            return chrono::floor<T> (sinceMidnight);
        }
        else {
            return T{chrono::floor<typename Private_::IsHHMMSS_<T>::Duration> (sinceMidnight)};
        }
    }
    constexpr uint8_t TimeOfDay::GetHours () const
    {
        uint32_t n = GetAsSecondsCount () / (60 * 60);
        Ensure (0 <= n and n <= 23);
        return static_cast<uint8_t> (n);
    }
    constexpr uint8_t TimeOfDay::GetMinutes () const
    {
        uint32_t n = GetAsSecondsCount ();
        n -= GetHours () * 60 * 60;
        n /= 60;
        Ensure (0 <= n and n <= 59);
        return static_cast<uint8_t> (n);
    }
    constexpr uint8_t TimeOfDay::GetSeconds () const
    {
        uint32_t n = GetAsSecondsCount ();
        n -= GetHours () * 60 * 60;
        n -= GetMinutes () * 60;
        Ensure (0 <= n and n <= 59);
        return static_cast<uint8_t> (n);
    }
    inline String TimeOfDay::ToString () const
    {
        return Format ();
    }

}

namespace Stroika::Foundation::Time {
    constexpr Common::EnumNameText EnumeratorName (TimeOfDay::NonStandardPrintFormat e, Common::EnumNameText byRule)
    {
        switch (e) {
            case TimeOfDay::NonStandardPrintFormat::eCurrentLocale_WithZerosStripped:
                return "CurrentLocaleWithZerosStripped";
            default:
                return byRule;
        }
    }
}
