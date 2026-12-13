/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#include "Stroika/Foundation/StroikaPreComp.h"

#include "Stroika/Foundation/Characters/Format.h"
#include "Stroika/Foundation/Characters/Number.h"
#include "Stroika/Foundation/Characters/ToString.h"
#include "Stroika/Foundation/Containers/Set.h"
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

Headers::Headers ()
    : acceptEncoding{[qStroika_Foundation_Common_Property_ExtraCaptureStuff] ([[maybe_unused]] const auto* property) -> optional<ContentEncodings> {
                         const Headers* thisObj = qStroika_Foundation_Common_Property_OuterObjPtr (property, &Headers::acceptEncoding);
                         AssertExternallySynchronizedChecker::ReadContext declareContext{thisObj->fThisAssertExternallySynchronized_};
                         return thisObj->fAcceptEncodings_;
                     },
                     [qStroika_Foundation_Common_Property_ExtraCaptureStuff] ([[maybe_unused]] auto* property, const auto& newAcceptEncodings) {
                         Headers* thisObj = qStroika_Foundation_Common_Property_OuterObjPtr (property, &Headers::acceptEncoding);
                         AssertExternallySynchronizedChecker::WriteContext declareContext{thisObj->fThisAssertExternallySynchronized_};
                         thisObj->fAcceptEncodings_ = newAcceptEncodings;
                     }}
    , accessControlAllowOrigin{
          [qStroika_Foundation_Common_Property_ExtraCaptureStuff] ([[maybe_unused]] const auto* property) -> optional<String> {
              const Headers* thisObj = qStroika_Foundation_Common_Property_OuterObjPtr (property, &Headers::accessControlAllowOrigin);
              AssertExternallySynchronizedChecker::ReadContext declareContext{thisObj->fThisAssertExternallySynchronized_};
              return thisObj->LookupOne (HeaderName::kAccessControlAllowOrigin);
          },
          [qStroika_Foundation_Common_Property_ExtraCaptureStuff] ([[maybe_unused]] auto* property, const auto& accessControlAllowOrigin) {
              Headers* thisObj = qStroika_Foundation_Common_Property_OuterObjPtr (property, &Headers::accessControlAllowOrigin);
              AssertExternallySynchronizedChecker::WriteContext declareContext{thisObj->fThisAssertExternallySynchronized_};
              thisObj->SetExtras_ (HeaderName::kAccessControlAllowOrigin, accessControlAllowOrigin);
          }}
    , allow{[qStroika_Foundation_Common_Property_ExtraCaptureStuff] ([[maybe_unused]] const auto* property) -> optional<Containers::Set<String>> {
                const Headers* thisObj = qStroika_Foundation_Common_Property_OuterObjPtr (property, &Headers::allow);
                AssertExternallySynchronizedChecker::ReadContext declareContext{thisObj->fThisAssertExternallySynchronized_};
                if (auto hdr = thisObj->LookupOne (HeaderName::kAllow)) {
                    return Containers::Set<String>{hdr->Tokenize ({','})};
                }
                return nullopt;
            },
            [qStroika_Foundation_Common_Property_ExtraCaptureStuff] ([[maybe_unused]] auto* property, const auto& allowed) {
                Headers* thisObj = qStroika_Foundation_Common_Property_OuterObjPtr (property, &Headers::allow);
                AssertExternallySynchronizedChecker::WriteContext declareContext{thisObj->fThisAssertExternallySynchronized_};
                thisObj->SetExtras_ (HeaderName::kAllow, allowed ? String::Join (*allowed) : optional<String>{});
            }}
    , authorization{[qStroika_Foundation_Common_Property_ExtraCaptureStuff] ([[maybe_unused]] const auto* property) -> optional<String> {
                        const Headers* thisObj = qStroika_Foundation_Common_Property_OuterObjPtr (property, &Headers::authorization);
                        AssertExternallySynchronizedChecker::ReadContext declareContext{thisObj->fThisAssertExternallySynchronized_};
                        return thisObj->fAuthorization_;
                    },
                    [qStroika_Foundation_Common_Property_ExtraCaptureStuff] ([[maybe_unused]] auto* property, const auto& newAuth) {
                        Headers* thisObj = qStroika_Foundation_Common_Property_OuterObjPtr (property, &Headers::authorization);
                        AssertExternallySynchronizedChecker::WriteContext declareContext{thisObj->fThisAssertExternallySynchronized_};
                        thisObj->fAuthorization_ = newAuth;
                    }}
    , cacheControl{[qStroika_Foundation_Common_Property_ExtraCaptureStuff] ([[maybe_unused]] const auto* property) -> optional<CacheControl> {
                       const Headers* thisObj = qStroika_Foundation_Common_Property_OuterObjPtr (property, &Headers::cacheControl);
                       AssertExternallySynchronizedChecker::ReadContext declareContext{thisObj->fThisAssertExternallySynchronized_};
                       return thisObj->fCacheControl_;
                   },
                   [qStroika_Foundation_Common_Property_ExtraCaptureStuff] ([[maybe_unused]] auto* property, const auto& cacheControl) {
                       Headers* thisObj = qStroika_Foundation_Common_Property_OuterObjPtr (property, &Headers::cacheControl);
                       AssertExternallySynchronizedChecker::WriteContext declareContext{thisObj->fThisAssertExternallySynchronized_};
                       thisObj->fCacheControl_ = cacheControl;
                   }}
    , connection{[qStroika_Foundation_Common_Property_ExtraCaptureStuff] ([[maybe_unused]] const auto* property) -> optional<ConnectionValue> {
                     const Headers* thisObj = qStroika_Foundation_Common_Property_OuterObjPtr (property, &Headers::connection);
                     AssertExternallySynchronizedChecker::ReadContext declareContext{thisObj->fThisAssertExternallySynchronized_};
                     if (auto connectionHdr = thisObj->LookupOne (HeaderName::kConnection)) {
                         if (kHeaderNameEqualsComparer (*connectionHdr, kKeepAlive_)) {
                             return eKeepAlive;
                         }
                         else if (kHeaderNameEqualsComparer (*connectionHdr, kClose_)) {
                             return eClose;
                         }
                     }
                     return nullopt;
                 },
                 [qStroika_Foundation_Common_Property_ExtraCaptureStuff] ([[maybe_unused]] auto* property, const auto& connectionValue) {
                     Headers* thisObj = qStroika_Foundation_Common_Property_OuterObjPtr (property, &Headers::connection);
                     AssertExternallySynchronizedChecker::WriteContext declareContext{thisObj->fThisAssertExternallySynchronized_};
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
                     thisObj->SetExtras_ (HeaderName::kConnection, v);
                 }}
    , contentEncoding{[qStroika_Foundation_Common_Property_ExtraCaptureStuff] ([[maybe_unused]] const auto* property) -> optional<ContentEncodings> {
                          const Headers* thisObj = qStroika_Foundation_Common_Property_OuterObjPtr (property, &Headers::contentEncoding);
                          AssertExternallySynchronizedChecker::ReadContext declareContext{thisObj->fThisAssertExternallySynchronized_};
                          return thisObj->fContentEncoding_;
                      },
                      [qStroika_Foundation_Common_Property_ExtraCaptureStuff] ([[maybe_unused]] auto* property, auto newContentEncoding) {
                          Headers* thisObj = qStroika_Foundation_Common_Property_OuterObjPtr (property, &Headers::contentEncoding);
                          AssertExternallySynchronizedChecker::WriteContext declareContext{thisObj->fThisAssertExternallySynchronized_};
                          thisObj->fContentEncoding_ = newContentEncoding;
                      }}
    , contentLength{[qStroika_Foundation_Common_Property_ExtraCaptureStuff] ([[maybe_unused]] const auto* property) -> optional<uint64_t> {
                        const Headers* thisObj = qStroika_Foundation_Common_Property_OuterObjPtr (property, &Headers::contentLength);
                        AssertExternallySynchronizedChecker::ReadContext declareContext{thisObj->fThisAssertExternallySynchronized_};
                        return thisObj->fContentLength_;
                    },
                    [qStroika_Foundation_Common_Property_ExtraCaptureStuff] ([[maybe_unused]] auto* property, auto contentLength) {
                        Headers* thisObj = qStroika_Foundation_Common_Property_OuterObjPtr (property, &Headers::contentLength);
                        AssertExternallySynchronizedChecker::WriteContext declareContext{thisObj->fThisAssertExternallySynchronized_};
                        thisObj->fContentLength_ = contentLength;
                    }}
    , contentType{[qStroika_Foundation_Common_Property_ExtraCaptureStuff] ([[maybe_unused]] const auto* property) {
                      const Headers* thisObj = qStroika_Foundation_Common_Property_OuterObjPtr (property, &Headers::contentType);
                      AssertExternallySynchronizedChecker::ReadContext declareContext{thisObj->fThisAssertExternallySynchronized_};
                      return thisObj->fContentType_;
                  },
                  [qStroika_Foundation_Common_Property_ExtraCaptureStuff] ([[maybe_unused]] auto* property, const auto& contentType) {
                      Headers* thisObj = qStroika_Foundation_Common_Property_OuterObjPtr (property, &Headers::contentType);
                      AssertExternallySynchronizedChecker::WriteContext declareContext{thisObj->fThisAssertExternallySynchronized_};
                      thisObj->fContentType_ = contentType;
                  }}
    , contentDisposition{[qStroika_Foundation_Common_Property_ExtraCaptureStuff] ([[maybe_unused]] const auto* property) -> optional<String> {
                             const Headers* thisObj = qStroika_Foundation_Common_Property_OuterObjPtr (property, &Headers::contentDisposition);
                             AssertExternallySynchronizedChecker::ReadContext declareContext{thisObj->fThisAssertExternallySynchronized_};
                             return thisObj->LookupOne (HeaderName::kContentDisposition);
                         },
                         [qStroika_Foundation_Common_Property_ExtraCaptureStuff] ([[maybe_unused]] auto* property, const auto& hdrVal) {
                             Headers* thisObj = qStroika_Foundation_Common_Property_OuterObjPtr (property, &Headers::contentDisposition);
                             AssertExternallySynchronizedChecker::WriteContext declareContext{thisObj->fThisAssertExternallySynchronized_};
                             thisObj->SetExtras_ (HeaderName::kContentDisposition, hdrVal);
                         }}
    , date{[qStroika_Foundation_Common_Property_ExtraCaptureStuff] ([[maybe_unused]] const auto* property) {
               const Headers* thisObj = qStroika_Foundation_Common_Property_OuterObjPtr (property, &Headers::date);
               AssertExternallySynchronizedChecker::ReadContext declareContext{thisObj->fThisAssertExternallySynchronized_};
               return thisObj->fDate_;
           },
           [qStroika_Foundation_Common_Property_ExtraCaptureStuff] ([[maybe_unused]] auto* property, const auto& d) {
               Headers* thisObj = qStroika_Foundation_Common_Property_OuterObjPtr (property, &Headers::date);
               AssertExternallySynchronizedChecker::WriteContext declareContext{thisObj->fThisAssertExternallySynchronized_};
               thisObj->fDate_ = d ? d->AsUTC () : d;
           }}
    , cookie{[qStroika_Foundation_Common_Property_ExtraCaptureStuff] ([[maybe_unused]] const auto* property) {
                 const Headers* thisObj = qStroika_Foundation_Common_Property_OuterObjPtr (property, &Headers::cookie);
                 AssertExternallySynchronizedChecker::ReadContext declareContext{thisObj->fThisAssertExternallySynchronized_};
                 return Memory::NullCoalesce (thisObj->fCookieList_);
             },
             [qStroika_Foundation_Common_Property_ExtraCaptureStuff] ([[maybe_unused]] auto* property, const auto& cookies) {
                 Headers* thisObj = qStroika_Foundation_Common_Property_OuterObjPtr (property, &Headers::cookie);
                 AssertExternallySynchronizedChecker::WriteContext declareContext{thisObj->fThisAssertExternallySynchronized_};
                 thisObj->fCookieList_ = cookies.cookieDetails ().empty () ? optional<CookieList>{} : cookies;
             }}
    , ETag{[qStroika_Foundation_Common_Property_ExtraCaptureStuff] ([[maybe_unused]] const auto* property) {
               const Headers* thisObj = qStroika_Foundation_Common_Property_OuterObjPtr (property, &Headers::ETag);
               AssertExternallySynchronizedChecker::ReadContext declareContext{thisObj->fThisAssertExternallySynchronized_};
               return thisObj->fETag_;
           },
           [qStroika_Foundation_Common_Property_ExtraCaptureStuff] ([[maybe_unused]] auto* property, const auto& etag) {
               Headers* thisObj = qStroika_Foundation_Common_Property_OuterObjPtr (property, &Headers::ETag);
               AssertExternallySynchronizedChecker::WriteContext declareContext{thisObj->fThisAssertExternallySynchronized_};
               thisObj->fETag_ = etag;
           }}
    , host{[qStroika_Foundation_Common_Property_ExtraCaptureStuff] ([[maybe_unused]] const auto* property) {
               const Headers* thisObj = qStroika_Foundation_Common_Property_OuterObjPtr (property, &Headers::host);
               AssertExternallySynchronizedChecker::ReadContext declareContext{thisObj->fThisAssertExternallySynchronized_};
               return thisObj->fHost_;
           },
           [qStroika_Foundation_Common_Property_ExtraCaptureStuff] ([[maybe_unused]] auto* property, const auto& host) {
               Headers* thisObj = qStroika_Foundation_Common_Property_OuterObjPtr (property, &Headers::host);
               AssertExternallySynchronizedChecker::WriteContext declareContext{thisObj->fThisAssertExternallySynchronized_};
               thisObj->fHost_ = host;
           }}
    , ifNoneMatch{[qStroika_Foundation_Common_Property_ExtraCaptureStuff] ([[maybe_unused]] const auto* property) {
                      const Headers* thisObj = qStroika_Foundation_Common_Property_OuterObjPtr (property, &Headers::ifNoneMatch);
                      AssertExternallySynchronizedChecker::ReadContext declareContext{thisObj->fThisAssertExternallySynchronized_};
                      return thisObj->fIfNoneMatch_;
                  },
                  [qStroika_Foundation_Common_Property_ExtraCaptureStuff] ([[maybe_unused]] auto* property, const auto& ifNoneMatch) {
                      Headers* thisObj = qStroika_Foundation_Common_Property_OuterObjPtr (property, &Headers::ifNoneMatch);
                      AssertExternallySynchronizedChecker::WriteContext declareContext{thisObj->fThisAssertExternallySynchronized_};
                      thisObj->fIfNoneMatch_ = ifNoneMatch;
                  }}
    , keepAlive{[qStroika_Foundation_Common_Property_ExtraCaptureStuff] ([[maybe_unused]] const auto* property) -> optional<HTTP::KeepAlive> {
                    const Headers* thisObj = qStroika_Foundation_Common_Property_OuterObjPtr (property, &Headers::keepAlive);
                    AssertExternallySynchronizedChecker::ReadContext declareContext{thisObj->fThisAssertExternallySynchronized_};
                    if (auto hdrValue = thisObj->LookupOne (HeaderName::kKeepAlive)) {
                        return HTTP::KeepAlive::Parse (*hdrValue);
                    }
                    return nullopt;
                },
                [qStroika_Foundation_Common_Property_ExtraCaptureStuff] ([[maybe_unused]] auto* property, const auto& keepAliveValue) {
                    Headers*         thisObj = qStroika_Foundation_Common_Property_OuterObjPtr (property, &Headers::keepAlive);
                    optional<String> v;
                    if (keepAliveValue) {
                        v = keepAliveValue->AsValue ();
                    }
                    thisObj->SetExtras_ (HeaderName::kKeepAlive, v);
                }}
    , location{[qStroika_Foundation_Common_Property_ExtraCaptureStuff] ([[maybe_unused]] const auto* property) -> optional<URI> {
                   const Headers* thisObj = qStroika_Foundation_Common_Property_OuterObjPtr (property, &Headers::location);
                   AssertExternallySynchronizedChecker::ReadContext declareContext{thisObj->fThisAssertExternallySynchronized_};
                   if (auto hdr = thisObj->LookupOne (HeaderName::kLocation)) {
                       return URI::Parse (*hdr);
                   }
                   return nullopt;
               },
               [qStroika_Foundation_Common_Property_ExtraCaptureStuff] ([[maybe_unused]] auto* property, const optional<URI>& location) {
                   Headers* thisObj = qStroika_Foundation_Common_Property_OuterObjPtr (property, &Headers::location);
                   thisObj->SetExtras_ (HeaderName::kLocation, location ? location->As<String> () : optional<String>{});
               }}
    , origin{[qStroika_Foundation_Common_Property_ExtraCaptureStuff] ([[maybe_unused]] const auto* property) -> optional<URI> {
                 const Headers* thisObj = qStroika_Foundation_Common_Property_OuterObjPtr (property, &Headers::origin);
                 AssertExternallySynchronizedChecker::ReadContext declareContext{thisObj->fThisAssertExternallySynchronized_};
                 if (auto hdr = thisObj->LookupOne (HeaderName::kOrigin)) {
                     return URI::Parse (*hdr);
                 }
                 return nullopt;
             },
             [qStroika_Foundation_Common_Property_ExtraCaptureStuff] ([[maybe_unused]] auto* property, const optional<URI>& origin) {
                 Headers* thisObj = qStroika_Foundation_Common_Property_OuterObjPtr (property, &Headers::origin);
                 thisObj->SetExtras_ (HeaderName::kOrigin, origin ? origin->As<String> () : optional<String>{});
             }}
    , server{[qStroika_Foundation_Common_Property_ExtraCaptureStuff] ([[maybe_unused]] const auto* property) -> optional<String> {
                 const Headers* thisObj = qStroika_Foundation_Common_Property_OuterObjPtr (property, &Headers::server);
                 AssertExternallySynchronizedChecker::ReadContext declareContext{thisObj->fThisAssertExternallySynchronized_};
                 return thisObj->LookupOne (HeaderName::kServer);
             },
             [qStroika_Foundation_Common_Property_ExtraCaptureStuff] ([[maybe_unused]] auto* property, const optional<String>& server) {
                 Headers* thisObj = qStroika_Foundation_Common_Property_OuterObjPtr (property, &Headers::server);
                 AssertExternallySynchronizedChecker::WriteContext declareContext{thisObj->fThisAssertExternallySynchronized_};
                 thisObj->SetExtras_ (HeaderName::kServer, server);
             }}
    , setCookie{[qStroika_Foundation_Common_Property_ExtraCaptureStuff] ([[maybe_unused]] const auto* property) {
                    const Headers* thisObj = qStroika_Foundation_Common_Property_OuterObjPtr (property, &Headers::setCookie);
                    AssertExternallySynchronizedChecker::ReadContext declareContext{thisObj->fThisAssertExternallySynchronized_};
                    return Memory::NullCoalesce (thisObj->fSetCookieList_);
                },
                [qStroika_Foundation_Common_Property_ExtraCaptureStuff] ([[maybe_unused]] auto* property, const auto& cookies) {
                    Headers* thisObj = qStroika_Foundation_Common_Property_OuterObjPtr (property, &Headers::setCookie);
                    AssertExternallySynchronizedChecker::WriteContext declareContext{thisObj->fThisAssertExternallySynchronized_};
                    thisObj->fSetCookieList_ = cookies.cookieDetails ().empty () ? optional<CookieList>{} : cookies;
                }}
    , transferEncoding{[qStroika_Foundation_Common_Property_ExtraCaptureStuff] ([[maybe_unused]] const auto* property) {
                           const Headers* thisObj = qStroika_Foundation_Common_Property_OuterObjPtr (property, &Headers::transferEncoding);
                           AssertExternallySynchronizedChecker::ReadContext declareContext{thisObj->fThisAssertExternallySynchronized_};
                           return thisObj->fTransferEncoding_;
                       },
                       [qStroika_Foundation_Common_Property_ExtraCaptureStuff] ([[maybe_unused]] auto* property, const auto& newTransferEncodings) {
                           Headers* thisObj = qStroika_Foundation_Common_Property_OuterObjPtr (property, &Headers::transferEncoding);
                           AssertExternallySynchronizedChecker::WriteContext declareContext{thisObj->fThisAssertExternallySynchronized_};
                           if (newTransferEncodings && newTransferEncodings->length () == 1 &&
                               newTransferEncodings->Contains (TransferEncoding::kIdentity)) {
                               thisObj->fTransferEncoding_ = nullopt;
                           }
                           else {
                               thisObj->fTransferEncoding_ = newTransferEncodings;
                           }
                       }}
    , vary{[qStroika_Foundation_Common_Property_ExtraCaptureStuff] ([[maybe_unused]] const auto* property) -> optional<Containers::Set<String>> {
               const Headers* thisObj = qStroika_Foundation_Common_Property_OuterObjPtr (property, &Headers::vary);
               AssertExternallySynchronizedChecker::ReadContext declareContext{thisObj->fThisAssertExternallySynchronized_};
               return thisObj->fVary_;
           },
           [qStroika_Foundation_Common_Property_ExtraCaptureStuff] ([[maybe_unused]] auto* property, const optional<Containers::Set<String>>& vary) {
               Headers* thisObj = qStroika_Foundation_Common_Property_OuterObjPtr (property, &Headers::vary);
               AssertExternallySynchronizedChecker::WriteContext declareContext{thisObj->fThisAssertExternallySynchronized_};
               thisObj->fVary_ = vary;
           }}
{
}

