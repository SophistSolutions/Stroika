/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
//  TEST    Foundation::Containers::SequencedAssociation
//      \note Code-Status:  <a href="Code-Status.md#Alpha">Alpha</a>
#include "Stroika/Foundation/StroikaPreComp.h"

#include <iostream>
#include <vector>

#include "Stroika/Foundation/Characters/String.h"
#include "Stroika/Foundation/Characters/ToString.h"
#include "Stroika/Foundation/Containers/Association.h"
#include "Stroika/Foundation/Containers/Concrete/SequencedAssociation_Array.h"
#include "Stroika/Foundation/Containers/SequencedAssociation.h"
#include "Stroika/Foundation/Containers/Set.h"
#include "Stroika/Foundation/Debug/Assertions.h"
#include "Stroika/Foundation/Debug/Trace.h"
#include "Stroika/Foundation/Debug/Visualizations.h"

#include "Stroika/Frameworks/Test/ArchtypeClasses.h"
#include "Stroika/Frameworks/Test/TestHarness.h"

#include "../TestCommon/CommonTests_Association.h"

using namespace Stroika::Foundation;
using namespace Stroika::Foundation::Containers;

using namespace Stroika::Frameworks;

using Characters::String;
using Test::ArchtypeClasses::AsIntsEqualsComparer;
using Test::ArchtypeClasses::OnlyCopyableMoveable;
using Test::ArchtypeClasses::OnlyCopyableMoveableAndTotallyOrdered;

using Concrete::SequencedAssociation_Array;

#if qStroika_HasComponent_googletest
namespace {
    template <typename CONCRETE_CONTAINER>
    void DoTestForConcreteContainer_ ()
    {
        using namespace CommonTests::AssociationTests;
        SimpleAssociationTest_All_ (DEFAULT_TESTING_SCHEMA<CONCRETE_CONTAINER>{});
        SimpleAssociationTest_WithDefaultEqComparer_ (DEFAULT_TESTING_SCHEMA<CONCRETE_CONTAINER>{});
    }
    template <typename CONCRETE_CONTAINER, typename FACTORY, typename VALUE_EQUALS_COMPARER_TYPE>
    void DoTestForConcreteContainer_ (FACTORY factory, VALUE_EQUALS_COMPARER_TYPE valueEqualsComparer)
    {
        using namespace CommonTests::AssociationTests;
        SimpleAssociationTest_All_ (DEFAULT_TESTING_SCHEMA<CONCRETE_CONTAINER, FACTORY, VALUE_EQUALS_COMPARER_TYPE>{factory, valueEqualsComparer});
    }

    // m's elements, in iteration order, each as key=value
    vector<String> Elements_ (const Iterable<KeyValuePair<String, int>>& m)
    {
        vector<String> result;
        for (const auto& kvp : m) {
            result.push_back (kvp.fKey + "=" + Characters::ToString (kvp.fValue));
        }
        return result;
    }
    using V_ = vector<String>;
}

namespace {
    GTEST_TEST (Foundation_Containers_SequencedAssociation, FACTORY_DEFAULT)
    {
        Debug::TraceContextBumper ctx{"{}::FACTORY_DEFAULT"};
        DoTestForConcreteContainer_<SequencedAssociation<size_t, size_t>> ();
        DoTestForConcreteContainer_<SequencedAssociation<OnlyCopyableMoveableAndTotallyOrdered, OnlyCopyableMoveableAndTotallyOrdered>> ();
        DoTestForConcreteContainer_<SequencedAssociation<OnlyCopyableMoveable, OnlyCopyableMoveable>> (
            [] () { return SequencedAssociation<OnlyCopyableMoveable, OnlyCopyableMoveable>{AsIntsEqualsComparer<OnlyCopyableMoveable>{}}; },
            AsIntsEqualsComparer<OnlyCopyableMoveable>{});
    }
}

namespace {
    GTEST_TEST (Foundation_Containers_SequencedAssociation, SequencedAssociation_Array)
    {
        Debug::TraceContextBumper ctx{"{}::SequencedAssociation_Array"};
        DoTestForConcreteContainer_<SequencedAssociation_Array<size_t, size_t>> ();
        DoTestForConcreteContainer_<SequencedAssociation_Array<OnlyCopyableMoveableAndTotallyOrdered, OnlyCopyableMoveableAndTotallyOrdered>> ();
        DoTestForConcreteContainer_<SequencedAssociation_Array<OnlyCopyableMoveable, OnlyCopyableMoveable>> (
            [] () {
                return SequencedAssociation_Array<OnlyCopyableMoveable, OnlyCopyableMoveable>{AsIntsEqualsComparer<OnlyCopyableMoveable>{}};
            },
            AsIntsEqualsComparer<OnlyCopyableMoveable>{});
        SequencedAssociation_Array<int, int> a;
        a.reserve (3);
        EXPECT_EQ (a.capacity (), 3u);
        a.shrink_to_fit ();
        EXPECT_EQ (a.capacity (), 0u);
    }
}

