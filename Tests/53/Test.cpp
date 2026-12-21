/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
//  TEST    Foundation::Traversal
#include "Stroika/Foundation/StroikaPreComp.h"

#include <algorithm>
#include <iostream>
#include <numeric>

#include "Stroika/Foundation/Characters/Format.h"
#include "Stroika/Foundation/Characters/String.h"
#include "Stroika/Foundation/Characters/ToString.h"
#include "Stroika/Foundation/Common/Enumeration.h"
#include "Stroika/Foundation/Common/Locale.h"
#include "Stroika/Foundation/Containers/Bijection.h"
#include "Stroika/Foundation/Containers/Collection.h"
#include "Stroika/Foundation/Containers/Concrete/Sequence_Array.h"
#include "Stroika/Foundation/Containers/Concrete/Sequence_LinkedList.h"
#include "Stroika/Foundation/Containers/Mapping.h"
#include "Stroika/Foundation/Containers/Sequence.h"
#include "Stroika/Foundation/Debug/Assertions.h"
#include "Stroika/Foundation/Debug/Visualizations.h"
#include "Stroika/Foundation/IO/Network/InternetAddress.h"
#include "Stroika/Foundation/Time/DateTime.h"
#include "Stroika/Foundation/Time/Duration.h"
#include "Stroika/Foundation/Time/Realtime.h"
#include "Stroika/Foundation/Traversal/DiscreteRange.h"
#include "Stroika/Foundation/Traversal/DisjointDiscreteRange.h"
#include "Stroika/Foundation/Traversal/DisjointRange.h"
#include "Stroika/Foundation/Traversal/FunctionalApplication.h"
#include "Stroika/Foundation/Traversal/Generator.h"
#include "Stroika/Foundation/Traversal/Partition.h"
#include "Stroika/Foundation/Traversal/Range.h"

#include "Stroika/Frameworks/Test/TestHarness.h"

using namespace Stroika::Foundation;
using namespace Stroika::Foundation::Characters::Literals;
using namespace Stroika::Foundation::Traversal;

using namespace Stroika::Frameworks;

#if qStroika_HasComponent_googletest

namespace {
    GTEST_TEST (Foundation_Traversal, Test_1_BasicRange_)
    {
        Debug::TraceContextBumper ctx{"{}::Test_1_BasicRange_ ()"};
        {
            Range<int> r (3, 5, eFullyClosed);
            EXPECT_TRUE (not r.empty ());
            EXPECT_TRUE (r.Contains (3));
        }
        {
            Range<double> r (3, 5, eClosedOpen);
            EXPECT_TRUE (not r.empty ());
            EXPECT_TRUE (r.Contains (3));
        }
        {
            Range<double> r{3, 5, Openness::eOpen, Openness::eOpen};
            EXPECT_TRUE (not r.Contains (3));
        }
        {
            Range<int> rc (3, 7, Openness::eClosed, Openness::eClosed);
            Range<int> ro{3, 7, Openness::eOpen, Openness::eOpen};
            EXPECT_TRUE (rc.Contains (ro));
            EXPECT_TRUE (not ro.Contains (rc));
            Range<int> ri (4, 6, eFullyClosed);
            EXPECT_TRUE (rc.Contains (ri));
            EXPECT_TRUE (ro.Contains (ri));
            EXPECT_TRUE (not ri.Contains (rc));
            EXPECT_TRUE (not ri.Contains (ro));
            Range<int> e{};
            EXPECT_TRUE (rc.Contains (e)); // any set contains the empty set
        }
        {
            using namespace RangeSupport;
            using RT         = ExplicitTraits<int, DefaultOpenness<int>, ExplicitBounds<int, -3, 100>>;
            Range<int, RT> x = Range<int, RT>::FullRange (eFullyClosed);
            EXPECT_TRUE (x.GetLowerBound () == -3);
            EXPECT_TRUE (x.GetUpperBound () == 100);
        }
        {
            // ALLOW THIS WHEN WE HAVE NEW CHECKED OPTINAL PARANM - EXPECT_TRUE ((Range<int>{1, 1, Openness::eOpen, Openness::eOpen} == Range<int>{3, 3, Openness::eOpen, Openness::eOpen}));
            EXPECT_TRUE ((Range<int>{1, 1, Openness::eClosed, Openness::eClosed} != Range<int>{3, 3, Openness::eClosed, Openness::eClosed}));
        }
        {
            auto r1  = Range<int>{3, 6, eFullyClosed};
            auto r2l = 2 * r1;
            auto r2r = r1 * 2;
            EXPECT_TRUE ((r2l == Range<int>{6, 12, eFullyClosed}));
            EXPECT_TRUE ((r2r == Range<int>{6, 12, eFullyClosed}));
        }
        {
            auto r1  = Range<int>{3, 6, eFullyClosed};
            auto r2l = 2 + r1;
            auto r2r = r1 + 2;
            EXPECT_TRUE ((r2l == Range<int>{5, 8, eFullyClosed}));
            EXPECT_TRUE ((r2r == Range<int>{5, 8, eFullyClosed}));
        }
        {
            using namespace RangeSupport;
            auto r1 = Range<int, ExplicitTraits<int, ExplicitOpenness<RangeOpenness::eFullyOpen>>>{3, 6, eFullyOpen};
            EXPECT_TRUE (r1.Clamp (3) == 4);
            EXPECT_TRUE (r1.Clamp (2) == 4);
            EXPECT_TRUE (r1.Clamp (8) == 5);
        }
        {
            using namespace RangeSupport;
            auto r1 = Range<int, ExplicitTraits<int, ExplicitOpenness<RangeOpenness::eFullyClosed>>>{3, 6, eFullyClosed};
            EXPECT_TRUE (r1.Clamp (3) == 3);
            EXPECT_TRUE (r1.Clamp (2) == 3);
            EXPECT_TRUE (r1.Clamp (4) == 4);
            EXPECT_TRUE (r1.Clamp (8) == 6);
        }
        {
            using namespace RangeSupport;
            auto r1 = Range<int, ExplicitTraits<int, ExplicitOpenness<RangeOpenness::eFullyClosed>>>{3, 3, eFullyClosed};
            EXPECT_TRUE (r1.Clamp (3) == 3);
            EXPECT_TRUE (r1.Clamp (2) == 3);
            EXPECT_TRUE (r1.Clamp (8) == 3);
        }
        {
            // test helper to assure answer for (A,B) is same as (B,A) - commutative
            auto verifyIntersectsIsCommutative = [] (const Range<int>& p1, const Range<int>& p2) {
                bool r = p1.Intersects (p2);
                EXPECT_TRUE (r == p2.Intersects (p1));
                return r;
            };
            constexpr auto eOpen   = Openness::eOpen;
            constexpr auto eClosed = Openness::eClosed;
            EXPECT_TRUE (verifyIntersectsIsCommutative (Range<int>{1, 3, eFullyClosed}, Range<int>{2, 2, eClosed, eClosed}));
            EXPECT_TRUE (not verifyIntersectsIsCommutative (Range<int>{1, 3, eOpen, eOpen}, Range<int>{3, 4, eClosed, eClosed}));
            EXPECT_TRUE (verifyIntersectsIsCommutative (Range<int>{1, 3, eClosed, eClosed}, Range<int>{0, 1, eClosed, eClosed}));
            EXPECT_TRUE (verifyIntersectsIsCommutative (Range<int>{1, 3, eClosed, eClosed}, Range<int>{1, 1, eClosed, eClosed}));
            EXPECT_TRUE (verifyIntersectsIsCommutative (Range<int>{1, 10, eFullyClosed}, Range<int>{3, 4, eFullyClosed}));
            EXPECT_TRUE (verifyIntersectsIsCommutative (Range<int>{1, 10, eFullyClosed}, Range<int>{3, 3, eClosed, eClosed}));
            EXPECT_TRUE (verifyIntersectsIsCommutative (Range<int>{5, 10, eFullyClosed}, Range<int>{3, 7, eFullyClosed}));
            EXPECT_TRUE (verifyIntersectsIsCommutative (Range<int>{5, 10, eClosed, eClosed}, Range<int>{5, 5, eClosed, eClosed}));
        }
    }
}

namespace {
    GTEST_TEST (Foundation_Traversal, Test_2_BasicDiscreteRangeIteration_)
    {
        Debug::TraceContextBumper ctx{"{}::Test_2_BasicDiscreteRangeIteration_"};
        {
            DiscreteRange<int> r (3, 5);
            EXPECT_TRUE (not r.empty ());
            EXPECT_TRUE (r.Contains (3));
        }
        {
            DiscreteRange<int> r;
            EXPECT_TRUE (r.empty ());
        }
        {
            DiscreteRange<int> r (3, 3);
            EXPECT_TRUE (not r.empty ());
            EXPECT_TRUE (r.Elements ().size () == 1);
        }
        {
            int nItemsHit   = 0;
            int lastItemHit = 0;
            for (auto i : DiscreteRange<int> (3, 5).Elements ()) {
                nItemsHit++;
                EXPECT_TRUE (lastItemHit < i);
                lastItemHit = i;
            }
            EXPECT_TRUE (nItemsHit == 3);
            EXPECT_TRUE (lastItemHit == 5); /// IN DISCUSSION - OPEN ENDED RHS?
        }
        {
            int nItemsHit   = 0;
            int lastItemHit = 0;
            for (auto i : DiscreteRange<int> (3, 5)) {
                nItemsHit++;
                EXPECT_TRUE (lastItemHit < i);
                lastItemHit = i;
            }
            EXPECT_TRUE (nItemsHit == 3);
            EXPECT_TRUE (lastItemHit == 5); /// IN DISCUSSION - OPEN ENDED RHS?
        }
    }
}

