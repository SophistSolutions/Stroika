/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
//  TEST    Foundation::Containers::KeyedCollection
//      \note Code-Status:  <a href="Code-Status.md#Beta">Beta</a>
#include "Stroika/Foundation/StroikaPreComp.h"

#include <atomic>
#include <iostream>
#include <typeindex>

#include "Stroika/Foundation/Containers/Concrete/KeyedCollection_Array.h"
#include "Stroika/Foundation/Containers/Concrete/KeyedCollection_HashTable.h"
#include "Stroika/Foundation/Containers/Concrete/KeyedCollection_LinkedList.h"
#include "Stroika/Foundation/Containers/Concrete/SortedKeyedCollection_SkipList.h"
#include "Stroika/Foundation/Containers/Concrete/SortedKeyedCollection_stdset.h"
#include "Stroika/Foundation/Containers/KeyedCollection.h"
#include "Stroika/Foundation/Debug/Assertions.h"
#include "Stroika/Foundation/Debug/Trace.h"
#include "Stroika/Foundation/Debug/Visualizations.h"

#include "Stroika/Frameworks/Test/ArchtypeClasses.h"
#include "Stroika/Frameworks/Test/TestHarness.h"

#include "../TestCommon/CommonTests_KeyedCollection.h"

using namespace Stroika::Foundation;
using namespace Stroika::Foundation::Containers;

using namespace Stroika::Frameworks;

using Test::ArchtypeClasses::AsIntsEqualsComparer;
using Test::ArchtypeClasses::AsIntsLessComparer;
using Test::ArchtypeClasses::OnlyCopyableMoveable;
using Test::ArchtypeClasses::OnlyCopyableMoveableAndTotallyOrdered;

using namespace CommonTests::KeyedCollectionTests::Test1_Basics_;

#if qStroika_HasComponent_googletest
namespace {
    namespace Test_KeyedCollectionTypeIndexUsesStdSet_ {
        struct Obj_ {
            type_index fTypeIndex;  // KEY
            int        otherData{}; //
        };
        using My_Extractor_ = decltype ([] (const Obj_& t) -> type_index { return t.fTypeIndex; });
        using My_Traits_    = Containers::KeyedCollectionSupport::DefaultTraits<Obj_, type_index, My_Extractor_>;
    }
    GTEST_TEST (Foundation_Containers_KeyedCollection, Test_KeyedCollectionTypeIndexUsesStdSet_)
    {
        using namespace Test_KeyedCollectionTypeIndexUsesStdSet_;
        {
            Concrete::SortedKeyedCollection_stdset<Obj_, type_index, My_Traits_> s1;
            KeyedCollection<Obj_, type_index, My_Traits_>                        s2;
            s2.Add (Obj_{typeid (int)});
            s2.Add (Obj_{typeid (long int)});
        }
        {
            // Or slightly more flexibility, but less efficiently (cuz extractor stored in std::function and invoked through that wrapper)
            KeyedCollection<Obj_, type_index> s2{My_Extractor_{}};
            s2.Add (Obj_{typeid (int)});
            s2.Add (Obj_{typeid (long int)});
        }
    }
}

namespace {
    GTEST_TEST (Foundation_Containers_KeyedCollection, FACTORY_DEFAULT)
    {
        Debug::TraceContextBumper ctx{"{}::FACTORY_DEFAULT"};
        CommonTests::KeyedCollectionTests::SimpleKeyedCollectionTest_TestBasics (
            [] () { return KeyedCollection<T1, int>{[] (T1 e) { return e.key; }}; }, [] (auto) {});
        CommonTests::KeyedCollectionTests::SimpleKeyedCollectionTest_TestBasics (
            [] () { return KeyedCollection<T1, int, T1_Traits>{T1_Key_Extractor{}}; }, [] (auto) {});
        CommonTests::KeyedCollectionTests::SimpleKeyedCollectionTest_TestBasics ([] () { return KeyedCollection<T1, int, T1_Traits>{}; },
                                                                                 [] (auto) {});
    }
}
namespace {
    GTEST_TEST (Foundation_Containers_KeyedCollection, KeyedCollection_Array)
    {
        Debug::TraceContextBumper ctx{"{}::KeyedCollection_Array"};
        CommonTests::KeyedCollectionTests::SimpleKeyedCollectionTest_TestBasics (
            [] () { return Concrete::KeyedCollection_Array<T1, int>{[] (T1 e) { return e.key; }}; }, [] (auto) {});
        CommonTests::KeyedCollectionTests::SimpleKeyedCollectionTest_TestBasics (
            [] () { return Concrete::KeyedCollection_Array<T1, int, T1_Traits>{}; }, [] (auto) {});
    }
}

namespace {
    // KeyedCollection_HashTable finds an element by key through its hash table's AlternateFindType, which must be its KEY_TYPE
    using KeyedCollection_HashTable_T1_int_Traits_ = Concrete::KeyedCollection_HashTable<T1, int>::DefaultTraits<>;
    static_assert (Concrete::KeyedCollection_HashTableSupport::ITraits<KeyedCollection_HashTable_T1_int_Traits_, T1, int>);
    static_assert (not Concrete::KeyedCollection_HashTableSupport::ITraits<KeyedCollection_HashTable_T1_int_Traits_, T1, long>);

