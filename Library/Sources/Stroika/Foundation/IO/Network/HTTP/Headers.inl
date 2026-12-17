/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */

namespace Stroika::Foundation::IO::Network::HTTP {

    /*
     ********************************************************************************
     ********************************* HTTP::Headers ********************************
     ********************************************************************************
     */

    inline optional<ContentEncodings> Headers::acceptEncoding () const
    {
        Debug::AssertExternallySynchronizedChecker::ReadContext declareContext{fThisAssertExternallySynchronized_};
        return fAcceptEncodings_;
    }
    inline void Headers::acceptEncoding (const optional<ContentEncodings>& acceptEncodingValue)
    {
        Debug::AssertExternallySynchronizedChecker::WriteContext declareContext{fThisAssertExternallySynchronized_};
        fAcceptEncodings_ = acceptEncodingValue;
    }
    inline optional<String> Headers::accessControlAllowOrigin () const
    {
        Debug::AssertExternallySynchronizedChecker::ReadContext declareContext{fThisAssertExternallySynchronized_};
        return LookupOne (HeaderName::kAccessControlAllowOrigin);
    }
    inline void Headers::accessControlAllowOrigin (const optional<String>& accessControlAllowOriginValue)
    {
        Debug::AssertExternallySynchronizedChecker::WriteContext declareContext{fThisAssertExternallySynchronized_};
        SetExtras_ (HeaderName::kAccessControlAllowOrigin, accessControlAllowOriginValue);
    }
    inline optional<String> Headers::authorization () const
    {
        Debug::AssertExternallySynchronizedChecker::ReadContext declareContext{fThisAssertExternallySynchronized_};
        return fAuthorization_;
    }
    inline void Headers::authorization (const optional<String>& authorizationValue)
    {
        Debug::AssertExternallySynchronizedChecker::WriteContext declareContext{fThisAssertExternallySynchronized_};
        fAuthorization_ = authorizationValue;
    }
    inline optional<CacheControl> Headers::cacheControl () const
    {
        Debug::AssertExternallySynchronizedChecker::ReadContext declareContext{fThisAssertExternallySynchronized_};
        return fCacheControl_;
    }
    inline void Headers::cacheControl (const optional<CacheControl>& cacheControlValue)
    {
        Debug::AssertExternallySynchronizedChecker::WriteContext declareContext{fThisAssertExternallySynchronized_};
        fCacheControl_ = cacheControlValue;
    }
    inline optional<String> Headers::contentDisposition () const
    {
        Debug::AssertExternallySynchronizedChecker::ReadContext declareContext{fThisAssertExternallySynchronized_};
        return LookupOne (HeaderName::kContentDisposition);
    }
    inline void Headers::contentDisposition (const optional<String>& contentDispositionValue)
    {
        Debug::AssertExternallySynchronizedChecker::WriteContext declareContext{fThisAssertExternallySynchronized_};
        SetExtras_ (HeaderName::kContentDisposition, contentDispositionValue);
    }
    inline optional<ContentEncodings> Headers::contentEncoding () const
    {
        Debug::AssertExternallySynchronizedChecker::ReadContext declareContext{fThisAssertExternallySynchronized_};
        return fContentEncoding_;
    }
    inline void Headers::contentEncoding (const optional<ContentEncodings>& contentEncodingValue)
    {
        Debug::AssertExternallySynchronizedChecker::WriteContext declareContext{fThisAssertExternallySynchronized_};
        fContentEncoding_ = contentEncodingValue;
    }
    inline optional<uint64_t> Headers::contentLength () const
    {
        Debug::AssertExternallySynchronizedChecker::ReadContext declareContext{fThisAssertExternallySynchronized_};
        return fContentLength_;
    }
    inline void Headers::contentLength (const optional<uint64_t>& contentLengthValue)
    {
        Debug::AssertExternallySynchronizedChecker::WriteContext declareContext{fThisAssertExternallySynchronized_};
        fContentLength_ = contentLengthValue;
    }
    inline optional<InternetMediaType> Headers::contentType () const
    {
        Debug::AssertExternallySynchronizedChecker::ReadContext declareContext{fThisAssertExternallySynchronized_};
        return fContentType_;
    }
    inline void Headers::contentType (const optional<InternetMediaType>& contentTypeValue)
    {
        Debug::AssertExternallySynchronizedChecker::WriteContext declareContext{fThisAssertExternallySynchronized_};
        fContentType_ = contentTypeValue;
    }
    inline CookieList Headers::cookie () const
    {
        Debug::AssertExternallySynchronizedChecker::ReadContext declareContext{fThisAssertExternallySynchronized_};
        return Memory::NullCoalesce (fCookieList_);
    }
    inline optional<Time::DateTime> Headers::date () const
    {
        Debug::AssertExternallySynchronizedChecker::ReadContext declareContext{fThisAssertExternallySynchronized_};
        return fDate_;
    }
    inline optional<HTTP::ETag> Headers::ETag () const
    {
        Debug::AssertExternallySynchronizedChecker::ReadContext declareContext{fThisAssertExternallySynchronized_};
        return fETag_;
    }
    inline void Headers::ETag (const optional<HTTP::ETag>& ETagValue)
    {
        Debug::AssertExternallySynchronizedChecker::WriteContext declareContext{fThisAssertExternallySynchronized_};
        fETag_ = ETagValue;
    }
    inline optional<String> Headers::host () const
    {
        Debug::AssertExternallySynchronizedChecker::ReadContext declareContext{fThisAssertExternallySynchronized_};
        return fHost_;
    }
    inline void Headers::host (const optional<String>& hostValue)
    {
        Debug::AssertExternallySynchronizedChecker::WriteContext declareContext{fThisAssertExternallySynchronized_};
        fHost_ = hostValue;
    }
    inline optional<IfNoneMatch> Headers::ifNoneMatch () const
    {
        Debug::AssertExternallySynchronizedChecker::ReadContext declareContext{fThisAssertExternallySynchronized_};
        return fIfNoneMatch_;
    }
    inline void Headers::ifNoneMatch (const optional<IfNoneMatch>& ifNoneMatchValue)
    {
        Debug::AssertExternallySynchronizedChecker::WriteContext declareContext{fThisAssertExternallySynchronized_};
        fIfNoneMatch_ = ifNoneMatchValue;
    }
    inline optional<String> Headers::server () const
    {
        Debug::AssertExternallySynchronizedChecker::ReadContext declareContext{fThisAssertExternallySynchronized_};
        return LookupOne (HeaderName::kServer);
    }
    inline void Headers::server (const optional<String>& serverValue)
    {
        Debug::AssertExternallySynchronizedChecker::WriteContext declareContext{fThisAssertExternallySynchronized_};
        SetExtras_ (HeaderName::kServer, serverValue);
    }
    inline CookieList Headers::setCookie () const
    {
        Debug::AssertExternallySynchronizedChecker::ReadContext declareContext{fThisAssertExternallySynchronized_};
        return Memory::NullCoalesce (fSetCookieList_);
    }
    inline optional<TransferEncodings> Headers::transferEncoding () const
    {
        Debug::AssertExternallySynchronizedChecker::ReadContext declareContext{fThisAssertExternallySynchronized_};
        return fTransferEncoding_;
    }
    inline optional<Containers::Set<String>> Headers::vary () const
    {
        Debug::AssertExternallySynchronizedChecker::ReadContext declareContext{fThisAssertExternallySynchronized_};
        return fVary_;
    }
    inline void Headers::vary (const optional<Containers::Set<String>>& varyValue)
    {
        Debug::AssertExternallySynchronizedChecker::WriteContext declareContext{fThisAssertExternallySynchronized_};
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
