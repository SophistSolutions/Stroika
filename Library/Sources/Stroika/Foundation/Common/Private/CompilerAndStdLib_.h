/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#ifndef _Stroika_Foundation_Common_Private_CompilerAndStdLib_h_
#define _Stroika_Foundation_Common_Private_CompilerAndStdLib_h_ 1

/*
 * This file is a private Stroika implementation detail, and shouldn't be included directly.
 * Its used by StroikaConfig.h - optionally included there -
 * to help implement the set of Stroika public configuration defines.
 */

/**
 *  Often helpful in printout out warning etc messages
 *
 *      \par Example Usage:
 *           \code
 *              #define THREE 3
 *              #pragma message "The name of THREE: " _Stroika_Foundation_STRINGIFY_(THREE)
 *              #pragma message "The value of THREE: " _Stroika_Foundation_STRINGIFY2_(THREE)
 *          \endcode
 *          The name of THREE: THREE
 *          The value of THREE: 3
 */
#ifndef _Stroika_Foundation_STRINGIFY_
#define _Stroika_Foundation_STRINGIFY_(x) #x
#endif
#ifndef _Stroika_Foundation_STRINGIFY2_
#define _Stroika_Foundation_STRINGIFY2_(x) _Stroika_Foundation_STRINGIFY_ (x)
#endif

#if defined(__cplusplus)

/**
 *  https://github.com/cplusplus/draft/releases/download/n4868/n4868.pdf (search for __cplusplus)
 *  c++20
 */
#define qStroika_Foundation_Common_cplusplus_20 202002L

/**
 *  https://www.open-std.org/JTC1/SC22/WG21/docs/papers/2023/n4950.pdf (search for __cplusplus)
 *  c++23
 */
#define qStroika_Foundation_Common_cplusplus_23 202302L

/**
 *  DEPRECATED since Stroika v3.0d25 - use qStroika_Foundation_Common_cplusplus_20 / _23 ('q' names a macro - see
 *  Design-Overview.md "'q' versus 'k'"). A macro cannot be marked [[deprecated]], so these just remain, until removed.
 */
#define kStrokia_Foundation_Common_cplusplus_20 qStroika_Foundation_Common_cplusplus_20
#define kStrokia_Foundation_Common_cplusplus_23 qStroika_Foundation_Common_cplusplus_23 ///< DEPRECATED since Stroika v3.0d25

/**
 *  \brief The C++ version being compiled: __cplusplus, except on MSVC, which leaves __cplusplus at 199711L unless given
 *         /Zc:__cplusplus (by design, for compatibility), and puts the real value in _MSVC_LANG.
 *
 *  Use this, not __cplusplus, in any #if that MSVC may evaluate. To test for a library feature, prefer its __cpp_lib_ macro.
 *
 *  \note MSVC reports /std:c++latest as 202400L (as of 19.44 and 19.51), so compare with >= or <, not ==.
 */
#if defined(_MSVC_LANG)
#define qStroika_Foundation_Common_cplusplus _MSVC_LANG
#else
#define qStroika_Foundation_Common_cplusplus __cplusplus
#endif

#if qStroika_Foundation_Common_cplusplus < qStroika_Foundation_Common_cplusplus_20
#pragma message("Stroika v3 requires at least C++ ISO/IEC 14882:2020(E) supported by the compiler (informally known as C++ 20)")
#endif

/*
 *******************************************************************
 *******************************************************************
 ******** CHECK / WARN about supported compilers/versions **********
 *******************************************************************
 *******************************************************************
 */
#include <climits> // include as little as possible but enuf to get LIBRARY defines like _LIBCPP_VERSION

/*
 *  @eee StroikaConfig.cpp
 *
 * We want to issue a warning about the compiler/build system compatibility flags, but we don't want to issue the warning for every file
 * compiled.
 *
 * That way -for the COMMON case of using Stroika with a NEWER compiler than has been tested, you get ONE message, not one per file in stroika. This isnt perfect, because
 * you only get the warning when building Stroika, not YOUR application. But it was really a PITA building stroika based apps using an older
 * stroika and getting so many warnings.
 *
 *     -- LGP 2017-08-24
 */
#if defined(__clang__)

#if defined(__APPLE__)
// Must check CLANG first, since CLANG also defines GCC
// see
//      clang++-3.8 -dM -E - < /dev/null
#if (__clang_major__ < 17)
#define _STROIKA_CONFIGURATION_WARNING_                                                                                                    \
    "Warning: Stroika v3 does not support versions prior to APPLE clang++ 17 (XCode 16.3); XCode 16.4 and 26.3 are tested (older clang "   \
    "versions supported by Stroika v2.1)"
#endif
#if (__clang_major__ > 17)
#define _STROIKA_CONFIGURATION_WARNING_                                                                                                    \
    "Info: Stroika untested with this version of clang++ (APPLE) - USING PREVIOUS COMPILER VERSION BUG DEFINES"
#define CompilerAndStdLib_AssumeBuggyIfNewerCheck_(X) 1
#endif
#else
// Must check CLANG first, since CLANG also defines GCC
// see
//      clang++-3.8 -dM -E - < /dev/null
#if (__clang_major__ < 15)
#define _STROIKA_CONFIGURATION_WARNING_                                                                                                    \
    "Warning: Stroika v3 does not support versions prior to clang++ 15 (non-apple); note that Stroika v2.1 supports earlier clang "        \
    "versions"
#endif
#if (__clang_major__ > 22)
#define _STROIKA_CONFIGURATION_WARNING_                                                                                                    \
    "Info: Stroika untested with this version of clang++ - (>22.x) USING PREVIOUS COMPILER VERSION BUG DEFINES"
#define CompilerAndStdLib_AssumeBuggyIfNewerCheck_(X) 1
#endif
#endif

#elif defined(__GNUC__)

#if __GNUC__ < 11
#define _STROIKA_CONFIGURATION_WARNING_                                                                                                    \
    "Warning: Stroika v3 does not support versions prior to GCC 11 (v2.1 supports g++7 and later, v2.0 supports g++5 and g++6 and g++-7)"
#endif
#if __GNUC__ > 16
#define _STROIKA_CONFIGURATION_WARNING_                                                                                                    \
    "Info: This version of Stroika (consider newer Stroika) untested with this version of GCC - USING PREVIOUS COMPILER VERSION BUG "      \
    "DEFINES"
#define CompilerAndStdLib_AssumeBuggyIfNewerCheck_(X) 1
#endif

#elif defined(_MSC_VER)

// v143 14.3 to 14.4    1930 to 1949    Visual Studio 2022 (All updates)
// "C:/Program Files/Microsoft Visual Studio/2022/Community/VC/Tools/MSVC/14.44.35207/bin/HostX64/x64/cl.exe" -v
//            Microsoft (R) C/C++ Optimizing Compiler Version 19.44.35227 for x64
#define _MSC_VER_2k22_17Pt14_ 1944

//v145  14.5    1950 and above  Visual Studio 2026
// "C:/Program Files/Microsoft Visual Studio/18/Community/VC/Tools/MSVC/14.51.36231/bin/HostX64/x64/cl.exe" -v
//              Microsoft (R) C/C++ Optimizing Compiler Version 19.51.36244 for x64
#define _MSC_VER_v145_1951_ 1951
// "C:/Program Files/Microsoft Visual Studio/18/Community/VC/Tools/MSVC/14.52.37025/bin/HostX64/x64/cl.exe" -v
//              Microsoft (R) C/C++ Optimizing Compiler Version 19.52.37029 for x64
#define _MSC_VER_v145_1952_ 1952

// We COULD look at _MSC_FULL_VER but changes too often and too rarely makes a difference: just assume all bug defines the same for a given _MSC_VER
#if _MSC_VER < _MSC_VER_2k22_17Pt14_
#define _STROIKA_CONFIGURATION_WARNING_                                                                                                    \
    "Warning: Stroika v3 does not support versions prior to Microsoft Visual Studio.net 2022 17.14 (update Visual Studio 2022; Stroika "   \
    "v2.1 supports older versions)"
#elif _MSC_VER <= _MSC_VER_v145_1952_
// We COULD look at _MSC_FULL_VER but changes too often and too rarely makes a difference: just assume all bug defines the same for a given _MSC_VER
#else
#define _STROIKA_CONFIGURATION_WARNING_                                                                                                    \
    "Warning: This version of Stroika (check newer version of Stroika) is untested with this release (newer than Visual Studio 2026 "      \
    "/ _MSC_VER 1952) of Microsoft Visual "                                                                                                \
    "Studio.net / Visual C++ - USING "                                                                                                     \
    "PREVIOUS COMPILER VERSION BUG DEFINES"
#define CompilerAndStdLib_AssumeBuggyIfNewerCheck_(X) 1
#endif

#else

#define _STROIKA_CONFIGURATION_WARNING_                                                                                                    \
    "Warning: Stroika does recognize the compiler being used. It may work, but you may need to update some of the other defines for what " \
    "features are supported by your compiler."

#endif

/*
 *  If using libc++, require version 11 or later, since 
 *  version 10 missing new chrono code (and more?)
 * 
 *      NOTE ON _LIBCPP_VERSION  went from 15000 (5 digits) to 160000 (6 digits)
 */
#if defined(_LIBCPP_VERSION)
#if _LIBCPP_VERSION < 15000
#error "Stroika v3 requires a more c++-20 compliant version of std-c++ library than libc++14 (missing new chrono/span code for example); try newer libc++, older version of Stroika (e.g. 2.1), or libstdc++"
#endif
#endif

/* 
 * to find glibc version

        g++-11 foo.cpp

foo.cpp:
    #include <iostream>

    int main ()
    {
    using namespace std;
    #ifdef __GLIBCXX__
    cerr << "__GLIBCXX__=" << __GLIBCXX__ << "\n";
    #endif
    #ifdef _GLIBCXX_RELEASE
    cerr << "_GLIBCXX_RELEASE=" << _GLIBCXX_RELEASE << "\n";
    #endif
    #ifdef _LIBCPP_VERSION
    cerr << "_LIBCPP_VERSION=" << _LIBCPP_VERSION << "\n";
    #endif
    return 0;
    }

 prints __GLIBCXX__=20180728
 */
//#define GLIBCXX_10x_ 20200930
//#define GLIBCXX_11x_ 20210427
//#define GLIBCXX_11x_ 20210923
// DONT define GLIBCXX_11x_ cuz WAY too much of a moving target...

// NOTE SURE WHY THIS ISN'T (always) WORKING??? WORKS FOR 'THREE' case above - maybe these aren't really defined
// #pragma message "The value of __GLIBCXX__: " _Stroika_Foundation_STRINGIFY2_(__GLIBCXX__)
// #pragma message "The value of _GLIBCXX_RELEASE: " _Stroika_Foundation_STRINGIFY2_(_GLIBCXX_RELEASE)
// #pragma message "The value of _LIBCPP_VERSION: " _Stroika_Foundation_STRINGIFY2_(_LIBCPP_VERSION)
// #pragma message "The value of __cpp_lib_three_way_comparison: " _Stroika_Foundation_STRINGIFY2_(__cpp_lib_three_way_comparison)
// #pragma message "The value of __cpp_impl_three_way_comparison: " _Stroika_Foundation_STRINGIFY2_(__cpp_impl_three_way_comparison)

/*
 *
 *  Stroika supports a wide variety of compilers with a wide variety of bugs and degrees of C++ standards conformance.
 *
 *  If you see the compile message "USING PREVIOUS COMPILER VERSION BUG DEFINES" - Stroika will use the set of bug defines
 *  from the most recent version of the compiler available. That may nor may not work.
 *
 *  To FIX Stroika - force this true, and then add // in front of #ifndef       CompilerAndStdLib_AssumeBuggyIfNewerCheck_ and its endif,
 *  and go through and test and adjust each bug define for the new version of the compiler.
 *
 *  Not every bug define goes through CompilerAndStdLib_AssumeBuggyIfNewerCheck_: one for an issue not expected to be fixed in
 *  a later release, whose workaround stays correct if it is anyway, is just defined for that compiler, with no version list
 *  to maintain (e.g. qCompilerAndStdLib_NO_UNIQUE_ADDR_IgnoredAndMustUseMSVCNOUNIQUE).
 *
 */
#ifndef CompilerAndStdLib_AssumeBuggyIfNewerCheck_
#define CompilerAndStdLib_AssumeBuggyIfNewerCheck_(X) (X)
#endif

// C++20 requires <version>; it defines the __cpp_lib_ macros, _GLIBCXX_RELEASE and _LIBCPP_VERSION
#include <version>

/*
 *******************************************************************
 *******************************************************************
 **************** Define Features (and Bug Workarounds) ************
 *******************************************************************
 *******************************************************************
 */
//static_assert (__cpp_lib_atomic_shared_ptr >= 201711, "Stroika v3 requires __cpp_lib_atomic_shared_ptr >= 201711");   -- sadly fails on xcode 14.3, so must live with no having this...

/*
Test.cpp:1109:93: error: no viable constructor or deduction guide for deduction of template arguments of 'span'
            ScanDetails_ sd2 = doRead_ (Streams::ExternallyOwnedSpanInputStream::New<byte> (span{b}));

and (libc++ 15's span (Container&) -> span<Container::value_type> guide - so span<char> from a string_view not const):
Test.cpp:1467:66: error: no matching constructor for initialization of 'span<typename InlineBuffer<char, 4076>::value_type>' (aka 'span<char>')
                EXPECT_THROW (domFactory (Memory::BLOB{as_bytes (span{notXML})}.As<Streams::InputStream::Ptr<byte>> (), nullptr), BadFormatException)
*/

#ifndef qCompilerAndStdLib_span_requires_explicit_type_for_BLOBCVT_Buggy

#if defined(_LIBCPP_VERSION)
#define qCompilerAndStdLib_span_requires_explicit_type_for_BLOBCVT_Buggy (_LIBCPP_VERSION < 16000)
#else
#define qCompilerAndStdLib_span_requires_explicit_type_for_BLOBCVT_Buggy 0
#endif

#endif

#if __cpp_lib_chrono < 201611
#error "Stroika v3 requires c++20 chrono library support"
#endif

/**
* 
* https://gcc.gnu.org/bugzilla/show_bug.cgi?id=66944
* 
*   \note THIS bug requires TWO uses in a single translation unit - which doesn't happen anywhere in Stroika as of 2025-02-01 (but probably will soon).
*         And does happen in HearHE...
* 
 file included from /Sandbox/HearHE-Dev/ThirdPartyComponents/Stroika/StroikaRoot/Library/Sources/Stroika/Frameworks/Auth/Interceptor.h:12,
                 from /Sandbox/HearHE-Dev/Backend//Sources/WebServer.cpp:25:
/Sandbox/HearHE-Dev/ThirdPartyComponents/Stroika/StroikaRoot/Library/Sources/Stroika/Frameworks/Auth/CurrentIdentity.h:103:43: error: redefinition of ‘bool __tls_guard’
  103 |         static inline thread_local IDType sCurrent_;
      |                                           ^~~~~~~~~
In file included from /Sandbox/HearHE-Dev/ThirdPartyComponents/Stroika/StroikaRoot/Library/Sources/Stroika/Foundation/Execution/ThreadPool.h:14,
                 from /Sandbox/HearHE-Dev/ThirdPartyComponents/Stroika/StroikaRoot/Library/Sources/Stroika/Frameworks/WebServer/ConnectionManager.h:17,
                 from /Sandbox/HearHE-Dev/Backend//Sources/WebServer.cpp:26:
/Sandbox/HearHE-Dev/ThirdPartyComponents/Stroika/StroikaRoot/Library/Sources/Stroika/Foundation/Execution/Thread.h:761:76: note: ‘bool __tls_guard’ previously declared here
  761 |             static inline thread_local weak_ptr<Rep_>                      sCurrentThreadRep_;
      |                                                                            ^~~~~~~~~~~~~~~~~~
/Sandbox/HearHE-Dev/ThirdPartyComponents/Stroika/StroikaRoot/Library/Sources/Stroika/Frameworks/Auth/CurrentIdentity.h:103: confused by earlier errors, bailing out
make[2]: *** [/Sandbox/HearHE-Dev/ThirdPartyComponents/Stroika/StroikaRoot/ScriptsLib/SharedBuildRules-Default.mk:27: /Sandbox/HearHE-Dev/IntermediateFiles/Debug/HearHE/Backend/WebServer.o] Error 1
make[2]: *** Waiting for unfinished jobs....
*/
#ifndef qCompilerAndStdLib_thread_local_static_inline_twice_Buggy

#if defined(__GNUC__) && !defined(__clang__)
// seen broken in G++ 14
// seen broken in G++ 15
// seen broken in G++ 16
#define qCompilerAndStdLib_thread_local_static_inline_twice_Buggy CompilerAndStdLib_AssumeBuggyIfNewerCheck_ ((__GNUC__ <= 16))
#else
#define qCompilerAndStdLib_thread_local_static_inline_twice_Buggy 0
#endif

#endif

/*
 *  g++ 13.3 and 14.2 - ubuntu 24.04's g++-13 and g++-14 - miscompile [[assume (A or B)]]: the code after it acts as if A were
 *  false. A Release build makes each Assert, Require and Ensure an [[assume]] (Debug/Assertions.h) - so with these compilers,
 *  none is.
 *
 *  Seen - each only in Release (-O2 + LTO), and each gone with its condition not assumed, or with A and B swapped:
 *      o   Memory::Insert (Memory/Common.inl): Require (intoLiveSpan.data () == intoReservedSpan.data () or
 *          (intoLiveSpan.size () == 0)) - so it moved none of the elements already there
 *      o   Add (span, Iterator*) of Containers::Concrete's Collection_Array, Collection_LinkedList, Collection_stdforward_list,
 *          SortedCollection_LinkedList, SortedCollection_SkipList and SortedCollection_stdmultiset: Require (oAddedI == nullptr
 *          or items.size () == 1) - so its `if (oAddedI != nullptr)` was dropped, and it wrote through the null pointer
 *      o   Streams::BufferedInputStream's unseekable rep, Read (): Assert (n != 0 or not fRealIn_.IsSeekable () or
 *          fRealIn_.IsAtEOF ()) - so it handed its caller none of the bytes it read (the Modbus server saw end-of-file)
 *      o   DataExchange::Variant::JSON::Reader, Reader_Number_ (): Require (initialChar == '-' or IsJSONDigit_ (initialChar)) -
 *          so a negative integer read as an unsigned 0 (seen without boost.json)
 *      o   more, not found: with just those not assumed, 7 regression test programs still crashed (in ProcessRunner::Run,
 *          listing network interfaces, ...); with no [[assume]] at all, every one passed - on both compilers (2026-11-11)
 *  A small program with the same [[assume]] compiled correctly: the optimizer's context decides. To keep [[assume]] for these
 *  compilers instead, each such assertion would take its Expression form (RequireExpression, AssertExpression: checked in
 *  Debug, never assumed). Before Stroika v3.0d26 this was qCompilerAndStdLib_MemoryInsertAt_Buggy, worked around with
 *  [[gnu::optimize ("O0")]] on the functions above, and an element-by-element Array::Insert.
 */
#ifndef qCompilerAndStdLib_assume_or_Buggy

#if defined(__GNUC__) && !defined(__clang__)
// seen broken in GCC 13.3 and 14.2 (ubuntu 24.04) - earlier 13 and 14 releases untested, so assumed broken too
// FIXED in GCC 13.4, 14.3 (ubuntu 26.04), 15 and 16
#define qCompilerAndStdLib_assume_or_Buggy ((__GNUC__ == 13 and __GNUC_MINOR__ < 4) or (__GNUC__ == 14 and __GNUC_MINOR__ < 3))
#else
#define qCompilerAndStdLib_assume_or_Buggy 0
#endif

#endif

/*
     Compiling Library/Sources/Stroika/Frameworks/Led/BiDiLayoutEngine.cpp ... 
In file included from /usr/include/x86_64-linux-gnu/c++/14/bits/c++config.h:887,
                 from /usr/include/c++/14/climits:41,
                 from /Sandbox/Stroika-Dev/Library/Sources/Stroika/Foundation/Configuration/Private/Defaults_CompilerAndStdLib_.h:46,
                 from /Sandbox/Stroika-Dev/Library/Sources/Stroika/Foundation/Configuration/StroikaConfig.h:18,
                 from /Sandbox/Stroika-Dev/Library/Sources/Stroika/Foundation/StroikaPreComp.h:7,
                 from ../StroikaPreComp.h:7,
                 from BiDiLayoutEngine.cpp:4:
/usr/include/c++/14/pstl/algorithm_impl.h: In function ‘_RandomAccessIterator __pstl::__internal::__brick_unique(_RandomAccessIterator, _RandomAccessIterator, _BinaryPredicate, std::true_type)’:
/usr/include/c++/14/pstl/algorithm_impl.h:1219:5: note: ‘#pragma message:  [Parallel STL message]: "Vectorized algorithm unimplemented, redirected to serial"’
 1219 |     _PSTL_PRAGMA_MESSAGE("Vectorized algorithm unimplemented, redirected to serial");
      |     ^~~~~~~~~~~~~~~~~~~~
/
*/
#ifndef qCompilerAndStdLib_PSTLWARNINGSPAM_Buggy

#if defined(__GNUC__) && !defined(__clang__)
// appears fixed in GCC 15
#define qCompilerAndStdLib_PSTLWARNINGSPAM_Buggy ((__GNUC__ == 14))
#else
#define qCompilerAndStdLib_PSTLWARNINGSPAM_Buggy 0
#endif

#endif

/**
 *  Spurious - fires on a call to a constexpr constructor that runs if (not is_constant_evaluated ()) {...}, directly or via a constexpr
 *  function it calls (e.g. Duration, Date), and only when optimizing. The warning points at the constructor call, so it must be
 *  suppressed at each call site, not in the library.
 *
Test.cpp: In function 'void {anonymous}::DoRegressionTests_DurationsDateTime_6_()':
Test.cpp:372:31: warning: value computed is not used [-Wunused-value]
  372 |         SharedContactsConfig_ tmp;
      |                               ^~~
 */
#ifndef qCompilerAndStdLib_arm_isConstantEvaluatedInCtor_UnusedValueWarning_Buggy

#if defined(__GNUC__) && !defined(__clang__) && defined(__arm__)
// broken in GCC 14.2 (ubuntu 24.04 cross-compile); fixed in GCC 14.3 (ubuntu 26.04 cross-compile) and GCC 15; aarch64 not affected
#define qCompilerAndStdLib_arm_isConstantEvaluatedInCtor_UnusedValueWarning_Buggy (__GNUC__ == 14 and __GNUC_MINOR__ < 3)
#else
#define qCompilerAndStdLib_arm_isConstantEvaluatedInCtor_UnusedValueWarning_Buggy 0
#endif

#endif

/**
 *  clang 15 mis-evaluates Memory::ISpan's requires-expression (a generic lambda that deduces span<T1, E1>) in some contexts:
 *  in String's constructors it takes ISpan<Character> to be true, so String{Sequence<Character>} (the Characters test) finds no
 *  constructor - "'!Memory::ISpan<Character>' evaluated to false". The concept alone, as a static_assert, gets the same
 *  cases right, so it depends on context. So on clang 15, ISpan is a plain type trait instead. clang 16 and later get it
 *  right (verified 2026-09-29, clang 16-22, libc++ and libstdc++, by forcing this to 0).
 *
 *  CI's codeql-analyze job sets it to 1 too - see qCompilerAndStdLib_template_concept_matcher_requires_Buggy.
 */
#ifndef qCompilerAndStdLib_ISpanMisevaluatedInContext_Buggy

#if defined(__clang__)
#define qCompilerAndStdLib_ISpanMisevaluatedInContext_Buggy CompilerAndStdLib_AssumeBuggyIfNewerCheck_ ((__clang_major__ <= 15))
#else
#define qCompilerAndStdLib_ISpanMisevaluatedInContext_Buggy 0
#endif

#endif

/*


./../DataExchange/XML/Schema.inl:40:34: error: out-of-line declaration of 'As' does not match any declaration in 'Stroika::Foundation::DataExchange::XML::Schema::Ptr'
   40 |     XML::DOM::Document::Ptr Ptr::As ();
      |                                  ^~
./../DataExchange/XML/Schema.inl:68:34: error: out-of-line declaration of 'As' does not match any declaration in 'Stroika::Foundation::DataExchange::XML::Schema::Ptr'
   68 |     XML::DOM::Document::Ptr Ptr::As (const Providers::IDOMProvider& p);



In file included from Test.cpp:16:
In file included from /Sandbox/Stroika-Dev/Library/Sources/Stroika/Foundation/Containers/Concrete/Mapping_stdhashmap.h:157:
/Sandbox/Stroika-Dev/Library/Sources/Stroika/Foundation/Containers/Factory/../Concrete/Mapping_stdhashmap.inl:267:61: error: out-of-line definition of 'Mapping_stdhashmap<KEY_TYPE, MAPPED_VALUE_TYPE>' does not match any declaration in 'Mapping_stdhashmap<KEY_TYPE, MAPPED_VALUE_TYPE>'
    inline Mapping_stdhashmap<KEY_TYPE, MAPPED_VALUE_TYPE>::Mapping_stdhashmap (ITERABLE_OF_ADDABLE&& src)
                                                            ^~~~~~~~~~~~~~~~~~
/Sandbox/Stroika-Dev/Library/Sources/Stroika/Foundation/Containers/Factory/../Concrete/Mapping_stdhashmap.inl:283:61: error: out-of-line definition of 'Mapping_stdhashmap<KEY_TYPE, MAPPED_VALUE_TYPE>' does not match any declaration in 'Mapping_stdhashmap<KEY_TYPE, MAPPED_VALUE_TYPE>'
    inline Mapping_stdhashmap<KEY_TYPE, MAPPED_VALUE_TYPE>::Mapping_stdhashmap (HASH&& hasher, KEY_EQUALS_COMPARER&& keyComparer, ITERABLE_OF_ADDABLE&& src)
                                                            ^~~~~~~~~~~~~~~~~~
2 errors generated.
make[4]: *** [/Sandbox/Stroika-Dev//ScriptsLib/SharedBuildRules-Default.mk:30: /Sandbox/Stroika-Dev/IntermediateFiles/clang++-10-debug/

 file included from ./CodeCvt.h:469:
./CodeCvt.inl:591:53: error: out-of-line definition of 'New' does not match any declaration in 'Stroika::Foundation::Characters::CodeCvt::Options'
  591 |     constexpr inline auto CodeCvt<CHAR_T>::Options::New (typename CodeCvt<FROM_CHAR_T_OPTIONS>::Options o) -> Options
      |                                                     ^~~
1 e

 file included from /Users/lewis/Sandbox/StroikaDev/Library/Sources/Stroika/Foundation/Containers/DataStructures/SkipList.h:653:
/Users/lewis/Sandbox/StroikaDev/Library/Sources/Stroika/Foundation/Containers/DataStructures/SkipList.inl:252:51: error: out-of-line definition of 'Find' does not match any declaration in 'SkipList<KEY_TYPE, MAPPED_TYPE, TRAITS>'
    auto SkipList<KEY_TYPE, MAPPED_TYPE, TRAITS>::Find (FUNCTION&& firstThat) const -> ForwardIterator
                                                  ^~~~
1

clang++-17 only (15, 16 and 18 accept it): a member template of a nested class defined outside its class, its type-constraint
naming the enclosing class template's parameter:
.../Execution/Synchronized.inl:620:53: error: out-of-line definition of 'Wait' does not match any declaration in 'Stroika::Foundation::Execution::Synchronized::WriteLock'
  620 |     inline void Synchronized<T, TRAITS>::WriteLock::Wait (PREDICATE&& readyToWake)
      |                                                     ^~~~
*/

#ifndef qCompilerAndStdLib_RequiresNotMatchInlineOutOfLineForTemplateClassBeingDefined_Buggy

#if defined(__clang__) && !defined(__APPLE__)
// still broken in clang++ 15
// still broken in clang++ 16
// still broken in clang++ 17
// still broken in clang++ 18
// appears fixed for clang++19
#define qCompilerAndStdLib_RequiresNotMatchInlineOutOfLineForTemplateClassBeingDefined_Buggy                                               \
    CompilerAndStdLib_AssumeBuggyIfNewerCheck_ ((__clang_major__ <= 18))
#else
#define qCompilerAndStdLib_RequiresNotMatchInlineOutOfLineForTemplateClassBeingDefined_Buggy 0
#endif

#endif

/*
 *  A default argument (= {}) of a class's member, of a type nested in that class with default member initializers - typically
 *  an Options struct - so the class takes two constructors instead (Foo (); Foo (const Options&);). The standard has not
 *  settled whether this is legal (https://cplusplus.github.io/CWG/issues/2335.html, "Drafting" since 2017; CWG's direction
 *  is to parse such initializers when needed). MSVC accepts it. GCC 17 accepts it only where every such initializer does no
 *  name lookup (https://gcc.gnu.org/bugzilla/show_bug.cgi?id=96645, r17-2718) - not, say, String f{Characters::kEOL<char>}.
 *
 *      struct Writer {
 *          struct Options {
 *              bool fPrettyPrint{true};
 *          };
 *          Writer (const Options& options = {});
 *      };
 *
 *  g++-16:
 *      probe.cpp:5:39: error: could not convert '<brace-enclosed initializer list>()' from '<brace-enclosed initializer list>' to 'const Writer::Options&'
 *  clang++-22:
 *      probe.cpp:5:39: error: default member initializer for 'fPrettyPrint' needed within definition of enclosing class 'Writer' outside of member functions
 *
 *  Not only default arguments: a class nested beside such a type, holding a container of it (whose concept checks ask whether
 *  it is constructible), fails the same way - so CommandLine::OptionValues, which holds Options, is defined after CommandLine.
 *  g++-15:
 *      type_traits:3558:46: error: default member initializer for 'Stroika::Foundation::Execution::CommandLine::Option::fRequired' required before the end of its enclosing class
 */
#ifndef qCompilerAndStdLib_default_member_initializer_needed_within_enclosing_class_Buggy

#if defined(__clang__) && defined(__APPLE__)
#define qCompilerAndStdLib_default_member_initializer_needed_within_enclosing_class_Buggy                                                  \
    CompilerAndStdLib_AssumeBuggyIfNewerCheck_ ((__clang_major__ <= 17))
