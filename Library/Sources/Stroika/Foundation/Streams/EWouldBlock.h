/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#ifndef _Stroika_Foundation_Streams_EWouldBlock_h_
#define _Stroika_Foundation_Streams_EWouldBlock_h_ 1

#include "Stroika/Foundation/StroikaPreComp.h"

#include "Stroika/Foundation/Execution/Exceptions.h"

/**
 *  \file
 *
 *  \note Code-Status:  <a href="Code-Status.md#Beta">Beta</a>
 */

namespace Stroika::Foundation::Streams {

    /**
     *  \brief - a read (typically) or write operation would have blocked, and the XXX flag was passed to a Stream read
     * 
     *  Stream reads report this as the error side of an expected (Read (..., eDontBlock) returns
     *  expected<span<T>, EWouldBlock>), by returning a copy of kThe:
     *      Common::StdCompat::unexpected<EWouldBlock>{EWouldBlock::kThe}
     *  No activity stack is captured there: Execution::Throw stamps the activity stack if and when it is thrown (e.g. by
     *  Execution::ThrowIfFailed). A caller wanting more context declares an Execution::Activity around its Read, and calls
     *  ThrowIfFailed (Read (...)).
     * 
     *  \see NoDataAvailableHandling
     */
    class EWouldBlock : public Execution::Exception<runtime_error> {
    private:
        using inherited = Execution::Exception<runtime_error>;

    public:
        EWouldBlock ();

    public:
        /**
         */
        static const EWouldBlock kThe;
    };
    inline const EWouldBlock EWouldBlock::kThe;

}

/*
 ********************************************************************************
 ***************************** Implementation Details ***************************
 ********************************************************************************
 */
#include "EWouldBlock.inl"

#endif /*_Stroika_Foundation_Streams_EWouldBlock_h_*/
