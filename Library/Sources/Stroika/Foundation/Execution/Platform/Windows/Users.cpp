/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#include "Stroika/Foundation/StroikaPreComp.h"

#include <Windows.h>

#include "Stroika/Foundation/Execution/Platform/Windows/Exception.h"

#include "Users.h"

using namespace Stroika::Foundation;
using namespace Stroika::Foundation::Execution;
using namespace Stroika::Foundation::Execution::Platform::Windows;

using Characters::SDKChar;
using Characters::String;

/*
 ********************************************************************************
 *********************** Platform::Windows::SID22UserName ***********************
 ********************************************************************************
 */

String Platform::Windows::SID22UserName (PSID sid)
{
    SID_NAME_USE                            iUse{};
    Stroika_ATTRIBUTE_INDETERMINATE SDKChar name[1024];
    Stroika_ATTRIBUTE_INDETERMINATE SDKChar domain[1024];
    DWORD                                   nameLen{static_cast<DWORD> (std::size (name))};
    DWORD                                   domainLen{static_cast<DWORD> (std::size (domain))};
    ThrowIfZeroGetLastError (::LookupAccountSid (nullptr, sid, name, &nameLen, domain, &domainLen, &iUse));
    if (domainLen == 0) {
        return String::FromSDKString (name);
    }
    else {
        return String::FromSDKString (name) + "@"sv + String::FromSDKString (domain);
    }
}
