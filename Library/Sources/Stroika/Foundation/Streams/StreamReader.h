/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#ifndef _Stroika_Foundation_Streams_StreamReader_h_
#define _Stroika_Foundation_Streams_StreamReader_h_ 1

#include "Stroika/Foundation/StroikaPreComp.h"

#include <algorithm>
#include <concepts>
#include <memory>
#include <vector>

#include "Stroika/Foundation/Common/Common.h"
#include "Stroika/Foundation/Memory/BLOB.h"
#include "Stroika/Foundation/Streams/InputStream.h"

/**
 *  \file
 *
 *  \note Code-Status:  <a href="Code-Status.md#Beta">Beta</a>
 */

namespace Stroika::Foundation::Streams {

    namespace StreamReaderSupport {
        /**
         *  \brief What a StreamReader does, when it is done, with what it read from its stream but its caller did not read from it
         *
         *  For speed, a StreamReader reads ahead of its caller, so the stream is usually further on than the reader's offset. What lies
         *  between the two is unread. That does not matter while the reader is in use, but it does to a caller that goes on reading the
         *  stream itself afterwards.
         *
         *  There is no default, because only the caller knows whether the stream will be read on.
         */
        enum class UnreadFlag {
            /**
             *  When the reader is done, it gives what is unread back to the stream: it seeks the stream back to the reader's offset. So
             *  the caller can go on reading the stream itself, as if the reader had read only what the caller took from it: e.g. a JSON
             *  value, with another after it in the same stream. That needs a stream that can seek.
             * 
             *  This is the safest choice, but may waste time needlessly, and requires a seekable stream.
             *
             *  @see StreamReader::SynchronizeToUnderlyingStream (), which the StreamReader destructor calls
             */
            eGiveBackUnread,

            /**
             *  When the reader is done, what is unread is lost: the reader leaves the stream wherever its read-ahead got to, so nobody
             *  should read on from there. The stream need not be seekable: it can be a socket, or a pipe. This suits a reader that reads
             *  to the end, or one whose stream nobody else uses.
             */
            eDiscardUnread,
        };
        using UnreadFlag::eDiscardUnread;
        using UnreadFlag::eGiveBackUnread;

        /**
         *  \brief how a StreamReader treats the stream it reads - @see StreamReader::GetOptions ()
         */
        struct Options {
            /**
             *  fLookBack says how far back from the farthest point read (the farthest the reader's offset has been) the reader keeps
             *  what it read; nullopt keeps all of it.
             *
             *  It matters only over a stream that cannot seek. There a seek back is served from what the reader kept: a seek back to
             *  a target at most fLookBack elements before the farthest point read is always served, and one further back is a
             *  precondition violation (@see StreamReader::Seek ()). The reader then holds about fLookBack elements, plus the block or
             *  two it read last. Over a stream that can seek, the reader seeks the stream again instead, so it keeps only its last
             *  blocks (some tens of thousands of elements), whatever fLookBack says.
             */
            optional<size_t> fLookBack{1024};
        };
    }
    using StreamReaderSupport::UnreadFlag::eDiscardUnread;
    using StreamReaderSupport::UnreadFlag::eGiveBackUnread;

    /**
     *  \brief Read an InputStream through the same API that InputStream::Ptr has, but with significantly better performance, and always seekable
     *
     *  A caller can make a StreamReader of its stream, and call the same methods on that, for either of its two purposes:
     *      o   speed - above all to read much in small pieces, an element or a line at a time
     *      o   to seek, even over a stream that cannot (within limits, @see Seek ())
     *
     * \see also https://learn.microsoft.com/en-us/dotnet/api/system.io.streamreader?view=net-8.0 - similar idea, except there you specify conversion from
     *      binary stream.
     *
     *  \par Example Usage
     *      \code
     *          // this reads 'in' to its end, so it does not matter where the reader leaves it
     *          StreamReader<Character> reader{in, eDiscardUnread};
     *          for (const String& line : reader.ReadLines ()) {
     *              DbgTrace ("line={}"_f, line);
     *          }
     *      \endcode
     *
     *  \note A StreamReader is always seekable - over a stream that cannot seek, within limits (@see Seek ()). Constructed with
     *        eGiveBackUnread, it requires the stream it reads to be seekable as well. With eDiscardUnread, it also reads a stream that
     *        cannot seek (e.g. a SocketStream). @see StreamReaderSupport::UnreadFlag
     * 
     *  \note Similar to BufferedInputStream - but that provides an actual Stream object, and is slightly less performant for direct use.
     * 
     *  TODO:
     *      \todo consider if should take templated parameter indicating buffer size (really template parameter StreamReaderDefaultOptions - with various settings)
     */
    template <typename ELEMENT_TYPE>
    struct StreamReader {
    public:
        /**
         */
        using ElementType = ELEMENT_TYPE;

