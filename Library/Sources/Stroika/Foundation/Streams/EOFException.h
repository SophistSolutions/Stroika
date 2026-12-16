/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#ifndef _Stroika_Foundation_Streams_EOFException_h_
#define _Stroika_Foundation_Streams_EOFException_h_ 1

#include "Stroika/Foundation/StroikaPreComp.h"

#include "Stroika/Foundation/Execution/Exceptions.h"

/**
 *  \file
 *
 *  \note Code-Status:  <a href="Code-Status.md#Beta">Beta</a>
 */

namespace Stroika::Foundation::Streams {

    /**
     *  \brief Whether a read that ended in EOFException got any of the elements it asked for
     */
    enum class EOFRead {
        eNothingRead, ///< the stream ended before any of the elements asked for
        ePartialRead, ///< some of the elements asked for were read, then the stream ended
    };
    using EOFRead::eNothingRead;
    using EOFRead::ePartialRead;

    /**
     *  \brief - the stream ended prematurely, so that the requested operation could not be completed.
     *
     *  This is NOT thrown when the data is not just available yet. This is thrown when the data is known to
     *  never be available.
     *
     *  \par Example Usage
     *      \code
     *          Execution::Throw (EOFException{ePartialRead}); // half a record read, then the stream ended
     *      \endcode
     */
    class EOFException : public Execution::Exception<runtime_error> {
    private:
        using inherited = Execution::Exception<runtime_error>;

    public:
        EOFException (EOFRead read = eNothingRead);
        [[deprecated ("Since Stroika v3.0d26 use EOFException{ePartialRead} for true, EOFException{} for false")]] EOFException (bool partialReadCompleted);

    public:
        /**
         *  \brief true iff constructed with ePartialRead
         */
        nonvirtual bool GetPartialReadCompleted () const;

    public:
        /**
         */
        static const EOFException kThe;

    private:
        bool fPartialReadCompleted_{false};
    };
    inline const EOFException EOFException::kThe;

}

/*
 ********************************************************************************
 ***************************** Implementation Details ***************************
 ********************************************************************************
 */
#include "EOFException.inl"

#endif /*_Stroika_Foundation_Streams_EOFException_h_*/
