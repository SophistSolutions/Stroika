/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#include <algorithm>
#include <cmath>
#include <ranges>

#include "Stroika/Foundation/Debug/Assertions.h"
#include "Stroika/Foundation/Math/Common.h"
#include "Stroika/Foundation/Memory/StackBuffer.h"

namespace Stroika::Foundation::Math {

    /*
     ********************************************************************************
     ************************************ Mean **************************************
     ********************************************************************************
     */

    template <typename RESULT_TYPE, input_iterator ITERATOR_OF_T, sentinel_for<ITERATOR_OF_T> ITERATOR_OF_T2>
    auto Mean (const ITERATOR_OF_T& start, ITERATOR_OF_T2&& end) -> RESULT_TYPE
    {
        // 'end' is only ever compared against here (and the loop below re-reads it every iteration), so it is
        // never forwarded - there is nothing to move it into.
        Require (start != end); // the mean of 0 items would be undefined
        unsigned int cnt{};
        RESULT_TYPE  result{};
        for (ITERATOR_OF_T i = start; i != end; ++i) {
            result += *i;
            ++cnt;
        }
        return result / cnt;
    }
    template <input_iterator ITERATOR_OF_T, sentinel_for<ITERATOR_OF_T> ITERATOR_OF_T2>
    inline auto Mean (const ITERATOR_OF_T& start, ITERATOR_OF_T2&& end) -> typename iterator_traits<ITERATOR_OF_T>::value_type
    {
        Require (start != end); // the mean of 0 items would be undefined - compare only, so no forward here
        return Mean<typename iterator_traits<ITERATOR_OF_T>::value_type> (start, forward<ITERATOR_OF_T2> (end)); // last use
    }
    template <ranges::range CONTAINER_OF_T>
    inline auto Mean (const CONTAINER_OF_T& container) -> typename CONTAINER_OF_T::value_type
    {
        Require (not container.empty ());
        return Mean<typename CONTAINER_OF_T::value_type> (ranges::begin (container), ranges::end (container));
    }

    /*
     ********************************************************************************
     ********************************** Median **************************************
     ********************************************************************************
     */

    template <typename RESULT_TYPE, input_iterator ITERATOR_OF_T, sentinel_for<ITERATOR_OF_T> ITERATOR_OF_T2, Common::IInOrderComparer<RESULT_TYPE> INORDER_COMPARE_FUNCTION>
    RESULT_TYPE Median (const ITERATOR_OF_T& start, ITERATOR_OF_T2&& end, INORDER_COMPARE_FUNCTION&& compare)
    {
        // @todo only do the COPY conditionally - if ITERATOR_OF_T isn't already a random-access iterator...
        // NB: 'end' and 'compare' are each forwarded at most ONCE, at their last use, and passed as plain
        // lvalues before that. nth_element () takes its comparer BY VALUE, so forwarding into the first call
        // would move out of 'compare' and leave the second call (below, for the even case) reading a
        // moved-from object. Harmless for a stateless comparer, silently wrong for a stateful one.
        Require (start != end);                                                     // the median of no values would be undefined
        Memory::StackBuffer<RESULT_TYPE> tmp{start, forward<ITERATOR_OF_T2> (end)}; // copy cuz data modified
        size_t                           size = tmp.size ();
        nth_element (tmp.begin (), tmp.begin () + size / 2, tmp.end (), compare);
        RESULT_TYPE result{tmp[size / 2]};
        if ((size % 2) == 0) {
            Assert (size >= 2); // cuz require at start >=1 and since even
            // NB: Could use sort instead of nth_element, and some on the web suggest faster, but sort is O(n*log(n)), and nth_element is O(n) (even
            // when you do it twice.
            nth_element (tmp.begin (), tmp.begin () + size / 2 - 1, tmp.end (), forward<INORDER_COMPARE_FUNCTION> (compare));
            result += tmp[size / 2 - 1];
            result /= 2;
        }
        return result;
    }
    template <input_iterator ITERATOR_OF_T, sentinel_for<ITERATOR_OF_T> ITERATOR_OF_T2, Common::IInOrderComparer<typename iterator_traits<ITERATOR_OF_T>::value_type> INORDER_COMPARE_FUNCTION>
    inline auto Median (const ITERATOR_OF_T& start, ITERATOR_OF_T2&& end, INORDER_COMPARE_FUNCTION&& compare) ->
        typename iterator_traits<ITERATOR_OF_T>::value_type
    {
        return Median<typename iterator_traits<ITERATOR_OF_T>::value_type> (start, forward<ITERATOR_OF_T2> (end),
                                                                            forward<INORDER_COMPARE_FUNCTION> (compare));
    }
    template <ranges::range CONTAINER_OF_T, Common::IInOrderComparer<typename CONTAINER_OF_T::value_type> INORDER_COMPARE_FUNCTION>
    inline auto Median (const CONTAINER_OF_T& container, INORDER_COMPARE_FUNCTION&& compare) -> typename CONTAINER_OF_T::value_type
    {
        Require (not container.empty ());
        return Median<typename CONTAINER_OF_T::value_type> (ranges::begin (container), ranges::end (container),
                                                            forward<INORDER_COMPARE_FUNCTION> (compare));
    }

