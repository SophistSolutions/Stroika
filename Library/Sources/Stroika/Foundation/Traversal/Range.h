/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#ifndef _Stroika_Foundation_Traversal_Range_h_
#define _Stroika_Foundation_Traversal_Range_h_ 1

#include "Stroika/Foundation/StroikaPreComp.h"

#include <limits>
#include <optional>
#include <type_traits>

#include "Stroika/Foundation/Characters/String.h"
#include "Stroika/Foundation/Characters/ToString.h"
#include "Stroika/Foundation/Common/Common.h"
#include "Stroika/Foundation/Common/Concepts.h"
#include "Stroika/Foundation/Common/TemplateUtilities.h"
#include "Stroika/Foundation/Traversal/Common.h"

/**
 *  \file
 *
 *  \note Code-Status:  <a href="Code-Status.md#Beta">Beta</a>
 *
 *  \em Design Note
 *      This module was inspired by Ruby Range class, but in the end, it was mostly based on HealthFrame's
 *      DateRangeType/DateTimeRangeType code.
 * 
 *      This notion of 'range' has VERY LITTLE todo with the std::range feature (which is more like Stroika 'Iterable')
 *
 *  TODO:
 *          @todo   Did a DECENT job of constraints/concepts, but could do better, and consider where we have GetPrevious/GetNext.
 *                  Its RARELY used here (more fundemental for DiscreteRange) - so maybe just include there?
 * 
 *          @todo   Carefully review intersection/union bounds code for new open/closed parameters. Either make sure
 *                  it works or at least more carefully document in method headers the quirks of the
 *                  chosen definition.
 */

namespace Stroika::Foundation::Traversal {

    /**
     * \brief requirements for 'T' to use Range<T>.
     */
    template <typename T>
    concept IRangeable = copyable<T> and totally_ordered<T>;

    /**
     *  \brief Support for Range (and DiscreteRange): its traits, and the concepts traits meet
     *
     *  \note - ALL these traits helper classes use template <> struct instead of template<> using because
     *          as of C++17, you cannot do template specialization of using templates (otherwise using would be better)
     */
    namespace RangeSupport {

        /**
         *  \note really just used to construct ExplicitTraits<> or ExplicitOpennessAndDifferenceType<>
         */
        template <typename DIFFERENCE_TYPE, typename UNSIGNED_DIFFERENCE_TYPE = Common::UnsignedOfIf<DIFFERENCE_TYPE>>
        struct ExplicitDifferenceTypes {
            using SignedDifferenceType   = DIFFERENCE_TYPE;
            using UnsignedDifferenceType = UNSIGNED_DIFFERENCE_TYPE;
        };

        /**
         *  \note really just used to construct ExplicitTraits<> or ExplicitOpennessAndDifferenceType<>
         */
        template <typename T>
        struct DefaultDifferenceTypes : ExplicitDifferenceTypes<Common::DifferenceType<T>> {};

        /**
         *  \brief A type's default openness, as traits give it: ExplicitOpenness<eClosedOpen>
         *
         *  \note Verging on deprecated: since Stroika v3.0d26 a Range says its openness, so a type's default openness serves only
         *        the deprecated constructors, and data stored without an openness. Whether it goes, or becomes one default for every
         *        type, is https://github.com/SophistSolutions/Stroika/issues/1341 - avoid new uses.
         *
         *  \note really just used to construct ExplicitTraits<> or ExplicitOpennessAndDifferenceType<>
         */
        template <RangeOpenness OPENNESS>
        struct ExplicitOpenness {
            static constexpr Openness kLowerBound{Traversal::Private_::LowerBoundOpenness_ (OPENNESS)};
            static constexpr Openness kUpperBound{Traversal::Private_::UpperBoundOpenness_ (OPENNESS)};
        };

