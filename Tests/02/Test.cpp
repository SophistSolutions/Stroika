/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
//  TEST    Foundation::Characters
#include "Stroika/Foundation/StroikaPreComp.h"

// first: before Characters/ToString.h, which defines Stroika's std::formatter, and every header below that includes it
#include "Stroika/Foundation/Containers/Sequence.h"

namespace FormatterWithoutToString_ {
    /*
     *  A translation unit with a container, but not ToString.h, has Stroika's std::formatter for it - declared, not defined, so
     *  formatting one there does not compile - never the formatting library's own, which would format it otherwise than every
     *  translation unit with ToString.h does (C++23's range formatter, say). Asked of a Sequence of a type nothing else in this
     *  file formats: the answer must not change below, where ToString.h defines the formatter.
     */
    struct Element_ {};
    using Stroika::Foundation::Containers::Sequence;
    template <typename T>
    concept IComplete_ = requires { sizeof (T); };
    static_assert (not IComplete_<qStroika_Foundation_Characters_FMT_PREFIX_::formatter<Sequence<Element_>, wchar_t>>);
    static_assert (not IComplete_<qStroika_Foundation_Characters_FMT_PREFIX_::formatter<Sequence<Element_>, char>>);
#if defined(__cpp_lib_format_ranges)
    static_assert (std::format_kind<Sequence<Element_>> == std::range_format::disabled);
#endif
#if qStroika_HasComponent_fmtlib and FMT_VERSION >= 110000
    static_assert (fmt::range_format_kind<Sequence<Element_>, char>::value == fmt::range_format::disabled);
#endif
}

#include <atomic>
#include <bit>
#include <charconv>
#include <cstdarg>
#include <iostream>
#include <random>
#include <sstream>
#include <thread>

#include "Stroika/Foundation/Characters/CString/Utilities.h"
#include "Stroika/Foundation/Characters/CharacterEncodingException.h"
#include "Stroika/Foundation/Characters/CodeCvt.h"
#include "Stroika/Foundation/Characters/Format.h"
#include "Stroika/Foundation/Characters/LineEndings.h"
#include "Stroika/Foundation/Characters/Number.h"
#include "Stroika/Foundation/Characters/RegularExpression.h"
#include "Stroika/Foundation/Characters/String.h"
#include "Stroika/Foundation/Characters/StringBuilder.h"
#include "Stroika/Foundation/Characters/ToString.h"
#include "Stroika/Foundation/Common/Locale.h"
#include "Stroika/Foundation/Containers/Common.h"
#include "Stroika/Foundation/Containers/Mapping.h"
#include "Stroika/Foundation/Containers/STL/Utilities.h"
#include "Stroika/Foundation/Containers/Sequence.h"
#include "Stroika/Foundation/Containers/Set.h"
#include "Stroika/Foundation/Debug/Assertions.h"
#include "Stroika/Foundation/Debug/Trace.h"
#include "Stroika/Foundation/Debug/Visualizations.h"
#include "Stroika/Foundation/Execution/Module.h"
#include "Stroika/Foundation/Memory/BLOB.h"
#include "Stroika/Foundation/Memory/StackBuffer.h"
#include "Stroika/Foundation/Time/Realtime.h"

// deprecated, and included only to test what they still offer - so their deprecated-file messages are not wanted here
#undef _DeprecatedFile_
#define _DeprecatedFile_(MESSAGE)
#include "Stroika/Foundation/Characters/FloatConversion.h"
#include "Stroika/Foundation/Characters/String2Int.h"

#include "Stroika/Frameworks/Test/TestHarness.h"

using namespace Stroika::Foundation;
using namespace Stroika::Foundation::Characters;
using namespace Stroika::Foundation::Characters::Number;
using namespace Stroika::Foundation::Characters::Concrete;

using namespace Stroika::Frameworks;

using Containers::Sequence;

using std::byte;

#define qPrintTimings 0

////tmphack while experimenting with new std format code - @todo move these tests to IO::Network tests
#include "Stroika/Foundation/IO/Network/CIDR.h"
#include "Stroika/Foundation/IO/Network/URI.h"

#if qStroika_HasComponent_googletest
/**
 * TODO:
 *
 *      (o) Must write ASAP a performance comparison suite for String class as part of string automated test.
 *          Print a table of results (X/Y – wstring versus String (maybe versus other string types?)).
 *          Compare inserting into start of vector<STRINGTYPE> - to test copying.
 */

namespace {
    namespace SampleUNICODE_ {

        namespace RawConstants_ {

            namespace Heb1_ {
                // שלום
                constexpr char8_t  k8_[]    = u8"\u1513\u1500\u1493\u1501";
                constexpr char16_t k16_[]   = u"\u1513\u1500\u1493\u1501";
                constexpr char32_t k32_[]   = U"\u1513\u1500\u1493\u1501";
                constexpr wchar_t  kWide_[] = L"\u1513\u1500\u1493\u1501";
            }
        }
    }
}

namespace {
    /*
     * Test of STATIC FILE SCOPE INITIALIZATION
     *
     *      Really a test - but not a numbered test because this has to be done at file scope.
     *      Assure that static construction (file scope) works OK
     *
     *  \note   This code ATTEMPTS to detect inter-obj module problems with the file scope string objects. But its not perfect,
     *          and depends a bit on luck and undefined linker behavior. However, since we test on many platforms, the hope is
     *          that IF this code is problematic, it will fail on at least one platform.
     */
    String s_TestEmptyString_;
    String s_TestStringInit_{"my very good test"};
    String s_TestStringConstantInit_{String::FromStringConstant (L"my very very good test")};
    String s_TestStringAssignInit_{s_TestStringInit_};

    struct RunTest_VerifyStatics_ {
        RunTest_VerifyStatics_ ()
        {
            EXPECT_TRUE (s_TestEmptyString_.empty ());
            EXPECT_TRUE (s_TestStringInit_ == "my very good test");
            EXPECT_TRUE (s_TestStringConstantInit_ == "my very very good test");
            EXPECT_TRUE (s_TestStringAssignInit_ == s_TestStringInit_);
        }
    } _s_RunTest_VerifyStaticAssigns_;
}

namespace {
    unsigned ipow (unsigned n, unsigned toPow)
    {
        // quick hack since pow didnt seem to do what I want - just blindly
        // multiply and don't worry about overflow...
        unsigned result = 1;
        while (toPow-- != 0) {
            result *= n;
        }
        return (result);
    }
}

namespace {
    namespace Test2Helpers_ {
#if qStroika_Foundation_Debug_AssertionsChecked
        const int kLoopEnd = 1000;
#else
        const int kLoopEnd = 2000;
#endif

        void StressTest1_ (String big)
        {
            StringBuilder bigger = big;
            for (size_t j = 1; j <= kLoopEnd / 50; j++) {
                StringBuilder a = "a"_k;
                for (size_t i = 0; i <= kLoopEnd; ++i) {
                    bigger += a;
                    EXPECT_TRUE ((bigger.size () - 1) == i);
                    EXPECT_TRUE (bigger[i] == 'a');
                }
                bigger.clear ();
            }

            String s1 = "test strings";
            for (int i = 1; i <= kLoopEnd; ++i) {
                bigger += s1;
                EXPECT_TRUE (bigger.size () == s1.size () * i);
            }
        }
        void StressTest2_ (String big)
        {
            String s1 = "test strings";
            for (int i = 1; i <= kLoopEnd; ++i) {
                big = big + s1;
                EXPECT_TRUE (big.size () == s1.size () * i);
            }
        }
        void StressTestStrings ()
        {
#if qPrintTimings
            cout << "Stress testing strings..." << endl;
            Time::TimePointSeconds t = Time::GetTickCount ();
#endif

            {
                String s ("");
                StressTest1_ (s);
            }

#if qPrintTimings
            t = Time::GetTickCount () - t;
            cout << "finished Stress testing strings += ... time elapsed = " << t << endl;
            t = Time::GetTickCount ();
#endif

            {
                String s ("");
                StressTest2_ (s);
            }

#if qPrintTimings
            t = Time::GetTickCount () - t;
            cout << "finished Stress testing strings + ... time elapsed = " << t << endl;
#endif
        }
    }
}

namespace {
    void Test2_Helper_ (String& s1, String& s2)
    {
        EXPECT_TRUE (s1.size () == 12);
        EXPECT_TRUE (String{s1}.size () == 12);
        EXPECT_TRUE (s1 == s2);
        EXPECT_TRUE (!(s1 != s2));
        EXPECT_TRUE (s1 + s1 == s2 + s2);
        EXPECT_TRUE ((s1 + s1).size () == s1.size () * 2);
        EXPECT_TRUE (s1[2] == 's');
        EXPECT_TRUE ('s' == s1[2].GetCharacterCode ());
        EXPECT_TRUE (s1.size () == 12);

        StringBuilder s3;
        s3 += s1;
        s3 += s2;

        s1 = (s1 + "\n");
        EXPECT_EQ (s1.size (), 13u);
    }

}

namespace {
    GTEST_TEST (Foundation_Characters, Test1)
    {
        Debug::TraceContextBumper ctx{"Test1_"};
        /*
         * Some simple tests to start off with.
         */
        {
            EXPECT_TRUE (String{"a"}.length () == 1);
            EXPECT_TRUE (String{String{"fred"} + String{"joe"}}.size () == 7);

            EXPECT_TRUE (String{"fred"} + String{"joe"} == String{"fredjoe"});

            {
                String s1 = String{"test strings"};
                String s2 = String{"test strings"};
                Test2_Helper_ (s1, s2);
            }

            {
                String s1{"test strings"};
                String s2{"test strings"};

                EXPECT_TRUE (Character{'a'} == 'a');

                Test2_Helper_ (s1, s2);
            }

            {
                String s1 = String::FromStringConstant (L"test strings");
                String s2 = String::FromStringConstant ("test strings");
                Test2_Helper_ (s1, s2);
            }
        }
    }
}

namespace {
    GTEST_TEST (Foundation_Characters, Test2_)
    {
        Debug::TraceContextBumper ctx{"Test2_"};
        Test2Helpers_::StressTestStrings ();
    }
}

namespace {
    GTEST_TEST (Foundation_Characters, Test3_)
    {
        Debug::TraceContextBumper ctx{"Test3_"};
        StringBuilder             t1;
        String                    t2 = t1;
        String                    t3 = "a";
        String                    t4 = "a";

        EXPECT_EQ (t1, "");
        EXPECT_EQ (t1, String{});
        EXPECT_TRUE (t1 == String{""});
        EXPECT_TRUE (t1 == t2);
        EXPECT_TRUE (t3 == "a");
        EXPECT_TRUE (t3 == String{"a"});
        EXPECT_TRUE (t4 == "a");
        DISABLE_COMPILER_CLANG_WARNING_START ("clang diagnostic ignored \"-Wself-assign-overloaded\""); // explicitly assigning value of variable of type 'Stroika::Foundation::Characters::String' to itself
        t1 = t1;
        DISABLE_COMPILER_CLANG_WARNING_END ("clang diagnostic ignored \"-Wself-assign-overloaded\"");
        EXPECT_TRUE (t1 == "");

        t1 += 'F';
        t1 += 'r';
        t1 += 'e';
        t1 += 'd';
        t1 += " Flintstone";
        EXPECT_EQ (t1, "Fred Flintstone");
        EXPECT_EQ (String{"Fred Flintstone"}, t1);
        EXPECT_EQ (String{"Fred Flintstone"}, t1);
        EXPECT_EQ (t1, String{"Fred Flintstone"});
        EXPECT_TRUE (t2 != "Fred Flintstone");
        EXPECT_TRUE (String{"Fred Flintstone"} != t2);
        EXPECT_TRUE (String{"Fred Flintstone"} != t2);
        EXPECT_TRUE (t2 != String{L"Fred Flintstone"});

        EXPECT_EQ (t1.size (), 15u);
        t1.erase (4);
        EXPECT_EQ (t1.size (), 4u);
        EXPECT_EQ (t1, "Fred");

        EXPECT_EQ (t1[0], 'F');
        EXPECT_EQ (t1[1], 'r');
        EXPECT_EQ (t1[2], 'e');
        EXPECT_EQ (t1[3], 'd');

        String a[10];
        EXPECT_EQ (a[2], "");
        a[3] = "Fred";
        EXPECT_EQ (a[3], "Fred");
        EXPECT_TRUE (a[2] != "Fred");
    }
}

namespace {
    GTEST_TEST (Foundation_Characters, Test4_)
    {
        Debug::TraceContextBumper ctx{"Test4_"};
        const wchar_t             frobaz[] = L"abc";

        StringBuilder t1;
        String        t3 = "a";
        StringBuilder t5 = String{frobaz};
        String*       t6 = new String{"xyz"};
        delete (t6);

        t5 = t1;
        t1 = t5;
        DISABLE_COMPILER_CLANG_WARNING_START ("clang diagnostic ignored \"-Wself-assign-overloaded\""); // explicitly assigning value of variable of type 'Stroika::Foundation::Characters::String' to itself
        t1 = t1;
        DISABLE_COMPILER_CLANG_WARNING_END ("clang diagnostic ignored \"-Wself-assign-overloaded\"");
        EXPECT_TRUE (t1 == "");
        EXPECT_TRUE (t5 == "");

        t1 += 'F';
        t1 += 'r';
        t1 += 'e';
        t1 += 'd';
        t1 += " Flintstone";
        EXPECT_TRUE (t1 == "Fred Flintstone");
        t5 = t1.As<String> ().SubString (5, 5 + 10);
        EXPECT_TRUE (t5 == "Flintstone");
        EXPECT_TRUE (not t5.As<String> ().Find ("STONE").has_value ());
        EXPECT_TRUE (not t5.As<String> ().Contains ("SToNE"));
        EXPECT_TRUE (t5.As<String> ().Find ("STONE", eCaseInsensitive) == 5u);
        EXPECT_TRUE (t5.As<String> ().Contains ("SToNE", eCaseInsensitive));

        t1.erase (4);
        EXPECT_TRUE (t1.length () == 4);

        t5 = t1;
        t5.SetAt ('f', 0);
        t5.SetAt ('R', 1);
        t5.SetAt ('E', 2);
        t5.SetAt ('D', 3);

        EXPECT_TRUE (t5[0] == 'f');
        EXPECT_TRUE (t5[1] == 'R');
        EXPECT_TRUE (t5[2] == 'E');
        EXPECT_TRUE (t5[3] == 'D');
        String t5s = t5.As<String> ();
        EXPECT_TRUE (t5s.Find ('f') == 0u);
        EXPECT_TRUE (t5s.Find ("f") == 0u);
        EXPECT_TRUE (t5s.Find ("fR") == 0u);
        EXPECT_TRUE (t5s.Find ("fRE") == 0u);
        EXPECT_TRUE (t5s.Find ("fRED") == 0u);
        EXPECT_TRUE (not t5s.Find ("fRD").has_value ());
        EXPECT_TRUE (t5s.Find ('R') == 1u);
        EXPECT_TRUE (t5s.Find ('E') == 2u);
        EXPECT_TRUE (t5s.Find ('D') == 3u);
        EXPECT_TRUE (t5s.Find ("D") == 3u);

        EXPECT_TRUE (t5s.RFind ('f') == 0u);
        EXPECT_TRUE (t5s.RFind ('R') == 1u);
        EXPECT_TRUE (t5s.RFind ('E') == 2u);
        EXPECT_TRUE (t5s.RFind ('D') == 3u);
        EXPECT_TRUE (t5s.RFind ("D") == 3u);
        EXPECT_TRUE (t5s.RFind ("ED") == 2u);
        EXPECT_TRUE (t5s.RFind ("RED") == 1u);
        EXPECT_TRUE (t5s.RFind ("fRED") == 0u);
        EXPECT_TRUE (not t5s.RFind ("fr").has_value ());
        EXPECT_TRUE (t5s.RFind ("f") == 0u);

        t5.SetAt ('D', 0);
        t5.SetAt ('D', 1);
        t5.SetAt ('D', 2);
        t5.SetAt ('D', 3);
        t5s = t5.As<String> ();
        EXPECT_TRUE (t5s.Find ('D') == 0u);
        EXPECT_TRUE (t5s.Find ("D") == 0u);
        EXPECT_TRUE (t5s.RFind ('D') == 3u);
        EXPECT_TRUE (t5s.RFind ("D") == 3u);

        EXPECT_TRUE (not t5s.Find ('f').has_value ());
        EXPECT_TRUE (not t5s.Find ("f").has_value ());
        EXPECT_TRUE (not t5s.RFind ('f').has_value ());
        EXPECT_TRUE (not t5s.RFind ("f").has_value ());

        EXPECT_TRUE (t5s[0] == 'D');
        EXPECT_TRUE (t5s[1] == 'D');
        EXPECT_TRUE (t5s[2] == 'D');
        EXPECT_TRUE (t5s[3] == 'D');
    }
}

namespace {
    GTEST_TEST (Foundation_Characters, Test5_)
    {
        Debug::TraceContextBumper ctx{"Test5_"};
        String                    arr[100];
        arr[3] = "fred";
        EXPECT_TRUE (arr[3] == "fred");
        String* l = new String[100];
        l[3]      = "FRED";
        EXPECT_TRUE (l[3] == "FRED");
        EXPECT_TRUE (l[99] == "");
        delete[] (l);
        size_t nSlots = 100;
        l             = new String[size_t (nSlots)];
        delete[] (l);
    }
}

namespace {
    namespace Test6_PRIVATE_ {
        template <typename STRING>
        STRING Test6_Helper_ (const STRING& a, int depth)
        {
            STRING b = a;
            b        = b + a;
            if (depth > 0) {
                b = Test6_Helper_<STRING> (b, depth - 1) + Test6_Helper_<STRING> (b, depth - 1);
            }
            return (b);
        }
        template <typename STRING>
        void Test6_Helper_ ([[maybe_unused]] const char* testMessage)
        {
            Debug::TraceContextBumper ctx{"Test6_Helper_"};
#if qPrintTimings
            constexpr int kRecurseDepth = 10;
#else
#ifdef __arm__
            constexpr bool kArm_ = true;
#else
            constexpr bool kArm_ = false;
#endif
            constexpr int kRecurseDepth = (kArm_ and Debug::kBuiltWithAddressSanitizer) ? 7 : 8; // reduction only needed with sanitizer on rasberrypi
#endif
            STRING testString = L"some dump test";
#if qPrintTimings
            cout << "\tTYPE=" << testMessage << ": Recursive build test with depth " << kRecurseDepth << endl;
            Time::TimePointSeconds t = Time::GetTickCount ();
#endif

            STRING s = Test6_Helper_<STRING> (testString, kRecurseDepth); // returns length 114688 for depth 6
            EXPECT_TRUE (s.length () == (ipow (4, kRecurseDepth) * 2 * testString.length ()));

#if qPrintTimings
            t = Time::GetTickCount () - t;
            cout << "\tfinished Recursive build test. Time elapsed = " << t << " length = " << s.length () << endl;
#endif
        }
    }
    GTEST_TEST (Foundation_Characters, Test6_)
    {
        using namespace Test6_PRIVATE_;
        Debug::TraceContextBumper ctx{"Test6_"};
        Test6_Helper_<String> ("Characters::String");
        Test6_Helper_<wstring> ("std::wstring");
    }
}

namespace {
    GTEST_TEST (Foundation_Characters, Comparisons_)
    {
        Debug::TraceContextBumper ctx{"Comparisons_"};
        EXPECT_TRUE (String{"1"} <= String{"1"});
        EXPECT_TRUE ("1" <= String{"1"});
        EXPECT_TRUE (String{"1"} <= "1");
        EXPECT_TRUE (String{"1"} <= String{"10"});
        EXPECT_TRUE (not(String{"1"} > String{"10"}));
        EXPECT_TRUE (not(String{"1"} > String{"10"}));
        EXPECT_TRUE (not(String{"1"} >= String{"10"}));
        EXPECT_TRUE (String{"1"} < String{"10"});

        EXPECT_TRUE (String{"20"} > String{"11"});
        EXPECT_TRUE (String{"20"} >= String{"11"});
        EXPECT_TRUE (not(String{"20"} < String{"11"}));
        EXPECT_TRUE (not(String{"20"} <= String{"11"}));
        EXPECT_TRUE (String{"11"} < String{"20"});
        EXPECT_TRUE (String{"11"} <= String{"20"});
        EXPECT_TRUE (not(String{"11"} > String{"20"}));
        EXPECT_TRUE (not(String{"11"} >= String{"20"}));

        EXPECT_TRUE (String{"aac"} > String{"aab"});
        EXPECT_TRUE (String{"aac"} >= String{"aab"});
        EXPECT_TRUE (not(String{"aac"} < String{"aab"}));
        EXPECT_TRUE (not(String{"aac"} <= String{"aab"}));

        EXPECT_TRUE (String{"apple"} < String{"apples"});
        EXPECT_TRUE (String{"apple"} <= String{"apples"});
        EXPECT_TRUE (not(String{"apple"} > String{"apples"}));
        EXPECT_TRUE (not(String{"apple"} >= String{"apples"}));
    }
}

namespace {
    GTEST_TEST (Foundation_Characters, StringConstants_)
    {
        Debug::TraceContextBumper ctx{"StringConstants_"};
        {
            String test = "abc123";
            EXPECT_EQ (test, "abc123"_k);
            EXPECT_EQ (test, u8"abc123"_k);
            EXPECT_EQ (test, u"abc123"_k);
            EXPECT_EQ (test, U"abc123"_k);
            EXPECT_EQ (test, L"abc123"_k);
            EXPECT_EQ (test, u8"abc123"sv);
            EXPECT_EQ (test, u"abc123"sv);
            EXPECT_EQ (test, U"abc123"sv);
            EXPECT_EQ (test, L"abc123"sv);
        }
        {
            StringBuilder s = String::FromStringConstant ("fred");
            EXPECT_EQ (s[0], 'f');
            s.erase (3);
            EXPECT_EQ (s[0], 'f');
            EXPECT_EQ (s.size (), 3u);
            EXPECT_EQ (s, "fre");
            s += "x";
            EXPECT_EQ (s.size (), 4u);
            EXPECT_EQ (s[3], 'x');
            EXPECT_EQ (s, "frex");
            s.InsertAt ('x', 2);
            EXPECT_EQ (s, "frxex");
        }
    }
}

namespace {
    GTEST_TEST (Foundation_Characters, StringBuilderAppend_)
    {
        auto DoTest1 = [] (String s) {
            StringBuilder    t1 = s;
            constexpr size_t kMaxCount_{100}; // NOTE - see https://github.com/SophistSolutions/Stroika/issues/1128 (STK-996)
            for (size_t i = 0; i < kMaxCount_; ++i) {
                t1 += L"X";
            }
            String t2 = t1;
            if (t1 != t2) {
                EXPECT_TRUE (false);
            }
        };
        Debug::TraceContextBumper ctx{"StringBuilderAppend_"};
        DoTest1 ("Hello");
    }
}

namespace {
    GTEST_TEST (Foundation_Characters, ConvertToFromSTDStrings_)
    {
        Debug::TraceContextBumper ctx{"ConvertToFromSTDStrings_"};
        const wstring             kT1 = L"abcdefh124123985213129314234";
        String                    t1  = kT1;
        EXPECT_EQ (t1.As<wstring> (), kT1);
        EXPECT_EQ (t1, kT1);
        {
            // a String made from a view of a buffer copies its characters - so it does not change when the buffer does
            string       buf{"abc"};
            u16string    buf16{u"abc"};
            wstring      bufW{L"abc"};
            const String s{string_view{buf}};
            const String s16{u16string_view{buf16}};
            const String sW{wstring_view{bufW}};
            buf[0]   = 'x';
            buf16[0] = u'x';
            bufW[0]  = L'x';
            EXPECT_EQ (s, "abc");
            EXPECT_EQ (s16, "abc");
            EXPECT_EQ (sW, "abc");
        }
        {
            // but a string literal's characters - in the program's read-only image - are shared, not copied (where Stroika can
            // tell: @see Execution::IsAddressReadOnlyApplicationLifetime); a writable buffer's never are, wherever it is
            constexpr string_view kLiteral       = "abc literal"sv;
            static const char     kStaticConst[] = "abc static const";
            static char           sWritable[]    = "abc writable static";
            char                  onStack[]      = "abc on the stack";
            sWritable[0]                         = 'a'; // as it was, if this test runs again
            const String l{kLiteral};
            const String c{string_view{kStaticConst}};
            const String w{string_view{sWritable}};
            const String st{string_view{onStack}};
            sWritable[0] = 'x';
            onStack[0]   = 'x';
            EXPECT_EQ (w, "abc writable static");
            EXPECT_EQ (st, "abc on the stack");
            if (Execution::IsAddressReadOnlyApplicationLifetime (as_bytes (span{kLiteral})) != nullopt) { // where Stroika can tell
                EXPECT_EQ (l.GetPeekSpanData<ASCII> ().fAscii.data (), kLiteral.data ());
                EXPECT_EQ (c.GetPeekSpanData<ASCII> ().fAscii.data (), kStaticConst);
            }
        }
    }
}

