/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
//  TEST    Foundation::Containers::Sequence
#include "Stroika/Foundation/StroikaPreComp.h"

#include <atomic>
#include <iostream>
#include <list>

#include "Stroika/Foundation/Characters/String.h"
#include "Stroika/Foundation/Containers/Collection.h"
#include "Stroika/Foundation/Containers/Concrete/Sequence_Array.h"
#include "Stroika/Foundation/Containers/Concrete/Sequence_DoublyLinkedList.h"
#include "Stroika/Foundation/Containers/Concrete/Sequence_LinkedList.h"
#include "Stroika/Foundation/Containers/Concrete/Sequence_stdvector.h"
#include "Stroika/Foundation/Containers/Mapping.h"
#include "Stroika/Foundation/Containers/STL/Utilities.h"
#include "Stroika/Foundation/Containers/Sequence.h"
#include "Stroika/Foundation/Debug/Assertions.h"
#include "Stroika/Foundation/Debug/Trace.h"
#include "Stroika/Foundation/Debug/Visualizations.h"
#include "Stroika/Foundation/IO/Network/InternetAddress.h"
#include "Stroika/Foundation/Traversal/DiscreteRange.h"

#include "Stroika/Frameworks/Test/ArchtypeClasses.h"
#include "Stroika/Frameworks/Test/TestHarness.h"

using namespace Stroika::Foundation;
using namespace Stroika::Foundation::Containers;

using namespace Stroika::Frameworks;

using Test::ArchtypeClasses::AsIntsEqualsComparer;
using Test::ArchtypeClasses::AsIntsLessComparer;
using Test::ArchtypeClasses::OnlyCopyableMoveable;
using Test::ArchtypeClasses::OnlyCopyableMoveableAndTotallyOrdered;

using Concrete::Sequence_Array;
using Concrete::Sequence_DoublyLinkedList;
using Concrete::Sequence_LinkedList;
using Concrete::Sequence_stdvector;

using COMPARE_OnlyCopyableMoveableAndTotallyOrdered = equal_to<OnlyCopyableMoveableAndTotallyOrdered>;
using COMPARE_OnlyCopyableMoveable                  = AsIntsEqualsComparer<OnlyCopyableMoveable>;

/**
 *
 *  @todo   Move more tests into SimpleSequenceTest_AllTestsWhichDontRequireComparer_For_Type_ ... so
 *          that case gets more testing. Even if we have to breakup existing tests into parts.
 *
 *  @todo   Fix COMPARE (test case 3) support
 *
 *  @todo   Look at Container tests for Bag/MultiSet, and see if any of them can be lifted and applied here.
 *
 *  @todo   Look at Iterable<T> stuff and write test cases for those APIs. Write in a way so that
 *          they can be re-applied for other classes that are  Iterable - such as Bag/etc.
 *
 *  @todo   Review Stroika v1 regression tests, and see if any of that can usefully be applied here
 *          as well.
 *
 *  @todo   Write PERFORMANCE TESTS - to compare between Stroika and STL containers. This may be better
 *          as a DEMO, than as a regression test.
 */

#if qStroika_HasComponent_googletest
namespace {
    template <typename CONCRETE_SEQUENCE_T, typename EQUALS_COMPARER>
    void SimpleSequenceTest_1_ ()
    {
        Debug::TraceContextBumper ctx{"{}::SimpleSequenceTest_1_ ()"};
        static const size_t       K = Debug::IsRunningUnderValgrind () ? 100 : 1000;
        {
            CONCRETE_SEQUENCE_T s;
            EXPECT_EQ (s.size (), 0u);
            s.Append (1);
            EXPECT_TRUE (s.size () == 1);
            EXPECT_TRUE (EQUALS_COMPARER{}(s.GetAt (0), 1));
            s.Append (2);
            EXPECT_TRUE (s.size () == 2);
            EXPECT_TRUE (EQUALS_COMPARER{}(s.GetAt (0), 1));
            EXPECT_TRUE (EQUALS_COMPARER{}(s.GetAt (1), 2));
            s.RemoveAll ();
            EXPECT_TRUE (s.empty ());
        }
        {
            CONCRETE_SEQUENCE_T s;
            for (size_t i = 0; i < K; ++i) {
                s.Append (i);
            }
            EXPECT_TRUE (s.size () == K);
            EXPECT_TRUE (EQUALS_COMPARER{}(s[0], 0));
            EXPECT_TRUE (EQUALS_COMPARER{}(s[1], 1));
            EXPECT_TRUE (EQUALS_COMPARER{}(s[K - 1], K - 1));
            s.Remove (0);
            EXPECT_TRUE (s.size () == K - 1);
            for (size_t i = 0; i < K - 1; ++i) {
                EXPECT_TRUE (EQUALS_COMPARER{}(s[i], i + 1));
            }
            s.RemoveAll ();
            EXPECT_TRUE (s.empty ());
        }
    }
}

namespace {
    template <typename CONCRETE_SEQUENCE_T, typename EQUALS_COMPARER>
    void SimpleSequenceTest_2_Contains_ ()
    {
        Debug::TraceContextBumper traceCtx{"{}::SimpleSequenceTest_2_Contains_ ()"};
        {
            CONCRETE_SEQUENCE_T s;
            EXPECT_EQ (s.size (), 0u);
            EXPECT_TRUE (not s.template Contains<EQUALS_COMPARER> (1));
            s.Append (1);
            EXPECT_TRUE (s.template Contains<EQUALS_COMPARER> (1));
            s.RemoveAll ();
            EXPECT_TRUE (not s.template Contains<EQUALS_COMPARER> (1));
            EXPECT_TRUE (s.empty ());
        }
        {
            static const size_t K = Debug::IsRunningUnderValgrind () ? 50 : 1000;
            CONCRETE_SEQUENCE_T s;
            for (size_t i = 0; i < K; ++i) {
                s.Append (i + K);
            }
            for (size_t i = 0; i < K; ++i) {
                EXPECT_TRUE (not s.template Contains<EQUALS_COMPARER> (i));
                EXPECT_TRUE (s.template Contains<EQUALS_COMPARER> (i + K));
            }
            s.RemoveAll ();
            EXPECT_TRUE (s.empty ());
        }
    }
}