#elif defined(__clang__)
// still broken in clang++ 22 (https://github.com/llvm/llvm-project/issues/124088)
#define qCompilerAndStdLib_default_member_initializer_needed_within_enclosing_class_Buggy                                                  \
    CompilerAndStdLib_AssumeBuggyIfNewerCheck_ ((__clang_major__ <= 22))
#elif defined(__GNUC__)
// still broken in g++ 16
#define qCompilerAndStdLib_default_member_initializer_needed_within_enclosing_class_Buggy                                                  \
    CompilerAndStdLib_AssumeBuggyIfNewerCheck_ ((__GNUC__ <= 16))
#else
#define qCompilerAndStdLib_default_member_initializer_needed_within_enclosing_class_Buggy 0
#endif

#endif

/*
s/13/Test.cpp ... 
In file included from Test.cpp:15:
/Sandbox/Stroika-Dev/Library/Sources/Stroika/Foundation/Cache/TimedCache.h:110:61: error: sorry, non-type template argument of type 'float' is not yet supported
                  float AUTOMATIC_PURGE_FREQUENCY_SECONDS = kDefaultAutomaticPurgeFrequency, bool AUTO_MARK_DATA_AS_REFRESHED_ON_EACH_WRITABLE_ACCESS = false>
                                                            ^
/Sandbox/Stroika-Dev/Library/Sources/Stroika/Foundation/Cache/TimedCache.h:110:25: error: template parameter missing a default argument
                  float AUTOMATIC_PURGE_FREQUENCY_SECONDS = kDefaultAutomaticPurgeFrequency, bool AUTO_MARK_DATA_AS_REFRESHED_ON_EACH_WRITABLE_ACCESS = false>
                        ^
                        */
#ifndef qCompilerAndStdLib_FloatNonTypeTemplateArgument_Buggy

#if defined(__clang__) && !defined(__APPLE__)
// still broken in clang++ 15
// still broken in clang++ 17
#define qCompilerAndStdLib_FloatNonTypeTemplateArgument_Buggy CompilerAndStdLib_AssumeBuggyIfNewerCheck_ ((__clang_major__ <= 17))
#else
#define qCompilerAndStdLib_FloatNonTypeTemplateArgument_Buggy 0
#endif

#endif

/*
 *  clang 15 cannot capture a structured binding in a lambda, which C++20 allows (P1091R3, P1381R1; clang 16 implements
 *  them). The workaround is to copy the binding into an ordinary variable, and capture that.
 *
 *      ProcessRunner.cpp:517:91: error: reference to local binding 'prDetails' declared in enclosing function 'Stroika::Foundation::Execution::ProcessRunner::Run'
 */
#ifndef qCompilerAndStdLib_NamedAutoLocalBindingNotCapturable_Buggy

#if defined(__clang__) && !defined(__APPLE__)
// still broken in clang++ 15
#define qCompilerAndStdLib_NamedAutoLocalBindingNotCapturable_Buggy CompilerAndStdLib_AssumeBuggyIfNewerCheck_ ((__clang_major__ <= 15))
#else
#define qCompilerAndStdLib_NamedAutoLocalBindingNotCapturable_Buggy 0
#endif

#endif
/*
/usr/bin/../lib/gcc/x86_64-linux-gnu/13/../../../../include/c++/13/concepts:153:30: error: substitution into constraint expression resulted in a non-constant expression
..../usr/bin/../lib/gcc/x86_64-linux-gnu/13/../../../../include/c++/13/type_traits:2386:41: fatal error: recursive template instantiation exceeded maximum depth of 1024
    auto declval() noexcept -> decltype(__declval<_Tp>(0))


/usr/lib/llvm-15/bin/../include/c++/v1/__concepts/constructible.h:28:26: error: substitution into constraint expression resulted in a non-constant expression
    destructible<_Tp> && is_constructible_v<_Tp, _Args...>;
                         ^~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~
....  constructible_from<_Tp, _Tp> && convertible_to<_Tp, _Tp>;
  ^~~~~~~~~~~~~~~~~~~~~~~~~~~~
/usr/lib/llvm-15/bin/../include/c++/v1/__concepts/constructible.h:47:3: note: while checking the satisfaction of concept 'move_constructible<Stroika::Foundation::Traversal::Iterable<int>>' requested here
  move_constructible<_Tp> &&
 */
#ifndef qCompilerAndStdLib_constructible_Buggy

#if defined(__clang__) && !defined(__APPLE__)
#define qCompilerAndStdLib_constructible_Buggy CompilerAndStdLib_AssumeBuggyIfNewerCheck_ ((__clang_major__ <= 15))
#else
#define qCompilerAndStdLib_constructible_Buggy 0
#endif

#endif

#ifndef qCompilerAndStdLib_default_initializable_broken_Buggy

#if defined(__clang__) && !defined(__APPLE__)
// not Apple's clang: fixed as of XCode 16, older than Stroika supports
#define qCompilerAndStdLib_default_initializable_broken_Buggy CompilerAndStdLib_AssumeBuggyIfNewerCheck_ ((__clang_major__ <= 15))
#else
#define qCompilerAndStdLib_default_initializable_broken_Buggy 0
#endif

#endif

/**
 *  Library/Sources/Stroika/Foundation/Characters/String.cpp ... 
In file included from String.cpp:17:
In file included from /Sandbox/Stroika-Dev/Library/Sources/Stroika/Foundation/Cryptography/Digest/Algorithm/SuperFastHash.h:11:
In file included from /Sandbox/Stroika-Dev/Library/Sources/Stroika/Foundation/Cryptography/Digest/Algorithm/../Digester.h:12:
In file included from /Sandbox/Stroika-Dev/Library/Sources/Stroika/Foundation/Memory/BLOB.h:454:
/Sandbox/Stroika-Dev/Library/Sources/Stroika/Foundation/Memory/BLOB.inl:22:59: error: out-of-line declaration of 'AsBase64' does not match any declaration in 'Stroika::Foundation::Memory::BLOB'
   22 |     Characters::String Stroika::Foundation::Memory::BLOB::AsBase64 () const;
      |                                                           ^~~~~~~~
/Sandbox/Stroika-Dev/Library/Sources/Stroika/Foundation/Memory/BLOB.inl:24:59: error: out-of-line declaration of 'AsBase64' does not match any declaration in 'Stroika::Foundation::Memory::BLOB'
   24 |     Characters::String Stroika::Foundation::Memory::BLOB::AsBase64 (const Cryptography::Encoding::Algorithm::Base64::Options& o) const;
      |                                                           ^~~~~~~~
/Sandbox/Stroika-Dev/Library/Sources/Stroika/Foundation/Memory/BLOB.inl:201:43: error: out-of-line declaration of 'As' does not match any declaration in 'Stroika::Foundation::Memory::BLOB'
  201 |     Streams::InputStream::Ptr<byte> BLOB::As () const;
      |                                           ^~


    NOTE - though VERY similar to (and probably same underlying bug) - diff from qCompilerAndStdLib_template_ForwardDeclareWithConceptsInTypenameCrasher in how we workaround
*/
#ifndef qCompilerAndStdLib_template_requires_doesnt_work_with_specialization_Buggy

#if defined(__clang__) && !defined(__APPLE__)
// first seen in Apple clang 16 (XCode 16), older than Stroika supports - so not defined for Apple's
// broken in  clang 17
// broken in  clang 18
// appears fixed for clang++19
#define qCompilerAndStdLib_template_requires_doesnt_work_with_specialization_Buggy                                                         \
    CompilerAndStdLib_AssumeBuggyIfNewerCheck_ ((__clang_major__ <= 18))
#else
#define qCompilerAndStdLib_template_requires_doesnt_work_with_specialization_Buggy 0
#endif

#endif

/*
 *  MSVC 19.44 crashes compiling DateTime::As and ZoneNeutralDateTime::As defined after their classes (in their .inl files), as
 *  soon as a file instantiates them - though it compiles the same definitions in their classes. Each failure points at the
 *  definition's closing brace. Defined after their classes, TimeOfDay::As and DateTime::As_TP_ compile (2026-12-06):
 *
 *      DateTime.inl(173): fatal error C1001: Internal compiler error.
 *      (compiler file 'msc1.cpp', line 1589)
 *       To work around this problem, try simplifying or changing the program near the locations listed above.
 *      ...
 *      ZoneNeutralDateTime.inl(44): fatal error C1001: Internal compiler error.
 *      (compiler file 'msc1.cpp', line 1589)
 */
#ifndef qCompilerAndStdLib_member_template_defined_after_class_ICE_Buggy

#if defined(_MSC_VER)
// verified broken in _MSC_VER_2k22_17Pt14_ (cl 19.44.35207)
// appears fixed in _MSC_VER_v145_1952_ (cl 19.52.37025)
#define qCompilerAndStdLib_member_template_defined_after_class_ICE_Buggy                                                                   \
    CompilerAndStdLib_AssumeBuggyIfNewerCheck_ (_MSC_VER <= _MSC_VER_2k22_17Pt14_)
#else
#define qCompilerAndStdLib_member_template_defined_after_class_ICE_Buggy 0
#endif

#endif

/*

raspberrypi-g++-11-debug-sanitize_undefined - running on raspi

 UTFConvert.cpp:769:119: runtime error: reference binding to misaligned address 0x014a84e5 for type '<unknown>', which requires 2 byte alignment
0x014a84e5: note: pointer points here
 37 5c 02 b0 b5 8c b0  02 af f8 60 b9 60 7a 60  3b 60 00 23 bb 61 fb 68  fa 68 00 2a 03 d0 03 f0  03
             ^ 
*/
#ifndef qCompilerAndStdLib_arm_ubsan_callDirectFunInsteadOfThruLamdba_Buggy

#if defined(__GNUC__) && !defined(__clang__) && defined(__arm__)
// FIRST SEEN BROKEN IN GCC 11
// appears broken in GCC 12 (ubuntu 22.04 cross-compile)
#define qCompilerAndStdLib_arm_ubsan_callDirectFunInsteadOfThruLamdba_Buggy CompilerAndStdLib_AssumeBuggyIfNewerCheck_ (__GNUC__ <= 12)
#else
#define qCompilerAndStdLib_arm_ubsan_callDirectFunInsteadOfThruLamdba_Buggy 0
#endif

#endif

/*

raspberrypi-g++-11-debug-sanitize_undefined - running on raspi

==16331==ERROR: AddressSanitizer: stack-use-after-scope on address 0xbeb33b80 at pc 0x0049c10f bp 0xbeb33688 sp 0xbeb33694
WRITE of size 100 at 0xbeb33b80 thread T0
    #0 0x49c10c in __interceptor_memcpy (/tmp/Test43+0x6c10c)
    #1 0x6289ee in memcpy /usr/arm-linux-gnueabihf/include/bits/string_fortified.h:29
    #2 0x6289ee in Stroika::Foundation::Debug::Private_::Emitter::DoEmit_(wchar_t const*, wchar_t const*) /home/lewis/Sandbox/Stroika-Build-Dir-Ubuntu2204-Cross-Compile2RaspberryPi/Library/Sources/Stroika/Foundation/Debug/Trace.cpp:549
    #3 0x6336c8 in int Stroika::Foundation::Debug::Private_::Emitter::DoEmitMessage_<wchar_t>(unsigned int, wchar_t const*, wchar_t const*) /home/lewis/Sandbox/Stroika-Build-Dir-Ubuntu2204-Cross-Compile2RaspberryPi/Library/Sources/Stroika/Foundation/Debug/Trace.cpp:431
    #4 0x62928e in Stroika::Foundation::Debug::Private_::Emitter::EmitTraceMessage(wchar_t const*, ...) /home/lewis/Sandbox/Stroika-Build-Dir-Ubuntu2204-Cross-Compile2RaspberryPi/Library/Sources/Stroika/Foundation/Debug/Trace.cpp:299
    #5 0x6298ba in Stroika::Foundation::Debug::TraceContextBumper::~TraceContextBumper() /home/lewis/Sandbox/Stroika-Build-Dir-Ubuntu2204-Cross-Compile2RaspberryPi/Library/Sources/Stroika/Foundation/Debug/Trace.cpp:641
    #6 0x6298ba in Stroika::Foundation::Debug::TraceContextBumper::~TraceContextBumper() /home/lewis/Sandbox/Stroika-Build-Dir-Ubuntu2204-Cross-Compile2RaspberryPi/Library/Sources/Stroika/Foundation/Debug/Trace.cpp:630
    #7 0x5523cc in DoTests_ /home/lewis/Sandbox/Stroika-Build-Dir-Ubuntu2204-Cross-Compile2RaspberryPi/Tests/43/Test.cpp:376
    #8 0x55cb52 in DoRegressionTests_ /home/lewis/Sandbox/Stroika-Build-Dir-Ubuntu2204-Cross-Compile2RaspberryPi/Tests/43/Test.cpp:568
    #9 0x57ac3c in Stroika::TestHarness::PrintPassOrFail(void (*)()) ../TestHarness/TestHarness.cpp:89
    #10 0xb6d5a3bc in __libc_start_call_main ../sysdeps/nptl/libc_start_call_main.h:58
    #11 0xb6d5a4c4 in __libc_start_main_impl csu/libc-start.c:360

Address 0xbeb33b80 is located in stack of thread T0 at offset 128 in frame
    #0 0x6288e8 in Stroika::Foundation::Debug::Private_::Emitter::DoEmit_(wchar_t const*, wchar_t const*) /home/lewis/Sandbox/Stroika-Build-Dir-Ubuntu2204-Cross-Compile2RaspberryPi/Library/Sources/Stroika/Foundation/Debug/Trace.cpp:545

  This frame has 1 object(s):
    [48, 4152) 'buf' (line 548) <== Memory access at offset 128 is inside this variable
HINT: this may be a false positive if your program uses some custom stack unwind mechanism, swapcontext or vfork



ALSO SPERAETE BUG NOT REGULARLY TESTED COFNIG:
            <ConfigureCommandLine>configure raspberrypi-g++-12-debug-sanitize_address --config-tag Unix --config-tag raspberrypi --apply-default-debug-flags --only-if-has-compiler --trace2file enable --compiler-driver arm-linux-gnueabihf-g++-12 --sanitize none,address --cross-compiling true</ConfigureCommandLine>

lewis@raspberrypi:/tmp $ ./Test34
[==========] Running 19 tests from 1 test suite.
[----------] ...
[ RUN      ] Foundation_DataExchange_XML.SAX_PARSER_SchemaValidate
=================================================================
==7910==ERROR: AddressSanitizer: stack-use-after-scope on address 0xbeba8280 at pc 0x017ab839 bp 0xbeba8118 sp 0xbeba8118
WRITE of size 4 at 0xbeba8280 thread T0
    #0 0x17ab836 in Stroika::Foundation::Memory::InlineBuffer<wchar_t, 1024u>::InlineBuffer() ../Memory/InlineBuffer.inl:33
    #1 0x19f0ea4 in Stroika::Foundation::Characters::CodeCvt<wchar_t>::CodeCvt_WrapStdCodeCvt_<Stroika::Foundation::Characters::Private_::deletable_facet_<std::codecvt_byname<wchar_t, char, __mbstate_t> > >::CodeCvt_WrapStdCodeCvt_(Stroika::Foundation::Characters::CodeCvt<wchar_t>::Options const&, std::unique_ptr<Stroika::Foundation:
   ....
*/

#ifndef qCompilerAndStdLib_arm_asan_FaultStackUseAfterScope_Buggy

#if defined(__GNUC__) && !defined(__clang__) && defined(__arm__)
// FIRST SEEN BROKEN IN GCC 11
// appears broken in GCC 12 (ubuntu 22.04 cross-compile)
#define qCompilerAndStdLib_arm_asan_FaultStackUseAfterScope_Buggy CompilerAndStdLib_AssumeBuggyIfNewerCheck_ (__GNUC__ <= 12)
#else
#define qCompilerAndStdLib_arm_asan_FaultStackUseAfterScope_Buggy 0
#endif

#endif

/**
In file included from ObjectVariantMapper.h:1067,
                 from ObjectVariantMapper.cpp:22:
ObjectVariantMapper.inl: In instantiation of ‘static Stroika::Foundation::DataExchange::ObjectVariantMapper::TypeMappingDetails Stroika::Foundation::DataExchange::ObjectVariantMapper::MakeCommonSerializer_(const std::optional<_Tp>*) [with T = bool]’:
ObjectVariantMapper.inl:500:54:   required from ‘static Stroika::Foundation::DataExchange::ObjectVariantMapper::TypeMappingDetails Stroika::Foundation::DataExchange::ObjectVariantMapper::MakeCommonSerializer(ARGS&& ...) [with T = std::optional<bool>; ARGS = {}]’
ObjectVariantMapper.cpp:430:71:   required from here
ObjectVariantMapper.inl:584:47: internal compiler error: in tsubst_copy, at cp/pt.c:16891
  584 |             if (d.GetType () == VariantValue::eNull) {
      |                                 ~~~~~~~~~~~~~~^~~~~
Please submit a full bug report,
with preprocessed source if appropriate.
See <file:///usr/share/doc/gcc-11/README.Bugs> for instructions.
*/
#ifndef qCompilerAndStdLib_InternalCompilerErrorTSubCopy_Buggy

#if defined(__GNUC__) && !defined(__clang__)
#define qCompilerAndStdLib_InternalCompilerErrorTSubCopy_Buggy CompilerAndStdLib_AssumeBuggyIfNewerCheck_ (__GNUC__ <= 11)
#else
#define qCompilerAndStdLib_InternalCompilerErrorTSubCopy_Buggy 0
#endif

#endif

/**
GUID.cpp:91:40: warning: 'randomData' may be used uninitialized [-Wmaybe-uninitialized]
   91 |     bool haveRandomData = ::getentropy (randomData.data (), randomData.size ()) == 0;
      |                           ~~~~~~~~~~~~~^~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~
/usr/include/c++/11/array:176:7: note: by argument 1 of type 'const std::array<std::byte, 16>*' to 'constexpr std::array<_Tp, _Nm>::size_type std::array<_Tp, _Nm>::size() const [with _Tp = std::byte; long unsigned int _Nm = 16]' declared here
  176 |       size() const noexcept { return _Nm; }

g++ 11 warns when an uninitialized object's address goes to a const pointer - here size ()'s this - though size () reads
nothing. g++ 12 does not.
*/
#ifndef qCompilerAndStdLib_MaybeUninitializedConstMember_Buggy

#if defined(__GNUC__) && !defined(__clang__)
#define qCompilerAndStdLib_MaybeUninitializedConstMember_Buggy CompilerAndStdLib_AssumeBuggyIfNewerCheck_ (__GNUC__ <= 11)
#else
#define qCompilerAndStdLib_MaybeUninitializedConstMember_Buggy 0
#endif

#endif

/*
    http://stackoverflow.com/questions/15438968/vswprintf-fails-for-certain-unicode-codepoints-under-mac-os-x
    http://stackoverflow.com/questions/11713745/why-does-the-printf-family-of-functions-care-about-locale

    NOTE = http://www.unix.com/man-page/POSIX/3posix/vswprintf/ says there can be dependencies on the current locale, but
    only mentions for creating intergers - not for presense of unicode characters - which makes no apparent sense.

    NOTE - this comes up with processing with Format (e.g. DbgTrace) - of things that have been run through LimitLength () - which inserts a unicode elipsis character.
 */
#ifndef qCompilerAndStdLib_vswprintf_errantDependencyOnLocale_Buggy

#if defined(__APPLE__) && defined(__MACH__) /*qStroika_Platform_MacOS - not not including Defaults_Configuration_Common.h before here*/
#define qCompilerAndStdLib_vswprintf_errantDependencyOnLocale_Buggy 1
#else
#define qCompilerAndStdLib_vswprintf_errantDependencyOnLocale_Buggy 0
#endif

#endif

/*
 *     Assert (::sem_init (&fSem_, kpshared, defaultValue) == 0) failed in 'Stroika::Foundation::Execution::Platform::POSIX::SemWaitableEvent::SemWaitableEvent()'; SemWaitableEvent.cpp:26
ABORTING...
 *
 *     https://stackoverflow.com/questions/1413785/sem-init-on-os-x
 */
#ifndef qCompilerAndStdLib_unnamed_semaphores_Buggy

#if defined(__APPLE__) && defined(__MACH__) /*qStroika_Platform_MacOS - not not including Defaults_Configuration_Common.h before here*/
#define qCompilerAndStdLib_unnamed_semaphores_Buggy 1
#else
#define qCompilerAndStdLib_unnamed_semaphores_Buggy 0
#endif

#endif

/*
InternetMediaType.cpp:180:68: error: class template argument deduction failed:
  180 |         return Mapping<String, String>::SequentialThreeWayComparer{}(sortedMapping (lhs.fParameters_), sortedMapping (rhs.fParameters_));
      |                                                                    ^
InternetMediaType.cpp:180:68: error: no matching function for call to 'SequentialThreeWayComparer()'
In file included from ../Characters/../Containers/../Traversal/Iterable.h:1283,
                 from ../Characters/../Containers/Sequence.h:15,
                 from ../Characters/RegularExpression.h:11,
                 from InternetMediaType.cpp:6:
../Characters/../Containers/../Traversal/Iterable.inl:921:15: note: candidate: 'template<class T_THREEWAY_COMPARER> SequentialThreeWayComparer(const T_THREEWAY_COMPARER&)-> Stroika::Foundation::Traversal::Iterable<Stroika::Foundation::Common::KeyValuePair<Stroika::Foundation::Characters::String, Stroika::Foundation::Characters::String> >::SequentialThreeWayComparer<T_THREEWAY_COMPARER>'
  921 |     constexpr Iterable<T>::SequentialThreeWayComparer<T_THREEWAY_COMPARER>::SequentialThreeWayComparer (const T_THREEWAY_COMPARER& elementComparer)
      |               ^~~~~~~~~~~
../Characters/../Containers/../Traversal/Iterable.inl:921:15: note:   template argument deduction/substitution failed:
InternetMediaType.cpp:180:68: note:   couldn't deduce template parameter 'T_THREEWAY_COMPARER'
  180 |         return Mapping<String, String>::SequentialThreeWayComparer{}(sortedMapping (lhs.fParameters_), sortedMapping (rhs.fParameters_));


      Compiling Library/Sources/Stroika/Foundation/Execution/CommandLine.cpp ... 
InternetMediaType.cpp: In member function ‘std::strong_ordering Stroika::Foundation::DataExchange::InternetMediaType::THREEWAYCOMPARE_(const Stroika::Foundation::DataExchange::InternetMediaType&) const’:
InternetMediaType.cpp:122:68: error: class template argument deduction failed:
  122 |         return Mapping<String, String>::SequentialThreeWayComparer{}(sortedMapping (fParameters_), sortedMapping (rhs.fParameters_));
      |                                                                    ^
InternetMediaType.cpp:122:68: error: no matching function for call to ‘SequentialThreeWayComparer()’
InternetMediaType.cpp:122:68: note: there are 2 candidates


 */
#ifndef qCompilerAndStdLib_template_DefaultArgIgnoredWhenFailedDeduction_Buggy

#if defined(__GNUC__) && !defined(__clang__)
// VERIFIED BROKEN IN GCC 11
// VERIFIED BROKEN IN GCC 12
// VERIFIED BROKEN IN GCC 13
// VERIFIED BROKEN IN GCC 14
// VERIFIED BROKEN IN GCC 15
// VERIFIED BROKEN IN G++ 16
#define qCompilerAndStdLib_template_DefaultArgIgnoredWhenFailedDeduction_Buggy CompilerAndStdLib_AssumeBuggyIfNewerCheck_ (__GNUC__ <= 16)
#else
#define qCompilerAndStdLib_template_DefaultArgIgnoredWhenFailedDeduction_Buggy 0
#endif

#endif

/*
../Characters/StringBuilder.inl:114:27: error: no declaration matches ‘Stroika::Foundation::Characters::StringBuilder& Stroika::Foundation::Characters::StringBuilder::operator+=(APPEND_ARG_T&&) requires requires(Stroika::Foundation::Characters::StringBuilder& s, APPEND_ARG_T&& a) {s->Stroika::Foundation::Characters::StringBuilder::Append()((forward<APPEND_ARG_T>)(a));}’
  114 |     inline StringBuilder& StringBuilder::operator+= (APPEND_ARG_T&& a)
      |                           ^~~~~~~~~~~~~
In file included from CodePage.cpp:13:
../Characters/StringBuilder.h:99:35: note: candidate is: ‘template<class APPEND_ARG_T> Stroika::Foundation::Characters::StringBuilder& Stroika::Foundation::Characters::StringBuilder::operator+=(APPEND_ARG_T&&) requires requires(Stroika::Foundation::Characters::StringBuilder& s, APPEND_ARG_T&& a) {s->Stroika::Foundation::Characters::StringBuilder::Append()((forward<APPEND_ARG_T>)(a));}’
   99 |         nonvirtual StringBuilder& operator+= (APPEND_ARG_T&& a)
      |                                   ^~~~~~~~
../Characters/StringBuilder.h:47:11: note: ‘class Stroika::Foundation::Characters::StringBuilder’ defined here
   47 |     class StringBuilder {
      |           ^~~~~~~~~~~~~
In file included from ../Characters/StringBuilder.h:273,
                 from CodePage.cpp:13:
../Characters/StringBuilder.inl:122:27: error: no declaration matches ‘Stroika::Foundation::Characters::StringBuilder& Stroika::Foundation::Characters::StringBuilder::operator<<(APPEND_ARG_T&&) requires requires(Stroika::Foundation::Characters::StringBuilder& s, APPEND_ARG_T&& a) {s->Stroika::Foundation::Characters::StringBuilder::Append()((forward<APPEND_ARG_T>)(a));}’
  122 |     inline StringBuilder& StringBuilder::operator<< (APPEND_ARG_T&& a)
   
   */
#ifndef qCompilerAndStdLib_template_Requires_templateDeclarationMatchesOutOfLine_Buggy

#if defined(__GNUC__) && !defined(__clang__)
// VERIFIED BROKEN IN GCC 12
// VERIFIED BROKEN IN GCC 13
// VERIFIED BROKEN IN GCC 14
// VERIFIED BROKEN IN GCC 15
// VERIFIED BROKEN IN GCC gcc 16
#define qCompilerAndStdLib_template_Requires_templateDeclarationMatchesOutOfLine_Buggy                                                     \
    CompilerAndStdLib_AssumeBuggyIfNewerCheck_ (__GNUC__ <= 16)
#else
#define qCompilerAndStdLib_template_Requires_templateDeclarationMatchesOutOfLine_Buggy 0
#endif

#endif

