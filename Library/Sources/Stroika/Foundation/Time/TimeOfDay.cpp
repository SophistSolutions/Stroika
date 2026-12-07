/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#include "Stroika/Foundation/StroikaPreComp.h"

#include <algorithm>
#include <ctime>
#include <iomanip>
#include <sstream>

#include "Stroika/Foundation/Characters/Format.h"
#include "Stroika/Foundation/Characters/ToString.h"
#include "Stroika/Foundation/Containers/Sequence.h"
#include "Stroika/Foundation/Debug/Assertions.h"
#include "Stroika/Foundation/Debug/Trace.h"
#include "Stroika/Foundation/Execution/Throw.h"
#include "Stroika/Foundation/Linguistics/Words.h"
#include "Stroika/Foundation/Memory/Optional.h"
#include "Stroika/Foundation/Time/DateTime.h"

#if qStroika_Platform_Windows
#include "Stroika/Foundation/Characters/Platform/Windows/SmartBSTR.h"
#include "Stroika/Foundation/Execution/Platform/Windows/HRESULTErrorException.h"
#endif

#include "TimeOfDay.h"

using namespace Stroika::Foundation;
using namespace Stroika::Foundation::Characters;
using namespace Stroika::Foundation::Execution;
using namespace Stroika::Foundation::Memory;
using namespace Stroika::Foundation::Time;

using Containers::Sequence;

using namespace Time;

// Set to 1 to turn on aggressive noisy DbgTrace in this module
#define USE_NOISY_TRACE_IN_THIS_MODULE_ 0

#if qStroika_Platform_Windows
namespace {
    TimeOfDay mkTimeOfDay_ (const ::SYSTEMTIME& sysTime)
    {
        WORD hour   = max (sysTime.wHour, static_cast<WORD> (0));
        hour        = min (hour, static_cast<WORD> (23));
        WORD minute = max (sysTime.wMinute, static_cast<WORD> (0));
        minute      = min (minute, static_cast<WORD> (59));
        WORD secs   = max (sysTime.wSecond, static_cast<WORD> (0));
        secs        = min (secs, static_cast<WORD> (59));
        return TimeOfDay{hour, minute, secs};
    }
}
#endif

namespace {
    constexpr bool kLocaleIndependent_iso8601_PerformanceOptimization_ = true; // TBD if this is actual performance help or not
}

optional<TimeOfDay> TimeOfDay::LocaleIndependent_Parse_iso8601_ (const String& rep)
{
    int     hour   = 0;
    int     minute = 0;
    int     secs   = 0;
    int     ncc    = 0;
    wstring repW   = rep.As<wstring> ();
    DISABLE_COMPILER_MSC_WARNING_START (4996) // MSVC SILLY WARNING ABOUT USING swscanf_s
    int nItems = ::swscanf (repW.c_str (), L"%d:%d%n:%d%n", &hour, &minute, &ncc, &secs, &ncc);
    DISABLE_COMPILER_MSC_WARNING_END (4996)
    if (nItems >= 2) {
        hour                 = std::max (hour, 0);
        hour                 = std::min (hour, 23);
        minute               = std::max (minute, 0);
        minute               = std::min (minute, 59);
        secs                 = std::max (secs, 0);
        secs                 = std::min (secs, 59);
        const wchar_t* after = repW.c_str () + ncc;
        uint32_t       ns    = nItems >= 3 ? ReadISO8601Fraction_ (after) : 0;
        return TimeOfDay{static_cast<unsigned> (hour), static_cast<unsigned> (minute), static_cast<unsigned> (secs), ns};
    }
    return nullopt;
}