namespace {
    template <typename CONCRETE_SEQUENCE_T, Common::IEqualsComparer<typename CONCRETE_SEQUENCE_T::value_type> EQUALS_COMPARER>
    void SimpleSequenceTest_4_Equals_ ()
    {
        Debug::TraceContextBumper traceCtx{"{}::SimpleSequenceTest_4_Equals_ ()"};
        using T = typename CONCRETE_SEQUENCE_T::value_type;
        // This is RIGHT but We need a way to use 'TRAITS' to extend the definition of Sequence<T> or some such - to make this work...
        {
            CONCRETE_SEQUENCE_T s;
            EXPECT_TRUE (s.size () == 0);
            s.Append (1);
            Sequence<T> s2 = s;
            s2.Append (2);
            auto useEqualsComparer = typename CONCRETE_SEQUENCE_T::template EqualsComparer<EQUALS_COMPARER>{};
            EXPECT_TRUE (not useEqualsComparer (s, s2));
            EXPECT_TRUE (not useEqualsComparer (s2, s));
            s.Append (2);
            EXPECT_TRUE (useEqualsComparer (s2, s));
            s.RemoveAll ();
            EXPECT_TRUE (not useEqualsComparer (s, s2));
            EXPECT_TRUE (s.empty ());
        }
    }
}

namespace {
    template <typename CONCRETE_SEQUENCE_T, typename EQUALS_COMPARER>
    void SimpleSequenceTest_5_RemoveAll_ ()
    {
        Debug::TraceContextBumper traceCtx{"{}::SimpleSequenceTest_5_RemoveAll_ ()"};
        CONCRETE_SEQUENCE_T       s;
        EXPECT_TRUE (s.empty ());
        s.RemoveAll ();
        EXPECT_TRUE (s.empty ());
        static const size_t K = Debug::IsRunningUnderValgrind () ? 50 : 1000;
        for (size_t i = 0; i < K; ++i) {
            s.Append (i + K);
        }
        EXPECT_TRUE (not s.empty ());
        s.RemoveAll ();
        EXPECT_TRUE (s.empty ());
        s.RemoveAll ();
        s.RemoveAll ();
        EXPECT_TRUE (s.empty ());
    }
}

namespace {
    template <typename CONCRETE_SEQUENCE_T, typename EQUALS_COMPARER>
    void SimpleSequenceTest_6_GetSetAt_ ()
    {
        Debug::TraceContextBumper traceCtx{"{}::SimpleSequenceTest_6_GetSetAt_ ()"};
        static const size_t       K = Debug::IsRunningUnderValgrind () ? 50 : 1000;
        CONCRETE_SEQUENCE_T       s;
        EXPECT_TRUE (s.empty ());
        for (size_t i = 0; i < K; ++i) {
            s.Append (1);
            EXPECT_TRUE (EQUALS_COMPARER{}(s.GetAt (i), 1));
            EXPECT_TRUE (EQUALS_COMPARER{}(s[i], 1));
        }
        for (size_t i = 0; i < K; ++i) {
            s.SetAt (i, 5000 + i);
            EXPECT_TRUE (EQUALS_COMPARER{}(s[i], 5000 + i));
        }
        for (size_t i = 0; i < K; ++i) {
            EXPECT_TRUE (EQUALS_COMPARER{}(s.GetAt (i), 5000 + i));
        }
        EXPECT_TRUE (not s.empty ());
        s.RemoveAll ();
        EXPECT_TRUE (s.empty ());
    }
}

namespace {
    template <typename CONCRETE_SEQUENCE_T, typename EQUALS_COMPARER>
    void SimpleSequenceTest_7_IndexOf_ ()
    {
        Debug::TraceContextBumper traceCtx{"{}::SimpleSequenceTest_7_IndexOf_ ()"};
        static const size_t       K = Debug::IsRunningUnderValgrind () ? 100 : 1000;
        using T                     = typename CONCRETE_SEQUENCE_T::value_type;
        CONCRETE_SEQUENCE_T s;
        {
            EXPECT_TRUE (s.empty ());
            for (size_t i = 0; i < K; ++i) {
                s.Append (21 + i);
            }
            EXPECT_TRUE (not s.template IndexOf<EQUALS_COMPARER> (5).has_value ());
            EXPECT_TRUE (not s.empty ());

            s.RemoveAll ();
            EXPECT_TRUE (s.empty ());
        }
        {
            for (size_t i = 0; i < K; ++i) {
                s.Append (i);
            }
            EXPECT_TRUE (not s.empty ());
            EXPECT_TRUE (s.size () == K);

            Sequence<T> s2 = s;
            EXPECT_TRUE (s.template IndexOf<EQUALS_COMPARER> (s2) == 0u);
            EXPECT_TRUE (s2.template IndexOf<EQUALS_COMPARER> (s) == 0u);

            Sequence<T> s3;
            s3.Append (3);
            s3.Append (4);
            EXPECT_TRUE (not s3.template IndexOf<EQUALS_COMPARER> (s).has_value ());
            EXPECT_TRUE (s.template IndexOf<EQUALS_COMPARER> (s3) == 3u);
            s.RemoveAll ();
            EXPECT_TRUE (s.empty ());
        }
        {
            for (size_t i = 0; i < K; ++i) {
                s.Append (i);
            }
            EXPECT_TRUE (s.size () == K);
            size_t j = 0;
            for (Iterator<T> i = s.MakeIterator (); i != s.end (); ++i, ++j) {
                EXPECT_TRUE (s.IndexOf (i) == j);
            }
            s.RemoveAll ();
            EXPECT_TRUE (s.empty ());
        }
    }
}

