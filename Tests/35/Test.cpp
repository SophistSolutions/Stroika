/*
* Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
*/
//  TEST    Foundation::DataExchange::ObjectVariantMapper
#include "Stroika/Foundation/StroikaPreComp.h"

#include <iostream>

#include "Stroika/Foundation/Common/Enumeration.h"
#include "Stroika/Foundation/Common/Locale.h"
#include "Stroika/Foundation/Containers/Bijection.h"
#include "Stroika/Foundation/Containers/Mapping.h"
#include "Stroika/Foundation/Containers/Sequence.h"
#include "Stroika/Foundation/Containers/SequencedMapping.h"
#include "Stroika/Foundation/Containers/Set.h"
#include "Stroika/Foundation/Containers/SortedMultiSet.h"
#include "Stroika/Foundation/DataExchange/BadFormatException.h"
#include "Stroika/Foundation/DataExchange/InternetMediaType.h"
#include "Stroika/Foundation/DataExchange/InternetMediaTypeRegistry.h"
#include "Stroika/Foundation/DataExchange/ObjectVariantMapper.h"
#include "Stroika/Foundation/DataExchange/Variant/JSON/Reader.h"
#include "Stroika/Foundation/DataExchange/Variant/JSON/Writer.h"
#include "Stroika/Foundation/Debug/Assertions.h"
#include "Stroika/Foundation/Debug/Visualizations.h"
#include "Stroika/Foundation/IO/FileSystem/FileInputStream.h"
#include "Stroika/Foundation/IO/FileSystem/FileOutputStream.h"
#include "Stroika/Foundation/IO/FileSystem/WellKnownLocations.h"
#include "Stroika/Foundation/IO/Network/CIDR.h"
#include "Stroika/Foundation/IO/Network/InternetAddress.h"
#include "Stroika/Foundation/IO/Network/URI.h"
#include "Stroika/Foundation/Math/Common.h"
#include "Stroika/Foundation/Math/LogHistogram.h"
#include "Stroika/Foundation/Streams/MemoryStream.h"
#include "Stroika/Foundation/Time/DateTime.h"
#include "Stroika/Foundation/Time/Duration.h"
#include "Stroika/Foundation/Time/OptionallyZonedDateTime.h"
#include "Stroika/Foundation/Time/ZoneNeutralDateTime.h"
#include "Stroika/Foundation/Traversal/Range.h"

#include "Stroika/Frameworks/Test/TestHarness.h"

using std::byte;

using namespace Stroika::Foundation;
using namespace Stroika::Foundation::Characters;
using namespace Stroika::Foundation::Containers;
using namespace Stroika::Foundation::DataExchange;

using namespace Stroika::Frameworks;

using Time::Date;
using Time::DateTime;
using Time::Duration;
using Time::TimeOfDay;

#if qStroika_HasComponent_googletest
namespace {
    namespace DoRegressionTests_BasicDataRoundtrips_1_ {
        template <typename T>
        void RoundTripTest_ (T v)
        {
            VariantValue mv = v;
            EXPECT_TRUE (mv.As<T> () == v);
        }
        template <typename T>
        void RoundTripMinMax_ ()
        {
            RoundTripTest_ (numeric_limits<T>::lowest ());
            RoundTripTest_ (numeric_limits<T>::max ());
        }
        void DoAll ()
        {
            Debug::TraceContextBumper ctx{"{}::DoRegressionTests_BasicDataRoundtrips_1_"};
            RoundTripMinMax_<int> ();
            RoundTripMinMax_<unsigned int> ();
            RoundTripMinMax_<long> ();
            RoundTripMinMax_<unsigned long> ();
            RoundTripMinMax_<long long> ();
            RoundTripMinMax_<unsigned long long> ();
            RoundTripMinMax_<int8_t> ();
            RoundTripMinMax_<uint8_t> ();
            RoundTripMinMax_<int16_t> ();
            RoundTripMinMax_<uint16_t> ();
            RoundTripMinMax_<int32_t> ();
            RoundTripMinMax_<uint32_t> ();
            RoundTripMinMax_<int64_t> ();
            RoundTripMinMax_<uint64_t> ();
            RoundTripMinMax_<float> ();
            RoundTripMinMax_<float> ();
            RoundTripMinMax_<double> ();
            RoundTripMinMax_<double> ();
            //enum class Fred { Barny };
            //RoundTripMinMax_<Fred> ();
            RoundTripTest_<int> (3);
        }
    }
}

namespace {
    void DoRegressionTests_SimpleMapToFromJSON_2_ ()
    {
        Debug::TraceContextBumper ctx{"{}::DoRegressionTests_SimpleMapToFromJSON_2_"};
        const bool                kWrite2FileAsWell_ = true; // just for debugging

        struct SharedContactsConfig_ {
            bool                      fEnabled{false};
            optional<DateTime>        fLastSynchronizedAt;
            Mapping<String, String>   fThisPHRsIDToSharedContactID;
            Bijection<String, String> fThisPHRsIDToSharedContactID2;

            SharedContactsConfig_ ()                                 = default;
            bool operator== (const SharedContactsConfig_& rhs) const = default;
        };

        ObjectVariantMapper mapper;

        mapper.AddCommonType<Bijection<String, String>> ();

        // register each of your mappable (even private) types
        mapper.AddClass<SharedContactsConfig_> ({
            {"Enabled", &SharedContactsConfig_::fEnabled},
            {"Last-Synchronized-At", &SharedContactsConfig_::fLastSynchronizedAt},
            {"This-HR-ContactID-To-SharedContactID-Map", &SharedContactsConfig_::fThisPHRsIDToSharedContactID},
            {"This-HR-ContactID-To-SharedContactID-Bijection", &SharedContactsConfig_::fThisPHRsIDToSharedContactID2},
        });

        bool                  newEnabled = true;
        SharedContactsConfig_ tmp;
        tmp.fEnabled = newEnabled;
        tmp.fThisPHRsIDToSharedContactID.Add ("A", "B");
        tmp.fThisPHRsIDToSharedContactID2.Add ("A", "B");
        tmp.fLastSynchronizedAt = DateTime{Time::Date{Time::Year{1998}, Time::April, Time::day{11}},
                                           Time::TimeOfDay::Parse ("3pm", locale::classic ()), Time::Timezone::kUTC};

        VariantValue v = mapper.FromObject (tmp);

        // at this point - we should have VariantValue object with "Enabled" field.
        // This can then be serialized using

        Streams::MemoryStream::Ptr<byte> tmpStream = Streams::MemoryStream::New<byte> ();
        Variant::JSON::Writer{}.Write (v, tmpStream);

        if (kWrite2FileAsWell_) {
            IO::FileSystem::FileOutputStream::Ptr tmpFileStream =
                IO::FileSystem::FileOutputStream::New (IO::FileSystem::WellKnownLocations::GetTemporary () / "t.txt");
            Variant::JSON::Writer{}.Write (v, tmpFileStream);
        }

        if (kWrite2FileAsWell_) {
            IO::FileSystem::FileInputStream::Ptr tmpFileStream =
                IO::FileSystem::FileInputStream::New (IO::FileSystem::WellKnownLocations::GetTemporary () / "t.txt");
            SharedContactsConfig_ tmp2 = mapper.ToObject<SharedContactsConfig_> (Variant::JSON::Reader{}.Read (tmpFileStream));
        }

        // THEN deserialized, and mapped back to C++ object form
        SharedContactsConfig_ tmp2 = mapper.ToObject<SharedContactsConfig_> (Variant::JSON::Reader{}.Read (tmpStream));
        EXPECT_EQ (tmp2, tmp);
    }
}

