/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#include "Stroika/Foundation/StroikaPreComp.h"

#include "Stroika/Foundation/Characters/Format.h"
#include "Stroika/Foundation/Characters/StringBuilder.h"
#include "Stroika/Foundation/Characters/ToString.h"
#include "Stroika/Foundation/Containers/MultiSet.h"
#include "Stroika/Foundation/Cryptography/Encoding/Algorithm/Base64.h"
#include "Stroika/Foundation/DataExchange/InternetMediaType.h"
#include "Stroika/Foundation/DataExchange/TypedBLOB.h"
#include "Stroika/Foundation/Debug/Trace.h"
#include "Stroika/Foundation/IO/Network/CIDR.h"
#include "Stroika/Foundation/IO/Network/InternetAddress.h"
#include "Stroika/Foundation/IO/Network/URI.h"
#include "Stroika/Foundation/Time/Date.h"
#include "Stroika/Foundation/Time/DateTime.h"
#include "Stroika/Foundation/Time/Duration.h"
#include "Stroika/Foundation/Time/OptionallyZonedDateTime.h"
#include "Stroika/Foundation/Time/ZoneNeutralDateTime.h"

#include "ObjectVariantMapper.h"

using namespace Stroika::Foundation;
using namespace Stroika::Foundation::Characters;
using namespace Stroika::Foundation::DataExchange;

using Time::Date;
using Time::DateTime;
using Time::Duration;
using Time::DurationSeconds;
using Time::TimeOfDay;

// Comment this in to turn on aggressive noisy DbgTrace in this module
//#define   USE_NOISY_TRACE_IN_THIS_MODULE_       1

namespace {
    template <typename T>
    using FromObjectMapperType = ObjectVariantMapper::FromObjectMapperType<T>;
    template <typename T>
    using ToObjectMapperType = ObjectVariantMapper::ToObjectMapperType<T>;

    using TypeMappingDetails = ObjectVariantMapper::TypeMappingDetails;
}

/*
 ********************************************************************************
 **************** DataExchange::ObjectVariantMapper::TypeMappingDetails *********
 ********************************************************************************
 */

String ObjectVariantMapper::TypeMappingDetails::ToString () const
{
    Characters::StringBuilder sb;
    sb << "{"sv;
    sb << "forType: "sv << fForType_;
    // @todo maybe also print function pointers? Not sure a good reason
    sb << "}"sv;
    return sb;
}

/*
 ********************************************************************************
 ****************** DataExchange::ObjectVariantMapper::TypesRegistry ************
 ********************************************************************************
 */

String ObjectVariantMapper::TypesRegistry::ToString () const
{
    Characters::StringBuilder sb;
    sb << "{"sv;
    sb << "typeMappers: "sv << fSerializers_.Keys (); // for now the values are not interesting
    sb << "}"sv;
    return sb;
}

/*
 ********************************************************************************
 ********************* DataExchange::ObjectVariantMapper ************************
 ********************************************************************************
 */

namespace {
    template <typename T, typename UseVariantType>
    TypeMappingDetails mkSerializerInfo_ ()
    {
        FromObjectMapperType<T> fromObjectMapper = [] (const ObjectVariantMapper&, const T* fromObjOfTypeT) -> VariantValue {
            RequireNotNull (fromObjOfTypeT);
            return VariantValue{static_cast<UseVariantType> (*fromObjOfTypeT)};
        };
        ToObjectMapperType<T> toObjectMapper = [] (const ObjectVariantMapper&, const VariantValue& d, T* intoObjOfTypeT) -> void {
            RequireNotNull (intoObjOfTypeT);
            *intoObjOfTypeT = static_cast<T> (d.As<UseVariantType> ());
        };
        return TypeMappingDetails{fromObjectMapper, toObjectMapper, typeid (T)};
    }
}

template <>
TypeMappingDetails ObjectVariantMapper::MakeCommonSerializer<bool> ()
{
    return mkSerializerInfo_<bool, bool> ();
}

template <>
TypeMappingDetails ObjectVariantMapper::MakeCommonSerializer<signed char> ()
{
    return mkSerializerInfo_<signed char, signed char> ();
}