    public:
        /**
         *  \note Do NOT use the InputStream::Ptr<ElementType> passed in at the same time as its being used by the
         *        StreamReader, or grave disorder may result. StreamReader assumes its the only one seeking and reading
         *        through the input stream. See SynchronizeToUnderlyingStream ().
         * 
         *  \note At destruction, StreamReader automatically calls SynchronizeToUnderlyingStream - but only if unread is eGiveBackUnread.
         *
         *  \note Before Stroika v3.0d27, unread was Options::fSynchronizeToUnderlyingStream: true, the default, was eGiveBackUnread.
         *
         *  \pre underlyingReadFromStreamAdopted.IsSeekable () or unread == eDiscardUnread     // so it can read ahead and synchronize back in dtor
         */
        StreamReader (const typename InputStream::Ptr<ElementType>& underlyingReadFromStreamAdopted, StreamReaderSupport::UnreadFlag unread,
                      const StreamReaderSupport::Options& options = {});
        StreamReader ()                    = delete;
        StreamReader (const StreamReader&) = delete;

    public:
        /**
         *  \note if GetUnreadFlag () == eGiveBackUnread, this does IgnoreExceptionsForCall (this->SynchronizeToUnderlyingStream ())
         */
        ~StreamReader ();

    public:
        /**
         *  \brief what this reader does with what is unread when it is done - as it was constructed
         */
        nonvirtual StreamReaderSupport::UnreadFlag GetUnreadFlag () const;

    public:
        /**
         *  \brief the options this reader was constructed with
         */
        nonvirtual const StreamReaderSupport::Options& GetOptions () const;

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
         *  \pre not intoBuffer.empty (), for every read into a span (all but ReadBlocking () of one element)
         */
        ///@{
        /**
         *  \brief Usually call ReadBlocking () instead - this form is for code that passes on its caller's choice: read into intoBuffer, blocking or not as blockFlag says
         * 
         *  It returns the unexpected EWouldBlock only if blockFlag is eDontBlock and no data is available without blocking. With
         *  eBlockIfNoDataAvailable it blocks until data is available.
         *
         *  @see "All reads", above: what applies to every read
         *  @see ReadBlocking ()    - often simplest to use API
         *  @see ReadNonBlocking ()
         *  @see Execution::ThrowIfFailed () - ThrowIfFailed (Read (...)) throws EWouldBlock instead of returning it
         *  @see ReadAll () to read all the data from the stream at once.
         *  \see also InputStream::Ptr::Read () - identical API (except non-const)
         */
        nonvirtual Common::StdCompat::expected<span<ElementType>, EWouldBlock> Read (span<ElementType> intoBuffer, NoDataAvailableHandling blockFlag);

    public:
        /**
         *  \brief ReadBlocking () reads either a single element, or fills in argument intoBuffer - blocking as long as needed, so it never returns or throws EWouldBlock
         * 
         *  ReadBlocking ():
         *      Reads a single element (blocking as long as needed) - or nullopt when at EOF.
         * 
         *  ReadBlocking(span<ElementType> intoBuffer) 
         *      fills in subspan with at least one element (or zero if at EOF)
         * 
         *  @see "All reads", above: what applies to every read
         *  \see also InputStream::Ptr::ReadBlocking () - identical API (except non-const)
         */
        nonvirtual optional<ElementType> ReadBlocking ();
        nonvirtual span<ElementType> ReadBlocking (span<ElementType> intoBuffer);
        nonvirtual span<ElementType> ReadBlocking (Memory::InlineBuffer<ElementType>* intoBuffer, ElementType upToSentinel);

