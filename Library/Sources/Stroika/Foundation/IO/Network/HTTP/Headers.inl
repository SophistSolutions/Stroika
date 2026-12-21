/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */

namespace Stroika::Foundation::IO::Network::HTTP {

    /*
     ********************************************************************************
     ********************************* HTTP::Headers ********************************
     ********************************************************************************
     */

    inline optional<ContentEncodings> Headers::GetAcceptEncoding_ () const
    {
        Debug::AssertExternallySynchronizedChecker::ReadContext declareContext{fThisAssertExternallySynchronized_};
        return fAcceptEncodings_;
    }
    inline void Headers::SetAcceptEncoding_ (const optional<ContentEncodings>& acceptEncodingValue)
    {
        Debug::AssertExternallySynchronizedChecker::WriteContext declareContext{fThisAssertExternallySynchronized_};
        if (acceptEncodingValue) {
            ThrowIfLineBreakOrNUL_ (HeaderName::kAcceptEncoding, acceptEncodingValue->As<String> ());
        }
        fAcceptEncodings_ = acceptEncodingValue;
    }
    inline optional<String> Headers::GetAccessControlAllowOrigin_ () const
    {
        Debug::AssertExternallySynchronizedChecker::ReadContext declareContext{fThisAssertExternallySynchronized_};
        return LookupOne (HeaderName::kAccessControlAllowOrigin);
    }
    inline void Headers::SetAccessControlAllowOrigin_ (const optional<String>& accessControlAllowOriginValue)
    {
        Debug::AssertExternallySynchronizedChecker::WriteContext declareContext{fThisAssertExternallySynchronized_};
        SetExtras_ (HeaderName::kAccessControlAllowOrigin, accessControlAllowOriginValue);
    }
    inline optional<String> Headers::GetAuthorization_ () const
    {
        Debug::AssertExternallySynchronizedChecker::ReadContext declareContext{fThisAssertExternallySynchronized_};
        return fAuthorization_;
    }
    inline void Headers::SetAuthorization_ (const optional<String>& authorizationValue)
    {
        Debug::AssertExternallySynchronizedChecker::WriteContext declareContext{fThisAssertExternallySynchronized_};
        if (authorizationValue) {
            ThrowIfLineBreakOrNUL_ (HeaderName::kAuthorization, *authorizationValue);
        }
        fAuthorization_ = authorizationValue;
    }
    inline optional<CacheControl> Headers::GetCacheControl_ () const
    {
        Debug::AssertExternallySynchronizedChecker::ReadContext declareContext{fThisAssertExternallySynchronized_};
        return fCacheControl_;
    }
    inline void Headers::SetCacheControl_ (const optional<CacheControl>& cacheControlValue)
    {
        Debug::AssertExternallySynchronizedChecker::WriteContext declareContext{fThisAssertExternallySynchronized_};
        fCacheControl_ = cacheControlValue;
    }
    inline optional<String> Headers::GetContentDisposition_ () const
    {
        Debug::AssertExternallySynchronizedChecker::ReadContext declareContext{fThisAssertExternallySynchronized_};
        return LookupOne (HeaderName::kContentDisposition);
    }
    inline void Headers::SetContentDisposition_ (const optional<String>& contentDispositionValue)
    {
        Debug::AssertExternallySynchronizedChecker::WriteContext declareContext{fThisAssertExternallySynchronized_};
        SetExtras_ (HeaderName::kContentDisposition, contentDispositionValue);
    }
    inline optional<ContentEncodings> Headers::GetContentEncoding_ () const
    {
        Debug::AssertExternallySynchronizedChecker::ReadContext declareContext{fThisAssertExternallySynchronized_};
        return fContentEncoding_;
    }
    inline void Headers::SetContentEncoding_ (const optional<ContentEncodings>& contentEncodingValue)
    {
        Debug::AssertExternallySynchronizedChecker::WriteContext declareContext{fThisAssertExternallySynchronized_};
        if (contentEncodingValue) {
            ThrowIfLineBreakOrNUL_ (HeaderName::kContentEncoding, contentEncodingValue->As<String> ());
        }
        fContentEncoding_ = contentEncodingValue;
    }
    inline optional<uint64_t> Headers::GetContentLength_ () const
    {
        Debug::AssertExternallySynchronizedChecker::ReadContext declareContext{fThisAssertExternallySynchronized_};
        return fContentLength_;
    }
    inline void Headers::SetContentLength_ (const optional<uint64_t>& contentLengthValue)
    {
        Debug::AssertExternallySynchronizedChecker::WriteContext declareContext{fThisAssertExternallySynchronized_};
        fContentLength_ = contentLengthValue;
    }
    inline optional<InternetMediaType> Headers::GetContentType_ () const
    {
        Debug::AssertExternallySynchronizedChecker::ReadContext declareContext{fThisAssertExternallySynchronized_};
        return fContentType_;
    }
    inline void Headers::SetContentType_ (const optional<InternetMediaType>& contentTypeValue)
    {
        Debug::AssertExternallySynchronizedChecker::WriteContext declareContext{fThisAssertExternallySynchronized_};
        if (contentTypeValue) {
            ThrowIfLineBreakOrNUL_ (HeaderName::kContentType, contentTypeValue->As<String> ());
        }
        fContentType_ = contentTypeValue;
    }
    inline CookieList Headers::GetCookie_ () const
    {
        Debug::AssertExternallySynchronizedChecker::ReadContext declareContext{fThisAssertExternallySynchronized_};
        return Memory::NullCoalesce (fCookieList_);
    }
    inline optional<Time::DateTime> Headers::GetDate_ () const
    {
        Debug::AssertExternallySynchronizedChecker::ReadContext declareContext{fThisAssertExternallySynchronized_};
        return fDate_;
    }
    inline optional<HTTP::ETag> Headers::GetETag_ () const
    {
        Debug::AssertExternallySynchronizedChecker::ReadContext declareContext{fThisAssertExternallySynchronized_};
        return fETag_;
    }
    inline void Headers::SetETag_ (const optional<HTTP::ETag>& ETagValue)
    {
        Debug::AssertExternallySynchronizedChecker::WriteContext declareContext{fThisAssertExternallySynchronized_};
        if (ETagValue) {
            ThrowIfLineBreakOrNUL_ (HeaderName::kETag, ETagValue->As<String> ());
        }
        fETag_ = ETagValue;
    }
    inline optional<String> Headers::GetHost_ () const
    {
        Debug::AssertExternallySynchronizedChecker::ReadContext declareContext{fThisAssertExternallySynchronized_};
        return fHost_;
    }
    inline void Headers::SetHost_ (const optional<String>& hostValue)
    {
        Debug::AssertExternallySynchronizedChecker::WriteContext declareContext{fThisAssertExternallySynchronized_};
        if (hostValue) {
            ThrowIfLineBreakOrNUL_ (HeaderName::kHost, *hostValue);
        }
        fHost_ = hostValue;
    }
    inline optional<IfNoneMatch> Headers::GetIfNoneMatch_ () const
    {
        Debug::AssertExternallySynchronizedChecker::ReadContext declareContext{fThisAssertExternallySynchronized_};
        return fIfNoneMatch_;
    }
    inline void Headers::SetIfNoneMatch_ (const optional<IfNoneMatch>& ifNoneMatchValue)
    {
        Debug::AssertExternallySynchronizedChecker::WriteContext declareContext{fThisAssertExternallySynchronized_};
        if (ifNoneMatchValue) {
            ThrowIfLineBreakOrNUL_ (HeaderName::kIfNoneMatch, ifNoneMatchValue->As<String> ());
        }
        fIfNoneMatch_ = ifNoneMatchValue;
    }
    inline optional<String> Headers::GetServer_ () const
    {
        Debug::AssertExternallySynchronizedChecker::ReadContext declareContext{fThisAssertExternallySynchronized_};
        return LookupOne (HeaderName::kServer);
    }
    inline void Headers::SetServer_ (const optional<String>& serverValue)
    {
        Debug::AssertExternallySynchronizedChecker::WriteContext declareContext{fThisAssertExternallySynchronized_};
        SetExtras_ (HeaderName::kServer, serverValue);
    }
    inline CookieList Headers::GetSetCookie_ () const
    {
        Debug::AssertExternallySynchronizedChecker::ReadContext declareContext{fThisAssertExternallySynchronized_};
        return Memory::NullCoalesce (fSetCookieList_);
    }
    inline optional<TransferEncodings> Headers::GetTransferEncoding_ () const
    {
        Debug::AssertExternallySynchronizedChecker::ReadContext declareContext{fThisAssertExternallySynchronized_};
        return fTransferEncoding_;
    }
    inline optional<Containers::Set<String>> Headers::GetVary_ () const
    {
        Debug::AssertExternallySynchronizedChecker::ReadContext declareContext{fThisAssertExternallySynchronized_};
        return fVary_;
    }
    inline void Headers::SetVary_ (const optional<Containers::Set<String>>& varyValue)
    {
        Debug::AssertExternallySynchronizedChecker::WriteContext declareContext{fThisAssertExternallySynchronized_};
        if (varyValue) {
            ThrowIfLineBreakOrNUL_ (HeaderName::kVary, String::Join (*varyValue));
        }
        fVary_ = varyValue;
    }
    inline void Headers::Add (const KeyValuePair<String, String>& hrdAndValue)
    {
        Add (hrdAndValue.fKey, hrdAndValue.fValue);
    }
    inline void Headers::Add (const pair<String, String>& hrdAndValue)
    {
        Add (hrdAndValue.first, hrdAndValue.second);
    }
    inline void Headers::operator+= (const pair<String, String>& hrdAndValue)
    {
        Add (hrdAndValue);
    }
    inline void Headers::operator+= (const KeyValuePair<String, String>& hrdAndValue)
    {
        Add (hrdAndValue);
    }
    inline void Headers::operator+= (const Headers& headers)
    {
        AddAll (headers);
    }
    template <>
    inline Iterable<KeyValuePair<String, String>> Headers::As () const
    {
        return As<Sequence<KeyValuePair<String, String>>> ();
    }
    inline bool Headers::operator== (const Headers& rhs) const
    {
        // each side's lines sorted by name - stably, so one name's lines keep their order - so only the order of one name's lines matters
        auto byName = [] (const Iterable<KeyValuePair<String, String>>& lines) {
            return lines.OrderBy ([] (const KeyValuePair<String, String>& l, const KeyValuePair<String, String>& r) {
                return kHeaderNameInOrderComparer (l.fKey, r.fKey);
            });
        };
        // a line's name compared as HTTP compares names, its value exactly
        auto sameLine = Common::DeclareEqualsComparer ([] (const KeyValuePair<String, String>& l, const KeyValuePair<String, String>& r) {
            return kHeaderNameEqualsComparer (l.fKey, r.fKey) and l.fValue == r.fValue;
        });
        using ExtrasComparer = Iterable<KeyValuePair<String, String>>::SequentialEqualsComparer<decltype (sameLine)>;
        // clang-format off
        return 
            fCacheControl_ == rhs.fCacheControl_ 
            and fContentLength_ == rhs.fContentLength_ 
            and fContentType_ == rhs.fContentType_ 
            and fCookieList_ == rhs.fCookieList_ 
            and fDate_ == rhs.fDate_ 
            and fETag_ == rhs.fETag_ 
            and fHost_ == rhs.fHost_ 
            and fIfNoneMatch_ == rhs.fIfNoneMatch_
            and fSetCookieList_ == rhs.fSetCookieList_
            and fTransferEncoding_ == rhs.fTransferEncoding_
            and fVary_ == rhs.fVary_
            and fExtraHeaders_.size () == rhs.fExtraHeaders_.size ()     // the other lines last: sorting them is the costly part
            and ExtrasComparer{sameLine}(byName (fExtraHeaders_), byName (rhs.fExtraHeaders_))
            ;
        // clang-format on
    }

}
