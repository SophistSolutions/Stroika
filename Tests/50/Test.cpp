/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
//  TEST    Foundation::Memory
#include "Stroika/Foundation/StroikaPreComp.h"

#include <atomic>
#include <deque>
#include <iostream>
#include <iterator>
#include <memory>
#include <mutex>
#include <random>
#include <set>
#include <sstream>
#include <thread>
#include <vector>

#include "Stroika/Foundation/Characters/String.h"
#include "Stroika/Foundation/Characters/ToString.h"
#include "Stroika/Foundation/Containers/Mapping.h"
#include "Stroika/Foundation/Debug/Assertions.h"
#include "Stroika/Foundation/Debug/Sanitizer.h"
#include "Stroika/Foundation/Debug/Trace.h"
#include "Stroika/Foundation/Debug/Valgrind.h"
#include "Stroika/Foundation/Debug/Visualizations.h"

#include "Stroika/Foundation/Memory/BLOB.h"
#include "Stroika/Foundation/Memory/Bits.h"
#include "Stroika/Foundation/Memory/BlockAllocated.h"
#include "Stroika/Foundation/Memory/ObjectFieldUtilities.h"
#include "Stroika/Foundation/Memory/Optional.h"
#include "Stroika/Foundation/Memory/SharedByValue.h"

#include "Stroika/Frameworks/Test/ArchtypeClasses.h"
#include "Stroika/Frameworks/Test/TestHarness.h"

using std::byte;

using namespace Stroika::Foundation;
using namespace Stroika::Foundation::Characters::Literals;
using namespace Stroika::Foundation::Memory;

using namespace Stroika::Frameworks;

using Test::ArchtypeClasses::OnlyDefaultConstructibleAndMoveable;

#if qStroika_HasComponent_googletest
namespace {
    GTEST_TEST (Foundation_Memory, Test1_Optional_)
    {
        {
            using Characters::String;
            optional<String> x;
            x = String{"x"};
        }
        {
            optional<int> x;
            EXPECT_TRUE (not x.has_value ());
            x = 1;
            EXPECT_TRUE (x.has_value ());
            EXPECT_EQ (*x, 1);
        }
        {
            // Careful about self-assignment
            optional<int> x;
            x = 3;
            x = max (*x, 1);
            EXPECT_EQ (x, 3);
        }
        auto testOptionalOfThingNotCopyable = [] () {
            {
                optional<OnlyDefaultConstructibleAndMoveable> n1;
                EXPECT_TRUE (not n1.has_value ());
                optional<OnlyDefaultConstructibleAndMoveable> n2{OnlyDefaultConstructibleAndMoveable ()}; // use r-value reference to move
                EXPECT_TRUE (n2.has_value ());
            }
            {
                [[maybe_unused]] optional<OnlyDefaultConstructibleAndMoveable> a;
                optional<OnlyDefaultConstructibleAndMoveable>                  a1{OnlyDefaultConstructibleAndMoveable ()};
                a1 = OnlyDefaultConstructibleAndMoveable ();
            }
        };
        testOptionalOfThingNotCopyable ();
        {
            optional<int> x;
            if (x) {
                EXPECT_TRUE (false);
            }
        }
        {
            optional<int> x;
            if (optional<int> y = x) {
                EXPECT_TRUE (false);
            }
        }
        {
            optional<int> x = 3;
            if (optional<int> y = x) {
                EXPECT_TRUE (y == 3);
            }
            else {
                EXPECT_TRUE (false);
            }
        }
        {
            float*  d1 = nullptr;
            double* d2 = nullptr;
            EXPECT_TRUE (not OptionalFromNullable (d1).has_value ());
            EXPECT_TRUE (not OptionalFromNullable (d2).has_value ());
        }
        {
            constexpr optional<int> x{1};
            EXPECT_EQ (x, 1);
        }
        {
            optional<int>                     d;
            [[maybe_unused]] optional<double> t1 = d;                    // no warnings - this direction OK
            [[maybe_unused]] optional<double> t2 = optional<double> (d); // ""
        }
        {
            [[maybe_unused]] optional<double> d;
            //Optional<uint64_t> t1 = d;                      // should generate warning or error
            // SKIP SINCE SWITCH TO C++ optional - generates warning - optional<uint64_t> t2 = optional<uint64_t> (d); // should not
        }
        {
            optional<int> x = 1;
            EXPECT_TRUE (Characters::ToString (x) == "1");
        }
        {
            // empty optional < any other value
            EXPECT_TRUE (optional<int>{} < -9999);
            EXPECT_TRUE (optional<int>{-9999} > optional<int>{});
        }
    }
    GTEST_TEST (Foundation_Memory, Optional_Monadic_)
    {
        // std::optional's own and_then/or_else/transform where the library has them, else Stroika's - same results either way
        const optional<int> kSome{3};
        const optional<int> kNone;
        auto                next = [] (int i) { return optional<int>{i + 1}; };
        EXPECT_EQ (And_Then (kSome, next), 4);
        EXPECT_EQ (And_Then (kNone, next), nullopt);
        auto seven = [] () { return optional<int>{7}; };
        EXPECT_EQ (Or_Else (kSome, seven), 3);
        EXPECT_EQ (Or_Else (kNone, seven), 7);
        auto twice = [] (int i) { return 2.5 * i; };
        EXPECT_EQ (Transform (kSome, twice), 7.5);
        EXPECT_EQ (Transform (kNone, twice), nullopt);
        static_assert (same_as<decltype (Transform (kSome, twice)), optional<double>>);
    }
}

namespace {
    struct Polymorphic_ {
        virtual ~Polymorphic_ () = default;
    };
    // whether NullCoalesce (p, d) compiles
    template <typename P, typename D>
    concept ICanNullCoalesce_ = requires (P p, D d) { Memory::NullCoalesce (p, d); };

