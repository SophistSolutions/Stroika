/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#include "Stroika/Foundation/Characters/ToString.h"

namespace Stroika::Foundation::IO::Network {

    /*
     ********************************************************************************
     ******************************** InterfaceIndex ********************************
     ********************************************************************************
     */

    constexpr InterfaceIndex::InterfaceIndex (unsigned int number) noexcept
        : fNumber_{number}
    {
    }
    constexpr unsigned int InterfaceIndex::GetNumber () const noexcept
    {
        return fNumber_;
    }
    inline Characters::String InterfaceIndex::ToString () const
    {
        return Characters::ToString (fNumber_);
    }

}