namespace {
    void DoRegressionTests_SimpleMapToFromJSON_3_ ()
    {
        Debug::TraceContextBumper ctx{"{}::DoRegressionTests_SimpleMapToFromJSON_3_"};
        const bool                kWrite2FileAsWell_ = true; // just for debugging

        struct SharedContactsConfig_ {
            int                fInt1{0};
            unsigned long long fInt2{0};
            long long          fInt3{0};
            int32_t            fInt4{0};

            SharedContactsConfig_ ()                                 = default;
            bool operator== (const SharedContactsConfig_& rhs) const = default;
        };

        ObjectVariantMapper mapper;

        // register each of your mappable (even private) types
        mapper.AddClass<SharedContactsConfig_> ({
            {"Int1", &SharedContactsConfig_::fInt1},
            {"Int2", &SharedContactsConfig_::fInt2},
            {"Int3", &SharedContactsConfig_::fInt3},
            {"Int4", &SharedContactsConfig_::fInt4},
        });

        SharedContactsConfig_ tmp;
        tmp.fInt1 = 2;
        tmp.fInt2 = numeric_limits<decltype (tmp.fInt2)>::max ();
        tmp.fInt3 = numeric_limits<decltype (tmp.fInt3)>::max ();
        tmp.fInt4 = numeric_limits<decltype (tmp.fInt4)>::min ();

        VariantValue v = mapper.FromObject (tmp);

        // at this point - we should have VariantValue object with "Enabled" field.
        // This can then be serialized using

        Streams::MemoryStream::Ptr<byte> tmpStream = Streams::MemoryStream::New<byte> ();
        Variant::JSON::Writer{}.Write (v, tmpStream);

        if (kWrite2FileAsWell_) {
            filesystem::path fileName = IO::FileSystem::WellKnownLocations::GetTemporary () / "t.txt"sv;
            Variant::JSON::Writer{}.Write (v, IO::FileSystem::FileOutputStream::New (fileName));
            [[maybe_unused]] SharedContactsConfig_ tmp2 =
                mapper.ToObject<SharedContactsConfig_> (Variant::JSON::Reader{}.Read (IO::FileSystem::FileInputStream::New (fileName)));
        }

        // THEN deserialized, and mapped back to C++ object form
        SharedContactsConfig_ tmp2 = mapper.ToObject<SharedContactsConfig_> (Variant::JSON::Reader{}.Read (tmpStream));
        EXPECT_EQ (tmp2, tmp);
    }
}

namespace {
    // A Range's openness: always written, and read back (data with none - from before Stroika v3.0d26 - has the type's)
    void DoRegressionTests_RangeOpenness_ ()
    {
        Debug::TraceContextBumper ctx{"{}::DoRegressionTests_RangeOpenness_"};
        using namespace Traversal;
        using VVMap_ = Mapping<String, VariantValue>;
        ObjectVariantMapper mapper;
        mapper.AddCommonType<Range<double>> ();
        mapper.AddCommonType<Range<int>> ();
        for (RangeOpenness o : {eFullyClosed, eClosedOpen, eOpenClosed, eFullyOpen}) {
            EXPECT_EQ (mapper.ToObject<Range<double>> (mapper.FromObject (Range<double>{1, 2, o})), (Range<double>{1, 2, o}));
            EXPECT_EQ (mapper.ToObject<Range<int>> (mapper.FromObject (Range<int>{1, 2, o})), (Range<int>{1, 2, o}));
        }
        EXPECT_EQ (mapper.FromObject (Range<double>{1, 2, eClosedOpen}).As<VVMap_> ().LookupValue ("Openness"sv), VariantValue{"[)"_k}); // always written
        EXPECT_EQ (mapper.FromObject (Range<double>{1, 2, eFullyClosed}).As<VVMap_> ().LookupValue ("Openness"sv), VariantValue{"[]"_k});
        // equal ends with no openness written: the one Range they can be, closed at both
        EXPECT_EQ (mapper.ToObject<Range<double>> (VariantValue{VVMap_{{"LowerBound"_k, 3.0}, {"UpperBound"_k, 3.0}}}),
                   (Range<double>{3, 3, eFullyClosed}));
        // an openness not in brackets, or an open end with equal ends, is bad data
        EXPECT_THROW (mapper.ToObject<Range<double>> (VariantValue{VVMap_{{"LowerBound"_k, 1.0}, {"UpperBound"_k, 2.0}, {"Openness"_k, "[["_k}}}),
                      DataExchange::BadFormatException);
        EXPECT_THROW (mapper.ToObject<Range<double>> (VariantValue{VVMap_{{"LowerBound"_k, 3.0}, {"UpperBound"_k, 3.0}, {"Openness"_k, "[)"_k}}}),
                      DataExchange::BadFormatException);
    }

    void DoRegressionTests_SimpleMapRangeTypes_4_ ()
    {
        Debug::TraceContextBumper ctx{"{}::DoRegressionTests_SimpleMapRangeTypes_4_"};
        using namespace Traversal;
        const bool kWrite2FileAsWell_ = true; // just for debugging

        struct SharedContactsConfig_ {
            Range<int>         fIntRange;
            DiscreteRange<int> fDiscIntRange2;
            SharedContactsConfig_ ()
                : fIntRange{-3, 99, eFullyClosed}
                , fDiscIntRange2{4, 19}
            {
            }
            bool operator== (const SharedContactsConfig_& rhs) const = default;
        };

        ObjectVariantMapper mapper;
        mapper.AddCommonType<Range<int>> ();
        mapper.AddCommonType<DiscreteRange<int>> ();

        mapper.AddClass<SharedContactsConfig_> ({
            {"fIntRange", &SharedContactsConfig_::fIntRange},
            {"fDiscIntRange2", &SharedContactsConfig_::fDiscIntRange2},
        });

        SharedContactsConfig_ tmp;
        tmp.fIntRange      = Range<int>{1, 10, eFullyClosed};
        tmp.fDiscIntRange2 = DiscreteRange<int>{38, 39};
        VariantValue v     = mapper.FromObject (tmp);

        // at this point - we should have VariantValue object with "Enabled" field.
        // This can then be serialized using

        Streams::MemoryStream::Ptr<byte> tmpStream = Streams::MemoryStream::New<byte> ();
        Variant::JSON::Writer{}.Write (v, tmpStream);

        if (kWrite2FileAsWell_) {
            filesystem::path fileName = IO::FileSystem::WellKnownLocations::GetTemporary () / "4.txt"sv;
            Variant::JSON::Writer{}.Write (v, IO::FileSystem::FileOutputStream::New (fileName));
            [[maybe_unused]] SharedContactsConfig_ tmp2 =
                mapper.ToObject<SharedContactsConfig_> (Variant::JSON::Reader{}.Read (IO::FileSystem::FileInputStream::New (fileName)));
        }

        // THEN deserialized, and mapped back to C++ object form
        SharedContactsConfig_ tmp2 = mapper.ToObject<SharedContactsConfig_> (Variant::JSON::Reader{}.Read (tmpStream));
        EXPECT_EQ (tmp2, tmp);
    }
}

namespace {
    namespace SimpleEnumTypes5_ {
        enum class Fred {
            a = -3,
            b,
            c,
            d,
            e,
            f,
            g,
            h,
        };
        constexpr Stroika::Foundation::Common::EnumBounds<Fred> EnumBoundsOf (Fred)
        {
            return {Fred::a, Fred::h};
        }
    }
    void DoRegressionTests_SimpleEnumTypes_5_ ()
    {
        Debug::TraceContextBumper ctx{"{}::DoRegressionTests_SimpleEnumTypes_5_"};
        using namespace Traversal;
        const bool kWrite2FileAsWell_ = true; // just for debugging

        using Fred                               = SimpleEnumTypes5_::Fred;
        const Common::EnumNames<Fred> Fred_NAMES = {
            {Fred::a, L"a"}, {Fred::b, L"b"}, {Fred::c, L"c"}, {Fred::d, L"d"},
            {Fred::e, L"e"}, {Fred::f, L"f"}, {Fred::g, L"g"}, {Fred::h, L"h"},
        };
        struct SharedContactsConfig_ {
            Fred fEnum1{Fred::a};
            SharedContactsConfig_ ()                                 = default;
            bool operator== (const SharedContactsConfig_& rhs) const = default;
        };

        {
            ObjectVariantMapper mapper;

            mapper.Add (ObjectVariantMapper::MakeCommonSerializer_NamedEnumerations<Fred> (Fred_NAMES));
            mapper.AddClass<SharedContactsConfig_> ({
                {"fEnum1", &SharedContactsConfig_::fEnum1},
            });

            SharedContactsConfig_ tmp;
            tmp.fEnum1     = Fred::b;
            VariantValue v = mapper.FromObject (tmp);

            // at this point - we should have VariantValue object with "Enabled" field.
            // This can then be serialized using

            Streams::MemoryStream::Ptr<byte> tmpStream = Streams::MemoryStream::New<byte> ();
            Variant::JSON::Writer{}.Write (v, tmpStream);

            if (kWrite2FileAsWell_) {
                filesystem::path fileName = IO::FileSystem::WellKnownLocations::GetTemporary () / "5.txt"sv;
                Variant::JSON::Writer{}.Write (v, IO::FileSystem::FileOutputStream::New (fileName));
                [[maybe_unused]] SharedContactsConfig_ tmp2 =
                    mapper.ToObject<SharedContactsConfig_> (Variant::JSON::Reader{}.Read (IO::FileSystem::FileInputStream::New (fileName)));
            }

            // THEN deserialized, and mapped back to C++ object form
            SharedContactsConfig_ tmp2 = mapper.ToObject<SharedContactsConfig_> (Variant::JSON::Reader{}.Read (tmpStream));
            EXPECT_EQ (tmp2, tmp);
        }

        {
            ObjectVariantMapper mapper;

            mapper.Add (mapper.MakeCommonSerializer_NamedEnumerations<Fred> (Bijection<Fred, String> (Fred_NAMES)));
            mapper.AddClass<SharedContactsConfig_> ({
                {"fEnum1", &SharedContactsConfig_::fEnum1},
            });

            SharedContactsConfig_ tmp;
            tmp.fEnum1     = Fred::b;
            VariantValue v = mapper.FromObject (tmp);

            // at this point - we should have VariantValue object with "Enabled" field.
            // This can then be serialized using

            Streams::MemoryStream::Ptr<byte> tmpStream = Streams::MemoryStream::New<byte> ();
            Variant::JSON::Writer{}.Write (v, tmpStream);

            if (kWrite2FileAsWell_) {
                filesystem::path fileName = IO::FileSystem::WellKnownLocations::GetTemporary () / "5.txt"sv;
                Variant::JSON::Writer{}.Write (v, IO::FileSystem::FileOutputStream::New (fileName));
                [[maybe_unused]] SharedContactsConfig_ tmp2 =
                    mapper.ToObject<SharedContactsConfig_> (Variant::JSON::Reader{}.Read (IO::FileSystem::FileInputStream::New (fileName)));
            }

            // THEN deserialized, and mapped back to C++ object form
            SharedContactsConfig_ tmp2 = mapper.ToObject<SharedContactsConfig_> (Variant::JSON::Reader{}.Read (tmpStream));
            EXPECT_EQ (tmp2, tmp);
        }
    }
}

