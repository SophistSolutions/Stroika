/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
//  TEST    Foundation::Containers::Mapping
//      \note Code-Status:  <a href="Code-Status.md#Beta">Beta</a>
#include "Stroika/Foundation/StroikaPreComp.h"

#include <algorithm>
#include <atomic>
#include <iostream>
#include <random>
#include <vector>

#include "Stroika/Foundation/Containers/Collection.h"

#include "Stroika/Foundation/Characters/Format.h"
#include "Stroika/Foundation/Characters/String.h"
#include "Stroika/Foundation/Containers/Concrete/Mapping_Array.h"
#include "Stroika/Foundation/Containers/Concrete/Mapping_HashTable.h"
#include "Stroika/Foundation/Containers/Concrete/Mapping_LinkedList.h"
#include "Stroika/Foundation/Containers/Concrete/SequencedMapping_HashTable.h"
#include "Stroika/Foundation/Containers/Concrete/SortedMapping_SkipList.h"
#include "Stroika/Foundation/Containers/Concrete/SortedMapping_stdmap.h"
#include "Stroika/Foundation/Containers/Mapping.h"
#include "Stroika/Foundation/Containers/Set.h"
#include "Stroika/Foundation/Debug/Assertions.h"
#include "Stroika/Foundation/Debug/Trace.h"
#include "Stroika/Foundation/Debug/Visualizations.h"

#include "Stroika/Frameworks/Test/ArchtypeClasses.h"
#include "Stroika/Frameworks/Test/TestHarness.h"

#include "../TestCommon/CommonTests_Mapping.h"

using namespace Stroika::Foundation;
using namespace Stroika::Foundation::Containers;

using namespace Stroika::Frameworks;

using Test::ArchtypeClasses::AsIntsEqualsComparer;
using Test::ArchtypeClasses::AsIntsLessComparer;
using Test::ArchtypeClasses::OnlyCopyableMoveable;
using Test::ArchtypeClasses::OnlyCopyableMoveableAndTotallyOrdered;

using Concrete::Mapping_Array;
using Concrete::Mapping_HashTable;
using Concrete::Mapping_LinkedList;
using Concrete::SequencedMapping_HashTable;
using Concrete::SortedMapping_SkipList;
using Concrete::SortedMapping_stdmap;

#if qStroika_HasComponent_googletest
namespace {
    template <typename CONCRETE_CONTAINER>
    void DoTestForConcreteContainer_ ()
    {
        using namespace CommonTests::MappingTests;
        if constexpr (constructible_from<CONCRETE_CONTAINER>) {
            SimpleMappingTest_All_ (DEFAULT_TESTING_SCHEMA<CONCRETE_CONTAINER>{});
            SimpleMappingTest_WithDefaultEqComparer_ (DEFAULT_TESTING_SCHEMA<CONCRETE_CONTAINER>{});
        }
    }
    template <typename CONCRETE_CONTAINER, typename FACTORY, typename VALUE_EQUALS_COMPARER_TYPE>
    void DoTestForConcreteContainer_ (FACTORY factory, VALUE_EQUALS_COMPARER_TYPE valueEqualsComparer)
    {
        using namespace CommonTests::MappingTests;
        auto testSchema = DEFAULT_TESTING_SCHEMA<CONCRETE_CONTAINER, FACTORY, VALUE_EQUALS_COMPARER_TYPE>{factory, valueEqualsComparer};
        SimpleMappingTest_All_ (testSchema);
    }
}

namespace {
    GTEST_TEST (Foundation_Containers_Mapping, Test2_SimpleBaseClassConversionTraitsConfusion_)
    {
        Debug::TraceContextBumper ctx{"{}::Test2_SimpleBaseClassConversionTraitsConfusion_"};
        SortedMapping<int, float> xxxyy  = Concrete::SortedMapping_stdmap<int, float>{};
        Mapping<int, float>       xxxyy1 = Concrete::SortedMapping_stdmap<int, float>{};
    }
}

namespace {
    namespace Test4_MappingCTOROverloads_ {
        namespace xPrivate_ {
            struct A;
            struct B;
            struct A {
                A ()         = default;
                A (const A&) = default;
                A (const B&)
                {
                }
            };
            struct B {
                B () = default;
                B (const A&)
                {
                }
                B (const B&) = default;
            };
            using Common::KeyValuePair;
            using KEY_TYPE                = int;
            using VALUE_TYPE              = B;
            using CONTAINER_OF_PAIR_KEY_T = Mapping<int, A>;
            using T                       = KeyValuePair<KEY_TYPE, VALUE_TYPE>;
        }
    }