namespace {
    GTEST_TEST (Foundation_Characters, Trim_)
    {
        Debug::TraceContextBumper ctx{"Trim_"};
        const String              kT1 = "  abc";
        EXPECT_EQ (kT1.RTrim (), kT1);
        EXPECT_EQ (kT1.LTrim (), kT1.Trim ());
        EXPECT_EQ (kT1.Trim (), "abc");
        EXPECT_EQ (String{" abc "}.Trim (), "abc");

        EXPECT_EQ (kT1.Trim ([] (Character c) -> bool { return c.IsAlphabetic (); }), "  ");
        EXPECT_EQ (String{"/\n"}.Trim (), "/");
    }
}

namespace {
    GTEST_TEST (Foundation_Characters, IsWhitespace_)
    {
        Debug::TraceContextBumper ctx{"IsWhitespace_"};
        // exactly the set documented for Character::IsWhitespace - ISO 30112's list, less U+180E
        const vector<unsigned int> kExpected{0x09,   0x0A,   0x0B,   0x0C,   0x0D,   0x20,   0x1680, 0x2000, 0x2001, 0x2002, 0x2003,
                                             0x2004, 0x2005, 0x2006, 0x2008, 0x2009, 0x200A, 0x2028, 0x2029, 0x205F, 0x3000};
        vector<unsigned int>       found;
        for (char32_t c = 0; c <= 0x10FFFF; ++c) {
            if ((c < 0xD800 or c > 0xDFFF) and Character{c}.IsWhitespace ()) {
                found.push_back (static_cast<unsigned int> (c));
            }
        }
        EXPECT_EQ (found, kExpected);
        // a no-break space is deliberately not whitespace - it is there to keep the text on either side together
        EXPECT_EQ (String{U"10\u00A0km 5"}.Tokenize ().size (), 2u);
    }
}

namespace {
    GTEST_TEST (Foundation_Characters, CodePageConverter_)
    {
        Debug::TraceContextBumper ctx{"CodePageConverter_"};
        wstring                   w = L"<PHRMode";
        using namespace Characters;
        using namespace Memory;
        EXPECT_EQ ((CodeCvt<wchar_t>{WellKnownCodePages::kUTF8}.String2Bytes<string> (span{w})), "<PHRMode");
    }
}

namespace {
    GTEST_TEST (Foundation_Characters, ToLowerUpper_)
    {
        Debug::TraceContextBumper ctx{"ToLowerUpper_"};
        String                    w = "Lewis";
        EXPECT_EQ (w.ToLowerCase (), "lewis");
        EXPECT_EQ (w.ToUpperCase (), "LEWIS");
        EXPECT_EQ (w, "Lewis");
    }
}

namespace {
    GTEST_TEST (Foundation_Characters, StripAll_)
    {
        Debug::TraceContextBumper ctx{"StripAll_"};
        String                    w = "Le wis";
        EXPECT_EQ (w.StripAll ([] (Character c) -> bool { return c.IsWhitespace (); }), "Lewis");

        w = "This is a very good test    ";
        EXPECT_EQ (w.StripAll ([] (Character c) -> bool { return c.IsWhitespace (); }), "Thisisaverygoodtest");
    }
}

namespace {
    GTEST_TEST (Foundation_Characters, Format_)
    {
        Debug::TraceContextBumper ctx{"Format_"};
        EXPECT_TRUE (CString::Format ("%d", 123) == "123");
        EXPECT_TRUE (CString::Format ("%s", "123") == "123");

        // SUBTLE - this would FAIL with vsnprintf on gcc -- See docs in Header for
        // Format string
        EXPECT_TRUE (CString::Format (L"%s", L"123") == L"123");
        EXPECT_EQ (Format ("{}"_f, L"123"), L"123");

        DbgTrace ("{:20}"_f, L"123");
        EXPECT_EQ (Format ("{:>20}"_f, L"123"), "                 123");
        EXPECT_EQ (Format ("{:.20}"_f, L"123"), "123");

        for (size_t i = 1; i < 1000; ++i) {
            EXPECT_EQ (Format ("{:{}}"_f, L"x", i).length (), i); // dynamic width
        }
        EXPECT_EQ ("{}.{}{}{}"_f(1, 0, L"a", L"1x"), "1.0a1x"); // 2 conseq %s%s POSIX bug fixed 2014-01-22
        {
            // a FormatString<char> keeps its own, widened, copy - and a copy of one, or one assigned another, a copy of its own
            const FormatString<char> b{"b={}"sv};
            FormatString<char>       a{"a={}"sv};
            a = b;
            EXPECT_NE (a.get ().data (), b.get ().data ());
            EXPECT_EQ (a (1), "b=1");
            const FormatString<char> c{b};
            EXPECT_NE (c.get ().data (), b.get ().data ());
        }
        {
            // "..."_f is a FormatLiteral, a constant: a narrow one is widened at compile time, not each time it runs (and its
            // arguments are checked against it at compile time - a mismatch does not compile)
            constexpr auto kNarrow = "n={}"_f;
            constexpr auto kWide   = L"w={}"_f;
            static_assert (kNarrow.get () == L"n={}"sv);
            static_assert (kWide.get () == L"w={}"sv);
            static_assert (IFormatLiteral<decltype (kNarrow)> and not IFormatLiteral<FormatString<wchar_t>>);
            EXPECT_EQ (kNarrow (1), "n=1");
            EXPECT_EQ (Format (kWide, 2), "w=2");
            // and still a FormatString, for code taking one: a FormatString<wchar_t>, or - by conversion - a FormatString<char>
            const FormatString<wchar_t>& w = kNarrow;
            EXPECT_EQ (w (3), "n=3");
            const FormatString<char> n = "c={}"_f;
            EXPECT_EQ (n (4), "c=4");
        }
    }
}

namespace {
    namespace TestFIND_Private_ {
        void Test17_Find_ ()
        {
            EXPECT_TRUE (String{"abc"}.Find ("b") == 1u);
            EXPECT_TRUE (not String{"abc"}.Find ("x").has_value ());
            EXPECT_TRUE (not String{"abc"}.Find ("b", 2).has_value ());
        }
        void Test17_FindEach_ ()
        {
            {
                EXPECT_EQ (String{"abc"}.FindEach ("b"), Containers::Sequence<size_t> ({1}));
            }
            EXPECT_EQ (String{"01-23-45-67-89"}.FindEach ("-"), Containers::Sequence<size_t> ({2, 5, 8, 11}));
            EXPECT_EQ (String{"AAAA"}.FindEach ("AA"), Containers::Sequence<size_t> ({0, 2}));
            EXPECT_EQ (String{"abc"}.FindEach (""), Containers::Sequence<size_t>{}); // an empty string: nothing found
            EXPECT_EQ (String{}.FindEach (""), Containers::Sequence<size_t>{});
        }
        void Test17_ReplaceAll_ ()
        {
            EXPECT_EQ (String{"01-23-45-67-89"}.ReplaceAll ("-", ""), "0123456789");
            EXPECT_EQ (String{"01-23-45-67-89"}.ReplaceAll ("-", "x"), "01x23x45x67x89");
            EXPECT_EQ (String{"01-23-45-67-89"}.ReplaceAll ("-", "--"), "01--23--45--67--89");
        }
        void Test17_Replace_ ()
        {
            EXPECT_EQ (String{u8"abc"}.Replace (1, 2, "B"), "aBc");
        }
        void Test17_RegExpMatch_ ()
        {
            {
                for (String i : Sequence<String>{"01-23-45-67-89", "", "a"}) {
                    EXPECT_TRUE (not i.Matches (RegularExpression::kNONE));
                    EXPECT_TRUE (i.Matches (RegularExpression::kAny));
                }
            }
            {
                // Test from String::Match () docs
                static const RegularExpression kSonosRE_{"([0-9.:]*)( - .*)"_RegEx};
                static const String            kTestStr_{"192.168.244.104 - Sonos Play:5"};
                EXPECT_TRUE (kTestStr_.Matches (kSonosRE_));
                optional<String> match1;
                EXPECT_TRUE (kTestStr_.Matches (kSonosRE_, &match1) and match1 == "192.168.244.104");
                DbgTrace ("1={}"_f, kTestStr_.Matches<1> (kSonosRE_));
                DbgTrace ("2={}"_f, kTestStr_.Matches<2> (kSonosRE_));
                EXPECT_EQ (kTestStr_.Matches<1> (kSonosRE_), make_tuple ("192.168.244.104"_k));
                EXPECT_EQ (kTestStr_.Matches<2> (kSonosRE_), make_tuple ("192.168.244.104"_k, " - Sonos Play:5"_k));
                optional<String> match2;
                EXPECT_TRUE (kTestStr_.Matches (kSonosRE_, &match1, &match2) and match1 == "192.168.244.104" and match2 == " - Sonos Play:5");
            }
            {
                // a group that took no part in the match gives "" (not nullopt)
                optional<String> a;
                optional<String> b;
                EXPECT_TRUE (String{"b"}.Matches ("(a)|(b)"_RegEx, &a, &b) and a == "" and b == "b");
                EXPECT_EQ (String{"b"}.Matches<2> ("(a)|(b)"_RegEx), make_tuple (""_k, "b"_k));
            }
            {
                String processRunnerOutput = "Praat 6.4.23 (October 27 2024)"sv;
                String version;
                EXPECT_EQ ((processRunnerOutput.Matches ("(\\w+)\\s([\\w\\.]+).*"_RegEx, nullptr, &version) ? version : "???"sv), "6.4.23");
            }
            {
                String           processRunnerOutput = "Praat 6.4.23 (October 27 2024)";
                optional<String> version;
                EXPECT_EQ ((processRunnerOutput.Matches ("(\\w+)\\s([\\w\\.]+).*"_RegEx, nullptr, &version) ? *version : "???"sv),
                           "6.4.23");
            }
        }
        void Test17_RegExp_Search_ ()
        {
            {
                RegularExpression regExp{"abc"};
                String            testStr2Search = String{"abc"};
                EXPECT_EQ (testStr2Search.FindEach (regExp).size (), 1u);
                EXPECT_EQ (testStr2Search.FindEach (regExp)[0], (pair<size_t, size_t>{0, 3}));
            }
            {
                // FindEach: every match, left to right, each the full match's {start, end} - so SubString (start, end) is its text
                const String                   kS_{"a1b22c333"};
                Sequence<pair<size_t, size_t>> found = kS_.FindEach ("[0-9]+"_RegEx);
                EXPECT_EQ (found, (Sequence<pair<size_t, size_t>>{{1, 2}, {3, 5}, {6, 9}}));
                auto text = [&] (pair<size_t, size_t> i) { return kS_.SubString (i.first, i.second); };
                EXPECT_EQ (found.Map<Sequence<String>> (text), (Sequence<String>{"1", "22", "333"}));
                // the full matches only - none of their groups
                EXPECT_EQ (String{"a=b, cc=dd"}.FindEach ("(\\w+)=(\\w+)"_RegEx), (Sequence<pair<size_t, size_t>>{{0, 3}, {5, 10}}));
                // empty matches skipped: "x*" matches "" at 0, 3 and 4 too
                EXPECT_EQ (String{"axxb"}.FindEach ("x*"_RegEx), (Sequence<pair<size_t, size_t>>{{1, 3}}));
                // ... which FindEachString (and FindEachMatch) keep
                EXPECT_EQ (String{"axxb"}.FindEachString ("x*"_RegEx), (Sequence<String>{"", "xx", "", ""}));
            }
            {
                // a group that took no part in the match: its text "", no position
                Sequence<RegularExpressionMatch> m = String{"b"}.FindEachMatch ("(a)|(b)"_RegEx);
                ASSERT_EQ (m.size (), 1u);
                EXPECT_EQ (m[0].GetFullMatchPosition (), (pair<size_t, size_t>{0, 1}));
                EXPECT_EQ (m[0].GetSubMatches (), (Sequence<String>{"", "b"}));
                EXPECT_EQ (m[0].GetSubMatchPositions (), (Sequence<optional<pair<size_t, size_t>>>{nullopt, pair<size_t, size_t>{0, 1}}));
            }
            {
                // Test replace crlfs
                String stringWithCRLFs = "abc\r\ndef\r\n";
#if !qCompilerAndStdLib_regexp_Compile_bracket_set_Star_Buggy
                String replaced = stringWithCRLFs.ReplaceAll (RegularExpression{"[\r\n]*"}, "");
                EXPECT_EQ (replaced, "abcdef");
#endif
            }
        }
        void Test17_RegExp_Positions_ ()
        {
            {
                // positions count Characters: U+1F600, outside the BMP, is one - though two wchar_ts where wchar_t is UTF-16 (Windows)
                const String kS_{u"\U0001F600ab\U0001F600c"};
                EXPECT_EQ (kS_.Find ("b"_RegEx), (pair<size_t, size_t>{2, 3}));
                EXPECT_EQ (kS_.Find ("[a-c]"_RegEx, 3), (pair<size_t, size_t>{4, 5}));
                EXPECT_EQ (kS_.Find ("b.*c"_RegEx), (pair<size_t, size_t>{2, 5}));
                EXPECT_EQ (kS_.FindEach ("a(b.*)"_RegEx), (Sequence<pair<size_t, size_t>>{{1, 5}})); // the full match's {start, end}
                EXPECT_EQ (kS_.FindEach ("[a-c]"_RegEx), (Sequence<pair<size_t, size_t>>{{1, 2}, {2, 3}, {4, 5}}));
                Sequence<RegularExpressionMatch> m = kS_.FindEachMatch ("a(b.*)"_RegEx);
                ASSERT_EQ (m.size (), 1u);
                EXPECT_EQ (m[0].GetFullMatchPosition (), (pair<size_t, size_t>{1, 5}));
                EXPECT_EQ (m[0].GetSubMatchPositions (), (Sequence<optional<pair<size_t, size_t>>>{pair<size_t, size_t>{2, 5}}));
                EXPECT_EQ (kS_.Tokenize ("b"_RegEx), (Sequence<String>{u"\U0001F600a", u"\U0001F600c"}));
            }
            {
                // a search from the end - of an empty string too - finds nothing, or the empty string where the pattern matches it
                EXPECT_FALSE (String{}.Find (RegularExpression::kNONE).has_value ());
                EXPECT_EQ (String{}.Find (RegularExpression::kAny), (pair<size_t, size_t>{0, 0}));
                EXPECT_FALSE (String{"ab"}.Find ("b"_RegEx, 2).has_value ());
                EXPECT_EQ (String{"ab"}.Find (RegularExpression::kAny, 2), (pair<size_t, size_t>{2, 2}));
            }
        }
        void Test17_RegExp_ ()
        {
            Test17_Find_ ();
            Test17_FindEach_ ();
            Test17_RegExp_Search_ ();
            Test17_RegExp_Positions_ ();
            Test17_RegExpMatch_ ();
            Test17_Replace_ ();
            EXPECT_EQ ((String{"Hello world"}.Find (RegularExpression{"ello"})), (pair<size_t, size_t>{1, 5}));
            Sequence<RegularExpressionMatch> r = String{"<h2>Egg prices</h2>"}.FindEachMatch (RegularExpression{"<h(.)>([^<]+)"});
            EXPECT_TRUE (r.size () == 1 and r[0].GetSubMatches ()[0] == "2" and r[0].GetSubMatches ()[1] == "Egg prices");
            EXPECT_EQ (String{"Hello world"}.ReplaceAll (RegularExpression{"world"}, "Planet"), "Hello Planet");
        }
        void docsTests_ ()
        {
            {
                const String kTest_ = String::FromStringConstant ("a=b");
                const String kLbl2LookFor_{"a="_k};
                String       tmp;
                if (kTest_.Find (kLbl2LookFor_)) {
                    tmp = String{kTest_.SubString (kLbl2LookFor_.length ())};
                }
                EXPECT_TRUE (tmp == "b");
            }
            {
                {
                    const String            kTest_{"a=b,"_k};
                    const RegularExpression kRE_{"a=(.*)"};
                    Sequence<String>        tmp1{kTest_.FindEachString (kRE_)};
                    EXPECT_TRUE (tmp1.size () == 1 and tmp1[0] == "a=b,");
                    Sequence<RegularExpressionMatch> tmp2{kTest_.FindEachMatch (kRE_)};
                    EXPECT_TRUE (tmp2.size () == 1 and tmp2[0].GetFullMatch () == "a=b," and tmp2[0].GetSubMatches () == Sequence<String>{"b,"});
                }
                {
                    const String            kTest_ = String::FromStringConstant ("a=b,");
                    const RegularExpression kRE_{"a=(.*),"};
                    Sequence<String>        tmp1{kTest_.FindEachString (kRE_)};
                    EXPECT_TRUE (tmp1.size () == 1 and tmp1[0] == "a=b,");
                    Sequence<RegularExpressionMatch> tmp2{kTest_.FindEachMatch (kRE_)};
                    EXPECT_TRUE (tmp2.size () == 1 and tmp2[0].GetFullMatch () == "a=b," and tmp2[0].GetSubMatches () == Sequence<String>{"b"});
                }

                {
                    const String            kTest_ = String::FromStringConstant ("a=b,");
                    const RegularExpression kRE_{"a=(.*)[, ]"};
                    Sequence<String>        tmp1{kTest_.FindEachString (kRE_)};
                    EXPECT_TRUE (tmp1.size () == 1 and tmp1[0] == "a=b,");
                    Sequence<RegularExpressionMatch> tmp2{kTest_.FindEachMatch (kRE_)};
                    EXPECT_TRUE (tmp2.size () == 1 and tmp2[0].GetFullMatch () == "a=b," and tmp2[0].GetSubMatches () == Sequence<String>{"b"});
                }
                {
                    const String            kTest_{"a=b, c=d"sv};
                    const RegularExpression kRE_{"(.)=(.)"};
                    EXPECT_EQ (kTest_.FindEachString (kRE_), (Sequence<String>{"a=b", "c=d"}));
                }
                {
                    using Pos = pair<size_t, size_t>;
                    // String::FindEachMatch's example
                    Sequence<RegularExpressionMatch> m = String{"a=b, cc=dd"}.FindEachMatch ("(\\w+)=(\\w+)"_RegEx);
                    ASSERT_EQ (m.size (), 2u);
                    EXPECT_EQ (m[0].GetFullMatch (), "a=b");
                    EXPECT_EQ (m[0].GetFullMatchPosition (), (Pos{0, 3}));
                    EXPECT_EQ (m[0].GetSubMatches (), (Sequence<String>{"a", "b"}));
                    EXPECT_EQ (m[0].GetSubMatchPositions (), (Sequence<optional<Pos>>{Pos{0, 1}, Pos{2, 3}}));
                    EXPECT_EQ (m[1].GetFullMatch (), "cc=dd");
                    EXPECT_EQ (m[1].GetFullMatchPosition (), (Pos{5, 10}));
                    EXPECT_EQ (m[1].GetSubMatches (), (Sequence<String>{"cc", "dd"}));
                    EXPECT_EQ (m[1].GetSubMatchPositions (), (Sequence<optional<Pos>>{Pos{5, 7}, Pos{8, 10}}));
                }
            }
        }
    }
    GTEST_TEST (Foundation_Characters, Find_)
    {
        Debug::TraceContextBumper ctx{"Find_"};
        TestFIND_Private_::Test17_ReplaceAll_ ();
        TestFIND_Private_::Test17_ReplaceAll_ ();
        TestFIND_Private_::Test17_RegExp_ ();
        TestFIND_Private_::docsTests_ ();
    }
}

namespace {
    GTEST_TEST (Foundation_Characters, Compare_)
    {
        Debug::TraceContextBumper ctx{"Compare_"};
        const String              kHELLOWorld = String{"Hello world"};
        EXPECT_TRUE ((String::ThreeWayComparer{eWithCase}(kHELLOWorld, kHELLOWorld) == 0));
        EXPECT_TRUE ((String::ThreeWayComparer{eWithCase}(kHELLOWorld, String{"Hello world"}) == 0));
        EXPECT_TRUE ((String::ThreeWayComparer{eWithCase}(kHELLOWorld, kHELLOWorld.ToLowerCase ()) <= 0));
        EXPECT_TRUE ((String::ThreeWayComparer{eCaseInsensitive}(kHELLOWorld, kHELLOWorld.ToLowerCase ()) == 0));
        EXPECT_TRUE ((String::ThreeWayComparer{eCaseInsensitive}("fred", "fredy") < 0));
        EXPECT_TRUE ((String::ThreeWayComparer{eCaseInsensitive}("fred", "Fredy") < 0));
        EXPECT_TRUE ((String::ThreeWayComparer{eCaseInsensitive}("Fred", "fredy") < 0));
        EXPECT_TRUE ((String::ThreeWayComparer{eWithCase}("fred", "fredy") < 0));
        EXPECT_TRUE ((String::ThreeWayComparer{eWithCase}("fred", "Fredy") > 0));
        EXPECT_TRUE ((String::ThreeWayComparer{eWithCase}("Fred", "fredy") < 0));
    }
}

namespace {
    GTEST_TEST (Foundation_Characters, ConstCharStar_)
    {
        Debug::TraceContextBumper ctx{"ConstCharStar_"};
        EXPECT_TRUE (wcscmp (String{"fred"}.As<wstring> ().c_str (), L"fred") == 0);
        Memory::StackBuffer<wchar_t> buf;
        EXPECT_TRUE (wcscmp (get<0> (String{"fred"}.c_str (&buf)), L"fred") == 0);
        EXPECT_TRUE (wcscmp (String{"0123456789abcde"}.As<wstring> ().c_str (), L"0123456789abcde") == 0);   // 15 chars
        EXPECT_TRUE (wcscmp (String{"0123456789abcdef"}.As<wstring> ().c_str (), L"0123456789abcdef") == 0); // 16 chars
        EXPECT_TRUE (wcscmp (String{"0123456789abcdef0123456789abcde"}.As<wstring> ().c_str (), L"0123456789abcdef0123456789abcde") == 0); // 31 chars
        EXPECT_TRUE (wcscmp (String{"0123456789abcdef0123456789abcdef"}.As<wstring> ().c_str (), L"0123456789abcdef0123456789abcdef") == 0); // 32 chars
        {
            StringBuilder tmp{"333"};
            EXPECT_EQ (tmp, "333");
            tmp = "Barny";
            EXPECT_EQ (tmp, "Barny");
            tmp.SetAt ('c', 2);
            EXPECT_EQ (tmp, "Bacny");
            String bumpRefCnt = tmp;
            tmp.SetAt ('d', 2);
            EXPECT_EQ (tmp, "Badny");
        }
    }
}

namespace {
    GTEST_TEST (Foundation_Characters, CStringHelpers_)
    {
        Debug::TraceContextBumper ctx{"CStringHelpers_"};
        EXPECT_TRUE (CString::Length ("hi") == 2);
        EXPECT_TRUE (CString::Length (L"hi") == 2);
        {
            // This test was mostly to confirm the false-warning from valgrind
            wchar_t buf[3] = {'1', '2', 0};
            EXPECT_TRUE (::wcscmp (buf, L"12") == 0);
        }
        {
            char buf[3] = {'1', '1', '1'};
            CString::Copy (buf, std::size (buf), "3");
            EXPECT_TRUE (::strcmp (buf, "3") == 0);
        }
        {
            wchar_t buf[3] = {'1', '1', '1'};
            CString::Copy (buf, std::size (buf), L"3");
            EXPECT_TRUE (::wcscmp (buf, L"3") == 0);
        }
        {
            char buf[3] = {'1', '1', '1'};
            CString::Copy (buf, std::size (buf), "12345");
            EXPECT_TRUE (::strcmp (buf, "12") == 0);
        }
        {
            wchar_t buf[3] = {'1', '1', '1'};
            CString::Copy (buf, std::size (buf), L"12345");
            EXPECT_TRUE (::wcscmp (buf, L"12") == 0);
        }
    }
}

// SignificantFigures is deprecated - its Calculate tested until it is removed
DISABLE_COMPILER_MSC_WARNING_START (4996);
DISABLE_COMPILER_GCC_WARNING_START ("GCC diagnostic ignored \"-Wdeprecated-declarations\"");
DISABLE_COMPILER_CLANG_WARNING_START ("clang diagnostic ignored \"-Wdeprecated-declarations\"");
namespace {
    GTEST_TEST (Foundation_Characters, CalculateSignificantFigures_)
    {
        Debug::TraceContextBumper ctx{"CalculateSignificantFigures_"};
        EXPECT_EQ (SignificantFigures::Calculate (span{"3.01"sv}), 3u);
        EXPECT_EQ (SignificantFigures::Calculate (span{"03.01"sv}), 3u);
        EXPECT_EQ (SignificantFigures::Calculate (span{"-44.21"sv}), 4u);
        EXPECT_EQ (SignificantFigures::Calculate (span{"+44.21"sv}), 4u);
        EXPECT_EQ (SignificantFigures::Calculate (span{"-44.21e2"sv}), 4u);
        EXPECT_EQ (SignificantFigures::Calculate (span{"-44.210e2"sv}), 5u);
        EXPECT_EQ (SignificantFigures::Calculate (span{"400"sv}), 1u);
        EXPECT_EQ (SignificantFigures::Calculate (span{"400."sv}), 3u);
        EXPECT_EQ (SignificantFigures::Calculate (span{"400.0"sv}), 4u);
        EXPECT_EQ (SignificantFigures::Calculate (span{"0.0000001234567"sv}), 7u);
        EXPECT_EQ (SignificantFigures::Calculate (span{"0.000000000"sv}), 9u);
        EXPECT_EQ (SignificantFigures::Calculate (span{"0"sv}), 0u);
        EXPECT_EQ (SignificantFigures::Calculate (span{"-0"sv}), 0u);
    }
}
DISABLE_COMPILER_MSC_WARNING_END (4996);
DISABLE_COMPILER_GCC_WARNING_END ("GCC diagnostic ignored \"-Wdeprecated-declarations\"");
DISABLE_COMPILER_CLANG_WARNING_END ("clang diagnostic ignored \"-Wdeprecated-declarations\"");