    /*
     ********************************************************************************
     ******************************** Percentile ************************************
     ********************************************************************************
     */

    template <typename RESULT_TYPE, input_iterator ITERATOR_OF_T, sentinel_for<ITERATOR_OF_T> ITERATOR_OF_T2>
    RESULT_TYPE Percentile (const ITERATOR_OF_T& start, ITERATOR_OF_T2&& end, double p, PercentileMethod method)
    {
        Require (start != end);                                                     // the percentile of no values would be undefined
        Require (0 <= p and p <= 100);                                              // so not NaN either
        Memory::StackBuffer<RESULT_TYPE> tmp{start, forward<ITERATOR_OF_T2> (end)}; // copy cuz data modified
        size_t                           n = tmp.size ();
        // Each rank below multiplies by p before dividing by 100, so a whole one is exact: 7% of 100 is 7 - not 7 / 100.0 * 100,
        // 7.000000000000001
        if (method == PercentileMethod::eNearestRank) {
            size_t rank = static_cast<size_t> (ceil (p * static_cast<double> (n) / 100)); // counting from 1; 0 only for p 0
            size_t i    = rank == 0 ? 0 : rank - 1;
            Assert (i < n);
            nth_element (tmp.begin (), tmp.begin () + i, tmp.end ());
            return tmp[i];
        }
        Assert (method == PercentileMethod::eLinearInterpolation);
        double position100 = p * static_cast<double> (n - 1); // the position (counting from 0) times 100
        size_t lo          = static_cast<size_t> (position100 / 100);
        double fraction    = (position100 - static_cast<double> (lo) * 100) / 100;
        Assert (lo < n);
        nth_element (tmp.begin (), tmp.begin () + lo, tmp.end ());
        RESULT_TYPE loValue = tmp[lo];
        if (fraction <= 0) {
            return loValue;
        }
        Assert (lo + 1 < n); // as fraction > 0 only below the last position
        // nth_element left the values after lo all at least loValue: the next in order is the least of them
        RESULT_TYPE hiValue = *min_element (tmp.begin () + lo + 1, tmp.end ());
        return static_cast<RESULT_TYPE> (loValue + (hiValue - loValue) * fraction);
    }
    template <input_iterator ITERATOR_OF_T, sentinel_for<ITERATOR_OF_T> ITERATOR_OF_T2>
    inline auto Percentile (const ITERATOR_OF_T& start, ITERATOR_OF_T2&& end, double p, PercentileMethod method) ->
        typename iterator_traits<ITERATOR_OF_T>::value_type
    {
        return Percentile<typename iterator_traits<ITERATOR_OF_T>::value_type> (start, forward<ITERATOR_OF_T2> (end), p, method);
    }
    template <ranges::range CONTAINER_OF_T>
    inline auto Percentile (const CONTAINER_OF_T& container, double p, PercentileMethod method) -> typename CONTAINER_OF_T::value_type
    {
        Require (not container.empty ());
        return Percentile<typename CONTAINER_OF_T::value_type> (ranges::begin (container), ranges::end (container), p, method);
    }

    /*
     ********************************************************************************
     **************************** StandardDeviation *********************************
     ********************************************************************************
     */

