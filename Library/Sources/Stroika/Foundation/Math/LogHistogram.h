/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#ifndef _Stroika_Foundation_Math_LogHistogram_h_
#define _Stroika_Foundation_Math_LogHistogram_h_ 1

#include "Stroika/Foundation/StroikaPreComp.h"

#include <chrono>
#include <cstdint>
#include <optional>
#include <ranges>
#include <vector>

#include "Stroika/Foundation/Common/Common.h"
#include "Stroika/Foundation/Common/Concepts.h"
#include "Stroika/Foundation/Common/CountedValue.h"
#include "Stroika/Foundation/Containers/Sequence.h"
#include "Stroika/Foundation/Math/Statistics.h"
#include "Stroika/Foundation/Traversal/Range.h"

/**
 *  \file
 *
 *  \note Code-Status:  <a href="Code-Status.md#Alpha">Alpha</a>
 */

namespace Stroika::Foundation::Time {
    class Duration;
}

namespace Stroika::Foundation::Math {

    namespace Private_ {
        /*
         *  The range LogHistogram<T>::Options spans by default (@see LogHistogram::Options)
         */
        template <typename T>
        constexpr T LogHistogramDefaultMin_ ();
        template <typename T>
        constexpr T LogHistogramDefaultMax_ ();

        /*
         *  An integer, or a duration counting whole ticks: a LogHistogram rounds its percentiles, and its buckets' bounds, to
         *  whole units
         */
        template <typename T>
        concept ICountsWholeUnits_ = integral<T> or (IChronoDuration_<T> and not chrono::treat_as_floating_point_v<typename T::rep>);
    }

    /**
     *  \brief Percentiles - the median, the 95th percentile... - of running data (values added one at a time, as for
     *         RunningStatistics), in a small, fixed space; and combinable: the LogHistograms of each 5 minutes add up to the
     *         hour's
     *
     *  What it is for: a program measures something over and over (e.g. a server's response times) and wants their
     *  percentiles: the median, or the 95th percentile ("p95": 95% of the responses were faster than it - which shows how
     *  slow the slow ones get, as an average does not). Computing a percentile exactly takes every value, sorted. A
     *  LogHistogram keeps instead how many values fell in each of a fixed set of buckets (each a range of values) - small,
     *  however many values - and reads a percentile back from those counts: within 1% of the exact one, by default.
     *
     *  And counts combine, where percentiles do not. A program that stores a summary row for each 5 minutes cannot get an
     *  hour's p95 from the twelve rows' p95s - neither their average nor their greatest is it. But with a LogHistogram in each
     *  row, the twelve add up (operator+=), bucket for bucket, to exactly the LogHistogram of all the hour's values - and the
     *  hours' to a day's. (RunningStatistics does the same for the count, mean, least and greatest values and standard
     *  deviation; a LogHistogram adds the percentiles.)
     *
     *  Why "Log": the buckets widen with the value - each about 2% wider than the one below it, their bounds evenly spaced
     *  on a log scale - so a percentile is read back within the same fraction of the real one, whether small or large: 1% of
     *  100 microseconds is 1 microsecond, of 2 seconds 20 milliseconds. Buckets of one width cannot do that over a wide
     *  range: narrow enough for the small values, they would be far too many to reach the large ones.
     *
     *  What to choose (Options): how precise (1% by default), and the range the buckets cover - by default, suited to
     *  latencies, 1 microsecond to 1 hour (about 1100 buckets, at 1%). A value below the range is counted in one underflow
     *  bucket (zero and negative values too), a value above it in one overflow bucket; and the least and greatest values are
     *  kept exactly, so the 0th and 100th percentiles are exact, and an outlier past the range still shows.
     *
     *  How precise, exactly - the scheme of DDSketch (@see below): each bucket's upper bound is (1 + a) / (1 - a) times its
     *  lower bound, a being the relative error the Options give; GetPercentile reports the bucket's lower bound times
     *  (1 + a), which is also its upper bound times (1 - a), and so within a of every value in the bucket.
     *
     *  Costs: one count (8 bytes) per bucket in memory - about 9KB, by default - so adding a value (one log ()) or another
     *  LogHistogram is quick. Stored (GetState (), or ObjectVariantMapper's AddCommonType), it keeps only the buckets holding
     *  values: a few dozen, for a few hundred similar latencies.
     *
     *  T is a built-in arithmetic type, or a chrono::duration (Time::Duration among them), as for RunningStatistics. Inside,
     *  a value is a double - a duration as a count of its period (seconds, for Time::Duration) - and a percentile comes back
     *  as a T: of Durations, a Duration.
     *
     *  \par Example Usage:
     *      \code
     *          LogHistogram<Duration> responseTimes;
     *          for (Duration t : measured) {
     *              responseTimes += t;
     *          }
     *          optional<Duration> median = responseTimes.GetPercentile (50);
     *          optional<Duration> p95    = responseTimes.GetPercentile (95); // within 1% of the exact 95th percentile
     *      \endcode
     *
     *  \par Example Usage: an hour's percentiles, from its 5-minute rows
     *      \code
     *          LogHistogram<Duration> fiveMinutes;
     *          for (Duration latency : probeLatencies) {
     *              fiveMinutes += latency;
     *          }
     *          ...
     *          LogHistogram<Duration> hour;
     *          for (const LogHistogram<Duration>& r : twelveFiveMinuteRows) {
     *              hour += r;
     *          }
     *          optional<Duration> hourlyP95 = hour.GetPercentile (95); // within 1% of the 95th percentile of the hour's latencies
     *      \endcode
     *
     *  \see https://arxiv.org/abs/1908.10693 - Masson, Rim and Lee, "DDSketch: A Fast and Fully-Mergeable Quantile Sketch with
     *       Relative-Error Guarantees" (2019)
     *
     *  \note   \em Thread-Safety   <a href="Thread-Safety.md#C++-Standard-Thread-Safety">C++-Standard-Thread-Safety</a>
     */
    template <typename T>
    class LogHistogram {
        static_assert (Common::IBuiltinArithmetic<T> or Private_::IChronoDuration_<T>,
                       "LogHistogram<T> places each value by its log, as a double: T is a built-in arithmetic type, or a chrono::duration");