        /**
         *  \brief The openness the deprecated constructors give a Range<T> made without one: closed for integers and enums;
         *         half-open for everything else - floating point, std::chrono's durations and time points, any class - unless a
         *         specialization for T says otherwise (Time::Date, Time::DateTime, Time::Duration and IO::Network::InternetAddress
         *         say closed)
         *
         *  \note Verging on deprecated: since Stroika v3.0d26 a Range says its openness, so a type's default openness serves only
         *        the deprecated constructors, and data stored without an openness. Whether it goes, or becomes one default for every
         *        type, is https://github.com/SophistSolutions/Stroika/issues/1341 - avoid new uses.
         *
         *  \note really just used to construct ExplicitTraits<> or ExplicitOpennessAndDifferenceType<>
         */
        template <typename T>
        struct DefaultOpenness
            : conditional_t<is_integral_v<T> or is_enum_v<T>, ExplicitOpenness<RangeOpenness::eFullyClosed>, ExplicitOpenness<RangeOpenness::eClosedOpen>> {
        };

        /**
         *  \note really just used to construct ExplicitTraits<>
         *
         * Sadly this doesn't work for floating point types, so you must declare your own class with kLowerBounds and kUpperBounds, and pass its
         * type.
         * 
         *      https://stackoverflow.com/questions/2183087/why-cant-i-use-float-value-as-a-template-parameter
         * 
         *  More confusingly, this limitation, though part of the C++ standard, only appears to be enforced by gcc/clang compilers, and
         *  not MSVC (as of 2020-12-11)
         */
        template <typename T, T MIN, T MAX>
        struct ExplicitBounds {
            static constexpr T kLowerBound{MIN};
            static constexpr T kUpperBound{MAX};
        };

        /**
         *  \note really just used to construct ExplicitTraits<>
         *
         * \note implementation of DefaultBounds<> cannot use ExplicitBounds<> because that wont work with floating point types
         */
        template <typename T>
        struct DefaultBounds {
            static constexpr T kLowerBound{numeric_limits<T>::lowest ()};
            static constexpr T kUpperBound{numeric_limits<T>::max ()};
        };
        /**
         *  A std::chrono::duration's bounds (Common::IDuration - Time::Duration has its own traits, in Duration.h) are its own
         *  min () and max (): numeric_limits is not specialized for durations, so its lowest () and max () are both a
         *  default-constructed duration - zero.
         */
        template <Common::IDuration T>
        struct DefaultBounds<T> {
            static constexpr T kLowerBound{T::min ()};
            static constexpr T kUpperBound{T::max ()};
        };
        /**
         *  A std::chrono::time_point's bounds are its own min () and max (), as a std::chrono::duration's are
         */
        template <Common::ITimePoint T>
        struct DefaultBounds<T> {
            static constexpr T kLowerBound{T::min ()};
            static constexpr T kUpperBound{T::max ()};
        };

        /**
         *  The ONLY reason this exists (as opposed to just ExplicitTraits<> is because we cannot create templates taking arguments
         *  of BOUNDS sometimes (because the VALUES MIN/MAX cannot be used as template parameters).
         */
        template <typename T, typename OPENNESS = DefaultOpenness<T>, typename DIFF_TYPE = DefaultDifferenceTypes<T>>
        struct ExplicitOpennessAndDifferenceType {
            using value_type             = T;
            using SignedDifferenceType   = typename DIFF_TYPE::SignedDifferenceType;
            using UnsignedDifferenceType = typename DIFF_TYPE::UnsignedDifferenceType;

            // the type's default openness - verging on deprecated (@see ExplicitOpenness)
            static constexpr Openness kLowerBoundOpenness{OPENNESS::kLowerBound};
            static constexpr Openness kUpperBoundOpenness{OPENNESS::kUpperBound};

            /**
             *  Compute the difference between two elements of type T for the Range (RHS - LHS)
             */
            static constexpr SignedDifferenceType Difference (Common::ArgByValueType<value_type> lhs, Common::ArgByValueType<value_type> rhs);

            // Must be able to convert the underlying 'T' difference type to size_t sometimes
            static size_t DifferenceToSizeT (UnsignedDifferenceType s)
            {
                return size_t (s);
            }
            static size_t DifferenceToSizeT (SignedDifferenceType s)
                requires (not same_as<UnsignedDifferenceType, SignedDifferenceType>)
            {
                return size_t (s);
            }
        };

