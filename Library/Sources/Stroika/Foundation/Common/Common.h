/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#ifndef _Stroika_Foundation_Common_Common_h_
#define _Stroika_Foundation_Common_Common_h_ 1

#include <cstddef>
#include <cstdint>

/*
 *  Stroika is a layer over the standard library, written with std's names unqualified - so namespace Stroika, and
 *  Stroika::Foundation and Stroika::Frameworks (Frameworks/StroikaPreComp.h), import std. So does code that imports one
 *  of them: "using namespace Stroika::Foundation;" - the way Stroika's own .cpp files, and most applications, begin -
 *  brings std too, on purpose. No namespace nested deeper imports it (but Common::StdCompat, which is std plus stand-ins).
 *  @see Documentation/Design-Overview.md, "Importing std"
 */
namespace Stroika {
    using namespace std;

    // so byte means std::byte here, even where some header declares a global ::byte too (Windows' <rpcndr.h> does)
    using std::byte;
}
namespace Stroika::Foundation {
    using namespace std;
}

namespace Stroika::Foundation::Common {

    /**
     *  \def nonvirtual
     *      Is for documentation purposes, to make clear a method is intended to be not 'virtual'
     *
     *  \par Example Usage
     *      \code
     *          // Conventional std c++
     *          struct base {
     *              int f1 ();
     *              virtual int f2();
     *          };
     *          struct derived : base { 
     *              // f2 is a virtual override here, but it sure isn't clear from the declaration
     *              int f2 ();
     *          };
     *
     *          // In Stroika, this will always be written as:
     *          struct base {
     *              nonvirtual int f1 ();
     *              virtual int f2();
     *          };
     *          struct derived : base { 
     *              // f2 is a virtual override here, but it sure isn't clear from the declaration
     *              virtual int f2 () override;
     *          };
     *      \endcode
     *
     *  So its always clear at the point of declaration if a function is virtual or not, and if virtual, if its
     *  a new virtual or override. 
     *
     *  \note   This is \em not really enforced by the compiler (the 'conventional std c++ code' produces no diagnostic).
     */
#define nonvirtual

    /**
     * \brief Stroika_ATTRIBUTE_NEVER_DESTROYED marks a static that is made with new and never deleted - on purpose, not a
     *        leak: so it is still there while statics are destroyed, after main returns.
     *
     *  A static is destroyed at exit, in the reverse order of its making - but code can still run after that: another
     *  static's destructor, a trace or log line written at exit. A static that such code may use (a cached String, a compiled
     *  regular expression) is made on the free store and never deleted, so it outlives them all. Leak checkers do not
     *  report it: LeakSanitizer reports only memory nothing points to, valgrind counts it 'still reachable' (no error), and
     *  the static's reference points to it.
     *
     *  Like nonvirtual (above), it documents, and goes where an attribute goes; it expands to nothing, but with g++ or clang
     *  in a build checked for leaks, to [[gnu::used]]: there link-time optimization may drop a static nothing reads, but not
     *  its making, so nothing points to the block and the checker reports it lost (valgrind: g++ 13, Ubuntu 24.04;
     *  LeakSanitizer: g++ 15, Ubuntu 26.04). [[gnu::used]] keeps the static. The builds checked for leaks:
     *      o   a valgrind build (qStroika_FeatureSupported_Valgrind)
     *      o   one with the address sanitizer, whose LeakSanitizer checks at exit - the compile-time test that
     *          Debug::kBuiltWithAddressSanitizer documents
     *      o   one with the leak sanitizer alone: __has_feature (leak_sanitizer), in clang and g++ 14 and later (g++ defines no
     *          macro for it, as of g++ 16)
     *
     *  \par Example Usage
     *      \code
     *         Stroika_ATTRIBUTE_NEVER_DESTROYED static const RegularExpression& kWS_ = *new RegularExpression{"\\s+"sv};
     *      \endcode
     */
#if defined(__GNUC__)
#if (defined(qStroika_FeatureSupported_Valgrind) and qStroika_FeatureSupported_Valgrind) or defined(__SANITIZE_ADDRESS__)
#define Stroika_ATTRIBUTE_NEVER_DESTROYED [[gnu::used]]
#elif defined(__has_feature)
#if __has_feature(address_sanitizer) or __has_feature(leak_sanitizer)
#define Stroika_ATTRIBUTE_NEVER_DESTROYED [[gnu::used]]
#endif
#endif
#endif
#if not defined(Stroika_ATTRIBUTE_NEVER_DESTROYED)
#define Stroika_ATTRIBUTE_NEVER_DESTROYED
#endif

}

/*
 ********************************************************************************
 ***************************** Implementation Details ***************************
 ********************************************************************************
 */

#endif /*_Stroika_Foundation_Common_Common_h_*/
