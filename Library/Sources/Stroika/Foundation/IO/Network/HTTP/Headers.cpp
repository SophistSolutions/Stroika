/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#include "Stroika/Foundation/StroikaPreComp.h"

#include "Stroika/Foundation/Characters/Format.h"
#include "Stroika/Foundation/Characters/Number.h"
#include "Stroika/Foundation/Characters/ToString.h"
#include "Stroika/Foundation/Containers/Set.h"
#include "Stroika/Foundation/DataExchange/BadFormatException.h"
#include "Stroika/Foundation/IO/Network/HTTP/ClientErrorException.h"

#include "Headers.h"

using namespace Stroika::Foundation;
using namespace Stroika::Foundation::Characters;
using namespace Stroika::Foundation::Containers;
using namespace Stroika::Foundation::IO;
using namespace Stroika::Foundation::IO::Network;
using namespace Stroika::Foundation::IO::Network::HTTP;
using namespace Stroika::Foundation::Streams;

using Debug::AssertExternallySynchronizedChecker;

namespace {
    constexpr string_view kKeepAlive_ = "Keep-Alive"sv;
    constexpr string_view kClose_     = "close"sv;

    /*
     *  RFC 9112 6.3: a Content-Length is digits, and one that is not is an unrecoverable error - misreading it is how requests are
     *  smuggled - so a server answers 400 and closes (as WebServer does for this ClientErrorException), and a client discards the
     *  response. Except: a list of the same valid value ("5, 5") is that value.
     */
    uint64_t ParseContentLength_ (const String& value)
    {
        optional<uint64_t> result;
        for (const String& item : value.Tokenize ({','})) {
            auto n = Number::ParseQuietly<uint64_t> (item.Trim (), {.fAcceptSign = false});
            if (not n or (result and *result != *n)) {
                result = nullopt;
                break;
            }
            result = *n;
        }
        if (not result) {
            Execution::Throw (ClientErrorException{"Invalid Content-Length ({})"_f(value)});
        }
        return *result;
    }
}

/*
 ********************************************************************************
 ******************************** HTTP::Headers *********************************
 ********************************************************************************
 */

Headers::Headers (const Iterable<pair<String, String>>& src)
    : Headers{}
{
    for (const auto& kv : src) {
        Add (kv.first, kv.second); // every line - a name repeated too
    }
}

Headers::Headers (const Iterable<KeyValuePair<String, String>>& src)
    : Headers{}
{
    for (const auto& kv : src) {
        Add (kv.fKey, kv.fValue); // every line - a name repeated too
    }
}

/*
 *  Each name and value Headers keeps - and, for a property of another type, the text it would be written as - is checked here
 *  first: a header line holds no CR, LF or NUL (RFC 9110, 5.1 and 5.5; the class's note says why). It throws rather than
 *  replacing them, because a header's value is data its writer means exactly (e.g. a cookie), and silently sending something
 *  else is worse than failing.
 */
void Headers::ThrowIfLineBreakOrNUL_ (const String& headerName, const String& value)
{
    auto holdsCRLFOrNUL = [] (const String& s) { return s.Contains ('\r') or s.Contains ('\n') or s.Contains ('\0'); };
    if (holdsCRLFOrNUL (headerName)) [[unlikely]] {
        Execution::Throw (DataExchange::BadFormatException{"HTTP header name ({}) holds a CR, LF or NUL"_f(headerName)});
    }
    if (holdsCRLFOrNUL (value)) [[unlikely]] {
        Execution::Throw (DataExchange::BadFormatException{"HTTP header {}'s value holds a CR, LF or NUL"_f(headerName)});
    }
}

#if qStroika_Foundation_Debug_AssertExternallySynchronizedChecker_Enabled
void Headers::SetAssertExternallySynchronizedCheckerContext (const shared_ptr<AssertExternallySynchronizedChecker::SharedContext>& sharedContext)
{
    fThisAssertExternallySynchronized_.SetAssertExternallySynchronizedCheckerContext (sharedContext);
}
#endif