    public:
        /**
         * \brief read into intoBuffer - returning the unexpected EWouldBlock if would block, and else returning subspan of input with read data present
         * 
         *  same as Read (intoBuffer, NoDataAvailableHandling::eDontBlock)
         * 
         *  @see "All reads", above: what applies to every read
         *  \see also InputStream::Ptr::ReadNonBlocking () - identical API (except non-const)
         */
        nonvirtual Common::StdCompat::expected<span<ElementType>, EWouldBlock> ReadNonBlocking (span<ElementType> intoBuffer);
        ///@}

    public:
        /**
         *  \brief Logically the same as InputStream::Ptr<ELEMENT_TYPE>::Peek () but reading cached data
         */
        nonvirtual optional<ElementType> Peek ();
        nonvirtual span<ElementType> Peek (span<ElementType> intoBuffer);

    public:
        /**
         *  \brief this reader's offset, as InputStream::Ptr<ELEMENT_TYPE>::GetOffset () - not the underlying stream's: this reader reads ahead, so
         *         until SynchronizeToUnderlyingStream () the two may differ
         */
        nonvirtual SeekOffsetType GetOffset () const;

    public:
        /**
         *  @name All seeks: every overload of Seek (), SeekBlocking () and SeekNonBlocking ()
         *
         *  This applies to each of them. Each one's own comment, below, says only what is particular to it.
         *
         *  A seek moves this reader's offset (@see GetOffset ()), not the underlying stream's. An offset outside the stream
         *  throws range_error, leaving the offset unchanged (@see Stream.h, "Seeking").
         *
         *  A reader reads a stream that cannot seek only if it was constructed with eDiscardUnread: with eGiveBackUnread, its
         *  constructor requires a seekable stream. Over a stream that cannot seek, the reader seeks over what it has read and
         *  kept, reading on to a target ahead of it - for a seek from the end (eFromEnd), on to the end, which on a socket waits
         *  until the peer closes. It keeps all it reads until it gets there, and after that at least GetOptions ().fLookBack
         *  elements behind the farthest point read (the farthest the offset has been): a seek back further than that is a
         *  precondition violation. Its stream starts where the reader started, so a target before that is outside it.
         *
         *  \pre on a stream that cannot seek, a target before the offset is at most GetOptions ().fLookBack before the farthest point read
         */
        ///@{
        /**
         *  \brief Usually call SeekBlocking () instead - this form is for code that passes on its caller's choice
         *
         *  With eDontBlock, where the seek would wait for data, it returns the unexpected EWouldBlock: this reader's offset is
         *  unchanged, and what was read ahead stays buffered, so a retry continues from there.
         *
         *  @see "All seeks", above: what applies to every seek
         *  \see also InputStream::Ptr::Seek () - identical API (except non-const)
         */
        nonvirtual Common::StdCompat::expected<SeekOffsetType, EWouldBlock> Seek (SeekOffsetType offset, NoDataAvailableHandling blockFlag);
        nonvirtual Common::StdCompat::expected<SeekOffsetType, EWouldBlock> Seek (Whence whence, SignedSeekOffsetType offset,
                                                                                  NoDataAvailableHandling blockFlag); ///< \brief Seek (), relative to whence

    public:
        /**
         *  \brief Seek (..., eBlockIfNoDataAvailable): the new offset
         *
         *  @see "All seeks", above: what applies to every seek
         */
        nonvirtual SeekOffsetType SeekBlocking (SeekOffsetType offset);
        nonvirtual SeekOffsetType SeekBlocking (Whence whence, SignedSeekOffsetType offset); ///< \brief SeekBlocking (), relative to whence

    public:
        /**
         *  \brief Seek (..., eDontBlock): the new offset, or the unexpected EWouldBlock where the seek would wait for data
         *
         *  @see "All seeks", above: what applies to every seek
         */
        nonvirtual Common::StdCompat::expected<SeekOffsetType, EWouldBlock> SeekNonBlocking (SeekOffsetType offset);
        nonvirtual Common::StdCompat::expected<SeekOffsetType, EWouldBlock> SeekNonBlocking (Whence whence, SignedSeekOffsetType offset); ///< \brief SeekNonBlocking (), relative to whence
        ///@}