namespace {
    void DoRegressionTests_DurationsDateTime_6_ ()
    {
        Debug::TraceContextBumper ctx{"{}::DoRegressionTests_DurationsDateTime_6_"};
        using namespace Traversal;
        const bool kWrite2FileAsWell_ = true; // just for debugging

        struct SharedContactsConfig_ {
            Duration            fDuration1{chrono::milliseconds (200)};
            optional<DateTime>  fDateTime1;
            optional<DateTime>  fDate1;
            optional<TimeOfDay> fTimeOfDay1;
            SharedContactsConfig_ ()                                 = default;
            bool operator== (const SharedContactsConfig_& rhs) const = default;
        };

        ObjectVariantMapper mapper;
        mapper.AddClass<SharedContactsConfig_> ({
            {"fDuration1", &SharedContactsConfig_::fDuration1},
            {"fDateTime1", &SharedContactsConfig_::fDateTime1},
            {"fDate1", &SharedContactsConfig_::fDate1},
            {"fTimeOfDay1", &SharedContactsConfig_::fTimeOfDay1},
        });

#if qCompilerAndStdLib_arm_isConstantEvaluatedInCtor_UnusedValueWarning_Buggy
        DISABLE_COMPILER_GCC_WARNING_START ("GCC diagnostic ignored \"-Wunused-value\"");
#endif
        SharedContactsConfig_ tmp;
#if qCompilerAndStdLib_arm_isConstantEvaluatedInCtor_UnusedValueWarning_Buggy
        DISABLE_COMPILER_GCC_WARNING_END ("GCC diagnostic ignored \"-Wunused-value\"");
#endif
        tmp.fDate1     = DateTime{Date{Time::Year{2001}, Time::February, Time::day{12}}, nullopt,
                                  Time::Timezone::kLocalTime}; // a date alone's ISO 8601 text names no time zone: read back in local time
        tmp.fDateTime1 = DateTime{Date{Time::Year{2001}, Time::February, Time::day{12}}, Time::TimeOfDay::Parse ("3pm", locale::classic ()),
                                  Time::Timezone::kUTC};
        tmp.fTimeOfDay1 = tmp.fDateTime1->GetTimeOfDay ();
        Assert (tmp.fTimeOfDay1.has_value ());
        tmp.fTimeOfDay1 = TimeOfDay{tmp.fTimeOfDay1->GetAsSecondsCount () + 60};
        VariantValue v  = mapper.FromObject (tmp);
        {
            // a fraction of a second too, in a DateTime and a TimeOfDay: through JSON and back, exactly
            SharedContactsConfig_ withFraction = tmp;
            withFraction.fDateTime1            = tmp.fDateTime1->Add (Duration{0.123456789});
            withFraction.fTimeOfDay1           = TimeOfDay{chrono::seconds{tmp.fTimeOfDay1->GetAsSecondsCount ()} + 250ms};
            Streams::MemoryStream::Ptr<byte> s = Streams::MemoryStream::New<byte> ();
            Variant::JSON::Writer{}.Write (mapper.FromObject (withFraction), s);
            EXPECT_EQ (mapper.ToObject<SharedContactsConfig_> (Variant::JSON::Reader{}.Read (s)), withFraction);
        }

        // at this point - we should have VariantValue object with "Enabled" field.
        // This can then be serialized using

        Streams::MemoryStream::Ptr<byte> tmpStream = Streams::MemoryStream::New<byte> ();
        Variant::JSON::Writer{}.Write (v, tmpStream);

        if (kWrite2FileAsWell_) {
            filesystem::path fileName = IO::FileSystem::WellKnownLocations::GetTemporary () / "6.txt"sv;
            Variant::JSON::Writer{}.Write (v, IO::FileSystem::FileOutputStream::New (fileName));
            [[maybe_unused]] SharedContactsConfig_ tmp2 =
                mapper.ToObject<SharedContactsConfig_> (Variant::JSON::Reader{}.Read (IO::FileSystem::FileInputStream::New (fileName)));
        }

        // THEN deserialized, and mapped back to C++ object form
        SharedContactsConfig_ tmp2 = mapper.ToObject<SharedContactsConfig_> (Variant::JSON::Reader{}.Read (tmpStream));
        EXPECT_EQ (tmp2, tmp);
    }
}

namespace {
    void DoRegressionTests_VariantValue_7_ ()
    {
        Debug::TraceContextBumper ctx{"{}::DoRegressionTests_VariantValue_7_"};
        using namespace Traversal;
        const bool kWrite2FileAsWell_ = true; // just for debugging

        struct SharedContactsConfig_ {
            VariantValue fVV1;
            SharedContactsConfig_ ()                                 = default;
            bool operator== (const SharedContactsConfig_& rhs) const = default;
        };

        ObjectVariantMapper mapper;
        mapper.AddClass<SharedContactsConfig_> ({
            {"fVV1", &SharedContactsConfig_::fVV1},
        });

        SharedContactsConfig_ tmp;
        tmp.fVV1       = Date{Time::Year{2001}, Time::February, Time::day{12}};
        VariantValue v = mapper.FromObject (tmp);

        // at this point - we should have VariantValue object with "Enabled" field.
        // This can then be serialized using

        Streams::MemoryStream::Ptr<byte> tmpStream = Streams::MemoryStream::New<byte> ();
        Variant::JSON::Writer{}.Write (v, tmpStream);

        if (kWrite2FileAsWell_) {
            filesystem::path fileName = IO::FileSystem::WellKnownLocations::GetTemporary () / "7.txt"sv;
            Variant::JSON::Writer{}.Write (v, IO::FileSystem::FileOutputStream::New (fileName));
            [[maybe_unused]] SharedContactsConfig_ tmp2 =
                mapper.ToObject<SharedContactsConfig_> (Variant::JSON::Reader{}.Read (IO::FileSystem::FileInputStream::New (fileName)));
        }

        // THEN deserialized, and mapped back to C++ object form
        SharedContactsConfig_ tmp2 = mapper.ToObject<SharedContactsConfig_> (Variant::JSON::Reader{}.Read (tmpStream));
        EXPECT_EQ (tmp2, tmp);
    }
}