/**
In file included from Test.cpp:12:
In file included from /Sandbox/Stroika-Dev/Library/Sources/Stroika/Foundation/Containers/Concrete/SparseDataHyperRectangle_stdmap.h:6:
In file included from /Sandbox/Stroika-Dev/Library/Sources/Stroika/Foundation/Containers/Concrete/../SparseDataHyperRectangle.h:78:
In file included from /Sandbox/Stroika-Dev/Library/Sources/Stroika/Foundation/Containers/Concrete/../SparseDataHyperRectangle.inl:7:
In file included from /Sandbox/Stroika-Dev/Library/Sources/Stroika/Foundation/Containers/Concrete/../Factory/SparseDataHyperRectangle_Factory.h:109:
In file included from /Sandbox/Stroika-Dev/Library/Sources/Stroika/Foundation/Containers/Concrete/../Factory/SparseDataHyperRectangle_Factory.inl:14:
In file included from /Sandbox/Stroika-Dev/Library/Sources/Stroika/Foundation/Containers/Concrete/SparseDataHyperRectangle_stdmap.h:74:
/Sandbox/Stroika-Dev/Library/Sources/Stroika/Foundation/Containers/Concrete/SparseDataHyperRectangle_stdmap.inl:116:21: warning: macro expansion producing 'defined' has undefined behavior [-Wexpansion-to-defined]
  116 |                 #if qCompilerAndStdLib_template_map_tuple_insert_Buggy && 0
      |                     ^
/Sandbox/Stroika-Dev/Library/Sources/Stroika/Foundation/Configuration/Private/Defaults_CompilerAndStdLib_.h:1278:132: note: expanded from macro 'qCompilerAndStdLib_template_map_tuple_insert_Buggy'
 1278 | #define qCompilerAndStdLib_template_map_tuple_insert_Buggy  CompilerAndStdLib_AssumeBuggyIfNewerCheck_ (__clang_major__ == 17) and defined (__GLIBCXX__)
      |                                                                                                                                    ^
In file included from Test.cpp:8:
In file included from /usr/bin/../lib/gcc/x86_64-linux-gnu/13/../../../../include/c++/13/iostream:41:
In file included from /usr/bin/../lib/gcc/x86_64-linux-gnu/13/../../../../include/c++/13/ostream:40:
In file included from /usr/bin/../lib/gcc/x86_64-linux-gnu/13/../../../../include/c++/13/ios:44:
In file included from /usr/bin/../lib/gcc/x86_64-linux-gnu/13/../../../../include/c++/13/bits/ios_base.h:41:
In file included from /usr/bin/../lib/gcc/x86_64-linux-gnu/13/../../../../include/c++/13/bits/locale_classes.h:40:
In file included from /usr/bin/../lib/gcc/x86_64-linux-gnu/13/../../../../include/c++/13/string:58:
In file included from /usr/bin/../lib/gcc/x86_64-linux-gnu/13/../../../../include/c++/13/bits/memory_resource.h:41:
In file included from /usr/bin/../lib/gcc/x86_64-linux-gnu/13/../../../../include/c++/13/bits/uses_allocator_args.h:38:
/usr/bin/../lib/gcc/x86_64-linux-gnu/13/../../../../include/c++/13/tuple:691:2: error: pack expansion contains parameter pack '_UTypes' that has a different length (1 vs. 2) from outer parameter packs
  691 |         using __convertible = __and_<is_convertible<_UTypes, _Types>...>;
      |         ^~~~~
/usr/bin/../lib/gcc/x86_64-linux-gnu/13/../../../../include/c++/13/tuple:853:27: note: in instantiation of template type alias '__convertible' requested here
  853 |           = _TCC<true>::template __convertible<_Args...>::value;
      |                                  ^
/usr/bin/../lib/gcc/x86_64-linux-gnu/13/../../../../include/c++/13/tuple:948:12: note: in instantiation of static data member 'std::tuple<std::tuple<unsigned long, unsigned long> &&>::__convertible<unsigned long &, unsigned long &>' requested here
  948 |         explicit(!__convertible<_UElements&...>)
      |                   ^
/usr/bin/../lib/gcc/x86_64-linux-gnu/13/../../../../include/c++/13/tuple:2000:36: note: while substituting deduced template arguments into function template 'tuple' [with _UElements = <unsigned long, unsigned long>]
 2000 |     { return tuple<_Elements&&...>(std::forward<_Elements>(__args)...); }
      |                                    ^
/usr/bin/../lib/gcc/x86_64-linux-gnu/13/../../../../include/c++/13/bits/stl_map.h:992:11: note: in instantiation of function template specialization 'std::forward_as_tuple<std::tuple<unsigned long, unsigned long>>' requested here
  992 |                                  std::forward_as_tuple(std::move(__k)),
      |                                       ^
/usr/bin/../lib/gcc/x86_64-linux-gnu/13/../../../../include/c++/13/debug/map.h:406:24: note: in instantiation of function template specialization 'std::__cxx1998::map<std::tuple<unsigned long, unsigned long>, int>::insert_or_assign<int &>' requested here
  406 |           auto __res = _Base::insert_or_assign(std::move(__k),
      |                               ^
/Sandbox/Stroika-Dev/Library/Sources/Stroika/Foundation/Containers/Concrete/SparseDataHyperRectangle_stdmap.inl:124:28: note: (skipping 5 contexts in backtrace; use -ftemplate-backtrace-limit=0 to see all)
  124 |                     fData_.insert_or_assign (tuple<INDEXES...>{indexes...}, v);
      |                            ^
/usr/bin/../lib/gcc/x86_64-linux-gnu/13/../../../../include/c++/13/bits/shared_ptr.h:464:4: note: in instantiation of function template specialization 'std::__shared_ptr<Stroika::Foundation::Containers::Concrete::SparseDataHyperRectangle_stdmap<int, unsigned long, unsigned long>::Rep_>::__shared_ptr<Stroika::Foundation::Memory::BlockAllocator<Stroika::Foundation::Containers::Concrete::SparseDataHyperRectangle_stdmap<int, unsigned long, unsigned long>::Rep_>, int &>' requested here
  464 |         : __shared_ptr<_Tp>(__tag, std::forward<_Args>(__args)...)
      |           ^
/usr/bin/../lib/gcc/x86_64-linux-gnu/13/../../../../include/c++/13/bits/shared_ptr.h:992:14: note: in instantiation of function template specialization 'std::shared_ptr<Stroika::Foundation::Containers::Concrete::SparseDataHyperRectangle_stdmap<int, unsigned long, unsigned long>::Rep_>::shared_ptr<Stroika::Foundation::Memory::BlockAllocator<Stroika::Foundation::Containers::Concrete::SparseDataHyperRectangle_stdmap<int, unsigned long, unsigned long>::Rep_>, int &>' requested here
  992 |       return shared_ptr<_Tp>(_Sp_alloc_shared_tag<_Alloc>{__a},
      |              ^
/Sandbox/Stroika-Dev/Library/Sources/Stroika/Foundation/Memory/BlockAllocated.inl:63:20: note: in instantiation of function template specialization 'std::allocate_shared<Stroika::Foundation::Containers::Concrete::SparseDataHyperRectangle_stdmap<int, unsigned long, unsigned long>::Rep_, Stroika::Foundation::Memory::BlockAllocator<Stroika::Foundation::Containers::Concrete::SparseDataHyperRectangle_stdmap<int, unsigned long, unsigned long>::Rep_>, int &>' requested here
   63 |             return allocate_shared<T> (BlockAllocator<T>{}, forward<ARGS_TYPE> (args)...);
      |                    ^
/Sandbox/Stroika-Dev/Library/Sources/Stroika/Foundation/Containers/Concrete/SparseDataHyperRectangle_stdmap.inl:207:29: note: in instantiation of function template specialization 'Stroika::Foundation::Memory::MakeSharedPtr<Stroika::Foundation::Containers::Concrete::SparseDataHyperRectangle_stdmap<int, unsigned long, unsigned long>::Rep_, int &>' requested here
  207 |         : inherited{Memory::MakeSharedPtr<Rep_> (defaultItem)}
      |                             ^
Test.cpp:51:49: note: in instantiation of member function 'Stroika::Foundation::Containers::Concrete::SparseDataHyperRectangle_stdmap<int, unsigned long, unsigned long>::SparseDataHyperRectangle_stdmap' requested here
   51 |                 DataHyperRectangleN<int, 2> x = Concrete::SparseDataHyperRectangle_stdmapN<int, 2>{};
      |                                                 ^
In file included from Test.cpp:8:
In file included from /usr/bin/../lib/gcc/x86_64-linux-gnu/13/../../../../include/c++/13/iostream:41:
In file included from /usr/bin/../lib/gcc/x86_64-linux-gnu/13/../../../../include/c++/13/ostream:40:
In file included from /usr/bin/../lib/gcc/x86_64-linux-gnu/13/../../../../include/c++/13/ios:44:
In file included from /usr/bin/../lib/gcc/x86_64-linux-gnu/13/../../../../include/c++/13/bits/ios_base.h:41:
In file included from /usr/bin/../lib/gcc/x86_64-linux-gnu/13/../../../../include/c++/13/bits/locale_classes.h:40:
In file included from /usr/bin/../lib/gcc/x86_64-linux-gnu/13/../../../../include/c++/13/string:58:
In file included from /usr/bin/../lib/gcc/x86_64-linux-gnu/13/../../../../include/c++/13/bits/memory_resource.h:41:
In file included from /usr/bin/../lib/gcc/x86_64-linux-gnu/13/../../../../include/c++/13/bits/uses_allocator_args.h:38:
/usr/bin/../lib/gcc/x86_64-linux-gnu/13/../../../../include/c++/13/tuple:691:2: error: pack expansion contains parameter pack '_UTypes' that has a different length (1 vs. 2) from outer parameter packs
  691 |         using __convertible = __and_<is_convertible<_UTypes, _Types>...>;
      |         ^~~~~
/usr/bin/../lib/gcc/x86_64-linux-gnu/13/../../../../include/c++/13/tuple:853:27: note: in instantiation of template type alias '__convertible' requested here
  853 |           = _TCC<true>::template __convertible<_Args...>::value;
      |                                  ^
/usr/bin/../lib/gcc/x86_64-linux-gnu/13/../../../../include/c++/13/tuple:959:12: note: in instantiation of static data member 'std::tuple<std::tuple<unsigned long, unsigned long> &&>::__convertible<const unsigned long, const unsigned long>' requested here
  959 |         explicit(!__convertible<const _UElements...>)
      |                   ^
/usr/bin/../lib/gcc/x86_64-linux-gnu/13/../../../../include/c++/13/tuple:2000:36: note: while substituting deduced template arguments into function template 'tuple' [with _UElements = <unsigned long, unsigned long>]
 2000 |     { return tuple<_Elements&&...>(std::forward<_Elements>(__args)...); }
 
*/
#ifndef qCompilerAndStdLib_template_map_tuple_insert_Buggy

#if defined(__clang__) && defined(__GLIBCXX__)
#define qCompilerAndStdLib_template_map_tuple_insert_Buggy CompilerAndStdLib_AssumeBuggyIfNewerCheck_ (__clang_major__ == 17)
#else
#define qCompilerAndStdLib_template_map_tuple_insert_Buggy 0
#endif

#endif

/**
 */
#ifndef qCompilerAndStdLib_template_Requires_templateDeclarationMatchesOutOfLine2_Buggy

#if defined(__clang__) && !defined(__APPLE__)
//  broken in -clang++15
// Fixed in -clang++16
#define qCompilerAndStdLib_template_Requires_templateDeclarationMatchesOutOfLine2_Buggy                                                    \
    CompilerAndStdLib_AssumeBuggyIfNewerCheck_ ((__clang_major__ <= 15))
#else
#define qCompilerAndStdLib_template_Requires_templateDeclarationMatchesOutOfLine2_Buggy 0
#endif

#endif

/**
 *      Compiling Library/Sources/Stroika/Foundation/Execution/SpinLock.cpp ... 
In file included from SignalHandlers.cpp:27:
In file included from ./SignalHandlers.h:15:
./Function.h:99:23: error: substitution into constraint expression resulted in a non-constant expression
            requires (is_convertible_v<remove_cvref_t<CTOR_FUNC_SIG>, function<FUNCTION_SIGNATURE>> and
                      ^~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~
/Applications/Xcode.app/Contents/Developer/Platforms/MacOSX.platform/Developer/SDKs/MacOSX.sdk/usr/include/c++/v1/__type_traits/is_convertible.h:30:66: note: while checking constraint satisfaction for template 'Function<void (int)>' required here
    : public integral_constant<bool, __is_convertible_to(_T1, _T2)> {};
                                                                 ^
/Applications/Xcode.app/Contents/Developer/Platforms/MacOSX.platform/Developer/SDKs/MacOSX.sdk/usr/include/c++/v1/__type_traits/is_convertible.h:30:66: note: while substituting deduced template arguments into function template 'Function' [with CTOR_FUNC_SIG = Stroika::Foundation::Execution::SignalHandler]
/Applications/Xcode.app/Contents/Developer/Platforms/MacOSX.platform/Developer/SDKs/MacOSX.sdk/usr/include/c++/v1/__type_traits/is_convertible.h:103:42: note: in instantiation of template class 'std::is_convertible<Stroika::Foundation::Execution::SignalHandler, std::function<void (int)>>' re



n file included from /Library/Developer/CommandLineTools/SDKs/MacOSX.sdk/usr/include/c++/v1/__iterator/concepts.h:16:
/Library/Developer/CommandLineTools/SDKs/MacOSX.sdk/usr/include/c++/v1/__concepts/constructible.h:27:51: error: substitution into constraint expression resulted in a non-constant expression
concept constructible_from = destructible<_Tp> && is_constructible_v<_Tp, _Args...>;
                                                  ^~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~
/Users/lewis/Sandbox/StroikaDev/Library/Sources/Stroika/Foundation/Common/Compare.h:289:23: note: while checking the satisfaction of concept 'constructible_from<std::function<bool (Stroika::Foundation::Characters::String, Stroika::Foundation::Characters::String)>, Stroika::Foundation::Common::ComparisonRelationDeclaration<Stroika::Foundation::Common::ComparisonRelationType::eEquals, std::function<bool (Stroika::Foundation::Characters::String, Stroika::Foundation::Characters::String)>>>' requested here
            requires (constructible_from<ACTUAL_COMPARER, ARGS...>);
                      ^~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~
/Users/lewis/Sandbox/StroikaDev/Library/Sources/Stroika/Foundation/Common/Compare.h:289:23: note: while substituting template arguments into constraint expression here
            requires (constructible_from<ACTUAL_COMPARER, ARGS...>);



luded from /Users/lewis/Sandbox/StroikaDev/Library/Sources/Stroika/Foundation/Characters/StringBuilder.h:9:
In file included from /Users/lewis/Sandbox/StroikaDev/Library/Sources/Stroika/Foundation/Characters/String.h:15:
In file included from /Users/lewis/Sandbox/StroikaDev/Library/Sources/Stroika/Foundation/Characters/Character.h:13:
/Users/lewis/Sandbox/StroikaDev/Library/Sources/Stroika/Foundation/Common/Compare.h:301:23: error: satisfaction of constraint 'constructible_from<ACTUAL_COMPARER, ARGS...>' depends on itself
  301 |             requires (constructible_from<ACTUAL_COMPARER, ARGS...>)
      |                       ^~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~
/Users/lewis/Sandbox/StroikaDev/Library/Sources/Stroika/Foundation/Common/Compare.h:301:23: note: while substituting template arguments into constraint expression here
  301 |             requires (constructible_from<ACTUAL_COMPARER, ARGS...>)
      |                       ^~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~
/Applications/Xcode16.app/Contents/Developer/Platforms/MacOSX.platform/Developer/SDKs/MacOSX.sdk/usr/include/c++/v1/__type_traits/is_constructible.h:26:68: note: while checking constraint satisfaction for template 'ComparisonRelationDeclaration<Stroika::Foundation::Common::ComparisonRelationType::eEquals, std::function<bool (Stroika::Foundation::Characters::String, Stroika::Foundation::Characters::String)>>' required here
   26 | inline constexpr bool is_constructible_v = __is_constructible(_Tp, _Args...);
      |

 */
#ifndef qCompilerAndStdLib_template_Requires_constraint_not_treated_constexpr_Buggy

#if defined(__clang__) && defined(__APPLE__)
// Noticed broken in crapple-clang++14
// reproduced in xcode 15
// reproduced in xcode 16
// reproduced in xcode 17
#define qCompilerAndStdLib_template_Requires_constraint_not_treated_constexpr_Buggy                                                        \
    CompilerAndStdLib_AssumeBuggyIfNewerCheck_ ((__clang_major__ <= 17))
#elif defined(__clang__) && !defined(__APPLE__) && defined(_LIBCPP_VERSION)
// Noticed broken in -clang++14
// noticed broken in clang++15 with LIBC++
// noticed broken in clang++17 with LIBC++
//  clang++18 with LIBC++
//  clang++19 with LIBC++
//  clang++20 with LIBC++
//  clang++21 with LIBC++
//  clang++22 with LIBC++
#define qCompilerAndStdLib_template_Requires_constraint_not_treated_constexpr_Buggy                                                        \
    CompilerAndStdLib_AssumeBuggyIfNewerCheck_ (__clang_major__ <= 22)
#else
#define qCompilerAndStdLib_template_Requires_constraint_not_treated_constexpr_Buggy 0
#endif

#endif

/*
Stack dump:
0.      Program arguments: clang++-16 -D_GLIBCXX_DEBUG -DqStroika_Foundation_Debug_AssertionsChecked=1 -DqStroika_HasComponent_ATLMFC=0 -DqStroika_HasComponent_boost=1 -DqStroika_HasComponent_libcurl=1 -DqStroika_HasComponent_fmtlib=0 -DqStroika_HasComponent_googletest=1 -DqStroika_HasComponent_LZMA=1 -DqStroika_HasComponent_OpenSSL=1 -DqStroika_HasComponent_sqlite=1 -DqStroika_HasComponent_mongocxxdriver=1 -DqStroika_HasComponent_WinHTTP=0 -DqStroika_HasComponent_xerces=0 -DqStroika_HasComponent_libxml2=1 -DqStroika_HasComponent_zlib=1 -DqStroika_Foundation_Debug_TraceToFile=1 -DqStroika_Foundation_Debug_DefaultTracingOn=1 -I/Sandbox/Stroika-Dev/Builds/clang++-16-debug-libc++/ThirdPartyComponents/include/ -I/Sandbox/Stroika-Dev/Library/Sources/ -I/Sandbox/Stroika-Dev/IntermediateFiles/clang++-16-debug-libc++/ -I/Sandbox/Stroika-Dev/Builds/clang++-16-debug-libc++/ThirdPartyComponents/include/libxml2 -DMONGOCXX_STATIC -I/Sandbox/Stroika-Dev/Builds/clang++-16-debug-libc++/ThirdPartyComponents/include/mongocxx/v_noabi -I/Sandbox/Stroika-Dev/Builds/clang++-16-debug-libc++/ThirdPartyComponents/include -DBSONCXX_STATIC -I/Sandbox/Stroika-Dev/Builds/clang++-16-debug-libc++/ThirdPartyComponents/include/bsoncxx/v_noabi -I/Sandbox/Stroika-Dev/Builds/clang++-16-debug-libc++/ThirdPartyComponents/include/libbson-1.0 -fPIC -DMONGOC_STATIC -I/Sandbox/Stroika-Dev/Builds/clang++-16-debug-libc++/ThirdPartyComponents/include/libmongoc-1.0 -DBSON_STATIC -DCURL_STATICLIB -DGTEST_HAS_PTHREAD=1 --std=c++20 -Wall -Wno-switch -Wno-sign-compare -Wno-unused-function -Wno-psabi -Wno-unused-local-typedef -Wno-future-compat -Wno-unqualified-std-cast-call -g -fsanitize=address,undefined -stdlib=libc++ -c Test.cpp -o /Sandbox/Stroika-Dev/IntermediateFiles/clang++-16-debug-libc++/Tests/36/Test.o
1.      Test.cpp:875:107: current parser token ','
2.      Test.cpp:836:1: parsing function body 'Foundation_Database_DocumentDBTestBasics__Test::TestBody'
3.      Test.cpp:836:1: in compound statement ('{}')
4.      Test.cpp:840:35: lambda expression parsing
5.      Test.cpp:840:78: in compound statement ('{}')
6.      Test.cpp:863:9: in compound statement ('{}')
7.      Test.cpp:865:13: in compound statement ('{}')
8.      Test.cpp:870:17: in compound statement ('{}')
Stack dump without symbol names (ensure you have llvm-symbolizer in your PATH or set the environment var `LLVM_SYMBOLIZER_PATH` to point to it):
0  libLLVM-16.so.1    0x00007f7959edad3f llvm::sys::PrintStackTrace(llvm::raw_ostream&, int) + 63
1  libLLVM-16.so.1    0x00007f7959ed9069 llvm::sys::RunSignalHandlers() + 89
2  libLLVM-16.so.1    0x00007f7959e13d17
3  libc.so.6          0x00007f7958abb330
4  libclang-cpp.so.16 0x00007f79613d713b
5  libclang-cpp.so.16 0x00007f79613af272
6  libclang-cpp.so.16 0x00007f79613dccad
7  libclang-cpp.so.16 0x00007f79613af272
8  libclang-cpp.so.16 0x00007f79613ab357
9  libclang-cpp.so.16 0x00007f79613aae29 clang::Expr::EvaluateAsConstantExpr(clang::Expr::EvalResult&, clang::ASTContext const&, clang::Expr::ConstantExprKind) const + 1001
10 libclang-cpp.so.16 0x00007f796197d0d0
11 libclang-cpp.so.16 0x00007f7961977e89
12 libclang-cpp.so.16 0x00007f7961977b17 clang::Sema::CheckConstraintSatisfaction(clang::NamedDecl const*, llvm::ArrayRef<clang::Expr const*>, llvm::SmallVectorImpl<clang::Expr*>&, clang::MultiLevelTemplateArgumentList const&, clang::SourceRange, clang::ConstraintSatisfaction&) + 823
13 libclang-cpp.so.16 0x00007f7961978f77 clang::Sema::CheckFunctionConstraints(clang::FunctionDecl const*, clang::ConstraintSatisfaction&, clang::SourceLocation, bool) + 1111
14 libclang-cpp.so.16 0x00007f7961b012a5 clang::Sema::DiagnoseUseOfDecl(clang::NamedDecl*, llvm::ArrayRef<clang::SourceLocation>, clang::ObjCInterfaceDecl const*, bool, bool, clang::ObjCInterfaceDecl*, bool) + 997
15 libclang-cpp.so.16 0x00007f7961ccf249
16 libclang-cpp.so.16 0x00007f7961ccaad5 clang::InitializationSequence::Perform(clang::Sema&, clang::InitializedEntity const&, clang::InitializationKind const&, llvm::MutableArrayRef<clang::Expr*>, clang::QualType*) + 8437
17 libclang-cpp.so.16 0x00007f7961c20cab clang::Sema::BuildCXXTypeConstructExpr(clang::TypeSourceInfo*, clang::SourceLocation, llvm::MutableArrayRef<clang::Expr*>, clang::SourceLocation, bool) + 2267
18 libclang-cpp.so.16 0x00007f7961c20337 clang::Sema::ActOnCXXTypeConstructExpr(clang::OpaquePtr<clang::QualType>, clang::SourceLocation, llvm::MutableArrayRef<clang::Expr*>, clang::SourceLocation, bool) + 135
19 libclang-cpp.so.16 0x00007f796111bd20 clang::Parser::ParseCXXTypeConstructExpression(clang::DeclSpec const&) + 496
20 libclang-cpp.so.16 0x00007f7961109922 clang::Parser::ParseCastExpression(clang::Parser::CastParseKind, bool, bool&, clang::Parser::TypeCastState, bool, bool*) + 7890
21 libclang-cpp.so.16 0x00007f796110a6c0 clang::Parser::ParseCastExpression(clang::Parser::CastParseKind, bool, bool&, clang::Parser::TypeCastState, bool, bool*) + 11376
22 libclang-cpp.so.16 0x00007f7961103ce7 clang::Parser::ParseAssignmentExpression(clang::Parser::TypeCastState) + 279
23 libclang-cpp.so.16 0x00007f7961124c55 clang::Parser::ParseInitializerWithPotentialDesignator(clang::Parser::DesignatorCompletionInfo) + 3749
24 libclang-cpp.so.16 0x00007f79611254d2 clang::Parser::ParseBraceInitializer() + 1234
25 libclang-cpp.so.16 0x00007f796111bccc clang::Parser::ParseCXXTypeConstructExpression(clang::DeclSpec const&) + 412
26 libclang-cpp.so.16 0x00007f7961109922 clang::Parser::ParseCastExpression(clang::Parser::CastParseKind, bool, bool&, clang::Parser::TypeCastState, bool, bool*) + 7890
27 libclang-cpp.so.16 0x00007f796110a6c0 clang::Parser::ParseCastExpression(clang::Parser::CastParseKind, bool, bool&, clang::Parser::TypeCastState, bool, bool*) + 11376
28 libclang-cpp.so.16 0x00007f7961103ce7 clang::Parser::ParseAssignmentExpression(clang::Parser::TypeCastState) + 279
29 libclang-cpp.so.16 0x00007f79611254fb clang::Parser::ParseBraceInitializer() + 1275
30 libclang-cpp.so.16 0x00007f79611254ef clang::Parser::ParseBraceInitializer() + 1263
31 libclang-cpp.so.16 0x00007f796111bccc clang::Parser::ParseCXXTypeConstructExpression(clang::DeclSpec const&) + 412
32 libclang-cpp.so.16 0x00007f7961109922 clang::Parser::ParseCastExpression(clang::Parser::CastParseKind, bool, bool&, clang::Parser::TypeCastState, bool, bool*) + 7890
33 libclang-cpp.so.16 0x00007f796110a6c0 clang::Parser::ParseCastExpression(clang::Parser::CastParseKind, bool, bool&, clang::Parser::TypeCastState, bool, bool*) + 11376
34 libclang-cpp.so.16 0x00007f7961103ce7 clang::Parser::ParseAssignmentExpression(clang::Parser::TypeCastState) + 279
35 libclang-cpp.so.16 0x00007f796110fe7a clang::Parser::ParseExpressionList(llvm::SmallVectorImpl<clang::Expr*>&, llvm::function_ref<void ()>, bool, bool) + 266
36 libclang-cpp.so.16 0x00007f7961106b22 clang::Parser::ParsePostfixExpressionSuffix(clang::ActionResult<clang::Expr*, true>) + 5250
37 libclang-cpp.so.16 0x00007f7961107b3d clang::Parser::ParseCastExpression(clang::Parser::CastParseKind, bool, bool&, clang::Parser::TypeCastState, bool, bool*) + 237
38 libclang-cpp.so.16 0x00007f7961103ce7 clang::Parser::ParseAssignmentExpression(clang::Parser::TypeCastState) + 279
39 libclang-cpp.so.16 0x00007f79610d5fb8 clang::Parser::ParseDeclarationAfterDeclaratorAndAttributes(clang::Declarator&, clang::Parser::ParsedTemplateInfo const&, clang::Parser::ForRangeInit*) + 3976
40 libclang-cpp.so.16 0x00007f79610d33f8 clang::Parser::ParseDeclGroup(clang::ParsingDeclSpec&, clang::DeclaratorContext, clang::ParsedAttributes&, clang::SourceLocation*, clang::Parser::ForRangeInit*) + 1208
41 libclang-cpp.so.16 0x00007f79610d295b clang::Parser::ParseSimpleDeclaration(clang::DeclaratorContext, clang::SourceLocation&, clang::ParsedAttributes&, clang::ParsedAttributes&, bool, clang::Parser::ForRangeInit*, clang::SourceLocation*) + 907
42 libclang-cpp.so.16 0x00007f79610d24d2 clang::Parser::ParseDeclaration(clang::DeclaratorContext, clang::SourceLocation&, clang::ParsedAttributes&, clang::ParsedAttributes&, clang::SourceLocation*) + 1234
43 libclang-cpp.so.16 0x00007f7961163460 clang::Parser::ParseStatementOrDeclarationAfterAttributes(llvm::SmallVector<clang::Stmt*, 32u>&, clang::Parser::ParsedStmtContext, clang::SourceLocation*, clang::ParsedAttributes&, clang::ParsedAttributes&) + 6800
44 libclang-cpp.so.16 0x00007f796116179e clang::Parser::ParseStatementOrDeclaration(llvm::SmallVector<clang::Stmt*, 32u>&, clang::Parser::ParsedStmtContext, clang::SourceLocation*) + 334
45 libclang-cpp.so.16 0x00007f796116a042 clang::Parser::ParseCompoundStatementBody(bool) + 1602
46 libclang-cpp.so.16 0x00007f7961162c21 clang::Parser::ParseStatementOrDeclarationAfterAttributes(llvm::SmallVector<clang::Stmt*, 32u>&, clang::Parser::ParsedStmtContext, clang::SourceLocation*, clang::ParsedAttributes&, clang::ParsedAttributes&) + 4689
47 libclang-cpp.so.16 0x00007f796116179e clang::Parser::ParseStatementOrDeclaration(llvm::SmallVector<clang::Stmt*, 32u>&, clang::Parser::ParsedStmtContext, clang::SourceLocation*) + 334
48 libclang-cpp.so.16 0x00007f796116a042 clang::Parser::ParseCompoundStatementBody(bool) + 1602
49 libclang-cpp.so.16 0x00007f7961162c21 clang::Parser::ParseStatementOrDeclarationAfterAttributes(llvm::SmallVector<clang::Stmt*, 32u>&, clang::Parser::ParsedStmtContext, clang::SourceLocation*, clang::ParsedAttributes&, clang::ParsedAttributes&) + 4689
50 libclang-cpp.so.16 0x00007f796116179e clang::Parser::ParseStatementOrDeclaration(llvm::SmallVector<clang::Stmt*, 32u>&, clang::Parser::ParsedStmtContext, clang::SourceLocation*) + 334
51 libclang-cpp.so.16 0x00007f796116a042 clang::Parser::ParseCompoundStatementBody(bool) + 1602
52 libclang-cpp.so.16 0x00007f7961162c21 clang::Parser::ParseStatementOrDeclarationAfterAttributes(llvm::SmallVector<clang::Stmt*, 32u>&, clang::Parser::ParsedStmtContext, clang::SourceLocation*, clang::ParsedAttributes&, clang::ParsedAttributes&) + 4689
53 libclang-cpp.so.16 0x00007f796116179e clang::Parser::ParseStatementOrDeclaration(llvm::SmallVector<clang::Stmt*, 32u>&, clang::Parser::ParsedStmtContext, clang::SourceLocation*) + 334
54 libclang-cpp.so.16 0x00007f796116a042 clang::Parser::ParseCompoundStatementBody(bool) + 1602
55 libclang-cpp.so.16 0x00007f79611192db clang::Parser::ParseLambdaExpressionAfterIntroducer(clang::LambdaIntroducer&) + 3771
56 libclang-cpp.so.16 0x00007f796111711c clang::Parser::ParseLambdaExpression() + 220
57 libclang-cpp.so.16 0x00007f796110a233 clang::Parser::ParseCastExpression(clang::Parser::CastParseKind, bool, bool&, clang::Parser::TypeCastState, bool, bool*) + 10211
58 libclang-cpp.so.16 0x00007f7961103ce7 clang::Parser::ParseAssignmentExpression(clang::Parser::TypeCastState) + 279
59 libclang-cpp.so.16 0x00007f79610d5fb8 clang::Parser::ParseDeclarationAfterDeclaratorAndAttributes(clang::Declarator&, clang::Parser::ParsedTemplateInfo const&, clang::Parser::ForRangeInit*) + 3976
60 libclang-cpp.so.16 0x00007f79610d33f8 clang::Parser::ParseDeclGroup(clang::ParsingDeclSpec&, clang::DeclaratorContext, clang::ParsedAttributes&, clang::SourceLocation*, clang::Parser::ForRangeInit*) + 1208
61 libclang-cpp.so.16 0x00007f79610d295b clang::Parser::ParseSimpleDeclaration(clang::DeclaratorContext, clang::SourceLocation&, clang::ParsedAttributes&, clang::ParsedAttributes&, bool, clang::Parser::ForRangeInit*, clang::SourceLocation*) + 907
62 libclang-cpp.so.16 0x00007f79610d24d2 clang::Parser::ParseDeclaration(clang::DeclaratorContext, clang::SourceLocation&, clang::ParsedAttributes&, clang::ParsedAttributes&, clang::SourceLocation*) + 1234
63 libclang-cpp.so.16 0x00007f7961163460 clang::Parser::ParseStatementOrDeclarationAfterAttributes(llvm::SmallVector<clang::Stmt*, 32u>&, clang::Parser::ParsedStmtContext, clang::SourceLocation*, clang::ParsedAttributes&, clang::ParsedAttributes&) + 6800
64 libclang-cpp.so.16 0x00007f796116179e clang::Parser::ParseStatementOrDeclaration(llvm::SmallVector<clang::Stmt*, 32u>&, clang::Parser::ParsedStmtContext, clang::SourceLocation*) + 334
65 libclang-cpp.so.16 0x00007f796116a042 clang::Parser::ParseCompoundStatementBody(bool) + 1602
66 libclang-cpp.so.16 0x00007f796116b117 clang::Parser::ParseFunctionStatementBody(clang::Decl*, clang::Parser::ParseScope&) + 183
67 libclang-cpp.so.16 0x00007f7961185730 clang::Parser::ParseFunctionDefinition(clang::ParsingDeclarator&, clang::Parser::ParsedTemplateInfo const&, clang::Parser::LateParsedAttrList*) + 3520
68 libclang-cpp.so.16 0x00007f79610d414f clang::Parser::ParseDeclGroup(clang::ParsingDeclSpec&, clang::DeclaratorContext, clang::ParsedAttributes&, clang::SourceLocation*, clang::Parser::ForRangeInit*) + 4623
69 libclang-cpp.so.16 0x00007f79611847dc clang::Parser::ParseDeclOrFunctionDefInternal(clang::ParsedAttributes&, clang::ParsedAttributes&, clang::ParsingDeclSpec&, clang::AccessSpecifier) + 1052
70 libclang-cpp.so.16 0x00007f79611841c8 clang::Parser::ParseDeclarationOrFunctionDefinition(clang::ParsedAttributes&, clang::ParsedAttributes&, clang::ParsingDeclSpec*, clang::AccessSpecifier) + 456
71 libclang-cpp.so.16 0x00007f7961183464 clang::Parser::ParseExternalDeclaration(clang::ParsedAttributes&, clang::ParsedAttributes&, clang::ParsingDeclSpec*) + 2036
72 libclang-cpp.so.16 0x00007f796118170f clang::Parser::ParseTopLevelDecl(clang::OpaquePtr<clang::DeclGroupRef>&, clang::Sema::ModuleImportState&) + 1199
73 libclang-cpp.so.16 0x00007f79610bfd3e clang::ParseAST(clang::Sema&, bool, bool) + 686
74 libclang-cpp.so.16 0x00007f7962d25dcc clang::FrontendAction::Execute() + 92
75 libclang-cpp.so.16 0x00007f7962ca58b4 clang::CompilerInstance::ExecuteAction(clang::FrontendAction&) + 724
76 libclang-cpp.so.16 0x00007f7962d9f8d3 clang::ExecuteCompilerInvocation(clang::CompilerInstance*) + 675
77 clang++-16         0x00005608894a6c3d cc1_main(llvm::ArrayRef<char const*>, char const*, void*) + 2333
78 clang++-16         0x00005608894a3d00
79 libclang-cpp.so.16 0x00007f796297fe0b
80 libLLVM-16.so.1    0x00007f7959e13a67 llvm::CrashRecoveryContext::RunSafely(llvm::function_ref<void ()>) + 151
81 libclang-cpp.so.16 0x00007f796297f44c clang::driver::CC1Command::Execute(llvm::ArrayRef<std::optional<llvm::StringRef>>, std::__cxx11::basic_string<char, std::char_traits<char>, std::allocator<char>>*, bool*) const + 396
82 libclang-cpp.so.16 0x00007f796294a783 clang::driver::Compilation::ExecuteCommand(clang::driver::Command const&, clang::driver::Command const*&, bool) const + 883
83 libclang-cpp.so.16 0x00007f796294a9cf clang::driver::Compilation::ExecuteJobs(clang::driver::JobList const&, llvm::SmallVectorImpl<std::pair<int, clang::driver::Command const*>>&, bool) const + 159
84 libclang-cpp.so.16 0x00007f79629650f0 clang::driver::Driver::ExecuteCompilation(clang::driver::Compilation&, llvm::SmallVectorImpl<std::pair<int, clang::driver::Command const*>>&) + 352
85 clang++-16         0x00005608894a34bf clang_main(int, char**) + 11759
86 libc.so.6          0x00007f7958aa01ca
87 libc.so.6          0x00007f7958aa028b __libc_start_main + 139
88 clang++-16         0x00005608894a02f5 _start + 37
clang: error: clang frontend command failed with exit code 139 (use -v to see invocation)
Ubuntu clang version 16.0.6 (23ubuntu4)

The same crash (2026-12-10), in Database/Document/SQLite.cpp: FieldName{s}, for a String s - FieldName inherits String's
constructors, and checking their constraints crashes clang++-16; FieldName (s) compiles.

DONT bother reporting cuz appears fixed already in clang++17
*/
#ifndef qCompilerAndStdLib_XXXCLANG16Bug_Crasher_Buggy

