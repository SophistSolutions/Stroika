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