namespace {
    namespace Test3_ {
        enum class Color {
            red,
            blue,
            green,
        };
        constexpr Stroika::Foundation::Common::EnumBounds<Color> EnumBoundsOf (Color)
        {
            return {Color::red, Color::green};
        }
    }
    GTEST_TEST (Foundation_Traversal, Test_3_SimpleDiscreteRangeWithEnumsTest_)
    {
        Debug::TraceContextBumper ctx{"{}::Test_3_SimpleDiscreteRangeWithEnumsTest_"};
        using Color = Test3_::Color;

        {
            using namespace RangeSupport;
            Color min1 = DefaultTraits<Color>::kLowerBound;
            Color max1 = DefaultTraits<Color>::kUpperBound;
            Color min2 = Default_Enum<Color>::kLowerBound;
            Color max2 = Default_Enum<Color>::kUpperBound;
            Color min3 = ExplicitTraits<Color, DefaultOpenness<Color>,
                                        ExplicitBounds<Color, Common::kEnumBounds<Color>.fFirst, Common::kEnumBounds<Color>.fLast>>::kLowerBound;
            Color max3 = ExplicitTraits<Color, DefaultOpenness<Color>,
                                        ExplicitBounds<Color, Common::kEnumBounds<Color>.fFirst, Common::kEnumBounds<Color>.fLast>>::kUpperBound;
            constexpr Common::EnumBounds<Color> kBounds = Common::kEnumBounds<Color>;
            EXPECT_TRUE (Color::red == kBounds.fFirst and Color::green == kBounds.fLast);
            EXPECT_TRUE (min1 == kBounds.fFirst and max1 == kBounds.fLast);
            EXPECT_TRUE (min2 == kBounds.fFirst and max2 == kBounds.fLast);
            EXPECT_TRUE (min3 == kBounds.fFirst and max3 == kBounds.fLast);
        }
        {
            using namespace RangeSupport;
            EXPECT_TRUE (Default_Enum<Color>::GetNext (Common::kEnumBounds<Color>.fFirst) == Color::blue);
            EXPECT_TRUE (Default_Enum<Color>::GetPrevious (Color::blue) == Color::red);
        }
        {
            int             nItemsHit = 0;
            optional<Color> lastItemHit;
            for (auto i : DiscreteRange<Color>::FullRange ().Elements ()) {
                nItemsHit++;
                EXPECT_TRUE (not lastItemHit.has_value () or *lastItemHit < i);
                lastItemHit = i;
            }
            EXPECT_TRUE (nItemsHit == 3);
            EXPECT_TRUE (lastItemHit == Color::green);
        }
        {
            using namespace RangeSupport;
            int             nItemsHit = 0;
            optional<Color> lastItemHit;
            for (auto i : DiscreteRange<Color, DefaultTraits<Color>>::FullRange ().Elements ()) {
                nItemsHit++;
                EXPECT_TRUE (not lastItemHit.has_value () or *lastItemHit < i);
                lastItemHit = i;
            }
            EXPECT_TRUE (nItemsHit == 3);
            EXPECT_TRUE (lastItemHit == Color::green);
        }
        {
            int             nItemsHit = 0;
            optional<Color> lastItemHit;
            for (auto i : DiscreteRange<Color> (optional<Color>{}, optional<Color>{}).Elements ()) {
                nItemsHit++;
                EXPECT_TRUE (not lastItemHit.has_value () or *lastItemHit < i);
                lastItemHit = i;
            }
            EXPECT_TRUE (nItemsHit == 3);
            EXPECT_TRUE (lastItemHit == Color::green);
        }
        {
            int             nItemsHit = 0;
            optional<Color> lastItemHit;
            DiscreteRange<Color> (optional<Color> (), optional<Color>{}).Elements ().Apply ([&nItemsHit, &lastItemHit] (Color i) {
                nItemsHit++;
                EXPECT_TRUE (not lastItemHit.has_value () or *lastItemHit < i);
                lastItemHit = i;
            });
            EXPECT_TRUE (nItemsHit == 3);
            EXPECT_TRUE (lastItemHit == Color::green);
        }
    }
}

namespace {
    GTEST_TEST (Foundation_Traversal, Test4_FunctionalApplicationContext_MapTest_)
    {
        Debug::TraceContextBumper ctx{"{}::Test4_FunctionalApplicationContext_MapTest_"};
        {
            Containers::Sequence<int> n;
            n.Append (1);
            n.Append (2);
            n.Append (3);
            Containers::Sequence<int> n1 =
                Containers::Sequence<int> (FunctionalApplicationContext<int> (n).Map<int> ([] (int i) -> int { return i + 1; }));
            EXPECT_TRUE (n1.size () == 3);
            EXPECT_TRUE (n1[0] == 2);
            EXPECT_TRUE (n1[1] == 3);
            EXPECT_TRUE (n1[2] == 4);
        }
    }
}

namespace {
    GTEST_TEST (Foundation_Traversal, Test5_ReduceTest_)
    {
        Debug::TraceContextBumper ctx{"{}::Test5_ReduceTest_"};
        {
            Containers::Sequence<int> n;
            n.Append (1);
            n.Append (2);
            n.Append (3);
            int sum = FunctionalApplicationContext<int> (n).Reduce<int> ([] (int l, int r) -> int { return l + r; }, 0);
            EXPECT_TRUE (sum == 6);
        }
    }
}

namespace {
    GTEST_TEST (Foundation_Traversal, Test6_FunctionApplicationContext_)
    {
        Debug::TraceContextBumper ctx{"{}::Test6_FunctionApplicationContext_"};
        using Containers::Sequence;

        {
            Containers::Sequence<int> s = {1, 2, 3};
            {
                shared_ptr<int>         countSoFar = shared_ptr<int> (new int (0));
                [[maybe_unused]] size_t answer     = FunctionalApplicationContext<int> (s)
                                                         .Filter<int> ([countSoFar] (int) -> bool {
                                                         ++(*countSoFar);
                                                         return (*countSoFar) & 1;
                                                         })
                                                         .Map<int> ([] (int s) { return s + 5; })
                                                         .Reduce<size_t> ([] ([[maybe_unused]] int s, size_t memo) { return memo + 1; });
                EXPECT_TRUE (answer == 2);
            }
            {
                int countSoFar = 0; // ONLY OK - cuz FunctionalApplicationContext <> and resulting iterators go
                // out of scope before this does
                size_t answer = FunctionalApplicationContext<int> (s)
                                    .Filter<int> ([&countSoFar] (int) -> bool {
                                        ++countSoFar;
                                        return countSoFar & 1;
                                    })
                                    .Map<int> ([] (int s) { return s + 5; })
                                    .Reduce<size_t> ([] ([[maybe_unused]] int s, size_t memo) { return memo + 1; });
                EXPECT_TRUE (answer == 2);
            }
            {
                int countSoFar = 0; // ONLY OK - cuz FunctionalApplicationContext <> and resulting iterators go
                // out of scope before this does
                Containers::Sequence<int> r = Containers::Sequence<int> (FunctionalApplicationContext<int> (s)
                                                                             .Filter<int> ([&countSoFar] (int) -> bool {
                                                                                 ++countSoFar;
                                                                                 return countSoFar & 1;
                                                                             })
                                                                             .Map<int> ([] (int s) { return s + 5; }));
                EXPECT_TRUE (r.length () == 2);
                EXPECT_TRUE (r[0] == 6 and r[1] == 8);
            }
            {
                optional<int> answer =
                    FunctionalApplicationContext<int> (s).Filter<int> ([] (int i) -> bool { return (i & 1); }).Find<int> ([] (int i) -> bool {
                        return i == 1;
                    });
                EXPECT_TRUE (*answer == 1);
            }
            {
                optional<int> answer =
                    FunctionalApplicationContext<int> (s).Filter<int> ([] (int i) -> bool { return (i & 1); }).Find<int> ([] (int i) -> bool {
                        return i == 8;
                    });
                EXPECT_TRUE (not answer.has_value ());
            }
        }

        {
            using Characters::String;
            Sequence<String> s = {"alpha", "beta", "gamma"};
            {
                int countSoFar = 0; // ONLY OK - cuz FunctionalApplicationContext <> and resulting iterators go
                // out of scope before this does
                size_t answer = FunctionalApplicationContext<String> (s)
                                    .Filter<String> ([&countSoFar] (String) -> bool {
                                        ++countSoFar;
                                        return countSoFar & 1;
                                    })
                                    .Map<String> ([] (String s) { return s + " hello"sv; })
                                    .Reduce<size_t> ([] ([[maybe_unused]] String s, size_t memo) { return memo + 1; });
                EXPECT_TRUE (answer == 2);
            }
            {
                int countSoFar = 0; // ONLY OK - cuz FunctionalApplicationContext <> and resulting iterators go
                // out of scope before this does
                Containers::Sequence<String> r = Containers::Sequence<String> (FunctionalApplicationContext<String> (s)
                                                                                   .Filter<String> ([&countSoFar] (String) -> bool {
                                                                                       ++countSoFar;
                                                                                       return countSoFar & 1;
                                                                                   })
                                                                                   .Map<String> ([] (String s) { return s + " hello"sv; }));
                EXPECT_TRUE (r.length () == 2);
                EXPECT_TRUE (r[0] == "alpha hello"sv and r[1] == "gamma hello"sv);
            }
        }
    }
}

namespace {
    GTEST_TEST (Foundation_Traversal, Test7_FunctionApplicationContextWithDiscreteRangeEtc_)
    {
        Debug::TraceContextBumper ctx{"{}::Test7_FunctionApplicationContextWithDiscreteRangeEtc_"};
        using Containers::Sequence;
        {
            const uint32_t kRefCheck_[] = {2, 3, 5, 7, 11, 13, 17, 19, 23, 29, 31, 37, 41, 43, 47, 53, 59, 61, 67, 71, 73, 79, 83, 89, 97};
            auto           isPrimeCheck = [] (uint32_t n) -> bool { return Math::IsPrime (n); };
            for (auto i : FunctionalApplicationContext<uint32_t> (DiscreteRange<uint32_t>{1, 100}.Elements ()).Filter<uint32_t> (isPrimeCheck)) {
                EXPECT_TRUE (Math::IsPrime (i));
            }
            Sequence<uint32_t> s = Sequence<uint32_t> (
                FunctionalApplicationContext<uint32_t> (DiscreteRange<uint32_t>{1, 100}.Elements ()).Filter<uint32_t> (isPrimeCheck));
            EXPECT_TRUE (s == Sequence<uint32_t> (begin (kRefCheck_), end (kRefCheck_)));
            EXPECT_TRUE (
                std::size (kRefCheck_) ==
                FunctionalApplicationContext<uint32_t> (DiscreteRange<uint32_t>{1, 100}.Elements ()).Filter<uint32_t> (isPrimeCheck).size ());
        }
    }
}

