/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#ifndef _Stroika_Foundation_Math_Statistics_h_
#define _Stroika_Foundation_Math_Statistics_h_ 1

#include "Stroika/Foundation/StroikaPreComp.h"

#include <chrono>
#include <functional>
#include <iterator>
#include <optional>
#include <ranges>

#include "Stroika/Foundation/Common/Common.h"
#include "Stroika/Foundation/Common/Compare.h"
#include "Stroika/Foundation/Common/Concepts.h"

/**
 *  \file
 *
 *  \note Code-Status:  <a href="Code-Status.md#Alpha">Alpha</a>
 *
 *  TODO:
 *      @todo   Look at http://www.informit.com/guides/content.aspx?g=cplusplus&seqNum=290
 *
 *      @todo   Math statistics utilities:
 *              Mean()
 *              Mode()
 *              Median()
 *          If random-accessible iterators, (array etc), use
 *          http://en.cppreference.com/w/cpp/algorithm/nth_element
 *          else copy to vector<> and then use nth_element?
 *          Just need something quickie
 *
 *          Use std::nth_element from <algorithm> which is O(N):
 *          nth_element(a, a + size / 2, a + size);
 *          median = a[size/2];
 *
 *      @todo   Do template specializations that copy to vector<> or some such, when you cannot
 *              do random-access
 *
 *      @todo   redo templates so can specify larger accumulator type for Mean()
 */

namespace Stroika::Foundation::Math {

    /**
     *  \brief Mean (average) of a collection of numbers computed
     * 
     *  \pre not empty (or start != end)
     * 
     *  \par Example Usage:
     *      \code
     *           EXPECT_EQ (Mean (vector<int>{1, 3, 5}), 3);
     *           vector<int> v{1, 2};
     *           EXPECT_EQ ((Mean<double> (v.begin (), v.end ())), 1.5); // RESULT_TYPE: the mean as a double, not an int
     *      \endcode
     * 
     *  \note O(N) time complexity
     */
    template <typename RESULT_TYPE, input_iterator ITERATOR_OF_T, sentinel_for<ITERATOR_OF_T> ITERATOR_OF_T2>
    RESULT_TYPE Mean (const ITERATOR_OF_T& start, ITERATOR_OF_T2&& end);
    template <input_iterator ITERATOR_OF_T, sentinel_for<ITERATOR_OF_T> ITERATOR_OF_T2>
    auto Mean (const ITERATOR_OF_T& start, ITERATOR_OF_T2&& end) -> typename iterator_traits<ITERATOR_OF_T>::value_type;
    template <ranges::range CONTAINER_OF_T>
    auto Mean (const CONTAINER_OF_T& container) -> typename CONTAINER_OF_T::value_type;

    /**
     *  \brief Median of a collection of numbers computed
     * 
     *  First template requires explicit RESULT_TYPE argument.
     *  Second and third infer it from the iterator/container arguments.
     * 
     *  \pre not empty
     * 
     *  \note O(N) time complexity
     * 
     *  \note The median is the 50th percentile, interpolated: Percentile (c, 50, PercentileMethod::eLinearInterpolation) - for an
     *        even count of values, the mean of the middle two.
     *
     *  \par Example Usage:
     *      \code
     *           EXPECT_EQ (Median (vector<int>{1, 3, 5}), 3);
     *      \endcode
     * 
     *  \note template arguments changed significantly in Stroika v3.0d10
     */
    template <typename RESULT_TYPE, input_iterator ITERATOR_OF_T, sentinel_for<ITERATOR_OF_T> ITERATOR_OF_T2,
              Common::IInOrderComparer<RESULT_TYPE> INORDER_COMPARE_FUNCTION = less<RESULT_TYPE>>
    RESULT_TYPE Median (const ITERATOR_OF_T& start, ITERATOR_OF_T2&& end, INORDER_COMPARE_FUNCTION&& compare = {});
    template <input_iterator ITERATOR_OF_T, sentinel_for<ITERATOR_OF_T> ITERATOR_OF_T2,
              Common::IInOrderComparer<typename iterator_traits<ITERATOR_OF_T>::value_type> INORDER_COMPARE_FUNCTION = less<typename iterator_traits<ITERATOR_OF_T>::value_type>>
    auto Median (const ITERATOR_OF_T& start, ITERATOR_OF_T2&& end, INORDER_COMPARE_FUNCTION&& compare = {}) ->
        typename iterator_traits<ITERATOR_OF_T>::value_type;
    template <ranges::range CONTAINER_OF_T, Common::IInOrderComparer<typename CONTAINER_OF_T::value_type> INORDER_COMPARE_FUNCTION = less<typename CONTAINER_OF_T::value_type>>
    auto Median (const CONTAINER_OF_T& container, INORDER_COMPARE_FUNCTION&& compare = {}) -> typename CONTAINER_OF_T::value_type;

