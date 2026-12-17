/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#ifndef _Stroika_Foundation_Streams_BufferedInputStream_h_
#define _Stroika_Foundation_Streams_BufferedInputStream_h_ 1

#include "Stroika/Foundation/StroikaPreComp.h"

#include "Stroika/Foundation/Execution/Synchronized.h"
#include "Stroika/Foundation/Streams/InputStream.h"

/**
 *  \file
 *
 *  \note Code-Status:  <a href="Code-Status.md#Beta">Beta</a>
 */

namespace Stroika::Foundation::Streams::BufferedInputStream {

    template <typename ELEMENT_TYPE>
    class Ptr;

    /**
     *  \brief How New () makes a seekable stream over a source that cannot seek
     */
    struct Options {
        /**
         *  fLookBack says how far back from the farthest point read (the farthest the stream's offset has been) the stream keeps
         *  what it read; nullopt (the default) keeps all of it.
         *
         *  It matters only for a seekable stream over a source that cannot seek (New (in, eSeekable), as ToSeekableInputStream::New
         *  makes). There a seek back to a target at most fLookBack elements before the farthest point read is always served, and
         *  one further back is a precondition violation. When the code reading the stream seeks back only a short way (e.g. a
         *  decompressor reading part after part: @see DataExchange::Compression::Decompress::kSourceLookBack), a caller can bound
         *  fLookBack, so that a long source is read in bounded memory.
         *
         *  @see StreamReaderSupport::Options::fLookBack
         */
        optional<size_t> fLookBack;
    };

    /**
     *  @brief  BufferedInputStream is an InputStream::Ptr<ELEMENT_TYPE> which provides buffered access.
     *          This is useful if calls to the underling stream source can be expensive. This class
     *          loads chunks of the stream into memory, and reduces calls to the underlying stream.
     *
     *  \note if seekable true, the resulting stream is seekable. If seekable is false, the resulting
     *        stream is not seekable. If seekable is unspecified (nullopt), the resulting stream is seekable
     *        iff the source stream is seekable.
     * 
     *        Specifying true (seekable) when the source stream is not seekable is allowed. The stream then keeps what it reads in
     *        memory: all of it, unless options.fLookBack bounds how far back it keeps (@see Options). The other cases buffer only
     *        a little, so they need far less memory.
     * 
     *        This can be used to turn ANY non-seekable stream into a seekable one (but NOTE - that means its a
     *        different stream, and the underlying original stream will be left at an arbitrary seek point).
     * 
     *  \note See Also StreamReader, as for consumers, this will often work the same as BufferedInputStream, but be
     *        somewhat more performant.
     * 
     *  \par Example Usage
     *      \code
     *          InputStream::Ptr<byte> in = BufferedInputStream::New<byte> (fromStream);
     *      \endcode
     *
     *  \par Example Usage
     *      \code
     *          CallExpectingBinaryInputStreamPtr (BufferedInputStream::New<byte> (fromStream))
     *      \endcode
     *
     *  \note   \em Thread-Safety   <a href="Thread-Safety.md#C++-Standard-Thread-Safety-For-Envelope-Plus-Must-Externally-Synchronize-Letter">C++-Standard-Thread-Safety-For-Envelope-Plus-Must-Externally-Synchronize-Letter</a>
     */
    template <typename ELEMENT_TYPE>
    Ptr<ELEMENT_TYPE> New (const typename InputStream::Ptr<ELEMENT_TYPE>& realIn, optional<Streams::SeekableFlag> seekable = {},
                           const Options& options = {});
    template <typename ELEMENT_TYPE>
    Ptr<ELEMENT_TYPE> New (Execution::InternallySynchronized internallySynchronized, const typename InputStream::Ptr<ELEMENT_TYPE>& realIn,
                           optional<Streams::SeekableFlag> seekable = {}, const Options& options = {});

    namespace Private_ {
        template <typename ELEMENT_TYPE>
        class IRep_ : public InputStream::IRep<ELEMENT_TYPE> {
        public:
        };
        template <typename ELEMENT_TYPE>
        class Rep_Seekable_FromSeekable_;
        template <typename ELEMENT_TYPE>
        class Rep_Seekable_FromUnSeekable_;
        template <typename ELEMENT_TYPE, size_t INLINE_BUF_SIZE>
        class Rep_UnSeekable_;
    }

    /**
     *  Ptr is a copyable smart pointer to a BufferedInputStream.
     */
    template <typename ELEMENT_TYPE>
    class Ptr : public InputStream::Ptr<ELEMENT_TYPE> {
        using inherited = typename InputStream::Ptr<ELEMENT_TYPE>;

    public:
        /**
         *  \par Example Usage
         *      \code
         *          BufferedInputStream::Ptr<byte> in = BufferedInputStream::New<byte> (FileInputStream::New (fileName));
         *      \endcode
         */
        Ptr ()                = default;
        Ptr (const Ptr& from) = default;
        Ptr (Ptr&& from)      = default;
        Ptr (const shared_ptr<Private_::IRep_<ELEMENT_TYPE>>& from);

    public:
        nonvirtual Ptr& operator= (const Ptr& rhs) = default;
        nonvirtual Ptr& operator= (Ptr&& rhs)      = default;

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
#include "BufferedInputStream.inl"

#endif /*_Stroika_Foundation_Streams_BufferedInputStream_h_*/
