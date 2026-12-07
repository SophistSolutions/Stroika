/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#ifndef _Stroika_Foundation_Memory_Optional_h_
#define _Stroika_Foundation_Memory_Optional_h_ 1

#include "Stroika/Foundation/StroikaPreComp.h"

#include <mutex>
#include <optional>
#include <shared_mutex>

#include "Stroika/Foundation/Common/Common.h"
#include "Stroika/Foundation/Common/Compare.h"
#include "Stroika/Foundation/Common/Concepts.h"
#include "Stroika/Foundation/Common/Empty.h"
#include "Stroika/Foundation/Containers/Adapters/Adder.h"
#include "Stroika/Foundation/Debug/AssertExternallySynchronizedChecker.h"
#include "Stroika/Foundation/Memory/BlockAllocated.h"
#include "Stroika/Foundation/Memory/Common.h"

/**
 *  \file
 *
 *  \note Code-Status:  <a href="Code-Status.md#Beta">Beta</a>
 *
 *  TODO:
 *
 *      NOTE TO SUGGEST TO C++ standards - 
 *          Things I miss most about my Optional versus std::optional
 *              >   Value () - what they call value_or - should take T{} as default argument. About 25% of teh time
 *                  that's what I want, and its much more clear/terse.
 *
 *              >   Accumulate method, and operator +=, operator-= etc overloads calling Accumulate(). Much simpler
 *                  and more elegant code with those methods.
 */

namespace Stroika::Foundation::Memory {

    /**
     *  \brief  AccumulateIf () add in the rhs argument value to lhs optional, but if both were missing leave 'lhs'
     *          as still missing, and if only RHS available, assign it to the left.
     *
     *  \par Example Usage
     *      \code
     *          optional<int>   accumulator;
     *          optional<int>   SomeFunctionToGetOptionalValue();
     *          if (accumulator or (tmp = SomeFunctionToGetOptionalValue())) {
     *              accumulator = accumulator.Value () + tmp;
     *          }
     *      \endcode
     *      VERSUS
     *      \code
     *          AccumulateIf (&accumulator, SomeFunctionToGetOptionalValue ());
     *      \endcode
     *
     *  \par Example Usage
     *      \code
     *          optional<Sequence<InternetAddress>>>   addresses;
     *          Memory::AccumulateIf (&addresses, IO::Network::InternetAddress{connection.GET ().GetDataTextInputStream ().ReadAll ().Trim ()});
     *      \endcode
     *
     *  Notes:
     *      \pre    lhsOptionalValue != nullptr (for optional*  first argument)
     *      \note   Overloads that take optional* first argument accumulate in place and return nothing, while
     *              overloads taking optional<T> as the first augment return the computed result.
     *              overloads taking optional<CONTAINER> or optional<CONTAINER>* dont take an op as argument, but assume the operation is 'Add' to the container
     *
     *      \note   ITS CONFUSING direction of if-test for this versus CopyToIf
     *
     *      \note
     *          typical OP arguments would be:
     *              std::plus{} **the default**
     *              std::minus{}
     *              std::multiplies{}
     *              std::divides{}
     */
    template <typename T, convertible_to<T> CONVERTIBLE_TO_T, convertible_to<function<T (T, T)>> OP = plus<T>>
    void AccumulateIf (optional<T>* lhsOptionalValue, const optional<CONVERTIBLE_TO_T>& rhsOptionalValue, const OP& op = OP{});
    template <typename T, convertible_to<function<T (T, T)>> OP = plus<T>>
    void AccumulateIf (optional<T>* lhsOptionalValue, const T& rhsValue, const OP& op = OP{});
    template <typename T, template <typename> typename CONTAINER>
        requires (is_convertible_v<typename Containers::Adapters::Adder<CONTAINER<T>>::value_type, T>)
    void AccumulateIf (optional<CONTAINER<T>>* lhsOptionalValue, const optional<T>& rhsOptionalValue);
    template <typename T, template <typename> typename CONTAINER>
        requires (is_convertible_v<typename Containers::Adapters::Adder<CONTAINER<T>>::value_type, T>)
    void AccumulateIf (optional<CONTAINER<T>>* lhsOptionalValue, const T& rhsValue);
    template <typename T, convertible_to<T> CONVERTIBLE_TO_T, convertible_to<function<T (T, T)>> OP = plus<T>>
    optional<T> AccumulateIf (const optional<T>& lhsOptionalValue, const optional<CONVERTIBLE_TO_T>& rhsOptionalValue, const OP& op = OP{});
    template <typename T, convertible_to<function<T (T, T)>> OP = plus<T>>
    optional<T> AccumulateIf (const optional<T>& lhsOptionalValue, const T& rhsValue, const OP& op = OP{});
    template <typename T, template <typename> typename CONTAINER>
        requires (is_convertible_v<typename Containers::Adapters::Adder<CONTAINER<T>>::value_type, T>)
    optional<CONTAINER<T>> AccumulateIf (const optional<CONTAINER<T>>& lhsOptionalValue, const optional<T>& rhsOptionalValue);
    template <typename T, template <typename> typename CONTAINER>
    optional<CONTAINER<T>> AccumulateIf (const optional<CONTAINER<T>>& lhsOptionalValue, const T& rhsValue);