namespace {
    GTEST_TEST (Foundation_Characters, Basic_Float_ToString_)
    {
        Debug::TraceContextBumper ctx{"Basic_Float_ToString_"};
        using Number::Notation;
        using Number::Precision;
        {
            // the default - printf's %g (Number.h, Notation::eGeneral)
            static constexpr auto kOptions_ = FloatToStringOptions{};
            EXPECT_EQ (Characters::ToString (0.0, kOptions_), "0");
            EXPECT_EQ (Characters::ToString (0.01, kOptions_), "0.01");
            EXPECT_EQ (Characters::ToString (0.00001, kOptions_), "1e-05");
            EXPECT_EQ (Characters::ToString (3.12e12, kOptions_), "3.12e+12");
            EXPECT_EQ (Characters::ToString (3.12, kOptions_), "3.12");
            EXPECT_EQ (Characters::ToString (212312345.0, kOptions_), "2.12312e+08");
            EXPECT_EQ (Characters::ToString (-44.2, kOptions_), "-44.2");
            EXPECT_EQ (Characters::ToString (0.0000001234567, kOptions_), "1.23457e-07");
            EXPECT_EQ (Characters::ToString (-0.000123456789, Precision::MaxSignificantDigits (3)), "-0.000123");
            EXPECT_EQ (Characters::ToString (1.4, kOptions_), "1.4");
            EXPECT_EQ (Characters::ToString (1.6, kOptions_), "1.6");
        }
        {
            // printf's %f
            static constexpr auto kOptions_ = FloatToStringOptions{.fNotation = Notation::ePlain, .fPrecision = Precision::FixedFraction (6)};
            EXPECT_EQ (Characters::ToString (0.0, kOptions_), "0.000000");
            EXPECT_EQ (Characters::ToString (0.01, kOptions_), "0.010000");
            EXPECT_EQ (Characters::ToString (0.00001, kOptions_), "0.000010");
            EXPECT_EQ (Characters::ToString (3.12e12, kOptions_), "3120000000000.000000");
            EXPECT_EQ (Characters::ToString (3.12, kOptions_), "3.120000");
            EXPECT_EQ (Characters::ToString (212312345.0, kOptions_), "212312345.000000");
            EXPECT_EQ (Characters::ToString (-44.2, kOptions_), "-44.200000");
            EXPECT_EQ (Characters::ToString (0.0000001234567, kOptions_), "0.000000");
        }
        {
            static constexpr auto kOptions_ = FloatToStringOptions{.fNotation = Notation::ePlain, .fPrecision = Precision::MaxFraction (6)};
            EXPECT_EQ (Characters::ToString (0.0, kOptions_), "0");
            EXPECT_EQ (Characters::ToString (0.01, kOptions_), "0.01");
            EXPECT_EQ (Characters::ToString (0.00001, kOptions_), "0.00001");
            EXPECT_EQ (Characters::ToString (3.12e12, kOptions_), "3120000000000");
            EXPECT_EQ (Characters::ToString (3.12, kOptions_), "3.12");
            EXPECT_EQ (Characters::ToString (212312345.0, kOptions_), "212312345");
            EXPECT_EQ (Characters::ToString (-44.2, kOptions_), "-44.2");
            EXPECT_EQ (Characters::ToString (0.0000001234567, kOptions_), "0");
        }
        {
            // printf's %e
            static constexpr auto kOptions_ =
                FloatToStringOptions{.fNotation = Notation::eScientific, .fPrecision = Precision::FixedSignificantDigits (6)};
            EXPECT_EQ (Characters::ToString (0.0, kOptions_), "0.00000e+00");
            EXPECT_EQ (Characters::ToString (0.01, kOptions_), "1.00000e-02");
            EXPECT_EQ (Characters::ToString (0.00001, kOptions_), "1.00000e-05");
            EXPECT_EQ (Characters::ToString (3.12e12, kOptions_), "3.12000e+12");
            EXPECT_EQ (Characters::ToString (3.12, kOptions_), "3.12000e+00");
            EXPECT_EQ (Characters::ToString (212312345.0, kOptions_), "2.12312e+08");
            EXPECT_EQ (Characters::ToString (-44.2, kOptions_), "-4.42000e+01");
            EXPECT_EQ (Characters::ToString (0.0000001234567, kOptions_), "1.23457e-07");
            // the same, with the fraction counted after the first digit
            EXPECT_EQ (Characters::ToString (3.12, FloatToStringOptions{.fNotation = Notation::eScientific, .fPrecision = Precision::FixedFraction (5)}),
                       "3.12000e+00");
        }
        {
            static constexpr auto kOptions_ =
                FloatToStringOptions{.fNotation = Notation::eScientific, .fPrecision = Precision::MinMaxSignificantDigits (2, 6)};
            EXPECT_EQ (Characters::ToString (0.0, kOptions_), "0.0e+00");
            EXPECT_EQ (Characters::ToString (0.01, kOptions_), "1.0e-02");
            EXPECT_EQ (Characters::ToString (0.00001, kOptions_), "1.0e-05");
            EXPECT_EQ (Characters::ToString (3.12e12, kOptions_), "3.12e+12");
            EXPECT_EQ (Characters::ToString (3.12, kOptions_), "3.12e+00");
            EXPECT_EQ (Characters::ToString (212312345.0, kOptions_), "2.12312e+08");
            EXPECT_EQ (Characters::ToString (-44.2, kOptions_), "-4.42e+01");
            EXPECT_EQ (Characters::ToString (0.0000001234567, kOptions_), "1.23457e-07");
            EXPECT_EQ (Characters::ToString (3724089.418996166, kOptions_), "3.72409e+06");
            EXPECT_EQ (Characters::ToString (1.00001, kOptions_), "1.00001e+00");
        }
        {
            // no exponent, at most 6 significant figures - the whole part rounded too
            static constexpr auto kOptions_ =
                FloatToStringOptions{.fNotation = Notation::ePlain, .fPrecision = Precision::MaxSignificantDigits (6)};
            EXPECT_EQ (Characters::ToString (0.0, kOptions_), "0");
            EXPECT_EQ (Characters::ToString (0.01, kOptions_), "0.01");
            EXPECT_EQ (Characters::ToString (0.00001, kOptions_), "0.00001");
            EXPECT_EQ (Characters::ToString (3.12e12, kOptions_), "3120000000000");
            EXPECT_EQ (Characters::ToString (3.12, kOptions_), "3.12");
            EXPECT_EQ (Characters::ToString (212312345.0, kOptions_), "212312000");
            EXPECT_EQ (Characters::ToString (-44.2, kOptions_), "-44.2");
            EXPECT_EQ (Characters::ToString (0.0000001234567, kOptions_), "0.000000123457");
            EXPECT_EQ (Characters::ToString (1.4, kOptions_.With (Precision::MaxSignificantDigits (1))), "1");
            EXPECT_EQ (Characters::ToString (1.6, kOptions_.With (Precision::MaxSignificantDigits (1))), "2");
        }
        {
            // no exponent, exactly 6 significant figures
            static constexpr auto kOptions_ =
                FloatToStringOptions{.fNotation = Notation::ePlain, .fPrecision = Precision::FixedSignificantDigits (6)};
            EXPECT_EQ (Characters::ToString (0.0, kOptions_), "0.00000");
            EXPECT_EQ (Characters::ToString (0.01, kOptions_), "0.0100000");
            EXPECT_EQ (Characters::ToString (3.1, kOptions_), "3.10000");
            EXPECT_EQ (Characters::ToString (0.0000001234567, kOptions_), "0.000000123457");
            EXPECT_EQ (Characters::ToString (3.12e12, kOptions_), "3120000000000");
        }
        {
            static constexpr auto kFixedPt3_ = FloatToStringOptions{.fNotation = Notation::ePlain, .fPrecision = Precision::FixedFraction (3)};
            EXPECT_EQ (Characters::ToString (3.0, kFixedPt3_), "3.000");
            EXPECT_EQ (Characters::ToString (3.1, kFixedPt3_), "3.100");
            EXPECT_EQ (Characters::ToString (3.1241, kFixedPt3_), "3.124");
            EXPECT_EQ (Characters::ToString (.00331241, kFixedPt3_), "0.003");
            EXPECT_EQ (Characters::ToString (.000331241, kFixedPt3_), "0.000");
            static constexpr auto kFixedPt3WithTrim_ = kFixedPt3_.With (Precision::MaxFraction (3));
            EXPECT_EQ (Characters::ToString (3.0, kFixedPt3WithTrim_), "3");
            EXPECT_EQ (Characters::ToString (3.1, kFixedPt3WithTrim_), "3.1");
            EXPECT_EQ (Characters::ToString (3.1241, kFixedPt3WithTrim_), "3.124");
            EXPECT_EQ (Characters::ToString (.00331241, kFixedPt3WithTrim_), "0.003");
            EXPECT_EQ (Characters::ToString (.000331241, kFixedPt3WithTrim_), "0");
        }
    }
}

namespace {
    GTEST_TEST (Foundation_Characters, Float_ToString_Precision_)
    {
        Debug::TraceContextBumper ctx{"Float_ToString_Precision_"};
        using Number::Notation;
        using Number::Precision;
        static_assert (Common::IConstexprable<FloatToStringOptions>);
        static_assert (FloatToStringOptions::kRoundTrip.fPrecision.IsShortestRoundTrip ());
        static_assert (FloatToStringOptions{}.With (Precision::FixedFraction (2), Notation::ePlain) ==
                       FloatToStringOptions{.fNotation = Notation::ePlain, .fPrecision = Precision::FixedFraction (2)});
        {
            // more digits asked for than the number has: its shortest round-trip digits, not binary noise
            EXPECT_EQ (Characters::ToString (1.1, Precision::MaxSignificantDigits (17)), "1.1");
            EXPECT_EQ (Characters::ToString (1.1, Precision::FixedSignificantDigits (17)), "1.1000000000000000");
            EXPECT_EQ (Characters::ToString (0.1, FloatToStringOptions{.fNotation = Notation::ePlain, .fPrecision = Precision::FixedFraction (20)}),
                       "0.10000000000000000000");
            EXPECT_EQ (Characters::ToString (1e300, FloatToStringOptions{.fNotation = Notation::ePlain, .fPrecision = Precision::FixedFraction (2)}),
                       "1"_k + String{string (300, '0')} + ".00"_k);
        }
        {
            // rounded as printf rounds: the exact binary value - 2.675 is 2.67499999...; a true tie, half to even
            EXPECT_EQ (Characters::ToString (2.675, Precision::MaxSignificantDigits (3)), "2.67");
            EXPECT_EQ (Characters::ToString (2.675, Precision::FixedFraction (2)), "2.67");
            EXPECT_EQ (Characters::ToString (0.125, Precision::FixedFraction (2)), "0.12");
            EXPECT_EQ (Characters::ToString (0.375, Precision::FixedFraction (2)), "0.38");
            // and, within the type's precision, std::to_chars's text - by its own call (the "C" punctuation), and as laid out from its
            // digits (a decimal comma, swapped back)
            const Number::Punctuation kComma{.fDecimalPoint = ','};
            auto                      withPoint = [] (const String& s) { return s.ReplaceAll (","_k, "."_k); };
            mt19937_64                rng{1234};
            for (int i = 0; i < 2000; ++i) {
                double x = bit_cast<double> (rng ());
                if (not isfinite (x)) {
                    continue;
                }
                for (unsigned int n : {1u, 3u, 6u, 15u}) {
                    char buf[64];
                    *to_chars (begin (buf), end (buf), x, chars_format::scientific, static_cast<int> (n - 1)).ptr = 0;
                    const FloatToStringOptions kOptions{.fNotation = Notation::eScientific, .fPrecision = Precision::FixedSignificantDigits (n)};
                    EXPECT_EQ (Characters::ToString (x, kOptions), String{buf});
                    EXPECT_EQ (withPoint (Characters::ToString (x, kOptions.With (kComma))), String{buf});
                }
                double y = ldexp (x, -ilogb (x)) * 1000; // under 2000, so with at most 6 decimals within a double's 15 digits
                for (unsigned int n : {0u, 2u, 6u}) {
                    char buf[64];
                    *to_chars (begin (buf), end (buf), y, chars_format::fixed, static_cast<int> (n)).ptr = 0;
                    const FloatToStringOptions kOptions{.fNotation = Notation::ePlain, .fPrecision = Precision::FixedFraction (n)};
                    EXPECT_EQ (Characters::ToString (y, kOptions), String{buf});
                    EXPECT_EQ (withPoint (Characters::ToString (y, kOptions.With (kComma))), String{buf});
                }
            }
        }
        {
            // eGeneral with ShortestRoundTrip is std::to_chars's chars_format::general
            EXPECT_EQ (Characters::ToString (0.0001, FloatToStringOptions::kRoundTrip), "0.0001");
            EXPECT_EQ (Characters::ToString (1e5, FloatToStringOptions::kRoundTrip), "100000");
            EXPECT_EQ (Characters::ToString (1234567.0, FloatToStringOptions::kRoundTrip), "1.234567e+06");
            EXPECT_EQ (Characters::ToString (0.1, FloatToStringOptions::kRoundTrip), "0.1");
            EXPECT_EQ (Characters::ToString (212312345.0, FloatToStringOptions::kRoundTrip), "2.12312345e+08");
            EXPECT_EQ (Characters::ToString (0.1, FloatToStringOptions::kRoundTrip.With (Notation::ePlain)), "0.1");
            EXPECT_EQ (Characters::ToString (1234567.0, FloatToStringOptions::kRoundTrip.With (Notation::eScientific)), "1.234567e+06");
        }
        {
            // kRoundTrip reads back as the same number
            mt19937_64 rng{5678};
            for (int i = 0; i < 2000; ++i) {
                double d = bit_cast<double> (rng ());
                if (isfinite (d)) {
                    EXPECT_EQ (Number::ParseQuietly<double> (Characters::ToString (d, FloatToStringOptions::kRoundTrip)).value_or (0), d);
                }
                float f = bit_cast<float> (static_cast<uint32_t> (rng ()));
                if (isfinite (f)) {
                    EXPECT_EQ (Number::ParseQuietly<float> (Characters::ToString (f, FloatToStringOptions::kRoundTrip)).value_or (0), f);
                }
            }
            // a long double holding exactly a double is written as that double - not with the error of widening it
            EXPECT_EQ (Characters::ToString (static_cast<long double> (0.1), FloatToStringOptions::kRoundTrip), "0.1");
            if constexpr (numeric_limits<long double>::digits > numeric_limits<double>::digits) {
                if (not Debug::IsRunningUnderValgrind ()) { // valgrind holds a long double in 64 bits
                    long double third = 1.0L / 3;
                    String      text  = Characters::ToString (third, FloatToStringOptions::kRoundTrip);
                    EXPECT_GT (text.size (), 18u); // more digits than a double's
                    EXPECT_EQ (Number::ParseQuietly<long double> (text).value_or (0), third);
                }
            }
        }
        {
            // the standard library's words, the same everywhere
            EXPECT_EQ (Characters::ToString (numeric_limits<double>::infinity ()), "inf");
            EXPECT_EQ (Characters::ToString (-numeric_limits<double>::infinity ()), "-inf");
            EXPECT_EQ (Characters::ToString (numeric_limits<double>::quiet_NaN ()), "nan");
            EXPECT_EQ (Characters::ToString (-numeric_limits<double>::quiet_NaN ()), "-nan");
        }
        {
            // one setting: with the default options' others
            EXPECT_EQ (Characters::ToString (1234.5, Notation::eScientific), "1.2345e+03");
            EXPECT_EQ (Characters::ToString (3.14159, Precision::FixedFraction (2)), "3.14"); // a fraction precision has no exponent
            // one significant digit in scientific notation - no digits after the point (the stream code it replaced asserted 2)
            EXPECT_EQ (Characters::ToString (3.12e12, FloatToStringOptions{.fNotation  = Notation::eScientific,
                                                                           .fPrecision = Precision::MaxSignificantDigits (1)}),
                       "3e+12");
            EXPECT_EQ (FloatToStringOptions{}.With (Notation::eScientific).ToString (),
                       "{Notation: Scientific, Precision: SignificantDigits:{1...6}, Punctuation: {Decimal-Point: '.'}}");
        }
    }
}

// the deprecated FloatConversion::ToStringOptions - each FloatFormatType as the Notation and Precision that replace it
DISABLE_COMPILER_MSC_WARNING_START (4996);
DISABLE_COMPILER_GCC_WARNING_START ("GCC diagnostic ignored \"-Wdeprecated-declarations\"");
DISABLE_COMPILER_CLANG_WARNING_START ("clang diagnostic ignored \"-Wdeprecated-declarations\"");
namespace {
    GTEST_TEST (Foundation_Characters, Float_ToString_Deprecated_FloatConversion_)
    {
        Debug::TraceContextBumper ctx{"Float_ToString_Deprecated_FloatConversion_"};
        using FloatConversion::ToStringOptions;
        EXPECT_EQ (Characters::ToString (3.14159, ToStringOptions{SignificantFigures{3}}), "3.14");
        EXPECT_EQ (Characters::ToString (3.14159, ToStringOptions{SignificantFigures{3}, FloatConversion::eFixedPoint}), "3.142");
        EXPECT_EQ (Characters::ToString (3.1, ToStringOptions{ToStringOptions{SignificantFigures{3}}, FloatConversion::eFixedPointWithWhitespaceTrimmed}),
                   "3.1");
        EXPECT_EQ (Characters::ToString (3.12, ToStringOptions{FloatConversion::eScientific}), "3.12000e+00");
        EXPECT_EQ (Characters::ToString (3.12, ToStringOptions{FloatConversion::eScientificWithWhitespaceTrimmed}), "3.12e+00");
        EXPECT_EQ (Characters::ToString (0.0000001234567, ToStringOptions{FloatConversion::eStandard}), "0.000000123457");
        EXPECT_EQ (Characters::ToString (0.1, ToStringOptions{SignificantFigures::kFullPrecision}), "0.1");
        EXPECT_EQ (FloatConversion::ToString<string> (2.5), "2.5");
        EXPECT_EQ (Characters::ToString (3.1234, SignificantFigures{2}), "3.1"); // as a Precision: MaxSignificantDigits (2)
    }
}
DISABLE_COMPILER_MSC_WARNING_END (4996);
DISABLE_COMPILER_GCC_WARNING_END ("GCC diagnostic ignored \"-Wdeprecated-declarations\"");
DISABLE_COMPILER_CLANG_WARNING_END ("clang diagnostic ignored \"-Wdeprecated-declarations\"");

