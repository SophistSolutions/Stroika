/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#ifndef _Stroika_Foundation_Characters_SensitiveData_h_
#define _Stroika_Foundation_Characters_SensitiveData_h_ 1

#include "Stroika/Foundation/StroikaPreComp.h"

#include <cstdint>

namespace Stroika::Foundation::Characters {

    /**
     *  \brief Whether a ToString () shows what is security sensitive - a password, a token, a URL's query - or masks it ('*')
     *
     *  What ToString () prints may reach a log, a trace file, or an exception's message - and from there a client. So a type
     *  holding such data takes this as its ToString's argument, and documents its default: masking, where what it holds is
     *  likely sensitive.
     *
     *  Characters::ToString (x, eShowSensitiveData) - or eMaskSensitiveData - passes it on: to x's ToString, an optional's
     *  value, a container's elements, the members of a pair, a KeyValuePair or a variant. A type holding nothing sensitive
     *  prints as it always does.
     *
     *  \par Example Usage
     *      \code
     *          URI u{"http://user:password@host/x?apiKey=k"};
     *          DbgTrace ("{}"_f, u);                                                  // http://user:*@host/x?apiKey=* (URI's default)
     *          DbgTrace ("{}"_f, Characters::ToString (u, eShowSensitiveData)); // http://user:password@host/x?apiKey=k
     *      \endcode
     *
     *  \note A type holding one that takes this takes it too, and passes it on - else what it holds prints with its own default.
     */
    enum class SensitiveData : uint8_t {
        eShowSensitiveData,
        eMaskSensitiveData,
    };
    using SensitiveData::eMaskSensitiveData;
    using SensitiveData::eShowSensitiveData;

}

#endif /*_Stroika_Foundation_Characters_SensitiveData_h_*/