    public:
        /**
         *  \brief Logically the same as InputStream::Ptr<ELEMENT_TYPE>::ReadAll ()
         *
         *  ReadAll (size_t upTo), for a StreamReader<Character> or a StreamReader<byte>
         *      Reads from the current offset until EOF or until upTo elements are read (whichever comes first), and returns all of
         *      it: a String for a StreamReader<Character>, a Memory::BLOB for a StreamReader<byte>. Since the reader may not be at
         *      the start of the stream, this is all that remains, not necessarily all that was in the stream; and since upTo elements
         *      may be read before EOF, the reader may or may not be at EOF afterwards.
         *
         *      \pre upTo >= 1
         *
         *  ReadAll (span<ElementType> intoBuffer)
         *      Like ReadBlocking (), but it reads all the elements that fit in intoBuffer before returning, where a read
         *      guarantees only one. It returns a subspan of intoBuffer, shorter than intoBuffer only if EOF came first.
         *
         *      \pre not intoBuffer.empty ()
         *
         *  This API is always blocking: it blocks if the stream is not KNOWN to be at EOF, and has run out of data.
         *
         *  @see InputStream::Ptr::ReadAll () - identical API (except non-const)
         */
        nonvirtual Characters::String ReadAll (size_t upTo = numeric_limits<size_t>::max ())
            requires (same_as<ELEMENT_TYPE, Characters::Character>);
        nonvirtual Memory::BLOB ReadAll (size_t upTo = numeric_limits<size_t>::max ()) ///< \brief ReadAll (), into a BLOB
            requires (same_as<ELEMENT_TYPE, byte>);
        template <typename ELEMENT_TYPE2, size_t EXTENT2_T>
        nonvirtual span<ElementType> ReadAll (span<ELEMENT_TYPE2, EXTENT2_T> intoBuffer) ///< \brief ReadAll (), into intoBuffer: the subspan it filled
            requires (same_as<ELEMENT_TYPE, ELEMENT_TYPE2>);

    public:
        /**
         *  \brief Logically the same as InputStream::Ptr<Character>::ReadLine () - but also over a stream that cannot seek
         *
         *  Reads a line ending in a bare CR, a bare LF, or CRLF, and returns it with its terminator; an empty string iff at EOF. It
         *  reads ahead only through this reader (Peek ()), so unlike InputStream::Ptr::ReadLine () it needs no seekable stream.
         *
         *  This API is always blocking.
         */
        nonvirtual Characters::String ReadLine ()
            requires (same_as<ELEMENT_TYPE, Characters::Character>);

    public:
        /**
         *  \brief Logically the same as InputStream::Ptr<Character>::ReadLines (), reading through this reader
         *
         *  The returned Iterable refers to this reader: it must not be used after the reader is destroyed, and its iteration
         *  moves this reader's offset.
         *
         *  This API is always blocking.
         */
        nonvirtual Traversal::Iterable<Characters::String> ReadLines ()
            requires (same_as<ELEMENT_TYPE, Characters::Character>);

    public:
        /**
         *  \brief returns nullopt if nothing known available, zero if known EOF, and any other number of elements (typically 1) if that number know to be available to read
         *
         *  \see also (different) RemainingLength ()
         */
        nonvirtual optional<size_t> AvailableToRead () const;

    public:
        /**
         *  \brief returns nullopt if not known (typical, and the default) - but sometimes it is known, and quite helpful)
         * 
         *  \note - Similar to AvailableToRead, but different. For example, on a socket-stream, you can tell how many bytes
         *        are available to read (buffered by kernel). But no guess about the remaining length of the stream (how many bytes
         *        will appear before end).
         * 
         *        But for a disk file, you MIGHT (not always - like unix special files) know the length of the file. This is for that case.
         */
        nonvirtual optional<SeekOffsetType> RemainingLength () const;

    public:
        /**
         *  \brief Seek the underlying stream to this reader's offset
         *
         *  If you must use the underlying stream along-side StreamReader, you can use
         *  SynchronizeToUnderlyingStream and SynchronizeFromUnderlyingStream to allow each class to update
         *  each other.
         *
         *  \pre GetUnreadFlag () == eGiveBackUnread     // else the underlying stream may not be able to seek back to this reader's offset
         */
        nonvirtual void SynchronizeToUnderlyingStream ();