// tests of the deprecated String2Int, HexString2Int and ToFloat - kept until they are removed (Number_Parse_ tests Number::Parse and
// Number::Parse, which replace them)
DISABLE_COMPILER_MSC_WARNING_START (4996);
DISABLE_COMPILER_GCC_WARNING_START ("GCC diagnostic ignored \"-Wdeprecated-declarations\"");
DISABLE_COMPILER_CLANG_WARNING_START ("clang diagnostic ignored \"-Wdeprecated-declarations\"");
namespace {
    namespace Test21_StringNumericConversions_Helper_ {
        template <typename FLOAT_TYPE>
        void Verify_FloatStringRoundtripNearlyEquals_ (FLOAT_TYPE l)
        {
            {
                auto f = FloatConversion::ToFloat<FLOAT_TYPE> (Characters::ToString (l, FloatToStringOptions::kRoundTrip));
                if (not Math::NearlyEquals (l, f)) {
                    if (Debug::IsRunningUnderValgrind ()) {
                        SkipTestPart ("ToFloat (ToString (x)) round trip not checked under valgrind (it holds a long double in 64 bits)");
                        return;
                    }
                    if (qCompilerAndStdLib_from_chars_and_tochars_FP_Precision_Buggy) {
                        Stroika::Frameworks::Test::WarnTestIssue ("ToFloat(ToString({})) not properly roundtripping: {}"_f(l, f));
                        return;
                    }
                }
            }
            EXPECT_TRUE (Math::NearlyEquals (l, FloatConversion::ToFloat<FLOAT_TYPE> (Characters::ToString (l, FloatToStringOptions::kRoundTrip))));
        }
    }
    GTEST_TEST (Foundation_Characters, StringNumericConversions_)
    {
        Debug::TraceContextBumper ctx{"StringNumericConversions_"};
        {
            EXPECT_EQ (CString::String2Int<int> ("-3"), -3);
            EXPECT_EQ (CString::String2Int<int> ("3"), 3);
            EXPECT_EQ (CString::String2Int<int> (wstring{L"3"}), 3);
            EXPECT_EQ (String2Int<int> (String{"3"}), 3);
        }
        {
            EXPECT_EQ (CString::String2Int<int> (""), 0);
            EXPECT_EQ (String2Int<int> (""), 0);
            EXPECT_EQ (CString::String2Int<int> (wstring{L""}), 0);
            EXPECT_EQ (String2Int<int> (String{}), 0);
            EXPECT_EQ (CString::String2Int<int> ("     "), 0);
        }
        {
            EXPECT_EQ (CString::HexString2Int (""), 0u);
            EXPECT_EQ (CString::HexString2Int (L""), 0u);
            EXPECT_EQ (CString::HexString2Int (wstring{L""}), 0u);
            EXPECT_EQ (HexString2Int (String{}), 0u);
            EXPECT_EQ (CString::HexString2Int ("     "), 0u);
        }
        {
            // https://github.com/SophistSolutions/Stroika/issues/1098 (STK-966)
            auto doTest = [] (const wstring& w, long double wVal) {
                StringBuilder sb1;
                sb1 << w;
                Memory::StackBuffer<wchar_t> ignoreBuf1;
                span<const wchar_t>          tmpData1 = sb1.GetData (&ignoreBuf1);
                double                       ff2      = FloatConversion::ToFloat<double> (tmpData1);
                DbgTrace ("*in reader:  ff2-> {}"_f, ff2);
                EXPECT_TRUE (Math::NearlyEquals (ff2, wVal, 0.001));
            };
            for (int i = 1; i < 10; ++i) {
                doTest (L"405.1", 405.1);
                doTest (L"4405.2", 4405.2);
                doTest (L"44905.3", 44905.3);
            }
        }
        {
            EXPECT_TRUE (isnan (FloatConversion::ToFloat<double> (String{})));
            EXPECT_TRUE (isnan (FloatConversion::ToFloat (string{})));
            EXPECT_TRUE (isnan (FloatConversion::ToFloat<double> (wstring{})));
            EXPECT_TRUE (isnan (FloatConversion::ToFloat ("")));
            EXPECT_TRUE (isnan (FloatConversion::ToFloat (wstring{L""})));
            EXPECT_TRUE (isnan (FloatConversion::ToFloat<double> (String{})));
            EXPECT_TRUE (isnan (FloatConversion::ToFloat ("     ")));
            EXPECT_TRUE (isnan (FloatConversion::ToFloat<double> (L"-1.#INF000000000000"))); // MSFT sometimes generates these but they arent legal INF values!
            {
                String remainder;
                EXPECT_TRUE (FloatConversion::ToFloat<double> (L"-INF  f", &remainder) == FloatConversion::ToFloat<double> (L"-INF"));
                EXPECT_EQ (remainder, L"  f");
            }
            {
                // leading/trailing space (or other bad trailing characters) produces NAN for no &remainder overload
                EXPECT_TRUE (isinf (FloatConversion::ToFloat<double> (L"INF")));
                EXPECT_TRUE (not isnan (FloatConversion::ToFloat<double> (L"INF")));
                EXPECT_TRUE (isinf (FloatConversion::ToFloat<double> (L"iNF")));
                EXPECT_TRUE (isnan (FloatConversion::ToFloat<double> (L" INF")));
                EXPECT_TRUE (isnan (FloatConversion::ToFloat<double> (L"INF ")));
                // leading/trailing space produces NAN for WITH &remainder overload produces right value
                String remainder;
                EXPECT_TRUE (FloatConversion::ToFloat<double> (L"-INF  f", &remainder) == FloatConversion::ToFloat<double> (L"-INF"));
                EXPECT_TRUE (remainder == L"  f");
                EXPECT_TRUE (FloatConversion::ToFloat<double> (L" INF  f", &remainder) == FloatConversion::ToFloat<double> (L"INF"));
                EXPECT_TRUE (remainder == L"  f");
                EXPECT_TRUE (FloatConversion::ToFloat<double> (L" 3.0 ", &remainder) == 3.0);
                EXPECT_TRUE (remainder == L" ");
            }
            EXPECT_TRUE (isnan (FloatConversion::ToFloat ("-1.#INF000000000000")));
            EXPECT_TRUE (isnan (FloatConversion::ToFloat<double> (L"1.#INF000000000000")));
            EXPECT_TRUE (isnan (FloatConversion::ToFloat ("1.#INF000000000000")));
            EXPECT_TRUE (isinf (FloatConversion::ToFloat<double> (L"INF")));
            EXPECT_TRUE (isinf (FloatConversion::ToFloat<double> (L"INFINITY")));
            EXPECT_TRUE (isinf (FloatConversion::ToFloat<double> (L"-INF")));
            EXPECT_TRUE (isinf (FloatConversion::ToFloat<double> (L"-INFINITY")));
            EXPECT_TRUE (isinf (FloatConversion::ToFloat<double> (L"+INF")));
            EXPECT_TRUE (isinf (FloatConversion::ToFloat<double> (L"+INFINITY")));

            {
                /*
                 *  numeric conversions I18n
                 */
                {
                    auto checkJapaneseNumbers = [] () {
                        // From https://www.fluentin3months.com/japanese-numbers/
                        const String kNumber8a_ = L"\u306F\u3061";       //  はち
                        const String kNumber8b_ = L"\u516B";             //  八
                        const String kNumber8c_ = L"\u3084\u3063\u3064"; //  やっつ
                        const String kNumber8d_ = L"\u516B\u3064";       //  八つ

                        [[maybe_unused]] auto xa = FloatConversion::ToFloat<double> (kNumber8a_);
                        [[maybe_unused]] auto xb = FloatConversion::ToFloat<double> (kNumber8b_);
                        [[maybe_unused]] auto xc = FloatConversion::ToFloat<double> (kNumber8c_);
                        [[maybe_unused]] auto xd = FloatConversion::ToFloat<double> (kNumber8d_);
                        // https://www.intmath.com/blog/mathematics/unicode-characters-for-chinese-and-japanese-numbers-1482
                        const String          kNumber1_ = L"\u4e00"; //      一
                        const String          kNumber2_ = L"\u4e8c"; //      二
                        [[maybe_unused]] auto x1        = FloatConversion::ToFloat<double> (kNumber1_);
                        [[maybe_unused]] auto x2        = FloatConversion::ToFloat<double> (kNumber2_);

                        // This test is an ABJECT FAILURE - https://github.com/SophistSolutions/Stroika/issues/881 (STK-747) but LOW PRIORITY
                    };
                    checkJapaneseNumbers ();
                    if (auto ln = Common::FindLocaleNameQuietly ("ja"sv, "JP"sv)) {
                        Common::ScopedUseLocale tmpLocale{locale{ln->AsNarrowSDKString (eIgnoreErrors).c_str ()}};
                        checkJapaneseNumbers ();
                    }
                }

                {
                    // European comma/period confusion
                    // BROKEN - see https://github.com/SophistSolutions/Stroika/issues/882 (STK-748)
                    // See https://docs.oracle.com/cd/E19455-01/806-0169/overview-9/index.html
                    if (auto ln = Common::FindLocaleNameQuietly (L"en", L"US")) {
                        Common::ScopedUseLocale tmpLocale{locale{ln->AsNarrowSDKString (eIgnoreErrors).c_str ()}};
                        EXPECT_TRUE (Math::NearlyEquals (FloatConversion::ToFloat<double> ("100.1"), 100.1));
                        [[maybe_unused]] auto i2 = FloatConversion::ToFloat<double> ("967,295.01");
                        //EXPECT_TRUE (Math::NearlyEquals (FloatConversion::ToFloat<double> (L"967,295.01") , 967295.01));     -- https://github.com/SophistSolutions/Stroika/issues/882 (STK-748)
                    }
                    if (auto ln = Common::FindLocaleNameQuietly (L"es", L"ES")) {
                        Common::ScopedUseLocale tmpLocale{locale{ln->AsNarrowSDKString (eIgnoreErrors).c_str ()}};
                        //DbgTrace ("using locale %s", locale{}.name ().c_str ());
                        //DbgTrace (L"decimal separator: %c", std::use_facet<std::numpunct<char>> (locale{}).decimal_point ());
                        EXPECT_TRUE (std::use_facet<std::numpunct<char>> (locale{}).decimal_point () == ',');
                        EXPECT_TRUE (Math::NearlyEquals (FloatConversion::ToFloat<double> (L"100,1"), 100.1));
                        [[maybe_unused]] auto i2 = FloatConversion::ToFloat<double> (L"967.295,01");
                        //EXPECT_TRUE (Math::NearlyEquals (FloatConversion::ToFloat<double> (L"967.295,01") , 967295.01)); -- https://github.com/SophistSolutions/Stroika/issues/882 (STK-748)
                    }
                }
            }

            EXPECT_TRUE (isinf (FloatConversion::ToFloat (L"INF")));
            EXPECT_TRUE (isinf (FloatConversion::ToFloat (L"INFINITY")));
            EXPECT_TRUE (isinf (FloatConversion::ToFloat (L"-INF")));
            EXPECT_TRUE (isinf (FloatConversion::ToFloat (L"-INFINITY")));
            EXPECT_TRUE (isinf (FloatConversion::ToFloat (L"+INF")));
            EXPECT_TRUE (isinf (FloatConversion::ToFloat (L"+INFINITY")));
        }
        {
            // roundtrip lossless
            Test21_StringNumericConversions_Helper_::Verify_FloatStringRoundtripNearlyEquals_ (numeric_limits<float>::min ());
            Test21_StringNumericConversions_Helper_::Verify_FloatStringRoundtripNearlyEquals_ (numeric_limits<float>::max ());
            Test21_StringNumericConversions_Helper_::Verify_FloatStringRoundtripNearlyEquals_ (numeric_limits<float>::lowest ());
            Test21_StringNumericConversions_Helper_::Verify_FloatStringRoundtripNearlyEquals_ (numeric_limits<double>::min ());
            Test21_StringNumericConversions_Helper_::Verify_FloatStringRoundtripNearlyEquals_ (numeric_limits<double>::max ());
            Test21_StringNumericConversions_Helper_::Verify_FloatStringRoundtripNearlyEquals_ (numeric_limits<double>::lowest ());
            Test21_StringNumericConversions_Helper_::Verify_FloatStringRoundtripNearlyEquals_ (numeric_limits<long double>::min ());
            Test21_StringNumericConversions_Helper_::Verify_FloatStringRoundtripNearlyEquals_ (numeric_limits<long double>::max ());
            Test21_StringNumericConversions_Helper_::Verify_FloatStringRoundtripNearlyEquals_ (numeric_limits<long double>::lowest ());
        }
        {
            EXPECT_TRUE (Math::NearlyEquals (FloatConversion::ToFloat ("3"), 3.0));
            EXPECT_TRUE (Math::NearlyEquals (FloatConversion::ToFloat (L"3"), 3.0));
            EXPECT_TRUE (Math::NearlyEquals (FloatConversion::ToFloat (L"3"), 3.0));
            EXPECT_TRUE (Math::NearlyEquals (FloatConversion::ToFloat ("-44.4"), -44.4));
            EXPECT_TRUE (Math::NearlyEquals (FloatConversion::ToFloat (L"-44.4"), -44.4));
            EXPECT_TRUE (Math::NearlyEquals (FloatConversion::ToFloat<double> (L"-44.4"), -44.4));
            EXPECT_TRUE (Math::NearlyEquals (FloatConversion::ToFloat<double> (String{L"44.4333"}), 44.4333));
        }
        [[maybe_unused]] auto runLocaleIndepTest = [] () {
            EXPECT_EQ (Characters::ToString (3000.5), "3000.5");
            EXPECT_EQ (Characters::ToString (30000.5), "30000.5");
        };
        {
            // Verify change of locale has no effect on results
            locale prevLocale = locale::global (locale{"C"});
            runLocaleIndepTest ();
            locale::global (prevLocale);
        }
        try {
            // Verify change of locale has no effect on results
            Common::ScopedUseLocale tmpLocale{Common::FindNamedLocale ("en"sv, "us"sv)};
            runLocaleIndepTest ();
        }
        catch ([[maybe_unused]] const Common::LocaleNotFoundException& e) {
            SkipTestPart ("en_US locale not installed");
        }
        {
            EXPECT_EQ (String2Int ("0587:c413:5500:0000:0000:0000:0001]:60000"), 0);
        }
    }
}
DISABLE_COMPILER_MSC_WARNING_END (4996);
DISABLE_COMPILER_GCC_WARNING_END ("GCC diagnostic ignored \"-Wdeprecated-declarations\"");
DISABLE_COMPILER_CLANG_WARNING_END ("clang diagnostic ignored \"-Wdeprecated-declarations\"");

namespace {
    GTEST_TEST (Foundation_Characters, StartsWithEndsWithMatch_)
    {
        Debug::TraceContextBumper ctx{"StartsWithEndsWithMatch_"};
        EXPECT_TRUE (String{"abc"}.Matches (RegularExpression{"abc"}));
        EXPECT_TRUE (not(String{"abc"}.Matches (RegularExpression{"bc"})));
        EXPECT_TRUE (String{"abc"}.Matches (RegularExpression{".*bc"}));
        EXPECT_TRUE (not String{"abc"}.Matches (RegularExpression{"b.*c"}));
        EXPECT_TRUE (not String{"Hello world"}.Matches (RegularExpression{"ello"}));
        EXPECT_TRUE (String{"abc"}.StartsWith ("AB", eCaseInsensitive));
        EXPECT_TRUE (not String{"abc"}.StartsWith ("AB", eWithCase));
        EXPECT_TRUE (String{"abc"}.EndsWith ("bc", eCaseInsensitive));
        EXPECT_TRUE (String{"abc"}.EndsWith ("bc", eWithCase));
        EXPECT_TRUE (String{"abc"}.EndsWith ("BC", eCaseInsensitive));
        EXPECT_TRUE (not String{"abc"}.EndsWith ("BC", eWithCase));
    }
}

namespace {
    namespace Test23_PRIVATE_ {
        String Test23_help1_ (const wchar_t* format, va_list argsList)
        {
            return Characters::FormatV (format, argsList);
        }
        String Test23_help1_HELPER (const wchar_t* format, ...)
        {
            va_list argsList;
            va_start (argsList, format);
            String tmp = Test23_help1_ (format, argsList);
            va_end (argsList);
            return tmp;
        }
    }
    GTEST_TEST (Foundation_Characters, FormatV_)
    {
        using namespace Test23_PRIVATE_;
        Debug::TraceContextBumper ctx{"FormatV_"};
        EXPECT_EQ (Test23_help1_HELPER (L"joe%sx", L"1"), L"joe1x");
    }
}

namespace {
    GTEST_TEST (Foundation_Characters, Float2String)
    {
        Debug::TraceContextBumper ctx{"Float2String"};
        EXPECT_EQ (Characters::ToString (0.0), "0");
        EXPECT_EQ (Characters::ToString (3000.5), "3000.5");
        EXPECT_EQ (Characters::ToString (3000.500), "3000.5");
        EXPECT_EQ (Characters::ToString (3.1234, Precision::MaxSignificantDigits (2)), "3.1");
        EXPECT_EQ (Characters::ToString (3.1234, Precision::MaxSignificantDigits (3)), "3.12");
        EXPECT_EQ (Characters::ToString (31.234, Precision::MaxSignificantDigits (3)), "31.2");

        // And note Characters::ToString also takes a Precision
        EXPECT_EQ (Characters::ToString (3.1234, Precision::MaxSignificantDigits (2)), "3.1");

        {
            // if exceeds precision, (is that the rule, or smallest rep?) then scientific notation
            EXPECT_EQ (Characters::ToString (30707548160.0), "3.07075e+10");
            EXPECT_EQ (Characters::ToString (3724089.418996166), "3.72409e+06");
            EXPECT_EQ (Characters::ToString (44905.3, Precision::MaxSignificantDigits (6)), "44905.3");
        }

        {
            // 3.141592653589793  (but really about rounding policy on Characters::ToString)
            EXPECT_EQ (Characters::ToString (numbers::pi, Precision::MaxSignificantDigits (2)), "3.1");
            EXPECT_EQ (Characters::ToString (numbers::pi, Precision::MaxSignificantDigits (3)), "3.14");
            EXPECT_EQ (Characters::ToString (numbers::pi, Precision::MaxSignificantDigits (4)), "3.142");  // 15... rounded up to 2
            EXPECT_EQ (Characters::ToString (numbers::pi, Precision::MaxSignificantDigits (5)), "3.1416"); // 5 rounded to 6!
            EXPECT_EQ (Characters::ToString (numbers::pi, Precision::MaxSignificantDigits (6)), "3.14159");
            EXPECT_EQ (Characters::ToString (numbers::pi, Precision::MaxSignificantDigits (7)), "3.141593");     // rounded != trunc
            EXPECT_EQ (Characters::ToString (numbers::pi, Precision::MaxSignificantDigits (8)), "3.1415927");    // rounded != trunc
            EXPECT_EQ (Characters::ToString (numbers::pi, Precision::MaxSignificantDigits (9)), "3.14159265");   // trunc fine
            EXPECT_EQ (Characters::ToString (numbers::pi, Precision::MaxSignificantDigits (10)), "3.141592654"); // 3 rounded up to 4
        }
    }
}

namespace {
    GTEST_TEST (Foundation_Characters, RemoveAt_)
    {
        Debug::TraceContextBumper ctx{"RemoveAt_"};
        String                    x = "123";
        x                           = x.RemoveAt (1);
        EXPECT_EQ (x, "13");
        x = x.RemoveAt (0, 2);
        EXPECT_TRUE (x.empty ());
    }
}

namespace {
    GTEST_TEST (Foundation_Characters, Iteration_)
    {
        Debug::TraceContextBumper ctx{"Iteration_"};
        {
            String x = "123";
            int    i = 0;
            for (auto c : x) {
                EXPECT_EQ (c, x[i]);
                ++i;
            }
            EXPECT_EQ (i, 3);
        }
    }
}

namespace {
    GTEST_TEST (Foundation_Characters, Repeat_)
    {
        Debug::TraceContextBumper ctx{"Repeat_"};
        {
            String x;
            String r = x.Repeat (5);
            EXPECT_TRUE (r.length () == 0);
        }
        {
            String x = "123";
            String r = x.Repeat (3);
            EXPECT_EQ (r.length (), 9u);
            EXPECT_EQ (r.SubString (3, 6), "123");
        }
    }
}

namespace {
    GTEST_TEST (Foundation_Characters, ReplacementForStripTrailingCharIfAny_)
    {
        Debug::TraceContextBumper ctx{"ReplacementForStripTrailingCharIfAny_"};
        auto StripTrailingCharIfAny = [] (const String& s, const Character& c) -> String { return s.EndsWith (c) ? s.SubString (0, -1) : s; };
        EXPECT_EQ (StripTrailingCharIfAny ("xxx", '.'), "xxx");
        EXPECT_EQ (StripTrailingCharIfAny ("xxx.", '.'), "xxx");
        EXPECT_EQ (StripTrailingCharIfAny ("xxx..", '.'), "xxx.");
    }
}

namespace {
    GTEST_TEST (Foundation_Characters, StringWithSequenceOfCharacter_)
    {
        Debug::TraceContextBumper ctx{"StringWithSequenceOfCharacter_"};
        {
            String              initialString = "012345";
            Sequence<Character> s1            = Sequence<Character>{initialString};
            s1.SetAt (3, 'E');
            EXPECT_EQ (String{s1}, "012E45");
        }
    }
}

namespace {
    GTEST_TEST (Foundation_Characters, LimitLength_)
    {
        Debug::TraceContextBumper ctx{"LimitLength_"};
        EXPECT_EQ (String{"12345"}.LimitLength (3), L"12\u2026");
        EXPECT_EQ (String{"12345"}.LimitLength (5), "12345");
    }
}

namespace {
    GTEST_TEST (Foundation_Characters, OperatorINSERT_ostream_)
    {
        Debug::TraceContextBumper ctx{"OperatorINSERT_ostream_"};
        wstringstream             out;
        out << String{"abc"};
        EXPECT_EQ (out.str (), L"abc");
    }
}

namespace {
    GTEST_TEST (Foundation_Characters, StringBuilder_)
    {
        Debug::TraceContextBumper ctx{"StringBuilder_"};
        {
            StringBuilder out;
            out << L"hi mom";
            EXPECT_EQ (out.str (), "hi mom");
            out += ".";
            EXPECT_EQ (out.str (), "hi mom.");
            EXPECT_EQ (out.As<String> (), "hi mom.");
            EXPECT_EQ (out.As<wstring> (), L"hi mom.");
        }
        {
            StringBuilder out{"x"};
            EXPECT_TRUE (out.As<String> () == "x");
        }
        {
            // data () is the buffer itself: by default UTF-8 code units, not characters
            StringBuilder out{"x"};
            out.Append (Character{static_cast<char32_t> (0xe9)});
            const auto& constOut = out;
            EXPECT_EQ (out.data ().size (), 3u);
            EXPECT_EQ (constOut.data ().size (), 3u);
            EXPECT_EQ (out.size (), 2u);
        }
    }
}

namespace {
    GTEST_TEST (Foundation_Characters, StringBuilder_AppendASCIIThenNotThenClearThenASCIIAgain_)
    {
        Debug::TraceContextBumper ctx{"StringBuilder_AppendASCIIThenNotThenClearThenASCIIAgain_"};
        // texts of lengths that put the first non-ASCII character in many positions of the blocks an Append copies at a time
        auto check = []<typename CHAR_T> (const basic_string<CHAR_T>& ascii, const basic_string<CHAR_T>& nonASCIISuffix) {
            for (size_t nAscii : {0u, 1u, 5u, 31u, 32u, 33u, 63u, 64u, 65u, 100u, 200u}) {
                basic_string<CHAR_T> a;
                for (size_t i = 0; i < nAscii; ++i) {
                    a += ascii[i % ascii.size ()];
                }
                basic_string<CHAR_T> mixed = a + nonASCIISuffix + a;
                String               expectedA{a}; // for these types String{} must agree with what the builder makes
                String               expectedMixed{mixed};
                StringBuilder        sb;
                sb.Append (span<const CHAR_T>{a});
                EXPECT_EQ (sb.As<String> (), expectedA);
                EXPECT_EQ (sb.size (), a.size ());
                sb.Append (span<const CHAR_T>{a});
                EXPECT_EQ (sb.As<String> (), expectedA + expectedA);
                sb.clear ();
                EXPECT_EQ (sb.As<String> (), String{});
                sb.Append (span<const CHAR_T>{mixed});
                EXPECT_EQ (sb.As<String> (), expectedMixed);
                EXPECT_EQ (sb.str (), expectedMixed);
                sb.Append (span<const CHAR_T>{a});
                EXPECT_EQ (sb.As<String> (), expectedMixed + expectedA);
                sb.clear (); // not ASCII was seen, but clear () forgets
                sb.Append (span<const CHAR_T>{a});
                EXPECT_EQ (sb.As<String> (), expectedA);
                EXPECT_EQ (sb.As<u8string> (), expectedA.As<u8string> ());
                sb = expectedMixed; // operator= clears, then appends
                EXPECT_EQ (sb.As<String> (), expectedMixed);
                sb = expectedA;
                EXPECT_EQ (sb.As<String> (), expectedA);
                sb.Append (expectedMixed);
                EXPECT_EQ (sb.As<String> (), expectedA + expectedMixed);
                sb = a.empty () ? String{} : expectedA;
                sb.Append (expectedA);
                EXPECT_EQ (sb.As<String> (), expectedA + (a.empty () ? String{} : expectedA));
            }
        };
        check (wstring{L"0123456789 abcdefghij"}, wstring{L"\u00e9\u20ac"});
        check (wstring{L"0123456789 abcdefghij"}, wstring{L"\u00e9"});
        check (u16string{u"0123456789 abcdefghij"}, u16string{u"\u00e9\u20ac"});
        check (u16string{u"0123456789 abcdefghij"}, u16string{u"\U0001f600"}); // surrogate pair
        check (u32string{U"0123456789 abcdefghij"}, u32string{U"\u00e9\u20ac"});
        check (u32string{U"0123456789 abcdefghij"}, u32string{U"\U0001f600"});
        check (u8string{u8"0123456789 abcdefghij"}, u8string{u8"\u00e9\u20ac"});
        {
            // char (ASCII) input must be ASCII: appended, and still fine after non-ASCII text, and after clear ()
            StringBuilder sb;
            sb << "abc"sv;
            EXPECT_EQ (sb.As<String> (), "abc");
            sb << L"\u00e9";
            sb << "def"sv;
            EXPECT_EQ (sb.As<String> (), String{L"abc\u00e9def"});
            sb.clear ();
            sb << "xyz";
            EXPECT_EQ (sb.As<String> (), "xyz");
            sb << 'q';
            EXPECT_EQ (sb.As<String> (), "xyzq");
        }
        {
            // Character, one at a time and as a span
            StringBuilder sb;
            sb.Append (Character{'a'});
            EXPECT_EQ (sb.As<String> (), "a");
            sb.Append (Character{static_cast<char32_t> (0x20ac)});
            EXPECT_EQ (sb.As<String> (), String{L"a\u20ac"});
            sb.clear ();
            Character cs[40];
            for (auto& c : cs) {
                c = Character{'z'};
            }
            sb.Append (span<const Character>{cs});
            EXPECT_EQ (sb.As<String> (), String{string (40, 'z')});
            cs[35] = Character{static_cast<char32_t> (0xe9)};
            sb.clear ();
            sb.Append (span<const Character>{cs});
            EXPECT_EQ (sb.size (), 40u);
            EXPECT_EQ (sb.As<String> ().length (), 40u);
            EXPECT_EQ (sb.As<String> ()[35], Character{static_cast<char32_t> (0xe9)});
            EXPECT_EQ (sb.As<String> ()[36], Character{'z'});
        }
        {
            // text written through data () is not assumed to be ASCII
            StringBuilder sb{"abc"};
            auto          d = sb.data ();
            d[1]            = static_cast<char8_t> (0xc3);
            d[2]            = static_cast<char8_t> (0xa9);
            EXPECT_EQ (sb.As<String> (), String{L"a\u00e9"});
        }
        {
            // the other buffer types take the same appends
            StringBuilder<StringBuilderSupport::Options<char32_t>> sb;
            sb << L"abc";
            sb << L"\u00e9";
            EXPECT_EQ (sb.As<String> (), String{L"abc\u00e9"});
            sb.clear ();
            sb << L"abc";
            EXPECT_EQ (sb.As<String> (), "abc");
        }
    }
}

namespace {
    GTEST_TEST (Foundation_Characters, Append_)
    {
        Debug::TraceContextBumper ctx{"Append_"};
        StringBuilder             result;
        Character                 buf[]{'a', 'b', 'c', 'd'};
        for (int i = 0; i < 10; ++i) {
            result.Append (span{buf});
        }
        EXPECT_EQ (result.size (), 4 * 10u);
        EXPECT_EQ (result, "abcdabcdabcdabcdabcdabcdabcdabcdabcdabcd");
        EXPECT_EQ ("a" + String{}, "a"); // we had bug in v2.0a100 and earlier with null string on RHS of operator+
    }
}

namespace {
    GTEST_TEST (Foundation_Characters, LocaleUNICODEConversions_)
    {
        Debug::TraceContextBumper ctx{"LocaleUNICODEConversions_"};
        EXPECT_TRUE (String{"abcdefgjij"}.AsNarrowSDKString (eIgnoreErrors) == "abcdefgjij"); // Failed due to bug in CodePageConverter::MapFromUNICODE before v3.0d2
        auto testRoundtrip = [] (const char* localName, const string& localMBString, const wstring& wideStr) {
            bool initializedLocale = false;
            try {
                locale l{localName};
                initializedLocale = true;
                EXPECT_TRUE (String::FromNarrowString (localMBString, l) == wideStr);
                EXPECT_TRUE (String{wideStr}.AsNarrowString (l) == localMBString);
            }
            catch (const runtime_error&) {
                // https://en.cppreference.com/w/cpp/locale/locale/locale says must throw std::runtime_error if invalid locale
                // if no such locale, just skip the test...
                DbgTrace ("e={}"_f, Characters::ToString (current_exception ()));
#if qCompilerAndStdLib_locale_utf8_string_convert_Buggy
                // sigh - fails to convert unicode characters
                SkipTestPart ("round trip not checked (qCompilerAndStdLib_locale_utf8_string_convert_Buggy)");
#else
                EXPECT_TRUE (not initializedLocale); // else means throw from conversion which would be bad
#endif
            }
            catch (...) {
                DbgTrace ("error: "_f, Characters::ToString (current_exception ()));
                EXPECT_TRUE (false); // I think docs say must throw std::runtime_error
            }
        };
        //testRoundtrip ("en_US.utf8", u8"z\u00df\u6c34\U0001d10b", L"zß水𝄋");
        testRoundtrip ("C", "fred", L"fred");
        testRoundtrip ("en_US.utf8", "\x7a\xc3\x9f\xe6\xb0\xb4\xf0\x9d\x84\x8b", L"zß水𝄋");
    }
}