    /*
     *  NullCoalesce returns a value - a copy, or moved out of a temporary optional - never a reference into its arguments: so it is
     *  safe given a temporary, and given a default of another type (#1327)
     */
    GTEST_TEST (Foundation_Memory, NullCoalesce_)
    {
        Debug::TraceContextBumper ctx{"{}::NullCoalesce_"};
        // a default of another type: the int 1024 becomes the optional's uint64_t
        EXPECT_EQ (NullCoalesce (optional<uint64_t>{}, 1024), 1024u);
        EXPECT_EQ (NullCoalesce (optional<uint64_t>{7}, 1024), 7u);
        // a temporary optional: the result outlives it
        auto               makeNumbers = [] () -> optional<vector<int>> { return vector<int>{1, 2, 3}; };
        const vector<int>& numbers     = NullCoalesce (makeNumbers ());
        EXPECT_EQ (numbers.size (), 3u);
        int sum = 0;
        for (int i : NullCoalesce (makeNumbers ())) {
            sum += i;
        }
        EXPECT_EQ (sum, 6);
        // two optionals
        EXPECT_EQ (NullCoalesce (optional<int>{}, optional<int>{3}), optional<int>{3});
        // pointers: a copy of what they point to, else the default
        const int  three = 3;
        const int* none  = nullptr;
        EXPECT_EQ (NullCoalesce (&three, 9), 3);
        EXPECT_EQ (NullCoalesce (none, 9), 9);
        EXPECT_EQ (NullCoalesce (MakeSharedPtr<int> (4)), 4);
        EXPECT_EQ (NullCoalesce (unique_ptr<int>{}, 5), 5);
        // a copy of what these point to would be wrong, so they do not compile: a polymorphic type, and a C string
        static_assert (ICanNullCoalesce_<shared_ptr<int>, int>);
        static_assert (ICanNullCoalesce_<optional<char>, char>);
        static_assert (not ICanNullCoalesce_<shared_ptr<Polymorphic_>, Polymorphic_>);
        static_assert (not ICanNullCoalesce_<const char*, char>);
    }

    GTEST_TEST (Foundation_Memory, Test2_SharedByValue)
    {
        using Memory::BLOB;
        // par Example Usage from doc header
        SharedByValue<vector<byte>> b{BLOB::FromHex ("abcd1245").Repeat (100).As<vector<byte>> ()};
        SharedByValue<vector<byte>> c = b; // copied by reference until 'c' or 'b' changed values
        EXPECT_EQ (c.cget (), b.cget ());
    }
}

namespace {
    GTEST_TEST (Foundation_Memory, Test_4_Optional_Of_Mapping_Copy_Problem_)
    {
        using namespace Stroika::Foundation::Memory;
        using namespace Stroika::Foundation::Containers;
        Mapping<int, float> ml1, ml2;
        ml1 = ml2;

        optional<Mapping<int, float>> ol1, ol2;
        if (ol2.has_value ()) {
            ml1 = *ol2;
        }
        ol1 = ml1;
        optional<Mapping<int, float>> xxxx2 (ml1);

        // fails to compile prior to 2013-09-09
        optional<Mapping<int, float>> xxxx1 (ol1);
        // fails to compile prior to 2013-09-09
        ol1 = ol2;
    }
}

namespace {
    GTEST_TEST (Foundation_Memory, MakeSpan_BWA_)
    {
        // a span of the 3 bools, not of the 2 values p and 3 - which braces made, with the C++26 draft's span (initializer_list)
        static constexpr bool kBools[] = {true, false, true};
#if not qCompilerAndStdLib_constexpr_inline_variable_address_compared_to_null_Buggy
        constexpr span<const bool> s = Memory::make_span_BWA<const bool> (kBools, 3);
        static_assert (s.size () == 3 and s[1] == false);
#endif
        EXPECT_EQ (Memory::make_span_BWA<const bool> (kBools, 3).size (), 3u);
    }
}

namespace {
    GTEST_TEST (Foundation_Memory, Test_6_Bits_)
    {
        //TEST now if compiler bug gone and works... --LGP 2024-05-25
        //
        // temporarily put this out here to avoid MSVC compiler bug -- LGP 2014-02-26
        // SB nested inside function where used...
        //  --LGP 2014-02-26
        struct X_ {
            int a = 0;
        };
        struct jimStdSP_ : std::enable_shared_from_this<jimStdSP_> {
            int                   field = 1;
            shared_ptr<jimStdSP_> doIt ()
            {
                return shared_from_this ();
            }
        };
        struct jimMIXStdSP_ : X_, std::enable_shared_from_this<jimMIXStdSP_> {
            int                      field = 1;
            shared_ptr<jimMIXStdSP_> doIt ()
            {
                return shared_from_this ();
            }
        };
        {
            EXPECT_EQ (Bit (0), 0x1u);
            EXPECT_EQ (Bit (1), 0x2u);
            EXPECT_EQ (Bit (3), 0x8u);
            EXPECT_EQ (Bit (15), 0x8000u);
            EXPECT_EQ (Bit<int> (1, 2), 6);
            EXPECT_EQ (Bit<int> (1, 2, 15), 0x8006);
        }
        {
            EXPECT_EQ (BitSubstring (0x3, 0, 1), 1);
            EXPECT_EQ (BitSubstring (0x3, 1, 2), 1);
            EXPECT_EQ (BitSubstring (0x3, 2, 3), 0);
            EXPECT_EQ (BitSubstring (0x3, 0, 3), 0x3);
            EXPECT_EQ (BitSubstring (0xff, 0, 8), 0xff);
            EXPECT_EQ (BitSubstring (0xff, 8, 16), 0x0);
            EXPECT_EQ (BitSubstring (0b10101010, 0, 1), 0x0);
            EXPECT_EQ (BitSubstring (0b10101010, 7, 8), 0x1);
        }
    }
}