optional<Containers::Set<String>> Headers::GetAllow_ () const
{
    AssertExternallySynchronizedChecker::ReadContext declareContext{fThisAssertExternallySynchronized_};
    if (auto hdr = LookupOne (HeaderName::kAllow)) {
        return Containers::Set<String>{hdr->Tokenize ({','})};
    }
    return nullopt;
}
void Headers::SetAllow_ (const optional<Containers::Set<String>>& allowValue)
{
    AssertExternallySynchronizedChecker::WriteContext declareContext{fThisAssertExternallySynchronized_};
    SetExtras_ (HeaderName::kAllow, allowValue ? String::Join (*allowValue) : optional<String>{});
}

optional<Headers::ConnectionValue> Headers::GetConnection_ () const
{
    AssertExternallySynchronizedChecker::ReadContext declareContext{fThisAssertExternallySynchronized_};
    if (auto connectionHdr = LookupOne (HeaderName::kConnection)) {
        if (kHeaderNameEqualsComparer (*connectionHdr, kKeepAlive_)) {
            return eKeepAlive;
        }
        else if (kHeaderNameEqualsComparer (*connectionHdr, kClose_)) {
            return eClose;
        }
    }
    return nullopt;
}
void Headers::SetConnection_ (const optional<ConnectionValue>& connectionValue)
{
    AssertExternallySynchronizedChecker::WriteContext declareContext{fThisAssertExternallySynchronized_};
    optional<String>                                  v;
    if (connectionValue) {
        switch (*connectionValue) {
            case ConnectionValue::eKeepAlive:
                v = kKeepAlive_;
                break;
            case ConnectionValue::eClose:
                v = kClose_;
                break;
        }
    }
    SetExtras_ (HeaderName::kConnection, v);
}

void Headers::SetDate_ (const optional<Time::DateTime>& dateValue)
{
    AssertExternallySynchronizedChecker::WriteContext declareContext{fThisAssertExternallySynchronized_};
    fDate_ = dateValue ? dateValue->AsUTC () : dateValue;
}

void Headers::SetCookie_ (const CookieList& cookieValue)
{
    AssertExternallySynchronizedChecker::WriteContext declareContext{fThisAssertExternallySynchronized_};
    ThrowIfLineBreakOrNUL_ (HeaderName::kCookie, cookieValue.EncodeForCookieHeader ());
    fCookieList_ = cookieValue.cookieDetails ().empty () ? optional<CookieList>{} : cookieValue;
}

optional<HTTP::KeepAlive> Headers::GetKeepAlive_ () const
{
    AssertExternallySynchronizedChecker::ReadContext declareContext{fThisAssertExternallySynchronized_};
    if (auto hdrValue = LookupOne (HeaderName::kKeepAlive)) {
        return HTTP::KeepAlive::Parse (*hdrValue);
    }
    return nullopt;
}
void Headers::SetKeepAlive_ (const optional<HTTP::KeepAlive>& keepAliveValue)
{
    AssertExternallySynchronizedChecker::WriteContext declareContext{fThisAssertExternallySynchronized_};
    SetExtras_ (HeaderName::kKeepAlive, keepAliveValue ? keepAliveValue->AsValue () : optional<String>{});
}

optional<URI> Headers::GetLocation_ () const
{
    AssertExternallySynchronizedChecker::ReadContext declareContext{fThisAssertExternallySynchronized_};
    if (auto hdr = LookupOne (HeaderName::kLocation)) {
        return URI::Parse (*hdr);
    }
    return nullopt;
}
void Headers::SetLocation_ (const optional<URI>& locationValue)
{
    AssertExternallySynchronizedChecker::WriteContext declareContext{fThisAssertExternallySynchronized_};
    SetExtras_ (HeaderName::kLocation, locationValue ? locationValue->As<String> () : optional<String>{});
}

optional<URI> Headers::GetOrigin_ () const
{
    AssertExternallySynchronizedChecker::ReadContext declareContext{fThisAssertExternallySynchronized_};
    if (auto hdr = LookupOne (HeaderName::kOrigin)) {
        return URI::Parse (*hdr);
    }
    return nullopt;
}
void Headers::SetOrigin_ (const optional<URI>& originValue)
{
    AssertExternallySynchronizedChecker::WriteContext declareContext{fThisAssertExternallySynchronized_};
    SetExtras_ (HeaderName::kOrigin, originValue ? originValue->As<String> () : optional<String>{});
}

