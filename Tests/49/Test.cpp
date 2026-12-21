/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
//  TEST    Foundation::Math
#include "Stroika/Foundation/StroikaPreComp.h"

#include <iostream>
#include <random>

#include "Stroika/Foundation/Characters/StringBuilder.h"
#include "Stroika/Foundation/Characters/ToString.h"
#include "Stroika/Foundation/Containers/Sequence.h"
#include "Stroika/Foundation/Debug/Assertions.h"
#include "Stroika/Foundation/Debug/Trace.h"
#include "Stroika/Foundation/Debug/Visualizations.h"

#include "Stroika/Foundation/Math/Angle.h"
#include "Stroika/Foundation/Math/Common.h"
#include "Stroika/Foundation/Math/LinearAlgebra/Matrix.h"
#include "Stroika/Foundation/Math/LogHistogram.h"
#include "Stroika/Foundation/Math/Optimization/DownhillSimplexMinimization.h"
#include "Stroika/Foundation/Math/ReBin.h"
#include "Stroika/Foundation/Math/Statistics.h"
#include "Stroika/Foundation/Time/Duration.h"

#include "Stroika/Frameworks/Test/TestHarness.h"

using namespace Stroika::Foundation;
using namespace Stroika::Foundation::Math;

using namespace Stroika::Frameworks;

#if qStroika_HasComponent_googletest
namespace {
    GTEST_TEST (Foundation_Math, Test2_Round_)
    {
        // really could use more cases!!!
        {
            EXPECT_EQ (RoundUpTo (2, 10), 10);
            EXPECT_EQ (RoundDownTo (2, 10), 0);
            EXPECT_EQ (RoundUpTo (2, 2), 2);
            EXPECT_EQ (RoundDownTo (2, 2), 2);
            EXPECT_EQ (Round<int> (2.2), 2);
            EXPECT_EQ (Round<int> (numeric_limits<double>::max () * 1000), numeric_limits<int>::max ());
            EXPECT_EQ (Round<unsigned int> (numeric_limits<double>::max () * 1000), numeric_limits<unsigned int>::max ());
        }
        {
            using Common::StdCompat::isinf;
            using Common::StdCompat::isnan;
            EXPECT_EQ (Round (1.2, 2), 1.2);
            EXPECT_EQ (Round (1.23, 2), 1.2);
            EXPECT_EQ (Round (123.0, 2), 120.0);
            EXPECT_TRUE (Math::NearlyEquals (Round (3724089.418996166, 6), 3724090.0, 10.1)); // 6 digit rounding of 7 digit # - diff sb within 10(apx)
            EXPECT_TRUE (Math::NearlyEquals (Round (3724089.418996166, 7), 3724089.0, 1.1)); // 7 digit rounding of 7 digit # - diff sb within 1(apx)
            EXPECT_TRUE (Math::NearlyEquals (Round (3724089.418996166, 8), 3724089.4, .11)); // 8 digit rounding of 7 digit # - diff sb within .1(apx)
            EXPECT_TRUE (isnan (Round (nan (), 3)));
            EXPECT_TRUE (isinf (Round (Math::infinity (), 9)));
        }
    }
    GTEST_TEST (Foundation_Math, Abs_)
    {
        // Abs is constexpr, so these must be constant expressions, whatever the C++ version
        static_assert (Abs (-3) == 3);
        static_assert (Abs (-3L) == 3L);
        static_assert (Abs (-3LL) == 3LL);
        static_assert (Abs (-2.5) == 2.5);
        static_assert (Abs (4u) == 4u);
        EXPECT_EQ (Abs (-7), 7);
        EXPECT_EQ (Abs (7), 7);
    }
}

namespace {
    GTEST_TEST (Foundation_Math, Test3_Angle_)
    {
        // really could use more cases!!!
        EXPECT_TRUE (1.1_rad + 1.1_rad < 2.3_rad);
        EXPECT_TRUE (1.1_rad + 1.1_rad < 360_deg);
        EXPECT_TRUE (1.1_rad + 1.1_rad < 180_deg);
        EXPECT_TRUE (1.1_rad + 1.1_rad > 120_deg);
    }
}

namespace {
    GTEST_TEST (Foundation_Math, Test4_OddEvenPrime_)
    {
        EXPECT_FALSE (IsPrime (0));
        EXPECT_FALSE (IsPrime (1));
        EXPECT_TRUE (IsPrime (2));
        EXPECT_EQ (PrimeAtLeastThisBig (0), 2);
        EXPECT_TRUE (IsOdd (3));
        EXPECT_TRUE (IsEven (4));
        EXPECT_TRUE (IsPrime (5));
        for (int i = 1; i < 1000; ++i) {
            EXPECT_TRUE (IsOdd (i) != IsEven (i));
            if (IsPrime (i)) {
                EXPECT_TRUE (i == 2 or IsOdd (i));
            }
            if (IsEven (i)) {
                EXPECT_TRUE (i == 2 or not IsPrime (i));
            }
        }
    }
}