namespace {
    template <typename CONCRETE_SEQUENCE_T, typename EQUALS_COMPARER>
    void SimpleSequenceTest_8_InsertAppendPrepend_ ()
    {
        Debug::TraceContextBumper traceCtx{"{}::SimpleSequenceTest_8_InsertAppendPrepend_ ()"};
        using T = typename CONCRETE_SEQUENCE_T::value_type;
        CONCRETE_SEQUENCE_T s;
        static const size_t K = Debug::IsRunningUnderValgrind () ? 50 : 1000;
        {
            for (size_t i = 0; i < K; ++i) {
                s.Append (i);
            }
            size_t j = 0;
            for (Iterator<T> i = s.begin (); i != s.end (); ++i, ++j) {
                EXPECT_TRUE (EQUALS_COMPARER{}(*i, j));
            }
            EXPECT_TRUE (s.size () == K);
            s.RemoveAll ();
            EXPECT_TRUE (s.empty ());
        }
        {
            for (size_t i = 0; i < K; ++i) {
                s.Prepend (i);
            }
            size_t j = 0;
            for (Iterator<T> i = s.begin (); i != s.end (); ++i, ++j) {
                EXPECT_TRUE (EQUALS_COMPARER{}(*i, K - j - 1));
            }
            EXPECT_TRUE (s.size () == K);
            s.RemoveAll ();
            EXPECT_TRUE (s.empty ());
        }

        {
            // primitive, but at least something - test of Insert() of sequence (cuz Prepend/Append call Insert internally)
            Sequence<T> x;
            x.Append (10);
            x.Append (11);
            x.Append (12);

            s.PrependAll (x);
            EXPECT_TRUE (typename CONCRETE_SEQUENCE_T::template EqualsComparer<EQUALS_COMPARER>{}(s, x));
            s.AppendAll (x);
            EXPECT_TRUE (EQUALS_COMPARER{}(s[1], 11));
            EXPECT_TRUE (EQUALS_COMPARER{}(s[2], 12));
            EXPECT_TRUE (EQUALS_COMPARER{}(s[3], 10));
        }
        {
            /*
             *  InsertAll () INTO THE MIDDLE of a non-empty sequence, and PrependAll () onto a non-empty one.
             *  The block above only ever prepends onto an EMPTY 's', so neither shape was covered - and they
             *  are exactly what InsertAll () changed for: a contiguous source, or a Stroika source offering
             *  _IRep::PeekContiguousStorage (), now reaches the backend as ONE multi-element span at an
             *  ARBITRARY index, where previously only single elements ever arrived anywhere except the
             *  append sentinel.
             *
             *  ORDER is the thing that can break silently here, which is why every element is checked rather
             *  than just the size: Sequence_DoublyLinkedList walks to the position and adds the span in
             *  REVERSE so it comes out forwards, and an off-by-one in that loop would still yield the right
             *  size and the right set of elements.
             *
             *  Built with push_back/Append rather than braced initializer lists so this asks no more of T
             *  than the rest of this function does (T is also OnlyCopyableMoveable here, not just size_t).
             */
            vector<T> middle; // 3, 4, 5
            middle.push_back (3);
            middle.push_back (4);
            middle.push_back (5);
            auto fillOuter_ = [] (CONCRETE_SEQUENCE_T* c) {
                c->Append (1);
                c->Append (2);
                c->Append (6);
                c->Append (7);
            };
            auto expectIs1Through7_ = [] (const CONCRETE_SEQUENCE_T& c) {
                EXPECT_TRUE (c.size () == 7);
                size_t expected = 1;
                for (Iterator<T> i = c.begin (); i != c.end (); ++i, ++expected) {
                    EXPECT_TRUE (EQUALS_COMPARER{}(*i, expected));
                }
            };
            {
                // contiguous (vector) source -> the span fast path, at a middle index
                CONCRETE_SEQUENCE_T c;
                fillOuter_ (&c);
                c.InsertAll (2, middle);
                expectIs1Through7_ (c);
            }
            {
                // Stroika source - Iterator<T> is not contiguous, so this can only batch via
                // PeekContiguousStorage (), and must fall back correctly on backends that offer none
                Sequence<T> stroikaSrc;
                stroikaSrc.AppendAll (middle);
                CONCRETE_SEQUENCE_T c;
                fillOuter_ (&c);
                c.InsertAll (2, stroikaSrc);
                expectIs1Through7_ (c);

                // and PrependAll () onto a NON-EMPTY target - the O (m*n) shape that motivated the change
                c.PrependAll (stroikaSrc);
                EXPECT_TRUE (c.size () == 10);
                EXPECT_TRUE (EQUALS_COMPARER{}(c[0], 3));
                EXPECT_TRUE (EQUALS_COMPARER{}(c[1], 4));
                EXPECT_TRUE (EQUALS_COMPARER{}(c[2], 5));
                EXPECT_TRUE (EQUALS_COMPARER{}(c[3], 1));
                EXPECT_TRUE (EQUALS_COMPARER{}(c[9], 7));
            }
        }
    }
}

namespace {
    template <typename CONCRETE_SEQUENCE_T, typename EQUALS_COMPARER>
    void SimpleSequenceTest_9_Update_ ()
    {
        Debug::TraceContextBumper traceCtx{"{}::SimpleSequenceTest_9_Update_ ()"};
        CONCRETE_SEQUENCE_T       s;
        {
            for (size_t i = 0; i < 100; ++i) {
                s.Append (i);
            }
            for (auto i = s.begin (); i != s.end (); ++i) {
                s.Update (i, 5, &i);
            }
            for (auto i : s) {
                EXPECT_TRUE (EQUALS_COMPARER{}(i, 5));
            }
            s.SetAt (16, 16);
            for (auto i = s.begin (); i != s.end (); ++i) {
                if (EQUALS_COMPARER{}(*i, 16)) {
                    s.Update (i, 17, &i);
                }
            }
            EXPECT_TRUE (EQUALS_COMPARER{}(s[16], 17));
            for (auto i = s.begin (); i != s.end (); ++i) {
                EXPECT_TRUE (EQUALS_COMPARER{}(*i, 5) or s.IndexOf (i) == 16);
            }

            s.RemoveAll ();
            EXPECT_TRUE (s.empty ());
        }
        {
            // Update just 'fixes' iterator for re-use but we still hit every item
            for (size_t i = 0; i < 100; ++i) {
                s.Append (i);
            }
            unsigned int cnt{};
            for (auto i = s.begin (); i != s.end (); ++i) {
                s.Update (i, cnt * 2, &i);
                ++cnt;
            }
            for (size_t i = 0; i < 100; ++i) {
                EXPECT_TRUE (EQUALS_COMPARER{}(s[i], i * 2));
            }
        }
    }
}

namespace {
    template <typename CONCRETE_SEQUENCE_T, typename EQUALS_COMPARER>
    void SimpleSequenceTest_10_Remove_ ()
    {
        Debug::TraceContextBumper traceCtx{"{}::SimpleSequenceTest_10_Remove_ ()"};
        CONCRETE_SEQUENCE_T       s;
        {
            EXPECT_TRUE (s.empty ());
            for (size_t i = 0; i < 100; ++i) {
                s.Append (i);
            }
            s.Remove (5);
            EXPECT_TRUE (s.size () == 99);
            for (auto i = s.begin (); i != s.end (); ++i) {
                if (s.IndexOf (i) < 5) {
                    EXPECT_TRUE (EQUALS_COMPARER{}(*i, s.IndexOf (i)));
                }
                else {
                    EXPECT_TRUE (EQUALS_COMPARER{}((*i), s.IndexOf (i) + 1));
                }
            }
        }
        {
            s.RemoveAll ();
            EXPECT_TRUE (s.empty ());
            for (size_t i = 0; i < 100; ++i) {
                s.Append (i);
            }
            s.Remove (5, 95);
            EXPECT_TRUE (s.size () == 10);
            for (auto i = s.begin (); i != s.end (); ++i) {
                if (s.IndexOf (i) < 5) {
                    EXPECT_TRUE (EQUALS_COMPARER{}(*i, s.IndexOf (i)));
                }
                else {
                    EXPECT_TRUE (EQUALS_COMPARER{}((*i), s.IndexOf (i) + 90));
                }
            }
        }
        {
            s.RemoveAll ();
            EXPECT_TRUE (s.empty ());
            for (size_t i = 0; i < 100; ++i) {
                s.Append (i);
            }
            for (auto i = s.begin (); i != s.end ();) {
                // remove the 5th element
                if (s.IndexOf (i) == 5 and s.size () == 100) {
                    i = s.erase (i);
                }
                else {
                    ++i;
                }
            }
            EXPECT_TRUE (s.size () == 99);
            for (auto i = s.begin (); i != s.end (); ++i) {
                if (s.IndexOf (i) < 5) {
                    EXPECT_TRUE (EQUALS_COMPARER{}(*i, s.IndexOf (i)));
                }
                else {
                    EXPECT_TRUE (EQUALS_COMPARER{}((*i), s.IndexOf (i) + 1));
                }
            }
            s.RemoveAll ();
        }
        s.RemoveAll ();
        EXPECT_TRUE (s.empty ());
    }
}

