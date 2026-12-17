/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#ifndef _Stroika_Foundation_Streams_Stream_h_
#define _Stroika_Foundation_Streams_Stream_h_ 1

#include "Stroika/Foundation/StroikaPreComp.h"

#include <memory>

#include "Stroika/Foundation/Common/Common.h"
#include "Stroika/Foundation/Common/Enumeration.h"
#include "Stroika/Foundation/Debug/AssertExternallySynchronizedChecker.h"
#include "Stroika/Foundation/Memory/Common.h"

/**
 *  \file
 *
 *  \note Code-Status:  <a href="Code-Status.md#Beta">Beta</a>
 */

namespace Stroika::Foundation::Streams {

    /**
     *  When seeking, you can seek (offset) from the start (typical/start) or from the end of the
     *  stream, or from the current position)
     */
    enum class Whence : uint8_t {
        eFromStart,
        eFromCurrent,
        eFromEnd,
    };
    constexpr Common::EnumBounds<Whence> EnumBoundsOf (Whence)
    {
        return {Whence::eFromStart, Whence::eFromEnd};
    }
    Common::StroikaNaming EnumNamingRule (Whence);

    using Whence::eFromCurrent;
    using Whence::eFromEnd;
    using Whence::eFromStart;

    /**
     *  SeekOffsetType is unsigned, normally, because for most purposes its zero based.
     *  @see SignedSeekOffsetType.
     *
     *  \note   We use a 64-bit integer here, because streaming >4GB files is common, even in devices so tiny as a cellphone.
     *          and no larger because its inconceivable to store that much data anytime soon.
     */
    using SeekOffsetType = uint64_t;

    /**
     *  SignedSeekOffsetType is signed variant of SeekOffsetType - used to specify a seek
     *  offset which can sometimes negative (backwards).
     *
     *  @see SignedSeekOffsetType.
     */
    using SignedSeekOffsetType = int64_t;

    /**
     *  Used in some subclasses as a flag to indicate stream seekability.
     */
    enum class SeekableFlag {
        eNotSeekable,
        eSeekable,
    };
    constexpr Common::EnumBounds<SeekableFlag> EnumBoundsOf (SeekableFlag)
    {
        return {SeekableFlag::eNotSeekable, SeekableFlag::eSeekable};
    }
    using SeekableFlag::eNotSeekable;
    using SeekableFlag::eSeekable;

    template <typename ELEMENT_TYPE>
    class IRep;

    /**
     *  \brief If eDontBlock passed to most Stream APIs, then when the code would do a blocking read, instead it will return the unexpected EWouldBlock or throw it
     * 
     *  \note the idea of 'blocking' is somewhat vague. In the context of streams, it simply refers to behavior of reading at least one element (or writing all requested elements).
     * 
     *  For reading, the low level Read () API (that everything is built off of) - will take a span<Element> and not return until it has at least one read. Failure to read
     *  more is nearly meaningless, and is fine. If it is KNOWN you are at EOF - end of stream - then and only then can the Read return 0 elements read.
     * 
     *  But if you cannot read at least one (say reading from a socket and no data is available), then Read () can return the special value unexpected EWouldBlock.
     * 
     *  For Writing - the Stream Write API (for simplicity sake) doesn't allow for incomplete writes. It blocks until all elements are written.
     * 
     *  \note - currently OutputStream classes don't use NoDataAvailableHandling (as of Stroika v3.0d15). Future versions may allow for non-blocking writes, but
     *          pretty unclear how to handle that (ie do we allow partial writes and if so, how to track - PITA). For now - simpler to just always block on writes.
     *          -- LGP 2025-01-29
     */
    enum class NoDataAvailableHandling {
        /**
         *  Don't block EITHER translates into a THROW of EWouldBlock or returning of an expected whose error is EWouldBlock, depending
         *  on the API where this flag is used.
         */
        eDontBlock,

        /**
         *  Note - even when blocking, Stroika APIs respect thread cancellation
         */
        eBlockIfNoDataAvailable,

        eDEFAULT [[deprecated ("Since Stroika v3.0d15 - this value deprecated - use eBlockIfNoDataAvailable or another API")]] = eBlockIfNoDataAvailable
    };
    using NoDataAvailableHandling::eBlockIfNoDataAvailable;
    using NoDataAvailableHandling::eDontBlock;