namespace {
    GTEST_TEST (Foundation_Traversal, Test8_DiscreteRangeTestFromDocs_)
    {
        Debug::TraceContextBumper ctx{"{}::Test8_DiscreteRangeTestFromDocs_"};
        // From Docs in DiscreteRange<> class
        vector<int> v = DiscreteRange<int>{1, 10}.Elements ().As<vector<int>> ();
        EXPECT_TRUE ((v == vector<int>{1, 2, 3, 4, 5, 6, 7, 8, 9, 10}));
        for (auto i : DiscreteRange<int>{1, 10}.Elements ()) {
            EXPECT_TRUE (1 <= i and i <= 10); // rough verification
        }
    }
}

namespace {
    GTEST_TEST (Foundation_Traversal, Test9_Generators_)
    {
        Debug::TraceContextBumper ctx{"{}::Test9_Generators_"};
        {
            constexpr int kMin      = 1;
            constexpr int kMax      = 10;
            auto          myContext = shared_ptr<int> (new int (kMin - 1));
            auto          getNext   = [myContext] () -> optional<int> {
                (*myContext)++;
                if (*myContext > 10) {
                    return optional<int>{};
                }
                return *myContext;
            };

            int sum = 0;
            for (auto i : CreateGenerator<int> (getNext)) {
                EXPECT_TRUE (1 <= i and i <= 10);
                sum += i;
            }
            EXPECT_TRUE (sum == (kMax - kMin + 1) * (kMax + kMin) / 2);
        }
    }
}

namespace {
    GTEST_TEST (Foundation_Traversal, Test10_MakeIterableFromIterator_)
    {
        static_assert (ranges::range<Iterable<int>>);
        Debug::TraceContextBumper ctx{"{}::Test10_MakeIterableFromIterator_"};
        {
            Containers::Sequence<int> a    = {1, 3, 5, 7, 9};
            Iterator<int>             iter = a.MakeIterator ();

            int sum = 0;
            for (auto i : MakeIterableFromIterator (iter)) {
                sum += i;
            }
            EXPECT_TRUE (sum == 25);
        }
    }
}

namespace {
    GTEST_TEST (Foundation_Traversal, Test11_GetDistanceSpanned_)
    {
        Debug::TraceContextBumper ctx{"{}::Test11_GetDistanceSpanned_"};
        using IntRange = Range<unsigned int>;
        IntRange foo{3, 9, eFullyClosed};
        EXPECT_TRUE (foo.GetDistanceSpanned () == 6);
    }
}

namespace {
    GTEST_TEST (Foundation_Traversal, Test12_RangeConstExpr_)
    {
        Debug::TraceContextBumper ctx{"{}::Test12_RangeConstExpr_"};
        using IntRange = Range<unsigned int>;
        constexpr IntRange     kFoo_{3, 9, eFullyClosed};
        constexpr unsigned int l = kFoo_.GetLowerBound ();
        constexpr unsigned int u = kFoo_.GetUpperBound ();
        EXPECT_TRUE (l == 3);
        EXPECT_TRUE (u == 9);
        constexpr unsigned int m = kFoo_.GetMidpoint ();
        EXPECT_TRUE (m == 6);
    }

    /*
     *  UnionBounds: the smallest range spanning both - each end closed where either range contains it (#1325)
     */
    GTEST_TEST (Foundation_Traversal, Range_UnionBounds_)
    {
        Debug::TraceContextBumper ctx{"{}::Range_UnionBounds_"};
        const Range<int>          u =
            Range<int>{1, 2, Openness::eClosed, Openness::eClosed}.UnionBounds (Range<int>{3, 4, Openness::eClosed, Openness::eClosed});
        EXPECT_TRUE (u.Contains (1) and u.Contains (4));
        EXPECT_EQ (u, (Range<int>{1, 4, Openness::eClosed, Openness::eClosed}));
        // an end only one range contains is closed; an end neither contains stays open
        const Range<double> a{1, 2, Openness::eOpen, Openness::eClosed};
        const Range<double> b{1, 3, Openness::eClosed, Openness::eOpen};
        EXPECT_EQ (a.UnionBounds (b), (Range<double>{1, 3, Openness::eClosed, Openness::eOpen}));
    }

    /*
     *  RangeOpenness: both ends' openness in one value - the Range the two Openness values it names make
     */
    GTEST_TEST (Foundation_Traversal, Range_RangeOpenness_)
    {
        Debug::TraceContextBumper ctx{"{}::Range_RangeOpenness_"};
        auto                      containsEnds = [] (const Range<int>& r) { return pair{r.Contains (1), r.Contains (4)}; };
        EXPECT_EQ (containsEnds (Range<int>{1, 4, RangeOpenness::eFullyClosed}), (pair{true, true}));
        EXPECT_EQ (containsEnds (Range<int>{1, 4, RangeOpenness::eClosedOpen}), (pair{true, false}));
        EXPECT_EQ (containsEnds (Range<int>{1, 4, RangeOpenness::eOpenClosed}), (pair{false, true}));
        EXPECT_EQ (containsEnds (Range<int>{1, 4, RangeOpenness::eFullyOpen}), (pair{false, false}));
        for (RangeOpenness o : {eFullyClosed, eClosedOpen, eOpenClosed, eFullyOpen}) {
            EXPECT_TRUE ((Range<int>{1, 4, o}.GetOpenness () == o));
            EXPECT_TRUE ((Range<double>{optional<double>{}, 4.0, o}.GetOpenness () == o));
        }
        EXPECT_EQ ((Range<double>{1, 4, RangeOpenness::eOpenClosed}), (Range<double>{1, 4, Openness::eOpen, Openness::eClosed}));
        EXPECT_EQ ((Range<double>::Ball (5, 2, RangeOpenness::eClosedOpen)), (Range<double>{3, 7, Openness::eClosed, Openness::eOpen}));
        EXPECT_EQ ((Range<int>::Ball (5, 2, RangeOpenness::eFullyOpen)), (Range<int>{3, 7, Openness::eOpen, Openness::eOpen}));
        EXPECT_EQ (Range<int>::Ball (5, 2, eFullyClosed), (Range<int>{3, 7, eFullyClosed}));
        Range ctad{1.0, 2.0, RangeOpenness::eFullyClosed};
        static_assert (same_as<decltype (ctad), Range<double>>);
        EXPECT_TRUE (ctad.Contains (2.0));
        constexpr Range<int> kFullyOpen_{1, 4, RangeOpenness::eFullyOpen};
        static_assert (not kFullyOpen_.Contains (1) and kFullyOpen_.Contains (2) and not kFullyOpen_.Contains (4));
        // its names: interval notation
        EXPECT_EQ (Characters::ToString (eClosedOpen), "[)"_k);
        EXPECT_EQ (Characters::ToString (eFullyClosed), "[]"_k);
        static_assert (RangeSupport::ExplicitOpenness<eOpenClosed>::kLowerBound == eOpen and
                       RangeSupport::ExplicitOpenness<eOpenClosed>::kUpperBound == eClosed);
    }

    /*
     *  Where a Range's openness is kept, or said: the default rule, DisjointRange's bounds and closure, ContainedRange
     */
    GTEST_TEST (Foundation_Traversal, Range_OpennessKept_)
    {
        Debug::TraceContextBumper ctx{"{}::Range_OpennessKept_"};
        // the default: closed for integers and enums, half-open for the rest - as DefaultTraits gives it - unless T says otherwise
        static_assert (RangeSupport::DefaultOpenness<int>::kUpperBound == eClosed);
        static_assert (RangeSupport::DefaultOpenness<double>::kUpperBound == eOpen);
        static_assert (RangeSupport::DefaultOpenness<chrono::seconds>::kUpperBound == eOpen and
                       RangeSupport::DefaultTraits<chrono::seconds>::kUpperBoundOpenness == eOpen);
        static_assert (RangeSupport::DefaultTraits<Time::DateTime>::kUpperBoundOpenness == eClosed);
        // GetBounds keeps the first subrange's lower end and the last's upper; Closure is closed
        DisjointRange<double> dr{Range<double>{1, 2, eOpenClosed}, Range<double>{3, 4, eClosedOpen}};
        EXPECT_EQ (dr.GetBounds (), (Range<double>{1, 4, eFullyOpen}));
        EXPECT_EQ (dr.Closure (), (Range<double>{1, 4, eFullyClosed}));
        EXPECT_EQ ((DisjointRange<double>{Range<double>{1, 2, eClosedOpen}}.Closure ()), (Range<double>{1, 2, eFullyClosed}));
        // FullRange: every value, with the openness given
        EXPECT_TRUE ((Range<double>::FullRange (eFullyClosed).GetOpenness () == eFullyClosed));
        EXPECT_TRUE ((Range<double>::FullRange (eClosedOpen).GetOpenness () == eClosedOpen));
        // ContainedRange: a point only where both ends are closed
        EXPECT_TRUE ((Range<int>::ContainedRange (3, 3, eFullyClosed).Contains (3)));
        EXPECT_TRUE ((Range<double>::ContainedRange (3, 3, eClosedOpen).empty ()));
        EXPECT_TRUE ((Range<double>::ContainedRange (4, 3, eClosedOpen).empty ()));
    }

