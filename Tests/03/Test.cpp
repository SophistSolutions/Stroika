/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
//  TEST    Foundation::Common
#include "Stroika/Foundation/StroikaPreComp.h"

#include <algorithm>
#include <fstream>
#include <iostream>
#include <vector>

#include "Stroika/Foundation/Characters/Number.h"
#include "Stroika/Foundation/Characters/String.h"
#include "Stroika/Foundation/Characters/ToString.h"
#include "Stroika/Foundation/Common/Compare.h"
#include "Stroika/Foundation/Common/Concepts.h"
#include "Stroika/Foundation/Common/CountedValue.h"
#include "Stroika/Foundation/Common/Endian.h"
#include "Stroika/Foundation/Common/Enumeration.h"
#include "Stroika/Foundation/Common/GUID.h"
#include "Stroika/Foundation/Common/KeyValuePair.h"
#include "Stroika/Foundation/Common/Property.h"
#include "Stroika/Foundation/Common/SystemConfiguration.h"
#include "Stroika/Foundation/Common/TemplateUtilities.h"
#include "Stroika/Foundation/Common/UniqueID.h"
#include "Stroika/Foundation/Common/Version.h"
#include "Stroika/Foundation/Cryptography/Encoding/Algorithm/AES.h"
#include "Stroika/Foundation/DataExchange/ObjectVariantMapper.h"
#include "Stroika/Foundation/DataExchange/StructuredStreamEvents/Name.h"
#include "Stroika/Foundation/DataExchange/Variant/JSON/Reader.h"
#include "Stroika/Foundation/Database/SQL/ORM/Versioning.h"
#include "Stroika/Foundation/Debug/Assertions.h"
#include "Stroika/Foundation/Debug/Sanitizer.h"
#include "Stroika/Foundation/Debug/Trace.h"
#include "Stroika/Foundation/Debug/Visualizations.h"
#include "Stroika/Foundation/Execution/Common.h"
#include "Stroika/Foundation/Execution/Users.h"
#include "Stroika/Foundation/IO/FileSystem/DirectoryIterator.h"
#include "Stroika/Foundation/IO/FileSystem/FileInputStream.h"
#include "Stroika/Foundation/IO/FileSystem/FileOutputStream.h"
#include "Stroika/Foundation/IO/Network/InternetProtocol/IP.h"
#include "Stroika/Foundation/IO/Network/Socket.h"
#include "Stroika/Foundation/Math/Angle.h"
#include "Stroika/Foundation/Memory/BLOB.h"
#include "Stroika/Foundation/Memory/ObjectFieldUtilities.h"
#include "Stroika/Foundation/Streams/Stream.h"
#include "Stroika/Foundation/Traversal/DiscreteRange.h"

#include "Stroika/Frameworks/Test/ArchtypeClasses.h"
#include "Stroika/Frameworks/Test/TestHarness.h"

#include "Stroika/Current-Version.h"

using namespace Stroika::Foundation;
using namespace Stroika::Foundation::Common;
using namespace Stroika::Foundation::Characters::Literals;
using namespace Stroika::Foundation::Traversal;

using namespace Stroika::Frameworks;

using Test::ArchtypeClasses::OnlyCopyableMoveable;
using Test::ArchtypeClasses::OnlyCopyableMoveableAndTotallyOrdered;

static_assert (same_as<DifferenceType<int>, int>);
static_assert (same_as<DifferenceType<double>, double>);

static_assert (same_as<UnsignedOfIf<int>, unsigned int>);
static_assert (same_as<UnsignedOfIf<double>, double>);
static_assert (same_as<UnsignedOfIf<string>, string>);

#if qStroika_HasComponent_googletest
namespace {
    GTEST_TEST (Foundation_Common, SpaceshipAutoGenForOpEqualsForCommonGUIDBug_)
    {
        Debug::TraceContextBumper ctx{"{}::SpaceshipAutoGenForOpEqualsForCommonGUIDBug_ ()"};
        {
            Common::GUID guidFromStr{"61e4d49d-8c26-3480-f5c8-564e155c67a6"};
            DbgTrace ("GUID={}"_f, guidFromStr);
            Common::GUID guidFromArray{array<uint8_t, 16>{0x9d, 0xd4, 0xe4, 0x61, 0x26, 0x8c, 0x80, 0x34, 0xf5, 0xc8, 0x56, 0x4e, 0x15, 0x5c, 0x67, 0xa6}};
            if (Common ::GetEndianness () == Common::Endian::eX86) {
                EXPECT_EQ (::memcmp (&guidFromStr, &guidFromArray, sizeof (Common::GUID)), 0);
            }
            if (::memcmp (&guidFromStr, &guidFromArray, sizeof (Common::GUID)) == 0) {
                EXPECT_EQ (guidFromStr, guidFromArray); // fails due to qCompilerAndStdLib_SpaceshipAutoGenForOpEqualsForCommonGUID_Buggy
            }
        }
        {
            using namespace Characters;
            Common::GUID guidFromStr{"61e4d49d-8c26-3480-f5c8-564e155c67a6"};
            EXPECT_EQ ("{}"_f(guidFromStr), "61e4d49d-8c26-3480-f5c8-564e155c67a6");
        }
    }
}

// the deprecated Common::Property family's own tests
DISABLE_COMPILER_MSC_WARNING_START (4996);
DISABLE_COMPILER_GCC_WARNING_START ("GCC diagnostic ignored \"-Wdeprecated-declarations\"");
DISABLE_COMPILER_CLANG_WARNING_START ("clang diagnostic ignored \"-Wdeprecated-declarations\"");
namespace {
    namespace Test02_Properties_ {
        namespace Private_ {
            struct Headers {
            public:
                Headers ();
                Headers (const Headers& src);
                Headers (Headers&& src) noexcept;
                nonvirtual Headers& operator= (const Headers& rhs) = default; // properties are assignable, so this is OK
                nonvirtual Headers& operator= (Headers&& rhs) noexcept;

                Property<unsigned int>           contentLength1; // both refer to the private fContentLength_ field
                Property<unsigned int>           contentLength2;
                Property<unsigned int>           contentLength3;
                ExtendableProperty<unsigned int> contentLength4;