ASCII* TimeOfDay::WriteISO8601_ (ASCII* p) const
{
    auto put2 = [&p] (unsigned int n) {
        *p++ = static_cast<ASCII> ('0' + n / 10);
        *p++ = static_cast<ASCII> ('0' + n % 10);
    };
    put2 (GetHours ());
    *p++ = ':';
    put2 (GetMinutes ());
    *p++ = ':';
    put2 (GetSeconds ());
    if (uint32_t ns = GetNanoseconds (); ns != 0) {
        // as few digits as hold it exactly, in groups of 3: milli, micro or nanoseconds
        int digits = ns % 1'000'000 == 0 ? 3 : (ns % 1'000 == 0 ? 6 : 9);
        *p++       = '.';
        for (int i = 0, d = 100'000'000; i < digits; ++i, d /= 10) {
            *p++ = static_cast<ASCII> ('0' + ns / d % 10);
        }
    }
    return p;
}

uint32_t TimeOfDay::ReadISO8601Fraction_ (const wchar_t*& p)
{
    if ((*p != '.' and *p != ',') or not(L'0' <= p[1] and p[1] <= L'9')) {
        return 0;
    }
    ++p;
    uint32_t ns = 0;
    int      i  = 0;
    for (; L'0' <= *p and *p <= L'9'; ++p, ++i) {
        if (i < 9) {
            ns = ns * 10 + static_cast<uint32_t> (*p - L'0');
        }
    }
    for (; i < 9; ++i) {
        ns *= 10;
    }
    return ns;
}

/*
 ********************************************************************************
 *********************************** TimeOfDay **********************************
 ********************************************************************************
 */

TimeOfDay::FormatException::FormatException ()
    : Execution::Exception<runtime_error>{"Invalid Time Format"sv}
{
}

TimeOfDay TimeOfDay::Now () noexcept
{
    return Memory::ValueOf (DateTime::Now ().GetTimeOfDay ());
}

TimeOfDay TimeOfDay::Now (const Timezone& tz)
{
    return Memory::ValueOf (DateTime::Now ().AsTimezone (tz).GetTimeOfDay ());
}

/*
 ********************************************************************************
 *********************************** TimeOfDay **********************************
 ********************************************************************************
 */

#if qStroika_Platform_Windows
namespace {
    TimeOfDay Parse_ (const String& rep, LCID lcid)
    {
        using namespace Execution::Platform::Windows;
        if (rep.empty ()) {
            Execution::Throw (TimeOfDay::FormatException::kThe);
        }
        ::DATE d{};
        try {
            ThrowIfErrorHRESULT (::VarDateFromStr (Characters::Platform::Windows::SmartBSTR{rep.As<wstring> ().c_str ()}, lcid, VAR_TIMEVALUEONLY, &d));
        }
        catch (...) {
            // Apparently military time (e.g. 1300 hours - where colon missing) - is rejected as mal-formed.
            // Detect that - and try to interpret it appropriately.
            String newRep = rep;
            if (newRep.length () == 4 and newRep[0].IsDigit () and newRep[1].IsDigit () and newRep[2].IsDigit () and newRep[3].IsDigit ()) {
                newRep = newRep.substr (0, 2) + ":"sv + newRep.substr (2, 2);
                Memory::StackBuffer<wchar_t> buf{};
                ThrowIfErrorHRESULT (
                    ::VarDateFromStr (Characters::Platform::Windows::SmartBSTR{get<0> (newRep.c_str (&buf))}, lcid, VAR_TIMEVALUEONLY, &d));
            }
            else {
                Execution::Throw (TimeOfDay::FormatException::kThe);
            }
        }
        // SHOULD CHECK ERR RESULT (not sure if/when this can fail - so do a Verify for now)
        ::SYSTEMTIME sysTime{};
        Verify (::VariantTimeToSystemTime (d, &sysTime));
        return mkTimeOfDay_ (sysTime);
    }
}
#endif

auto TimeOfDay::MakeQuietly (unsigned int hour, unsigned int minute, unsigned int seconds, unsigned int nanoseconds)
    -> Common::StdCompat::expected<TimeOfDay, FormatException>
{
    // checked before the value is made: in a Release build Require is an assumption ([[assume]]), so arguments it rejects must
    // never reach it. A second of 60 - a leap second - is allowed: the constructor reads it as 59
    if (hour >= 24 or minute >= 60 or seconds > 60 or nanoseconds >= 1'000'000'000) [[unlikely]] {
        return Common::StdCompat::unexpected<FormatException>{FormatException::kThe};
    }
    return TimeOfDay{hour, minute, seconds, nanoseconds};
}

TimeOfDay::TimeOfDay (unsigned int hour, unsigned int minute, unsigned int seconds, unsigned int nanoseconds, DataExchange::ValidationStrategy validationStrategy)
    : TimeOfDay{0u}
{
    auto t = MakeQuietly (hour, minute, seconds, nanoseconds);
    if (not t) [[unlikely]] {
        if (validationStrategy == DataExchange::ValidationStrategy::eThrow) {
            Execution::Throw (t.error ());
        }
        Require (false);
    }
    *this = *t;
}
TimeOfDay::TimeOfDay (unsigned int hour, unsigned int minute, unsigned int seconds, DataExchange::ValidationStrategy validationStrategy)
    : TimeOfDay{hour, minute, seconds, 0u, validationStrategy}
{
}
TimeOfDay::TimeOfDay (uint32_t t, DataExchange::ValidationStrategy validationStrategy)
    : fSeconds_{t}
{
    switch (validationStrategy) {
        case DataExchange::ValidationStrategy::eAssertion:
            Require (t < kSecondsPerDay);
            break;
        case DataExchange::ValidationStrategy::eThrow:
            if (not(t < kSecondsPerDay)) {
                Execution::Throw (FormatException::kThe);
            }
            break;
    }
    Assert (fSeconds_ < kSecondsPerDay);
}

TimeOfDay TimeOfDay::Parse (const String& rep, const locale& l)
{
#if USE_NOISY_TRACE_IN_THIS_MODULE_
    Debug::TraceContextBumper ctx{Stroika_Foundation_Debug_OptionalizeTraceArgs ("TimeOfDay::Parse", "rep='{}', l='{}'"_f, rep,
                                                                                 String::FromNarrowSDKString (l.name ()))};
#endif
    if (rep.empty ()) {
        Execution::Throw (FormatException::kThe);
    }
    auto result = Parse (rep, l, kDefaultParseFormats);
    if constexpr (USE_NOISY_TRACE_IN_THIS_MODULE_) {
        DbgTrace ("returning {}"_f, result);
    }
    return result;
}

TimeOfDay TimeOfDay::Parse (const String& rep, const locale& l, const Traversal::Iterable<String>& formatPatterns)
{
#if USE_NOISY_TRACE_IN_THIS_MODULE_
    Debug::TraceContextBumper ctx{Stroika_Foundation_Debug_OptionalizeTraceArgs ("TimeOfDay::Parse", "rep='{}', l='{}', formatPatterns={}"_f,
                                                                                 rep, String::FromNarrowSDKString (l.name ()), formatPatterns)};
#endif
    if (rep.empty ()) {
        Execution::Throw (FormatException::kThe);
    }
    wstring                  wRep  = rep.As<wstring> ();
    const time_get<wchar_t>& tmget = use_facet<time_get<wchar_t>> (l);
    for (const auto& formatPattern : formatPatterns) {
        if (auto o = ParseQuietly_ (wRep, tmget, formatPattern)) {
            if constexpr (USE_NOISY_TRACE_IN_THIS_MODULE_) {
                DbgTrace ("returning {}"_f, *o);
            }
            return *o;
        }
    }
    Execution::Throw (FormatException::kThe);
}

TimeOfDay TimeOfDay::Parse (const String& rep, const String& formatPattern)
{
#if USE_NOISY_TRACE_IN_THIS_MODULE_
    Debug::TraceContextBumper ctx{Stroika_Foundation_Debug_OptionalizeTraceArgs (L"TimeOfDay::Parse", L"rep=%s", rep.c_str ())};
#endif
    if (rep.empty ()) {
        Execution::Throw (FormatException::kThe);
    }
    if (auto o = ParseQuietly_ (rep.As<wstring> (), formatPattern)) {
        if constexpr (USE_NOISY_TRACE_IN_THIS_MODULE_) {
            DbgTrace ("returning {}"_f, *o);
        }
        return *o;
    }
    Execution::Throw (FormatException::kThe);
}

TimeOfDay TimeOfDay::Parse (const String& rep, const locale& l, const String& formatPattern)
{
#if USE_NOISY_TRACE_IN_THIS_MODULE_
    Debug::TraceContextBumper ctx{Stroika_Foundation_Debug_OptionalizeTraceArgs ("TimeOfDay::Parse", "rep='{}', l='{}'"_f, rep,
                                                                                 String::FromNarrowSDKString (l.name ()))};
#endif
    if (rep.empty ()) {
        Execution::Throw (FormatException::kThe);
    }
    if (auto o = ParseQuietly_ (rep.As<wstring> (), use_facet<time_get<wchar_t>> (l), formatPattern)) {
        if constexpr (USE_NOISY_TRACE_IN_THIS_MODULE_) {
            DbgTrace ("returning {}"_f, *o);
        }
        return *o;
    }
    Execution::Throw (FormatException::kThe);
}

auto TimeOfDay::ParseQuietly (const String& rep, const String& formatPattern) -> Common::StdCompat::expected<TimeOfDay, FormatException>
{
    if (not rep.empty ()) {
        if (optional<TimeOfDay> r = ParseQuietly_ (rep.As<wstring> (), formatPattern)) {
            return *r;
        }
    }
    return Common::StdCompat::unexpected<FormatException>{FormatException::kThe};
}

auto TimeOfDay::ParseQuietly (const String& rep, const locale& l, const String& formatPattern) -> Common::StdCompat::expected<TimeOfDay, FormatException>
{
    if (not rep.empty ()) {
        if (optional<TimeOfDay> r = ParseQuietly_ (rep.As<wstring> (), use_facet<time_get<wchar_t>> (l), formatPattern)) {
            return *r;
        }
    }
    return Common::StdCompat::unexpected<FormatException>{FormatException::kThe};
}

optional<TimeOfDay> TimeOfDay::ParseQuietly_ (const wstring& rep, const String& formatPattern)
{
    if (kLocaleIndependent_iso8601_PerformanceOptimization_ and formatPattern == kISO8601Format) {
        return LocaleIndependent_Parse_iso8601_ (rep);
    }
    return ParseQuietly_ (rep, use_facet<time_get<wchar_t>> (locale{}), formatPattern);
}

optional<TimeOfDay> TimeOfDay::ParseQuietly_ (const wstring& rep, const time_get<wchar_t>& tmget, const String& formatPattern)
{
    ios::iostate                 errState = ios::goodbit;
    tm                           when{};
    wistringstream               iss{rep};
    istreambuf_iterator<wchar_t> itbegin{iss}; // beginning of iss
    istreambuf_iterator<wchar_t> itend;        // end-of-stream
    wstring                      wsFormatPattern = formatPattern.As<wstring> ();
    (void)tmget.get (itbegin, itend, iss, errState, &when, wsFormatPattern.c_str (), wsFormatPattern.c_str () + wsFormatPattern.length ());
    if ((errState & ios::badbit) or (errState & ios::failbit)) [[unlikely]] {
#if qCompilerAndStdLib_locale_get_time_needsStrptime_sometimes_Buggy
        errState = (::strptime (String{rep}.AsNarrowSDKString ().c_str (), formatPattern.AsNarrowSDKString ().c_str (), &when) == nullptr)
                       ? ios::failbit
                       : ios::goodbit;
#endif
    }
    if ((errState & ios::badbit) or (errState & ios::failbit)) [[unlikely]] {
        return nullopt;
    }

    Ensure (0 <= when.tm_hour and when.tm_hour <= 23);
    Ensure (0 <= when.tm_min and when.tm_min <= 59);
    Ensure (0 <= when.tm_sec and when.tm_sec <= 60); // %S reads [00,60]: 60, a leap second, the constructor reads as 59
    auto result = TimeOfDay{static_cast<unsigned> (when.tm_hour), static_cast<unsigned> (when.tm_min), static_cast<unsigned> (when.tm_sec)};
    if constexpr (USE_NOISY_TRACE_IN_THIS_MODULE_) {
        DbgTrace ("returning {}"_f, result);
    }
    return result;
}

String TimeOfDay::Format (NonStandardPrintFormat pf) const
{
    switch (pf) {
        case eCurrentLocale_WithZerosStripped: {
            String tmp = Format (locale{});
            /*
             * This logic probably needs to be locale-specific, but this is good enuf for now...
             */
            optional<size_t> i;
            while ((i = tmp.RFind (":00"sv))) {
                // if its a TRAILING :00 - lose it...
                bool trailing = false;
                if (*i + 3 == tmp.size ()) {
                    trailing = true;
                }
                else if (*i + 3 < tmp.size () and tmp[*i + 3] == ' ') {
                    trailing = true;
                }
                if (trailing) {
                    tmp = tmp.SubString (0, *i) + tmp.SubString (*i + 3);
                }
                else {
                    break;
                }
            }
            // Next lose prefxing 0, as in 01:04
            if (not tmp.empty () and tmp[0] == '0') {
                tmp = tmp.substr (1);
            }
            return tmp;
        }
        default: {
            AssertNotReached ();
            return String{};
        }
    }
}

String TimeOfDay::Format (const locale& l) const
{
    return Format (l, kLocaleStandardFormat);
}

String TimeOfDay::Format (const String& formatPattern) const
{
    if (kLocaleIndependent_iso8601_PerformanceOptimization_ and formatPattern == kISO8601Format) {
        ASCII buf[20];
        return String{span<const ASCII> (buf, WriteISO8601_ (buf))};
    }
    return Format (locale{}, formatPattern);
}

String TimeOfDay::Format (const locale& l, const String& formatPattern) const
{
    // http://new.cplusplus.com/reference/std/locale/time_put/put/
    // http://en.cppreference.com/w/cpp/locale/time_put/put
    tm when{};
    when.tm_hour                             = GetHours ();
    when.tm_min                              = GetMinutes ();
    when.tm_sec                              = GetSeconds ();
    const time_put<wchar_t>& tmput           = use_facet<time_put<wchar_t>> (l);
    wstring                  wsFormatPattern = formatPattern.As<wstring> ();
    wostringstream           oss;
    tmput.put (oss, oss, ' ', &when, wsFormatPattern.c_str (), wsFormatPattern.c_str () + wsFormatPattern.length ());
    return oss.str ();
}

void TimeOfDay::ClearSecondsField ()
{
    Assert (fSeconds_ < kSecondsPerDay);
    int hour    = fSeconds_ / (60 * 60);
    int minutes = (fSeconds_ - hour * 60 * 60) / 60;
    int secs    = fSeconds_ - hour * 60 * 60 - minutes * 60;
    Assert (hour >= 0 and hour < 24);
    Assert (minutes >= 0 and minutes < 60);
    Assert (secs >= 0 and secs < 60);
    fSeconds_ -= secs;
    fNanoseconds_ = 0;
    Assert (fSeconds_ < kSecondsPerDay);
}
