/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#ifndef _Stroika_Foundation_Streams_InputStream_h_
#define _Stroika_Foundation_Streams_InputStream_h_ 1

#include "Stroika/Foundation/StroikaPreComp.h"

#include <memory>
#include <optional>

#include "Stroika/Foundation/Common/Common.h"
#include "Stroika/Foundation/Common/StdCompat.h"
#include "Stroika/Foundation/Execution/Throw.h"
#include "Stroika/Foundation/Memory/Common.h"
#include "Stroika/Foundation/Memory/InlineBuffer.h"
#include "Stroika/Foundation/Streams/EWouldBlock.h"
#include "Stroika/Foundation/Streams/Stream.h"
#include "Stroika/Foundation/Traversal/Iterable.h"

/**
 *  \file
 *
 *  \note Code-Status:  <a href="Code-Status.md#Beta">Beta</a>
 *
 *  TODO:
 *      @todo   Consider making LineEnd format (LF,CR,CRLF, or Auto) an optional param to ReadLine().
 *              Then it would ONLY require Seekable() for CRLF or Auto.
 *
 *      @todo   Consider if IsAtEOF() should be added to the virtual rep? Easy, and can provide (current) default implementation. But
 *              putting it there allows it to be much cheaper and its called pretty often (avoid seek logic). Wouldn't change semantics (about possibly blocking).
 */

namespace Stroika::Foundation::Characters {
    class Character;
    class String;
}
namespace Stroika::Foundation::Memory {
    class BLOB;
}

namespace Stroika::Foundation::Streams::InputStream {

    using Characters::Character;
    using Characters::String;
    using Traversal::Iterable;

    template <typename ELEMENT_TYPE>
    class IRep;

    /**
     *  \em Design Overview
     *
     *      o   @See Streams::Ptr<T>
     *
     *      o   Nearly all reads on an InputStream::Ptr<T> BLOCK. Reach first for ReadBlocking () and SeekBlocking (): plain blocking
     *          code is the simplest to write, read and debug. For a non-blocking read or seek, call ReadNonBlocking () or
     *          SeekNonBlocking () - or Read () or Seek () with eDontBlock, the form for code that passes on its caller's choice.
     *
     *      o   EOF is handled by a return value of zero. Once EOF is returned - any subsequent
     *          calls to Read () will return EOF (unless some other mechanism is used to tweak
     *          the state of the object, like a mixed in Seekable class and calling SEEK, or a MemoryStream where
     *          someone writes more data to it).
     *
     *              Seek called on an input stream that has already returned EOF, may cause
     *              subsequent Read() calls to NOT be at EOF.
     *
     *      o   Exceptions indicate something went wrong - like an IO error, or possibly in some cases
     *          a formatting effort (e.g. if the source is encrypted, and the stream is decrypting,
     *          then it might detect a format error and throw).
     *
     *      o   InputStream::Ptr and OutputStream may be logically be mixed together to make an
     *          input/output stream: @see InputOutputStream
     *
     *      @see Stroika::Foundation::Streams::iostream for adapters to work with std::iostream.
     *
     *      @see MemoryStream for most common stream applications.
     *
     *      @see StreamReader for utility to more easily, and more efficiently, consume the contents
     *      of an input stream.
     *
     *      @see ExternallyOwnedMemoryInputStream for a more efficient, but slightly less safe
     *          mapping to streams.
     *
     *      o   ReadString/Seekable/PutBack Design Choices:
     *          o   Some common read methods with TextStreams (parsing) - involve some amount of lookahead.
     *              Lookahead COULD be implemented a number of ways:
     *              o   Seek backwards after fetching
     *              o   Special 'put back' variable/API - which allows you to put back either one,
     *                  or a number of characters back into the input Q
     *              o   A special proxy object which stores the extra data, and maintains the context
     *                  of the state of pre-reading.
     *
     *          Each of these approaches has some advantages and disadvantages. Just using Seek() is
     *          the simplest approach. IF all your streams support seeking, there is no reason for another
     *          mechanism. But we don't want to always require seeking.
     *
     *          PutBack () is like Seek, but then the question is - do we support just a PutBack of
     *          one character? So only lookahead of one character? That deals with many cases, but not all.
     *          And how does it interact with Seek - if the stream happens to be seekable? And is the
     *          PutBack buffer stored in the letter or envelope class? If in Letter, that is extra work
     *          in every rep (barrier to providing your own stream subtypes). If in the envelope, it doesn't
     *          work intuitively if two variables have separate smart pointers to the same underlying stream.
     *          Reads and writes affect each other EXCPET for the putback buffer!
     *
     *          A special Proxy object is a good choice - but requires the caller todo a lot of extra
     *          work. To some extent that can be automated by somewhat automatically managing
     *          the proxy storage object in the smart pointer, but that's a lot of work and concept
     *          for very little gain.
     *
     *          In the end - at least for now - I've decided on KISS - ReadLine() simply requires it
     *          is Seekable. And there are plenty of wrapper stream classes you can use with any stream
     *          to make them Seekable.
     *
     *      o   BLOCKING/NON-BLOCKING Design Choices:
     *          Berkeley sockets have the same API, but a flag that turns the socket from blocking to non-blocking.
     *
     *          This pattern is widely copied, and somewhat of a compelling default choice.
     *
     *          But - it suffers from the grave flaw that when you write generic code or routines, you must write it
     *          to handle both blocking and non-blocking cases, and these are really quite different.
     *
     *          Mostly - blocking is MUCH simpler to read/write/debug. But you NEED non-blocking sometimes for efficiency
     *          reasons (to manage progress through a long operation).
     *
     *          Stroika Stream's approach to this is to essentially everywhere in the InputStream::Ptr API, have the methods
     *          take a flag indicating if the caller expects blocking or not (defaulting to blocking).
     *
     *          This adds very little complexity to the implementation classes (reps) and essentially zero to the callers
     *          (since they default to blocking behavior).
     *
     *          And with only modest effort (explicit flag in call) you can get the non-blocking behavior.
     * 
     *          One twist has todo with what todo in the non-blocking case when data isn't available. One
     *          choice would be to return optional (or some other flagging / sentinel approach) and the other is to throw.
     *          Throw behavior is much simpler to write code and reason about. Returning a flag/optional is possibly
     *          more efficient (depends - you have extra flag being copied around, but you avoid the cost of handling exceptions
     *          - which wins the performance balance depends on the costs of a throw, and the frequency of a throw.
     * 
     *          Stroika Streams return it: a non-blocking Read (the reps', and the Ptr's Read (..., eDontBlock) and
     *          ReadNonBlocking) reports would-block as the error side of an expected<..., EWouldBlock> -
     *          Execution::ThrowIfFailed turns that into a throw. Only would-block: other failures still throw. They also
     *          expose an AvailableToRead () API.
     * 
     *          So generally - the Stroika approach is that for the casual observer (defaults) - things just work with blocking
     *          reads, but if you need to do non-blocking reads, this is pretty straightforward.
     *
     *  \note   For better performance, but some slight usage restrictions, consider using @see StreamReader
     * 
     *  \note ***Cancellation Point***
     *        Every InputStream implementation must make its Read (and Peek, and the other reads) a cancellation point: a read that
     *        blocks - waiting for data from a socket, pipe or tty - ends when its thread is aborted.
     */

