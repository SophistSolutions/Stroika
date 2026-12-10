/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#include "Stroika/Foundation/Characters/Format.h"
#include "Stroika/Foundation/Characters/StringBuilder.h"
#include "Stroika/Foundation/Debug/Assertions.h"
#include "Stroika/Foundation/Traversal/DisjointRange.h"

namespace Stroika::Foundation::Traversal {

    template <IRangeable T, IRange RANGE_TYPE>
    class DisjointRange; // declared here too: DisjointRange.h includes Range.h, so entered there, this is read before DisjointRange is declared

    /*
     ********************************************************************************
     **** RangeSupport::ExplicitOpennessAndDifferenceType<T, OPENNESS, DIFF_TYPE> ***
     ********************************************************************************
     */

    template <typename T, typename OPENNESS, typename DIFF_TYPE>
    inline constexpr auto RangeSupport::ExplicitOpennessAndDifferenceType<T, OPENNESS, DIFF_TYPE>::Difference (Common::ArgByValueType<value_type> lhs,
                                                                                                               Common::ArgByValueType<value_type> rhs)
        -> SignedDifferenceType
    {
        if constexpr (is_enum_v<T> or is_convertible_v<T, SignedDifferenceType>) {
            return static_cast<SignedDifferenceType> (rhs) - static_cast<SignedDifferenceType> (lhs);
        }
        else {
            return static_cast<SignedDifferenceType> (rhs - lhs);
        }
    }

    /*
     ********************************************************************************
     ********* RangeSupport::ExplicitTraits<T, OPENNESS, BOUNDS, DIFF_TYPE> *********
     ********************************************************************************
     */

    template <typename T, typename OPENNESS, typename BOUNDS, typename DIFF_TYPE>
    constexpr T RangeSupport::ExplicitTraits<T, OPENNESS, BOUNDS, DIFF_TYPE>::GetNext (value_type i)
        requires (is_integral_v<T> or is_enum_v<T>)
    {
        Require (i != kUpperBound);
        return static_cast<value_type> (static_cast<UnsignedDifferenceType> (i) + 1);
    }
    template <typename T, typename OPENNESS, typename BOUNDS, typename DIFF_TYPE>
    inline T RangeSupport::ExplicitTraits<T, OPENNESS, BOUNDS, DIFF_TYPE>::GetNext (value_type i)
        requires (is_floating_point_v<T>)
    {
        Require (i != kUpperBound);
        return nextafter (i, kUpperBound);
    }
    template <typename T, typename OPENNESS, typename BOUNDS, typename DIFF_TYPE>
    inline T RangeSupport::ExplicitTraits<T, OPENNESS, BOUNDS, DIFF_TYPE>::GetNext (value_type i)
        requires (Common::IDuration<T>)
    {
        Require (i != kUpperBound);
        if constexpr (chrono::treat_as_floating_point_v<typename T::rep>) {
            return T{nextafter (i.count (), kUpperBound.count ())};
        }
        else {
            return T{i.count () + 1};
        }
    }
    template <typename T, typename OPENNESS, typename BOUNDS, typename DIFF_TYPE>
    constexpr T RangeSupport::ExplicitTraits<T, OPENNESS, BOUNDS, DIFF_TYPE>::GetPrevious (value_type i)
        requires (is_integral_v<T> or is_enum_v<T>)
    {
        Require (i != kLowerBound);
        return static_cast<value_type> (static_cast<SignedDifferenceType> (i) - 1);
    }
    template <typename T, typename OPENNESS, typename BOUNDS, typename DIFF_TYPE>
    inline T RangeSupport::ExplicitTraits<T, OPENNESS, BOUNDS, DIFF_TYPE>::GetPrevious (value_type i)
        requires (is_floating_point_v<T>)
    {
        Require (i != kLowerBound);
        return nextafter (i, kLowerBound);
    }
    template <typename T, typename OPENNESS, typename BOUNDS, typename DIFF_TYPE>
    inline T RangeSupport::ExplicitTraits<T, OPENNESS, BOUNDS, DIFF_TYPE>::GetNext (value_type i)
        requires (Common::ITimePoint<T>)
    {
        Require (i != kUpperBound);
        using D = typename T::duration;
        if constexpr (chrono::treat_as_floating_point_v<typename D::rep>) {
            return T{D{nextafter (i.time_since_epoch ().count (), kUpperBound.time_since_epoch ().count ())}};
        }
        else {
            return T{D{i.time_since_epoch ().count () + 1}};
        }
    }
    template <typename T, typename OPENNESS, typename BOUNDS, typename DIFF_TYPE>
    inline T RangeSupport::ExplicitTraits<T, OPENNESS, BOUNDS, DIFF_TYPE>::GetPrevious (value_type i)
        requires (Common::ITimePoint<T>)
    {
        Require (i != kLowerBound);
        using D = typename T::duration;
        if constexpr (chrono::treat_as_floating_point_v<typename D::rep>) {
            return T{D{nextafter (i.time_since_epoch ().count (), kLowerBound.time_since_epoch ().count ())}};
        }
        else {
            return T{D{i.time_since_epoch ().count () - 1}};
        }
    }
    template <typename T, typename OPENNESS, typename BOUNDS, typename DIFF_TYPE>
    inline T RangeSupport::ExplicitTraits<T, OPENNESS, BOUNDS, DIFF_TYPE>::GetPrevious (value_type i)
        requires (Common::IDuration<T>)
    {
        Require (i != kLowerBound);
        if constexpr (chrono::treat_as_floating_point_v<typename T::rep>) {
            return T{nextafter (i.count (), kLowerBound.count ())};
        }
        else {
            return T{i.count () - 1};
        }
    }