    GTEST_TEST (Foundation_Containers_Mapping, Test4_MappingCTOROverloads_)
    {
        Debug::TraceContextBumper ctx{"{}::Test4_MappingCTOROverloads_"};
        using namespace Test4_MappingCTOROverloads_::xPrivate_;
        Mapping<int, A> from;
        static_assert (Traversal::IIterableOfTo<Mapping<int, A>, KeyValuePair<int, A>>);
        static_assert (Traversal::IIterableOfTo<Mapping<int, B>, KeyValuePair<int, B>>);
        Mapping<int, B> to1;
        for (auto i : from) {
            to1.Add (i);
        }
        Mapping<int, B> to2{from};
    }
}

namespace {
    GTEST_TEST (Foundation_Containers_Mapping, WithKeys_KeepsKeyComparer_)
    {
        Debug::TraceContextBumper ctx{"{}::WithKeys_KeepsKeyComparer_"};
        using Characters::String;
        // the result is a clone of this one's rep, so its keys compare as this one's do
        Mapping<String, int> m{String::EqualsComparer{Characters::eCaseInsensitive}, {{"Apple", 1}, {"kiwi", 2}}};
        for (Mapping<String, int> r : {m.WithKeys ({"Apple"}), m.WithKeys (Iterable<String>{"Apple"})}) {
            EXPECT_TRUE (r.ContainsKey ("APPLE"));
            EXPECT_FALSE (r.ContainsKey ("kiwi"));
        }
    }
    GTEST_TEST (Foundation_Containers_Mapping, WithKeys_ComparesKeysAsThisOneDoes_)
    {
        Debug::TraceContextBumper ctx{"{}::WithKeys_ComparesKeysAsThisOneDoes_"};
        using Characters::String;
        // a key matches as this one's key comparer says - here case-insensitively - and keeps its key as stored
        Mapping<String, int> m{String::EqualsComparer{Characters::eCaseInsensitive}, {{"Apple", 1}, {"kiwi", 2}}};
        for (Mapping<String, int> r : {m.WithKeys ({"APPLE"}), m.WithKeys (Iterable<String>{"APPLE"})}) {
            EXPECT_EQ (r.Keys ().As<vector<String>> (), vector<String>{"Apple"});
        }
        // not as the argument's own comparer says - here case-sensitively, though the argument compares case-insensitively
        Mapping<String, int> cs{{"Apple", 1}, {"apple", 2}};
        EXPECT_EQ (cs.WithKeys (Set<String>{String::EqualsComparer{Characters::eCaseInsensitive}, {"apple"}}),
                   (Mapping<String, int>{{"apple", 2}}));
    }
}

namespace {
    GTEST_TEST (Foundation_Containers_Mapping, FACTORY_DEFAULT)
    {
        Debug::TraceContextBumper ctx{"{}::FACTORY_DEFAULT"};
        DoTestForConcreteContainer_<Mapping<size_t, size_t>> ();
        DoTestForConcreteContainer_<Mapping<OnlyCopyableMoveableAndTotallyOrdered, OnlyCopyableMoveableAndTotallyOrdered>> ();
        DoTestForConcreteContainer_<Mapping<OnlyCopyableMoveable, OnlyCopyableMoveable>> (
            [] () { return Mapping<OnlyCopyableMoveable, OnlyCopyableMoveable>{AsIntsEqualsComparer<OnlyCopyableMoveable>{}}; },
            AsIntsEqualsComparer<OnlyCopyableMoveable>{});
    }
}

namespace {
    GTEST_TEST (Foundation_Containers_Mapping, Mapping_Array)
    {
        Debug::TraceContextBumper ctx{"{}::Mapping_Array"};
        DoTestForConcreteContainer_<Mapping_Array<size_t, size_t>> ();
        DoTestForConcreteContainer_<Mapping_Array<OnlyCopyableMoveableAndTotallyOrdered, OnlyCopyableMoveableAndTotallyOrdered>> ();
        DoTestForConcreteContainer_<Mapping_Array<OnlyCopyableMoveable, OnlyCopyableMoveable>> (
            [] () { return Mapping_Array<OnlyCopyableMoveable, OnlyCopyableMoveable>{AsIntsEqualsComparer<OnlyCopyableMoveable>{}}; },
            AsIntsEqualsComparer<OnlyCopyableMoveable>{});
    }
}