#if defined(__clang__) && !defined(__APPLE__)
#define qCompilerAndStdLib_XXXCLANG16Bug_Crasher_Buggy (__clang_major__ == 16)
#else
#define qCompilerAndStdLib_XXXCLANG16Bug_Crasher_Buggy 0
#endif

#endif

/**
* 
* https://github.com/llvm/llvm-project/issues/62785
* 
* 
*  Compiling Library/Sources/Stroika/Foundation/DataExchange/VariantValue.cpp ... 
PLEASE submit a bug report to https://github.com/llvm/llvm-project/issues/ and include the crash backtrace, preprocessed source, and associated run script.
Stack dump:
0.      Program arguments: clang++-14 --std=c++2b -I/Sandbox/Stroika-Dev/Builds/clang++-14-debug-libc++-c++2b/ThirdPartyComponents/include/ -I/Sandbox/Stroika-Dev/Library/Sources/ -I/Sandbox/Stroika-Dev/IntermediateFiles/clang++-14-debug-libc++-c++2b/ -Wall -Wno-switch -Wno-sign-compare -Wno-unused-function -Wno-unused-local-typedef -Wno-future-compat -Wno-unknown-attributes -fvisibility=hidden -g -D_GLIBCXX_DEBUG -DqDebug=1 -DqStroika_HasComponent_libcurl=1 -DqStroika_HasComponent_OpenSSL=1 -DqStroika_HasComponent_WinHTTP=0 -DqStroika_HasComponent_xerces=1 -DqStroika_HasComponent_zlib=1 -DqStroika_HasComponent_sqlite=1 -DqStroika_HasComponent_LZMA=1 -DqStroika_HasComponent_boost=1 -DqTraceToFile=1 -DqDefaultTracingOn=1 -fsanitize=address,undefined -stdlib=libc++ -c VariantValue.cpp -o /Sandbox/Stroika-Dev/IntermediateFiles/clang++-14-debug-libc++-c++2b/Library/Foundation/DataExchange/VariantValue.o
1.      <eof> parser at end of file
2.      ./../Characters/../Containers/../Traversal/../Containers/Sequence.h:345:25: instantiating function definition 'Stroika::Foundation::Containers::Sequence<Stroika::Foundation::DataExchange::VariantValue>::operator=='
3.      ./../Characters/../Containers/../Memory/../Execution/../Time/../Traversal/Iterable.h:1471:19: instantiating function definition 'Stroika::Foundation::Traversal::Iterable<Stroika::Foundation::DataExchange::VariantValue>::SequentialEqualsComparer<>::SequentialEqualsComparer'
 #0 0x00007ff57742ad01 llvm::sys::PrintStackTrace(llvm::raw_ostream&, int) (/lib/x86_64-linux-gnu/libLLVM-14.so.1+0xe3fd01)
 #1 0x00007ff577428a3e llvm::sys::RunSignalHandlers() (/lib/x86_64-linux-gnu/libLLVM-14.so.1+0xe3da3e)
 #2 0x00007ff57742a0ab llvm::sys::CleanupOnSignal(unsigned long) (/lib/x86_64-linux-gnu/libLLVM-14.so.1+0xe3f0ab)
 #3 0x00007ff577356dff (/lib/x86_64-linux-gnu/libLLVM-14.so.1+0xd6bdff)
 #4 0x00007ff5760d2520 (/lib/x86_64-linux-gnu/libc.so.6+0x42520)
 #5 0x00007ff57dbcfba1 (/lib/x86_64-linux-gnu/libclang-cpp.so.14+0xd12ba1)
 #6 0x00007ff57dbcb9c8 (/lib/x86_64-linux-gnu/libclang-cpp.so.14+0xd0e9c8)
 #7 0x00007ff57dba4bed (/lib/x86_64-linux-gnu/libclang-cpp.so.14+0xce7bed)
 #8 0x00007ff57dba0af4 (/lib/x86_64-linux-gnu/libclang-cpp.so.14+0xce3af4)
 #9 0x00007ff57dba07a4 clang::Expr::EvaluateAsConstantExpr(clang::Expr::EvalResult&, clang::ASTContext const&, clang::Expr::ConstantExprKind) const (/lib/x86_64-linux-gnu/libclang-cpp.so.14+0xce37a4)
#10 0x00007ff57e108a8a clang::Sema::CheckConstraintSatisfaction(clang::NamedDecl const*, llvm::ArrayRef<clang::Expr const*>, llvm::ArrayRef<clang::TemplateArgument>, clang::SourceRange, clang::ConstraintSatisfaction&) (/lib/x86_64-linux-gnu/libclang-cpp.so.14+0x124ba8a)
#11 0x00007ff57e1096b5 clang::Sema::EnsureTemplateArgumentListConstraints(clang::TemplateDecl*, llvm::ArrayRef<clang::TemplateArgument>, clang::SourceRange) (/lib/x86_64-linux-gnu/libclang-cpp.so.14+0x124c6b5)
#12 0x00007ff57e585b77 clang::Sema::CheckTemplateArgumentList(clang::TemplateDecl*, clang::SourceLocation, clang::TemplateArgumentListInfo&, bool, llvm::SmallVectorImpl<clang::TemplateArgument>&, bool, bool*) (/lib/x86_64-linux-gnu/libclang-cpp.so.14+0x16c8b77)
#13 0x00007ff57e584174 clang::Sema::CheckTemplateIdType(clang::TemplateName, clang::SourceLocation, clang::TemplateArgumentListInfo&) (/lib/x86_64-linux-gnu/libclang-cpp.so.14+0x16c7174)
#14 0x00007ff57e67b5c9 (/lib/x86_64-linux-gnu/libclang-cpp.so.14+0x17be5c9)
#15 0x00007ff57e67a793 (/lib/x86_64-linux-gnu/libclang-cpp.so.14+0x17bd793)
#16 0x00007ff57e66ca63 (/lib/x86_64-linux-gnu/libclang-cpp.so.14+0x17afa63)
#17 0x00007ff57e66c7de clang::Sema::SubstNestedNameSpecifierLoc(clang::NestedNameSpecifierLoc, clang::MultiLevelTemplateArgumentList const&) (/lib/x86_64-linux-gnu/libclang-cpp.so.14+0x17af7de)
#18 0x00007ff57e6ac3eb (/lib/x86_64-linux-gnu/libclang-cpp.so.14+0x17ef3eb)
#19 0x00007ff57e6abac0 clang::Sema::InstantiateFunctionDefinition(clang::SourceLocation, clang::FunctionDecl*, bool, bool, bool) (/lib/x86_64-linux-gnu/libclang-cpp.so.14+0x17eeac0)
#20 0x00007ff57e31cb38 (/lib/x86_64-linux-gnu/libclang-cpp.so.14+0x145fb38)
#21 0x00007ff57dfd8bbc clang::Sema::runWithSufficientStackSpace(clang::SourceLocation, llvm::function_ref<void ()>) (/lib/x86_64-linux-gnu/libclang-cpp.so.14+0x111bbbc)
#22 0x00007ff57e2a0cbb clang::Sema::MarkFunctionReferenced(clang::SourceLocation, clang::FunctionDecl*, bool) (/lib/x86_64-linux-gnu/libclang-cpp.so.14+0x13e3cbb)
#23 0x00007ff57e3f7a04 (/lib/x86_64-linux-gnu/libclang-cpp.so.14+0x153aa04)
#24 0x00007ff57e3f3b24 clang::InitializationSequence::Perform(clang::Sema&, clang::InitializedEntity const&, clang::InitializationKind const&, llvm::MutableArrayRef<clang::Expr*>, clang::QualType*) (/lib/x86_64-linux-gnu/libclang-cpp.so.14+0x1536b24)
#25 0x00007ff57e34708c clang::Sema::BuildCXXTypeConstructExpr(clang::TypeSourceInfo*, clang::SourceLocation, llvm::MutableArrayRef<clang::Expr*>, clang::SourceLocation, bool) (/lib/x86_64-linux-gnu/libclang-cpp.so.14+0x148a08c)
#26 0x00007ff57e6721d5 (/lib/x86_64-linux-gnu/libclang-cpp.so.14+0x17b51d5)
#27 0x00007ff57e6723ef (/lib/x86_64-linux-gnu/libclang-cpp.so.14+0x17b53ef)
#28 0x00007ff57e66bd57 (/lib/x86_64-linux-gnu/libclang-cpp.so.14+0x17aed57)
#29 0x00007ff57e68e4b5 (/lib/x86_64-linux-gnu/libclang-cpp.so.14+0x17d14b5)
#30 0x00007ff57e68253f (/lib/x86_64-linux-gnu/libclang-cpp.so.14+0x17c553f)
#31 0x00007ff57e66a92c clang::Sema::SubstStmt(clang::Stmt*, clang::MultiLevelTemplateArgumentList const&) (/lib/x86_64-linux-gnu/libclang-cpp.so.14+0x17ad92c)
#32 0x00007ff57e6abca8 clang::Sema::InstantiateFunctionDefinition(clang::SourceLocation, clang::FunctionDecl*, bool, bool, bool) (/lib/x86_64-linux-gnu/libclang-cpp.so.14+0x17eeca8)
#33 0x00007ff57e6ae0d9 clang::Sema::PerformPendingInstantiations(bool) (/lib/x86_64-linux-gnu/libclang-cpp.so.14+0x17f10d9)
#34 0x00007ff57dfda60b clang::Sema::ActOnEndOfTranslationUnitFragment(clang::Sema::TUFragmentKind) (/lib/x86_64-linux-gnu/libclang-cpp.so.14+0x111d60b)
#35 0x00007ff57dfdac71 clang::Sema::ActOnEndOfTranslationUnit() (/lib/x86_64-linux-gnu/libclang-cpp.so.14+0x111dc71)
#36 0x00007ff57d97ec96 clang::Parser::ParseTopLevelDecl(clang::OpaquePtr<clang::DeclGroupRef>&, bool) (/lib/x86_64-linux-gnu/libclang-cpp.so.14+0xac1c96)
#37 0x00007ff57d8c18ed clang::ParseAST(clang::Sema&, bool, bool) (/lib/x86_64-linux-gnu/libclang-cpp.so.14+0xa048ed)
#38 0x00007ff57ea35b71 clang::CodeGenAction::ExecuteAction() (/lib/x86_64-linux-gnu/libclang-cpp.so.14+0x1b78b71)
#39 0x00007ff57f3d1b57 clang::FrontendAction::Execute() (/lib/x86_64-linux-gnu/libclang-cpp.so.14+0x2514b57)
#40 0x00007ff57f3293a6 clang::CompilerInstance::ExecuteAction(clang::FrontendAction&) (/lib/x86_64-linux-gnu/libclang-cpp.so.14+0x246c3a6)
#41 0x00007ff57f44b45b clang::ExecuteCompilerInvocation(clang::CompilerInstance*) (/lib/x86_64-linux-gnu/libclang-cpp.so.14+0x258e45b)
#42 0x000000000041328b cc1_main(llvm::ArrayRef<char const*>, char const*, void*) (/usr/lib/llvm-14/bin/clang+0x41328b)
#43 0x00000000004114bc (/usr/lib/llvm-14/bin/clang+0x4114bc)
#44 0x00007ff57efa7ed2 (/lib/x86_64-linux-gnu/libclang-cpp.so.14+0x20eaed2)
#45 0x00007ff577356b6d llvm::CrashRecoveryContext::RunSafely(llvm::function_ref<void ()>) (/lib/x86_64-linux-gnu/libLLVM-14.so.1+0xd6bb6d)
#46 0x00007ff57efa79c0 clang::driver::CC1Command::Execute(llvm::ArrayRef<llvm::Optional<llvm::StringRef> >, std::__cxx11::basic_string<char, std::char_traits<char>, std::allocator<char> >*, bool*) const (/lib/x86_64-linux-gnu/libclang-cpp.so.14+0x20ea9c0)
#47 0x00007ff57ef72183 clang::driver::Compilation::ExecuteCommand(clang::driver::Command const&, clang::driver::Command const*&) const (/lib/x86_64-linux-gnu/libclang-cpp.so.14+0x20b5183)
#48 0x00007ff57ef7240a clang::driver::Compilation::ExecuteJobs(clang::driver::JobList const&, llvm::SmallVectorImpl<std::pair<int, clang::driver::Command const*> >&) const (/lib/x86_64-linux-gnu/libclang-cpp.so.14+0x20b540a)
#49 0x00007ff57ef8c507 clang::driver::Driver::ExecuteCompilation(clang::driver::Compilation&, llvm::SmallVectorImpl<std::pair<int, clang::driver::Command const*> >&) (/lib/x86_64-linux-gnu/libclang-cpp.so.14+0x20cf507)
#50 0x0000000000410f26 main (/usr/lib/llvm-14/bin/clang+0x410f26)
#51 0x00007ff5760b9d90 __libc_start_call_main ./csu/../sysdeps/nptl/libc_start_call_main.h:58:16
#52 0x00007ff5760b9e40 call_init ./csu/../csu/libc-start.c:128:20
#53 0x00007ff5760b9e40 __libc_start_main ./csu/../csu/libc-start.c:379:5
#54 0x000000000040e3b5 _start (/usr/lib/llvm-14/bin/clang+0x40e3b5)
clang: error: clang frontend command failed with exit code 139 (use -v to see invocation)
Ubuntu clang version 14.0.0-1ubuntu1
Target: x86_64-pc-linux-gnu
Thread model: posix
InstalledDir: /usr/bin
clang: note: diagnostic msg: 
********************

PLEASE ATTACH THE FOLLOWING FILES TO THE BUG REPORT:
Preprocessed source(s) and associated run script(s) are located at:
clang: note: diagnostic msg: /tmp/VariantValue-587e15.cpp
clang: note: diagnostic msg: /tmp/VariantValue-587e15.sh
clang: note: diagnostic msg: 

********************
make[4]: *** [/Sandbox/Stroika-Dev/ScriptsLib/SharedBuildRules-Default.mk:30: /Sandbox/Stroika-Dev/IntermediateFiles/clang++-14-debug-libc++-c++2b/Library/Foundation/DataExchange/VariantValue.o] Error 139
make[4]: *** Waiting for unfinished jobs....
      Compiling Library/Sources/Stroika/Foundation/Execution/SignalHandlers.cpp ... 
^Cmake[4]: *** [/Sandbox/Stroika-Dev/ScriptsLib/SharedBuildRules-Default.mk:30: /Sandbox/Stroika-Dev/IntermediateFiles/clang++-14-debug-libc++-c++2b/Library/Foundation/Execution/SignalHandlers.o] Interrupt
make[3]: *** [Makefile:100: Execution] Interrupt
make[4]: *** [/Sandbox/Stroika-Dev/ScriptsLib/SharedBuildRules-Default.mk:30: /Sandbox/Stroika-Dev/IntermediateFiles/clang++-14-debug-libc++-c++2b/Library/Foundation/DataExchange/ObjectVariantMapper.o] Interrupt
make[3]: *** [Makefile:100: DataExchange] Interrupt
make[2]: *** [Makefile:107: all_objs_] Interrupt
make[1]: *** [Makefile:20: 



  Compiling Library/Sources/Stroika/Foundation/Cache/Statistics.cpp ... 
In file included from Statistics.cpp:6:
In file included from /Sandbox/Stroika-Dev/Library/Sources/Stroika/Foundation/Characters/Format.h:18:
In file included from /Sandbox/Stroika-Dev/Library/Sources/Stroika/Foundation/Characters/String.h:16:
In file included from /Sandbox/Stroika-Dev/Library/Sources/Stroika/Foundation/Containers/Sequence.h:16:
/Sandbox/Stroika-Dev/Library/Sources/Stroika/Foundation/Traversal/Iterable.h:1603:9: error: type constraint differs in template redeclaration
 1603 |         Common::IEqualsComparer<T>
      |         ^
/Sandbox/Stroika-Dev/Library/Sources/Stroika/Foundation/Traversal/Iterable.h:442:13: note: previous template declaration is here
  442 |             Common::IEqualsComparer<T>
      |             ^
In file included from Statistics.cpp:6:
In file included from /Sandbox/Stroika-Dev/Library/Sources/Stroika/Foundation/Characters/Format.h:18:
In file included from /Sandbox/Stroika-Dev/Library/Sources/Stroika/Foundation/Characters/String.h:16:
In file included from /Sandbox/Stroika-Dev/Library/Sources/Stroika/Foundation/Containers/Sequence.h:16:
In file included from /Sandbox/Stroika-Dev/Library/Sources/Stroika/Foundation/Traversal/Iterable.h:1634:
/Sandbox/Stroika-Dev/Library/Sources/Stroika/Foundation/Traversal/Iterable.inl:1198:28: error: incomplete type 'SequentialEqualsComparer' named in nested name specifier
 1198 |     constexpr Iterable<T>::SequentialEqualsComparer<T_EQUALS_COMPARER>::SequentialEqualsComparer (const T_EQUALS_COMPARER& elementEqualsComparer,
      |               ~~~~~~~~~~~~~^~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~
/Sandbox/Stroika-Dev/Library/Sources/Stroika/Foundation/Traversal/Iterable.inl:1212:75: error: out-of-line definition of 'operator()' from class 'SequentialEqualsComparer<T_EQUALS_COMPARER>' without definition
 1212 |     inline bool Iterable<T>::SequentialEqualsComparer<T_EQUALS_COMPARER>::operator() (const Iterable& lhs, const Iterable& rhs) const
      |                 ~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~^
/Sandbox/Stroika-Dev/Library/Sources/Stroika/Foundation/Traversal/Iterable.inl:1214:34: error: use of undeclared identifier 'lhs'
 1214 |         return SequentialEquals (lhs, rhs, fElementComparer, fUseIterableSize);
      |                                  ^
/Sandbox/Stroika-Dev/Library/Sources/Stroika/Foundation/Traversal/Iterable.inl:1214:39: error: use of undeclared identifier 'rhs'
 1214 |         return SequentialEquals (lhs, rhs, fElementComparer, fUseIterableSiz


 WITH CLANG++-18:
n file included from /Sandbox/Stroika-Dev/Library/Sources/Stroika/Foundation/Containers/Concrete/SortedSet_stdset.h:111:
/Sandbox/Stroika-Dev/Library/Sources/Stroika/Foundation/Containers/Concrete/SortedSet_stdset.inl:17:60: error: type constraint differs in template redeclaration
   17 |     template <qCompilerAndStdLib_ConstraintDiffersInTemplateRedeclaration_BWA (IInOrderComparer<T>) INORDER_COMPARER>
      |                                                            ^
/Sandbox/Stroika-Dev/Library/Sources/Stroika/Foundation/Containers/Concrete/SortedSet_stdset.h:97:64: note: previous template declaration is here


/Sandbox/Stroika-Dev/Library/Sources/Stroika/Foundation/Characters/CodeCvt.inl:585:53: error: out-of-line definition of 'New' does not match any declaration in 'Stroika::Foundation::Characters::CodeCvt::Options'
  585 |     constexpr inline auto CodeCvt<CHAR_T>::Options::New (typename CodeCvt<FROM_CHAR_T_OPTIONS>::Options o) -> Options
      |                                                     ^~~
^Cmake[5]: *
 */
#ifndef qCompilerAndStdLib_template_ConstraintDiffersInTemplateRedeclaration_Buggy

#if defined(__clang__) && defined(__APPLE__)
// broken in clang++16
// broken in clang++17
#define qCompilerAndStdLib_template_ConstraintDiffersInTemplateRedeclaration_Buggy                                                         \
    CompilerAndStdLib_AssumeBuggyIfNewerCheck_ ((__clang_major__ <= 17))
#elif defined(__clang__) && !defined(__APPLE__)
// Noticed broken in -clang++14
// Noticed broken in -clang++15
// fixed in clang++16 (but assume broken there too)
// broken in clang++17
// broken in clang++18      error: type constraint differs in template redeclaration
// broken in clang++19
// broken in clang++20
#define qCompilerAndStdLib_template_ConstraintDiffersInTemplateRedeclaration_Buggy                                                         \
    CompilerAndStdLib_AssumeBuggyIfNewerCheck_ ((__clang_major__ <= 20))
#else
#define qCompilerAndStdLib_template_ConstraintDiffersInTemplateRedeclaration_Buggy 0
#endif

#endif

/**
* SEE ALSO qCompilerAndStdLib_RecuriveTypeOrFunctionDependencyTooComplex_Buggy
* 
* 
 2>   Compiling Library/Sources/Stroika/Frameworks/WebServer/Message.cpp ...
2>C:\Sandbox\Stroika\DevRoot\Library\Sources\Stroika\Frameworks\WebServer\Message.cpp(89): fatal error C1202: recursive type or function dependency context too complex
2>Creating Builds/Debug/Stroika-Frameworks.lib ...

        APPEARS (not clear) to be something todo with too many calls to GetObjectOwningField getting MSVC confused.


             Compiling Library/Sources/Stroika/Frameworks/Led/BiDiLayoutEngine.cpp ... 
C:\Sandbox\Stroika\DevRoot\Library\Sources\Stroika\Foundation\Memory\Common.inl(395): error C2999: maximum template instantiation depth of 1000 exceeded (see '/templateDepth:N')
C:\Sandbox\Stroika\DevRoot\Library\Sources\Stroika\Foundation\Memory\Common.inl(395): note: the template instantiation context (the oldest one first) is
C:\Sandbox\Stroika\DevRoot\Library\Sources\Stroika\Frameworks\WebServer\ConnectionManager.cpp(193): note: while compiling class template member function 'Stroika::Foundation::Common::Property<Stroika::Foundation::Containers::Sequence<Stroika::Frameworks::WebServer::Interceptor>>::Property(G,S)'
C:\Sandbox\Stroika\DevRoot\Library\Sources\Stroika\Foundation\Common\Property.inl(94): note: while evaluating concept 'invocable<`Stroika::Frameworks::WebServer::ConnectionManager::ConnectionManager'::`1'::<lambda_208_>,Stroika::Foundation::Common::WriteOnlyProperty<Stroika::Foundation::Containers::Sequence<Stroika::Frameworks::WebServer::Interceptor> > *,Stroika::Foundation::Containers::Sequence<Stroika::Frameworks::WebServer::Interceptor> >'
C:\Program Files\Microsoft Visual Studio\18\Community\VC\Tools\MSVC\14.51.36231\include\concepts(245): note: see reference to function template instantiation 'unknown-type std::invoke(_Callable &&,_Ty1 &&,_Types2 ...) noexcept(<expr>)' being compiled
C:\Program Files\Microsoft Visual Studio\18\Community\VC\Tools\MSVC\14.51.36231\include\type_traits(1808): note: while compiling class template member function 'unknown-type std::_Invoker_functor::_Call(_Callable &&,_Types ...) noexcept(<expr>)'
C:\Program Files\Microsoft Visual Studio\18\Community\VC\Tools\MSVC\14.51.36231\include\type_traits(1707): note: see reference to function template instantiation 'void Stroika::Frameworks::WebServer::ConnectionManager::{ctor}::<lambda_208_>::operator ()<Stroika::Foundation::Common::WriteOnlyProperty<Stroika::Foundation::Containers::Sequence<Stroika::Frameworks::WebServer::Interceptor>>,Stroika::Foundation::Containers::Sequence<Stroika::Frameworks::WebServer::Interceptor>>(_T1 *,const _T2 &) const' being compiled
        with
        [
            _T1=Stroika::Foundation::Common::WriteOnlyProperty<Stroika::Foundation::Containers::Sequence<Stroika::Frameworks::WebServer::Interceptor>>,
            _T2=Stroika::Foundation::Containers::Sequence<Stroika::Frameworks::WebServer::Interceptor>
        ]
C:\Sandbox\Stroika\DevRoot\Library\Sources\Stroika\Frameworks\WebServer\ConnectionManager.cpp(199): note: see reference to function template instantiation 'OUTER_OBJECT *Stroika::Foundation::Memory::GetObjectOwningField<_T1,Stroika::Frameworks::WebServer::ConnectionManager,Stroika::Foundation::Common::Property<Stroika::Foundation::Containers::Sequence<Stroika::Frameworks::WebServer::Interceptor>>>(APPARENT_MEMBER_TYPE *,AGGREGATED_OBJECT_TYPE Stroika::Frameworks::WebServer::ConnectionManager::* )' being compiled

        As of _MSC_VER_v145_1952_, the same (IO/Network/HTTP/Request.cpp, Response.cpp, WebServer's Connection, ConnectionManager, Message, Request, Response):
C:\Sandbox\Stroika\DevRoot\Library\Sources\Stroika\Foundation\Memory\Common.inl(396): error C7752: call stack overflow due to excessive template instantiation
C:\Sandbox\Stroika\DevRoot\Library\Sources\Stroika\Foundation\IO\Network\HTTP\Request.cpp(44): note: while compiling class template member function 'Stroika::Foundation::Common::Property<Stroika::Foundation::Characters::String>::Property(G,S)'
*/
#ifndef qCompilerAndStdLib_function_dependency_too_complex_Buggy

#if defined(_MSC_VER)

// first seen broken in _MSC_VER_2k22_17Pt12_
// seen broken in _MSC_VER_2k22_17Pt13_
// seen broken in _MSC_VER_2k22_17Pt14_
// seen broken in _MSC_VER_v145_1951_
// seen broken in _MSC_VER_v145_1952_
#define qCompilerAndStdLib_function_dependency_too_complex_Buggy                                                                           \
    CompilerAndStdLib_AssumeBuggyIfNewerCheck_ (_MSC_VER <= _MSC_VER_v145_1952_)
#else
#define qCompilerAndStdLib_function_dependency_too_complex_Buggy 0
#endif

#endif

