/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#include "Stroika/Foundation/StroikaPreComp.h"

#include <cstdlib>
#include <iostream>

#include "Stroika/Foundation/Characters/ToString.h"
#include "Stroika/Foundation/Debug/Visualizations.h"
#include "Stroika/Foundation/Execution/Throw.h"

#include "Collection.h"
#include "Mapping.h"
#include "Sequence.h"
#include "Set.h"

using namespace std;

using namespace Stroika::Foundation::Characters;

int main ([[maybe_unused]] int argc, [[maybe_unused]] const char* argv[])
{
    try {
        Samples::Containers::Collection::RunDemo ();
        Samples::Containers::Mapping::RunDemo ();
        Samples::Containers::Set::RunDemo ();
        Samples::Containers::Sequence::RunDemo ();
        return EXIT_SUCCESS;
    }
    catch (...) {
        IgnoreExceptionsForCall (cerr << endl << "EXCEPTION: {}"_f(current_exception ()) << endl);
        return EXIT_FAILURE;
    }
}
