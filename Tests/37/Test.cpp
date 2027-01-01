/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
//  TEST    Foundation::DataExchange::Other
#include "Stroika/Foundation/StroikaPreComp.h"

#include <iostream>

#include "Stroika/Foundation/DataExchange/Atom.h"
#include "Stroika/Foundation/DataExchange/InternetMediaType.h"
#include "Stroika/Foundation/DataExchange/InternetMediaTypeRegistry.h"
#include "Stroika/Foundation/DataExchange/JSON/JWT.h"
#include "Stroika/Foundation/DataExchange/OptionsFile.h"
#include "Stroika/Foundation/Debug/Assertions.h"
#include "Stroika/Foundation/Debug/Trace.h"
#include "Stroika/Foundation/Debug/Visualizations.h"
#include "Stroika/Foundation/Execution/Logger.h"
#include "Stroika/Foundation/Execution/ModuleGetterSetter.h"
#include "Stroika/Foundation/IO/FileSystem/WellKnownLocations.h"
#include "Stroika/Foundation/Streams/ExternallyOwnedSpanInputStream.h"

#include "Stroika/Frameworks/Test/TestHarness.h"

using namespace Stroika::Foundation;
using namespace Stroika::Foundation::Characters::Literals;
using namespace Stroika::Foundation::DataExchange;

using namespace Stroika::Frameworks;

using Execution::ModuleGetterSetter;
using Traversal::Iterable;

#if qStroika_HasComponent_googletest
namespace {
    GTEST_TEST (Foundation_DataExchange_Other, Atom_)
    {
        Debug::TraceContextBumper ctx{"{}::Atom_"};
        {
            Atom<> a = "d";
            Atom<> b = "d";
            EXPECT_EQ (a, b);
            EXPECT_EQ (a.GetPrintName (), "d");
            EXPECT_EQ (a.As<String> (), "d");
            EXPECT_EQ (a.As<wstring> (), L"d");
            EXPECT_TRUE (not a.empty ());
        }
        {
            EXPECT_TRUE (Atom<> ().empty ());
        }
        {
            Atom<> a = "d";
            Atom<> b = "e";
            EXPECT_TRUE (a != b);
            EXPECT_TRUE (not a.empty ());
            Atom<> c = a;
            EXPECT_EQ (c, a);
        }
    }
}

namespace {
    GTEST_TEST (Foundation_DataExchange_Other, OptionsFile_)
    {
        Debug::TraceContextBumper ctx{"{}::OptionsFile_"};
        struct MyData_ {
            bool               fEnabled = false;
            optional<DateTime> fLastSynchronizedAt;
        };
        OptionsFile of{"MyModule"sv,
                       [] () -> ObjectVariantMapper {
                           ObjectVariantMapper mapper;
                           mapper.AddClass<MyData_> ({
                               {"Enabled"sv, &MyData_::fEnabled},
                               {"Last-Synchronized-At"sv, &MyData_::fLastSynchronizedAt},
                           });
                           return mapper;
                       }(),
                       OptionsFile::kDefaultUpgrader,
                       [] (const String& moduleName, const String& fileSuffix) -> filesystem::path {
                           return IO::FileSystem::WellKnownLocations::GetTemporary () / (moduleName + fileSuffix).As<filesystem::path> ();
                       }};
        MyData_     m = of.Read<MyData_> (MyData_{}); // will return default values if file not present
        of.Write (m);                                 // test writing
    }
}

namespace {
    struct MyData_ {
        bool               fEnabled = false;
        optional<DateTime> fLastSynchronizedAt;
    };
    struct ModuleGetterSetter_Implementation_MyData_ {
        ModuleGetterSetter_Implementation_MyData_ ()
            : fOptionsFile_{"MyModule"sv,
                            [] () -> ObjectVariantMapper {
                                ObjectVariantMapper mapper;
                                mapper.AddClass<MyData_> ({
                                    {"Enabled"sv, &MyData_::fEnabled},
                                    {"Last-Synchronized-At"sv, &MyData_::fLastSynchronizedAt},
                                });
                                return mapper;
                            }(),
                            OptionsFile::kDefaultUpgrader,
                            [] (const String& moduleName, const String& fileSuffix) -> filesystem::path {
                                // for regression tests write to /tmp
                                return IO::FileSystem::WellKnownLocations::GetTemporary () / (moduleName + fileSuffix).As<filesystem::path> ();
                            }}
            , fActualCurrentConfigData_{fOptionsFile_.Read<MyData_> (MyData_{})}
        {
            Set (fActualCurrentConfigData_); // assure derived data (and changed fields etc) up to date
        }
        MyData_ Get () const
        {
            return fActualCurrentConfigData_;
        }
        void Set (const MyData_& v)
        {
            fActualCurrentConfigData_ = v;
            fOptionsFile_.Write (v);
        }