namespace {
    GTEST_TEST (Foundation_Containers_Mapping, Mapping_HashTable)
    {
        Debug::TraceContextBumper ctx{"{}::Mapping_HashTable"};
        {
            using namespace Characters;
            static_assert (Cryptography::Digest::IHashFunction<std::hash<size_t>, size_t>);
            Mapping_HashTable<size_t, size_t> fred{std::hash<size_t>{}, std::equal_to<size_t>{}};
            EXPECT_EQ (fred, (Mapping_HashTable<size_t, size_t>{}));
            DbgTrace ("fred.bucket_count={}"_f, fred.bucket_count ());
            DbgTrace ("fred.max_load_factor={}"_f, fred.max_load_factor ());
        }
        DoTestForConcreteContainer_<Mapping_HashTable<size_t, size_t>> ();
    }
}

namespace {
    GTEST_TEST (Foundation_Containers_Mapping, Mapping_HashTable_Apply_EveryPolicyVisitsEachElementOnce_)
    {
        Debug::TraceContextBumper ctx{"{}::Mapping_HashTable_Apply_EveryPolicyVisitsEachElementOnce_"};
        // Mapping_HashTable hands the policy on to its hash table's Apply. The function shares its total only through a
        // lock-free atomic, as the unsequenced policies require (Execution::SequencePolicy)
        Mapping_HashTable<int, int> m;
        for (int i = 1; i <= 10'000; ++i) {
            m.Add (i, i);
        }
        for (Execution::SequencePolicy p : {Execution::SequencePolicy::eSequential, Execution::SequencePolicy::eParallel,
                                            Execution::SequencePolicy::eUnsequenced, Execution::SequencePolicy::eParallelUnsequenced}) {
            atomic<int> sum{0};
            m.Apply ([&sum] (auto kvp) { sum += kvp.fValue; }, p);
            EXPECT_EQ (sum.load (), 50'005'000);
        }
    }
}

namespace {
    namespace InsertionOrdered_ {
        // for key types std::hash does not know
        template <typename T>
        struct AsIntsHasher {
            size_t operator() (const T& v) const
            {
                return hash<size_t>{}(static_cast<size_t> (v));
            }
        };
        // m's keys, in iteration order
        template <typename KEY_TYPE, typename MAPPED_VALUE_TYPE>
        vector<KEY_TYPE> Keys (const Mapping<KEY_TYPE, MAPPED_VALUE_TYPE>& m)
        {
            vector<KEY_TYPE> result;
            for (const auto& kvp : m) {
                result.push_back (kvp.fKey);
            }
            return result;
        }
    }

    GTEST_TEST (Foundation_Containers_Mapping, SequencedMapping_HashTable)
    {
        Debug::TraceContextBumper ctx{"{}::SequencedMapping_HashTable"};
        using InsertionOrdered_::AsIntsHasher;
        DoTestForConcreteContainer_<SequencedMapping_HashTable<size_t, size_t>> ();
        DoTestForConcreteContainer_<SequencedMapping_HashTable<OnlyCopyableMoveableAndTotallyOrdered, OnlyCopyableMoveableAndTotallyOrdered>> (
            [] () {
                return SequencedMapping_HashTable<OnlyCopyableMoveableAndTotallyOrdered, OnlyCopyableMoveableAndTotallyOrdered>{
                    AsIntsHasher<OnlyCopyableMoveableAndTotallyOrdered>{}, equal_to<OnlyCopyableMoveableAndTotallyOrdered>{}};
            },
            equal_to<OnlyCopyableMoveableAndTotallyOrdered>{});
        DoTestForConcreteContainer_<SequencedMapping_HashTable<OnlyCopyableMoveable, OnlyCopyableMoveable>> (
            [] () {
                return SequencedMapping_HashTable<OnlyCopyableMoveable, OnlyCopyableMoveable>{AsIntsHasher<OnlyCopyableMoveable>{},
                                                                                              AsIntsEqualsComparer<OnlyCopyableMoveable>{}};
            },
            AsIntsEqualsComparer<OnlyCopyableMoveable>{});
    }