template <>
TypeMappingDetails ObjectVariantMapper::MakeCommonSerializer<short int> ()
{
    return mkSerializerInfo_<short int, short int> ();
}

template <>
TypeMappingDetails ObjectVariantMapper::MakeCommonSerializer<int> ()
{
    return mkSerializerInfo_<int, int> ();
}

template <>
TypeMappingDetails ObjectVariantMapper::MakeCommonSerializer<long int> ()
{
    return mkSerializerInfo_<long int, long int> ();
}

template <>
TypeMappingDetails ObjectVariantMapper::MakeCommonSerializer<long long int> ()
{
    return mkSerializerInfo_<long long int, long long int> ();
}

template <>
TypeMappingDetails ObjectVariantMapper::MakeCommonSerializer<unsigned char> ()
{
    return mkSerializerInfo_<unsigned char, unsigned char> ();
}

template <>
TypeMappingDetails ObjectVariantMapper::MakeCommonSerializer<unsigned short int> ()
{
    return mkSerializerInfo_<unsigned short int, unsigned short int> ();
}

template <>
TypeMappingDetails ObjectVariantMapper::MakeCommonSerializer<unsigned int> ()
{
    return mkSerializerInfo_<unsigned int, unsigned int> ();
}

template <>
TypeMappingDetails ObjectVariantMapper::MakeCommonSerializer<unsigned long int> ()
{
    return mkSerializerInfo_<unsigned long int, unsigned long int> ();
}

template <>
TypeMappingDetails ObjectVariantMapper::MakeCommonSerializer<unsigned long long int> ()
{
    return mkSerializerInfo_<unsigned long long int, unsigned long long int> ();
}

template <>
TypeMappingDetails ObjectVariantMapper::MakeCommonSerializer<float> ()
{
    return mkSerializerInfo_<float, float> ();
}

template <>
TypeMappingDetails ObjectVariantMapper::MakeCommonSerializer<double> ()
{
    return mkSerializerInfo_<double, double> ();
}

template <>
TypeMappingDetails ObjectVariantMapper::MakeCommonSerializer<long double> ()
{
    return mkSerializerInfo_<long double, long double> ();
}

template <>
TypeMappingDetails ObjectVariantMapper::MakeCommonSerializer<filesystem::path> ()
{
    FromObjectMapperType<filesystem::path> fromObjectMapper = [] (const ObjectVariantMapper&, const filesystem::path* fromObjOfTypeT) -> VariantValue {
        RequireNotNull (fromObjOfTypeT);
        return VariantValue{String{*fromObjOfTypeT}};
    };
    ToObjectMapperType<filesystem::path> toObjectMapper = [] (const ObjectVariantMapper&, const VariantValue& d, filesystem::path* intoObjOfTypeT) -> void {
        RequireNotNull (intoObjOfTypeT);
        *intoObjOfTypeT = d.As<String> ().As<filesystem::path> ();
    };
    return TypeMappingDetails{fromObjectMapper, toObjectMapper, typeid (filesystem::path)};
}

template <>
TypeMappingDetails ObjectVariantMapper::MakeCommonSerializer<Time::Date> ()
{
    return mkSerializerInfo_<Time::Date, Time::Date> ();
}

template <>
TypeMappingDetails ObjectVariantMapper::MakeCommonSerializer<Time::DateTime> ()
{
    return mkSerializerInfo_<Time::DateTime, Time::DateTime> ();
}

template <>
TypeMappingDetails ObjectVariantMapper::MakeCommonSerializer<Time::OptionallyZonedDateTime> ()
{
    // ISO 8601 text - with an offset where the time zone is known, else none
    FromObjectMapperType<Time::OptionallyZonedDateTime> fromObjectMapper =
        [] (const ObjectVariantMapper&, const Time::OptionallyZonedDateTime* fromObjOfTypeT) -> VariantValue {
        return VariantValue{fromObjOfTypeT->Format (DateTime::kISO8601Format)};
    };
    ToObjectMapperType<Time::OptionallyZonedDateTime> toObjectMapper = [] (const ObjectVariantMapper&, const VariantValue& d,
                                                                           Time::OptionallyZonedDateTime* intoObjOfTypeT) -> void {
        *intoObjOfTypeT = Time::OptionallyZonedDateTime::Parse (d.As<String> (), DateTime::kISO8601Format);
    };
    return TypeMappingDetails{fromObjectMapper, toObjectMapper, typeid (Time::OptionallyZonedDateTime)};
}