Headers::Headers (const Headers& src)
    : Headers{}
{
    AssertExternallySynchronizedChecker::ReadContext declareContext{src.fThisAssertExternallySynchronized_};
    // NOTE properties and fields refer to the same thing. COULD copy properties, but cheaper to just 'initialize' the fields
    // However, cannot mix initialize with calling delegated CTOR, so do the slightly more inefficient way to avoid duplicative code
    fExtraHeaders_     = src.fExtraHeaders_;
    fAcceptEncodings_  = src.fAcceptEncodings_;
    fAuthorization_    = src.fAuthorization_;
    fCacheControl_     = src.fCacheControl_;
    fContentEncoding_  = src.fContentEncoding_;
    fContentType_      = src.fContentType_;
    fCookieList_       = src.fCookieList_;
    fDate_             = src.fDate_;
    fHost_             = src.fHost_;
    fIfNoneMatch_      = src.fIfNoneMatch_;
    fSetCookieList_    = src.fSetCookieList_;
    fTransferEncoding_ = src.fTransferEncoding_;
    fVary_             = src.fVary_;
    // for extended properties, we must call the property function to get the callbacks called
    fContentLength_ = src.contentLength ();
    fETag_          = src.ETag ();
}

Headers::Headers (Headers&& src)
    : Headers{}
{
    AssertExternallySynchronizedChecker::WriteContext declareContext{src.fThisAssertExternallySynchronized_};
    // NOTE properties and fields refer to the same thing. COULD copy properties, but cheaper to just 'initialize' the fields
    // However, cannot mix initialize with calling delegated CTOR, so do the slightly more inefficent way to avoid duplicative code
    fExtraHeaders_     = move (src.fExtraHeaders_);
    fAcceptEncodings_  = move (src.fAcceptEncodings_);
    fAuthorization_    = move (src.fAuthorization_);
    fCacheControl_     = move (src.fCacheControl_);
    fContentEncoding_  = move (src.fContentEncoding_);
    fContentType_      = move (src.fContentType_);
    fCookieList_       = move (src.fCookieList_);
    fDate_             = move (src.fDate_);
    fHost_             = move (src.fHost_);
    fIfNoneMatch_      = move (src.fIfNoneMatch_);
    fSetCookieList_    = move (src.fSetCookieList_);
    fTransferEncoding_ = move (src.fTransferEncoding_);
    fVary_             = move (src.fVary_);
    // for extended properties, we must call the property function to get the callbacks called
    fContentLength_ = src.contentLength ();
    fETag_          = src.ETag ();
}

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