void Headers::SetSetCookie_ (const CookieList& setCookieValue)
{
    AssertExternallySynchronizedChecker::WriteContext declareContext{fThisAssertExternallySynchronized_};
    for (const Cookie& c : setCookieValue.cookieDetails ()) {
        ThrowIfLineBreakOrNUL_ (HeaderName::kSetCookie, c.As<String> ()); // each is a line of its own
    }
    fSetCookieList_ = setCookieValue.cookieDetails ().empty () ? optional<CookieList>{} : setCookieValue;
}

void Headers::SetTransferEncoding_ (const optional<TransferEncodings>& transferEncodingValue)
{
    AssertExternallySynchronizedChecker::WriteContext declareContext{fThisAssertExternallySynchronized_};
    if (transferEncodingValue) {
        ThrowIfLineBreakOrNUL_ (HeaderName::kTransferEncoding, transferEncodingValue->As<String> ());
    }
    if (transferEncodingValue and transferEncodingValue->length () == 1 and transferEncodingValue->Contains (TransferEncoding::kIdentity)) {
        fTransferEncoding_ = nullopt;
    }
    else {
        fTransferEncoding_ = transferEncodingValue;
    }
}

optional<String> Headers::LookupOne (const String& name) const
{
    AssertExternallySynchronizedChecker::ReadContext declareContext{fThisAssertExternallySynchronized_};
    if (kHeaderNameEqualsComparer (name, HeaderName::kAcceptEncoding)) {
        return fAcceptEncodings_ ? fAcceptEncodings_->As<String> () : optional<String>{};
    }
    else if (kHeaderNameEqualsComparer (name, HeaderName::kAuthorization)) {
        return fAuthorization_;
    }
    else if (kHeaderNameEqualsComparer (name, HeaderName::kCacheControl)) {
        return fCacheControl_ ? fCacheControl_->As<String> () : optional<String>{};
    }
    else if (kHeaderNameEqualsComparer (name, HeaderName::kContentLength)) {
        auto cl = this->contentLength ();
        return cl ? "{}"_f(*cl) : optional<String>{};
    }
    else if (kHeaderNameEqualsComparer (name, HeaderName::kContentEncoding)) {
        return fContentEncoding_ ? fContentEncoding_->As<String> () : optional<String>{};
    }
    else if (kHeaderNameEqualsComparer (name, HeaderName::kContentType)) {
        return fContentType_ ? fContentType_->As<String> () : optional<String>{};
    }
    else if (kHeaderNameEqualsComparer (name, HeaderName::kCookie)) {
        return fCookieList_ ? fCookieList_->EncodeForCookieHeader () : optional<String>{};
    }
    else if (kHeaderNameEqualsComparer (name, HeaderName::kDate)) {
        return fDate_ ? fDate_->Format (Time::DateTime::kHTTPDateFormat) : optional<String>{};
    }
    else if (kHeaderNameEqualsComparer (name, HeaderName::kETag)) {
        auto e = this->ETag ();
        return e ? e->As<String> () : optional<String>{};
    }
    else if (kHeaderNameEqualsComparer (name, HeaderName::kHost)) {
        return fHost_;
    }
    else if (kHeaderNameEqualsComparer (name, HeaderName::kIfNoneMatch)) {
        return fIfNoneMatch_ ? fIfNoneMatch_->As<String> () : optional<String>{};
    }
    else if (kHeaderNameEqualsComparer (name, HeaderName::kSetCookie)) {
        // we can only return the first setCookie here... (see LookupAll)
        if (fSetCookieList_.has_value ()) {
            if (auto i = fSetCookieList_->cookieDetails ().First ()) {
                return i->As<String> ();
            }
        }
        return optional<String>{};
    }
    else if (kHeaderNameEqualsComparer (name, HeaderName::kTransferEncoding)) {
        auto tc = this->transferEncoding ();
        return tc ? tc->As<String> () : optional<String>{};
    }
    else if (kHeaderNameEqualsComparer (name, HeaderName::kVary)) {
        return fVary_ ? String::Join (*fVary_) : optional<String>{};
    }
    else {
        return fExtraHeaders_.LookupOne (name); // the first line of that name
    }
}