    /*
     *  A DisjointRange keeps each subrange's openness, joining only ranges that overlap or touch: that share a value, or leave
     *  none between them
     */
    GTEST_TEST (Foundation_Traversal, DisjointRange_KeepsOpenness_)
    {
        Debug::TraceContextBumper ctx{"{}::DisjointRange_KeepsOpenness_"};
        using DR = DisjointRange<double>;
        using R  = Range<double>;
        {
            DR dr{R{1, 2, eClosedOpen}, R{3, 4, eOpenClosed}}; // apart: each kept as given
            EXPECT_EQ (dr.SubRanges (), (Containers::Sequence<R>{R{1, 2, eClosedOpen}, R{3, 4, eOpenClosed}}));
            EXPECT_TRUE (dr.Contains (1) and dr.Contains (4));
            EXPECT_FALSE (dr.Contains (2) or dr.Contains (3));
            EXPECT_EQ (dr.GetBounds (), (R{1, 4, eFullyClosed}));
        }
        // 2 in neither: they stay apart; 2 in one: they join
        EXPECT_EQ ((DR{R{1, 2, eClosedOpen}, R{2, 3, eOpenClosed}}.SubRanges ()),
                   (Containers::Sequence<R>{R{1, 2, eClosedOpen}, R{2, 3, eOpenClosed}}));
        EXPECT_FALSE ((DR{R{1, 2, eClosedOpen}, R{2, 3, eOpenClosed}}.Contains (2)));
        EXPECT_EQ ((DR{R{1, 2, eClosedOpen}, R{2, 3, eFullyClosed}}.SubRanges ()), (Containers::Sequence<R>{R{1, 3, eFullyClosed}}));
        // each end of a joined range is that of the range reaching further, closed where both reach as far and one is closed
        EXPECT_EQ ((DR{R{1, 2, eFullyOpen}, R{1, 3, eFullyOpen}}.SubRanges ()), (Containers::Sequence<R>{R{1, 3, eFullyOpen}}));
        EXPECT_EQ ((DR{R{1, 2, eClosedOpen}, R{1, 3, eFullyOpen}}.SubRanges ()), (Containers::Sequence<R>{R{1, 3, eClosedOpen}}));
        EXPECT_EQ ((DR{R{1, 3, eFullyOpen}, R{2, 3, eOpenClosed}}.SubRanges ()), (Containers::Sequence<R>{R{1, 3, eOpenClosed}}));
        // a range across several joins them all, given in any order
        EXPECT_EQ ((DR{R{5, 6, eFullyClosed}, R{1, 2, eClosedOpen}, R{2, 3, eOpenClosed}, R{0, 10, eClosedOpen}}.SubRanges ()),
                   (Containers::Sequence<R>{R{0, 10, eClosedOpen}}));
        EXPECT_EQ ((DR{R{0, 1, eFullyOpen}, R{5, 6, eFullyClosed}, R{1, 5, eFullyOpen}}.SubRanges ()),
                   (Containers::Sequence<R>{R{0, 1, eFullyOpen}, R{1, 6, eOpenClosed}}));
        // closed integer ranges with no integer between them join
        EXPECT_EQ ((DisjointRange<int>{Range<int>{1, 2, eFullyClosed}, Range<int>{3, 4, eFullyClosed}}.SubRanges ()),
                   (Containers::Sequence<Range<int>>{Range<int>{1, 4, eFullyClosed}}));
    }
}

namespace {
    GTEST_TEST (Foundation_Traversal, Test13_DisjointRange_)
    {
        Debug::TraceContextBumper ctx{"{}::Test13_DisjointRange_"};
        {
            DisjointRange<float> dr{};
            EXPECT_TRUE (dr.empty ());
            EXPECT_TRUE (dr.GetBounds ().empty ());
            EXPECT_TRUE (dr.SubRanges ().empty ());
            EXPECT_TRUE (not dr.Contains (3));
        }
        {
            DisjointRange<float> dr{Range<float> (2.1f, 5.0f, eClosedOpen)};
            EXPECT_TRUE (not dr.empty ());
            EXPECT_TRUE ((dr.GetBounds () == Range<float>{2.1f, 5.0f, eClosedOpen}));
            EXPECT_TRUE (dr.SubRanges ().size () == 1);
            EXPECT_TRUE (dr.Contains (3));
            EXPECT_TRUE (not dr.Contains (2));
        }
        {
            using RT  = DiscreteRange<int>;
            using DRT = DisjointRange<int, RT>;
            DRT dr{};
            EXPECT_TRUE (dr.empty ());
            EXPECT_TRUE (dr.GetBounds ().empty ());
            EXPECT_TRUE (dr.SubRanges ().empty ());
            EXPECT_TRUE (not dr.Contains (3));
        }
        {
            using RT  = DiscreteRange<int>;
            using DRT = DisjointRange<int, RT>;
            DRT dr{RT (2, 5)};
            EXPECT_TRUE (not dr.empty ());
            EXPECT_TRUE (dr.GetBounds () == RT (2, 5));
            EXPECT_TRUE (dr.SubRanges ().size () == 1);
            EXPECT_TRUE (dr.Contains (3));
            EXPECT_TRUE (not dr.Contains (1));
        }
        {
            using RT  = DiscreteRange<int>;
            using DRT = DisjointDiscreteRange<RT::value_type, RT>;
            DRT dr{RT{1, 2}, RT{4, 5}};
            EXPECT_TRUE ((dr.GetBounds () == RT{1, 5}));
            EXPECT_TRUE (dr.SubRanges ().size () == 2);
            EXPECT_TRUE (dr.Contains (2));
            EXPECT_TRUE (not dr.Contains (3));
            EXPECT_TRUE (dr.Contains (4));
        }
        {
            using RT  = DiscreteRange<int>;
            using DRT = DisjointDiscreteRange<RT::value_type, RT>;
            DRT dr{RT{4, 5}, RT{1, 2}};
            EXPECT_TRUE ((dr.GetBounds () == RT{1, 5}));
            EXPECT_TRUE (dr.SubRanges ().size () == 2);
            EXPECT_TRUE (dr.Contains (2));
            EXPECT_TRUE (not dr.Contains (3));
            EXPECT_TRUE (dr.Contains (4));
        }
        {
            using RT  = DiscreteRange<int>;
            using DRT = DisjointDiscreteRange<RT::value_type, RT>;
            DRT dr{};
            EXPECT_TRUE (dr.empty ());
            dr.Add (4);
            EXPECT_TRUE (dr.GetBounds () == RT (4, 4));
            EXPECT_TRUE (dr.SubRanges ().size () == 1);
            EXPECT_TRUE (not dr.Contains (3));
            EXPECT_TRUE (dr.Contains (4));
            for (int i = 5; i <= 100; ++i) {
                dr.Add (4);
                dr.Add (i);
            }
            EXPECT_TRUE (dr.GetBounds () == RT (4, 100));
            EXPECT_TRUE (dr.SubRanges ().size () == 1);
            for (int i = 501; i < 600; ++i) {
                dr.Add (4);
                dr.Add (i);
            }
            dr.Add (3);
            EXPECT_TRUE (dr.SubRanges ().size () == 2);
            EXPECT_TRUE (dr.GetBounds () == RT (3, 600 - 1));
            EXPECT_TRUE (dr.Contains (3));
            EXPECT_TRUE (not dr.Contains (300));
            EXPECT_TRUE (dr.Contains (599));
            EXPECT_TRUE (not dr.Contains (600));
        }
        {
            using RT  = DiscreteRange<int>;
            using DRT = DisjointDiscreteRange<RT::value_type, RT>;
            DRT dr{RT{1, 1}, RT{3, 3}, RT{5, 5}};
            EXPECT_TRUE (not dr.empty ());
            EXPECT_TRUE (dr.GetBounds () == RT (1, 5));
            EXPECT_TRUE (dr.SubRanges ().size () == 3);
            EXPECT_TRUE (not dr.Contains (4));
            EXPECT_TRUE (dr.Contains (3));
        }
        {
            using RT  = DiscreteRange<int>;
            using DRT = DisjointDiscreteRange<RT::value_type, RT>;
            DRT dr{RT{1, 5}, RT{3, 7}, RT{5, 9}};
            EXPECT_TRUE (not dr.empty ());
            EXPECT_TRUE (dr.GetBounds () == RT (1, 9));
            EXPECT_TRUE (dr.SubRanges ().size () == 1);
            EXPECT_TRUE (dr.Contains (3));
        }
        {
            using RT  = Range<float>;
            using DRT = DisjointRange<RT::value_type, RT>;
            DRT dr{RT{1, 5, eClosedOpen}, RT{3, 7, eClosedOpen}, RT{5, 9, eClosedOpen}};
            EXPECT_TRUE (not dr.empty ());
            EXPECT_TRUE ((dr.GetBounds () == RT{1, 9, eClosedOpen}));
            EXPECT_TRUE (dr.SubRanges ().size () == 1);
            EXPECT_TRUE (dr.Contains (3));
        }
        {
            using namespace RangeSupport;
            using RT  = Range<float, ExplicitTraits<float, ExplicitOpenness<RangeOpenness::eFullyClosed>>>;
            using DRT = DisjointRange<RT::value_type, RT>;
            DRT dr{RT{1, 5, eFullyClosed}, RT{2, 2, eFullyClosed}};
            EXPECT_TRUE (not dr.empty ());
            EXPECT_TRUE ((dr.GetBounds () == RT{1, 5, eFullyClosed}));
            EXPECT_TRUE (dr.SubRanges ().size () == 1);
            EXPECT_TRUE (dr.Contains (3));
        }
        {
            using RT  = DiscreteRange<int>;
            using DRT = DisjointDiscreteRange<RT::value_type, RT>;
            DRT dr{RT{1, 4}, RT{5, 9}};
            EXPECT_TRUE (not dr.empty ());
            EXPECT_TRUE (dr.GetBounds () == RT (1, 9));
            EXPECT_TRUE (dr.SubRanges ().size () == 1);
            EXPECT_TRUE (dr.Contains (3));
            dr.Add (10);
            EXPECT_TRUE (dr.GetBounds () == RT (1, 10));
            EXPECT_TRUE (dr.SubRanges ().size () == 1);
        }
        {
            using RT  = DiscreteRange<int>;
            using DRT = DisjointDiscreteRange<RT::value_type, RT>;
            DRT dr{RT{1, 1}, RT{3, 3}, RT{5, 5}};
            EXPECT_TRUE (not dr.empty ());
            EXPECT_TRUE (dr.GetBounds () == RT (1, 5));
            EXPECT_TRUE (dr.SubRanges ().size () == 3);
            EXPECT_TRUE (dr.Contains (3));
            EXPECT_TRUE (dr.GetNext (1) == 3);
            EXPECT_TRUE (dr.GetNext (2) == 3);
            EXPECT_TRUE (dr.GetNext (3) == 5);
            EXPECT_TRUE (dr.GetNext (4) == 5);
            EXPECT_TRUE (not dr.GetNext (5).has_value ());
            EXPECT_TRUE (not dr.GetPrevious (1).has_value ());
            EXPECT_TRUE (dr.GetPrevious (2) == 1);
            EXPECT_TRUE (dr.GetPrevious (3) == 1);
            EXPECT_TRUE (dr.GetPrevious (4) == 3);
            EXPECT_TRUE (dr.GetPrevious (5) == 3);
            EXPECT_TRUE (dr.GetPrevious (6) == 5);
            EXPECT_TRUE (dr.GetPrevious (7) == 5);
        }
        {
            using RT  = DiscreteRange<int>;
            using DRT = DisjointDiscreteRange<RT::value_type, RT>;
            DRT dr{RT{1, 2}, RT{4, 5}, RT{7, 8}};
            EXPECT_TRUE (not dr.empty ());
            EXPECT_TRUE (dr.GetBounds () == RT (1, 8));
            EXPECT_TRUE (dr.SubRanges ().size () == 3);
            EXPECT_TRUE (not dr.Contains (3));
            EXPECT_TRUE (dr.GetNext (1) == 2);
            EXPECT_TRUE (dr.GetNext (2) == 4);
            EXPECT_TRUE (dr.GetNext (3) == 4);
            EXPECT_TRUE (dr.GetNext (4) == 5);
            EXPECT_TRUE (dr.GetNext (5) == 7);
            EXPECT_TRUE (dr.GetNext (6) == 7);
            EXPECT_TRUE (dr.GetNext (7) == 8);
            EXPECT_TRUE (not dr.GetNext (8).has_value ());
            EXPECT_TRUE (not dr.GetNext (99).has_value ());
            EXPECT_TRUE (not dr.GetPrevious (1).has_value ());
            EXPECT_TRUE (dr.GetPrevious (2) == 1);
            EXPECT_TRUE (dr.GetPrevious (3) == 2);
            EXPECT_TRUE (dr.GetPrevious (4) == 2);
            EXPECT_TRUE (dr.GetPrevious (5) == 4);
            EXPECT_TRUE (dr.GetPrevious (6) == 5);
            EXPECT_TRUE (dr.GetPrevious (7) == 5);
            EXPECT_TRUE (dr.GetPrevious (8) == 7);
            EXPECT_TRUE (dr.GetPrevious (9) == 8);
            {
                // test iterate over ranges
                int timeThru = 0;
                for (const RT& rng : dr.SubRanges ()) {
                    switch (timeThru++) {
                        case 0:
                            EXPECT_TRUE ((rng == RT{1, 2}));
                            break;
                        case 1:
                            EXPECT_TRUE ((rng == RT{4, 5}));
                            break;
                        case 2:
                            EXPECT_TRUE ((rng == RT{7, 8}));
                            break;
                        default:
                            EXPECT_TRUE (false);
                    }
                }
            }
            {
                // test iterate over elements
                EXPECT_TRUE (Containers::Sequence<int> (dr.Elements ()) == Containers::Sequence<int> ({1, 2, 4, 5, 7, 8}));
            }
            {
                // Test intersection
                EXPECT_TRUE (Containers::Sequence<int> (dr.Intersection (RT{2, 4}).Elements ()) == Containers::Sequence<int> ({2, 4}));
            }
        }
        {
            using DRT = DisjointDiscreteRange<int>;
            DRT                       dr;
            static const unsigned int kMax_ = Debug::IsRunningUnderValgrind () ? 1000u : 10000u;
            for (int i = 0; i < (int)kMax_; ++i) {
                dr.Add (i);
            }
            EXPECT_TRUE (dr.SubRanges ().size () == 1);
            EXPECT_TRUE (dr.Elements ().size () == kMax_);
        }
        {
            using DRT = DisjointDiscreteRange<int>;
            DRT dr;
            dr.Add (872);
            EXPECT_TRUE (Containers::Sequence<int> (dr.Elements ()) == Containers::Sequence<int> ({872}));
            dr.Add (231);
            EXPECT_TRUE (Containers::Sequence<int> (dr.Elements ()) == Containers::Sequence<int> ({231, 872}));
            dr.Add (329);
            EXPECT_TRUE (Containers::Sequence<int> (dr.Elements ()) == Containers::Sequence<int> ({231, 329, 872}));
            dr.Add (665);
            EXPECT_TRUE (Containers::Sequence<int> (dr.Elements ()) == Containers::Sequence<int> ({231, 329, 665, 872}));
            dr.Add (581);
            EXPECT_TRUE (Containers::Sequence<int> (dr.Elements ()) == Containers::Sequence<int> ({231, 329, 581, 665, 872}));
        }
        {
            using Containers::Set;
            using Containers::SortedSet;
            using DRT      = DisjointDiscreteRange<int>;
            auto roundTrip = [] (const Set<int>& s) {
                DRT tmp{s};
                EXPECT_TRUE (tmp.Elements ().size () == s.size ());
                EXPECT_TRUE (Set<int>{tmp.Elements ()} == s);
            };
            roundTrip (Set<int>{3, 4});
            roundTrip (Set<int>{1, 2, 4, 5, 6, 7, 8, 9, 10, 11, 100});
            roundTrip (Set<int>{4, 5, 6, 7, 8, 9, 10, 11, 100, 102, 103, 104});
            roundTrip (Set<int>{(DiscreteRange<int>{1, 1000}).Elements ()});
        }
        {
            // Check semantics of Range<>::Intersects
            using RT               = Range<int>;
            constexpr auto eOpen   = Openness::eOpen;
            constexpr auto eClosed = Openness::eClosed;
            EXPECT_TRUE ((RT{1, 2, eFullyClosed}.Intersects (RT{1, 2, eFullyClosed})));
            EXPECT_TRUE ((not RT{1, 2, eOpen, eOpen}.Intersects (RT{2, 3, eOpen, eOpen})));
            EXPECT_TRUE ((not RT{1, 2, eOpen, eClosed}.Intersects (RT{2, 3, eOpen, eOpen})));
            EXPECT_TRUE ((RT{1, 2, eOpen, eClosed}.Intersects (RT{2, 3, eClosed, eOpen})));
            EXPECT_TRUE ((RT{1, 2, eOpen, eClosed} ^ RT{2, 3, eClosed, eOpen}));
            EXPECT_TRUE (((RT{1, 2, eOpen, eClosed} ^ RT{2, 3, eClosed, eOpen}) == RT{2, 2, eClosed, eClosed}));
        }
    }
}