    /**
     *  Assign (overwriting) the value held by this optional (first argument) if one is present with destination (second) argument if engaged. Assigns from right to left.
     *
     *  The point of this to to facilitate a common idiom, where you want to maintain an existing value unless you
     *  get an update. This function is ANALAGOUS to
     *      if (o.has_value()) {
     *          destArgVal = *o;
     *      }
     *
     *  but can be done in a single line.
     *
     *  \par Example Usage
     *      \code
     *          int curValue = 3;
     *          Memory::CopyToIf (&curValue, someMap.Lookup (KEY_VALUE));   // curValue will be 3, or overwritten by whatever value MAY have been in someMap
     *      \endcode
     *
     *  \par Example Usage
     *      \code
     *          optional<int> curValue = getSomeValue ();
     *          optional<long>  oVal = someMap.Lookup (KEY_VALUE);
     *          Memory::CopyToIf (&curValue, oVal);      // curValue retains its value from before CopyToIf if oVal was missing
     *      \endcode
     *
     *  @see Value
     * 
     *  @todo CONSIDER overload where first arg is not ptr (by value) and result is written to return value
     */
    template <typename T, typename CONVERTABLE_TO_TYPE>
    constexpr void CopyToIf (CONVERTABLE_TO_TYPE* to, const optional<T>& copyFromIfHasValue);
    template <typename T, typename CONVERTABLE_TO_OPTIONAL_OF_TYPE>
    constexpr void CopyToIf (optional<CONVERTABLE_TO_OPTIONAL_OF_TYPE>* to, const optional<T>& copyFromIfHasValue);

    namespace Private_ {
        // what NullCoalesce takes: anything that tests as bool and dereferences - an optional, a pointer, a shared_ptr, ...
        template <typename T>
        concept INullCoalescable = requires (T t) {
            static_cast<bool> (t);
            *t;
        };
        template <typename OT>
        using OptionalType2ValueType = remove_cvref_t<decltype (*declval<OT> ())>;
        // ... whose value NullCoalesce can return a copy of: an optional - or a pointer, except to a polymorphic type (a copy made
        // through the base would lose the derived part) or a raw pointer to a character (that is a C string, not one character)
        template <typename T>
        concept INullCoalescableByValue =
            INullCoalescable<T> and
            (Common::IOptional<T> or
             (not is_polymorphic_v<OptionalType2ValueType<T>> and
              not(is_pointer_v<T> and
                  Common::IAnyOf<remove_cv_t<remove_pointer_t<T>>, char, signed char, unsigned char, wchar_t, char8_t, char16_t, char32_t>)));
        static_assert (INullCoalescableByValue<optional<int>>);
        static_assert (INullCoalescableByValue<optional<char>>); // an optional's char is one character
        static_assert (INullCoalescableByValue<const int*>);
        static_assert (INullCoalescableByValue<shared_ptr<int>>);
        static_assert (INullCoalescableByValue<unique_ptr<int>>);
        static_assert (not INullCoalescableByValue<const char*>);           // a C string, not a pointer to one character
        static_assert (not INullCoalescableByValue<shared_ptr<exception>>); // exception is polymorphic: a copy would lose the derived part
        static_assert (not INullCoalescableByValue<int>);                   // nothing to test for a value, or dereference
    }

