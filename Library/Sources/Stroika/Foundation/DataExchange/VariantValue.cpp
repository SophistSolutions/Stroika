/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#include "Stroika/Foundation/Characters/Number.h"
#include "Stroika/Foundation/StroikaPreComp.h"

#include "Stroika/Foundation/Characters/Format.h"
#include "Stroika/Foundation/Characters/ToString.h"
#include "Stroika/Foundation/Containers/Concrete/Mapping_HashTable.h"
#include "Stroika/Foundation/Cryptography/Encoding/Algorithm/Base64.h"
#include "Stroika/Foundation/DataExchange/BadFormatException.h"
#include "Stroika/Foundation/Debug/Cast.h"
#include "Stroika/Foundation/Math/Common.h"
#include "Stroika/Foundation/Memory/BlockAllocated.h"

#include "VariantValue.h"

using namespace Stroika::Foundation;
using namespace Characters::Literals;
using namespace Stroika::Foundation::DataExchange;

using Memory::MakeSharedPtr;

// Set to 1 to turn on aggressive noisy DbgTrace in this module
#define USE_NOISY_TRACE_IN_THIS_MODULE_ 0

// see Satisfies Concepts:
static_assert (regular<VariantValue>);

namespace {
    // Mimic private class values - but cannot reference directly cuz private and this isn't part of the class
    using IntegerType_         = long long int;
    using UnsignedIntegerType_ = unsigned long long int;
    using FloatType_           = long double;
}

template <typename T>
struct VariantValue::TIRep_ final : VariantValue::IRep_, public Memory::UseBlockAllocationIfAppropriate<TIRep_<T>> {
    template <typename FWD>
    inline TIRep_ (FWD&& v)
        : fVal{forward<FWD> (v)}
    {
    }
    T fVal;
};

/*
 ********************************************************************************
 ******************************** VariantValue **********************************
 ********************************************************************************
 */

template <typename T>
inline const T& VariantValue::Shared_ () const
{
    if constexpr (same_as<T, Memory::BLOB>) {
        Require (fType_ == Type::eBLOB);
    }
    else if constexpr (same_as<T, String>) {
        Require (fType_ == Type::eString);
    }
    else if constexpr (same_as<T, DateTime>) {
        Require (fType_ == Type::eDateTime);
    }
    else if constexpr (same_as<T, Sequence<VariantValue>>) {
        Require (fType_ == Type::eArray);
    }
    else {
        static_assert (same_as<T, Mapping<String, VariantValue>>);
        Require (fType_ == Type::eMap);
    }
    auto v = Debug::UncheckedDynamicCast<const TIRep_<T>*> (fRep_.get ());
    AssertNotNull (v);
    return v->fVal;
}

VariantValue::VariantValue (const Memory::BLOB& val)
    : fType_{Type::eBLOB}
    , fRep_{MakeSharedPtr<TIRep_<Memory::BLOB>> (val)}
{
}

VariantValue::VariantValue (signed char val)
    : fType_{Type::eInteger}
    , fInteger_{val}
{
}

VariantValue::VariantValue (short int val)
    : fType_{Type::eInteger}
    , fInteger_{val}
{
}

VariantValue::VariantValue (int val)
    : fType_{Type::eInteger}
    , fInteger_{val}
{
}

VariantValue::VariantValue (long int val)
    : fType_{Type::eInteger}
    , fInteger_{val}
{
}

VariantValue::VariantValue (long long int val)
    : fType_{Type::eInteger}
    , fInteger_{val}
{
}

VariantValue::VariantValue (unsigned char val)
    : fType_{Type::eUnsignedInteger}
    , fUnsignedInteger_{val}
{
}

VariantValue::VariantValue (unsigned short int val)
    : fType_{Type::eUnsignedInteger}
    , fUnsignedInteger_{val}
{
}

VariantValue::VariantValue (unsigned int val)
    : fType_{Type::eUnsignedInteger}
    , fUnsignedInteger_{val}
{
}