    private:
        OptionsFile fOptionsFile_;
        MyData_     fActualCurrentConfigData_; // automatically initialized just in time, and externally synchronized
    };

    ModuleGetterSetter<MyData_, ModuleGetterSetter_Implementation_MyData_> sModuleConfiguration_;

    GTEST_TEST (Foundation_DataExchange_Other, Test3_ModuleGetterSetter_)
    {
        Debug::TraceContextBumper ctx{"{}::Test3_ModuleGetterSetter_"};
        if (sModuleConfiguration_.Get ().fEnabled) {
            auto n = sModuleConfiguration_.Get ();
            sModuleConfiguration_.Set (n);
        }
    }
}

namespace {
    GTEST_TEST (Foundation_DataExchange_Other, VariantValue_)
    {
        Debug::TraceContextBumper ctx{"{}::VariantValue_"};

        using namespace Containers;
        using namespace Characters;
        using namespace Time;
        {
            Collection<VariantValue> vc;
            VariantValue             vv{vc};
        }
        {
            optional<String> x1;
            optional<Date>   x2;
            String           representAs1 = VariantValue::FromOptional (x1).As<String> ();
            String           representAs2 = VariantValue::FromOptional (x2).As<String> ();
            x1                            = VariantValue{representAs1}.As<optional<String>> ();
            x2                            = VariantValue{representAs2}.As<optional<Date>> ();
        }
        {
            auto roundTrip = [] (auto tValue) {
                using T = remove_cvref_t<decltype (tValue)>;
                VariantValue vv;
                if constexpr (Common::IOptional<T>) {
                    vv = VariantValue::FromOptional (tValue);
                }
                else {
                    vv = VariantValue{tValue};
                }
                String representation = vv.As<String> ();
                return VariantValue{representation}.As<T> ();
            };
            EXPECT_EQ (roundTrip ("v"_k), "v");
            EXPECT_EQ (roundTrip (5), 5);
            EXPECT_EQ (roundTrip (optional<int>{}), optional<int>{});
            EXPECT_EQ (roundTrip (optional<Date>{}), optional<Date>{});
            const DateTime kT1_{Date{January / 3 / 1944}, nullopt, Timezone::kLocalTime}; // a date alone's ISO 8601 text names no time zone: read back in local time
            EXPECT_EQ (roundTrip (kT1_), kT1_);

            // But doesn't work perfectly. Empty string and optional<String>{} get represented as the same so that's ambiguous
            EXPECT_EQ (roundTrip (String{}), String{});
            EXPECT_EQ (roundTrip (optional<String>{}), nullopt);
            EXPECT_EQ (roundTrip (optional<String>{String{}}), nullopt); // oops - but really how could it tell?
        }
        DbgTrace ("mapping_vv={}"_f, Mapping<String, VariantValue>{{"a", 3}});
        {
            EXPECT_EQ (VariantValue{8}, VariantValue{8});
            EXPECT_NE (VariantValue{8}, VariantValue{9}); // FAILED: Ensure; EqualsComparer{}(*this, rhs) == (ThreeWayComparer{}(*this, rhs) == 0);
        }
        {
            // a float is a double (binary64) on every platform, whatever long double is there: a long double passes through at
            // double precision, As<long double> () widens the double, and text is read as a double too
            const long double third = 1.0L / 3;
            EXPECT_EQ (VariantValue{third}.As<String> (), "0.3333333333333333"sv);
            EXPECT_EQ (VariantValue{third}.As<long double> (), static_cast<long double> (1.0 / 3));
            EXPECT_EQ (VariantValue{0.1L}.As<long double> (), static_cast<long double> (0.1));
            EXPECT_EQ (VariantValue{"0.1"sv}.As<long double> (), static_cast<long double> (0.1));
            EXPECT_EQ (VariantValue{third}, VariantValue{1.0 / 3});
            // so a value's text is the same everywhere - the shortest that reads back - and reads back as exactly that double
            EXPECT_EQ (VariantValue{0.1 + 0.2}.As<String> (), "0.30000000000000004"sv);
            for (double d : {0.1, 1.0 / 3, 0.1 + 0.2, -2.5, 1e300, numeric_limits<double>::max (), numeric_limits<double>::min (),
                             numeric_limits<double>::denorm_min ()}) {
                const String text = VariantValue{d}.As<String> ();
                EXPECT_EQ (VariantValue{text}.As<double> (), d) << text.AsUTF8<string> ();
            }
            // a long double out of double's range is infinity or 0 as a double, as static_cast<double> makes it
            if constexpr (numeric_limits<long double>::max_exponent > numeric_limits<double>::max_exponent) {
                EXPECT_EQ (VariantValue{numeric_limits<long double>::max ()}.As<double> (), numeric_limits<double>::infinity ());
                EXPECT_EQ (VariantValue{numeric_limits<long double>::denorm_min ()}.As<double> (), 0.0);
            }
            // text out of double's range, as the readers read a number: 0 where too small for a double, with its sign; not a
            // double - nan - where too large
            EXPECT_EQ (VariantValue{"1e-400"sv}.As<double> (), 0.0);
            EXPECT_TRUE (signbit (VariantValue{"-1e-400"sv}.As<double> ()));
            EXPECT_TRUE (isnan (VariantValue{"1e400"sv}.As<double> ()));
        }
        {
            // VariantValue (bool) takes exactly a bool: any pointer converts to bool, but must not quietly become VariantValue{true}
            EXPECT_TRUE ((convertible_to<bool, VariantValue>));
            EXPECT_EQ (VariantValue{true}.GetType (), VariantValue::eBoolean);
            EXPECT_FALSE ((constructible_from<VariantValue, const int*>));
            EXPECT_FALSE ((convertible_to<const VariantValue*, VariantValue>));
            // were a pointer a VariantValue, a standard library with the C++26 draft's span (initializer_list) constructor (P2447,
            // withdrawn by P4144 - but in libstdc++ 16 and libc++ 22) would make the span{&item, 1} Append passes on a list of TWO
            Sequence<VariantValue> s;
            s.Append (VariantValue{3});
            s.Insert (0, VariantValue{"x"sv});
            EXPECT_EQ (s.size (), 2u);
            EXPECT_EQ (s[1], VariantValue{3});
        }
        {
            // no VariantValue constructor takes an optional, so std::optional converts an optional<T> to an
            // optional<VariantValue> - an empty one stays empty - rather than wrapping it, empty or not, into one VariantValue
            EXPECT_FALSE ((constructible_from<VariantValue, optional<String>>));
            EXPECT_FALSE ((optional<VariantValue>{optional<String>{}}.has_value ()));
            optional<VariantValue> fromEmptyInt = optional<int>{};
            EXPECT_FALSE (fromEmptyInt.has_value ());
            EXPECT_TRUE ((optional<VariantValue>{optional<int>{3}} == VariantValue{3}));
            EXPECT_TRUE (VariantValue::FromOptional (optional<String>{}).IsNull ());
            EXPECT_EQ (VariantValue::FromOptional (optional<int>{3}), VariantValue{3});
            // null is neither empty () nor As<bool> () == false
            EXPECT_TRUE (VariantValue{nullopt}.IsNull ());
            EXPECT_FALSE (VariantValue{false}.IsNull ());
            EXPECT_FALSE (VariantValue{String{}}.IsNull ());
        }
    }
}