    /**
     *  \brief  InputStream<>::Ptr is Smart pointer (with abstract Rep) class defining the interface to reading from
     *          a Stream source of data.
     *
     *  @see InputStream<ELEMENT_TYPE>
     *
     *  \note Since InputStream::Ptr<ELEMENT_TYPE> is a smart pointer, the constness of the methods depends on whether they modify the smart pointer itself, not
     *        the underlying stream object.
     *
     *  \note   \em Thread-Safety   <a href="Thread-Safety.md#C++-Standard-Thread-Safety-For-Envelope-But-Ambiguous-Thread-Safety-For-Letter">C++-Standard-Thread-Safety-For-Envelope-But-Ambiguous-Thread-Safety-For-Letter/a>
     */
    template <typename ELEMENT_TYPE>
    class Ptr : public Streams::Ptr<ELEMENT_TYPE> {
    private:
        using inherited = typename Streams::Ptr<ELEMENT_TYPE>;

    public:
        using ElementType = ELEMENT_TYPE;

    public:
        /**
         *  defaults to null (empty ())
         *
         * shared_ptr<IRep> rep is the underlying shared input Stream object.
         */
        Ptr () = default;
        Ptr (nullptr_t);
        Ptr (const Ptr&)     = default;
        Ptr (Ptr&&) noexcept = default;
        Ptr (const shared_ptr<IRep<ELEMENT_TYPE>>& rep);
        template <typename ASSTREAMABLE>
        Ptr (ASSTREAMABLE&& src)
            requires
        // NOTE qCompilerAndStdLib_template_requires_doesnt_work_with_specialization_Buggy workaround NOT required DIRECTLY HERE but due to similar hack in Memory::BLOB::As()...
#if qCompilerAndStdLib_template_requires_doesnt_work_with_specialization_Buggy
            same_as<byte, ELEMENT_TYPE> and
#endif
            requires (ASSTREAMABLE) { src.template As<Ptr<ELEMENT_TYPE>> (); }

#if qCompilerAndStdLib_template_requires_doesnt_work_with_specialization_Buggy
            : inherited{src.template As<Ptr<ELEMENT_TYPE>> ()} {}
#endif
            ;

    public:
        /**
         */
        nonvirtual Ptr& operator= (Ptr&&) noexcept = default;
        nonvirtual Ptr& operator= (const Ptr&)     = default;

