/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#include "Stroika/Frameworks/StroikaPreComp.h"

#include <cstdlib>
#include <iostream>

#include "Stroika/Foundation/Characters/ToString.h"
#include "Stroika/Foundation/Debug/Visualizations.h"
#include "Stroika/Foundation/Execution/Throw.h"

#include "ObjectVariantMapper.h"

using namespace std;

using namespace Stroika::Foundation;
using namespace Stroika::Foundation::Characters;

int main ([[maybe_unused]] int argc, [[maybe_unused]] const char* argv[])
{
    try {
        Samples::Serialization::ObjectVariantMapper::RunDemo ();
        return EXIT_SUCCESS;
    }
    catch (...) {
        IgnoreExceptionsForCall (cerr << endl << "EXCEPTION: {}"_f(current_exception ()) << endl);
        return EXIT_FAILURE;
    }
}
