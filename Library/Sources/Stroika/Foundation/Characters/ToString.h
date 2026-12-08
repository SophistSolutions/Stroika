/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#ifndef _Stroika_Foundation_Characters_ToString_h_
#define _Stroika_Foundation_Characters_ToString_h_ 1

#include "Stroika/Foundation/StroikaPreComp.h"

#include <chrono>
#include <ios>
#include <optional>
#include <queue>
#include <sstream>
#include <stack>
#include <thread>
#include <tuple>
#include <typeindex>
#include <typeinfo>
#include <utility>

#include "Stroika/Foundation/Characters/SensitiveData.h"
#include "Stroika/Foundation/Characters/StdFormatter.h"
#include "Stroika/Foundation/Characters/String.h"
#include "Stroika/Foundation/Common/Concepts.h"
#include "Stroika/Foundation/Common/CountedValue.h"
#include "Stroika/Foundation/Common/KeyValuePair.h"
#include "Stroika/Foundation/Common/StdCompat.h"

#if defined(__cpp_lib_stacktrace)
#include <stacktrace>
#endif

/**
 *  \file
 *       Convert arbitrary objects to String form, for the purpose of debugging (not reversible).
 * 
 *  \note Code-Status:  <a href="Code-Status.md#Alpha">Alpha</a>
 * 
 *  TODO:
 *      @todo   ToString(tuple) should use variadic templates and support multiple (past 4) args
 */

namespace Stroika::Foundation::Characters {

    namespace Private_ {
        // whether a ToStringDefaults::ToString overload takes these arguments - defined in ToString.inl, after the last of them
        template <typename T, typename... ARGS>
        struct HasToStringDefault_;
    }

    /**
     *  \brief  Return a debug-friendly, display version of the argument: not guaranteed parsable or usable except for debugging
     *
     *  Convert an instance of the given object to a printable string representation. This representation
     *  is not guaranteed, pretty, or parsable. This feature is generally for debugging purposes, but can be used
     *  to render/emit objects in any informal setting where you just need a rough sense of the object (again,
     *  the only case I can think of here would be for debugging).
     *
     *  \note *AKA*
     *      o   DUMP
     *      o   PrettyPrint
     *
     *  Patterned after:
     *      Java:
     *          From the Object.toString() docs:
     *          Returns a string representation of the object. In general, the toString method
     *          returns a string that "textually represents" this object.
     *      Javascript:
     *          The toString() method returns a string representing object.
     *          Every object has a toString() method that is automatically called when the object is
     *          to be represented as a text value or when an object is referred to in a manner in which
     *          a string is expected.
     *
     *  \note   Built-in or std types intrinsically supported:
     *      o   type_index, type_traits, or anything with a .name () which returns a const SDKChar* string.
     *      o   is_array<T>
     *      o   is_enum<T>
     *      o   atomic<T> where T is a ToStringable type
     *      o   shared_ptr<T> (but not unique_ptr<> because its not regular, which std::format requires)
     *      o   std::exception
     *      o   std::tuple
     *      o   std::variant
     *      o   std::pair
     *      o   std::optional
     *      o   std::wstring
     *      o   std::filesystem::path
     *      o   exception_ptr
     *      o   POD types (int, bool, double, etc)
     *      o   raw pointers - the address, as std::format prints a void* (0x...); but a character pointer is a C string
     *      o   anything with .begin (), .end () - so any container/iterable
     *      o   anything class(or struct) with a ToString () method
     *
     *  \note   Other types automatically supported
     *      o   KeyValuePair
     *      o   CountedValue
     *      o   String -- printed as 'the-string' (possibly length limited)
     * 
     *  \note Extra arguments/overloads
     *      o   ToString (float, Number::FloatToStringOptions)                  // any floating point argument (Number.h)
     *      o   ToString (float, Number::Precision)                             // the default options, with this precision
     *      o   ToString (float, Number::Notation)                              // the default options, with this notation
     *      o   ToString (integral T, ios_base::fmtflags flags);        // flags may be std::dec, std::oct, or std::hex
     *      o   ToString (integral T, Number::IntegerToStringOptions)          // any radix 2-36, with its prefix, in either case (Number.h)
     *                                                                  // @see https://en.cppreference.com/w/cpp/io/ios_base/fmtflags
     *      o   ToString (Duration, Number::Precision)                          // Duration::As<String> ({.fSecondsPrecision = p})
     *      o   ToString (T, SensitiveData)                                     // show or mask what is security sensitive - passed on to
     *                                                                          // T's ToString, an optional's value, a container's elements...
     *
     *  \note *Implementation Note*
     *      This implementation defaults to calling T{}.ToString ().
     * 
     *  \note @see IToString to check if Characters::ToString () well defined - as requires { Characters::ToString (t) } does too:
     *        a call is allowed just where a ToStringDefaults overload takes its arguments.
     */
    template <typename T, typename... ARGS>
    String ToString (T&& t, ARGS... args)
        requires (Private_::HasToStringDefault_<T, ARGS...>::value);