Sequence<String> Headers::LookupAll (const String& name) const
{
    AssertExternallySynchronizedChecker::ReadContext declareContext{fThisAssertExternallySynchronized_};
    if (kHeaderNameEqualsComparer (name, HeaderName::kCacheControl) or kHeaderNameEqualsComparer (name, HeaderName::kContentLength) or
        kHeaderNameEqualsComparer (name, HeaderName::kContentType) or kHeaderNameEqualsComparer (name, HeaderName::kCookie) or
        kHeaderNameEqualsComparer (name, HeaderName::kETag) or kHeaderNameEqualsComparer (name, HeaderName::kHost) or
        kHeaderNameEqualsComparer (name, HeaderName::kIfNoneMatch) or kHeaderNameEqualsComparer (name, HeaderName::kTransferEncoding) or
        kHeaderNameEqualsComparer (name, HeaderName::kVary)) {
        auto o = this->LookupOne (name);
        return o ? Sequence<String>{*o} : Sequence<String>{};
    }
    else if (kHeaderNameEqualsComparer (name, HeaderName::kSetCookie)) {
        // return each 'set' cookie as a separate header value
        if (fSetCookieList_.has_value ()) {
            return fSetCookieList_->cookieDetails ().Map<Sequence<String>> ([] (const Cookie& i) { return i.As<String> (); });
        }
        return Sequence<String>{};
    }
    else {
        return Sequence<String>{fExtraHeaders_.Lookup (name)}; // in the order added
    }
}

size_t Headers::Remove (const String& headerName)
{
    AssertExternallySynchronizedChecker::WriteContext declareContext{fThisAssertExternallySynchronized_};
    size_t                                            nRemovals{};
    if (UpdateBuiltin_ (AddOrSet::eRemove, headerName, nullopt, &nRemovals)) {
        return nRemovals; // could be zero if its builtin, but this doesn't change anything
    }
    // currently removes all, but later add variant that removes one/all (in fact rename this)
    return fExtraHeaders_.RemoveAll ([=] (const auto& i) { return kHeaderNameEqualsComparer (i.fKey, headerName); });
}

size_t Headers::Remove (const String& headerName, const String& value)
{
    AssertExternallySynchronizedChecker::WriteContext declareContext{fThisAssertExternallySynchronized_};
    size_t                                            nRemovals{};
    if (UpdateBuiltin_ (AddOrSet::eRemove, headerName, value, &nRemovals)) {
        return nRemovals;
    }
    // currently removes all, but later add variant that removes one/all (in fact rename this)
    return fExtraHeaders_.RemoveAll ([=] (const auto& i) { return kHeaderNameEqualsComparer (i.fKey, headerName) and value == i.fValue; });
}

void Headers::Add (const String& headerName, const String& value)
{
    AssertExternallySynchronizedChecker::WriteContext declareContext{fThisAssertExternallySynchronized_};
    ThrowIfLineBreakOrNUL_ (headerName, value);
    // a list-valued header held in one field: a second line adds to its list - the lines combine (RFC 9110, 5.3; Cookie's with
    // "; ", RFC 9113, 8.2.3) - not replaces it
    for (string_view listHeader : {HeaderName::kAcceptEncoding, HeaderName::kCacheControl, HeaderName::kContentEncoding,
                                   HeaderName::kCookie, HeaderName::kIfNoneMatch, HeaderName::kTransferEncoding, HeaderName::kVary}) {
        if (kHeaderNameEqualsComparer (headerName, listHeader)) {
            if (optional<String> prev = LookupOne (headerName)) {
                Set (headerName, *prev + (listHeader == HeaderName::kCookie ? "; "sv : ", "sv) + value);
                return;
            }
            break;
        }
    }
    if (UpdateBuiltin_ (AddOrSet::eAdd, headerName, value)) {
        return;
    }
    fExtraHeaders_.Add (headerName, value);
}

void Headers::AddAll (const Headers& headers)
{
    // more efficient to add each fields than converting arg to collection and then applying each mappnig back
    fExtraHeaders_ += headers.fExtraHeaders_;
    if (headers.fAcceptEncodings_) {
        fAcceptEncodings_ = *headers.fAcceptEncodings_;
    }
    if (headers.fCacheControl_) {
        fCacheControl_ = *headers.fCacheControl_;
    }
    if (auto cl = headers.contentLength ()) {
        this->contentLength (*cl);
    }
    if (headers.fContentEncoding_) {
        fContentEncoding_ = *headers.fContentEncoding_;
    }
    if (headers.fContentType_) {
        fContentType_ = *headers.fContentType_;
    }
    if (headers.fCookieList_) {
        fCookieList_ = *headers.fCookieList_;
    }
    if (headers.fDate_) {
        fDate_ = *headers.fDate_;
    }
    if (auto et = headers.ETag ()) {
        fETag_ = *et;
    }
    if (headers.fHost_) {
        fHost_ = *headers.fHost_;
    }
    if (headers.fIfNoneMatch_) {
        fIfNoneMatch_ = *headers.fIfNoneMatch_;
    }
    if (headers.fSetCookieList_) {
        fSetCookieList_ = *headers.fSetCookieList_;
    }
    if (auto tc = headers.transferEncoding ()) {
        fTransferEncoding_ = *tc;
    }
    if (headers.fVary_) {
        fVary_ = *headers.fVary_;
    }
}