            private:
                unsigned int fContentLength_{0};
            };
            Headers::Headers ()
                // Can implement getter/setters with this capture (wastes a bit of space)
                : contentLength1{[this] ([[maybe_unused]] const auto* property) { return fContentLength_; },
                                 [this] ([[maybe_unused]] auto* property, const auto& contentLength) { fContentLength_ = contentLength; }}
                // Can implement getter/setters with Memory::GetObjectOwningField - to save space, but counts on exact
                // storage layout and not totally legal with non- is_standard_layout<> - see Memory::GetObjectOwningField
                , contentLength2{[] ([[maybe_unused]] const auto* property) {
                                     const Headers* thisObj = Memory::GetObjectOwningField (property, &Headers::contentLength2);
                                     return thisObj->fContentLength_;
                                 },
                                 [] ([[maybe_unused]] auto* property, auto contentLength) {
                                     Headers* thisObj         = Memory::GetObjectOwningField (property, &Headers::contentLength2);
                                     thisObj->fContentLength_ = contentLength;
                                 }}
                , contentLength3{[qStroika_Foundation_Common_Property_ExtraCaptureStuff] ([[maybe_unused]] const auto* property) {
                                     const Headers* headerObj = qStroika_Foundation_Common_Property_OuterObjPtr (property, &Headers::contentLength3);
                                     return headerObj->fContentLength_;
                                 },
                                 [qStroika_Foundation_Common_Property_ExtraCaptureStuff] ([[maybe_unused]] auto* property, auto contentLength) {
                                     Headers* thisObj = qStroika_Foundation_Common_Property_OuterObjPtr (property, &Headers::contentLength3);
                                     thisObj->fContentLength_ = contentLength;
                                 }}
                , contentLength4{[qStroika_Foundation_Common_Property_ExtraCaptureStuff] ([[maybe_unused]] const auto* property) {
                                     const Headers* headerObj = qStroika_Foundation_Common_Property_OuterObjPtr (property, &Headers::contentLength4);
                                     return headerObj->fContentLength_;
                                 },
                                 [qStroika_Foundation_Common_Property_ExtraCaptureStuff] ([[maybe_unused]] auto* property, auto contentLength) {
                                     Headers* thisObj = qStroika_Foundation_Common_Property_OuterObjPtr (property, &Headers::contentLength4);
                                     thisObj->fContentLength_ = contentLength;
                                 }}
            {
            }
            Headers::Headers (const Headers& src)
                : Headers{} // do default initialization of properties
            {
                // NOTE - cannot INITIALIZE properties with src.Properties values since they are not copy constructible
                // but they are assignable, so do that
                contentLength1 = src.contentLength1;
                contentLength2 = src.contentLength2;
                // COULD EITHER initialize fContentLength_ or pContentLength1/pContentLength2 - but no need to do both
            }
            Headers::Headers (Headers&& src) noexcept
                : Headers{} // do default initialization of properties
            {
                // NOTE - cannot MOVE properties with src.Properties values since they are not copy constructible
                // but they are assignable, so do that
                contentLength1 = src.contentLength1;
                contentLength2 = src.contentLength2;
                // COULD EITHER initialize fContentLength_ or pContentLength1/pContentLength2 - but no need to do both
            }
            Headers& Headers::operator= (Headers&& rhs) noexcept
            {
                // Could copy either properties or underlying field - no matter which
                fContentLength_ = rhs.fContentLength_;
                return *this;
            }
        }
    }
    GTEST_TEST (Foundation_Common, Properties_)
    {
        Debug::TraceContextBumper ctx{"{}::Properties_"};
        using namespace Test02_Properties_;
        Private_::Headers h;
        EXPECT_EQ (h.contentLength1, 0u);
        h.contentLength1 = 2;
        EXPECT_EQ (h.contentLength2, 2u);
        h.contentLength2 = 4;
        EXPECT_EQ (h.contentLength1, 4u);
        Private_::Headers h2 = h;
        EXPECT_EQ (h2.contentLength1, 4u);
        h.contentLength2 = 5;
        EXPECT_EQ (h.contentLength1, 5u);
        EXPECT_EQ (h2.contentLength1, 4u);

        {
            // event handlers
            EXPECT_EQ (h2.contentLength4, 4u);
            h2.contentLength4 = 5;
            EXPECT_EQ (h2.contentLength4, 5u);
            bool firstEventHandlerCalled{false};
            h2.contentLength4.rwPropertyChangedHandlers ().push_front ([&] ([[maybe_unused]] const auto& changes) {
                DbgTrace ("first event handler called"_f);
                firstEventHandlerCalled = true;
                return PropertyCommon::PropertyChangedEventResultType::eContinueProcessing;
            });
            h2.contentLength4 = 6;
            EXPECT_EQ (h2.contentLength4, 6u);
            bool secondEventHanlderCalled{false};
            EXPECT_TRUE (firstEventHandlerCalled);
            h2.contentLength4.rwPropertyChangedHandlers ().push_front ([&] ([[maybe_unused]] const auto& changes) {
                DbgTrace ("second event handler called"_f);
                secondEventHanlderCalled = true;
                return PropertyCommon::PropertyChangedEventResultType::eSilentlyCutOffProcessing;
            });
            h2.contentLength4 = 7;
            EXPECT_TRUE (secondEventHanlderCalled);
            EXPECT_EQ (h2.contentLength4, 6u); // because event handler returned PropertyChangedEventResultType::eSilentlyCutOffProcessing, this time NO
        }
    }
}
DISABLE_COMPILER_MSC_WARNING_END (4996);
DISABLE_COMPILER_GCC_WARNING_END ("GCC diagnostic ignored \"-Wdeprecated-declarations\"");
DISABLE_COMPILER_CLANG_WARNING_END ("clang diagnostic ignored \"-Wdeprecated-declarations\"");

namespace {
    namespace Test_StroikaProperty_ {
        // a property over each of a getter, and an overloaded one
        class Box {
            Stroika_PropertyOwner (Box);

        private:
            int GetWidth_ () const
            {
                return fWidth_;
            }
            void SetWidth_ (int w)
            {
                fWidth_ = w;
            }
            String Label_ () const
            {
                return fLabel_;
            }
            String Label_ (const String& prefix) const
            {
                return prefix + fLabel_;
            }
            void SetLabel_ (const String& l)
            {
                fLabel_ = l;
            }
            const String& LabelRef_ () const
            {
                return fLabel_;
            }

        public:
            Stroika_Property (int, width, GetWidth_, SetWidth_);
            Stroika_Property (String, label, Label_, SetLabel_);
            Stroika_ReadOnlyProperty (int, area, GetArea_);
            Stroika_ReadOnlyProperty (const String&, labelRef, LabelRef_);

        private:
            int GetArea_ () const
            {
                return fWidth_ * fWidth_;
            }

        private:
            int    fWidth_{};
            String fLabel_;
        };
        // properties of its own, beside its base's - its getter and setter declared after it
        class Box3D : public Box {
            Stroika_PropertyOwner (Box3D);

        public:
            Stroika_Property (int, depth, GetDepth_, SetDepth_);

        private:
            int GetDepth_ () const
            {
                return fDepth_;
            }
            void SetDepth_ (int d)
            {
                fDepth_ = d;
            }
            int fDepth_{};
        };
        // getter and setter written in place, over a private field declared after them
        class Panel {
            Stroika_PropertyOwner (Panel);

        public:
            Stroika_Property_WithLambdas (
                int, width, [] (const auto& self) { return self.width_; }, [] (auto& self, int w) { self.width_ = w; });
            Stroika_ReadOnlyProperty_WithLambdas (int, height, [] (const auto& self) { return self.width_ / 2; });

        private:
            int width_{};
        };
        // static properties - their static getters and setters private, declared after them
        class Settings {
        public:
            Stroika_StaticProperty (int, retries, GetRetries_, SetRetries_);
            Stroika_StaticReadOnlyProperty (String, name, GetName_);
            Stroika_StaticReadOnlyProperty (const String&, nameRef, NameRef_);

        private:
            static int GetRetries_ ()
            {
                return sRetries_;
            }
            static void SetRetries_ (int r)
            {
                sRetries_ = r;
            }
            static String GetName_ ()
            {
                return NameRef_ ();
            }
            static const String& NameRef_ ()
            {
                static const String kName_{"settings"sv};
                return kName_;
            }
            static inline int sRetries_{3};
        };
        template <typename OWNER>
        concept INameWritable_ = requires { OWNER::name = String{}; } or requires { OWNER::name (String{}); };
        template <typename BOX>
        concept IAreaAssignable_ = requires (BOX& b) { b.area = 3; };
        template <typename BOX>
        concept ILabelRefAssignable_ = requires (BOX& b) { b.labelRef (String{}); };
#if defined(__cpp_impl_reflection) and __cpp_impl_reflection >= 202506L
        // with reflection enabled, the owner finds itself
        class Unnamed {
            int GetN_ () const
            {
                return fN_;
            }
            void SetN_ (int n)
            {
                fN_ = n;
            }
            int fN_{};

        public:
            Stroika_Property (int, n, GetN_, SetN_);
        };
#endif
    }
    GTEST_TEST (Foundation_Common, StroikaProperty_)
    {
        using Test_StroikaProperty_::Box;
        static_assert (same_as<decltype (Box{}.width ()), int>);
        static_assert (same_as<decltype (Box{}.label ()), String>);
        Box b;
        b.width = 3;
        EXPECT_EQ (b.width (), 3);
        b.width (4);
        int w = b.width;
        EXPECT_EQ (w, 4);
        b.label = String{"x"};
        EXPECT_EQ (b.label (), "x"sv);
        Box c   = b;
        c.width = 5;
        EXPECT_EQ (b.width (), 4);
        EXPECT_EQ (c.width (), 5);
        c = b;
        EXPECT_EQ (c.width (), 4);
        EXPECT_EQ (c.label (), "x"sv);
        const Box& cb = b;
        EXPECT_EQ (cb.width (), 4);
        // read-only
        static_assert (same_as<decltype (Box{}.area ()), int>);
        static_assert (same_as<decltype (Box{}.labelRef ()), const String&>);
        static_assert (not Test_StroikaProperty_::IAreaAssignable_<Box> and not Test_StroikaProperty_::ILabelRefAssignable_<Box>);
        EXPECT_EQ (cb.area (), 16);
        int a = cb.area;
        EXPECT_EQ (a, 16);
        EXPECT_EQ (&cb.labelRef (), &b.labelRef ());
        EXPECT_EQ (cb.labelRef (), "x"sv);
        Test_StroikaProperty_::Box3D d;
        d.width = 1;
        d.depth = 2;
        EXPECT_EQ (d.width (), 1);
        EXPECT_EQ (d.depth (), 2);
        Test_StroikaProperty_::Panel p;
        p.width = 3;
        EXPECT_EQ (p.width (), 3);
        p.width (4);
        int pw = p.width;
        EXPECT_EQ (pw, 4);
        EXPECT_EQ (p.height (), 2);
#if defined(__cpp_impl_reflection) and __cpp_impl_reflection >= 202506L
        Test_StroikaProperty_::Unnamed u;
        u.n = 6;
        EXPECT_EQ (u.n (), 6);
#endif
    }
    GTEST_TEST (Foundation_Common, StroikaStaticProperty_)
    {
        using Test_StroikaProperty_::Settings;
        static_assert (same_as<decltype (Settings::retries ()), int>);
        static_assert (same_as<decltype (Settings::nameRef ()), const String&>);
        static_assert (not copy_constructible<remove_cvref_t<decltype (Settings::retries)>>); // so auto x = Settings::retries; does not compile
        static_assert (not Test_StroikaProperty_::INameWritable_<Settings>);
        EXPECT_EQ (Settings::retries (), 3);
        Settings::retries = 5;
        EXPECT_EQ (Settings::retries (), 5);
        Settings::retries (6);
        int r = Settings::retries;
        EXPECT_EQ (r, 6);
        Settings s;
        EXPECT_EQ (s.retries (), 6); // read through an object, as any static member
        EXPECT_EQ (Settings::name (), "settings"sv);
        String n = Settings::name;
        EXPECT_EQ (n, "settings"sv);
        EXPECT_EQ (&Settings::nameRef (), &Settings::nameRef ());
    }