    /*
     ********************************************************************************
     ***************************** Range<T, TRAITS> *********************************
     ********************************************************************************
     */

    template <IRangeable T, RangeSupport::ITraits<T> TRAITS>
    constexpr Range<T, TRAITS>::Range ()
        : fBegin_{TRAITS::kUpperBound}
        , fEnd_{TRAITS::kLowerBound}
        , fBeginOpenness_{TRAITS::kLowerBoundOpenness}
        , fEndOpenness_{TRAITS::kUpperBoundOpenness}
    {
        Ensure (empty ());
    }
    template <IRangeable T, RangeSupport::ITraits<T> TRAITS>
    template <typename T2, typename TRAITS2>
    constexpr Range<T, TRAITS>::Range (const Range<T2, TRAITS>& src)
        : Range{src.GetLowerBound (), src.GetUpperBound (), src.GetLowerBoundOpenness (), src.GetUpperBoundOpenness ()}
    {
    }
    template <IRangeable T, RangeSupport::ITraits<T> TRAITS>
    constexpr Range<T, TRAITS>::Range (Common::ArgByValueType<T> begin, Common::ArgByValueType<T> end)
        : Range{begin, end, TRAITS::kLowerBoundOpenness, TRAITS::kUpperBoundOpenness}
    {
    }
    template <IRangeable T, RangeSupport::ITraits<T> TRAITS>
    constexpr Range<T, TRAITS>::Range (const optional<T>& begin, const optional<T>& end)
        : Range{begin.has_value () ? *begin : TRAITS::kLowerBound, end.has_value () ? *end : TRAITS::kUpperBound,
                TRAITS::kLowerBoundOpenness, TRAITS::kUpperBoundOpenness}
    {
    }
    template <IRangeable T, RangeSupport::ITraits<T> TRAITS>
    constexpr Range<T, TRAITS>::Range (Common::ArgByValueType<T> begin, Common::ArgByValueType<T> end, Openness lhsOpen, Openness rhsOpen)
        : fBegin_{begin}
        , fEnd_{end}
        , fBeginOpenness_{lhsOpen}
        , fEndOpenness_{rhsOpen}
    {
        Require (TRAITS::kLowerBound <= TRAITS::kUpperBound); // always required for class
        Require (TRAITS::kLowerBound <= begin);
        Require (begin <= end);
        Require (end <= TRAITS::kUpperBound);
        Require (begin < end or (lhsOpen == Openness::eClosed and rhsOpen == Openness::eClosed));
        Ensure (not empty ());
    }
    template <IRangeable T, RangeSupport::ITraits<T> TRAITS>
    constexpr Range<T, TRAITS>::Range (const optional<T>& begin, const optional<T>& end, Openness lhsOpen, Openness rhsOpen)
        : Range{begin.has_value () ? *begin : TRAITS::kLowerBound, end.has_value () ? *end : TRAITS::kUpperBound, lhsOpen, rhsOpen}
    {
    }
    template <IRangeable T, RangeSupport::ITraits<T> TRAITS>
    constexpr Range<T, TRAITS>::Range (Common::ArgByValueType<T> begin, Common::ArgByValueType<T> end, RangeOpenness openness)
        : Range{begin, end, Private_::LowerBoundOpenness_ (openness), Private_::UpperBoundOpenness_ (openness)}
    {
    }
    template <IRangeable T, RangeSupport::ITraits<T> TRAITS>
    constexpr Range<T, TRAITS>::Range (const optional<T>& begin, const optional<T>& end, RangeOpenness openness)
        : Range{begin, end, Private_::LowerBoundOpenness_ (openness), Private_::UpperBoundOpenness_ (openness)}
    {
    }
    template <IRangeable T, RangeSupport::ITraits<T> TRAITS>
    constexpr auto Range<T, TRAITS>::ReplaceStart (Common::ArgByValueType<T> start) const -> Range
    {
        Require (start <= GetUpperBound ());
        return Range{start, GetUpperBound (), GetLowerBoundOpenness (), GetUpperBoundOpenness ()};
    }
    template <IRangeable T, RangeSupport::ITraits<T> TRAITS>
    constexpr auto Range<T, TRAITS>::ReplaceEnd (Common::ArgByValueType<T> end) const -> Range
    {
        Require (GetLowerBound () <= end);
        return Range{GetLowerBound (), end, GetLowerBoundOpenness (), GetUpperBoundOpenness ()};
    }
    template <IRangeable T, RangeSupport::ITraits<T> TRAITS>
    constexpr Range<T, TRAITS> Range<T, TRAITS>::Ball (Common::ArgByValueType<T> center, Common::ArgByValueType<UnsignedDifferenceType> radius,
                                                       Openness lhsOpen, Openness rhsOpen)
    {
        // back to T: for an integer T, center - radius is unsigned (T with its UnsignedDifferenceType), which braces do not narrow to T
        return Range{static_cast<T> (center - radius), static_cast<T> (center + radius), lhsOpen, rhsOpen};
    }
    template <IRangeable T, RangeSupport::ITraits<T> TRAITS>
    constexpr Range<T, TRAITS> Range<T, TRAITS>::Ball (Common::ArgByValueType<T>                      center,
                                                       Common::ArgByValueType<UnsignedDifferenceType> radius, RangeOpenness openness)
    {
        return Ball (center, radius, Private_::LowerBoundOpenness_ (openness), Private_::UpperBoundOpenness_ (openness));
    }
    template <IRangeable T, RangeSupport::ITraits<T> TRAITS>
    constexpr Range<T, TRAITS> Range<T, TRAITS>::Ball (Common::ArgByValueType<T> center, Common::ArgByValueType<UnsignedDifferenceType> radius)
    {
        return Ball (center, radius, TRAITS::kLowerBoundOpenness, TRAITS::kUpperBoundOpenness);
    }
    template <IRangeable T, RangeSupport::ITraits<T> TRAITS>
    constexpr Range<T, TRAITS> Range<T, TRAITS>::ContainedRange (Common::ArgByValueType<T> begin, Common::ArgByValueType<T> end, RangeOpenness openness)
    {
        // begin == end contains its point only with both ends closed
        bool containsAPoint = begin < end or (begin == end and openness == RangeOpenness::eFullyClosed);
        return containsAPoint ? Range{begin, end, openness} : Range{};
    }
    template <IRangeable T, RangeSupport::ITraits<T> TRAITS>
    constexpr Range<T, TRAITS> Range<T, TRAITS>::ContainedRange (Common::ArgByValueType<T> begin, Common::ArgByValueType<T> end)
    {
        return ContainedRange (begin, end, Private_::ToRangeOpenness_ (TRAITS::kLowerBoundOpenness, TRAITS::kUpperBoundOpenness));
    }
    template <IRangeable T, RangeSupport::ITraits<T> TRAITS>
    constexpr Range<T, TRAITS> Range<T, TRAITS>::FullRange (RangeOpenness openness)
    {
        return Range{TraitsType::kLowerBound, TraitsType::kUpperBound, openness};
    }
    template <IRangeable T, RangeSupport::ITraits<T> TRAITS>
    constexpr Range<T, TRAITS> Range<T, TRAITS>::FullRange ()
    {
        return Range{TraitsType::kLowerBound, TraitsType::kUpperBound, TraitsType::kLowerBoundOpenness, TraitsType::kUpperBoundOpenness};
    }
    template <IRangeable T, RangeSupport::ITraits<T> TRAITS>
    constexpr bool Range<T, TRAITS>::empty () const
    {
        if (fBegin_ > fEnd_) {
            // internal hack done in Range::Range() - empty range - otherwise not possible to create this situation
            return true;
        }
        else if (fBegin_ == fEnd_) {
            return fBeginOpenness_ == Openness::eOpen and fEndOpenness_ == Openness::eOpen;
        }
        return false;
    }
    template <IRangeable T, RangeSupport::ITraits<T> TRAITS>
    constexpr Range<T, TRAITS>::operator bool () const
    {
        return not empty ();
    }
    template <IRangeable T, RangeSupport::ITraits<T> TRAITS>
    constexpr typename Range<T, TRAITS>::UnsignedDifferenceType Range<T, TRAITS>::GetDistanceSpanned () const
    {
        if (empty ()) [[unlikely]] {
            return static_cast<UnsignedDifferenceType> (0);
        }
        return static_cast<UnsignedDifferenceType> (TraitsType::Difference (fBegin_, fEnd_));
    }
    template <IRangeable T, RangeSupport::ITraits<T> TRAITS>
    constexpr T Range<T, TRAITS>::GetMidpoint () const
    {
        Require (not empty ());
        return GetLowerBound () + GetDistanceSpanned () / 2;
    }
    template <IRangeable T, RangeSupport::ITraits<T> TRAITS>
    constexpr T Range<T, TRAITS>::Pin (T v) const
        requires RangeSupport::IAdvanceAndRetreatable<TRAITS, T>
    {
        return Clamp (v);
    }
    template <IRangeable T, RangeSupport::ITraits<T> TRAITS>
    constexpr T Range<T, TRAITS>::Clamp (T v) const
        requires RangeSupport::IAdvanceAndRetreatable<TRAITS, T>
    {
        Require (not empty ());
        Assert (fBegin_ != fEnd_ or (fBeginOpenness_ == Openness::eClosed and fEndOpenness_ == Openness::eClosed));
        if (v < fBegin_ or (v == fBegin_ and fBeginOpenness_ == Openness::eOpen)) {
            // must advance
            T tmp{fBeginOpenness_ == Openness::eClosed ? fBegin_ : TraitsType::GetNext (fBegin_)};
            Require (Contains (tmp));
            return tmp;
        }
        else if (v > fEnd_ or (v == fEnd_ and fEndOpenness_ == Openness::eOpen)) {
            // must retreat
            T tmp{fEndOpenness_ == Openness::eClosed ? fEnd_ : TraitsType::GetPrevious (fEnd_)};
            Require (Contains (tmp));
            return tmp;
        }
        return v;
    }
    template <IRangeable T, RangeSupport::ITraits<T> TRAITS>
    constexpr bool Range<T, TRAITS>::Contains (Common::ArgByValueType<T> r) const
    {
        if (empty ()) {
            return false;
        }
        if (fBegin_ < r and r < fEnd_) {
            return true;
        }
        if (fBeginOpenness_ == Openness::eClosed and r == fBegin_) {
            return true;
        }
        if (fEndOpenness_ == Openness::eClosed and r == fEnd_) {
            return true;
        }
        return false;
    }
    template <IRangeable T, RangeSupport::ITraits<T> TRAITS>
    constexpr bool Range<T, TRAITS>::Contains (const Range& containee) const
    {
        /*
         *  First, ANY empty set is contained in any other set: \forall A: \emptyset  \subseteq A
         */
        if (containee.empty ()) {
            return true; // \forall A: \emptyset  \subseteq A
        }
        /*
         *  Roughly, a non-empty range is contained in a range iff both ends are contained - but we need to take care of openness
         *  edge conditions.
         * 
         *  if BOTH container and containee are open, the container wont CONTAIN the lower bound of the containee if the lower bounds are equal
         * 
         *  Check lower bound and upper bound separately.
         */
        switch (containee.GetLowerBoundOpenness ()) {
            case Openness::eClosed:
                if (not Contains (containee.GetLowerBound ())) {
                    return false;
                }
                [[fallthrough]];
            case Openness::eOpen:
                if (containee.GetLowerBound () < GetLowerBound ()) {
                    return false;
                }
                break;
        }
        switch (containee.GetUpperBoundOpenness ()) {
            case Openness::eClosed:
                if (not Contains (containee.GetUpperBound ())) {
                    return false;
                }
                [[fallthrough]];
            case Openness::eOpen:
                if (containee.GetUpperBound () > GetUpperBound ()) {
                    return false;
                }
        }
        return true;
    }
    template <IRangeable T, RangeSupport::ITraits<T> TRAITS>
    constexpr Range<T, TRAITS> Range<T, TRAITS>::Closure () const
    {
        Require (not empty ());
        return Range{GetLowerBound (), GetUpperBound (), Openness::eClosed, Openness::eClosed};
    }
    template <IRangeable T, RangeSupport::ITraits<T> TRAITS>
    template <typename T2, typename TRAITS2>
    constexpr bool Range<T, TRAITS>::Intersects (const Range<T2, TRAITS2>& rhs) const
    {
#if 0
            // For SOME cases - if we can check if constexpr/if consteval - we maybe able to use the simpler
            T mn = min (fEnd, rhs.fEnd);
            T mx = max (fBegin, rhs.fBegin);
            int cmp = mx - min;
            if (cmp == 0) {
              return rhs.GetUpperBoundOpenness () == eOpen or GetLowerBoundOpenness () == Openness::eClosed;
            }
            return cmp > 0;
            if consteval (I know this is closed) {
            .... do optimized case;
            }
            ...
            bools as numbers
            Range::Intersects
#endif
        [[maybe_unused]] auto oldCode = [this] (const Range<T2, TRAITS2>& rhs) {
            if (empty () or rhs.empty ()) {
                return false;
            }
            T l = max (fBegin_, rhs.GetLowerBound ());
            T r = min (fEnd_, rhs.GetUpperBound ());
            if (l < r) {
                return true;
            }
            else if (l == r) {
                // must check if the end that has 'l' for each Range that that end is closed. Contains()
                // is a shortcut for that
                return Contains (l) and rhs.Contains (l);
            }
            else {
                return false;
            }
        };
        /*
         *                         |               this              |
         *  | A |                | B |             | C |           | D |           | E |
         *  | G                    |                                 |   H   |
         *  |                                        F                                 |
         */
        // note: GetLowerBound () and GetUpperBound () do assert !empty (), so must access fBegin/fEnd directly
        // since probably more efficient to check past end cases before checking empty cases
        if (rhs.fEnd_ < fBegin_) {
            Assert (oldCode (rhs) == false);
            return false; // the entirety of rhs is strictly BEFORE lhs (see case A)
        }
        if (rhs.fBegin_ > fEnd_) {
            Assert (oldCode (rhs) == false);
            return false; // the entirety of rhs is strictly AFTER lhs (see case E)
        }
        if (empty () or rhs.empty ()) {
            Assert (oldCode (rhs) == false);
            return false; // if either side is empty, clearly they cannot share any points
        }
        if (rhs.fEnd_ == fBegin_) {
            Assert (oldCode (rhs) == (rhs.GetUpperBoundOpenness () == Openness::eClosed and GetLowerBoundOpenness () == Openness::eClosed));
            // if they intersect at a point, both side must be closed (contain that point) - (see case G)
            return rhs.GetUpperBoundOpenness () == Openness::eClosed and GetLowerBoundOpenness () == Openness::eClosed;
        }
        if (rhs.fBegin_ == fEnd_) {
            Assert (oldCode (rhs) == (rhs.GetLowerBoundOpenness () == Openness::eClosed and GetUpperBoundOpenness () == Openness::eClosed));
            // if they intersect at a point, both side must be closed (contain that point) - (see case H)
            return rhs.GetLowerBoundOpenness () == Openness::eClosed and GetUpperBoundOpenness () == Openness::eClosed;
        }
        Assert (oldCode (rhs) == true);
        return true; // see cases B, C, D, and F - they all intersect
    }
    template <IRangeable T, RangeSupport::ITraits<T> TRAITS>
    constexpr Range<T, TRAITS> Range<T, TRAITS>::Intersection (const Range& rhs) const
    {
        if (empty () or rhs.empty ()) {
            return Range{};
        }
        T l = max (fBegin_, rhs.fBegin_);
        T r = min (fEnd_, rhs.fEnd_);
        if (l <= r) {
            // lhs/rhs ends are closed iff BOTH lhs/rhs contains that point
            Openness lhsO = Contains (l) and rhs.Contains (l) ? Openness::eClosed : Openness::eOpen;
            Openness rhsO = Contains (r) and rhs.Contains (r) ? Openness::eClosed : Openness::eOpen;
            if (l != r or (lhsO == Openness::eClosed and rhsO == Openness::eClosed)) {
                return Range{l, r, lhsO, rhsO};
            }
        }
        return Range{};
    }
    template <IRangeable T, RangeSupport::ITraits<T> TRAITS>
    inline auto Range<T, TRAITS>::Union (const Range& rhs) const
    {
        return DisjointRange<T, Range>{{*this, rhs}};
    }
    template <IRangeable T, RangeSupport::ITraits<T> TRAITS>
    constexpr Range<T, TRAITS> Range<T, TRAITS>::UnionBounds (const Range& rhs) const
    {
        if (empty ()) {
            return rhs;
        }
        if (rhs.empty ()) {
            return *this;
        }
        T     l = min (GetLowerBound (), rhs.GetLowerBound ());
        T     r = max (GetUpperBound (), rhs.GetUpperBound ());
        Range result;
        if (l <= r) {
            // each end is closed where either range contains that point
            Openness lhsO = Contains (l) or rhs.Contains (l) ? Openness::eClosed : Openness::eOpen;
            Openness rhsO = Contains (r) or rhs.Contains (r) ? Openness::eClosed : Openness::eOpen;
            result        = Range{l, r, lhsO, rhsO};
        }
        Ensure (result.Contains (l) == (Contains (l) or rhs.Contains (l)));
        Ensure (result.Contains (r) == (Contains (r) or rhs.Contains (r)));
        Ensure (result.GetLowerBound () <= GetLowerBound ());
        Ensure (result.GetLowerBound () <= GetUpperBound ());
        Ensure (result.GetLowerBound () <= rhs.GetLowerBound ());
        Ensure (result.GetLowerBound () <= rhs.GetUpperBound ());
        Ensure (result.GetUpperBound () >= GetLowerBound ());
        Ensure (result.GetUpperBound () >= GetUpperBound ());
        Ensure (result.GetUpperBound () >= rhs.GetLowerBound ());
        Ensure (result.GetUpperBound () >= rhs.GetUpperBound ());
        return result;
    }
    template <IRangeable T, RangeSupport::ITraits<T> TRAITS>
    constexpr auto Range<T, TRAITS>::Extend (Common::ArgByValueType<T> value) const -> Range
    {
        if (empty ()) {
            return Range{value, value, Openness::eClosed, Openness::eClosed};
        }
        if (value < GetLowerBound ()) {
            return Range{value, GetUpperBound (), Openness::eClosed, GetUpperBoundOpenness ()};
        }
        if (GetUpperBound () < value) {
            return Range{GetLowerBound (), value, GetLowerBoundOpenness (), Openness::eClosed};
        }
        return *this;
    }
    template <IRangeable T, RangeSupport::ITraits<T> TRAITS>
    constexpr T Range<T, TRAITS>::GetLowerBound () const
    {
        Require (not empty ());
        return fBegin_;
    }
    template <IRangeable T, RangeSupport::ITraits<T> TRAITS>
    constexpr Openness Range<T, TRAITS>::GetLowerBoundOpenness () const
    {
        return fBeginOpenness_;
    }
    template <IRangeable T, RangeSupport::ITraits<T> TRAITS>
    constexpr T Range<T, TRAITS>::GetUpperBound () const
    {
        Require (not empty ());
        return fEnd_;
    }
    template <IRangeable T, RangeSupport::ITraits<T> TRAITS>
    constexpr Openness Range<T, TRAITS>::GetUpperBoundOpenness () const
    {
        return fEndOpenness_;
    }
    template <IRangeable T, RangeSupport::ITraits<T> TRAITS>
    constexpr RangeOpenness Range<T, TRAITS>::GetOpenness () const
    {
        return Private_::ToRangeOpenness_ (fBeginOpenness_, fEndOpenness_);
    }
    template <IRangeable T, RangeSupport::ITraits<T> TRAITS>
    constexpr auto Range<T, TRAITS>::Offset (SignedDifferenceType o) const -> Range
    {
        Require (not empty ());
        return Range{static_cast<T> (GetLowerBound () + o), static_cast<T> (GetUpperBound () + o), GetLowerBoundOpenness (), GetUpperBoundOpenness ()};
    }
    template <IRangeable T, RangeSupport::ITraits<T> TRAITS>
    constexpr auto Range<T, TRAITS>::Times (T o) const -> Range
    {
        Require (not empty ());
        return Range{static_cast<T> (GetLowerBound () * o), static_cast<T> (GetUpperBound () * o), GetLowerBoundOpenness (), GetUpperBoundOpenness ()};
    }
    template <IRangeable T, RangeSupport::ITraits<T> TRAITS>
    Characters::String Range<T, TRAITS>::ToString (const function<Characters::String (const T&)>& eltToString) const
    {
        Characters::StringBuilder out;
        if (empty ()) {
            out << "{}"sv;
        }
        else if (GetLowerBound () == GetUpperBound ()) {
            // if single point, open and closed must be same (or always must be closed?)
            out << "["sv << eltToString (GetLowerBound ()) << "]"sv;
        }
        else {
            out << ((GetLowerBoundOpenness () == Openness::eClosed) ? "["sv : "("sv);
            if (GetLowerBound () != TRAITS::kLowerBound) {
                out << eltToString (GetLowerBound ());
            }
            out << " ... "sv;
            if (GetUpperBound () != TRAITS::kUpperBound) {
                out << eltToString (GetUpperBound ());
            }
            out << ((GetUpperBoundOpenness () == Openness::eClosed) ? "]"sv : ")"sv);
        }
        return out.str ();
    }
    template <IRangeable T, RangeSupport::ITraits<T> TRAITS>
    constexpr bool Range<T, TRAITS>::operator== (const Range& rhs) const
    {
        if (empty ()) {
            return rhs.empty ();
        }
        return GetLowerBound () == rhs.GetLowerBound () and GetUpperBound () == rhs.GetUpperBound () and
               GetLowerBoundOpenness () == rhs.GetLowerBoundOpenness () and GetUpperBoundOpenness () == rhs.GetUpperBoundOpenness ();
    }
    template <IRangeable T, RangeSupport::ITraits<T> TRAITS>
    constexpr partial_ordering Range<T, TRAITS>::operator<=> (const Range& rhs) const
    {
        /*
         *  |    this   |  
         *                   | rhs |
         */
        if (GetUpperBoundOpenness () == eClosed and rhs.GetLowerBoundOpenness () == eClosed) {
            if (GetUpperBound () < rhs.GetLowerBound ()) {
                return partial_ordering::less;
            }
        }
        else {
            if (GetUpperBound () <= rhs.GetLowerBound ()) {
                return partial_ordering::less;
            }
        }
        /*
         *                          |    this   |  
         *         | rhs |
         */
        if (GetLowerBoundOpenness () == eClosed and rhs.GetLowerBoundOpenness () == eClosed) {
            if (GetLowerBound () > rhs.GetUpperBound ()) {
                return partial_ordering::greater;
            }
        }
        else {
            if (GetLowerBound () >= rhs.GetUpperBound ()) {
                return partial_ordering::greater;
            }
        }
        if (*this == rhs) {
            return partial_ordering::equivalent;
        }
        /*
         *      |    this   |  
         *         | rhs |
         *  or
         *      |    this       |  
         *               | rhs |
         *  etc...
         */
        return partial_ordering::unordered;
    }

