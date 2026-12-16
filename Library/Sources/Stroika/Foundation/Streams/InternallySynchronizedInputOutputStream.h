/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#ifndef _Stroika_Foundation_Streams_InternallySynchronizedInputOutputStream_h_
#define _Stroika_Foundation_Streams_InternallySynchronizedInputOutputStream_h_ 1

#include "Stroika/Foundation/StroikaPreComp.h"

#include <mutex>
#include <variant>

#include "Stroika/Foundation/Streams/InputOutputStream.h"

/*
 *  \file
 *
 *  \note Code-Status:  <a href="Code-Status.md#Alpha">Alpha</a>
 */

namespace Stroika::Foundation::Streams::InternallySynchronizedInputOutputStream {

    using InputOutputStream::Ptr;

    /**
     */
    struct DefaultOptions {
        /**
         * A recursive mutex, because calls made while holding it lock it again on the same thread: this wrapper's own
         * Require (IsOpenRead ()) and Require (IsOpenWrite ()), and the wrapped rep's calls back into the stream (most check
         * IsOpenRead () or IsOpenWrite ()), which dispatch through this wrapper. @see Documentation/Thread-Safety.md,
         * "The InternallySynchronized stream wrappers", for the alternatives, and why not.
         */
        using MutexType = recursive_mutex;

        /**
         *  false: one lock serializes every call. A Read that waits for data holds it, so a Write from another thread waits
         *  till that Read returns.
         *
         *  true (full duplex): the read side (Read, SeekRead, IsOpenRead, ...) and the write side (Write, Flush, IsOpenWrite,
         *  ...) each have their own lock, so one thread can write while another's Read waits for data, as a socket allows.
         *  Calls about the whole stream - CloseRead, CloseWrite (a rep's close may look at the other side) and IsSeekable -
         *  take both locks. Only for a rep whose read side and write side share no other state, and do not call each other.
         */
        static constexpr bool kFullDuplex{false};
    };

    /**
     *  \brief DefaultOptions, but full duplex - for a rep whose read and write sides are independent, as a socket's are
     *
     *  @see DefaultOptions::kFullDuplex
     */
    struct FullDuplexOptions : DefaultOptions {
        static constexpr bool kFullDuplex{true};
    };

    /**
     *  Helper to wrap an existing stream in synchronized wrapper - like @see Execution::Synchronized - except this wrape
     *  the underlying pointed to stream, not the external smart-pointer wrapper.
     *
     *  \par Example Usage
     *      \code
     *          // MyInputOutputStreamRep is a class derived from InputOutputStream::IRep<byte>, constructed from fileName
     *          Streams::InputOutputStream::Ptr<byte> syncStream = Streams::InternallySynchronizedInputOutputStream::New<MyInputOutputStreamRep> ({}, fileName);
     *      \endcode
     * 
     *  \note BASE_REP overload more efficient, and ::Ptr overload more flexible/simple to use.
     *
     *  \note   \em Thread-Safety   <a href="Thread-Safety.md#C++-Standard-Thread-Safety-For-Envelope-Letter-Internally-Synchronized">C++-Standard-Thread-Safety-For-Envelope-Letter-Internally-Synchronized</a>
     */
    template <typename BASE_REP_TYPE, typename OPTIONS = DefaultOptions, typename... ARGS>
    Ptr<typename BASE_REP_TYPE::ElementType> New (const OPTIONS& o = {}, ARGS&&... args);
    template <typename ELEMENT_TYPE, typename OPTIONS = DefaultOptions>
    Ptr<ELEMENT_TYPE> New (const OPTIONS& o, const InputOutputStream::Ptr<ELEMENT_TYPE>& stream2Wrap);

    /**
     *  \brief New ()'s internally synchronized rep, for a caller holding it in a Ptr type of its own
     *
     *  The rep derives from BASE_REP_TYPE, so a special Ptr type built on BASE_REP_TYPE's interface (as BufferedInputStream::Ptr
     *  is) can hold it, where New ()'s plain InputOutputStream::Ptr cannot be converted to one.
     */
    template <typename BASE_REP_TYPE, typename OPTIONS = DefaultOptions, typename... ARGS>
    shared_ptr<BASE_REP_TYPE> NewRep (const OPTIONS& o = {}, ARGS&&... args);

}

/*
 ********************************************************************************
 ***************************** Implementation Details ***************************
 ********************************************************************************
 */
#include "InternallySynchronizedInputOutputStream.inl"

#endif /*_Stroika_Foundation_Streams_InternallySynchronizedInputOutputStream_h_*/