template <>
TypeMappingDetails ObjectVariantMapper::MakeCommonSerializer<Time::ZoneNeutralDateTime> ()
{
    // ISO 8601 text, with no offset
    FromObjectMapperType<Time::ZoneNeutralDateTime> fromObjectMapper = [] (const ObjectVariantMapper&,
                                                                           const Time::ZoneNeutralDateTime* fromObjOfTypeT) -> VariantValue {
        return VariantValue{fromObjOfTypeT->Format (DateTime::kISO8601Format)};
    };
    ToObjectMapperType<Time::ZoneNeutralDateTime> toObjectMapper = [] (const ObjectVariantMapper&, const VariantValue& d,
                                                                       Time::ZoneNeutralDateTime* intoObjOfTypeT) -> void {
        *intoObjOfTypeT = Time::ZoneNeutralDateTime::Parse (d.As<String> (), DateTime::kISO8601Format);
    };
    return TypeMappingDetails{fromObjectMapper, toObjectMapper, typeid (Time::ZoneNeutralDateTime)};
}

template <>
TypeMappingDetails ObjectVariantMapper::MakeCommonSerializer<Characters::String> ()
{
    return mkSerializerInfo_<Characters::String, Characters::String> ();
}

template <>
TypeMappingDetails ObjectVariantMapper::MakeCommonSerializer<VariantValue> ()
{
    FromObjectMapperType<VariantValue> fromObjectMapper = [] (const ObjectVariantMapper&,
                                                              const VariantValue* fromObjOfTypeT) -> VariantValue { return *fromObjOfTypeT; };
    ToObjectMapperType<VariantValue> toObjectMapper = [] (const ObjectVariantMapper&, const VariantValue& d, VariantValue* intoObjOfTypeT) -> void {
        *reinterpret_cast<VariantValue*> (intoObjOfTypeT) = d;
    };
    return TypeMappingDetails{fromObjectMapper, toObjectMapper, typeid (VariantValue)};
}

template <>
TypeMappingDetails ObjectVariantMapper::MakeCommonSerializer<Time::Duration> ()
{
    FromObjectMapperType<Time::Duration> fromObjectMapper = [] (const ObjectVariantMapper&, const Time::Duration* fromObjOfTypeT) -> VariantValue {
        return VariantValue{fromObjOfTypeT->As<String> ()};
    };
    ToObjectMapperType<Time::Duration> toObjectMapper = [] (const ObjectVariantMapper&, const VariantValue& d, Time::Duration* intoObjOfTypeT) -> void {
        *intoObjOfTypeT = Duration{d.As<String> ()};
    };
    return TypeMappingDetails{fromObjectMapper, toObjectMapper, typeid (Duration)};
}

template <>
TypeMappingDetails ObjectVariantMapper::MakeCommonSerializer<Time::DurationSeconds> ()
{
    FromObjectMapperType<Time::DurationSeconds> fromObjectMapper = [] (const ObjectVariantMapper&, const Time::DurationSeconds* fromObjOfTypeT) -> VariantValue {
        return VariantValue{Time::Duration{*fromObjOfTypeT}.As<String> ()};
    };
    ToObjectMapperType<Time::DurationSeconds> toObjectMapper = [] (const ObjectVariantMapper&, const VariantValue& d,
                                                                   Time::DurationSeconds* intoObjOfTypeT) -> void {
        *intoObjOfTypeT = Duration{d.As<String> ()};
    };
    return TypeMappingDetails{fromObjectMapper, toObjectMapper, typeid (DurationSeconds)};
}

