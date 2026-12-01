/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#include "Stroika/Foundation/StroikaPreComp.h"

#include "Stroika/Foundation/Characters/StringBuilder.h"
#include "Stroika/Foundation/Characters/ToString.h"
#include "Stroika/Foundation/IO/Network/HTTP/Headers.h"
#include "Stroika/Foundation/Memory/Optional.h"

#include "Request.h"

using namespace Stroika::Foundation;
using namespace Stroika::Foundation::Characters;
using namespace Stroika::Foundation::Memory;
using namespace Stroika::Foundation::IO::Network;
using namespace Stroika::Foundation::IO::Network::Transfer;

/*
 ********************************************************************************
 ******************************* Transfer::Request ******************************
 ********************************************************************************
 */

optional<InternetMediaType> Request::GetContentType () const
{
    return fOverrideHeaders.contentType ();
}

void Request::SetContentType (const optional<InternetMediaType>& ct)
{
    fOverrideHeaders.contentType = ct;
}

TypedBLOB Request::GetTypedBLOB () const
{
    return TypedBLOB{.fData = fData, .fType = GetContentType ()};
}

void Request::SetTypedBLOB (const TypedBLOB& tb)
{
    fData = tb.fData;
    SetContentType (tb.fType);
}

String Request::ToString (SensitiveData sensitiveData) const
{
    StringBuilder sb;
    sb << "{"sv;
    sb << "method: "sv << fMethod << ","sv;
    sb << "authorityRelativeURL: "sv << Characters::ToString (fAuthorityRelativeURL, sensitiveData) << ","sv;
    sb << "overrideHeaders: "sv << Characters::ToString (fOverrideHeaders, sensitiveData) << ","sv;
    if (sensitiveData == eMaskSensitiveData) {
        sb << "data: "sv << fData.size () << " bytes,"sv;
    }
    else {
        sb << "data: "sv << fData << ","sv;
    }
    sb << "}"sv;
    return sb;
}