    GTEST_TEST (Foundation_Containers_Mapping, SequencedMapping_HashTable_Order_)
    {
        Debug::TraceContextBumper ctx{"{}::SequencedMapping_HashTable_Order_"};
        using Characters::String;
        using InsertionOrdered_::Keys;
        using V = vector<String>;
        SequencedMapping_HashTable<String, int> m;
        m.Add ("zebra", 1);
        m.Add ("apple", 2);
        m.Add ("mango", 3);
        EXPECT_EQ (Keys (m), (V{"zebra", "apple", "mango"})); // the order added: not sorted, nor hashed (#1224)

        // adding a key already present replaces its value in place: it keeps its position
        EXPECT_FALSE (m.Add ("apple", 20));
        EXPECT_EQ (Keys (m), (V{"zebra", "apple", "mango"}));
        EXPECT_EQ (m["apple"], 20);
        EXPECT_FALSE (m.Add ("zebra", 10, AddReplaceMode::eAddIfMissing));
        EXPECT_EQ (Keys (m), (V{"zebra", "apple", "mango"}));
        EXPECT_EQ (m["zebra"], 1);

        // removing leaves the others in their order; added back, a key goes at the end
        m.Remove ("apple");
        EXPECT_EQ (Keys (m), (V{"zebra", "mango"}));
        m.Add ("apple", 2);
        EXPECT_EQ (Keys (m), (V{"zebra", "mango", "apple"}));
        m.Remove ("apple"); // the last, so no tombstone is left at the end
        m.Add ("kiwi", 4);
        EXPECT_EQ (Keys (m), (V{"zebra", "mango", "kiwi"}));

        // copy on write: each copy keeps the order it had, and changes on its own
        SequencedMapping_HashTable<String, int> m2 = m;
        m2.Remove ("zebra");
        m2.Add ("fig", 5);
        EXPECT_EQ (Keys (m), (V{"zebra", "mango", "kiwi"}));
        EXPECT_EQ (Keys (m2), (V{"mango", "kiwi", "fig"}));
        Mapping<String, int> asMapping = m2; // a Mapping shares the rep - and its order
        EXPECT_EQ (Keys (asMapping), (V{"mango", "kiwi", "fig"}));

        // CloneEmpty () keeps the backend: so RemoveAll () then adds, and Where (), keep order
        asMapping.RemoveAll ();
        asMapping.Add ("pear", 1);
        asMapping.Add ("banana", 2);
        asMapping.Add ("cherry", 3);
        EXPECT_EQ (Keys (asMapping), (V{"pear", "banana", "cherry"}));
        EXPECT_EQ (Keys (asMapping.Where ([] (const String& k) { return k != "banana"; })), (V{"pear", "cherry"}));
        EXPECT_EQ (Keys (m2), (V{"mango", "kiwi", "fig"}));

        // updating through an iterator moves nothing
        for (Iterator<KeyValuePair<String, int>> i = m.begin (); i != m.end (); ++i) {
            m.Update (i, i->fValue * 100, &i);
        }
        EXPECT_EQ (Keys (m), (V{"zebra", "mango", "kiwi"}));
        EXPECT_EQ (m["kiwi"], 400);

        // an initializer_list with a key twice: the second value replaces the first, in its place
        SequencedMapping_HashTable<String, int> m3{{"b", 1}, {"a", 2}, {"b", 3}};
        EXPECT_EQ (Keys (m3), (V{"b", "a"}));
        EXPECT_EQ (m3["b"], 3);

        // reserve () and shrink_to_fit () move nothing either
        m3.reserve (100);
        EXPECT_GE (m3.capacity (), 100u);
        m3.Add ("c", 4);
        m3.shrink_to_fit ();
        EXPECT_EQ (m3.capacity (), 3u);
        EXPECT_EQ (Keys (m3), (V{"b", "a", "c"}));

        // built directly as the data structure (no virtual call an add), then moved in
        SequencedMapping_HashTable<String, int>::INSERTION_ORDERED_HASHTABLE<> ht;
        ht.Add ("y", 1);
        ht.Add ("x", 2);
        SequencedMapping_HashTable<String, int> m4{move (ht)};
        EXPECT_EQ (Keys (m4), (V{"y", "x"}));
        EXPECT_EQ (m4["x"], 2);
        EXPECT_EQ (ht.size (), 0u); // moved from, it is empty - and usable
        ht.Add ("z", 3);
        EXPECT_EQ (ht.size (), 1u);
    }