/*
 file included from /usr/lib/llvm-18/bin/../include/c++/v1/__type_traits/is_nothrow_destructible.h:14:
/usr/lib/llvm-18/bin/../include/c++/v1/__type_traits/is_destructible.h:28:61: error: ambiguous partial specializations of 'formatter<int, wchar_t>'
   28 | struct _LIBCPP_TEMPLATE_VIS is_destructible : _BoolConstant<__is_destructible(_Tp)> {};
      |                                                             ^
/usr/lib/llvm-18/bin/../include/c++/v1/__type_traits/is_nothrow_destructible.h:41:47: note: in instantiation of template class 'std::is_destructible<std::formatter<int, wchar_t>>' requested here
   41 |     : public __libcpp_is_nothrow_destructible<is_destructible<_Tp>::value, _Tp> {};
      |                                               ^
/usr/lib/llvm-18/bin/../include/c++/v1/__type_traits/is_nothrow_destructible.h:69:51: note: in instantiation of template class 'std::is_nothrow_destructible<std::formatter<int, wchar_t>>' requested here
   69 | inline constexpr bool is_nothrow_destructible_v = is_nothrow_destructible<_Tp>::value;
      |                                                   ^
/usr/lib/llvm-18/bin/../include/c++/v1/__concepts/destructible.h:26:24: note: in instantiation of variable template specialization 'std::is_nothrow_destructible_v<std::formatter<int, wchar_t>>' requested here
   26 | concept destructible = is_nothrow_destructible_v<_Tp>;
      |                        ^
/usr/lib/llvm-18/bin/../include/c++/v1/__concepts/destructible.h:26:24: note: while substituting template arguments into constraint expression here
   26 | concept destructible = is_nothrow_destructible_v<_Tp>;
      |                        ^~~~~~~~~~~~~~~~~~~~~~~~~~~~~~
/usr/lib/llvm-18/bin/../include/c++/v1/__concepts/constructible.h:27:30: note: while checking the s
*/
/*
 *  CodeQL's C++ front end needs it too (as of CodeQL 2.27.6): it quits a whole file - silently, its extractor exiting 5 -
 *  evaluating such a matcher whose lambda deduces two or more template parameters (IPair, ISpan, IDuration ...). It
 *  defines no macro of its own to test, so CI's codeql-analyze job sets this to 1 on its configure line, with
 *  qCompilerAndStdLib_ISpanMisevaluatedInContext_Buggy.
 */
#ifndef qCompilerAndStdLib_template_concept_matcher_requires_Buggy
#if defined(__clang__) && !defined(__APPLE__)
// Noticed broken in -clang++17
// Noticed broken in -clang++18
// appears fixed in clang++19
#define qCompilerAndStdLib_template_concept_matcher_requires_Buggy CompilerAndStdLib_AssumeBuggyIfNewerCheck_ ((__clang_major__ <= 18))
#else
#define qCompilerAndStdLib_template_concept_matcher_requires_Buggy 0
#endif

#endif

/**
 * PLEASE submit a bug report to https://github.com/llvm/llvm-project/issues/ and include the crash backtrace, preprocessed source, and associated run script.
Stack dump:
0.      Program arguments: clang++-15 -I/Sandbox/Stroika-Dev/Builds/clang++-15-debug-libstdc++-c++23/ThirdPartyComponents/include/ -I/Sandbox/Stroika-Dev/Library/Sources/ -I/Sandbox/Stroika-Dev/IntermediateFiles/clang++-15-debug-libstdc++-c++23/ -I/Sandbox/Stroika-Dev/Builds/clang++-15-debug-libstdc++-c++23/ThirdPartyComponents/include/libxml2/ -D_GLIBCXX_DEBUG -DqDebug=1 -DqStroika_HasComponent_libcurl=1 -DqStroika_HasComponent_OpenSSL=1 -DqStroika_HasComponent_WinHTTP=0 -DqStroika_HasComponent_ATLMFC=0 -DqStroika_HasComponent_xerces=0 -DqStroika_HasComponent_libxml2=1 -DqStroika_HasComponent_zlib=1 -DqStroika_HasComponent_googletest=1 -DqStroika_HasComponent_sqlite=1 -DqStroika_HasComponent_LZMA=1 -DqStroika_HasComponent_boost=1 -DqStroika_Foundation_Debug_TraceToFile=1 -DqStroika_Foundation_Debug_DefaultTracingOn=1 -DLIBXML_STATIC --std=c++2b -Wall -Wno-switch -Wno-sign-compare -Wno-unused-function -Wno-psabi -Wno-unused-local-typedef -Wno-future-compat -Wno-unqualified-std-cast-call -g -fsanitize=address,undefined -stdlib=libstdc++ -c FloatConversion.cpp -o /Sandbox/Stroika-Dev/IntermediateFiles/clang++-15-debug-libstdc++-c++23/Library/Foundation/Characters/FloatConversion.o
1.      ./ToString.inl:449:73: current parser token ','
2.      ./ToString.inl:438:1: parsing namespace 'Stroika'
3.      ./ToString.inl:448:5: parsing function body 'Stroika::Foundation::Traversal::Iterable::Join'
4.      ./ToString.inl:448:5: in compound statement ('{}')
Stack dump without symbol names (ensure you have llvm-symbolizer in your PATH or set the environment var `LLVM_SYMBOLIZER_PATH` to point to it):
/usr/lib/llvm-15/bin/../lib/libLLVM-15.so.1(_ZN4llvm3sys15PrintStackTraceERNS_11raw_ostreamEi+0x31)[0x7f6fe74a43b1]
/usr/lib/llvm-15/bin/../lib/libLLVM-15.so.1(_ZN4llvm3sys17RunSignalHandlersEv+0xee)[0x7f6fe74a20fe]
/usr/lib/llvm-15/bin/../lib/libLLVM-15.so.1(_ZN4llvm3sys15CleanupOnSignalEm+0x101)[0x7f6fe74a3771]
/usr/lib/llvm-15/bin/../lib/libLLVM-15.so.1(+0xe2767f)[0x7f6fe73c767f]
/lib/x86_64-linux-gnu/l


     Compiling Library/Sources/Stroika/Foundation/Debug/Assertions.cpp ... 
      Compiling Library/Sources/Stroika/Foundation/Cryptography/Digest/Algorithm/Jenkins.cpp ... 
In file included from Statistics.cpp:6:
In file included from /Sandbox/Stroika-Dev/Library/Sources/Stroika/Foundation/Characters/Format.h:9:
In file included from /Sandbox/Stroika-Dev/Library/Sources/Stroika/Foundation/Characters/String.h:19:
In file included from /Sandbox/Stroika-Dev/Library/Sources/Stroika/Foundation/Containers/Sequence.h:17:
/Sandbox/Stroika-Dev/Library/Sources/Stroika/Foundation/Traversal/Iterable.h:945:102: error: use of variable template 'kDefaultToStringConverter' requires template
      arguments
  945 |         template <typename RESULT_T = Characters::String, invocable<T> CONVERT_TO_RESULT = decltype (kDefaultToStringConverter<>),
      |                                                                                                      ^
/usr/lib/llvm-22/bin/../include/c++/v1/__type_traits/is_nothrow_destructible.h:27:85: note: in instantiation of template class
      'Stroika::Foundation::Traversal::Iterable<int>' requested here
   27 | struct _LIBCPP_NO_SPECIALIZATIONS is_nothrow_destructible : integral_constant<bool, __is_nothrow_destructible(_Tp)> {};
      |                                                                                     ^
/usr/lib/llvm-22/bin/../include/c++/v1/__type_traits/is_nothrow_destructible.h:56:78: note: in instantiation of template class
      'std::is_nothrow_destructible<Stroika::Foundation::Traversal::Iterable<int>>' requested here
   56 | _LIBCPP_NO_SPECIALIZATIONS inline constexpr bool is_nothrow_destructible_v = is_nothrow_destructible<_Tp>::value;
      |                                                                              ^
/usr/lib/llvm-22/bin/../include/c++/v1/__concepts/destructible.h:26:24: note: in instantiation of variable template specialization
      'std::is_nothrow_destructible_v<Stroika::Foundation::Traversal::Iterable<int>>' requested here
   26 | concept destructible = is_nothrow_destructible_v<_Tp>;
      |                        ^
/usr/lib/llvm-22/bin/../include/c++/v1/__concepts/destructible.h:26:24: note: while substituting template arguments into constraint expression here
   26 | concept destructible = is_nothrow_destructible_v<_Tp>;
      |                        ^~~~~~~~~~~~~~~~~~~~~~~~~~~~~~
/usr/lib/llvm-22/bin/../include/c++/v1/__concepts/constructible.h:27:30: note: while checking the satisfaction of concept 'destructible<Iterable<int>>' requested
      here
*/
#ifndef qCompilerAndStdLib_template_SubstDefaultTemplateParamVariableTemplate_Buggy

#if defined(__clang__)
// fixed on clang++17
// broken on clang++22
#define qCompilerAndStdLib_template_SubstDefaultTemplateParamVariableTemplate_Buggy                                                        \
    CompilerAndStdLib_AssumeBuggyIfNewerCheck_ (__clang_major__ <= 16 or __clang_major__ == 22)
#else
#define qCompilerAndStdLib_template_SubstDefaultTemplateParamVariableTemplate_Buggy 0
#endif

#endif

/*
      Compiling Library/Sources/Stroika/Foundation/Cryptography/Encoding/Algorithm/AES.cpp ... 
PLEASE submit a bug report to https://github.com/llvm/llvm-project/issues/ and include the crash backtrace, preprocessed source, and associated run script.
Stack dump:
0.      Program arguments: clang++-15 -I/Sandbox/Stroika-Dev/Builds/clang++-15-debug-libstdc++-c++23/ThirdPartyComponents/include/ -I/Sandbox/Stroika-Dev/Library/Sources/ -I/Sandbox/Stroika-Dev/IntermediateFiles/clang++-15-debug-libstdc++-c++23/ -I/Sandbox/Stroika-Dev/Builds/clang++-15-debug-libstdc++-c++23/ThirdPartyComponents/include/libxml2/ -D_GLIBCXX_DEBUG -DqDebug=1 -DqStroika_HasComponent_libcurl=1 -DqStroika_HasComponent_OpenSSL=1 -DqStroika_HasComponent_WinHTTP=0 -DqStroika_HasComponent_ATLMFC=0 -DqStroika_HasComponent_xerces=0 -DqStroika_HasComponent_libxml2=1 -DqStroika_HasComponent_zlib=1 -DqStroika_HasComponent_googletest=1 -DqStroika_HasComponent_sqlite=1 -DqStroika_HasComponent_LZMA=1 -DqStroika_HasComponent_boost=1 -DqStroika_Foundation_Debug_TraceToFile=1 -DqStroika_Foundation_Debug_DefaultTracingOn=1 -DLIBXML_STATIC --std=c++2b -Wall -Wno-switch -Wno-sign-compare -Wno-unused-function -Wno-psabi -Wno-unused-local-typedef -Wno-future-compat -Wno-unqualified-std-cast-call -g -fsanitize=address,undefined -stdlib=libstdc++ -c AES.cpp -o /Sandbox/Stroika-Dev/IntermediateFiles/clang++-15-debug-libstdc++-c++23/Library/Foundation/Cryptography/Encoding/Algorithm/AES.o
1.      ./../../../Execution/../Characters/ToString.inl:454:73: current parser token ','
2.      ./../../../Execution/../Characters/ToString.inl:438:1: parsing namespace 'Stroika'
3.      ./../../../Execution/../Characters/ToString.inl:448:5: parsing function body 'Stroika::Foundation::Traversal::Iterable::Join'
4.      ./../../../Execution/../Characters/ToString.inl:448:5: in compound statement ('{}')
Stack dump without symbol names (ensure you have llvm-symbolizer in your PATH or set the environment var `LLVM_SYMBOLIZER_PATH` to point to it):
*/
#ifndef qCompilerAndStdLib_kDefaultToStringConverter_Buggy

#if defined(__clang__)
#define qCompilerAndStdLib_kDefaultToStringConverter_Buggy CompilerAndStdLib_AssumeBuggyIfNewerCheck_ (__clang_major__ <= 16)
#else
#define qCompilerAndStdLib_kDefaultToStringConverter_Buggy 0
#endif

#endif

/*
esponse.h: In member function ‘auto Stroika::Frameworks::WebServer::Response::UpdateHeader(FUNCTION&&)’:
Response.h:373:30: error: no match for ‘operator==’ (operand types are ‘unsigned char:3’ and ‘Stroika::Frameworks::WebServer::Response::State’)
  373 |             Require (fState_ == State::ePreparingHeaders);
      |                      ~~~~~~~ ^~ ~~~~~~~~~~~~~~~~~~~~~~~~
      |                      |                 |
      |                      unsigned char:3   Stroika::Frameworks::WebServer::Response::State
../../Foundation/Characters/../Configuration/../Debug/Assertions.h:215:24: note: in definition of macro ‘
 */
#ifndef qCompilerAndStdLib_enum_with_bitLength_opequals_Buggy

#if defined(__GNUC__) && !defined(__clang__)
// FIRST SEEEN BROKEN IN GCC 11
#define qCompilerAndStdLib_enum_with_bitLength_opequals_Buggy CompilerAndStdLib_AssumeBuggyIfNewerCheck_ (__GNUC__ == 11)
#else
#define qCompilerAndStdLib_enum_with_bitLength_opequals_Buggy 0
#endif
#endif

/*
 *      ACCORDING To https://en.cppreference.com/w/cpp/locale/time_get/get
 * 
 *              m   parses the month as a decimal number (range [01,12]), leading zeroes permitted but not required
 * 
 *      CODE to reprodcue bug online:
 *              https://onlinegdb.com/Sy1IZ0-md
 * 
 *      GCC bug report:
 *              https://gcc.gnu.org/bugzilla/show_bug.cgi?id=99439
 *              (known bug but they said DUP of other report - still not fixed -LGP 2021-05-12)
 *              https://gcc.gnu.org/bugzilla/show_bug.cgi?id=45896 (about 10 years old so not sure gonna be fixed anytime soon)
 * 
 *      but libstdc++ doesn't appear to support the leading zero.
 */
#ifndef qCompilerAndStdLib_locale_time_get_PCTM_RequiresLeadingZero_Buggy
#if defined(_GLIBCXX_RELEASE)
#define qCompilerAndStdLib_locale_time_get_PCTM_RequiresLeadingZero_Buggy (_GLIBCXX_RELEASE <= 11)
#else
#define qCompilerAndStdLib_locale_time_get_PCTM_RequiresLeadingZero_Buggy 0
#endif
#endif

/*
 *  libstdc++ 11's variant::operator= (T&&) - assigning one of its alternatives - is not constexpr (P2231R1, constexpr optional
 *  and variant, came in libstdc++ 12), so a constexpr function doing so fails to compile:
 *
 *      Number.inl:188:24: error: call to non-'constexpr' function 'std::enable_if_t<...> std::variant<_Types>::operator=(_Tp&&)
 *          [with _Tp = const Stroika::Foundation::Characters::Number::Punctuation&; ...]'
 *
 *  The workaround assigns a whole variant instead (its defaulted copy/move assignment, constexpr when the alternatives are trivial).
 */
#ifndef qCompilerAndStdLib_constexpr_variant_assign_alternative_Buggy
#if defined(_GLIBCXX_RELEASE)
#define qCompilerAndStdLib_constexpr_variant_assign_alternative_Buggy (_GLIBCXX_RELEASE <= 11)
#else
#define qCompilerAndStdLib_constexpr_variant_assign_alternative_Buggy 0
#endif
#endif

/*
 *  libstdc++'s debug mode (_GLIBCXX_DEBUG) cannot iterate a vector of reflections (std::meta::info) - e.g. what
 *  nonstatic_data_members_of returns: its checked iterator's functions are not consteval, as a reflection's type requires:
 *
 *      /usr/include/c++/16/debug/safe_iterator.h:481:56: error: consteval-only expressions are only allowed in a constant-evaluated context
 *      /usr/include/c++/16/debug/safe_iterator.h:480:7: error: function of consteval-only type must be declared 'consteval'
 */
#ifndef qCompilerAndStdLib_reflection_GLIBCXX_DEBUG_Buggy
#if defined(_GLIBCXX_RELEASE) and defined(_GLIBCXX_DEBUG)
// still broken in libstdc++ 16.2
#define qCompilerAndStdLib_reflection_GLIBCXX_DEBUG_Buggy CompilerAndStdLib_AssumeBuggyIfNewerCheck_ (_GLIBCXX_RELEASE <= 16)
#else
#define qCompilerAndStdLib_reflection_GLIBCXX_DEBUG_Buggy 0
#endif
#endif

/*
 *  NOT a bug - a choice the standard leaves to each library: whether copying a std::shared_ptr (its use-count increment) is an
 *  acquire. Every library's decrement is acq_rel (the last owner must see the others' uses before it deletes), and use_count ()
 *  a relaxed load; shared_ptr itself needs no ordering from the increment:
 *
 *      libstdc++ 11 to 16      acquire - ext/atomicity.h: __atomic_fetch_add (__mem, __val, __ATOMIC_ACQ_REL)
 *      libc++ 22               relaxed - __libcpp_atomic_refcount_increment: __atomic_add_fetch (..., 1, __ATOMIC_RELAXED)
 *      MSVC STL 14.51          relaxed - _MT_INCR: _INTRIN_RELAXED (_InterlockedIncrement)
 *
 *  1 only for the versions checked; any other library or version - a newer libstdc++ too - is 0, the safe guess. Memory::SharedByValue
 *  relies on it only in ThreadSanitizer builds, which see no fences: there it checks for a sole owner through a copy, which (only
 *  where this is 1) synchronizes with the release of a copy just dropped on another thread - so a wrong 1 is a real race there.
 *  Foundation_Execution_Threads.SynchronizedSequence_CopyReadElsewhereWhileWritten_ reports that race under ThreadSanitizer. A
 *  libstdc++ outside the versions checked makes that test warn (a REGRESSION TEST ISSUE) in every build - and in a ThreadSanitizer
 *  build g++ warns of the fence SharedByValue then uses (-Wtsan), and the test reports the race: check its ext/atomicity.h, and
 *  raise the 16.
 */
#ifndef qCompilerAndStdLib_shared_ptr_copy_is_acquire
#if defined(_GLIBCXX_RELEASE)
#define qCompilerAndStdLib_shared_ptr_copy_is_acquire (11 <= _GLIBCXX_RELEASE and _GLIBCXX_RELEASE <= 16)
#else
#define qCompilerAndStdLib_shared_ptr_copy_is_acquire 0
#endif
#endif

/*
 *  g++ (11 to 16) with -fsanitize=undefined will not evaluate, in a constant expression, a comparison of a static's address
 *  (an inline variable template's, or a function's static) with nullptr - though no object's address is null; without it
 *  g++ evaluates it, as clang and MSVC do. Seen as EnumNameText::View () compares its pointer (into
 *  Private_::kLongEnumIdentifier_<V>) with nullptr, and as libstdc++ 12's debug-mode span (p, n) checks p (the Memory test):
 *
 *      Enumeration.inl:196:27: error: '(((const char8_t*)(& Stroika::Foundation::Common::Private_::kLongEnumIdentifier_<...>
 *          .std::array<char8_t, 72>::_M_elems)) == 0)' is not a constant expression
 *
 *  g++ before 14 cannot tell at compile time whether it is building with the undefined behavior sanitizer (Debug/Sanitizer.h),
 *  so this is set for every g++. The workaround tests what says the same without the pointer (EnumNameText: its length).
 *
 *  The name is for the case first seen, an inline variable template's address; a function's static has the bug too.
 */
#ifndef qCompilerAndStdLib_constexpr_inline_variable_address_compared_to_null_Buggy
#if defined(__GNUC__) and not defined(__clang__)
#define qCompilerAndStdLib_constexpr_inline_variable_address_compared_to_null_Buggy                                                        \
    CompilerAndStdLib_AssumeBuggyIfNewerCheck_ (__GNUC__ <= 16)
#else
#define qCompilerAndStdLib_constexpr_inline_variable_address_compared_to_null_Buggy 0
#endif
#endif

/*
 *  g++ 16 (16.0.1 20260322, Ubuntu 26.04's), with -freflection only: a static data member declared in its class C as a class
 *  template specialization over C - optional<C>, Synchronized<C> - instantiates it there, with C still incomplete, though a
 *  declaration (not a definition) needs no complete type:
 *
 *      type_traits:3718:7: error: invalid use of incomplete type 'class Stroika::Foundation::Time::Timezone'
 *      ...
 *      Timezone.h:150:41:   required from here
 *          static const optional<Timezone> kUnknown; // defined constexpr
 *
 *  Without -freflection, and with clang, it compiles. The workaround declares a reference to it instead, bound to an object
 *  defined after C is complete.
 */
/*
 *  libstdc++ 16's debug mode (_GLIBCXX_DEBUG), with -freflection: a vector of std::meta::info can be neither iterated nor
 *  indexed - its checked iterator and operator[] are not consteval, as a consteval-only type needs:
 *
 *      debug/safe_iterator.h:481:56: error: consteval-only expressions are only allowed in a constant-evaluated context
 *      debug/safe_iterator.h:480:7: error: function of consteval-only type must be declared 'consteval'
 *
 *  The workaround walks its data ().
 */
#ifndef qCompilerAndStdLib_reflection_debug_mode_vector_of_info_Buggy
#if defined(_GLIBCXX_DEBUG) and defined(__cpp_impl_reflection) and defined(_GLIBCXX_RELEASE)
#define qCompilerAndStdLib_reflection_debug_mode_vector_of_info_Buggy CompilerAndStdLib_AssumeBuggyIfNewerCheck_ (_GLIBCXX_RELEASE <= 16)
#else
#define qCompilerAndStdLib_reflection_debug_mode_vector_of_info_Buggy 0
#endif
#endif

#ifndef qCompilerAndStdLib_reflection_static_member_type_instantiated_while_incomplete_Buggy
#if defined(__GNUC__) and not defined(__clang__) and defined(__cpp_impl_reflection)
#define qCompilerAndStdLib_reflection_static_member_type_instantiated_while_incomplete_Buggy                                               \
    CompilerAndStdLib_AssumeBuggyIfNewerCheck_ (__GNUC__ <= 16)
#else
#define qCompilerAndStdLib_reflection_static_member_type_instantiated_while_incomplete_Buggy 0
#endif
#endif

/*
 * This could be a docker or ubuntu issue, but appears to be an issue with glibc or libstdc++
 * 
From:    https://en.cppreference.com/w/cpp/locale/time_get/date_order
    mdy month, day, year (American locales)

    std::locale                  l{"en_US.utf8"}; // originally tested with locale {} - which defaulted to C-locale
    const time_get<wchar_t>&     tmget = use_facet<time_get<wchar_t>> (l);
    VerifyTestResultWarning (tmget.date_order () == time_base::mdy);    // fails – returns no_order

    REPORTED TO GCC folks as:
         https://gcc.gnu.org/bugzilla/show_bug.cgi?id=99556
         They responded this IS dup of https://gcc.gnu.org/bugzilla/show_bug.cgi?id=9635
         which is almost 20 years old, so dont hold breath on fix ;-) --LGP 2021-05-12

    NOTE:
        Since it appears the libg++ people have no intention of fixing this (anytime soon), instead of defaulting
        to wrong answer (with if defined(__GLIBCXX__) && __GLIBCXX__ <= 20220527) I'm just changing to 
        if defined(__GLIBCXX__)
        There is a check in the regtests (test_locale_time_get_date_order_no_order_Buggy) for when this is fixed, and it will warn if it ever is.
 */
#ifndef qCompilerAndStdLib_locale_time_get_date_order_no_order_Buggy
#if defined(_GLIBCXX_RELEASE)
#define qCompilerAndStdLib_locale_time_get_date_order_no_order_Buggy 1
#else
#define qCompilerAndStdLib_locale_time_get_date_order_no_order_Buggy 0
#endif
#endif

// DEPRECATED NAME - since 3.0d25 (to be removed in v3.0a1). No longer a workaround: since 3.0d25 Stroika registers std::formatter
// only for its own types (https://github.com/SophistSolutions/Stroika/issues/1216), so this is 0 everywhere.
#ifndef qCompiler_IUseToStringFormatterForFormatter_Buggy
#define qCompiler_IUseToStringFormatterForFormatter_Buggy 0
#endif

/**
 *      This is going to limit how much I can support ranges in Stroika v3.
 * 
./../Characters/Character.inl:168:24: error: no matching function for call to 'all_of'
        return ranges::all_of (fromS, charComparer);
                       ^~~~~~
./../Characters/Character.inl:250:20: note: in instantiation of function template specialization 'Stroika::Foundation::Characters::Character::IsASCII<Stroika::Foundation::Characters::Latin1>' requested here
            return IsASCII (s) ? eASCII : eLatin1;
                   ^
./../Characters/String.inl:167:28: note: in instantiation of function template specialization 'Stroika::Foundation::Characters::Character::IsASCIIOrLatin1<Stroika::Foundation::Characters::Latin1>' requested here
        switch (Character::IsASCIIOrLatin1 (s)) {
                           ^
./../Characters/String.inl:345:20: note: in instantiation of function template specialization 'Stroika::Foundation::Characters::String::mk_<Stroika::Foundation::Characters::Latin1>' requested here
            return mk_ (span<const Latin1>{reinterpret_cast<const Latin1*> (s.data ()), s.size ()});
                   ^



 file included from /Sandbox/Stroika-Dev/Library/Sources/Stroika/Foundation/Memory/InlineBuffer.h:403:
/Sandbox/Stroika-Dev/Library/Sources/Stroika/Foundation/Memory/InlineBuffer.inl:61:9: error: no member named 'uninitialized_copy' in namespace 'std::ranges'; did you mean simply 'uninitialized_copy'?
        ranges::uninitialized_copy (start, forward<ITERATOR_OF_T2> (end), this->begin (), this->begin () + sz);
        ^~~~~~~~~~~~~~~~~~~~~~~~~~
        uninitialized_copy
/usr/lib/llvm-15/bin/../include/c++/v1/__memory/uninitialized_algorithms.h:67:18: note: 'uninitialized_copy' declared here

Library/Sources/Stroika/Foundation/Containers/Mapping.inl:426:20: error: no member named 'any_of' in namespace 'std::ranges'; did you mean simply 'any_of'?
            return ranges::any_of (includeKeys, [&] (const key_type& k) { return keyEqualsComparer (key, k); });
                   ^~~~~~~~~~~~~~
                   any_of
/usr/lib/llvm-15/bin/../include/c++/v1/__algorithm/any_of.h:23:1: note: 'any_of' declared here

 */
#ifndef qCompilerAndStdLib_stdlib_ranges_pretty_broken_Buggy
#if defined(__clang_major__) && !defined(__APPLE__)
// libc++ 15 and 16 lack parts of ranges (ranges::uninitialized_copy and ranges::any_of, above). Gated on the clang version, so it is defined for
// clang with libstdc++ too, where the workaround is merely unneeded.
// appears fixed in XCode16 (but broken in XCode 15.3 which now inculudes clang++ version: 15.0.7 and reports as > 15????--LGP 2026-03-20)
#define qCompilerAndStdLib_stdlib_ranges_pretty_broken_Buggy CompilerAndStdLib_AssumeBuggyIfNewerCheck_ ((__clang_major__ <= 16))
#else
#define qCompilerAndStdLib_stdlib_ranges_pretty_broken_Buggy 0
#endif
#endif

/*
 *  libc++ before 17 has std::compare_three_way, but shared_ptr has no operator<=> (C++20's library comparisons, P1614), so
 *  compare_three_way cannot compare two shared_ptrs, and shared_ptr <=> nullptr does not compile. Seen in libc++ 15; 18 and
 *  later have it - and so does Apple's libc++ as of every supported Xcode (checked in Xcode 16.0's libc++ 18.1 and 26.3's).
 */
#ifndef qCompilerAndStdLib_stdlib_compare_three_way_present_but_Buggy
#if defined(_LIBCPP_VERSION) && _LIBCPP_VERSION < 170000
#define qCompilerAndStdLib_stdlib_compare_three_way_present_but_Buggy 1
#else
#define qCompilerAndStdLib_stdlib_compare_three_way_present_but_Buggy 0
#endif
#endif

/*
 *  libstdc++ 14 before 14.3, under ThreadSanitizer: a timed_mutex's try_lock_until, given a steady_clock time, does not
 *  compile -
 *      /usr/include/c++/14/mutex:205:48: error: 'class std::timed_mutex' has no member named '_M_clocklock'
 *  Its <mutex> tests '#ifdef _GLIBCXX_USE_PTHREAD_MUTEX_CLOCKLOCK', but c++config.h defines that macro in every build, as
 *  (_GLIBCXX_TSAN==0); the test should be #if. So under ThreadSanitizer, <mutex> calls _M_clocklock, which it does not
 *  declare there. Seen with Ubuntu 24.04's g++-14 (14.2.0, __GLIBCXX__ 20240908); 14.3 (Ubuntu 26.04's g++-14) tests #if,
 *  and compiles. The workaround passes a system_clock deadline instead, as libstdc++'s own try_lock_for does under
 *  ThreadSanitizer.
 */
#ifndef qCompilerAndStdLib_stdlib_timed_mutex_steady_clock_tsan_Buggy
#if defined(_GLIBCXX_RELEASE) and defined(_GLIBCXX_TSAN)
// a libstdc++ 14 from before 14.3.0's release (2025-05-23) is assumed broken
#define qCompilerAndStdLib_stdlib_timed_mutex_steady_clock_tsan_Buggy (_GLIBCXX_RELEASE == 14 and _GLIBCXX_TSAN and __GLIBCXX__ < 20250523)
#else
#define qCompilerAndStdLib_stdlib_timed_mutex_steady_clock_tsan_Buggy 0
#endif
#endif

/*
 *  Not a compiler bug - a library limitation: libc++ before 17 has no operator<=> for std::basic_string or std::optional
 *  (measured: missing in libc++ 15, present in 18; the history here says 16 lacked it too). So an 'auto operator<=> ()
 *  const = default' on a type with such a member is implicitly deleted there, and clang (-Wdefaulted-function-deleted)
 *  says so. Other libraries (libstdc++, MSVC, libc++ 17+) compare those members fine. Remove this once libc++ 16 and
 *  earlier are no longer supported (as of 3.0d25: clang++-15 with libc++ 15, on Ubuntu 22.04).
 *
 *  A type whose operator<=> is deleted with EVERY library (e.g. Database::Document::Projection, whose Set<> members have
 *  no ordering) should say '= delete' instead, not be covered by this.
 */