        /**
         *  \note Only used to construct/define a specific Range<> type
         *
         *  ExplicitTraits<> can be used to specify inline (type) all the details for the range functionality
         *  for a given type T. Also, it provides often usable default implementations of things like GetNext, GetPrevious ().
         */
        template <typename T, typename OPENNESS = DefaultOpenness<T>, typename BOUNDS = DefaultBounds<T>, typename DIFF_TYPE = DefaultDifferenceTypes<T>>
        struct ExplicitTraits : ExplicitOpennessAndDifferenceType<T, OPENNESS, DIFF_TYPE> {
            using inherited  = ExplicitOpennessAndDifferenceType<T, OPENNESS, DIFF_TYPE>;
            using value_type = T;
            //using value_type           = typename inherited::value_type;  // @todo debug why this doesn't work!
            using SignedDifferenceType   = typename inherited::SignedDifferenceType;
            using UnsignedDifferenceType = typename inherited::UnsignedDifferenceType;

            static constexpr T kLowerBound{BOUNDS::kLowerBound};
            static constexpr T kUpperBound{BOUNDS::kUpperBound};

            /**
             *  Return the Next possible value.
             * 
             *  \pre arg != last-possible-value
             *
             *  \note its hard todo GetNext() for floating point as constexpr because underlying function in cmath not yet constexpr (as of C++17)
             */
            static constexpr value_type GetNext (value_type i)
                requires (is_integral_v<T> or is_enum_v<T>);
            static value_type GetNext (value_type i)
                requires (is_floating_point_v<T>);
            static value_type GetNext (value_type i)
                requires (Common::IDuration<T>); ///< \brief One tick on; for a floating point rep, the next value it holds
            static value_type GetNext (value_type i)
                requires (Common::ITimePoint<T>); ///< \brief One tick of its duration on, as for a std::chrono::duration

            /**
             *  Return the Previous possible value.
             * 
             *  \pre arg != first-possible-value
             *
             *  \note its hard todo GetPrevious() for floating point as constexpr because underlying function in cmath not yet constexpr (as of C++17)
             */
            static constexpr value_type GetPrevious (value_type i)
                requires (is_integral_v<T> or is_enum_v<T>);
            static value_type GetPrevious (value_type i)
                requires (is_floating_point_v<T>);
            static value_type GetPrevious (value_type i)
                requires (Common::IDuration<T>); ///< \brief One tick back; for a floating point rep, the previous value it holds
            static value_type GetPrevious (value_type i)
                requires (Common::ITimePoint<T>); ///< \brief One tick of its duration back, as for a std::chrono::duration
        };

        /**
         *  \note Only used to construct/define a specific Range<> type
         */
        template <typename T>
        struct Default_Integral : ExplicitTraits<T, ExplicitOpenness<RangeOpenness::eFullyClosed>> {};

        /**
         *  \note Only used to construct/define a specific Range<> type
         *
         *  Default_Enum<> can be used to generate an automatic traits object (with bounds) for an enumeration with bounds
         *  (Common::kEnumBounds - see Common::EnumBounds).
         */
        template <typename T>
        struct Default_Enum
            : ExplicitTraits<T, ExplicitOpenness<RangeOpenness::eFullyClosed>,
                             ExplicitBounds<T, Foundation::Common::kEnumBounds<T>.fFirst, Foundation::Common::kEnumBounds<T>.fLast>> {};

        /**
         *  \note Only used to construct/define a specific Range<> type
         *
         *  This defaults to a half-open (lhs closed, rhs-open) range, and should work for any arithmetic type
         *  (where you can subtract elements, etc)
         */
        template <typename T>
        struct Default_Arithmetic : ExplicitTraits<T, ExplicitOpenness<RangeOpenness::eClosedOpen>> {};

        /**
         *  DefaultTraits<> contains the default traits used by a Range<> class. For most builtin types, this will
         *  be fine. For many Stroika types, specializations exist, so that you can just use Range<T> directly.
         * 
         *  But you may find it handy to define your own Range 'traits' object.
         *
         * \note The default openness varies by the type T: closed for integers and enums, half-open for the rest, unless T says
         *       otherwise (DefaultOpenness)
         *
         * \note Would be nice to use using syntax and not introduce a new type, but apparently
         *       using declarations cannot be specialized in C++17 (@todo add reference)
         */
        template <typename T>
        struct DefaultTraits
            : conditional_t<is_enum_v<T>, Common::LazyType_t<Default_Enum, T>,
                            conditional_t<is_integral_v<T>, Common::LazyType_t<Default_Integral, T>,
                                          conditional_t<is_arithmetic_v<T> or true, Common::LazyType_t<Default_Arithmetic, T>, void>>> {};
        /**
         *  A std::chrono::duration's (Time::DurationSeconds among them): half-open (DefaultOpenness), bounded by its own min ()
         *  and max (), stepping a tick
         */
        template <Common::IDuration T>
        struct DefaultTraits<T> : ExplicitTraits<T> {};
        /**
         *  A std::chrono::time_point's (Time::TimePointSeconds among them): as a std::chrono::duration's - half-open, bounded by
         *  its own min () and max (), stepping a tick
         */
        template <Common::ITimePoint T>
        struct DefaultTraits<T> : ExplicitTraits<T> {};