    public:
        using value_type = T;

    public:
        /**
         *  \brief How precise its percentiles are (fRelativeError), and the range of values its buckets cover (fMin to fMax)
         *
         *  Two LogHistograms combine only with equal Options (operator+=). The defaults suit latencies: within 1%, from 1
         *  microsecond to 1 hour - for a duration T, in its ticks, from one tick where that is longer (1ms, for
         *  chrono::milliseconds; a T whose tick is an hour or more has no default range); for a floating point T, in seconds; for
         *  an integer T, from 1 to its greatest value.
         */
        struct Options {
            /**
             *  \brief Each percentile reported is within this fraction of a real value (0.01: within 1%) - each bucket's upper
             *         bound is (1 + fRelativeError) / (1 - fRelativeError) times its lower bound
             */
            double fRelativeError{0.01};

            /**
             *  \brief The lower bound of the first bucket: a value below it is counted in the underflow bucket. Above 0.
             */
            T fMin{Private_::LogHistogramDefaultMin_<T> ()};

            /**
             *  \brief The upper bound of the last bucket (which holds it): a value above it is counted in the overflow bucket
             */
            T fMax{Private_::LogHistogramDefaultMax_<T> ()};

            /**
             *  \brief How many buckets these Options lay out from fMin to fMax (the underflow and overflow buckets apart); missing
             *         where they lay out none a LogHistogram can use - fRelativeError not between 0 and 1, fMin not above 0, fMax
             *         not above fMin - or more than a million (8MB of counts: 1% from a nanosecond to a century takes 2130)
             */
            nonvirtual optional<size_t> GetBucketCount () const;