    /*
     ********************************************************************************
     *************************** Range<T,TRAITS> Operators **************************
     ********************************************************************************
     */

    template <IRangeable T, RangeSupport::ITraits<T> TRAITS>
    constexpr Range<T, TRAITS> operator+ (const T& lhs, const Range<T, TRAITS>& rhs)
    {
        return rhs.Offset (lhs);
    }
    template <IRangeable T, RangeSupport::ITraits<T> TRAITS>
    constexpr Range<T, TRAITS> operator+ (const Range<T, TRAITS>& lhs, const T& rhs)
    {
        return lhs.Offset (rhs);
    }
    template <IRangeable T, RangeSupport::ITraits<T> TRAITS>
    inline auto operator+ (const Range<T, TRAITS>& lhs, const Range<T, TRAITS>& rhs)
    {
        return lhs.Union (rhs);
    }

    template <IRangeable T, RangeSupport::ITraits<T> TRAITS>
    constexpr Range<T, TRAITS> operator* (const T& lhs, const Range<T, TRAITS>& rhs)
    {
        return rhs.Times (lhs);
    }
    template <IRangeable T, RangeSupport::ITraits<T> TRAITS>
    constexpr Range<T, TRAITS> operator* (const Range<T, TRAITS>& lhs, const T& rhs)
    {
        return lhs.Times (rhs);
    }