namespace {
    GTEST_TEST (Foundation_Characters, MissingCharacterReplacementInCLocale_)
    {
        Debug::TraceContextBumper ctx{"MissingCharacterReplacementInCLocale_"};
        // The "C" locale is single-byte (ASCII-only on glibc), so it cannot encode U+FFFD, the default replacement
        // character - nor U+6C34
        const CodeCvt<wchar_t>::Options kReplaceWithFFFD_{.fInvalidCharacterReplacement = UTFConvert::Options::kDefaultMissingReplacementCharacter};
        const char    kBadByte_[]     = {'a', '\xFF', 'b'};
        const wchar_t kUnencodable_[] = {L'a', L'\u6C34', L'b'};

        // Decoding can always produce the replacement, so a replacement the locale cannot encode must not stop a CodeCvt
        // being constructed; encoding then throws on an invalid character, as if no replacement were given
        optional<CodeCvt<wchar_t>> cvt;
        EXPECT_NO_THROW (cvt.emplace (locale::classic (), kReplaceWithFFFD_));
        if (cvt) {
            wstring w;
            EXPECT_NO_THROW (w = cvt->Bytes2String<wstring> (as_bytes (span{kBadByte_})));
            EXPECT_EQ (w.size (), 3u);
            EXPECT_NE (w[1], L'?');
            EXPECT_THROW (cvt->String2Bytes<string> (span{kUnencodable_}), CharacterEncodingException);
        }

#if not qStroika_Foundation_Characters_SDKUseswchar_t
        // AllowMissingCharacterErrors, both ways, without throwing - and SDK2Wide with the real replacement: a '?' there
        // means it threw and caught internally, and fell back
        Common::ScopedUseLocale useCLocale{locale::classic ()};
        wstring                 w;
        EXPECT_NO_THROW (w = SDK2Wide (span{kBadByte_}, eIgnoreErrors));
        EXPECT_EQ (w.size (), 3u);
        EXPECT_NE (w[1], L'?');
        SDKString s;
        EXPECT_NO_THROW (s = Wide2SDK (span{kUnencodable_}, eIgnoreErrors));
        EXPECT_TRUE (s.size () >= 3 and s.front () == 'a' and s.back () == 'b') << s;
#endif
    }
}

namespace {
    GTEST_TEST (Foundation_Characters, UTF8DecodeReplacement_)
    {
        Debug::TraceContextBumper ctx{"UTF8DecodeReplacement_"};
        // Each malformed sequence decodes to one replacement character, and decoding goes on after it
        const char kBadByte_[]         = {'a', '\xFF', 'b'}; // never valid in UTF-8
        const char kBadContinuation_[] = {'\xC3', '(', 'b'}; // a lead byte, then no continuation byte
        const char kTruncated_[]       = {'a', '\xC3'};      // input ends inside a character
        auto       check               = [&]<typename CHAR_T> () {
            const CodeCvt<CHAR_T> cvt{
                UnicodeExternalEncodings::eUTF8,
                typename CodeCvt<CHAR_T>::Options{.fInvalidCharacterReplacement = UTFConvert::Options::kDefaultMissingReplacementCharacter}};
            using S              = basic_string<CHAR_T>;
            constexpr CHAR_T kR_ = static_cast<CHAR_T> (0xFFFD);
            S                s;
            EXPECT_NO_THROW (s = cvt.template Bytes2String<S> (as_bytes (span{kBadByte_})));
            EXPECT_EQ (s, (S{CHAR_T{'a'}, kR_, CHAR_T{'b'}}));
            EXPECT_NO_THROW (s = cvt.template Bytes2String<S> (as_bytes (span{kBadContinuation_})));
            EXPECT_EQ (s, (S{kR_, CHAR_T{'('}, CHAR_T{'b'}}));
            EXPECT_NO_THROW (s = cvt.template Bytes2String<S> (as_bytes (span{kTruncated_})));
            EXPECT_EQ (s, (S{CHAR_T{'a'}, kR_}));
            // and with no replacement, each still throws
            const CodeCvt<CHAR_T> strict{UnicodeExternalEncodings::eUTF8};
            EXPECT_THROW (strict.template Bytes2String<S> (as_bytes (span{kBadByte_})), CharacterEncodingException);
            EXPECT_THROW (strict.template Bytes2String<S> (as_bytes (span{kBadContinuation_})), CharacterEncodingException);
            EXPECT_THROW (strict.template Bytes2String<S> (as_bytes (span{kTruncated_})), CharacterEncodingException);
        };
        check.template operator()<char16_t> ();
        check.template operator()<char32_t> ();
        check.template operator()<wchar_t> ();
    }
}

namespace {
    GTEST_TEST (Foundation_Characters, LocaleUTF8DecodeReplacement_)
    {
        Debug::TraceContextBumper ctx{"LocaleUTF8DecodeReplacement_"};
        // A UTF-8 LOCALE's converter - not Stroika's own UTF-8 one (UTF8DecodeReplacement_) - replaces (or throws for) an invalid
        // byte, and a character the input ends inside of, losing nothing else - though codecvts report these oddly: libc++ an
        // invalid byte as partial, libstdc++ and libc++ a cut-off character as ok, keeping its first bytes in the mbstate_t
        optional<locale> utf8;
        for (const char* name : {"C.UTF-8", "en_US.UTF-8", "en_US.utf8", ".UTF-8"}) {
            try {
                utf8 = locale{name};
                break;
            }
            catch (const runtime_error&) {
            }
        }
        if (not utf8) {
            SkipTestPart ("no UTF-8 locale installed");
            return;
        }
        const char             kBadByte_[]       = {'a', '\xFF', 'b'};    // 0xFF is never valid in UTF-8
        const char             kComplete_[]      = {'a', '\xC3', '\xA9'}; // ends with a whole 2-byte character
        const char             kTruncated_[]     = {'a', '\xE9'};         // input ends inside a 3-byte character
        const char             kTruncated2_[]    = {'a', '\xE9', '\x80'}; // ... after 2 of its 3 bytes
        const char             kOnlyTruncated_[] = {'\xC3'};              // ... and has nothing else
        const CodeCvt<wchar_t> lenient{
            *utf8, CodeCvt<wchar_t>::Options{.fInvalidCharacterReplacement = UTFConvert::Options::kDefaultMissingReplacementCharacter}};
        const CodeCvt<wchar_t> strict{*utf8};
        EXPECT_EQ (lenient.Bytes2String<wstring> (as_bytes (span{kBadByte_})), (wstring{L'a', L'\xFFFD', L'b'}));
        EXPECT_THROW (strict.Bytes2String<wstring> (as_bytes (span{kBadByte_})), CharacterEncodingException);
        EXPECT_EQ (strict.Bytes2String<wstring> (as_bytes (span{kComplete_})), (wstring{L'a', L'\xE9'}));
        EXPECT_EQ (lenient.Bytes2String<wstring> (as_bytes (span{kTruncated_})), (wstring{L'a', L'\xFFFD'}));
        EXPECT_EQ (lenient.Bytes2String<wstring> (as_bytes (span{kTruncated2_})), (wstring{L'a', L'\xFFFD'}));
        EXPECT_EQ (lenient.Bytes2String<wstring> (as_bytes (span{kOnlyTruncated_})), (wstring{L'\xFFFD'}));
        EXPECT_THROW (strict.Bytes2String<wstring> (as_bytes (span{kTruncated_})), CharacterEncodingException);
        EXPECT_THROW (strict.Bytes2String<wstring> (as_bytes (span{kTruncated2_})), CharacterEncodingException);
        EXPECT_THROW (strict.Bytes2String<wstring> (as_bytes (span{kOnlyTruncated_})), CharacterEncodingException);
        // and decoding piecewise - as a stream does - the bytes of a character split between calls are kept for the next one
        span<const byte> from = as_bytes (span{kTruncated2_});
        wchar_t          buf[8];
        span<wchar_t>    got = strict.Bytes2Characters (&from, span{buf});
        EXPECT_EQ (wstring (got.begin (), got.end ()), L"a");
        EXPECT_EQ (from.size (), 2u); // the 2 bytes of the character the input ends inside of, unconsumed
    }
}

namespace {
    GTEST_TEST (Foundation_Characters, ConversionsDuringThreadExit_)
    {
        Debug::TraceContextBumper ctx{"ConversionsDuringThreadExit_"};
        // A thread_local destroyed after the per-thread conversion caches converts in its destructor - just what Trace
        // does from static destructors, after the main thread's thread_locals are gone. A conversion must not use its
        // cache then (ASan reports the use-after-free if it does).
        static atomic<bool> sConvertedOK{false};
        struct ConvertInDestructor_ {
            ~ConvertInDestructor_ ()
            {
                bool ok = String{"hi"}.AsNarrowSDKString (eIgnoreErrors) == "hi" and String{"hi"}.AsNarrowString (locale::classic ()) == "hi" and
                          String::FromNarrowString (string{"hi"}, locale::classic ()) == "hi";
#if not qStroika_Foundation_Characters_SDKUseswchar_t
                ok = ok and SDK2Wide (SDKString{"hi"}) == L"hi" and Wide2SDK (wstring{L"hi"}, eIgnoreErrors) == "hi";
#endif
                sConvertedOK = ok;
            }
        };
        std::thread{[] () {
            static thread_local ConvertInDestructor_ tConvertAtExit; // constructed before the caches, so destroyed after them
            (void)&tConvertAtExit;
            (void)String{"hi"}.AsNarrowSDKString (eIgnoreErrors); // builds this thread's caches
            (void)String{"hi"}.AsNarrowString (locale::classic ());
#if not qStroika_Foundation_Characters_SDKUseswchar_t
            (void)SDK2Wide (SDKString{"hi"});
#endif
        }}.join ();
        EXPECT_TRUE (sConvertedOK);
    }
}

namespace {
    // Threads iterating their own copies of one String share its rep - and, in Debug builds, the rep's count of outstanding
    // iterators, which each iteration changes from a const method on its copy. A lost update fails a Require as an iterator
    // ends; ThreadSanitizer reports the race even when none is lost.
    GTEST_TEST (Foundation_Characters, IterateCopiesOnThreads_)
    {
        Debug::TraceContextBumper ctx{"IterateCopiesOnThreads_"};
        const String              shared{"http"sv};
        atomic<bool>              allASCII{true};
        vector<std::thread>       threads;
        for (unsigned int t = 0; t < 4; ++t) {
            threads.emplace_back ([shared, &allASCII] () {
                const auto stopAt = chrono::steady_clock::now () + 1s;
                for (unsigned int i = 0; i < 1'000'000 and chrono::steady_clock::now () < stopAt; ++i) {
                    if (not shared.All ([] (Character c) { return c.IsASCII (); })) {
                        allASCII = false;
                    }
                }
            });
        }
        for (std::thread& th : threads) {
            th.join ();
        }
        EXPECT_TRUE (allASCII);
    }
}

namespace {
    GTEST_TEST (Foundation_Characters, SDKStringFollowsGlobalLocale_)
    {
        Debug::TraceContextBumper ctx{"SDKStringFollowsGlobalLocale_"};
#if not qStroika_Foundation_Characters_SDKUseswchar_t && not qStroika_Platform_MacOS
        // An SDKString is in the global locale's encoding - UTF-8 in the classic "C" locale, which means no encoding was chosen
        // (see SDKChar; #1266) - so every conversion must follow a change of global locale, back and forth, though
        // SDK2Wide/Wide2SDK keep their converters from call to call
        auto findLocale = [] (initializer_list<const char*> names) -> optional<locale> {
            for (const char* name : names) {
                try {
                    return locale{name};
                }
                catch (const runtime_error&) {
                }
            }
            return nullopt;
        };
        optional<locale> utf8           = findLocale ({"C.UTF-8", "en_US.UTF-8", "en_US.utf8"});
        optional<locale> latin1         = findLocale ({"en_US.ISO-8859-1", "en_US.iso88591", "de_DE.ISO-8859-1", "de_DE.iso88591"});
        const char       kEAcuteUTF8_[] = {'\xC3', '\xA9'};
        const string     kEAcuteUTF8Str_{kEAcuteUTF8_, 2};
        const char       kEAcuteLatin1_[] = {'\xE9'};
        const char       kInvalidUTF8_[]  = {'a', '\xFF', 'b'}; // 0xFF is never valid in UTF-8
        const wstring    kEAcute_ (1, L'\xE9');
        const String     kEAcuteString_{kEAcute_};
        auto             checkUTF8 = [&] (const locale& l) {
            Common::ScopedUseLocale use{l};
            EXPECT_EQ (SDK2Wide (span{kEAcuteUTF8_}), kEAcute_);
            EXPECT_EQ (SDK2Wide (span{kEAcuteUTF8_}, eIgnoreErrors), kEAcute_);
            EXPECT_EQ (Wide2SDK (kEAcute_), kEAcuteUTF8Str_);
            EXPECT_EQ (Wide2SDK (kEAcute_, eIgnoreErrors), kEAcuteUTF8Str_);
            EXPECT_EQ (kEAcuteString_.AsSDKString (), kEAcuteUTF8Str_);
            EXPECT_EQ (kEAcuteString_.AsSDKString (eIgnoreErrors), kEAcuteUTF8Str_);
            EXPECT_EQ (String::FromNarrowSDKString (kEAcuteUTF8Str_), kEAcuteString_);
            EXPECT_EQ (SDK2Wide (span{kInvalidUTF8_}, eIgnoreErrors), (wstring{L'a', L'\xFFFD', L'b'}));
            EXPECT_THROW (SDK2Wide (span{kInvalidUTF8_}), CharacterEncodingException);
        };
        checkUTF8 (locale::classic ());
        if (utf8) {
            checkUTF8 (*utf8);
            checkUTF8 (locale::classic ());
        }
        // Following a change of global locale shows only with a locale that is not UTF-8 - often none is installed (CI's
        // containers), and then this goes unchecked rather than marking the whole test skipped
        if (latin1) {
            for (int i = 0; i < 2; ++i) {
                {
                    Common::ScopedUseLocale useLatin1{*latin1};
                    EXPECT_EQ (SDK2Wide (span{kEAcuteLatin1_}), kEAcute_);
                    EXPECT_EQ (Wide2SDK (kEAcute_), string (kEAcuteLatin1_, 1));
                    EXPECT_EQ (kEAcuteString_.AsSDKString (), string (kEAcuteLatin1_, 1));
                }
                checkUTF8 (locale::classic ());
            }
        }

        // An explicit locale is that locale's own encoding, whatever the global one - "C" included - alternating
        if (utf8) {
            for (int i = 0; i < 2; ++i) {
                EXPECT_EQ (kEAcuteString_.AsNarrowString (*utf8), kEAcuteUTF8Str_);
                EXPECT_THROW (kEAcuteString_.AsNarrowString (locale::classic ()), runtime_error);
                EXPECT_EQ (String::FromNarrowString (span{kEAcuteUTF8_}, *utf8), kEAcuteString_);
                EXPECT_THROW (String::FromNarrowString (span{kEAcuteUTF8_}, locale::classic ()), runtime_error);
            }
        }
#else
        SkipTestPart ("an SDKString's encoding does not depend on the locale here");
#endif
    }
}

namespace {
    GTEST_TEST (Foundation_Characters, Split_)
    {
        Debug::TraceContextBumper ctx{"Split_"};
        struct Case_ {
            String           fText;
            Sequence<String> fParts;
        };
        for (const Case_& c : initializer_list<Case_>{
                 {"a,,b", {"a", "", "b"}},
                 {",a,", {"", "a", ""}},
                 {",", {"", ""}},
                 {"", {""}},
                 {"a b", {"a b"}},
                 {u"\u00e9,\U0001F600,\u4e00", {u"\u00e9", u"\U0001F600", u"\u4e00"}},
             }) {
            EXPECT_EQ (c.fText.Split ({','}), c.fParts);
            EXPECT_EQ (c.fText.Split ([] (Character ch) { return ch == ','; }), c.fParts);
            EXPECT_EQ (c.fText.Split (","_RegEx), c.fParts);
            // Tokenize () gives the same, but for the empty ones
            EXPECT_EQ (c.fText.Tokenize ({','}), c.fParts.Where ([] (const String& i) { return not i.empty (); }));
        }
        EXPECT_EQ (String{"a,b;c"}.Split ({',', ';'}), (Sequence<String>{"a", "b", "c"}));
        EXPECT_EQ (String{"1 - 2 -  - 3"}.Split (" - "_RegEx), (Sequence<String>{"1", "2", "", "3"}));
        EXPECT_THROW ((void)String{"abc"}.Split ("x*"_RegEx), runtime_error); // a separator of nothing
    }
    GTEST_TEST (Foundation_Characters, Tokenize_)
    {
        Debug::TraceContextBumper ctx{"Tokenize_"};
        using Containers::Set;
        {
            String           t{"ABC DEF G"};
            Sequence<String> tt{t.Tokenize ()};
            EXPECT_EQ (tt.size (), 3u);
            EXPECT_EQ (tt[1], "DEF");
        }
        {
            String t{"foo=   7"};
            auto   tt = t.Tokenize (Containers::Set<Character>{'=', ' '});
            EXPECT_EQ (tt.length (), 2u);
            EXPECT_EQ (tt[0], "foo");
            EXPECT_EQ (tt[1], "7");
        }
        {
            String t{"foo=   7"};
            auto   tt = t.Tokenize (Containers::Set<Character>{'='});
            EXPECT_EQ (tt.length (), 2u);
            EXPECT_EQ (tt[0], "foo");
            EXPECT_EQ (tt[1], "   7");
        }
        {
            String t{"           \n foo=   7"};
            auto   tt = t.Tokenize ({'='});
            EXPECT_EQ (tt.length (), 2u);
            EXPECT_EQ (tt[0].Trim (), "foo");
            EXPECT_EQ (tt[1], "   7");
            EXPECT_EQ (tt[1].Trim (), "7");
        }
        {
            String t{"MemTotal:        3082000 kB"};
            auto   tt = t.Tokenize ({':', ' ', '\t'});
            EXPECT_EQ (tt.length (), 3u);
            EXPECT_EQ (tt[0], "MemTotal");
            EXPECT_EQ (tt[1], "3082000");
            EXPECT_EQ (tt[2], "kB");
        }
        {
            String t{"a|b| c"};
            auto   tt = t.Tokenize ("\\|"_RegEx);
            EXPECT_EQ (tt.length (), 3u);
            EXPECT_EQ (tt[0], "a");
            EXPECT_EQ (tt[1], "b");
            EXPECT_EQ (tt[2], " c");
        }
        {
            // separators at either end, and several in a row, make no empty tokens - with each kind of separator
            EXPECT_EQ (String{"|a||b|"}.Tokenize ("\\|"_RegEx), (Sequence<String>{"a", "b"}));
            EXPECT_EQ (String{"|a||b|"}.Tokenize ({'|'}), (Sequence<String>{"a", "b"}));
            EXPECT_EQ (String{" a  b "}.Tokenize (), (Sequence<String>{"a", "b"}));
        }
    }
}

namespace {
    GTEST_TEST (Foundation_Characters, CompareLHSRHS_)
    {
        Debug::TraceContextBumper ctx{"CompareLHSRHS_"};
        const wchar_t*            i = L"One";
        Characters::String        n = "Two";
        if (i == n) {
            EXPECT_TRUE (false);
        }
        if (n == i) {
            EXPECT_TRUE (false);
        }
        EXPECT_TRUE (i != n);
        EXPECT_TRUE (n != i);
    }
}

namespace {
    GTEST_TEST (Foundation_Characters, SubString_)
    {
        Debug::TraceContextBumper ctx{"SubString_"};
        {
            String tmp{"This is good"};
            EXPECT_EQ (tmp.SubString (5), "is good");
        }
        {
            const String kTest_{"a=b"_k};
            const String kLbl2LookFor_{"a="_k};
            String       tmp;
            if (kTest_.Find (kLbl2LookFor_)) {
                tmp = String{kTest_.SubString (kLbl2LookFor_.length ())};
            }
            EXPECT_TRUE (tmp == "b");
        }
    }
}

namespace {
    struct NotPrintable_ {};
    // whether each call compiles - asked in a template, where an invalid call makes a requires-expression false, not ill-formed
    template <typename T>
    concept ICharactersToString_ = requires (const T& t) { Characters::ToString (t); };
    template <typename T>
    concept ICharactersToStringSensitive_ = requires (const T& t) { Characters::ToString (t, eShowSensitiveData); };
    template <typename T>
    concept IStringBuilderAppends_ = requires (StringBuilder<>& sb, const T& t) { sb << t; };
    struct ConvertsToBool_ {
        operator bool () const
        {
            return true;
        }
    };

    GTEST_TEST (Foundation_Characters, ToString_)
    {
        Debug::TraceContextBumper ctx{"ToString_"};
        EXPECT_EQ (ToString (3), "3");
        EXPECT_EQ (ToString (3u, ios_base::hex), "0x3");
        EXPECT_EQ (ToString (3u), "3");
        EXPECT_TRUE (ToString (1.0).StartsWith ("1"));
        EXPECT_EQ (ToString ("abc"), "abc");
        EXPECT_EQ (ToString (String{"abc"}), "abc");
        EXPECT_EQ (ToString ((initializer_list<int>{3, 4, 5})), "[ 3, 4, 5 ]");
        {
            using namespace Memory;
            constexpr byte kSample_[] = {0x94_b, 0x55_b, 0x1f_b}; // note format may change - and if ascii - format is different
            Memory::BLOB   b{begin (kSample_), end (kSample_)};
            EXPECT_EQ (b.ToString (), "[3 bytes: 94551f]");
            EXPECT_EQ (Characters::ToString (b), "[3 bytes: 94551f]");
        }
        {
            constexpr int ca[3]{1, 3, 5};
            int           a[3]{1, 3, 5};
            EXPECT_EQ (Characters::ToString (ca), "[ 1, 3, 5 ]");
            EXPECT_EQ (Characters::ToString (a), "[ 1, 3, 5 ]");
        }
        {
            EXPECT_EQ (Characters::ToString (atomic<int>{3}), "3");
        }
        {
            // each alternative must reach its own ToString, even one declared after variant's (the integers)
            EXPECT_EQ (Characters::ToString (variant<String, unsigned int>{33u}), "33");
            EXPECT_EQ (Characters::ToString (variant<String, int>{-3}), "-3");
            EXPECT_EQ (Characters::ToString (variant<String, unsigned int>{String{"abc"}}), "abc");
        }
        {
            // only a bool prints as true/false: nothing converts to bool to get there
            EXPECT_EQ (Characters::ToString (true), "true");
            EXPECT_EQ (Characters::ToString (false), "false");
            static_assert (Characters::IToString<bool>);
            static_assert (not Characters::IToString<ConvertsToBool_>);
        }
        {
            // a raw pointer prints its address, as "{}"_f prints a void* - but a character pointer is a C string
            int        i    = 3;
            const int* p    = &i;
            String     addr = "{}"_f(static_cast<const void*> (p));
            EXPECT_TRUE (addr.StartsWith ("0x"));
            EXPECT_EQ (Characters::ToString (p), addr);
            EXPECT_EQ (Characters::ToString (&i), addr);
#if not qStroika_HasComponent_fmtlib // fmtlib refuses a non-void pointer outright (a static_assert), before it looks for any formatter
            EXPECT_EQ ("{}"_f(p), addr);
#endif
            EXPECT_EQ (Characters::ToString (static_cast<const char*> ("abc")), "abc");
        }
        {
            // a view of a buffer is copied - so the String (and _f, which formats with it) does not change when the buffer does
            string       buf{"abc"};
            u16string    buf16{u"abc"};
            const String s   = Characters::ToString (string_view{buf});
            const String s16 = Characters::ToString (u16string_view{buf16});
            buf[0]           = 'x';
            buf16[0]         = u'x';
            EXPECT_EQ (s, "abc");
            EXPECT_EQ (s16, "abc");
        }
        {
            // IToString is true just for what Characters::ToString can print - so a shared_ptr to anything else prints its address
            static_assert (Characters::IToString<int> and Characters::IToString<String> and Characters::IToString<vector<int>> and
                           Characters::IToString<const int*>);
            static_assert (not Characters::IToString<NotPrintable_>);
            static_assert (not Common::StdCompat::formattable<NotPrintable_, wchar_t>);
            // ... and Characters::ToString, and a StringBuilder's <<, take just that (or, <<, what Append takes) - so asking about a
            // call answers truly, not yes for every type with only the body failing: a container, optional, pair or the like too
            static_assert (ICharactersToString_<int> and ICharactersToStringSensitive_<int> and IStringBuilderAppends_<int> and
                           IStringBuilderAppends_<string_view>);
            static_assert (ICharactersToString_<optional<int>> and ICharactersToString_<vector<int>> and
                           ICharactersToString_<pair<int, String>> and ICharactersToString_<tuple<int, String>> and
                           ICharactersToString_<variant<int, String>> and ICharactersToString_<Common::KeyValuePair<int, String>> and
                           ICharactersToStringSensitive_<optional<int>> and ICharactersToStringSensitive_<vector<int>>);
            static_assert (not ICharactersToString_<NotPrintable_> and not ICharactersToStringSensitive_<NotPrintable_> and
                           not IStringBuilderAppends_<NotPrintable_>);
            static_assert (not ICharactersToString_<optional<NotPrintable_>> and not ICharactersToString_<vector<NotPrintable_>> and
                           not ICharactersToString_<pair<int, NotPrintable_>> and not ICharactersToString_<tuple<int, NotPrintable_>> and
                           not ICharactersToString_<variant<int, NotPrintable_>> and not ICharactersToString_<Common::KeyValuePair<int, NotPrintable_>> and
                           not ICharactersToStringSensitive_<optional<NotPrintable_>> and
                           not ICharactersToStringSensitive_<vector<NotPrintable_>> and not IStringBuilderAppends_<optional<NotPrintable_>>);
            EXPECT_TRUE (Characters::ToString (make_shared<NotPrintable_> ()).StartsWith ("0x"));
        }
        {
            EXPECT_EQ (Characters::ToString (make_tuple (1, 2, 3)), "{1, 2, 3}");
            EXPECT_EQ (Characters::ToString (make_tuple (1, 2, 3, 4)), "{1, 2, 3, 4}");
        }
        {
            auto   sp = make_shared<int> (3);
            String a  = "{}"_f(sp);
            DbgTrace ("a={}"_f, a);
        }
        {
            // A filesystem::path is a range of paths, but must format as one path, not as [dir, file.txt] - Stroika's
            // formatter, unless the library has the C++26 one (__cpp_lib_format_path)
            const filesystem::path p{"dir/file.txt"};
            String                 narrow = "{}"_f(p);
            String                 wide   = L"{}"_f(p);
            EXPECT_TRUE (narrow.Contains ("file.txt") and not narrow.Contains ("["));
            EXPECT_TRUE (wide.Contains ("file.txt") and not wide.Contains ("["));
        }
    }
}

