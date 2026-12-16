/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#include "Stroika/Foundation/StroikaPreComp.h"

#include "EOFException.h"

using namespace Stroika::Foundation;
using namespace Stroika::Foundation::Characters;
using namespace Stroika::Foundation::Streams;

/*
 ********************************************************************************
 *************************** Streams::EOFException ******************************
 ********************************************************************************
 */

EOFException::EOFException (EOFRead read)
    : inherited{read == ePartialRead ? "End-Of-Stream (partial read)"sv : "End-Of-Stream"sv}
    , fPartialReadCompleted_{read == ePartialRead}
{
}

EOFException::EOFException (bool partialReadCompleted)
    : EOFException{partialReadCompleted ? ePartialRead : eNothingRead}
{
}