namespace {
    GTEST_TEST (Foundation_DataExchange_Other, JWT)
    {
        Debug::TraceContextBumper ctx{"{}::JTW"};
        using namespace DataExchange::JSON;
        auto encodedJWT =
            "eyJhbGciOiJIUzI1NiIsInR5cCI6IkpXUyJ9.eyJpc3MiOiJhdXRoMCIsInNhbXBsZSI6InRlc3QifQ.lQm3N2bVlqt2-1L-FsOjtR6uE-L4E9zJutMWKIe1v1M";
        JWT jwt{encodedJWT};
        {
            // exactly three parts, none of them empty
            const String kHeader_ = "eyJhbGciOiJub25lIiwidHlwIjoiSldUIn0"sv, kPayload_ = "eyJuYmYiOjEwMDAsImV4cCI6MjAwMH0"sv, kSignature_ = "c2ln"sv;
            EXPECT_NO_THROW ((JWT{kHeader_ + "." + kPayload_ + "." + kSignature_, false}));
            EXPECT_THROW ((JWT{kHeader_ + ".." + kPayload_ + "." + kSignature_, false}), BadFormatException);
            EXPECT_THROW ((JWT{kHeader_ + "." + kPayload_ + "." + kSignature_ + ".", false}), BadFormatException);
            EXPECT_THROW ((JWT{"." + kHeader_ + "." + kPayload_ + "." + kSignature_, false}), BadFormatException);
            EXPECT_THROW ((JWT{kHeader_ + "." + kPayload_ + ".", false}), BadFormatException); // no signature
            EXPECT_THROW ((JWT{kHeader_ + "." + kPayload_, false}), BadFormatException);
        }
        for (auto& claim : jwt.GetHeaderClaims ()) {
            DbgTrace ("header claim: {}"_f, claim);
        }
        for (auto& claim : jwt.GetPayloadClaims ()) {
            DbgTrace ("payload claim: {}"_f, claim);
        }
        if (auto audience = jwt.GetAudience ()) {
            DbgTrace ("Audience is {}"_f, *audience);
        }
        DbgTrace ("ValidFor={}"_f, jwt.GetValidFor ());
        // [nbf, exp): RFC 7519 accepts a token from nbf, and not at or after exp - and never where exp is not after nbf
        {
            JWT timed{"eyJhbGciOiJub25lIiwidHlwIjoiSldUIn0.eyJuYmYiOjEwMDAsImV4cCI6MjAwMH0.c2ln"_k, false}; // nbf 1000, exp 2000; unsigned (alg none) - its signature not checked
            auto validFor = timed.GetValidFor ();
            ASSERT_TRUE (validFor.has_value ());
            EXPECT_TRUE (validFor->GetOpenness () == Traversal::eClosedOpen);
            EXPECT_TRUE (validFor->Contains (*timed.GetNotBefore ()));
            EXPECT_FALSE (validFor->Contains (*timed.GetExpirationTime ()));
            JWT never{"eyJhbGciOiJub25lIiwidHlwIjoiSldUIn0.eyJuYmYiOjIwMDAsImV4cCI6MjAwMH0.c2ln"_k, false}; // nbf 2000, exp 2000
            EXPECT_TRUE (never.GetValidFor ()->empty ());
        }
    }
}