            bool operator== (const Options&) const = default;
        };

    public:
        /**
         *  \brief All a LogHistogram holds - so it can be stored, and rebuilt (@see LogHistogram (const State&), GetState)
         *
         *  ObjectVariantMapper's AddCommonType<LogHistogram<T>> () maps a LogHistogram as these fields, named "options" (itself
         *  "relativeError", "min" and "max"), "min", "max", "underflowCount", "overflowCount" and "buckets" - each bucket an array
         *  of two numbers, its index and its count. The T values as the mapper writes a T (a Time::Duration exactly - with the
         *  shortest seconds that read back as the same Duration). So one read back equals what was written, and combines as it
         *  did; and what is no LogHistogram's (as LogHistogram (const State&) requires) reads as a
         *  DataExchange::BadFormatException.
         */
        struct State {
            Options     fOptions;          ///< \brief the buckets' layout
            optional<T> fMin;              ///< \brief the least value, exactly; missing just for no values
            optional<T> fMax;              ///< \brief the greatest value, exactly; missing just for no values
            uint64_t    fUnderflowCount{}; ///< \brief how many values were below fOptions.fMin
            uint64_t    fOverflowCount{};  ///< \brief how many values were above fOptions.fMax
            vector<Common::CountedValue<size_t, uint64_t>> fBuckets; ///< \brief each bucket holding values, in order: its index (0 starts at fOptions.fMin), its count

            bool operator== (const State&) const = default;
        };

    public:
        /**
         *  \brief An empty LogHistogram, with the default Options or those given; or one holding the values given; or the one
         *         GetState () described
         *
         *  \pre options.GetBucketCount () - the Options lay out buckets
         *  \pre for the State overload: state.fOptions lay out buckets, each index in state.fBuckets is one of them, and
         *       state.fMin and state.fMax are present (state.fMin not above state.fMax) unless state counts no values
         */
        LogHistogram ();
        explicit LogHistogram (const Options& options); ///< \brief No values, in the buckets options lays out
        template <ranges::range CONTAINER_OF_T>
        explicit LogHistogram (const CONTAINER_OF_T& values, const Options& options = {}); ///< \brief The values given, as if each were added (operator+=)
        explicit LogHistogram (const State& state); ///< \brief Equal to the LogHistogram whose GetState () gave state

    public:
        /**
         *  \brief Add a value (count it in its bucket); or add all of another LogHistogram's values (its counts, bucket for
         *         bucket - itself too)
         *
         *  \pre for a value: not a NaN (which has no place in the order)
         *  \pre for a LogHistogram: rhs.GetOptions () == GetOptions () - the same buckets
         */
        nonvirtual LogHistogram& operator+= (const T& value);
        nonvirtual LogHistogram& operator+= (const LogHistogram& rhs); ///< \brief Add every value rhs has (itself too) - \pre the same Options

    public:
        /**
         *  \brief The layout of the buckets, as given when it was made
         */
        nonvirtual Options GetOptions () const;

    public:
        /**
         *  \brief How many values, in all its buckets - the underflow and overflow buckets too
         */
        nonvirtual uint64_t GetCount () const;

    public:
        /**
         *  \brief The least value, exactly; missing for none
         */
        nonvirtual optional<T> GetMin () const;

    public:
        /**
         *  \brief The greatest value, exactly; missing for none
         */
        nonvirtual optional<T> GetMax () const;