namespace {
    GTEST_TEST (Foundation_Memory, Test_7_BLOB_)
    {
        {
            vector<uint8_t> b  = {1, 2, 3, 4, 5};
            Memory::BLOB    bl = b;
            EXPECT_TRUE (bl.size () == 5 and b == bl.As<vector<uint8_t>> ());
            EXPECT_TRUE (bl.size () == 5 and bl.As<vector<uint8_t>> () == b);
        }
        {
            // a container of one-byte elements, with data () and size (): its bytes
            EXPECT_EQ (Memory::BLOB (vector<byte>{byte{1}, byte{2}}).size (), 2u);
            EXPECT_EQ (Memory::BLOB (string{"ab"}).size (), 2u);
            static_assert (constructible_from<Memory::BLOB, vector<uint8_t>>);
            // but no container of wider elements - whose bytes differ by platform - nor an optional<int> (a range, in C++26)
            static_assert (not constructible_from<Memory::BLOB, vector<int>>);
            static_assert (not constructible_from<Memory::BLOB, optional<int>>);
        }
        {
            Memory::BLOB bl{1, 2, 3, 4, 5};
            EXPECT_TRUE (bl.size () == 5 and bl.As<vector<uint8_t>> () == (vector<uint8_t>{1, 2, 3, 4, 5}));
        }
        {
            DISABLE_COMPILER_CLANG_WARNING_START ("clang diagnostic ignored \"-Wself-assign-overloaded\"")
            DISABLE_COMPILER_CLANG_WARNING_START ("clang diagnostic ignored \"-Wself-move\"")
            DISABLE_COMPILER_GCC_WARNING_START ("GCC diagnostic ignored \"-Wpragmas\"")
            DISABLE_COMPILER_GCC_WARNING_START ("GCC diagnostic ignored \"-Wself-move\"") // PRAGMA WARNING ON GCC11 (g++ on ubuntu 20.04)but needed on i think g++ 13 and later
            Memory::BLOB bl{1, 2, 3, 4, 5};
            bl = bl; // assure self-assign OK
            bl = move (bl);
            EXPECT_TRUE (bl.size () == 5 and bl.As<vector<uint8_t>> () == (vector<uint8_t>{1, 2, 3, 4, 5}));
            DISABLE_COMPILER_CLANG_WARNING_END ("clang diagnostic ignored \"-Wself-move\"")
            DISABLE_COMPILER_CLANG_WARNING_END ("clang diagnostic ignored \"-Wself-assign-overloaded\"")
            DISABLE_COMPILER_GCC_WARNING_END ("GCC diagnostic ignored \"-Wself-move\"")
            DISABLE_COMPILER_GCC_WARNING_END ("GCC diagnostic ignored \"-Wpragmas\"")
        }
        {
            const char kSrc1_[] = "This is a very good test of a very good test";
            const char kSrc2_[] = "";
            const char kSrc3_[] = "We eat wiggly worms. That was a very good time to eat the worms. They are awesome!";
            const char kSrc4_[] = "0123456789";

            EXPECT_TRUE (Memory::BLOB ((const byte*)kSrc1_, (const byte*)kSrc1_ + ::strlen (kSrc1_)) ==
                         Memory::BLOB::FromRaw (kSrc1_, kSrc1_ + strlen (kSrc1_)));
            EXPECT_TRUE (Memory::BLOB ((const byte*)kSrc2_, (const byte*)kSrc2_ + ::strlen (kSrc2_)) ==
                         Memory::BLOB::FromRaw (kSrc2_, kSrc2_ + strlen (kSrc2_)));
            EXPECT_TRUE (Memory::BLOB ((const byte*)kSrc3_, (const byte*)kSrc3_ + ::strlen (kSrc3_)) ==
                         Memory::BLOB::FromRaw (kSrc3_, kSrc3_ + strlen (kSrc3_)));
            EXPECT_TRUE (Memory::BLOB ((const byte*)kSrc4_, (const byte*)kSrc4_ + ::strlen (kSrc4_)) ==
                         Memory::BLOB::FromRaw (kSrc4_, kSrc4_ + strlen (kSrc4_)));

            EXPECT_TRUE (Memory::BLOB ((const byte*)kSrc1_, (const byte*)kSrc1_ + ::strlen (kSrc1_)) ==
                         Memory::BLOB::FromRaw (kSrc1_, kSrc1_ + std::size (kSrc1_) - 1));
            EXPECT_TRUE (Memory::BLOB ((const byte*)kSrc2_, (const byte*)kSrc2_ + ::strlen (kSrc2_)) ==
                         Memory::BLOB::FromRaw (kSrc2_, kSrc2_ + std::size (kSrc2_) - 1));
            EXPECT_TRUE (Memory::BLOB ((const byte*)kSrc3_, (const byte*)kSrc3_ + ::strlen (kSrc3_)) ==
                         Memory::BLOB::FromRaw (kSrc3_, kSrc3_ + std::size (kSrc3_) - 1));
            EXPECT_TRUE (Memory::BLOB ((const byte*)kSrc4_, (const byte*)kSrc4_ + ::strlen (kSrc4_)) ==
                         Memory::BLOB::FromRaw (kSrc4_, kSrc4_ + std::size (kSrc4_) - 1));
        }
        {
            using Memory::BLOB;
            EXPECT_EQ (BLOB::FromHex ("61 70 70 6c 65 73 20 61 6e 64 20 70 65 61 72 73 0d 0a"),
                       (BLOB{0x61, 0x70, 0x70, 0x6c, 0x65, 0x73, 0x20, 0x61, 0x6e, 0x64, 0x20, 0x70, 0x65, 0x61, 0x72, 0x73, 0x0d, 0x0a}));
            EXPECT_EQ (BLOB::FromHex ("4a 94 99 ac 55 f7 a2 8b 1b ca 75 62 f6 9a cf de 41 9d"),
                       (BLOB{0x4a, 0x94, 0x99, 0xac, 0x55, 0xf7, 0xa2, 0x8b, 0x1b, 0xca, 0x75, 0x62, 0xf6, 0x9a, 0xcf, 0xde, 0x41, 0x9d}));
            EXPECT_EQ (BLOB::FromHex ("68 69 20 6d 6f 6d 0d 0a"), (BLOB{0x68, 0x69, 0x20, 0x6d, 0x6f, 0x6d, 0x0d, 0x0a}));
            EXPECT_EQ (BLOB::FromHex ("29 14 4a db 4e ce 20 45 09 56 e8 13 65 2f e8 d6"),
                       (BLOB{0x29, 0x14, 0x4a, 0xdb, 0x4e, 0xce, 0x20, 0x45, 0x09, 0x56, 0xe8, 0x13, 0x65, 0x2f, 0xe8, 0xd6}));
            EXPECT_EQ (BLOB::FromHex ("29144adb4ece20450956e813652fe8d6"),
                       (BLOB{0x29, 0x14, 0x4a, 0xdb, 0x4e, 0xce, 0x20, 0x45, 0x09, 0x56, 0xe8, 0x13, 0x65, 0x2f, 0xe8, 0xd6}));
            EXPECT_EQ (BLOB::FromHex ("29144adb4ece20450956e813652fe8d6").AsHex (), "29144adb4ece20450956e813652fe8d6");
        }
        {
            using Memory::BLOB;
            EXPECT_EQ (BLOB::FromBase64 ("aGVsbG8="), (BLOB{'h', 'e', 'l', 'l', 'o'}));
            EXPECT_EQ ((BLOB{'h', 'e', 'l', 'l', 'o'}.AsBase64 ()), "aGVsbG8=");
        }
        {
            using Memory::BLOB;
            constexpr char kRawBytes_[] = "jwv8YQUAAAAgY0hSTQAAeiYAAICEAAD6AAAAgOgAAHUwAADqYAAAOpgAABdwnLpRPAAA/45JREFU\r\n"
                                          "eF5M/XeTpPl1pQlmFcAWM99tbeavWZvtXRsba8EeatUECRIgAEKLKqC0zqpKrTNDeoRrLUNmVoGa\r\n"
                                          "7Nk12w8wa9PdBOrd5znXAzYkg1Hp4f4qf3/nPffcc+996ezsefNF8/K15pcvXXv55V9c++LlL13j\r\n";
            auto           b1           = BLOB::FromBase64 (kRawBytes_);
            auto           b2s          = b1.AsBase64 ();
            auto           b2           = BLOB::FromBase64 (b2s);
            EXPECT_EQ (b1, b2);
        }
        {
            using namespace Memory;
            auto b = "hello"_blob;
            EXPECT_EQ (b.size (), 5u);
            EXPECT_EQ (b[0], static_cast<byte> ('h'));
        }
        {
            using namespace Memory;
            auto b  = "hello"_blob;
            auto b2 = b.As<Streams::InputStream::Ptr<byte>> ().ReadAll ();
            EXPECT_EQ (b, b2);
        }
        {
            using namespace Memory;
            auto                            b   = "hello"_blob;
            Streams::InputStream::Ptr<byte> b2s = b;
            auto                            b2  = b2s.ReadAll ();
            EXPECT_EQ (b, b2);
        }
    }
}