    GTEST_TEST (Foundation_Common, CommonGUID_)
    {
        Debug::TraceContextBumper ctx{"{}::CommonGUID_"};
        using Common::GUID;
        {
            GUID g1 = GUID::GenerateNew ();
            GUID g2 = GUID::GenerateNew ();
            VerifyTestResultWarning (g1 != g2);
            VerifyTestResultWarning (g1 < g2 or g2 < g1);
        }
        {
            GUID g1 = GUID::GenerateNew ();
            EXPECT_EQ (GUID{g1.As<Characters::String> ()}, g1);
            EXPECT_EQ (GUID{g1.As<string> ()}, g1);
            EXPECT_EQ (GUID{g1.As<Memory::BLOB> ()}, g1);
        }
        {
            // operator<=> orders GUIDs as their text does - and their RFC 9562 bytes - not as their in-memory bytes (As<BLOB> ())
            for (int i = 0; i < 64; ++i) {
                GUID a = GUID::GenerateNew ();
                GUID b = GUID::GenerateNew ();
                EXPECT_EQ (a < b, a.As<string> () < b.As<string> ());
                EXPECT_EQ (a < b, a.AsRFC9562Bytes () < b.AsRFC9562Bytes ());
            }
            GUID lo{"00000001-0000-0000-0000-000000000000"sv};
            GUID hi{"00000100-0000-0000-0000-000000000000"sv};
            EXPECT_LT (lo, hi);
            EXPECT_LT (lo.As<string> (), hi.As<string> ());
            if (Common::GetEndianness () == Common::Endian::eX86) {
                EXPECT_GT (::memcmp (lo.data (), hi.data (), lo.size ()), 0); // in memory, Data1's low byte first: 01 vs 00
            }
        }
        {
            // GenerateNew () makes RFC 9562 version 4 (random) UUIDs: its version digit 4, its variant 8, 9, a or b
            for (int i = 0; i < 32; ++i) {
                string s = GUID::GenerateNew ().As<string> ();
                EXPECT_EQ (s[14], '4') << s;
                EXPECT_TRUE (s[19] == '8' or s[19] == '9' or s[19] == 'a' or s[19] == 'b') << s;
            }
        }
        {
            // GenerateNew () makes no GUID twice: 122 random bits make a repeat among 300,000 about a 1 in 10^26 chance - where a
            // generator of only 2^32 different GUIDs repeats about 10 times
            constexpr size_t             kN_ = 300'000;
            vector<array<std::byte, 16>> generated;
            generated.reserve (kN_);
            for (size_t i = 0; i < kN_; ++i) {
                generated.push_back (GUID::GenerateNew ().AsRFC9562Bytes ());
            }
            sort (generated.begin (), generated.end ());
            EXPECT_EQ (static_cast<size_t> (unique (generated.begin (), generated.end ()) - generated.begin ()), kN_);
        }
        {
            // RFC 9562's byte order is the order the text is written in - whatever this machine's own
            array<std::byte, 16> b{};
            for (size_t i = 0; i < b.size (); ++i) {
                b[i] = static_cast<std::byte> (i);
            }
            GUID g = GUID::FromRFC9562Bytes (b);
            EXPECT_EQ (g.As<Characters::String> (), "00010203-0405-0607-0809-0a0b0c0d0e0f");
            EXPECT_TRUE (g.AsRFC9562Bytes () == b);
            GUID g1 = GUID::GenerateNew ();
            EXPECT_EQ (GUID::FromRFC9562Bytes (g1.AsRFC9562Bytes ()), g1);
            static_assert (GUID::FromRFC9562Bytes (array<std::byte, 16>{std::byte{0x12}, std::byte{0x34}, std::byte{0x56}, std::byte{0x78}}).Data1 == 0x12345678);
#if qStroika_Platform_MacOS
            uuid_t u{};
            EXPECT_EQ (::uuid_parse ("61E4D49D-8C26-3480-F5C8-564E155C67A6", u), 0);
            EXPECT_EQ (GUID{u}.As<Characters::String> (), "61e4d49d-8c26-3480-f5c8-564e155c67a6");
#endif
        }
    }
}

namespace {
    GTEST_TEST (Foundation_Common, Compare_)
    {
        Debug::TraceContextBumper ctx{"{}::Compare_"};
        static_assert (IEqualsComparer<equal_to<int>, int>);
        static_assert (not IEqualsComparer<less<int>, int>);
    }
}

namespace {
    GTEST_TEST (Foundation_Common, Version_)
    {
        Debug::TraceContextBumper ctx{"{}::Version_"};
        using namespace Characters;
        using namespace Common;
        {
            constexpr Version kTestVersion_ = Version (1, 0, VersionStage::Alpha, 1, false);
            EXPECT_TRUE (kTestVersion_.AsPrettyVersionString () == "1.0a1x");
            EXPECT_TRUE (kTestVersion_ == Common::Version::FromPrettyVersionString ("1.0a1x"));
        }
        EXPECT_TRUE (Version (1, 0, VersionStage::Release, 0) == Version::FromPrettyVersionString ("1.0"));
        EXPECT_TRUE (Version (1, 0, VersionStage::Release, 1) == Version::FromPrettyVersionString ("1.0.1"));
        EXPECT_TRUE (Version (2, 0, VersionStage::Beta, 3) == Version::FromPrettyVersionString ("2.0b3"));

        auto verifier = [] (const Version& v, const String& prettyName, const String& win32VersionString) {
            EXPECT_TRUE (Version::FromPrettyVersionString (prettyName).AsWin32Version4DotString () == win32VersionString);
            EXPECT_TRUE (Version::FromPrettyVersionString (prettyName) == v);
            EXPECT_TRUE (Version::FromPrettyVersionString (prettyName) == Version::FromWin32Version4DotString (win32VersionString));
        };
        /*
         *  FROM EXAMPLE TEXT
         *      So Release 1.2b4 would be (in decimal place separated octets):
         *          1.2.96.9 (in hex 0x1.0x2.0x60.0x9)
         *      So Release 3.0 would be (in decimal place separated octets):
         *          3.0.160.1  (in hex 0x3.0x0.0xa0.0x1)
         *      So Release 3.0.1 would be (in decimal place separated octets):
         *          3.0.160.3  (in hex 0x3.0x0.0xa0.0x3)
         */
        verifier (Version{1, 2, VersionStage::Beta, 4, true}, "1.2b4", "1.2.96.9");
        verifier (Version{3, 0, VersionStage::Release, 0, true}, "3.0", "3.0.160.1");
        verifier (Version{3, 0, VersionStage::Release, 1, true}, "3.0.1", "3.0.160.3");
        {
            auto testRoundTrip = [] (uint32_t fullVer, uint8_t majorVer, uint8_t minorVer, VersionStage verStage, uint16_t verSubStage, bool finalBuild) {
                Version sv{fullVer};
                EXPECT_TRUE (sv.fMajorVer == majorVer);
                EXPECT_TRUE (sv.fMinorVer == minorVer);
                EXPECT_TRUE (sv.fVerStage == verStage);
                EXPECT_TRUE (sv.fVerSubStage == verSubStage);
                EXPECT_TRUE (sv.fFinalBuild == finalBuild);
                EXPECT_TRUE (sv.AsFullVersionNum () == fullVer);
            };
            // Could try a variety of these versions, but this should be enough...
            testRoundTrip (qStroika_Version_FullVersion, qStroika_Version_Major, qStroika_Version_Minor,
                           static_cast<VersionStage> (qStroika_Version_Stage), qStroika_Version_SubStage, qStroika_Version_FinalBuild);
        }
    }
}