namespace {
    GTEST_TEST (Foundation_Math, Test5_ReBin_)
    {
        using ReBin::ReBin;
        {
            uint32_t srcBinData[] = {3, 5, 19, 2};
            double   resultData[4];
            ReBin (begin (srcBinData), end (srcBinData), begin (resultData), end (resultData));
            for (size_t i = 0; i < std::size (srcBinData); ++i) {
                EXPECT_EQ (srcBinData[i], resultData[i]);
            }
        }
        {
            uint32_t srcBinData[] = {3, 5, 19, 2};
            double   resultData[2];
            ReBin (begin (srcBinData), end (srcBinData), begin (resultData), end (resultData));
            EXPECT_EQ (8, resultData[0]);
            EXPECT_EQ (21, resultData[1]);
        }
        {
            uint32_t srcBinData[] = {3, 5, 19, 2, 0, 0, 0};
            double   resultData[4];
            ReBin (begin (srcBinData), end (srcBinData), begin (resultData), end (resultData));
            EXPECT_TRUE (NearlyEquals ((3 + (5 * ((7.0 / 4.0) - 1))), resultData[0]));
            EXPECT_EQ (0, resultData[3]);
        }
        {
            uint32_t srcBinData[] = {3, 5, 19, 2};
            double   resultData[8];
            ReBin (begin (srcBinData), end (srcBinData), begin (resultData), end (resultData));
            EXPECT_TRUE (NearlyEquals (1.5, resultData[0]));
            EXPECT_TRUE (NearlyEquals (1.5, resultData[1]));
            EXPECT_TRUE (NearlyEquals (2.5, resultData[2]));
            EXPECT_TRUE (NearlyEquals (2.5, resultData[3]));
        }
        {
            uint32_t srcBinData[] = {3, 5, 19, 2};
            double   resultData[4];
            using SRC_DATA_DESCRIPTOR = ReBin::BasicDataDescriptor<double, uint32_t>;
            using TRG_DATA_DESCRIPTOR = ReBin::UpdatableDataDescriptor<double, double>;
            SRC_DATA_DESCRIPTOR srcData{begin (srcBinData), end (srcBinData), 0, 10};
            TRG_DATA_DESCRIPTOR trgData{begin (resultData), end (resultData), 1, 11};
            trgData.clear ();
            ReBin (srcData, &trgData);
            EXPECT_TRUE (NearlyEquals (3.8, resultData[0]));
        }
    }
}