    public:
        /**
         *  \brief Move this reader's offset to where the underlying stream's offset is now
         *
         *  If you must use the underlying stream along-side StreamReader, you can use
         *  SynchronizeToUnderlyingStream and SynchronizeFromUnderlyingStream to allow each class to update
         *  each other.
         *
         *  Call SynchronizeToUnderlyingStream () before using the underlying stream, and this after. Without that first call, the
         *  underlying stream is wherever this reader's read-ahead got to, so this skips what is unread.
         *
         *  This also empties this reader's cache. So if the stream's content was changed meanwhile (e.g. a file, written to), this
         *  reader returns the new content. Over a stream that cannot seek, this reader can then no longer seek back before this offset.
         */
        nonvirtual void SynchronizeFromUnderlyingStream ();

    public:
        /**
         *  \brief check if the stream is currently at EOF
         *
         *  \note - IsAtEOF/0 may do a blocking Read () call.
         *  \note - IsAtEOF (eDontBlock) returns optional<bool> - nullopt if would block, and false if known not at EOF, and true if known EOF; 
         *          this differs from most Stroika streams APIs - in that nullopt here means 'EWouldBlock';
         */
        nonvirtual bool IsAtEOF ();
        nonvirtual optional<bool> IsAtEOF (NoDataAvailableHandling blockFlag);

    private:
        // may want to tune these; but I did a little tuning on Windows --LGP 2022-12-17
        static constexpr size_t kDefaultReadBufferSize_ = 8 * 1024;
        static constexpr size_t kMaxBufferedChunkSize_  = 64 * 1024;
        // Note the reason for kCountPingPingBufs_ == 2: generally we get a hit with one which is best. You
        // typically read through the buffer one element after another. But its not rare to do put-backs of an
        // element or two. And if you do that - at the edges - you can get degenerate behavior - keep filling cache
        // going back one and forward one. The PingPong/2 value here prevents that degenerate case.
        static constexpr size_t kCountPingPingBufs_ = 2;

    private:
        // Hack to allow use of inline buffer and uninitialized array even though Character class not 'trivial', it probably should be (or I'm not checking the right trait)
        using InlineBufferElementType_ = conditional_t<same_as<Characters::Character, ElementType>, char32_t, ElementType>;
        static_assert (sizeof (ElementType) == sizeof (InlineBufferElementType_));

    private:
        struct CacheBlock_ {
            CacheBlock_ () = default;
            // moves never throw (a block's buffer is trivially copyable), so a vector of blocks moves them as it grows, never copies
            CacheBlock_ (CacheBlock_&&) noexcept                     = default;
            CacheBlock_&          operator= (CacheBlock_&&) noexcept = default;
            size_t                GetSize () const;
            SeekOffsetType        GetStart () const;
            SeekOffsetType        GetEnd () const;
            optional<ElementType> Peek1FromCache (SeekOffsetType actualOffset) const;
            optional<ElementType> Read1FromCache (SeekOffsetType* actualOffset);
            optional<size_t>      ReadFromCache (SeekOffsetType* actualOffset, span<ElementType> into) const;
            // the elements this block holds from actualOffset on (empty if it does not hold actualOffset): a view of its buffer
            span<const ElementType> CachedFrom (SeekOffsetType actualOffset) const;
            void                    FillCacheWith (SeekOffsetType s, span<InlineBufferElementType_> into, size_t maxSize);

        private:
            // Cache uses wchar_t instead of Character so can use resize_uninitialized () - requires is_trivially_constructible
            SeekOffsetType fCacheWindowBufStart_{0}; // buffer a 'window' around the current data. Not infinite the whole file, but can be pretty big
            Memory::InlineBuffer<InlineBufferElementType_> fCacheWindowBuf_;
        };

    private:
        typename InputStream::Ptr<ElementType> fStrm_;
        StreamReaderSupport::UnreadFlag        fUnread_;
        StreamReaderSupport::Options           fOptions_;
        SeekOffsetType                         fOffset_{0};
        SeekOffsetType                         fFarthestReadInUnderlyingStream_{0};
        CacheBlock_                            fCacheBlocks_[kCountPingPingBufs_];
        size_t                                 fCacheBlockLastFilled_{0};