namespace {
    GTEST_TEST (Foundation_Memory, TestInlineBuffer)
    {
        Debug::TraceContextBumper ctx{"TestInlineBuffer"};
        {
            InlineBuffer<int> x0{0};
            InlineBuffer<int> x1{x0};
            x0 = x1;
        }
        {
            // Test using String elements, since those will test construction/reserve logic
            using Characters::String;
            InlineBuffer<String> buf1{3};
            for (int i = 0; i < 1000; i++) {
                buf1.push_back (String{"hi mom"});
            }
            InlineBuffer<String> buf2{buf1};
            buf1.resize (0);
        }
        {
            InlineBuffer<int> x0{4};
            InlineBuffer<int> assign2;
            assign2 = x0;
            EXPECT_EQ (x0.size (), assign2.size ()); // test regression fixed 2019-03-20
            EXPECT_EQ (x0.size (), 4u);
        }
        {
            using namespace Characters;
            using String = Characters::String;
            InlineBuffer<String> buf; // so we test dtors called properly
            buf.push_back ("0");
            buf.push_back ("1");
            buf.push_back ("2");
            for (int i = 3; i < 100; ++i) {
                buf.push_back ("{}"_f(i));
            }
            EXPECT_EQ (buf.size (), 100u);
            for (int i = 0; i < 100; ++i) {
                EXPECT_EQ (buf[i], "{}"_f(i));
            }
            buf.Remove (9);
            EXPECT_EQ (buf.size (), 99u);
            for (int i = 0; i < 99; ++i) {
                if (i < 9) {
                    EXPECT_EQ (buf[i], "{}"_f(i));
                }
                else {
                    EXPECT_EQ (buf[i], "{}"_f(i + 1));
                }
            }
            buf.Remove (1, 9);
            EXPECT_EQ (buf.size (), 91u);
            for (int i = 0; i < 91; ++i) {
                if (i == 0) {
                    EXPECT_EQ (buf[i], "{}"_f(i));
                }
                else {
                    EXPECT_EQ (buf[i], "{}"_f(i + 9));
                }
            }
            buf.Remove (0);
            EXPECT_EQ (buf.size (), 90u);
            for (int i = 0; i < 90; ++i) {
                EXPECT_EQ (buf[i], "{}"_f(i + 10));
            }
            for (int i = 0; i < 10; ++i) {
                buf.Insert (i, "{}"_f(i));
            }
            for (int i = 0; i < 100; ++i) {
                EXPECT_EQ (buf[i], "{}"_f(i));
            }
        }
    }
}

namespace {
    GTEST_TEST (Foundation_Memory, InlineBufferFromSinglePassIterator_)
    {
        Debug::TraceContextBumper ctx{"InlineBufferFromSinglePassIterator_"};
        // reading a single-pass iterator consumes it - so it cannot be walked once to count and again to copy
        istringstream        in{"1 2 3 4 5"};
        InlineBuffer<int, 2> b{istream_iterator<int>{in}, istream_iterator<int>{}}; // more than fit inline, so it also grows
        EXPECT_EQ ((vector<int>{b.begin (), b.end ()}), (vector<int>{1, 2, 3, 4, 5}));
    }
}

namespace {
    GTEST_TEST (Foundation_Memory, Test9b_StackBuffer_)
    {
        {
            StackBuffer<int> x0{0};
        }
        {
            // Test using String elements, since those will test construction/reserve logic
            using Characters::String;
            StackBuffer<String> buf1{3};
            for (int i = 0; i < 1000; i++) {
                buf1.push_back (String{"hi mom"});
            }
            buf1.resize (0);
        }
        {
            StackBuffer<int> x0{4};
            StackBuffer<int> assign2;
            EXPECT_EQ (x0.size (), 4u);
        }
    }
}

namespace {
    GTEST_TEST (Foundation_Memory, Test10_OptionalSelfAssign_)
    {
        {
            DISABLE_COMPILER_CLANG_WARNING_START ("clang diagnostic ignored \"-Wself-assign-overloaded\""); // explicitly assigning value of variable ... to itself
            // ASSIGN
            {
                optional<int> x;
                x = x;
            }
            {
                optional<Characters::String> x;
                x = x;
            }
            {
                optional<int> x{1};
                x = x;
            }
            {
                optional<Characters::String> x{"x"};
                x = x;
            }
        }
        // note - see https://github.com/SophistSolutions/Stroika/issues/692 (STK-556) - we DON'T support Optional self-move
        DISABLE_COMPILER_CLANG_WARNING_END ("clang diagnostic ignored \"-Wself-assign-overloaded\"");
    }
}

namespace {
    namespace Private_ {
        struct X1 {
            int a;
            int b;
        };
        struct X2 {
        public:
            int a;

        private:
            int b;

        public:
            void* getBAddr ()
            {
                return &b;
            }
            static auto getBAddrOffset ()
            {
                return &X2::b;
            }

        private:
            FRIEND_TEST (Foundation_Memory, Test11_ObjectFieldUtilities_);
        };
    }
    GTEST_TEST (Foundation_Memory, Test11_ObjectFieldUtilities_)
    {
        {
            EXPECT_EQ (OffsetOf (&Private_::X1::a), 0u);
            EXPECT_TRUE (OffsetOf (&Private_::X1::b) >= sizeof (int));
        }
        {
            Private_::X1 t;
            static_assert (is_standard_layout_v<Private_::X1>);
            void* aAddr = &t.a;
            void* bAddr = &t.b;
            EXPECT_EQ (GetObjectOwningField (aAddr, &Private_::X1::a), &t);
            EXPECT_EQ (GetObjectOwningField (bAddr, &Private_::X1::b), &t);
        }
        {
            // Check and warning but since X2 is not standard layout, this isn't guaranteed to work
            Private_::X2 t;
            static_assert (not is_standard_layout_v<Private_::X2>);
            void* aAddr = &t.a;
            void* bAddr = t.getBAddr ();
            VerifyTestResultWarning (GetObjectOwningField (aAddr, &Private_::X2::a) == &t);
            VerifyTestResultWarning (GetObjectOwningField (bAddr, Private_::X2::getBAddrOffset ()) == &t);
        }
    }
}