VariantValue::VariantValue (unsigned long int val)
    : fType_{Type::eUnsignedInteger}
    , fUnsignedInteger_{val}
{
}

VariantValue::VariantValue (unsigned long long int val)
    : fType_{Type::eUnsignedInteger}
    , fUnsignedInteger_{val}
{
}

VariantValue::VariantValue (float val)
    : VariantValue{static_cast<FloatType_> (val)}
{
}

VariantValue::VariantValue (double val)
    : VariantValue{static_cast<FloatType_> (val)}
{
}

VariantValue::VariantValue (long double val)
    : fType_{Type::eFloat}
{
    const FloatType_ f = val;
    memcpy (fInlineBytes_, &f, sizeof (f));
}

VariantValue::FloatType_ VariantValue::Float_ () const
{
    Require (fType_ == Type::eFloat);
    FloatType_ f;
    memcpy (&f, fInlineBytes_, sizeof (f));
    return f;
}

VariantValue::VariantValue (const Date& val)
    : fType_{Type::eDate}
    , fDate_{val}
{
}

VariantValue::VariantValue (const DateTime& val)
    : fType_{Type::eDateTime}
    , fRep_{MakeSharedPtr<TIRep_<DateTime>> (val)}
{
}

VariantValue::VariantValue (const String& val)
    : fType_{Type::eString}
    , fRep_{MakeSharedPtr<TIRep_<String>> (val)}
{
}

VariantValue::VariantValue (const map<wstring, VariantValue>& val)
    : fType_{Type::eMap}
    , fRep_{MakeSharedPtr<TIRep_<Mapping<String, VariantValue>>> (Mapping<String, VariantValue>{val})}
{
}

VariantValue::VariantValue (const Mapping<String, VariantValue>& val)
    : fType_{Type::eMap}
    , fRep_{MakeSharedPtr<TIRep_<Mapping<String, VariantValue>>> (val)}
{
}

VariantValue::VariantValue (Mapping<String, VariantValue>&& val)
    : fType_{Type::eMap}
    , fRep_{MakeSharedPtr<TIRep_<Mapping<String, VariantValue>>> (move (val))}
{
}

VariantValue::VariantValue (Sequence<VariantValue>&& val)
    : fType_{Type::eArray}
    , fRep_{MakeSharedPtr<TIRep_<Sequence<VariantValue>>> (move (val))}
{
}

VariantValue::VariantValue (const Sequence<VariantValue>& val)
    : fType_{Type::eArray}
    , fRep_{MakeSharedPtr<TIRep_<Sequence<VariantValue>>> (val)}
{
}

VariantValue::VariantValue (const Traversal::Iterable<VariantValue>& val)
    : fType_{Type::eArray}
    , fRep_{MakeSharedPtr<TIRep_<Sequence<VariantValue>>> (Sequence<VariantValue> (val))}
{
}

#if qStroika_HasComponent_boost
namespace {
    inline auto mk_ (const boost::json::value& val) -> VariantValue
    {
        using namespace boost;
        switch (val.kind ()) {
            case json::kind::null:
                return VariantValue{};
                break;
            case json::kind::bool_:
                return val.as_bool ();
                break;
            case json::kind::double_:
                return val.as_double ();
                break;
            case json::kind::int64:
                return val.as_int64 ();
                break;
            case json::kind::uint64:
                return val.as_uint64 ();
                break;
            case json::kind::string: {
                const json::string& bs = val.as_string (); // boost::json::string documents it represents a string as a series of UTF-8 characters
                return String::FromUTF8 (span{bs});
            } break;
            case json::kind::array: {
                const auto& a = val.as_array ();
                std::vector<VariantValue> r; // performance tweak, add in STL, avoiding virtual calls for each add, and then move to Stroika Sequence
                r.reserve (a.size ());
                for (const boost::json::value& i : a) {
                    r.emplace_back (mk_ (i));
                }
                return VariantValue{Containers::Concrete::Sequence_stdvector<VariantValue>{std::move (r)}};
            } break;
            case json::kind::object: {
                const auto& o = val.as_object ();
                Containers::Concrete::Mapping_HashTable<String, VariantValue>::DEFAULT_HASHTABLE<> r; // performance tweak, add in STL, avoiding virtual calls for each add, and then move to Stroika mapping
                for (const auto& i : o) {
                    r.insert ({String::FromUTF8 (span{i.key ()}), mk_ (i.value ())});
                }
                return VariantValue{Containers::Concrete::Mapping_HashTable<String, VariantValue>{std::move (r)}};
            } break;
            default:
                AssertNotReached ();
                return VariantValue{};
        }
    }
}
VariantValue::VariantValue (const boost::json::value& val)
    : VariantValue{mk_ (val)}
{
}
#endif

