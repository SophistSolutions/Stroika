/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#include "Stroika/Frameworks/StroikaPreComp.h"

#include "CaptureSet.h"

using namespace Stroika::Foundation;

using namespace Stroika::Frameworks;
using namespace Stroika::Frameworks::SystemPerformance;

/*
 ********************************************************************************
 *********************** SystemPerformance::CaptureSet **************************
 ********************************************************************************
 */

CaptureSet::CaptureSet (const Duration& period, const Set<Instrument>& instruments)
    : fInstruments_ (instruments)
    , fPeriod_ (period)
{
}