namespace {
    void DoRegressionTests_MakeCommonSerializer_8_ ()
    {
        Debug::TraceContextBumper ctx{"{}::DoRegressionTests_MakeCommonSerializer_8_"};
        using namespace Traversal;
        const bool kWrite2FileAsWell_ = true; // just for debugging

        struct SharedContactsConfig_ {
            int                fInt1;
            optional<int>      fInt2;
            Mapping<int, int>  fMapping1;
            Sequence<int>      fSequence1;
            int                fBasicArray1[5];
            Set<int>           fSet1_;
            vector<int>        fVector1_;
            pair<int, String>  fPair1_;
            tuple<int, String> fTuple2_;

            SharedContactsConfig_ ()
                : fInt1 (3)
            {
                memset (&fBasicArray1, 0, sizeof (fBasicArray1));
            }

            bool operator== (const SharedContactsConfig_& rhs) const
            {
                if (memcmp (fBasicArray1, rhs.fBasicArray1, sizeof (fBasicArray1)) != 0) {
                    return false;
                }
                return fInt1 == rhs.fInt1 and fInt2 == rhs.fInt2 and fMapping1 == rhs.fMapping1 and fSequence1 == rhs.fSequence1 and
                       fSet1_ == rhs.fSet1_ and fVector1_ == rhs.fVector1_ and fPair1_ == rhs.fPair1_ and fTuple2_ == rhs.fTuple2_;
            }
        };

        ObjectVariantMapper mapper;

        mapper.AddCommonType<optional<int>> ();
        mapper.Add (ObjectVariantMapper::MakeCommonSerializer<Mapping<int, int>> ());
        mapper.Add (ObjectVariantMapper::MakeCommonSerializer<Sequence<int>> ());
        mapper.Add (ObjectVariantMapper::MakeCommonSerializer<vector<int>> ());
        mapper.Add (ObjectVariantMapper::MakeCommonSerializer<Set<int>> ());
        mapper.Add (ObjectVariantMapper::MakeCommonSerializer<int[5]> ());
        mapper.Add (ObjectVariantMapper::MakeCommonSerializer<pair<int, String>> ());
        mapper.Add (ObjectVariantMapper::MakeCommonSerializer<tuple<int, String>> ());

        mapper.AddClass<SharedContactsConfig_> ({
            {"fInt1", &SharedContactsConfig_::fInt1},
            {"fInt2", &SharedContactsConfig_::fInt2},
            {"fMapping1", &SharedContactsConfig_::fMapping1},
            {"fSequence1", &SharedContactsConfig_::fSequence1},
            {"fBasicArray1", &SharedContactsConfig_::fBasicArray1},
            {"fSet1_", &SharedContactsConfig_::fSet1_},
            {"fVector1_", &SharedContactsConfig_::fVector1_},
            {"fPair1_", &SharedContactsConfig_::fPair1_},
            {"fTuple2", &SharedContactsConfig_::fTuple2_},
        });

        SharedContactsConfig_ tmp;
        tmp.fInt1 = 4;
        tmp.fInt2 = 6;
        tmp.fSequence1.Append (19);
        tmp.fMapping1.Add (3, 5);
        tmp.fBasicArray1[3] = 5;
        tmp.fSet1_.Add (193);
        tmp.fVector1_.push_back (3);
        tmp.fVector1_.push_back (-91);
        tmp.fPair1_    = pair<int, String>{3, "test"};
        tmp.fTuple2_   = tuple<int, String>{4, "test4"};
        VariantValue v = mapper.FromObject (tmp);

        Streams::MemoryStream::Ptr<byte> tmpStream = Streams::MemoryStream::New<byte> ();
        Variant::JSON::Writer{}.Write (v, tmpStream);

        if (kWrite2FileAsWell_) {
            filesystem::path fileName = IO::FileSystem::WellKnownLocations::GetTemporary () / "8.txt"sv;
            Variant::JSON::Writer{}.Write (v, IO::FileSystem::FileOutputStream::New (fileName));
            [[maybe_unused]] SharedContactsConfig_ tmp2 =
                mapper.ToObject<SharedContactsConfig_> (Variant::JSON::Reader{}.Read (IO::FileSystem::FileInputStream::New (fileName)));
        }

        // THEN deserialized, and mapped back to C++ object form
        SharedContactsConfig_ tmp2 = mapper.ToObject<SharedContactsConfig_> (Variant::JSON::Reader{}.Read (tmpStream));
        EXPECT_EQ (tmp2, tmp);
    }
}

namespace {
    void DoRegressionTests_Subclass_9_ ()
    {
        Debug::TraceContextBumper ctx{"{}::DoRegressionTests_Subclass_9_"};
        using namespace Traversal;

        struct BaseObj_ {
            int  fVV1{};
            bool operator== (const BaseObj_& rhs) const = default;
        };

        struct Derived_ : BaseObj_ {
            int  fVV2{};
            bool operator== (const Derived_& rhs) const = default;
        };

        ObjectVariantMapper mapper;
        mapper.AddClass<BaseObj_> ({
            {"fVV1", &BaseObj_::fVV1},
        });
        mapper.AddSubClass<Derived_, BaseObj_> ({
            {"fVV2", &Derived_::fVV2},
        });

        Derived_ tmp;
        tmp.fVV1       = 55;
        tmp.fVV2       = 345;
        VariantValue v = mapper.FromObject (tmp);

        Streams::MemoryStream::Ptr<byte> tmpStream = Streams::MemoryStream::New<byte> ();
        Variant::JSON::Writer{}.Write (v, tmpStream);

        // THEN deserialized, and mapped back to C++ object form
        Derived_ tmp2 = mapper.ToObject<Derived_> (Variant::JSON::Reader{}.Read (tmpStream));
        EXPECT_EQ (tmp2, tmp);
    }
}

namespace {
    void DoRegressionTests_FileTypeConverterOverride_10_ ()
    {
        Debug::TraceContextBumper ctx{"{}::DoRegressionTests_FileTypeConverterOverride_10_"};
        using namespace Traversal;
        const bool kWrite2FileAsWell_ = true; // just for debugging

        struct SharedContactsConfig_ {
            int               fInt1;
            optional<int>     fInt2;
            Mapping<int, int> fMapping1;
            Sequence<int>     fSequence1;
            int               fBasicArray1[5];
            Set<int>          fSet1_;
            vector<int>       fVector1_;
            IO::Network::URI  fURL1_;
            IO::Network::URI  fURL2_;

            SharedContactsConfig_ ()
                : fInt1 (3)
            {
                memset (&fBasicArray1, 0, sizeof (fBasicArray1));
            }

            bool operator== (const SharedContactsConfig_& rhs) const
            {
                if (memcmp (fBasicArray1, rhs.fBasicArray1, sizeof (fBasicArray1)) != 0) {
                    return false;
                }
                return fInt1 == rhs.fInt1 and fInt2 == rhs.fInt2 and fMapping1 == rhs.fMapping1 and fSequence1 == rhs.fSequence1 and
                       fSet1_ == rhs.fSet1_ and fVector1_ == rhs.fVector1_ and fURL1_ == rhs.fURL1_ and fURL2_ == rhs.fURL2_;
            }
        };

        ObjectVariantMapper mapper;

        mapper.AddCommonType<optional<int>> ();
        mapper.AddCommonType<Mapping<int, int>> ();
        mapper.AddCommonType<Sequence<int>> ();
        mapper.AddCommonType<vector<int>> ();

        mapper.AddClass<SharedContactsConfig_> ({
            {"fInt1", &SharedContactsConfig_::fInt1},
            {"fInt2", &SharedContactsConfig_::fInt2},
            {"fMapping1", &SharedContactsConfig_::fMapping1},
            {"fSequence1", &SharedContactsConfig_::fSequence1},
            {"fBasicArray1", &SharedContactsConfig_::fBasicArray1, ObjectVariantMapper::MakeCommonSerializer<int[5]> ()},
            {"fSet1_", &SharedContactsConfig_::fSet1_, ObjectVariantMapper::MakeCommonSerializer<Set<int>> ()},
            {"fVector1_", &SharedContactsConfig_::fVector1_},
            {"fURL1_", &SharedContactsConfig_::fURL1_, ObjectVariantMapper::MakeCommonSerializer<IO::Network::URI> ()},
            {"fURL2_", &SharedContactsConfig_::fURL2_, ObjectVariantMapper::MakeCommonSerializer<IO::Network::URI> ()},
        });

        SharedContactsConfig_ tmp;
        tmp.fInt1 = 4;
        tmp.fInt2 = 6;
        tmp.fSequence1.Append (19);
        tmp.fMapping1.Add (3, 5);
        tmp.fBasicArray1[3] = 5;
        tmp.fSet1_.Add (193);
        tmp.fVector1_.push_back (3);
        tmp.fVector1_.push_back (-91);
        tmp.fURL1_ = IO::Network::URI{"http://localhost:3344/fred"};
        tmp.fURL2_ = IO::Network::URI{"http://localhost:1234"};

        VariantValue v = mapper.FromObject (tmp);

        Streams::MemoryStream::Ptr<byte> tmpStream = Streams::MemoryStream::New<byte> ();
        Variant::JSON::Writer{}.Write (v, tmpStream);

        if (kWrite2FileAsWell_) {
            filesystem::path fileName = IO::FileSystem::WellKnownLocations::GetTemporary () / "10.txt"sv;
            Variant::JSON::Writer{}.Write (v, IO::FileSystem::FileOutputStream::New (fileName));
            [[maybe_unused]] SharedContactsConfig_ tmp2 =
                mapper.ToObject<SharedContactsConfig_> (Variant::JSON::Reader{}.Read (IO::FileSystem::FileInputStream::New (fileName)));
        }

        // THEN deserialized, and mapped back to C++ object form
        SharedContactsConfig_ tmp2 = mapper.ToObject<SharedContactsConfig_> (Variant::JSON::Reader{}.Read (tmpStream));
        EXPECT_EQ (tmp2, tmp);
    }
}

