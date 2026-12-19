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

// a property's OWNER: with C++26 reflection the class its NAME_Property_ is declared in, else what Stroika_PropertyOwner names
#if defined(__cpp_impl_reflection) and __cpp_impl_reflection >= 202506L
#define Stroika_Private_PropertyOwnerType_(NAME) [:std::meta::parent_of (^^NAME##_Property_):]
#else
#define Stroika_Private_PropertyOwnerType_(NAME) Stroika_Private_PropertyOwner_
#endif

// OWNER's member functions GETTER and SETTER, as the lambdas Stroika_Property_WithLambdas takes. The setter's return type names
// its call, so a v no SETTER overload takes makes NAME = v not compile, rather than fail inside the lambda
#define Stroika_Private_PropertyCallGetter_(GETTER) [] (const auto& owner) -> decltype (auto) { return owner.GETTER (); }
#define Stroika_Private_PropertyCallSetter_(SETTER)                                                                                        \
    [] (auto& owner, auto&& v) -> decltype (owner.SETTER (std::forward<decltype (v)> (v))) {                                               \
        return owner.SETTER (std::forward<decltype (v)> (v));                                                                              \
    }

// reading a property: NAME () and the conversion to T return kGetter_ (owner)
#define Stroika_Private_PropertyRead_(T)                                                                                                   \
    using value_type = T;                                                                                                                  \
    value_type operator() () const                                                                                                         \
    {                                                                                                                                      \
        static_assert (std::is_same_v<std::remove_cvref_t<decltype (kGetter_ (Owner_ ()))>, std::remove_cvref_t<value_type>>,              \
                       "Stroika_Property: GETTER returns other than T");                                                                   \
        return kGetter_ (Owner_ ());                                                                                                       \
    }                                                                                                                                      \
    operator value_type () const                                                                                                           \
    {                                                                                                                                      \
        return kGetter_ (Owner_ ());                                                                                                       \
    }

// writing a property: NAME = v and NAME (v) call kSetter_ (owner, v), for any v it takes
#define Stroika_Private_PropertyWrite_(NAME)                                                                                               \
    /* O, OWNER as a template parameter, so the setter's call is checked once OWNER is complete (clang checks at once) */                  \
    template <typename VALUE, typename O = OwnerType_>                                                                                     \
        requires (not std::is_same_v<std::remove_cvref_t<VALUE>, NAME##_Property_> and                                                     \
                  requires (O& o, VALUE&& v) { kSetter_ (o, std::forward<VALUE> (v)); })                                                   \
    NAME##_Property_& operator= (VALUE&& v)                                                                                                \
    {                                                                                                                                      \
        kSetter_ (Owner_ (), std::forward<VALUE> (v));                                                                                     \
        return *this;                                                                                                                      \
    }                                                                                                                                      \
    template <typename VALUE, typename O = OwnerType_>                                                                                     \
        requires (requires (O& o, VALUE&& v) { kSetter_ (o, std::forward<VALUE> (v)); })                                                   \
    void operator() (VALUE&& v)                                                                                                            \
    {                                                                                                                                      \
        kSetter_ (Owner_ (), std::forward<VALUE> (v));                                                                                     \
    }

// every property's class's own: only OWNER makes, copies and assigns one, and Owner_ () finds it
#define Stroika_Private_PropertyCommon_(NAME)                                                                                              \
private:                                                                                                                                   \
    /* only OWNER makes, copies and assigns one - its copy or assignment copies nothing: the value lives in OWNER */                       \
    friend OwnerType_;                                                                                                                     \
    NAME##_Property_ ()                        = default;                                                                                  \
    NAME##_Property_ (const NAME##_Property_&) = default;                                                                                  \
    NAME##_Property_ (NAME##_Property_&&)      = default;                                                                                  \
    NAME##_Property_& operator= (const NAME##_Property_&)                                                                                  \
    {                                                                                                                                      \
        return *this;                                                                                                                      \
    }                                                                                                                                      \
    NAME##_Property_& operator= (NAME##_Property_&&)                                                                                       \
    {                                                                                                                                      \
        return *this;                                                                                                                      \
    }                                                                                                                                      \
    OwnerType_& Owner_ ()                                                                                                                  \
    {                                                                                                                                      \
        return *Stroika::Foundation::Memory::GetObjectOwningField (this, &OwnerType_::NAME);                                               \
    }                                                                                                                                      \
    const OwnerType_& Owner_ () const                                                                                                      \
    {                                                                                                                                      \
        return *Stroika::Foundation::Memory::GetObjectOwningField (this, &OwnerType_::NAME);                                               \
    }

/*
 ********************************************************************************
 ***************************** Implementation Details ***************************
 ********************************************************************************
 */
#include "Property.inl"

#endif /*_Stroika_Foundation_Common_Property_h_*/