namespace {
    namespace Test2_EnumNames_Private_ {
        using namespace Common;
        // a table written for Stroika v3.0d25 and before (below) - used as it is
        enum class fooEnum {
            eOne,
            eTwo,
        };
        constexpr EnumBounds<fooEnum> EnumBoundsOf (fooEnum)
        {
            return {fooEnum::eOne, fooEnum::eTwo};
        }
        // nothing declared: the identifiers as written
        enum class Plain {
            eRed,
            eGreen,
            eBlue = 3, // a gap at 2
        };
        constexpr EnumBounds<Plain> EnumBoundsOf (Plain)
        {
            return {Plain::eRed, Plain::eBlue};
        }
        // bounds the other ways: the DEPRECATED Stroika_Define_Enum_Bounds, and a specialization of kEnumBounds (below) - as for
        // an enum one may not add a function beside, one of namespace std's; and none at all
        DISABLE_COMPILER_MSC_WARNING_START (4996);
        DISABLE_COMPILER_GCC_WARNING_START ("GCC diagnostic ignored \"-Wdeprecated-declarations\"");
        DISABLE_COMPILER_CLANG_WARNING_START ("clang diagnostic ignored \"-Wdeprecated-declarations\"");
        enum class Macro {
            eA,
            eB,
            eC,
            Stroika_Define_Enum_Bounds (eA, eC)
        };
        DISABLE_COMPILER_MSC_WARNING_END (4996);
        DISABLE_COMPILER_GCC_WARNING_END ("GCC diagnostic ignored \"-Wdeprecated-declarations\"");
        DISABLE_COMPILER_CLANG_WARNING_END ("clang diagnostic ignored \"-Wdeprecated-declarations\"");
        enum class Specialized {
            eP,
            eQ
        };
        enum class NoBounds {
            eX,
            eY
        };
        // a uint8_t enum to its last value: one past it does not fit
        enum class Full : uint8_t {
            eZero = 0,
            eMax  = 255
        };
        constexpr EnumBounds<Full> EnumBoundsOf (Full)
        {
            return {Full::eZero, Full::eMax};
        }
        // Stroika's naming rule, and one name changed - not ASCII
        enum class Ruled {
            eAlpha,
            eBeta,
            eGamma,
        };
        constexpr EnumBounds<Ruled> EnumBoundsOf (Ruled)
        {
            return {Ruled::eAlpha, Ruled::eGamma};
        }
        StroikaNaming          EnumNamingRule (Ruled);
        constexpr EnumNameText EnumeratorName (Ruled r, EnumNameText byRule)
        {
            return r == Ruled::eBeta ? EnumNameText{u8"B\u00eata"} : byRule;
        }
        // an enum in a class: the rule by a friend declaration
        struct Holder {
            enum class Inner {
                eX,
                eY,
            };
            friend constexpr EnumBounds<Inner> EnumBoundsOf (Inner)
            {
                return {Inner::eX, Inner::eY};
            }
            friend StroikaNaming EnumNamingRule (Inner);
        };
        // names longer than EnumNameText::kMaxInlineBytes: a reflected identifier, and a u8"..." name - pointed at, not held
        enum class Long {
            eA,
            eThisEnumeratorIdentifierIsLongerThanSixtyFourBytesSoItsNameIsPointedAt,
        };
        constexpr EnumBounds<Long> EnumBoundsOf (Long)
        {
            return {Long::eA, Long::eThisEnumeratorIdentifierIsLongerThanSixtyFourBytesSoItsNameIsPointedAt};
        }
        constexpr EnumNameText EnumeratorName (Long l, EnumNameText byRule)
        {
            return l == Long::eA ? EnumNameText{u8"A u8 name longer than sixty-four bytes is pointed at, not copied - any length works"} : byRule;
        }
        // Stroika's rule on a long identifier: the name, its tail, is pointed at too
        enum class LongRuled {
            eA,
            eThisEnumeratorIdentifierIsLongerThanSixtyFourBytesSoItsTailIsPointedAtToo,
        };
        constexpr EnumBounds<LongRuled> EnumBoundsOf (LongRuled)
        {
            return {LongRuled::eA, LongRuled::eThisEnumeratorIdentifierIsLongerThanSixtyFourBytesSoItsTailIsPointedAtToo};
        }
        StroikaNaming EnumNamingRule (LongRuled);
        // no Stroika_Define_Enum_Bounds: no names (and declaring any for it fails the build)
        enum class Unbounded {
            eA,
            eB
        };
#if __cpp_impl_reflection >= 202506L
        // C++26 annotations, where the compiler has them: the rule, and names, on the enum itself
        // clang-format off
        enum class [[= StroikaNaming{}]] Annotated {
            eOne,
            eTwo [[= Named{"Deux"}]],
            eThree [[= Named{u8"Trois"}]],
            eFour [[= Named{"a char name longer than sixty-four bytes - kept by std::define_static_string, any length"}]],
        };
        // clang-format on
        constexpr EnumBounds<Annotated> EnumBoundsOf (Annotated)
        {
            return {Annotated::eOne, Annotated::eFour};
        }
#endif
    }
}
// bounds by a specialization of kEnumBounds - as an enum of namespace std's gets them
namespace Stroika::Foundation::Common {
    template <>
    inline constexpr auto kEnumBounds<Test2_EnumNames_Private_::Specialized> =
        EnumBounds<Test2_EnumNames_Private_::Specialized>{Test2_EnumNames_Private_::Specialized::eP, Test2_EnumNames_Private_::Specialized::eQ};
}
// a table written for Stroika v3.0d25 and before - k is DEPRECATED, but such a table still works, as this checks
namespace Stroika::Foundation::Common {
    DISABLE_COMPILER_MSC_WARNING_START (4996);
    DISABLE_COMPILER_GCC_WARNING_START ("GCC diagnostic ignored \"-Wdeprecated-declarations\"");
    DISABLE_COMPILER_CLANG_WARNING_START ("clang diagnostic ignored \"-Wdeprecated-declarations\"");
    template <>
    constexpr EnumNames<Test2_EnumNames_Private_::fooEnum> DefaultNames<Test2_EnumNames_Private_::fooEnum>::k{{{
        {Test2_EnumNames_Private_::fooEnum::eOne, L"eOne"},
        {Test2_EnumNames_Private_::fooEnum::eTwo, L"eTwo"},
    }}};
    DISABLE_COMPILER_MSC_WARNING_END (4996);
    DISABLE_COMPILER_GCC_WARNING_END ("GCC diagnostic ignored \"-Wdeprecated-declarations\"");
    DISABLE_COMPILER_CLANG_WARNING_END ("clang diagnostic ignored \"-Wdeprecated-declarations\"");
}
namespace {
    GTEST_TEST (Foundation_Common, EnumBounds_)
    {
        Debug::TraceContextBumper ctx{"{}::EnumBounds_"};
        using namespace Test2_EnumNames_Private_;
        using Characters::ToString;
        // by EnumBoundsOf: every value from the first to the last, an enumerator or not
        static_assert (kEnumBounds<Plain> == EnumBounds<Plain>{Plain::eRed, Plain::eBlue});
        static_assert (kEnumBounds<Plain>.Count () == 4 and kEnumBounds<Plain>.Contains (static_cast<Plain> (2)));
        static_assert (not kEnumBounds<Plain>.Contains (static_cast<Plain> (4)));
        // by the DEPRECATED macro, by a specialization of kEnumBounds - and none
        static_assert (kEnumBounds<Macro> == EnumBounds<Macro>{Macro::eA, Macro::eC});
        static_assert (kEnumBounds<Specialized>.Count () == 2);
        static_assert (IBoundedEnum<Plain> and IBoundedEnum<Macro> and IBoundedEnum<Specialized>);
        static_assert (not IBoundedEnum<NoBounds> and not IBoundedEnum<int>);
        EXPECT_EQ (ToString (Specialized::eQ), "eQ"sv); // its names, through its bounds
        EXPECT_EQ (ToString (NoBounds::eY), "1"sv);     // no bounds: its number
        // a uint8_t enum to its last value: Count past what the type holds; ToInt and ToEnum take eMax, Inc stops there
        static_assert (kEnumBounds<Full>.Count () == 256);
        static_assert (ToInt (Full::eMax) == 255 and ToEnum<Full> (255) == Full::eMax);
        // iterating them
        int n = 0;
        for ([[maybe_unused]] Plain p : DiscreteRange<Plain>::FullRange ().Elements ()) {
            ++n;
        }
        EXPECT_EQ (n, 4);
    }
    GTEST_TEST (Foundation_Common, EnumNames_)
    {
        Debug::TraceContextBumper ctx{"{}::EnumNames_"};
        using namespace Test2_EnumNames_Private_;
        using Characters::String;
        using Characters::ToString;
        // a table written for Stroika v3.0d25 and before, L"..." names: used as it is - read as then, by DefaultNames (DEPRECATED)
        DISABLE_COMPILER_MSC_WARNING_START (4996);
        DISABLE_COMPILER_GCC_WARNING_START ("GCC diagnostic ignored \"-Wdeprecated-declarations\"");
        DISABLE_COMPILER_CLANG_WARNING_START ("clang diagnostic ignored \"-Wdeprecated-declarations\"");
        EXPECT_TRUE (DefaultNames<fooEnum>{}.GetName (fooEnum::eOne) == u8"eOne");
        EXPECT_TRUE (kDefaultNames<fooEnum>.GetName (fooEnum::eTwo) == u8"eTwo");
        EXPECT_EQ (ToString (fooEnum::eTwo), "eTwo"sv);
        EXPECT_EQ (DefaultNames<fooEnum>{}.GetValue (L"eTwo", Execution::Exception<> (L"OutOfRange")), fooEnum::eTwo);
        try {
            (void)DefaultNames<fooEnum>{}.GetValue (L"missing", Execution::Exception<> (L"OutOfRange"));
            ADD_FAILURE () << "no exception";
        }
        catch (const Execution::Exception<>&) {
            // good
        }
        DISABLE_COMPILER_MSC_WARNING_END (4996);
        DISABLE_COMPILER_GCC_WARNING_END ("GCC diagnostic ignored \"-Wdeprecated-declarations\"");
        DISABLE_COMPILER_CLANG_WARNING_END ("clang diagnostic ignored \"-Wdeprecated-declarations\"");
        // nothing declared: the identifiers as written - and a value no enumerator has, no name
        static_assert (kDefaultNames<Plain>.size () == 3);
        EXPECT_EQ (ToString (Plain::eGreen), "eGreen"sv);
        EXPECT_EQ (ToString (static_cast<Plain> (2)), "2"sv);
        // looked up by "...", u8"..." or L"..."
        EXPECT_EQ (kDefaultNames<Plain>.PeekValue ("eBlue"), Plain::eBlue);
        EXPECT_EQ (kDefaultNames<Plain>.PeekValue (u8"eBlue"), Plain::eBlue);
        EXPECT_EQ (kDefaultNames<Plain>.PeekValue (L"eBlue"), Plain::eBlue);
        EXPECT_FALSE (kDefaultNames<Plain>.PeekValue ("Blue").has_value ());
        // Stroika's rule, and one name changed - not ASCII
        EXPECT_EQ (ToString (Ruled::eAlpha), "Alpha"sv);
        EXPECT_EQ (ToString (Ruled::eBeta), String{u8"B\u00eata"});
        EXPECT_EQ (kDefaultNames<Ruled>.PeekValue (L"B\u00eata"), Ruled::eBeta); // a wide, non-ASCII lookup
        EXPECT_EQ (ToString (Holder::Inner::eY), "Y"sv);
        // other lists: a copy with a change, or a list of its own - "...", u8"..." and L"..." alike
        constexpr EnumNames<Plain> kOther = kDefaultNames<Plain>.With (Plain::eRed, "rouge");
        static_assert (kOther.GetName (Plain::eRed) == u8"rouge");
        static_assert (kDefaultNames<Plain>.GetName (Plain::eRed) == u8"eRed"); // the default unchanged
        constexpr EnumNames<Plain> kMixed{{Plain::eRed, "R"}, {Plain::eGreen, u8"G"}, {Plain::eBlue, L"B"}};
        static_assert (kMixed.PeekValue ("G") == Plain::eGreen and kMixed.PeekValue (L"B") == Plain::eBlue);
        // all of it at compile time
        static_assert (kDefaultNames<Ruled>.GetName (Ruled::eGamma) == u8"Gamma");
        static_assert (kDefaultNames<fooEnum>.PeekValue (L"eOne") == fooEnum::eOne);
        // longer than kMaxInlineBytes: pointed at - a reflected identifier (at an exactly-sized copy), a u8"..." name (at the literal)
        static_assert (kDefaultNames<Long>.GetName (Long::eThisEnumeratorIdentifierIsLongerThanSixtyFourBytesSoItsNameIsPointedAt) ==
                       u8"eThisEnumeratorIdentifierIsLongerThanSixtyFourBytesSoItsNameIsPointedAt");
        static_assert (kDefaultNames<Long>.GetName (Long::eA).size () > EnumNameText::kMaxInlineBytes);
        EXPECT_EQ (ToString (Long::eThisEnumeratorIdentifierIsLongerThanSixtyFourBytesSoItsNameIsPointedAt),
                   "eThisEnumeratorIdentifierIsLongerThanSixtyFourBytesSoItsNameIsPointedAt"sv);
        EXPECT_EQ (kDefaultNames<Long>.PeekValue ("A u8 name longer than sixty-four bytes is pointed at, not copied - any length works"), Long::eA);
        static_assert (kDefaultNames<LongRuled>.GetName (LongRuled::eThisEnumeratorIdentifierIsLongerThanSixtyFourBytesSoItsTailIsPointedAtToo) ==
                       u8"ThisEnumeratorIdentifierIsLongerThanSixtyFourBytesSoItsTailIsPointedAtToo");
        EXPECT_EQ (ToString (LongRuled::eThisEnumeratorIdentifierIsLongerThanSixtyFourBytesSoItsTailIsPointedAtToo),
                   "ThisEnumeratorIdentifierIsLongerThanSixtyFourBytesSoItsTailIsPointedAtToo"sv);
        // FromStringConstant at run time: a literal has application lifetime (as Debug builds check), so it is pointed at
        {
            u8string_view text = u8"A run-time name longer than sixty-four bytes, pointed at - so it needs application lifetime";
            EnumNameText  n    = EnumNameText::FromStringConstant (text);
            EXPECT_TRUE (n.View () == text);
            EXPECT_TRUE (n.View ().data () == text.data ());
            // and a long u8"..." written at run time: pointed at the same way
            EnumNameText n2{u8"A long u8 literal written at run time is pointed at too - it has application lifetime, as checked"};
            EXPECT_TRUE (n2.View ().starts_with (u8"A long u8 literal") and n2.View ().size () > EnumNameText::kMaxInlineBytes);
        }
        // no Stroika_Define_Enum_Bounds: its number
        EXPECT_EQ (ToString (Unbounded::eB), "1"sv);
#if __cpp_impl_reflection >= 202506L
        // C++26 annotations: the rule's, and the names'
        static_assert (kDefaultNames<Annotated>.GetName (Annotated::eOne) == u8"One");
        static_assert (kDefaultNames<Annotated>.GetName (Annotated::eTwo) == u8"Deux");
        static_assert (kDefaultNames<Annotated>.GetName (Annotated::eThree) == u8"Trois");
        EXPECT_EQ (ToString (Annotated::eFour), "a char name longer than sixty-four bytes - kept by std::define_static_string, any length"sv);
        EXPECT_EQ (kDefaultNames<Annotated>.PeekValue ("Deux"), Annotated::eTwo);
#endif
    }
}

