/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#include "Stroika/Foundation/StroikaPreComp.h"

#include "Stroika/Foundation/Execution/Throw.h"

#include "OptionallyZonedDateTime.h"

using namespace Stroika::Foundation;
using namespace Stroika::Foundation::Characters;
using namespace Stroika::Foundation::Time;

/*
 ********************************************************************************
 ************************** OptionallyZonedDateTime *****************************
 ********************************************************************************
 */

OptionallyZonedDateTime OptionallyZonedDateTime::FromParsed_ (const DateTime::Parsed_& parsed)
{
    if (parsed.fTimezone.has_value ()) {
        return DateTime{parsed.fDate, parsed.fTimeOfDay, *parsed.fTimezone};
    }
    return ZoneNeutralDateTime{parsed.fDate, parsed.fTimeOfDay.value_or (TimeOfDay{0})}; // a date alone: its midnight
}

OptionallyZonedDateTime OptionallyZonedDateTime::Parse (const String& rep, DateTime::LocaleIndependentFormat format)
{
    size_t nCharsConsumed;
    if (auto parsed = DateTime::ParseText_ (rep, format, &nCharsConsumed); parsed and nCharsConsumed == rep.size ()) {
        return FromParsed_ (*parsed);
    }
    Execution::Throw (DateTime::FormatException::kThe);
}

OptionallyZonedDateTime OptionallyZonedDateTime::Parse (const String& rep, const locale& l)
{
    if (not rep.empty ()) [[likely]] {
        wstring                  wRep  = rep.As<wstring> ();
        const time_get<wchar_t>& tmget = use_facet<time_get<wchar_t>> (l);
        for (const String& formatPattern : DateTime::kDefaultParseFormats) {
            size_t nCharsConsumed;
            if (auto parsed = DateTime::ParseText_ (wRep, tmget, formatPattern, &nCharsConsumed); parsed and nCharsConsumed == rep.size ()) {
                return FromParsed_ (*parsed);
            }
        }
    }
    Execution::Throw (DateTime::FormatException::kThe);
}

OptionallyZonedDateTime OptionallyZonedDateTime::Parse (const String& rep, const locale& l, const String& formatPattern)
{
    if (not rep.empty ()) [[likely]] {
        size_t nCharsConsumed;
        if (auto parsed = DateTime::ParseText_ (rep.As<wstring> (), use_facet<time_get<wchar_t>> (l), formatPattern, &nCharsConsumed);
            parsed and nCharsConsumed == rep.size ()) {
            return FromParsed_ (*parsed);
        }
    }
    Execution::Throw (DateTime::FormatException::kThe);
}

OptionallyZonedDateTime OptionallyZonedDateTime::Parse (const String& rep, const String& formatPattern)
{
    return Parse (rep, locale{}, formatPattern);
}

auto OptionallyZonedDateTime::ParseQuietly (const String& rep, DateTime::LocaleIndependentFormat format)
    -> Common::StdCompat::expected<OptionallyZonedDateTime, DateTime::FormatException>
{
    auto parsed = DateTime::ParseText_ (rep, format, nullptr);
    if (not parsed) [[unlikely]] {
        return Common::StdCompat::unexpected<DateTime::FormatException>{parsed.error ()};
    }
    return FromParsed_ (*parsed);
}

auto OptionallyZonedDateTime::ParseQuietly (const String& rep, const locale& l, const String& formatPattern)
    -> Common::StdCompat::expected<OptionallyZonedDateTime, DateTime::FormatException>
{
    if (not rep.empty ()) [[likely]] {
        if (auto parsed = DateTime::ParseText_ (rep.As<wstring> (), use_facet<time_get<wchar_t>> (l), formatPattern, nullptr)) {
            return FromParsed_ (*parsed);
        }
    }
    return Common::StdCompat::unexpected<DateTime::FormatException>{DateTime::FormatException::kThe};
}

String OptionallyZonedDateTime::Format (DateTime::LocaleIndependentFormat format) const
{
    return visit ([format] (const auto& value) { return value.Format (format); }, fValue_);
}

String OptionallyZonedDateTime::ToString () const
{
    return visit ([] (const auto& value) { return value.ToString (); }, fValue_);
}