    template <typename RESULT_TYPE, input_iterator ITERATOR_OF_T, sentinel_for<ITERATOR_OF_T> ITERATOR_OF_T2>
    RESULT_TYPE StandardDeviation (const ITERATOR_OF_T& start, ITERATOR_OF_T2&& end)
    {
        // 'end' is used again by the loop below, so it is NOT forwarded into Mean (). It cannot be passed as a
        // plain lvalue either - Mean () takes ITERATOR_OF_T2&& constrained by sentinel_for<>, and an lvalue would
        // deduce that to a reference type, which is not semiregular<> and so fails the constraint. Hand it a copy.
        Require (start != end); // the std-deviation of no values would be undefined
        RESULT_TYPE mean = Mean<RESULT_TYPE> (start, remove_cvref_t<ITERATOR_OF_T2>{end});
        RESULT_TYPE accum{};
        size_t      n{};
        for (auto i = start; i != end; ++i) {
            ++n;
            accum += (*i - mean) * (*i - mean);
        }
        Require (n >= 2); // dividing by n - 1: the std-deviation of one value would be undefined
        // divided, and its root taken, in floating point (at least double) - so an integral RESULT_TYPE is truncated only at the end
        using FloatType = common_type_t<RESULT_TYPE, double>;
        return static_cast<RESULT_TYPE> (sqrt (static_cast<FloatType> (accum) / static_cast<FloatType> (n - 1)));
    }
    template <input_iterator ITERATOR_OF_T, sentinel_for<ITERATOR_OF_T> ITERATOR_OF_T2>
    inline auto StandardDeviation (const ITERATOR_OF_T& start, ITERATOR_OF_T2&& end) -> typename iterator_traits<ITERATOR_OF_T>::value_type
    {
        Require (start != end); // the std-deviation of no values would be undefined - compare only, so no forward
        return StandardDeviation<typename iterator_traits<ITERATOR_OF_T>::value_type> (start, forward<ITERATOR_OF_T2> (end)); // last use
    }
    template <ranges::range CONTAINER_OF_T>
    inline auto StandardDeviation (const CONTAINER_OF_T& container) -> typename CONTAINER_OF_T::value_type
    {
        Require (not container.empty ()); // the std-deviation of no values would be undefined
        return StandardDeviation<typename CONTAINER_OF_T::value_type> (ranges::begin (container), ranges::end (container));
    }

    /*
     ********************************************************************************
     **************************** ComputeCommonStatistics ***************************
     ********************************************************************************
     */

    template <typename T, input_iterator ITERATOR_OF_T, sentinel_for<ITERATOR_OF_T> ITERATOR_OF_T2>
    CommonStatistics<T> ComputeCommonStatistics (const ITERATOR_OF_T& start, ITERATOR_OF_T2&& end)
    {
        CommonStatistics<T> results{.fCount = 0};
        if (start != end) {
            /*
             *  NB: 'end' is consumed up to five times below, ALL ON THE SAME PATH, so it must not be forwarded -
             *  that would move out of it and leave the later calls reading a moved-from sentinel.
             *
             *  It cannot simply be passed as an lvalue either: Mean ()/Median ()/StandardDeviation () take
             *  ITERATOR_OF_T2&& constrained by sentinel_for<>, so an lvalue would deduce ITERATOR_OF_T2 to a
             *  REFERENCE type, and sentinel_for<> requires semiregular<> (hence default_initializable<>), which
             *  no reference type satisfies - the constraint would fail and it would not compile.
             *
             *  So hand each call its own copy, as a prvalue.
             */
            using EndType_ = remove_cvref_t<ITERATOR_OF_T2>;
#if qCompilerAndStdLib_stdlib_ranges_pretty_broken_Buggy
            size_t count = 0;
            for (ITERATOR_OF_T i = start; i != end; ++i) {
                ++count;
                if constexpr (totally_ordered<T>) {
                    if (not results.fMin or *i < *results.fMin) {
                        results.fMin = *i;
                    }
                    if (not results.fMax or not(*i < *results.fMax)) { // the last of the largest, as minmax_element gives
                        results.fMax = *i;
                    }
                }
            }
            results.fCount = count;
#else
            results.fCount = static_cast<size_t> (ranges::distance (start, EndType_{end}));
            if constexpr (totally_ordered<T>) {
                auto [minI, maxI] = ranges::minmax_element (start, EndType_{end}); // ranges:: as 'end' may be a sentinel (an Iterable's)
                results.fMin      = *minI;
                results.fMax      = *maxI;
            }
#endif
            results.fMean   = Mean (start, EndType_{end});
            results.fMedian = Median (start, EndType_{end});
            if constexpr (Common::IBuiltinArithmetic<T>) {
                if (*results.fCount >= 2) { // StandardDeviation requires two values
                    results.fStandardDeviation = StandardDeviation (start, EndType_{end});
                }
            }
        }
        return results;
    }
    template <ranges::range CONTAINER_OF_T>
    inline auto ComputeCommonStatistics (const CONTAINER_OF_T& container) -> CommonStatistics<typename CONTAINER_OF_T::value_type>
    {
        return ComputeCommonStatistics<typename CONTAINER_OF_T::value_type> (ranges::begin (container), ranges::end (container));
    }

    /*
     ********************************************************************************
     ****************************** RunningStatistics *******************************
     ********************************************************************************
     */