    public:
        /**
         *  Put the input stream in a state where it cannot be read from anymore.
         *
         *  A caller rarely needs to call Close (): when the last Ptr to a stream goes, the stream is destroyed, and it releases
         *  what it holds (e.g. a FileInputStream closes its file). But Close () ends the stream at once, for every Ptr that
         *  shares it - which can be handy to tell the stream's source that no more will be read (how depends on the kind of
         *  stream). And Close () gives a failure while closing a place to be thrown: in the rep's destructor, an exception must
         *  be suppressed, and shows only in the debug trace log (DbgTrace).
         *
         *  \note Close () closes the stream, not this Ptr: the Ptr still refers to the now-closed stream (it is not == nullptr,
         *        and IsOpen () is false). To release it as well, set it to nullptr after Close ().
         *
         *  \note Using a stream after it is closed (e.g. Read, Seek) is a Require failure, not an exception. The code that shares
         *        a stream is the one to make sure nothing uses it after Close () - which falls out of normal use.
         *
         *  \note Close () - and IsOpen () are intentionally duplicated in InputStream () and OutputStream () classes. This is so
         *        you can close down the OutputStream side of an InputOutputStream, and leave open the InputStream side - so it sees EOF.
         *
         *  \note Close () on a stream that wraps another stream (e.g. a BufferedInputStream, a compressing or decrypting stream,
         *        an InputSubStream, ...) closes the stream it wraps as well. Letting a wrapper go - destroying it, or setting its
         *        last Ptr to nullptr - only drops the wrapper's own Ptr to the stream it wraps: that stream stays open while anything else holds
         *        a Ptr to it, and is destroyed only when its last Ptr goes. So to stop using a wrapper that is only a view into a
         *        stream that continues (e.g. an InputSubStream over a connection, one part of a multi-part compressed stream), let it
         *        go: calling Close () on it would close the stream it reads as well.
         *
         *  \note Close () may be called on a stream already closed (since Stroika v3.0d12) - e.g. after a wrapper that closes
         *        the stream it wraps, or on a cleanup path that cannot know whether the normal path closed it; it then does
         *        nothing.
         */
        nonvirtual void Close () const;

    public:
        /**
         *  Return true, unless a call to Close () has been done on the underlying stream (not just Ptr).
         *
         *  \note InputStream and OutputStream (when mixed in InputOutputStream) have separate IsOpen/IsClosed flags, so you
         *        can call Close on the write side of the stream and still read from the InputStream side.
         *
         *  @see Close ()
         */
        nonvirtual bool IsOpen () const;

    public:
        /**
         * GetOffset () returns the currently seeked offset. This is the same as SeekBlocking (eFromCurrent, 0).
         *
         *  \pre IsOpen ()
         *
         *  \note does NOT require IsSeekable () so always must be supported by rep
         */
        nonvirtual SeekOffsetType GetOffset () const;

    public:
        /**
         *  @name All seeks: every overload of Seek (), SeekBlocking () and SeekNonBlocking ()
         *
         *  This applies to each of them. Each one's own comment, below, says only what is particular to it.
         *
         *  The new position is measured in Stream element increments, from the start of the stream (as GetOffset ()).
         *
         *  A target before the start or past the end throws range_error, leaving the offset unchanged (@see Stream.h, "Seeking",
         *  for the rule every seekable stream follows) - blocking or not: a source known to end before the target is not
         *  would-block. Only would-block is returned: any other failure throws.
         *
         *  \pre IsSeekable ()
         */
        ///@{
        /**
         *  \brief Usually call SeekBlocking () instead - this form is for code that passes on its caller's choice: move the offset to whence + offset (the one-argument form: from the start), returning it - or, with eDontBlock, the unexpected EWouldBlock where that would wait for data
         *
         *  As with Read (span, NoDataAvailableHandling), a wrapper stream's rep uses this form to pass on its caller's choice;
         *  code that must not wait calls SeekNonBlocking (). With
         *  eBlockIfNoDataAvailable it always returns the new offset: a stream that cannot know where its target is without reading
         *  to it (e.g. a BufferedInputStream made seekable over a stream that is not, or a seekable text reader) reads ahead as far
         *  as the target - waiting for its source to supply it. With eDontBlock it reads only what the source has ready: if that
         *  reaches the target, it returns the new offset; if not, it returns the unexpected EWouldBlock, with the offset unchanged -
         *  and what it did read ahead stays buffered, so calling it again (once the source has more) continues from there. For a
         *  stream whose seek never waits (e.g. a file or a MemoryStream) the two are the same.
         *
         *  \note OutputStream::Ptr::Seek () takes no NoDataAvailableHandling: a write's seek never waits for data. Nor does
         *         InputOutputStream::Ptr's SeekRead (), whose Seek () would mean both sides.
         *
         *  @see "All seeks", above: what applies to every seek
         *  @see Execution::ThrowIfFailed () - ThrowIfFailed (Seek (...)) throws EWouldBlock instead of returning it
         */
        nonvirtual Common::StdCompat::expected<SeekOffsetType, EWouldBlock> Seek (SeekOffsetType offset, NoDataAvailableHandling blockFlag) const;
        nonvirtual Common::StdCompat::expected<SeekOffsetType, EWouldBlock> Seek (Whence whence, SignedSeekOffsetType offset,
                                                                                  NoDataAvailableHandling blockFlag) const; ///< \brief Seek (), relative to whence

    public:
        /**
         *  \brief Seek (..., eBlockIfNoDataAvailable): the new offset - the seek to reach for first
         *
         *  \par Example Usage
         *      \code
         *          SeekOffsetType start = in.GetOffset ();
         *          Format         f     = DetectFormat (in); // reads some of it
         *          in.SeekBlocking (start);                    // and goes back, to read it all as that format
         *          ...
         *          in.SeekBlocking (eFromEnd, -4);             // to the last 4 elements
         *      \endcode
         *
         *  @see "All seeks", above: what applies to every seek
         */
        nonvirtual SeekOffsetType SeekBlocking (SeekOffsetType offset) const;
        nonvirtual SeekOffsetType SeekBlocking (Whence whence, SignedSeekOffsetType offset) const; ///< \brief SeekBlocking (), relative to whence