namespace {

    void DoRegressionTests_CustomMapper_11_ ()
    {
        Debug::TraceContextBumper ctx{"{}::DoRegressionTests_CustomMapper_11_"};
        {
            struct RGBColor {
                uint8_t red;
                uint8_t green;
                uint8_t blue;
                bool    operator== (const RGBColor& rhs) const = default;
            };

            ObjectVariantMapper mapper;
            using namespace Characters::Literals;
            mapper.Add<RGBColor> (
                [] ([[maybe_unused]] const ObjectVariantMapper& mapper, const RGBColor* obj) -> VariantValue {
                    return L"#" + "{:2x}{:2x}{:2x}"_f(obj->red, obj->green, obj->blue);
                },
                [] ([[maybe_unused]] const ObjectVariantMapper& mapper, const VariantValue& d, RGBColor* intoObj) -> void {
                    wstring tmpInBuf = d.As<String> ().As<wstring> ();
                    if (tmpInBuf.length () != 7) {
                        Execution::Throw (DataExchange::BadFormatException{L"RGBColor sb length 7"});
                    }
                    if (tmpInBuf[0] != '#') {
                        Execution::Throw (DataExchange::BadFormatException{"RGBColor must start with #"});
                    }
                    auto readColorComponent = [] (const wchar_t* start, const wchar_t* end) -> uint8_t {
                        wchar_t buf[1024];
                        Require (end - start < static_cast<ptrdiff_t> (std::size (buf)));
                        memcpy (buf, start, (end - start) * sizeof (wchar_t));
                        buf[(end - start)] = '\0';
                        wchar_t* e         = nullptr;
                        auto     result    = std::wcstoul (buf, &e, 16);
                        if (e != buf + 2) {
                            Execution::Throw (DataExchange::BadFormatException (L"expected 6 hex bytes"));
                        }
                        Assert (result <= 255);
                        return static_cast<uint8_t> (result);
                    };
                    intoObj->red   = readColorComponent (tmpInBuf.c_str () + 1, tmpInBuf.c_str () + 3);
                    intoObj->green = readColorComponent (tmpInBuf.c_str () + 3, tmpInBuf.c_str () + 5);
                    intoObj->blue  = readColorComponent (tmpInBuf.c_str () + 5, tmpInBuf.c_str () + 7);
                });

            RGBColor     tmp = RGBColor{255, 255, 255};
            VariantValue v   = mapper.FromObject (tmp);

            Streams::MemoryStream::Ptr<byte> tmpStream = Streams::MemoryStream::New<byte> ();
            Variant::JSON::Writer{}.Write (v, tmpStream);

            // THEN deserialized, and mapped back to C++ object form
            RGBColor tmp2 = mapper.ToObject<RGBColor> (Variant::JSON::Reader{}.Read (tmpStream));
            EXPECT_EQ (tmp2, tmp);
        }
    }
}

namespace {
    namespace EnumAsInt12_ {
        enum class Fred {
            a = -3,
            b,
            c,
            d,
            e,
            f,
            g,
            h,
        };
        constexpr Stroika::Foundation::Common::EnumBounds<Fred> EnumBoundsOf (Fred)
        {
            return {Fred::a, Fred::h};
        }
    }
    void DoRegressionTests_MakeCommonSerializer_EnumAsInt_12_ ()
    {
        Debug::TraceContextBumper ctx{"{}::DoRegressionTests_MakeCommonSerializer_EnumAsInt_12_"};
        using namespace Traversal;
        const bool kWrite2FileAsWell_ = true; // just for debugging

        using Fred = EnumAsInt12_::Fred;

        struct SharedContactsConfig_ {
            Fred fEnum1{Fred::a};
            SharedContactsConfig_ ()                                 = default;
            bool operator== (const SharedContactsConfig_& rhs) const = default;
        };

        {
            ObjectVariantMapper mapper;

            mapper.Add (ObjectVariantMapper::MakeCommonSerializer_EnumAsInt<Fred> ());
            mapper.AddClass<SharedContactsConfig_> ({
                {"fEnum1", &SharedContactsConfig_::fEnum1},
            });

            SharedContactsConfig_ tmp;
            tmp.fEnum1     = Fred::b;
            VariantValue v = mapper.FromObject (tmp);

            // at this point - we should have VariantValue object with "Enabled" field.
            // This can then be serialized using

            Streams::MemoryStream::Ptr<byte> tmpStream = Streams::MemoryStream::New<byte> ();
            Variant::JSON::Writer{}.Write (v, tmpStream);

            if (kWrite2FileAsWell_) {
                filesystem::path fileName = IO::FileSystem::WellKnownLocations::GetTemporary () / "12.txt"sv;
                Variant::JSON::Writer{}.Write (v, IO::FileSystem::FileOutputStream::New (fileName));
                [[maybe_unused]] SharedContactsConfig_ tmp2 =
                    mapper.ToObject<SharedContactsConfig_> (Variant::JSON::Reader{}.Read (IO::FileSystem::FileInputStream::New (fileName)));
            }

            // THEN deserialized, and mapped back to C++ object form
            SharedContactsConfig_ tmp2 = mapper.ToObject<SharedContactsConfig_> (Variant::JSON::Reader{}.Read (tmpStream));
            EXPECT_EQ (tmp2, tmp);
        }
    }
}

namespace {
    namespace Test13_ObjVarMapperAndGUID_ {
        void DoIt ()
        {
            ObjectVariantMapper m;
            Common::GUID        g = Common::GUID::GenerateNew ();
            EXPECT_EQ (m.ToObject<Common::GUID> (m.FromObject (g)), g);
        }
    }
}

namespace {
    // https://github.com/SophistSolutions/Stroika/issues/1041 (STK-909)
    namespace Test14_ObjVarMapperAsStringVsToString_STK_909_ {
        void DoIt ()
        {
            ObjectVariantMapper mapper;
            struct T {
                IO::Network::InternetAddress    ia;
                optional<IO::Network::CIDR>     cidr;
                DataExchange::InternetMediaType mediaType;
                bool                            operator== (const T& rhs) const = default;
            };
            mapper.AddCommonType<IO::Network::CIDR> ();
            mapper.AddCommonType<optional<IO::Network::CIDR>> ();
            mapper.AddClass<T> ({
                {"ia", &T::ia},
                {"cidr", &T::cidr},
                {"mediaType", &T::mediaType},
            });
            T g1{IO::Network::V4::kLocalhost, IO::Network::CIDR{IO::Network::V6::kAddrAny, 64}, DataExchange::InternetMediaTypes::kJPEG};
            EXPECT_EQ (mapper.ToObject<T> (mapper.FromObject (g1)), g1);
            T g2{IO::Network::V4::kLocalhost, IO::Network::CIDR{IO::Network::V4::kLocalhost, 16}, DataExchange::InternetMediaTypes::kGIF};
            EXPECT_EQ (mapper.ToObject<T> (mapper.FromObject (g2)), g2);
            T g3{IO::Network::V4::kLocalhost, IO::Network::CIDR{IO::Network::InternetAddress{"192.22.4.4"}, 9}, DataExchange::InternetMediaTypes::kGIF};
            EXPECT_EQ (mapper.ToObject<T> (mapper.FromObject (g3)), g3);
        }
    }
}

namespace {
    namespace Test15_JIRA_951_ObjectMapper_SortedMultiset_ {
        void DoIt ()
        {
            using Common::CountedValue;
            using Containers::MultiSet;
            {
                // Allow CountedValue to be default constructed (when its T type is default constructible)
                [[maybe_unused]] CountedValue<int> x1;
            }
            {
                // Allow Adder<> to work with Containers::MultiSet
                using T = int;
                MultiSet<T> x2;
                Containers::Adapters::Adder<MultiSet<T>>::Add (&x2, CountedValue<T>{3, 4});
            }
            {
                ObjectVariantMapper mapper;
                MultiSet<int>       s1;
                mapper.AddCommonType<CountedValue<int>> ();
                mapper.Add (ObjectVariantMapper::MakeCommonSerializer_WithAdder<MultiSet<int>> ());
                s1.Add (2);
                s1.Add (2);
                s1.Add (3);
                VariantValue  sAsVariant         = mapper.FromObject (s1);
                MultiSet<int> mappedBackToObject = mapper.ToObject<MultiSet<int>> (sAsVariant);
                EXPECT_EQ (s1, mappedBackToObject);
            }
            {
                ObjectVariantMapper mapper;
                MultiSet<int>       s1;
                mapper.AddCommonType<CountedValue<int>> ();
                mapper.AddCommonType<MultiSet<int>> ();
                s1.Add (2);
                s1.Add (2);
                s1.Add (3);
                VariantValue  sAsVariant         = mapper.FromObject (s1);
                MultiSet<int> mappedBackToObject = mapper.ToObject<MultiSet<int>> (sAsVariant);
                EXPECT_EQ (s1, mappedBackToObject);
            }
            {
                ObjectVariantMapper mapper;
                SortedMultiSet<int> s1;
                mapper.AddCommonType<CountedValue<int>> ();
                mapper.AddCommonType<SortedMultiSet<int>> ();
                s1.Add (2);
                s1.Add (2);
                s1.Add (3);
                VariantValue        sAsVariant         = mapper.FromObject (s1);
                SortedMultiSet<int> mappedBackToObject = mapper.ToObject<SortedMultiSet<int>> (sAsVariant);
                EXPECT_EQ (s1, mappedBackToObject);
            }
        }
    }
}

