/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#include <cmath>

#include "Stroika/Foundation/Debug/Assertions.h"
#include "Stroika/Foundation/Math/Common.h"

namespace Stroika::Foundation::Time {

    /*
     ********************************************************************************
     ******************************* Time::GetTickCount *****************************
     ********************************************************************************
     */

    inline TimePointSeconds GetTickCount () noexcept
    {
        return RealtimeClock::now ();
    }

    ////////////////// DEPRECATED STUFF BELOW

    DISABLE_COMPILER_MSC_WARNING_START (4996);
    DISABLE_COMPILER_GCC_WARNING_START ("GCC diagnostic ignored \"-Wdeprecated-declarations\"");
    DISABLE_COMPILER_CLANG_WARNING_START ("clang diagnostic ignored \"-Wdeprecated-declarations\"");
    [[deprecated ("Since Stroika v3.0d5 use kInfinity")]] constexpr DurationSeconds kInfinite =
        DurationSeconds{numeric_limits<DurationSeconds::rep>::infinity ()};
    using DurationSecondsType [[deprecated ("Since Stroika v3.0d5 - use DurationSeconds or TimePointSeconds")]] = double;

    template <typename Clock, typename Duration>
    [[deprecated ("Since Stroika v3.0d5 - use TimePointSeconds")]] inline DurationSecondsType
    time_point2DurationSeconds (const time_point<Clock, Duration>& tp)
    {
        return TimePointSeconds{tp}.time_since_epoch ().count ();
    }
    template <typename Clock, typename Duration>
    [[deprecated ("Since Stroika v3.0d5 - use TimePointSeconds")]] time_point<Clock, Duration> DurationSeconds2time_point (DurationSecondsType t)
    {
        Require (t >= 0);
        return TimePointSeconds{DurationSeconds{t}};
    }
    DISABLE_COMPILER_MSC_WARNING_END (4996);
    DISABLE_COMPILER_GCC_WARNING_END ("GCC diagnostic ignored \"-Wdeprecated-declarations\"");
    DISABLE_COMPILER_CLANG_WARNING_END ("clang diagnostic ignored \"-Wdeprecated-declarations\"");

}

namespace Stroika::Foundation::Traversal::RangeSupport {

    /*
     ********************************************************************************
     *********** Traversal::RangeSupport::DefaultTraits<Time::DurationSeconds> ******
     ********************************************************************************
     */

    inline auto DefaultTraits<Time::DurationSeconds>::GetNext (value_type i) -> value_type
    {
        using namespace Time;
        return DurationSeconds{nextafter (i.count (), numeric_limits<DurationSeconds::rep>::max ())};
    }
    inline auto DefaultTraits<Time::DurationSeconds>::GetPrevious (value_type i) -> value_type
    {
        using namespace Time;
        return DurationSeconds{nextafter (i.count (), numeric_limits<DurationSeconds::rep>::min ())};
    }
    constexpr auto DefaultTraits<Time::DurationSeconds>::Difference (Common::ArgByValueType<value_type> lhs,
                                                                     Common::ArgByValueType<value_type> rhs) -> SignedDifferenceType
    {
        return rhs - lhs;
    }

    /*
     ********************************************************************************
     *********** Traversal::RangeSupport::DefaultTraits<Time::TimePointSeconds> *****
     ********************************************************************************
     */

    inline auto DefaultTraits<Time::TimePointSeconds>::GetNext (value_type i) -> value_type
    {
        using namespace Time;
        return TimePointSeconds{
            TimePointSeconds::duration{nextafter (i.time_since_epoch ().count (), numeric_limits<TimePointSeconds::duration::rep>::max ())}};
    }
    inline auto DefaultTraits<Time::TimePointSeconds>::GetPrevious (value_type i) -> value_type
    {
        using namespace Time;
        return TimePointSeconds{
            TimePointSeconds::duration{nextafter (i.time_since_epoch ().count (), numeric_limits<TimePointSeconds::duration::rep>::min ())}};
    }
    constexpr auto DefaultTraits<Time::TimePointSeconds>::Difference (Common::ArgByValueType<value_type> lhs,
                                                                      Common::ArgByValueType<value_type> rhs) -> SignedDifferenceType
    {
        return rhs - lhs;
    }

    /*
     ********************************************************************************
     * RangeSupport::DefaultTraits<chrono::time_point<Time::DisplayedRealtimeClock, Time::DurationSeconds>> *
     ********************************************************************************
     */

    inline auto DefaultTraits<chrono::time_point<Time::DisplayedRealtimeClock, Time::DurationSeconds>>::GetNext (value_type i) -> value_type
    {
        using namespace Time;
        return value_type{value_type::duration{nextafter (i.time_since_epoch ().count (), numeric_limits<value_type::duration::rep>::max ())}};
    }
    inline auto DefaultTraits<chrono::time_point<Time::DisplayedRealtimeClock, Time::DurationSeconds>>::GetPrevious (value_type i) -> value_type
    {
        using namespace Time;
        return value_type{value_type::duration{nextafter (i.time_since_epoch ().count (), numeric_limits<value_type::duration::rep>::min ())}};
    }
    constexpr auto DefaultTraits<chrono::time_point<Time::DisplayedRealtimeClock, Time::DurationSeconds>>::Difference (
        Common::ArgByValueType<value_type> lhs, Common::ArgByValueType<value_type> rhs) -> SignedDifferenceType
    {
        return rhs - lhs;
    }

}