Headers& Headers::operator= (const Headers& rhs)
{
    AssertExternallySynchronizedChecker::ReadContext  critSec1{rhs.fThisAssertExternallySynchronized_};
    AssertExternallySynchronizedChecker::WriteContext critSec2{fThisAssertExternallySynchronized_};
    if (this != &rhs) {
        fExtraHeaders_     = rhs.fExtraHeaders_;
        fAcceptEncodings_  = rhs.fAcceptEncodings_;
        fAuthorization_    = rhs.fAuthorization_;
        fCacheControl_     = rhs.fCacheControl_;
        fContentLength_    = rhs.fContentLength_;
        fContentEncoding_  = rhs.fContentEncoding_;
        fContentType_      = rhs.fContentType_;
        fCookieList_       = rhs.fCookieList_;
        fDate_             = rhs.fDate_;
        fETag_             = rhs.fETag_;
        fHost_             = rhs.fHost_;
        fIfNoneMatch_      = rhs.fIfNoneMatch_;
        fSetCookieList_    = rhs.fSetCookieList_;
        fTransferEncoding_ = rhs.fTransferEncoding_;
        fVary_             = rhs.fVary_;
    }
    return *this;
}

Headers& Headers::operator= (Headers&& rhs) noexcept
{
    AssertExternallySynchronizedChecker::WriteContext critSec1{rhs.fThisAssertExternallySynchronized_};
    AssertExternallySynchronizedChecker::WriteContext critSec2{fThisAssertExternallySynchronized_};
    if (this != &rhs) {
        fExtraHeaders_     = move (rhs.fExtraHeaders_);
        fAcceptEncodings_  = move (rhs.fAcceptEncodings_);
        fAuthorization_    = move (rhs.fAuthorization_);
        fCacheControl_     = move (rhs.fCacheControl_);
        fContentLength_    = move (rhs.fContentLength_);
        fContentEncoding_  = move (rhs.fContentEncoding_);
        fContentType_      = move (rhs.fContentType_);
        fCookieList_       = move (rhs.fCookieList_);
        fDate_             = move (rhs.fDate_);
        fETag_             = move (rhs.fETag_);
        fHost_             = move (rhs.fHost_);
        fIfNoneMatch_      = move (rhs.fIfNoneMatch_);
        fSetCookieList_    = move (rhs.fSetCookieList_);
        fTransferEncoding_ = move (rhs.fTransferEncoding_);
        fVary_             = move (rhs.fVary_);
    }
    return *this;
}

