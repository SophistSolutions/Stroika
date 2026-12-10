/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#include "Stroika/Foundation/StroikaPreComp.h"

#include "Stroika/Foundation/Characters/Format.h"
#include "Stroika/Foundation/Containers/Sequence.h"
#include "Stroika/Foundation/Time/DateTime.h"

#include "Document.h"

using namespace Stroika::Foundation;
using namespace Stroika::Foundation::Characters;
using namespace Stroika::Foundation::Containers;
using namespace Stroika::Foundation::Time;

using namespace Database;
using namespace Database::Document;

namespace {
    // Does v hold a Date or DateTime, at any depth? Most documents hold none, and AsStored shares them, copying nothing
    bool HoldsDate_ (const VariantValue& v);
    bool HoldsDate_ (const Mapping<String, VariantValue>& m)
    {
        for (const KeyValuePair<String, VariantValue>& kv : m) {
            if (HoldsDate_ (kv.fValue)) {
                return true;
            }
        }
        return false;
    }
    bool HoldsDate_ (const VariantValue& v)
    {
        switch (v.GetType ()) {
            case VariantValue::eDate:
            case VariantValue::eDateTime:
                return true;
            case VariantValue::eArray:
                for (const VariantValue& e : v.As<Sequence<VariantValue>> ()) {
                    if (HoldsDate_ (e)) {
                        return true;
                    }
                }
                return false;
            case VariantValue::eMap:
                return HoldsDate_ (v.As<Mapping<String, VariantValue>> ());
            default:
                return false;
        }
    }
}

/*
 ********************************************************************************
 ************************* Document::Private_::AsStored *************************
 ********************************************************************************
 */

VariantValue Database::Document::Private_::AsStored (const VariantValue& v)
{
    if (not HoldsDate_ (v)) {
        return v;
    }
    switch (v.GetType ()) {
        case VariantValue::eDate:
            return v.As<Date> ().Format (Date::kISO8601Format);
        case VariantValue::eDateTime: {
            // all 9 digits of the fraction, so that text order is time order: DateTime's own ISO 8601 text has only the digits
            // needed, and so ...:00.5Z before ...:00Z
            DateTime utc = v.As<DateTime> ().AsUTC ();
            if (optional<TimeOfDay> t = utc.GetTimeOfDay ()) {
                uint32_t s = t->GetAsSecondsCount ();
                return "{}T{:02}:{:02}:{:02}.{:09}Z"_f(utc.GetDate ().Format (Date::kISO8601Format), s / 3600, s / 60 % 60, s % 60,
                                                       t->GetNanoseconds ());
            }
            return utc.GetDate ().Format (Date::kISO8601Format);
        }
        case VariantValue::eArray: {
            Sequence<VariantValue> result;
            for (const VariantValue& e : v.As<Sequence<VariantValue>> ()) {
                result += AsStored (e);
            }
            return VariantValue{result};
        }
        default:
            Assert (v.GetType () == VariantValue::eMap); // the only other kind that can hold a date
            return VariantValue{AsStored (v.As<Mapping<String, VariantValue>> ())};
    }
}

Database::Document::Document Database::Document::Private_::AsStored (const Document& d)
{
    if (not HoldsDate_ (d)) {
        return d;
    }
    Document result;
    for (const KeyValuePair<String, VariantValue>& kv : d) {
        result.Add (kv.fKey, AsStored (kv.fValue));
    }
    return result;
}