namespace {
    GTEST_TEST (Foundation_Characters, SetOfStringCTORIssue_)
    {
        Debug::TraceContextBumper ctx{"SetOfStringCTORIssue_"};
        optional<String>          optString{String{}};
        Containers::Set<String>   s{*optString};
    }
}

namespace {
    GTEST_TEST (Foundation_Characters, UnicodeStringLiterals_)
    {
        Debug::TraceContextBumper ctx{"UnicodeStringLiterals_"};
        {
            const char16_t microChars16[] = u"\u00B5";
            const char32_t microChars32[] = U"\U000000B5";
            EXPECT_TRUE (0x00B5 == microChars16[0]);
            EXPECT_TRUE (0x00B5 == microChars32[0]);
            EXPECT_TRUE (sizeof (microChars16) == 2 * 2);
            EXPECT_TRUE (sizeof (microChars32) == 2 * 4);
            EXPECT_TRUE (String{microChars16}.size () == 1);
            EXPECT_TRUE (String{microChars32}.size () == 1);
        }
        {
            // Argument must be "45 µs"
            auto test45mus = [] (const String& a) {
                {
                    Memory::StackBuffer<wchar_t> ignored1;
                    auto                         rhsSpan = a.GetData (&ignored1);
                    EXPECT_TRUE (rhsSpan.size () == 5);
                }
                StringBuilder b;
                b += a;
                EXPECT_TRUE (a == b);
                EXPECT_TRUE (a.size () == 5);
                EXPECT_TRUE (a[3].GetCharacterCode () == 0x00b5);
                EXPECT_TRUE (a[4] == 's');
            };
            test45mus (String{L"45 \u00b5s"});
            test45mus (String{u"45 \u00b5s"});
            test45mus (String{U"45 \u00b5s"});
            test45mus (String{u8"45 \u00b5s"}); // sadly u8"µ" doesn't work everywhere cuz using file BOM apparently not standardized, and using u8 apparantly has no impact on charset interpretation of successive source bytes

            {
                // Bug in UTF conversion discovered in RFL UMLS data conversion -- LGP 2023-12-02
                {
                    u16string l = u"Fluorouracil\u00c2\u00ae"; // ORIG TEST
                    String    t1{l};
                    String    t2{t1.AsUTF8 ()};
                    EXPECT_TRUE (t1 == t2);
                }
                {
                    // narrowed/simplified test
                    u16string test     = u"\u00c2";
                    u8string  testAsU8 = String{test}.AsUTF8 ();
                    EXPECT_TRUE (testAsU8 == u8"\u00c2"); //u8"\xc382"); // according to https://www.utf8-chartable.de/
                    String    readingThatUTF8{testAsU8};
                    u16string ttt = readingThatUTF8.AsUTF16 ();
                    EXPECT_TRUE (readingThatUTF8.length () == 1);
                    EXPECT_TRUE (readingThatUTF8 == test);
                }
            }
        }
    }
}

namespace {
    GTEST_TEST (Foundation_Characters, Utf8Conversions_)
    {
        Debug::TraceContextBumper ctx{"Utf8Conversions_"};
        {
            EXPECT_TRUE (String::FromUTF8 (u8"phred") == String{"phred"});
            // Need char8_t to use this constructor
            EXPECT_TRUE (String{u8"phred"} == String{"phred"});
        }
        {
            StringBuilder tmp;
            tmp.Append (String::FromUTF8 (u8"€"));
            Verify (tmp.str () == L"€");
        }
        {
            EXPECT_TRUE (u8"שלום" == String::FromUTF8 (u8"שלום").AsUTF8<u8string> ());
            EXPECT_TRUE (u8string{u8"phred"} == String::FromUTF8 (u8string{u8"phred"}).AsUTF8<u8string> ());
            EXPECT_TRUE (u8string{u8"שלום"} == String::FromUTF8 (u8string{u8"שלום"}).AsUTF8<u8string> ());
        }
        {
            EXPECT_TRUE (u8string{u8"phred"} == String::FromUTF8 (u8"phred").AsUTF8<u8string> ());
            EXPECT_TRUE (u8string{u8"שלום"} == String::FromUTF8 (u8"שלום").AsUTF8<u8string> ());
        }
        { // clang-format off
            // examples from https://en.wikipedia.org/wiki/UTF-8#Encoding
            {
                char8_t dollarSign[] = u8"$";
                EXPECT_TRUE (sizeof (dollarSign) == 2);
                EXPECT_TRUE (dollarSign[0] == 0x0024);
                EXPECT_TRUE (UTFConvert::NextCharacter (span<const char8_t>{dollarSign}) == 1u);
                EXPECT_TRUE (dollarSign[*UTFConvert::NextCharacter (span<const char8_t>{dollarSign})] == '\0');
                EXPECT_TRUE (UTFConvert::ComputeCharacterLength (span<const char8_t>{dollarSign}) == 2u); // Nul byte
            }
            {
                //char8_t poundSign[] = u8"£";
                char8_t poundSign[] = u8"\u00a3";
                static_assert (sizeof (poundSign) == 3);
                EXPECT_TRUE (UTFConvert::NextCharacter (span<const char8_t>{poundSign}) == 2u);
                EXPECT_TRUE (poundSign[*UTFConvert::NextCharacter (span<const char8_t>{poundSign})] == '\0');
                EXPECT_TRUE (UTFConvert::ComputeCharacterLength (span<const char8_t>{poundSign}) == 2u); // Nul byte
            }
            {
                char8_t devanagari[] = u8"\u0939";
                //char8_t devanagari[] = u8"ह";
                static_assert (sizeof (devanagari) == 4);
                EXPECT_TRUE (UTFConvert::NextCharacter (span<const char8_t>{devanagari}) == 3u);
                EXPECT_TRUE (devanagari[*UTFConvert::NextCharacter (span<const char8_t>{devanagari})] == '\0');
                EXPECT_TRUE (UTFConvert::ComputeCharacterLength (span<const char8_t>{devanagari}) == 2u); // Nul byte
            }
            {
                char8_t euroSign[] = u8"\u0939";
                //char8_t euroSign[] = u8"€";
                static_assert (sizeof (euroSign) == 4);
                EXPECT_TRUE (UTFConvert::NextCharacter (span<const char8_t>{euroSign}) == 3u);
                EXPECT_TRUE (euroSign[*UTFConvert::NextCharacter (span<const char8_t>{euroSign})] == '\0');
                EXPECT_TRUE (UTFConvert::ComputeCharacterLength (span<const char8_t>{euroSign}) == 2u); // Nul byte
            }
            {
                char8_t hangull[] = u8"\uD55C";
                //char8_t hangull[] = u8"한";
                static_assert (sizeof (hangull) == 4);
                EXPECT_TRUE (UTFConvert::NextCharacter (span<const char8_t>{hangull}) == 3u);
                EXPECT_TRUE (hangull[*UTFConvert::NextCharacter (span<const char8_t>{hangull})] == '\0');
                EXPECT_TRUE (UTFConvert::ComputeCharacterLength (span<const char8_t>{hangull}) == 2u); // Nul byte
            }
            {
                char8_t hwair[] = u8"\U00010348";
                //char8_t hwair[] = u8"𐍈";
                static_assert (sizeof (hwair) == 5);
                EXPECT_TRUE (UTFConvert::NextCharacter (span<const char8_t>{hwair}) == 4u);
                EXPECT_TRUE (hwair[*UTFConvert::NextCharacter (span<const char8_t>{hwair})] == '\0');
                EXPECT_TRUE (UTFConvert::ComputeCharacterLength (span<const char8_t>{hwair}) == 2u); // Nul byte
            }
        }
        {
            // Assure we properly document/TREAT the case of 'SOURCE EXHAUSTED'
                //char8_t poundSign[] = u8"£";
                char8_t poundSign[] = u8"\u00a3";
                static_assert (sizeof (poundSign) == 3);
                EXPECT_TRUE (UTFConvert::NextCharacter (span<const char8_t>{poundSign}) == 2u);
                UTFConvert c;
                Character outBuf[1024];
                auto a = c.ConvertQuietly (span<const char8_t>{&poundSign[0], 1}, span<Character> {outBuf});
                EXPECT_TRUE (a.fSourceConsumed == 0 and a.fTargetProduced == 0);
                EXPECT_TRUE (a.fStatus == UTFConvert::ConversionStatusFlag::sourceExhausted );
                try {
                    c.Convert (span<const char8_t>{&poundSign[0], 1}, span<Character> {outBuf});
                    EXPECT_TRUE (false);   // not reached
                }
                catch (...) {
                    // good
                }
        }
        {
            // Intentionally no operator+ etc stuff for utf8 because type of u8"" is same as "", so no way to overload
        }
    }
    // clang-format on
}

namespace {
    GTEST_TEST (Foundation_Characters, Utf16Conversions_)
    {
        Debug::TraceContextBumper ctx{"Utf16Conversions_"};
        {
            EXPECT_TRUE (u16string{u"phred"} == String{u16string{u"phred"}}.AsUTF16 ());
            EXPECT_TRUE (u16string{u"שלום"} == String{u16string{u"שלום"}}.AsUTF16 ()); // @todo CORRECT but misleading since file encoding doesnt match these characters
        }
        {
            EXPECT_TRUE (u16string{u"phred"} == String{u"phred"}.AsUTF16 ());
            EXPECT_TRUE (u16string{u"שלום"} == String{u"שלום"}.AsUTF16 ());
        }
        {
            StringBuilder tmp;
            tmp = tmp.As<String> () + u"phred";
            tmp += u"שלום";
            Verify (tmp == u"phredשלום");
        }
        {
            StringBuilder tmp;
            tmp += u"שלום";
            Verify (tmp.str () == u"שלום");
        }
        {
            StringBuilder tmp;
            tmp.Append (u"שלום");
            Verify (tmp.str () == u"שלום");
            //Verify (tmp.length () == 4);
        }
        {
            StringBuilder tmp;
            tmp += u"שלום";
            Verify (tmp.str () == u"שלום");
        }
        {
            StringBuilder tmp;
            tmp.Append (u"€");
            Verify (tmp.str () == u"€");
        }
        {
            // test surrogates
            // From https://en.wikipedia.org/wiki/UTF-16
            // http://www.fileformat.info/info/unicode/char/2008a/index.htm
            static const u16string kTestWithSurrogates_ = u16string{u"\U0002008A"};
            EXPECT_TRUE (kTestWithSurrogates_.size () == 2);
            EXPECT_TRUE (kTestWithSurrogates_ == String{kTestWithSurrogates_}.AsUTF16 ());
            EXPECT_TRUE (String{kTestWithSurrogates_}.length () == 1);
            EXPECT_TRUE (String{kTestWithSurrogates_}.AsUTF16 ().length () == 2);
        }
        {
            // a view of a literal with a character outside the BMP - a surrogate pair in UTF-16, which char16_t is, and wchar_t is
            // on Windows - is still one character
            constexpr u16string_view kU16{u"a\U0001F600b"sv};
            constexpr wstring_view   kWide{L"a\U0001F600b"sv};
            for (const String& s : {String{kU16}, String{kWide}, String::FromStringConstant (kWide)}) {
                EXPECT_EQ (s.size (), 3u);
                EXPECT_TRUE (s[1] == Character{U'\U0001F600'});
                EXPECT_EQ (s, String{U"a\U0001F600b"sv});
            }
        }
        {
            // https://www.informit.com/articles/article.aspx?p=2274038&seqNum=10 SURROGATE SAMPLES
            {
                constexpr auto ch = Character{char32_t (0x10000)};
                EXPECT_TRUE ((ch.IsSurrogatePair () and ch.GetSurrogatePair () == pair{static_cast<char16_t> (0xD800), static_cast<char16_t> (0xDC00)}));
                EXPECT_TRUE ((ch == Character{0xD800, 0xDC00}));
            }
            {
                constexpr auto ch = Character{char32_t (0x10E6D)};
                EXPECT_TRUE ((ch.IsSurrogatePair () and ch.GetSurrogatePair () == pair{static_cast<char16_t> (0xD803), static_cast<char16_t> (0xDE6D)}));
                EXPECT_TRUE ((ch == Character{0xD803, 0xDE6D}));
            }
            {
                constexpr auto ch = Character{char32_t (0x1D11E)};
                EXPECT_TRUE ((ch.IsSurrogatePair () and ch.GetSurrogatePair () == pair{static_cast<char16_t> (0xD834), static_cast<char16_t> (0xDD1E)}));
                EXPECT_TRUE ((ch == Character{0xD834, 0xDD1E}));
            }
            {
                constexpr auto ch = Character{char32_t (0x10FFFF)};
                EXPECT_TRUE ((ch.IsSurrogatePair () and ch.GetSurrogatePair () == pair{static_cast<char16_t> (0xDBFF), static_cast<char16_t> (0xDFFF)}));
                EXPECT_TRUE ((ch == Character{0xDBFF, 0xDFFF}));
            }
        }
    }
}

namespace {
    GTEST_TEST (Foundation_Characters, Utf32Conversions_)
    {
        Debug::TraceContextBumper ctx{"Utf32Conversions_"};
        {
            EXPECT_TRUE (u32string{U"phred"} == String{u32string{U"phred"}}.AsUTF32 ());
            EXPECT_TRUE (u32string{U"שלום"} == String{u32string{U"שלום"}}.AsUTF32 ());
            //            EXPECT_TRUE (u32string{U"שלום"}.size () == 4);
            //           EXPECT_TRUE (String{u32string{U"שלום"}}.size () == 4);
        }
        {
            EXPECT_TRUE (u32string{U"phred"} == String{U"phred"}.AsUTF32 ());
            EXPECT_TRUE (u32string{U"שלום"} == String{U"שלום"}.AsUTF32 ());
            EXPECT_TRUE (String{U"שלום"} == String{u"שלום"});
        }
        {
            using namespace SampleUNICODE_::RawConstants_;
            EXPECT_TRUE (String{Heb1_::k8_}.size () == 4);
            EXPECT_TRUE (String{Heb1_::k16_}.size () == 4);
            EXPECT_TRUE (String{Heb1_::k32_}.size () == 4);
            EXPECT_TRUE (String{Heb1_::kWide_}.size () == 4);
            EXPECT_TRUE (String{Heb1_::k8_} == String{Heb1_::k16_} and String{Heb1_::k16_} == String{Heb1_::k32_} and
                         String{Heb1_::k32_} == String{Heb1_::kWide_});
            StringBuilder tmp;
            tmp += Heb1_::k8_;
            EXPECT_TRUE (tmp.length () == 4);
            EXPECT_TRUE (tmp.str () == Heb1_::k8_);
            EXPECT_TRUE (tmp.str () == Heb1_::kWide_);
        }
        {
            StringBuilder tmp;
            tmp.Append (u8"שלום");
            //   EXPECT_TRUE (tmp.size () == 4);
            EXPECT_TRUE (tmp.str () == u8"שלום");
        }
        {
            StringBuilder tmp;
            tmp += U"שלום";
            EXPECT_TRUE (tmp.str () == U"שלום");
        }
    }
}

namespace {
    GTEST_TEST (Foundation_Characters, vswprintf_on_2_strings_longish_Buggy_)
    {
        Debug::TraceContextBumper ctx{"vswprintf_on_2_strings_longish_Buggy_"};
        String                    b = L"…";
        try {
            String x = "{}"_f(b);
            EXPECT_TRUE (x == b);
        }
        catch (...) {
            EXPECT_TRUE (false); // means we have the bug...
        }
    }
}

namespace {
    GTEST_TEST (Foundation_Characters, StringAs_)
    {
        Debug::TraceContextBumper ctx{"StringAs_"};
        EXPECT_TRUE (String{"hi mom"}.AsASCII () == "hi mom");
        {
            try {
                string a2 = String{u"שלום"}.AsASCII (); // throws
                EXPECT_TRUE (false);                    // not reached
            }
            catch (...) {
                // good
            }
        }
    }
}

namespace {
    GTEST_TEST (Foundation_Characters, StringAscii_CTORs_)
    {
        Debug::TraceContextBumper ctx{"StringAscii_CTORs_"};
        (void)String{"a"};
        try {
            (void)String{"\x81"};
            EXPECT_TRUE (false); // not reached
        }
        catch (...) {
            // good
        }
    }
}

namespace {
    GTEST_TEST (Foundation_Characters, StdStringMoveCTORs_)
    {
        Debug::TraceContextBumper ctx{"StdStringMoveCTORs_"};
        {
            wstring stuff{L"abc"};
            String  a{move (stuff)};
            EXPECT_TRUE (a == "abc");
        }
    }
}

namespace {
    GTEST_TEST (Foundation_Characters, Latin1_Tests_)
    {
        Debug::TraceContextBumper ctx{"Latin1_Tests_"};
        /**
         *  Be careful with signed/unsigned issues using Latin1 characters and string
         *      A few random characters selected from https://en.wikipedia.org/wiki/Latin-1_Supplement
         */
        string plainAsciiTest = "fred";
        string nonAsciiLatin1Test;
        {
            constexpr unsigned char kMicroSign            = 0xb5;
            constexpr unsigned char kCedilla              = 0xb8;
            constexpr unsigned char kInvertedQuestionMark = 0xbf;
#if defined(_MSC_VER)
            // other compilers don't seem to allow this check, and one compiler enuf to verify I have the right codes
            static_assert (kMicroSign == static_cast<unsigned char> ('µ'));
            static_assert (kCedilla == static_cast<unsigned char> ('¸'));
            static_assert (kInvertedQuestionMark == static_cast<unsigned char> ('¿'));
#endif
            nonAsciiLatin1Test = string{{(char)kMicroSign, (char)kCedilla, (char)kInvertedQuestionMark}};
            Assert (nonAsciiLatin1Test.length () == 3 and static_cast<unsigned char> (nonAsciiLatin1Test[1]) == kCedilla);
        }
        {
            EXPECT_TRUE (String{plainAsciiTest} == String{plainAsciiTest});
            try {
                [[maybe_unused]] auto ignored = String{nonAsciiLatin1Test};
                EXPECT_TRUE (false);
            }
            catch (...) {
                // good
            }
            String latin1AsStr = String::FromLatin1 (nonAsciiLatin1Test);
            EXPECT_TRUE (latin1AsStr.length () == nonAsciiLatin1Test.length ());
            for (size_t i = 0; i < nonAsciiLatin1Test.length (); ++i) {
                EXPECT_EQ (latin1AsStr[i].GetCharacterCode (), static_cast<unsigned char> (nonAsciiLatin1Test[i]));
            }
        }
        {
            String aaa = L"\u00b5"; // see https://www.cogsci.ed.ac.uk/~richard/utf-8.cgi?input=b5&mode=hex
            Assert (aaa.length () == 1);
            u8string aaa8 = aaa.As<u8string> ();
            Assert (aaa8.length () == 2 and aaa8[0] == 0xc2 and aaa8[1] == 0xb5);
        }
    }
}

namespace {
    GTEST_TEST (Foundation_Characters, CodeCVT_)
    {
        Debug::TraceContextBumper ctx{"CodeCVT_"};
        auto                      codeCvtChar16Test = [] (CodeCvt<char16_t> ccvt) {
            constexpr char16_t        someRandomText[] = u"hello mom";
            span<const char16_t>      someRandomTextSpan{someRandomText, Characters::CString::Length (someRandomText)};
            Memory::StackBuffer<byte> targetBuf{ccvt.ComputeTargetByteBufferSize (someRandomTextSpan)};
            auto                      b = ccvt.Characters2Bytes (someRandomTextSpan, span{targetBuf});
            EXPECT_TRUE (b.size () == 9 and b[0] == static_cast<byte> ('h'));
        };
        {
            // simple fast converter from char16_t characters <-> UTF-8
            CodeCvt<char16_t> codeCvt1{};
            codeCvtChar16Test (codeCvt1);
            DISABLE_COMPILER_MSC_WARNING_START (4996)
            // CodeCvt between char16_t characters <-> UTF-8 using std::codecvt<char16_t, char8_t, std::mbstate_t>
            CodeCvt<char16_t> codeCvt2 = CodeCvt<char16_t>::mkFromStdCodeCvt<std::codecvt<char16_t, char8_t, std::mbstate_t>> ();
            DISABLE_COMPILER_MSC_WARNING_END (4996)
            codeCvtChar16Test (codeCvt2);
            {
                // any class derived from std::codecvt wraps the same way - here an application's own
                DISABLE_COMPILER_MSC_WARNING_START (4996)
                struct AppCodeCvt_ : std::codecvt<char16_t, char8_t, std::mbstate_t> {};
                static_assert (IStdCodeCVT<AppCodeCvt_>);
                static_assert (not IStdCodeCVT<String>);
                CodeCvt<char16_t> codeCvt2b = CodeCvt<char16_t>::mkFromStdCodeCvt<AppCodeCvt_> ();
                DISABLE_COMPILER_MSC_WARNING_END (4996)
                codeCvtChar16Test (codeCvt2b);
            }

            auto hasLocale = [] (const string& n) {
                try {
                    locale{n};
                    return true;
                }
                catch (...) {
                    return false;
                }
            };
            // see https://en.cppreference.com/w/cpp/locale/codecvt_byname for cases not deprecated
            if (hasLocale ("en_US.UTF8")) {
                // Now using codecvt_byname (locale converter)
                DISABLE_COMPILER_MSC_WARNING_START (4996)
                CodeCvt<wchar_t> codeCvt3a =
                    CodeCvt<wchar_t>::mkFromStdCodeCvt<std::codecvt_byname<wchar_t, char, std::mbstate_t>> ({}, "en_US.UTF8");
                CodeCvt<char32_t> codeCvt3b =
                    CodeCvt<char32_t>::mkFromStdCodeCvt<std::codecvt_byname<char32_t, char8_t, std::mbstate_t>> ({}, "en_US.UTF8");
                CodeCvt<char16_t> codeCvt3c =
                    CodeCvt<char16_t>::mkFromStdCodeCvt<std::codecvt_byname<char16_t, char8_t, std::mbstate_t>> ({}, "en_US.UTF8");
                DISABLE_COMPILER_MSC_WARNING_END (4996)
                codeCvtChar16Test (codeCvt3c);
                CodeCvt<char16_t> codeCvt4c = CodeCvt<char16_t>{locale{"en_US.UTF8"}};
                codeCvtChar16Test (codeCvt4c);
            }
            if (hasLocale ("en_US.UTF8")) {
                CodeCvt<>         cc{locale{"en_US.UTF8"}};
                constexpr char8_t someRandomText[] = u8"hello mom";
                span<const byte>  someRandomTextBinarySpan =
                    as_bytes (span<const char8_t>{someRandomText, Characters::CString::Length (someRandomText)});
                Memory::StackBuffer<Character> buf{cc.ComputeTargetCharacterBufferSize (someRandomTextBinarySpan)};
                auto                           b = cc.Bytes2Characters (&someRandomTextBinarySpan, span{buf});
                EXPECT_TRUE (someRandomTextBinarySpan.size () == 0); // ALL CONSUMED
                EXPECT_TRUE (b.size () == 9 and b[0] == 'h');
            }
        }
    }
}

