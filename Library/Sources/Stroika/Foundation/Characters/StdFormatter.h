/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#ifndef _Stroika_Foundation_Characters_StdFormatter_h_
#define _Stroika_Foundation_Characters_StdFormatter_h_ 1

#include "Stroika/Foundation/StroikaPreComp.h"

#include <concepts>
#include <ranges>
#include <type_traits>
#if defined(__cpp_lib_format_ranges)
#include <format> // std::format_kind, which Stroika specializes for its own ranges
#endif

#include "Stroika/Foundation/Common/StdCompat.h"

/**
 *  \file
 *      Which types std::format formats as their Characters::ToString - Stroika's own - and the std::formatter that does it (fmtlib's,
 *      where Stroika formats with fmtlib), declared. Characters/ToString.h defines it, so a translation unit formatting one includes
 *      that (Characters/Format.h does).
 *
 *      Declared with the types themselves - the header of each includes this one: Traversal/Iterable.h (every container, and
 *      String, so - through String.h - nearly every class with a ToString () method), Common/KeyValuePair.h, Common/CountedValue.h
 *      and Memory/BLOB.h. So every translation unit with one of them has Stroika's formatter for it, as the standard requires of a
 *      partial specialization: declared before its first use, in each translation unit that uses it ([temp.spec.partial]). One
 *      without ToString.h cannot format such a type - its formatter is incomplete there - rather than formatting it by the
 *      library's own rules (C++23's range formatter, say), as no other translation unit does.
 *
 *      Light, so those headers can include it: ToString.h, which needs String.h, which needs Iterable.h, could not be included
 *      there.
 *
 *  \note Code-Status:  <a href="Code-Status.md#Beta">Beta</a>
 */

// declared, not included: each of their headers includes this one, before declaring it
namespace Stroika::Foundation::Characters {
    class String;
}
namespace Stroika::Foundation::Common {
    template <typename VALUE_TYPE, typename COUNTER_TYPE>
        requires (default_initializable<COUNTER_TYPE> and unsigned_integral<COUNTER_TYPE>)
    struct CountedValue;
    template <typename KEY_TYPE, typename VALUE_TYPE>
    struct KeyValuePair;
}
namespace Stroika::Foundation::Traversal {
    template <typename T>
    class Iterable;
}

namespace Stroika::Foundation::Characters::Private_ {

    // declared only: what each accepts is the question
    template <typename VALUE_TYPE, typename COUNTER_TYPE>
    void IsCountedValue_ (const Common::CountedValue<VALUE_TYPE, COUNTER_TYPE>*);
    template <typename ELT>
    void IsIterable_ (const Traversal::Iterable<ELT>*);
    template <typename KEY_TYPE, typename VALUE_TYPE>
    void IsKeyValuePair_ (const Common::KeyValuePair<KEY_TYPE, VALUE_TYPE>*);

    /**
     *  \brief one of Stroika's containers (anything derived from a Traversal::Iterable), a KeyValuePair or a CountedValue - or a class
     *         derived from one
     *
     *  \note Each matched by a function declared only, not with a lambda in the requires-expression: clang 15 to 18 then take the
     *        formatter partial specialization below as matching every type - "ambiguous partial specializations of
     *        'formatter<int, wchar_t>'".
     */
    template <typename T>
    concept IStroikaClassTemplate_ = requires (const T* t) { IsIterable_ (t); } or requires (const T* t) { IsKeyValuePair_ (t); } or
                                     requires (const T* t) { IsCountedValue_ (t); };

    /**
     *  \brief a type Stroika registers its ToString-based std::formatter for: Stroika's own types, and an application's with a
     *         ToString () method - never a standard library type
     *
     *  The standard allows specializing its templates only for program-defined types ([namespace.std]), and formats its own types
     *  itself. Every other type Characters::ToString can print, Stroika's own formatting (_f, Format, DbgTrace) still formats - as
     *  its ToString (@see Characters::IFormattable).
     */
    template <typename T>
    concept IUseToStringFormatterForFormatter_ = requires (const T& t) {
        { t.ToString () } -> convertible_to<String>;
    } or IStroikaClassTemplate_<T>;

}

/**
 *  Characters::ToStringFormatter as the std::formatter of each IUseToStringFormatterForFormatter_ type - so std::format itself formats
 *  them, as their Characters::ToString. Defined in Characters/ToString.h.
 */
namespace qStroika_Foundation_Characters_FMT_PREFIX_ {
    template <Stroika::Foundation::Characters::Private_::IUseToStringFormatterForFormatter_ T>
    struct formatter<T, wchar_t>; // defined in Characters/ToString.h: include it to format a T
    template <Stroika::Foundation::Characters::Private_::IUseToStringFormatterForFormatter_ T>
    struct formatter<T, char>; // defined in Characters/ToString.h: include it to format a T
}

#if defined(__cpp_lib_format_ranges)
namespace std {
    /**
     *  Those that are ranges (Stroika's containers, Memory::BLOB ...) are formatted the same in every standard - as their ToString,
     *  not by the standard's range formatter (C++23), which would match them too.
     */
    template <ranges::input_range R>
        requires (same_as<R, remove_cvref_t<R>> and Stroika::Foundation::Characters::Private_::IUseToStringFormatterForFormatter_<R>)
    constexpr range_format format_kind<R> = range_format::disabled;
}
#endif

#endif /*_Stroika_Foundation_Characters_StdFormatter_h_*/
