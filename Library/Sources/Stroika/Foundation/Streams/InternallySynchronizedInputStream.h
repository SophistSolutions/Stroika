/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#ifndef _Stroika_Foundation_Streams_InternallySynchronizedInputStream_h_
#define _Stroika_Foundation_Streams_InternallySynchronizedInputStream_h_ 1

#include "Stroika/Foundation/StroikaPreComp.h"

#include <mutex>

#include "Stroika/Foundation/Streams/InputStream.h"

/*
 *  \file
 *
 *  \note Code-Status:  <a href="Code-Status.md#Beta">Beta</a>
 *
 */

namespace Stroika::Foundation::Streams::InternallySynchronizedInputStream {

    using InputStream::Ptr;

    /**
     */
    struct DefaultOptions {
        /**
         * A recursive mutex, because calls made while holding it lock it again on the same thread: this wrapper's own
         * Require (IsOpenRead ()), and the wrapped rep's calls back into the stream (most check IsOpenRead ()), which
         * dispatch through this wrapper. @see Documentation/Thread-Safety.md, "The InternallySynchronized stream wrappers",
         * for the alternatives, and why not.
         */
        using MutexType = recursive_mutex;
    };

    /**
     *  \par Example Usage
     *      \code
     *          // MyInputStreamRep is a class derived from InputStream::IRep<byte>, constructed from fileName
     *          Streams::InputStream::Ptr<byte> syncStream = Streams::InternallySynchronizedInputStream::New<MyInputStreamRep> ({}, fileName);
     *      \endcode
     *
     *  \note BASE_REP overload more efficient, and ::Ptr overload more flexible/simple to use.
     *
     *  \note   \em Thread-Safety   <a href="Thread-Safety.md#C++-Standard-Thread-Safety-For-Envelope-Letter-Internally-Synchronized">C++-Standard-Thread-Safety-For-Envelope-Letter-Internally-Synchronized</a>
     */
    template <Common::ClassNotFinal BASE_REP_TYPE, typename OPTIONS = DefaultOptions, typename... ARGS>
    Ptr<typename BASE_REP_TYPE::ElementType> New (const OPTIONS& o = {}, ARGS&&... args);
    template <Common::ClassNotFinal ELEMENT_TYPE, typename OPTIONS = DefaultOptions>
    Ptr<ELEMENT_TYPE> New (const OPTIONS& o, const InputStream::Ptr<ELEMENT_TYPE>& stream2Wrap);

    /**
     *  \brief New ()'s internally synchronized rep, for a caller holding it in a Ptr type of its own
     *
     *  The rep derives from BASE_REP_TYPE, so a special Ptr type built on BASE_REP_TYPE's interface (as BufferedInputStream::Ptr
     *  is) can hold it, where New ()'s plain InputStream::Ptr cannot be converted to one.
     */
    template <Common::ClassNotFinal BASE_REP_TYPE, typename OPTIONS = DefaultOptions, typename... ARGS>
    shared_ptr<BASE_REP_TYPE> NewRep (const OPTIONS& o = {}, ARGS&&... args);

}

/*
 ********************************************************************************
 ***************************** Implementation Details ***************************
 ********************************************************************************
 */
#include "InternallySynchronizedInputStream.inl"

#endif /*_Stroika_Foundation_Streams_InternallySynchronizedInputStream_h_*/