bool VariantValue::empty () const
{
    switch (fType_) {
        case Type::eNull: {
            return true;
        }
        case Type::eBoolean:
        case Type::eInteger:
        case Type::eUnsignedInteger: {
            return false; // cannot be empty
        }
        case Type::eBLOB: {
            return Shared_<Memory::BLOB> ().empty ();
        }
        case Type::eFloat: {
            return isnan (Float_ ());
        }
        case Type::eDate: {
            return false; // cannot be empty (a change since Stroika v2.1d11 - used to be v->fVal.empty ())
        }
        case Type::eDateTime: {
            return false; // cannot be empty (a change since Stroika v2.1d11 - used to be v->fVal.empty ())
        }
        case Type::eString: {
            return Shared_<String> ().empty ();
        }
        case Type::eMap: {
            return Shared_<Mapping<String, VariantValue>> ().empty ();
        }
        case Type::eArray: {
            return Shared_<Sequence<VariantValue>> ().empty ();
        }
        default: {
            return As<String> ().empty ();
        }
    }
}

String VariantValue::ToString () const
{
    return As<String> ();
}

bool VariantValue::AsBool_ () const
{
    switch (fType_) {
        case Type::eNull: {
            return false;
        }
        case Type::eBoolean: {
            return fBoolean_;
        }
        case Type::eString: {
            return Shared_<String> () == "true"sv; // no need to worry about case etc - cuz XML-Schema  xs:boolean is case-sensitive
        }
        case Type::eInteger: {
            return fInteger_ != 0;
        }
        case Type::eUnsignedInteger: {
            return fUnsignedInteger_ != 0;
        }
        default: {
            if constexpr (USE_NOISY_TRACE_IN_THIS_MODULE_) {
                DbgTrace ("failed coerce-to-bool: type={}, value={}"_f, fType_, *this);
            }
            Execution::Throw (DataExchange::BadFormatException{"Cannot coerce VariantValue to bool"sv});
        }
    }
}

bool VariantValue::IsConvertibleTo (Type to) const
{
    if (GetType () == to) [[likely]] {
        return true; // performance tweak
    }
    try {
        Debug::TraceContextSuppressor suppressTraceInThisBlock;
        (void)ConvertTo (to);
        return true;
    }
    catch (...) {
        return false;
    }
}

VariantValue VariantValue::ConvertTo (Type to) const
{
    if (GetType () == to) [[likely]] {
        return *this; // performance tweak
    }
    static const DataExchange::BadFormatException kCannotCoerce2Null_{"Cannot coerce VariantValue to null"sv};
    switch (to) {
        case Type::eNull:
            // Only null (caught above) can translate to null...
            Execution::Throw (kCannotCoerce2Null_);
        case Type::eBLOB:
            return As<Memory::BLOB> ();
        case Type::eBoolean:
            return As<bool> ();
        case Type::eInteger:
            return As<int> ();
        case Type::eUnsignedInteger:
            return As<unsigned int> ();
        case Type::eFloat:
            return As<FloatType_> ();
        case Type::eDate:
            return As<Time::Date> ();
        case Type::eDateTime:
            return As<Time::DateTime> ();
        case Type::eString:
            return As<String> ();
        case Type::eArray:
            return VariantValue{As<Sequence<VariantValue>> ()};
        case Type::eMap:
            return VariantValue{As<Mapping<String, VariantValue>> ()};
    }
    static const DataExchange::BadFormatException kCannotCoerce2ThatType_{"Cannot coerce VariantValue to that type"sv};
    Execution::Throw (kCannotCoerce2ThatType_);
}

