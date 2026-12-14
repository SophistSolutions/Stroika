/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
//  TEST    Foundation::Containers::SequencedMapping
//      \note Code-Status:  <a href="Code-Status.md#Alpha">Alpha</a>
#include "Stroika/Foundation/StroikaPreComp.h"

#include <iostream>
#include <vector>

#include "Stroika/Foundation/Characters/String.h"
#include "Stroika/Foundation/Containers/Concrete/SequencedMapping_HashTable.h"
#include "Stroika/Foundation/Containers/Mapping.h"
#include "Stroika/Foundation/Containers/SequencedMapping.h"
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

using Characters::String;
using Test::ArchtypeClasses::AsIntsEqualsComparer;
using Test::ArchtypeClasses::OnlyCopyableMoveable;
using Test::ArchtypeClasses::OnlyCopyableMoveableAndTotallyOrdered;

using Concrete::SequencedMapping_HashTable;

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
        SimpleMappingTest_All_ (DEFAULT_TESTING_SCHEMA<CONCRETE_CONTAINER, FACTORY, VALUE_EQUALS_COMPARER_TYPE>{factory, valueEqualsComparer});
    }

    // for key types std::hash does not know
    template <typename T>
    struct AsIntsHasher_ {
        size_t operator() (const T& v) const
        {
            return hash<size_t>{}(static_cast<size_t> (v));
        }
    };

    // m's keys, in iteration order
    template <typename KEY_TYPE, typename MAPPED_VALUE_TYPE>
    vector<KEY_TYPE> Keys_ (const Iterable<KeyValuePair<KEY_TYPE, MAPPED_VALUE_TYPE>>& m)
    {
        vector<KEY_TYPE> result;
        for (const auto& kvp : m) {
            result.push_back (kvp.fKey);
        }
        return result;
    }
    using V_ = vector<String>;
}

namespace {
    GTEST_TEST (Foundation_Containers_SequencedMapping, FACTORY_DEFAULT)
    {
        Debug::TraceContextBumper ctx{"{}::FACTORY_DEFAULT"};
        DoTestForConcreteContainer_<SequencedMapping<size_t, size_t>> ();
        // std::hash knows neither key type: the default backend hashes every key alike
        DoTestForConcreteContainer_<SequencedMapping<OnlyCopyableMoveableAndTotallyOrdered, OnlyCopyableMoveableAndTotallyOrdered>> ();
        DoTestForConcreteContainer_<SequencedMapping<OnlyCopyableMoveable, OnlyCopyableMoveable>> (
            [] () { return SequencedMapping<OnlyCopyableMoveable, OnlyCopyableMoveable>{AsIntsEqualsComparer<OnlyCopyableMoveable>{}}; },
            AsIntsEqualsComparer<OnlyCopyableMoveable>{});
    }
}

namespace {
    GTEST_TEST (Foundation_Containers_SequencedMapping, SequencedMapping_HashTable)
    {
        Debug::TraceContextBumper ctx{"{}::SequencedMapping_HashTable"};
        DoTestForConcreteContainer_<SequencedMapping_HashTable<size_t, size_t>> ();
        DoTestForConcreteContainer_<SequencedMapping_HashTable<OnlyCopyableMoveableAndTotallyOrdered, OnlyCopyableMoveableAndTotallyOrdered>> (
            [] () {
                return SequencedMapping_HashTable<OnlyCopyableMoveableAndTotallyOrdered, OnlyCopyableMoveableAndTotallyOrdered>{
                    AsIntsHasher_<OnlyCopyableMoveableAndTotallyOrdered>{}, equal_to<OnlyCopyableMoveableAndTotallyOrdered>{}};
            },
            equal_to<OnlyCopyableMoveableAndTotallyOrdered>{});
        DoTestForConcreteContainer_<SequencedMapping_HashTable<OnlyCopyableMoveable, OnlyCopyableMoveable>> (
            [] () {
                return SequencedMapping_HashTable<OnlyCopyableMoveable, OnlyCopyableMoveable>{AsIntsHasher_<OnlyCopyableMoveable>{},
                                                                                              AsIntsEqualsComparer<OnlyCopyableMoveable>{}};
            },
            AsIntsEqualsComparer<OnlyCopyableMoveable>{});
    }
}