    GTEST_TEST (Foundation_Containers_Mapping, SequencedMapping_HashTable_Large_)
    {
        Debug::TraceContextBumper ctx{"{}::SequencedMapping_HashTable_Large_"};
        using InsertionOrdered_::Keys;
        constexpr int                        kN = 5000;
        SequencedMapping_HashTable<int, int> m;
        vector<int>                          order;
        for (int i = 0; i < kN; ++i) {
            int key = (i * 7919) % kN; // 7919 is prime: every key in [0, kN) once, scrambled
            m.Add (key, -key);
            order.push_back (key);
        }
        EXPECT_EQ (Keys (m), order);

        // remove two keys in three while iterating: the iterator passes compaction (once tombstones outnumber elements)
        EXPECT_EQ (m.RemoveAll ([] (const KeyValuePair<int, int>& kvp) { return kvp.fKey % 3 != 0; }), static_cast<size_t> (kN - (kN + 2) / 3));
        erase_if (order, [] (int k) { return k % 3 != 0; });
        EXPECT_EQ (Keys (m), order);
        for (int k = 0; k < kN; ++k) {
            EXPECT_EQ (m.LookupValue (k, 1), k % 3 == 0 ? -k : 1);
        }

        // added back, the removed keys go at the end, in the order added
        for (int k = 0; k < kN; ++k) {
            if (k % 3 != 0) {
                EXPECT_TRUE (m.Add (k, -k));
                order.push_back (k);
            }
        }
        EXPECT_EQ (Keys (m), order);
        m.shrink_to_fit ();
        EXPECT_EQ (m.capacity (), m.size ());
        EXPECT_EQ (Keys (m), order);
    }

    GTEST_TEST (Foundation_Containers_Mapping, SequencedMapping_HashTable_AgainstModel_)
    {
        Debug::TraceContextBumper ctx{"{}::SequencedMapping_HashTable_AgainstModel_"};
        // the model: a vector in insertion order, changed as SequencedMapping_HashTable promises to change
        using KVP      = KeyValuePair<int, int>;
        auto modelFind = [] (vector<KVP>& model, int key) {
            return find_if (model.begin (), model.end (), [=] (const KVP& kvp) { return kvp.fKey == key; });
        };
        constexpr int                        kKeys = 40; // so the table grows past, and shrinks back below, kMaxUnindexed
        mt19937                              rng{1224};  // fixed, so a failure repeats
        auto                                 randomBelow = [&] (size_t n) { return uniform_int_distribution<size_t>{0, n - 1}(rng); };
        SequencedMapping_HashTable<int, int> m;
        vector<KVP>                          model;
        // a copy of m - sharing its rep until one changes - checked against the model as it was, so each change to m copies on write
        optional<SequencedMapping_HashTable<int, int>> snapshot;
        vector<KVP>                                    snapshotModel;
        for (int step = 0; step < 4000; ++step) {
            int key = static_cast<int> (randomBelow (kKeys));
            switch (randomBelow (12)) {
                case 0:
                case 1:
                case 2: {
                    int  v     = static_cast<int> (randomBelow (1000));
                    auto mi    = modelFind (model, key);
                    bool isNew = mi == model.end ();
                    EXPECT_EQ (m.Add (key, v), isNew);
                    if (isNew) {
                        model.push_back (KVP{key, v});
                    }
                    else {
                        mi->fValue = v;
                    }
                } break;
                case 3: {
                    int  v     = static_cast<int> (randomBelow (1000));
                    bool isNew = modelFind (model, key) == model.end ();
                    EXPECT_EQ (m.Add (key, v, AddReplaceMode::eAddIfMissing), isNew);
                    if (isNew) {
                        model.push_back (KVP{key, v});
                    }
                } break;
                case 4:
                case 5:
                case 6: {
                    auto mi = modelFind (model, key);
                    EXPECT_EQ (m.RemoveIf (key), mi != model.end ());
                    if (mi != model.end ()) {
                        model.erase (mi);
                    }
                } break;
                case 7: {
                    // remove while iterating (Remove (i, &nextI))
                    int modulus = 2 + static_cast<int> (randomBelow (4));
                    m.RemoveAll ([=] (const KVP& kvp) { return kvp.fValue % modulus == 0; });
                    erase_if (model, [=] (const KVP& kvp) { return kvp.fValue % modulus == 0; });
                } break;
                case 8: {
                    if (not model.empty ()) {
                        size_t        n = randomBelow (model.size ());
                        Iterator<KVP> i = m.begin ();
                        for (size_t j = 0; j < n; ++j) {
                            ++i;
                        }
                        int v = static_cast<int> (randomBelow (1000));
                        m.Update (i, v, &i);
                        EXPECT_EQ (i->fKey, model[n].fKey); // nextI is at the updated element still
                        model[n].fValue = v;
                    }
                } break;
                case 9: {
                    snapshot      = m;
                    snapshotModel = model;
                } break;
                case 10: {
                    // a copy changes on its own
                    SequencedMapping_HashTable<int, int> aCopy      = m;
                    vector<KVP>                          aCopyModel = model;
                    aCopy.Add (kKeys, step);
                    aCopyModel.push_back (KVP{kKeys, step});
                    aCopy.RemoveIf (key);
                    if (auto mi = modelFind (aCopyModel, key); mi != aCopyModel.end ()) {
                        aCopyModel.erase (mi);
                    }
                    EXPECT_TRUE (aCopy.SequentialEquals (aCopyModel));
                } break;
                case 11: {
                    switch (randomBelow (4)) {
                        case 0:
                            m.reserve (m.size () + randomBelow (50));
                            break;
                        case 1:
                            m.shrink_to_fit ();
                            break;
                        case 2:
                            snapshot = nullopt;
                            break;
                        case 3:
                            if (randomBelow (5) == 0) {
                                m.RemoveAll ();
                                model.clear ();
                            }
                            break;
                    }
                } break;
            }
            EXPECT_EQ (m.size (), model.size ());
            EXPECT_TRUE (m.SequentialEquals (model));
            EXPECT_EQ (m.ContainsKey (key), modelFind (model, key) != model.end ());
            if (snapshot) {
                EXPECT_TRUE (snapshot->SequentialEquals (snapshotModel));
            }
        }
    }