    /**
     *  \em Design Overview
     *     o   A Streams is a sequence of data elements made available over time. These elements
     *         are typically 'Bytes' - or 'Characters' - but can be any copyable type.
     *
     *     o   Streams are created, and then handled ONLY through smart pointers (Ptr). Assigning Streams
     *         merely copies the 'smart pointer' to that same underlying stream. This means that offsets
     *         and underlying data, are all shared.
     *
     *     o   Streams have two parallel hierarchies, which mirror one another, of smart pointers and related
     *         'virtual rep' objects which provide the API which implementers override.
     *
     *     o   Seek Offsets are in elements of the kind of stream (e.g in Bytes for a Stream<byte>, and
     *         in Characters for a Stream<Character>).
     *
     *     o   Seeking (\em the rule for every seekable stream, input and output):
     *             - A seekable stream's offsets run from 0, its start, to its length, its end - the end itself included. A Seek ()
     *               to any offset in [0, length] succeeds, whichever Whence, and returns the new offset.
     *             - A Seek () to an offset below 0, or above the length (as it is at the time of the Seek), throws std::range_error:
     *               at the Seek (), never at a later Read, never an assertion, and for every Whence. That range_error leaves the
     *               stream's offset as it was (the target is checked before the offset moves); another failure in a Seek () (an
     *               I/O error) promises nothing about where the offset is left.
     *             - So GetOffset () is never past the end, and the length minus the offset is never negative.
     *             - An output stream's length is as much as has been written (or, for a file, its size): writing at the end extends
     *               the stream, and a Seek () past the end is refused - nothing fills a gap, so a caller who wants one writes the
     *               elements.
     *             - Where the length can grow (a SharedMemoryStream being written, a file someone appends to), it is the length at
     *               the time of the Seek ().
     *             - A stream that cannot know its length without reading it (a BufferedInputStream made seekable over a stream that is
     *               not) reads ahead, on a forward Seek (), as far as the target: if its source ends first, the Seek () throws
     *               range_error, with the offset unchanged.
     *
     *     o   Two important subclasses of Stream<> are InputStream::Ptr<> (for reading) and OutputStream::Ptr<> for
     *         writing. So that each can maintain its own intrinsic current offset (separate seek offset
     *         for reading and writing) in mixed (input/output) streams, the actual offset APIs and
     *         logic are in those subclasses.
     *
     *     o   A blocking API, with no mode: every read blocks until it has data, unless that one call asks not to
     *         (InputStream::Ptr<>::ReadNonBlocking (), or a NoDataAvailableHandling argument). Nothing switches a stream into a
     *         non-blocking mode, so code using Streams is plain blocking code - simpler, and cancelable (a blocked read is a
     *         cancellation point) - and never has to handle both behaviors (@see ReadMe.md).
     *
     *     o   Relationship with std iostream:
     *             Stroika streams are in some ways similar to iostreams. They are interoperable with iostreams
     *             through Streams::iostream::InputStreamFromStdIStream and Streams::iostream::OutputStreamFromStdOStream.
     *
     *             o   Stroika Streams are much easier to create (just a few intuitive virtual methods
     *                 to override in the rep, whereas creating your own kind of basic_istream/ostream is much harder).
     *
     *             o   Stroika streams are unrelated to formatting of text.
     *
     *             o   Stroika Streams are much easier to use and understand, with better internal error checking,
     *                 and simpler, more consistent naming for offsets/seeking, and seekability.
     *
     *             o   Stroika supports non-seekable streams (needed for things like sockets, and certain special files, like
     *                 Linux procfs files).
     *
     *             o   Due to more orthogonal API, easier to provide intuitive simple adapters mapping one kind of stream
     *                 to another (such as binary streams to streams of text, like the .net TextReader).
     *
     *             o   Stroika Streams are divided into 'Smart Pointer' objects (all you interact with) and the underlying Stream data (Rep).
     *                 Copying an iostream is generally not possible with STL, but with Stroika, it copies a reference (smart pointer) to the underlying
     *                 stream.
     *
     *  \brief A Streams::Ptr<ELEMENT_TYPE> is a smart-pointer to a stream of elements of type T.
     *
     *  Stream<T>::Ptr is seldom used directly. Much more commonly, you will want InputStream::Ptr<T>, or OutputStream::Ptr<T>.
     *
     *  \note Since Streams::Ptr<ELEMENT_TYPE> is a smart pointer, the constness of the methods depends on whether they modify the smart pointer itself, not
     *        the underlying thread object.
     *
     *  \note   \em Thread-Safety   <a href="Thread-Safety.md#C++-Standard-Thread-Safety-For-Envelope-But-Ambiguous-Thread-Safety-For-Letter">C++-Standard-Thread-Safety-For-Envelope-But-Ambiguous-Thread-Safety-For-Letter/a>
     *
     *  \note <a href="Design-Overview.md#Comparisons">Comparisons</a>:
     *      o   Support operator==(nullptr_t) only
     */
    template <typename ELEMENT_TYPE>
    class Ptr {
    public:
        /**
         *  defaults to nullptr
         */
        Ptr () noexcept           = default;
        Ptr (const Ptr&) noexcept = default;
        Ptr (Ptr&&) noexcept      = default;
        Ptr (nullptr_t) noexcept;
        Ptr (const shared_ptr<IRep<ELEMENT_TYPE>>& rep) noexcept;