    private:
        // the look-back over a stream that cannot seek (@see StreamReaderSupport::Options::fLookBack); unused over one that can
        SeekOffsetType fStartOffset_; // where the reader started: it never read what is before
        // kMaxBufferedChunkSize_ over a stream that can seek. Over one that cannot, a block is about a quarter of the look-back
        // (all of it, with no bound), within limits: the fewer blocks kept, the less their fixed overhead (an inline buffer each) costs
        size_t         fMaxBlockSize_;
        SeekOffsetType fFarthestOffset_{0}; // the farthest fOffset_ has been, as of its last seek back (@see LookBackStart_ ())
        // blocks fCacheBlocks_ moved on from that the look-back still needs: in order, one after another, and all before fCacheBlocks_
        vector<CacheBlock_> fOlderBlocks_;

    private:
        nonvirtual optional<ElementType> Peek1FromCache_ () const;
        nonvirtual bool                  IsInCache_ (SeekOffsetType offset) const;
        nonvirtual optional<size_t> ReadFromCache_ (span<ElementType> into);
        nonvirtual void             FillCacheWith_ (SeekOffsetType s, span<InlineBufferElementType_> into);
        nonvirtual optional<size_t> FillCacheFromStream_ (SeekOffsetType at, NoDataAvailableHandling blockFlag);
        nonvirtual optional<size_t> Read_Slow_Case_ (span<ElementType> into, NoDataAvailableHandling blockFlag);

    private:
        /*
         *  Reads the elements from the offset through the first one isLast is true of - but no further than the end of the cache
         *  block holding the offset - and returns them: empty only at EOF. It fills the cache at the offset first where it must, as
         *  any read does, then takes the run from the cache at once; and like any read from the cache, it moves only the offset.
         *  The span is a view of the cache, valid until this reader is next used.
         *
         *  So a caller reading up to a terminator (e.g. ReadLine ()) copies a run of elements at once, not one at a time.
         */
        template <qCompilerAndStdLib_ConstraintDiffersInTemplateRedeclaration_BWA (predicate<ELEMENT_TYPE>) IS_LAST>
        nonvirtual span<const ElementType> ReadThrough_ (IS_LAST isLast);

    private:
        nonvirtual SeekOffsetType     LookBackStart_ () const;
        nonvirtual const CacheBlock_* FindOlderBlock_ (SeekOffsetType offset) const;
        nonvirtual void               KeepForLookBack_ (CacheBlock_* b);
        nonvirtual Common::StdCompat::expected<SeekOffsetType, EWouldBlock> FindEndOfUnseekable_ (NoDataAvailableHandling blockFlag);
        nonvirtual Common::StdCompat::expected<SeekOffsetType, EWouldBlock> SeekUnseekable_ (SeekOffsetType target, NoDataAvailableHandling blockFlag);

    public:
        // DEPRECATED - kept only so code written for older Stroika versions keeps compiling
        [[deprecated ("Since Stroika v3.0d27 use StreamReader{in, eGiveBackUnread} - or eDiscardUnread, if nobody reads on from 'in' "
                      "afterwards")]] StreamReader (const typename InputStream::Ptr<ElementType>& underlyingReadFromStreamAdopted);
        [[deprecated ("Since Stroika v3.0d26 use ThrowIfFailed (Read (...))")]] span<ElementType> ReadOrThrow (span<ElementType> intoBuffer,
                                                                                                               NoDataAvailableHandling blockFlag);
        [[deprecated ("Since Stroika v3.0d26 use SeekBlocking ()")]] SeekOffsetType Seek (SeekOffsetType offset);
        [[deprecated ("Since Stroika v3.0d26 use SeekBlocking ()")]] SeekOffsetType Seek (Whence whence, SignedSeekOffsetType offset);
        [[deprecated ("Since Stroika v3.0d26 use span overload")]] size_t           ReadAll (ElementType* intoStart, ElementType* intoEnd);
        [[deprecated ("Since Stroika v3.0d5 use Read/1-span")]] size_t              Read (ElementType* intoStart, ElementType* intoEnd)
        {
            return Read (span{intoStart, intoEnd}).size ();
        }
    };

}

/*
 ********************************************************************************
 ***************************** Implementation Details ***************************
 ********************************************************************************
 */
#include "StreamReader.inl"

#endif /*_Stroika_Foundation_Streams_StreamReader_h_*/