#ifndef qCompilerAndStdLib_explicitly_defaulted_threeway_warning_Buggy
#if defined(_LIBCPP_VERSION)
#define qCompilerAndStdLib_explicitly_defaulted_threeway_warning_Buggy (_LIBCPP_VERSION < 170000)
#else
#define qCompilerAndStdLib_explicitly_defaulted_threeway_warning_Buggy 0
#endif
#endif

/*
Configuration.cpp:126:21: error: no viable conversion from 'common_comparison_category_t<__synth_three_way_result<const String &, const String &>, __synth_three_way_result<const String &, const String &>, __synth_three_way_result<const Sequence<URI> &, const Sequence<URI> &>, __synth_three_way_result<const optional<String> &, const optional<String> &>>' (aka 'std::weak_ordering') to 'strong_ordering'
    strong_ordering tmp = tie (fProvider, fApplicationID, fRedirectURLs, fClientSecret) <=>
                    ^     ~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~
/Applications/Xcode_15.2.app/Contents/Developer/Platforms/MacOSX.platform/Developer/SDKs/MacOSX.sdk/usr/include/c++/v1/__compare/ordering.h:223:7: note: candidate constructor (the implicit copy constructor) not viable: no known conversion from 'common_comparison_category_t<__synth_three_way_result<const String &, const String &>, __synth_three_way_result<const String &, const String &>, __synth_three_way_result<const Sequence<URI> &, const Sequence<URI> &
*/
#ifndef qCompilerAndStdLib_tie_trick_spaceship_impl_Buggy

#if defined(_LIBCPP_VERSION)
// Only seen on XCode 15.2
#define qCompilerAndStdLib_tie_trick_spaceship_impl_Buggy (_LIBCPP_VERSION < 170000)
#else
#define qCompilerAndStdLib_tie_trick_spaceship_impl_Buggy 0
#endif

#endif

/**
 *  A compiler bug, not a me bug: g++ 12 and clang 15 evaluate 'requires (default_initializable<Mapping_HashTable>)' on
 *  Mapping_HashTable's own constructors while the class is still incomplete - g++ 12 fails with "template argument must be a
 *  complete class", clang 15 at the out-of-line definition - rather than when overload resolution considers the constructor.
 *  So on those, the same check is a static_assert in the constructor body. (Verified 2026-09-29 by forcing this to 0: both
 *  fail; every newer compiler builds the requires form.)
 */
#ifndef qCompilerAndStdLib_requires_breaks_sometimes_but_static_assert_ok_Buggy

#if defined(__clang__) && !defined(__APPLE__)
// seems fixed in clang++16
#define qCompilerAndStdLib_requires_breaks_sometimes_but_static_assert_ok_Buggy                                                            \
    CompilerAndStdLib_AssumeBuggyIfNewerCheck_ ((__clang_major__ <= 15))
#elif defined(__GNUC__) && !defined(__clang__)
// VERIFIED BROKEN IN GCC 12.3
// FIXED in GCC 13
#define qCompilerAndStdLib_requires_breaks_sometimes_but_static_assert_ok_Buggy CompilerAndStdLib_AssumeBuggyIfNewerCheck_ (__GNUC__ <= 12)
#else
#define qCompilerAndStdLib_requires_breaks_sometimes_but_static_assert_ok_Buggy 0
#endif

#endif

/**
 /../../Memory/../Streams/../Traversal/Iterable.h: In instantiation of ‘class Stroika::Foundation::Traversal::Iterable<Stroika::Foundation::Characters::String>’:
../../../Memory/../Streams/InputStream.inl:269:65:   required from here
../../../Memory/../Streams/../Traversal/Iterable.h:205:11: warning: ‘Stroika::Foundation::Traversal::Iterable<Stroika::Foundation::Characters::String>’ has a field ‘Stroika::Foundation::Traversal::Iterable<Stroika::Foundation::Characters::String>::_SharedByValueRepType Stroika::Foundation::Traversal::Iterable<Stroika::Foundation::Characters::String>::_fRep’ whose type has internal linkage [-Wsubobject-linkage]
      Compiling Library/Sources/Stroika/Foundation/Characters/CodePage.cpp ... 
      Compiling Library/Sources/Stroika/Foundation/Cryptography/OpenSSL/CipherAlgorithm.cpp ... 
      Compiling Library/Sources/Stroika/Foundation/Cryptography/Encoding/Algorithm/RC4.cpp ... 
In file included from ../Execution/../Characters/../Containers/Sequence.h:16,
                 from ../Execution/../Characters/String.h:15,
                 from ../Execution/Exceptions.h:15,
                 from CodePage.cpp:13:
../Execution/../Characters/../Containers/../Traversal/Iterable.h: In instantiation of ‘class Stroika::Foundation::Traversal::Iterable<Stroika::Foundation::Characters::Character>’:
../Execution/../Characters/String.h:163:52:   required from here
..
*/
#ifndef qCompilerAndStdLib_lambdas_in_unevaluatedContext_warning_Buggy

#if defined(__GNUC__) && !defined(__clang__)
// Issue (just warning) in GCC 13
// and GCC 14
#define qCompilerAndStdLib_lambdas_in_unevaluatedContext_warning_Buggy CompilerAndStdLib_AssumeBuggyIfNewerCheck_ (__GNUC__ <= 14)
#else
#define qCompilerAndStdLib_lambdas_in_unevaluatedContext_warning_Buggy 0
#endif

#endif

/*
#include <cassert>
#include <charconv>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <limits>

using namespace std;

int main ()
{
    using FLOAT_TYPE = float;
    auto f = numeric_limits<FLOAT_TYPE>::min ();
    auto sbPrecision = numeric_limits<FLOAT_TYPE>::digits10 + 1;
    assert (sbPrecision == 7);
    auto test = [] (FLOAT_TYPE f, int precision) {
        char fAsString[1024];
        auto r1 = to_chars (fAsString, fAsString + sizeof(fAsString), f, chars_format::general, precision);
        *r1.ptr = 0;
        if (precision == 7) {
            assert (r1.ptr-fAsString == 12);
            assert (strcmp (fAsString, "1.175494e-38") == 0);
        }
        // now complete roundtrip
        FLOAT_TYPE r2 = 0;
        auto [ptr, ec] = from_chars (fAsString, fAsString + sizeof(fAsString), r2);
        auto f3 = strtof (fAsString, nullptr);
        cerr << "precision " << precision << ", strtof =" << f3 << " and r2=" << r2 << "\n";
        assert (r2 == f);
    };
    test (f, sbPrecision+1);
    test (f, sbPrecision);
    return 0;
}*/
#ifndef qCompilerAndStdLib_from_chars_and_tochars_FP_Precision_Buggy

/*
#if defined(_LIBCPP_VERSION)
// Appears still buggy in 14.0 clang libc++ on ubuntu 22.04 (doesnt compile)
// Broken with 150007 on clang15 ubunto 22.04
#define qCompilerAndStdLib_from_chars_and_tochars_FP_Precision_Buggy (CompilerAndStdLib_AssumeBuggyIfNewerCheck_ (_LIBCPP_VERSION <= 15007))
*/
#if defined(_GLIBCXX_RELEASE) && !defined(_LIBCPP_VERSION)
// according to https://en.cppreference.com/w/cpp/compiler_support fixed in gcc11 (library so affects clang too if built with glibc)
// AT LEAST with clang++14, this is broken in _GLIBCXX_RELEASE==12 (Ubuntu 22.04)
#define qCompilerAndStdLib_from_chars_and_tochars_FP_Precision_Buggy CompilerAndStdLib_AssumeBuggyIfNewerCheck_ (_GLIBCXX_RELEASE <= 12)
#else
#define qCompilerAndStdLib_from_chars_and_tochars_FP_Precision_Buggy 0
#endif
#endif

/*
 *  libc++'s num_get - so a stream's >> - sets failbit reading a subnormal number, though it is representable (the value is kept):
 *  it reads with strtod, and takes strtod's ERANGE, which a subnormal result gets too, as out of range. LLVM bug 39012,
 *  "ostream writes a double that istream can't read" (https://bugs.llvm.org/show_bug.cgi?id=39012). In the "C" locale:
 *
 *      istringstream{"4.9406564584124654e-324"} >> d      failbit, d == denorm_min        (libstdc++, MSVC: no failbit)
 *
 *  Foundation_Characters.StdLib_num_get_subnormal_ checks the library itself: with this define 0, it says whether the bug is still there.
 */
#ifndef qCompilerAndStdLib_num_get_subnormal_failbit_Buggy

#if defined(_LIBCPP_VERSION)
// broken in 15007 (clang++-15, Ubuntu 22.04), 220102 (Ubuntu 26.04), 220108 (Ubuntu 26.10)
// broken in Apple's - XCode 16.4 and 26.3 (CI, 2026-11-05)
#define qCompilerAndStdLib_num_get_subnormal_failbit_Buggy CompilerAndStdLib_AssumeBuggyIfNewerCheck_ (_LIBCPP_VERSION <= 220108)
#else
#define qCompilerAndStdLib_num_get_subnormal_failbit_Buggy 0
#endif

#endif

/**
 *  clang with libstdc++ 15 or later in C++26 cannot check, at compile time, a format string with a dynamic width or precision:
 *
 *      std::string f (double val, unsigned n) { return std::format ("{:.{}f}", val, n); }
 *
 *  error: call to consteval function 'std::basic_format_string<char, double, unsigned int &>::basic_format_string<char[8]>' is not a constant expression
 *  note: undefined function '__check_dynamic_spec<int, unsigned int, long long, unsigned long long>' cannot be used in a constant expression
 *
 *  libstdc++ declares that consteval member template in basic_format_parse_context and defines it out of line, ahead of
 *  basic_format_string's constructor, but clang never instantiates it - so this looks like a clang bug. Inside a lambda the
 *  same failure shows instead as "call to immediate function '...::(lambda)::operator()' is not a constant expression" at
 *  the lambda's call (P2564 makes the lambda consteval).
 *
 *  Broken with clang++ 20, 21 and 22 using libstdc++ 15 and 16 (_GLIBCXX_RELEASE 16 is Ubuntu 26.04's 16-20260322 snapshot);
 *  fine with libstdc++ 13 and 14 (no check_dynamic_spec), with libc++, and with g++ 16. Workaround: vformat - checked at run
 *  time instead.
 */
#ifndef qCompilerAndStdLib_format_dynamic_spec_Buggy
#if defined(__clang__) and not defined(__APPLE__) and defined(_GLIBCXX_RELEASE) and defined(__cpp_lib_format)
#if __cpp_lib_format >= 202305L
#define qCompilerAndStdLib_format_dynamic_spec_Buggy CompilerAndStdLib_AssumeBuggyIfNewerCheck_ (__clang_major__ <= 22)
#else
#define qCompilerAndStdLib_format_dynamic_spec_Buggy 0
#endif
#else
#define qCompilerAndStdLib_format_dynamic_spec_Buggy 0
#endif
#endif

/**
 *  clang 20 and later never destroy a lambda's closure temporary - so nor what its init-captures copied - when the lambda is
 *  in a default member initializer used by aggregate initialization (designated initializers, say):
 *
 *      struct S { bool fB{false}; Counted fA; Holder fH{std::function<void ()>{[a = fA] () {}}}; };
 *      S s{.fB = true};    // the closure's copy of fA is never destroyed; S s; is fine
 *
 *  ==105830==ERROR: LeakSanitizer: detected memory leaks
 *  Direct leak of 72 byte(s) in 1 object(s) allocated from:
 *      ... Stroika::Foundation::IO::Network::Socket::Ptr::Ptr(Stroika::Foundation::IO::Network::Socket::Ptr const&)
 *
 *  https://github.com/llvm/llvm-project/issues/196469 - clang 19 was fine. Fixed for init-captures by llvm commit 369b87ec540d
 *  (2026-10-22), on main - so clang 24 - and not in release/23.x as of 2026-11-10. Seen with clang 20 and 22, with libc++
 *  (the Transfer test's server, ubuntu-26.04-clang++-22-debug); a probe with libstdc++ 16 did not leak.
 */
#ifndef qCompilerAndStdLib_lambda_initcapture_in_dmi_aggregate_init_leaks_Buggy
#if defined(__clang__) and not defined(__APPLE__)
#define qCompilerAndStdLib_lambda_initcapture_in_dmi_aggregate_init_leaks_Buggy                                                            \
    CompilerAndStdLib_AssumeBuggyIfNewerCheck_ ((20 <= __clang_major__ and __clang_major__ <= 23))
#else
#define qCompilerAndStdLib_lambda_initcapture_in_dmi_aggregate_init_leaks_Buggy 0
#endif
#endif

/**
 *  g++ with -fsanitize=undefined (or -fno-delete-null-pointer-checks) cannot check, at compile time, a format string held in a
 *  static array rather than a string literal - as "..."_f's widened copy is (Characters::FormatLiteral): libstdc++'s
 *  string_view::find tests the address it found ('if (__p)'), and g++ then takes nothing about a static object's address - a
 *  template parameter object's neither - to be non-null:
 *
 *      error: '(((const wchar_t*)(& ...::FormatLiteral<...>::kWide_.std::array<wchar_t, 15>::_M_elems)) != 0)' is not a constant expression
 *
 *  Broken with g++ 13, 14, 15 and 16 (libstdc++'s <format>; fmtlib's check does not ask). g++ defines no macro for
 *  -fsanitize=undefined, so this cannot depend on it. Workaround: check a copy - an automatic variable, which g++ knows is not null.
 */
#ifndef qCompilerAndStdLib_format_check_StaticArray_Buggy
#if defined(__GNUC__) and not defined(__clang__)
#define qCompilerAndStdLib_format_check_StaticArray_Buggy CompilerAndStdLib_AssumeBuggyIfNewerCheck_ (__GNUC__ <= 16)
#else
#define qCompilerAndStdLib_format_check_StaticArray_Buggy 0
#endif
#endif

/**
 *  libc++ before 19 takes the '}' that ends an empty format-spec for a fill character when the text after the replacement
 *  field starts with an alignment ('<', '>' or '^'). So a type whose formatter forwards parse () to a standard formatter -
 *  Stroika's String, and every type formatted with Characters::ToString - throws at run time for "<a>{}</a>"_f(String{"x"}):
 *
 *      format_error: The fill option contains an invalid value
 *
 *  libc++'s own types are spared: it calls their formatters' parse () only after a ':'. Fixed in libc++ 19.1.0
 *  (https://github.com/llvm/llvm-project/pull/81305, "Don't treat a closing '}' as part of format-spec").
 */
#ifndef qCompilerAndStdLib_formatter_parse_closingBraceAsFill_Buggy
#if defined(_LIBCPP_VERSION) and not qStroika_HasComponent_fmtlib
#define qCompilerAndStdLib_formatter_parse_closingBraceAsFill_Buggy (_LIBCPP_VERSION < 190000)
#else
#define qCompilerAndStdLib_formatter_parse_closingBraceAsFill_Buggy 0
#endif
#endif

/**
 *  libc++ before 21, in C++23, formats a narrow string - a std::string, a std::string_view or a char array - into a wide
 *  string as a range of char, though the standard disables those formatters (LWG 3944), as C++20 already did
 *  formatter<const char*, wchar_t>. So std::formattable<std::string, wchar_t> says yes, and "..."_f - which hands std::format
 *  any argument it can format - never takes the string as a String (ASCII):
 *
 *      Expected equality of these values: "{}"_f(string{"abc"}) Which is: ['a', 'b', 'c'] and "abc"
 *
 *  Seen with libc++ 16, 17 and 18 (in C++20 it has no range formatting, so no such formatter). Fixed in libc++ 21.1.0
 *  (https://github.com/llvm/llvm-project/pull/128355, "Disables narrow string to wide string formatters").
 */
#ifndef qCompilerAndStdLib_formatter_narrowStringIntoWide_Buggy
#if defined(_LIBCPP_VERSION) and not qStroika_HasComponent_fmtlib and __cplusplus > 202002L
#define qCompilerAndStdLib_formatter_narrowStringIntoWide_Buggy (_LIBCPP_VERSION < 210000)
#else
#define qCompilerAndStdLib_formatter_narrowStringIntoWide_Buggy 0
#endif
#endif

/**
 mmandLine.cpp:121:20: error: unable to find string literal operator ‘operator""_f’ with ‘const char [17]’, ‘long unsigned int’ arguments
  121 |             return "(-{} {}|--{}={})"_f(*fSingleCharName, argName, *fLongName, argName);
      |                    ^~~~~~~~~~~~~~~~~~~~
CommandLine.cpp:124:20: error: unable to find string literal operator ‘operator""_f’ with ‘const char [11]’, ‘long unsigned int’ arguments
  124 |             return "(-{}|--{})"_f(*fSingleCharName, *fLongName);
      |                    ^~~~~~~~~~~~~~
 * 
 */
#ifndef qCompilerAndStdLib_formattable_FilterOnStringLitOp_Buggy
#if defined(__GNUC__) && !defined(__clang__)
#define qCompilerAndStdLib_formattable_FilterOnStringLitOp_Buggy CompilerAndStdLib_AssumeBuggyIfNewerCheck_ (__GNUC__ <= 14)
#elif qStroika_HasComponent_fmtlib
// Not a compiler bug: formatting with fmtlib (no <format>), Common::StdCompat::formattable is only an approximation - it
// rejects a char, and fails to compile for a std::byte - so "..."_f cannot filter its arguments on it
#define qCompilerAndStdLib_formattable_FilterOnStringLitOp_Buggy 1
#else
#define qCompilerAndStdLib_formattable_FilterOnStringLitOp_Buggy 0
#endif
#endif

#if qCompilerAndStdLib_formattable_FilterOnStringLitOp_Buggy
#define Stroika_Foundation_Common_formattable_FilterOnStringLitOp_BWA(...) typename
#else
#define Stroika_Foundation_Common_formattable_FilterOnStringLitOp_BWA(...) __VA_ARGS__
#endif

/*
 *  libstdc++'s std::from_chars (first, last, long double&) reads past 'last' when the text is inf or nan. In
 *  floating_from_chars.cc, pattern () does 'buf.assign (first, 0, len)': first is a const char*, so that builds a string
 *  from first up to its NUL - a strlen that ignores last - and then keeps len chars. The result is right, but the read is
 *  out of bounds. float and double never take that path. Seen in libstdc++ 11 through 16, and still in GCC master
 *  (2026-09). Only valgrind memcheck notices: the overread runs through a StackBuffer's uninitialized tail, which usually
 *  holds a zero byte before ASan's bounds would matter. The workaround NUL-terminates the buffer given to from_chars.
 *
 *  @see https://gcc.gnu.org/bugzilla/show_bug.cgi?id=127666 - a fix was posted 2026-10-01, targeted at GCC 14.5
 *       (https://gcc.gnu.org/pipermail/gcc-patches/2026-October/733201.html). _GLIBCXX_RELEASE is only the major version, so
 *       it cannot tell 14.4 from a fixed 14.5: once fixed releases ship, gate on __GLIBCXX__ (the release date) instead, or
 *       on the first major release that has the fix.
 *  @see https://github.com/gcc-mirror/gcc/blob/master/libstdc++-v3/src/c++17/floating_from_chars.cc (pattern)
 */
#ifndef qCompilerAndStdLib_from_chars_reads_past_end_Buggy
#if defined(_GLIBCXX_RELEASE)
// verified broken in libstdc++ 11, 12, 13, 14, 15 and 16
#define qCompilerAndStdLib_from_chars_reads_past_end_Buggy CompilerAndStdLib_AssumeBuggyIfNewerCheck_ (_GLIBCXX_RELEASE <= 16)
#else
#define qCompilerAndStdLib_from_chars_reads_past_end_Buggy 0
#endif
#endif

/*

 ...  Stroika/ThirdPartyComponents/libxml2 -    [Succeeded]
Building Stroika Library {g++-11-debug}:
   Building Stroika Foundation Objs {g++-11-debug}:
      Compiling Library/Sources/Stroika/Foundation/Cache/Statistics.cpp ... 
In file included from /Sandbox/Stroika-Dev/Library/Sources/Stroika/Foundation/Characters/Format.h:241,
                 from Statistics.cpp:6:
/Sandbox/Stroika-Dev/Library/Sources/Stroika/Foundation/Characters/Format.inl: In copy constructor ‘constexpr Stroika::Foundation::Characters::FormatString<char>::FormatString(const Stroika::Foundation::Characters::FormatString<char>&)’:
/Sandbox/Stroika-Dev/Library/Sources/Stroika/Foundation/Characters/Format.inl:52:11: error: call to non-‘constexpr’ function ‘std::__debug::vector<_Tp, _Allocator>::vector(const std::__debug::vector<_Tp, _Allocator>&) [with _Tp = wchar_t; _Allocator = std::allocator<wchar_t>]’
   52 |         : fStringData_{src.fStringData_}
      |           ^~~~~~~~~~~~~~~~~~~~~~~~~~~~~~
In file included from /usr/include/c++/11/vector:76,
                 from /usr/include/c++/11/functional:62,
                 
*/
#ifndef qCompilerAndStdLib_vector_constexpr_Buggy
#if defined(_GLIBCXX_RELEASE)
#define qCompilerAndStdLib_vector_constexpr_Buggy CompilerAndStdLib_AssumeBuggyIfNewerCheck_ (_GLIBCXX_RELEASE <= 12)
#else
#define qCompilerAndStdLib_vector_constexpr_Buggy 0
#endif
#endif

/*
andbox/Stroika-Dev/Library/Sources/Stroika/Foundation/Execution/Async.inl: In instantiation of ‘Stroika::Foundation::Execution::RunAll<{anonymous}::Foundation_Execution_AsyncRunAll__Test::TestBody()::<lambda()>, {anonymous}::Foundation_Execution_AsyncRunAll__Test::TestBody()::<lambda()>, {anonymous}::Foundation_Execution_AsyncRunAll__Test::TestBody()::<lambda()> >({anonymous}::Foundation_Execution_AsyncRunAll__Test::TestBody()::<lambda()>, {anonymous}::Foundation_Execution_AsyncRunAll__Test::TestBody()::<lambda()>, {anonymous}::Foundation_Execution_AsyncRunAll__Test::TestBody()::<lambda()>)::<lambda(std::index_sequence<I ...>)> [with long unsigned int ...Idx = {0, 1, 2}; std::index_sequence<I ...> = std::integer_sequence<long unsigned int, 0, 1, 2>]’:
/Sandbox/Stroika-Dev/Library/Sources/Stroika/Foundation/Execution/Async.inl:37:14:   required from ‘auto Stroika::Foundation::Execution::RunAll(I ...) [with I = {{anonymous}::Foundation_Execution_AsyncRunAll__Test::TestBody()::<lambda()>, {anonymous}::Foundation_Execution_AsyncRunAll__Test::TestBody()::<lambda()>, {anonymous}::Foundation_Execution_AsyncRunAll__Test::TestBody()::<lambda()>}]’
Test.cpp:53:35:   required from here
/Sandbox/Stroika-Dev/Library/Sources/Stroika/Foundation/Execution/Async.inl:28:34: internal compiler error: in tsubst_pack_expansion, at cp/pt.c:13271
   28 |                 return tuple_cat ([&] () {
      |                        ~~~~~~~~~~^~~~~~~~~
   29 |                     if constexpr (not is_void_v<invoke_result_t<tuple_element_t<Idx, tuple<I...>>>>) {
      |                     ~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~
   30 |                         return make_tuple (get<Idx> (futures).get ());
      |                         ~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~
   31 |                     }
      |                     ~             
   32 |                     else {
      |                     ~~~~~~        
   33 |                         get<Idx> (futures).get (); // wait for completion, but skip result
      |                         ~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~
   34 |                         return tuple<> ();
      |                         ~~~~~~~~~~~~~~~~~~
   35 |                     }
      |                     ~             
   36 |                 }()...);
      |                 ~~~~~~~           
0x7f4fbd880d8f __libc_start_call_main
        ../sysdeps/nptl/libc_start_call_main.h:58
0x7f4fbd880e3f __libc_start_main_impl
        ../csu/libc-start.c:392
Please submit a full bug report,
with preprocessed source if appropriate.
Please include the complete backtrace with any bug report.
See <file:///usr/share/doc/gcc-11/README.Bugs> for instructions.
make[3]: *** [/Sandbox/Stroika-Dev//ScriptsLib/SharedBuildRules-Default.mk:66: /Sandbox/Stroika-Dev/IntermediateFiles/g++-11-debug/Tests/42/Test.o] Error 1
make[2]: *** [Makefile:163: 42] Error 2
make[2]: *** Waiting for unfinished jobs....
*/
#ifndef qCompilerAndStdLib_tsubst_pack_expansion_Buggy
#if defined(__GNUC__) && !defined(__clang__)
#define qCompilerAndStdLib_tsubst_pack_expansion_Buggy CompilerAndStdLib_AssumeBuggyIfNewerCheck_ (__GNUC__ <= 11)
#else
#define qCompilerAndStdLib_tsubst_pack_expansion_Buggy 0
#endif
#endif

/*
 - Checking ...  Stroika/ThirdPartyComponents/sqlite -  [Succeeded]
   Stroika/ThirdPartyComponents/libxml2 Build 2.12.5 {g++-13-debug}:
      libxml2 2.12.5 - Checking ...  Stroika/ThirdPartyComponents/libxml2 -    [Succeeded]
Building Stroika Library {g++-13-debug}:
   Computing /Sandbox/Stroika-Dev/IntermediateFiles/g++-13-debug/Library/Foundation/cached-list-objs
   Building Stroika Foundation Objs {g++-13-debug}:
      Compiling Library/Sources/Stroika/Foundation/Cache/Statistics.cpp ... 
In file included from /Sandbox/Stroika-Dev/Library/Sources/Stroika/Foundation/Characters/Format.h:267,
                 from Statistics.cpp:6:
/Sandbox/Stroika-Dev/Library/Sources/Stroika/Foundation/Characters/Format.inl: In copy constructor ‘constexpr Stroika::Foundation::Characters::FormatString<char>::FormatString(const Stroika::Foundation::Characters::FormatString<char>&)’:
/Sandbox/Stroika-Dev/Library/Sources/Stroika/Foundation/Characters/Format.inl:57:11: warning: call to non-‘constexpr’ function ‘std::__debug::vector<_Tp, _Allocator>::vector(const std::__debug::vector<_Tp, _Allocator>&) [with _Tp = wchar_t; _Allocator = std::allocator<wchar_t>]’ [-Winvalid-constexpr]
   57 |         : fStringData_{src.fStringData_}
      |           ^~~~~~~~~~~~~~~~~~~~~~~~~~~~~~
In file included from /usr/include/c++/13/vector:76,
                 from /usr/include/c++/13/chrono:47,
                 from /Sandbox/Stroika-Dev/Library/Sources/Stroika/Foundation/Configuration/Concepts.h:9,
                 from /Sandbox/Stroika-Dev/Library/Sources/Stroika/Foundation/Characters/Format.h:16:
/usr/include/c++/13/debug/vector:212:7: note: ‘std::__debug::vector<_Tp, _Allocator>::vector(const std::__debug::vector<_Tp, _Allocator>&) [with _Tp = wchar_t; _Allocator = std::allocator<wchar_t>]’ is not usable as a ‘constexpr’ function because:

*/
#ifndef qCompilerAndStdLib_vector_constexpr_warning_Buggy
#if defined(_GLIBCXX_RELEASE)
#define qCompilerAndStdLib_vector_constexpr_warning_Buggy (_GLIBCXX_RELEASE == 13)
#else
#define qCompilerAndStdLib_vector_constexpr_warning_Buggy 0
#endif
#endif

/*
In file included from ./../Characters/../Containers/Factory/KeyedCollection_Factory.inl:16:
In file included from ./../Characters/../Containers/Factory/../Concrete/KeyedCollection_stdset.h:136:
./../Characters/../Containers/Concrete/KeyedCollection_stdset.inl:60:22: error: no viable constructor or deduction guide for deduction of template arguments of 'SetInOrderComparer'
            , fData_{SetInOrderComparer{keyExtractor, inorderComparer}}
                     ^



  Compiling Library/Sources/Stroika/Foundation/Execution/IntervalTimer.cpp ... 
In file included from IntervalTimer.cpp:18:
In file included from ./IntervalTimer.h:10:
In file included from /Sandbox/Stroika-Dev/Library/Sources/Stroika/Foundation/Containers/KeyedCollection.h:594:
In file included from /Sandbox/Stroika-Dev/Library/Sources/Stroika/Foundation/Containers/KeyedCollection.inl:14:
In file included from /Sandbox/Stroika-Dev/Library/Sources/Stroika/Foundation/Containers/Factory/KeyedCollection_Factory.h:123:
In file included from /Sandbox/Stroika-Dev/Library/Sources/Stroika/Foundation/Containers/Factory/KeyedCollection_Factory.inl:16:
In file included from /Sandbox/Stroika-Dev/Library/Sources/Stroika/Foundation/Containers/Factory/../Concrete/KeyedCollection_stdset.h:148:
/Sandbox/Stroika-Dev/Library/Sources/Stroika/Foundation/Containers/Factory/../Concrete/KeyedCollection_stdset.inl:59:22: error: no viable constructor or deduction guide for deduction of template arguments of 'SetInOrderComparer'
   59 |             , fData_{SetInOrderComparer{keyExtractor, inorderComparer}}
      |                      ^
/usr/lib/llvm-18/bin/../include/c++/v1/__memory/construct_at.h:41:46: note: in instantiation of member function 'Stroika::Foundation::Containers::Concrete::KeyedCollection_stdset<Stroika::Foundation::Execution::IntervalTimer::RegisteredTask, Stroika::Foundation::Execution::Function<void ()>, Stroika::Foundation::Containers::KeyedCollection_DefaultTraits<Stroika::Foundation::Execution::IntervalTimer::RegisteredTask, Stroika::Foundation::Execution::Function<void ()>, 
                     */
#ifndef qCompilerAndStdLib_deduce_template_arguments_CTOR_Buggy

#if defined(__clang__) && !defined(__APPLE__)
// appears still broken in clang++-13
// appears still broken in clang++-14
// appears still broken in clang++-15
// appears still broken in clang++-16
// appears still broken in clang++-17
// appears still broken in clang++-18
// appears fixed for clang++19
#define qCompilerAndStdLib_deduce_template_arguments_CTOR_Buggy CompilerAndStdLib_AssumeBuggyIfNewerCheck_ ((__clang_major__ <= 18))
#else
#define qCompilerAndStdLib_deduce_template_arguments_CTOR_Buggy 0
#endif

