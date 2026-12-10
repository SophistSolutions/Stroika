/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#include "Stroika/Foundation/StroikaPreComp.h"

#include <cmath>
#include <compare>
#include <limits>
#include <utility>

#include "Stroika/Foundation/Characters/StringBuilder.h"
#include "Stroika/Foundation/Characters/ToString.h"

#include "Filter.h"

using namespace Stroika::Foundation;
using namespace Stroika::Foundation::Characters;

using namespace Database;
using namespace Database::Document;
using namespace Database::Document::FilterElements;

using Database::Document::Private_::AsStored;

namespace {
    // The kinds of value a comparison tells apart: a field matches only a value of its own kind
    enum class Kind_ {
        eNumber,
        eText,
        eNull,
        eBool,
        eOther // an array, a map or a BLOB
    };
    Kind_ KindOf_ (const VariantValue& v)
    {
        switch (v.GetType ()) {
            case VariantValue::eInteger:
            case VariantValue::eUnsignedInteger:
            case VariantValue::eFloat:
                return Kind_::eNumber;
            case VariantValue::eString:
            case VariantValue::eDate:
            case VariantValue::eDateTime:
                return Kind_::eText;
            case VariantValue::eNull:
                return Kind_::eNull;
            case VariantValue::eBoolean:
                return Kind_::eBool;
            default:
                return Kind_::eOther;
        }
    }

    // i <=> f exactly - with no rounding of i to a float, which past 2^53 makes different numbers equal
    template <integral INT>
    partial_ordering CompareIntegerWithFloat_ (INT i, double f)
    {
        if (isnan (f)) {
            return partial_ordering::unordered;
        }
        if (f < static_cast<double> (numeric_limits<INT>::min ())) { // 0 or -2^63: exact as a double
            return partial_ordering::greater;
        }
        if (f >= ldexp (1.0, numeric_limits<INT>::digits)) { // 2^64 or 2^63 - INT's max + 1 - exact as a double
            return partial_ordering::less;
        }
        double whole = trunc (f); // in INT's range, so exact as an INT
        if (strong_ordering c = i <=> static_cast<INT> (whole); c != 0) {
            return c;
        }
        return 0.0 <=> (f - whole); // the same whole part: f's fraction decides
    }

    // a <=> b for two numbers, exactly: integers as integers (signed and unsigned by value), floats as doubles
    partial_ordering CompareNumbers_ (const VariantValue& a, const VariantValue& b)
    {
        using Number_  = variant<long long, unsigned long long, double>;
        auto asNumber_ = [] (const VariantValue& v) -> Number_ {
            switch (v.GetType ()) {
                case VariantValue::eInteger:
                    return v.As<long long> ();
                case VariantValue::eUnsignedInteger:
                    return v.As<unsigned long long> ();
                default:
                    Assert (v.GetType () == VariantValue::eFloat);
                    return v.As<double> ();
            }
        };
        return visit (
            [] (auto x, auto y) -> partial_ordering {
                if constexpr (floating_point<decltype (x)> and floating_point<decltype (y)>) {
                    return x <=> y;
                }
                else if constexpr (floating_point<decltype (y)>) {
                    return CompareIntegerWithFloat_ (x, y);
                }
                else if constexpr (floating_point<decltype (x)>) {
                    return 0 <=> CompareIntegerWithFloat_ (y, x);
                }
                else {
                    return cmp_less (x, y)    ? partial_ordering::less
                           : cmp_equal (x, y) ? partial_ordering::equivalent
                                              : partial_ordering::greater;
                }
            },
            asNumber_ (a), asNumber_ (b));
    }

    // field RELATION value, as Comparison defines it: the same kind of value, compared exactly
    bool Holds_ (Relation relation, const VariantValue& field, const VariantValue& value)
    {
        Kind_ kind = KindOf_ (value);
        if (KindOf_ (field) != kind) {
            return false;
        }
        partial_ordering c = partial_ordering::unordered;
        switch (kind) {
            case Kind_::eNumber:
                c = CompareNumbers_ (field, value);
                break;
            case Kind_::eText:
                c = AsStored (field).As<String> () <=> AsStored (value).As<String> (); // a Date or DateTime as stored
                break;
            case Kind_::eNull:
                return relation == Relation::eEquals;
            case Kind_::eBool:
                return relation == Relation::eEquals and field.As<bool> () == value.As<bool> ();
            default:
                return false;
        }
        switch (relation) {
            case Relation::eEquals:
                return c == 0;
            case Relation::eLess:
                return c < 0;
            case Relation::eLessOrEqual:
                return c <= 0;
            case Relation::eGreater:
                return c > 0;
            case Relation::eGreaterOrEqual:
                return c >= 0;
        }
        AssertNotReached ();
        return false;
    }