namespace {
    GTEST_TEST (Foundation_Common, Endian_)
    {
        Debug::TraceContextBumper ctx{"{}::Endian_"};
        using namespace Common;
        // GetEndianness () is a constant expression, and agrees with std::endian where that can answer
        static_assert (std::endian::native != std::endian::little or GetEndianness () == Endian::eLittle);
        static_assert (std::endian::native != std::endian::big or GetEndianness () == Endian::eBig);
        EXPECT_EQ (EndianConverter<uint16_t> (0xAABB, Endian::eBig, Endian::eLittle), 0xBBAA);
        EXPECT_EQ (EndianConverter<uint32_t> (0xAABBCCDD, Endian::eBig, Endian::eLittle), 0xDDCCBBAA);
    }
}

namespace {
    GTEST_TEST (Foundation_Common, ByteSwap_)
    {
        Debug::TraceContextBumper ctx{"{}::ByteSwap_"};
        // Common::StdCompat::byteswap is std::byteswap in C++23, and Stroika's own implementation before that
        using Common::StdCompat::byteswap;
        EXPECT_EQ (byteswap (uint8_t{0xAB}), uint8_t{0xAB});
        EXPECT_EQ (byteswap (uint16_t{0xAABB}), uint16_t{0xBBAA});
        EXPECT_EQ (byteswap (uint32_t{0xAABBCCDD}), uint32_t{0xDDCCBBAA});
        EXPECT_EQ (byteswap (uint64_t{0x0102030405060708}), uint64_t{0x0807060504030201});
        EXPECT_EQ (byteswap (byteswap (uint32_t{0x12345678})), uint32_t{0x12345678});
        EXPECT_EQ (static_cast<uint32_t> (byteswap (char16_t{0x0041})), 0x4100u);
        EXPECT_EQ (static_cast<uint32_t> (byteswap (char32_t{0x00000041})), 0x41000000u);
    }
}

