/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#ifndef _Stroika_Foundation_Common_Property_h_
#define _Stroika_Foundation_Common_Property_h_ 1

#include "Stroika/Foundation/StroikaPreComp.h"

#include <concepts>
#include <forward_list>
#include <functional>
#include <mutex>
#include <optional>
#include <type_traits>
#include <utility>
#if defined(__cpp_impl_reflection) and __cpp_impl_reflection >= 202506L
#include <meta>
#endif

#include "Stroika/Foundation/Common/Common.h"
#include "Stroika/Foundation/Common/TypeHints.h"
#include "Stroika/Foundation/Execution/LazyInitialized.h" // tmp for deprecation impl
#include "Stroika/Foundation/Memory/ObjectFieldUtilities.h"

/**
 *  \note Code-Status:  <a href="Code-Status.md#Alpha">Alpha</a>
 * 
 *  Notes:
 *      I've long thought about doing something like this, but only recently got frustrated with
 *      the ugliness of tons of getters and setters. So I googled for solutions, and was surprised
 *      there was so little traction behind adding this feature to C++ (from C#).
 * 
 *      These links give a few hints about discussions of adding this feature to c++:
 *          *   http://www.open-std.org/Jtc1/sc22/wg21/docs/papers/2004/n1615.pdf
 *          *   https://stackoverflow.com/questions/40559828/c-properties-with-setter-and-getter
 *          *   https://www.reddit.com/r/cpp/comments/61m9r1/what_do_you_think_about_properties_in_the_c/
 */

/**
 *  \brief Stroika_Property (T, NAME, GETTER, SETTER) declares a member NAME of the class it is declared in (OWNER), of type T, that
 *         reads and writes like a field, through OWNER's own GETTER and SETTER member functions - and stores nothing
 *
 *  NAME () and a conversion to T call OWNER's GETTER (); NAME = v and NAME (v) call OWNER's SETTER (v) - with any v one of SETTER's
 *  overloads takes. GETTER returns T (or a reference to one: checked at compile time). GETTER and SETTER may be declared anywhere in
 *  OWNER - e.g. private, at its end - and usually are private, the property being their public face: the member is an empty object of
 *  a class nested in OWNER (NAME_Property_).
 *
 *  For a static member, see Stroika_StaticProperty.
 *
 *  OWNER names itself once, before its first property, with Stroika_PropertyOwner (OWNER). With reflection enabled (C++26 - e.g.
 *  g++ 16 with -freflection) that line may be omitted: each property finds OWNER automatically.
 *
 *  \par Example Usage
 *      \code
 *          class Box {
 *              Stroika_PropertyOwner (Box);    // may be omitted with reflection enabled (C++26)
 *          public:
 *              Stroika_Property (int, width, GetWidth_, SetWidth_);
 *          private:
 *              int  GetWidth_ () const;
 *              void SetWidth_ (int w);
 *          };
 *          b.width = 5;                // or b.width (5)
 *          int w = b.width ();         // or = b.width;
 *      \endcode
 *
 *  It costs nothing: no space (Stroika_ATTRIBUTE_NO_UNIQUE_ADDRESS_VCBUGGY - except on MSVC, a byte), and nothing to copy or move -
 *  OWNER's copy and move constructors and assignments can be = default (the values copy with the members GETTER reads).
 *
 *  \note   T is a macro argument: a type with a comma in it (e.g. tuple<Status, optional<String>>) needs an alias.
 *
 *  \note   A property converts to T, but is not a T: where the conversion is not applied, write NAME (). So auto x = o.NAME ();
 *          (auto x = o.NAME; does not compile); o.NAME ().Method (); with T a class, o.NAME () == x - a template operator (e.g.
 *          optional's ==) does not convert its arguments; and to assign one property from another, a.NAME = b.NAME ()
 *          (a.NAME = b.NAME; does not compile).
 *
 *  \note   It finds OWNER from its own address, less the member's offset in OWNER (Memory::GetObjectOwningField) - so OWNER
 *          must have no virtual base.
 */
#define Stroika_Property(T, NAME, GETTER, SETTER)                                                                                          \
    Stroika_Property_WithLambdas (T, NAME, Stroika_Private_PropertyCallGetter_ (GETTER), Stroika_Private_PropertyCallSetter_ (SETTER))