namespace {
    template <typename CONCRETE_SEQUENCE_T, typename EQUALS_COMPARER>
    void SimpleSequenceTest_11_STLCompatWrappers_ ()
    {
        Debug::TraceContextBumper traceCtx{"{}::SimpleSequenceTest_11_STLCompatWrappers_ ()"};
        using T = typename CONCRETE_SEQUENCE_T::value_type;
        CONCRETE_SEQUENCE_T s;
        {
            EXPECT_TRUE (s.empty ());
            for (size_t i = 0; i < 100; ++i) {
                s.Append (i);
            }
            {
                vector<T> vs = s.template As<vector<T>> ();
                EXPECT_TRUE (vs.size () == 100);
                for (auto i = vs.begin (); i != vs.end (); ++i) {
                    EXPECT_TRUE (EQUALS_COMPARER{}(T (i - vs.begin ()), *i));
                }
            }
            {
                list<T> vs = s.template As<list<T>> ();
                EXPECT_TRUE (vs.size () == 100);
                int idx = 0;
                for (auto i = vs.begin (); i != vs.end (); ++i, idx++) {
                    EXPECT_TRUE (EQUALS_COMPARER{}(T (idx), *i));
                }
            }
        }
        {
            vector<T>   vs  = s.template As<vector<T>> ();
            Sequence<T> tmp = Sequence<T> (vs);
            EXPECT_TRUE (tmp.size () == vs.size ());
            EXPECT_TRUE (STL::equal (tmp.template As<vector<T>> (), vs, EQUALS_COMPARER{}));
        }
        {
            list<T>     ls  = s.template As<list<T>> ();
            Sequence<T> tmp = Sequence<T> (ls);
            EXPECT_TRUE (tmp.size () == ls.size ());
            EXPECT_TRUE (STL::equal (tmp.template As<list<T>> (), ls, EQUALS_COMPARER{}));
        }

        s.RemoveAll ();
        EXPECT_TRUE (s.empty ());
    }
}

namespace {
    template <typename CONCRETE_SEQUENCE_T, typename EQUALS_COMPARER>
    void SimpleSequenceTest_12_ToFromSTLVector_ ()
    {
        Debug::TraceContextBumper traceCtx{"{}::SimpleSequenceTest_12_ToFromSTLVector_ ()"};
        using T = typename CONCRETE_SEQUENCE_T::value_type;
        CONCRETE_SEQUENCE_T s;
        EXPECT_TRUE (s.empty ());

        {
            vector<T> n;
            n.push_back (3);
            n.push_back (5);
            n.push_back (9);
            s            = CONCRETE_SEQUENCE_T (n);
            vector<T> nn = s.template As<vector<T>> ();
            EXPECT_TRUE (STL::equal (nn, n, EQUALS_COMPARER{}));
        }

        s.RemoveAll ();
        EXPECT_TRUE (s.empty ());
    }
}

namespace {
    template <typename CONCRETE_SEQUENCE_T, typename EQUALS_COMPARER>
    void SimpleSequenceTest_13_Initializers_ ()
    {
        Debug::TraceContextBumper traceCtx{"{}::SimpleSequenceTest_13_Initializers_ ()"};
        CONCRETE_SEQUENCE_T       s;
        EXPECT_TRUE (s.empty ());

        // fix - once we have on all subclasses - do be basic test for aech
        {
            Sequence<int> x1 = {};
            EXPECT_TRUE (x1.size () == 0);
            Sequence<int> x2 = {1, 2, 3};
            EXPECT_TRUE (x2.size () == 3);
            EXPECT_TRUE (x2[0] == 1);
        }
    }
}

namespace {
    template <typename CONCRETE_SEQUENCE_T>
    void SimpleSequenceTest_15_CompareForTypesWithCompare_ ()
    {
        Debug::TraceContextBumper traceCtx{"{}::SimpleSequenceTest_15_CompareForTypesWithCompare_ ()"};
        CONCRETE_SEQUENCE_T       tmp;
        tmp.Append (1);
        tmp.Append (2);

        CONCRETE_SEQUENCE_T tmp2 = tmp;
        EXPECT_TRUE (not(tmp < tmp2));
        EXPECT_TRUE (not(tmp > tmp2));
        EXPECT_TRUE (tmp <= tmp2);
        EXPECT_TRUE (tmp >= tmp2);
        EXPECT_EQ (tmp, tmp2);
        tmp.Append (3);
        EXPECT_TRUE (tmp > tmp2);
        tmp2.Append (4);
        EXPECT_TRUE (tmp < tmp2);
    }
}