    public:
        /**
         *  \brief The pth percentile of the values added - GetPercentile (95): the value 95% of them are at or below - within
         *         GetOptions ().fRelativeError of the exact one (Math::Percentile's, by nearest rank); missing for no values
         *
         *  The rank is Math::Percentile's PercentileMethod::eNearestRank: ceil (p * GetCount () / 100), counting from 1 (the
         *  first, for p 0). The bucket holding the value of that rank gives its lower bound times (1 + fRelativeError), kept
         *  within the least and greatest values. And:
         *      o   the first rank (p 0, or near enough) gives the least value, the last (p 100, or near enough) the greatest -
         *          exactly
         *      o   a rank in the underflow bucket gives the least value, in the overflow bucket the greatest: the one value of that
         *          bucket kept
         *      o   for an integer T (or a duration counting whole ticks), the nearest one: so within the relative error plus half
         *          a unit - and a value below 1 / (2 * fRelativeError) (50, at 1%) comes back exactly
         *
         *  Not interpolated between ranks (PercentileMethod::eLinearInterpolation): that would claim a precision the buckets do
         *  not have.
         *
         *  \pre 0 <= p and p <= 100
         */
        nonvirtual optional<T> GetPercentile (double p) const;

    public:
        /**
         *  \brief Each bucket from the lowest holding a value to the highest, in order: its range of values, and how many it holds
         *
         *  Each range is [lower bound, upper bound) - the last bucket's [lower bound, GetOptions ().fMax], closed - so the
         *  ranges are contiguous, a partition of the values they hold, and Math::ReBin can spread them over display bins. For
         *  an integer T, or a duration counting whole ticks, the bounds are rounded up to whole units, and a bucket holding
         *  none is left out (below 1 / (2 * fRelativeError) - 50, at 1% - the buckets are narrower than 1). None for no values
         *  in the range: the values below and above it are counted apart (GetUnderflowCount, GetOverflowCount).
         *
         *  For a T that Traversal::Range takes: a built-in arithmetic type, a std::chrono::duration, or Time::Duration.
         */
        nonvirtual Containers::Sequence<Common::CountedValue<Traversal::Range<T>, uint64_t>> GetBuckets () const
            requires (Common::IBuiltinArithmetic<T> or Common::IDuration<T> or same_as<T, Time::Duration>);

    public:
        /**
         *  \brief How many values were below GetOptions ().fMin - zero and negative values among them
         */
        nonvirtual uint64_t GetUnderflowCount () const;

    public:
        /**
         *  \brief How many values were above GetOptions ().fMax
         */
        nonvirtual uint64_t GetOverflowCount () const;

    public:
        /**
         *  \brief All it holds: LogHistogram (GetState ()) equals *this
         */
        nonvirtual State GetState () const;

    public:
        /**
         *  \brief Equal: each holds the same (GetState ()) - so each combines with others alike
         */
        bool operator== (const LogHistogram&) const = default;

    private:
        static double ToDouble_ (const T& v);
        static T      FromDouble_ (double d); // rounded to the nearest, for a T that counts whole units
        static double LogBucketRatio_ (double relativeError);

    private:
        nonvirtual size_t BucketIndex_ (double x) const;
        nonvirtual double BucketLowerBound_ (size_t bucket) const;

    private:
        Options          fOptions_;
        double           fMinD_{};           // fOptions_.fMin, as ToDouble_ gives it
        double           fMaxD_{};           // fOptions_.fMax, as ToDouble_ gives it
        double           fLogBucketRatio_{}; // the log of each bucket's upper bound over its lower bound
        vector<uint64_t> fCounts_;           // one per bucket, the first starting at fOptions_.fMin
        uint64_t         fUnderflowCount_{};
        uint64_t         fOverflowCount_{};
        uint64_t         fCount_{}; // in every bucket, the underflow and overflow buckets too
        T                fMin_{};   // meaningful only once fCount_ > 0
        T                fMax_{};   // meaningful only once fCount_ > 0
    };

    /**
     *  \brief The histogram of both lhs's values and rhs's (@see LogHistogram::operator+=)
     *
     *  \pre lhs.GetOptions () == rhs.GetOptions ()
     */
    template <typename T>
    LogHistogram<T> operator+ (const LogHistogram<T>& lhs, const LogHistogram<T>& rhs);

}

/*
 ********************************************************************************
 ***************************** Implementation Details ***************************
 ********************************************************************************
 */
#include "LogHistogram.inl"

#endif /*_Stroika_Foundation_Math_LogHistogram_h_*/
