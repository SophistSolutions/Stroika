/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */

namespace Stroika::Foundation::Traversal {

    namespace Private_ {
        // True if a lies wholly before b, with a value between them that neither holds - so the two are not one range: [1, 2)
        // and (2, 3] (2 is in neither) - but not [1, 2) and [2, 3], nor closed integer ranges [1, 2] and [3, 4]
        template <typename RANGE_TYPE>
        constexpr bool ApartBefore_ (const RANGE_TYPE& a, const RANGE_TYPE& b)
        {
            if (a.GetUpperBound () == b.GetLowerBound ()) {
                return a.GetUpperBoundOpenness () == Openness::eOpen and b.GetLowerBoundOpenness () == Openness::eOpen;
            }
            if (a.GetUpperBound () < b.GetLowerBound ()) {
                // a value between them, unless both ends are closed and b's lower bound is the value right after a's upper
                return a.GetUpperBoundOpenness () == Openness::eOpen or b.GetLowerBoundOpenness () == Openness::eOpen or
                       RANGE_TYPE::TraitsType::GetNext (a.GetUpperBound ()) != b.GetLowerBound ();
            }
            return false;
        }
        // The one range holding a, b and all between (as ApartBefore_ says neither is apart from the other): each end that of
        // the range reaching further there - closed where both reach as far and either is closed
        template <typename RANGE_TYPE>
        constexpr RANGE_TYPE Join_ (const RANGE_TYPE& a, const RANGE_TYPE& b)
        {
            using T       = typename RANGE_TYPE::value_type;
            auto furthest = [] (const T& aEnd, Openness aOpenness, const T& bEnd, Openness bOpenness, bool lower) -> pair<T, Openness> {
                if (aEnd == bEnd) {
                    return {aEnd, aOpenness == Openness::eClosed or bOpenness == Openness::eClosed ? Openness::eClosed : Openness::eOpen};
                }
                return (aEnd < bEnd) == lower ? make_pair (aEnd, aOpenness) : make_pair (bEnd, bOpenness);
            };
            auto [lowerEnd, lowerOpenness] =
                furthest (a.GetLowerBound (), a.GetLowerBoundOpenness (), b.GetLowerBound (), b.GetLowerBoundOpenness (), true);
            auto [upperEnd, upperOpenness] =
                furthest (a.GetUpperBound (), a.GetUpperBoundOpenness (), b.GetUpperBound (), b.GetUpperBoundOpenness (), false);
            if constexpr (constructible_from<RANGE_TYPE, T, T, Openness, Openness>) {
                return RANGE_TYPE{lowerEnd, upperEnd, lowerOpenness, upperOpenness};
            }
            else {
                return RANGE_TYPE{lowerEnd, upperEnd}; // a DiscreteRange: closed, as a and b are
            }
        }
    }

    /*
     ********************************************************************************
     ********************** DisjointRange<T, RANGE_TYPE> ****************************
     ********************************************************************************
     */