        /**
         *  Legal TRAITS object for Range template.
         */
        template <typename TRAITS, typename T>
        concept ITraits = requires (T, TRAITS) {
            typename TRAITS::SignedDifferenceType;
            typename TRAITS::UnsignedDifferenceType;
            { TRAITS::kLowerBound } -> convertible_to<T>;
            { TRAITS::kUpperBound } -> convertible_to<T>;
            {
                TRAITS::kLowerBoundOpenness
            } -> convertible_to<Openness>; // the type's default openness - verging on deprecated (@see ExplicitOpenness)
            { TRAITS::kUpperBoundOpenness } -> convertible_to<Openness>;
        };

        /**
         * \brief requirements for 'T' to use Range<T>.
         *
         *      \todo - should Range<T> require GetNext/GetPrevious? - API CURRENTLY DOES --LGP 2026-02-23, which doesnt always make sense. COULD move that to
         *                                      DISCRETE TRAITS/DISCRETE Range???
         */
        template <typename TRAITS, typename T>
        concept IAdvanceAndRetreatable = requires (T t, TRAITS) {
            { TRAITS::GetNext (t) } -> convertible_to<T>;
            { TRAITS::GetPrevious (t) } -> convertible_to<T>;
        };

    }

    /**
     *  A Range<> is analogous to a mathematical range. It's left and and its right sides can
     *  be optionally open or closed.
     * 
     *  Range<> is an immutable type (once constructed, will never change), except for allowing operator=.
     * 
     *  A range always has a lower and upper bound (if not specified in CTOR, its specified by the type traits) so no
     *  unbounded ranges).
     * 
     *  For a range to contain a single point, min=max, and both sides must be closed (else its a require error)
     *
     *  This Range<> template is similar to Ruby range, and fairly DIFFERENT from the std::range<> template.
     *
     *  This notion of range is **NOT THE SAME as std::range**, though is similar (obviously from the name).
     *
     *  Somewhat inspired by, and at least influenced by, the definition in
     *      http://ruby-doc.org/core-2.0/Range.html
     *  However - where Ruby has one type "Range" - we have "Range" and DiscreteRange" - and some ruby Range methods/properties
     *  are expressed only in DiscreteRange<>. Also Stroika Range has openness as an optional/configurable
     *  feature of both endpoints, whereas in Ruby, the LHS is always closed and its RHS is optionally open.
     *
     *  Note - you can do Range<float>, but cannot do DiscreteRange<float> - but can do DiscreteRange<int>.
     *
     *  A note about an empty range. All empty ranges (of the same type) are equal to one another. It is illegal
     *  to ask for the start or end of an empty range. Empty ranges contain no points.
     *
     *  It is illegal to call:
     *      Range<int>{1,1, Openness::eOpen, Openness::eOpen} since this would produce an empty range.
     *
     *      Range<int>{1,1, Openness::eClosed, Openness::eClosed} != Range<int>{3,3, Openness::eClosed, Openness::eClosed} 
     *  would be true, since neither is empty and they contain different points (1 vs 3).
     *
     * \note A Range made without an openness has its TRAITS' - by default closed for integers and enums, half-open for the
     *       rest, unless T says otherwise (RangeSupport::DefaultOpenness)
     *
     *  \note <a href="Design-Overview.md#Comparisons">Comparisons</a>:
     *      o   Standard Stroika Comparison support (operator==, operator<=>, etc);
     *      o   Depends on operator==/operator<=> being defined on T
     *      
     *  @see DiscreteRange
     *  @see DisjointRange
     *  @see DisjointDiscreteRange
     */
    template <IRangeable T, RangeSupport::ITraits<T> TRAITS = RangeSupport::DefaultTraits<T>>
    class Range {
    public:
        /**
         *  \brief Range::value_type is the type of the contained elements of the range (say range of integers, value_type=int)
         */
        using value_type = T;