namespace {
    template <typename CONCRETE_SEQUENCE_T>
    void SimpleSequenceTest_16_IteratorOwnerRespectedOnCopy_ ()
    {
        Debug::TraceContextBumper traceCtx{"{}::SimpleSequenceTest_16_IteratorOwnerRespectedOnCopy_ ()"};
        // TESTS NEW IteratorOwner functionality - so when we make changes to shared container,
        // rep, iteration sticks to the envelope (owner)
        //
        // Pretty sure this test would have failed for the last 25 years, and was just fixed around
        // Stroika v2.0a18
        //
        //  @todo   consider putting a variation on this test in Collection<T> and other
        //          container-type regtests?
        //
        using SEQ     = typename CONCRETE_SEQUENCE_T::ArchetypeContainerType;
        using ELTTYPE = typename CONCRETE_SEQUENCE_T::value_type;

        auto counter = [] (SEQ s) -> size_t {
            size_t cnt = 0;
            for ([[maybe_unused]] auto i : s) {
                ++cnt;
            }
            return cnt;
        };
        auto counterI = [] (Iterator<ELTTYPE> i) -> size_t {
            size_t cnt = 0;
            while (i) {
                ++cnt;
                ++i;
            }
            return cnt;
        };

        CONCRETE_SEQUENCE_T tmp;
        tmp.Append (1);
        tmp.Append (2);
        tmp.Append (3);
        EXPECT_TRUE (counter (tmp) == 3);
        EXPECT_TRUE (counterI (tmp.begin ()) == 3);

        CONCRETE_SEQUENCE_T tmp2 = tmp;
        EXPECT_TRUE (counter (tmp) == 3);
        EXPECT_TRUE (counterI (tmp.begin ()) == 3);
        EXPECT_TRUE (counter (tmp2) == 3);
        EXPECT_TRUE (counterI (tmp2.begin ()) == 3);

        {
            Iterator<ELTTYPE> i = tmp.begin ();
            tmp2.RemoveAll ();
            EXPECT_TRUE (counter (tmp) == 3);
            EXPECT_TRUE (counterI (tmp.begin ()) == 3);
            EXPECT_TRUE (counterI (i) == 3);
            EXPECT_TRUE (counter (tmp2) == 0);
            EXPECT_TRUE (counterI (tmp2.begin ()) == 0);
        }
    }
}

namespace {
    template <typename CONCRETE_SEQUENCE_T, typename EQUALS_COMPARER>
    void SimpleSequenceTest_17_BidiAndRandomAccessIterator_ ()
    {
        Debug::TraceContextBumper traceCtx{"{}::SimpleSequenceTest_17_BidiAndRandomAccessIterator_ ()"};
        using T               = typename CONCRETE_SEQUENCE_T::value_type;
        static const size_t K = Debug::IsRunningUnderValgrind () ? 20 : 200;

        {
            // empty sequence - AtStart () and AtEnd () are both true
            CONCRETE_SEQUENCE_T s;
            auto                bi = s.MakeBidirectionalIterator ();
            auto                ri = s.MakeRandomAccessIterator ();
            EXPECT_TRUE (bi.AtEnd () and bi.AtStart ());
            EXPECT_TRUE (ri.AtEnd () and ri.AtStart ());
        }

        CONCRETE_SEQUENCE_T s;
        for (size_t i = 0; i < K; ++i) {
            s.Append (static_cast<T> (i));
        }

        {
            // forward traversal via BidirectionalIterator matches GetAt ()
            size_t idx = 0;
            for (auto bi = s.MakeBidirectionalIterator (); not bi.AtEnd (); ++bi, ++idx) {
                EXPECT_TRUE (EQUALS_COMPARER{}(*bi, s.GetAt (idx)));
            }
            EXPECT_TRUE (idx == K);
        }

        {
            // walk to the end, then all the way back with operator--, checking values as we go
            auto bi = s.MakeBidirectionalIterator ();
            EXPECT_TRUE (bi.AtStart ());
            for (size_t i = 0; i < K; ++i) {
                ++bi;
            }
            EXPECT_TRUE (bi.AtEnd ());
            for (size_t i = K; i > 0; --i) {
                EXPECT_TRUE (not bi.AtStart ());
                --bi;
                EXPECT_TRUE (EQUALS_COMPARER{}(*bi, s.GetAt (i - 1)));
            }
            EXPECT_TRUE (bi.AtStart ());
        }

        {
            // random access - operator[], operator+, difference, ordering
            auto ri = s.MakeRandomAccessIterator ();
            for (size_t i = 0; i < K; ++i) {
                EXPECT_TRUE (EQUALS_COMPARER{}(ri[static_cast<ptrdiff_t> (i)], s.GetAt (i)));
            }
            auto rMid = ri + static_cast<ptrdiff_t> (K / 2);
            EXPECT_TRUE (EQUALS_COMPARER{}(*rMid, s.GetAt (K / 2)));
            EXPECT_TRUE ((rMid - ri) == static_cast<ptrdiff_t> (K / 2));
            EXPECT_TRUE ((ri - rMid) == -static_cast<ptrdiff_t> (K / 2));
            EXPECT_TRUE (ri < rMid);
            EXPECT_TRUE (rMid > ri);

            auto rEnd = ri + static_cast<ptrdiff_t> (K);
            EXPECT_TRUE (rEnd.AtEnd ());
            EXPECT_TRUE ((rEnd - ri) == static_cast<ptrdiff_t> (K));
        }
    }
}

namespace {
    template <typename CONCRETE_SEQUENCE_TYPE, typename EQUALS_COMPARER>
    void SimpleSequenceTest_AllTestsWhichDontRequireComparer_For_Type_ ()
    {
        Debug::TraceContextBumper traceCtx{"{}::SimpleSequenceTest_AllTestsWhichDontRequireComparer_For_Type_ ()"};
        SimpleSequenceTest_5_RemoveAll_<CONCRETE_SEQUENCE_TYPE, EQUALS_COMPARER> ();
        SimpleSequenceTest_6_GetSetAt_<CONCRETE_SEQUENCE_TYPE, EQUALS_COMPARER> ();
        SimpleSequenceTest_9_Update_<CONCRETE_SEQUENCE_TYPE, EQUALS_COMPARER> ();
        SimpleSequenceTest_10_Remove_<CONCRETE_SEQUENCE_TYPE, EQUALS_COMPARER> ();
        SimpleSequenceTest_13_Initializers_<CONCRETE_SEQUENCE_TYPE, EQUALS_COMPARER> ();
        SimpleSequenceTest_16_IteratorOwnerRespectedOnCopy_<CONCRETE_SEQUENCE_TYPE> ();
        SimpleSequenceTest_17_BidiAndRandomAccessIterator_<CONCRETE_SEQUENCE_TYPE, EQUALS_COMPARER> ();
    }

    template <typename CONCRETE_SEQUENCE_TYPE, Common::IEqualsComparer<typename CONCRETE_SEQUENCE_TYPE::value_type> EQUALS_COMPARER>
    void SimpleSequenceTest_All_For_Type_ ()
    {
        Debug::TraceContextBumper traceCtx{"{}::SimpleSequenceTest_All_For_Type_ ()"};
        SimpleSequenceTest_AllTestsWhichDontRequireComparer_For_Type_<CONCRETE_SEQUENCE_TYPE, EQUALS_COMPARER> ();
        SimpleSequenceTest_1_<CONCRETE_SEQUENCE_TYPE, EQUALS_COMPARER> ();
        SimpleSequenceTest_2_Contains_<CONCRETE_SEQUENCE_TYPE, EQUALS_COMPARER> ();
        SimpleSequenceTest_4_Equals_<CONCRETE_SEQUENCE_TYPE, EQUALS_COMPARER> ();
        SimpleSequenceTest_7_IndexOf_<CONCRETE_SEQUENCE_TYPE, EQUALS_COMPARER> ();
        SimpleSequenceTest_8_InsertAppendPrepend_<CONCRETE_SEQUENCE_TYPE, EQUALS_COMPARER> ();
        SimpleSequenceTest_11_STLCompatWrappers_<CONCRETE_SEQUENCE_TYPE, EQUALS_COMPARER> ();
        SimpleSequenceTest_12_ToFromSTLVector_<CONCRETE_SEQUENCE_TYPE, EQUALS_COMPARER> ();
    }
}