namespace {
    GTEST_TEST (Foundation_Math, Test6_Statistics_)
    {
        EXPECT_EQ (Math::Mean (vector<int>{1, 3, 5}), 3);
        EXPECT_EQ (Math::Mean (vector<int>{5, 3, 1}), 3);
        EXPECT_EQ (Math::Median (vector<int>{1, 3, 5}), 3);
        const auto v = vector<int>{1, 3, 5};
        EXPECT_EQ (Math::Median (v), 3);
        EXPECT_EQ (Math::Median (vector<int>{5, 3, 1}), 3);
        EXPECT_EQ (Math::Median (vector<int>{5, 3, 19, 1}), 4);
        EXPECT_EQ (Math::Mean (vector<double> ({5, 3, 19, 1})), 7);
        EXPECT_TRUE (Math::NearlyEquals (Math::StandardDeviation (vector<double>{5, 3, 19, 1}), 8.164966, .0001));
    }
    GTEST_TEST (Foundation_Math, Test6_Statistics_ComputeCommonStatistics_)
    {
        using Time::Duration;
        {
            CommonStatistics<double> s = ComputeCommonStatistics (vector<double>{5, 3, 19, 1});
            EXPECT_EQ (s.fMin, 1);
            EXPECT_EQ (s.fMax, 19);
            EXPECT_EQ (s.fMean, 7);
            EXPECT_EQ (s.fMedian, 4);
            EXPECT_TRUE (s.fStandardDeviation and NearlyEquals (*s.fStandardDeviation, 8.164966, .0001));
            const vector<double> v{5, 3, 19, 1};
            EXPECT_TRUE (NearlyEquals (StandardDeviation (v.begin (), v.end ()), 8.164966, .0001)); // as ComputeCommonStatistics calls it
        }
        {
            // Duration is ordered, though not a built-in arithmetic type: so it gets a min and max (but no standard deviation)
            static_assert (totally_ordered<Duration>);
            CommonStatistics<Duration> s = ComputeCommonStatistics (vector<Duration>{Duration{3}, Duration{1}, Duration{2}});
            EXPECT_EQ (s.fMin, Duration{1});
            EXPECT_EQ (s.fMax, Duration{3});
            EXPECT_EQ (s.fMean, Duration{2});
            EXPECT_EQ (s.fMedian, Duration{2});
            EXPECT_FALSE (s.fStandardDeviation.has_value ());
        }
        {
            // As WebServer::ConnectionManager computes them: from an Iterable, whose end () is a sentinel
            CommonStatistics<Duration> s = ComputeCommonStatistics (Containers::Sequence<Duration>{Duration{3}, Duration{1}, Duration{2}});
            EXPECT_EQ (s.fMin, Duration{1});
            EXPECT_EQ (s.fMax, Duration{3});
        }
        {
            // One value: no standard deviation, which divides by count - 1 (for an int, a division by zero)
            CommonStatistics<int> s = ComputeCommonStatistics (vector<int>{5});
            EXPECT_EQ (s.fMin, 5);
            EXPECT_EQ (s.fMean, 5);
            EXPECT_FALSE (s.fStandardDeviation.has_value ());
        }
        {
            CommonStatistics<double> s = ComputeCommonStatistics (vector<double>{});
            EXPECT_FALSE (s.fMin or s.fMax or s.fMean or s.fMedian or s.fStandardDeviation);
            EXPECT_EQ (s.fCount, 0u);
        }
        {
            CommonStatistics<int> s = ComputeCommonStatistics (Containers::Sequence<int>{3, 1, 2});
            EXPECT_EQ (s.fCount, 3u);
            EXPECT_EQ (Characters::ToString (s), "{count: 3, min: 1, max: 3, mean: 2, median: 2, standard-deviation: 1}"sv);
        }
    }
    GTEST_TEST (Foundation_Math, Test6_Statistics_Percentile_)
    {
        using Time::Duration;
        // From Percentile's documentation
        {
            vector<double> latencies{12, 15, 11, 40, 13};
            EXPECT_EQ (Percentile (latencies, 50), 13);
            EXPECT_EQ (Percentile (latencies, 95), 40);
            EXPECT_EQ (Percentile (latencies, 95, PercentileMethod::eLinearInterpolation), 35);
        }
        // The values 1 to 100, in no order: so the Nth percentile, by nearest rank, is N
        {
            vector<int> v;
            for (int i = 0; i < 100; ++i) {
                v.push_back ((i * 37) % 100 + 1);
            }
            EXPECT_EQ (Percentile (v, 0), 1);
            EXPECT_EQ (Percentile (v, 1), 1);
            EXPECT_EQ (Percentile (v, 1.5), 2); // between two values' ranks: the greater
            EXPECT_EQ (Percentile (v, 7), 7);   // not 8: 7 / 100.0 * 100 is 7.000000000000001
            EXPECT_EQ (Percentile (v, 50), 50);
            EXPECT_EQ (Percentile (v, 95), 95);
            EXPECT_EQ (Percentile (v, 100), 100);
            // Interpolated: between the values around position p * 99 / 100, counting from 0
            EXPECT_EQ (Percentile<double> (v.begin (), v.end (), 0, PercentileMethod::eLinearInterpolation), 1);
            EXPECT_EQ (Percentile<double> (v.begin (), v.end (), 50, PercentileMethod::eLinearInterpolation), 50.5);
            EXPECT_EQ (Percentile<double> (v.begin (), v.end (), 95, PercentileMethod::eLinearInterpolation), 95.05);
            EXPECT_EQ (Percentile<double> (v.begin (), v.end (), 100, PercentileMethod::eLinearInterpolation), 100);
            EXPECT_EQ (Percentile (v, 50, PercentileMethod::eLinearInterpolation), 50); // an int: 50.5, truncated
        }
        // The median is the 50th percentile, interpolated
        for (const vector<double>& v : {vector<double>{5, 3, 19, 1}, vector<double>{5, 3, 19}, vector<double>{2.5}}) {
            EXPECT_EQ (Percentile (v, 50, PercentileMethod::eLinearInterpolation), Median (v));
        }
        // One value: every percentile, by either method
        for (double p : {0.0, 1.0, 50.0, 99.9, 100.0}) {
            EXPECT_EQ (Percentile (vector<double>{7}, p), 7);
            EXPECT_EQ (Percentile (vector<double>{7}, p, PercentileMethod::eLinearInterpolation), 7);
        }
        // Durations, from an Iterable (whose end () is a sentinel)
        {
            Containers::Sequence<Duration> d{Duration{4}, Duration{1}, Duration{3}, Duration{2}};
            EXPECT_EQ (Percentile (d, 75), Duration{3});
            EXPECT_EQ (Percentile (d, 75, PercentileMethod::eLinearInterpolation), Duration{3.25});
        }
    }
    GTEST_TEST (Foundation_Math, Test6_Statistics_RunningStatistics_)
    {
        using Time::Duration;
        auto nearlyEquals = [] (const optional<double>& l, const optional<double>& r) {
            return l and r and NearlyEquals (*l, *r, 1e-12 * max (1.0, abs (*r)));
        };
        // An hour of probes, kept as twelve 5 minute summaries: combined in any grouping, they are the summary of all 60 values
        {
            vector<double> values;
            for (int i = 0; i < 60; ++i) {
                values.push_back (20 + 15 * sin (i * 0.7) + (i % 7)); // latencies, say
            }
            const RunningStatistics<double>   all{values};
            vector<RunningStatistics<double>> rows;
            for (size_t i = 0; i < 12; ++i) {
                rows.push_back (RunningStatistics<double>{span{values}.subspan (i * 5, 5)});
            }
            RunningStatistics<double> inOrder;
            for (const RunningStatistics<double>& r : rows) {
                inOrder += r;
            }
            RunningStatistics<double> backwards;
            for (auto i = rows.rbegin (); i != rows.rend (); ++i) {
                backwards += *i;
            }
            RunningStatistics<double> tree = ((rows[0] + rows[1]) + (rows[2] + rows[3])) + ((rows[4] + rows[5]) + (rows[6] + rows[7])) +
                                             ((rows[8] + rows[9]) + (rows[10] + rows[11]));
            RunningStatistics<double> withEmpties = RunningStatistics<double>{} + inOrder + RunningStatistics<double>{};
            for (const RunningStatistics<double>& s : {inOrder, backwards, tree, withEmpties}) {
                EXPECT_EQ (s.GetCount (), 60u);
                EXPECT_EQ (s.GetMin (), all.GetMin ());
                EXPECT_EQ (s.GetMax (), all.GetMax ());
                EXPECT_TRUE (nearlyEquals (s.GetMean (), all.GetMean ()));
                EXPECT_TRUE (nearlyEquals (s.GetSampleStandardDeviation (), all.GetSampleStandardDeviation ()));
                EXPECT_TRUE (nearlyEquals (s.GetPopulationStandardDeviation (), all.GetPopulationStandardDeviation ()));
            }
            // and agree with what sees every value at once
            EXPECT_EQ (all.GetMin (), *min_element (values.begin (), values.end ()));
            EXPECT_EQ (all.GetMax (), *max_element (values.begin (), values.end ()));
            EXPECT_TRUE (nearlyEquals (all.GetMean (), Mean (values)));
            EXPECT_TRUE (nearlyEquals (all.GetSampleStandardDeviation (), StandardDeviation (values)));
        }
        // None, one, and a summary added to itself
        {
            RunningStatistics<double> none;
            EXPECT_EQ (none.GetCount (), 0u);
            EXPECT_FALSE (none.GetMin () or none.GetMax () or none.GetMean () or none.GetSampleStandardDeviation () or
                          none.GetPopulationStandardDeviation ());
            RunningStatistics<double> one;
            one += 5;
            EXPECT_EQ (one.GetMin (), 5);
            EXPECT_EQ (one.GetMean (), 5);
            EXPECT_EQ (one.GetPopulationStandardDeviation (), 0);
            EXPECT_FALSE (one.GetSampleStandardDeviation ()); // needs two
            RunningStatistics<double> twice = one;
            twice += twice;
            EXPECT_EQ (twice.GetCount (), 2u);
            EXPECT_EQ (twice.GetMean (), 5);
            EXPECT_EQ (twice.GetSampleStandardDeviation (), 0);
            RunningStatistics<double> two{vector<double>{1, 3}};
            two += two;
            EXPECT_EQ (two.GetCount (), 4u);
            EXPECT_EQ (two.GetMean (), 2);
            EXPECT_EQ (two.GetPopulationStandardDeviation (), 1);
        }
        // Values large and close together keep their spread (sample variance 30, as of 4, 7, 13, 16): 1e12, so large that even
        // x87's 64-bit significand loses the sum of squares
        {
            constexpr double                kLarge = 1e12;
            const vector<double>            values{kLarge + 4, kLarge + 7, kLarge + 13, kLarge + 16};
            const RunningStatistics<double> s{values};
            EXPECT_TRUE (NearlyEquals (*s.GetSampleStandardDeviation (), sqrt (30.0), 1e-6));
            const RunningStatistics<double> halves =
                RunningStatistics<double>{span{values}.first (2)} + RunningStatistics<double>{span{values}.last (2)};
            EXPECT_TRUE (NearlyEquals (*halves.GetSampleStandardDeviation (), sqrt (30.0), 1e-6));
            EXPECT_EQ (s.GetMean (), kLarge + 10);
            // A sum of squares loses it: the mean of the squares less the square of the mean subtracts two numbers near 1e24
            double sum{};
            double sumOfSquares{};
            for (double v : values) {
                sum += v;
                sumOfSquares += v * v;
            }
            double sumOfSquaresVariance = (sumOfSquares - sum * sum / 4) / 3;
            EXPECT_FALSE (NearlyEquals (sumOfSquaresVariance, 30.0, 1.0)) << sumOfSquaresVariance;
        }
        // Durations: the mean and standard deviations of Durations are Durations
        {
            const RunningStatistics<Duration> s = RunningStatistics<Duration>{vector<Duration>{Duration{1}, Duration{2}}} +
                                                  RunningStatistics<Duration>{vector<Duration>{Duration{3}, Duration{4}}};
            EXPECT_EQ (s.GetMin (), Duration{1});
            EXPECT_EQ (s.GetMax (), Duration{4});
            EXPECT_EQ (s.GetMean (), Duration{2.5});
            EXPECT_TRUE (NearlyEquals (s.GetSampleStandardDeviation ()->count (), sqrt (5.0 / 3)));
            EXPECT_TRUE (NearlyEquals (s.GetPopulationStandardDeviation ()->count (), sqrt (1.25)));
        }
        // An integer T, or a duration with an integer count: the mean truncated
        {
            EXPECT_EQ ((RunningStatistics<int>{vector<int>{1, 2}}.GetMean ()), 1);
            const RunningStatistics<chrono::milliseconds> s{vector<chrono::milliseconds>{chrono::milliseconds{1}, chrono::milliseconds{2}}};
            EXPECT_EQ (s.GetMean (), chrono::milliseconds{1});
            EXPECT_EQ (s.GetMax (), chrono::milliseconds{2});
        }
        // Rebuilt from its State, a summary equals the original - an empty one too
        {
            const RunningStatistics<double> s{vector<double>{1, 2, 6}};
            EXPECT_EQ ((RunningStatistics<double>{s.GetState ()}), s);
            EXPECT_EQ ((RunningStatistics<double>{RunningStatistics<double>{}.GetState ()}), RunningStatistics<double>{});
            EXPECT_EQ (s.GetState ().fMin, 1);
            EXPECT_EQ (s.GetState ().fSumOfSquaredDeviations, 14);
        }
#if qStroika_Foundation_Debug_AssertionsChecked
        // adding a NaN fails a Require: Test::Setup's assertion handler prints each failure to wcerr, so match the Require's
        // own text - that it died of that, and not of something else
        EXPECT_DEATH_IF_SUPPORTED ({ RunningStatistics<double>{} += numeric_limits<double>::quiet_NaN (); }, "isnan");
#endif
    }
    GTEST_TEST (Foundation_Math, Test6_Statistics_LogHistogram_)
    {
        using Common::CountedValue;
        using Time::Duration;
        using Traversal::Range;
        constexpr double kRelativeError = 0.01; // the default Options'
        // within the relative error of the exact value - and a hair, for rounding in the logs that place values in buckets
        auto within = [] (double got, double exact, double relativeError) {
            return abs (got - exact) <= relativeError * abs (exact) * (1 + 1e-9);
        };
        // An hour of probe latencies, in seconds - a median of 5ms, and a long tail - as twelve 5-minute rows of 300
        mt19937                  rng{1332};
        lognormal_distribution<> latency{log (0.005), 1.5};
        vector<double>           values;
        for (int i = 0; i < 12 * 300; ++i) {
            values.push_back (latency (rng));
        }
        const LogHistogram<double> all{values};
        EXPECT_EQ (all.GetOptions ().GetBucketCount (), 1101u); // 1% from a microsecond to an hour
        EXPECT_EQ (all.GetCount (), values.size ());
        // Each percentile within the relative error of Math::Percentile's, from all the values; the 0th and 100th exactly
        for (double p : {0.0, 0.1, 1.0, 5.0, 25.0, 50.0, 75.0, 90.0, 95.0, 99.0, 99.9, 100.0}) {
            EXPECT_TRUE (within (*all.GetPercentile (p), Percentile (values, p), kRelativeError)) << p;
        }
        EXPECT_EQ (all.GetPercentile (0), *min_element (values.begin (), values.end ()));
        EXPECT_EQ (all.GetPercentile (100), *max_element (values.begin (), values.end ()));
        // The rows, added up in any grouping, are the hour's histogram - bucket for bucket
        {
            vector<LogHistogram<double>> rows;
            for (size_t i = 0; i < 12; ++i) {
                rows.push_back (LogHistogram<double>{span{values}.subspan (i * 300, 300)});
            }
            LogHistogram<double> inOrder;
            for (const LogHistogram<double>& r : rows) {
                inOrder += r;
            }
            LogHistogram<double> tree = ((rows[0] + rows[1]) + (rows[2] + rows[3])) + ((rows[4] + rows[5]) + (rows[6] + rows[7])) +
                                        ((rows[8] + rows[9]) + (rows[10] + rows[11]));
            EXPECT_EQ (inOrder, all);
            EXPECT_EQ (tree, all);
            EXPECT_EQ (LogHistogram<double>{} + all + LogHistogram<double>{}, all);
            // and one added to itself has each of its values twice
            vector<double> twiceValues{values.begin (), values.begin () + 300};
            twiceValues.insert (twiceValues.end (), values.begin (), values.begin () + 300);
            LogHistogram<double> twice = rows[0];
            twice += twice;
            EXPECT_EQ (twice, LogHistogram<double>{twiceValues});
        }
        // Its buckets are contiguous, each counting the values in its range - and ReBin spreads them over display bins
        {
            Containers::Sequence<CountedValue<Range<double>, uint64_t>> buckets = all.GetBuckets ();
            uint64_t                                                    total{};
            optional<double>                                            previousUpperBound;
            for (const CountedValue<Range<double>, uint64_t>& b : buckets) {
                if (previousUpperBound) {
                    EXPECT_EQ (b.fValue.GetLowerBound (), *previousUpperBound);
                }
                previousUpperBound = b.fValue.GetUpperBound ();
                EXPECT_EQ (static_cast<uint64_t> (count_if (values.begin (), values.end (), [&] (double v) { return b.fValue.Contains (v); })), b.fCount);
                total += b.fCount;
            }
            EXPECT_EQ (total, all.GetCount ()); // none below or above the range
            struct Buckets : ReBin::DataDescriptorBase<double, double> {
                Containers::Sequence<CountedValue<Range<double>, uint64_t>> fBuckets;
                size_t                                                      GetBucketCount () const
                {
                    return fBuckets.size ();
                }
                Range<double> GetBucketRange (size_t i) const
                {
                    return fBuckets[i].fValue;
                }
                double GetValue (size_t i) const
                {
                    return static_cast<double> (fBuckets[i].fCount);
                }
            };
            Buckets source;
            source.fBuckets = buckets;
            double                                         bins[10]{}; // 0 to 1 second, by 100ms
            ReBin::UpdatableDataDescriptor<double, double> display{begin (bins), end (bins), 0, 1};
            ReBin::ReBin (source, &display);
            // as many as the values below a second - but for the part of the bucket across 1 second that is above it
            double inBins = 0;
            for (double b : bins) {
                inBins += b;
            }
            double acrossOneSecond = 0;
            for (const CountedValue<Range<double>, uint64_t>& b : buckets) {
                if (b.fValue.Contains (1.0)) {
                    acrossOneSecond = static_cast<double> (b.fCount);
                }
            }
            EXPECT_LE (abs (inBins - static_cast<double> (count_if (values.begin (), values.end (), [] (double v) { return v < 1; }))),
                       acrossOneSecond + 1e-6);
        }
        // Rebuilt from its State, a histogram equals the original; the State holds just the buckets holding values
        {
            EXPECT_EQ (LogHistogram<double>{all.GetState ()}, all);
            size_t notEmpty = 0;
            for (const CountedValue<Range<double>, uint64_t>& b : all.GetBuckets ()) {
                notEmpty += b.fCount != 0;
            }
            EXPECT_EQ (all.GetState ().fBuckets.size (), notEmpty);
        }
        // Values below the range - zero and negative ones too - and above it: in the underflow and overflow buckets
        {
            const LogHistogram<double> h{vector<double>{-5, 0, 0.5, 50, 1000, 2000, 100}, LogHistogram<double>::Options{.fMin = 1, .fMax = 100}};
            EXPECT_EQ (h.GetUnderflowCount (), 3u);
            EXPECT_EQ (h.GetOverflowCount (), 2u);
            EXPECT_EQ (h.GetCount (), 7u);
            EXPECT_EQ (h.GetMin (), -5);
            EXPECT_EQ (h.GetMax (), 2000);
            EXPECT_EQ (h.GetPercentile (0), -5);
            EXPECT_EQ (h.GetPercentile (40), -5); // the 3rd: in the underflow bucket, which gives the least value
            EXPECT_TRUE (within (*h.GetPercentile (50), 50, kRelativeError));  // the 4th
            EXPECT_TRUE (within (*h.GetPercentile (60), 100, kRelativeError)); // the 5th: fMax, in the last bucket
            EXPECT_EQ (h.GetPercentile (80), 2000); // the 6th, 1000: in the overflow bucket, which gives the greatest value
            EXPECT_EQ (h.GetPercentile (100), 2000);
            Containers::Sequence<CountedValue<Range<double>, uint64_t>> buckets = h.GetBuckets ();
            ASSERT_GE (buckets.size (), 1u);
            EXPECT_TRUE (buckets[0].fValue.Contains (50));
            EXPECT_TRUE (buckets[buckets.size () - 1].fValue.Contains (100)); // the last bucket's range ends at fMax, closed
            EXPECT_EQ (buckets[buckets.size () - 1].fValue.GetUpperBound (), 100);
        }
        // An integer T: values below 1 / (2 * 1%), 50, come back exactly; others within the relative error and half a unit
        {
            vector<int> smallValues;
            for (int i = 0; i < 200; ++i) {
                smallValues.push_back ((i * 37) % 49 + 1);
            }
            const LogHistogram<int> h{smallValues};
            for (double p = 0; p <= 100; p += 0.5) {
                EXPECT_EQ (h.GetPercentile (p), Percentile (smallValues, p)) << p;
            }
            // each bucket's range holds integers, and counts those of them in the values
            for (const CountedValue<Range<int>, uint64_t>& b : h.GetBuckets ()) {
                EXPECT_EQ (
                    static_cast<uint64_t> (count_if (smallValues.begin (), smallValues.end (), [&] (int v) { return b.fValue.Contains (v); })), b.fCount);
            }
            uniform_int_distribution<int> anInt{1, 1'000'000};
            vector<int>                   largeValues;
            for (int i = 0; i < 2000; ++i) {
                largeValues.push_back (anInt (rng));
            }
            const LogHistogram<int> hl{largeValues};
            for (double p : {1.0, 25.0, 50.0, 95.0, 99.0}) {
                double exact = Percentile (largeValues, p);
                EXPECT_LE (abs (*hl.GetPercentile (p) - exact), kRelativeError * exact + 0.5) << p;
            }
            EXPECT_EQ (hl.GetOptions ().fMax, numeric_limits<int>::max ());
        }
        // Durations: a percentile of Durations is a Duration
        {
            vector<Duration> durations;
            for (double v : values) {
                durations.push_back (Duration{v});
            }
            const LogHistogram<Duration> d{durations};
            EXPECT_EQ (d.GetOptions ().fMin, Duration{1e-6});
            EXPECT_EQ (d.GetOptions ().fMax, Duration{3600});
            for (double p : {0.0, 1.0, 50.0, 95.0, 99.0, 100.0}) {
                optional<Duration> got = d.GetPercentile (p);
                EXPECT_TRUE (got and within (got->count (), Percentile (durations, p).count (), kRelativeError)) << p;
            }
            EXPECT_EQ (d.GetPercentile (100), *max_element (durations.begin (), durations.end ()));
            EXPECT_EQ (d.GetBuckets ().size (), all.GetBuckets ().size ());
        }
        // A duration counting whole milliseconds: from 1ms, as near a microsecond as it counts; percentiles to the nearest
        {
            using chrono::milliseconds;
            const LogHistogram<milliseconds> h{vector<milliseconds>{milliseconds{1}, milliseconds{2}, milliseconds{2}, milliseconds{900}}};
            EXPECT_EQ (h.GetOptions ().fMin, milliseconds{1});
            EXPECT_EQ (h.GetOptions ().fMax, chrono::hours{1});
            EXPECT_EQ (h.GetPercentile (50), milliseconds{2});
            EXPECT_EQ (h.GetPercentile (100), milliseconds{900});
            // and its buckets are whole milliseconds, as for an integer T: none of the values is lost in a bucket narrower than one
            uint64_t inBuckets = 0;
            for (const CountedValue<Range<milliseconds>, uint64_t>& b : h.GetBuckets ()) {
                EXPECT_TRUE (b.fValue.GetLowerBound () < b.fValue.GetUpperBound ());
                inBuckets += b.fCount;
            }
            EXPECT_EQ (inBuckets, 4u);
        }
        // None
        {
            const LogHistogram<double> none;
            EXPECT_EQ (none.GetCount (), 0u);
            EXPECT_FALSE (none.GetPercentile (50) or none.GetMin () or none.GetMax ());
            EXPECT_TRUE (none.GetBuckets ().empty ());
            EXPECT_EQ (none + none, none);
            EXPECT_EQ (LogHistogram<double>{none.GetState ()}, none);
        }
        // Options that lay out no buckets
        {
            using Options = LogHistogram<double>::Options;
            EXPECT_FALSE ((Options{.fRelativeError = 0}.GetBucketCount ()));
            EXPECT_FALSE ((Options{.fRelativeError = 1}.GetBucketCount ()));
            EXPECT_FALSE ((Options{.fMin = 0}.GetBucketCount ()));
            EXPECT_FALSE ((Options{.fMin = 5, .fMax = 5}.GetBucketCount ()));
            EXPECT_FALSE ((Options{.fRelativeError = 1e-9}.GetBucketCount ())); // 11 billion
            EXPECT_EQ ((Options{.fRelativeError = 0.05, .fMin = 1, .fMax = 100}.GetBucketCount ()), 47u);
        }
    }
}