namespace {
    struct Person {
        int firstName;
        int lastName;
    };
    struct NotDefaultConstructible {
        NotDefaultConstructible () = delete;
        constexpr NotDefaultConstructible (int)
        {
        }
        int firstName{};
        int lastName{};
    };
    GTEST_TEST (Foundation_Memory, Test12_OffsetOf_)
    {
        {
            [[maybe_unused]] size_t kOffset_ = OffsetOf (&Person::lastName);
            EXPECT_EQ (OffsetOf (&Person::firstName), 0u);
        }
        {
            [[maybe_unused]] size_t kOffset_ = OffsetOf (&NotDefaultConstructible::lastName);
            EXPECT_EQ (OffsetOf (&NotDefaultConstructible::firstName), 0u);
        }
    }

}

namespace {
    GTEST_TEST (Foundation_Memory, Test13_Resize_)
    {
        size_t           currentCapacity = 0;
        unsigned int     countOfReallocCopies{};
        constexpr size_t kCountOfResizes_ = 500 * 1024;
        for (size_t len = 0; len < kCountOfResizes_; ++len) {
            if (len > currentCapacity) {
                size_t newCapacity = Containers::Support::ReserveTweaks::GetScaledUpCapacity (len);
                EXPECT_TRUE (newCapacity >= len);
                currentCapacity = newCapacity;
                //DbgTrace (L"For %d (%f its log) resizes, we got %d reallocs, and allocated size=%d", len, log (len), countOfReallocCopies, newCapacity);
                if (len > 1) {
                    EXPECT_TRUE (countOfReallocCopies < log (len) * 4); // grows roughly logarithmically, but factor depends on scaling in GetScaledUpCapacity
                }
                ++countOfReallocCopies;
            }
        }
        DbgTrace ("For {} ({} its log) resizes, we got {} reallocs"_f, kCountOfResizes_, log (kCountOfResizes_), countOfReallocCopies);
        VerifyTestResultWarning (5 <= countOfReallocCopies and countOfReallocCopies <= 50);
    }
}

namespace {
    namespace Private_ {
        struct s {
            float a;
            char  b;
            char  bb;
            int   c;
            s () = delete; // no constructor
        };
#pragma pack(push, 1)
        struct s2 {
            float  a;
            char   b;
            char   bb;
            int    c;
            double d;
            char   e;
        };
#pragma pack(pop)
        struct a {
            int i;
            int j;
        };
        struct b {
            int i;
            int k;
        };
        struct ab : public a, public b {};
        DISABLE_COMPILER_MSC_WARNING_START (4121);
        DISABLE_COMPILER_MSC_WARNING_START (4324);
        struct alignas (16) al {
            float a;
            alignas (8) char b;
            char bb;
            char arr[20];
        };
#pragma pack(push, 2)
        struct al2 {
            char a;
            int  b;
            char c;
        };
#pragma pack(pop)
        DISABLE_COMPILER_MSC_WARNING_END (4324);
        DISABLE_COMPILER_MSC_WARNING_END (4121);
        struct big {
            char fBuf[4096];
            int  fLast;
        };
        struct v { // not standard-layout: a vtable pointer
            virtual ~v () = default;
            int  i{};
            char c{};
        };
        // the member's offset in a constructed object - what OffsetOf must agree with
        template <typename OUTER, typename T>
        size_t OffsetInObject (const OUTER& o, T OUTER::* member)
        {
            return static_cast<size_t> (reinterpret_cast<uintptr_t> (&(o.*member)) - reinterpret_cast<uintptr_t> (&o));
        }
    }

    GTEST_TEST (Foundation_Memory, Test14_OffsetOf_)
    {
        using namespace Private_;
        // no constructor, default aligning
        EXPECT_EQ (OffsetOf (&s::a), 0u);
        EXPECT_EQ (OffsetOf (&s::b), sizeof (float));
        EXPECT_EQ (OffsetOf (&s::bb), sizeof (float) + sizeof (char));
        EXPECT_EQ (OffsetOf (&s::c), alignof (s) * 2); // aligned b with bb

        // no alignment
        EXPECT_TRUE (OffsetOf (&s2::a) == 0);
        EXPECT_TRUE (OffsetOf (&s2::b) == sizeof (float));
        EXPECT_TRUE (OffsetOf (&s2::bb) == sizeof (float) + sizeof (char));
        EXPECT_TRUE (OffsetOf (&s2::c) == sizeof (float) + sizeof (char) * 2);
        EXPECT_TRUE (OffsetOf (&s2::d) == sizeof (float) + sizeof (char) * 2 + sizeof (int));
        EXPECT_TRUE (OffsetOf (&s2::e) == sizeof (float) + sizeof (char) * 2 + sizeof (int) + sizeof (double));
        static_assert (is_standard_layout_v<s2>);
        EXPECT_TRUE (OffsetOf (&s2::a) == offsetof (s2, a));
        EXPECT_TRUE (OffsetOf (&s2::b) == offsetof (s2, b));
        EXPECT_TRUE (OffsetOf (&s2::bb) == offsetof (s2, bb));
        EXPECT_TRUE (OffsetOf (&s2::c) == offsetof (s2, c));
        EXPECT_TRUE (OffsetOf (&s2::d) == offsetof (s2, d));
        EXPECT_TRUE (OffsetOf (&s2::e) == offsetof (s2, e));

        // simply
        EXPECT_EQ (OffsetOf (&a::i), 0u);
        EXPECT_EQ (OffsetOf (&a::j), sizeof (int));
        EXPECT_EQ (OffsetOf (&b::i), 0u);
        EXPECT_EQ (OffsetOf (&b::k), sizeof (int));

        // other based
        //Assert (OffsetOf(&ab::j) == sizeof (int));
        //Assert (OffsetOf<ab> (&ab::k) == sizeof (int) * 3);

        // special alignments
        EXPECT_EQ (OffsetOf (&al::a), 0u);
        EXPECT_EQ (OffsetOf (&al::b), 8u);
        EXPECT_EQ (OffsetOf (&al::bb), 9u);
        // Assert (OffsetOf (&al::arr) == 16);

        EXPECT_EQ (OffsetOf (&al2::a), 0u);
        EXPECT_EQ (OffsetOf (&al2::b), 2u);
        EXPECT_EQ (OffsetOf (&al2::c), 6u);

        // a large class too: OffsetOf's work does not grow with the class's size
        EXPECT_EQ (OffsetOf (&big::fLast), sizeof (big::fBuf));

        // as in a constructed object - also where offsetof is not defined
        {
            v vv;
            EXPECT_EQ (OffsetOf (&v::i), OffsetInObject (vv, &v::i));
            EXPECT_EQ (OffsetOf (&v::c), OffsetInObject (vv, &v::c));
            al aa{};
            EXPECT_EQ (OffsetOf (&al::arr), OffsetInObject (aa, &al::arr));
            ab  abab{};
            int ab::* inSecondBase = &ab::k;
            EXPECT_EQ (OffsetOf (inSecondBase), OffsetInObject (abab, inSecondBase));
            big bb{};
            EXPECT_EQ (OffsetOf (&big::fLast), OffsetInObject (bb, &big::fLast));
        }

#if qStroika_Foundation_Memory_Private_HasConstexprOffsetOf_
        // at compile time too
        static_assert (OffsetOf (&s::c) == alignof (s) * 2);
        static_assert (OffsetOf (&s2::e) == offsetof (s2, e));
        static_assert (OffsetOf (&al::b) == 8);
        static_assert (OffsetOf (&big::fLast) == sizeof (big::fBuf));
        {
            constexpr size_t kOffset = OffsetOf (&v::c);
            v                vv;
            EXPECT_EQ (kOffset, OffsetInObject (vv, &v::c));
        }
#endif
    }
}