VariantValue VariantValue::Normalize () const
{
    using KVPT = Common::KeyValuePair<String, VariantValue>;
    switch (GetType ()) {
        case Type::eNull:
            return *this;
        case Type::eBLOB:
            return ConvertTo (Type::eString);
        case Type::eBoolean:
            return *this;
        case Type::eInteger:
            return ConvertTo (Type::eFloat);
        case Type::eUnsignedInteger:
            return ConvertTo (Type::eFloat);
        case Type::eFloat: {
            // tricky case - nans and infs must be converted to strings, because they cannot be emitted in JSON as 'numbers'
            // and so when are read back, they are read back as strings.
            FloatType_ f = As<FloatType_> ();
            if (std::isnan (f) or std::isinf (f)) {
                return Characters::ToString (f);
            }
            return *this;
        }
        case Type::eDate:
            return ConvertTo (Type::eString);
        case Type::eDateTime:
            return ConvertTo (Type::eString);
        case Type::eString:
            return *this;
        case Type::eArray:
            // must recursively normalize all sub-elements
            return VariantValue{
                As<Sequence<VariantValue>> ().Map<Sequence<VariantValue>> ([] (const VariantValue& v) { return v.Normalize (); })};
        case Type::eMap:
            // must recursively normalize all sub-elements, but also produce a sorted-map
            return VariantValue{As<Mapping<String, VariantValue>> ().Map<Containers::SortedMapping<String, VariantValue>> (
                [] (const KVPT& kvp) { return KVPT{kvp.fKey, kvp.fValue.Normalize ()}; })};
        default:
            AssertNotReached ();
            return nullptr;
    }
}

Memory::BLOB VariantValue::AsBLOB_ () const
{
    switch (fType_) {
        case Type::eNull: {
            return Memory::BLOB{};
        }
        case Type::eBLOB: {
            return Shared_<Memory::BLOB> ();
        }
        default: {
            return Cryptography::Encoding::Algorithm::Base64::Decode (As<String> ());
        }
    }
}

VariantValue::IntegerType_ VariantValue::AsInteger_ () const
{
    switch (fType_) {
        case Type::eNull: {
            return 0;
        }
        case Type::eBoolean: {
            return fBoolean_;
        }
        case Type::eFloat: {
            return Math::Round<VariantValue::IntegerType_> (Float_ ());
        }
        case Type::eInteger: {
            return fInteger_;
        }
        case Type::eUnsignedInteger: {
            return fUnsignedInteger_;
        }
        case Type::eString: {
            return Characters::Number::ParseQuietly<IntegerType_> (Shared_<String> ()).value_or (0);
        }
        default: {
            if constexpr (USE_NOISY_TRACE_IN_THIS_MODULE_) {
                DbgTrace ("failed coerce-to-int: type={}, value={}"_f, fType_, *this);
            }
            Execution::Throw (DataExchange::BadFormatException{"Cannot coerce VariantValue to integer"sv});
        }
    }
}

VariantValue::UnsignedIntegerType_ VariantValue::AsUnsignedInteger_ () const
{
    switch (fType_) {
        case Type::eNull: {
            return 0;
        }
        case Type::eFloat: {
            return Math::Round<VariantValue::UnsignedIntegerType_> (Float_ ());
        }
        case Type::eInteger: {
            return fInteger_;
        }
        case Type::eUnsignedInteger: {
            return fUnsignedInteger_;
        }
        case Type::eString: {
            // not sure this is right for high order bit set for unsigned long long?
            // --LGP 2013-08-25
            return Characters::Number::ParseQuietly<UnsignedIntegerType_> (Shared_<String> ()).value_or (0);
        }
        default: {
            if constexpr (USE_NOISY_TRACE_IN_THIS_MODULE_) {
                DbgTrace ("failed coerce-to-uint: type={}, value={}"_f, fType_, *this);
            }
            Execution::Throw (DataExchange::BadFormatException{"Cannot coerce VariantValue to unsigned integer"sv});
        }
    }
}