#if qStroika_Foundation_Debug_AssertExternallySynchronizedChecker_Enabled
void Headers::SetAssertExternallySynchronizedCheckerContext (const shared_ptr<AssertExternallySynchronizedChecker::SharedContext>& sharedContext)
{
    fThisAssertExternallySynchronized_.SetAssertExternallySynchronizedCheckerContext (sharedContext);
}
#endif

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
        this->contentLength = *cl;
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
        this->contentEncoding = value ? ContentEncodings::Parse (*value) : optional<ContentEncodings>{};
        return true;
    }
    else if (kHeaderNameEqualsComparer (headerName, HeaderName::kContentLength)) {
        if (nRemovals != nullptr) {
            *nRemovals = (value == nullopt and fContentLength_ != nullopt) ? 1 : 0;
        }
        this->contentLength = value ? ParseContentLength_ (*value) : optional<uint64_t>{};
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
        this->transferEncoding = value ? TransferEncodings::Parse (*value) : optional<TransferEncodings>{};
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
    fExtraHeaders_.RemoveAll ([=] (const auto& i) { return kHeaderNameEqualsComparer (i.fKey, headerName); });
    if (value) {
        fExtraHeaders_.Add (headerName, *value);
    }
}

void Headers::Set (const String& headerName, const optional<String>& value)
{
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