namespace {
    GTEST_TEST (Foundation_DataExchange_ObjectVariantMapper, DurationPrecision)
    {
        Debug::TraceContextBumper ctx{"DurationPrecision"};
        using DataExchange::VariantValue;
        {
            ObjectVariantMapper m;
            m.AddCommonType<Duration> ();
            VariantValue vv = m.FromObject (Duration{numbers::pi});
            EXPECT_EQ (vv, "PT3.14159S"); // Duration::AsStringOptions{} - which ObjectVariantMapper uses - writes 6 significant digits
            EXPECT_EQ (Variant::JSON::Writer{}.WriteAsString (vv), "\"PT3.14159S\""); // ''
            m.AddCommonType<Duration> (Number::Precision::MaxSignificantDigits (2));  // replaces converter
            vv = m.FromObject (Duration{numbers::pi});
            EXPECT_EQ (Variant::JSON::Writer{}.WriteAsString (vv), "\"PT3.1S\"");
        }
        {
            // the calling thread's Duration::AsStringOptions, for every Duration a mapper writes there
            ObjectVariantMapper m;
            m.AddCommonType<Duration> ();
            {
                Duration::AsStringOptions::ScopedThreadDefault exact{{.fSecondsPrecision = Number::Precision::ShortestRoundTrip ()}};
                VariantValue                                   vv = m.FromObject (Duration{numbers::pi});
                EXPECT_EQ (vv, "PT3.141592653589793S");
                EXPECT_EQ (Duration{vv.As<String> ()}, Duration{numbers::pi}); // reads back exactly
                {
                    Duration::AsStringOptions::ScopedThreadDefault two{{.fSecondsPrecision = Number::Precision::MaxSignificantDigits (2)}};
                    EXPECT_EQ (m.FromObject (Duration{numbers::pi}), "PT3.1S"); // scopes nest
                }
                EXPECT_EQ (m.FromObject (Duration{numbers::pi}), "PT3.141592653589793S");
            }
            EXPECT_EQ (m.FromObject (Duration{numbers::pi}), "PT3.14159S");
        }
    }
}

namespace {
    namespace NestedOptionalMember_ {
        // A nested struct with default member initializers, held as optional<> inside its enclosing class - like
        // Samples/HTMLUI's Model::About::APIServerInfo::APIEndpoint. Those initializers are not usable until Outer_ is
        // complete (CWG 2335). With clang and libstdc++, the Sequence member ahead of fNested is enough to get
        // is_constructible<Nested_> answered - false - before then, which once made DefaultConstructForRead reject Nested_
        struct Outer_ {
            Sequence<int> fInts;
            struct Nested_ {
                unsigned int    fCount{};
                optional<float> fAverage;
                bool            operator== (const Nested_&) const = default;
            };
            optional<Nested_> fNested;
            bool              operator== (const Outer_&) const = default;
        };
    }
    GTEST_TEST (Foundation_DataExchange_ObjectVariantMapper, NestedOptionalMember)
    {
        Debug::TraceContextBumper ctx{"NestedOptionalMember"};
        using NestedOptionalMember_::Outer_;
        ObjectVariantMapper mapper;
        mapper.AddCommonType<optional<float>> ();
        mapper.AddClass<Outer_::Nested_> ({
            {"Count", &Outer_::Nested_::fCount},
            {"Average", &Outer_::Nested_::fAverage},
        });
        mapper.AddCommonType<optional<Outer_::Nested_>> ();
        mapper.AddClass<Outer_> ({
            {"Nested", &Outer_::fNested},
        });
        Outer_ o{.fNested = Outer_::Nested_{.fCount = 3, .fAverage = 1.5f}};
        EXPECT_EQ (mapper.ToObject<Outer_> (mapper.FromObject (o)), o);
    }

    /*
     *  A BLOB, mapped: base64 on one line (RFC 4648, section 3.1) - before Stroika v3.0d25 it had a CRLF every 76 characters
     */
    GTEST_TEST (Foundation_DataExchange_ObjectVariantMapper, BLOBAsBase64OnOneLine_)
    {
        Debug::TraceContextBumper ctx{"BLOBAsBase64OnOneLine_"};
        ObjectVariantMapper       mapper;
        mapper.AddCommonType<Memory::BLOB> ();
        vector<byte> bytes;
        for (int i = 0; i < 100; ++i) {
            bytes.push_back (static_cast<byte> (i));
        }
        const Memory::BLOB blob{bytes};
        const String       text = mapper.FromObject (blob).As<String> ();
        EXPECT_FALSE (text.Contains ("\r"sv) or text.Contains ("\n"sv)) << text.AsNarrowSDKString ();
        EXPECT_EQ (mapper.ToObject<Memory::BLOB> (mapper.FromObject (blob)), blob);
    }

    /*
     *  A Range's bounds, mapped under the names RangeSerializerOptions gives - either or both; one not given keeps its default
     */
    GTEST_TEST (Foundation_DataExchange_ObjectVariantMapper, RangeBoundNames_)
    {
        Debug::TraceContextBumper ctx{"RangeBoundNames_"};
        using Traversal::Range;
        const Range<int> r{1, 10, Traversal::eFullyClosed};
        auto             boundNames = [&] (const ObjectVariantMapper::RangeSerializerOptions& options) {
            ObjectVariantMapper mapper;
            mapper.AddCommonType<Range<int>> (options);
            VariantValue v = mapper.FromObject (r);
            EXPECT_EQ (mapper.ToObject<Range<int>> (v), r);
            return Set<String>{v.As<Mapping<String, VariantValue>> ().Keys ()};
        };
        EXPECT_EQ (boundNames ({}), (Set<String>{"LowerBound"sv, "UpperBound"sv, "Openness"sv}));
        EXPECT_EQ (boundNames ({"lowerBound"sv, "upperBound"sv}), (Set<String>{"lowerBound"sv, "upperBound"sv, "Openness"sv}));
        EXPECT_EQ (boundNames ({.fUpperBoundFieldName = "High"sv}), (Set<String>{"LowerBound"sv, "High"sv, "Openness"sv}));
        EXPECT_EQ (boundNames ({.fOpennessFieldName = "Ends"sv}), (Set<String>{"LowerBound"sv, "UpperBound"sv, "Ends"sv}));
        // the openness fDefaultOpenness names is left out - and read back
        EXPECT_EQ (boundNames ({.fDefaultOpenness = Traversal::eFullyClosed}), (Set<String>{"LowerBound"sv, "UpperBound"sv}));
    }

    /*
     *  An OptionallyZonedDateTime, mapped by default: ISO 8601 text, with its offset where its time zone is known, else none - and a
     *  ZoneNeutralDateTime, with none
     */
    GTEST_TEST (Foundation_DataExchange_ObjectVariantMapper, OptionallyZonedDateTime_)
    {
        Debug::TraceContextBumper ctx{"OptionallyZonedDateTime_"};
        using Time::OptionallyZonedDateTime;
        using Time::ZoneNeutralDateTime;
        ObjectVariantMapper           mapper;
        const Time::Date              day{Time::Year{2026}, Time::December, Time::day{24}};
        const ZoneNeutralDateTime     nine{day, Time::TimeOfDay{9, 0, 0}};
        const OptionallyZonedDateTime zoned{DateTime{nine, Time::Timezone{-5 * 60}}};
        const OptionallyZonedDateTime notZoned{nine};
        EXPECT_EQ (mapper.FromObject (zoned), VariantValue{"2026-12-24T09:00:00-05:00"sv});
        EXPECT_EQ (mapper.FromObject (notZoned), VariantValue{"2026-12-24T09:00:00"sv});
        EXPECT_EQ (mapper.FromObject (nine), VariantValue{"2026-12-24T09:00:00"sv});
        EXPECT_EQ (mapper.ToObject<OptionallyZonedDateTime> (mapper.FromObject (zoned)), zoned);
        EXPECT_EQ (mapper.ToObject<OptionallyZonedDateTime> (mapper.FromObject (notZoned)), notZoned);
        EXPECT_EQ (mapper.ToObject<ZoneNeutralDateTime> (mapper.FromObject (nine)), nine);
    }