namespace {
    GTEST_TEST (Foundation_Characters, CodeCvt_UTF16_32_ByteOrders_)
    {
        Debug::TraceContextBumper ctx{"CodeCvt_UTF16_32_ByteOrders_"};
        // 'A', U+00E9 (e acute), U+1F600 (a surrogate pair in UTF-16) - in both byte orders, one of which is non-native on
        // any machine, and so goes through CodeCvt's byte-swapping rep
        const String kText      = U"A\u00E9\U0001F600";
        const byte   kUTF16BE[] = {byte{0x00}, byte{0x41}, byte{0x00}, byte{0xE9}, byte{0xD8}, byte{0x3D}, byte{0xDE}, byte{0x00}};
        const byte   kUTF16LE[] = {byte{0x41}, byte{0x00}, byte{0xE9}, byte{0x00}, byte{0x3D}, byte{0xD8}, byte{0x00}, byte{0xDE}};
        const byte   kUTF32BE[] = {byte{0x00}, byte{0x00}, byte{0x00}, byte{0x41}, byte{0x00}, byte{0x00},
                                   byte{0x00}, byte{0xE9}, byte{0x00}, byte{0x01}, byte{0xF6}, byte{0x00}};
        const byte   kUTF32LE[] = {byte{0x41}, byte{0x00}, byte{0x00}, byte{0x00}, byte{0xE9}, byte{0x00},
                                   byte{0x00}, byte{0x00}, byte{0x00}, byte{0xF6}, byte{0x01}, byte{0x00}};
        auto         check      = [&]<typename STRING> (UnicodeExternalEncodings e, span<const byte> bytes) {
            using CHAR_T = typename STRING::value_type;
            SCOPED_TRACE ("encoding=" + to_string (static_cast<int> (e)) + ", sizeof (CHAR_T)=" + to_string (sizeof (CHAR_T)));
            try {
                CodeCvt<CHAR_T> cvt{e};
                STRING          s = cvt.template Bytes2String<STRING> (bytes);
                EXPECT_EQ (String{s}, kText);
                EXPECT_EQ ((cvt.template String2Bytes<vector<byte>> (span<const CHAR_T>{s})), (vector<byte>{bytes.begin (), bytes.end ()}));
            }
            catch (...) {
                ADD_FAILURE () << Characters::ToString (current_exception ());
            }
        };
        for (auto [e, bytes] :
             initializer_list<pair<UnicodeExternalEncodings, span<const byte>>>{{UnicodeExternalEncodings::eUTF16_BE, span{kUTF16BE}},
                                                                                {UnicodeExternalEncodings::eUTF16_LE, span{kUTF16LE}},
                                                                                {UnicodeExternalEncodings::eUTF32_BE, span{kUTF32BE}},
                                                                                {UnicodeExternalEncodings::eUTF32_LE, span{kUTF32LE}}}) {
            check.template operator()<u16string> (e, bytes);
            check.template operator()<u32string> (e, bytes);
            check.template operator()<wstring> (e, bytes);
            SCOPED_TRACE ("encoding=" + to_string (static_cast<int> (e)) + ", Character");
            try {
                CodeCvt<>         cvt{e};
                vector<Character> buf (cvt.ComputeTargetCharacterBufferSize (bytes));
                EXPECT_EQ (String{cvt.Bytes2Characters (bytes, span{buf})}, kText);
            }
            catch (...) {
                ADD_FAILURE () << Characters::ToString (current_exception ());
            }
        }
    }
}

namespace {
    GTEST_TEST (Foundation_Characters, CodeCvt_CodePageTables_)
    {
        Debug::TraceContextBumper ctx{"CodeCvt_CodePageTables_"};
        // "caf", e acute, euro sign - in two of the code pages CodeCvt has a table for, on every platform
        const String kText       = U"caf\u00E9\u20AC";
        const byte   kCP1252[]   = {byte{'c'}, byte{'a'}, byte{'f'}, byte{0xE9}, byte{0x80}};
        const byte   kMacRoman[] = {byte{'c'}, byte{'a'}, byte{'f'}, byte{0x8E}, byte{0xDB}};
        auto         check       = [&]<typename STRING> (CodePage cp, span<const byte> bytes) {
            using CHAR_T = typename STRING::value_type;
            SCOPED_TRACE ("code page=" + to_string (cp) + ", sizeof (CHAR_T)=" + to_string (sizeof (CHAR_T)));
            try {
                CodeCvt<CHAR_T> cvt{cp};
                STRING          s = cvt.template Bytes2String<STRING> (bytes);
                EXPECT_EQ (String{s}, kText);
                EXPECT_EQ ((cvt.template String2Bytes<vector<byte>> (span<const CHAR_T>{s})), (vector<byte>{bytes.begin (), bytes.end ()}));
            }
            catch (...) {
                ADD_FAILURE () << Characters::ToString (current_exception ());
            }
        };
        for (auto [cp, bytes] : initializer_list<pair<CodePage, span<const byte>>>{{WellKnownCodePages::kANSI, span{kCP1252}},
                                                                                   {WellKnownCodePages::kMAC, span{kMacRoman}}}) {
            check.template operator()<u16string> (cp, bytes);
            check.template operator()<u32string> (cp, bytes);
            check.template operator()<wstring> (cp, bytes);
            SCOPED_TRACE ("code page=" + to_string (cp) + ", Character");
            try {
                // a buffer exactly as large as ComputeTargetCharacterBufferSize says - for a single-byte code page, at most one
                // character per byte
                CodeCvt<>         cvt{cp};
                vector<Character> buf (cvt.ComputeTargetCharacterBufferSize (bytes));
                EXPECT_LE (buf.size (), bytes.size ());
                EXPECT_EQ (String{cvt.Bytes2Characters (bytes, span{buf})}, kText);
            }
            catch (...) {
                ADD_FAILURE () << Characters::ToString (current_exception ());
            }
        }
    }
}

namespace {
    GTEST_TEST (Foundation_Characters, New_Format)
    {
        Debug::TraceContextBumper ctx{"New_Format"};

        struct foo {
            String ToString () const
            {
                return "foo as a string"sv;
            }
        };

        using Common::StdCompat::format; // only needed while supporting fmtlib/ cuz not std::format not available

        string  a1 = format ("{}", 1);
        wstring a2 = format (L"{}", 1);
        EXPECT_EQ (a1, "1");
        // narrow, a String and a type formatted with ToString: each field ends at its own '}', not at the next one
        EXPECT_EQ (format ("{}-{}!", String{"a"}, String{"b"}), "a-b!");
        EXPECT_EQ (format ("[{}] {}", foo{}, 3), "[foo as a string] 3");
        // and a format-spec applies to them, as to a string - narrow as wide
        EXPECT_EQ (format ("[{:>6}]", String{"abc"}), "[   abc]");
        EXPECT_EQ (format ("[{:.3}]", String{"abcdef"}), "[abc]");
        EXPECT_EQ (format ("[{:*^19}]", foo{}), "[**foo as a string**]");
        EXPECT_EQ (format (L"[{:>6}]", String{"abc"}), L"[   abc]");
        EXPECT_EQ (format (L"[{:*^19}]", foo{}), L"[**foo as a string**]");
        {
            // Stroika's own types - its containers, a class derived from one, BLOB - format as their ToString, with _f and std::format
            // alike, in every standard (in C++23 the standard's range formatter would format them otherwise)
            struct DerivedSequence : Sequence<int> {
                using Sequence<int>::Sequence;
            };
            const Sequence<int> s{1, 2, 3};
            const Memory::BLOB  b{0x01, 0xff};
            EXPECT_EQ ("{}"_f(s), Characters::ToString (s));
            EXPECT_EQ ("{}"_f(DerivedSequence{1, 2}), Characters::ToString (DerivedSequence{1, 2}));
            EXPECT_EQ ("{}"_f(b), Characters::ToString (b));
            EXPECT_EQ (String{format (L"{}", s)}, Characters::ToString (s));
        }
        // and a std type std::format cannot format, with _f: as its ToString, the format-spec applied to that
        static_assert (Characters::IFormattable<optional<int>> and Characters::IFormattable<exception_ptr>);
        EXPECT_EQ ("{}"_f(optional<int>{3}), "3");
        EXPECT_EQ ("[{:>4}]"_f(optional<int>{3}), "[   3]");
        EXPECT_EQ ("{}"_f(string{"abc"}), "abc"); // an 8-bit string as String takes one: ASCII
        EXPECT_EQ ("{}"_f("abc"sv), "abc");
        EXPECT_EQ ("{}"_f("abc"), "abc");

        EXPECT_EQ ("a{}a"_f(3), "a3a");
        EXPECT_EQ ("-{}"_f('x'), "-x"); // a char into the wide result - once failed to compile, formatting with fmtlib

        String a3 = Format ("{}"_f, 3);
        String a4 = Format ("{}"_f, a3);
        String a5 = Format (L"{}"_f, IO::Network::URI{"http://www.sophists.com"});
        DbgTrace ("a5={}"_f, Characters::ToString (a5));
        String a5a = Format ("{}"_f, IO::Network::URI{"http://www.sophists.com"});
        DbgTrace ("a5a={}"_f, Characters::ToString (a5));
        String a6 = Format ("{}"_f, IO::Network::CIDR{"192.168.244.0/24"});
        DbgTrace ("a6={}"_f, Characters::ToString (a6));
        {
            auto url = IO::Network::URI{"http://www.sophists.com"};
            DbgTrace ("u = {}"_f, Characters::ToString (url));
            DbgTrace (L"u = {}"_f, url);
            DbgTrace ("u = {}"_f, url);
            // Each will output "u = http://www.sophists.com
        }
        String a7 = Format ("{}"_f, foo{});
        DbgTrace ("a7={}"_f, Characters::ToString (a7));
        DbgTrace ("yippie: {}"_f, foo{});
        EXPECT_EQ (a7, "foo as a string"sv);
        DbgTrace (L"t2:  cidr= {}, s1={}, s2={}"_f, IO::Network::CIDR{"192.168.244.0/24"}, L"s1", String{"s2"});
        DbgTrace ("t2:  cidr= {}, s1={}, s2={}"_f, IO::Network::CIDR{"192.168.244.0/24"}, L"s1", String{"s2"});
        // @todo add mapping for wstring/string even for std  case using my ToString mechanism (details elude me - must be careful to avoid introducing ambiguity)
        //        DbgTrace2 (L"t2:  s1={}, s2={}, s3={}",  "s1", String{"s2"}, string{"s3"});
        DbgTrace ("t2: cidr= {}, s1={}, s2={}, s3={}"_f, IO::Network::CIDR{"192.168.244.0/24"}, L"s1", String{"s2"}, wstring{L"s3"});
        //         DbgTrace2 (L"t2: cidr= {}, s1={}, s2={}, s3={}", IO::Network::CIDR{"192.168.244.0/24"}, "s1", String{"s2"}, string{"s3"});

        auto pp = "{}"_f(1);
        DbgTrace ("pp={}"_f, pp);
        EXPECT_EQ (pp, "1");

        {
            String big = "1"_k.Repeat (1000);
            EXPECT_EQ (big.size (), 1000u);
            String a = "BIG shortened '{:.10}'"_f(big);
            DbgTrace ("a={}"_f, a);
            EXPECT_EQ (a.size (), 26u);
            EXPECT_EQ (a, "BIG shortened '1111111111'");
        }
        {
            // EXPECT_EQ ("{}"_f(atomic<int>{3}), "3");    // DOES NOT work because formattable requires T be copyable, and stdc++ requires atomic<T> not copyable
            EXPECT_EQ ("{}"_f(Characters::ToString (atomic<int>{3})), "3"); // but can use ToString() cuz uses reference
        }
        {
            EXPECT_EQ ("{}"_f(Characters::ToString (optional<int>{3})), "3");
            EXPECT_EQ ("{}"_f(optional<int>{3}), "3");
        }
        {
            auto sp = make_shared<int> (1);
            EXPECT_EQ ("{}"_f(sp), "*1");
        }
        {
            auto up = make_unique<int> (1);
            //DbgTrace ("up={}"_f, up); - fails because unique_ptr not copyable
            DbgTrace ("up={}"_f, Characters::ToString (up)); // but can use ToString() cuz that uses reference, not copy
        }
    }
}

namespace {
    GTEST_TEST (Foundation_Characters, ReplaceAllRegExp_)
    {
        Debug::TraceContextBumper ctx{"ReplaceAllRegExp_"};
        {
            String a = "/dadsf/a/sdf/asdf// does not exist. mount: /dadsf/a/sdf/asdf//: Invalid argument";
            EXPECT_EQ (a.ReplaceAll (RegularExpression{RegularExpression::eBasic, "[:blank:]+"sv}, " "sv), a);
        }
        {
            String data = "01234";
            EXPECT_EQ (data.ReplaceAll (RegularExpression{"\\b0+"}, ""), "1234"); // strip all leading zeros
        }
        {
            String a = "a b   \n\t c";
            EXPECT_EQ (a.ReplaceAll (RegularExpression{"\\s+"sv}, " "sv), "a b c");
            EXPECT_EQ (a.ReplaceAll ("\\s+"_RegEx, " "sv), "a b c");
        }
    }
}

namespace {
    GTEST_TEST (Foundation_Characters, IntegerToString_)
    {
        Debug::TraceContextBumper ctx{"IntegerToString_"};
        EXPECT_EQ (Characters::ToString (255, IntegerToStringOptions{}), "255"sv);
        EXPECT_EQ (Characters::ToString (255, IntegerToStringOptions{.fRadix = 16}), "ff"sv);
        EXPECT_EQ (Characters::ToString (255, IntegerToStringOptions{.fRadix = 16, .fUpperCase = true}), "FF"sv);
        EXPECT_EQ (Characters::ToString (-26, IntegerToStringOptions{.fRadix = 16, .fEmitRadixPrefix = true}), "-0x1a"sv);
        EXPECT_EQ (Characters::ToString (26u, IntegerToStringOptions{.fRadix = 16, .fEmitRadixPrefix = true, .fUpperCase = true}), "0X1A"sv);
        EXPECT_EQ (Characters::ToString (5, IntegerToStringOptions{.fRadix = 2, .fEmitRadixPrefix = true}), "0b101"sv);
        EXPECT_EQ (Characters::ToString (15, IntegerToStringOptions{.fRadix = 8, .fEmitRadixPrefix = true}), "0o17"sv);
        EXPECT_EQ (Characters::ToString (35, IntegerToStringOptions{.fRadix = 36, .fEmitRadixPrefix = true}), "z"sv); // no prefix but for 2, 8, 16
        EXPECT_EQ (Characters::ToString (numeric_limits<int8_t>::min (), IntegerToStringOptions{.fRadix = 16}), "-80"sv);
        EXPECT_EQ (Characters::ToString (numeric_limits<uint64_t>::max (), IntegerToStringOptions{.fRadix = 2}), String{string (64, '1')});
        // what ToString writes, Number::Parse reads back - each radix, with and without the prefix, either case
        for (unsigned int radix = 2; radix <= 36; ++radix) {
            for (bool prefix : {false, true}) {
                for (bool upper : {false, true}) {
                    for (int64_t n : {int64_t{0}, int64_t{1}, int64_t{-1}, int64_t{35}, int64_t{-123456789},
                                      numeric_limits<int64_t>::min (), numeric_limits<int64_t>::max ()}) {
                        String s = Characters::ToString (n, IntegerToStringOptions{.fRadix = radix, .fEmitRadixPrefix = prefix, .fUpperCase = upper});
                        EXPECT_EQ (Number::ParseQuietly<int64_t> (s, {.fRadix = radix, .fAcceptRadixPrefix = prefix}).value_or (42), n) << s;
                    }
                }
            }
        }
    }
}

