/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#include "Stroika/Foundation/Common/Compare.h"

namespace Stroika::Foundation::Common {

    /*
     ********************************************************************************
     ******************** Common::KeyValuePair<KEY_TYPE,VALUE_TYPE> *****************
     ********************************************************************************
     */

    template <typename KEY_TYPE, typename VALUE_TYPE>
    constexpr KeyValuePair<KEY_TYPE, VALUE_TYPE>::KeyValuePair (const KeyType& key,
                                                                const ValueType& value) noexcept (is_nothrow_constructible_v<KEY_TYPE, KEY_TYPE> and
                                                                                                  is_nothrow_constructible_v<VALUE_TYPE, VALUE_TYPE>)
        requires (copy_constructible<KEY_TYPE> and copy_constructible<VALUE_TYPE>)
        : fKey (key)
        , fValue (value)
    {
        // NB: use non-uniform initialization since we allow for conversions of type - constructible_from above
    }
    template <typename KEY_TYPE, typename VALUE_TYPE>
    template <typename KEY_TYPE2, typename VALUE_TYPE2>
    constexpr KeyValuePair<KEY_TYPE, VALUE_TYPE>::KeyValuePair (const pair<KEY_TYPE2, VALUE_TYPE2>& src)
        requires (constructible_from<KEY_TYPE, const KEY_TYPE2&> and constructible_from<VALUE_TYPE, const VALUE_TYPE2&>)
        : fKey (src.first)
        , fValue (src.second)
    {
        // NB: use non-uniform initialization since we allow for conversions of type - constructible_from above
    }
    template <typename KEY_TYPE, typename VALUE_TYPE>
    template <typename KEY_TYPE2, typename VALUE_TYPE2>
    constexpr KeyValuePair<KEY_TYPE, VALUE_TYPE>::KeyValuePair (const KeyValuePair<KEY_TYPE2, VALUE_TYPE2>& src)
        requires (constructible_from<KEY_TYPE, const KEY_TYPE2&> and constructible_from<VALUE_TYPE, const VALUE_TYPE2&>)
        : fKey (src.fKey)
        , fValue (src.fValue)
    {
        // NB: use non-uniform initialization since we allow for conversions of type - constructible_from above
    }
    template <typename KEY_TYPE, typename VALUE_TYPE>
    template <typename KEY_TYPE2, typename VALUE_TYPE2>
    KeyValuePair<KEY_TYPE, VALUE_TYPE>& KeyValuePair<KEY_TYPE, VALUE_TYPE>::operator= (const pair<KEY_TYPE2, VALUE_TYPE2>& rhs)
    {
        fKey   = rhs.first;
        fValue = rhs.second;
        return *this;
    }
    template <typename KEY_TYPE, typename VALUE_TYPE>
    template <typename KEY_TYPE2, typename VALUE_TYPE2>
    inline KeyValuePair<KEY_TYPE, VALUE_TYPE>& KeyValuePair<KEY_TYPE, VALUE_TYPE>::operator= (const KeyValuePair<KEY_TYPE2, VALUE_TYPE2>& rhs)
    {
        rhs = rhs.fKey;
        rhs = rhs.fValue;
        return *this;
    }
    template <typename KEY_TYPE, typename VALUE_TYPE>
    template <typename KEY_TYPE2, typename VALUE_TYPE2>
    inline KeyValuePair<KEY_TYPE, VALUE_TYPE>& KeyValuePair<KEY_TYPE, VALUE_TYPE>::operator= (pair<KEY_TYPE2, VALUE_TYPE2>&& rhs)
    {
        fKey   = forward<KEY_TYPE2> (rhs.first);
        fValue = forward<VALUE_TYPE2> (rhs.second);
        return *this;
    }
    template <typename KEY_TYPE, typename VALUE_TYPE>
    template <typename KEY_TYPE2, typename VALUE_TYPE2>
    inline KeyValuePair<KEY_TYPE, VALUE_TYPE>& KeyValuePair<KEY_TYPE, VALUE_TYPE>::operator= (KeyValuePair<KEY_TYPE2, VALUE_TYPE2>&& rhs)
    {
        fKey   = forward<KEY_TYPE2> (rhs.fKey);
        fValue = forward<VALUE_TYPE2> (rhs.fValue);
        return *this;
    }
    template <typename KEY_TYPE, typename VALUE_TYPE>
    constexpr inline auto KeyValuePair<KEY_TYPE, VALUE_TYPE>::operator<=> (const KeyValuePair& rhs) const
        requires (three_way_comparable<KEY_TYPE> and three_way_comparable<VALUE_TYPE>)
    {
        return tie (fKey, fValue) <=> tie (rhs.fKey, rhs.fValue);
    }
    template <typename KEY_TYPE, typename VALUE_TYPE>
    constexpr inline bool KeyValuePair<KEY_TYPE, VALUE_TYPE>::operator== (const KeyValuePair& rhs) const
        requires (equality_comparable<KEY_TYPE> and equality_comparable<VALUE_TYPE>)
    {
        return fKey == rhs.fKey and fValue == rhs.fValue;
    }