VariantValue::FloatType_ VariantValue::AsFloatType_ () const
{
    switch (fType_) {
        case Type::eNull: {
            return Math::nan<FloatType_> ();
        }
        case Type::eInteger: {
            return static_cast<FloatType_> (fInteger_);
        }
        case Type::eUnsignedInteger: {
            return static_cast<FloatType_> (fUnsignedInteger_);
        }
        case Type::eFloat: {
            return Float_ ();
        }
        case Type::eString: {
            // NB. this may return NAN if string not a well-formed number (including empty string case)
            return Characters::Number::ParseQuietly<FloatType_> (Shared_<String> ()).value_or (NAN);
        }
        default: {
            if constexpr (USE_NOISY_TRACE_IN_THIS_MODULE_) {
                DbgTrace ("failed coerce-to-float: type={}, value={}"_f, fType_, *this);
            }
            Execution::Throw (DataExchange::BadFormatException{"Cannot coerce VariantValue to float"sv});
        }
    }
}

Date VariantValue::AsDate_ () const
{
    switch (fType_) {
        case Type::eNull: {
            Execution::Throw (Date::FormatException::kThe); // until Stroika v2.1d11 this returned Date{}, but no nonger support empty Date objects
        }
        case Type::eDate: {
            return fDate_;
        }
        case Type::eDateTime: {
            return Shared_<DateTime> ().GetDate ();
        }
        case Type::eString: {
            return Date::Parse (Shared_<String> (), Date::kISO8601Format);
        }
        default: {
            if constexpr (USE_NOISY_TRACE_IN_THIS_MODULE_) {
                DbgTrace ("failed coerce-to-date: type={}, value={}"_f, fType_, *this);
            }
            Execution::Throw (DataExchange::BadFormatException{"Cannot coerce VariantValue to date"sv});
        }
    }
}

DateTime VariantValue::AsDateTime_ () const
{
    switch (fType_) {
        case Type::eNull: {
            Execution::Throw (DateTime::FormatException::kThe); // until Stroika v2.1d11 this returned DateTime{}, but no longer support empty DateTime objects
        }
        case Type::eDate: {
            return DateTime{fDate_, nullopt, Time::Timezone::kLocalTime}; // a date alone, naming no zone: read in local time, as Parse reads one
        }
        case Type::eDateTime: {
            return Shared_<DateTime> ();
        }
        case Type::eString: {
            return DateTime::Parse (Shared_<String> (), DateTime::kISO8601Format);
        }
        default: {
            if constexpr (USE_NOISY_TRACE_IN_THIS_MODULE_) {
                DbgTrace ("failed coerce-to-datetime: type={}, value={}"_f, fType_, *this);
            }
            Execution::Throw (DataExchange::BadFormatException{"Cannot coerce VariantValue to date-time"sv});
        }
    }
}

#if qStroika_HasComponent_boost
boost::json::value VariantValue::AsBoostJSONValue_ () const
{
    using namespace boost;
    switch (fType_) {
        case Type::eNull: {
            return json::value{nullptr};
        }
        case Type::eBoolean: {
            return fBoolean_;
        }
        case Type::eString: {
            // I think boost uses / expects UTF8?
            return Shared_<String> ().AsUTF8<string> ().c_str ();
        }
        case Type::eInteger: {
            return fInteger_;
        }
        case Type::eUnsignedInteger: {
            return fUnsignedInteger_;
        }
        case Type::eFloat: {
            return static_cast<double> (Float_ ());
        }
        case Type::eBLOB:
        case Type::eDate:
        case Type::eDateTime: {
            // not a boost::json type, so convert to string
            return As<String> ().AsASCII ().c_str ();
        }
        case Type::eArray: {
            const Sequence<VariantValue>& srcArray = Shared_<Sequence<VariantValue>> ();
            json::array                   result;
            result.reserve (srcArray.size ());
            for (const auto& i : srcArray) {
                result.push_back (i.As<json::value> ());
            }
            return result;
        }
        case Type::eMap: {
            json::object result;
            for (const auto& i : Shared_<Mapping<String, VariantValue>> ()) {
                result.insert (json::key_value_pair{i.fKey.As<String> ().AsUTF8<string> ().c_str (), i.fValue.As<json::value> ()});
            }
            return result;
        }
        default:
            AssertNotReached ();
            return json::value{nullptr};
    }
}
#endif