namespace {
    /*
     *  As<String> writes a media type as HTTP sends it (RFC 9110, 8.3.1): each parameter name=value, a value that is not a token
     *  quoted - so what it writes reads back the same
     */
    GTEST_TEST (Foundation_DataExchange_Other, InternetMediaType_AsString_)
    {
        EXPECT_EQ (InternetMediaType{"text/xml; charset=\"utf-8\""}.As<String> (), "text/xml; charset=utf-8");
        InternetMediaType needsQuotes{"multipart/form-data; boundary=\"a/b\""}; // '/' is no token character
        EXPECT_EQ (needsQuotes.As<String> (), "multipart/form-data; boundary=\"a/b\"");
        EXPECT_EQ (InternetMediaType{needsQuotes.As<String> ()}, needsQuotes);
    }

    GTEST_TEST (Foundation_DataExchange_Other, InternetMediaType_)
    {
        Debug::TraceContextBumper ctx{"{}::InternetMediaType_"};
        {
            InternetMediaType ct0{"text/plain"};
            EXPECT_EQ (ct0.GetType (), "text");
            EXPECT_EQ (ct0.GetSubType (), "plain");
            EXPECT_EQ (ct0.GetSuffix (), nullopt);

            InternetMediaType ct1{"text/plain;charset=ascii"};
            EXPECT_EQ (ct1.GetParameters (), (Containers::Mapping{Common::KeyValuePair<String, String>{"charset", "ascii"}}));
            EXPECT_EQ (ct1.GetSuffix (), nullopt);

            InternetMediaType ct2{"text/plain; charset = ascii"};
            EXPECT_EQ (ct1, ct2);

            InternetMediaType ct3{"text/plain; charset = \"ascii\""};
            EXPECT_EQ (ct1, ct3);

            InternetMediaType ct4{"text/plain; charset = \"ASCII\""}; // case insensitive compare key, but not value
            EXPECT_TRUE (ct1 != ct4);

            InternetMediaType ct5{"application/vnd.ms-excel"};
            EXPECT_EQ (ct5.GetType (), "application");
            EXPECT_EQ (ct5.GetSubType (), "vnd.ms-excel");
            EXPECT_EQ (ct5.GetSuffix (), nullopt);

            InternetMediaType ct6{"application/mathml+xml"};
            EXPECT_EQ (ct6.GetType (), "application");
            EXPECT_EQ (ct6.GetSubType (), "mathml");
            EXPECT_EQ (ct6.GetSuffix (), "xml");
            EXPECT_EQ (ct6.As<wstring> (), L"application/mathml+xml");
        }
        {
            // Example from https://tools.ietf.org/html/rfc2045#page-10 - comments ignored, and quotes on value
            InternetMediaType ct1{"text/plain; charset=us-ascii (Plain text)"};
            InternetMediaType ct2{"text/plain; charset=\"us-ascii\""};
            EXPECT_EQ (ct1, ct2);
            EXPECT_TRUE (InternetMediaTypeRegistry::sThe.IsA (InternetMediaTypes::Wildcards::kText, ct1));
        }
        {
            auto dumpCT = [] (const String& label, InternetMediaType i) {
                InternetMediaTypeRegistry r = InternetMediaTypeRegistry::sThe;
                DbgTrace ("SUFFIX({})={}"_f, label.As<wstring> (), Characters::ToString (r.GetPreferredAssociatedFileSuffix (i)));
                DbgTrace ("ASSOCFILESUFFIXES({})={}"_f, label.As<wstring> (), Characters::ToString (r.GetAssociatedFileSuffixes (i)));
                DbgTrace ("GetAssociatedPrettyName({})={}"_f, label, Characters::ToString (r.GetAssociatedPrettyName (i)));
            };
            auto checkCT = [] (InternetMediaType i, const Set<String>& possibleFileSuffixes) {
                [[maybe_unused]] InternetMediaTypeRegistry r = InternetMediaTypeRegistry::sThe;
                using namespace Characters;
                if (not possibleFileSuffixes.Contains (r.GetPreferredAssociatedFileSuffix (i).value_or (""))) {
                    Stroika::Frameworks::Test::WarnTestIssue (Format ("File suffix mismatch for {}: got {}, expected {}"_f, i,
                                                                      r.GetPreferredAssociatedFileSuffix (i), possibleFileSuffixes));
                }
                if (not possibleFileSuffixes.Any ([&] (String suffix) -> bool { return r.GetAssociatedContentType (suffix) == i; })) {
                    Stroika::Frameworks::Test::WarnTestIssue (
                        Format ("GetAssociatedContentType for fileSuffixes {} (expected {}, got {})"_f, possibleFileSuffixes, i,
                                possibleFileSuffixes
                                    .Map<Iterable<InternetMediaType>> ([&] (String suffix) { return r.GetAssociatedContentType (suffix); })
                                    .As<Set<InternetMediaType>> ()));
                }
            };
            dumpCT ("PLAINTEXT", InternetMediaTypes::kText_PLAIN);
            checkCT (InternetMediaTypes::kText_PLAIN, {".txt"});
            dumpCT ("HTML"sv, InternetMediaTypes::kHTML);
            checkCT (InternetMediaTypes::kHTML, {".html", ".htm"});
            dumpCT ("JSON", InternetMediaTypes::kJSON);
            checkCT (InternetMediaTypes::kJSON, {".json"});
            dumpCT ("PNG", InternetMediaTypes::kPNG);
            checkCT (InternetMediaTypes::kPNG, {".png"});
            {
                InternetMediaTypeRegistry registry = InternetMediaTypeRegistry::sThe;
                EXPECT_TRUE (registry.IsA (InternetMediaTypes::Wildcards::kImage, InternetMediaTypes::kPNG));
                EXPECT_TRUE (not registry.IsA (InternetMediaTypes::Wildcards::kImage, InternetMediaTypes::kJSON));
                EXPECT_TRUE (registry.IsA (InternetMediaTypes::kXML, InternetMediaTypes::kXML));
                EXPECT_TRUE (not registry.IsA (InternetMediaTypes::kXML, InternetMediaTypes::kText_PLAIN));
                EXPECT_TRUE (registry.IsA (InternetMediaTypes::Wildcards::kText, InternetMediaTypes::kText_PLAIN));
                EXPECT_TRUE (registry.IsA (InternetMediaTypes::Wildcards::kText, InternetMediaTypes::kXML));
                EXPECT_TRUE (registry.IsA (InternetMediaTypes::Wildcards::kText, InternetMediaTypes::kHTML));
                EXPECT_TRUE (registry.IsA (InternetMediaTypes::Wildcards::kText, InternetMediaTypes::kJSON));
                EXPECT_TRUE (not registry.IsA (InternetMediaTypes::Wildcards::kText, InternetMediaTypes::kPNG));
                EXPECT_TRUE (not registry.IsA (InternetMediaTypes::kXML, InternetMediaType{"text/foobar"sv}));
                EXPECT_TRUE (registry.IsA (InternetMediaTypes::kXML, InternetMediaType{"text/foobar+xml"sv}));
                EXPECT_TRUE (registry.IsA (InternetMediaTypes::kJSON, InternetMediaType{"application/openapi+json"sv}));
                EXPECT_TRUE (registry.IsA (InternetMediaTypes::Wildcards::kText, InternetMediaType{"application/openapi+json"sv}));
            }
        }
        {
            Debug::TraceContextBumper ctx1{"InternetMediaTypeRegistry::sThe.GetMediaTypes()"};
            // enumerate all content types
            for (auto ct : InternetMediaTypeRegistry::sThe.GetMediaTypes ()) {
                DbgTrace ("i={}"_f, ct);
            }
        }
        {
            Debug::TraceContextBumper ctx1{"InternetMediaTypeRegistry - updating"};
            InternetMediaTypeRegistry origRegistry    = InternetMediaTypeRegistry::sThe;
            InternetMediaTypeRegistry updatedRegistry = origRegistry;
            const auto                kHFType_        = InternetMediaType{"application/fake-heatlthframe-phr+xml"};
            EXPECT_TRUE (not InternetMediaTypeRegistry::sThe.GetMediaTypes ().Contains (kHFType_));
            updatedRegistry.AddOverride (kHFType_, InternetMediaTypeRegistry::OverrideRecord{nullopt, Containers::Set<String>{".HPHR"}, ".HPHR"});
            InternetMediaTypeRegistry::sThe = updatedRegistry;
            EXPECT_TRUE (InternetMediaTypeRegistry::sThe.IsA (InternetMediaTypes::kXML, kHFType_));
            EXPECT_TRUE (InternetMediaTypeRegistry::sThe.GetMediaTypes ().Contains (kHFType_));
            EXPECT_TRUE (not origRegistry.GetMediaTypes ().Contains (kHFType_));
            EXPECT_TRUE (updatedRegistry.GetMediaTypes ().Contains (kHFType_));
        }
        {
            // Noticed mistake in InternetMediaTypeRegistry::sThe.IsA () -- as=application/x-ccrddd should not match ISA relationship with application/c-ccr
            const InternetMediaType kCCR{"application/x-ccr"sv};
            const InternetMediaType kCCR_LegitAlt{"application/x-ccr+xml"sv};
            const InternetMediaType kCCR_Typo1{"application/x-ccx"sv};
            const InternetMediaType kCCR_Typo2{"application/x-ccrPLUSEXTRASTUFFATTHEEND"sv};
            const InternetMediaType kCCR_WRONG_CASE1{"APPLICATION/x-ccr"sv};
            const InternetMediaType kCCR_WRONG_CASE2{"APPLICATION/X-CCR"sv};
            EXPECT_EQ (kCCR, kCCR_WRONG_CASE1);
            EXPECT_EQ (kCCR, kCCR_WRONG_CASE2);
            EXPECT_TRUE (InternetMediaTypeRegistry::sThe.IsA (kCCR, kCCR));
            EXPECT_TRUE (InternetMediaTypeRegistry::sThe.IsA (kCCR, kCCR_LegitAlt));
            EXPECT_TRUE (not InternetMediaTypeRegistry::sThe.IsA (kCCR, kCCR_Typo1));
            EXPECT_TRUE (not InternetMediaTypeRegistry::sThe.IsA (kCCR, kCCR_Typo2));
        }
    }
}
#endif

int main (int argc, const char* argv[])
{
    Execution::Logger::Activator logMgrActivator; // for OptionsFile test
    Test::Setup (argc, argv);
#if qStroika_HasComponent_googletest
    return RUN_ALL_TESTS ();
#else
    cerr << "[  SKIPPED ] every test - Stroika regression tests require building with google test feature" << endl;
#endif
}