    /*
     ********************************************************************************
     *********************** Common::KeyValuePair<KEY_TYPE,void> ********************
     ********************************************************************************
     */

    template <typename KEY_TYPE>
    constexpr KeyValuePair<KEY_TYPE, void>::KeyValuePair (const KeyType& key)
        requires (copy_constructible<KEY_TYPE>)
        : fKey{key}
    {
    }
    template <typename KEY_TYPE>
    template <typename KEY_TYPE2>
    constexpr KeyValuePair<KEY_TYPE, void>::KeyValuePair (const pair<KEY_TYPE2, void>& src)
        requires (constructible_from<KEY_TYPE, const KEY_TYPE2&>)
        : fKey (src.first)
    {
        // NB: use non-uniform initialization since we allow for conversions of type - constructible_from above
    }
    template <typename KEY_TYPE>
    template <typename KEY_TYPE2>
    constexpr KeyValuePair<KEY_TYPE, void>::KeyValuePair (const KeyValuePair<KEY_TYPE2, void>& src)
        requires (constructible_from<KEY_TYPE, const KEY_TYPE2&>)
        : fKey (src.fKey)
    {
        // NB: use non-uniform initialization since we allow for conversions of type - constructible_from above
    }
    template <typename KEY_TYPE>
    template <typename KEY_TYPE2>
    KeyValuePair<KEY_TYPE, void>& KeyValuePair<KEY_TYPE, void>::operator= (const pair<KEY_TYPE2, void>& rhs)
    {
        fKey = rhs.first;
        return *this;
    }
    template <typename KEY_TYPE>
    template <typename KEY_TYPE2>
    inline KeyValuePair<KEY_TYPE, void>& KeyValuePair<KEY_TYPE, void>::operator= (const KeyValuePair<KEY_TYPE2, void>& rhs)
    {
        rhs = rhs.fKey;
        return *this;
    }
    template <typename KEY_TYPE>
    template <typename KEY_TYPE2>
    inline KeyValuePair<KEY_TYPE, void>& KeyValuePair<KEY_TYPE, void>::operator= (pair<KEY_TYPE2, void>&& rhs)
    {
        fKey = forward<KEY_TYPE2> (rhs.first);
        return *this;
    }
    template <typename KEY_TYPE>
    template <typename KEY_TYPE2>
    inline KeyValuePair<KEY_TYPE, void>& KeyValuePair<KEY_TYPE, void>::operator= (KeyValuePair<KEY_TYPE2, void>&& rhs)
    {
        fKey = forward<KEY_TYPE2> (rhs.fKey);
        return *this;
    }
    template <typename KEY_TYPE>
    constexpr inline auto KeyValuePair<KEY_TYPE, void>::operator<=> (const KeyValuePair& rhs) const
        requires (three_way_comparable<KEY_TYPE>)
    {
        return fKey <=> rhs.fKey;
    }
    template <typename KEY_TYPE>
    constexpr inline bool KeyValuePair<KEY_TYPE, void>::operator== (const KeyValuePair& rhs) const
        requires (equality_comparable<KEY_TYPE>)
    {
        return fKey == rhs.fKey;
    }

}