    /**
     *  \brief How Percentile () picks its value, where the percentile falls between two values
     */
    enum class PercentileMethod {
        /**
         *  The least value with at least p percent of the values at or below it - always one of the values: of the N values
         *  in order, the one at rank ceil (p * N / 100), counting from 1 (the first, for p 0).
         *
         *  The usual one for a service level ("95% of the requests took under 200ms"): it reports only a value seen.
         */
        eNearestRank,

        /**
         *  Between the two values around position p * (N - 1) / 100 of the N values in order (counting from 0), in proportion
         *  - numpy's default ("linear"), and Excel's PERCENTILE.INC. Its 50th percentile is the Median.
         *
         *  Needs T - T, T * double and T + T (Time::Duration has them). For an integer T, the result is truncated.
         */
        eLinearInterpolation,
    };

    /**
     *  \brief The value p percent of the way through the values, in order: p 0 gives the least, 100 the greatest, 50 the median
     *
     *  The method (PercentileMethod) says what is reported where the percentile falls between two values: by default
     *  eNearestRank - one of the values.
     *
     *  First template requires explicit RESULT_TYPE argument (the values are copied to it, and ordered as it is).
     *  Second and third infer it from the iterator/container arguments.
     *
     *  \pre not empty
     *  \pre 0 <= p and p <= 100
     *
     *  \note O(N) time complexity - but it copies the values, as Median does
     *
     *  \par Example Usage:
     *      \code
     *           vector<double> latencies{12, 15, 11, 40, 13};
     *           EXPECT_EQ (Percentile (latencies, 50), 13);
     *           EXPECT_EQ (Percentile (latencies, 95), 40);                                         // ceil (4.75): the 5th
     *           EXPECT_EQ (Percentile (latencies, 95, PercentileMethod::eLinearInterpolation), 35); // 15 + (40 - 15) * .8
     *      \endcode
     *
     *  \see https://en.wikipedia.org/wiki/Percentile
     */
    template <typename RESULT_TYPE, input_iterator ITERATOR_OF_T, sentinel_for<ITERATOR_OF_T> ITERATOR_OF_T2>
    RESULT_TYPE Percentile (const ITERATOR_OF_T& start, ITERATOR_OF_T2&& end, double p, PercentileMethod method = PercentileMethod::eNearestRank);
    template <input_iterator ITERATOR_OF_T, sentinel_for<ITERATOR_OF_T> ITERATOR_OF_T2>
    auto Percentile (const ITERATOR_OF_T& start, ITERATOR_OF_T2&& end, double p, PercentileMethod method = PercentileMethod::eNearestRank)
        -> typename iterator_traits<ITERATOR_OF_T>::value_type; ///< \brief Percentile, of the iterators' value type
    template <ranges::range CONTAINER_OF_T>
    auto Percentile (const CONTAINER_OF_T& container, double p, PercentileMethod method = PercentileMethod::eNearestRank) ->
        typename CONTAINER_OF_T::value_type; ///< \brief Percentile, of the container's value type

    /**
     *  \pre size of container >= 2 - one value has no (sample) standard deviation: it divides by count - 1
     *
     *  \brief Alias: sd, standard-deviation, stddev
     * 
     *  \brief sqrt (sum(mean-di))/(n-1) - 'Bessel's correction'
     *  
     *  \par Example Usage:
     *      \code
     *           EXPECT_TRUE (Math::NearlyEquals (Math::StandardDeviation (vector<double> ({5, 3, 19, 1})), 8.164966, .0001));
     *      \endcode
     * 
     *  \see https://en.wikipedia.org/wiki/Standard_deviation
     */
    template <typename RESULT_TYPE, input_iterator ITERATOR_OF_T, sentinel_for<ITERATOR_OF_T> ITERATOR_OF_T2>
    RESULT_TYPE StandardDeviation (const ITERATOR_OF_T& start, ITERATOR_OF_T2&& end);
    template <input_iterator ITERATOR_OF_T, sentinel_for<ITERATOR_OF_T> ITERATOR_OF_T2>
    auto StandardDeviation (const ITERATOR_OF_T& start, ITERATOR_OF_T2&& end) -> typename iterator_traits<ITERATOR_OF_T>::value_type;
    template <ranges::range CONTAINER_OF_T>
    auto StandardDeviation (const CONTAINER_OF_T& container) -> typename CONTAINER_OF_T::value_type;