namespace {
    GTEST_TEST (Foundation_Containers_Sequence, DEFAULT_FACTORY)
    {
        Debug::TraceContextBumper ctx{"{}::DEFAULT_FACTORY"};
        SimpleSequenceTest_All_For_Type_<Sequence<size_t>, equal_to<size_t>> ();
        SimpleSequenceTest_All_For_Type_<Sequence<OnlyCopyableMoveableAndTotallyOrdered>, COMPARE_OnlyCopyableMoveableAndTotallyOrdered> ();
        SimpleSequenceTest_AllTestsWhichDontRequireComparer_For_Type_<Sequence<OnlyCopyableMoveable>, COMPARE_OnlyCopyableMoveable> ();
        SimpleSequenceTest_All_For_Type_<Sequence<OnlyCopyableMoveable>, COMPARE_OnlyCopyableMoveable> ();
        SimpleSequenceTest_15_CompareForTypesWithCompare_<Sequence<size_t>> ();
    }
}

namespace {
    GTEST_TEST (Foundation_Containers_Sequence, Sequence_Array)
    {
        Debug::TraceContextBumper ctx{"{}::Sequence_Array"};
        SimpleSequenceTest_All_For_Type_<Sequence_Array<size_t>, equal_to<size_t>> ();
        SimpleSequenceTest_All_For_Type_<Sequence_Array<OnlyCopyableMoveableAndTotallyOrdered>, COMPARE_OnlyCopyableMoveableAndTotallyOrdered> ();
        SimpleSequenceTest_AllTestsWhichDontRequireComparer_For_Type_<Sequence_Array<OnlyCopyableMoveable>, COMPARE_OnlyCopyableMoveable> ();
        SimpleSequenceTest_All_For_Type_<Sequence_Array<OnlyCopyableMoveable>, COMPARE_OnlyCopyableMoveable> ();
        SimpleSequenceTest_15_CompareForTypesWithCompare_<Sequence_Array<size_t>> ();
    }
}

namespace {
    GTEST_TEST (Foundation_Containers_Sequence, Sequence_DoublyLinkedList)
    {
        Debug::TraceContextBumper ctx{"{}::Sequence_DoublyLinkedList"};
        SimpleSequenceTest_All_For_Type_<Sequence_DoublyLinkedList<size_t>, equal_to<size_t>> ();
        SimpleSequenceTest_All_For_Type_<Sequence_DoublyLinkedList<OnlyCopyableMoveableAndTotallyOrdered>, COMPARE_OnlyCopyableMoveableAndTotallyOrdered> ();
        SimpleSequenceTest_AllTestsWhichDontRequireComparer_For_Type_<Sequence_DoublyLinkedList<OnlyCopyableMoveable>, COMPARE_OnlyCopyableMoveable> ();
        SimpleSequenceTest_All_For_Type_<Sequence_DoublyLinkedList<OnlyCopyableMoveable>, COMPARE_OnlyCopyableMoveable> ();
        SimpleSequenceTest_15_CompareForTypesWithCompare_<Sequence_DoublyLinkedList<size_t>> ();
    }
}

namespace {
    GTEST_TEST (Foundation_Containers_Sequence, Sequence_LinkedList)
    {
        Debug::TraceContextBumper ctx{"{}::Sequence_LinkedList"};
        SimpleSequenceTest_All_For_Type_<Sequence_LinkedList<size_t>, equal_to<size_t>> ();
        SimpleSequenceTest_All_For_Type_<Sequence_LinkedList<OnlyCopyableMoveableAndTotallyOrdered>, COMPARE_OnlyCopyableMoveableAndTotallyOrdered> ();
        SimpleSequenceTest_AllTestsWhichDontRequireComparer_For_Type_<Sequence_LinkedList<OnlyCopyableMoveable>, COMPARE_OnlyCopyableMoveable> ();
        SimpleSequenceTest_All_For_Type_<Sequence_LinkedList<OnlyCopyableMoveable>, COMPARE_OnlyCopyableMoveable> ();
        SimpleSequenceTest_15_CompareForTypesWithCompare_<Sequence_LinkedList<size_t>> ();
    }
}

namespace {
    GTEST_TEST (Foundation_Containers_Sequence, Sequence_stdvector)
    {
        Debug::TraceContextBumper ctx{"{}::Sequence_stdvector"};
        SimpleSequenceTest_All_For_Type_<Sequence_stdvector<size_t>, equal_to<size_t>> ();
        SimpleSequenceTest_All_For_Type_<Sequence_stdvector<OnlyCopyableMoveableAndTotallyOrdered>, COMPARE_OnlyCopyableMoveableAndTotallyOrdered> ();
        SimpleSequenceTest_AllTestsWhichDontRequireComparer_For_Type_<Sequence_stdvector<OnlyCopyableMoveable>, COMPARE_OnlyCopyableMoveable> ();
        SimpleSequenceTest_All_For_Type_<Sequence_stdvector<OnlyCopyableMoveable>, COMPARE_OnlyCopyableMoveable> ();
        SimpleSequenceTest_15_CompareForTypesWithCompare_<Sequence_stdvector<size_t>> ();
    }
}

namespace {
    GTEST_TEST (Foundation_Containers_Sequence, SimpleSequenceTest_stdinitializer_complexType_)
    {
        Debug::TraceContextBumper ctx{"{}::SimpleSequenceTest_stdinitializer_complexType_"};
        using Characters::String;
        struct StructureFieldInfo_ {
            size_t     fOffset;
            type_index fTypeInfo;
            String     fSerializedFieldName;
            StructureFieldInfo_ (size_t fieldOffset = 0, type_index typeInfo = typeid (void), const String& serializedFieldName = {})
                : fOffset{fieldOffset}
                , fTypeInfo{typeInfo}
                , fSerializedFieldName{serializedFieldName}
            {
            }
        };
        Sequence<StructureFieldInfo_> t  = {StructureFieldInfo_{0, typeid (int), "fred"}};
        Sequence<StructureFieldInfo_> tt = t;
    }
}