namespace {
    GTEST_TEST (Foundation_Math, Test7_NearlyEquals_)
    {
        // From Function docs
        EXPECT_TRUE (NearlyEquals (Math::nan (), Math::nan ()));
        EXPECT_TRUE (not NearlyEquals (Math::nan (), 3));
        EXPECT_TRUE (NearlyEquals (Math::infinity (), Math::infinity ()));
        EXPECT_TRUE (not NearlyEquals (Math::infinity (), -Math::infinity ()));
        EXPECT_TRUE (not NearlyEquals (Math::infinity (), 3));
        EXPECT_TRUE (not NearlyEquals (5, 3));
        EXPECT_TRUE (NearlyEquals (5, 3, 2));
        EXPECT_TRUE (NearlyEquals (0.0, -0.0));

        EXPECT_TRUE (Math::NearlyEquals (1.0, 1.0 + numeric_limits<double>::epsilon ()));
        EXPECT_TRUE (Math::NearlyEquals (Math::nan<double> (), Math::nan<double> ()));
        EXPECT_TRUE (not Math::NearlyEquals (1.0, 1.1));
        if constexpr (numeric_limits<double>::digits10 > 14) {
            EXPECT_TRUE (Math::NearlyEquals (1.0e22, 1.000000000000001e22));
        }
        EXPECT_TRUE (not Math::NearlyEquals (1.0e22, 1.1e22));
    }
}