    /**
     *  Collect together a bunch of common statistical measures of a random variable. Don't store this as its not compact,
     *  and could easily be expanded in future releases of Stroika (quartile, mode, ...)
     *
     *  Each field but fCount is missing (nullopt) for no values, and where T cannot have it - @see ComputeCommonStatistics.
     *
     *  For other percentiles (a 95th, quartiles), @see Percentile. Two CommonStatistics cannot be combined (the medians of two
     *  parts do not give the median of both): for a summary that can, @see RunningStatistics; for percentiles that can, @see
     *  LogHistogram.
     */
    template <typename T>
    struct CommonStatistics {
        optional<size_t> fCount;             ///< \brief how many values: ComputeCommonStatistics always sets it (0 for none)
        optional<T>      fMin;               ///< \brief needs T totally ordered (Time::Duration is, say)
        optional<T>      fMax;               ///< \brief needs T totally ordered
        optional<T>      fMean;              ///< \brief needs a T added to a T, and divided by a count
        optional<T>      fMedian;            ///< \brief needs what fMean does, and T ordered
        optional<T>      fStandardDeviation; ///< \brief needs a built-in arithmetic T (not Time::Duration), and two values
    };

    /**
     *  \brief handy aggregation of several common random-variable statistics/measurements.
     *
     *  Sets each field of CommonStatistics that T allows (each field's comment says what it needs); for no values, only fCount.
     */
    template <typename T, input_iterator ITERATOR_OF_T, sentinel_for<ITERATOR_OF_T> ITERATOR_OF_T2>
    CommonStatistics<T> ComputeCommonStatistics (const ITERATOR_OF_T& start, ITERATOR_OF_T2&& end);
    template <ranges::range CONTAINER_OF_T>
    auto ComputeCommonStatistics (const CONTAINER_OF_T& container) -> CommonStatistics<typename CONTAINER_OF_T::value_type>;

    namespace Private_ {
        /*
         *  A chrono::duration, or a class derived from one (Time::Duration)
         */
        template <typename T>
        concept IChronoDuration_ = requires {
            typename T::rep;
            typename T::period;
        } and derived_from<T, chrono::duration<typename T::rep, typename T::period>>;
    }

    /**
     *  \brief A summary of values - their count, min, max, mean and standard deviation - that adds a value at a time, or another
     *         summary: so the summaries of the parts of a series combine into that of the whole, as if made from all its values
     *
     *  It keeps no values - just a few numbers - so it can summarize an endless stream; and summaries kept apart (one per five
     *  minutes of measurements, say) combine later (twelve of them into an hour's) - a CommonStatistics cannot, as the medians of
     *  two parts do not give the median of both. For percentiles that combine so, @see LogHistogram.
     *
     *  T is a built-in arithmetic type, or a chrono::duration (Time::Duration among them). The mean and spread are kept as double
     *  - a duration's as a count of its period (seconds, for Time::Duration) - and given back as T: so the mean of Durations is a
     *  Duration, and of an integer T it is truncated (summarize such values as double, to keep the fraction).
     *
     *  The spread is kept as Welford's running sum of squared differences from the mean, and two are combined by Chan et al.'s
     *  formula. Not as a sum of squares: its variance - the mean of the squares less the square of the mean - subtracts two large,
     *  nearly equal numbers, so for values large and close together (1e9 plus a few) it loses every significant digit, and can
     *  come out negative.
     *
     *  \par Example Usage:
     *      \code
     *          RunningStatistics<Duration> fiveMinutes;
     *          for (Duration latency : probeLatencies) {
     *              fiveMinutes += latency;
     *          }
     *          ...
     *          RunningStatistics<Duration> hour;
     *          for (const RunningStatistics<Duration>& r : twelveFiveMinuteRows) {
     *              hour += r;
     *          }
     *          optional<Duration> hourlyMean = hour.GetMean ();
     *      \endcode
     *
     *  \see https://en.wikipedia.org/wiki/Algorithms_for_calculating_variance
     *
     *  \note   \em Thread-Safety   <a href="Thread-Safety.md#C++-Standard-Thread-Safety">C++-Standard-Thread-Safety</a>
     */
    template <typename T>
    class RunningStatistics {
        static_assert (Common::IBuiltinArithmetic<T> or Private_::IChronoDuration_<T>,
                       "RunningStatistics<T> keeps its mean as double: T is a built-in arithmetic type, or a chrono::duration");