bool Headers::UpdateBuiltin_ (AddOrSet flag, const String& headerName, const optional<String>& value, size_t* nRemovals)
{
    AssertExternallySynchronizedChecker::WriteContext declareContext{fThisAssertExternallySynchronized_};
    if constexpr (qStroika_Foundation_Debug_AssertionsChecked) {
        if (value == nullopt) {
            Require (flag == AddOrSet::eRemove or flag == AddOrSet::eSet);
        }
        if (flag == AddOrSet::eRemove) {
            // GENERALLY value will be none, but for some cases (like Set-Cookie) with multiple values, it can be the value you want removed
        }
        if (flag == AddOrSet::eAdd) {
            Require (value.has_value ());
        }
        if (flag == AddOrSet::eSet) {
            // nullopt means remove, and value is what we replace with
        }
    }
    if (kHeaderNameEqualsComparer (headerName, HeaderName::kAcceptEncoding)) {
        if (nRemovals != nullptr) {
            *nRemovals = (value == nullopt and fAcceptEncodings_ != nullopt) ? 1 : 0;
        }
        fAcceptEncodings_ = value ? ContentEncodings::Parse (*value) : optional<ContentEncodings>{};
        return true;
    }
    else if (kHeaderNameEqualsComparer (headerName, HeaderName::kAuthorization)) {
        if (nRemovals != nullptr) {
            *nRemovals = (value == nullopt and fAuthorization_ != nullopt) ? 1 : 0;
        }
        fAuthorization_ = value;
        return true;
    }
    else if (kHeaderNameEqualsComparer (headerName, HeaderName::kCacheControl)) {
        if (nRemovals != nullptr) {
            *nRemovals = (value == nullopt and fCacheControl_ != nullopt) ? 1 : 0;
        }
        fCacheControl_ = value ? CacheControl::Parse (*value) : optional<CacheControl>{};
        return true;
    }
    else if (kHeaderNameEqualsComparer (headerName, HeaderName::kContentEncoding)) {
        if (nRemovals != nullptr) {
            *nRemovals = (value == nullopt and fContentEncoding_ != nullopt) ? 1 : 0;
        }
        this->contentEncoding (value ? ContentEncodings::Parse (*value) : optional<ContentEncodings>{});
        return true;
    }
    else if (kHeaderNameEqualsComparer (headerName, HeaderName::kContentLength)) {
        if (nRemovals != nullptr) {
            *nRemovals = (value == nullopt and fContentLength_ != nullopt) ? 1 : 0;
        }
        this->contentLength (value ? ParseContentLength_ (*value) : optional<uint64_t>{});
        return true;
    }
    else if (kHeaderNameEqualsComparer (headerName, HeaderName::kContentType)) {
        if (nRemovals != nullptr) {
            *nRemovals = (value == nullopt and fContentType_ != nullopt) ? 1 : 0;
        }
        fContentType_ = value ? InternetMediaType{*value} : optional<InternetMediaType>{};
        return true;
    }
    else if (kHeaderNameEqualsComparer (headerName, HeaderName::kCookie)) {
        if (nRemovals != nullptr) {
            *nRemovals = (value == nullopt and fCookieList_ != nullopt) ? 1 : 0;
        }
        fCookieList_ = value ? CookieList::Parse (*value) : optional<CookieList>{};
        return true;
    }
    else if (kHeaderNameEqualsComparer (headerName, HeaderName::kDate)) {
        optional<Time::DateTime> useDT;
        try {
            if (value) {
                useDT = Time::DateTime::Parse (*value, Time::DateTime::kHTTPDateFormat).AsUTC (); // in any of HTTP's date forms
            }
        }
        catch (...) {
            DbgTrace ("Treating ill-formatted date as missing date header"_f);
        }
        if (nRemovals != nullptr) {
            *nRemovals = (useDT == nullopt and fDate_ != nullopt) ? 1 : 0;
        }
        fDate_ = useDT ? useDT : optional<Time::DateTime>{};
        return true;
    }
    else if (kHeaderNameEqualsComparer (headerName, HeaderName::kETag)) {
        if (nRemovals != nullptr) {
            *nRemovals = (value == nullopt and fETag_ != nullopt) ? 1 : 0;
        }
        fETag_ = nullopt; // as is an ill-formed one
        if (value) {
            if (auto e = ETag::ParseQuietly (*value)) {
                fETag_ = *e;
            }
        }
        return true;
    }
    else if (kHeaderNameEqualsComparer (headerName, HeaderName::kHost)) {
        if (nRemovals != nullptr) {
            *nRemovals = (value == nullopt and fHost_ != nullopt) ? 1 : 0;
        }
        fHost_ = value;
        return true;
    }
    else if (kHeaderNameEqualsComparer (headerName, HeaderName::kIfNoneMatch)) {
        if (nRemovals != nullptr) {
            *nRemovals = (value == nullopt and fIfNoneMatch_ != nullopt) ? 1 : 0;
        }
        fIfNoneMatch_ = nullopt; // as is an ill-formed one
        if (value) {
            if (auto i = IfNoneMatch::ParseQuietly (*value)) {
                fIfNoneMatch_ = *i;
            }
        }
        return true;
    }
    else if (kHeaderNameEqualsComparer (headerName, HeaderName::kSetCookie)) {
        if (nRemovals != nullptr) {
            *nRemovals = (value == nullopt and fSetCookieList_ != nullopt) ? 1 : 0;
        }
        switch (flag) {
            case AddOrSet::eRemove: {
                if (fSetCookieList_ != nullopt) {
                    if (value) {
                        // then remove each cookie equal to that line
                        Sequence<Cookie> cookieDetails = fSetCookieList_->cookieDetails ();
                        Cookie           removeMe      = Cookie::Parse (*value);
                        size_t           nRemoved      = cookieDetails.RemoveAll ([&] (const Cookie& i) { return i == removeMe; });
                        if (nRemovals != nullptr) {
                            *nRemovals = nRemoved;
                        }
                        fSetCookieList_ = cookieDetails.empty () ? optional<CookieList>{} : CookieList{cookieDetails};
                    }
                    else {
                        fSetCookieList_ = nullopt; // then remove all
                    }
                }
            } break;
            case AddOrSet::eAdd: {
                Sequence<Cookie> cookieDetails = fSetCookieList_ ? fSetCookieList_->cookieDetails () : Sequence<Cookie>{};
                cookieDetails.Append (Cookie::Parse (*value));
                fSetCookieList_ = cookieDetails;
            } break;
            case AddOrSet::eSet: {
                // one cookie - its attributes after ';' (RFC 6265, 4.1) - not a Cookie line's list of cookies
                fSetCookieList_ = value ? CookieList{Sequence<Cookie>{Cookie::Parse (*value)}} : optional<CookieList>{};
            } break;
        }
        return true;
    }
    else if (kHeaderNameEqualsComparer (headerName, HeaderName::kTransferEncoding)) {
        if (nRemovals != nullptr) {
            *nRemovals = (value == nullopt and fTransferEncoding_ != nullopt) ? 1 : 0;
        }
        this->transferEncoding (value ? TransferEncodings::Parse (*value) : optional<TransferEncodings>{});
        return true;
    }
    else if (kHeaderNameEqualsComparer (headerName, HeaderName::kVary)) {
        if (nRemovals != nullptr) {
            *nRemovals = (value == nullopt and fVary_ != nullopt) ? 1 : 0;
        }
        // a list's commas may have spaces or tabs around them (RFC 9110, 5.6.1)
        fVary_ = value ? Containers::Set<String>{value->Tokenize ({',', ' ', '\t'})} : optional<Containers::Set<String>>{};
        return true;
    }
    return false;
}