    /**
     *  \brief The ?? operator of C# and JavaScript, which C++ lacks: o's value if it has one, else the default d - always returned
     *         as a value (a copy), never as a reference into the arguments
     *
     *  C#'s: https://docs.microsoft.com/en-us/dotnet/csharp/language-reference/operators/null-coalescing-operator; JavaScript's:
     *  https://developer.mozilla.org/en-US/docs/Web/JavaScript/Reference/Operators/Nullish_coalescing
     *
     *  o is an optional, or a pointer (a raw pointer, shared_ptr or unique_ptr - anything that tests as bool and dereferences).
     *  d is anything that converts to o's value type; if it is omitted, it is a default-constructed value. So NullCoalesce (o, d)
     *  is o ? *o : d, as a value. It returns a value for the reason std::optional::value_or () does: the result outlives the
     *  arguments, so NullCoalesce (f ()) is safe. Unlike value_or, NullCoalesce lets d be omitted.
     *
     *  Given a temporary optional, NullCoalesce moves the value out of it, rather than copying it.
     *
     *  Given two optionals (or two pointers), NullCoalesce (l, r) returns a copy of l if l has a value, and otherwise a copy of r.
     *
     *  Two kinds of pointer do not compile, because a copy of what they point to would be wrong: a pointer to a polymorphic type
     *  (the copy, made through the base, would lose the derived part - use the pointer itself instead), and a raw pointer to a
     *  character (a const char* is a C string, not a pointer to one character).
     *
     *  \par Example Usage
     *      \code
     *          optional<uint64_t> workingOrResidentSetSize = NullCoalesce (thisProcess.fWorkingSetSize, thisProcess.fResidentMemorySize);
     *          uint64_t useMemUsageSz = NullCoalesce (workingOrResidentSetSize, 1024);
     *          uint64_t useMemUsageSz2 = NullCoalesce (workingOrResidentSetSize);
     *
     *          // a pointer - raw, shared_ptr or unique_ptr - gives a copy of what it points to, else the default
     *          shared_ptr<int> configuredLimit = ...;                                  // null when no limit is configured
     *          int             limit           = NullCoalesce (configuredLimit, 10);   // configuredLimit != nullptr ? *configuredLimit : 10;
     *          const String*   nickname        = ...;                                  // null when there is none
     *          String          name            = NullCoalesce (nickname, fullName);    // nickname != nullptr ? *nickname : fullName;
     *      \endcode
     *
     *  \note Before Stroika v3.0d26, NullCoalesce returned a const T& into its arguments. That reference dangled once a temporary
     *        argument was destroyed - and always, given a default of another type (as 1024 above), which NullCoalesce converted
     *        to a temporary of its own.
     *
     *  @see ValueOf ()
     */
    template <Private_::INullCoalescableByValue OT, convertible_to<Private_::OptionalType2ValueType<OT>> DEFAULT_TYPE = Private_::OptionalType2ValueType<OT>>
    constexpr Private_::OptionalType2ValueType<OT> NullCoalesce (const OT& o, DEFAULT_TYPE&& d = DEFAULT_TYPE{});
    template <typename T, convertible_to<T> DEFAULT_TYPE = T>
    constexpr T NullCoalesce (optional<T>&& o, DEFAULT_TYPE&& d = DEFAULT_TYPE{}); ///< \brief the same, for a temporary optional: its value moved out, not copied
    template <Private_::INullCoalescable OT>
    constexpr OT NullCoalesce (const OT& l, const OT& r); ///< \brief a copy of l if it has a value, else of r - two optionals, or two pointers

    /**
     *  \brief Same as *t, but Requires that 't' is engaged.
     *  \note operator* for optional returns a const T& internal pointer, and so does this. That means the caller
     *        MAY need to be careful to finish using the result of the function before the end of the full expression calling ValueOf ().
     *        But again, this is the same as if they used *v, which is the obvious alternative.
     */
    template <typename T>
    constexpr const T& ValueOf (const optional<T>& t);

    /**
     */
    template <typename T, typename EXCEPT = bad_optional_access>
    const T& ValueOfOrThrow (const optional<T>& t, const EXCEPT& throwIfNull = {});

    /**
     * \brief if you can copy an IN_T to an OUT_T, you should be able to copy an optional<IN_T> to an optional<OUT_T>
     * 
     *  Actually, sometimes you can. But due to C++ one-step conversion operator rule, some cases where you would want this to work it doesn't.
     *  More likely though, you need to specify some other lambda todo the conversion of T like below:
     * 
     *  \par Example Usage
     *      \code
     *          optional<URI> ShowAsExternalURL;
     *          optional<String> s = OptionallyCopy<String>(ShowAsExternalURL,[](URI u) {return u.As<String>();})
     *      \endcode
     */
    template <typename OUT_T, Common::explicitly_convertible_to<OUT_T> IN_T>
    optional<OUT_T> OptionallyCopy (const optional<IN_T>& in);
    template <typename OUT_T, typename IN_T, invocable<IN_T> IN_TO_OUT_CONVERTER>
    optional<OUT_T> OptionallyCopy (const optional<IN_T>& in, IN_TO_OUT_CONVERTER&& cvt)
        requires (convertible_to<invoke_result_t<IN_TO_OUT_CONVERTER, IN_T>, optional<OUT_T>>);