namespace {
    GTEST_TEST (Foundation_Common, LibraryEnumsByStroikaNaming_)
    {
        // Stroika's own enums are named by its convention (StroikaNaming) - eFromStart is "FromStart" - not by IdentifierNaming
        using namespace DataExchange;
        using namespace IO;
        static_assert (kDefaultNames<Characters::StringShorteningPreference>.GetName (Characters::StringShorteningPreference::ePreferKeepLeft) ==
                       u8"PreferKeepLeft");
        static_assert (kDefaultNames<Characters::Number::Notation>.GetName (Characters::Number::Notation::ePlain) == u8"Plain");
        static_assert (kDefaultNames<ComparisonRelationType>.GetName (ComparisonRelationType::eEquals) == u8"Equals");
        static_assert (kDefaultNames<Cryptography::Encoding::Algorithm::AESOptions>.GetName (Cryptography::Encoding::Algorithm::AESOptions::e128_CBC) ==
                       u8"128_CBC");
        static_assert (kDefaultNames<ObjectVariantMapper::StructFieldInfo::NullFieldHandling>.GetName (
                           ObjectVariantMapper::StructFieldInfo::NullFieldHandling::eOmit) == u8"Omit");
        static_assert (kDefaultNames<StructuredStreamEvents::Name::NameType>.GetName (StructuredStreamEvents::Name::eElement) ==
                       u8"Element");
        static_assert (kDefaultNames<Variant::JSON::ReaderOptions::Algorithm>.GetName (Variant::JSON::ReaderOptions::Algorithm::eStroikaNative) ==
                       u8"StroikaNative");
        static_assert (kDefaultNames<Execution::SequencePolicy>.GetName (Execution::SequencePolicy::eSequential) == u8"Sequential");
        static_assert (kDefaultNames<Execution::UserNameFormat>.GetName (Execution::UserNameFormat::ePrettyName) == u8"PrettyName");
        static_assert (kDefaultNames<FileSystem::DirectoryIterator::IteratorReturnType>.GetName (
                           FileSystem::DirectoryIterator::IteratorReturnType::eFilenameOnly) == u8"FilenameOnly");
        static_assert (kDefaultNames<FileSystem::FileInputStream::BufferFlag>.GetName (FileSystem::FileInputStream::BufferFlag::eBuffered) == u8"Buffered");
        static_assert (kDefaultNames<FileSystem::FileOutputStream::FlushFlag>.GetName (FileSystem::FileOutputStream::FlushFlag::eToDisk) == u8"ToDisk");
        static_assert (kDefaultNames<FileSystem::FileOutputStream::AppendFlag>.GetName (FileSystem::FileOutputStream::AppendFlag::eAppend) == u8"Append");
        static_assert (kDefaultNames<FileSystem::FileOutputStream::BufferFlag>.GetName (FileSystem::FileOutputStream::BufferFlag::eUnbuffered) == u8"Unbuffered");
        static_assert (kDefaultNames<Network::InternetProtocol::IP::IPVersionSupport>.GetName (
                           Network::InternetProtocol::IP::IPVersionSupport::eIPV4Only) == u8"IPV4Only");
        static_assert (kDefaultNames<Network::Socket::ShutdownTarget>.GetName (Network::Socket::ShutdownTarget::eReads) == u8"Reads");
        static_assert (kDefaultNames<Math::Angle::AngleFormat>.GetName (Math::Angle::AngleFormat::eRadians) == u8"Radians");
        static_assert (kDefaultNames<Streams::Whence>.GetName (Streams::Whence::eFromStart) == u8"FromStart");
        EXPECT_EQ (Characters::ToString (Streams::Whence::eFromEnd), "FromEnd");
    }
}

namespace {
    GTEST_TEST (Foundation_Common, SaturationArithmetic_)
    {
        Debug::TraceContextBumper ctx{"{}::SaturationArithmetic_"};
        // Common::StdCompat's saturation arithmetic is std's in C++26, and Stroika's own implementation before that
        using Common::StdCompat::saturating_add;
        using Common::StdCompat::saturating_cast;
        using Common::StdCompat::saturating_div;
        using Common::StdCompat::saturating_mul;
        using Common::StdCompat::saturating_sub;

        static_assert (saturating_cast<int8_t> (1000) == 127);
        static_assert (saturating_cast<int8_t> (-1000) == -128);
        static_assert (saturating_cast<uint8_t> (-5) == 0);
        static_assert (saturating_cast<unsigned int> (ptrdiff_t{-5}) == 0u);
        static_assert (saturating_cast<int> (numeric_limits<size_t>::max ()) == numeric_limits<int>::max ());
        static_assert (saturating_cast<uint64_t> (numeric_limits<int64_t>::min ()) == 0u);
        static_assert (saturating_cast<int64_t> (numeric_limits<uint64_t>::max ()) == numeric_limits<int64_t>::max ());
        static_assert (saturating_cast<int> (42u) == 42);

        static_assert (saturating_add<int8_t> (100, 100) == 127);
        static_assert (saturating_add<int8_t> (-100, -100) == -128);
        static_assert (saturating_add<int8_t> (100, -100) == 0);
        static_assert (saturating_add<uint8_t> (200, 100) == 255);
        static_assert (saturating_add (numeric_limits<int>::max (), 1) == numeric_limits<int>::max ());
        static_assert (saturating_add (numeric_limits<unsigned int>::max (), 1u) == numeric_limits<unsigned int>::max ());

        static_assert (saturating_sub<int8_t> (-100, 100) == -128);
        static_assert (saturating_sub<int8_t> (100, -100) == 127);
        static_assert (saturating_sub<uint8_t> (5, 10) == 0);
        static_assert (saturating_sub (numeric_limits<int>::min (), 1) == numeric_limits<int>::min ());
        static_assert (saturating_sub (0, numeric_limits<int>::min ()) == numeric_limits<int>::max ());
        static_assert (saturating_sub (10u, 3u) == 7u);

        // every sign combination, either side of each limit
        static_assert (saturating_mul<int8_t> (16, 8) == 127);
        static_assert (saturating_mul<int8_t> (-16, -8) == 127);
        static_assert (saturating_mul<int8_t> (-11, -11) == 121);
        static_assert (saturating_mul<int8_t> (-1, -128) == 127);
        static_assert (saturating_mul<int8_t> (-128, -1) == 127);
        static_assert (saturating_mul<int8_t> (16, -9) == -128);
        static_assert (saturating_mul<int8_t> (-16, 9) == -128);
        static_assert (saturating_mul<int8_t> (-16, 8) == -128);
        static_assert (saturating_mul<int8_t> (1, -128) == -128);
        static_assert (saturating_mul<uint8_t> (16, 16) == 255);
        static_assert (saturating_mul<uint8_t> (15, 17) == 255);
        static_assert (saturating_mul (numeric_limits<int64_t>::max (), int64_t{2}) == numeric_limits<int64_t>::max ());
        static_assert (saturating_mul (numeric_limits<int64_t>::min (), int64_t{-1}) == numeric_limits<int64_t>::max ());
        static_assert (saturating_mul (0, numeric_limits<int>::min ()) == 0);

        static_assert (saturating_div<int8_t> (-128, -1) == 127);
        static_assert (saturating_div (numeric_limits<int>::min (), -1) == numeric_limits<int>::max ());
        static_assert (saturating_div (7, -2) == -3);
        static_assert (saturating_div (7u, 2u) == 3u);

        size_t big = numeric_limits<size_t>::max ();
        EXPECT_EQ (saturating_cast<int> (big), numeric_limits<int>::max ());
        EXPECT_EQ (saturating_mul (numeric_limits<int>::max () / 2, 3), numeric_limits<int>::max ());
    }
}

namespace {
    GTEST_TEST (Foundation_Common, UniqueID_)
    {
        Debug::TraceContextBumper ctx{"{}::UniqueID_"};
        struct A {};
        struct B {};
        static_assert (not same_as<UniqueID<A>, UniqueID<B>>); // a type of its own for each TAG
        UniqueID<A> a1 = UniqueID<A>::New ();
        UniqueID<A> a2 = UniqueID<A>::New ();
        EXPECT_NE (a1, a2);
        EXPECT_NE (a1, UniqueID<A>{}); // New () never gives the one naming nothing
        EXPECT_EQ (UniqueID<A>{}, UniqueID<A>{});
        UniqueID<A> copy = a1;
        EXPECT_EQ (copy, a1);
        EXPECT_NE (a1.ToString (), a2.ToString ());
    }
}