String VariantValue::AsString_ () const
{
    switch (fType_) {
        case Type::eNull: {
            return String{};
        }
        case Type::eBoolean: {
            return fBoolean_ ? "true"sv : "false"sv;
        }
        case Type::eBLOB: {
            // base64 on one line, as RFC 4648 (section 3.1) has it unless a format says otherwise - JSON, for one, does not
            using namespace Cryptography::Encoding::Algorithm;
            return String{Base64::Encode (Shared_<Memory::BLOB> (), Base64::Options{.fLineBreak = Base64::LineBreak::eNone_LB})};
        }
        case Type::eInteger: {
            return "{}"_f(fInteger_);
        }
        case Type::eUnsignedInteger: {
            // Note - unsigned numbers converted to DECIMAL still as text representation
            return "{}"_f(fUnsignedInteger_);
        }
        case Type::eFloat: {
            using namespace Characters;
            return Characters::ToString (Float_ (), Number::FloatToStringOptions::kRoundTrip);
        }
        case Type::eDate: {
            return fDate_.Format (Date::kISO8601Format);
        }
        case Type::eDateTime: {
            return Shared_<DateTime> ().Format (DateTime::kISO8601Format);
        }
        case Type::eString: {
            return Shared_<String> ();
        }
        case Type::eArray: {
            const Sequence<VariantValue>& a = Shared_<Sequence<VariantValue>> ();
            Characters::StringBuilder     tmp;
            tmp << "["sv;
            for (auto i = a.begin (); i != a.end (); ++i) {
                if (i != a.begin ()) {
                    tmp << ", "sv;
                }
                tmp << i->As<String> ();
            }
            tmp << "]"sv;
            return tmp;
        }
        case Type::eMap: {
            const Mapping<String, VariantValue>& m = Shared_<Mapping<String, VariantValue>> ();
            Characters::StringBuilder            tmp;
            tmp << "{"sv;
            for (auto i = m.begin (); i != m.end (); ++i) {
                if (i != m.begin ()) {
                    tmp << ", ";
                }
                tmp << i->fKey << " -> "sv << i->fValue.As<String> ();
            }
            tmp << "}"sv;
            return tmp;
        }
        default: {
            AssertNotReached (); // That was all types enumerated, and all types convertable to string
            return String{};
        }
    }
}

Mapping<String, VariantValue> VariantValue::AsMapping_ () const
{
    switch (fType_) {
        case Type::eNull: {
            return Mapping<String, VariantValue>{};
        }
        case Type::eMap: {
            return Shared_<Mapping<String, VariantValue>> ();
        }
        default: {
            Execution::Throw (DataExchange::BadFormatException{"Cannot coerce VariantValue of type {} to map"_f(fType_)});
        }
    }
}

Sequence<VariantValue> VariantValue::AsSequence_ () const
{
    switch (fType_) {
        case Type::eNull: {
            return Sequence<VariantValue>{};
        }
        case Type::eArray: {
            return Shared_<Sequence<VariantValue>> ();
        }
        default: {
            Execution::Throw (DataExchange::BadFormatException{"Cannot coerce VariantValue of type {} to array"_f(fType_)});
        }
    }
}

/*
 ********************************************************************************
 ***************** DataExchange::VariantValue::EqualsComparer *******************
 ********************************************************************************
 */