#endif

/**
 *  The error below is clang's (Apple's, in CI); its branch is commented out below. GCC 11 to 13's, which this is
 *  defined for, is not recorded here.
 *
 Compiling Tests/42/Test.cpp ... 
Test.cpp:642:38: error: alias template 'SynchronizedLRUCache' requires template arguments; argument deduction only allowed for class templates
                SynchronizedLRUCache cache        = Cache::Factory::SynchronizedLRUCache_WithHash<string, string>{}(10u, 10u);
                                     ^
/Users/runner/work/Stroika/Stroika/Library/Sources/Stroika/Foundation/Cache/LRUCache.h:710:5: note: template is declared here
    using SynchronizedLRUCache = LRUCache<KEY, VALUE, LRUCacheSupport::InternallySynchronizedTraits<TRAITS>>;
    ^
      Linking Test Builds/Debug/Tests/Test40 (Foundation::Execution::Threads) ... 
      Compiling Tests/43/Test.cpp ... 
1 error generated.
 */
#ifndef qCompilerAndStdLib_deduce_template_arguments_Using_Buggy

// #elif defined(__clang__) && !defined(__APPLE__)
// // appears still broken in clang++-???
// #define qCompilerAndStdLib_deduce_template_arguments_Using_Buggy CompilerAndStdLib_AssumeBuggyIfNewerCheck_ ((__clang_major__ <= 18))
#if defined(__GNUC__) && !defined(__clang__)
// appears BROKEN IN GCC 11
// appears BROKEN IN GCC 12
// appears BROKEN IN GCC 13
#define qCompilerAndStdLib_deduce_template_arguments_Using_Buggy CompilerAndStdLib_AssumeBuggyIfNewerCheck_ (__GNUC__ <= 13)
#else
#define qCompilerAndStdLib_deduce_template_arguments_Using_Buggy 0
#endif

#endif

/*
 * NOW ALLOWED IN C++17
Test.cpp:173:31: error: template template argument has different template parameters than its corresponding template template parameter
                Memoizer<int, LRUCache, int, int> memoizer{[&totalCallsCount](int a, int b) { totalCallsCount++;  return a + b; }};
                              ^
/Users/lewis/Sandbox/Stroika-Remote-Build-Dir/Library/Sources/Stroika/Foundation/Cache/LRUCache.h:86:5: note: too many template parameters in template template argument
    template <typename KEY, typename VALUE, typename KEY_EQUALS_COMPARER = equal_to<KEY>, typename KEY_HASH_FUNCTION = nullptr_t, typename STATS_TYPE = Statistics::StatsType_DEFAULT>


     Linking Builds/Debug/Samples-SQL/SQL ... 
/Users/lewis/Sandbox/StroikaDev/Samples/SystemPerformanceClient//Sources/SystemPerformanceClient.cpp:71:16: error: no matching function for call to 'clock_cast'
**/
#ifndef qCompilerAndStdLib_template_template_argument_as_different_template_paramters_Buggy

#if defined(__clang__) && !defined(__APPLE__)
// verified still broken in clang++-14
// verified still broken in clang++-15
// verified still broken in clang++-16
// verified still broken in clang++-17
// verified still broken in clang++-18
// appears fixed for clang++19
#define qCompilerAndStdLib_template_template_argument_as_different_template_paramters_Buggy                                                \
    CompilerAndStdLib_AssumeBuggyIfNewerCheck_ ((__clang_major__ <= 18))
#else
#define qCompilerAndStdLib_template_template_argument_as_different_template_paramters_Buggy 0
#endif

#endif

/*
 * qCompilerAndStdLib_template_template_auto_deduced_Buggy fails on SystemPerformanceClient sample
 * 
 * 
C:\Sandbox\Stroika\DevRoot\Samples\SystemPerformanceClient\Sources\SystemPerformanceClient.cpp(71): error C2672: 'Stroika::Foundation::Time::clock_cast': no matching overloaded function found
C:\Sandbox\Stroika\DevRoot\Library\Sources\Stroika\Foundation\Time\Clock.h(33): note: could be 'RANGE<DESTINATION_CLOCK_T::time_point> Stroika::Foundation::Time::clock_cast(RANGE<std::chrono::time_point<_Clock,_Duration>>)'
C:\Sandbox\Stroika\DevRoot\Samples\SystemPerformanceClient\Sources\SystemPerformanceClient.cpp(71): note: 'RANGE<DESTINATION_CLOCK_T::time_point> Stroika::Foundation::Time::clock_cast(RANGE<std::chrono::time_point<_Clock,_Duration>>)': could not deduce template argument for 'RANGE<std::chrono::time_point<_Clock,_Duration>>' from 'Stroika::Foundation::Traversal::Range<Stroika::Foundation::Time::TimePointSeconds,Stroika::Foundation::Traversal::RangeTraits::Default<Stroika::Foundation::Time::TimePointSeconds>>'
C:\Sandbox\Stroika\DevRoot\Library\Sources\Stroika\Foundation\Time\Clock.h(31): note: or       'DESTINATION_CLOCK_T::time_point Stroika::Foundation::Time::clock_cast(std::chrono::time_point<_Clock,_Duration>)'
C:\Sandbox\Stroika\DevRoot\Samples\SystemPerformanceClient\Sources\SystemPerformanceClient.cpp(71): note: 'DESTINATION_CLOCK_T::time_point Stroika::Foundation::Time::clock_cast(std::chrono::time_point<_Clock,_Duration>)': could not deduce template argument for 'std::chrono::time_point<_Clock,_Duration>' from 'Stroika::Foundation::Traversal::Range<Stroika::Foundation::Time::TimePointSeconds,Stroika::Foundation::Traversal::RangeTraits::Default<Stroika::Foundation::Time::TimePointSeconds>>'
 */
#ifndef qCompilerAndStdLib_template_template_auto_deduced_Buggy
#if defined(_MSC_VER)
// still broken in _MSC_VER_2k22_17Pt9_
// still broken in _MSC_VER_2k22_17Pt10_
// still broken in _MSC_VER_2k22_17Pt11_
// still broken in _MSC_VER_2k22_17Pt12_
// still broken in _MSC_VER_2k22_17Pt13_
// still broken in _MSC_VER_2k22_17Pt14_
// still broken in _MSC_VER_v145_1951_
// still broken in _MSC_VER_v145_1952_
#define qCompilerAndStdLib_template_template_auto_deduced_Buggy CompilerAndStdLib_AssumeBuggyIfNewerCheck_ (_MSC_VER <= _MSC_VER_v145_1952_)
#else
#define qCompilerAndStdLib_template_template_auto_deduced_Buggy 0
#endif

#endif

/*
 * qCompilerAndStdLib_typeid_makes_dependent_Buggy: a member template of a non-dependent object - Lookup_ (typeid (T)), a
 * TypeMappingDetails whatever T is (a typeid expression is never type-dependent) - called without the template keyword,
 * which it does not need, warns, as if the object's type depended on T
 *
C:\Sandbox\Stroika\DevRoot\Library\Sources\Stroika\Foundation\DataExchange\ObjectVariantMapper.inl(309): warning C4864: expected 'template' keyword before dependent template name
 */
#ifndef qCompilerAndStdLib_typeid_makes_dependent_Buggy
#if defined(_MSC_VER)
// first seen broken in _MSC_VER_v145_1952_ (not in _MSC_VER_2k22_17Pt14_ or _MSC_VER_v145_1951_)
#define qCompilerAndStdLib_typeid_makes_dependent_Buggy                                                                                    \
    (_MSC_VER_v145_1952_ <= _MSC_VER and CompilerAndStdLib_AssumeBuggyIfNewerCheck_ (_MSC_VER <= _MSC_VER_v145_1952_))
#else
#define qCompilerAndStdLib_typeid_makes_dependent_Buggy 0
#endif
#endif

/*
 * qCompilerAndStdLib_constexpr_local_in_lambda_in_generic_lambda_Buggy: a lambda inside a generic lambda, both capturing by
 * reference ([&]), that uses a constexpr local of the function around them - whose value needs no capture - fails to compile,
 * or crashes the compiler (an internal compiler error). A static constexpr local is fine.
 *
C:\Sandbox\Stroika\DevRoot\Tests\34\Test.cpp(1796): error C3493: 'kValid_' cannot be implicitly captured because no default capture mode has been specified
 */
#ifndef qCompilerAndStdLib_constexpr_local_in_lambda_in_generic_lambda_Buggy
#if defined(_MSC_VER)
// first seen broken in _MSC_VER_v145_1952_ (not in _MSC_VER_2k22_17Pt14_ or _MSC_VER_v145_1951_)
#define qCompilerAndStdLib_constexpr_local_in_lambda_in_generic_lambda_Buggy                                                               \
    (_MSC_VER_v145_1952_ <= _MSC_VER and CompilerAndStdLib_AssumeBuggyIfNewerCheck_ (_MSC_VER <= _MSC_VER_v145_1952_))
#else
#define qCompilerAndStdLib_constexpr_local_in_lambda_in_generic_lambda_Buggy 0
#endif
#endif

/*
 * qCompilerAndStdLib_variant_bool_takes_lambda_Buggy: a variant with a bool alternative and a function one - variant<bool,
 * function<...>> - cannot take a lambda that captures nothing: assigning one, or constructing from one, is ambiguous. Its
 * function pointer converts to bool, and the compiler only warns of that narrowing (C4838, C4305) where C++20 makes it an
 * error (P1957), so variant's converting constructor (P0608) keeps bool as a candidate. Every other compiler takes the lambda
 * as the function.
 *
C:\Sandbox\claude\Stroika-dbgsrc-wt\Tests\45\Test.cpp(765): error C2679: binary '=': no operator found which takes a right-hand operand of type '`anonymous-namespace'::Foundation_IO_Network_Transfer_CheckServerCertificateFunction__Test::TestBody::<lambda_1>' (or there is no acceptable conversion)
 */
#ifndef qCompilerAndStdLib_variant_bool_takes_lambda_Buggy
#if defined(_MSC_VER)
// verified broken in _MSC_VER_2k22_17Pt14_
// verified broken in _MSC_VER_v145_1952_
#define qCompilerAndStdLib_variant_bool_takes_lambda_Buggy CompilerAndStdLib_AssumeBuggyIfNewerCheck_ (_MSC_VER <= _MSC_VER_v145_1952_)
#else
#define qCompilerAndStdLib_variant_bool_takes_lambda_Buggy 0
#endif
#endif

/*
 * qCompilerAndStdLib_death_test_in_discarded_if_constexpr_Buggy: a googletest death test (EXPECT_DEATH_IF_SUPPORTED) in the
 * discarded branch of an if constexpr, in an ordinary function, fails to compile: the label its macro jumps to, in that same
 * branch, is not found. In the branch taken it compiles, as it does under a plain if.
 *
C:\Sandbox\Stroika\DevRoot\Tests\48\Test.cpp(735): error C2094: use of undefined label 'gtest_label_741'
 */
#ifndef qCompilerAndStdLib_death_test_in_discarded_if_constexpr_Buggy
#if defined(_MSC_VER)
// verified broken in _MSC_VER_2k22_17Pt14_
// verified broken in _MSC_VER_v145_1952_
#define qCompilerAndStdLib_death_test_in_discarded_if_constexpr_Buggy                                                                      \
    CompilerAndStdLib_AssumeBuggyIfNewerCheck_ (_MSC_VER <= _MSC_VER_v145_1952_)
#else
#define qCompilerAndStdLib_death_test_in_discarded_if_constexpr_Buggy 0
#endif
#endif

/*
 * qCompilerAndStdLib_CTAD_without_initializer_in_lambda_Buggy: inside a lambda, two variables whose class template arguments
 * are deduced and that have no initializer - StringBuilder a; StringBuilder b; - fail to compile in a function that also
 * deduces a class template's arguments from an initializer (scoped_lock l{m};): the compiler takes all three for one
 * declarator-list, which must deduce one type. One such variable compiles, as do StringBuilder<> a; and StringBuilder a{};.
 *
C:\stroika\Library\Sources\Stroika\Foundation\Database\Document\SQLite.cpp(755): error C3538: in a declarator-list 'Stroika::Foundation::Characters::StringBuilder' must always deduce to the same type
 */
#ifndef qCompilerAndStdLib_CTAD_without_initializer_in_lambda_Buggy
#if defined(_MSC_VER)
// verified broken in _MSC_VER_2k22_17Pt14_
// verified broken in _MSC_VER_v145_1952_
#define qCompilerAndStdLib_CTAD_without_initializer_in_lambda_Buggy                                                                        \
    CompilerAndStdLib_AssumeBuggyIfNewerCheck_ (_MSC_VER <= _MSC_VER_v145_1952_)
#else
#define qCompilerAndStdLib_CTAD_without_initializer_in_lambda_Buggy 0
#endif
#endif

/*
 * qCompilerAndStdLib_stacktrace_ends_with_empty_entry_Buggy: std::stacktrace::current () ends with one entry past the
 * outermost frame (_start) - an empty stacktrace_entry (operator bool false; native_handle () 0xffffffffffffffff, where the
 * unwinder stopped) - which nothing can describe: Debug::BackTrace printed it as a bare ";"
 *
/home/lewis/Sandbox/Stroika-Build-Dir-Ubuntu2604_x86_64/Tests/37/Test.cpp:567: Failure
Value of: l.Matches ("\\s*([0-9]+# *)?;"_RegEx)
  Actual: true
 */
#ifndef qCompilerAndStdLib_stacktrace_ends_with_empty_entry_Buggy
#if defined(_GLIBCXX_RELEASE)
// verified broken in libstdc++ 13, 14 and 15 (with g++, and clang++ using it); fixed in libstdc++ 16
#define qCompilerAndStdLib_stacktrace_ends_with_empty_entry_Buggy (_GLIBCXX_RELEASE <= 15)
#else
#define qCompilerAndStdLib_stacktrace_ends_with_empty_entry_Buggy 0
#endif
#endif

/*
ng Stroika Library {clang++-18-debug-libc++}:
   Building Stroika Foundation Objs {clang++-18-debug-libc++}:
      Compiling Library/Sources/Stroika/Foundation/Characters/CodeCvt.cpp ... 
In file included from CodeCvt.cpp:11:
In file included from ./CodeCvt.h:469:
./CodeCvt.inl:69:15: error: type constraint differs in template redeclaration
   69 |     template <IUNICODECanAlwaysConvertTo SERIALIZED_CHAR_T>
      |               ^

         Compiling Library/Sources/Stroika/Foundation/Cryptography/Digest/Algorithm/MD5.cpp ... 
PLEASE submit a bug report to https://github.com/llvm/llvm-project/issues/ and include the crash backtrace, preprocessed source, and associated run script.
Stack dump:
0.  Program arguments: clang++-15 --std=c++2b -I/__w/Stroika/Stroika/Builds/Debug/ThirdPartyComponents/include/ -I/__w/Stroika/Stroika/Library/Sources/ -I/__w/Stroika/Stroika/IntermediateFiles/Debug/ -Wall -Wno-switch -Wno-sign-compare -Wno-unused-function -Wno-unused-local-typedef -Wno-future-compat -Wno-unqualified-std-cast-call -fvisibility=hidden -g -D_GLIBCXX_DEBUG -DqDebug=1 -DqStroika_HasComponent_libcurl=1 -DqStroika_HasComponent_OpenSSL=1 -DqStroika_HasComponent_WinHTTP=0 -DqStroika_HasComponent_xerces=1 -DqStroika_HasComponent_zlib=1 -DqStroika_HasComponent_sqlite=1 -DqStroika_HasComponent_LZMA=1 -DqStroika_HasComponent_boost=1 -DqTraceToFile=1 -DqDefaultTracingOn=1 -fsanitize=address,undefined -stdlib=libc++ -c CodeCvt.cpp -o /__w/Stroika/Stroika/IntermediateFiles/Debug/Library/Foundation/Characters/CodeCvt.o
1.  ./CodeCvt.inl:400:29: at annotation token
2.  ./CodeCvt.inl:19:1: parsing namespace 'Stroika'
 #0 0x00007fd3fd34d3b1 llvm::sys::PrintStackTrace(llvm::raw_ostream&, int) (/usr/lib/llvm-15/bin/../lib/libLLVM-15.so.1+0xf043b1)
 #1 0x00007fd3fd34b0fe llvm::sys::RunSignalHandlers() (/usr/lib/llvm-15/bin/../lib/libLLVM-15.so.1+0xf020fe)
 #2 0x00007fd3fd34c771 llvm::sys::CleanupOnSignal(unsigned long) (/usr/lib/llvm-15/bin/../lib/libLLVM-15.so.1+0xf03771)
 #3 0x00007fd3fd27067f (/usr/lib/llvm-15/bin/../lib/libLLVM-15.so.1+0xe2767f)
 #4 0x00007fd3fbf26520 (/lib/x86_64-linux-gnu/libc.so.6+0x42520)
 #5 0x00007fd4041dbbe4 (/usr/lib/llvm-15/bin/../lib/libclang-cpp.so.15+0xda0be4)
 #6 0x00007fd4041b4a56 (/usr/lib/llvm-15/bin/../lib/libclang-cpp.so.15+0xd79a56)
 #7 0x00007fd4041b09f4 (/usr/lib/llvm-15/bin/../lib/libclang-cpp.so.15+0xd759f4)
 #8 0x00007fd4041b06f1 clang::Expr::EvaluateAsConstantExpr(clang::Expr::EvalResult&, clang::ASTContext const&, clang::Expr::ConstantExprKind) const (/usr/lib/llvm-15/bin/../lib/libclang-cpp.so.15+0xd756f1)
 #9 0x00007fd40472c5dc (/usr/lib/llvm-15/bin/../lib/libclang-cpp.so.15+0x12f15dc)
#10 0x00007fd40472c082 clang::Sema::CheckConstraintSatisfaction(clang::NamedDecl const*, llvm::ArrayRef<clang::Expr const*>, llvm::ArrayRef<clang::TemplateArgument>, clang::SourceRange, clang::ConstraintSatisfaction&) (/usr/lib/llvm-15/bin/../lib/libclang-cpp.so.15+0x12f1082)
*/

#ifndef qCompilerAndStdLib_template_second_concept_Buggy

#if defined(__clang__) && !defined(__APPLE__)
// verified still broken in clang++-15
// appears fixed in clang++16
// appears broken in clang++-18
// appears broken in clang++-19
// appears broken in clang++-20
#define qCompilerAndStdLib_template_second_concept_Buggy                                                                                   \
    CompilerAndStdLib_AssumeBuggyIfNewerCheck_ ((__clang_major__ <= 15) or (__clang_major__ == 18) or (__clang_major__ == 19) or (__clang_major__ == 20))
#elif defined(__clang__) && defined(__APPLE__)
// appears broken in clang++-17 crapple
#define qCompilerAndStdLib_template_second_concept_Buggy CompilerAndStdLib_AssumeBuggyIfNewerCheck_ ((__clang_major__ == 17))
#else
#define qCompilerAndStdLib_template_second_concept_Buggy 0
#endif

#endif

/*
 *
 * 
FAILED: RegressionTestFailure; replaced == L"abcdef";;Test.cpp: 753
   []  (1  seconds)  [02]  Foundation::Characters::Strings  (../Builds/clang++-11-debug-libc++/Tests/Test02)


@CONFIGVAR:     qCompilerAndStdLib_regexp_Compile_bracket_set_Star_Buggy

    String  replaced        =   stringWithCRLFs.ReplaceAll (RegularExpression (L"[\r\n]*", RegularExpression::eECMAScript), L"");
    infinite loops in RegTest #2 - HANG - Test17_RegExp_Search_

    ### REVIEW - COULD BE BUG IN MY CODE - BUT WORKS OK WITH gnu libstdc++ and msft C++ lib, and just fails with clang's libc++
*/
#ifndef qCompilerAndStdLib_regexp_Compile_bracket_set_Star_Buggy

#if defined(_LIBCPP_VERSION)
// Broken in _LIBCPP_VERSION  15007
// Broken in _LIBCPP_VERSION  160000
// Broken broken in 170002
// 180100 also seems broken with clang++-15 on ununtu 24.04
#if defined(__APPLE__)
#define qCompilerAndStdLib_regexp_Compile_bracket_set_Star_Buggy (CompilerAndStdLib_AssumeBuggyIfNewerCheck_ (_LIBCPP_VERSION < 190000))
#else
#define qCompilerAndStdLib_regexp_Compile_bracket_set_Star_Buggy (CompilerAndStdLib_AssumeBuggyIfNewerCheck_ (_LIBCPP_VERSION < 190000))
#endif
#else
#define qCompilerAndStdLib_regexp_Compile_bracket_set_Star_Buggy 0
#endif

#endif

/**
 // _mkgmtime64 not portable, but seems to be defined everywhere I've tried - add a qSupported if/when needed
 https://msdn.microsoft.com/en-us/library/2093ets1.aspx
 */
#if !defined(qCompilerAndStdLib_Supported_mkgmtime64)
#if defined(_MSC_VER)
#define qCompilerAndStdLib_Supported_mkgmtime64 1
#else
#define qCompilerAndStdLib_Supported_mkgmtime64 0
#endif
#endif

/**
 *  qCompilerAndStdLib_Supports_errno_t controls whether or not the compiler provides an implementation
 *  of errno_t (gcc for example just assumes its int).
 *
 *  NB: POSIX and C99 just say to assume its an int and doesn't define errno_t.
 */
#if !defined(qCompilerAndStdLib_Supports_errno_t)
#if defined(__clang__)
#define qCompilerAndStdLib_Supports_errno_t 0
#elif defined(__GNUC__)
#define qCompilerAndStdLib_Supports_errno_t 0
#elif defined(_MSC_VER)
#define qCompilerAndStdLib_Supports_errno_t 1
#else
#define qCompilerAndStdLib_Supports_errno_t 1
#endif
#endif

/**
*  The traces below are MSVC's: VS2022 17.0 to 17.4, fixed in 17.5 - older than Stroika supports, so no longer defined
*  for it. GCC 11's address sanitizer is broken here too.
* 
* OR sometimes with VS2k22 17.4, when running from command line, just appears to hang from command line 
*  (but see crash in debugger)
* 
* 


// ASAN crash on windows, with openssl maybe just with default provider


    ntdll.dll!00007ffa024a6cde()    Unknown
    ntdll.dll!00007ffa0246dc84()    Unknown
    ntdll.dll!00007ffa0241b5f1()    Unknown
    KernelBase.dll!00007ff9ffabcd2b()   Unknown
>   legacy.dll!_CrtIsValidHeapPointer(const void * block) Line 1407 C++
    legacy.dll!free_dbg_nolock(void * const block, const int block_use) Line 904    C++
    legacy.dll!_free_dbg(void * block, int block_use) Line 1030 C++
    legacy.dll!_freea_crt(void * memory) Line 317   C++
    legacy.dll!__crt_scoped_stack_ptr<wchar_t>::~__crt_scoped_stack_ptr<wchar_t>() Line 457 C++
    legacy.dll!__acrt_GetStringTypeA(__crt_locale_pointers * locale, unsigned long info_type, const char * string, int string_size_in_bytes, unsigned short * char_type, int code_page, int error) Line 99  C++
    legacy.dll!setSBUpLow(__crt_multibyte_data * ptmbci) Line 633   C++
    legacy.dll!_setmbcp_nolock(int codepage, __crt_multibyte_data * ptmbci) Line 838    C++
    legacy.dll!setmbcp_internal(const int requested_codepage, const bool is_for_crt_initialization, __acrt_ptd * const ptd, __crt_multibyte_data * * const current_multibyte_data) Line 424 C++
    legacy.dll!__acrt_initialize_multibyte() Line 920   C++
    legacy.dll!__acrt_execute_initializers(const __acrt_initializer * first, const __acrt_initializer * last) Line 25   C++
    legacy.dll!__acrt_initialize() Line 291 C++
    [External Code] 
    Test31.exe!win32_load(dso_st * dso) Line 106    C
    Test31.exe!DSO_load(dso_st * dso, const char * filename, dso_meth_st * meth, int flags) Line 151    C
    Test31.exe!provider_init(ossl_provider_st * prov) Line 887  C
    Test31.exe!provider_activate(ossl_provider_st * prov, int lock, int upcalls) Line 1103  C
    Test31.exe!ossl_provider_activate(ossl_provider_st * prov, int upcalls, int aschild) Line 1178  C
    Test31.exe!OSSL_PROVIDER_try_load(ossl_lib_ctx_st * libctx, const char * name, int retain_fallbacks) Line 31    C
    Test31.exe!OSSL_PROVIDER_load(ossl_lib_ctx_st * libctx, const char * name) Line 56  C
    Test31.exe!Stroika::Foundation::Cryptography::OpenSSL::LibraryContext::LoadProvider(const Stroika::Foundation::Characters::String & providerName) Line 228  C++
    Test31.exe!Stroika::Foundation::Cryptography::OpenSSL::LibraryContext::TemporarilyAddProvider::TemporarilyAddProvider(Stroika::Foundation::Cryptography::OpenSSL::LibraryContext * context, const Stroika::Foundation::Characters::String & providerName) Line 26   C++
    [External Code] 
    Test31.exe!`anonymous namespace'::AllSSLEncrytionRoundtrip::DoRegressionTests_() Line 550   C++


OR
=================================================================
==32172==ERROR: AddressSanitizer: access-violation on unknown address 0x7ffc091e2a54 (pc 0x7ffc091e2a54 bp 0x000000000003 sp 0x009d070ff6b8 T0)
    #0 0x7ffc091e2a53  (<unknown module>)
    #1 0x7ffd22e34acb in RtlProcessFlsData+0xfb (C:\WINDOWS\SYSTEM32\ntdll.dll+0x180054acb)
    #2 0x7ffd22e34781 in LdrShutdownProcess+0x101 (C:\WINDOWS\SYSTEM32\ntdll.dll+0x180054781)
    #3 0x7ffd22e3465c in RtlExitUserProcess+0xac (C:\WINDOWS\SYSTEM32\ntdll.dll+0x18005465c)
    #4 0x7ffd224ac66a in ExitProcess+0xa (C:\WINDOWS\System32\KERNEL32.DLL+0x18001c66a)
    #5 0x7ff67d0a1e79 in exit_or_terminate_process minkernel\crts\ucrt\src\appcrt\startup\exit.cpp:143
    #6 0x7ff67d0a1e35 in common_exit minkernel\crts\ucrt\src\appcrt\startup\exit.cpp:280
    #7 0x7ff67d0a2185 in exit minkernel\crts\ucrt\src\appcrt\startup\exit.cpp:293
    #8 0x7ff67cd8cc36 in __scrt_common_main_seh D:\a\_work\1\s\src\vctools\crt\vcstartup\src\startup\exe_common.inl:295
    #9 0x7ff67cd8cadd in __scrt_common_main D:\a\_work\1\s\src\vctools\crt\vcstartup\src\startup\exe_common.inl:330
    #10 0x7ff67cd8cd3d in mainCRTStartup D:\a\_work\1\s\src\vctools\crt\vcstartup\src\startup\exe_main.cpp:16
    #11 0x7ffd224a54df in BaseThreadInitThunk+0xf (C:\WINDOWS\System32\KERNEL32.DLL+0x1800154df)
    #12 0x7ffd22de485a in RtlUserThreadStart+0x2a (C:\WINDOWS\SYSTEM32\ntdll.dll+0x18000485a)

AddressSanitizer can not provide additional info.
SUMMARY: AddressSanitizer: access-violation (<unknown module>)
==32172==ABORTING

*/
#ifndef qCompilerAndStdLib_Sanitizer_ASAN_With_OpenSSL3_LoadLegacyProvider_Buggy

#if defined(qCompiler_Sanitizer_ASAN_With_OpenSSL3_LoadLegacyProvider_Buggy)
#define qCompilerAndStdLib_Sanitizer_ASAN_With_OpenSSL3_LoadLegacyProvider_Buggy                                                           \
    qCompiler_Sanitizer_ASAN_With_OpenSSL3_LoadLegacyProvider_Buggy
#elif defined(__GNUC__) && !defined(__clang__)
// VERIFIED BROKEN IN GCC 11
// appears fixed in GCC 12
#define qCompilerAndStdLib_Sanitizer_ASAN_With_OpenSSL3_LoadLegacyProvider_Buggy CompilerAndStdLib_AssumeBuggyIfNewerCheck_ (__GNUC__ <= 11)
#else
#define qCompilerAndStdLib_Sanitizer_ASAN_With_OpenSSL3_LoadLegacyProvider_Buggy 0
#endif

#endif
// DEPRECATED NAME - since 3.0d25 (to be removed in v3.0a1)
#ifndef qCompiler_Sanitizer_ASAN_With_OpenSSL3_LoadLegacyProvider_Buggy
#define qCompiler_Sanitizer_ASAN_With_OpenSSL3_LoadLegacyProvider_Buggy                                                                    \
    qCompilerAndStdLib_Sanitizer_ASAN_With_OpenSSL3_LoadLegacyProvider_Buggy
#endif

/*
 *  NOT a bug - locale data, which each platform chooses: macOS's en_US locale formats time 24-hour, with no AM/PM - %X as
 *  "00:01:41", %c as "Sun Apr  5 00:01:41 1903" (glibc's: "12:01:41 AM", "Sun 05 Apr 1903 12:01:41 AM"). The Time test expects each
 *  platform's own. Gated on the platform, whose locale files these are, not on its compiler.
 */
#ifndef qCompilerAndStdLib_locale_en_US_time_24_hour
#if defined(__APPLE__)
#define qCompilerAndStdLib_locale_en_US_time_24_hour 1
#else
#define qCompilerAndStdLib_locale_en_US_time_24_hour 0
#endif
#endif
// DEPRECATED NAME - since 3.0d26 (to be removed in v3.0a1)
#ifndef qCompilerAndStdLib_locale_pctX_print_time_Buggy
#define qCompilerAndStdLib_locale_pctX_print_time_Buggy qCompilerAndStdLib_locale_en_US_time_24_hour
#endif