    template <IRangeable T, RangeSupport::ITraits<T> TRAITS>
    constexpr Range<T, TRAITS> operator^ (const Range<T, TRAITS>& lhs, const Range<T, TRAITS>& rhs)
    {
        return lhs.Intersection (rhs);
    }

}

namespace Stroika::Foundation::Traversal {

    /*
     ********************************************************************************
     ***************************** DEPRECATED BELOW *********************************
     ********************************************************************************
     */

    namespace RangeTraits {
        template <typename DIFFERENCE_TYPE, typename UNSIGNED_DIFFERENCE_TYPE = Common::UnsignedOfIf<DIFFERENCE_TYPE>>
        using ExplicitDifferenceTypes [[deprecated ("Since Stroika v3.0d26 - use RangeSupport::ExplicitDifferenceTypes")]] =
            RangeSupport::ExplicitDifferenceTypes<DIFFERENCE_TYPE, UNSIGNED_DIFFERENCE_TYPE>;
        template <typename T>
        using DefaultDifferenceTypes [[deprecated ("Since Stroika v3.0d26 - use RangeSupport::DefaultDifferenceTypes")]] =
            RangeSupport::DefaultDifferenceTypes<T>;
        template <Openness LOWER_BOUND, Openness UPPER_BOUND>
        using ExplicitOpenness [[deprecated ("Since Stroika v3.0d26 - use RangeSupport::ExplicitOpenness")]] =
            RangeSupport::ExplicitOpenness<Private_::ToRangeOpenness_ (LOWER_BOUND, UPPER_BOUND)>;
        template <typename T>
        using DefaultOpenness [[deprecated ("Since Stroika v3.0d26 - use RangeSupport::DefaultOpenness")]] = RangeSupport::DefaultOpenness<T>;
        template <typename T, T MIN, T MAX>
        using ExplicitBounds [[deprecated ("Since Stroika v3.0d26 - use RangeSupport::ExplicitBounds")]] =
            RangeSupport::ExplicitBounds<T, MIN, MAX>;
        template <typename T>
        using DefaultBounds [[deprecated ("Since Stroika v3.0d26 - use RangeSupport::DefaultBounds")]] = RangeSupport::DefaultBounds<T>;
        template <typename T, typename OPENNESS = RangeSupport::DefaultOpenness<T>, typename DIFF_TYPE = RangeSupport::DefaultDifferenceTypes<T>>
        using ExplicitOpennessAndDifferenceType
            [[deprecated ("Since Stroika v3.0d26 - use RangeSupport::ExplicitOpennessAndDifferenceType")]] =
                RangeSupport::ExplicitOpennessAndDifferenceType<T, OPENNESS, DIFF_TYPE>;
        template <typename T, typename OPENNESS = RangeSupport::DefaultOpenness<T>, typename BOUNDS = RangeSupport::DefaultBounds<T>,
                  typename DIFF_TYPE = RangeSupport::DefaultDifferenceTypes<T>>
        using Explicit [[deprecated ("Since Stroika v3.0d26 - use RangeSupport::ExplicitTraits")]] =
            RangeSupport::ExplicitTraits<T, OPENNESS, BOUNDS, DIFF_TYPE>;
        template <typename T>
        using Default_Integral [[deprecated ("Since Stroika v3.0d26 - use RangeSupport::Default_Integral")]] = RangeSupport::Default_Integral<T>;
        template <typename T>
        using Default_Enum [[deprecated ("Since Stroika v3.0d26 - use RangeSupport::Default_Enum")]] = RangeSupport::Default_Enum<T>;
        template <typename T>
        using Default_Arithmetic [[deprecated ("Since Stroika v3.0d26 - use RangeSupport::Default_Arithmetic")]] =
            RangeSupport::Default_Arithmetic<T>;
        template <typename T>
        using Default [[deprecated ("Since Stroika v3.0d26 - use RangeSupport::DefaultTraits")]] = RangeSupport::DefaultTraits<T>;
    }
    // DEPRECATED since Stroika v3.0d26 - use RangeSupport::ITraits (a concept cannot be marked [[deprecated]], so this one does not warn)
    template <typename TRAITS, typename T>
    concept IRangeableTraits = RangeSupport::ITraits<TRAITS, T>;
    // DEPRECATED since Stroika v3.0d26 - use RangeSupport::IAdvanceAndRetreatable (a concept cannot be marked [[deprecated]], so this one does not warn)
    template <typename TRAITS, typename T>
    concept IAdvanceAndRetreatable = RangeSupport::IAdvanceAndRetreatable<TRAITS, T>;

}
