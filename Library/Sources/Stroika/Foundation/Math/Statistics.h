/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#ifndef _Stroika_Foundation_Math_Statistics_h_
#define _Stroika_Foundation_Math_Statistics_h_ 1

#include "Stroika/Foundation/StroikaPreComp.h"

#include <functional>
#include <iterator>
#include <optional>
#include <ranges>

#include "Stroika/Foundation/Common/Common.h"
#include "Stroika/Foundation/Common/Compare.h"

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
     *           EXPECT_EQ (Mean<double> (vector<int>{1, 3, 5}), 3);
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
     *  For other percentiles (a 95th, quartiles), @see Percentile.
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

}

/*
 ********************************************************************************
 ***************************** Implementation Details ***************************
 ********************************************************************************
 */
#include "Statistics.inl"

#endif /*_Stroika_Foundation_Math_Statistics_h_*/
