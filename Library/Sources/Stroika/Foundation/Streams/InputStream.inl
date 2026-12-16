/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
// Comment this in to turn on aggressive noisy DbgTrace in this module (note the extra long name since its in a header)
//#define Stroika_Foundation_Streams_InputStream_USE_NOISY_TRACE_IN_THIS_MODULE_ 1

#include "Stroika/Foundation/Characters/StringBuilder.h"
#include "Stroika/Foundation/Debug/Assertions.h"
#include "Stroika/Foundation/Debug/Cast.h"
#include "Stroika/Foundation/Execution/Finally.h"
#include "Stroika/Foundation/Execution/Throw.h"
#include "Stroika/Foundation/Math/Common.h"
#include "Stroika/Foundation/Streams/EOFException.h"
#include "Stroika/Foundation/Streams/EWouldBlock.h"
#if Stroika_Foundation_Streams_InputStream_USE_NOISY_TRACE_IN_THIS_MODULE_
#include "Stroika/Foundation/Characters/Format.h"
#include "Stroika/Foundation/Debug/Trace.h"
#endif

namespace Stroika::Foundation::Streams::InputStream {

    /*
     ********************************************************************************
     *********************** InputStream::IRep<ELEMENT_TYPE> ************************
     ********************************************************************************
     */

    template <typename ELEMENT_TYPE>
    optional<size_t> InputStream::IRep<ELEMENT_TYPE>::AvailableToRead ()
    {
        Require (this->IsSeekable ()); // subclassers must override if not seekable
        // read one element ahead, then seek back - after an exception too (not in an Execution::Finally: its cleanup is noexcept, so
        // a seek back that failed would end the program)
        SeekOffsetType offset = GetReadOffset ();
        ElementType elts[1]; // typically not useful to know if more than one available, and typically more costly to read extras we will toss out
        Common::StdCompat::expected<span<ELEMENT_TYPE>, EWouldBlock> o;
        try {
            o = this->Read (span{elts}, NoDataAvailableHandling::eDontBlock);
        }
        catch (...) {
            (void)this->SeekRead (eFromStart, offset, NoDataAvailableHandling::eBlockIfNoDataAvailable);
            Execution::ReThrow ();
        }
        (void)this->SeekRead (eFromStart, offset, NoDataAvailableHandling::eBlockIfNoDataAvailable);
        return o ? o->size () : optional<size_t>{};
    }
    template <typename ELEMENT_TYPE>
    optional<SeekOffsetType> InputStream::IRep<ELEMENT_TYPE>::RemainingLength ()
    {
        return nullopt;
    }
    template <typename ELEMENT_TYPE>
    auto InputStream::IRep<ELEMENT_TYPE>::SeekRead ([[maybe_unused]] Whence whence, [[maybe_unused]] SignedSeekOffsetType offset,
                                                    [[maybe_unused]] NoDataAvailableHandling blockFlag)
        -> Common::StdCompat::expected<SeekOffsetType, EWouldBlock>
    {
        AssertNotImplemented (); // never call if not seekable and must override if IsSeekable
        return SeekOffsetType{0};
    }

    /*
     ********************************************************************************
     *********************** InputStream::Ptr<ELEMENT_TYPE> *************************
     ********************************************************************************
     */