    /**
     *  wrappers on std c++23 monadic optional support, til we can assume c++23
     */
    template <typename T, class F>
    constexpr auto And_Then (const optional<T>& o, F&& f)
    {
#if __cpp_lib_optional >= 202110L // the C++23 revision, which adds the monadic operations
        return o.and_then (forward<F> (f));
#else
        if (o.has_value ()) {
            return std::invoke (std::forward<F> (f), *o);
        }
        else {
            return std::remove_cvref_t<std::invoke_result_t<F, T>>{};
        }
#endif
    }
    /**
     *  wrappers on std c++23 monadic optional support, til we can assume c++23
     */
    template <typename T, class F>
    constexpr auto Or_Else (const optional<T>& o, F&& f)
    {
#if __cpp_lib_optional >= 202110L // the C++23 revision, which adds the monadic operations
        return o.or_else (forward<F> (f));
#else
        if (o.has_value ()) {
            return o;
        }
        else {
            return forward<F> (f) ();
        }
#endif
    }
    /**
     *  wrappers on std c++23 monadic optional support, til we can assume c++23
     */
    template <typename T, class F>
    constexpr auto Transform (const optional<T>& o, F&& f)
    {
#if __cpp_lib_optional >= 202110L // the C++23 revision, which adds the monadic operations
        return o.transform (forward<F> (f));
#else
        using U = std::remove_cv_t<std::invoke_result_t<F, T>>;
        if (o.has_value ()) {
            return optional<U>{forward<F> (f) (*o)};
        }
        else {
            return optional<U>{};
        }
#endif
    }

    /**
     *  'Constructor' taking const RHS_CONVERTIBLE_TO_OPTIONAL_OF_T* is to allow easier interoperability
     *  with code that uses null-pointers to mean 'is-missing': nullptr means missing, and if non null,
     *  dereference and copy.
     *
     *  \par Example Usage
     *      \code
     *          float*  d1 = nullptr;
     *          double* d2 = nullptr;
     *          EXPECT_TRUE (not OptionalFromNullable (d1).has_value ());
     *          EXPECT_TRUE (not OptionalFromNullable (d2).has_value ());
     *      \endcode
     */
    template <typename RHS_CONVERTIBLE_TO_OPTIONAL_OF_T, constructible_from<RHS_CONVERTIBLE_TO_OPTIONAL_OF_T> T = RHS_CONVERTIBLE_TO_OPTIONAL_OF_T>
    constexpr optional<T> OptionalFromNullable (const RHS_CONVERTIBLE_TO_OPTIONAL_OF_T* from);

    /**
     *  if lhs and rhs engaged, this returns *lhs + *rhs, and otherwise nullopt
     * 
     *  \note this used to use AccumulateIf() before Stroika 2.1b12, but that produced confusing results. This is
     *        slightly safer, I think, and if you want the AccumulateIf () semantics, call AccumulateIf()
     */
    template <typename T>
    optional<T> operator+ (const optional<T>& lhs, const optional<T>& rhs);
    template <typename T>
    optional<T> operator+ (const optional<T>& lhs, const T& rhs);
    template <typename T>
    optional<T> operator+ (const T& lhs, const optional<T>& rhs);

    /**
     *  if lhs and rhs engaged, this returns *lhs - *rhs, and otherwise nullopt
     * 
     *  \note this used to use AccumulateIf() before Stroika 2.1b12, but that produced confusing results. This is
     *        slightly safer, I think, and if you want the AccumulateIf () semantics, call AccumulateIf()
     */
    template <typename T>
    optional<T> operator- (const optional<T>& lhs, const optional<T>& rhs);
    template <typename T>
    optional<T> operator- (const optional<T>& lhs, const T& rhs);
    template <typename T>
    optional<T> operator- (const T& lhs, const optional<T>& rhs);

    /**
     *  if lhs and rhs engaged, this returns *lhs * *rhs, and otherwise nullopt
     * 
     *  \note this used to use AccumulateIf() before Stroika 2.1b12, but that produced confusing results. This is
     *        slightly safer, I think, and if you want the AccumulateIf () semantics, call AccumulateIf()
     */
    template <typename T>
    optional<T> operator* (const optional<T>& lhs, const optional<T>& rhs);
    template <typename T>
    optional<T> operator* (const optional<T>& lhs, const T& rhs);
    template <typename T>
    optional<T> operator* (const T& lhs, const optional<T>& rhs);

    /**
     *  if lhs and rhs engaged, this returns *lhs / *rhs, and otherwise nullopt
     * 
     *  \note this used to use AccumulateIf() before Stroika 2.1b12, but that produced confusing results. This is
     *        slightly safer, I think, and if you want the AccumulateIf () semantics, call AccumulateIf()
     */
    template <typename T>
    optional<T> operator/ (const optional<T>& lhs, const optional<T>& rhs);
    template <typename T>
    optional<T> operator/ (const optional<T>& lhs, const T& rhs);
    template <typename T>
    optional<T> operator/ (const T& lhs, const optional<T>& rhs);

}

/*
 ********************************************************************************
 ***************************** Implementation Details ***************************
 ********************************************************************************
 */
#include "Optional.inl"

#endif /*_Stroika_Foundation_Memory_Optional_h_*/