    GTEST_TEST (Foundation_Containers_Mapping, SequencedMapping_HashTable_Lifetimes_)
    {
        Debug::TraceContextBumper ctx{"{}::SequencedMapping_HashTable_Lifetimes_"};
        // each key and value destroyed exactly once: a removed one at once (a tombstone holds none), the rest by compaction,
        // copy on write, and the destructor
        using T                 = OnlyCopyableMoveable;
        const size_t liveBefore = T::GetTotalLiveCount ();
        {
            SequencedMapping_HashTable<T, T> m{InsertionOrdered_::AsIntsHasher<T>{}, AsIntsEqualsComparer<T>{}};
            for (size_t i = 0; i < 100; ++i) {
                m.Add (i, i);
            }
            EXPECT_EQ (T::GetTotalLiveCount (), liveBefore + 200);
            for (size_t i = 0; i < 100; i += 2) {
                m.Remove (i);
            }
            EXPECT_EQ (T::GetTotalLiveCount (), liveBefore + 100);
            SequencedMapping_HashTable<T, T> aCopy = m;
            aCopy.Add (1000, 1000); // copies the entries - tombstones too - before adding
            EXPECT_EQ (T::GetTotalLiveCount (), liveBefore + 202);
            for (size_t i = 1; i < 100; i += 4) {
                m.Remove (i); // tombstones come to outnumber the elements: compaction
            }
            EXPECT_EQ (m.size (), 25u);
            EXPECT_EQ (T::GetTotalLiveCount (), liveBefore + 50 + 102);
            m.shrink_to_fit ();
            EXPECT_EQ (T::GetTotalLiveCount (), liveBefore + 50 + 102);
        }
        EXPECT_EQ (T::GetTotalLiveCount (), liveBefore);
    }
}

namespace {
    GTEST_TEST (Foundation_Containers_Mapping, SortedMapping_SkipList)
    {
        Debug::TraceContextBumper ctx{"{}::SortedMapping_SkipList"};
        DoTestForConcreteContainer_<SortedMapping_SkipList<size_t, size_t>> ();
        DoTestForConcreteContainer_<SortedMapping_SkipList<OnlyCopyableMoveableAndTotallyOrdered, OnlyCopyableMoveableAndTotallyOrdered>> ();
        DoTestForConcreteContainer_<SortedMapping_SkipList<OnlyCopyableMoveable, OnlyCopyableMoveable>> (
            [] () {
                return SortedMapping_SkipList<OnlyCopyableMoveable, OnlyCopyableMoveable>{[] (OnlyCopyableMoveable l, OnlyCopyableMoveable r) -> strong_ordering {
                    return static_cast<size_t> (l) <=> static_cast<size_t> (r);
                }};
            },
            AsIntsEqualsComparer<OnlyCopyableMoveable>{});
    }
}