/**
 *  \brief Stroika_Property_WithLambdas (T, NAME, GETTER, SETTER) is Stroika_Property with GETTER and SETTER written in
 *         place, as lambdas - e.g. for a property that just reads and writes a field
 *
 *  GETTER is called as GETTER (owner), SETTER as SETTER (owner, v). Written generic (const auto& self, auto& self), their bodies
 *  compile only once OWNER is complete, so they may use OWNER's members declared after the property - private ones too. Neither
 *  may capture anything.
 *
 *  \par Example Usage
 *      \code
 *          class Box {
 *              Stroika_PropertyOwner (Box);    // may be omitted with reflection enabled (C++26)
 *          public:
 *              Stroika_Property_WithLambdas (int, width, [] (const auto& self) { return self.width_; },
 *                                            [] (auto& self, int w) { self.width_ = w; });
 *          private:
 *              int width_{};
 *          };
 *      \endcode
 *
 *  \note   GETTER and SETTER are macro arguments: a comma in one outside parentheses (e.g. in braces, or in template arguments)
 *          splits it - put such a lambda in parentheses.
 */
#define Stroika_Property_WithLambdas(T, NAME, GETTER, SETTER)                                                                              \
    class NAME##_Property_ {                                                                                                               \
        using OwnerType_               = Stroika_Private_PropertyOwnerType_ (NAME);                                                        \
        static constexpr auto kGetter_ = GETTER;                                                                                           \
        static constexpr auto kSetter_ = SETTER;                                                                                           \
                                                                                                                                           \
    public:                                                                                                                                \
        Stroika_Private_PropertyRead_ (T) Stroika_Private_PropertyWrite_ (NAME) Stroika_Private_PropertyCommon_ (NAME)                     \
    };                                                                                                                                     \
    Stroika_ATTRIBUTE_NO_UNIQUE_ADDRESS_VCBUGGY NAME##_Property_ NAME

/**
 *  \brief Stroika_ReadOnlyProperty (T, NAME, GETTER) is Stroika_Property with no SETTER: NAME () and a conversion to T call OWNER's
 *         GETTER (), and NAME cannot be assigned
 *
 *  \par Example Usage
 *      \code
 *          class Box {
 *              Stroika_PropertyOwner (Box);    // may be omitted with reflection enabled (C++26)
 *          public:
 *              Stroika_ReadOnlyProperty (int, area, GetArea_);
 *          private:
 *              int GetArea_ () const;
 *          };
 *          int a = b.area ();          // or = b.area;
 *      \endcode
 *
 *  \note   GETTER is called on a const OWNER. So a member handing out a non-const reference into OWNER (e.g. rwHeaders) is a member
 *          function instead: then a const OWNER cannot call it.
 */
#define Stroika_ReadOnlyProperty(T, NAME, GETTER)                                                                                          \
    Stroika_ReadOnlyProperty_WithLambdas (T, NAME, Stroika_Private_PropertyCallGetter_ (GETTER))

/**
 *  \brief Stroika_ReadOnlyProperty_WithLambdas (T, NAME, GETTER) is Stroika_ReadOnlyProperty with GETTER written in place, as a
 *         lambda called as GETTER (owner) - as in Stroika_Property_WithLambdas
 *
 *  \par Example Usage
 *      \code
 *          class Box {
 *              Stroika_PropertyOwner (Box);    // may be omitted with reflection enabled (C++26)
 *          public:
 *              Stroika_ReadOnlyProperty_WithLambdas (int, width, [] (const auto& self) { return self.width_; });
 *          private:
 *              int width_{};
 *          };
 *      \endcode
 */
#define Stroika_ReadOnlyProperty_WithLambdas(T, NAME, GETTER)                                                                              \
    class NAME##_Property_ {                                                                                                               \
        using OwnerType_               = Stroika_Private_PropertyOwnerType_ (NAME);                                                        \
        static constexpr auto kGetter_ = GETTER;                                                                                           \
                                                                                                                                           \
    public:                                                                                                                                \
        Stroika_Private_PropertyRead_ (T) Stroika_Private_PropertyCommon_ (NAME)                                                           \
    };                                                                                                                                     \
    Stroika_ATTRIBUTE_NO_UNIQUE_ADDRESS_VCBUGGY NAME##_Property_ NAME