namespace {
    GTEST_TEST (Foundation_Traversal, Range_ToString_)
    {
        Debug::TraceContextBumper ctx{"{}::Range_ToString_"};
        EXPECT_EQ ((Range<int>{3, 4, eFullyClosed}.ToString ([] (int n) { return "{}"_f(n); })), "[3 ... 4]");
        EXPECT_EQ ((Range<int>{3, 4, eFullyClosed}.ToString ()), "[3 ... 4]");
        {
            using namespace Time;
            EXPECT_EQ ((Range<DateTime>{DateTime{Date (Year{1903}, April, DayOfMonth{4}), nullopt, Timezone::kUTC},
                                        DateTime{Date (Year{1903}, April, DayOfMonth{5}), nullopt, Timezone::kUTC}, eFullyClosed}
                            .ToString ()),
                       "[4/4/03 UTC ... 4/5/03 UTC]"); // a DateTime always has a time zone, which its ToString () shows
        }
        if (auto ol = Common::FindNamedLocaleQuietly ("en", "us")) {
            Common::ScopedUseLocale tmpLocale{*ol};
            using namespace Time;
            EXPECT_EQ ((Range<DateTime>{DateTime{Date (Year{1903}, April, DayOfMonth{4}), nullopt, Timezone::kUTC},
                                        DateTime{Date (Year{1903}, April, DayOfMonth{5}), nullopt, Timezone::kUTC}, eFullyClosed}
                            .ToString ()),
                       "[4/4/1903 UTC ... 4/5/1903 UTC]");
        }
        else {
            SkipTestPart ("en_US locale not installed");
        }
        {
            EXPECT_EQ ((Range<int>{3, nullopt, eFullyClosed}.ToString ()), "[3 ... ]");
            EXPECT_EQ ((Range<int>{nullopt, 4, eFullyClosed}.ToString ()), "[ ... 4]");
        }
    }
}

namespace {
    GTEST_TEST (Foundation_Traversal, Test15_Partition_)
    {
        Debug::TraceContextBumper ctx{"{}::Test15_Partition_"};
        {
            using Containers::Sequence;
            using RangeSupport::ExplicitOpenness;
            using RangeSupport::ExplicitTraits;
            using RT = Range<double>;
            EXPECT_TRUE (not IsPartition (Sequence<RT>{RT{1, 2, eClosedOpen}, RT{3, 4, eClosedOpen}}));
            EXPECT_TRUE (IsPartition (Sequence<RT>{RT{1, 2, eClosedOpen}, RT{2, 4, eClosedOpen}}));
        }
        {
            using Containers::Sequence;
            using RangeSupport::ExplicitOpenness;
            using RangeSupport::ExplicitTraits;
            using RT = Range<int, ExplicitTraits<int, ExplicitOpenness<RangeOpenness::eClosedOpen>>>; // half open intervals best for partitions
            EXPECT_TRUE (not IsPartition (Sequence<RT>{RT{1, 2, eClosedOpen}, RT{3, 4, eClosedOpen}}));
            EXPECT_TRUE (IsPartition (Sequence<RT>{RT{1, 2, eClosedOpen}, RT{2, 4, eClosedOpen}}));
        }
    }
}

