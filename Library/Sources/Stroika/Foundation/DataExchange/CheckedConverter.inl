/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#include <concepts>
#include <type_traits>
#include <utility>

#include "Stroika/Foundation/Execution/Throw.h"
#include "Stroika/Foundation/Math/Common.h"

namespace Stroika::Foundation::DataExchange {

    /*
     ********************************************************************************
     ***************************** DataExchange::Private_ ***************************
     ********************************************************************************
     */

    namespace Private_ {
        template <typename T>
        inline T CheckedConverter_Range_Helper_Pinner_ (T t, T lower, T upper)
        {
            if constexpr (is_floating_point_v<T>) {
                return Math::PinToSpecialPoint (Math::PinToSpecialPoint (t, lower), upper);
            }
            else {
                // @todo review this code - where called - not sure why not pin in range too here?
                return t;
            }
        }
    }

    /*
     ********************************************************************************
     ******************** DataExchange::CheckedConverter_Range **********************
     ********************************************************************************
     */

    namespace Private_ {
        // s and e, checked against RANGE_TYPE's bounds and each other
        template <typename RANGE_TYPE>
        pair<typename RANGE_TYPE::value_type, typename RANGE_TYPE::value_type> CheckedRangeBounds_ (const typename RANGE_TYPE::value_type& s,
                                                                                                    const typename RANGE_TYPE::value_type& e)
        {
            typename RANGE_TYPE::value_type useS =
                CheckedConverter_Range_Helper_Pinner_ (s, RANGE_TYPE::TraitsType::kLowerBound, RANGE_TYPE::TraitsType::kUpperBound);
            typename RANGE_TYPE::value_type useE =
                CheckedConverter_Range_Helper_Pinner_ (e, RANGE_TYPE::TraitsType::kLowerBound, RANGE_TYPE::TraitsType::kUpperBound);
            // Note: these checks MUST use <= and >= and IGNORE openness, because the bounds need not be in the range.
            if (not(RANGE_TYPE::TraitsType::kLowerBound <= useS)) {
                Execution::Throw (BadFormatException{"Value less than RangeType lower bounds"sv});
            }
            if (not(useS <= useE)) {
                Execution::Throw (BadFormatException{"Range start must be less than or equal to end"sv});
            }
            if (not(useE <= RANGE_TYPE::TraitsType::kUpperBound)) {
                Execution::Throw (BadFormatException{"Range end must be less than or equal to Range traits end"sv});
            }
            return {useS, useE};
        }
    }
    template <typename RANGE_TYPE>
    RANGE_TYPE CheckedConverter_Range (const typename RANGE_TYPE::value_type& s, const typename RANGE_TYPE::value_type& e)
    {
        auto [useS, useE] = Private_::CheckedRangeBounds_<RANGE_TYPE> (s, e);
        if constexpr (constructible_from<RANGE_TYPE, typename RANGE_TYPE::value_type, typename RANGE_TYPE::value_type, Traversal::RangeOpenness>) {
            if (useS == useE) {
                return RANGE_TYPE{useS, useE, Traversal::RangeOpenness::eFullyClosed}; // the one Range with equal ends: closed at both
            }
            return RANGE_TYPE{useS, useE, RANGE_TYPE::TraitsType::kLowerBoundOpenness, RANGE_TYPE::TraitsType::kUpperBoundOpenness};
        }
        else {
            return RANGE_TYPE{useS, useE}; // a DiscreteRange: closed at both ends, always
        }
    }
    template <typename RANGE_TYPE>
    RANGE_TYPE CheckedConverter_Range (const typename RANGE_TYPE::value_type& s, const typename RANGE_TYPE::value_type& e, Traversal::RangeOpenness openness)
    {
        auto [useS, useE] = Private_::CheckedRangeBounds_<RANGE_TYPE> (s, e);
        if (useS == useE and openness != Traversal::RangeOpenness::eFullyClosed) {
            Execution::Throw (BadFormatException{"A Range with equal ends must be closed at both"sv});
        }
        if constexpr (constructible_from<RANGE_TYPE, typename RANGE_TYPE::value_type, typename RANGE_TYPE::value_type, Traversal::RangeOpenness>) {
            return RANGE_TYPE{useS, useE, openness};
        }
        else {
            // a DiscreteRange: closed at both ends, always
            if (openness != Traversal::RangeOpenness::eFullyClosed) {
                Execution::Throw (BadFormatException{"This Range is closed at both ends"sv});
            }
            return RANGE_TYPE{useS, useE};
        }
    }

    /*
     ********************************************************************************
     *************** DataExchange::CheckedConverter_ValueInRange ********************
     ********************************************************************************
     */

    template <typename RANGE_TYPE>
    typename RANGE_TYPE::value_type CheckedConverter_ValueInRange (typename RANGE_TYPE::value_type val)
    {
        if constexpr (requires { RANGE_TYPE::FullRange (Traversal::RangeOpenness::eFullyClosed); }) {
            return CheckedConverter_ValueInRange (val, RANGE_TYPE::FullRange (Traversal::RangeOpenness::eFullyClosed));
        }
        else {
            return CheckedConverter_ValueInRange (val, RANGE_TYPE::FullRange ()); // a DiscreteRange: closed
        }
    }
    template <typename RANGE_TYPE>
    typename RANGE_TYPE::value_type CheckedConverter_ValueInRange (typename RANGE_TYPE::value_type val, const RANGE_TYPE& range)
    {
        typename RANGE_TYPE::value_type useVal =
            Private_::CheckedConverter_Range_Helper_Pinner_ (val, RANGE_TYPE::TraitsType::kLowerBound, RANGE_TYPE::TraitsType::kUpperBound);
        if (not range.Contains (useVal)) {
            if (useVal <= range.GetLowerBound ()) {
                Execution::Throw (BadFormatException{"Value out of range (too low)"sv});
            }
            else {
                Assert (useVal >= range.GetUpperBound ());
                Execution::Throw (BadFormatException{"Value out of range (exceeds max)"sv});
            }
        }
        return useVal;
    }

}