namespace {
    GTEST_TEST (Foundation_Containers_SequencedAssociation, Contract_Order_)
    {
        Debug::TraceContextBumper         ctx{"{}::Contract_Order_"};
        SequencedAssociation<String, int> m;
        m.Add ("a", 1);
        m.Add ("b", 2);
        m.Add ("a", 3);
        EXPECT_EQ (Elements_ (m), (V_{"a=1", "b=2", "a=3"})); // the order added: one key's elements among the others'

        // Add always appends - its key already present or not
        m.Add ("b", 2);
        EXPECT_EQ (Elements_ (m), (V_{"a=1", "b=2", "a=3", "b=2"}));
        EXPECT_EQ (m.Keys ().As<V_> (), (V_{"a", "b", "a", "b"}));
        EXPECT_EQ (m.MappedValues ().As<vector<int>> (), (vector<int>{1, 2, 3, 2}));

        // a key's values, in the order added
        EXPECT_EQ (m.Lookup ("a").As<vector<int>> (), (vector<int>{1, 3}));
        EXPECT_EQ (m["b"].As<vector<int>> (), (vector<int>{2, 2}));
        EXPECT_EQ (m.LookupOne ("a"), 1);
        EXPECT_EQ (m.LookupOneValue ("b"), 2);
        EXPECT_EQ (m.OccurrencesOf ("a"), 2u);

        // Remove (key) and RemoveIf (key) remove the key's first element; the others keep their order
        m.Remove ("a");
        EXPECT_EQ (Elements_ (m), (V_{"b=2", "a=3", "b=2"}));
        EXPECT_TRUE (m.RemoveIf ("b"));
        EXPECT_FALSE (m.RemoveIf ("z"));
        EXPECT_EQ (Elements_ (m), (V_{"a=3", "b=2"}));

        // removed, and added again, an element goes last
        m.Add ("a", 1);
        EXPECT_EQ (Elements_ (m), (V_{"a=3", "b=2", "a=1"}));

        // RemoveAll - by predicate, or one element for each key given - leaves the others in their order
        m.Add ("c", 4);
        m.Add ("a", 6);
        m.Add ("d", 5);
        EXPECT_EQ (m.RemoveAll ([] (const KeyValuePair<String, int>& kvp) { return kvp.fValue % 2 == 0; }), 3u);
        EXPECT_EQ (Elements_ (m), (V_{"a=3", "a=1", "d=5"}));
        EXPECT_EQ (m.RemoveAll (initializer_list<String>{"a", "z"}), 1u);
        EXPECT_EQ (Elements_ (m), (V_{"a=1", "d=5"}));

        // RetainAll keeps the order of those kept - every element of each key kept - not of its argument's keys (this many keys
        // rebuilds the association); a key given twice is kept once
        m.Add ("b", 2);
        m.Add ("a", 3);
        m.Add ("c", 4);
        EXPECT_EQ (Elements_ (m), (V_{"a=1", "d=5", "b=2", "a=3", "c=4"}));
        m.RetainAll (initializer_list<String>{"c", "a", "c", "z", "y", "x"});
        EXPECT_EQ (Elements_ (m), (V_{"a=1", "a=3", "c=4"}));
        m.RetainAll (initializer_list<String>{"a"}); // fewer keys than elements: removes those not kept
        EXPECT_EQ (Elements_ (m), (V_{"a=1", "a=3"}));

        // updating through an iterator moves nothing
        m.Add ("b", 2);
        for (Iterator<KeyValuePair<String, int>> i = m.begin (); i != m.end (); ++i) {
            m.Update (i, i->fValue * 100, &i);
        }
        EXPECT_EQ (Elements_ (m), (V_{"a=100", "a=300", "b=200"}));
    }
}

