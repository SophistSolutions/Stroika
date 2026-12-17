/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#include "Stroika/Foundation/Streams/BufferedInputStream.h"

namespace Stroika::Foundation::Streams::ToSeekableInputStream {

    /*
     ********************************************************************************
     ****************** Streams::ToSeekableInputStream::New *************************
     ********************************************************************************
     */

    template <typename ELEMENT_TYPE>
    auto New (const Ptr<ELEMENT_TYPE>& in, const Options& options) -> Ptr<ELEMENT_TYPE>
    {
        if (in.IsSeekable ()) {
            return in;
        }
        return BufferedInputStream::New<ELEMENT_TYPE> (in, SeekableFlag::eSeekable, options);
    }

}