    public:
        /**
         */
        using TraitsType = TRAITS;

    public:
        /**
         */
        using SignedDifferenceType = typename TraitsType::SignedDifferenceType;

    public:
        /**
         */
        using UnsignedDifferenceType = typename TraitsType::UnsignedDifferenceType;

    public:
        /**
         *  Range{} creates an empty range (note all empty () ranges of the same type are equal to each other).
         *
         *  optional values - if omitted - are replaced with the TRAITS::kLowerBound and TRAITS::kUpperBound values (as well as 'TRAITs' default openness).
         *  Constructors with actual numeric values (begin/end) MUST construct non-empty ranges (begin == end ==> both sides closed).
         *
         *  Each Range says its openness: one RangeOpenness, or two Openness values (lower, upper).
         *
         *  \note Before Stroika v3.0d26 the openness could be left out, for TRAITS' default openness - which differs by type,
         *        unseen where the Range is made; those constructors are deprecated.
         *
         *  \pre begin <= end (after substitution of optional values)
         *  \pre begin < end or LHS/RHS CLOSED (after substitution of optional values)
         *
         *  \par Example Usage
         *      \code
         *          Range<double> r1{3, 5, eClosedOpen};
         *          Assert (r1.Contains (3) and not r1.Contains (5));
         *          Range<double> r2{3, 5, eFullyOpen};
         *          Assert (not r2.Contains (3));
         *          Range<DateTime> week{monday, nextMonday, eClosedOpen}; // [monday, nextMonday) - next week's starts where it ends
         *          Range<double> r3{3, 5, eOpen, eClosed};
         *          Assert (r3.GetOpenness () == eOpenClosed);
         *      \endcode
         */
        constexpr explicit Range ();
        template <typename T2, typename TRAITS2>
        constexpr explicit Range (const Range<T2, TRAITS>& src); ///< \brief The same points, as a Range of T
        constexpr explicit Range (Common::ArgByValueType<T> begin, Common::ArgByValueType<T> end, Openness lhsOpen, Openness rhsOpen); ///< \brief Each end's own openness
        constexpr explicit Range (const optional<T>& begin, const optional<T>& end, Openness lhsOpen, Openness rhsOpen); ///< \brief Each end's own openness; a missing end is TRAITS' bound
        constexpr explicit Range (Common::ArgByValueType<T> begin, Common::ArgByValueType<T> end, RangeOpenness openness); ///< \brief Both ends' openness in one value
        constexpr explicit Range (const optional<T>& begin, const optional<T>& end, RangeOpenness openness); ///< \brief Both ends' openness in one value; a missing end is TRAITS' bound

    public:
        /**
         *  \brief Construct a new Range from this, but with the given start
         *      \pre start <= GetUpperBound ()
         */
        constexpr Range ReplaceStart (Common::ArgByValueType<T> start) const;

    public:
        /**
         *  \brief Construct a new Range from this, but with the given end
         *      \pre GetLowerBound () <= end
         */
        constexpr Range ReplaceEnd (Common::ArgByValueType<T> end) const;

    public:
        /**
         *  \brief returns a range centered around center, with the given radius, and the given openness.
         */
        static constexpr Range Ball (Common::ArgByValueType<T> center, Common::ArgByValueType<UnsignedDifferenceType> radius,
                                     Openness lhsOpen, Openness rhsOpen);
        static constexpr Range Ball (Common::ArgByValueType<T> center, Common::ArgByValueType<UnsignedDifferenceType> radius,
                                     RangeOpenness openness); ///< \brief Both ends' openness in one value

    public:
        /**
         *  This returns Range<T, TRAITS> (begin, end, openness) where that contains any point, and an empty range otherwise -
         *  where begin > end, or begin == end and an end is open.
         *
         *  The Range(begin/end) CTOR REQUIRES that it contain a point. This does not, and just produces an empty range in that case.
         */
        static constexpr Range ContainedRange (Common::ArgByValueType<T> begin, Common::ArgByValueType<T> end, RangeOpenness openness);

