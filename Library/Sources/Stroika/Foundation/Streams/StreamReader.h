/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#ifndef _Stroika_Foundation_Streams_StreamReader_h_
#define _Stroika_Foundation_Streams_StreamReader_h_ 1

#include "Stroika/Foundation/StroikaPreComp.h"

#include <algorithm>
#include <memory>
#include <vector>

#include "Stroika/Foundation/Common/Common.h"
#include "Stroika/Foundation/Streams/InputStream.h"

/**
 *  \file
 *
 *  \note Code-Status:  <a href="Code-Status.md#Beta">Beta</a>
 */

namespace Stroika::Foundation::Streams {

    namespace StreamReaderSupport {
        /**
         *  \brief how a StreamReader treats the stream it reads - @see StreamReader::GetOptions ()
         */
        struct Options {
            /**
             *  true (the default): when the reader is done, the stream it read is left at the reader's offset - so the caller can
             *  go on reading the stream itself, as if the reader had read only what the caller took from it. That needs a stream
             *  that can seek: StreamReader::SynchronizeToUnderlyingStream () (which the destructor calls) seeks the stream back over
             *  what the reader read ahead.
             *
             *  false: the reader also takes a stream that cannot seek (e.g. a socket, a pipe). It leaves that stream wherever its
             *  read-ahead got to, so the caller should not read the stream itself afterwards. On such a stream the reader serves a
             *  seek back from what it has cached (@see StreamReader::Seek ()).
             */
            bool fSynchronizeToUnderlyingStream{true};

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

    /**
     *  \brief StreamReader is an non-essential Stream utility, adding simplicity of use for a common use case, and a significant performance boost.
     * 
     * \see also https://learn.microsoft.com/en-us/dotnet/api/system.io.streamreader?view=net-8.0 - similar idea, except there you specify conversion from
     *      binary stream.
     *
     *  StreamReader is an unnecessary class for using the Streams library, but it is easy to use, has a similar API to InputStream<T>::Ptr, and significantly more performant.
     * 
     *  \note A StreamReader is always seekable - over a stream that cannot seek, within limits (@see Seek ()). By default it
     *        requires the stream it reads to be seekable as well. With StreamReaderSupport::Options::fSynchronizeToUnderlyingStream
     *        false, it also reads a stream that cannot seek (e.g. a SocketStream): it reads ahead of the caller, and leaves the
     *        stream wherever that read-ahead got to.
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
         *  \note At destruction, StreamReader automatically calls SynchronizeToUnderlyingStream - but only if
         *        options.fSynchronizeToUnderlyingStream is true (the default).
         * 
         *  \pre underlyingReadFromStreamAdopted.IsSeekable () or not options.fSynchronizeToUnderlyingStream     // so it can read ahead and synchronize back in dtor
         */
        StreamReader (const typename InputStream::Ptr<ElementType>& underlyingReadFromStreamAdopted, const StreamReaderSupport::Options& options = {});
        StreamReader ()                    = delete;
        StreamReader (const StreamReader&) = delete;

    public:
        /**
         *  \note with GetOptions ().fSynchronizeToUnderlyingStream this does IgnoreExceptionsForCall (this->SynchronizeToUnderlyingStream ())
         */
        ~StreamReader ();

    public:
        /**
         *  \brief the options this reader was constructed with
         */
        nonvirtual const StreamReaderSupport::Options& GetOptions () const;

    public:
        /**
         *  \brief Usually call ReadBlocking () instead - this form is for code that passes on its caller's choice: read into intoBuffer, blocking or not as blockFlag says
         * 
         *  returns the unexpected EWouldBlock ONLY if blockFlag = eDontBlock AND there is NO data available without blocking.
         * 
         *  a return of a value, but an empty span implies EOF.
         * 
         *  With eBlockIfNoDataAvailable it blocks until data is available, but can return with fewer elements than argument span-size
         *  without prejudice about how much more is available.
         *
         *  \note It is legal to call Read () if its already returned EOF, but then it MUST return EOF again.
         *
         *  \pre not intoBuffer.empty ()
         *
         *  @see ReadAll () to read all the data from the stream at once.
         *
         *  @see ReadBlocking ()    - often simplest to use API
         *  @see Execution::ThrowIfFailed () - ThrowIfFailed (Read (...)) throws EWouldBlock instead of returning it
         *  @see ReadNonBlocking ()
         * 
         *   \see also InputStream::Ptr::Read () - identical API (except non-const)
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
         *     \see also InputStream::Ptr::ReadBlocking () - identical API(except non-const)
         */
        nonvirtual Common::StdCompat::expected<span<ElementType>, EWouldBlock> ReadNonBlocking (span<ElementType> intoBuffer);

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
         *  \brief Usually call SeekBlocking () instead - this form is for code that passes on its caller's choice: seek this reader's offset (@see GetOffset ()) - not the underlying stream's
         *
         *  With eDontBlock, where the underlying stream's seek would wait for data, it returns the unexpected EWouldBlock: this
         *  reader's offset is unchanged, and what the underlying stream read ahead stays buffered, so a retry continues from there.
         *  An offset outside the stream throws range_error, leaving the offset unchanged (@see Stream.h, "Seeking").
         *
         *  Over a stream that cannot seek (only with options.fSynchronizeToUnderlyingStream false):
         *      o   A seek forward reads on to the target, keeping what it reads, and moves the offset only once it gets there. So
         *          with eDontBlock it can return EWouldBlock: the offset is then unchanged, and a retry goes on from what was read.
         *          If the stream ends before the target, the seek throws range_error, and the offset is unchanged.
         *      o   A seek back is served from what the reader kept. A seek back to a target at most GetOptions ().fLookBack elements
         *          before the farthest point read (the farthest the offset has been) is always served; one further back is a
         *          precondition violation.
         *      o   A target before where the reader started throws range_error: the reader never read it.
         *      o   eFromEnd finds the end from the stream's RemainingLength (), where that is known, and otherwise by reading on to the
         *          end, as a seek forward does. On a socket, that waits until the peer closes.
         *
         *  \pre on a stream that cannot seek, a target before the offset is at most GetOptions ().fLookBack before the farthest point read
         *
         *  \see also InputStream::Ptr::Seek () - identical API (except non-const)
         */
        nonvirtual Common::StdCompat::expected<SeekOffsetType, EWouldBlock> Seek (SeekOffsetType offset, NoDataAvailableHandling blockFlag);
        nonvirtual Common::StdCompat::expected<SeekOffsetType, EWouldBlock> Seek (Whence whence, SignedSeekOffsetType offset,
                                                                                  NoDataAvailableHandling blockFlag); ///< \brief Seek (), relative to whence