namespace {
    GTEST_TEST (Foundation_Math, Test8_LinearAlgebra_Matrix_)
    {
        using namespace LinearAlgebra;
        {
            Matrix<int> m{10, 10};
            EXPECT_EQ (m[3][3], 0);
            m.SetAt (3, 3, 5);
            EXPECT_EQ (m[3][3], 5);
            // @todo support that sort of assign!!!
            //m[3][3] = 5;
        }
    }
}

namespace {
    GTEST_TEST (Foundation_Math, Test9_Optimization_DownhillSimplexMinimization_)
    {
        using namespace Math::Optimization;
        using Characters::String;
        using Containers::Sequence;

        {
            //  COMPARE TEST WITH bash -c "python nelder_mead.py"
            //              [array([ -1.58089710e+00,  -2.39020317e-03,   1.39669799e-06]), -0.99994473460027922]
            DownhillSimplexMinimization::TargetFunction<double> f = [] (const Traversal::Iterable<double>& x) {
                return sin (x.Nth (0)) * cos (x.Nth (1)) * 1 / (abs (x.Nth (2)) + 1);
            };
            DownhillSimplexMinimization::Results<double> result = DownhillSimplexMinimization::Run (f, {0, 0, 0});
            EXPECT_TRUE (Math::NearlyEquals (result.fOptimizedParameters.Nth (0), -1.58089710e+00, 1e-5));
            EXPECT_TRUE (Math::NearlyEquals (result.fOptimizedParameters.Nth (1), -2.39020317e-03, 1e-5));
            EXPECT_TRUE (Math::NearlyEquals (result.fOptimizedParameters.Nth (2), 1.39669799e-06, 1e-5));
            EXPECT_TRUE (Math::NearlyEquals (result.fScore, -0.99994473460027922, 1e-5));
        }
        {
            DownhillSimplexMinimization::TargetFunction<double> f = [] (const Sequence<double>& x) {
                double d = x[0];
                if (d < 0 or d >= numbers::pi) { // avoid falling off ends of ranges - periodic function
                    return 100.0;
                }
                return -cos (d);
            };
            DownhillSimplexMinimization::Results<double> result = DownhillSimplexMinimization::Run (f, {.1});
            EXPECT_TRUE (Math::NearlyEquals (result.fOptimizedParameters[0], 0.0, 1e-10));
        }
        {
            // Sample from Block tuner calibration code
            constexpr double                                            NominalPhiNeutralAngle = 0.541052;
            constexpr double                                            NominalGrooveSpacing   = 1.00E-05;
            static constexpr Common::KeyValuePair<double, unsigned int> kCalData_[]            = {
                {797.4, 24568}, {800.2, 24714}, {803.1, 24860},  {805.3, 25006},  {808.2, 25152},  {810.5, 25298}, {813, 25444},
                {815.5, 25590}, {817.9, 25736}, {820.4, 25882},  {823.1, 26028},  {825.5, 26174},  {828.5, 26320}, {831.2, 26466},
                {833.7, 26612}, {836.2, 26758}, {839.1, 26904},  {842.1, 27050},  {844.6, 27196},  {847.2, 27342}, {850.2, 27488},
                {853.1, 27634}, {855.6, 27780}, {858.5, 27926},  {861.6, 28072},  {864.2, 28218},  {867.2, 28364}, {870.1, 28510},
                {872.9, 28656}, {875.7, 28802}, {878.9, 28948},  {881.6, 29094},  {885, 29240},    {887.7, 29386}, {891, 29532},
                {894, 29678},   {897.3, 29824}, {900.3, 29970},  {903.7, 30116},  {906.7, 30262},  {910.1, 30408}, {913.4, 30554},
                {916.6, 30700}, {920.2, 30846}, {923.5, 30992},  {926.6, 31138},  {929.9, 31284},  {933.2, 31430}, {936.6, 31576},
                {940.3, 31722}, {943.9, 31868}, {947.6, 32014},  {951.1, 32160},  {955, 32306},    {958.6, 32452}, {962.4, 32598},
                {966, 32744},   {969.9, 32890}, {973.3, 33036},  {977.2, 33182},  {981.1, 33328},  {984.8, 33474}, {988.5, 33620},
                {992.3, 33766}, {996.3, 33912}, {1000.5, 34058}, {1004.5, 34204}, {1008.9, 34350}, {1013, 34496},  {1020.8, 34768},
            };
            struct K_Constants_ {
                double k1;
                double k2;
                double tunerInfoD;
                double tunerInfoM{1};
                String ToString () const
                {
                    using namespace Characters::Literals;
                    Characters::StringBuilder sb;
                    sb << "{"sv;
                    sb << "k1: "sv << "{:.10e}"_f(k1) << ","sv;
                    sb << "k2: "sv << "{:.10e}"_f(k2) << ","sv;
                    sb << "tunerInfoD: "sv << "{:.10e}"_f(tunerInfoD) << ","sv;
                    sb << "tunerInfoM: "sv << "{:.10e}"_f(tunerInfoM);
                    sb << "}"sv;
                    return sb;
                }
            };
            static constexpr double kDACcountMax_          = 65536;
            static constexpr double k32K                   = kDACcountMax_ / 2;
            auto                    WaveNumber2Wavelength_ = [] (double wn) -> double { return 0.01 / wn; };
            auto                    MDrive2WaveLength      = [] (const K_Constants_& constants, double mirrorDriveValue) -> double {
                double signedMDrive = mirrorDriveValue - k32K;
                return 2 * constants.tunerInfoD / constants.tunerInfoM * sin (constants.k2 + constants.k1 * signedMDrive / k32K);
            };
            auto wavelengthModel = [=] (const K_Constants_& parameters, unsigned int mdrive) {
                constexpr double kMinWaveLengthAllowed_{1.0e-20};
                return Math::AtLeast (MDrive2WaveLength (parameters, mdrive), kMinWaveLengthAllowed_);
            };
            Sequence<double> initialGuess{-4.5 / 210 * 1000 * numbers::pi / 180, NominalPhiNeutralAngle};
            K_Constants_     mdKConstants = {};
            mdKConstants.tunerInfoD       = NominalGrooveSpacing;
            auto fitFun                   = [=] (const K_Constants_& parameters) {
                double result{};
                size_t nEntries{std::size (kCalData_)};
                for (auto i : kCalData_) {
                    double computedWavelength = wavelengthModel (parameters, i.fValue);
                    Assert (computedWavelength > 0);
                    double calibratedWaveLength = WaveNumber2Wavelength_ (i.fKey);
                    Assert (pow (calibratedWaveLength - computedWavelength, 2) / computedWavelength >= 0);
                    result += pow (calibratedWaveLength - computedWavelength, 2) / computedWavelength;
                }
                return sqrt (result) / nEntries;
            };
            DownhillSimplexMinimization::TargetFunction<double> f = [=] (const Traversal::Iterable<double>& x) -> double {
                K_Constants_ tmp = mdKConstants;
                tmp.k1           = x.Nth (0);
                tmp.k2           = x.Nth (1);
                return fitFun (tmp);
            };
            DownhillSimplexMinimization::Options<double> options;
            options.fNoImprovementThreshold                     = 1e-12;
            DownhillSimplexMinimization::Results<double> result = DownhillSimplexMinimization::Run (f, initialGuess, options);
            EXPECT_TRUE (Math::NearlyEquals (result.fOptimizedParameters[0], -0.52946138144, 1e-5));
            EXPECT_TRUE (Math::NearlyEquals (result.fOptimizedParameters[1], 0.54376305163, 1e-5));
            // Silly to use Nth here, but I used to, and it used to trigger an address sanitizer issue (probably a bug with asan). But still - leave test in -- LGP 2018-09-28
            EXPECT_TRUE (Math::NearlyEquals (result.fOptimizedParameters.Nth (0), -0.52946138144, 1e-5));
            EXPECT_TRUE (Math::NearlyEquals (result.fOptimizedParameters.Nth (1), 0.54376305163, 1e-5));
        }
    }
}