#if defined(__ELF__)
// each defined exactly when that sanitizer's runtime is linked in - an independent check of Debug::kBuiltWith*Sanitizer
extern "C" void __attribute__ ((weak)) __asan_init ();
extern "C" void __attribute__ ((weak)) __tsan_init ();
extern "C" void __attribute__ ((weak)) __ubsan_handle_builtin_unreachable (void*); // as g++'s builtin: @see Debug/Sanitizer.h
#endif
namespace {
    GTEST_TEST (Foundation_Common, SanitizerDetection_)
    {
        Debug::TraceContextBumper ctx{"{}::SanitizerDetection_"};
#if defined(__ELF__)
        EXPECT_EQ (Debug::kBuiltWithAddressSanitizer, &__asan_init != nullptr);
        EXPECT_EQ (Debug::kBuiltWithThreadSanitizer, &__tsan_init != nullptr);
#if defined(__clang__)
        // clang's asan and tsan runtimes include ubsan's handlers (g++'s do not, as of g++ 16), so with them this says nothing about ubsan
        const bool ubsanCheckable = not(Debug::kBuiltWithAddressSanitizer or Debug::kBuiltWithThreadSanitizer);
#else
        const bool ubsanCheckable = true;
#endif
        if (ubsanCheckable) {
            EXPECT_EQ (Debug::kBuiltWithUndefinedBehaviorSanitizer, &__ubsan_handle_builtin_unreachable != nullptr);
        }
        else {
            SkipTestPart ("kBuiltWithUndefinedBehaviorSanitizer not checked: clang's asan and tsan runtimes include ubsan's");
        }
#elif defined(_MSC_VER)
        // MSVC has no thread or undefined behavior sanitizer, and no weak symbols to check the address sanitizer with (as of MSVC 19.51)
        EXPECT_FALSE (Debug::kBuiltWithThreadSanitizer);
        EXPECT_FALSE (Debug::kBuiltWithUndefinedBehaviorSanitizer);
#else
        GTEST_SKIP () << "no 'SanitizerDetection' check on this platform";
#endif
    }
}

namespace {
    GTEST_TEST (Foundation_Common, SystemConfigruation_)
    {
        using namespace Characters::Literals;
        Debug::TraceContextBumper ctx{"{}::SystemConfigruation_"};
        using namespace Common;
        SystemConfiguration sc = GetSystemConfiguration ();
        DbgTrace ("systemConfig={}"_f, sc);
        DbgTrace ("systemConfig.actualOS={}"_f, sc.fActualOperatingSystem);
        DbgTrace ("systemConfig.apparentOS={}"_f, sc.fApparentOperatingSystem);
    }
}

namespace {
    GTEST_TEST (Foundation_Common, SystemConfiguration_MachineID_)
    {
        using namespace Characters::Literals;
        Debug::TraceContextBumper ctx{"{}::SystemConfiguration_MachineID_"};
        using namespace Common;
        optional<Common::GUID> id = GetSystemConfiguration_MachineID (); // (not traced: it is meant to stay on the machine)
#if qStroika_Platform_Windows or qStroika_Platform_MacOS
        EXPECT_TRUE (id.has_value ()); // every Windows install has a MachineGuid, every Mac a hardware UUID
#endif
#if qStroika_Platform_Linux
        // the OS's own: /etc/machine-id holds its 32 hex digits
        {
            ifstream in{"/etc/machine-id"};
            string   line;
            if (getline (in, line) and line.size () == 32) {
                ASSERT_TRUE (id.has_value ());
                EXPECT_EQ (id->As<Characters::String> ().ReplaceAll ("-"sv, ""sv).ToLowerCase (),
                           Characters::String::FromNarrowSDKString (line).ToLowerCase ());
            }
        }
#endif
        if (not id) {
            // normal in a container - Docker's Ubuntu images have no /etc/machine-id - so not a problem with the test machine
            GTEST_SKIP () << "this machine has no ID (eg. a container without /etc/machine-id)";
        }
        EXPECT_TRUE (GetSystemConfiguration_MachineID () == id); // the same every time
        // and in the whole SystemConfiguration - but not in its text, which is traced
        SystemConfiguration sc = GetSystemConfiguration ();
        EXPECT_TRUE (sc.fMachineID == id);
        EXPECT_FALSE (sc.ToString ().ToLowerCase ().Contains (id->As<Characters::String> ().ToLowerCase ()));
        // derived for an application: the same each time for it, different for another - and not the machine's own
        static const Common::GUID kApp1_{"315CAAE0-1335-57BF-A178-24C9EE756627"sv};
        static const Common::GUID kApp2_{"0F0E0D0C-0B0A-0908-0706-050403020100"sv};
        optional<Common::GUID>    a1 = GetSystemConfiguration_MachineID (kApp1_);
        ASSERT_TRUE (a1.has_value ());
        DbgTrace ("machine ID for kApp1_={}"_f, *a1);
        EXPECT_TRUE (*a1 != *id);
        EXPECT_TRUE (GetSystemConfiguration_MachineID (kApp1_) == a1);
        EXPECT_TRUE (GetSystemConfiguration_MachineID (kApp2_) != a1);
        // an RFC 9562 version 3 UUID: its version digit 3, its variant 8, 9, a or b
        string s = a1->As<string> ();
        EXPECT_EQ (s[14], '3') << s;
        EXPECT_TRUE (s[19] == '8' or s[19] == '9' or s[19] == 'a' or s[19] == 'b') << s;
    }
}

namespace {
    namespace Test5_SFINAE_Concepts_ {
        namespace Private_ {
            template <typename T>
            struct CONTAINER {
                using value_type = T;
                template <typename POTENTIALLY_ADDABLE_T>
                class IsAddable_t : public is_convertible<POTENTIALLY_ADDABLE_T, value_type> {};
            };
            template <typename TT>
            void TEST ()
            {
                static_assert (Traversal::IIterable<vector<TT>, Private_::CONTAINER<TT>::template IsAddable_t>);
            }
        }
    }
    GTEST_TEST (Foundation_Common, SFINAE_Concept)
    {
        Debug::TraceContextBumper ctx{"{}::SFINAE_Concept"};
        using namespace Test5_SFINAE_Concepts_;

        {
            static_assert (totally_ordered<int>);
            static_assert (totally_ordered<pair<int, int>>);
            //@todo - NOT SURE WHY FAILING - LGP 2024-01-28 - static_assert (totally_ordered<OnlyCopyableMoveableAndTotallyOrdered>);
            static_assert (totally_ordered<pair<OnlyCopyableMoveableAndTotallyOrdered, OnlyCopyableMoveableAndTotallyOrdered>>);
            static_assert (not totally_ordered<OnlyCopyableMoveable>);
            static_assert (not totally_ordered<OnlyCopyableMoveable>);
            static_assert (not totally_ordered<pair<OnlyCopyableMoveable, OnlyCopyableMoveable>>);
        }
        {
            static_assert (IEqualToOptimizable<int>);
            static_assert (IEqualToOptimizable<pair<int, int>>);
            static_assert (IEqualToOptimizable<OnlyCopyableMoveableAndTotallyOrdered>);
            static_assert (IEqualToOptimizable<pair<OnlyCopyableMoveableAndTotallyOrdered, OnlyCopyableMoveableAndTotallyOrdered>>);
            static_assert (not IEqualToOptimizable<OnlyCopyableMoveable>);
            static_assert (not equality_comparable<OnlyCopyableMoveable>);
            //@todo - NOT SURE WHY FAILING - LGP 2024-01-28 - static_assert (not equality_comparable<pair<OnlyCopyableMoveable, OnlyCopyableMoveable>>);

            //tmphack static_assert (not IEqualToOptimizable<pair<OnlyCopyableMoveable, OnlyCopyableMoveable>>);
            {
                using namespace Stroika::Foundation::Database::SQL::ORM;
                static_assert (not equality_comparable<TableProvisioner>);
                static_assert (not IEqualToOptimizable<TableProvisioner>);
            }
        }
        {
            struct X {};
            static_assert (totally_ordered<int>);
            static_assert (not totally_ordered<X>);
            static_assert (totally_ordered<pair<int, int>>);
            static_assert (totally_ordered<tuple<int, string>>);
            static_assert (not totally_ordered<pair<int, X>>);
            static_assert (not totally_ordered<tuple<X, int>>);
            static_assert (not totally_ordered<Common::KeyValuePair<X, int>>);
        }
        {
            struct X_ {};
            static_assert (equality_comparable<int>);
            static_assert (not equality_comparable<X_>);
            static_assert (equality_comparable<pair<int, int>>); // makes sense
            //???     static_assert (equality_comparable<pair<X_, X_>>);     // makes NO sense - but appears to be defect in definition of pair<>
            // - fixed in C++26 according to https://en.cppreference.com/w/cpp/utility/pair/operator_cmp - undefined in C++14 and later so dont check
            static_assert (equality_comparable<tuple<int, string>>);
            //??      static_assert (equality_comparable<tuple<int, X_>>);                    // similarly defect with tuple it appears
            static_assert (not equality_comparable<Common::KeyValuePair<int, X_>>); // works cuz conditionally defined operator==
        }
        {
            using Traversal::Iterator;
            static_assert (input_iterator<Iterator<int>>);
            static_assert (input_iterator<Iterator<Characters::Character>>);
            static_assert (input_iterator<Iterator<int>>); // @todo figure out why forward_iterator doesn't work here, but maybe OK
        }
        {
            static_assert (Traversal::IIterableOfTo<vector<int>, int>);
            static_assert (not Traversal::IIterableOfTo<vector<int>, char*>);
            static_assert (not Traversal::IIterableOfTo<vector<int>, String>);
            static_assert (not Traversal::IIterableOfTo<char, String>);
        }
        {
            // Test from https://stackoverflow.com/questions/7943525/is-it-possible-to-figure-out-the-parameter-type-and-return-type-of-a-lambda
            auto lambda  = [] (int i) { return long (i * 10); };
            using traits = FunctionTraits<decltype (lambda)>;
            static_assert (traits::kArity == 1);
            static_assert (same_as<long, traits::result_type>);
            static_assert (same_as<int, traits::arg_t<0>>);
        }
        {
            static_assert (Traversal::IIterable<vector<int>, Private_::CONTAINER<int>::IsAddable_t>);
            static_assert (not Traversal::IIterable<vector<char*>, Private_::CONTAINER<int>::IsAddable_t>);
            Private_::TEST<int> ();
        }
        {
            // verify Configuration::ExtractValueType_t works right
            static_assert (same_as<Common::ExtractValueType_t<vector<int>>, int>);
            static_assert (same_as<Common::ExtractValueType_t<int>, void>);
            static_assert (same_as<Common::ExtractValueType_t<Containers::Collection<char>>, char>);
            static_assert (same_as<Common::ExtractValueType_t<Traversal::Iterator<string>>, string>);
            static_assert (same_as<Common::ExtractValueType_t<vector<int>&>, int>);
            static_assert (same_as<Common::ExtractValueType_t<const vector<int>&>, int>);
            static_assert (same_as<Common::ExtractValueType_t<vector<int>&&>, int>);
            static_assert (same_as<Common::ExtractValueType_t<int*>, int>);
            static_assert (same_as<Common::ExtractValueType_t<const int*>, int>);
        }
    }
}