namespace {
    GTEST_TEST (Foundation_Containers_SequencedAssociation, Contract_CopiesAndConstruction_)
    {
        Debug::TraceContextBumper ctx{"{}::Contract_CopiesAndConstruction_"};
        // an initializer_list's order - a key given twice keeps both elements, in place
        SequencedAssociation<String, int> m{{"b", 1}, {"a", 2}, {"b", 3}};
        EXPECT_EQ (Elements_ (m), (V_{"b=1", "a=2", "b=3"}));

        // a copy keeps the order; copy on write: each changes on its own
        SequencedAssociation<String, int> m2 = m;
        m2.Remove ("b");
        m2.Add ("c", 4);
        EXPECT_EQ (Elements_ (m), (V_{"b=1", "a=2", "b=3"}));
        EXPECT_EQ (Elements_ (m2), (V_{"a=2", "b=3", "c=4"}));

        // an Association assigned from a SequencedAssociation shares its rep, and so iterates in its order
        Association<String, int> asAssociation = m2;
        EXPECT_EQ (Elements_ (asAssociation), (V_{"a=2", "b=3", "c=4"}));
        asAssociation.RemoveAll ();
        asAssociation.Add ("y", 1);
        asAssociation.Add ("x", 2);
        asAssociation.Add ("y", 3);
        EXPECT_EQ (Elements_ (asAssociation), (V_{"y=1", "x=2", "y=3"}));
        // and a SequencedAssociation made from an Association takes the Association's order
        EXPECT_EQ (Elements_ (SequencedAssociation<String, int>{asAssociation}), (V_{"y=1", "x=2", "y=3"}));

        // an iterable's order, and an iterator range's
        vector<KeyValuePair<String, int>> v{{"q", 1}, {"e", 2}, {"q", 3}};
        EXPECT_EQ (Elements_ (SequencedAssociation<String, int>{v}), (V_{"q=1", "e=2", "q=3"}));
        EXPECT_EQ (Elements_ (SequencedAssociation<String, int>{v.begin (), v.end ()}), (V_{"q=1", "e=2", "q=3"}));
        EXPECT_EQ (Elements_ (SequencedAssociation_Array<String, int>{v}), (V_{"q=1", "e=2", "q=3"}));
        EXPECT_EQ (Elements_ (SequencedAssociation_Array<String, int>{v.begin (), v.end ()}), (V_{"q=1", "e=2", "q=3"}));

        // a concrete one, given as the archetype, keeps its rep - and the order
        SequencedAssociation<String, int> fromConcrete = SequencedAssociation_Array<String, int>{{"n", 1}, {"m", 2}, {"n", 3}};
        EXPECT_EQ (Elements_ (fromConcrete), (V_{"n=1", "m=2", "n=3"}));

        // Where () and Map () give SequencedAssociations, in this one's order
        SequencedAssociation<String, int> m3{{"k1", 1}, {"k2", 2}, {"k1", 3}, {"k2", 4}, {"k3", 6}};
        SequencedAssociation<String, int> evens = m3.Where ([] (const KeyValuePair<String, int>& kvp) { return kvp.fValue % 2 == 0; });
        EXPECT_EQ (Elements_ (evens), (V_{"k2=2", "k2=4", "k3=6"}));
        SequencedAssociation<String, int> notK2 = m3.Where ([] (const String& k) { return k != "k2"; });
        EXPECT_EQ (Elements_ (notK2), (V_{"k1=1", "k1=3", "k3=6"}));
        SequencedAssociation<String, int> doubled =
            m3.Map ([] (const KeyValuePair<String, int>& kvp) { return KeyValuePair<String, int>{kvp.fKey, kvp.fValue * 2}; });
        EXPECT_EQ (Elements_ (doubled), (V_{"k1=2", "k2=4", "k1=6", "k2=8", "k3=12"}));
        EXPECT_EQ (m3.Map<Iterable<int>> ([] (const KeyValuePair<String, int>& kvp) { return kvp.fValue; }).As<vector<int>> (),
                   (vector<int>{1, 2, 3, 4, 6}));

        // WithKeys () gives a SequencedAssociation in this one's order (not its keys'); operator+ adds the argument's elements last
        SequencedAssociation<String, int> zam{{"zebra", 1}, {"apple", 2}, {"zebra", 3}, {"mango", 4}};
        static_assert (same_as<decltype (zam.WithKeys ({"zebra"})), SequencedAssociation<String, int>>);
        static_assert (same_as<decltype (zam.WithKeys (Iterable<String>{"zebra"})), SequencedAssociation<String, int>>);
        EXPECT_EQ (Elements_ (zam.WithKeys ({"zebra", "apple"})), (V_{"zebra=1", "apple=2", "zebra=3"}));
        EXPECT_EQ (Elements_ (zam.WithKeys (Iterable<String>{"zebra", "apple"})), (V_{"zebra=1", "apple=2", "zebra=3"}));
        // its keys compared as this one compares them - not as the argument does (case-insensitively, here)
        EXPECT_EQ (Elements_ (zam.WithKeys (Set<String>{String::EqualsComparer{Characters::eCaseInsensitive}, {"ZEBRA"}})), V_{});
        SequencedAssociation<String, int> ciZam{String::EqualsComparer{Characters::eCaseInsensitive}, {{"Zebra", 1}, {"apple", 2}, {"zebra", 3}}};
        EXPECT_EQ (Elements_ (ciZam.WithKeys ({"ZEBRA"})), (V_{"Zebra=1", "zebra=3"}));
        EXPECT_EQ (Elements_ (ciZam.WithKeys (Iterable<String>{"ZEBRA"})), (V_{"Zebra=1", "zebra=3"}));
        EXPECT_EQ (Elements_ (zam + vector<KeyValuePair<String, int>>{{"apple", 5}, {"fig", 6}}),
                   (V_{"zebra=1", "apple=2", "zebra=3", "mango=4", "apple=5", "fig=6"}));

        // Characters::ToString prints the elements in order
        EXPECT_EQ (Characters::ToString (m), "[ {b: 1}, {a: 2}, {b: 3} ]");

        // the class doc's example
        SequencedAssociation<String, String> form{{"tag", "b"}, {"q", "x"}};
        form.Add ("tag", "a");
        EXPECT_EQ (form.Keys ().As<vector<String>> (), (vector<String>{"tag", "q", "tag"}));
        EXPECT_EQ (form.Lookup ("tag").As<vector<String>> (), (vector<String>{"b", "a"}));
    }
}