    template <IRangeable T, IRange RANGE_TYPE>
    DisjointRange<T, RANGE_TYPE>::DisjointRange (const RangeType& from)
    {
        MergeIn_ (from);
    }
    template <IRangeable T, IRange RANGE_TYPE>
    inline DisjointRange<T, RANGE_TYPE>::DisjointRange (const initializer_list<RangeType>& from)
        : DisjointRange{begin (from), end (from)}
    {
    }
    template <IRangeable T, IRange RANGE_TYPE>
    template <typename CONTAINER_OF_RANGE_OF_T>
    inline DisjointRange<T, RANGE_TYPE>::DisjointRange (const CONTAINER_OF_RANGE_OF_T& from)
        : DisjointRange{begin (from), end (from)}
    {
    }
    template <IRangeable T, IRange RANGE_TYPE>
    template <typename COPY_FROM_ITERATOR_OF_RANGE_OF_T, sentinel_for<remove_cvref_t<COPY_FROM_ITERATOR_OF_RANGE_OF_T>> COPY_FROM_ITERATOR_OF_RANGE_OF_T2>
    DisjointRange<T, RANGE_TYPE>::DisjointRange (COPY_FROM_ITERATOR_OF_RANGE_OF_T&& start, COPY_FROM_ITERATOR_OF_RANGE_OF_T2&& end)
    {
        for (auto i = forward<COPY_FROM_ITERATOR_OF_RANGE_OF_T> (start); i != forward<COPY_FROM_ITERATOR_OF_RANGE_OF_T2> (end); ++i) {
            MergeIn_ (*i);
        }
        if constexpr (qStroika_Foundation_Debug_AssertionsChecked) {
            for (auto i = fSubRanges_.begin (); i != fSubRanges_.end (); ++i) {
                if (i + 1 != fSubRanges_.end ()) {
                    Ensure (i->GetUpperBound () <= (i + 1)->GetLowerBound ());
                }
            }
        }
    }
    template <IRangeable T, IRange RANGE_TYPE>
    inline auto DisjointRange<T, RANGE_TYPE>::SubRanges () const -> Containers::Sequence<RangeType>
    {
        return fSubRanges_;
    }
    template <IRangeable T, IRange RANGE_TYPE>
    DisjointRange<T, RANGE_TYPE> DisjointRange<T, RANGE_TYPE>::FullRange ()
    {
        // every value, its bounds included - a DiscreteRange's FullRange () is closed
        if constexpr (requires { RangeType::FullRange (RangeOpenness::eFullyClosed); }) {
            return DisjointRange<RangeType>{RangeType::FullRange (RangeOpenness::eFullyClosed)};
        }
        else {
            return DisjointRange<RangeType>{RangeType::FullRange ()};
        }
    }
    template <IRangeable T, IRange RANGE_TYPE>
    inline bool DisjointRange<T, RANGE_TYPE>::empty () const
    {
        return fSubRanges_.empty ();
    }
    template <IRangeable T, IRange RANGE_TYPE>
    inline void DisjointRange<T, RANGE_TYPE>::clear ()
    {
        fSubRanges_.clear ();
    }
    template <IRangeable T, IRange RANGE_TYPE>
    bool DisjointRange<T, RANGE_TYPE>::Contains (value_type elt) const
    {
        return static_cast<bool> (fSubRanges_.Find ([&elt] (const RangeType& r) { return r.Contains (elt); }));
    }
    template <IRangeable T, IRange RANGE_TYPE>
    bool DisjointRange<T, RANGE_TYPE>::Contains (const RangeType& rhs) const
    {
        // @todo could be more efficient
        DisjointRange<T, RANGE_TYPE>     intersection = Intersection (rhs);
        Containers::Sequence<RANGE_TYPE> sr{intersection.SubRanges ()};
        return sr.size () == 1 and sr[0] == rhs;
    }
    template <IRangeable T, IRange RANGE_TYPE>
    RANGE_TYPE DisjointRange<T, RANGE_TYPE>::GetBounds () const
    {
        // NOTE: this code counts on the fact that the subranges are ORDERED
        size_t n = fSubRanges_.size ();
        switch (n) {
            case 0:
                return RangeType{};
            case 1:
                return fSubRanges_[0];
            default:
                // the first subrange's lower end and the last's upper, each with its own openness - a DiscreteRange (no such
                // constructor) is closed at both
                if constexpr (constructible_from<RangeType, T, T, Openness, Openness>) {
                    return RangeType{fSubRanges_[0].GetLowerBound (), fSubRanges_.Last ()->GetUpperBound (),
                                     fSubRanges_[0].GetLowerBoundOpenness (), fSubRanges_.Last ()->GetUpperBoundOpenness ()};
                }
                else {
                    return RangeType{fSubRanges_[0].GetLowerBound (), fSubRanges_.Last ()->GetUpperBound ()};
                }
        }
    }
    template <IRangeable T, IRange RANGE_TYPE>
    RANGE_TYPE DisjointRange<T, RANGE_TYPE>::Closure () const
    {
        if (fSubRanges_.empty ()) {
            return RangeType{};
        }
        RangeType bounds = GetBounds ();
        if constexpr (constructible_from<RangeType, T, T, Openness, Openness>) {
            return RangeType{bounds.GetLowerBound (), bounds.GetUpperBound (), Openness::eClosed, Openness::eClosed};
        }
        else {
            return bounds; // a DiscreteRange is closed already
        }
    }
    template <IRangeable T, IRange RANGE_TYPE>
    inline bool DisjointRange<T, RANGE_TYPE>::Intersects (const RangeType& rhs) const
    {
        // @todo could do more efficiently
        return not Intersection (rhs).empty ();
    }
    template <IRangeable T, IRange RANGE_TYPE>
    inline bool DisjointRange<T, RANGE_TYPE>::Intersects (const DisjointRange& rhs) const
    {
        // @todo could do more efficiently
        return not Intersection (rhs).empty ();
    }
    template <IRangeable T, IRange RANGE_TYPE>
    auto DisjointRange<T, RANGE_TYPE>::Intersection (const RangeType& rhs) const -> DisjointRange
    {
        // @todo could do more efficiently
        return Intersection (DisjointRange{rhs});
    }
    template <IRangeable T, IRange RANGE_TYPE>
    auto DisjointRange<T, RANGE_TYPE>::Intersection (const DisjointRange& rhs) const -> DisjointRange
    {
        // @todo could do more efficiently
        Containers::Sequence<RangeType> disjointRanges{};
        for (const RangeType& rri : rhs.SubRanges ()) {
            for (const RangeType& mySR : this->SubRanges ()) {
                RangeType intersectedSubPart = rri ^ mySR;
                if (not intersectedSubPart.empty ()) {
                    disjointRanges.Append (intersectedSubPart);
                }
            }
        }
        return DisjointRange{disjointRanges};
    }
    template <IRangeable T, IRange RANGE_TYPE>
    auto DisjointRange<T, RANGE_TYPE>::Union (const DisjointRange& rhs) const -> DisjointRange
    {
        // @todo could do more efficiently
        Containers::Sequence<RangeType> disjointRanges{};
        for (const RangeType& rri : rhs.SubRanges ()) {
            for (const RangeType& mySR : this->SubRanges ()) {
                RangeType sp = rri + mySR;
                disjointRanges.Append (sp);
            }
        }
        return DisjointRange{disjointRanges};
    }
    template <IRangeable T, IRange RANGE_TYPE>
    auto DisjointRange<T, RANGE_TYPE>::UnionBounds (const DisjointRange& rhs) const -> RangeType
    {
        // @todo could do more efficiently (since 1-dimensional and subranges ordered, just need to min (lhs of each)
        // and max (rhs of each (and grab closedness of edge captured)
        return Union (rhs).GetBounds ();
    }
    template <IRangeable T, IRange RANGE_TYPE>
    Characters::String DisjointRange<T, RANGE_TYPE>::ToString (const function<Characters::String (T)>& elt2String) const
    {
        Characters::StringBuilder out;
        out << "["sv;
        for (const RangeType& rri : SubRanges ()) {
            out << rri.ToString (elt2String);
        }
        out << "]"sv;
        return out.str ();
    }
    template <IRangeable T, IRange RANGE_TYPE>
    void DisjointRange<T, RANGE_TYPE>::MergeIn_ (const RangeType& r)
    {
        AssertInternalRepValid_ ();
        if (not r.empty ()) {
            // the subranges wholly before r stay, then r joined with each it overlaps or touches, then those wholly after it
            Containers::Sequence<RangeType> subRanges;
            RangeType                       joined       = r;
            bool                            joinedPlaced = false;
            for (const RangeType& s : fSubRanges_) {
                if (Private_::ApartBefore_ (s, joined)) {
                    subRanges += s;
                }
                else if (Private_::ApartBefore_ (joined, s)) {
                    if (not joinedPlaced) {
                        subRanges += joined;
                        joinedPlaced = true;
                    }
                    subRanges += s;
                }
                else {
                    joined = Private_::Join_ (joined, s);
                }
            }
            if (not joinedPlaced) {
                subRanges += joined;
            }
            fSubRanges_ = subRanges;
        }
        AssertInternalRepValid_ ();
        //Ensure (Contains (r); NYI so do below tmphack alternative
        Ensure (r.GetLowerBoundOpenness () == Openness::eOpen or Contains (r.GetLowerBound ()));
        Ensure (r.GetUpperBoundOpenness () == Openness::eOpen or Contains (r.GetUpperBound ()));
        Ensure (GetBounds ().Contains (r));
    }
    template <IRangeable T, IRange RANGE_TYPE>
    inline void DisjointRange<T, RANGE_TYPE>::AssertInternalRepValid_ () const
    {
        if constexpr (qStroika_Foundation_Debug_AssertionsChecked) {
            optional<RangeType> lastRangeSeenSoFar;
            for (const RangeType& r : fSubRanges_) {
                Assert (not r.empty ());
                if (lastRangeSeenSoFar) {
                    Assert (Private_::ApartBefore_ (*lastRangeSeenSoFar, r)); // in order, and apart - else MergeIn_ joins them
                }
                lastRangeSeenSoFar = r;
            }
        }
    }
    template <IRangeable T, IRange RANGE_TYPE>
    constexpr bool DisjointRange<T, RANGE_TYPE>::operator== (const DisjointRange& rhs) const
    {
        return SubRanges () == rhs.SubRanges ();
    }

    /*
     ********************************************************************************
     ***************** DisjointRange<T, RANGE_TYPE> Operators ***********************
     ********************************************************************************
     */

    template <IRangeable T, IRange RANGE_TYPE>
    inline DisjointRange<T, RANGE_TYPE> operator+ (const DisjointRange<T, RANGE_TYPE>& lhs, const DisjointRange<T, RANGE_TYPE>& rhs)
    {
        return lhs.Union (rhs);
    }
    template <IRangeable T, IRange RANGE_TYPE>
    inline DisjointRange<T, RANGE_TYPE> operator^ (const DisjointRange<T, RANGE_TYPE>& lhs, const DisjointRange<T, RANGE_TYPE>& rhs)
    {
        return lhs.Intersection (rhs);
    }

}
