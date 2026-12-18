/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#ifndef _Stroika_Foundation_Streams_BufferedOutputStream_h_
#define _Stroika_Foundation_Streams_BufferedOutputStream_h_ 1

#include "Stroika/Foundation/StroikaPreComp.h"

#include "Stroika/Foundation/Execution/Synchronized.h"
#include "Stroika/Foundation/Streams/OutputStream.h"

/**
 *  \file
 *
 *  \note Code-Status:  <a href="Code-Status.md#Beta">Beta</a>
 *
 *  TODO:
 *      @todo   Properly handle seekability based on underlying stream seekability, and/or param/flag on construction (we can always make it seekable by buffering).
 *
 *              BufferedOutputStream NOW must properly support SEEKABLE! if arg
 *              is seekable, we must override seek methods, and forward them, and adjust buffer as appropriate.
 */

namespace Stroika::Foundation::Streams::BufferedOutputStream {

    template <typename ELEMENT_TYPE>
    class Ptr;

    /**
     *  A BufferedOutputStream wraps an argument stream
     *  (which must have lifetime > this BufferedOutputStream) and will buffer up writes to it.
     *
     *      \note   If you fail to Flush() this object before it is destroyed, exceptions in flushing
     *              the data may be suppressed.
     *              Best to call @Close ()
     *
     *      \note   BufferedOutputStream aggregates its owned sub-stream, so that a Close () on BufferedOutputStream
     *              will Close that sub-stream.
     *
     *      \note   \em Thread-Safety   <a href="Thread-Safety.md#C++-Standard-Thread-Safety-For-Envelope-Plus-Must-Externally-Synchronize-Letter">C++-Standard-Thread-Safety-For-Envelope-Plus-Must-Externally-Synchronize-Letter</a>,
     *              or, made with Execution::eInternallySynchronized, <a href="Thread-Safety.md#C++-Standard-Thread-Safety-For-Envelope-Letter-Internally-Synchronized">C++-Standard-Thread-Safety-For-Envelope-Letter-Internally-Synchronized</a>
     *
     *  \par Example Usage
     *      \code
     *          OutputStream::Ptr<byte> out = BufferedOutputStream::New<byte> (FileOutputStream (fileName, flushFlag));
     *      \endcode
     */
    template <typename ELEMENT_TYPE>
    Ptr<ELEMENT_TYPE> New (const typename OutputStream::Ptr<ELEMENT_TYPE>& realOut, const optional<size_t>& bufferSize = nullopt);
    template <typename ELEMENT_TYPE>
    Ptr<ELEMENT_TYPE> New (Execution::InternallySynchronized               internallySynchronized,
                           const typename OutputStream::Ptr<ELEMENT_TYPE>& realOut, const optional<size_t>& bufferSize = nullopt);

    namespace Private_ {
        template <typename ELEMENT_TYPE>
        class IRep_ : public OutputStream::IRep<ELEMENT_TYPE> {
        public:
            virtual size_t GetBufferSize () const         = 0;
            virtual void   SetBufferSize (size_t bufSize) = 0;
            virtual void   Abort ()                       = 0;
        };
        template <typename ELEMENT_TYPE, size_t INLINE_BUF_SIZE = 16 * 1024>
        class Rep_;
        template <typename ELEMENT_TYPE, size_t INLINE_BUF_SIZE = 16 * 1024>
        class InternallySynchronizedRep_;
    }

    /**
     *  Ptr is a copyable smart pointer to a BufferedOutputStream.
     */
    template <typename ELEMENT_TYPE>
    class Ptr : public OutputStream::Ptr<ELEMENT_TYPE> {
        using inherited = typename OutputStream::Ptr<ELEMENT_TYPE>;

    public:
        /**
         *  \par Example Usage
         *      \code
         *          BufferedOutputStream::Ptr<byte> out = BufferedOutputStream::New<byte> (FileOutputStream (fileName, flushFlag));
         *      \endcode
         */
        Ptr ()                = default;
        Ptr (const Ptr& from) = default;
        Ptr (Ptr&& from)      = default;
        Ptr (const shared_ptr<Private_::IRep_<ELEMENT_TYPE>>& from);

    public:
        nonvirtual Ptr& operator= (const Ptr& rhs) = default;
        nonvirtual Ptr& operator= (Ptr&& rhs)      = default;

    public:
        nonvirtual size_t GetBufferSize () const;

    public:
        nonvirtual void SetBufferSize (size_t bufSize);

    public:
        /**
         *  Throws away all data about to be written (buffered). Once this is called,
         *  the effect of future Flush () calls is undefined. This can be used when the stream
         *  wraps an underlying object like a socket, and you don't want to waste effort
         *  talking to it, but its harmless todo so.
         *
         *  One a stream is aborted, its undefined what other operations will do (they wont crash
         *  but they may or may not write).
         */
        nonvirtual void Abort ();

    private:
        /**
         *  \brief protected access to underlying stream smart pointer
         */
        nonvirtual shared_ptr<Private_::IRep_<ELEMENT_TYPE>> GetSharedRep_ () const;
    };

}

/*
 ********************************************************************************
 ***************************** Implementation Details ***************************
 ********************************************************************************
 */
#include "BufferedOutputStream.inl"

#endif /*_Stroika_Foundation_Streams_BufferedOutputStream_h_*/