namespace {
    GTEST_TEST (Foundation_Memory, Span_)
    {
        Debug::TraceContextBumper ctx{"Span_"};
        {
            char buf1[1024];
            char buf2[1024];
            EXPECT_TRUE (not Intersects (span{buf1}, span{buf2}));
            EXPECT_TRUE (Intersects (span{buf1}, span{buf1}));
            EXPECT_TRUE (Intersects (span{buf1}.subspan (3, 10), span{buf1}.subspan (4, 10)));
        }
    }
}

namespace {
    GTEST_TEST (Foundation_Memory, CompareBytes_)
    {
        Debug::TraceContextBumper ctx{"CompareBytes_"};
        // CompareBytes has a compile-time implementation and a run-time one (memcmp) - check both, and that bytes compare unsigned
        static constexpr uint8_t kA[] = {1, 2, 0x7F};
        static constexpr uint8_t kB[] = {1, 2, 0x80};
        static_assert (CompareBytes (kA, kA, size (kA)) == strong_ordering::equal);
        static_assert (CompareBytes (kA, kB, size (kA)) == strong_ordering::less);
        static_assert (CompareBytes (kB, kA, size (kA)) == strong_ordering::greater);
        static_assert (CompareBytes (kA, kB, 2) == strong_ordering::equal);
        static_assert (CompareBytes<uint8_t> (nullptr, nullptr, 0) == strong_ordering::equal);
        EXPECT_EQ (CompareBytes (kA, kA, size (kA)), strong_ordering::equal);
        EXPECT_EQ (CompareBytes (kA, kB, size (kA)), strong_ordering::less);
        EXPECT_EQ (CompareBytes (kB, kA, size (kA)), strong_ordering::greater);
        EXPECT_EQ (CompareBytes (kA, kB, 2), strong_ordering::equal);
        EXPECT_EQ (CompareBytes<uint8_t> (nullptr, nullptr, 0), strong_ordering::equal);
        {
            vector<byte> l (1000, byte{0x55});
            vector<byte> r = l;
            EXPECT_EQ (CompareBytes (span{l}, span{r}), strong_ordering::equal);
            r.back () = byte{0xFF};
            EXPECT_EQ (CompareBytes (span{l}, span{r}), strong_ordering::less);
            EXPECT_EQ (CompareBytes (span{r}, span{l}), strong_ordering::greater);
            EXPECT_EQ (CompareBytes (span{l}.subspan (0, 999), span{r}.subspan (0, 999)), strong_ordering::equal);
        }
    }
}

namespace {
    GTEST_TEST (Foundation_Memory, InlineBufferZeroPreDefined_)
    {
        Debug::TraceContextBumper ctx{"InlineBufferZeroPreDefined_"};
        InlineBuffer<int, 0>      x{};
        x.push_back (3);
        EXPECT_EQ (x.size (), 1u);
    }
}

namespace {
    struct BlockAllocatedObject_ : UseBlockAllocationIfAppropriate<BlockAllocatedObject_> {
        int fValue{1};
    };
    GTEST_TEST (Foundation_Memory, AddressSanitizerSeesBlockAllocatedUseAfterFree_)
    {
        Debug::TraceContextBumper ctx{"AddressSanitizerSeesBlockAllocatedUseAfterFree_"};
        // a block-allocated object - most String and container reps - read after it is freed, or freed twice: ASan reports
        // either, as for any other object (in its words for a poisoned block, where the configuration block-allocates it)
#if qCompilerAndStdLib_death_test_in_discarded_if_constexpr_Buggy
        if (Debug::kBuiltWithAddressSanitizer) {
#else
        if constexpr (Debug::kBuiltWithAddressSanitizer) {
#endif
            constexpr bool kBlockAllocated_ = UsesBlockAllocation<BlockAllocatedObject_> ();
            EXPECT_DEATH_IF_SUPPORTED (
                {
                    BlockAllocatedObject_* volatile p = new BlockAllocatedObject_; // volatile: no compile-time use-after-free warning
                    delete p;
                    [[maybe_unused]] volatile int v = p->fValue;
                },
                kBlockAllocated_ ? "use-after-poison" : "heap-use-after-free");
            EXPECT_DEATH_IF_SUPPORTED (
                {
                    BlockAllocatedObject_* volatile p = new BlockAllocatedObject_;
                    delete p;
                    delete p;
                },
                kBlockAllocated_ ? "use-after-poison" : "double-free");
        }
        else {
            GTEST_SKIP () << "not built with the address sanitizer";
        }
    }
    GTEST_TEST (Foundation_Memory, ValgrindSeesBlockAllocatedUseAfterFree_)
    {
        Debug::TraceContextBumper ctx{"ValgrindSeesBlockAllocatedUseAfterFree_"};
#if qStroika_FeatureSupported_Valgrind
        if (RUNNING_ON_VALGRIND) {
            // memcheck holds a freed block-allocated object off limits, so it reports a read of it - a use after free - as of any
            // other object. Asked here without reading it, which would be an error
            auto addressable = [] (const void* p) {
                char vbits[sizeof (int)];
                return VALGRIND_GET_VBITS (p, vbits, sizeof (vbits)) == 1;
            };
            BlockAllocatedObject_* volatile p = new BlockAllocatedObject_; // volatile: no compile-time use-after-free warning
            EXPECT_TRUE (addressable (&p->fValue));
            delete p;
            EXPECT_FALSE (addressable (&p->fValue));
            return;
        }
#endif
        GTEST_SKIP () << "not running under valgrind, or not configured --valgrind enable";
    }
}

namespace {
    // each size is a pool of its own, so a test's blocks do not meet another test's
    template <size_t N>
    struct Block_ {
        uint64_t fWords[N / sizeof (uint64_t)];
        void     Fill (uint64_t v)
        {
            for (auto& w : fWords)
                w = v;
        }
        bool Is (uint64_t v) const
        {
            for (auto w : fWords) {
                if (w != v)
                    return false;
            }
            return true;
        }
    };