    template <typename T>
    template <ranges::range CONTAINER_OF_T>
    RunningStatistics<T>::RunningStatistics (const CONTAINER_OF_T& values)
    {
        for (const auto& v : values) {
            *this += v;
        }
    }
    template <typename T>
    RunningStatistics<T>::RunningStatistics (const State& state)
        : fCount_{state.fCount}
        , fMin_{state.fMin.value_or (T{})}
        , fMax_{state.fMax.value_or (T{})}
        , fMean_{state.fMean}
        , fM2_{state.fSumOfSquaredDeviations}
    {
        Require (state.fMin.has_value () == (state.fCount != 0));
        Require (state.fMax.has_value () == (state.fCount != 0));
    }
    template <typename T>
    auto RunningStatistics<T>::operator+= (const T& value) -> RunningStatistics&
    {
        // Welford's: the change in M2 is the value's difference from the old mean times its difference from the new
        double x = ToDouble_ (value);
        Require (not isnan (x));
        fMin_        = fCount_ == 0 ? value : min (fMin_, value);
        fMax_        = fCount_ == 0 ? value : max (fMax_, value);
        double delta = x - fMean_;
        ++fCount_;
        fMean_ += delta / static_cast<double> (fCount_);
        fM2_ += delta * (x - fMean_);
        return *this;
    }
    template <typename T>
    auto RunningStatistics<T>::operator+= (const RunningStatistics& rhs) -> RunningStatistics&
    {
        if (rhs.fCount_ == 0) {
            return *this;
        }
        if (fCount_ == 0) {
            *this = rhs;
            return *this;
        }
        // Chan et al.'s: M2 is both M2s plus what the gap between the two means adds. Each field of rhs is read before the
        // same field here is changed - fCount_ last - so this works when rhs is *this.
        double nA    = static_cast<double> (fCount_);
        double nB    = static_cast<double> (rhs.fCount_);
        double n     = nA + nB;
        double delta = rhs.fMean_ - fMean_;
        fMin_        = min (fMin_, rhs.fMin_);
        fMax_        = max (fMax_, rhs.fMax_);
        fMean_ += delta * nB / n;
        fM2_ += rhs.fM2_ + delta * delta * nA * nB / n;
        fCount_ += rhs.fCount_;
        return *this;
    }
    template <typename T>
    inline size_t RunningStatistics<T>::GetCount () const
    {
        return fCount_;
    }
    template <typename T>
    inline auto RunningStatistics<T>::GetMin () const -> optional<T>
    {
        return fCount_ == 0 ? nullopt : optional<T>{fMin_};
    }
    template <typename T>
    inline auto RunningStatistics<T>::GetMax () const -> optional<T>
    {
        return fCount_ == 0 ? nullopt : optional<T>{fMax_};
    }
    template <typename T>
    inline auto RunningStatistics<T>::GetMean () const -> optional<T>
    {
        return fCount_ == 0 ? nullopt : optional<T>{FromDouble_ (fMean_)};
    }
    template <typename T>
    auto RunningStatistics<T>::GetSampleStandardDeviation () const -> optional<T>
    {
        // max: rounding might leave M2 a hair below zero, for values all (nearly) equal
        return fCount_ < 2 ? nullopt : optional<T>{FromDouble_ (sqrt (max (fM2_, 0.0) / static_cast<double> (fCount_ - 1)))};
    }
    template <typename T>
    auto RunningStatistics<T>::GetPopulationStandardDeviation () const -> optional<T>
    {
        return fCount_ == 0 ? nullopt : optional<T>{FromDouble_ (sqrt (max (fM2_, 0.0) / static_cast<double> (fCount_)))};
    }
    template <typename T>
    inline auto RunningStatistics<T>::GetState () const -> State
    {
        return State{.fCount = fCount_, .fMin = GetMin (), .fMax = GetMax (), .fMean = fMean_, .fSumOfSquaredDeviations = fM2_};
    }
    template <typename T>
    inline double RunningStatistics<T>::ToDouble_ (const T& v)
    {
        if constexpr (Private_::IChronoDuration_<T>) {
            return chrono::duration<double, typename T::period>{v}.count ();
        }
        else {
            return static_cast<double> (v);
        }
    }
    template <typename T>
    inline T RunningStatistics<T>::FromDouble_ (double d)
    {
        if constexpr (Private_::IChronoDuration_<T>) {
            chrono::duration<double, typename T::period> asDouble{d};
            if constexpr (chrono::treat_as_floating_point_v<typename T::rep>) {
                return T{asDouble};
            }
            else {
                return chrono::duration_cast<T> (asDouble); // truncated, as static_cast does an integer T
            }
        }
        else {
            return static_cast<T> (d);
        }
    }

    /*
     ********************************************************************************
     ************************ RunningStatistics operators ***************************
     ********************************************************************************
     */

    template <typename T>
    inline RunningStatistics<T> operator+ (const RunningStatistics<T>& lhs, const RunningStatistics<T>& rhs)
    {
        RunningStatistics<T> result = lhs;
        result += rhs;
        return result;
    }

}