    /**
     *  \brief Check if legal to call Characters::ToString(T)...
     *
     *  True just where a ToStringDefaults overload takes a T - an lvalue, as ToString (t) passes it. Tested by
     *  Private_::HasToStringDefault_, defined after the last of those overloads: not here, where none of them is declared yet.
     */
    template <typename T>
    concept IToString = Private_::HasToStringDefault_<T&>::value;

    /**
     *  \brief same as ToString()/1 - but without the potentially confusing multi-arg overloads (confused some template expansions).
     */
    template <typename T>
    String UnoverloadedToString (const T& t);

    /**
     *  define a 'std::formatter' for Stroika (and other types) for which formatter not already predefined - which use
     *  Characters::ToString (T)
     */
    template <IToString T>
    struct ToStringFormatter {
        qStroika_Foundation_Characters_FMT_PREFIX_::formatter<String, wchar_t> fDelegate2_;

        template <class ParseContext>
        constexpr typename ParseContext::iterator parse (ParseContext& ctx)
        {
            return fDelegate2_.parse (ctx);
        }

        template <class FmtContext>
        typename FmtContext::iterator format (T s, FmtContext& ctx) const
        {
            return fDelegate2_.format (UnoverloadedToString (s), ctx);
        }
    };
    template <IToString T>
    struct ToStringFormatterASCII {
        qStroika_Foundation_Characters_FMT_PREFIX_::formatter<String, char> fDelegate2_;

        template <class ParseContext>
        constexpr typename ParseContext::iterator parse (ParseContext& ctx)
        {
            return fDelegate2_.parse (ctx);
        }

        template <class FmtContext>
        typename FmtContext::iterator format (T s, FmtContext& ctx) const
        {
            return fDelegate2_.format (UnoverloadedToString (s), ctx);
        }
    };

}

/**
 *  ToStringFormatter as the std::formatter (fmtlib's, where Stroika formats with fmtlib) of each IUseToStringFormatterForFormatter_
 *  type - so std::format itself formats them, as their Characters::ToString. Declared with those types (Characters/StdFormatter.h).
 */
namespace qStroika_Foundation_Characters_FMT_PREFIX_ {
    template <Stroika::Foundation::Characters::Private_::IUseToStringFormatterForFormatter_ T>
    struct formatter<T, wchar_t> : Stroika::Foundation::Characters::ToStringFormatter<T> {};
    template <Stroika::Foundation::Characters::Private_::IUseToStringFormatterForFormatter_ T>
    struct formatter<T, char> : Stroika::Foundation::Characters::ToStringFormatterASCII<T> {};
}

/*
 ********************************************************************************
 ***************************** Implementation Details ***************************
 ********************************************************************************
 */

#include "ToString.inl"

#endif /*_Stroika_Foundation_Characters_ToString_h_*/
