/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#include <algorithm>
#include <cmath>
#include <limits>
#include <ratio>

#include "Stroika/Foundation/Debug/Assertions.h"

namespace Stroika::Foundation::Math {

    /*
     ********************************************************************************
     ************************************ Private_ **********************************
     ********************************************************************************
     */

    namespace Private_ {
        template <typename T>
        constexpr T LogHistogramDefaultMin_ ()
        {
            if constexpr (IChronoDuration_<T>) {
                if constexpr (chrono::treat_as_floating_point_v<typename T::rep>) {
                    return T{chrono::duration<typename T::rep, micro>{1}};
                }
                else if constexpr (ratio_less_equal_v<typename T::period, micro>) {
                    return chrono::duration_cast<T> (chrono::microseconds{1});
                }
                else {
                    return T{1}; // one tick: as near a microsecond as T counts
                }
            }
            else if constexpr (floating_point<T>) {
                return static_cast<T> (1e-6); // a microsecond, in seconds
            }
            else {
                return 1;
            }
        }
        template <typename T>
        constexpr T LogHistogramDefaultMax_ ()
        {
            if constexpr (IChronoDuration_<T>) {
                if constexpr (chrono::treat_as_floating_point_v<typename T::rep>) {
                    return T{chrono::duration<typename T::rep, ratio<3600>>{1}};
                }
                else {
                    return chrono::duration_cast<T> (chrono::hours{1});
                }
            }
            else if constexpr (floating_point<T>) {
                return 3600; // an hour, in seconds
            }
            else {
                return numeric_limits<T>::max ();
            }
        }
    }

    /*
     ********************************************************************************
     ************************** LogHistogram<T>::Options ****************************
     ********************************************************************************
     */

    template <typename T>
    optional<size_t> LogHistogram<T>::Options::GetBucketCount () const
    {
        constexpr double kMaxBucketCount_ = 1'000'000;
        double           lo               = ToDouble_ (fMin);
        double           hi               = ToDouble_ (fMax);
        if (not(0 < fRelativeError and fRelativeError < 1 and 0 < lo and lo < hi)) { // NaNs too
            return nullopt;
        }
        // enough buckets that the last one's upper bound reaches hi - the last one is cut off there
        double n = ceil (log (hi / lo) / LogBucketRatio_ (fRelativeError));
        if (not(n <= kMaxBucketCount_)) { // an infinite one too: hi / lo past what a double holds
            return nullopt;
        }
        Assert (n >= 1); // as hi / lo > 1
        return static_cast<size_t> (n);
    }

    /*
     ********************************************************************************
     ******************************* LogHistogram<T> ********************************
     ********************************************************************************
     */