bool Stroika::Foundation::DataExchange::VariantValue::EqualsComparer::operator() (const VariantValue& lhs, const VariantValue& rhs) const
{
    VariantValue       ln = lhs.Normalize ();
    VariantValue       rn = rhs.Normalize ();
    VariantValue::Type lt = ln.GetType ();
    VariantValue::Type rt = rn.GetType ();
    if (lt != rt) {
        return false;
    }
    switch (lt) {
        case VariantValue::eNull:
            return true;
        case VariantValue::eBoolean:
            return ln.As<bool> () == rn.As<bool> ();
        case VariantValue::eFloat:
            return Math::NearlyEquals (ln.As<FloatType_> (), rn.As<FloatType_> ());
        case VariantValue::eString:
            return ln.As<String> () == rn.As<String> ();
        case VariantValue::eArray: {
            // same iff all elts same (after normalizing sub-elts above)
            return ln.As<Sequence<VariantValue>> () == rn.As<Sequence<VariantValue>> ();
        }
        case VariantValue::eMap: {
            // same iff all elts same (importantly after normalizing which sorts)
            return ln.As<Mapping<String, VariantValue>> () == rn.As<Mapping<String, VariantValue>> ();
        }
        case VariantValue::eBLOB:
        case VariantValue::eInteger:
        case VariantValue::eUnsignedInteger:
        case VariantValue::eDate:
        case VariantValue::eDateTime:
            AssertNotReached (); // cuz normalized
        default:
            AssertNotReached ();
            return false;
    }
}

/*
 ********************************************************************************
 ************************* VariantValue::ThreeWayComparer ***********************
 ********************************************************************************
 */

weak_ordering VariantValue::ThreeWayComparer::operator() (const VariantValue& lhs, const VariantValue& rhs) const
{
    VariantValue       ln = lhs.Normalize ();
    VariantValue       rn = rhs.Normalize ();
    VariantValue::Type lt = ln.GetType ();
    VariantValue::Type rt = rn.GetType ();
    if (lt != rt) {
        return lt <=> rt; // no obvious sort order, so just use numeric type value
    }
    switch (lt) {
        case VariantValue::eNull:
            return weak_ordering::equivalent;
        case VariantValue::eBoolean:
            return ln.As<bool> () <=> rn.As<bool> ();
        case VariantValue::eFloat: {
            // explicit test so we can do NearlyEquals()
            FloatType_ l = ln.As<FloatType_> ();
            FloatType_ r = rn.As<FloatType_> ();
            if (Math::NearlyEquals (l, r)) {
                return weak_ordering::equivalent;
            }
            else if (l < r) {
                return weak_ordering::less;
            }
            else {
                return weak_ordering::greater;
            }
        }
        case VariantValue::eString:
            return ln.As<String> () <=> rn.As<String> ();
        case VariantValue::eArray: {
            // same iff all elts same (after normalizing sub-elts above)
            return ln.As<Sequence<VariantValue>> () <=> rn.As<Sequence<VariantValue>> ();
        }
        case VariantValue::eMap: {
            //https://github.com/SophistSolutions/Stroika/issues/1117 (STK-985)
            //
            // same iff all elts same (importantly after normalizing which sorts)
            // @todo find way to make this compare work, but for now, just hack and re-create sorted mapping
            // Maybe add 'virtual' rep method on Mapping - AsSorted - and then say
            // As<SortedMapping<...>> on the mapping that comes back from VariantValue.
            // Or add that same 'feature' just in VariantValue - with flag when creating with SortedMapping (maybe additional 'type')
            // and logic privately in here so you dont need to worry outside.
            if (false) {
                //return ln.As<Mapping<String, VariantValue>> () <=> rn.As<Mapping<String, VariantValue>> ();
            }
            else {
                using SMT = Containers::SortedMapping<String, VariantValue>;
                return SMT{ln.As<Mapping<String, VariantValue>> ()} <=> SMT{rn.As<Mapping<String, VariantValue>> ()};
            }
        }
        case VariantValue::eBLOB:
        case VariantValue::eInteger:
        case VariantValue::eUnsignedInteger:
        case VariantValue::eDate:
        case VariantValue::eDateTime:
            AssertNotReached (); // cuz normalized
        default:
            AssertNotReached ();
            return weak_ordering::equivalent;
    }
}
