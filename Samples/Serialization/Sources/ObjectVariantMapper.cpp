/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#include "Stroika/Foundation/StroikaPreComp.h"

#include "Stroika/Foundation/Characters/RegularExpression.h"
#include "Stroika/Foundation/Characters/String.h"
#include "Stroika/Foundation/Characters/StringBuilder.h"
#include "Stroika/Foundation/Characters/ToString.h"
#include "Stroika/Foundation/Containers/Mapping.h"
#include "Stroika/Foundation/DataExchange/ObjectVariantMapper.h"
#include "Stroika/Foundation/DataExchange/Variant/JSON/Reader.h"
#include "Stroika/Foundation/DataExchange/Variant/JSON/Writer.h"
#include "Stroika/Foundation/Debug/Assertions.h"
#include "Stroika/Foundation/Debug/Trace.h"
#include "Stroika/Foundation/IO/FileSystem/FileInputStream.h"
#include "Stroika/Foundation/IO/FileSystem/FileOutputStream.h"
#include "Stroika/Foundation/IO/FileSystem/WellKnownLocations.h"
#include "Stroika/Foundation/Streams/MemoryStream.h"

#include "ObjectVariantMapper.h"

using namespace std;

using namespace Stroika::Foundation;
using namespace Stroika::Foundation::Characters;
using namespace Stroika::Foundation::DataExchange;

using std::byte;

namespace {
    void SimpleGettingStarted_ ()
    {
        Debug::TraceContextBumper ctx{"SimpleGettingStarted_"};

        // Define some types that you want serialized
        struct MyType2Serialize1_ {
            bool fEnabled{false};

            // Not needed to use ObjectVariantMapper - just needed to 'test' if the data round-tripped properly
            bool operator== (const MyType2Serialize1_& rhs) const = default;
        };

        // Define an ObjectVariantMapper which knows how to map your types to/from VariantValue objects
        ObjectVariantMapper mapper;

        // Add the types to the mapper, which it will need
        mapper.AddClass<MyType2Serialize1_> ({
            {"Enabled"sv, &MyType2Serialize1_::fEnabled},
        });

        // Create a test object to serialize
        MyType2Serialize1_ tmp;
        tmp.fEnabled = true;

        /// Map any arbitrary (defined in ObjectVariantMapper) object to a VariantValue
        VariantValue v = mapper.FromObject (tmp);

        // at this point - we should have VariantValue object with "Enabled" field.
        // This can then be displayed for debugging purposes using
        DbgTrace ("v = {}"_f, v);

        // Serialize using any serialization writer defined in Stroika::Foundation::DataExchange::Variant (we chose JSON here)
        // And dump the results into a temporary memory-based stream
        Streams::MemoryStream::Ptr<byte> tmpStream = Streams::MemoryStream::New<byte> ();
        Variant::JSON::Writer{}.Write (v, tmpStream);

        // THEN deserialize, and map back to C++ object form
        [[maybe_unused]] MyType2Serialize1_ tmp2 = mapper.ToObject<MyType2Serialize1_> (Variant::JSON::Reader{}.Read (tmpStream));

        // make sure new object matches
        Assert (tmp2 == tmp);
    }
}