namespace {
    GTEST_TEST (Foundation_Containers_SequencedMapping, Contract_Order_)
    {
        Debug::TraceContextBumper     ctx{"{}::Contract_Order_"};
        SequencedMapping<String, int> m;
        m.Add ("zebra", 1);
        m.Add ("apple", 2);
        m.Add ("mango", 3);
        EXPECT_EQ (Keys_ (m), (V_{"zebra", "apple", "mango"})); // the order added: not sorted, nor hashed

        // adding a key already present changes its value in place: it keeps its position
        EXPECT_FALSE (m.Add ("apple", 20));
        EXPECT_EQ (Keys_ (m), (V_{"zebra", "apple", "mango"}));
        EXPECT_EQ (m["apple"], 20);
        EXPECT_FALSE (m.Add ("zebra", 10, AddReplaceMode::eAddIfMissing));
        EXPECT_EQ (Keys_ (m), (V_{"zebra", "apple", "mango"}));
        EXPECT_EQ (m["zebra"], 1);

        // removing leaves the others in their order; added back, a key goes last
        m.Remove ("apple");
        EXPECT_EQ (Keys_ (m), (V_{"zebra", "mango"}));
        m.Add ("apple", 2);
        EXPECT_EQ (Keys_ (m), (V_{"zebra", "mango", "apple"}));
        EXPECT_TRUE (m.RemoveIf ("zebra"));
        EXPECT_FALSE (m.RemoveIf ("zebra"));
        m.Add ("kiwi", 4);
        m.Add ("fig", 5);
        m.Add ("lime", 6);
        EXPECT_EQ (Keys_ (m), (V_{"mango", "apple", "kiwi", "fig", "lime"}));
        EXPECT_EQ (m.RemoveAll ([] (const KeyValuePair<String, int>& kvp) { return kvp.fValue % 2 == 0; }), 3u);
        EXPECT_EQ (Keys_ (m), (V_{"mango", "fig"}));

        // RetainAll keeps the order of those kept, not of its argument's keys (this many keys rebuilds the mapping)
        m.Add ("kiwi", 4);
        m.Add ("apple", 2);
        m.Add ("lime", 6);
        m.RetainAll (initializer_list<String>{"lime", "apple", "lime", "mango", "pear"});
        EXPECT_EQ (Keys_ (m), (V_{"mango", "apple", "lime"}));

        // updating through an iterator moves nothing
        for (Iterator<KeyValuePair<String, int>> i = m.begin (); i != m.end (); ++i) {
            m.Update (i, i->fValue * 100, &i);
        }
        EXPECT_EQ (Keys_ (m), (V_{"mango", "apple", "lime"}));
        EXPECT_EQ (m["lime"], 600);
    }
}

namespace {
    GTEST_TEST (Foundation_Containers_SequencedMapping, Contract_CopiesAndConstruction_)
    {
        Debug::TraceContextBumper ctx{"{}::Contract_CopiesAndConstruction_"};
        // an initializer_list's order - a key given twice keeps its first place, with its last value
        SequencedMapping<String, int> m{{"b", 1}, {"a", 2}, {"c", 3}, {"b", 4}};
        EXPECT_EQ (Keys_ (m), (V_{"b", "a", "c"}));
        EXPECT_EQ (m["b"], 4);

        // a copy keeps the order; copy on write: each changes on its own
        SequencedMapping<String, int> m2 = m;
        m2.Remove ("b");
        m2.Add ("d", 5);
        EXPECT_EQ (Keys_ (m), (V_{"b", "a", "c"}));
        EXPECT_EQ (Keys_ (m2), (V_{"a", "c", "d"}));

        // a Mapping assigned from a SequencedMapping shares its rep, and so iterates in its order
        Mapping<String, int> asMapping = m2;
        EXPECT_EQ (Keys_ (asMapping), (V_{"a", "c", "d"}));
        asMapping.RemoveAll ();
        asMapping.Add ("y", 1);
        asMapping.Add ("x", 2);
        EXPECT_EQ (Keys_ (asMapping), (V_{"y", "x"}));
        // and a SequencedMapping made from a Mapping takes the Mapping's order
        EXPECT_EQ (Keys_ (SequencedMapping<String, int>{asMapping}), (V_{"y", "x"}));

        // an iterable's order, and an iterator range's
        vector<KeyValuePair<String, int>> v{{"q", 1}, {"e", 2}, {"w", 3}};
        EXPECT_EQ (Keys_ (SequencedMapping<String, int>{v}), (V_{"q", "e", "w"}));
        EXPECT_EQ (Keys_ (SequencedMapping<String, int>{v.begin (), v.end ()}), (V_{"q", "e", "w"}));

        // a concrete one, given as the archetype, keeps its rep - and the order
        SequencedMapping<String, int> fromConcrete = SequencedMapping_HashTable<String, int>{{"n", 1}, {"m", 2}};
        EXPECT_EQ (Keys_ (fromConcrete), (V_{"n", "m"}));

        // Where () and Map () give SequencedMappings, in this one's order
        SequencedMapping<String, int> m3{{"k1", 1}, {"k2", 2}, {"k3", 3}, {"k4", 4}};
        SequencedMapping<String, int> evens = m3.Where ([] (const KeyValuePair<String, int>& kvp) { return kvp.fValue % 2 == 0; });
        EXPECT_EQ (Keys_ (evens), (V_{"k2", "k4"}));
        EXPECT_EQ (Keys_ (m3.Where ([] (const String& k) { return k != "k2"; })), (V_{"k1", "k3", "k4"}));
        SequencedMapping<String, int> doubled =
            m3.Map ([] (const KeyValuePair<String, int>& kvp) { return KeyValuePair<String, int>{kvp.fKey, kvp.fValue * 2}; });
        EXPECT_EQ (Keys_ (doubled), (V_{"k1", "k2", "k3", "k4"}));
        EXPECT_EQ (doubled["k3"], 6);
    }
}

