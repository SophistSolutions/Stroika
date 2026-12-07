/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#include "Stroika/Frameworks/StroikaPreComp.h"

#include "Stroika/Foundation/Characters/StringBuilder.h"
#include "Stroika/Foundation/Characters/ToString.h"

#include "JSONRPC.h"

using namespace Stroika::Foundation;
using namespace Stroika::Foundation::Characters;

using namespace Stroika::Frameworks;
using namespace Stroika::Frameworks::WebService;

// Set to 1 to turn on aggressive noisy DbgTrace in this module
#define USE_NOISY_TRACE_IN_THIS_MODULE_ 0

/*
********************************************************************************
****************************** JSONRPC::Error **********************************
********************************************************************************
*/

nonvirtual String JSONRPC::Error::ToString () const
{
    StringBuilder sb;
    sb << "{"sv;
    sb << "code: "sv << code << " ,"sv;
    sb << "message: "sv << message << " ,"sv;
    if (data) {
        sb << "data: "sv << data;
    }
    sb << "}"sv;
    return sb;
}