namespace {
    GTEST_TEST (Foundation_Characters, Number_Parse_)
    {
        Debug::TraceContextBumper ctx{"Number_Parse_"};
        auto                      errorText = [] (const auto& r) { return r.has_value () ? String{} : Characters::ToString (r.error ()); };
        {
            // Number::Parse: the whole text, in T's range - else an error saying which, never a default value
            EXPECT_EQ (*Number::ParseQuietly<int> ("33"), 33);
            EXPECT_EQ (*Number::ParseQuietly<int> ("-33"), -33);
            EXPECT_EQ (*Number::ParseQuietly<int> ("+33"), 33);
            EXPECT_EQ (*Number::ParseQuietly<int> (L"42"), 42);
            EXPECT_EQ (*Number::ParseQuietly<int> (String{"42"}), 42);
            EXPECT_EQ (*Number::ParseQuietly<uint16_t> ("65535"), 65535);
            EXPECT_EQ (*Number::ParseQuietly<int8_t> ("-128"), -128);
            EXPECT_EQ (*Number::ParseQuietly<unsigned int> ("ff", {.fRadix = 16}), 255u);
            EXPECT_EQ (*Number::ParseQuietly<unsigned int> ("FF", {.fRadix = 16}), 255u);
            EXPECT_EQ (*Number::ParseQuietly<unsigned int> ("-0"), 0u);
            for (const char* bad : {"", "abc", "33aaa", " 33", "33 ", "+-3", "--3", "0x1A", "3.5", "\xd7\xa9"}) {
                EXPECT_TRUE (errorText (Number::ParseQuietly<int> (bad)).Contains ("is not an integer"sv)) << bad;
            }
            EXPECT_TRUE (errorText (Number::ParseQuietly<unsigned int> ("fg", {.fRadix = 16})).Contains ("is not a base-16 integer"sv));
            // no radix prefix unless fAcceptRadixPrefix - and then only the radix's own, after any sign; a leading 0 is just a digit
            EXPECT_TRUE (errorText (Number::ParseQuietly<unsigned int> ("0x1A", {.fRadix = 16})).Contains ("is not a base-16 integer"sv));
            EXPECT_TRUE (errorText (Number::ParseQuietly<unsigned int> ("0b101", {.fRadix = 2})).Contains ("is not a base-2 integer"sv));
            EXPECT_EQ (*Number::ParseQuietly<int> ("017"), 17);
            EXPECT_EQ (*Number::ParseQuietly<int> ("017", {.fRadix = 8}), 15);
            constexpr Number::IntegerParseOptions kHex{.fRadix = 16, .fAcceptRadixPrefix = true};
            EXPECT_EQ (*Number::ParseQuietly<unsigned int> ("0x1A", kHex), 26u);
            EXPECT_EQ (*Number::ParseQuietly<unsigned int> ("0X1a", kHex), 26u);
            EXPECT_EQ (*Number::ParseQuietly<unsigned int> ("1A", kHex), 26u); // the prefix is optional
            EXPECT_EQ (*Number::ParseQuietly<int> ("-0x1A", kHex), -26);
            EXPECT_EQ (*Number::ParseQuietly<int> ("0b101", {.fRadix = 2, .fAcceptRadixPrefix = true}), 5);
            EXPECT_EQ (*Number::ParseQuietly<int> ("0o17", {.fRadix = 8, .fAcceptRadixPrefix = true}), 15);
            EXPECT_TRUE (errorText (Number::ParseQuietly<unsigned int> ("0x", kHex)).Contains ("is not a base-16 integer"sv));
            EXPECT_TRUE (errorText (Number::ParseQuietly<int> ("0x1A", {.fAcceptRadixPrefix = true})).Contains ("is not an integer"sv)); // 0x is base 16's
            // fIgnoreSurroundingWhitespace
            EXPECT_EQ (*Number::ParseQuietly<int> (" \t42 ", {.fIgnoreSurroundingWhitespace = true}), 42);
            EXPECT_EQ (*Number::ParseQuietly<unsigned int> (" 0x1A ", {.fRadix = 16, .fAcceptRadixPrefix = true, .fIgnoreSurroundingWhitespace = true}), 26u);
            EXPECT_TRUE (errorText (Number::ParseQuietly<int> (" 4 2 ", {.fIgnoreSurroundingWhitespace = true})).Contains ("is not an integer"sv));
            EXPECT_TRUE (errorText (Number::ParseQuietly<int> (" \xd7\xa9 ", {.fIgnoreSurroundingWhitespace = true})).Contains ("is not an integer"sv));
            {
                // in each encoding, and past ASCII too: U+3000 and U+2009 are whitespace - 3 bytes each in UTF-8, one unit in UTF-16
                const Number::IntegerParseOptions kWS{.fIgnoreSurroundingWhitespace = true};
                const Number::FloatParseOptions   kFWS{.fIgnoreSurroundingWhitespace = true};
                auto                              sp8  = [] (u8string_view v) { return span{v.data (), v.size ()}; };
                auto                              sp16 = [] (u16string_view v) { return span{v.data (), v.size ()}; };
                auto                              sp32 = [] (u32string_view v) { return span{v.data (), v.size ()}; };
                auto                              spW  = [] (wstring_view v) { return span{v.data (), v.size ()}; };
                EXPECT_EQ (Number::ParseQuietly<int> (sp8 (u8"\u3000\t42\u2009\u3000"), kWS).value_or (-1), 42);
                EXPECT_EQ (Number::ParseQuietly<int> (sp16 (u"\u3000 42\u2009"), kWS).value_or (-1), 42);
                EXPECT_EQ (Number::ParseQuietly<int> (sp32 (U"\u3000 42\u2009"), kWS).value_or (-1), 42);
                EXPECT_EQ (Number::ParseQuietly<int> (spW (L"\u3000 42\u2009"), kWS).value_or (-1), 42);
                EXPECT_EQ (Number::ParseQuietly<int> (sp8 (u8"\u4e00 42"), kWS).value_or (-1), -1); // a 3-byte character that is not whitespace
                EXPECT_EQ (Number::ParseQuietly<int> (sp8 (u8"42\u00e9"), kWS).value_or (-1), -1); // nor a 2-byte one
                EXPECT_EQ (Number::ParseQuietly<int> (sp8 (u8" \u3000 "), kWS).value_or (-1), -1); // nothing but whitespace
                EXPECT_EQ (Number::ParseQuietly<double> (sp8 (u8"\u3000 2.5\u3000"), kFWS).value_or (-1), 2.5);
                EXPECT_EQ (Number::ParseQuietly<double> (sp16 (u"\u3000 2.5\n"), kFWS).value_or (-1), 2.5);
            }
            // the sign and the type's range: the most negative value, and -0
            EXPECT_EQ (*Number::ParseQuietly<int64_t> ("-9223372036854775808"), numeric_limits<int64_t>::min ());
            EXPECT_TRUE (errorText (Number::ParseQuietly<int64_t> ("9223372036854775808")).Contains ("is out of range"sv));
            EXPECT_EQ (*Number::ParseQuietly<int> ("-0"), 0);
            EXPECT_TRUE (errorText (Number::ParseQuietly<uint16_t> ("70000")).Contains ("\"70000\" is out of range (0 to 65535)"sv));
            EXPECT_TRUE (errorText (Number::ParseQuietly<uint16_t> ("-1")).Contains ("is out of range"sv));
            EXPECT_TRUE (errorText (Number::ParseQuietly<int8_t> ("128")).Contains ("is out of range (-128 to 127)"sv));
            EXPECT_EQ (Number::ParseQuietly<int> ("x").value_or (0), 0); // String2Int's lenient behavior, if wanted
            EXPECT_THROW ((void)Execution::ThrowIfFailed (Number::ParseQuietly<int> ("x")), DataExchange::BadFormatException);
            // Parse is ThrowIfFailed (ParseQuietly): the number, or it throws the error ParseQuietly would return
            EXPECT_EQ (Number::Parse<int> ("33"), 33);
            EXPECT_EQ (Number::Parse<double> ("1.5"), 1.5);
            EXPECT_THROW ((void)Number::Parse<int> ("x"), DataExchange::BadFormatException);
            EXPECT_THROW ((void)Number::Parse<uint16_t> ("70000"), DataExchange::BadFormatException);
            // fAcceptSign false: digits only
            EXPECT_EQ (*Number::ParseQuietly<int> ("33", {.fAcceptSign = false}), 33);
            EXPECT_TRUE (errorText (Number::ParseQuietly<int> ("+33", {.fAcceptSign = false})).Contains ("is not an integer"sv));
            EXPECT_TRUE (errorText (Number::ParseQuietly<int> ("-33", {.fAcceptSign = false})).Contains ("is not an integer"sv));
            // fSaturate: out of T's range reads as its nearest limit - even past what from_chars can hold; not a number is still an error
            EXPECT_EQ (*Number::ParseQuietly<uint16_t> ("70000", {.fSaturate = true}), 65535);
            EXPECT_EQ (*Number::ParseQuietly<int8_t> ("-200", {.fSaturate = true}), -128);
            EXPECT_EQ (*Number::ParseQuietly<uint16_t> ("-1", {.fSaturate = true}), 0);
            EXPECT_EQ (*Number::ParseQuietly<uint32_t> ("99999999999999999999999", {.fSaturate = true}), numeric_limits<uint32_t>::max ());
            EXPECT_TRUE (errorText (Number::ParseQuietly<uint16_t> ("7x", {.fSaturate = true})).Contains ("is not an integer"sv));
        }
        {
            // Number::Parse: the same - nan, inf and infinity as such, but text that is not a number, or too large, is an error
            EXPECT_EQ (*Number::ParseQuietly<double> ("2.5"), 2.5);
            EXPECT_EQ (*Number::ParseQuietly<double> ("-1e3"), -1000.0);
            EXPECT_EQ (*Number::ParseQuietly<double> ("+1.5"), 1.5);
            EXPECT_EQ (*Number::ParseQuietly<float> (L"0.25"), 0.25f);
            EXPECT_EQ (*Number::ParseQuietly<double> (" 2.5\n", {.fIgnoreSurroundingWhitespace = true}), 2.5);
            EXPECT_TRUE (isnan (*Number::ParseQuietly<double> ("nan")));
            EXPECT_TRUE (isnan (*Number::ParseQuietly<double> ("NaN")));
            EXPECT_EQ (*Number::ParseQuietly<double> ("-inf"), -numeric_limits<double>::infinity ());
            EXPECT_EQ (*Number::ParseQuietly<double> ("Infinity"), numeric_limits<double>::infinity ());
            for (const char* bad : {"", "abc", "2.5x", " 2.5", "2.5 ", "nanx", "infx", "\xd7\xa9"}) {
                EXPECT_TRUE (errorText (Number::ParseQuietly<double> (bad)).Contains ("is not a number"sv)) << bad;
            }
            EXPECT_TRUE (errorText (Number::ParseQuietly<double> ("1e400")).Contains ("\"1e400\" is out of range"sv));
            EXPECT_TRUE (errorText (Number::ParseQuietly<float> ("-1e39")).Contains ("is out of range"sv));
            EXPECT_TRUE (isnan (Number::ParseQuietly<double> ("x").value_or (numeric_limits<double>::quiet_NaN ()))); // ToFloat's, if wanted
            // with a remainder: the number at the start (after any whitespace), and what follows it
            String rest;
            EXPECT_EQ (*Number::ParseQuietly<double> (" 3.5 apples"_k, &rest), 3.5);
            EXPECT_EQ (rest, " apples"sv);
            EXPECT_TRUE (errorText (Number::ParseQuietly<double> ("apples"_k, &rest)).Contains ("does not start with a number"sv));
            String t = "2.5 3.5"_k; // the text and the remainder the same String, to read one number after another
            EXPECT_EQ (*Number::ParseQuietly<double> (t, &t), 2.5);
            EXPECT_EQ (*Number::ParseQuietly<double> (t, &t), 3.5);
            EXPECT_EQ (t, ""sv);
            // only nan, inf and infinity as words: not nan(chars), nor a hex float
            EXPECT_TRUE (errorText (Number::ParseQuietly<double> ("nan(1)")).Contains ("is not a number"sv));
            EXPECT_TRUE (errorText (Number::ParseQuietly<double> ("0x1p3")).Contains ("is not a number"sv));
            // the number in from_chars' decimal syntax, and no more of the text, whatever reads it on this platform
            EXPECT_EQ (Number::ParseQuietly<double> ("2.5x"_k, &rest).value_or (-1), 2.5);
            EXPECT_EQ (rest, "x"sv);
            EXPECT_EQ (Number::ParseQuietly<double> ("1e5e"_k, &rest).value_or (-1), 1e5);
            EXPECT_EQ (rest, "e"sv);
            EXPECT_EQ (Number::ParseQuietly<double> ("1ex"_k, &rest).value_or (-1), 1);
            EXPECT_EQ (rest, "ex"sv);
            EXPECT_EQ (Number::ParseQuietly<double> ("0x1p3"_k, &rest).value_or (-1), 0);
            EXPECT_EQ (rest, "x1p3"sv);
            // a subnormal number is a number; one too small even for that is out of range, as one too large is
            EXPECT_EQ (Number::ParseQuietly<double> ("4.9406564584124654e-324").value_or (-1), numeric_limits<double>::denorm_min ());
            EXPECT_EQ (Number::ParseQuietly<float> ("1.40129846e-45").value_or (-1), numeric_limits<float>::denorm_min ());
            EXPECT_TRUE (errorText (Number::ParseQuietly<double> ("1e-400")).Contains ("is out of range"sv));
            // ... but 0, with its sign, with fUnderflowToZero - too small by its digits and exponent together, whatever the exponent
            // alone says; and one too large is out of range either way
            const Number::FloatParseOptions kUnderflowToZero{.fUnderflowToZero = true};
            EXPECT_EQ (Number::ParseQuietly<double> ("1e-400", kUnderflowToZero).value_or (-1), 0.0);
            EXPECT_TRUE (signbit (Number::ParseQuietly<double> ("-1e-400", kUnderflowToZero).value_or (1)));
            EXPECT_EQ (Number::ParseQuietly<float> ("1e-50", kUnderflowToZero).value_or (-1), 0.0f);
            EXPECT_EQ (Number::ParseQuietly<double> ("0." + string (400, '0') + "1e60", kUnderflowToZero).value_or (-1), 0.0); // 1e-341
            EXPECT_EQ (Number::ParseQuietly<double> ("1e-99999999999999999999", kUnderflowToZero).value_or (-1), 0.0);
            EXPECT_EQ (Number::ParseQuietly<double> ("4.9406564584124654e-324", kUnderflowToZero).value_or (-1), numeric_limits<double>::denorm_min ());
            EXPECT_TRUE (errorText (Number::ParseQuietly<double> ("1e400", kUnderflowToZero)).Contains ("is out of range"sv));
            EXPECT_TRUE (errorText (Number::ParseQuietly<double> ("1" + string (400, '0') + "e-80", kUnderflowToZero)).Contains ("is out of range"sv)); // 1e320
            EXPECT_TRUE (errorText (Number::ParseQuietly<double> ("1e99999999999999999999", kUnderflowToZero)).Contains ("is out of range"sv));
            EXPECT_TRUE (errorText (Number::ParseQuietly<double> ("1e-400x", kUnderflowToZero)).Contains ("is not a number"sv));
        }
        {
            // a digit separator with no group size - only between two digits (or a radix's letters), and only when asked for
            auto sep = [] (char c) { return Number::Punctuation{.fDigitSeparator = c}; };
            EXPECT_EQ (*Number::ParseQuietly<int> ("1_000", {.fPunctuation = sep ('_')}), 1000);
            EXPECT_EQ (*Number::ParseQuietly<int> ("-1'000'000", {.fPunctuation = sep ('\'')}), -1000000);
            EXPECT_EQ (*Number::ParseQuietly<uint32_t> ("dead_beef", {.fRadix = 16, .fPunctuation = sep ('_')}), 0xdeadbeefu);
            EXPECT_TRUE (errorText (Number::ParseQuietly<int> ("1_000")).Contains ("is not an integer"sv));
            for (const char* bad : {"_1000", "1000_", "1__000"}) {
                EXPECT_TRUE (errorText (Number::ParseQuietly<int> (bad, {.fPunctuation = sep ('_')})).Contains ("is not an integer"sv)) << bad;
            }
            EXPECT_EQ (*Number::ParseQuietly<double> ("1_000.5", {.fPunctuation = sep ('_')}), 1000.5);
            EXPECT_EQ (*Number::ParseQuietly<double> ("1,000.25", {.fPunctuation = sep (',')}), 1000.25);
            EXPECT_TRUE (errorText (Number::ParseQuietly<double> ("1_.5", {.fPunctuation = sep ('_')})).Contains ("is not a number"sv));
        }
        {
            // grouped: digits in groups as given - or not grouped at all - and never a separator out of place
            const Number::Punctuation kEnglish{.fDigitSeparator = ',', .fGroupSize = 3};
            const Number::Punctuation kGerman{.fDecimalPoint = ',', .fDigitSeparator = '.', .fGroupSize = 3};
            const Number::Punctuation kIndian{.fDigitSeparator = ',', .fGroupSize = 3, .fSecondaryGroupSize = 2};
            EXPECT_EQ (Number::ParseQuietly<int> ("1,234,567", {.fPunctuation = kEnglish}).value_or (-1), 1234567);
            EXPECT_EQ (Number::ParseQuietly<int> ("-1,234", {.fPunctuation = kEnglish}).value_or (-1), -1234);
            EXPECT_EQ (Number::ParseQuietly<int> ("1234567", {.fPunctuation = kEnglish}).value_or (-1), 1234567); // not grouped at all
            for (const char* bad : {"1,23", "12,3456", "1,234,56", "1234,567", "1,234,567,8", ",123", "123,"}) {
                EXPECT_TRUE (errorText (Number::ParseQuietly<int> (bad, {.fPunctuation = kEnglish})).Contains ("is not an integer"sv)) << bad;
            }
            EXPECT_EQ (Number::ParseQuietly<double> ("1.234.567,5", {.fPunctuation = kGerman}).value_or (-1), 1234567.5);
            EXPECT_TRUE (errorText (Number::ParseQuietly<double> ("1.5", {.fPunctuation = kGerman})).Contains ("is not a number"sv)); // not 15
            EXPECT_TRUE (errorText (Number::ParseQuietly<double> ("1,000.5", {.fPunctuation = kGerman})).Contains ("is not a number"sv)); // grouped only before the decimal point
            EXPECT_EQ (Number::ParseQuietly<int> ("12,34,56,789", {.fPunctuation = kIndian}).value_or (-1), 123456789);
            EXPECT_TRUE (errorText (Number::ParseQuietly<int> ("123,456,789", {.fPunctuation = kIndian})).Contains ("is not an integer"sv));
            EXPECT_EQ (Number::ParseQuietly<unsigned int> (
                           "0xdead_beef",
                           {.fRadix = 16, .fAcceptRadixPrefix = true, .fPunctuation = Number::Punctuation{.fDigitSeparator = '_', .fGroupSize = 4}})
                           .value_or (0),
                       0xdeadbeefu); // the prefix is not part of the first group
            // and ToString writes them so - which reads back
            EXPECT_EQ (Characters::ToString (1234567, IntegerToStringOptions{.fPunctuation = kEnglish}), "1,234,567");
            EXPECT_EQ (Characters::ToString (-1234567, IntegerToStringOptions{.fPunctuation = kEnglish}), "-1,234,567");
            EXPECT_EQ (Characters::ToString (123, IntegerToStringOptions{.fPunctuation = kEnglish}), "123");
            EXPECT_EQ (Characters::ToString (123456789, IntegerToStringOptions{.fPunctuation = kIndian}), "12,34,56,789");
            EXPECT_EQ (Characters::ToString (
                           0xdeadbeefu, IntegerToStringOptions{.fRadix           = 16,
                                                               .fEmitRadixPrefix = true,
                                                               .fPunctuation = Number::Punctuation{.fDigitSeparator = '_', .fGroupSize = 4}}),
                       "0xdead_beef");
            EXPECT_EQ (Characters::ToString (1.5, FloatToStringOptions{.fPunctuation = kGerman}), "1,5");
            EXPECT_EQ (Characters::ToString (1234567.5, FloatToStringOptions{.fNotation    = Notation::ePlain,
                                                                             .fPrecision   = Precision::FixedFraction (6),
                                                                             .fPunctuation = kGerman}),
                       "1.234.567,500000");
            EXPECT_EQ (Characters::ToString (1234.5, FloatToStringOptions{.fNotation = Notation::ePlain, .fPunctuation = kGerman}),
                       "1.234,5");
            for (double d : {0.0, -2.5, 1234567.5, 1e-7, 1.5e20}) {
                String written = Characters::ToString (d, FloatToStringOptions::kRoundTrip.With (kGerman));
                EXPECT_EQ (Number::ParseQuietly<double> (written, {.fPunctuation = kGerman}).value_or (-1), d);
            }
        }
        {
            // Punctuation::FromLocale - a locale's numpunct, a separator only where it groups digits - here locales made so on every
            // platform: a decimal comma; and that, grouping by 3 with a dot
            struct CommaDecimal_ : numpunct<wchar_t> {
                wchar_t do_decimal_point () const override
                {
                    return L',';
                }
                wchar_t do_thousands_sep () const override
                {
                    return L'.';
                }
            };
            const locale kComma{locale::classic (), new CommaDecimal_};
            struct GroupsBy3_ : CommaDecimal_ {
                string do_grouping () const override
                {
                    return string (1, static_cast<char> (3));
                }
            };
            const locale              kGrouped{locale::classic (), new GroupsBy3_};
            const Number::Punctuation kGermanPunctuation{.fDecimalPoint = ',', .fDigitSeparator = '.', .fGroupSize = 3};
            EXPECT_EQ (Number::Punctuation::FromLocale (locale::classic ()), Number::Punctuation{}); // "C" groups nothing, though its thousands_sep () is ','
            EXPECT_EQ (Number::Punctuation::FromLocale (kComma), (Number::Punctuation{.fDecimalPoint = ','})); // nor kComma: its grouping () is empty
            EXPECT_EQ (Number::Punctuation::FromLocale (kGrouped), kGermanPunctuation);
            EXPECT_EQ (*Number::ParseQuietly<double> ("1,5", {.fPunctuation = Number::Punctuation::FromLocale (kComma)}), 1.5);
            EXPECT_TRUE (errorText (Number::ParseQuietly<double> ("1.5", {.fPunctuation = Number::Punctuation::FromLocale (kComma)})).Contains ("is not a number"sv)); // not its decimal point
            EXPECT_EQ (Number::ParseQuietly<double> ("1.000,5", {.fPunctuation = Number::Punctuation::FromLocale (kGrouped)}).value_or (-1), 1000.5);
            EXPECT_TRUE (errorText (Number::ParseQuietly<double> ("1,5")).Contains ("is not a number"sv)); // the "C" locale's format by default
            EXPECT_EQ (Characters::ToString (1.5, FloatToStringOptions{.fPunctuation = Number::Punctuation::FromLocale (kComma)}), "1,5"); // a locale's punctuation
            // ToLocale: a locale with that punctuation - FromLocale reads it back, and a stream writes it
            EXPECT_EQ (Number::Punctuation::FromLocale (kGermanPunctuation.ToLocale ()), kGermanPunctuation);
            {
                stringstream s;
                s.imbue (kGermanPunctuation.ToLocale ());
                s.setf (ios_base::fixed, ios_base::floatfield);
                s.precision (1);
                s << 1234567.5;
                EXPECT_EQ (s.str (), "1.234.567,5");
            }
            // late: Common::eUseCurrentLocale is the global locale's punctuation when the options are used - not when made
            const FloatParseOptions kCurrent{.fPunctuation = Common::eUseCurrentLocale};
            locale                  saved  = locale::global (locale::classic ());
            bool                    before = Number::ParseQuietly<double> ("1,5", kCurrent).has_value ();
            locale::global (kGrouped); // unnamed, so the C++ global locale only, not the C library's
            double after = Number::ParseQuietly<double> ("1.000,5", kCurrent).value_or (-1);
            locale::global (saved);
            EXPECT_FALSE (before);
            EXPECT_EQ (after, 1000.5);
            // and the global locale changes nothing unless asked for - checked with a real one, if this platform has one with a comma
            optional<locale> named;
            for (const char* name : {"de_DE.UTF-8", "de_DE.utf8", "de_DE", "de-DE", "German_Germany.1252"}) {
                try {
                    named = locale{name};
                    break;
                }
                catch (...) {
                }
            }
            if (named and use_facet<numpunct<wchar_t>> (*named).decimal_point () == L',') {
                locale saved2 = locale::global (*named); // a named locale, so the C library's too (setlocale), which strtod follows
                double dot    = Number::ParseQuietly<double> ("1.5").value_or (-1);
                bool   comma  = Number::ParseQuietly<double> ("1,5").has_value ();
                double cur    = Number::ParseQuietly<double> ("1,5", {.fPunctuation = Common::eUseCurrentLocale}).value_or (-1);
                String rest;
                double rem = Number::ParseQuietly<double> ("2.5x"_k, &rest).value_or (-1);
                locale::global (saved2);
                EXPECT_EQ (dot, 1.5);
                EXPECT_FALSE (comma);
                EXPECT_EQ (cur, 1.5);
                EXPECT_EQ (rem, 2.5);
                EXPECT_EQ (rest, "x"sv);
                // a round trip: written with the locale's punctuation - its grouping included - and read back with it
                String written = Characters::ToString (1234567.5, FloatToStringOptions{.fNotation  = Notation::ePlain,
                                                                                       .fPrecision = Precision::FixedFraction (6),
                                                                                       .fPunctuation = Number::Punctuation::FromLocale (*named)});
                EXPECT_EQ (Number::ParseQuietly<double> (written, {.fPunctuation = Number::Punctuation::FromLocale (*named)}).value_or (-1), 1234567.5);
            }
            else {
                DbgTrace ("no named locale with a decimal comma here - so only the facet-made one is tested"_f);
            }
        }
    }
}

namespace {
    GTEST_TEST (Foundation_Characters, StdLib_num_get_subnormal_)
    {
        // the standard library itself, as qCompilerAndStdLib_num_get_subnormal_failbit_Buggy says it reads a subnormal number with a
        // stream: with the define 0, this says whether the library still has the bug; with it 1, it warns once the library is fixed
        istringstream in{"4.9406564584124654e-324"};
        in.imbue (locale::classic ());
        double d = 0;
        in >> d;
        if (qCompilerAndStdLib_num_get_subnormal_failbit_Buggy) {
            if (not in.fail ()) {
                Stroika::Frameworks::Test::WarnTestIssue (
                    "qCompilerAndStdLib_num_get_subnormal_failbit_Buggy: this library reads a subnormal "
                    "number right - update that define's version guard");
            }
        }
        else {
            EXPECT_FALSE (in.fail ());
        }
        EXPECT_EQ (d, numeric_limits<double>::denorm_min ()); // the value kept even with the bug - which Number::Parse's workaround needs
    }
}

namespace {
    GTEST_TEST (Foundation_Characters, LineEndings_)
    {
        Debug::TraceContextBumper ctx{"LineEndings_"};
        // NLToCRLF and NLToNative: each \n becomes \r\n (NLToNative: kEOL) - but one already \r\n stays as it is, so either is
        // safe to call on text that already has CRLF line endings
        EXPECT_EQ (Characters::NLToCRLF ("a\nb\r\nc\n"s), "a\r\nb\r\nc\r\n"s);
        EXPECT_EQ (Characters::NLToNative ("a\nb\r\nc\n"s), "a"s + Characters::kEOL<char> + "b\r\nc"s + Characters::kEOL<char>);
        EXPECT_EQ (Characters::NativeToNL ("a"s + Characters::kEOL<char> + "b"s), "a\nb"s);
        {
            // the buffer overload too (before Stroika v3.0d26 it made an existing \r\n into \r\r\n)
            const char kIn[] = "a\r\nb\n";
            char       out[2 * sizeof (kIn)];
            EXPECT_EQ ((string{out, Characters::NLToCRLF (kIn, sizeof (kIn) - 1, out, size (out))}), "a\r\nb\r\n"s);
        }
        {
            // String::NLToNative: the same - safe on text that already has CRLF line endings; NormalizeTextToNL undoes it
            String native = String{"a\nb\r\nc\n"sv}.NLToNative ();
            EXPECT_EQ (native, "a"_k + String{Characters::kEOL<char>} + "b\r\nc"_k + String{Characters::kEOL<char>});
            EXPECT_EQ (native.NLToNative (), native);
            EXPECT_EQ (native.NormalizeTextToNL (), "a\nb\nc\n"sv);
        }
    }
}

namespace {
    GTEST_TEST (Foundation_Characters, AsLines)
    {
        using Containers::Sequence;
        Debug::TraceContextBumper ctx{"AsLines"};
        EXPECT_TRUE (String{}.AsLines ().empty ());
        EXPECT_EQ (String{"abc"}.AsLines (), Sequence<String>{"abc"});
        EXPECT_EQ (String{"abc\r"}.AsLines (), Sequence<String>{"abc"});
        EXPECT_EQ (String{"abc\n"}.AsLines (), Sequence<String>{"abc"});
        EXPECT_EQ (String{"abc\r\n"}.AsLines (), Sequence<String>{"abc"});
        EXPECT_EQ (String{"\nabc\r\n"}.AsLines (), (Sequence<String>{"", "abc"}));
    }
}

namespace {
    GTEST_TEST (Foundation_Characters, GrepAndCol)
    {
        Debug::TraceContextBumper ctx{"GrepAndCol"};
        EXPECT_EQ (
            String{
                "ffmpeg version 7.1 Copyright (c) 2000 - 2024 the FFmpeg developers\nbuilt with gcc 14.2.0(Rev1, Built by MSYS2 project)\n"}
                .Grep ("ffmpeg version")
                .size (),
            1u);
        EXPECT_EQ (
            String{
                "ffmpeg version 7.1 Copyright (c) 2000 - 2024 the FFmpeg developers\nbuilt with gcc 14.2.0(Rev1, Built by MSYS2 project)\n"}
                .Grep ("ffmpeg version")
                .NthValue (0)
                .Tokenize ()
                .NthValue (2),
            "7.1");
        EXPECT_EQ (
            String{
                "ffmpeg version 7.1 Copyright (c) 2000 - 2024 the FFmpeg developers\nbuilt with gcc 14.2.0(Rev1, Built by MSYS2 project)\n"}
                .Grep ("ffmpeg version")
                .NthValue (0)
                .ColValue (2),
            "7.1");
    }

    /*
     *  GoogleTest prints a value with a ToString () - in a failed EXPECT_EQ, say - as that (Frameworks/Test/TestHarness.h),
     *  not as the object's raw bytes; and a KeyValuePair or CountedValue - a Mapping's or MultiSet's element, with no
     *  ToString () - as Characters::ToString writes it (#1259).
     */
    struct HasToString_ {
        int    fN;
        String ToString () const
        {
            return "HasToString_ {}"_f(fN);
        }
    };
    GTEST_TEST (Foundation_Characters, GTestPrintsWithToString_)
    {
        EXPECT_EQ (testing::PrintToString (HasToString_{3}), "HasToString_ 3");
        IO::Network::URI u{"http://example.com/a?b"sv};
        EXPECT_EQ (testing::PrintToString (u), Characters::ToString (u).AsNarrowSDKString ());
        Containers::Mapping<int, HasToString_> m;
        m.Add (1, HasToString_{2});
        EXPECT_EQ (testing::PrintToString (m), "{ {1: HasToString_ 2} }"); // gtest walks the Mapping, printing each element
        EXPECT_EQ (testing::PrintToString (Common::KeyValuePair<int, int>{1, 2}), "{1: 2}");
        EXPECT_EQ (testing::PrintToString (Common::CountedValue<HasToString_>{HasToString_{2}, 3}), "{'HasToString_ 2': 3}");
    }

    /*
     *  Characters::ToString (x, SensitiveData) passes it on to x's ToString (SensitiveData), and to what x holds; a type that
     *  takes none prints as it always does
     */
    struct HasSecret_ {
        String ToString (SensitiveData sensitiveData = eMaskSensitiveData) const
        {
            return sensitiveData == eMaskSensitiveData ? "*"_k : "secret"_k;
        }
    };
    GTEST_TEST (Foundation_Characters, ToStringSensitiveData_)
    {
        EXPECT_EQ (Characters::ToString (HasSecret_{}), "*");
        EXPECT_EQ (Characters::ToString (HasSecret_{}, eShowSensitiveData), "secret");
        EXPECT_EQ (Characters::ToString (Containers::Sequence<HasSecret_>{HasSecret_{}}), "[ * ]");
        EXPECT_EQ (Characters::ToString (Containers::Sequence<HasSecret_>{HasSecret_{}}, eShowSensitiveData), "[ secret ]");
        EXPECT_EQ (Characters::ToString (optional<HasSecret_>{HasSecret_{}}, eShowSensitiveData), "secret");
        EXPECT_EQ ((Characters::ToString (pair<int, HasSecret_>{1, HasSecret_{}}, eShowSensitiveData)), "{1: secret}");
        EXPECT_EQ ((Characters::ToString (Common::KeyValuePair<int, HasSecret_>{1, HasSecret_{}}, eShowSensitiveData)), "{1: secret}");
        EXPECT_EQ ((Characters::ToString (variant<int, HasSecret_>{HasSecret_{}}, eShowSensitiveData)), "secret");
        EXPECT_EQ (Characters::ToString (3, eShowSensitiveData), "3"); // nothing sensitive in it
        EXPECT_EQ (Characters::ToString ("a"_k, eMaskSensitiveData), Characters::ToString ("a"_k));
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