    template <typename ELEMENT_TYPE>
    inline InputStream::Ptr<ELEMENT_TYPE>::Ptr (const shared_ptr<IRep<ELEMENT_TYPE>>& rep)
        : inherited{rep}
    {
    }
    template <typename ELEMENT_TYPE>
    inline InputStream::Ptr<ELEMENT_TYPE>::Ptr (nullptr_t)
        : inherited{nullptr}
    {
    }
#if !qCompilerAndStdLib_template_requires_doesnt_work_with_specialization_Buggy
    template <typename ELEMENT_TYPE>
    template <typename ASSTREAMABLE>
    inline InputStream::Ptr<ELEMENT_TYPE>::Ptr (ASSTREAMABLE&& src)
        requires requires (ASSTREAMABLE) { src.template As<Ptr<ELEMENT_TYPE>> (); }
        : inherited{src.template As<Ptr<ELEMENT_TYPE>> ()}
    {
    }
#endif
    template <typename ELEMENT_TYPE>
    inline void InputStream::Ptr<ELEMENT_TYPE>::Close () const
    {
        Debug::AssertExternallySynchronizedChecker::ReadContext declareContext{this->_fThisAssertExternallySynchronized};
        GetRepRWRef ().CloseRead ();
        Ensure (not IsOpen ());
    }
    template <typename ELEMENT_TYPE>
    inline bool InputStream::Ptr<ELEMENT_TYPE>::IsOpen () const
    {
        Debug::AssertExternallySynchronizedChecker::ReadContext declareContext{this->_fThisAssertExternallySynchronized};
        return GetRepConstRef ().IsOpenRead ();
    }
    template <typename ELEMENT_TYPE>
    inline auto InputStream::Ptr<ELEMENT_TYPE>::GetSharedRep () const -> shared_ptr<IRep<ELEMENT_TYPE>>
    {
        return Debug::UncheckedDynamicPointerCast<IRep<ELEMENT_TYPE>> (inherited::GetSharedRep ());
    }
    template <typename ELEMENT_TYPE>
    inline auto InputStream::Ptr<ELEMENT_TYPE>::GetRepConstRef () const -> const IRep<ELEMENT_TYPE>&
    {
        return Debug::UncheckedDynamicCast<const IRep<ELEMENT_TYPE>&> (inherited::GetRepConstRef ());
    }
    template <typename ELEMENT_TYPE>
    inline auto InputStream::Ptr<ELEMENT_TYPE>::GetRepRWRef () const -> IRep<ELEMENT_TYPE>&
    {
        return Debug::UncheckedDynamicCast<IRep<ELEMENT_TYPE>&> (inherited::GetRepRWRef ());
    }
    template <typename ELEMENT_TYPE>
    inline SeekOffsetType InputStream::Ptr<ELEMENT_TYPE>::GetOffset () const
    {
        Debug::AssertExternallySynchronizedChecker::ReadContext declareContext{this->_fThisAssertExternallySynchronized};
        Require (IsOpen ());
        return GetRepConstRef ().GetReadOffset ();
    }
    template <typename ELEMENT_TYPE>
    inline auto InputStream::Ptr<ELEMENT_TYPE>::Seek (SeekOffsetType offset, NoDataAvailableHandling blockFlag) const
        -> Common::StdCompat::expected<SeekOffsetType, EWouldBlock>
    {
        if (offset > static_cast<SeekOffsetType> (numeric_limits<SignedSeekOffsetType>::max ())) [[unlikely]] {
            Execution::Throw (range_error{"seek"}); // no stream is that long
        }
        return Seek (eFromStart, static_cast<SignedSeekOffsetType> (offset), blockFlag);
    }
    template <typename ELEMENT_TYPE>
    inline auto InputStream::Ptr<ELEMENT_TYPE>::Seek (Whence whence, SignedSeekOffsetType offset, NoDataAvailableHandling blockFlag) const
        -> Common::StdCompat::expected<SeekOffsetType, EWouldBlock>
    {
        Debug::AssertExternallySynchronizedChecker::ReadContext declareContext{this->_fThisAssertExternallySynchronized};
        Require (IsOpen ());
        Require (this->IsSeekable ());
        return GetRepRWRef ().SeekRead (whence, offset, blockFlag);
    }
    template <typename ELEMENT_TYPE>
    inline SeekOffsetType InputStream::Ptr<ELEMENT_TYPE>::SeekBlocking (SeekOffsetType offset) const
    {
        auto r = Seek (offset, NoDataAvailableHandling::eBlockIfNoDataAvailable);
        Assert (r.has_value ()); // a blocking seek never reports would-block
        return *r;
    }
    template <typename ELEMENT_TYPE>
    inline SeekOffsetType InputStream::Ptr<ELEMENT_TYPE>::SeekBlocking (Whence whence, SignedSeekOffsetType offset) const
    {
        auto r = Seek (whence, offset, NoDataAvailableHandling::eBlockIfNoDataAvailable);
        Assert (r.has_value ()); // a blocking seek never reports would-block
        return *r;
    }
    template <typename ELEMENT_TYPE>
    inline auto InputStream::Ptr<ELEMENT_TYPE>::SeekNonBlocking (SeekOffsetType offset) const
        -> Common::StdCompat::expected<SeekOffsetType, EWouldBlock>
    {
        return Seek (offset, NoDataAvailableHandling::eDontBlock);
    }
    template <typename ELEMENT_TYPE>
    inline auto InputStream::Ptr<ELEMENT_TYPE>::SeekNonBlocking (Whence whence, SignedSeekOffsetType offset) const
        -> Common::StdCompat::expected<SeekOffsetType, EWouldBlock>
    {
        return Seek (whence, offset, NoDataAvailableHandling::eDontBlock);
    }
    template <typename ELEMENT_TYPE>
    inline auto InputStream::Ptr<ELEMENT_TYPE>::AvailableToRead () const -> optional<size_t>
    {
        Debug::AssertExternallySynchronizedChecker::ReadContext declareContext{this->_fThisAssertExternallySynchronized};
        Require (IsOpen ());
        return GetRepRWRef ().AvailableToRead ();
    }
    template <typename ELEMENT_TYPE>
    optional<Memory::InlineBuffer<ELEMENT_TYPE>> InputStream::Ptr<ELEMENT_TYPE>::ReadAllAvailable () const
    {
        if (auto o = AvailableToRead ()) {
            if (*o == 0) [[unlikely]] {
                return Memory::InlineBuffer<ELEMENT_TYPE>{0}; // this means EOF
            }
            else {
                // AvailableToRead often returns 1 if it doesn't know really how much is available. But always safe todo blocking read for larger number
                // and will just return smaller span, which we can resize down to...
                constexpr size_t                   kRoundUpTo_ = max<size_t> (1, 4 * 1024 / sizeof (ELEMENT_TYPE));
                Memory::InlineBuffer<ELEMENT_TYPE> buf{Memory::eUninitialized, Math::RoundUpTo (*o, kRoundUpTo_)};
                span<ELEMENT_TYPE> r = this->ReadBlocking (span<ELEMENT_TYPE>{buf}); // since available to read- this CANNOT BLOCK (but may return fewer elts)
                Assert (r.data () == buf.data ());
                Assert (r.size () <= buf.size ());
                buf.ShrinkTo (r.size ());
                return buf;
            }
        }
        else {
            return nullopt;
        }
    }
    template <typename ELEMENT_TYPE>
    inline auto InputStream::Ptr<ELEMENT_TYPE>::RemainingLength () const -> optional<SeekOffsetType>
    {
        Debug::AssertExternallySynchronizedChecker::ReadContext declareContext{this->_fThisAssertExternallySynchronized};
        Require (IsOpen ());
        return GetRepRWRef ().RemainingLength ();
    }
    template <typename ELEMENT_TYPE>
    inline auto InputStream::Ptr<ELEMENT_TYPE>::Read (span<ElementType> intoBuffer, NoDataAvailableHandling blockFlag) const
        -> Common::StdCompat::expected<span<ElementType>, EWouldBlock>
    {
        Debug::AssertExternallySynchronizedChecker::ReadContext declareContext{this->_fThisAssertExternallySynchronized};
        Require (IsOpen ()); // note - its OK for Write() side of input stream to be closed
        Require (not intoBuffer.empty ());
        return GetRepRWRef ().Read (intoBuffer, blockFlag);
    }
    template <typename ELEMENT_TYPE>
    inline auto InputStream::Ptr<ELEMENT_TYPE>::ReadBlocking () const -> optional<ElementType>
    {
        ElementType       e{};
        span<ElementType> r = ReadBlocking (span{&e, 1});
        return r.empty () ? optional<ElementType>{} : e;
    }
    template <typename ELEMENT_TYPE>
    inline auto InputStream::Ptr<ELEMENT_TYPE>::ReadBlocking (span<ElementType> intoBuffer) const -> span<ElementType>
    {
        auto r = Read (intoBuffer, NoDataAvailableHandling::eBlockIfNoDataAvailable);
        Assert (r.has_value ()); // blocking reads never report would-block
        return *r;
    }
    template <typename ELEMENT_TYPE>
    auto InputStream::Ptr<ELEMENT_TYPE>::ReadBlocking (Memory::InlineBuffer<ElementType>* intoBuffer, ElementType upToSentinel) const
        -> span<ElementType>
    {
        Require (intoBuffer->size () == 0);
        while (auto oe = ReadBlocking ()) {
            intoBuffer->push_back (*oe); // include the sentinel
            if (*oe == upToSentinel) {
                return span{intoBuffer->data (), intoBuffer->size () - 1}; // dont include the sentinel
            }
        }
        return span{intoBuffer->data (), intoBuffer->size ()};
    }
    template <typename ELEMENT_TYPE>
    inline auto InputStream::Ptr<ELEMENT_TYPE>::ReadNonBlocking (span<ElementType> intoBuffer) const
        -> Common::StdCompat::expected<span<ElementType>, EWouldBlock>
    {
        Debug::AssertExternallySynchronizedChecker::ReadContext declareContext{this->_fThisAssertExternallySynchronized};
        Require (IsOpen ()); // note - its OK for Write() side of input stream to be closed
        Require (not intoBuffer.empty ());
        return GetRepRWRef ().Read (intoBuffer, NoDataAvailableHandling::eDontBlock);
    }
    template <typename ELEMENT_TYPE>
    inline auto InputStream::Ptr<ELEMENT_TYPE>::PeekBlocking () const -> optional<ElementType>
    {
        Debug::AssertExternallySynchronizedChecker::ReadContext declareContext{this->_fThisAssertExternallySynchronized};
        Require (this->IsSeekable ());
        Require (IsOpen ());
        SeekOffsetType saved  = GetOffset ();
        auto           result = this->ReadBlocking ();
        this->SeekBlocking (saved);
        return result;
    }
    template <typename ELEMENT_TYPE>
    inline bool InputStream::Ptr<ELEMENT_TYPE>::IsAtEOF () const
    {
        return not PeekBlocking ().has_value ();
    }
    template <typename ELEMENT_TYPE>
    optional<bool> InputStream::Ptr<ELEMENT_TYPE>::IsAtEOF (NoDataAvailableHandling blockFlag) const
    {
        if (blockFlag == eBlockIfNoDataAvailable) {
            return IsAtEOF ();
        }
        else if (not this->IsSeekable ()) {
            // cannot read ahead and seek back: ask AvailableToRead (), which a rep that is not seekable must answer itself
            // (@see IRep::AvailableToRead) - 0 at EOF, nullopt when nothing is known to be available
            if (optional<size_t> n = AvailableToRead ()) {
                return *n == 0;
            }
            return nullopt;
        }
        else {
            // read one element ahead, then seek back - after an exception too (not in an Execution::Finally: its cleanup is noexcept,
            // so a seek back that failed would end the program)
            ELEMENT_TYPE                                                 ignored{};
            SeekOffsetType                                               saved = GetOffset ();
            Common::StdCompat::expected<span<ELEMENT_TYPE>, EWouldBlock> o;
            try {
                o = this->ReadNonBlocking (span{&ignored, 1});
            }
            catch (...) {
                this->SeekBlocking (saved);
                Execution::ReThrow ();
            }
            this->SeekBlocking (saved);
#if 0
            // before Stroika 3.0d23, we had this WRONG code.
            return not o.has_value ();
#endif
            if (o) {
                // ReadNonBlocking returns the unexpected EWouldBlock ONLY if there is NO data available without blocking.
                // a return of a value, but an empty span implies EOF.
                return o->empty ();
            }
            else {
                return nullopt; // we don't know if at EOF or just would block
            }
        }
    }
    template <typename ELEMENT_TYPE>
    inline optional<size_t> InputStream::Ptr<ELEMENT_TYPE>::ReadNonBlocking () const
    {
        // DEPRECATED
        return AvailableToRead ();
    }
    template <typename ELEMENT_TYPE>
    inline optional<size_t> InputStream::Ptr<ELEMENT_TYPE>::ReadNonBlocking (ElementType* intoStart, ElementType* intoEnd) const
    {
        // DEPRECATED
        try {
            if (auto o = this->Read (span{intoStart, intoEnd}, NoDataAvailableHandling::eDontBlock)) {
                return o->size ();
            }
            return nullopt;
        }
        catch (...) {
            Execution::ReThrow ();
        }
    }
    template <typename ELEMENT_TYPE>
    template <typename POD_TYPE>
    inline POD_TYPE InputStream::Ptr<ELEMENT_TYPE>::ReadRaw () const
        requires (same_as<ELEMENT_TYPE, byte> and is_standard_layout_v<POD_TYPE>)
    {
        Stroika_ATTRIBUTE_INDETERMINATE POD_TYPE tmp; // ReadRaw fills it, or this throws
        return this->ReadRaw (span{&tmp, 1})[0];
    }
    template <typename ELEMENT_TYPE>
    template <typename POD_TYPE>
    span<POD_TYPE> InputStream::Ptr<ELEMENT_TYPE>::ReadRaw (span<POD_TYPE> intoBuffer) const
        requires (same_as<ELEMENT_TYPE, byte> and is_standard_layout_v<POD_TYPE>)
    {
        Debug::AssertExternallySynchronizedChecker::ReadContext declareContext{this->_fThisAssertExternallySynchronized};
        Require (IsOpen ());
        Require (intoBuffer.size () == 1 or this->IsSeekable ());
        auto   byteSpan = as_writable_bytes (intoBuffer);
        size_t n{this->ReadBlocking (byteSpan).size ()};
        if (n < sizeof (POD_TYPE)) {
            // must keep (blocking) reading til we have one POD_TYPE, and if we come up short, must throw EOF
            while (n < sizeof (POD_TYPE)) {
                auto ni = this->ReadBlocking (byteSpan.subspan (n, sizeof (POD_TYPE) - n)).size ();
                if (ni == 0) {
                    Execution::Throw (EOFException{n == 0 ? eNothingRead : ePartialRead}); // n == 0: the stream was already at its end
                }
                n += ni;
            }
            Assert (n == sizeof (POD_TYPE));
            return intoBuffer.subspan (0, 1);
        }
        else {
            // we win, just return the right span size
            if (n % sizeof (POD_TYPE) != 0) {
                // Read even number of objects and adjust seek pointer
                this->SeekBlocking (eFromCurrent, -static_cast<SignedSeekOffsetType> (n % sizeof (POD_TYPE)));
            }
            // we win, just return the right span size
            size_t nObjectsRead = n / sizeof (POD_TYPE);
            Assert (1 <= nObjectsRead and nObjectsRead <= intoBuffer.size ());
            return intoBuffer.subspan (0, nObjectsRead);
        }
    }
    template <typename ELEMENT_TYPE>
    String InputStream::Ptr<ELEMENT_TYPE>::ReadLine () const
        requires (same_as<ELEMENT_TYPE, Character>)
    {
        using Characters::StringBuilder;
        Require (this->IsSeekable ());
        StringBuilder result;
        while (true) {
            Character c = ReadBlocking ().value_or (Character{});
            if (c.GetCharacterCode () == '\0') {
                // EOF
                return result.str ();
            }
            result.push_back (c);
            if (c == '\n') {
                return result.str ();
            }
            else if (c == '\r') {
                c = this->ReadBlocking ().value_or (Character{});
                // if CR is followed by LF, append that to result too before returning. Otherwise, put the character back
                if (c == '\n') {
                    result.push_back (c);
                }
                else {
                    this->SeekBlocking (eFromCurrent, -1);
                }
                return result.str ();
            }
        }
    }
    template <typename ELEMENT_TYPE>
    Iterable<String> InputStream::Ptr<ELEMENT_TYPE>::ReadLines () const
        requires (same_as<ELEMENT_TYPE, Character>)
    {
        using Characters::StringBuilder;
        InputStream::Ptr<Character> copyOfStream = *this;
        if (this->IsSeekable ()) [[likely]] {
            return Traversal::CreateGenerator<String> ([copyOfStream] () -> optional<String> {
                String line = copyOfStream.ReadLine ();
                if (line.empty ()) {
                    return nullopt;
                }
                else {
                    return line;
                }
            });
        }
        else {
            // We may need to 'read ahead' on an unseekable stream, so keep a little extra context to make it happen
            auto readLine = [] (InputStream::Ptr<Character> s, optional<Character> firstChar) -> tuple<String, optional<Character>> {
                StringBuilder result;
                while (true) {
                    Character c = [&] () -> Character {
                        if (firstChar) {
                            return *firstChar;
                        }
                        return s.ReadBlocking ().value_or (Character{});
                    }();
                    firstChar = nullopt;
                    if (c.GetCharacterCode () == '\0') {
                        return make_tuple (result.str (), nullopt); // EOF
                    }
                    result.push_back (c);
                    if (c == '\n') {
                        return make_tuple (result.str (), nullopt);
                    }
                    else if (c == '\r') {
                        c = s.ReadBlocking ().value_or (Character{});
                        // if CR is followed by LF, append that to result too before returning. Otherwise, put the character back
                        if (c == '\n') {
                            result.push_back (c);
                            return make_tuple (result.str (), nullopt);
                        }
                        else {
                            return make_tuple (result.str (), c);
                        }
                    }
                };
            };
            optional<Character> prefixLineChar; // magic so optional<Character> in mutable lambda
            return Traversal::CreateGenerator<String> ([readLine, copyOfStream, prefixLineChar] () mutable -> optional<String> {
                tuple<String, optional<Character>> lineEtc = readLine (copyOfStream, prefixLineChar);
                if (get<String> (lineEtc).empty ()) {
                    return nullopt;
                }
                else {
                    prefixLineChar = get<optional<Character>> (lineEtc);
                    return get<String> (lineEtc);
                }
            });
        }
    }
    DISABLE_COMPILER_MSC_WARNING_START (6262) // stack usage OK
    template <typename ELEMENT_TYPE>
    String InputStream::Ptr<ELEMENT_TYPE>::ReadAll (size_t upTo) const
        requires (same_as<ELEMENT_TYPE, Character>)
    {
#if Stroika_Foundation_Streams_InputStream_USE_NOISY_TRACE_IN_THIS_MODULE_
        using namespace Characters::Literals;
        Debug::TraceContextBumper ctx{"InputStream::Ptr<Character>::ReadAll", "upTo: {}"_f, upTo};
#endif
        Require (upTo >= 1);
        Characters::StringBuilder result;
        size_t                    nEltsLeft = upTo;
        while (nEltsLeft > 0) {
            Character  buf[16 * 1024];
            Character* s = std::begin (buf);
            Character* e = std::end (buf);
            if (nEltsLeft < std::size (buf)) {
                e = s + nEltsLeft;
            }
            size_t n = ReadBlocking (span{s, e}).size ();
            Assert (0 <= n and n <= nEltsLeft);
            Assert (0 <= n and n <= std::size (buf));
            if (n == 0) {
                break;
            }
            else {
                Assert (n <= nEltsLeft);
                nEltsLeft -= n;
                result.Append (span{s, n});
            }
        }
#if Stroika_Foundation_Streams_InputStream_USE_NOISY_TRACE_IN_THIS_MODULE_
        DbgTrace ("Returning {} characters"_f, result.size ());
#endif
        return result;
    }
    DISABLE_COMPILER_MSC_WARNING_END (6262)
    template <typename ELEMENT_TYPE>
    template <typename ELEMENT_TYPE2, size_t EXTENT2_T>
    auto InputStream::Ptr<ELEMENT_TYPE>::ReadAll (span<ELEMENT_TYPE2, EXTENT2_T> intoBuffer) const -> span<ElementType>
        requires (same_as<ELEMENT_TYPE, ELEMENT_TYPE2>)
    {
        Debug::AssertExternallySynchronizedChecker::ReadContext declareContext{this->_fThisAssertExternallySynchronized};
        Require (not intoBuffer.empty ());
        Require (IsOpen ());
        /*
         *  Conceptually very simple - the same API as READ - so we can just forward. BUT - its not quite the same.
         *  Read is ALLOWED to return less than requested, without prejudice about whether more is available.
         *  This API is NOT.
         *
         *  So keep reading will we know we got everything.
         * 
         *  Note - its because of this, and to avoid potentially needing to unread, that this API doesn't support non-blocking ReadAll (could do with seek).
         */
        size_t       elementsRead{};
        ElementType* intoEnd = intoBuffer.data () + intoBuffer.size ();
        for (ElementType* readCursor = intoBuffer.data (); readCursor < intoEnd;) {
            size_t eltsReadThisTime = ReadBlocking (span{readCursor, intoEnd}).size ();
            if (eltsReadThisTime == 0) {
                // irrevocable EOF
                break;
            }
            elementsRead += eltsReadThisTime;
            readCursor += eltsReadThisTime;
        }
        return intoBuffer.subspan (0, elementsRead);
    }

    /*
     ********************************************************************************
     ***************************** DEPRECATED BELOW *********************************
     ********************************************************************************
     */

    template <typename ELEMENT_TYPE>
    inline auto InputStream::Ptr<ELEMENT_TYPE>::ReadOrThrow (span<ElementType> intoBuffer, NoDataAvailableHandling blockFlag) const -> span<ElementType>
    {
        return Execution::ThrowIfFailed (Read (intoBuffer, blockFlag));
    }
    template <typename ELEMENT_TYPE>
    inline SeekOffsetType InputStream::Ptr<ELEMENT_TYPE>::Seek (SeekOffsetType offset) const
    {
        return SeekBlocking (offset);
    }
    template <typename ELEMENT_TYPE>
    inline SeekOffsetType InputStream::Ptr<ELEMENT_TYPE>::Seek (Whence whence, SignedSeekOffsetType offset) const
    {
        return SeekBlocking (whence, offset);
    }

}