namespace {
    GTEST_TEST (Foundation_Common, KeyValuePairNoexcept_)
    {
        Debug::TraceContextBumper ctx{"KeyValuePairNoexcept_"};
        // A KeyValuePair copies, and moves, without throwing exactly when both its members do - so a vector of them moves its
        // elements as it grows, rather than copying them.
        static_assert (is_nothrow_move_constructible_v<KeyValuePair<Characters::String, DataExchange::VariantValue>>);
        static_assert (is_nothrow_copy_constructible_v<KeyValuePair<int, int>>);
        struct ThrowingCopy_ {
            ThrowingCopy_ () = default;
            ThrowingCopy_ (const ThrowingCopy_&) noexcept (false)
            {
            }
            ThrowingCopy_ (ThrowingCopy_&&) noexcept = default;
        };
        static_assert (not is_nothrow_copy_constructible_v<KeyValuePair<int, ThrowingCopy_>>);
        static_assert (not is_nothrow_constructible_v<KeyValuePair<int, ThrowingCopy_>, const int&, const ThrowingCopy_&>);
        static_assert (is_nothrow_move_constructible_v<KeyValuePair<int, ThrowingCopy_>>);
        struct ThrowingMove_ {
            ThrowingMove_ ()                     = default;
            ThrowingMove_ (const ThrowingMove_&) = default;
            ThrowingMove_ (ThrowingMove_&&) noexcept (false)
            {
            }
        };
        static_assert (not is_nothrow_move_constructible_v<KeyValuePair<int, ThrowingMove_>>);
    }
}

namespace {
    GTEST_TEST (Foundation_Common, StdCompatExpected_)
    {
        Debug::TraceContextBumper ctx{"StdCompatExpected_"};
        // std::expected where the library has it, else (C++20) Stroika's stand-in - the same API either way
        using E = StdCompat::expected<int, Characters::String>;
        const E good{3};
        const E bad{StdCompat::unexpected<Characters::String>{"oops"_k}};
        EXPECT_TRUE (good.has_value ());
        EXPECT_FALSE (bad.has_value ());
        EXPECT_EQ (*good, 3);
        EXPECT_EQ (bad.error (), "oops"sv);
        EXPECT_EQ (good.value_or (7), 3);
        EXPECT_EQ (bad.value_or (7), 7);
        EXPECT_EQ (good.error_or ("none"_k), "none"sv);
        EXPECT_EQ (bad.error_or ("none"_k), "oops"sv);
        EXPECT_EQ (E{bad}.value_or (7), 7); // the && overloads
        EXPECT_EQ (E{bad}.error_or ("none"_k), "oops"sv);
    }
}

namespace {
    namespace IConstexprable_Test_ {
        struct Aggregate {
            int  fX{1};
            char fC{'.'};
        };
        struct OnlyIntConstructor { // no default constructor - usable at compile time all the same
            constexpr OnlyIntConstructor (int)
            {
            }
        };
        struct AllocatesInInitializer { // usable at compile time - though not default constructed, which allocates
            int* fP = new int{3};
        };
        struct NonConstexprConstructor {
            NonConstexprConstructor ()
            {
            }
        };
        struct NonConstexprDestructor {
            ~NonConstexprDestructor ()
            {
            }
        };
    }
    GTEST_TEST (Foundation_Common, IConstexprable_)
    {
        Debug::TraceContextBumper ctx{"IConstexprable_"};
        using namespace IConstexprable_Test_;
        static_assert (IConstexprable<int>);
        static_assert (IConstexprable<optional<double>>);
        static_assert (IConstexprable<Aggregate>);
        static_assert (IConstexprable<OnlyIntConstructor>);
        static_assert (IConstexprable<AllocatesInInitializer>);
        static_assert (not IConstexprable<NonConstexprConstructor>);
        static_assert (not IConstexprable<NonConstexprDestructor>);
        [[maybe_unused]] constexpr OnlyIntConstructor kOne{1}; // what IConstexprable allows
    }
    GTEST_TEST (Foundation_Common, CountedValue_)
    {
        Debug::TraceContextBumper ctx{"CountedValue_"};
        // equal just where both the value and the count are - as <=> has it
        static_assert (CountedValue<int>{1, 2} == CountedValue<int>{1, 2});
        static_assert (CountedValue<int>{1, 2} != CountedValue<int>{1, 3});
        static_assert (CountedValue<int>{1, 2} != CountedValue<int>{2, 2});
        static_assert ((CountedValue<int>{1, 2} <=> CountedValue<int>{1, 3}) != 0);
        EXPECT_NE ((CountedValue<int>{1, 2}), (CountedValue<int>{1, 3}));
    }
}

namespace {
    namespace NoUniqueAddressVCBuggy_Test_ {
        // MSVC's [[msvc::no_unique_address]] places a member on top of other data in these class shapes (@see
        // Stroika_ATTRIBUTE_NO_UNIQUE_ADDRESS), so Stroika_ATTRIBUTE_NO_UNIQUE_ADDRESS_VCBUGGY must not apply it there
        struct Empty_ {};
        struct Empty2_ {};
        // the base has such a member too, and the class declares data members after its own
        struct BaseWithEmpty_ {
            int64_t                                            fBase{1};
            Stroika_ATTRIBUTE_NO_UNIQUE_ADDRESS_VCBUGGY Empty_ fEmpty;
        };
        struct DerivedWithEmpty_ : BaseWithEmpty_ {
            Stroika_ATTRIBUTE_NO_UNIQUE_ADDRESS_VCBUGGY Empty2_ fEmpty2;
            int64_t                                             fX{2};
            int64_t                                             fY{3};
        };
        // such a member is the first data member of a class whose base is not empty
        struct VirtualBase_ {
            virtual ~VirtualBase_ () = default;
        };
        struct EmptyFirst_ : VirtualBase_ {
            Stroika_ATTRIBUTE_NO_UNIQUE_ADDRESS_VCBUGGY Empty_ fEmpty;
            int64_t                                            fX{2};
        };
        // do the objects at a and b share a byte?
        template <typename A, typename B>
        bool Overlap_ (const A& a, const B& b)
        {
            auto pa = reinterpret_cast<uintptr_t> (&a);
            auto pb = reinterpret_cast<uintptr_t> (&b);
            return pa < pb + sizeof (B) and pb < pa + sizeof (A);
        }
    }
    GTEST_TEST (Foundation_Common, NoUniqueAddressVCBuggy_)
    {
        Debug::TraceContextBumper ctx{"NoUniqueAddressVCBuggy_"};
        using namespace NoUniqueAddressVCBuggy_Test_;
        DerivedWithEmpty_ d;
        EXPECT_FALSE (Overlap_ (d.fX, d.fBase));
        EXPECT_FALSE (Overlap_ (d.fY, d.fBase));
        EXPECT_FALSE (Overlap_ (d.fX, d.fY));
        EXPECT_EQ (d.fBase + d.fX + d.fY, 6);
        EmptyFirst_ e;
        EXPECT_FALSE (Overlap_ (e.fX, static_cast<const VirtualBase_&> (e))); // its vtable pointer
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