    public:
        /**
         *  \brief Seek (..., eDontBlock): the new offset, or the unexpected EWouldBlock where the seek would wait for data
         *
         *  @see "All seeks", above: what applies to every seek
         */
        nonvirtual Common::StdCompat::expected<SeekOffsetType, EWouldBlock> SeekNonBlocking (SeekOffsetType offset) const;
        nonvirtual Common::StdCompat::expected<SeekOffsetType, EWouldBlock> SeekNonBlocking (Whence whence, SignedSeekOffsetType offset) const; ///< \brief SeekNonBlocking (), relative to whence
        ///@}

    public:
        /**
         *  \brief returns nullopt if nothing known available, zero if known EOF, and any other number of elements (typically 1) if that number know to be available to read
         *
         *  \see also (different) RemainingLength ()
         *
         *  \pre IsOpen ()
         */
        nonvirtual optional<size_t> AvailableToRead () const;

    public:
        /**
         * return nullopt if nothing available
         * else do Read() of all elements available and return that buffer
         */
        nonvirtual optional<Memory::InlineBuffer<ELEMENT_TYPE>> ReadAllAvailable () const;

    public:
        /**
         *  \brief returns nullopt if not known (typical, and the default) - but sometimes it is known, and quite helpful)
         * 
         *  \note - Similar to AvailableToRead, but different. For example, on a socket-stream, you can tell how many bytes
         *        are available to read (buffered by kernel). But no guess about the remaining length of the stream (how many bytes
         *        will appear before end).
         * 
         *        But for a disk file, you MIGHT (not always - like unix special files) know the length of the file. This is for that case.
         *
         *  \note If it throws, the stream's offset may have moved: a stream may find its end by seeking there and back (a file
         *        does), and a failure part way leaves the offset wherever it was then.
         *
         *  \pre IsOpen ()
         */
        nonvirtual optional<SeekOffsetType> RemainingLength () const;

    public:
        /**
         *  @name All reads: every overload of Read (), ReadBlocking () and ReadNonBlocking ()
         *
         *  This applies to each of them. Each one's own comment, below, says only what is particular to it.
         *
         *  A read that returns data returns at least one element, perhaps fewer than its buffer holds, without prejudice about
         *  how much more is available. An empty span means EOF (from ReadBlocking () of one element, nullopt), and a read after
         *  EOF returns EOF again.
         *
         *  Only would-block is ever returned, by a read that asked not to block: any other failure (e.g. an I/O error) throws,
         *  unlike a Quietly API, which returns its failures.
         *
         *  \pre not intoBuffer.empty (), for every read into a span (all but ReadBlocking () of one element)
         */
        ///@{
        /**
         *  \brief Usually call ReadBlocking () instead - this form is for code that passes on its caller's choice: read into intoBuffer, blocking or not as blockFlag says
         *
         *  ReadBlocking () returns the span itself, with no expected to unwrap, and plain blocking code is the simplest to write,
         *  read and debug. Code that must not wait calls ReadNonBlocking (). This form is for code that passes on a choice its own
         *  caller made, as a wrapper stream's rep does (e.g. BufferedInputStream's): with the named forms alone it would have to
         *  branch on the flag, and the two return different types.
         *
         *  \par Example Usage
         *      \code
         *          // a wrapper stream's rep, counting what it reads from its source - blocking or not, as its own caller asked
         *          virtual Common::StdCompat::expected<span<byte>, EWouldBlock> Read (span<byte> intoBuffer, NoDataAvailableHandling blockFlag) override
         *          {
         *              auto r = fSource_.Read (intoBuffer, blockFlag);
         *              if (r) {
         *                  fBytesRead_ += r->size ();
         *              }
         *              return r; // a would-block passes back to the caller who asked not to block
         *          }
         *      \endcode
         *
         *  It returns the unexpected EWouldBlock only if blockFlag is eDontBlock and no data is available without blocking (no
         *  activity stack is captured in that EWouldBlock; @see EWouldBlock, and Execution::ThrowIfFailed () to throw it).
         *  With eBlockIfNoDataAvailable it blocks until data is available.
         *
         *  @see "All reads", above: what applies to every read
         *  @see ReadBlocking ()    - often simplest to use API
         *  @see ReadNonBlocking ()
         *  @see Execution::ThrowIfFailed () - ThrowIfFailed (Read (...)) throws EWouldBlock instead of returning it
         *  @see ReadAll () to read all the data from the stream at once.
         */
        nonvirtual Common::StdCompat::expected<span<ElementType>, EWouldBlock> Read (span<ElementType> intoBuffer, NoDataAvailableHandling blockFlag) const;