namespace {
    GTEST_TEST (Foundation_Containers_Sequence, SequenceIndexing_)
    {
        Debug::TraceContextBumper ctx{"{}::SequenceIndexing_"};
        using namespace Characters;
        {
            Sequence<int> a;
            a += 1;
            [[maybe_unused]] int a0 = a[0];
            [[maybe_unused]] int a1 = a (0); // can use either
            EXPECT_EQ (a0, 1);
            EXPECT_EQ (a1, 1);
            // Will fail to compile
            //a[0]   = 3; --- @todo - @see and maybe use https://github.com/SophistSolutions/Stroika/issues/719 (STK-583) AssertDoesntCompile
            a (0) = 3; // updates only work using ()
            EXPECT_EQ (a (0), 3);
            EXPECT_EQ (a[0], 3);
        }
        {
            // Same test but with strings
            Sequence<String> a;
            a += "1";
            String                  a0 = a[0];
            [[maybe_unused]] String a1 = a (0); // can use either
            // Should fail to compile
            //a[0]   = "3"; --- @todo - @see and maybe use https://github.com/SophistSolutions/Stroika/issues/719 (STK-583) AssertDoesntCompile
            a (0) = "3"; // updates only work using ()
            EXPECT_EQ (a (0), "3");
            EXPECT_EQ (a[0], "3");
        }
        {
            Sequence<String> a;
            a += "1";
            String a0 = a[0];
            a (0)     = "3";
            EXPECT_TRUE (a[0].Contains ("3"));  // can call '.' methods on result of a[0]
            EXPECT_TRUE (a (0).Contains ("3")); // can call '.' methods on result of a(n)
        }
        {
            // https://github.com/SophistSolutions/Stroika/issues/1151 (STK-1024)
            // Not sure why - but cannot get 'Format' stuff working here - minor - but an issue
            Sequence<String> a;
            a += "1";
            DbgTrace ("a[0]={}"_f, a[0]);
            DbgTrace ("a[0]={}"_f, (String)a (0));
            auto ooo1 = a (0);
            auto oo   = Characters::ToString (move (ooo1));
            //DbgTrace ("a[0]={}"_f, a (0));    // one case didnt work!!! - https://github.com/SophistSolutions/Stroika/issues/1151 (STK-1024)
            Sequence<int> b;
            b += 1;
            DbgTrace ("b[0]={}"_f, b[0]);
            //DbgTrace ("b[0]={}"_f, b (0));    https://github.com/SophistSolutions/Stroika/issues/1151 (STK-1024) doesnt work on clang/macos
        }
    }
}

namespace {
    GTEST_TEST (Foundation_Containers_Sequence, ExampleCTORS_Tests_)
    {
        Debug::TraceContextBumper ctx{"{}::ExampleCompare_Tests_"};
        // From Sequence<> CTOR docs
        Collection<int> c;
        vector<int>     v;

        Sequence<int> s1 = {1, 2, 3};
        Sequence<int> s2 = s1;
        Sequence<int> s3{s1};
        Sequence<int> s4{s1.begin (), s1.end ()};
        Sequence<int> s5{c};
        Sequence<int> s6{v};
        Sequence<int> s7{v.begin (), v.end ()};
        Sequence<int> s8{move (s1)};
    }
}

namespace {
    GTEST_TEST (Foundation_Containers_Sequence, ExampleCompare_Tests_)
    {
        Debug::TraceContextBumper ctx{"{}::ExampleCompare_Tests_"};
        // From Sequence<> CTOR docs
        {
            Sequence<int> s1 = {1, 2, 3};
            Sequence<int> s2 = s1;
            if (s1 == s2) {
            }
            if (s1 != s2) {
            }
            if (s1 < s2) {
            }
            if (s1 <= s2) {
            }
        }
        {
            Sequence<int> s1 = {1, 2, 3};
            Sequence<int> s2 = {4, 5, 6};
            if (s1 == s2) {
                EXPECT_TRUE (false);
            }
            auto cmp = Common::DeclareEqualsComparer ([] (int l, int r) { return l % 3 == r % 3; });
            if (not Sequence<int>::EqualsComparer<decltype (cmp)>{cmp}(s1, s2)) {
                EXPECT_TRUE (false);
            }
        }
        {
            // a partially ordered T - a double, or a TimePointSeconds - orders its Sequence as a partial_ordering
            Sequence<double> a = {1.0, 2.0};
            Sequence<double> b = {1.0, 3.0};
            EXPECT_TRUE ((a <=> b) == partial_ordering::less);
            EXPECT_TRUE ((a <=> a) == partial_ordering::equivalent);
            EXPECT_TRUE ((Sequence<double>{1.0} <=> a) == partial_ordering::less); // a prefix
            Sequence<double> nan = {numeric_limits<double>::quiet_NaN ()};
            EXPECT_TRUE ((nan <=> nan) == partial_ordering::unordered);
            static_assert (three_way_comparable<Sequence<double>>);
        }
    }
}

namespace {
    GTEST_TEST (Foundation_Containers_Sequence, ExampleOrderBy_)
    {
        Debug::TraceContextBumper ctx{"{}::ExampleOrderBy_"};
        // From Sequence<> CTOR docs
        {
            Sequence<int> c{3, 5, 9, 38, 3, 5};
            EXPECT_EQ (c.OrderBy (), (Sequence<int>{3, 3, 5, 5, 9, 38}));
            EXPECT_TRUE (c.OrderBy ().IsOrderedBy ());
        }
        {
            Sequence<int> c{3, 5, 9, 38, 3, 5};
            auto          cmp = [] (int lhs, int rhs) -> bool { return lhs < rhs; };
            EXPECT_EQ (c.OrderBy (cmp), (Sequence<int>{3, 3, 5, 5, 9, 38}));
            EXPECT_TRUE (c.OrderBy (cmp).IsOrderedBy (cmp));
        }
        {
            // Sequence<T>::OrderBy () takes the same Execution::SequencePolicy as Iterable<T>::OrderBy ().
            // Every policy must produce the same answer - it is a stable sort either way.
            Sequence<int> c{3, 5, 9, 38, 3, 5};
            auto          cmp = [] (int lhs, int rhs) -> bool { return lhs < rhs; };
            EXPECT_EQ (c.OrderBy (cmp, Execution::SequencePolicy::eSequential), (Sequence<int>{3, 3, 5, 5, 9, 38}));
            EXPECT_EQ (c.OrderBy (cmp, Execution::SequencePolicy::eParallel), (Sequence<int>{3, 3, 5, 5, 9, 38}));
            EXPECT_EQ (c.OrderBy (cmp, Execution::SequencePolicy::eUnsequenced), (Sequence<int>{3, 3, 5, 5, 9, 38}));
            EXPECT_EQ (c.OrderBy (cmp, Execution::SequencePolicy::eParallelUnsequenced), (Sequence<int>{3, 3, 5, 5, 9, 38}));
            EXPECT_EQ (c.OrderBy (less<int>{}, Execution::SequencePolicy::eParallel), c.OrderBy ());
        }
    }
}