    public:
        /**
         */
        nonvirtual Ptr& operator= (const Ptr&)     = default;
        nonvirtual Ptr& operator= (Ptr&&) noexcept = default;

    public:
        /**
         *  reset () doesn't clear the data in the stream, or close the stream, but unreferences the Stream
         *  smart pointer. Only if this Stream smart pointer is the last reference to the underlying stream
         *  data does this reset () close the underlying stream.
         */
        nonvirtual void reset () noexcept;

    public:
        /**
         *  \brief return true iff stream ptr is nullptr
         *
         *  @see reset()
         */
        nonvirtual bool operator== (nullptr_t) const;

    public:
        /**
         *  \brief return true iff *this != nullptr
         */
        nonvirtual explicit operator bool () const;

    public:
        /**
         *  \brief access to underlying stream smart pointer
         */
        nonvirtual shared_ptr<IRep<ELEMENT_TYPE>> GetSharedRep () const;

    public:
        /**
         * \pre *this != nullptr
         */
        nonvirtual const IRep<ELEMENT_TYPE>& GetRepConstRef () const;

    public:
        /**
         * \pre *this != nullptr
         */
        nonvirtual IRep<ELEMENT_TYPE>& GetRepRWRef () const;

    public:
        /**
         * \brief   Returns true iff this object was constructed with a seekable input stream rep.
         *
         *  Returns true iff this object was constructed with a seekable input stream rep. Note -
         *  seekability cannot change over the lifetime of an object.
         *
         *  @see GetSeekability
         */
        nonvirtual bool IsSeekable () const;

    public:
        /**
         *  Sometimes useful to have a typed flag, to avoid possible overload ambiguities with boolean result.
         */
        nonvirtual SeekableFlag GetSeekability () const;

    protected:
        // Stroika_ATTRIBUTE_NO_UNIQUE_ADDRESS_VCBUGGY because else: the Frameworks::WebServer regression test crashes release
        Stroika_ATTRIBUTE_NO_UNIQUE_ADDRESS_VCBUGGY Debug::AssertExternallySynchronizedChecker _fThisAssertExternallySynchronized; // refers to PTR not REP

    private:
        shared_ptr<IRep<ELEMENT_TYPE>> fRep_;

    private:
        bool fSeekable_{false};
    };

    /**
     *  \note   \em Thread-Safety   <a href="Thread-Safety.md#Thread-Safety-Rules-Depends-On-Subtype">Thread-Safety-Rules-Depends-On-Subtype/a>
     */
    template <typename ELEMENT_TYPE>
    class IRep {
    public:
        using ElementType = ELEMENT_TYPE;

    public:
        IRep ()            = default;
        IRep (const IRep&) = delete;

    public:
        virtual ~IRep () = default;

    public:
        nonvirtual IRep& operator= (const IRep&) = delete;

    public:
        /**
         *  cannot change value - called once and value cached
         */
        virtual bool IsSeekable () const = 0;
    };

}

/*
 ********************************************************************************
 ***************************** Implementation Details ***************************
 ********************************************************************************
 */
#include "Stream.inl"

#endif /*_Stroika_Foundation_Streams_Stream_h_*/
