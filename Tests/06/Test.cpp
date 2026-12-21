/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
//  TEST    Foundation::Containers::DataStructures::HashTable
#include "Stroika/Foundation/StroikaPreComp.h"

#include <iostream>

#include "Stroika/Foundation/Characters/Format.h"
#include "Stroika/Foundation/Containers/DataStructures/HashTable.h"
#include "Stroika/Foundation/Debug/Assertions.h"
#include "Stroika/Foundation/Debug/Trace.h"
#include "Stroika/Foundation/Debug/Visualizations.h"
#include "Stroika/Foundation/Math/Common.h"

#include "Stroika/Frameworks/Test/ArchtypeClasses.h"
#include "Stroika/Frameworks/Test/TestHarness.h"

using namespace Stroika::Foundation;
using namespace Stroika::Foundation::Containers;
using namespace Stroika::Foundation::Characters::Literals;
using namespace Stroika::Foundation::Containers::DataStructures;

using namespace Stroika::Frameworks;

using Test::ArchtypeClasses::OnlyCopyableMoveableAndTotallyOrdered;

#if qStroika_HasComponent_googletest
namespace {
    // A HashTable's TRAITS are traits for its own KEY_TYPE and MAPPED_TYPE, with a layout HashTable implements
    static_assert (HashTableSupport::ITraits<HashTableSupport::DefaultTraits<int, double>, int, double>);
    static_assert (not HashTableSupport::ITraits<HashTableSupport::DefaultTraits<int, double>, int, void>);
    static_assert (not HashTableSupport::ITraits<HashTableSupport::DefaultTraits<int, void, hash<int>, equal_to<int>, HashTableSupport::LinearProbingTag>, int, void>);
}

namespace {
    GTEST_TEST (Foundation_Containers_DataStructures_HashTable, Test1)
    {
        DataStructures::HashTable<int> ht1;
        EXPECT_EQ (distance (ht1.begin (), ht1.end ()), 0);
        ht1.Add (1);
        EXPECT_EQ (ht1.size (), 1u);
        EXPECT_EQ (distance (ht1.begin (), ht1.end ()), 1);
        EXPECT_EQ (*ht1.begin (), 1);
        EXPECT_EQ (ht1.Lookup (2), nullopt);
        EXPECT_EQ (ht1.Lookup (1), 1);
        EXPECT_EQ (ht1.RemoveIf (2), false);
        EXPECT_EQ (ht1.size (), 1u);
        EXPECT_EQ (ht1.RemoveIf (1), true);
        EXPECT_EQ (ht1.size (), 0u);
    }

    GTEST_TEST (Foundation_Containers_DataStructures_HashTable, Test2)
    {
    }

    GTEST_TEST (Foundation_Containers_DataStructures_HashTable, BucketCountIsPrime)
    {
        // a prime bucket count spreads keys whose hashes share a factor (here 16) over every bucket
        DataStructures::HashTable<int> ht;
        size_t                         nonPrimeBucketCounts{};
        for (int i = 0; i < 1000; ++i) {
            ht.Add (16 * i);
            if (not Math::IsPrime (ht.bucket_count ())) {
                ++nonPrimeBucketCounts;
            }
        }
        EXPECT_EQ (nonPrimeBucketCounts, 0u) << "last bucket_count () = " << ht.bucket_count ();
        // ReHash (0) asks for as few buckets as the elements allow: still a prime count, and every element still found
        ht.ReHash (0);
        EXPECT_TRUE (Math::IsPrime (ht.bucket_count ()));
        EXPECT_EQ (ht.size (), 1000u);
        EXPECT_EQ (ht.Lookup (16 * 999), 16 * 999);
        // and so does asking for no buckets at construction
        DataStructures::HashTable<int> fromZero{size_t{0}};
        EXPECT_TRUE (Math::IsPrime (fromZero.bucket_count ()));
        fromZero.Add (1);
        EXPECT_EQ (fromZero.Lookup (1), 1);
    }
}

namespace {
    GTEST_TEST (Foundation_Containers_DataStructures_HashTable, ToString)
    {
        Debug::TraceContextBumper ctx{"ToString"};
        // DataStructures::LinkedList<int> t;
        //    t.push_back (1);
        //  DbgTrace ("t={}"_f, t); // test using ranges support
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