    public:
        /**
         *  \brief Every value of T: Range{TraitsType::kLowerBound, TraitsType::kUpperBound, openness} - eFullyClosed for all
         *         of them
         */
        static constexpr Range FullRange (RangeOpenness openness);

    public:
        /**
         *  A Range is considered empty if it contains no points. If GetLowerBound () < GetUpperBound (),
         *  then clearly this is non-empty. If created with Range/0() - then the range this is empty.
         *
         *  But if GetLowerBound () == GetUpperBound () - this is a trickier case. With both ends CLOSED -
         *  that means the GetLowerBound () value is contained in the range, so that is not empty.
         *
         *  if GetLowerBound () == GetUpperBound (), and both ends open, then there are no points contained.
         *
         *  But if GetLowerBound () == GetUpperBound (), and one one side is open, and the other closed,
         *  the one closed point endpoint is in the range, so the range is non-empty.
         */
        constexpr bool empty () const;

    public:
        /**
         *  \brief equivalent to not this->empty ();
         */
        constexpr explicit operator bool () const;

    public:
        /**
         *  GetUpperBound ()-GetLowerBound (), or distance from GetLowerBound () to end of the range.
         *  If this is empty (), then GetDistanceSpanned () will be zero but the GetDistanceSpanned CAN be zero without the
         *  range being empty (if both ends are closed).
         *
         *  \note   this just uses TraitsType::Difference ()
         *
         *  \note   For discrete Ranges, this does NOT correspond to the number of points (this is one less)
         */
        constexpr UnsignedDifferenceType GetDistanceSpanned () const;

    public:
        /**
         *  \pre not empty ()
         */
        constexpr T GetMidpoint () const;

    public:
        /**
         *  \brief std::clamp (v, GetLowerBound (), GetUpperBound ()) - domain-extended to open ends, where the result is the nearest value inside
         *
         *  An open end is not in the range, so where v reaches or passes one, the result is that bound's GetNext or GetPrevious.
         *
         *  \pre not empty ()
         *
         *  \note   Alias: called Pin before Stroika v3.0d26
         *
         *  \par Example Usage
         *      \code
         *          EXPECT_EQ ((Range<int>{3, 5, Openness::eClosed, Openness::eClosed}.Clamp (8)), 5);
         *          EXPECT_EQ ((Range<int>{3, 5, Openness::eOpen, Openness::eOpen}.Clamp (2)), 4);
         *      \endcode
         */
        constexpr T Clamp (T v) const
            requires RangeSupport::IAdvanceAndRetreatable<TRAITS, T>;

    public:
        [[deprecated ("Since Stroika v3.0d26 use Clamp")]] constexpr T Pin (T v) const
            requires RangeSupport::IAdvanceAndRetreatable<TRAITS, T>;

    public:
        /**
         *  This corresponds to the mathematical set containment. When comparing with the edges
         *  of the range, we check <= if the edge is closed, and < if the edge is open.
         */
        constexpr bool Contains (Common::ArgByValueType<T> r) const;
        constexpr bool Contains (const Range& containee) const;

    public:
        /**
         *  Returns an identical Range to this, but including its end points.
         *
         *  \pre not empty ();
         */
        nonvirtual constexpr Range Closure () const;

    public:
        /**
         *  \note All empty ranges (of the same type) are equal to each other.
         */
        constexpr bool operator== (const Range& rhs) const;

    public:
        /**
         */
        constexpr partial_ordering operator<=> (const Range& rhs) const;

    public:
        /**
         *  Returns true iff there are any points shared in common between this range and the rhs range.
         * 
         *  \par Example Usage
         *      \code
         *          using RT = Range<int>;
         *          constexpr auto eOpen = Openness::eOpen;
         *          constexpr auto eClosed = Openness::eClosed;
         *          Assert ((RT{1, 2}.Intersects (RT{1, 2})));
         *          Assert ((not RT{1, 2, eOpen, eOpen}.Intersects (RT{2, 3, eOpen, eOpen})));
         *          Assert ((not RT{1, 2, eOpen, eClosed}.Intersects (RT{2, 3, eOpen, eOpen})));
         *          Assert ((RT{1, 2, eOpen, eClosed}.Intersects (RT{2, 3, eClosed, eOpen})));
         *      \endcode
         * 
         *  \see operator^
         */
        template <typename T2, typename TRAITS2>
        constexpr bool Intersects (const Range<T2, TRAITS2>& rhs) const;