/*
 *  DateTime::Format (const locale& l, const String& formatPattern) const
 *     const time_put<wchar_t>& tmput = use_facet<time_put<wchar_t>> (l);
 *     tmput.put (oss, oss, ' ', &when, formatPattern.c_str (), formatPattern.c_str () + formatPattern.length ());
 *  with formatPattern = "%c" - produces a numeric format date with C locale, compared to UNIX which produces 
 *  %a %b %e %T %Y - as is suggested by code docs and https://en.cppreference.com/w/cpp/locale/time_put/put (example - not clear cuz not for all locales)
   ...
   [49] Foundation::Time - ../Builds/Debug/Tests/Test49.exe --gtest_brief
         C:\Sandbox\Stroika\DevRoot\Tests\49\Test.cpp(564): error: Expected equality of these values:           tmp             Which is: 4/5/1903 12:01:41 AM           "Sun 05 Apr 1903 12:01:41 AM"             Which is: 0,000,7FF,660,83C,CE0                  C:\Sandbox\Stroika\DevRoot\Tests\49\Test.cpp(580): error: Expected equality of these values:           tmp             Which is: 04/06/03 00:01:41           "Mon Apr  6 00:01:41 1903"             Which is: 00007FF66083CEA0                  [  FAILED  ] Foundation_Time.TestDateTime_ (750 ms)         C:\Sandbox\Stroika\DevRoot\Tests\49\Test.cpp(783): error: Expected equality of these values:           d.Format (DateTime::eCurrentLocale_WithZerosStripped)             Which is: 12/28/24 19:08:34           "Sat Dec 28 19:08:34 2024"             Which is: 00007FF660843140                  C:\Sandbox\Stroika\DevRoot\Tests\49\Test.cpp(788): error: Expected equality of these values:           d.Format (DateTime::eCurrentLocale_WithZerosStripped)             Which is: 12/8/24 19:08:34           "Sun Dec 8 19:08:34 2024"             Which is: 00007FF660843360                  C:\Sandbox\Stroika\DevRoot\Tests\49\Test.cpp(792): error: Expected equality of these values:           d.Format (locale{}).NormalizeSpace ()             Which is: 01/04/17 03:03:00           "Wed Jan 4 03:03:00 2017"             Which is: 00007FF6608434A0                  C:\Sandbox\Stroika\DevRoot\Tests\49\Test.cpp(794): error: Expected equality of these values:           d.Format (DateTime::eCurrentLocale_WithZerosStripped)             Which is: 1/4/17 3:03:00           "Wed Jan 4 3:03 2017"
 Which is: 00007FF6608438C0                  [  FAILED  ] Foundation_Time.DateTime_eCurrentLocale_WithZerosStripped (22 ms)  

  C:\Sandbox\Stroika\DevRoot\Tests\50\Test.cpp(211): error: Expected equality of these values:           resultTM.tm_mday             Which is: 3           kTargetTM_MDY_.tm_mday             Which is: 7                  C:\Sandbox\Stroika\DevRoot\Tests\50\Test.cpp(212): error: Expected equality of these values:           resultTM.tm_mon             Which is: 6           kTargetTM_MDY_.tm_mon             Which is: 2                  [  FAILED  ] Foundation_Time.AssumptionsAboutUnderlyingTimeLocaleLibrary_ 


 */
#ifndef qCompilerAndStdLib_locale_pctC_returns_numbers_not_alphanames_Buggy

#if defined(_MSC_VER)
// verified broken in _MSC_VER_2k22_17Pt9_
// verified broken in _MSC_VER_2k22_17Pt10_
// verified broken in _MSC_VER_2k22_17Pt11_
// verified broken in _MSC_VER_2k22_17Pt12_
// verified broken in _MSC_VER_2k22_17Pt13_
// verified broken in _MSC_VER_2k22_17Pt14_
// verified broken in _MSC_VER_v145_1951_
// verified broken in _MSC_VER_v145_1952_
#define qCompilerAndStdLib_locale_pctC_returns_numbers_not_alphanames_Buggy                                                                \
    CompilerAndStdLib_AssumeBuggyIfNewerCheck_ (_MSC_VER <= _MSC_VER_v145_1952_)
#else
#define qCompilerAndStdLib_locale_pctC_returns_numbers_not_alphanames_Buggy 0
#endif

#endif

/*
* FAILED: RegressionTestFailure; resultTM.tm_mday == kTargetTM_MDY_.tm_mday;;C:\Sandbox\Stroika\DevRoot\Tests\50\Test.cpp: 213
* 
 *  In DateTime DateTime::Parse (const String& rep, const locale& l, const String& formatPattern)
 *
 *   (void)tmget.get (itbegin, itend, iss, errState, &when, formatPattern.c_str (), formatPattern.c_str () + formatPattern.length ());
 *
 *#if qCompilerAndStdLib_locale_time_get_loses_part_of_date_Buggy
 *    if (formatPattern == "%x %X") {
 *        if ((errState & ios::badbit) or (errState & ios::failbit)) {
 *            Execution::Throw (Date::FormatException::kThe);
 *        }
 *        wistringstream               iss2 (rep.As<wstring> ());
 *        istreambuf_iterator<wchar_t> itbegin2 (iss2);
 *        istreambuf_iterator<wchar_t> itend2;
 *        errState = ios::goodbit;
 *        tmget.get_date (itbegin2, itend2, iss, errState, &when);
 *    }
 *#endif
 * 
 *  Upon more careful analysis - 2021-03-07 - the bug appears to be that the tmget HAS THE CORRECT mdy dateorder, but in parsing
 *  it appears to IGNORE this and prase DMY
 * 
 * 
 *      REPORTED TO MICROSOFT:
 *              https://rextester.com/IOLX73233
 *              2021-03-07
 * 
 * 
 *  BUG WAS CALLED qCompilerAndStdLib_locale_time_get_loses_part_of_date_Buggy until 2021-03-10, then renamed to be clearer
 * 
 *  NOTE - though not directly related to this bug, this is AGGRAVATED and of extra importance because of
 *          StdCPctxTraits::kLocaleClassic_Write4DigitYear being false
 * 
 * 
         C:\Sandbox\Stroika\DevRoot\Tests\50\Test.cpp(211): error: Expected equality of these values:           resultTM.tm_mday             Which is: 3           kTargetTM_MDY_.tm_mday             Which is: 7                  C:\Sandbox\Stroika\DevRoot\Tests\49\Test.cpp(212): error: Expected equality of these values:           resultTM.tm_mon             Which is: 6           kTargetTM_MDY_.tm_mon
  Which is: 2                  [  FAILED  ] Foundation_Time.AssumptionsAboutUnderlyingTimeLocaleLibrary_ (35 ms)         C:\Sandbox\Stroika\DevRoot\Tests\49\Test.cpp(564): error: Expected equality of these values:           tmp             Which is: 4/5/1903 12:01:41 AM           "Sun 05 Apr 1903 12:01:41 AM"             Which is: 0,000,7FF,75D,67B,D40                  C:\Sandbox\Stroika\DevRoot\Tests\49\Test.cpp(580): error: Expected equality of these values:           tmp             Which is: 04/06/03 00:01:41           "Mon Apr  6 00:01:41 1903"             Which is: 00007FF75D67BF00                  C:\San

  C:\Sandbox\Stroika\DevRoot\Tests\50\Test.cpp(211): error: Expected equality of these values:
  resultTM.tm_mday
    Which is: 3
  kTargetTM_MDY_.tm_mday
    Which is: 7

 */
#ifndef qCompilerAndStdLib_locale_time_get_reverses_month_day_with_2digit_year_Buggy

#if defined(_MSC_VER)
// verified still broken in _MSC_VER_2k22_17Pt9_
// verified still broken in _MSC_VER_2k22_17Pt10_
// verified still broken in _MSC_VER_2k22_17Pt11_
// verified still broken in _MSC_VER_2k22_17Pt12_
// verified still broken in _MSC_VER_2k22_17Pt13_
// verified still broken in _MSC_VER_2k22_17Pt14_
// appears fixed in _MSC_VER_v145_1951_
// appears fixed in _MSC_VER_v145_1952_
#define qCompilerAndStdLib_locale_time_get_reverses_month_day_with_2digit_year_Buggy                                                       \
    CompilerAndStdLib_AssumeBuggyIfNewerCheck_ (_MSC_VER <= _MSC_VER_2k22_17Pt14_)
#else
#define qCompilerAndStdLib_locale_time_get_reverses_month_day_with_2digit_year_Buggy 0
#endif

#endif

/**
 *  NOT a bug: [[no_unique_address]] permits overlap, it does not require it.
 *
 *  It is 1 on MSVC, which accepts [[no_unique_address]] but ignores it, to keep its ABI, and offers [[msvc::no_unique_address]]
 *  instead (as of MSVC 19.52). Stroika_ATTRIBUTE_NO_UNIQUE_ADDRESS (Common/StdCompat.h) uses it to pick the spelling.
 *
 *  Not version-gated (no CompilerAndStdLib_AssumeBuggyIfNewerCheck_): an ABI decision, not expected to change - and
 *  [[msvc::no_unique_address]] stays correct if it does.
 *
 *  What it costs, e.g. - with [[no_unique_address]] alone, this fails on MSVC:
 *                  static_assert (sizeof (SharedByValue<int>) == sizeof (shared_ptr<int>)); // no space overhead for copier (by default)
 */
#ifndef qCompilerAndStdLib_NO_UNIQUE_ADDR_IgnoredAndMustUseMSVCNOUNIQUE

#if defined(_MSC_VER)
#define qCompilerAndStdLib_NO_UNIQUE_ADDR_IgnoredAndMustUseMSVCNOUNIQUE 1
#else
#define qCompilerAndStdLib_NO_UNIQUE_ADDR_IgnoredAndMustUseMSVCNOUNIQUE 0
#endif

#endif
// DEPRECATED NAME - since 3.0d26 (to be removed in v3.0a1)
#ifndef qCompilerAndStdLib_NO_UNIQUE_ADDR_IgnoredAndMustUseMSVCNOUNIQUE_Buggy
#define qCompilerAndStdLib_NO_UNIQUE_ADDR_IgnoredAndMustUseMSVCNOUNIQUE_Buggy                                                              \
    qCompilerAndStdLib_NO_UNIQUE_ADDR_IgnoredAndMustUseMSVCNOUNIQUE
#endif

/**
 *  MSVC's [[msvc::no_unique_address]] lays out some classes wrongly: it places a member on top of other data, so writing one
 *  member silently changes another. Three class shapes are known to trigger it - two in VS2026, one in VS2022 - and one rule
 *  avoids them all: Stroika_ATTRIBUTE_NO_UNIQUE_ADDRESS (Common/StdCompat.h) describes them.
 *
 *  So this define switches nothing off: it marks each member declared in the order that avoids the bug. Where that order differs
 *  from the one the code would otherwise have, both are written, under #if on this define - so once MSVC is fixed, only the
 *  #else remains; where it does not differ, a comment on the member names this define.
 *
 *  Seen as crashes in the container tests (e.g. a Bijection's two comparers, of one type, ahead of its data):
   [12] Foundation::Containers::Bijection - Builds/Debug26-nb/Tests/Test12.exe --gtest_brief
         unknown file: error: SEH exception with code 0xc0000005 thrown in the test body.         Stack trace:                           [  FAILED  ] Foundation_Containers_Bijection.all (30 ms)         [==========] 1 test from 1 test suite ran. (31 ms total)         [  PASSED  ] 0 tests.
 *
 *  and, in a VS2026 x64 Release build, as a SQLite connection's option that changed after the connection was made.
 */
#ifndef qCompilerAndStdLib_NO_UNIQUE_ADDR_REALLYREALLY_Buggy

#if defined(_MSC_VER)
// first noticed broken in _MSC_VER_2k22_17Pt14_
// still broken in _MSC_VER_v145_1951_
// still broken in _MSC_VER_v145_1952_ - in other class shapes than in VS2022 (@see Stroika_ATTRIBUTE_NO_UNIQUE_ADDRESS)
#define qCompilerAndStdLib_NO_UNIQUE_ADDR_REALLYREALLY_Buggy CompilerAndStdLib_AssumeBuggyIfNewerCheck_ (_MSC_VER <= _MSC_VER_v145_1952_)
#else
#define qCompilerAndStdLib_NO_UNIQUE_ADDR_REALLYREALLY_Buggy 0
#endif

#endif

/*
 *
 *      FAILED: REGRESSION TEST DUE TO EXCEPTION: 'Invalid Time Format'
 *      [Failed]  (0  seconds)  [31]  Foundation::DataExchange::ObjectVariantMapper  (../Builds/clang++-7-release-libstdc++/Tests/Test31)
 *      FAILED: REGRESSION TEST DUE TO EXCEPTION: 'Invalid Time Format'
 *      [Failed]  (0  seconds)  [31]  Foundation::DataExchange::ObjectVariantMapper  (../Builds/clang++-7-release-libstdc++/Tests/Test31)
 *
 */
#ifndef qCompilerAndStdLib_locale_get_time_needsStrptime_sometimes_Buggy

#if defined(_GLIBCXX_RELEASE)
// VERIFIED BROKEN IN GCC10.0
// VERIFIED BROKEN IN GCC11
#define qCompilerAndStdLib_locale_get_time_needsStrptime_sometimes_Buggy CompilerAndStdLib_AssumeBuggyIfNewerCheck_ (_GLIBCXX_RELEASE <= 11)
#else
#define qCompilerAndStdLib_locale_get_time_needsStrptime_sometimes_Buggy 0
#endif

#endif

/*
// Must run regtest 2, and see if pass/fail (or look into why not handling these unicode strings)
// FAILED: RegressionTestFailure; not initializedLocale;;C:\Sandbox\Stroika\DevRoot\Tests\02\Test.cpp: 1203
 C:\Sandbox\Stroika\DevRoot\Tests\02\Test.cpp(1389): error: Value of: not initializedLocale           Actual: false         Expected: true                  [  FAILED  ] Foundation_Characters.LocaleUNICODEConversions_ (762 ms)         [==========] 52 tests from 1 test suite ran. (5521 ms total)         [  PASSED  ] 51 tests.
 */
#ifndef qCompilerAndStdLib_locale_utf8_string_convert_Buggy

#if defined(_MSC_VER)
// verified still broken in _MSC_VER_2k22_17Pt9_
// verified still broken in _MSC_VER_2k22_17Pt10_
// verified still broken in _MSC_VER_2k22_17Pt11_
// verified still broken in _MSC_VER_2k22_17Pt12_
// verified still broken in _MSC_VER_2k22_17Pt13_
// verified still broken in _MSC_VER_2k22_17Pt14_
// verified still broken in _MSC_VER_v145_1951_
// verified still broken in _MSC_VER_v145_1952_
#define qCompilerAndStdLib_locale_utf8_string_convert_Buggy CompilerAndStdLib_AssumeBuggyIfNewerCheck_ (_MSC_VER <= _MSC_VER_v145_1952_)
#else
#define qCompilerAndStdLib_locale_utf8_string_convert_Buggy 0
#endif

#endif

/*
 *  libc++'s codecvt<wchar_t, char, mbstate_t>::in reports an invalid byte as partial, not error - its recovery loop stops
 *  just before the invalid byte, and so did not reach the end. In a UTF-8 locale:
 *
 *      in ({'a', '\xFF', 'b'})     returns partial, 1 of 3 bytes consumed       (libstdc++: error)
 *
 *  It never means a character the input ends inside of: that is ok, its first bytes kept in the mbstate_t.
 *  Foundation_Characters.SDKStringFollowsGlobalLocale_: SDK2Wide ({'a', '\xFF', 'b'}, eIgnoreErrors) gave L"a\xFFFD", losing the 'b'.
 */
#ifndef qCompilerAndStdLib_codecvt_in_partial_for_invalid_Buggy

#if defined(_LIBCPP_VERSION)
// broken in 15007 (clang++-15, Ubuntu 22.04), 180100 (Ubuntu 24.04), 220102 (Ubuntu 26.04), 220108 (Ubuntu 26.10)
// broken in Apple's 180100 (XCode 16), 200100 (XCode 26.3)
#define qCompilerAndStdLib_codecvt_in_partial_for_invalid_Buggy CompilerAndStdLib_AssumeBuggyIfNewerCheck_ (_LIBCPP_VERSION <= 220108)
#else
#define qCompilerAndStdLib_codecvt_in_partial_for_invalid_Buggy 0
#endif

#endif

/*
    https://github.com/llvm/llvm-project/issues/62141   ("Class Template Argument Deduction ignores requires clause")

    Given a class template with TWO constructors taking the same argument types but mutually-exclusive
    trailing requires-clauses (constrained on the class template parameter, which does not otherwise appear
    in the constructor's parameter list), clang fails to apply those requires-clauses when checking the
    implicitly-generated deduction guides against each other, and reports the call as ambiguous - even though
    only one of the two guides' constraints is satisfiable once the (possibly DEFAULTED) class template
    argument is known. GCC and MSVC both get this right.

    SQLite.cpp:71:28: error: ambiguous deduction for template arguments of 'Exception'
       71 |                     Throw (Exception{"SQLITE_CONSTRAINT: {}"_f(errMsgDetails)});
          |                            ^
    Exceptions.h:187:9: note: candidate function [with BASE_EXCEPTION = std::exception]
      187 |         Exception (const Characters::String& reasonForError)
          |         ^
    Exceptions.h:189:9: note: candidate function [with BASE_EXCEPTION = std::exception]
      189 |         Exception (const Characters::String& reasonForError)
          |         ^

    Workaround used (@see Execution::Exception<>): add an explicit, non-template deduction guide for the
    plain 'Exception{msg}' call - being a non-template exact match, it wins overload resolution outright
    over the two implicit (constrained, template) guides, without clang ever needing to evaluate their
    (mishandled) constraints.
*/
#ifndef qCompilerAndStdLib_CTADIgnoresConstructorRequiresClause_Buggy

#if defined(__clang__) && defined(__APPLE__)
// broken in apple clang 16 (Xcode 16.4)
// broken in apple clang 17 (Xcode 26.3)
#define qCompilerAndStdLib_CTADIgnoresConstructorRequiresClause_Buggy CompilerAndStdLib_AssumeBuggyIfNewerCheck_ ((__clang_major__ <= 17))
#elif defined(__clang__) && !defined(__APPLE__)
// website says broken in clang 17 - recheck later versions when I run builds
// FAILS on clang++-18
// FAILS on clang++-19
// Appears fixed in clang++-20
#define qCompilerAndStdLib_CTADIgnoresConstructorRequiresClause_Buggy CompilerAndStdLib_AssumeBuggyIfNewerCheck_ ((__clang_major__ <= 19))
#else
#define qCompilerAndStdLib_CTADIgnoresConstructorRequiresClause_Buggy 0
#endif

#endif

/*
@CONFIGVAR:     qCompilerAndStdLib_Support__PRETTY_FUNCTION__
@DESCRIPTION:   <p>FOR ASSERT</p>
*/
#ifndef qCompilerAndStdLib_Support__PRETTY_FUNCTION__

#if defined(__clang__) || defined(__GNUC__)
#define qCompilerAndStdLib_Support__PRETTY_FUNCTION__ 1
#else
#define qCompilerAndStdLib_Support__PRETTY_FUNCTION__ 0
#endif

#endif

/*
@CONFIGVAR:     qCompilerAndStdLib_Support__func__
@DESCRIPTION:   <p>FOR ASSERT</p>
*/
#ifndef qCompilerAndStdLib_Support__func__

#if defined(__clang__) || defined(__GNUC__)
#define qCompilerAndStdLib_Support__func__ 1
#else
#define qCompilerAndStdLib_Support__func__ 0
#endif

#endif

/*
@CONFIGVAR:     qCompilerAndStdLib_Support__FUNCTION__
@DESCRIPTION:   <p>FOR ASSERT</p>
*/
#ifndef qCompilerAndStdLib_Support__FUNCTION__

#if defined(_MSC_VER)
#define qCompilerAndStdLib_Support__FUNCTION__ 1
#else
#define qCompilerAndStdLib_Support__FUNCTION__ 0
#endif

#endif

/*
@CONFIGVAR:     qStroika_Foundation_Common_SilenceCompilerWarnings
 *
 *  &note   I looked into doing a simple set of macros to hide the
 *          #if qStroika_Foundation_Common_SilenceCompilerWarnings && __MSVCVER \n#pragma stuff, but VC11 didn't like having
 *          the pragmas that disable warnings inside of a macro - so that won't work (I think by definition
 *          of how the C++ spec is written, that should have worked - macros should work as if separate phase
 *          before compiler ahnd then these are compiler pragmas). But if it doesn't work, cannot use it ;-)
 *          -- LGP 2012-11-14
 */
#ifndef qStroika_Foundation_Common_SilenceCompilerWarnings
#if defined(qSilenceAnnoyingCompilerWarnings)
#define qStroika_Foundation_Common_SilenceCompilerWarnings qSilenceAnnoyingCompilerWarnings
#else
#define qStroika_Foundation_Common_SilenceCompilerWarnings 1
#endif
#endif
// DEPRECATED NAME - since 3.0d25 (to be removed in v3.0a1)
#ifndef qSilenceAnnoyingCompilerWarnings
#define qSilenceAnnoyingCompilerWarnings qStroika_Foundation_Common_SilenceCompilerWarnings
#endif

/*
 *******************************************************************
 *******************************************************************
 ****************** REACT TO SOME DEFINES (BWA) ********************
 *******************************************************************
 *******************************************************************
 */

#if qStroika_Foundation_Common_SilenceCompilerWarnings && defined(__GNUC__) && !defined(__clang__)
// Note - I tried tricks with token pasting, but only seems to work if I do all token pasting
// and that fails with 'astyle' which breaks up a-b tokens. Need quotes to work with astyle
// and no way I can find to concatenate strings that works with _Pragma
//  --LGP 2014-01-05
#define DISABLE_COMPILER_GCC_WARNING_START(WARNING_TO_DISABLE) _Pragma ("GCC diagnostic push") _Pragma (WARNING_TO_DISABLE)
#define DISABLE_COMPILER_GCC_WARNING_END(WARNING_TO_DISABLE) _Pragma ("GCC diagnostic pop")
#else
#define DISABLE_COMPILER_GCC_WARNING_START(WARNING_TO_DISABLE)
#define DISABLE_COMPILER_GCC_WARNING_END(WARNING_TO_DISABLE)
#endif

#if qStroika_Foundation_Common_SilenceCompilerWarnings && defined(_MSC_VER)
#define DISABLE_COMPILER_MSC_WARNING_START(WARNING_TO_DISABLE) __pragma (warning (push)) __pragma (warning (disable : WARNING_TO_DISABLE))
#define DISABLE_COMPILER_MSC_WARNING_END(WARNING_TO_DISABLE) __pragma (warning (pop))
#else
#define DISABLE_COMPILER_MSC_WARNING_START(WARNING_TO_DISABLE)
#define DISABLE_COMPILER_MSC_WARNING_END(WARNING_TO_DISABLE)
#endif

#if qStroika_Foundation_Common_SilenceCompilerWarnings && defined(__clang__)
// Note - I tried tricks with token pasting, but only seems to work if I do all token pasting
// and that fails with 'astyle' which breaks up a-b tokens. Need quotes to work with astyle
// and no way I can find to concatenate strings that works with _Pragma
//  --LGP 2014-01-05
#define DISABLE_COMPILER_CLANG_WARNING_START(WARNING_TO_DISABLE) _Pragma ("clang diagnostic push") _Pragma (WARNING_TO_DISABLE)
#define DISABLE_COMPILER_CLANG_WARNING_END(WARNING_TO_DISABLE) _Pragma ("clang diagnostic pop")
#else
#define DISABLE_COMPILER_CLANG_WARNING_START(WARNING_TO_DISABLE)
#define DISABLE_COMPILER_CLANG_WARNING_END(WARNING_TO_DISABLE)
#endif

#if qStroika_Foundation_Common_SilenceCompilerWarnings && defined(_MSC_VER)
// Our pattern of
//      AssertNotReached();
//      return x;
//  generates this warning:
//       warning C4702: unreachable code
// and we do this all over the place. The issue is that the assert if debug is true expands to [[noreturn]]
//  and if debug is false, expands to nothing. So the compiler sees different expectations of whether you ever get the the line
//  return x;
#pragma warning(disable : 4702)
#endif

// doesn't seem any portable way todo this, and not defined in C++ language
// Note - this doesn't appear in http://en.cppreference.com/w/cpp/language/attributes - as of 2016-06-22
#if defined(__clang__) || defined(__GNUC__)
#define dont_inline __attribute__ ((noinline))
#else
#define dont_inline __declspec (noinline)
#endif

/*
 *  _NoOp_ (args...) does nothing: its arguments are never evaluated, and make no code. But they are still compiled, so
 *  they stay correct, and a variable named only there counts as used (no unused-variable warning). That is MSVC's __noop;
 *  elsewhere the arguments are passed to a function named only inside sizeof, which never evaluates its operand.
 *  DbgTrace is a _NoOp_ when tracing is off.
 */
#if !defined(_NoOp_)
#if defined(_MSC_VER)
#define _NoOp_ __noop
#else
namespace Stroika::Foundation::Common::Private_ {
    template <typename... ARGS>
    int NoOp_ (const ARGS&...); // never defined: named only inside sizeof
}
#define _NoOp_(...) static_cast<void> (sizeof (::Stroika::Foundation::Common::Private_::NoOp_ (__VA_ARGS__)))
#endif
#endif

#ifndef _Stroika_Foundation_Common_Private_DO_PRAGMA_
#define _Stroika_Foundation_Common_Private_DO_PRAGMA_(x) _Pragma (#x)
#endif

#if qCompilerAndStdLib_template_ConstraintDiffersInTemplateRedeclaration_Buggy
#define qCompilerAndStdLib_ConstraintDiffersInTemplateRedeclaration_BWA(...) typename
#else
#define qCompilerAndStdLib_ConstraintDiffersInTemplateRedeclaration_BWA(...) __VA_ARGS__
#endif

#if qCompilerAndStdLib_RequiresNotMatchInlineOutOfLineForTemplateClassBeingDefined_Buggy
#define qCompilerAndStdLib_RequiresNotMatchXXXDefined_1_BWA(...) typename
#define qCompilerAndStdLib_RequiresNotMatchXXXDefined_2_BWA(...)
#else
#define qCompilerAndStdLib_RequiresNotMatchXXXDefined_1_BWA(...) __VA_ARGS__
#define qCompilerAndStdLib_RequiresNotMatchXXXDefined_2_BWA(...) __VA_ARGS__
#endif

/*
 *  Wrap this macro around entire declaration, as in:
 *       _DeprecatedFile_ ("DEPRECATED in v2.0a32 - use IO::FileSystem::DirectoryIterator");
 */
#if !defined(_DeprecatedFile_)
#define _DeprecatedFile_(MESSAGE) _Stroika_Foundation_Common_Private_DO_PRAGMA_ (message ("WARNING: Deprecated File: " MESSAGE))
#endif

/*
 * https://en.cppreference.com/w/User:D41D8CD98F/feature_testing_macros
 * https://en.cppreference.com/w/cpp/language/attributes/no_unique_address
 *      *** DEPRECATED IN STROIKA 3.0d1 *** (can directly use attributes since assuming C++20)
 */
#if defined(__has_cpp_attribute)
#if __has_cpp_attribute(no_unique_address)
#define NO_UNIQUE_ADDRESS_ATTR no_unique_address
#else
#define NO_UNIQUE_ADDRESS_ATTR
#endif
#else
#define NO_UNIQUE_ADDRESS_ATTR
#endif

/*
 * https://en.cppreference.com/w/User:D41D8CD98F/feature_testing_macros
 * https://en.cppreference.com/w/cpp/language/attributes/likely
 *      *** DEPRECATED IN STROIKA 3.0d1 *** (can directly use attributes since assuming C++20)
 */
#if defined(__has_cpp_attribute)
#if __has_cpp_attribute(likely)
#define LIKELY_ATTR likely
#else
#define LIKELY_ATTR
#endif
#else
#define LIKELY_ATTR
#endif

/*
 * https://en.cppreference.com/w/User:D41D8CD98F/feature_testing_macros
 * https://en.cppreference.com/w/cpp/language/attributes/likely
 *      *** DEPRECATED IN STROIKA 3.0d1 *** (can directly use attributes since assuming C++20)
 */
#if defined(__has_cpp_attribute)
#if __has_cpp_attribute(unlikely)
#define UNLIKELY_ATTR unlikely
#else
#define UNLIKELY_ATTR
#endif
#else
#define UNLIKELY_ATTR
#endif

/**
 *  \def Stroika_Foundation_Common_STRUCT_PACKED
 *
 *  Make the argument structure packed - with as little empty space between elements as possible. This is not portable,
 *  but generally works.
 *
 *  \par Example Usage
 *      \code
 *          Stroika_Foundation_Common_STRUCT_PACKED (struct ICMPHeader {
 *              byte     type; // ICMP packet type
 *              byte     code; // Type sub code
 *              uint16_t checksum;
 *              uint16_t id;
 *              uint16_t seq;
 *              uint32_t timestamp; // not part of ICMP, but we need it
 *          });
 *      \endcode
 *
 */
#if defined(_MSC_VER)
#define Stroika_Foundation_Common_STRUCT_PACKED(...) __pragma (pack (push, 1)) __VA_ARGS__ __pragma (pack (pop))
#elif defined(__GNUC__) || defined(__clang__)
#define Stroika_Foundation_Common_STRUCT_PACKED(...) __VA_ARGS__ __attribute__ ((__packed__))
#endif

/*
 * DEFINING #define PSTL_USAGE_WARNINGS 0
#define _PSTL_USAGE_WARNINGS 0
*   Doesn't appear to work - not sure why...
*/
#if qCompilerAndStdLib_PSTLWARNINGSPAM_Buggy
#include <bits/c++config.h>
#undef _PSTL_PRAGMA_MESSAGE
#define _PSTL_PRAGMA_MESSAGE(x)
#endif

#endif /*defined(__cplusplus)*/

#endif /*_Stroika_Foundation_Common_Private_CompilerAndStdLib_h_*/