namespace {
    void UseObjectVariantMapperTry2_ ()
    {
        Debug::TraceContextBumper ctx{"UseObjectVariantMapperTry2_"};

        // Define some types that you want serialized
        struct SharedContactsConfig_ {
            bool                    fEnabled{false};
            optional<DateTime>      fLastSynchronizedAt;
            Mapping<String, String> fThisPHRsIDToSharedContactID;

            // Not needed to use ObjectVariantMapper - just needed to 'test' if the data round-tripped properly
            bool operator== (const SharedContactsConfig_& rhs) const = default;

            // Not needed to use ObjectVariantMapper - just to be able to print to debugger/trace-log this type
            Characters::String ToString () const
            {
                StringBuilder sb;
                sb << "{"sv;
                sb << " Enabled: "sv << fEnabled << ", "sv;
                sb << " Last-Synchronized-At: "sv << fLastSynchronizedAt << ", "sv;
                sb << " This-PHRs-ID-To-Shared-Contact-ID: "sv << fThisPHRsIDToSharedContactID;
                sb << "}"sv;
                return sb;
            }
        };

        // Define an ObjectVariantMapper which knows how to map your types to/from VariantValue objects
        ObjectVariantMapper mapper;

        // Some types pre-loaded (see @ObjectVariantMapper::ResetToDefaultTypeRegistry)
        // The rest must be explicitly added to the registry before use.

        mapper.AddClass<SharedContactsConfig_> ({
            {"Enabled"sv, &SharedContactsConfig_::fEnabled},
            {"Last-Synchronized-At"sv, &SharedContactsConfig_::fLastSynchronizedAt},
            {"This-HR-ContactID-To-SharedContactID-Map"sv, &SharedContactsConfig_::fThisPHRsIDToSharedContactID},
        });

        // fill in a sample object to write
        SharedContactsConfig_ tmp;
        {
            bool newEnabled = true;
            tmp.fEnabled    = newEnabled;
            tmp.fThisPHRsIDToSharedContactID.Add ("A"sv, "B"sv);
            tmp.fLastSynchronizedAt =
                DateTime{1998y / Time::April / 11d, Time::TimeOfDay::Parse ("3pm"sv, locale::classic ()), Time::Timezone::kUTC}; // a moment: in a time zone
        }

        /// Map that object to a VariantValue
        VariantValue v = mapper.FromObject (tmp);

        // at this point - we should have VariantValue object with "Enabled", "Last-Synchronized-At" etc fields set properly.
        // This can then be displayed using
        DbgTrace ("v = {}"_f, v);

        // Serialize using any serialization writer defined in Stroika::Foundation::DataExchange::Variant (we selected JSON)
        Streams::MemoryStream::Ptr<byte> tmpStream = Streams::MemoryStream::New<byte> ();
        Variant::JSON::Writer{}.Write (v, tmpStream);

        // You can persist these to file if you wish
        constexpr bool kWrite2FileAsWell_ = true;
        if (kWrite2FileAsWell_) {
            {
                IO::FileSystem::FileOutputStream::Ptr tmpFileStream =
                    IO::FileSystem::FileOutputStream::New (IO::FileSystem::WellKnownLocations::GetTemporary () / "t.txt");
                Variant::JSON::Writer{}.Write (v, tmpFileStream);
            }
            {
                // , and then if you want, try reading it back
                IO::FileSystem::FileInputStream::Ptr tmpFileStream =
                    IO::FileSystem::FileInputStream::New (IO::FileSystem::WellKnownLocations::GetTemporary () / "t.txt");
                SharedContactsConfig_ tmp2 = mapper.ToObject<SharedContactsConfig_> (Variant::JSON::Reader{}.Read (tmpFileStream));
                DbgTrace ("tmp2 = {}"_f, tmp2);
                Assert (tmp2 == tmp);
            }
        }

        // THEN deserialize, and map back to C++ object form
        SharedContactsConfig_ tmp2 = mapper.ToObject<SharedContactsConfig_> (Variant::JSON::Reader{}.Read (tmpStream));

        // and check the roundtrip worked
        Assert (tmp2 == tmp);
    }
}