    public:
        /**
         *  \brief Seek (..., eBlockIfNoDataAvailable): the new offset
         */
        nonvirtual SeekOffsetType SeekBlocking (SeekOffsetType offset);
        nonvirtual SeekOffsetType SeekBlocking (Whence whence, SignedSeekOffsetType offset); ///< \brief SeekBlocking (), relative to whence

    public:
        /**
         *  \brief Seek (..., eDontBlock): the new offset, or the unexpected EWouldBlock where the seek would wait for data
         */
        nonvirtual Common::StdCompat::expected<SeekOffsetType, EWouldBlock> SeekNonBlocking (SeekOffsetType offset);
        nonvirtual Common::StdCompat::expected<SeekOffsetType, EWouldBlock> SeekNonBlocking (Whence whence, SignedSeekOffsetType offset); ///< \brief SeekNonBlocking (), relative to whence

    public:
        /**
         *  \brief Logically the same as InputStream::Ptr<ELEMENT_TYPE>::ReadAll ()
         * 
         *      @todo add other overloads from InputStream::Ptr::ReadAll() - ...
         */
        nonvirtual size_t ReadAll (ElementType* intoStart, ElementType* intoEnd);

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
         *  If you must use the underlying stream along-side StreamReader, you can use
         *  SynchronizeToUnderlyingStream and SynchronizeFromUnderlyingStream to allow each class to update
         *  each other.
         *
         *  \pre GetOptions ().fSynchronizeToUnderlyingStream     // else the underlying stream cannot seek back to this reader's offset
         */
        nonvirtual void SynchronizeToUnderlyingStream ();

    public:
        /**
         *  If you must use the underlying stream along-side StreamReader, you can use
         *  SynchronizeToUnderlyingStream and SynchronizeFromUnderlyingStream to allow each class to update
         *  each other.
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
            void                  FillCacheWith (SeekOffsetType s, span<InlineBufferElementType_> into, size_t maxSize);

        private:
            // Cache uses wchar_t instead of Character so can use resize_uninitialized () - requires is_trivially_constructible
            SeekOffsetType fCacheWindowBufStart_{0}; // buffer a 'window' around the current data. Not infinite the whole file, but can be pretty big
            Memory::InlineBuffer<InlineBufferElementType_> fCacheWindowBuf_;
        };

    private:
        typename InputStream::Ptr<ElementType> fStrm_;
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
        nonvirtual optional<ElementType> Read1FromCache_ ();
        nonvirtual optional<size_t> ReadFromCache_ (span<ElementType> into);
        nonvirtual void             FillCacheWith_ (SeekOffsetType s, span<InlineBufferElementType_> into);
        nonvirtual optional<size_t> FillCacheFromStream_ (SeekOffsetType at, NoDataAvailableHandling blockFlag);
        nonvirtual optional<size_t> Read_Slow_Case_ (span<ElementType> into, NoDataAvailableHandling blockFlag);

    private:
        nonvirtual SeekOffsetType     LookBackStart_ () const;
        nonvirtual const CacheBlock_* FindOlderBlock_ (SeekOffsetType offset) const;
        nonvirtual void               KeepForLookBack_ (CacheBlock_* b);
        nonvirtual Common::StdCompat::expected<SeekOffsetType, EWouldBlock> FindEndOfUnseekable_ (NoDataAvailableHandling blockFlag);
        nonvirtual Common::StdCompat::expected<SeekOffsetType, EWouldBlock> SeekUnseekable_ (SeekOffsetType target, NoDataAvailableHandling blockFlag);

    public:
        // DEPRECATED - kept only so code written for older Stroika versions keeps compiling
        [[deprecated ("Since Stroika v3.0d26 use ThrowIfFailed (Read (...))")]] span<ElementType> ReadOrThrow (span<ElementType> intoBuffer,
                                                                                                               NoDataAvailableHandling blockFlag);
        [[deprecated ("Since Stroika v3.0d26 use SeekBlocking ()")]] SeekOffsetType Seek (SeekOffsetType offset);
        [[deprecated ("Since Stroika v3.0d26 use SeekBlocking ()")]] SeekOffsetType Seek (Whence whence, SignedSeekOffsetType offset);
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