    GTEST_TEST (Foundation_Containers_KeyedCollection, KeyedCollection_HashTable)
    {
        Debug::TraceContextBumper ctx{"{}::KeyedCollection_HashTable"};
        CommonTests::KeyedCollectionTests::SimpleKeyedCollectionTest_TestBasics (
            [] () { return Concrete::KeyedCollection_HashTable<T1, int>{[] (T1 e) { return e.key; }}; }, [] (auto) {});
        CommonTests::KeyedCollectionTests::SimpleKeyedCollectionTest_TestBasics (
            [] () { return Concrete::KeyedCollection_HashTable<T1, int, T1_Traits>{}; }, [] (auto) {});
    }
}

namespace {
    GTEST_TEST (Foundation_Containers_KeyedCollection, KeyedCollection_HashTable_Apply_EveryPolicyVisitsEachElementOnce_)
    {
        Debug::TraceContextBumper ctx{"{}::KeyedCollection_HashTable_Apply_EveryPolicyVisitsEachElementOnce_"};
        // The hash table's own Apply - a bucket at a time - under each policy. The function shares its total only through a
        // lock-free atomic, as the unsequenced policies require (Execution::SequencePolicy)
        struct A {
            int f;
        };
        Concrete::KeyedCollection_HashTable<A, int> c{[] (A e) { return e.f; }};
        for (int i = 1; i <= 10'000; ++i) {
            c.Add (A{.f = i});
        }
        for (Execution::SequencePolicy p : {Execution::SequencePolicy::eSequential, Execution::SequencePolicy::eParallel,
                                            Execution::SequencePolicy::eUnsequenced, Execution::SequencePolicy::eParallelUnsequenced}) {
            atomic<int> sum{0};
            c.Apply ([&sum] (A a) { sum += a.f; }, p);
            EXPECT_EQ (sum.load (), 50'005'000);
        }
    }
}

namespace {
    GTEST_TEST (Foundation_Containers_KeyedCollection, KeyedCollection_LinkedList)
    {
        Debug::TraceContextBumper ctx{"{}::KeyedCollection_LinkedList"};
        CommonTests::KeyedCollectionTests::SimpleKeyedCollectionTest_TestBasics (
            [] () { return Concrete::KeyedCollection_LinkedList<T1, int>{[] (T1 e) { return e.key; }}; }, [] (auto) {});
        CommonTests::KeyedCollectionTests::SimpleKeyedCollectionTest_TestBasics (
            [] () { return Concrete::KeyedCollection_LinkedList<T1, int, T1_Traits>{}; }, [] (auto) {});
    }
}

namespace {
    GTEST_TEST (Foundation_Containers_KeyedCollection, SortedKeyedCollection_stdset)
    {
        CommonTests::KeyedCollectionTests::SimpleKeyedCollectionTest_TestBasics (
            [] () { return Concrete::SortedKeyedCollection_stdset<T1, int>{[] (T1 e) { return e.key; }}; }, [] (auto) {});
        CommonTests::KeyedCollectionTests::SimpleKeyedCollectionTest_TestBasics (
            [] () { return Concrete::SortedKeyedCollection_stdset<T1, int, T1_Traits>{}; }, [] (auto) {});
    }
}

namespace {
    GTEST_TEST (Foundation_Containers_KeyedCollection, KeyedCollection_SkipList)
    {
        CommonTests::KeyedCollectionTests::SimpleKeyedCollectionTest_TestBasics (
            [] () { return Concrete::SortedKeyedCollection_SkipList<T1, int>{[] (T1 e) { return e.key; }}; }, [] (auto) {});
        CommonTests::KeyedCollectionTests::SimpleKeyedCollectionTest_TestBasics (
            [] () { return Concrete::SortedKeyedCollection_SkipList<T1, int, T1_Traits>{}; }, [] (auto) {});
        {
            Concrete::SortedKeyedCollection_SkipList<T1, int> x{[] (T1 e) { return e.key; }};
            x.ReBalance ();
        }
    }
}

namespace {
    GTEST_TEST (Foundation_Containers_KeyedCollection, thoughtISawBugWithThisCopyScenarioButSeemsFine)
    {
        struct A {
            int f;
        };
        KeyedCollection<A, int> obj{[] (A e) { return e.f; }};
        obj.Add (A{.f = 3});

        auto objCopy = obj;
        obj.Add (A{.f = 4});
        obj = objCopy;
    }
}

namespace {
    GTEST_TEST (Foundation_Containers_KeyedCollection, Constructors_WhereExtractorCannotBeDefaulted_)
    {
        Debug::TraceContextBumper ctx{"{}::Constructors_WhereExtractorCannotBeDefaulted_"};
        struct A {
            int f;
        };
        // The default extractor type, std::function, cannot be defaulted, so the constructor must be given an extractor
        using KC = KeyedCollection<A, int>;
        static_assert (not default_initializable<KC>);
        static_assert (not is_constructible_v<KC, initializer_list<A>>);
        KC c{[] (A e) { return e.f; }};
        c.AddAll (initializer_list<A>{A{1}, A{2}});
        EXPECT_EQ (c.size (), 2u);

        // where the TRAITS' extractor can be defaulted, an initializer_list suffices
        static_assert (is_constructible_v<KeyedCollection<T1, int, T1_Traits>, initializer_list<T1>>);
        KeyedCollection<T1, int, T1_Traits> c2{T1{1, 101}, T1{2, 102}};
        EXPECT_EQ (c2.size (), 2u);
        EXPECT_EQ (c2.Lookup (2)->value, 102);
    }
}

namespace {
    GTEST_TEST (Foundation_Containers_KeyedCollection, CLEANUP)
    {
        EXPECT_TRUE (OnlyCopyableMoveableAndTotallyOrdered::GetTotalLiveCount () == 0 and OnlyCopyableMoveable::GetTotalLiveCount () == 0); // simple portable leak check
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