    /*
     *  A Math::CommonStatistics, mapped: each field it has, by name - the count among them
     */
    GTEST_TEST (Foundation_DataExchange_ObjectVariantMapper, CommonStatistics_)
    {
        Debug::TraceContextBumper ctx{"CommonStatistics_"};
        using Math::CommonStatistics;
        ObjectVariantMapper mapper;
        mapper.AddCommonType<CommonStatistics<double>> ();
        const CommonStatistics<double> s = Math::ComputeCommonStatistics (vector<double>{1, 2, 6});
        const VariantValue             v = mapper.FromObject (s);
        EXPECT_EQ ((Set<String>{v.As<Mapping<String, VariantValue>> ().Keys ()}),
                   (Set<String>{"count"sv, "min"sv, "max"sv, "mean"sv, "median"sv, "stddev"sv}));
        const CommonStatistics<double> r = mapper.ToObject<CommonStatistics<double>> (v);
        EXPECT_EQ (r.fCount, 3u);
        EXPECT_EQ (r.fMax, 6);
        EXPECT_EQ (r.fMean, 3);
    }

    /*
     *  A Math::RunningStatistics, mapped - and stored, as JSON text: read back, it equals what was written, and so combines as
     *  that did - for a double, an int and a Duration, and for no values
     */
    GTEST_TEST (Foundation_DataExchange_ObjectVariantMapper, RunningStatistics_)
    {
        Debug::TraceContextBumper ctx{"RunningStatistics_"};
        using Math::RunningStatistics;
        ObjectVariantMapper mapper;
        mapper.AddCommonType<RunningStatistics<double>> ();
        mapper.AddCommonType<RunningStatistics<int>> ();
        mapper.AddCommonType<RunningStatistics<Duration>> ();
        auto readBack = [&]<typename T> (const RunningStatistics<T>& s) {
            String json = Variant::JSON::Writer{}.WriteAsString (mapper.FromObject (s));
            return mapper.ToObject<RunningStatistics<T>> (Variant::JSON::Reader{}.Read (json));
        };
        auto check = [&]<typename T> (const vector<T>& values, const vector<T>& otherValues) {
            const RunningStatistics<T> s{values};
            const RunningStatistics<T> other{otherValues};
            EXPECT_EQ (readBack (s), s);
            EXPECT_EQ (readBack (s) + other, s + other);
            EXPECT_EQ (readBack (s) + readBack (other), s + other);
        };
        check (vector<double>{0.1, 0.2, 1.0 / 3, 1e9 + 0.7}, vector<double>{2.5, -7});
        check (vector<int>{1, 2, 6}, vector<int>{-4});
        check (vector<Duration>{Duration{0.1}, Duration{1.0 / 3}, Duration{90061.123456789}}, vector<Duration>{Duration{2.5}});
        check (vector<double>{}, vector<double>{3});
        check (vector<Duration>{}, vector<Duration>{});
        // each part by name; none but the count, mean and spread for no values
        auto names = [&] (const RunningStatistics<int>& s) {
            return Set<String>{mapper.FromObject (s).As<Mapping<String, VariantValue>> ().Keys ()};
        };
        EXPECT_EQ (names (RunningStatistics<int>{vector<int>{1, 2, 6}}),
                   (Set<String>{"count"sv, "min"sv, "max"sv, "mean"sv, "sumOfSquaredDeviations"sv}));
        EXPECT_EQ (names (RunningStatistics<int>{}), (Set<String>{"count"sv, "mean"sv, "sumOfSquaredDeviations"sv}));
        // a min without a count is no RunningStatistics
        EXPECT_THROW (mapper.ToObject<RunningStatistics<int>> (VariantValue{Mapping<String, VariantValue>{{"count", 0}, {"min", 1}}}), BadFormatException);
    }

    /*
     *  A Math::LogHistogram, mapped - and stored, as JSON text: read back, it equals what was written, and so combines as that
     *  did - for a double, an int and a Duration, for no values, and with Options of its own. Stored, it keeps just the buckets
     *  holding values; and what is no LogHistogram's reads as a BadFormatException.
     */
    GTEST_TEST (Foundation_DataExchange_ObjectVariantMapper, LogHistogram_)
    {
        Debug::TraceContextBumper ctx{"LogHistogram_"};
        using Math::LogHistogram;
        ObjectVariantMapper mapper;
        mapper.AddCommonType<LogHistogram<double>> ();
        mapper.AddCommonType<LogHistogram<int>> ();
        mapper.AddCommonType<LogHistogram<Duration>> ();
        auto readBack = [&]<typename T> (const LogHistogram<T>& h) {
            String json = Variant::JSON::Writer{}.WriteAsString (mapper.FromObject (h));
            return mapper.ToObject<LogHistogram<T>> (Variant::JSON::Reader{}.Read (json));
        };
        auto check = [&]<typename T> (const LogHistogram<T>& h, const LogHistogram<T>& other) {
            EXPECT_EQ (readBack (h), h);
            EXPECT_EQ (readBack (h) + other, h + other);
            EXPECT_EQ (readBack (h) + readBack (other), h + other);
        };
        check (LogHistogram<double>{vector<double>{0.0001, 0.0002, 1.0 / 3, 2.5, 7200, -1, 0}}, LogHistogram<double>{vector<double>{0.003, 0.0031}});
        check (LogHistogram<int>{vector<int>{1, 2, 6, 1'000'000, -4}}, LogHistogram<int>{vector<int>{7}});
        check (LogHistogram<Duration>{vector<Duration>{Duration{0.0001}, Duration{1.0 / 3}, Duration{90061.123456789}}},
               LogHistogram<Duration>{vector<Duration>{Duration{2.5}}});
        check (LogHistogram<double>{}, LogHistogram<double>{vector<double>{3}});
        {
            const LogHistogram<Duration>::Options o{.fRelativeError = 0.02, .fMin = Duration{1.0 / 3}, .fMax = Duration{60}};
            check (LogHistogram<Duration>{vector<Duration>{Duration{0.5}, Duration{1.0 / 7}}, o},
                   LogHistogram<Duration>{vector<Duration>{Duration{30}}, o});
        }
        // Stored: the layout, the least and greatest values, and each bucket holding values, as [index, count]
        {
            const LogHistogram<double>    h{vector<double>{0.001, 0.001, 0.002, 5}};
            Mapping<String, VariantValue> m = mapper.FromObject (h).As<Mapping<String, VariantValue>> ();
            EXPECT_EQ (Set<String>{m.Keys ()}, (Set<String>{"options"sv, "min"sv, "max"sv, "underflowCount"sv, "overflowCount"sv, "buckets"sv}));
            Sequence<VariantValue> buckets = m.LookupValue ("buckets"sv).As<Sequence<VariantValue>> ();
            EXPECT_EQ (buckets.size (), 3u);
            EXPECT_EQ (buckets[0].As<Sequence<VariantValue>> ()[1].As<int> (), 2); // the two values 0.001
            EXPECT_EQ ((Set<String>{mapper.FromObject (LogHistogram<double>{}).As<Mapping<String, VariantValue>> ().Keys ()}),
                       (Set<String>{"options"sv, "underflowCount"sv, "overflowCount"sv, "buckets"sv}));
        }
        // Read from JSON text: 2, in buckets within 5% from 1 to 100 - the 7th of them, index 6, from 1.105^6 = 1.82 to 2.01
        auto read = [&] (const String& json) { return mapper.ToObject<LogHistogram<double>> (Variant::JSON::Reader{}.Read (json)); };
        EXPECT_EQ (read (R"({"options": {"relativeError": 0.05, "min": 1, "max": 100}, "min": 2, "max": 2, "buckets": [[6, 1]]})"sv),
                   (LogHistogram<double>{vector<double>{2}, {.fRelativeError = 0.05, .fMin = 1, .fMax = 100}}));
        // What is no LogHistogram's: options that lay out no buckets, an index past them, a min and max not just where it counts
        // values, a min above its max, a bucket not [index, count]
        for (const String& json : initializer_list<String>{
                 R"({"options": {"relativeError": 0, "min": 1, "max": 100}})"sv,
                 R"({"options": {"relativeError": 1, "min": 1, "max": 100}})"sv,
                 R"({"options": {"relativeError": 0.05, "min": 0, "max": 100}})"sv,
                 R"({"options": {"relativeError": 0.05, "min": 100, "max": 1}})"sv,
                 R"({"options": {"relativeError": 1e-12, "min": 1, "max": 100}})"sv,
                 R"({"options": {"relativeError": 0.05, "min": 1, "max": 100}, "min": 99, "max": 99, "buckets": [[47, 1]]})"sv,
                 R"({"options": {"relativeError": 0.05, "min": 1, "max": 100}, "min": 2, "buckets": [[6, 1]]})"sv,
                 R"({"options": {"relativeError": 0.05, "min": 1, "max": 100}, "min": 2, "max": 2})"sv,
                 R"({"options": {"relativeError": 0.05, "min": 1, "max": 100}, "min": 3, "max": 2, "buckets": [[6, 2]]})"sv,
                 R"({"options": {"relativeError": 0.05, "min": 1, "max": 100}, "min": 2, "max": 2, "buckets": [[6]]})"sv,
             }) {
            EXPECT_THROW (read (json), BadFormatException) << json.AsNarrowSDKString ();
        }
    }

