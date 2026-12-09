/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#include <cstring>
#include <memory>

#include "Stroika/Foundation/Memory/BlockAllocated.h"

namespace Stroika::Foundation::DataExchange {

    /**
     *  What fRep_ points to: a TIRep_<T> (VariantValue.cpp) - T a BLOB, String, DateTime, Sequence<VariantValue> or Mapping<String, VariantValue>
     */
    struct VariantValue::IRep_ {
        virtual ~IRep_ () = default;
    };

    /*
     ********************************************************************************
     ********************************** VariantValue ********************************
     ********************************************************************************
     */

    inline VariantValue::VariantValue () noexcept
    {
    }
    inline VariantValue::VariantValue (nullptr_t) noexcept
        : VariantValue{}
    {
    }
    inline VariantValue::VariantValue (nullopt_t) noexcept
        : VariantValue{}
    {
    }
    template <same_as<bool> BOOL_T>
    inline VariantValue::VariantValue (BOOL_T val) noexcept
        : fType_{Type::eBoolean}
        , fBoolean_{val}
    {
    }
    template <floating_point FLOAT_T>
    inline VariantValue::VariantValue (FLOAT_T val) noexcept
        : fType_{Type::eFloat}
        , fFloat_{static_cast<FloatType> (val)}
    {
    }
    inline VariantValue::VariantValue (signed char val) noexcept
        : fType_{Type::eInteger}
        , fInteger_{val}
    {
    }
    inline VariantValue::VariantValue (short int val) noexcept
        : fType_{Type::eInteger}
        , fInteger_{val}
    {
    }
    inline VariantValue::VariantValue (int val) noexcept
        : fType_{Type::eInteger}
        , fInteger_{val}
    {
    }
    inline VariantValue::VariantValue (long int val) noexcept
        : fType_{Type::eInteger}
        , fInteger_{val}
    {
    }
    inline VariantValue::VariantValue (long long int val) noexcept
        : fType_{Type::eInteger}
        , fInteger_{val}
    {
    }
    inline VariantValue::VariantValue (unsigned char val) noexcept
        : fType_{Type::eUnsignedInteger}
        , fUnsignedInteger_{val}
    {
    }
    inline VariantValue::VariantValue (unsigned short int val) noexcept
        : fType_{Type::eUnsignedInteger}
        , fUnsignedInteger_{val}
    {
    }
    inline VariantValue::VariantValue (unsigned int val) noexcept
        : fType_{Type::eUnsignedInteger}
        , fUnsignedInteger_{val}
    {
    }
    inline VariantValue::VariantValue (unsigned long int val) noexcept
        : fType_{Type::eUnsignedInteger}
        , fUnsignedInteger_{val}
    {
    }
    inline VariantValue::VariantValue (unsigned long long int val) noexcept
        : fType_{Type::eUnsignedInteger}
        , fUnsignedInteger_{val}
    {
    }
    inline VariantValue::VariantValue (const Date& val) noexcept
        : fType_{Type::eDate}
        , fDate_{val}
    {
    }
    inline VariantValue::VariantValue (const VariantValue& src) noexcept
    {
        CopyFrom_ (src);
    }
    inline VariantValue::VariantValue (VariantValue&& src) noexcept
    {
        MoveFrom_ (move (src));
    }
    inline VariantValue::~VariantValue ()
    {
        Destroy_ ();
    }
    inline VariantValue& VariantValue::operator= (VariantValue&& rhs) noexcept
    {
        if (this != &rhs) [[likely]] {
            Destroy_ ();
            MoveFrom_ (move (rhs));
        }
        return *this;
    }
    inline VariantValue& VariantValue::operator= (const VariantValue& rhs) noexcept
    {
        if (this != &rhs) [[likely]] {
            // rhs's value taken before Destroy_, which may let go of what holds rhs (an element of this's array or map)
            const Type t = rhs.fType_;
            if (IsShared_ (t)) {
                shared_ptr<IRep_> rep = rhs.fRep_;
                Destroy_ ();
                construct_at (&fRep_, move (rep));
            }
            else {
                byte value[kInlineSize_];
                memcpy (value, rhs.fInlineBytes_, kInlineSize_);
                Destroy_ ();
                memcpy (fInlineBytes_, value, kInlineSize_);
            }
            fType_ = t;
        }
        return *this;
    }
    constexpr bool VariantValue::IsShared_ (Type t) noexcept
    {
        constexpr auto bit     = [] (Type t) { return 1u << static_cast<unsigned int> (t); };
        constexpr auto kShared = bit (Type::eBLOB) | bit (Type::eString) | bit (Type::eDateTime) | bit (Type::eArray) | bit (Type::eMap);
        static_assert (sizeof (bool) <= kInlineSize_ and sizeof (UnsignedIntegerType) <= kInlineSize_ and sizeof (Date) <= kInlineSize_);
        static_assert (is_trivially_copyable_v<Date> and is_trivially_destructible_v<Date>); // so copied as bytes, and never destroyed
        return (kShared & bit (t)) != 0;
    }
    inline void VariantValue::CopyFrom_ (const VariantValue& src) noexcept
    {
        Require (fType_ == Type::eNull);
        if (IsShared_ (src.fType_)) {
            construct_at (&fRep_, src.fRep_);
        }
        else {
            memcpy (fInlineBytes_, src.fInlineBytes_, kInlineSize_); // null too: its bytes are never read
        }
        fType_ = src.fType_;
    }
    inline void VariantValue::MoveFrom_ (VariantValue&& src) noexcept
    {
        Require (fType_ == Type::eNull);
        if (IsShared_ (src.fType_)) {
            construct_at (&fRep_, move (src.fRep_));
            destroy_at (&src.fRep_);
        }
        else {
            memcpy (fInlineBytes_, src.fInlineBytes_, kInlineSize_);
        }
        fType_     = src.fType_;
        src.fType_ = Type::eNull;
    }
    inline void VariantValue::Destroy_ () noexcept
    {
        if (IsShared_ (fType_)) {
            destroy_at (&fRep_);
        }
        fType_ = Type::eNull;
    }
    inline VariantValue::VariantValue (const vector<VariantValue>& val)
        : VariantValue{Sequence<VariantValue> (val)}
    {
    }
    template <Characters::IConvertibleToString STRINGISH_T>
    inline VariantValue::VariantValue (STRINGISH_T&& val)
        requires (not same_as<remove_cvref_t<STRINGISH_T>, String>)
        : VariantValue{String{forward<STRINGISH_T> (val)}}
    {
    }
    template <typename T>
    inline VariantValue VariantValue::FromOptional (const optional<T>& o)
        requires (constructible_from<VariantValue, const T&>)
    {
        return o.has_value () ? VariantValue{*o} : VariantValue{};
    }
    template <typename T>
    inline VariantValue& VariantValue::operator= (T&& val)
        requires (requires (T x) { VariantValue{x}; })
    {
        *this = VariantValue{forward<T> (val)};
        return *this;
    }
    inline VariantValue::Type VariantValue::GetType () const
    {
        return fType_;
    }
    inline bool VariantValue::IsNull () const
    {
        return fType_ == Type::eNull;
    }
    inline VariantValue::operator bool () const
    {
        return fType_ != Type::eNull;
    }
    template <typename RETURNTYPE>
    inline RETURNTYPE VariantValue::As () const
        requires (Private_::IVariantValueAsBasic_<RETURNTYPE> or
                  (Common::IOptional<RETURNTYPE> and Private_::IVariantValueAsBasic_<Common::ExtractValueType_t<RETURNTYPE>>))
    {
        if constexpr (same_as<RETURNTYPE, bool>) {
            return this->AsBool_ ();
        }
        else if constexpr (same_as<RETURNTYPE, Memory::BLOB>) {
            return this->AsBLOB_ ();
        }
        else if constexpr (signed_integral<RETURNTYPE>) {
            return static_cast<RETURNTYPE> (this->AsInteger_ ());
        }
        else if constexpr (unsigned_integral<RETURNTYPE>) {
            return static_cast<RETURNTYPE> (this->AsUnsignedInteger_ ());
        }
        else if constexpr (floating_point<RETURNTYPE>) {
            return static_cast<RETURNTYPE> (this->AsFloatType_ ());
        }
        else if constexpr (same_as<RETURNTYPE, Time::Date>) {
            return this->AsDate_ ();
        }
        else if constexpr (same_as<RETURNTYPE, Time::DateTime>) {
            return this->AsDateTime_ ();
        }
        else if constexpr (same_as<RETURNTYPE, wstring>) {
            return this->AsString_ ().As<wstring> ();
        }
        else if constexpr (same_as<RETURNTYPE, String>) {
            return this->AsString_ ();
        }
        else if constexpr (same_as<RETURNTYPE, Mapping<String, VariantValue>>) {
            return this->AsMapping_ ();
        }
        else if constexpr (same_as<RETURNTYPE, Sequence<VariantValue>>) {
            return this->AsSequence_ ();
        }
        else if constexpr (same_as<RETURNTYPE, map<wstring, VariantValue>>) {
            return this->AsMapping_ ().Map<map<wstring, VariantValue>> (
                [] (auto v) -> pair<wstring, VariantValue> { return {v.fKey.template As<wstring> (), v.fValue}; });
        }
        else if constexpr (same_as<RETURNTYPE, vector<VariantValue>>) {
            return this->AsSequence_ ().As<vector<VariantValue>> ();
        }
#if qStroika_HasComponent_boost
        else if constexpr (same_as<RETURNTYPE, boost::json::value>) {
            return this->AsBoostJSONValue_ ();
        }
#endif
        else if constexpr (Common::IOptional<RETURNTYPE>) {
            if (this->empty ()) {
                return nullopt;
            }
            else {
                return this->As<typename RETURNTYPE::value_type> ();
            }
        }
    }
    inline weak_ordering VariantValue::operator<=> (const VariantValue& rhs) const
    {
        return ThreeWayComparer{}(*this, rhs);
    }
    inline bool VariantValue::operator== (const VariantValue& rhs) const
    {
        Ensure (EqualsComparer{}(*this, rhs) == (ThreeWayComparer{}(*this, rhs) == 0)); // These must return the same answer
        return EqualsComparer{}(*this, rhs);
    }

}

namespace Stroika::Foundation::DataExchange {
    Common::StroikaNaming EnumNamingRule (VariantValue::Type);
}
