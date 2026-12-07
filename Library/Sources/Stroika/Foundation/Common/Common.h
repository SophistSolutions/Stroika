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
     *  Like nonvirtual (above), it only documents: it expands to nothing, and goes where an attribute goes.
     *
     *  \par Example Usage
     *      \code
     *         Stroika_ATTRIBUTE_NEVER_DESTROYED static const RegularExpression& kWS_ = *new RegularExpression{"\\s+"sv};
     *      \endcode
     */
#define Stroika_ATTRIBUTE_NEVER_DESTROYED

}

/*
 ********************************************************************************
 ***************************** Implementation Details ***************************
 ********************************************************************************
 */

#endif /*_Stroika_Foundation_Common_Common_h_*/
