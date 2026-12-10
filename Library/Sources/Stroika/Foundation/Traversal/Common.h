/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#ifndef _Stroika_Foundation_Traversal_Common_h_
#define _Stroika_Foundation_Traversal_Common_h_ 1

#include "Stroika/Foundation/StroikaPreComp.h"

#include "Stroika/Foundation/Common/Enumeration.h"

/**
 *  \file
 *
 *  \note Code-Status:  <a href="Code-Status.md#Beta">Beta</a>
 */

namespace Stroika::Foundation::Traversal {

    /**
     *  Openness is used to define whether an end of a range is open or closed. Open means
     *  not containing the endpoint, and closed means containing the endpoint.
     * 
     *  \note   no support for the concepts of open and closed or neither open nor closed
     */
    enum class Openness {
        eOpen,
        eClosed,
    };
    constexpr Common::EnumBounds<Openness> EnumBoundsOf (Openness)
    {
        return {Openness::eOpen, Openness::eClosed};
    }
    Common::StroikaNaming EnumNamingRule (Openness); // beside the enum, so its names are the same in every translation unit
    using Openness::eClosed;
    using Openness::eOpen;

    /**
     *  \brief The Openness of both ends of a range, in one value: eClosedOpen is [a, b) - its lower end closed, its upper open
     *
     *  Range's constructors take one in place of two Openness values, and Range::GetOpenness () returns one.
     */
    enum class RangeOpenness {
        eFullyClosed, ///< [a, b]: both ends in the range
        eClosedOpen,  ///< [a, b): the lower end in the range, the upper not - so back-to-back ranges partition
        eOpenClosed,  ///< (a, b]: the upper end in the range, the lower not
        eFullyOpen,   ///< (a, b): neither end in the range
    };
    constexpr Common::EnumBounds<RangeOpenness> EnumBoundsOf (RangeOpenness)
    {
        return {RangeOpenness::eFullyClosed, RangeOpenness::eFullyOpen};
    }
    // its names are interval notation - "[]", "[)", "(]", "()" - as ToString and ObjectVariantMapper write a RangeOpenness
    constexpr Common::EnumNameText EnumeratorName (RangeOpenness o, Common::EnumNameText byRule)
    {
        switch (o) {
            case RangeOpenness::eFullyClosed:
                return Common::EnumNameText{"[]"};
            case RangeOpenness::eClosedOpen:
                return Common::EnumNameText{"[)"};
            case RangeOpenness::eOpenClosed:
                return Common::EnumNameText{"(]"};
            case RangeOpenness::eFullyOpen:
                return Common::EnumNameText{"()"};
        }
        return byRule;
    }
    using RangeOpenness::eClosedOpen;
    using RangeOpenness::eFullyClosed;
    using RangeOpenness::eFullyOpen;
    using RangeOpenness::eOpenClosed;

    namespace Private_ {
        constexpr Openness LowerBoundOpenness_ (RangeOpenness o)
        {
            return o == RangeOpenness::eFullyClosed or o == RangeOpenness::eClosedOpen ? Openness::eClosed : Openness::eOpen;
        }
        constexpr Openness UpperBoundOpenness_ (RangeOpenness o)
        {
            return o == RangeOpenness::eFullyClosed or o == RangeOpenness::eOpenClosed ? Openness::eClosed : Openness::eOpen;
        }
        constexpr RangeOpenness ToRangeOpenness_ (Openness lower, Openness upper)
        {
            if (lower == Openness::eClosed) {
                return upper == Openness::eClosed ? RangeOpenness::eFullyClosed : RangeOpenness::eClosedOpen;
            }
            return upper == Openness::eClosed ? RangeOpenness::eOpenClosed : RangeOpenness::eFullyOpen;
        }
    }

}

/*
 ********************************************************************************
 ***************************** Implementation Details ***************************
 ********************************************************************************
 */
#include "Common.inl"

#endif /*_Stroika_Foundation_Traversal_Common_h_*/