    // Comparison's preconditions on a value it compares with
    bool ValueAllowed_ (Relation relation, const FieldName& lhs, const VariantValue& value)
    {
        if (lhs == FilterElements::kID) {
            return value.GetType () == VariantValue::eString;
        }
        switch (KindOf_ (value)) {
            case Kind_::eNumber:
            case Kind_::eText:
                return true;
            case Kind_::eNull:
            case Kind_::eBool:
                return relation == Relation::eEquals;
            default:
                return false;
        }
    }

    bool PreconditionsHold_ (Relation relation, const FieldName& lhs, const variant<FieldName, Value>& rhs)
    {
        if (not IsTopLevelFieldName (lhs)) {
            return false;
        }
        if (const Value* v = get_if<Value> (&rhs)) {
            return ValueAllowed_ (relation, lhs, *v);
        }
        return IsTopLevelFieldName (get<FieldName> (rhs));
    }
}

/*
 ********************************************************************************
 ***************** Document::FilterElements::IsTopLevelFieldName ****************
 ********************************************************************************
 */

bool FilterElements::IsTopLevelFieldName (const String& name)
{
    return not name.Contains ('.') and not name.Contains ('"') and not name.StartsWith ('$');
}

/*
 ********************************************************************************
 ********************** Document::FilterElements::Private_ **********************
 ********************************************************************************
 */

bool FilterElements::Private_::Matches (Relation relation, const FieldName& lhs, const variant<FieldName, Value>& rhs,
                                        const Database::Document::Document& doc)
{
    Require (PreconditionsHold_ (relation, lhs, rhs));
    optional<VariantValue> field = doc.Lookup (lhs);
    if (const Value* value = get_if<Value> (&rhs)) {
        if (not field) {
            return relation == Relation::eEquals and value->GetType () == VariantValue::eNull; // Equals null matches a missing field too
        }
        return Holds_ (relation, *field, *value);
    }
    optional<VariantValue> otherField = doc.Lookup (get<FieldName> (rhs));
    return field and otherField and Holds_ (relation, *field, *otherField);
}

String FilterElements::Private_::ToString (Relation relation, const FieldName& lhs, const variant<FieldName, Value>& rhs)
{
    StringBuilder sb;
    sb << "{op: "sv;
    switch (relation) {
        case Relation::eEquals:
            sb << "EQUALS"sv;
            break;
        case Relation::eLess:
            sb << "LESS"sv;
            break;
        case Relation::eLessOrEqual:
            sb << "LESS-OR-EQUAL"sv;
            break;
        case Relation::eGreater:
            sb << "GREATER"sv;
            break;
        case Relation::eGreaterOrEqual:
            sb << "GREATER-OR-EQUAL"sv;
            break;
    }
    sb << ", lhs: "sv << lhs;
    sb << ", rhs: "sv << rhs;
    sb << "}"sv;
    return sb;
}

/*
 ********************************************************************************
 ********************** Document::FilterElements::Matches ***********************
 ********************************************************************************
 */

bool FilterElements::Matches (const Operation& op, const Database::Document::Document& doc)
{
    return visit ([&] (const auto& comparison) { return comparison.Matches (doc); }, op);
}

/*
 ********************************************************************************
 ******************************* Document::Filter *******************************
 ********************************************************************************
 */

Filter::Filter (const Sequence<FilterElements::Operation>& conjunction)
    : fConjunction_{conjunction.Map<Sequence<FilterElements::Operation>> ([] (FilterElements::Operation op) {
        visit (
            [] (auto& c) {
                if (Value* v = get_if<Value> (&c.fRHS); v and (v->GetType () == VariantValue::eDate or v->GetType () == VariantValue::eDateTime)) {
                    *v = Value{AsStored (*v).As<String> ()};
                }
            },
            op);
        return op;
    })}
{
    Require (conjunction.All ([] (const FilterElements::Operation& op) {
        return visit ([] (const auto& c) { return PreconditionsHold_ (c.kRelation, c.fLHS, c.fRHS); }, op);
    }));
}

bool Filter::Matches (const Database::Document::Document& doc) const
{
    for (FilterElements::Operation op : fConjunction_) {
        if (not FilterElements::Matches (op, doc)) {
            return false;
        }
    }
    return true;
}

String Filter::ToString () const
{
    StringBuilder sb;
    sb << "{"sv;
    sb << ", conjunction: "sv << fConjunction_;
    sb << "}"sv;
    return sb;
}