namespace {
    GTEST_TEST (Foundation_Traversal, Test16_LinqLikeFunctions_)
    {
        Debug::TraceContextBumper ctx{"{}::Test16_LinqLikeFunctions_"};
        {
            Iterable<int> c{1, 2, 3, 4, 5, 6};
            EXPECT_TRUE (c.Where ([] (int i) { return i % 2 == 0; }).SequentialEquals (Iterable<int>{2, 4, 6}));
            EXPECT_TRUE (c.Where ([] (int i) { return i % 2 == 1; }).SequentialEquals (Iterable<int>{1, 3, 5}));
            {
                Iterable<int> w = c.Where ([] (int i) { return i % 2 == 0; });
                EXPECT_TRUE (w.SequentialEquals ({2, 4, 6}));
                EXPECT_TRUE (w.SequentialEquals ({2, 4, 6}));
            }
        }
        {
            Iterable<int> c{1, 2, 2, 5, 9, 4, 5, 6};
            EXPECT_TRUE (c.Distinct ().SetEquals ({1, 2, 4, 5, 6, 9}));
            auto resultsEqualMod5 = c.Distinct ([] (int l, int r) { return l % 5 == r % 5; });
            DbgTrace ("x={}"_f, Characters::ToString (resultsEqualMod5));
            EXPECT_TRUE (resultsEqualMod5.size () == 4);
            for (auto i : resultsEqualMod5) {
                EXPECT_TRUE (i != 3);
            }
        }
        {
            Iterable<pair<int, char>> c{{1, 'a'}, {2, 'b'}, {3, 'c'}};
            EXPECT_TRUE (c.Map<Iterable<int>> ([] (pair<int, char> p) { return p.first; }).SequentialEquals (Iterable<int>{1, 2, 3}));
        }
        {
            Iterable<pair<int, char>> c{{1, 'a'}, {2, 'b'}, {3, 'c'}};
            EXPECT_TRUE (c.Map<Iterable<int>> ([] (pair<int, char> p) {
                              return (p.first & 1) ? optional<int>{p.first} : nullopt;
                          }).SequentialEquals (Iterable<int>{1, 3}));
        }
        {
            using Characters::String;
            Iterable<int> c{3, 4, 7};
            EXPECT_TRUE (c.Map<Iterable<String>> ([] (int i) { return "{}"_f(i); }).SequentialEquals (Iterable<String>{"3", "4", "7"}));
        }
        {
            using Characters::String;
            Iterable<int> c{3, 4, 7};
            EXPECT_EQ ((c.Map<vector<String>> ([] (int i) { return "{}"_f(i); })), (vector<String>{"3", "4", "7"}));
        }
        {
            Iterable<int> c = {1, 2, 3, 4, 5, 6};
            EXPECT_TRUE (c.Any ([] (int i) { return i % 2 == 0; }));
            EXPECT_TRUE (not c.Any ([] (int i) { return i > 7; }));
        }
        {
            Iterable<int> c{1, 2, 3, 4, 5, 6};
            EXPECT_TRUE (c.Skip (3).SequentialEquals ({4, 5, 6}));
        }
        {
            using Containers::Sequence;
            using Containers::Set;
            Sequence<int> a{1, 3, 5, 7, 9};
            a = Sequence<int>{a.Skip (2)}; // https://github.com/SophistSolutions/Stroika/issues/669 (STK-532) - crash
            EXPECT_EQ (a, (Sequence<int>{5, 7, 9}));
        }
        {
            Iterable<int> c{1, 2, 3, 4, 5, 6};
            EXPECT_TRUE (c.Take (3).SequentialEquals ({1, 2, 3}));
        }
        {
            Iterable<int> c{1, 2, 3, 4, 5, 6};
            EXPECT_TRUE (c.Slice (3, 5).SequentialEquals ({4, 5}));
            EXPECT_TRUE (c.Slice (3, 9999).SequentialEquals ({4, 5, 6}));
        }
        {
            Iterable<int> c{3, 5, 9, 38, 3, 5};
            EXPECT_TRUE (c.OrderBy ().SequentialEquals ({3, 3, 5, 5, 9, 38}));
            EXPECT_TRUE (c.OrderBy ().IsOrderedBy ());
            EXPECT_TRUE (c.OrderBy ([] (int lhs, int rhs) -> bool { return lhs < rhs; }).SequentialEquals ({3, 3, 5, 5, 9, 38}));
            EXPECT_TRUE (c.OrderBy ([] (int lhs, int rhs) -> bool { return lhs > rhs; }).SequentialEquals ({38, 9, 5, 5, 3, 3}));
        }
        {
            Iterable<int> c{1, 2, 3, 4, 5, 6};
            EXPECT_EQ (c.Min (), 1);
        }
        {
            Iterable<int> c{1, 2, 3, 4, 5, 6};
            EXPECT_EQ (c.Max (), 6);
        }
        {
            using Math::NearlyEquals;
            Iterable<int> c{1, 2, 9, 4, 5, 3};
            EXPECT_EQ (c.Median (), 3); // cuz truncated - real answer is 3.5
            EXPECT_TRUE (NearlyEquals (*c.Median<double> (), 3.5));
            EXPECT_TRUE (NearlyEquals (*c.Median<double> (), 4, 1));
            EXPECT_TRUE (not NearlyEquals (*c.Median<double> (), 4));
        }
        {
            Iterable<int> c{1, 2, 9, 4, 5, 3};
            EXPECT_EQ (c.MeanValue (), 4);
        }
        {
            // From Iterable::First/Iterable::Last docs
            Iterable<int> c{3, 5, 9, 38, 3, 5};
            EXPECT_EQ (*c.First (), 3);
            EXPECT_EQ (*c.First<int> ([] (int i) { return (i % 2 == 0) ? i : optional<int>{}; }), 38);
            EXPECT_EQ (*c.Last (), 5);
            EXPECT_EQ (*c.Last<int> ([] (int i) { return i % 2 == 0 ? i : optional<int>{}; }), 38);
        }
        {
            // From Iterable::All docs
            Iterable<int> c{3, 5, 9, 3, 5};
            EXPECT_TRUE (c.All ([] (int i) { return i % 2 == 1; }));
        }
        {
            Iterable<int> c{1, 2, 3, 4, 5, 6};
            EXPECT_EQ (c.NthValue (1), 2);
            EXPECT_EQ (c.NthValue (99), (int{}));
            EXPECT_EQ (c.Nth (-1), 6);
        }
        {
            Iterable<int> c{1, 2, 3, 4, 5, 6};
            EXPECT_EQ (c.First (), 1);
            EXPECT_EQ (c.First ([] (int i) { return i == 4; }), 4);
        }
    }
}

namespace {
    GTEST_TEST (Foundation_Traversal, Test17_DurationRange_)
    {
        Debug::TraceContextBumper ctx{"{}::Test17_DurationRange_"};
        using Time::Duration;
        using Traversal::Range;

        {
            Range<Duration> a{Duration{"PT0.5S"sv}, Duration{"PT2M"}, eFullyClosed};
            Range<Duration> b{Duration{"PT1S"}, Duration{"PT2M"}, eFullyClosed};
            EXPECT_EQ ((a ^ b), b);
        }
        {
            Range<Duration> a{Duration{"PT0.5S"}, Duration{"PT2M"}, eFullyClosed};
            EXPECT_EQ (a.Clamp (Duration{"PT0.5S"}), Duration{"PT0.5S"});
            EXPECT_EQ (a.Clamp (Duration{"PT0S"}), Duration{"PT0.5S"});
            EXPECT_EQ (a.Clamp (Duration{"PT5M"}), Duration{"PT2M"});
            EXPECT_EQ (a.Clamp (Duration{"PT10S"}), Duration{"PT10S"});
        }
        {
            // any chrono::duration: its Range spans the duration's min () to its max (), and steps by a tick
            using chrono::milliseconds;
            EXPECT_TRUE ((Range<milliseconds>::FullRange (eClosedOpen).GetLowerBound () == milliseconds::min ()));
            EXPECT_TRUE ((Range<milliseconds>::FullRange (eClosedOpen).GetUpperBound () == milliseconds::max ()));
            // half-open by default, whatever the rep (Range<Time::Duration> is closed): so Clamp gives the last value it holds -
            // a tick (a millisecond) short of its end
            Range<milliseconds> r{milliseconds{5}, milliseconds{20}, eClosedOpen};
            EXPECT_TRUE (r.Contains (milliseconds{10}));
            EXPECT_FALSE (r.Contains (milliseconds{20}));
            EXPECT_TRUE (r.Clamp (milliseconds{50}) == milliseconds{19});
            Range<milliseconds> closed{milliseconds{5}, milliseconds{20}, Openness::eClosed, Openness::eClosed};
            EXPECT_TRUE (closed.Clamp (milliseconds{50}) == milliseconds{20});
            Range<chrono::duration<double>> rD{chrono::duration<double>{1}, chrono::duration<double>{2}, eClosedOpen};
            EXPECT_FALSE (rD.Contains (chrono::duration<double>{2}));
            EXPECT_TRUE (rD.Contains (rD.Clamp (chrono::duration<double>{5})));
        }
        {
            // a floating point duration steps toward its lowest value - down, below zero too: a half-open range ending at a
            // negative duration clamps to just under its end
            Range<Duration> neg{Duration{-5.0}, Duration{-1.0}, Openness::eClosed, Openness::eOpen};
            Duration        clamped = neg.Clamp (Duration{0.0});
            EXPECT_TRUE (clamped < Duration{-1.0} and neg.Contains (clamped));
            Range<chrono::duration<double>> negD{chrono::duration<double>{-5.0}, chrono::duration<double>{-1.0}, Openness::eClosed, Openness::eOpen};
            chrono::duration<double> clampedD = negD.Clamp (chrono::duration<double>{0.0});
            EXPECT_TRUE (clampedD < chrono::duration<double>{-1.0} and negD.Contains (clampedD));
        }
        {
            // a std::chrono::time_point as its duration: half-open by default - so back-to-back windows share no moment - and
            // bounded by its own min () and max ()
            using Time::DurationSeconds;
            using Time::TimePointSeconds;
            EXPECT_TRUE ((Range<TimePointSeconds>::FullRange (eClosedOpen).GetLowerBound () == TimePointSeconds::min ()));
            EXPECT_TRUE ((Range<TimePointSeconds>::FullRange (eClosedOpen).GetUpperBound () == TimePointSeconds::max ()));
            const TimePointSeconds  t0{DurationSeconds{100.0}};
            Range<TimePointSeconds> first{t0, t0 + DurationSeconds{5.0}, eClosedOpen};
            Range<TimePointSeconds> second{t0 + DurationSeconds{5.0}, t0 + DurationSeconds{10.0}, eClosedOpen};
            EXPECT_FALSE (first.Contains (t0 + DurationSeconds{5.0}));
            EXPECT_TRUE (second.Contains (t0 + DurationSeconds{5.0}));
            EXPECT_TRUE (first.Contains (first.Clamp (t0 + DurationSeconds{60.0})));
        }
    }
}