template <>
TypeMappingDetails ObjectVariantMapper::MakeCommonSerializer<Time::TimeOfDay> ()
{
    // seconds since midnight, a whole number, as a TimeOfDay has always been written - or, for one with a fraction of a second,
    // ISO 8601 text (12:34:56.250), which keeps the fraction exactly where a floating number would not (JSON writes 6
    // significant digits by default). Either is read back, as is a floating number of seconds
    FromObjectMapperType<Time::TimeOfDay> fromObjectMapper = [] ([[maybe_unused]] const ObjectVariantMapper&,
                                                                 const Time::TimeOfDay* fromObjOfTypeT) -> VariantValue {
        if (fromObjOfTypeT->GetNanoseconds () == 0) {
            return VariantValue{fromObjOfTypeT->GetAsSecondsCount ()};
        }
        return VariantValue{fromObjOfTypeT->Format (Time::TimeOfDay::kISO8601Format)};
    };
    ToObjectMapperType<Time::TimeOfDay> toObjectMapper = [] ([[maybe_unused]] const ObjectVariantMapper&, const VariantValue& d,
                                                             Time::TimeOfDay* intoObjOfTypeT) -> void {
        if (d.GetType () == VariantValue::eString and d.As<String> ().Contains (':')) {
            *reinterpret_cast<TimeOfDay*> (intoObjOfTypeT) = TimeOfDay::Parse (d.As<String> (), TimeOfDay::kISO8601Format);
        }
        else {
            // rounded to the nanosecond - but not up to midnight, which is the next day's
            chrono::nanoseconds t = chrono::round<chrono::nanoseconds> (chrono::duration<double>{d.As<double> ()});
            *reinterpret_cast<TimeOfDay*> (intoObjOfTypeT) = TimeOfDay{min (t, chrono::nanoseconds{chrono::hours{24}} - chrono::nanoseconds{1})};
        }
    };
    return TypeMappingDetails{fromObjectMapper, toObjectMapper, typeid (TimeOfDay)};
}

template <>
TypeMappingDetails ObjectVariantMapper::MakeCommonSerializer<Containers::Mapping<Characters::String, Characters::String>> ()
{
    using ACTUAL_ELEMENT_TYPE = Mapping<String, String>;
    FromObjectMapperType<ACTUAL_ELEMENT_TYPE> fromObjectMapper = [] (const ObjectVariantMapper&, const ACTUAL_ELEMENT_TYPE* fromObjOfTypeT) -> VariantValue {
        Mapping<String, VariantValue> m;
        for (const auto& i : *fromObjOfTypeT) {
            // really could do either way - but second more efficient
            //m.Add (i.first, mapper.Serialize (typeid (String), reinterpret_cast<const byte*> (&i.second)));
            m.Add (i.fKey, i.fValue);
        }
        return VariantValue{m};
    };
    ToObjectMapperType<ACTUAL_ELEMENT_TYPE> toObjectMapper = [] (const ObjectVariantMapper&, const VariantValue& d,
                                                                 ACTUAL_ELEMENT_TYPE* intoObjOfTypeT) -> void {
        Mapping<String, VariantValue> m = d.As<Mapping<String, VariantValue>> ();
        intoObjOfTypeT->clear ();
        for (const auto& i : m) {
            // really could do either way - but second more efficient
            //actualInto->Add (i.first, mapper.ToObject<String> (i.second));
            intoObjOfTypeT->Add (i.fKey, i.fValue.As<String> ());
        }
    };
    return TypeMappingDetails{fromObjectMapper, toObjectMapper, typeid (ACTUAL_ELEMENT_TYPE)};
}

template <>
TypeMappingDetails ObjectVariantMapper::MakeCommonSerializer<Containers::Mapping<Characters::String, VariantValue>> ()
{
    using ACTUAL_ELEMENT_TYPE = Mapping<String, VariantValue>;
    FromObjectMapperType<ACTUAL_ELEMENT_TYPE> fromObjectMapper =
        [] (const ObjectVariantMapper&, const ACTUAL_ELEMENT_TYPE* fromObjOfTypeT) -> VariantValue { return VariantValue{*fromObjOfTypeT}; };
    ToObjectMapperType<ACTUAL_ELEMENT_TYPE> toObjectMapper = [] (const ObjectVariantMapper&, const VariantValue& d,
                                                                 ACTUAL_ELEMENT_TYPE* intoObjOfTypeT) -> void {
        *intoObjOfTypeT = d.As<Mapping<String, VariantValue>> ();
    };
    return TypeMappingDetails{fromObjectMapper, toObjectMapper, typeid (ACTUAL_ELEMENT_TYPE)};
}