namespace {
    /*
     *  The six-hump camel function, from (0, 3): once, Nelder-Mead's contraction step finds no better point, and only its
     *  reduction step (shrinking the simplex toward its best point) lets the search go on - to a global minimum,
     *  f (0.0898420, -0.7126564) = -1.0316285 (https://www.sfu.ca/~ssurjano/camel6.html).
     *
     *  COMPARE TEST WITH fchollet's nelder_mead.py: [0.08972458685532583, -0.7126430258919694], -1.0316283998362747
     */
    GTEST_TEST (Foundation_Math, Optimization_DownhillSimplexMinimization_Reduction_)
    {
        using namespace Math::Optimization;
        using Containers::Sequence;
        DownhillSimplexMinimization::TargetFunction<double> f = [] (const Sequence<double>& v) {
            double x = v[0];
            double y = v[1];
            return (4 - 2.1 * x * x + x * x * x * x / 3) * x * x + x * y + (-4 + 4 * y * y) * y * y;
        };
        DownhillSimplexMinimization::Results<double> result = DownhillSimplexMinimization::Run (f, {0, 3});
        EXPECT_NEAR (result.fOptimizedParameters[0], 0.0898420, 1e-3);
        EXPECT_NEAR (result.fOptimizedParameters[1], -0.7126564, 1e-3);
        EXPECT_NEAR (result.fScore, -1.0316285, 1e-5);
    }
}
#endif

int main (int argc, const char* argv[])
{
    Test::Setup (argc, argv);
#if qStroika_HasComponent_googletest
    return RUN_ALL_TESTS ();
#else
    cerr << "[  SKIPPED ] every test - Stroika regression tests require building with google test feature" << endl;
#endif
}