    public:
        /**
         *      Compute the overlap/intersection between two ranges. The resulting range defines exactly the points in both places (so respects openness).
         *
         *      @see operator^ - an operator alias for this function
         */
        constexpr Range Intersection (const Range& rhs) const;

    public:
        /**
         * if two regions are disjoint, this can encompass a larger region than the actual union would
         *      \note really returns DisjointRange<>
         */
        nonvirtual auto Union (const Range& rhs) const;

    public:
        /**
         * if two regions are disjoint, this can encompass a larger region than the actual union would
         * 
         *  \note See also Extend ();
         *  \note See also Union ();
         */
        constexpr Range UnionBounds (const Range& rhs) const;

    public:
        /**
         *  Construct a new range from this range, but including the given point
         *  Note that can produce a range with different openness from the starting range (as the points added close the endpoints).
         * 
         *  \note See also UnionBounds ();
         */
        constexpr Range Extend (Common::ArgByValueType<T> value) const;

    public:
        /**
         *  \pre not empty ();      // special case - no upper/lower bound
         */
        constexpr T GetLowerBound () const;

    public:
        /**
         */
        constexpr Openness GetLowerBoundOpenness () const;

    public:
        /**
         *  \pre not empty ();      // special case - no upper/lower bound
         */
        constexpr T GetUpperBound () const;

    public:
        /**
         */
        constexpr Openness GetUpperBoundOpenness () const;

    public:
        /**
         *  \brief Both ends' openness in one value - GetLowerBoundOpenness () and GetUpperBoundOpenness () together
         */
        constexpr RangeOpenness GetOpenness () const;

    public:
        /**
         *  \pre not empty
         *  \pre the Range produced by applying the given offset to *this remains valid with respect to the constraints on this Range.
         */
        constexpr Range Offset (SignedDifferenceType o) const;

    public:
        /**
         *  \pre not empty
         *  \pre the Range produced by applying the given factor to the upper and lower bounds.
         *  \pre T has operator* (T,T) -> T defined
         */
        constexpr Range Times (T o) const;

    public:
        /**
         *  Print a displayable rendition of the given range, using the argument function to format
         *  the basic value_type.
         * 
         *  \par Example Usage
         *      \code
         *          Assert (Range<int>{3, 4, eClosedOpen}.ToString () == "[3 ... 4)");
         *          Assert (Range<int>{3, 4, eClosedOpen}.ToString ([] (int n) { return "{}"_f (n); }) == "[3 ... 4)");
         *      \endcode
         *
         *  if the 'UpperBound' == kUpperBound, its not shown 
         *
         *  \par Example Usage
         *      \code
         *          Assert (Range<int>{3, nullopt, eFullyClosed}.ToString () == "[3 ... ]");
         *      \endcode
         *
         *  Similarly for (only) LowerBound == kLowerBound 
         *
         *  \par Example Usage
         *      \code
         *          Assert (Range<int>{nullopt, 4, eFullyClosed}.ToString () == "[ ... 4]");
         *      \endcode
         *  @see Characters::ToString ();
         */
        nonvirtual Characters::String ToString (const function<Characters::String (const T&)>& elt2String = [] (const T& x) -> Characters::String {
            return Characters::ToString (x);
        }) const;

    private:
        T        fBegin_;
        T        fEnd_;
        Openness fBeginOpenness_;
        Openness fEndOpenness_;

