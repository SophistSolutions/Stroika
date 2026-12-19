/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#include "Stroika/Foundation/StroikaPreComp.h"

#include <algorithm>
#include <cstdlib>

#include "Stroika/Foundation/Characters/Format.h"
#include "Stroika/Foundation/Characters/StringBuilder.h"
#include "Stroika/Foundation/Characters/ToString.h"
#include "Stroika/Foundation/Containers/Common.h"
#include "Stroika/Foundation/Debug/Assertions.h"
#include "Stroika/Foundation/Debug/Trace.h"
#include "Stroika/Foundation/Execution/Throw.h"
#include "Stroika/Foundation/IO/Network/HTTP/Headers.h"
#include "Stroika/Foundation/IO/Network/HTTP/Versions.h"

#include "Request.h"

using std::byte;

using namespace Stroika::Foundation;
using namespace Stroika::Foundation::Characters;
using namespace Stroika::Foundation::Containers;
using namespace Stroika::Foundation::Streams;

using namespace Stroika::Foundation::IO::Network::HTTP;

using Debug::AssertExternallySynchronizedChecker;

// Set to 1 to turn on aggressive noisy DbgTrace in this module
#define USE_NOISY_TRACE_IN_THIS_MODULE_ 0

/*
 ********************************************************************************
 ******************* IO::Network::HTTP::Request *********************************
 ********************************************************************************
 */

static_assert (not copyable<Request>); // ensure 'Satisfies Concepts' valid
static_assert (movable<Request>);

void Request::SetHTTPVersion_ (const String& versionOrVersionLabel)
{
    AssertExternallySynchronizedChecker::WriteContext declareContext{_fThisAssertExternallySynchronized};
    static const String                               kLabeled_10_{"HTTP/1.0"sv};
    static const String                               kLabeled_11_{"HTTP/1.1"sv};
    auto                                              versionStringComparer = String::EqualsComparer{Characters::eCaseInsensitive};
    if (versionOrVersionLabel == kLabeled_11_ or versionOrVersionLabel == IO::Network::HTTP::Versions::kOnePointOne or
        versionStringComparer (versionOrVersionLabel, kLabeled_11_)) {
        fHTTPVersion_ = IO::Network::HTTP::Versions::kOnePointOne;
    }
    else if (versionOrVersionLabel == kLabeled_10_ or versionOrVersionLabel == IO::Network::HTTP::Versions::kOnePointZero or
             versionStringComparer (versionOrVersionLabel, kLabeled_10_)) {
        fHTTPVersion_ = IO::Network::HTTP::Versions::kOnePointZero;
    }
    else if (versionOrVersionLabel.StartsWith ("HTTP/"sv, Characters::eCaseInsensitive)) {
        fHTTPVersion_ = versionOrVersionLabel.SubString (5);
    }
    else {
        fHTTPVersion_ = versionOrVersionLabel;
    }
}

#if qStroika_Foundation_Debug_AssertExternallySynchronizedChecker_Enabled
void Request::SetAssertExternallySynchronizedCheckerContext (const shared_ptr<Debug::AssertExternallySynchronizedChecker::SharedContext>& sharedContext)
{
    _fThisAssertExternallySynchronized.SetAssertExternallySynchronizedCheckerContext (sharedContext);
    fHeaders_.SetAssertExternallySynchronizedCheckerContext (sharedContext);
}
#endif

String Request::ToString (SensitiveData sensitiveData) const
{
    Debug::AssertExternallySynchronizedChecker::ReadContext declareContext{_fThisAssertExternallySynchronized};
    StringBuilder                                           sb;
    sb << "{"sv;
    sb << "HTTPVersion: "sv << fHTTPVersion_;
    sb << ", method: "sv << fMethod_;
    sb << ", URL: "sv << Characters::ToString (fURL_, sensitiveData);
    sb << ", headers: "sv << Characters::ToString (fHeaders_, sensitiveData);
    sb << "}"sv;
    return sb;
}