    template <typename T>
    LogHistogram<T>::LogHistogram ()
        : LogHistogram{Options{}}
    {
    }
    template <typename T>
    LogHistogram<T>::LogHistogram (const Options& options)
        : fOptions_{options}
        , fMinD_{ToDouble_ (options.fMin)}
        , fMaxD_{ToDouble_ (options.fMax)}
        , fLogBucketRatio_{LogBucketRatio_ (options.fRelativeError)}
    {
        optional<size_t> bucketCount = options.GetBucketCount ();
        Require (bucketCount.has_value ());
        fCounts_.resize (*bucketCount);
    }
    template <typename T>
    template <ranges::range CONTAINER_OF_T>
    LogHistogram<T>::LogHistogram (const CONTAINER_OF_T& values, const Options& options)
        : LogHistogram{options}
    {
        for (const auto& v : values) {
            *this += v;
        }
    }
    template <typename T>
    LogHistogram<T>::LogHistogram (const State& state)
        : LogHistogram{state.fOptions}
    {
        for (const Common::CountedValue<size_t, uint64_t>& b : state.fBuckets) {
            Require (b.fValue < fCounts_.size ());
            fCounts_[b.fValue] += b.fCount;
            fCount_ += b.fCount;
        }
        fUnderflowCount_ = state.fUnderflowCount;
        fOverflowCount_  = state.fOverflowCount;
        fCount_ += fUnderflowCount_ + fOverflowCount_;
        Require (state.fMin.has_value () == (fCount_ != 0));
        Require (state.fMax.has_value () == (fCount_ != 0));
        Require (fCount_ == 0 or *state.fMin <= *state.fMax);
        fMin_ = state.fMin.value_or (T{});
        fMax_ = state.fMax.value_or (T{});
    }
    template <typename T>
    auto LogHistogram<T>::operator+= (const T& value) -> LogHistogram&
    {
        double x = ToDouble_ (value);
        Require (not isnan (x));
        if (x < fMinD_) { // zero and negative values too
            ++fUnderflowCount_;
        }
        else if (x > fMaxD_) {
            ++fOverflowCount_;
        }
        else {
            ++fCounts_[BucketIndex_ (x)];
        }
        fMin_ = fCount_ == 0 ? value : min (fMin_, value);
        fMax_ = fCount_ == 0 ? value : max (fMax_, value);
        ++fCount_;
        return *this;
    }
    template <typename T>
    auto LogHistogram<T>::operator+= (const LogHistogram& rhs) -> LogHistogram&
    {
        Require (rhs.fOptions_ == fOptions_);
        if (rhs.fCount_ == 0) {
            return *this;
        }
        // Each field of rhs is read before the same field here is changed - fCount_ last - so this works when rhs is *this
        for (size_t i = 0; i < fCounts_.size (); ++i) {
            fCounts_[i] += rhs.fCounts_[i];
        }
        fUnderflowCount_ += rhs.fUnderflowCount_;
        fOverflowCount_ += rhs.fOverflowCount_;
        fMin_ = fCount_ == 0 ? rhs.fMin_ : min (fMin_, rhs.fMin_);
        fMax_ = fCount_ == 0 ? rhs.fMax_ : max (fMax_, rhs.fMax_);
        fCount_ += rhs.fCount_;
        return *this;
    }
    template <typename T>
    inline auto LogHistogram<T>::GetOptions () const -> Options
    {
        return fOptions_;
    }
    template <typename T>
    inline uint64_t LogHistogram<T>::GetCount () const
    {
        return fCount_;
    }
    template <typename T>
    inline auto LogHistogram<T>::GetMin () const -> optional<T>
    {
        return fCount_ == 0 ? nullopt : optional<T>{fMin_};
    }
    template <typename T>
    inline auto LogHistogram<T>::GetMax () const -> optional<T>
    {
        return fCount_ == 0 ? nullopt : optional<T>{fMax_};
    }
    template <typename T>
    auto LogHistogram<T>::GetPercentile (double p) const -> optional<T>
    {
        Require (0 <= p and p <= 100); // so not NaN either
        if (fCount_ == 0) {
            return nullopt;
        }
        // The index, counting from 0, of the value of nearest rank - as Math::Percentile finds it
        uint64_t rank = static_cast<uint64_t> (ceil (p * static_cast<double> (fCount_) / 100)); // counting from 1; 0 only for p 0
        uint64_t i    = rank == 0 ? 0 : rank - 1;
        Assert (i < fCount_);
        if (i == 0) {
            return fMin_;
        }
        if (i == fCount_ - 1) {
            return fMax_;
        }
        uint64_t below = fUnderflowCount_; // how many values are in the buckets before the one looked at
        if (i < below) {
            return fMin_;
        }
        for (size_t b = 0; b < fCounts_.size (); ++b) {
            below += fCounts_[b];
            if (i < below) {
                // the value within the relative error of every value in the bucket - kept within the least and greatest values,
                // compared as doubles, so it is converted to T only between them
                double estimate = BucketLowerBound_ (b) * (1 + fOptions_.fRelativeError);
                if (estimate <= ToDouble_ (fMin_)) {
                    return fMin_;
                }
                if (estimate >= ToDouble_ (fMax_)) {
                    return fMax_;
                }
                return FromDouble_ (estimate);
            }
        }
        Assert (i < below + fOverflowCount_);
        return fMax_;
    }
    template <typename T>
    auto LogHistogram<T>::GetBuckets () const -> Containers::Sequence<Common::CountedValue<Traversal::Range<T>, uint64_t>>
        requires (Common::IBuiltinArithmetic<T> or Common::IDuration<T> or same_as<T, Time::Duration>)
    {
        using Traversal::Openness;
        using Traversal::Range;
        Containers::Sequence<Common::CountedValue<Range<T>, uint64_t>> result;
        auto                                                           isNotEmpty = [] (uint64_t c) { return c != 0; };
        auto                                                           first = find_if (fCounts_.begin (), fCounts_.end (), isNotEmpty);
        if (first == fCounts_.end ()) {
            return result;
        }
        size_t firstBucket = static_cast<size_t> (first - fCounts_.begin ());
        size_t lastBucket =
            fCounts_.size () - 1 - static_cast<size_t> (find_if (fCounts_.rbegin (), fCounts_.rend (), isNotEmpty) - fCounts_.rbegin ());
        // a bucket's lower bound as T: the least T in it (for a T counting whole units, rounded up); each bucket's upper bound is the
        // next one's lower, computed once, so the ranges meet exactly
        auto lowerBound = [&] (size_t b) -> T {
            if (b == 0) {
                return fOptions_.fMin;
            }
            double d = BucketLowerBound_ (b);
            if constexpr (Private_::ICountsWholeUnits_<T>) {
                d = ceil (d); // in units - for a duration, ticks
            }
            return d >= fMaxD_ ? fOptions_.fMax : FromDouble_ (d); // never past fMax - converting a double past an integer T's greatest is undefined
        };
        T lower = lowerBound (firstBucket);
        for (size_t b = firstBucket; b <= lastBucket; ++b) {
            bool isLast = b + 1 == fCounts_.size ();
            T    upper  = isLast ? fOptions_.fMax : lowerBound (b + 1);
            if (lower < upper) {
                result.Append (Common::CountedValue<Range<T>, uint64_t>{
                    Range<T>{lower, upper, Openness::eClosed, isLast ? Openness::eClosed : Openness::eOpen}, fCounts_[b]});
            }
            else if (isLast) {
                result.Append (Common::CountedValue<Range<T>, uint64_t>{Range<T>{lower, upper, Openness::eClosed, Openness::eClosed}, fCounts_[b]});
            }
            else {
                Assert (fCounts_[b] == 0 or not Private_::ICountsWholeUnits_<T>); // no whole unit in it; for a floating point T, a bucket narrower than T resolves
            }
            lower = upper;
        }
        return result;
    }
    template <typename T>
    inline uint64_t LogHistogram<T>::GetUnderflowCount () const
    {
        return fUnderflowCount_;
    }
    template <typename T>
    inline uint64_t LogHistogram<T>::GetOverflowCount () const
    {
        return fOverflowCount_;
    }
    template <typename T>
    auto LogHistogram<T>::GetState () const -> State
    {
        State result{
            .fOptions = fOptions_, .fMin = GetMin (), .fMax = GetMax (), .fUnderflowCount = fUnderflowCount_, .fOverflowCount = fOverflowCount_, .fBuckets = {}};
        for (size_t b = 0; b < fCounts_.size (); ++b) {
            if (fCounts_[b] != 0) {
                result.fBuckets.push_back (Common::CountedValue<size_t, uint64_t>{b, fCounts_[b]});
            }
        }
        return result;
    }
    template <typename T>
    inline double LogHistogram<T>::ToDouble_ (const T& v)
    {
        if constexpr (Private_::IChronoDuration_<T>) {
            return chrono::duration<double, typename T::period>{v}.count ();
        }
        else {
            return static_cast<double> (v);
        }
    }
    template <typename T>
    inline T LogHistogram<T>::FromDouble_ (double d)
    {
        if constexpr (Private_::IChronoDuration_<T>) {
            chrono::duration<double, typename T::period> asDouble{d};
            if constexpr (chrono::treat_as_floating_point_v<typename T::rep>) {
                return T{asDouble};
            }
            else {
                return chrono::round<T> (asDouble);
            }
        }
        else if constexpr (integral<T>) {
            return static_cast<T> (round (d));
        }
        else {
            return static_cast<T> (d);
        }
    }
    template <typename T>
    inline double LogHistogram<T>::LogBucketRatio_ (double relativeError)
    {
        return log1p (relativeError) - log1p (-relativeError); // log ((1 + a) / (1 - a)), without rounding (1 + a) and (1 - a) first
    }
    template <typename T>
    inline size_t LogHistogram<T>::BucketIndex_ (double x) const
    {
        Require (fMinD_ <= x and x <= fMaxD_);
        // the log of x / fMin, in the base of the buckets' ratio: x is in bucket b where fMin * ratio^b <= x < fMin * ratio^(b + 1).
        // The last bucket holds fMax too, which may fall on its upper bound.
        double b = floor (log (x / fMinD_) / fLogBucketRatio_);
        Assert (b >= 0); // as x / fMinD_ >= 1, exactly
        return min (static_cast<size_t> (b), fCounts_.size () - 1);
    }
    template <typename T>
    inline double LogHistogram<T>::BucketLowerBound_ (size_t bucket) const
    {
        return fMinD_ * exp (static_cast<double> (bucket) * fLogBucketRatio_);
    }

    /*
     ********************************************************************************
     *************************** LogHistogram operators *****************************
     ********************************************************************************
     */

    template <typename T>
    inline LogHistogram<T> operator+ (const LogHistogram<T>& lhs, const LogHistogram<T>& rhs)
    {
        LogHistogram<T> result = lhs;
        result += rhs;
        return result;
    }

}
