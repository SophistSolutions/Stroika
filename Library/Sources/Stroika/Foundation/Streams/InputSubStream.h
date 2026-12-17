/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#ifndef _Stroika_Foundation_Streams_InputSubStream_h_
#define _Stroika_Foundation_Streams_InputSubStream_h_ 1

#include "Stroika/Foundation/StroikaPreComp.h"

#include <memory>
#include <optional>

#include "Stroika/Foundation/Common/Common.h"
#include "Stroika/Foundation/Execution/Synchronized.h"
#include "Stroika/Foundation/Streams/InputStream.h"

/**
 *  \file
 *
 *  \note Code-Status:  <a href="Code-Status.md#Beta">Beta</a>
 *
 */

namespace Stroika::Foundation::Streams::InputSubStream {

    /**
     *  @brief  InputSubStream is an InputStream::Ptr<ELEMENT_TYPE> for a part of another input stream - its elements from start
     *          to end - whose offsets count from 0 at start.
     *
     *  \note New (eInternallySynchronized, ...) locks each of the sub-stream's own calls, but not the stream it reads: code
     *        reading that stream through another Ptr meanwhile must synchronize with the sub-stream itself (unless the stream
     *        it reads is internally synchronized too).
     *
     *  \note   \em Thread-Safety   <a href="Thread-Safety.md#C++-Standard-Thread-Safety-For-Envelope-Plus-Must-Externally-Synchronize-Letter">C++-Standard-Thread-Safety-For-Envelope-Plus-Must-Externally-Synchronize-Letter</a>
     */
    template <typename ELEMENT_TYPE>
    using Ptr = typename InputStream::Ptr<ELEMENT_TYPE>;

    /**
     *  A stream of realIn's elements from actualStart (offsets in realIn), its offset 0 at actualStart:
     *
     *          SeekOffsetType actualStart = start.value_or (realIn.GetOffset ());
     *
     *  New moves realIn to actualStart: it seeks there, or reads up to it if realIn cannot seek.
     *
     *  If end is given, this stream never reads or seeks realIn past it, and treats it as its end (EOF). It ends sooner if realIn
     *  does: an end past realIn's end is not an error. An end before actualStart makes an empty stream.
     *
     *  \throws range_error if realIn cannot get to actualStart: it is past realIn's end, or realIn cannot seek and is already
     *          past it. (Not a precondition, as start often comes from data.)
     *
     *  \par Example Usage
     *      \code
     *          // a request's body: its next contentLength bytes, from where the headers ended
     *          InputStream::Ptr<byte> body = InputSubStream::New<byte> (connectionIn, nullopt, connectionIn.GetOffset () + contentLength);
     *      \endcode
     *
     *  \par Example Usage
     *      \code
     *          // a file's data after its header: from kHeaderSize to the end of the file
     *          InputStream::Ptr<byte> data = InputSubStream::New<byte> (fileIn, kHeaderSize, nullopt);
     *      \endcode
     */
    template <typename ELEMENT_TYPE>
    auto New (const typename InputStream::Ptr<ELEMENT_TYPE>& realIn, const optional<SeekOffsetType>& start, const optional<SeekOffsetType>& end)
        -> Ptr<ELEMENT_TYPE>;
    template <typename ELEMENT_TYPE>
    auto New (Execution::InternallySynchronized internallySynchronized, const typename InputStream::Ptr<ELEMENT_TYPE>& realIn,
              const optional<SeekOffsetType>& start, const optional<SeekOffsetType>& end)
        -> Ptr<ELEMENT_TYPE>; ///< \brief New (), its own calls locked if eInternallySynchronized

}

/*
 ********************************************************************************
 ***************************** Implementation Details ***************************
 ********************************************************************************
 */
#include "InputSubStream.inl"

#endif /*_Stroika_Foundation_Streams_InputSubStream_h_*/