namespace {
    GTEST_TEST (Foundation_Containers_Mapping, Mapping_LinkedList)
    {
        Debug::TraceContextBumper ctx{"{}::Mapping_LinkedList"};
        DoTestForConcreteContainer_<Mapping_LinkedList<size_t, size_t>> ();
        DoTestForConcreteContainer_<Mapping_LinkedList<OnlyCopyableMoveableAndTotallyOrdered, OnlyCopyableMoveableAndTotallyOrdered>> ();
        DoTestForConcreteContainer_<Mapping_LinkedList<OnlyCopyableMoveable, OnlyCopyableMoveable>> (
            [] () { return Mapping_LinkedList<OnlyCopyableMoveable, OnlyCopyableMoveable> (AsIntsEqualsComparer<OnlyCopyableMoveable>{}); },
            AsIntsEqualsComparer<OnlyCopyableMoveable>{});
    }
}

namespace {
    GTEST_TEST (Foundation_Containers_Mapping, SortedMapping_stdmap)
    {
        Debug::TraceContextBumper ctx{"{}::SortedMapping_stdmap"};
        DoTestForConcreteContainer_<SortedMapping_stdmap<size_t, size_t>> ();
        DoTestForConcreteContainer_<SortedMapping_stdmap<OnlyCopyableMoveableAndTotallyOrdered, OnlyCopyableMoveableAndTotallyOrdered>> ();
        DoTestForConcreteContainer_<SortedMapping_stdmap<OnlyCopyableMoveable, OnlyCopyableMoveable>> (
            [] () { return SortedMapping_stdmap<OnlyCopyableMoveable, OnlyCopyableMoveable> (AsIntsLessComparer<OnlyCopyableMoveable>{}); },
            AsIntsEqualsComparer<OnlyCopyableMoveable>{});
    }
}

namespace {
    GTEST_TEST (Foundation_Containers_Mapping, ExampleCTORS_)
    {
        Debug::TraceContextBumper ctx{"{}::ExampleCTORS_"};
        // From Mapping<> CTOR docs
        Collection<pair<int, int>> c;
        std::map<int, int>         m;

        Mapping<int, int> m1 = {pair<int, int>{1, 1}, pair<int, int>{2, 2}, pair<int, int>{3, 2}};
        Mapping<int, int> m2 = m1;
        Mapping<int, int> m3{m1};
        Mapping<int, int> m4{m1.begin (), m1.end ()};
        Mapping<int, int> m5{c};
        Mapping<int, int> m6{m};
        Mapping<int, int> m7{m.begin (), m.end ()};
        Mapping<int, int> m8{move (m1)};
        Mapping<int, int> m9{Common::DeclareEqualsComparer ([] (int l, int r) { return l == r; })};

        {
            using Characters::String;
            const auto kReference1a_ = Mapping<String, String>{{KeyValuePair<String, String>{"Content-Length", "3"}}};
            const auto kReference1b_ =
                Mapping<String, String>{{KeyValuePair<String, String>{"Content-Length", "3"}, KeyValuePair<String, String>{"xx", "3"}}};
            const auto kReference1c_ = Mapping<String, String>{KeyValuePair<String, String>{"Content-Length", "3"}};
            const auto kReference2a_ = Mapping<String, String>{{pair<String, String>{"Content-Length", "3"}}};
            const auto kReference2b_ = Mapping<String, String>{{pair<String, String>{"Content-Length", "3"}, pair<String, String>{"xx", "3"}}};
            const auto kReference2c_ = Mapping<String, String>{pair<String, String>{"Content-Length", "3"}, pair<String, String>{"xx", "3"}};
            const auto kReference3a_ = Mapping<String, String>{{{"Content-Length", "3"}}};
            EXPECT_EQ (kReference3a_.size (), 1u);
            using Characters::operator""_k;
            const auto kReference3b_ = Mapping<String, String>{{{"Content-Length"_k, "3"_k}, {"x"_k, "3"_k}}}; // need _k on some compilers to avoid error due to invoke explicit String/2 (g++10) - not sure if bug or not but easy to avoid ambiguity
            EXPECT_EQ (kReference3b_.size (), 2u);
            const auto kReference3c_ = Mapping<String, String>{{"Content-Length", "3"}, {"x", "3"}};
            EXPECT_EQ (kReference3c_.size (), 2u);
        }
    }
}

