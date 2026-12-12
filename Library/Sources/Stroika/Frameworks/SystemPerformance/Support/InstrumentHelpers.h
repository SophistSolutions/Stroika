/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#ifndef _Stroika_Framework_SystemPerformance_Support_InstrumentHelpers_h_
#define _Stroika_Framework_SystemPerformance_Support_InstrumentHelpers_h_ 1

#include "Stroika/Frameworks/StroikaPreComp.h"

#include <memory>
#include <optional>

#include "Stroika/Foundation/Debug/AssertExternallySynchronizedChecker.h"
#include "Stroika/Foundation/Execution/Synchronized.h"
#include "Stroika/Foundation/Memory/BlockAllocated.h"
#include "Stroika/Foundation/Time/Realtime.h"
#include "Stroika/Frameworks/SystemPerformance/Instrument.h"

/**
 *  \file
 *
 *  \note Code-Status:  <a href="Code-Status.md#Beta">Beta</a>
 */

namespace Stroika::Frameworks::SystemPerformance::Support {

    /**
     *  Optional utility used internally in building Instruments - no need to use it (except if using InstrumentRep_COMMON)
     */
    struct Context : Instrument::ICaptureContext {
        optional<Time::TimePointSeconds> fCaptureContextAt{};
    };

    /**
     *  The capture context an InstrumentRep_COMMON keeps - shared by the copies of its Instrument, so internally synchronized,
     *  as Instrument::ICaptureContext requires: it is its own lock, so the copies sharing it share that lock too.
     */
    template <derived_from<Context> CONTEXT>
    struct SynchronizedContext : Instrument::ICaptureContext, Foundation::Execution::Synchronized<CONTEXT> {};

    /**
     *  Optional utility used internally in building Instruments - no need to use it.
     */
    template <typename OPTIONS, derived_from<Context> CONTEXT>
    struct InstrumentRep_COMMON : Instrument::IRep, Foundation::Debug::AssertExternallySynchronizedChecker {
    protected:
        using _Context             = CONTEXT;
        using _SynchronizedContext = SynchronizedContext<CONTEXT>;

    protected:
        const OPTIONS _fOptions;

    protected:
        // Shared by the copies of this instrument, so read and changed under its own lock - _fContext->cget (), _fContext->rwget ():
        // a capture holding it passes the context to _NoteCompletedCapture (), not to the overload that locks it again. The pointer
        // itself needs no lock: a rep, as an Instrument, is externally synchronized.
        shared_ptr<SynchronizedContext<CONTEXT>> _fContext;

    private:
        // Before Stroika v3.0d5, tickcount startedat zero, so we could assume that when context fCaptureContextAt missing;
        // but no longer. Could save this more compactly perhaps (redefineing meaning of fCaptureContextAt) but no apparent need.
        const Time::TimePointSeconds fInstrumentCreatedAt_{Time::GetTickCount ()};

    protected:
        InstrumentRep_COMMON (const OPTIONS& options,
                              const shared_ptr<SynchronizedContext<CONTEXT>>& context = Memory::MakeSharedPtr<SynchronizedContext<CONTEXT>> ());

    protected:
        /**
         *  If any stored context information was captured (like for averaging over an interval) - this is the start of that interval.
         */
        nonvirtual Time::TimePointSeconds _GetCaptureContextTime () const;
        nonvirtual Time::TimePointSeconds _GetCaptureContextTime (const CONTEXT& lockedContext) const; ///< for a capture holding _fContext's lock: lockedContext is the context, through that lock

    protected:
        // @todo redo docs
        // return true iff actually capture context
        // This looks at the fMinimumAveragingInterval field of fOptions, which obviously must exist for this to be called
        // and if not enuf time has elapsed, just returns false and doesnt update capture time (and caller should then
        // not update the _fContext data used for computing future references / averages)
        nonvirtual void _NoteCompletedCapture (Time::TimePointSeconds at = Time::GetTickCount ());
        nonvirtual void _NoteCompletedCapture (CONTEXT& lockedContext, Time::TimePointSeconds at = Time::GetTickCount ()); ///< for a capture holding _fContext's lock: lockedContext is the context, through that lock

    protected:
        template <typename INFO_TYPE>
        nonvirtual INFO_TYPE Do_Capture_Raw (function<INFO_TYPE ()> internalCapture, Range<Time::TimePointSeconds>* outMeasuredAt)
        {
            // Timerange returned is from time of last context capture, til now. NOTE: this COULD produce overlapping measurement intervals.
            auto      before         = _GetCaptureContextTime ();
            INFO_TYPE rawMeasurement = internalCapture ();
            if (outMeasuredAt != nullptr) {
                using Traversal::Openness;
                *outMeasuredAt = Range<Time::TimePointSeconds> (before, _GetCaptureContextTime (), Openness::eClosed, Openness::eClosed);
            }
            return rawMeasurement;
        }

    public:
        virtual shared_ptr<Instrument::ICaptureContext> GetContext () const override
        {
            EnsureNotNull (_fContext);
            return _fContext;
        }
        virtual void SetContext (const shared_ptr<Instrument::ICaptureContext>& context) override
        {
            Require (context == nullptr or dynamic_pointer_cast<SynchronizedContext<CONTEXT>> (context) != nullptr); // this kind of instrument's
            _fContext = (context == nullptr) ? Memory::MakeSharedPtr<SynchronizedContext<CONTEXT>> ()
                                             : dynamic_pointer_cast<SynchronizedContext<CONTEXT>> (context);
        }
    };

}

/*
 ********************************************************************************
 ***************************** Implementation Details ***************************
 ********************************************************************************
 */
#include "InstrumentHelpers.inl"

#endif /*_Stroika_Framework_SystemPerformance_Support_InstrumentHelpers_h_*/