/**
 *  \brief Stroika_PropertyOwner (OWNER), in OWNER before its first Stroika_Property, names the class its properties belong to
 *
 *  With reflection enabled (C++26 - e.g. g++ 16 with -freflection) it may be omitted: each property finds OWNER automatically.
 *
 *  Without reflection, a class derived from OWNER that declares properties of its own names itself too: else its properties do
 *  not compile.
 */
#define Stroika_PropertyOwner(OWNER) using Stroika_Private_PropertyOwner_ = OWNER

/**
 *  \brief Stroika_StaticProperty (T, NAME, GETTER, SETTER) declares a static member NAME of the class it is declared in (OWNER), of
 *         type T, that reads and writes like a static field, through OWNER's static GETTER and SETTER member functions - and stores
 *         nothing
 *
 *  OWNER::NAME () and a conversion to T call GETTER (); OWNER::NAME = v and OWNER::NAME (v) call SETTER (v), with v a T. GETTER returns
 *  T (or a reference to one: checked at compile time). As with Stroika_Property, GETTER and SETTER may be declared anywhere in OWNER -
 *  e.g. private, at its end. OWNER needs no Stroika_PropertyOwner line, and may have virtual bases: a static property has no owner
 *  object to find.
 *
 *  \par Example Usage
 *      \code
 *          class DB {
 *          public:
 *              Stroika_StaticProperty (int, retries, GetRetries_, SetRetries_);
 *          private:
 *              static int  GetRetries_ ();
 *              static void SetRetries_ (int r);
 *          };
 *          DB::retries = 5;                // or DB::retries (5)
 *          int r = DB::retries ();         // or = DB::retries;
 *      \endcode
 *
 *  \note   As with Stroika_Property, NAME converts to T but is not a T: where the conversion is not applied, write NAME (). So
 *          auto x = DB::retries (); (auto x = DB::retries; does not compile). And T is a macro argument: a type with a comma in it
 *          needs an alias.
 *
 *  \note   NAME = v and NAME (v) take a T - not, as Stroika_Property's do, any v one of SETTER's overloads takes.
 *
 *  \note   OWNER cannot be a local class (one defined in a function), which can have no static member.
 */
#define Stroika_StaticProperty(T, NAME, GETTER, SETTER)                                                                                    \
    class NAME##_Property_ {                                                                                                               \
    public:                                                                                                                                \
        constexpr NAME##_Property_ ()              = default;                                                                              \
        NAME##_Property_ (const NAME##_Property_&) = delete; /* never copied: auto x = OWNER::NAME; does not compile */                    \
        Stroika_Private_StaticPropertyRead_ (T, GETTER) Stroika_Private_StaticPropertyWrite_ (NAME, SETTER)                                \
    };                                                                                                                                     \
    static constexpr NAME##_Property_ NAME = {}

/**
 *  \brief Stroika_StaticReadOnlyProperty (T, NAME, GETTER) is Stroika_StaticProperty with no SETTER: OWNER::NAME () and a conversion
 *         to T call OWNER's static GETTER (), and NAME cannot be assigned
 *
 *  \par Example Usage
 *      \code
 *          class DB {
 *          public:
 *              Stroika_StaticReadOnlyProperty (filesystem::path, fileName, GetFileName_);
 *          private:
 *              static filesystem::path GetFileName_ ();
 *          };
 *          filesystem::path p = DB::fileName ();   // or = DB::fileName;
 *      \endcode
 */
#define Stroika_StaticReadOnlyProperty(T, NAME, GETTER)                                                                                    \
    class NAME##_Property_ {                                                                                                               \
    public:                                                                                                                                \
        constexpr NAME##_Property_ ()              = default;                                                                              \
        NAME##_Property_ (const NAME##_Property_&) = delete; /* never copied: auto x = OWNER::NAME; does not compile */                    \
        Stroika_Private_StaticPropertyRead_ (T, GETTER)                                                                                    \
    };                                                                                                                                     \
    static constexpr NAME##_Property_ NAME = {}

/*
 ********************************************************************************
 ***************************** Implementation Details ***************************
 ********************************************************************************
 */
#include "Property.inl"

#endif /*_Stroika_Foundation_Common_Property_h_*/