namespace {
    GTEST_TEST (Foundation_Containers_Mapping, Where_)
    {
        Mapping<int, int> m{{1, 3}, {2, 4}, {3, 5}, {4, 5}, {5, 7}};
        EXPECT_EQ (m.Where ([] (const KeyValuePair<int, int>& value) { return Math::IsPrime (value.fKey); }),
                   (Mapping<int, int>{{2, 4}, {3, 5}, {5, 7}}));
        EXPECT_EQ (m.Where ([] (int key) { return Math::IsPrime (key); }), (Mapping<int, int>{{2, 4}, {3, 5}, {5, 7}}));
    }
}

namespace {
    GTEST_TEST (Foundation_Containers_Mapping, WithKeys_)
    {
        Mapping<int, int> m{{1, 3}, {2, 4}, {3, 5}, {4, 5}, {5, 7}};
        EXPECT_EQ (m.WithKeys ({2, 5}), (Mapping<int, int>{{2, 4}, {5, 7}}));
    }
}

namespace {
    GTEST_TEST (Foundation_Containers_Mapping, ClearBug_)
    {
        // https://github.com/SophistSolutions/Stroika/issues/677 (STK-541)
        Mapping<int, int> m{KeyValuePair<int, int>{1, 3}, KeyValuePair<int, int>{2, 4}, KeyValuePair<int, int>{3, 5},
                            KeyValuePair<int, int>{4, 5}, KeyValuePair<int, int>{5, 7}};
        Mapping<int, int> mm{move (m)};
        // SEE https://github.com/SophistSolutions/Stroika/issues/677 (STK-541)  - this call to clear is ILLEGAL - after m has been moved from
        //m.clear ();
    }
}

namespace {
    GTEST_TEST (Foundation_Containers_Mapping, AddVsAddIf_)
    {
        auto mTest = [] (Mapping<int, int> m) {
            EXPECT_EQ (m.size (), 0u);
            m.Add (1, 2);
            EXPECT_EQ (m[1], 2);
            m.Add (1, 3);
            EXPECT_EQ (m[1], 3);
            EXPECT_TRUE (not m.Add (1, 4, AddReplaceMode::eAddIfMissing));
            EXPECT_EQ (m[1], 3);
            EXPECT_TRUE (m.Add (2, 3, AddReplaceMode::eAddIfMissing));
            EXPECT_EQ (m[2], 3);
        };
        mTest (Mapping<int, int>{});
        mTest (Mapping_HashTable<int, int>{});
        mTest (SequencedMapping_HashTable<int, int>{});
        mTest (Mapping_LinkedList<int, int>{});
        mTest (Mapping_Array<int, int>{});
        mTest (SortedMapping_SkipList<int, int>{});
        mTest (SortedMapping_stdmap<int, int>{});
    }
}

namespace {
    GTEST_TEST (Foundation_Containers_Mapping, CTORWithComparerAndContainer_)
    {
        using namespace Characters;
        {
            Mapping<String, String> parameters{String::EqualsComparer{Characters::eCaseInsensitive}};
            // https://github.com/SophistSolutions/Stroika/issues/872 (STK-738) (and see other workarounds in other files)
            Mapping<String, String> parameters2{String::EqualsComparer{Characters::eCaseInsensitive}, parameters};
        }
    }
}

namespace {
    GTEST_TEST (Foundation_Containers_Mapping, RetainAllCaseFails_)
    {
        {
            Mapping<string, int> mOrig{{"id", 1}, {"y", 7}, {"x", 7}};
            Mapping<string, int> m = mOrig;
            m.RetainAll (initializer_list<string>{"id"});
            EXPECT_TRUE (m.Keys ().SetEquals (initializer_list<string>{"id"}));
        }
        {
            // a key given twice counts once: "c" goes
            Mapping<string, int> m{{"a", 1}, {"b", 2}, {"c", 3}};
            m.RetainAll (initializer_list<string>{"a", "a", "b"});
            EXPECT_TRUE (m.Keys ().SetEquals (initializer_list<string>{"a", "b"}));
        }
    }
}

namespace {
    GTEST_TEST (Foundation_Containers_Mapping, Cleanup)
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