namespace {
    GTEST_TEST (Foundation_Traversal, IterableConstructors_)
    {
        Debug::TraceContextBumper ctx{"{}::IterableConstructors_"};
        {
            vector<int>   a = {1, 3, 5};
            Iterable<int> aa1{vector<int>{1, 3, 5}};
            Iterable<int> aa2{a};
            Iterable<int> aa3{move (a)};
            Iterable<int> aa4{aa3};
            Iterable<int> aa5{Iterable<int>{}};
            Iterable<int> aa6{3, 4, 6};
        }
    }
}

namespace {
    GTEST_TEST (Foundation_Traversal, Test19_CreateGeneratorBug_)
    {
        Debug::TraceContextBumper ctx{"{}::Test19_CreateGeneratorBug_"};
        auto                      t1 = [] () {
            Containers::Bijection<int, int> seeIfReady;
            seeIfReady.Add (1, 1);
            seeIfReady.Add (2, 2);
            EXPECT_EQ (seeIfReady.size (), 2u);
            DbgTrace ("seeIfReady={}"_f, seeIfReady);
            EXPECT_EQ (seeIfReady.size (), 2u);

            const bool               kFails_ = true;
            Traversal::Iterable<int> fds     = kFails_ ? seeIfReady.Image () : Traversal::Iterable<int>{1, 2};

            EXPECT_EQ (fds.size (), 2u);
            EXPECT_EQ (seeIfReady.size (), 2u);
            DbgTrace ("fds={}"_f, fds); // note this is critical step in reproducing old bug - iterating over fds
            EXPECT_EQ (fds.size (), 2u);
            EXPECT_EQ (seeIfReady.size (), 2u);
        };
        t1 ();
        auto t11 = [] () {
            Containers::Bijection<int, int> seeIfReady;
            seeIfReady.Add (1, 1);
            seeIfReady.Add (2, 2);
            seeIfReady.Add (3, 3);
            EXPECT_EQ (seeIfReady.size (), 3u);
            DbgTrace ("seeIfReady={}"_f, Characters::ToString (seeIfReady));
            EXPECT_EQ (seeIfReady.size (), 3u);

            Traversal::Iterable<int> fds = seeIfReady.Image ();

            EXPECT_EQ (fds.size (), 3u);
            EXPECT_TRUE (seeIfReady.size () == 3);
            DbgTrace ("fds={}"_f, Characters::ToString (fds)); // note this is critical step in reproducing old bug - iterating over fds
            EXPECT_EQ (fds.size (), 3u);
            EXPECT_TRUE (seeIfReady.size () == 3);
            EXPECT_TRUE (fds.size () == 3);
            EXPECT_TRUE (seeIfReady.size () == 3);
            DbgTrace ("fds={}"_f, Characters::ToString (fds)); // note this is critical step in reproducing old bug - iterating over fds
            EXPECT_TRUE (fds.size () == 3);
            EXPECT_TRUE (seeIfReady.size () == 3);
        };
        t11 ();
        auto t2 = [] () {
            Containers::Bijection<int, int> seeIfReady;
            seeIfReady.Add (1, 1);
            seeIfReady.Add (2, 2);
            seeIfReady.Add (3, 3);
            EXPECT_TRUE (seeIfReady.size () == 3);
            DbgTrace ("seeIfReady={}"_f, seeIfReady);
            EXPECT_TRUE (seeIfReady.size () == 3);

            const bool               kFails_ = true;
            Traversal::Iterable<int> fds     = kFails_ ? seeIfReady.Image () : Traversal::Iterable<int>{1, 2, 3};

            EXPECT_EQ (fds.size (), 3u);
            EXPECT_EQ (seeIfReady.size (), 3u);
            DbgTrace ("fds={}"_f, fds); // not this is critical step in reproducing old bug - iterating over fds
            EXPECT_EQ (fds.size (), 3u);
            EXPECT_EQ (seeIfReady.size (), 3u);

            const bool               kFails2_ = true;
            Traversal::Iterable<int> o1       = kFails2_ ? fds.Map ([&] (const int& t) { return t; }) : fds;

            EXPECT_TRUE (seeIfReady.size () == 3);
            EXPECT_TRUE (o1.size () == 3);

            // this iteration seems to break the list o1 if kFails_
            [[maybe_unused]] size_t a = o1.size ();
            //DbgTrace (L"o1=%s", Characters::ToString (o1).c_str ());

            EXPECT_EQ (o1.size (), 3u);

            auto c1 = Containers::Collection<int>{o1};
            (void)Characters::ToString (o1);
            EXPECT_EQ (o1.size (), 3u);
            (void)Characters::ToString (c1);
            EXPECT_EQ (c1.size (), 3u);
        };
        t2 ();
    }
}

namespace {
    GTEST_TEST (Foundation_Traversal, Test_Join)
    {
        Debug::TraceContextBumper ctx{"Test_Join"};
        {
            using IO::Network::InternetAddress;
            Iterable<InternetAddress> c{IO::Network::V4::kLocalhost, IO::Network::V4::kAddrAny};
#if !qCompilerAndStdLib_arm_ubsan_callDirectFunInsteadOfThruLamdba_Buggy
            EXPECT_EQ (c.Join (), "localhost, INADDR_ANY");
            EXPECT_EQ (c.Join ("; "), "localhost; INADDR_ANY");
#else
            SkipTestPart ("Join not checked (qCompilerAndStdLib_arm_ubsan_callDirectFunInsteadOfThruLamdba_Buggy)");
#endif
        }
        {
            using namespace Characters;
            const Iterable<String> kT1_{"a", "b"};
            const Iterable<String> kT2_{"a", "b", "c"};
#if !qCompilerAndStdLib_arm_ubsan_callDirectFunInsteadOfThruLamdba_Buggy
            EXPECT_EQ (kT1_.Join (Characters::UnoverloadedToString<String>), "a, b");
            EXPECT_EQ (kT1_.Join (Iterable<String>::kDefaultToStringConverter<String>), kT1_.Join ());
            EXPECT_EQ (kT1_.Join (Common::Identity{}, [] (auto l, auto r, bool) { return l + r; }), "ab");
            EXPECT_EQ (kT1_.Join (), "a, b");
            EXPECT_EQ (kT1_.Join (" "), "a b");
            EXPECT_EQ (kT1_.Join (", ", " and "), "a and b");
            EXPECT_EQ (kT2_.Join (", ", " and "), "a, b and c");
#else
            SkipTestPart ("Join not checked (qCompilerAndStdLib_arm_ubsan_callDirectFunInsteadOfThruLamdba_Buggy)");
#endif
            EXPECT_EQ (kT2_.Join ([] (auto i) { return i.ToUpperCase (); }), "A, B, C");
            EXPECT_EQ (kT2_.Join<String> ([] (auto i) { return i.ToUpperCase (); }, "; "sv), "A; B; C");
            EXPECT_EQ (kT2_.Join<String> ([] (auto i) { return i.ToUpperCase (); }, "; "sv, " and "sv), "A; B and C");
        }
    }
}

namespace {
    GTEST_TEST (Foundation_Traversal, Test21_Repeat_)
    {
        Debug::TraceContextBumper ctx{"{}::Test21_Repeat_"};
        {
            Iterable<int> c{1};
            EXPECT_TRUE (c.Repeat (5).SequentialEquals ({1, 1, 1, 1, 1}));
        }
        {
            using IO::Network::InternetAddress;
            Iterable<InternetAddress> c{IO::Network::V4::kLocalhost, IO::Network::V4::kAddrAny};
            EXPECT_EQ (c.Repeat (0).size (), 0u);
            EXPECT_TRUE (c.Repeat (1).SequentialEquals (c));
            EXPECT_EQ (c.Repeat (10).size (), 20u);
        }
    }
}

namespace {
    GTEST_TEST (Foundation_Traversal, Test22_Top_)
    {
        Debug::TraceContextBumper ctx{"{}::Test22_Top_"};
        {
            Iterable<int> c{3, 5, 9, 38, 3, 5};
            // the no-'n' overloads return the SINGLE top element as optional<T> (changed in v3.0d24)
            EXPECT_EQ (c.Top (), 38);
            EXPECT_EQ (c.Top (std::greater<int>{}), 38); // same as the line above - greater<T> is the default
            EXPECT_EQ (c.Top (std::less<int>{}), 3);     // 'top' means first under the given order
            EXPECT_EQ (Iterable<int>{}.Top (), nullopt); // empty ==> nullopt, rather than an empty Iterable
            // the 'n' overloads are unchanged, and still return an Iterable<T>
            EXPECT_TRUE (c.Top (2).SequentialEquals ({38, 9}));
            EXPECT_TRUE (c.Top (2, std::greater<int>{}).SequentialEquals ({38, 9}));
            EXPECT_TRUE (c.Top (3, std::less<int>{}).SequentialEquals ({3, 3, 5}));
            // documented way to recover the old no-'n' behavior (everything, ordered)
            EXPECT_TRUE (c.Top (numeric_limits<size_t>::max ()).SequentialEquals (c.OrderBy (std::greater<int>{})));
            // n larger than the container is legal, and just yields everything
            EXPECT_TRUE (c.Top (100).SequentialEquals (c.Top (numeric_limits<size_t>::max ())));
        }
    }
}