    // run f (i) on nThreads threads at once, and join them
    template <typename F>
    void OnThreads_ (unsigned nThreads, F f)
    {
        vector<thread> ts;
        for (unsigned i = 0; i < nThreads; ++i) {
            ts.emplace_back ([&f, i] { f (i); });
        }
        for (auto& t : ts) {
            t.join ();
        }
    }

    GTEST_TEST (Foundation_Memory, BlockAllocator_ManyThreadsAllocatingAndFreeingOneSize_)
    {
        Debug::TraceContextBumper ctx{"BlockAllocator_ManyThreadsAllocatingAndFreeingOneSize_"};
        // each block is filled with its owner's mark and checked before it is freed: a block handed to two threads at once shows
        using B                      = Block_<48>;
        constexpr unsigned kThreads_ = 8;
        atomic<unsigned>   failures{0};
        OnThreads_ (kThreads_, [&] (unsigned t) {
            BlockAllocator<B> a;
            vector<B*>        held;
            uint64_t          next = (uint64_t{t} + 1) << 32;
            mt19937           rng{t};
            for (int i = 0; i < 20000; ++i) {
                // grow and shrink between 0 and 100 blocks held, in random order: crossing the cache's limit both ways
                if (held.size () < 100 and (held.empty () or rng () % 100 < 52)) {
                    B* p = a.allocate (1);
                    p->Fill (++next);
                    held.push_back (p);
                }
                else {
                    size_t idx = rng () % held.size ();
                    B*     p   = held[idx];
                    held[idx]  = held.back ();
                    held.pop_back ();
                    if (not p->Is (p->fWords[0]) or (p->fWords[0] >> 32) != uint64_t{t} + 1) {
                        ++failures;
                    }
                    a.deallocate (p, 1);
                }
            }
            for (B* p : held) {
                a.deallocate (p, 1);
            }
        });
        EXPECT_EQ (failures.load (), 0u);
    }

    GTEST_TEST (Foundation_Memory, BlockAllocator_BlocksAllocatedByOneThreadFreedByAnother_)
    {
        Debug::TraceContextBumper ctx{"BlockAllocator_BlocksAllocatedByOneThreadFreedByAnother_"};
        using B                          = Block_<56>;
        constexpr unsigned kProducers_   = 3;
        constexpr unsigned kConsumers_   = 3;
        constexpr unsigned kPerProducer_ = 30000;
        mutex              mu;
        deque<B*>          queue;
        atomic<unsigned>   producersDone{0};
        atomic<unsigned>   consumed{0};
        atomic<unsigned>   failures{0};
        OnThreads_ (kProducers_ + kConsumers_, [&] (unsigned t) {
            BlockAllocator<B> a;
            if (t < kProducers_) {
                for (unsigned i = 0; i < kPerProducer_; ++i) {
                    B* p = a.allocate (1);
                    p->Fill (uint64_t{t} << 32 | i);
                    lock_guard lock{mu};
                    queue.push_back (p);
                }
                ++producersDone;
            }
            else {
                for (;;) {
                    B* p = nullptr;
                    {
                        lock_guard lock{mu};
                        if (not queue.empty ()) {
                            p = queue.front ();
                            queue.pop_front ();
                        }
                        else if (producersDone.load () == kProducers_) {
                            return;
                        }
                    }
                    if (p == nullptr) {
                        this_thread::yield ();
                        continue;
                    }
                    if (not p->Is (p->fWords[0]) or (p->fWords[0] >> 32) >= kProducers_) {
                        ++failures;
                    }
                    a.deallocate (p, 1);
                    ++consumed;
                }
            }
        });
        EXPECT_EQ (failures.load (), 0u);
        EXPECT_EQ (consumed.load (), kProducers_ * kPerProducer_);
    }

    GTEST_TEST (Foundation_Memory, BlockAllocator_ThreadsAllocatingAndFreeingNeighboringBlocksAtOnce_)
    {
        Debug::TraceContextBumper ctx{"BlockAllocator_ThreadsAllocatingAndFreeingNeighboringBlocksAtOnce_"};
        // Each producer hands its blocks, one at a time, to a consumer, which checks and frees each as the producer allocates
        // the next - often the block beside it: so two threads, each through its own cache, (un)poison neighboring blocks at
        // once. Built with the address sanitizer, a block in use left marked free stops the test (use-after-poison).
        // 44 bytes, the size a 32-bit build's BlockAllocator gives a 44-byte type: half of such blocks would start midway
        // through one of ASan's 8-byte shadow granules. The pool itself, since a 64-bit build rounds no type to 44 bytes.
        constexpr size_t kSize_      = 44;
        using Pool_                  = Memory::Private_::BlockAllocationPool_<kSize_>;
        using Words_                 = uint32_t[kSize_ / sizeof (uint32_t)];
        constexpr unsigned kPairs_   = 3;
        constexpr unsigned kPerPair_ = 30000;
        constexpr unsigned kRounds_  = 3; // each round's threads end, returning their caches to the shared list
        atomic<unsigned>   failures{0};
        for (unsigned round = 0; round < kRounds_; ++round) {
            atomic<Words_*> slots[kPairs_]{};
            OnThreads_ (2 * kPairs_, [&] (unsigned t) {
                atomic<Words_*>& slot = slots[t / 2];
                for (uint32_t i = 0; i < kPerPair_; ++i) {
                    if (t % 2 == 0) {
                        Words_* p = static_cast<Words_*> (Pool_::Allocate (kSize_));
                        for (auto& w : *p) {
                            w = i;
                        }
                        while (slot.load () != nullptr) {
                            this_thread::yield ();
                        }
                        slot.store (p);
                    }
                    else {
                        Words_* p;
                        while ((p = slot.exchange (nullptr)) == nullptr) {
                            this_thread::yield ();
                        }
                        for (auto w : *p) {
                            if (w != i) {
                                ++failures;
                            }
                        }
                        Pool_::Deallocate (p);
                    }
                }
            });
        }
        EXPECT_EQ (failures.load (), 0u);
    }