    public:
        using value_type = T;

    public:
        /**
         *  \brief All a RunningStatistics holds - so it can be stored, and rebuilt (@see RunningStatistics (const State&), GetState)
         *
         *  ObjectVariantMapper's AddCommonType<RunningStatistics<T>> () maps a RunningStatistics as these fields, named "count",
         *  "min", "max", "mean" and "sumOfSquaredDeviations": min and max as the mapper writes a T (a Time::Duration exactly - with
         *  the shortest seconds that read back as the same Duration); the others as numbers (a Duration's mean in seconds, its
         *  sumOfSquaredDeviations in seconds squared). So one read back equals what was written, and combines as it did.
         */
        struct State {
            size_t      fCount{};
            optional<T> fMin; ///< \brief missing just for no values (fCount 0)
            optional<T> fMax; ///< \brief missing just for no values (fCount 0)
            double fMean{}; ///< \brief of the values, each as a double: a duration's as a count of its period (seconds, for Time::Duration)
            double fSumOfSquaredDeviations{}; ///< \brief of the values from fMean, in fMean's unit squared (Welford's M2)

            bool operator== (const State&) const = default;
        };

    public:
        /**
         *  \brief No values; or the values given, as if each were added (operator+=); or what GetState () gave
         *
         *  \pre for the State overload: state.fMin and state.fMax are present unless state.fCount is 0
         */
        constexpr RunningStatistics () = default;
        template <ranges::range CONTAINER_OF_T>
        explicit RunningStatistics (const CONTAINER_OF_T& values); ///< \brief The values given, as if each were added (operator+=)
        explicit RunningStatistics (const State& state);           ///< \brief Equal to the RunningStatistics whose GetState () gave state

    public:
        /**
         *  \brief Add a value; or every value another summary has, as if each were added here (summarizing itself too)
         *
         *  \pre for a value: not a NaN (which has no place in the order, and would make the mean a NaN)
         */
        nonvirtual RunningStatistics& operator+= (const T& value);
        nonvirtual RunningStatistics& operator+= (const RunningStatistics& rhs); ///< \brief Add every value rhs has (itself too)

    public:
        /**
         *  \brief How many values
         */
        nonvirtual size_t GetCount () const;

    public:
        /**
         *  \brief The least value; missing for none
         */
        nonvirtual optional<T> GetMin () const;

    public:
        /**
         *  \brief The greatest value; missing for none
         */
        nonvirtual optional<T> GetMax () const;

    public:
        /**
         *  \brief The mean (average) value; missing for none
         */
        nonvirtual optional<T> GetMean () const;

    public:
        /**
         *  \brief The standard deviation with Bessel's correction (divided by count - 1, as Math::StandardDeviation and
         *         CommonStatistics::fStandardDeviation): the estimate, from these values, of a larger population's they are a sample
         *         of. Missing for fewer than two values.
         */
        nonvirtual optional<T> GetSampleStandardDeviation () const;

    public:
        /**
         *  \brief The standard deviation of just these values (divided by count); missing for none
         */
        nonvirtual optional<T> GetPopulationStandardDeviation () const;

    public:
        /**
         *  \brief All it holds: RunningStatistics (GetState ()) equals *this
         */
        nonvirtual State GetState () const;

    public:
        /**
         *  \brief Equal: each holds the same (GetState ()) - so each combines with others alike
         */
        bool operator== (const RunningStatistics&) const = default;

    private:
        static double ToDouble_ (const T& v);
        static T      FromDouble_ (double d);

    private:
        size_t fCount_{};
        T      fMin_{};  // meaningful only once fCount_ > 0
        T      fMax_{};  // meaningful only once fCount_ > 0
        double fMean_{}; // of the values, each as ToDouble_ gives it
        double fM2_{};   // the sum of the squares of the values' differences from fMean_ (Welford's M2)
    };

    /**
     *  \brief The summary of both lhs's values and rhs's (@see RunningStatistics::operator+=)
     */
    template <typename T>
    RunningStatistics<T> operator+ (const RunningStatistics<T>& lhs, const RunningStatistics<T>& rhs);

}

/*
 ********************************************************************************
 ***************************** Implementation Details ***************************
 ********************************************************************************
 */
#include "Statistics.inl"

#endif /*_Stroika_Foundation_Math_Statistics_h_*/