namespace {
    void GeneratingReadOnlyFieldsTry3_ ()
    {
        Debug::TraceContextBumper ctx{"GeneratingReadOnlyFieldsTry3_"};

        // Define some types that you want serialized
        struct MyType2Serialize1_ {
            bool fEnabled{false};
        };

        // Define an ObjectVariantMapper which knows how to map your types to/from VariantValue objects
        ObjectVariantMapper mapper;

        // Add the types to the mapper, which it will need
        mapper.AddClass<MyType2Serialize1_> ({
            {"Enabled"sv, &MyType2Serialize1_::fEnabled},
        });

        auto trySerializing = [] (const ObjectVariantMapper& mapper, auto obj) {
            VariantValue vv = mapper.FromObject (obj);

            // at this point - we should have VariantValue object with "Enabled" field.
            // This can then be displayed for debugging purposes using
            DbgTrace ("vv = {}"_f, Characters::ToString (vv));

            // Serialize using any serialization writer defined in Stroika::Foundation::DataExchange::Variant (we chose JSON here)
            // And dump the results into a temporary memory-based stream
            Streams::MemoryStream::Ptr<Character> tmpStream = Streams::MemoryStream::New<Character> ();
            Variant::JSON::Writer{}.Write (vv, tmpStream);
            using namespace Characters;
            DbgTrace ("rendered as JSON: = {}"_f, tmpStream.As<String> ().ReplaceAll ("[\n\r]"_RegEx, ""sv));
        };

        // Create a test object to serialize
        MyType2Serialize1_ tmp;
        tmp.fEnabled = true;
        trySerializing (mapper, tmp);

        // Now a fancier mapper
        mapper.AddClass<MyType2Serialize1_> (
            {
                {"Enabled"sv, &MyType2Serialize1_::fEnabled},
            },
            {.fAfterFrom = [] (const ObjectVariantMapper&, const MyType2Serialize1_* objOfType, VariantValue* updateResult) -> void {
                Mapping<String, VariantValue> m = updateResult->As<Mapping<String, VariantValue>> ();
                m.Add ("RandomValue"sv, VariantValue{objOfType->fEnabled ? 2 : 99});
                *updateResult = VariantValue{m};
            }});
        trySerializing (mapper, tmp);
    }
}

namespace {
    // An enum is written and read by its names (kDefaultNames) once EnumBoundsOf, beside it, gives its bounds. By default a
    // name is the identifier as written ("eLow"); a naming rule changes them all, and single names can be given. Where the
    // compiler has C++26 annotations, they sit on the enum itself; elsewhere, declarations beside it say the same.
#if __cpp_impl_reflection >= 202506L
    // clang-format off
    enum class [[= Common::StroikaNaming{}]] Priority_ {
        eLow,
        eNormal,
        eUrgent [[= Common::Named{"ASAP"}]],
    };
    // clang-format on
    constexpr Common::EnumBounds<Priority_> EnumBoundsOf (Priority_)
    {
        return {Priority_::eLow, Priority_::eUrgent};
    }
#else
    enum class Priority_ {
        eLow,
        eNormal,
        eUrgent,
    };
    constexpr Common::EnumBounds<Priority_> EnumBoundsOf (Priority_)
    {
        return {Priority_::eLow, Priority_::eUrgent};
    }
    Common::StroikaNaming          EnumNamingRule (Priority_); // Stroika's rule: the identifier without its e - "Low", "Normal"
    constexpr Common::EnumNameText EnumeratorName (Priority_ p, Common::EnumNameText byRule)
    {
        return p == Priority_::eUrgent ? "ASAP" : byRule; // a name of its own
    }
#endif

    void EnumsByName_ ()
    {
        Debug::TraceContextBumper ctx{"EnumsByName_"};

        struct Task_ {
            String    fTitle;
            Priority_ fPriority{Priority_::eNormal};

            // Not needed to use ObjectVariantMapper - just needed to 'test' if the data round-tripped properly
            bool operator== (const Task_& rhs) const = default;
        };

        ObjectVariantMapper mapper;
        mapper.AddCommonType<Priority_> (); // by its names
        mapper.AddClass<Task_> ({
            {"Title"sv, &Task_::fTitle},
            {"Priority"sv, &Task_::fPriority},
        });

        Task_        task{.fTitle = "Fix the roof"sv, .fPriority = Priority_::eUrgent};
        VariantValue v = mapper.FromObject (task);
        DbgTrace ("v = {}"_f, v); // {"Title": "Fix the roof", "Priority": "ASAP"}
        [[maybe_unused]] Mapping<String, VariantValue> fields = v.As<Mapping<String, VariantValue>> ();
        Assert (fields.Lookup ("Priority"sv)->As<String> () == "ASAP"sv);
        Assert (mapper.ToObject<Task_> (v) == task);

        // ToString - and so DbgTrace and "{}"_f - prints its name too
        DbgTrace ("priority = {}"_f, Priority_::eLow); // Low
        Assert (Characters::ToString (Priority_::eLow) == "Low"sv);
    }
}

void Samples::Serialization::ObjectVariantMapper::RunDemo ()
{
    SimpleGettingStarted_ ();
    UseObjectVariantMapperTry2_ ();
    GeneratingReadOnlyFieldsTry3_ ();
    EnumsByName_ ();
}