    GTEST_TEST (Foundation_Memory, BlockAllocator_BlocksOfAnExitedThreadAreReused_)
    {
        Debug::TraceContextBumper ctx{"BlockAllocator_BlocksOfAnExitedThreadAreReused_"};
        // a thread's cache returns its blocks to the shared list as the thread ends, where another thread finds them
        using B              = Block_<200>; // a size nothing else here allocates, so this thread's own cache of it starts empty
        constexpr size_t kN_ = 20;
        set<const void*> exitedThreadsBlocks;
        OnThreads_ (1, [&] (unsigned) {
            BlockAllocator<B> a;
            B*                ps[kN_];
            for (auto& p : ps) {
                p = a.allocate (1);
                exitedThreadsBlocks.insert (p);
            }
            for (auto p : ps) {
                a.deallocate (p, 1);
            }
        });
        EXPECT_EQ (exitedThreadsBlocks.size (), kN_);
        BlockAllocator<B> a;
        B*                ps[kN_];
        size_t            reused = 0;
        for (auto& p : ps) {
            p = a.allocate (1);
            reused += exitedThreadsBlocks.count (p);
        }
        for (auto p : ps) {
            a.deallocate (p, 1);
        }
        EXPECT_GE (reused, kN_ / 2);
    }

    GTEST_TEST (Foundation_Memory, BlockAllocator_AllocatingAndFreeingWhileAThreadEnds_)
    {
        Debug::TraceContextBumper ctx{"BlockAllocator_AllocatingAndFreeingWhileAThreadEnds_"};
        // a thread_local constructed before the thread first allocates a block is destroyed after the thread's caches are returned:
        // its destructor then allocates and frees blocks of a size the thread used, and of one it did not
        using UsedB   = Block_<64>;
        using UnusedB = Block_<72>;
        static atomic<unsigned> sDestroyed;
        static atomic<unsigned> sFailures;
        struct Late_ {
            bool fTouched{false};
            ~Late_ ()
            {
                BlockAllocator<UsedB>   used;
                BlockAllocator<UnusedB> unused;
                UsedB*                  u  = used.allocate (1);
                UnusedB*                un = unused.allocate (1);
                u->Fill (7);
                un->Fill (9);
                if (not u->Is (7) or not un->Is (9)) {
                    ++sFailures;
                }
                used.deallocate (u, 1);
                unused.deallocate (un, 1);
                ++sDestroyed;
            }
        };
        sDestroyed = 0;
        sFailures  = 0;
        OnThreads_ (4, [&] (unsigned) {
            static thread_local Late_ sLate;
            sLate.fTouched = true;
            BlockAllocator<UsedB> used;
            vector<UsedB*>        held;
            for (int i = 0; i < 100; ++i) {
                held.push_back (used.allocate (1));
            }
            for (auto p : held) {
                used.deallocate (p, 1);
            }
        });
        EXPECT_EQ (sDestroyed.load (), 4u);
        EXPECT_EQ (sFailures.load (), 0u);
    }

    GTEST_TEST (Foundation_Memory, BlockAllocator_StillServesASizeAfterItsChunkCouldNotBeMadeAsAThreadEnded_)
    {
        Debug::TraceContextBumper ctx{"BlockAllocator_StillServesASizeAfterItsChunkCouldNotBeMadeAsAThreadEnded_"};
        DISABLE_COMPILER_MSC_WARNING_START (4127) // warning C4127: conditional expression is constant - VS2022 (19.44), not VS2026 (19.51)
        if (Debug::kBuiltWithAddressSanitizer or Debug::kBuiltWithThreadSanitizer or Debug::IsRunningUnderValgrind ()) {
            GTEST_SKIP () << "the sanitizers and valgrind stop the process at the failed allocation this needs";
        }
        DISABLE_COMPILER_MSC_WARNING_END (4127)
        // A block allocated as its thread ends - after the thread's caches went back to the shared list - comes from the shared
        // list alone. Making a chunk for it fails here (bad_alloc: a chunk is at least ten of these blocks, more memory than
        // any machine has): the shared list must still serve other threads - and fail them as plainly, not keep them waiting.
        // The pool itself, not BlockAllocator<T>: no type can be that big everywhere (MSVC refuses an array over 2 GB, C2148 - as of 19.52)
        static constexpr size_t kHugeSize_ = sizeof (void*) == 8 ? size_t{1024} * 1024 * 1024 * 1024 : size_t{400} * 1024 * 1024;
        using HugePool_                    = Memory::Private_::BlockAllocationPool_<kHugeSize_>;
        enum Outcome_ {
            eNotRun,
            eBadAlloc,
            eAllocated
        };
        static atomic<Outcome_> sLateOutcome;
        struct Late_ {
            bool fTouched{false};
            ~Late_ ()
            {
                try {
                    HugePool_::Deallocate (HugePool_::Allocate (kHugeSize_));
                    sLateOutcome = eAllocated;
                }
                catch (const bad_alloc&) {
                    sLateOutcome = eBadAlloc;
                }
            }
        };
        sLateOutcome = eNotRun;
        OnThreads_ (1, [] (unsigned) {
            static thread_local Late_ sLate; // made before the thread's first block, so destroyed after its caches are returned
            sLate.fTouched = true;
            BlockAllocator<Block_<64>> a;
            a.deallocate (a.allocate (1), 1);
        });
        if (sLateOutcome == eAllocated) {
            GTEST_SKIP () << "this machine granted the chunk (it overcommits memory), so no allocation failed";
        }
        ASSERT_EQ (sLateOutcome.load (), eBadAlloc);
        static atomic<bool> sOtherThreadEnded; // static: if it never ends, it outlives this test
        sOtherThreadEnded = false;
        thread other{[] () {
            try {
                HugePool_::Deallocate (HugePool_::Allocate (kHugeSize_));
            }
            catch (const bad_alloc&) {
            }
            sOtherThreadEnded = true;
        }};
        for (int i = 0; i < 1000 and not sOtherThreadEnded; ++i) {
            this_thread::sleep_for (chrono::milliseconds{10});
        }
        if (sOtherThreadEnded) {
            other.join ();
        }
        else {
            other.detach (); // nothing can end it
            ADD_FAILURE () << "allocating a block of that size on another thread waited for good: the shared list was left locked";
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