    /*
     *  A class whose container fields have defaults, as an Options struct writes them: each field read replaces its default - is
     *  not added to it - and a field absent from what is read keeps its default. Reading into a container that already holds
     *  elements replaces them too.
     */
    GTEST_TEST (Foundation_DataExchange_ObjectVariantMapper, ContainerFieldsWithDefaults_)
    {
        Debug::TraceContextBumper ctx{"ContainerFieldsWithDefaults_"};
        using IO::Network::InternetAddress;
        struct Options_ {
            Sequence<InternetAddress> fHosts{InternetAddress{1, 1, 1, 1}};
            vector<int>               fPorts{80, 8080};
            Set<String>               fTags{"default"_k};
            Mapping<String, int>      fLimits{{"default"_k, 1}};
            Sequence<int>             fUnread{7};
        };
        ObjectVariantMapper mapper;
        mapper.AddCommonType<Sequence<InternetAddress>> ();
        mapper.AddCommonType<vector<int>> ();
        mapper.AddCommonType<Set<String>> ();
        mapper.AddCommonType<Mapping<String, int>> ();
        mapper.AddCommonType<Sequence<int>> ();
        mapper.AddClass<Options_> ({
            {"hosts"sv, &Options_::fHosts},
            {"ports"sv, &Options_::fPorts},
            {"tags"sv, &Options_::fTags},
            {"limits"sv, &Options_::fLimits},
            {"unread"sv, &Options_::fUnread},
        });
        const Options_ o = mapper.ToObject<Options_> (
            Variant::JSON::Reader{}.Read (R"({"hosts": ["8.8.8.8"], "ports": [443], "tags": ["read"], "limits": {"read": 2}})"_k));
        EXPECT_EQ (o.fHosts, (Sequence<InternetAddress>{InternetAddress{8, 8, 8, 8}}));
        EXPECT_EQ (o.fPorts, (vector<int>{443}));
        EXPECT_EQ (o.fTags, (Set<String>{"read"_k}));
        EXPECT_EQ (o.fLimits, (Mapping<String, int>{{"read"_k, 2}}));
        EXPECT_EQ (o.fUnread, (Sequence<int>{7}));

        Sequence<int> s{1, 2, 3};
        mapper.ToObject (mapper.FromObject (Sequence<int>{4}), &s);
        EXPECT_EQ (s, (Sequence<int>{4}));
    }

    /*
     *  A class's fields are written in the order AddClass lists them, a subclass's after its base class's - so JSON written from
     *  a struct follows its declaration - and a Range's bounds lower, then upper
     */
    GTEST_TEST (Foundation_DataExchange_ObjectVariantMapper, FieldOrder_)
    {
        Debug::TraceContextBumper ctx{"FieldOrder_"};
        using Traversal::Range;
        struct Base_ {
            int fZebra{1};
            int fApple{2};
            int fMango{3};
            int fKiwi{4};
            int fBanana{5};
            int fLime{6};
        };
        // more fields than a table holds with no index (DataStructures::InsertionOrderedHashTable::kMaxUnindexed)
        struct Derived_ : Base_ {
            int fYam{7};
            int fFig{8};
            int fDate{9};
            int fCherry{10};
        };
        ObjectVariantMapper mapper;
        mapper.AddClass<Base_> ({
            {"zebra"sv, &Base_::fZebra},
            {"apple"sv, &Base_::fApple},
            {"mango"sv, &Base_::fMango},
            {"kiwi"sv, &Base_::fKiwi},
            {"banana"sv, &Base_::fBanana},
            {"lime"sv, &Base_::fLime},
        });
        mapper.AddSubClass<Derived_, Base_> ({
            {"yam"sv, &Derived_::fYam},
            {"fig"sv, &Derived_::fFig},
            {"date"sv, &Derived_::fDate},
            {"cherry"sv, &Derived_::fCherry},
        });
        mapper.AddCommonType<Range<int>> ();
        const Variant::JSON::Writer writer{{.fPrettyPrint = false}};
        EXPECT_EQ (writer.WriteAsString (mapper.FromObject (Base_{})), R"({"zebra" : 1,"apple" : 2,"mango" : 3,"kiwi" : 4,"banana" : 5,"lime" : 6})"sv);
        EXPECT_EQ (writer.WriteAsString (mapper.FromObject (Derived_{})),
                   R"({"zebra" : 1,"apple" : 2,"mango" : 3,"kiwi" : 4,"banana" : 5,"lime" : 6,"yam" : 7,"fig" : 8,"date" : 9,"cherry" : 10})"sv);
        EXPECT_EQ (writer.WriteAsString (mapper.FromObject (Range<int>{1, 10, Traversal::eFullyClosed})),
                   R"({"LowerBound" : 1,"UpperBound" : 10,"Openness" : "[]"})"sv);
    }

    /*
     *  A URI is written as its percent-encoded text, so it reads back as the same URI
     */
    GTEST_TEST (Foundation_DataExchange_ObjectVariantMapper, URIRoundTrip_)
    {
        using IO::Network::URI;
        ObjectVariantMapper mapper;
        mapper.AddCommonType<URI> ();
        for (string_view text : {"https://example.com/a%20page?x=a%26b#s%20t"sv, "http://example.com/100%25/what%3F/caf%C3%A9"sv}) {
            const URI u{text};
            EXPECT_EQ (mapper.FromObject (u).As<String> (), text);
            EXPECT_EQ (mapper.ToObject<URI> (mapper.FromObject (u)), u);
        }
    }

    /*
     *  A SequencedMapping is written in its order - a Mapping sorted by key - and read in the document's order
     */
    GTEST_TEST (Foundation_DataExchange_ObjectVariantMapper, SequencedMappingOrder_)
    {
        Debug::TraceContextBumper ctx{"SequencedMappingOrder_"};
        ObjectVariantMapper       mapper;
        mapper.AddCommonType<Mapping<String, int>> ();
        mapper.AddCommonType<SequencedMapping<String, int>> ();
        const Variant::JSON::Writer   writer{{.fPrettyPrint = false}};
        SequencedMapping<String, int> m{{"zebra"_k, 1}, {"apple"_k, 2}, {"mango"_k, 3}};
        EXPECT_EQ (writer.WriteAsString (mapper.FromObject (m)), R"({"zebra" : 1,"apple" : 2,"mango" : 3})"sv);
        EXPECT_EQ (writer.WriteAsString (mapper.FromObject (Mapping<String, int>{m})), R"({"apple" : 2,"mango" : 3,"zebra" : 1})"sv);
        auto r = mapper.ToObject<SequencedMapping<String, int>> (Variant::JSON::Reader{}.Read (R"({"kiwi" : 4,"fig" : 5,"apple" : 6})"_k));
        EXPECT_TRUE (r.SequentialEquals (SequencedMapping<String, int>{{"kiwi"_k, 4}, {"fig"_k, 5}, {"apple"_k, 6}}));
    }
}

namespace {
    GTEST_TEST (Foundation_DataExchange_ObjectVariantMapper, all)
    {
        DoRegressionTests_BasicDataRoundtrips_1_::DoAll ();
        DoRegressionTests_SimpleMapToFromJSON_2_ ();
        DoRegressionTests_SimpleMapToFromJSON_3_ ();
        DoRegressionTests_SimpleMapRangeTypes_4_ ();
        DoRegressionTests_RangeOpenness_ ();
        DoRegressionTests_SimpleEnumTypes_5_ ();
        DoRegressionTests_DurationsDateTime_6_ ();
        DoRegressionTests_VariantValue_7_ ();
        DoRegressionTests_MakeCommonSerializer_8_ ();
        DoRegressionTests_Subclass_9_ ();
        DoRegressionTests_FileTypeConverterOverride_10_ ();
        DoRegressionTests_CustomMapper_11_ ();
        DoRegressionTests_MakeCommonSerializer_EnumAsInt_12_ ();
        Test13_ObjVarMapperAndGUID_::DoIt ();
        Test14_ObjVarMapperAsStringVsToString_STK_909_::DoIt ();
        Test15_JIRA_951_ObjectMapper_SortedMultiset_::DoIt ();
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
