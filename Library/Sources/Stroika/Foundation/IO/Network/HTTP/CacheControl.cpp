/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#include "Stroika/Foundation/StroikaPreComp.h"

#include "Stroika/Foundation/Characters/Format.h"
#include "Stroika/Foundation/Characters/Number.h"
#include "Stroika/Foundation/Characters/StringBuilder.h"
#include "Stroika/Foundation/Streams/BinaryToText.h"
#include "Stroika/Foundation/Traversal/DiscreteRange.h"

#include "CacheControl.h"

using namespace Stroika::Foundation;
using namespace Stroika::Foundation::Characters;
using namespace Stroika::Foundation::Containers;
using namespace Stroika::Foundation::Common;
using namespace Stroika::Foundation::IO::Network::HTTP;
using namespace Stroika::Foundation::Traversal;

/*
 ********************************************************************************
 *************************** HTTP::CacheControl *********************************
 ********************************************************************************
 */

CacheControl CacheControl::Parse (const String& headerValue)
{
    CacheControl r;
    /*
     *  RFC 9111's delta-seconds (1.2.2): digits, sent as a token or a quoted-string (recipients accept both: 5.2). One too big for
     *  31 bits reads as kMaximumAgeValue (1.2.2); anything else - not digits, a sign included - as 0, the strictest reading (for
     *  max-age, stale).
     */
    auto parseInt = [] (const String& arg) -> uint32_t {
        String digits = arg.size () >= 2 and arg.StartsWith ("\""sv) and arg.EndsWith ("\""sv) ? arg.SubString (1, arg.size () - 1) : arg;
        return min (Number::ParseQuietly<uint32_t> (digits, {.fAcceptSign = false, .fSaturate = true}).value_or (0), kMaximumAgeValue);
    };
    for (const String& v : headerValue.Tokenize ({',', ' '})) {
        // https://developer.mozilla.org/en-US/docs/Web/HTTP/Headers/Cache-Control case insensitive
        Assert (not v.empty ());
        Sequence<String> vv = v.Tokenize ({'='});
        Assert (not vv.empty ()); // cuz the first tokenize will never return an empty item
        String token = vv[0];
        for (const Cacheability& sr : DiscreteRange<Cacheability>::FullRange ()) {
            if (String::EqualsComparer{eCaseInsensitive}(token, Characters::ToString (sr))) {
                r.fCacheability = sr;
                goto DoneWithV;
            }
        }
        if (String::EqualsComparer{eCaseInsensitive}(token, "must-revalidate"sv)) {
            r.fMustRevalidate = true;
        }
        else if (String::EqualsComparer{eCaseInsensitive}(token, "immutable"sv)) {
            r.fImmutable = true;
        }
        else if (String::EqualsComparer{eCaseInsensitive}(token, "no-transform"sv)) {
            r.fNoTransform = true;
        }
        else if (String::EqualsComparer{eCaseInsensitive}(token, "only-if-cached"sv)) {
            r.fOnlyIfCached = true;
        }
        else if (String::EqualsComparer{eCaseInsensitive}(token, "age"sv) && vv.length () >= 2) {
            r.fAge = parseInt (vv[1]);
        }
        else if (String::EqualsComparer{eCaseInsensitive}(token, "max-age"sv) && vv.length () >= 2) {
            r.fMaxAge = parseInt (vv[1]);
        }
        else if (String::EqualsComparer{eCaseInsensitive}(token, "s-maxage"sv) && vv.length () >= 2) {
            r.fSharedMaxAge = static_cast<int> (parseInt (vv[1]));
        }
        else if (String::EqualsComparer{eCaseInsensitive}(token, "max-stale"sv)) {
            MaxStale m;
            if (vv.length () >= 2) {
                m.fAmount = static_cast<int> (parseInt (vv[1]));
            }
            r.fMaxStale = m;
        }
        else if (String::EqualsComparer{eCaseInsensitive}(token, "min-fresh"sv) && vv.length () >= 2) {
            r.fMinFresh = static_cast<int> (parseInt (vv[1]));
        }
    DoneWithV:;
    }
    return r;
}

template <>
String CacheControl::As () const
{
    StringBuilder sb;
    auto          handleComma = [&] () {
        if (not sb.empty ()) {
            sb << ", "sv;
        }
    };
    if (fCacheability) {
        sb << *fCacheability;
    }
    if (fMustRevalidate) {
        handleComma ();
        sb << "must-revalidate"sv;
    }
    if (fImmutable) {
        handleComma ();
        sb << "immutable"sv;
    }
    if (fNoTransform) {
        handleComma ();
        sb << "no-transform"sv;
    }
    if (fOnlyIfCached) {
        handleComma ();
        sb << "only-if-cached"sv;
    }
    if (fAge) {
        handleComma ();
        sb << "age={}"_f(*fAge);
    }
    if (fMaxAge) {
        handleComma ();
        sb << "max-age={}"_f(*fMaxAge);
    }
    if (fSharedMaxAge) {
        handleComma ();
        sb << "s-maxage={}"_f(*fSharedMaxAge);
    }
    if (fMaxStale) {
        handleComma ();
        sb << "max-stale"sv;
        if (fMaxStale->fAmount) {
            sb << "={}"_f(*fMaxStale->fAmount);
        }
    }
    if (fMinFresh) {
        handleComma ();
        sb << "min-fresh={}"_f(*fMinFresh);
    }
    return sb;
}