TypeMappingDetails ObjectVariantMapper::MakeCommonSerializer_ (const Memory::BLOB*)
{
    // No super obvious way to convert BLOB to/from JSON, but base64 encoding appears the best default
    // Note - callers can easily replace this converter
    // Note also - https://blog.kevinalbs.com/base122 - 33% increase - maybe base-122 better, but doesnt seem widely supported.
    // On one line, as RFC 4648 (section 3.1) has it - a value's text, with no line breaks to escape (JSON) or strip.
    using T                                  = Memory::BLOB;
    FromObjectMapperType<T> fromObjectMapper = [] (const ObjectVariantMapper&, const T* fromObjOfTypeT) -> VariantValue {
        using namespace Cryptography::Encoding::Algorithm;
        return VariantValue{String{Base64::Encode (*fromObjOfTypeT, Base64::Options{.fLineBreak = Base64::LineBreak::eNone_LB})}};
    };
    ToObjectMapperType<T> toObjectMapper = [] (const ObjectVariantMapper&, const VariantValue& d, T* intoObjOfTypeT) -> void {
        *intoObjOfTypeT = Cryptography::Encoding::Algorithm::Base64::Decode (d.As<String> ());
    };
    return TypeMappingDetails{fromObjectMapper, toObjectMapper, typeid (T)};
}

TypeMappingDetails ObjectVariantMapper::MakeCommonSerializer_ (const InternetMediaType*)
{
    using T                                  = InternetMediaType;
    FromObjectMapperType<T> fromObjectMapper = [] (const ObjectVariantMapper&, const T* fromObjOfTypeT) -> VariantValue {
        return VariantValue{fromObjOfTypeT->As<String> ()};
    };
    ToObjectMapperType<T> toObjectMapper = [] (const ObjectVariantMapper&, const VariantValue& d, T* intoObjOfTypeT) -> void {
        *intoObjOfTypeT = T{d.As<String> ()};
    };
    return TypeMappingDetails{fromObjectMapper, toObjectMapper, typeid (T)};
}

TypeMappingDetails ObjectVariantMapper::MakeCommonSerializer_ (const TypedBLOB*)
{
    return MakeClassSerializer<TypedBLOB> ({
        {"data"sv, {&TypedBLOB::fData}},
        {"type"sv, {&TypedBLOB::fType}},
    });
}

TypeMappingDetails ObjectVariantMapper::MakeCommonSerializer_ (const IO::Network::CIDR*)
{
    using T                                  = IO::Network::CIDR;
    FromObjectMapperType<T> fromObjectMapper = [] (const ObjectVariantMapper&, const T* fromObjOfTypeT) -> VariantValue {
        return VariantValue{fromObjOfTypeT->As<String> ()};
    };
    ToObjectMapperType<T> toObjectMapper = [] (const ObjectVariantMapper&, const VariantValue& d, T* intoObjOfTypeT) -> void {
        *intoObjOfTypeT = T{d.As<String> ()};
    };
    return TypeMappingDetails{fromObjectMapper, toObjectMapper, typeid (T)};
}

TypeMappingDetails ObjectVariantMapper::MakeCommonSerializer_ (const IO::Network::InternetAddress*)
{
    using T                                  = IO::Network::InternetAddress;
    FromObjectMapperType<T> fromObjectMapper = [] (const ObjectVariantMapper&, const T* fromObjOfTypeT) -> VariantValue {
        return VariantValue{fromObjOfTypeT->As<String> ()};
    };
    ToObjectMapperType<T> toObjectMapper = [] (const ObjectVariantMapper&, const VariantValue& d, T* intoObjOfTypeT) -> void {
        *intoObjOfTypeT = T{d.As<String> ()};
    };
    return TypeMappingDetails{fromObjectMapper, toObjectMapper, typeid (T)};
}