    public:
        /**
         *  \brief ReadBlocking () reads either a single element, or fills in argument intoBuffer - blocking as long as needed, so it never returns or throws EWouldBlock
         *
         *  The read to reach for first (@see Read () for when another fits better).
         *
         *  ReadBlocking ():
         *      Reads a single element (blocking as long as needed) - or nullopt when at EOF.
         * 
         *  ReadBlocking(span<ElementType> intoBuffer) 
         *      fills in subspan with at least one element (or zero if at EOF)
         * 
         *  ReadBlocking(...ElementType upToSentinel) - reads one element at a time into intoBuffer, including copying the sentinel
         *  and returns the span of elements read (NOT including the sentinel). Could be the building block of something like ReadLine()...
         *
         *  \par Example Usage
         *      \code
         *          // a span at a time: at least one element (perhaps fewer than asked), or an empty span at EOF
         *          byte buf[1024];
         *          for (span<byte> r = in.ReadBlocking (span{buf}); not r.empty (); r = in.ReadBlocking (span{buf})) {
         *              Process (r);
         *          }
         *
         *          // an element at a time (a StreamReader does this much faster)
         *          while (optional<byte> b = in.ReadBlocking ()) {
         *              Process (*b);
         *          }
         *      \endcode
         *
         *  @see "All reads", above: what applies to every read
         */
        nonvirtual optional<ElementType> ReadBlocking () const;
        nonvirtual span<ElementType> ReadBlocking (span<ElementType> intoBuffer) const;
        nonvirtual span<ElementType> ReadBlocking (Memory::InlineBuffer<ElementType>* intoBuffer, ElementType upToSentinel) const;

    public:
        /**
         * \brief read into intoBuffer - returning the unexpected EWouldBlock if would block, and else returning subspan of input with read data present
         * 
         *  same as Read (intoBuffer, NoDataAvailableHandling::eDontBlock)
         *
         *  @see "All reads", above: what applies to every read
         */
        nonvirtual Common::StdCompat::expected<span<ElementType>, EWouldBlock> ReadNonBlocking (span<ElementType> intoBuffer) const;
        ///@}

    public:
        /**
         *  \brief block until one item available, read it and return it (seeking back before returning) - and returns nullopt for EOF.
         *
         * Same as ReadBlocking () - reading one element, but \pre IsSeekable, and seeks back to original position - nullopt implies
         *  \note    PeekBlocking will block if no data available
         * 
         *  PeekBlocking () requires a stream that can seek. To look ahead in a stream that cannot seek (e.g. a SocketStream), a
         *  caller can read it through a StreamReader constructed with StreamReaderSupport::Options::fSynchronizeToUnderlyingStream
         *  false: that StreamReader's Peek () works on any stream, because it peeks into what the reader has already read ahead.
         *  Or the caller can wrap the stream with ToSeekableInputStream::New (), which makes it seekable by keeping what it reads.
         *
         *      \pre IsSeekable ()
         */
        nonvirtual optional<ElementType> PeekBlocking () const;

    public:
        /**
         *  \brief check if the stream is currently at EOF
         *
         *  \note - IsAtEOF/0 does a blocking Read () call.
         *  \note - IsAtEOF (eDontBlock) returns optional<bool> - nullopt if would block, and false if known not at EOF, and true if known EOF; 
         *          this differs from most Stroika streams APIs - in that nullopt here means 'EWouldBlock';
         *          on a stream that is not seekable, this is answered by AvailableToRead ().
         *
         *  \pre IsSeekable () - except for IsAtEOF (eDontBlock), which works on any stream
         */
        nonvirtual bool IsAtEOF () const;
        nonvirtual optional<bool> IsAtEOF (NoDataAvailableHandling blockFlag) const;

    public:
        /**
         *  \brief Read one POD_TYPE object, or a span of them, from their bytes - for binary formats; OutputStream::Ptr::WriteRaw () writes them
         *
         *  ReadRaw is for a binary stream's fixed-size records (e.g. a file header). Each record is read as its bytes are laid
         *  out in memory, so in this machine's byte order, with its padding - as WriteRaw writes them.
         *
         *  ReadRaw<POD_TYPE> () reads exactly one record (e.g. ReadRaw<Header> ()), waiting until all of its bytes have arrived.
         *  It works on any stream, seekable or not.
         *
         *  ReadRaw (span) works like Read (), but in whole records: it waits until at least one record has arrived, then returns
         *  as many whole records as have arrived (up to the span's size), without waiting for the rest. That suits reading
         *  records in batches from a stream that can make you wait, such as a socket's. If the bytes it read end partway through
         *  a record, it seeks back over that part, so the next read starts at the beginning of that record. So reading more
         *  than one record requires IsSeekable (); to use it on a socket's stream, make that stream seekable with
         *  ToSeekableInputStream.
         *
         *  Both throw EOFException if the stream ends before a whole record has arrived.
         *
         *  WriteRaw does nothing more than Write (), because a write is all or nothing. ReadRaw does more than Read () or
         *  ReadAll (), because a read can come up short and end inside a record: ReadRaw waits for the rest of that record,
         *  seeks back over it, or throws EOFException.
         *
         *  ReadRaw always blocks. A non-blocking version could find only part of a record available, and would have nowhere
         *  to keep the part it had already read.
         *
         *  Only on binary streams (InputStream::Ptr<byte>).
         *
         *  \par Example Usage
         *      \code
         *          // reading what OutputStream::Ptr::WriteRaw's example wrote
         *          InputStream::Ptr<byte> in = IO::FileSystem::FileInputStream::New ("points.bin");
         *          Header                 h  = in.ReadRaw<Header> ();
         *          Point                  buf[100];
         *          // span<Point>{buf}, not span{buf}: a fixed-size span<Point, 100> does not match span<POD_TYPE>
         *          span<Point> got = in.ReadRaw (span<Point>{buf}); // at least one Point, and as many as have arrived
         *      \endcode
         *
         *  \pre IsOpen ()
         */
        template <typename POD_TYPE>
        nonvirtual POD_TYPE ReadRaw () const
            requires (same_as<ELEMENT_TYPE, byte> and is_standard_layout_v<POD_TYPE>);
        template <typename POD_TYPE>
        nonvirtual span<POD_TYPE> ReadRaw (span<POD_TYPE> intoBuffer) const
            requires (same_as<ELEMENT_TYPE, byte> and is_standard_layout_v<POD_TYPE>)
        ; ///< \brief Read () in whole records: at least one, and as many as have arrived