namespace {
    GTEST_TEST (Foundation_Containers_SequencedMapping, Contract_Equality_)
    {
        Debug::TraceContextBumper     ctx{"{}::Contract_Equality_"};
        SequencedMapping<String, int> ab{{"a", 1}, {"b", 2}};
        SequencedMapping<String, int> ba{{"b", 2}, {"a", 1}};
        // equality is Mapping's: the same keys, each with the same value, in any order
        EXPECT_EQ (ab, ba);
        EXPECT_NE (ab, (SequencedMapping<String, int>{{"a", 1}, {"b", 3}}));
        EXPECT_EQ ((Mapping<String, int>{ab}), (Mapping<String, int>{{"b", 2}, {"a", 1}}));
        // SequentialEquals compares the order too
        EXPECT_FALSE (ab.SequentialEquals (ba));
        EXPECT_TRUE (ab.SequentialEquals (SequencedMapping<String, int>{{"a", 1}, {"b", 2}}));
    }
}

namespace {
    GTEST_TEST (Foundation_Containers_SequencedMapping, Contract_WithKeyEqualsComparer_)
    {
        Debug::TraceContextBumper ctx{"{}::Contract_WithKeyEqualsComparer_"};
        // a comparer with no hasher known to agree: still in order - more keys than a table holds with no index too
        // (DataStructures::InsertionOrderedHashTable::kMaxUnindexed)
        SequencedMapping<String, int> m{String::EqualsComparer{Characters::eCaseInsensitive}};
        const V_                      keys{"Zebra", "apple", "Mango", "kiwi", "Fig", "lime", "date", "Yam", "cherry", "Banana"};
        int                           n = 0;
        for (const String& k : keys) {
            m.Add (k, ++n);
        }
        EXPECT_EQ (Keys_ (m), keys);
        EXPECT_FALSE (m.Add ("ZEBRA", 100)); // the same key: in place, as first spelled
        EXPECT_EQ (Keys_ (m), keys);
        EXPECT_EQ (m["zebra"], 100);
        EXPECT_TRUE (m.ContainsKey ("BANANA"));
        m.Remove ("MANGO");
        EXPECT_EQ (Keys_ (m), (V_{"Zebra", "apple", "kiwi", "Fig", "lime", "date", "Yam", "cherry", "Banana"}));
        EXPECT_EQ (Keys_ (SequencedMapping<String, int>{String::EqualsComparer{Characters::eCaseInsensitive}, {{"b", 1}, {"A", 2}, {"B", 3}}}),
                   (V_{"b", "A"}));
    }
}

namespace {
    GTEST_TEST (Foundation_Containers_SequencedMapping, Contract_WithKeys_)
    {
        Debug::TraceContextBumper ctx{"{}::Contract_WithKeys_"};
        // a SequencedMapping, in this one's order, not the argument's
        SequencedMapping<String, int> m{{"zebra", 1}, {"apple", 2}, {"mango", 3}, {"kiwi", 4}};
        static_assert (same_as<decltype (m.WithKeys ({"kiwi"})), SequencedMapping<String, int>>);
        static_assert (same_as<decltype (m.WithKeys (Iterable<String>{"kiwi"})), SequencedMapping<String, int>>);
        EXPECT_EQ (Keys_ (m.WithKeys ({"kiwi", "mango", "zebra"})), (V_{"zebra", "mango", "kiwi"}));
        EXPECT_EQ (Keys_ (m.WithKeys (Iterable<String>{"kiwi", "mango", "zebra"})), (V_{"zebra", "mango", "kiwi"}));
        // its keys compared as this one compares them - not as the argument does (case-insensitively, here)
        EXPECT_EQ (Keys_ (m.WithKeys (Set<String>{String::EqualsComparer{Characters::eCaseInsensitive}, {"KIWI"}})), V_{});
        SequencedMapping<String, int> ci{String::EqualsComparer{Characters::eCaseInsensitive}, {{"Zebra", 1}, {"apple", 2}, {"Kiwi", 3}}};
        EXPECT_EQ (Keys_ (ci.WithKeys ({"KIWI", "ZEBRA"})), (V_{"Zebra", "Kiwi"}));
        EXPECT_EQ (Keys_ (ci.WithKeys (Iterable<String>{"KIWI", "ZEBRA"})), (V_{"Zebra", "Kiwi"}));
    }
}

namespace {
    GTEST_TEST (Foundation_Containers_SequencedMapping, CLEANUP)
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