TypeMappingDetails ObjectVariantMapper::MakeCommonSerializer_ (const IO::Network::URI*)
{
    using T                                  = IO::Network::URI;
    FromObjectMapperType<T> fromObjectMapper = [] (const ObjectVariantMapper&, const T* fromObjOfTypeT) -> VariantValue {
        return VariantValue{fromObjOfTypeT->As<String> ()};
    };
    ToObjectMapperType<T> toObjectMapper = [] (const ObjectVariantMapper&, const VariantValue& d, T* intoObjOfTypeT) -> void {
        *intoObjOfTypeT = T::Parse (d.As<String> ());
    };
    return TypeMappingDetails{fromObjectMapper, toObjectMapper, typeid (T)};
}

TypeMappingDetails ObjectVariantMapper::MakeCommonSerializer_ (const Common::GUID*, VariantValue::Type representAs)
{
    using T = Common::GUID;
    Require (representAs == VariantValue::eBLOB or representAs == VariantValue::eString);
    switch (representAs) {
        case VariantValue::eBLOB: {
            FromObjectMapperType<T> fromObjectMapper = [] (const ObjectVariantMapper&, const T* fromObjOfTypeT) -> VariantValue {
                return fromObjOfTypeT->As<Memory::BLOB> ();
            };
            ToObjectMapperType<T> toObjectMapper = [] (const ObjectVariantMapper&, const VariantValue& d, T* intoObjOfTypeT) -> void {
                *intoObjOfTypeT = Common::GUID{d.As<Memory::BLOB> ()};
            };
            return TypeMappingDetails{fromObjectMapper, toObjectMapper, typeid (T)};
        }
        case VariantValue::eString: {
            FromObjectMapperType<T> fromObjectMapper = [] (const ObjectVariantMapper&, const T* fromObjOfTypeT) -> VariantValue {
                return fromObjOfTypeT->As<String> ();
            };
            ToObjectMapperType<T> toObjectMapper = [] (const ObjectVariantMapper&, const VariantValue& d, T* intoObjOfTypeT) -> void {
                *intoObjOfTypeT = Common::GUID{d.As<String> ()};
            };
            return TypeMappingDetails{fromObjectMapper, toObjectMapper, typeid (T)};
        }
        default:
            RequireNotReached ();
            return TypeMappingDetails{nullptr, nullptr, typeid (T)};
    }
}