namespace {
    GTEST_TEST (Foundation_Containers_Sequence, Apply_EveryPolicyVisitsEachElementOnce_)
    {
        Debug::TraceContextBumper ctx{"{}::Apply_EveryPolicyVisitsEachElementOnce_"};
        // Enough elements that a parallel run splits them. The function shares its total only through a lock-free
        // atomic, as the unsequenced policies require (Execution::SequencePolicy)
        Sequence<int> c;
        for (int i = 1; i <= 10'000; ++i) {
            c += i;
        }
        for (Execution::SequencePolicy p : {Execution::SequencePolicy::eSequential, Execution::SequencePolicy::eParallel,
                                            Execution::SequencePolicy::eUnsequenced, Execution::SequencePolicy::eParallelUnsequenced}) {
            atomic<int> sum{0};
            c.Apply ([&sum] (int i) { sum += i; }, p);
            EXPECT_EQ (sum.load (), 50'005'000);
        }
    }
}

namespace {
    GTEST_TEST (Foundation_Containers_Sequence, BugWithWhereCallingAdd_)
    {
        Debug::TraceContextBumper ctx{"{}::BugWithWhereCallingAdd_"};
        using IO::Network::InternetAddress;
        Sequence<InternetAddress> s1;
        auto s2 = s1.Where ([] (InternetAddress i) { return i.GetAddressFamily () == InternetAddress::AddressFamily::V4; });
        EXPECT_EQ (s2.size (), 0u);
    }
}

namespace {
    GTEST_TEST (Foundation_Containers_Sequence, Sequence_Array_ArrayAPITests_)
    {
        Debug::TraceContextBumper ctx{"{}::Sequence_Array_ArrayAPITests_"};
        Sequence_Array<int>       a;
        a.reserve (3);
        EXPECT_EQ (a.capacity (), 3u);
        a.shrink_to_fit ();
        EXPECT_EQ (a.capacity (), 0u);
    }
}

namespace {
    GTEST_TEST (Foundation_Containers_Sequence, STLStyleInsertAtIterator_)
    {
        Debug::TraceContextBumper ctx{"{}::STLStyleInsertAtIterator_"};
        {
            // inserting at the end () sentinel appends. Note end () is a default_sentinel_t, so the Iterator<> it
            // converts to has a nullptr rep - there is no iterator rep to compute an index from
            Sequence<int> s;
            s.insert (s.end (), 1);
            EXPECT_EQ (s, (Sequence<int>{1}));
            s.insert (s.end (), 2);
            EXPECT_EQ (s, (Sequence<int>{1, 2}));
        }
        {
            // inserting at begin () prepends; inserting at an interior iterator inserts before that item
            Sequence<int> s{1, 2, 3};
            s.insert (s.begin (), 0);
            EXPECT_EQ (s, (Sequence<int>{0, 1, 2, 3}));
            auto i = s.begin ();
            ++i;
            ++i;
            s.insert (i, 99);
            EXPECT_EQ (s, (Sequence<int>{0, 1, 99, 2, 3}));
        }
        {
            // an iterator walked off the end also means append (unlike the end () sentinel, this one has a real rep)
            Sequence<int> s{1, 2};
            auto          i = s.begin ();
            while (not i.AtEnd ()) {
                ++i;
            }
            s.insert (i, 3);
            EXPECT_EQ (s, (Sequence<int>{1, 2, 3}));
        }
        {
            // the reason this overload exists: Mapping<>::As<> () does 'result.insert (result.end (), value)'
            Mapping<int, int> m;
            m.Add (1, 100);
            m.Add (2, 200);
            Sequence<pair<int, int>> s = m.As<Sequence<pair<int, int>>> ();
            EXPECT_EQ (s.size (), 2u);
            EXPECT_TRUE (s.Contains (pair<int, int>{1, 100}));
            EXPECT_TRUE (s.Contains (pair<int, int>{2, 200}));

            // and the KeyValuePair<> spelling, which is the example named in the Mapping<>::As<> () docs. Note this
            // takes the other branch of As_ (), since KeyValuePair<> is not convertible *to* pair<>
            using KVP        = Common::KeyValuePair<int, int>;
            Sequence<KVP> s2 = m.As<Sequence<KVP>> ();
            EXPECT_EQ (s2.size (), 2u);
            EXPECT_TRUE (s2.Contains (KVP{1, 100}));
            EXPECT_TRUE (s2.Contains (KVP{2, 200}));
        }
    }
}

namespace {
    GTEST_TEST (Foundation_Containers_Sequence, STLStyle_append_range_)
    {
        Debug::TraceContextBumper ctx{"{}::STLStyle_append_range_"};
        // append_range () is the STL-style spelling of AppendAll () - named for C++23's
        // vector::append_range (). It is a pure alias, so what these check is that it forwards faithfully:
        // same result as AppendAll () for every source shape, and appends rather than replacing.
        {
            Sequence<int> viaAlias{1, 2};
            Sequence<int> viaAppendAll{1, 2};
            viaAlias.append_range (vector<int>{3, 4, 5});
            viaAppendAll.AppendAll (vector<int>{3, 4, 5});
            EXPECT_EQ (viaAlias, (Sequence<int>{1, 2, 3, 4, 5}));
            EXPECT_EQ (viaAlias, viaAppendAll);
        }
        {
            // a Stroika source, and appending to an empty target
            Sequence<int> s;
            s.append_range (Sequence<int>{1, 2, 3});
            EXPECT_EQ (s, (Sequence<int>{1, 2, 3}));
        }
        {
            // a non-random-access source (list), since AppendAll takes any input iterator range
            Sequence<int> s{0};
            s.append_range (list<int>{7, 8});
            EXPECT_EQ (s, (Sequence<int>{0, 7, 8}));
        }
        {
            // appending nothing must leave the target alone
            Sequence<int> s{1, 2};
            s.append_range (vector<int>{});
            EXPECT_EQ (s, (Sequence<int>{1, 2}));
        }
        {
            // non-trivially-copyable T
            using Characters::String;
            Sequence<String> s{"a"};
            s.append_range (vector<String>{"b", "c"});
            EXPECT_EQ (s, (Sequence<String>{"a", "b", "c"}));
        }
    }
}

namespace {
    GTEST_TEST (Foundation_Containers_Sequence, CLEANUPS)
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