    public:
        /**
         * Readline looks for a trailing bare CR, or bare LF, or CRLF. It returns whatever line-terminator
         * it encounters as part of the read line.
         *
         *  ReadLine() will return an empty string iff EOF.
         *
         *      \pre IsSeekable () to implement read-ahead required for CRLF mapping support 
         *
         *  To read lines from a stream that cannot seek (e.g. a SocketStream), a caller can read it through a
         *  StreamReader<Character> constructed with StreamReaderSupport::Options::fSynchronizeToUnderlyingStream false, and call
         *  that reader's ReadLine (). Or, to keep using this API, the caller can wrap the stream with ToSeekableInputStream::New ().
         *
         *  \note This reads one character at a time, which is slow for more than a few lines: StreamReader<Character>::ReadLine () reads
         *        through a buffer.
         *
         *  This API is always blocking.
         */
        nonvirtual String ReadLine () const
            requires (same_as<ELEMENT_TYPE, Character>);

    public:
        /**
         *  Returns Iterable<String> object, so you can
         *  write code:
         *          for (String line : stream.ReadLines ()) {
         *          }
         *
         *  Like ReadLine(), the returned lines include trailing newlines/etc.
         * 
         *  However, UNLIKE ReadLine(), this function does NOT require the input stream be seekable!
         *
         *  The lines are read lazily: the first one by this call, and each later one as the iteration moves to it. So the result can be
         *  iterated only once, as its lines are then gone from the stream.
         *
         *  \note Do NOT use the stream (this Ptr, or a copy of it) for anything else during the iteration, or grave disorder may result:
         *        the iteration goes on from wherever the stream then is. And over a stream that cannot seek, the iteration may hold a
         *        character that the stream no longer has: after a line that ends in CR, the next character has been read already, to
         *        see whether it is an LF.
         *
         *  \note This reads one character at a time, which is slow for more than a few lines: StreamReader<Character>::ReadLines () reads
         *        through a buffer. It too can read a stream that cannot seek (StreamReaderSupport::Options::fSynchronizeToUnderlyingStream
         *        false).
         *
         *  This API is always blocking.
         */
        nonvirtual Iterable<String> ReadLines () const
            requires (same_as<ELEMENT_TYPE, Character>);