namespace {
    GTEST_TEST (Foundation_Containers_SequencedAssociation, Contract_Equality_)
    {
        Debug::TraceContextBumper         ctx{"{}::Contract_Equality_"};
        SequencedAssociation<String, int> aba{{"a", 1}, {"b", 2}, {"a", 3}};
        SequencedAssociation<String, int> baa{{"b", 2}, {"a", 3}, {"a", 1}};
        // equality is Association's: the same key-value pairs, each as many times, in any order
        EXPECT_EQ (aba, baa);
        EXPECT_NE (aba, (SequencedAssociation<String, int>{{"a", 3}, {"b", 2}, {"a", 3}}));
        EXPECT_NE (aba, (SequencedAssociation<String, int>{{"a", 1}, {"b", 3}, {"a", 2}})); // the same keys, but other values
        EXPECT_EQ ((Association<String, int>{aba}), (Association<String, int>{{"b", 2}, {"a", 3}, {"a", 1}}));
        // SequentialEquals compares the order too
        EXPECT_FALSE (aba.SequentialEquals (baa));
        EXPECT_TRUE (aba.SequentialEquals (SequencedAssociation<String, int>{{"a", 1}, {"b", 2}, {"a", 3}}));
    }
}

namespace {
    GTEST_TEST (Foundation_Containers_SequencedAssociation, Contract_WithKeyEqualsComparer_)
    {
        Debug::TraceContextBumper ctx{"{}::Contract_WithKeyEqualsComparer_"};
        // HTTP header names compare case-insensitively; each line keeps its place, and its name as written
        SequencedAssociation<String, String> h{String::EqualsComparer{Characters::eCaseInsensitive}};
        h.Add ("Set-Cookie", "a=1");
        h.Add ("Content-Type", "text/html");
        h.Add ("set-cookie", "b=2");
        EXPECT_EQ (h.Keys ().As<V_> (), (V_{"Set-Cookie", "Content-Type", "set-cookie"}));
        EXPECT_EQ (h.Lookup ("SET-COOKIE").As<V_> (), (V_{"a=1", "b=2"}));
        EXPECT_EQ (h.OccurrencesOf ("SET-COOKIE"), 2u);
        EXPECT_TRUE (h.ContainsKey ("content-type"));
        // Where () keeps the comparer
        SequencedAssociation<String, String> cookies = h.Where ([] (const String& k) { return k != "Content-Type"; });
        EXPECT_EQ (cookies.Lookup ("SET-COOKIE").As<V_> (), (V_{"a=1", "b=2"}));
        h.Remove ("SET-COOKIE"); // the first
        EXPECT_EQ (h.Keys ().As<V_> (), (V_{"Content-Type", "set-cookie"}));

        // with a comparer and elements: every element kept, in order
        SequencedAssociation<String, int> m{String::EqualsComparer{Characters::eCaseInsensitive}, {{"b", 1}, {"A", 2}, {"B", 3}}};
        EXPECT_EQ (Elements_ (m), (V_{"b=1", "A=2", "B=3"}));
        EXPECT_EQ (m.Lookup ("b").As<vector<int>> (), (vector<int>{1, 3}));
        SequencedAssociation_Array<String, int> a{String::EqualsComparer{Characters::eCaseInsensitive}, {{"b", 1}, {"A", 2}, {"B", 3}}};
        EXPECT_EQ (a.Lookup ("a").As<vector<int>> (), (vector<int>{2}));
        a.RetainAll (initializer_list<String>{"x", "B", "y", "z"});
        EXPECT_EQ (Elements_ (a), (V_{"b=1", "B=3"}));
    }
}

namespace {
    GTEST_TEST (Foundation_Containers_SequencedAssociation, CLEANUP)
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