void Headers::SetExtras_ (const String& headerName, const optional<String>& value)
{
    AssertExternallySynchronizedChecker::WriteContext declareContext{fThisAssertExternallySynchronized_};
    if (value) {
        ThrowIfLineBreakOrNUL_ (headerName, *value);
    }
    fExtraHeaders_.RemoveAll ([=] (const auto& i) { return kHeaderNameEqualsComparer (i.fKey, headerName); });
    if (value) {
        fExtraHeaders_.Add (headerName, *value);
    }
}

void Headers::Set (const String& headerName, const optional<String>& value)
{
    if (value) {
        ThrowIfLineBreakOrNUL_ (headerName, *value);
    }
    if (UpdateBuiltin_ (AddOrSet::eSet, headerName, value)) {
        return;
    }
    SetExtras_ (headerName, value);
}

template <>
Sequence<KeyValuePair<String, String>> Headers::As () const
{
    AssertExternallySynchronizedChecker::ReadContext declareContext{fThisAssertExternallySynchronized_};
    Sequence<KeyValuePair<String, String>>           results;
    // control data first, as RFC 9110 (5.3) suggests
    if (fHost_) {
        results.Append ({HeaderName::kHost, *fHost_});
    }
    if (fDate_) {
        results.Append ({HeaderName::kDate, fDate_->Format (Time::DateTime::kHTTPDateFormat)});
    }
    if (fAcceptEncodings_) {
        results.Append ({HeaderName::kAcceptEncoding, fAcceptEncodings_->As<String> ()});
    }
    if (fAuthorization_) {
        results.Append ({HeaderName::kAuthorization, *fAuthorization_});
    }
    if (fCacheControl_) {
        results.Append ({HeaderName::kCacheControl, fCacheControl_->As<String> ()});
    }
    if (auto cl = this->contentLength ()) {
        results.Append ({HeaderName::kContentLength, "{}"_f(static_cast<long long> (*cl))});
    }
    if (fContentEncoding_) {
        results.Append ({HeaderName::kContentEncoding, fContentEncoding_->As<String> ()});
    }
    if (fContentType_) {
        results.Append ({HeaderName::kContentType, fContentType_->As<String> ()});
    }
    if (fCookieList_) {
        results.Append ({HeaderName::kCookie, fCookieList_->EncodeForCookieHeader ()});
    }
    if (auto et = ETag ()) {
        results.Append ({HeaderName::kETag, et->As<String> ()});
    }
    if (fIfNoneMatch_) {
        results.Append ({HeaderName::kIfNoneMatch, fIfNoneMatch_->As<String> ()});
    }
    if (fSetCookieList_) {
        // fSetCookieList_ produces multiple set-headers
        for (const auto& i : fSetCookieList_->cookieDetails ()) {
            results.Append ({HeaderName::kSetCookie, i.As<String> ()});
        }
    }
    if (auto tc = this->transferEncoding ()) {
        results.Append ({HeaderName::kTransferEncoding, tc->As<String> ()});
    }
    if (fVary_) {
        results.Append ({HeaderName::kVary, String::Join (*fVary_)});
    }
    results.AppendAll (fExtraHeaders_);
    return results;
}