    public:
        /**
         *  ReadAll/size_t upTo
         *      Read from the current seek position, until EOF or upTo elements read (whichever comes first),
         *      and accumulate all of it into a String or BLOB (depending on stream type).
         *
         *      Note - since the stream may not start at the beginning, this isn't necessarily ALL
         *      that was in the stream -just all that remains.
         *
         *      Also - since upTo elements may be read before EOF, the stream may or may not be at the
         *      EOF state/position after ReadAll ().
         *
         *      \pre upTo >= 1
         *
         *  ReadAll/span<ElementType> intoBuffer
         *      Like Read, in that it reads all the elements that will fit into the range intoBuffer.
         *      However, this guarantees to read all the data that will fit before returning (Read () only
         *      guarantees to read at least one element).
         *
         *      So this can be handy when you KNOW you have a buffer large enough to read all the data in
         *      the file, you can read without having to check the number of elements read and re-call Read().
         *
         *      ReadAll will always return a subspan of intoBuffer (or empty).
         *
         *      \pre intoEnd-intoStart >= 1
         *
         *  \note ReadAll () will block if the stream is not KNOWN to be at EOF, and we just ran out of data. Use
         *        @see ReadNonBlocking () or Read (eDontBlock) to get non-blocking read behavior.
         * 
         *  \note ReadAll is ONLY available in a blocking form, because to handle to handle the non-blocking case
         *        we might need to either seek back, or have internal buffering to manage a partial read (could possibly
         *        extend API like this in the future but no need).
         *
         *  @see ReadRaw()
         *  @see Streams::CopyAll()
         * 
         *  \note ReadAll -> BLOB <template> in cpp file and templated just due to deadly include embrace.
         *        cannot get working with require() since to be in CPP file, need to use template
         *        specialization, and cannot specify requires with template specialization (or I cannot figure out how)
         */
        nonvirtual String ReadAll (size_t upTo = numeric_limits<size_t>::max ()) const
            requires (same_as<ELEMENT_TYPE, Character>);
        nonvirtual Memory::BLOB ReadAll (size_t upTo = numeric_limits<size_t>::max ()) const
#if 0
            requires (same_as<ELEMENT_TYPE, byte>)  // get compile error on vis studio when we specailize - not sure if LGP bug or compiler bug...--LGP 2023-12-28
#endif
            ;
        template <typename ELEMENT_TYPE2, size_t EXTENT2_T>
        nonvirtual span<ElementType> ReadAll (span<ELEMENT_TYPE2, EXTENT2_T> intoBuffer) const
            requires (same_as<ELEMENT_TYPE, ELEMENT_TYPE2>);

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
        // DEPRECATED - kept only so code written for older Stroika versions keeps compiling
        [[deprecated ("Since Stroika v3.0d26 use Close () then reset ()")]] void Close (bool reset)
        {
            Close ();
            if (reset) {
                this->reset ();
            }
        }
        [[deprecated ("Since Stroika v3.0d14 use ReadBlocking().value_or(0) typically")]] Characters::Character
        ReadCharacter (NoDataAvailableHandling blockFlag = NoDataAvailableHandling::eBlockIfNoDataAvailable) const
            requires (same_as<ELEMENT_TYPE, Characters::Character>)
        {
            Characters::Character c;
            if (Execution::ThrowIfFailed (Read (span{&c, 1}, blockFlag)).size () == 1) [[likely]] {
                return c;
            }
            return '\0';
        }
        [[deprecated (
            "Since Stroika v3.0d14 Instead call ReadBlocking()to get nullopt result for EOF - or ThrowIfFailed (Read (...)) if ever "
            "called with eNonBlocking")]] optional<ElementType>
        Read (NoDataAvailableHandling blockFlag = NoDataAvailableHandling::eBlockIfNoDataAvailable) const
        {
            ELEMENT_TYPE b; // intentionally uninitialized in case POD-type, filled in by Read or not used
            return Execution::ThrowIfFailed (this->Read (span{&b, 1}, blockFlag)).size () == 0 ? optional<ElementType>{} : b;
        }
        [[deprecated ("Since Stroika v3.0d14 Consider PeekBlocking")]] optional<ElementType>
        Peek (NoDataAvailableHandling blockFlag = NoDataAvailableHandling::eBlockIfNoDataAvailable) const
        {
            Debug::AssertExternallySynchronizedChecker::ReadContext declareContext{this->_fThisAssertExternallySynchronized};
            Require (this->IsSeekable ());
            Require (IsOpen ());
            SeekOffsetType saved  = GetOffset ();
            auto           result = this->Read (blockFlag);
            this->SeekBlocking (saved);
            return result;
        }
        [[deprecated ("Since Stroika v3.0d14 maybe")]] span<ElementType>
        Peek (span<ElementType> intoBuffer, NoDataAvailableHandling blockFlag = NoDataAvailableHandling::eBlockIfNoDataAvailable) const
        {
            Debug::AssertExternallySynchronizedChecker::ReadContext declareContext{this->_fThisAssertExternallySynchronized};
            Require (this->IsSeekable ());
            Require (IsOpen ());
            SeekOffsetType saved  = GetOffset ();
            auto           result = Execution::ThrowIfFailed (this->Read (intoBuffer, blockFlag));
            this->SeekBlocking (saved);
            return result;
        }
        [[deprecated ("Since Stroika v3.0d26 use ThrowIfFailed (Read (...))")]] span<ElementType> ReadOrThrow (span<ElementType> intoBuffer,
                                                                                                               NoDataAvailableHandling blockFlag) const;
        [[deprecated ("Since Stroika v3.0d26 use SeekBlocking ()")]] SeekOffsetType Seek (SeekOffsetType offset) const;
        [[deprecated ("Since Stroika v3.0d26 use SeekBlocking ()")]] SeekOffsetType Seek (Whence whence, SignedSeekOffsetType offset) const;
        [[deprecated ("Since Stroika v3.0d5 use IsDataAvailableToRead ()")]] optional<size_t> ReadNonBlocking () const;
        [[deprecated ("Since Stroika v3.0d5 use Read (span, NoDataAvailableHandling::eDontBlock )")]] optional<size_t>
        ReadNonBlocking (ElementType* intoStart, ElementType* intoEnd) const;
        [[deprecated ("Since Strokka v3.0d5 deprecated since not widely used and very specific purpose and directly implementingable given "
                      "apis")]] SeekOffsetType
        GetOffsetToEndOfStream () const
        {
            Debug::AssertExternallySynchronizedChecker::ReadContext declareContext{this->_fThisAssertExternallySynchronized};
            Require (IsOpen ());
            SeekOffsetType savedReadFrom = GetOffset ();
            SeekOffsetType size          = SeekBlocking (eFromEnd, 0);
            SeekBlocking (eFromStart, savedReadFrom);
            Assert (size >= savedReadFrom);
            size -= savedReadFrom;
            return size;
        }
        [[deprecated ("Since Stroika v3.0d5 use span overload")]] size_t Read (ElementType* intoStart, ElementType* intoEnd) const
        {
            return Read (span{intoStart, intoEnd}).size ();
        }
        [[deprecated ("Since Stroika v3.0d5 use span overload")]] size_t Peek (ElementType* intoStart, ElementType* intoEnd) const
        {
            return Peek (span{intoStart, intoEnd}).size ();
        }
        template <typename POD_TYPE>
        [[deprecated ("Since Stroika v3.0d5 use span overload")]] void ReadRaw (POD_TYPE* start, POD_TYPE* end) const
            requires (same_as<ELEMENT_TYPE, byte> and is_standard_layout_v<POD_TYPE>)
        {
            ReadRaw (span{start, end});
        }
        [[deprecated ("Since Stroika v3.0d5 use span overload")]] size_t ReadAll (ElementType* intoStart, ElementType* intoEnd) const
        {
            return ReadAll (span{intoStart, intoEnd}).size ();
        }
    };