namespace {
    GTEST_TEST (Foundation_Traversal, Test23_Iterable_Map_)
    {
        Debug::TraceContextBumper ctx{"{}::Test23_Iterable_Map_"};
        {
            using Traversal::Iterable;
            Iterable<int> t{1, 2, 3};
            vector<int>   r1 = t.Map<vector<int>> ([] (int i) { return i; });
            EXPECT_TRUE (t.SequentialEquals (r1));
            auto r2 = t.Map<Iterable<int>> ([] (int i) { return i; });
            EXPECT_TRUE (t.SequentialEquals (r2));
            auto r4 = t.Map ([] (int i) { return i; });
            EXPECT_TRUE (t.SequentialEquals (r4));
            auto r5 = t.Map ([] (int i) -> optional<int> { return i == 1 ? optional<int>{} : i; });
            EXPECT_TRUE (r5.SequentialEquals ({2, 3}));
        }
    }
}
namespace {
    /*
     *  Map () into a target with reserve () (e.g. a std::vector) walks its source once. A lazy source - Where () returning
     *  Iterable<T> - learns its size () only by walking its elements, running its predicate, so Map () does not ask it for
     *  one: the predicate runs once per element.
     */
    GTEST_TEST (Foundation_Traversal, Iterable_Map_WalksSourceOnce_)
    {
        Debug::TraceContextBumper ctx{"{}::Iterable_Map_WalksSourceOnce_"};

        unsigned int  predicateCalls = 0;
        Iterable<int> evens          = Iterable<int>{1, 2, 3, 4}.Where ([&] (int i) {
            ++predicateCalls;
            return i % 2 == 0;
        });
        vector<int>   r              = evens.Map<vector<int>> ([] (int i) { return i * 10; });
        EXPECT_EQ (r, (vector<int>{20, 40}));
        EXPECT_EQ (predicateCalls, 4u); // once per element
        // and a source with contiguous storage - the path that pre-sizes the target - maps the same
        using Containers::Concrete::Sequence_Array;
        EXPECT_EQ ((Sequence_Array<int>{1, 2, 3}.Map<vector<int>> ([] (int i) { return i * 10; })), (vector<int>{10, 20, 30}));
    }
}
namespace {
    /*
     *  Iterable<T>::SequentialEquals () takes a contiguous-storage fast path when BOTH operands can be
     *  seen as a span, so WHICH code runs depends on each operand's backend and on the comparer - all of
     *  it invisible at the call site. This checks every combination agrees with a naive elementwise
     *  comparison over the cases most likely to separate them: unequal lengths, empty containers, and a
     *  non-default comparer (which must never be shortcut to a memcmp).
     */
    GTEST_TEST (Foundation_Traversal, Test24_Iterable_SequentialEquals_ContiguousFastPath_)
    {
        Debug::TraceContextBumper ctx{"{}::Test24_Iterable_SequentialEquals_ContiguousFastPath_"};
        using Containers::Concrete::Sequence_Array;
        using Containers::Concrete::Sequence_LinkedList;
        const vector<vector<int>> kCases_{{}, {1}, {1, 2, 3}, {1, 2, 4}, {1, 2, 3, 4}, {9, 9, 9}};
        for (const auto& l : kCases_) {
            for (const auto& r : kCases_) {
                const bool               kExpected_ = l.size () == r.size () and std::equal (l.begin (), l.end (), r.begin ());
                Sequence_Array<int>      lArr{l}; // contiguous - offers a span
                Sequence_Array<int>      rArr{r};
                Sequence_LinkedList<int> lLL{l}; // NOT contiguous - forces the general path
                Sequence_LinkedList<int> rLL{r};
                EXPECT_EQ (kExpected_, lArr.SequentialEquals (rArr)); // fast path: span vs span
                EXPECT_EQ (kExpected_, lArr.SequentialEquals (rLL));  // mixed - general path
                EXPECT_EQ (kExpected_, lLL.SequentialEquals (rArr));  // mixed - general path
                EXPECT_EQ (kExpected_, lLL.SequentialEquals (rLL));   // general path both sides
                EXPECT_EQ (kExpected_, lArr.SequentialEquals (r));    // vector<int> RHS - fast path
                EXPECT_EQ (kExpected_, lLL.SequentialEquals (r));     // vector<int> RHS - general path
                // A non-default comparer must actually be CONSULTED rather than shortcut. One that
                // always says 'equal' reduces equality to same-length - if this ever returns kExpected_
                // for differing lengths' sake alone, the comparer was skipped.
                EXPECT_EQ (l.size () == r.size (), lArr.SequentialEquals (rArr, Common::DeclareEqualsComparer ([] (int, int) { return true; })));
                EXPECT_EQ (kExpected_, lArr.SequentialEquals (rArr, Common::DeclareEqualsComparer ([] (int a, int b) { return a == b; })));
            }
        }
    }
}
namespace {
    /*
     *  Iterable<T>::Contains () and Sequence<T>::IndexOf () take a contiguous-storage fast path when the
     *  backend can offer a span, so which code runs is invisible at the call site. Check both agree with
     *  a naive scan over the cases most likely to separate them: match at the FIRST position (where an
     *  off-by-one in the index arithmetic hides), at the LAST, absent entirely, an empty container, and
     *  duplicates (IndexOf must return the FIRST match, not any match).
     */
    GTEST_TEST (Foundation_Traversal, Test25_Contains_IndexOf_ContiguousFastPath_)
    {
        Debug::TraceContextBumper ctx{"{}::Test25_Contains_IndexOf_ContiguousFastPath_"};
        using Containers::Concrete::Sequence_Array;
        using Containers::Concrete::Sequence_LinkedList;
        const vector<vector<int>> kData_{{}, {5}, {1, 2, 3}, {7, 7, 7}, {4, 9, 4, 9}};
        for (const auto& d : kData_) {
            for (int probe : {0, 1, 2, 3, 4, 5, 7, 9}) {
                auto                     ref     = std::find (d.begin (), d.end (), probe);
                const bool               kFound_ = ref != d.end ();
                optional<size_t>         kIndex_ = kFound_ ? optional<size_t>{static_cast<size_t> (ref - d.begin ())} : optional<size_t>{};
                Sequence_Array<int>      arr{d}; // contiguous - takes the fast path
                Sequence_LinkedList<int> ll{d};  // NOT contiguous - forces the general path
                EXPECT_EQ (kFound_, arr.Contains (probe));
                EXPECT_EQ (kFound_, ll.Contains (probe));
                EXPECT_EQ (kIndex_, arr.IndexOf (probe));
                EXPECT_EQ (kIndex_, ll.IndexOf (probe));
                // A non-default comparer must be CONSULTED, not shortcut. One that always says 'equal'
                // makes any non-empty container contain anything, at index 0.
                auto kAlwaysEq_ = Common::DeclareEqualsComparer ([] (int, int) { return true; });
                EXPECT_EQ (not d.empty (), arr.Contains (probe, kAlwaysEq_));
                EXPECT_EQ (not d.empty (), ll.Contains (probe, kAlwaysEq_));
                EXPECT_EQ (d.empty () ? optional<size_t>{} : optional<size_t>{0}, arr.IndexOf (probe, kAlwaysEq_));
                EXPECT_EQ (d.empty () ? optional<size_t>{} : optional<size_t>{0}, ll.IndexOf (probe, kAlwaysEq_));
            }
        }
    }
}
namespace {
    /*
     *  Min ()/Max ()/Sum () take a contiguous-storage fast path that BYPASSES Reduce () rather than
     *  going through it, so the two paths are genuinely different code and must be checked to agree.
     *
     *  The String case is the one that matters most: operator+ is not commutative there, so it pins the
     *  FOLD ORDER. Reduce () folds accumulator-first (as std::accumulate and Join () do), so {A,B,C}
     *  sums to "ABC". Before v3.0d24 it folded op (element, accumulator) and this returned "CBA" - so
     *  this assertion is what stops that regressing, on either path.
     */
    GTEST_TEST (Foundation_Traversal, Test26_MinMaxSum_ContiguousFastPath_)
    {
        Debug::TraceContextBumper ctx{"{}::Test26_MinMaxSum_ContiguousFastPath_"};
        using Containers::Concrete::Sequence_Array;
        using Containers::Concrete::Sequence_LinkedList;
        for (const vector<int>& d : vector<vector<int>>{{}, {5}, {3, 1, 2}, {2, 2, 2}, {-4, 7, 0, 7}}) {
            Sequence_Array<int>      arr{d}; // contiguous - fast path
            Sequence_LinkedList<int> ll{d};  // not contiguous - general path
            EXPECT_EQ (ll.Min (), arr.Min ());
            EXPECT_EQ (ll.Max (), arr.Max ());
            EXPECT_EQ (ll.Sum (), arr.Sum ());
            if (not d.empty ()) { // and against the std answer, not just against each other
                EXPECT_EQ (*std::min_element (d.begin (), d.end ()), *arr.Min ());
                EXPECT_EQ (*std::max_element (d.begin (), d.end ()), *arr.Max ());
                EXPECT_EQ (std::accumulate (d.begin (), d.end (), 0), *arr.Sum ());
            }
            else {
                EXPECT_FALSE (arr.Min ().has_value ());
                EXPECT_FALSE (arr.Max ().has_value ());
                EXPECT_FALSE (arr.Sum ().has_value ());
            }
        }
        {
            // non-commutative operator+ : both paths must agree, reversed fold and all
            using Characters::String;
            const vector<String>        kStrs_{"A"_k, "B"_k, "C"_k};
            Sequence_Array<String>      arr{kStrs_};
            Sequence_LinkedList<String> ll{kStrs_};
            EXPECT_EQ (ll.Sum (), arr.Sum ()); // both paths agree ...
            EXPECT_EQ ("ABC"_k, *arr.Sum ());  // ... AND fold accumulator-first, not "CBA"
            EXPECT_EQ ("ABC"_k, *ll.Sum ());
            EXPECT_EQ ("ABC"_k, *Iterable<String>{kStrs_}.Reduce<String> ([] (String l, String r) { return l + r; }));
            EXPECT_EQ (ll.Min (), arr.Min ());
            EXPECT_EQ (ll.Max (), arr.Max ());
        }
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