template <>
Collection<KeyValuePair<String, String>> Headers::As () const
{
    return Collection<KeyValuePair<String, String>>{As<Sequence<KeyValuePair<String, String>>> ()};
}

template <>
Association<String, String> Headers::As () const
{
    return As<Sequence<KeyValuePair<String, String>>> ().As<Association<String, String>> (kHeaderNameEqualsComparer);
}

template <>
Mapping<String, String> Headers::As () const
{
    // NOTE - CAN be lossy conversion to Mapping, losing Set-Cookie's
    return As<Sequence<KeyValuePair<String, String>>> ().As<Mapping<String, String>> (kHeaderNameEqualsComparer);
}

String Headers::ToString (SensitiveData sensitiveData) const
{
    Association<String, String> headers = As<Association<String, String>> ();
    if (sensitiveData == eMaskSensitiveData) {
        auto isSensitive = [] (const String& name) {
            return kHeaderNameEqualsComparer (name, HeaderName::kAuthorization) or kHeaderNameEqualsComparer (name, "Proxy-Authorization"sv) or
                   kHeaderNameEqualsComparer (name, HeaderName::kCookie) or kHeaderNameEqualsComparer (name, HeaderName::kSetCookie);
        };
        Association<String, String> masked;
        for (const auto& i : headers) {
            masked.Add (i.fKey, isSensitive (i.fKey) ? "*"_k : i.fValue);
        }
        headers = masked;
    }
    return Characters::ToString (headers);
}