    /**
     *  \note   \em Thread-Safety   <a href="Thread-Safety.md#Thread-Safety-Rules-Depends-On-Subtype">Thread-Safety-Rules-Depends-On-Subtype/a>
     *
     */
    template <typename ELEMENT_TYPE>
    class IRep : public Streams::IRep<ELEMENT_TYPE> {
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
         *  May (but typically not) called before destruction. If called, \pre no other read or seek etc operations.
         *
         *  \note - 'Require (IsOpen()) automatically checked in Ptr wrappers for things like Read, so subclassers don't need to
         *          do that in implementing reps, but probably good docs/style todo in both places.'
         * 
         *  \note this could have just be called 'close' but we want to be able to mix InputStream::IRep and OutputStream::IRep without conflict.
         */
        virtual void CloseRead () = 0;

    public:
        /**
         *  return true iff CloseRead () has not been called (cannot construct closed stream)
         * 
         *  \note this could have just be called 'IsOpen' but we want to be able to mix InputStream::IRep and OutputStream::IRep without conflict.
         */
        virtual bool IsOpenRead () const = 0;

    public:
        /**
         *  \note this could have just be called 'GetOffset' but we want to be able to mix InputStream::IRep and OutputStream::IRep without conflict.
         */
        virtual SeekOffsetType GetReadOffset () const = 0;

    public:
        /**
         *  \brief the rep's seek, behind Ptr::Seek (), SeekBlocking () and SeekNonBlocking (): to whence + offset, returning the new offset - or, with eDontBlock, the unexpected EWouldBlock where that would wait for data
         *
         *  Like Read (), it takes the caller's NoDataAvailableHandling (SeekBlocking () passes eBlockIfNoDataAvailable, and never gets
         *  would-block). Most reps' seeks cannot wait (a file, a MemoryStream), and ignore blockFlag. A rep whose seek reads ahead
         *  to find its target - and so can wait for its source - reads, for eDontBlock, only what is ready: if that falls short of
         *  the target it returns Common::StdCompat::unexpected<EWouldBlock>{EWouldBlock::kThe}, leaving the offset as it was, and
         *  what it read ahead buffered, so the next call continues. A rep that passes the seek on to another stream passes
         *  blockFlag on.
         *
         *  An offset outside the stream - before its start, or past its end - throws range_error, leaving the offset unchanged
         *  (@see Stream.h, "Seeking", for the rule every override follows) - with either blockFlag.
         *
         *  \pre IsSeekable ()
         *
         *  \note this could have just be called 'Seek' but we want to be able to mix InputStream::IRep and OutputStream::IRep without conflict.
         *
         *  \note if not seekable - default does AssertNotImplemented (); so must override iff IsSeekable
         */
        virtual Common::StdCompat::expected<SeekOffsetType, EWouldBlock> SeekRead (Whence whence, SignedSeekOffsetType offset,
                                                                                   NoDataAvailableHandling blockFlag);

    public:
        /**
         *  \brief returns nullopt if nothing known available, zero if known EOF, and any other number of elements (typically 1) if that number know to be available to read
         * 
         *  Default implementation - if seekable - does a read, and then seeks back, so flexible, but fairly inefficient.
         *  Subclassers MUST re-implement this function if not IsSeekable (); and should re-implement for efficiency sake.
         */
        virtual optional<size_t> AvailableToRead ();

    public:
        /**
         *  \brief returns nullopt if not known (typical, and the default) - but sometimes it is known, and quite helpful)
         *
         *  \note May seek to find the end; if it throws, the offset may have moved (as Ptr::RemainingLength documents).
         */
        virtual optional<SeekOffsetType> RemainingLength ();

    public:
        /**
         *  \req incoming intoBuffer must be a valid, non-empty span of elements (to be overwritten).
         * 
         *  Returns empty span iff EOF, and otherwise intoBuffer.subspan(0,number of ELEMENT_TYPE elements read).
         *  BLOCKING until data is available, but can return with fewer bytes than bufSize
         *  without prejudice about how much more is available.
         * 
         *  Blocking:
         *      o   If blockFlag == eBlockIfNoDataAvailable, always blocks until data available and returns a value (never the error)
         *      o   if blockFlag == eDontBlock, will return the unexpected EWouldBlock::kThe (written
         *          Common::StdCompat::unexpected<EWouldBlock>{EWouldBlock::kThe}) if would block, and else the elements read
         *      In EITHER case, NEVER throws EWouldBlock (can throw other stuff). Callers wanting a throw use Execution::ThrowIfFailed.
         */
        virtual Common::StdCompat::expected<span<ElementType>, EWouldBlock> Read (span<ElementType> intoBuffer, NoDataAvailableHandling blockFlag) = 0;
    };

}

/*
 ********************************************************************************
 ***************************** Implementation Details ***************************
 ********************************************************************************
 */
#include "InputStream.inl"

#endif /*_Stroika_Foundation_Streams_InputStream_h_*/