TypeMappingDetails ObjectVariantMapper::MakeCommonSerializer_ (const Time::Duration*, const Number::Precision& secondsPrecision)
{
    FromObjectMapperType<Time::Duration> fromObjectMapper = [secondsPrecision] (const ObjectVariantMapper&,
                                                                                const Time::Duration* fromObjOfTypeT) -> VariantValue {
        return VariantValue{fromObjOfTypeT->As<String> (Time::Duration::AsStringOptions{.fSecondsPrecision = secondsPrecision})};
    };
    ToObjectMapperType<Time::Duration> toObjectMapper = [] (const ObjectVariantMapper&, const VariantValue& d, Time::Duration* intoObjOfTypeT) -> void {
        *intoObjOfTypeT = Duration{d.As<String> ()};
    };
    return TypeMappingDetails{fromObjectMapper, toObjectMapper, typeid (Duration)};
}
namespace {
    ObjectVariantMapper::TypesRegistry GetDefaultTypeMappers_ ()
    {
        using TypesRegistry                   = ObjectVariantMapper::TypesRegistry;
        static const TypesRegistry sDefaults_ = {Set<TypeMappingDetails>{
            ObjectVariantMapper::MakeCommonSerializer<bool> (),
            ObjectVariantMapper::MakeCommonSerializer<signed char> (),
            ObjectVariantMapper::MakeCommonSerializer<short int> (),
            ObjectVariantMapper::MakeCommonSerializer<int> (),
            ObjectVariantMapper::MakeCommonSerializer<long int> (),
            ObjectVariantMapper::MakeCommonSerializer<long long int> (),
            ObjectVariantMapper::MakeCommonSerializer<unsigned char> (),
            ObjectVariantMapper::MakeCommonSerializer<unsigned short> (),
            ObjectVariantMapper::MakeCommonSerializer<unsigned int> (),
            ObjectVariantMapper::MakeCommonSerializer<unsigned long int> (),
            ObjectVariantMapper::MakeCommonSerializer<unsigned long long int> (),
            ObjectVariantMapper::MakeCommonSerializer<float> (),
            ObjectVariantMapper::MakeCommonSerializer<double> (),
            ObjectVariantMapper::MakeCommonSerializer<long double> (),
            ObjectVariantMapper::MakeCommonSerializer<filesystem::path> (),
            ObjectVariantMapper::MakeCommonSerializer<Date> (),
            ObjectVariantMapper::MakeCommonSerializer<DateTime> (),
            ObjectVariantMapper::MakeCommonSerializer<Time::OptionallyZonedDateTime> (),
            ObjectVariantMapper::MakeCommonSerializer<Time::ZoneNeutralDateTime> (),
            ObjectVariantMapper::MakeCommonSerializer<Duration> (),
            ObjectVariantMapper::MakeCommonSerializer<DurationSeconds> (),
            ObjectVariantMapper::MakeCommonSerializer<Common::GUID> (),
            ObjectVariantMapper::MakeCommonSerializer<InternetMediaType> (),
            ObjectVariantMapper::MakeCommonSerializer<IO::Network::InternetAddress> (),
            ObjectVariantMapper::MakeCommonSerializer<IO::Network::URI> (),
            ObjectVariantMapper::MakeCommonSerializer<Mapping<String, String>> (),
            ObjectVariantMapper::MakeCommonSerializer<Mapping<String, VariantValue>> (),
            ObjectVariantMapper::MakeCommonSerializer<String> (),
            ObjectVariantMapper::MakeCommonSerializer<TimeOfDay> (),
            ObjectVariantMapper::MakeCommonSerializer<Traversal::Range<Duration>> (),
            ObjectVariantMapper::MakeCommonSerializer<Traversal::Range<Date>> (),
            ObjectVariantMapper::MakeCommonSerializer<Traversal::DiscreteRange<Date>> (),
            ObjectVariantMapper::MakeCommonSerializer<Traversal::Range<DateTime>> (),
            ObjectVariantMapper::MakeCommonSerializer<VariantValue> (),

            ObjectVariantMapper::MakeCommonSerializer<optional<bool>> (),
            ObjectVariantMapper::MakeCommonSerializer<optional<signed char>> (),
            ObjectVariantMapper::MakeCommonSerializer<optional<short int>> (),
            ObjectVariantMapper::MakeCommonSerializer<optional<int>> (),
            ObjectVariantMapper::MakeCommonSerializer<optional<long int>> (),
            ObjectVariantMapper::MakeCommonSerializer<optional<long long int>> (),
            ObjectVariantMapper::MakeCommonSerializer<optional<unsigned char>> (),
            ObjectVariantMapper::MakeCommonSerializer<optional<unsigned short>> (),
            ObjectVariantMapper::MakeCommonSerializer<optional<unsigned int>> (),
            ObjectVariantMapper::MakeCommonSerializer<optional<unsigned long int>> (),
            ObjectVariantMapper::MakeCommonSerializer<optional<unsigned long long int>> (),
            ObjectVariantMapper::MakeCommonSerializer<optional<float>> (),
            ObjectVariantMapper::MakeCommonSerializer<optional<double>> (),
            ObjectVariantMapper::MakeCommonSerializer<optional<long double>> (),
            ObjectVariantMapper::MakeCommonSerializer<optional<filesystem::path>> (),
            ObjectVariantMapper::MakeCommonSerializer<optional<Date>> (),
            ObjectVariantMapper::MakeCommonSerializer<optional<DateTime>> (),
            ObjectVariantMapper::MakeCommonSerializer<optional<Duration>> (),
            ObjectVariantMapper::MakeCommonSerializer<optional<DurationSeconds>> (),
            ObjectVariantMapper::MakeCommonSerializer<optional<Common::GUID>> (),
            ObjectVariantMapper::MakeCommonSerializer<optional<InternetMediaType>> (),
            ObjectVariantMapper::MakeCommonSerializer<optional<IO::Network::InternetAddress>> (),
            ObjectVariantMapper::MakeCommonSerializer<optional<IO::Network::URI>> (),
            ObjectVariantMapper::MakeCommonSerializer<optional<Mapping<String, String>>> (),
            ObjectVariantMapper::MakeCommonSerializer<optional<Mapping<String, VariantValue>>> (),
            ObjectVariantMapper::MakeCommonSerializer<optional<String>> (),
            ObjectVariantMapper::MakeCommonSerializer<optional<TimeOfDay>> (),
            ObjectVariantMapper::MakeCommonSerializer<optional<Traversal::Range<Duration>>> (),
            ObjectVariantMapper::MakeCommonSerializer<optional<Traversal::Range<Date>>> (),
            ObjectVariantMapper::MakeCommonSerializer<optional<Traversal::DiscreteRange<Date>>> (),
            ObjectVariantMapper::MakeCommonSerializer<optional<Traversal::Range<DateTime>>> (),
            ObjectVariantMapper::MakeCommonSerializer<optional<VariantValue>> (),
        }};
        return sDefaults_;
    }
}