    public:
        // DEPRECATED - kept only so code written for older Stroika versions keeps compiling
        [[deprecated ("Since Stroika v3.0d26 - say the openness, e.g. Range{a, b, eClosedOpen} or Range{a, b, eFullyClosed}")]]
        constexpr explicit Range (Common::ArgByValueType<T> begin, Common::ArgByValueType<T> end);
        [[deprecated ("Since Stroika v3.0d26 - say the openness, e.g. Range{a, b, eClosedOpen} or Range{a, b, eFullyClosed}")]]
        constexpr explicit Range (const optional<T>& begin, const optional<T>& end);
        [[deprecated ("Since Stroika v3.0d26 - say the openness, e.g. Ball (center, radius, eFullyClosed)")]] static constexpr Range
        Ball (Common::ArgByValueType<T> center, Common::ArgByValueType<UnsignedDifferenceType> radius);
        [[deprecated ("Since Stroika v3.0d26 - say the openness, e.g. ContainedRange (begin, end, eFullyClosed)")]] static constexpr Range
        ContainedRange (Common::ArgByValueType<T> begin, Common::ArgByValueType<T> end);
        [[deprecated ("Since Stroika v3.0d26 - say the openness, e.g. FullRange (eFullyClosed)")]] static constexpr Range FullRange ();
        [[deprecated ("USE operator<==> - check <=> produces less (vs unordered) ")]] constexpr optional<bool> DefinitelyLessThan (const Range& rhs) const
        {
            return (*this <=> rhs) == partial_ordering::less;
        }
    };
    template <IRangeable T>
    Range (T, T) -> Range<T, RangeSupport::DefaultTraits<T>>;
    template <IRangeable T>
    Range (T, T, Openness, Openness) -> Range<T, RangeSupport::DefaultTraits<T>>;
    template <IRangeable T>
    Range (optional<T>, optional<T>) -> Range<T, RangeSupport::DefaultTraits<T>>;
    template <IRangeable T>
    Range (optional<T>, optional<T>, Openness, Openness) -> Range<T, RangeSupport::DefaultTraits<T>>;
    template <IRangeable T>
    Range (T, T, RangeOpenness) -> Range<T, RangeSupport::DefaultTraits<T>>;
    template <IRangeable T>
    Range (optional<T>, optional<T>, RangeOpenness) -> Range<T, RangeSupport::DefaultTraits<T>>;

    /**
     */
    template <typename RANGE_TYPE>
    concept IRange = derived_from<RANGE_TYPE, Range<typename RANGE_TYPE::value_type, typename RANGE_TYPE::TraitsType>>;

    /**
     *  Alias: T + RANGE => RANGE.Offset(T)
     *  Alias: RANGE + RANGE => RANGE.Union (RANGE)
     */
    template <IRangeable T, RangeSupport::ITraits<T> TRAITS>
    constexpr Range<T, TRAITS> operator+ (const T& lhs, const Range<T, TRAITS>& rhs);
    template <IRangeable T, RangeSupport::ITraits<T> TRAITS>
    constexpr Range<T, TRAITS> operator+ (const Range<T, TRAITS>& lhs, const T& rhs);
    template <IRangeable T, RangeSupport::ITraits<T> TRAITS>
    auto operator+ (const Range<T, TRAITS>& lhs, const Range<T, TRAITS>& rhs);

    /**
     *  Alias: T * RANGE => RANGE.Times(T)
     *  \pre T has operator* (T,T) -> T defined
     */
    template <IRangeable T, RangeSupport::ITraits<T> TRAITS>
    constexpr Range<T, TRAITS> operator* (const T& lhs, const Range<T, TRAITS>& rhs);
    template <IRangeable T, RangeSupport::ITraits<T> TRAITS>
    constexpr Range<T, TRAITS> operator* (const Range<T, TRAITS>& lhs, const T& rhs);

    /**
     *  Alias for lhs.Intersection (rhs)
     * 
     *  \par Example Usage
     *      \code
     *          using RT = Range<int>;
     *          constexpr auto eOpen = Openness::eOpen;
     *          constexpr auto eClosed = Openness::eClosed;
     *          Assert ((RT{1, 2, eOpen, eClosed} ^ RT{2, 3, eClosed, eOpen}));
     *          Assert (((RT{1, 2, eOpen, eClosed} ^ RT{2, 3, eClosed, eOpen}) == RT{2,2,eClosed,eClosed}));
     *      \endcode
     */
    template <IRangeable T, RangeSupport::ITraits<T> TRAITS>
    constexpr Range<T, TRAITS> operator^ (const Range<T, TRAITS>& lhs, const Range<T, TRAITS>& rhs);

}

/*
 ********************************************************************************
 ******************************* Implementation Details *************************
 ********************************************************************************
 */
#include "Range.inl"

#endif /*_Stroika_Foundation_Traversal_Range_h_ */