ObjectVariantMapper::ObjectVariantMapper ()
    : fTypeMappingRegistry_{GetDefaultTypeMappers_ ()}
{
}

void ObjectVariantMapper::Add (const TypeMappingDetails& s)
{
    fTypeMappingRegistry_.Add (s);
}

void ObjectVariantMapper::Add (const Traversal::Iterable<TypeMappingDetails>& s)
{
    s.Apply ([this] (const TypeMappingDetails& arg) { Add (arg); });
}

void ObjectVariantMapper::Add (const TypesRegistry& s)
{
    s.GetMappers ().Apply ([this] (const TypeMappingDetails& arg) { Add (arg); });
}

void ObjectVariantMapper::Add (const ObjectVariantMapper& s)
{
    Add (s.fTypeMappingRegistry_);
}

void ObjectVariantMapper::ResetToDefaultTypeRegistry ()
{
    fTypeMappingRegistry_ = GetDefaultTypeMappers_ ();
}

ObjectVariantMapper::TypeMappingDetails ObjectVariantMapper::Lookup_ (const type_index& forTypeInfo) const
{
    auto i = fTypeMappingRegistry_.Lookup (forTypeInfo);
    if constexpr (qStroika_Foundation_Debug_AssertionsChecked) {
        if (not i.has_value ()) {
            DbgTrace ("ObjectVariantMapper::Lookup_ (forTypeInfo = {}) - UnRegistered Type!"_f, forTypeInfo); // failure almost always meand forgot to add dependent type earlier
        }
    }
    Require (i.has_value ()); // if not present, this is a usage error - only use types which are registered
    return *i;
}

String ObjectVariantMapper::ToString () const
{
    Characters::StringBuilder sb;
    sb << "{"sv;
    sb << "type-map-registry: "sv << fTypeMappingRegistry_;
    sb << "}"sv;
    return sb;
}

//  https://github.com/SophistSolutions/Stroika/issues/1042 (STK-910)
template <>
ObjectVariantMapper::TypeMappingDetails ObjectVariantMapper::MakeCommonSerializer_ (const optional<IO::Network::CIDR>*)
{
    using T = IO::Network::CIDR;
    FromObjectMapperType<optional<T>> fromObjectMapper = [] (const ObjectVariantMapper& mapper, const optional<T>* fromObjOfTypeT) -> VariantValue {
        RequireNotNull (fromObjOfTypeT);
        if (fromObjOfTypeT->has_value ()) {
            return mapper.FromObject<T> (**fromObjOfTypeT);
        }
        else {
            return VariantValue{};
        }
    };
    ToObjectMapperType<optional<T>> toObjectMapper = [] (const ObjectVariantMapper& mapper, const VariantValue& d, optional<T>* intoObjOfTypeT) -> void {
        RequireNotNull (intoObjOfTypeT);
        if (d.GetType () == VariantValue::eNull) {
            *intoObjOfTypeT = nullopt;
        }
        else {
            // SEE https://github.com/SophistSolutions/Stroika/issues/1042 (STK-910)
            // fix here - I KNOW I have something there, but how to construct
            T tmp{IO::Network::V4::kLocalhost};
            mapper.ToObject<T> (d, &tmp);
            *intoObjOfTypeT = tmp;
        }
    };
    return TypeMappingDetails{fromObjectMapper, toObjectMapper, typeid (optional<T>)};
}
