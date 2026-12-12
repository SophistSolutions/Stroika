/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */

namespace Stroika::Frameworks::SystemPerformance::Support {

    /*
     ********************************************************************************
     ***** SystemPerformance::Support::InstrumentHelpers::InstrumentRep_COMMON ******
     ********************************************************************************
     */

    template <typename OPTIONS, derived_from<Context> CONTEXT>
    inline InstrumentRep_COMMON<OPTIONS, CONTEXT>::InstrumentRep_COMMON (const OPTIONS& options, const shared_ptr<SynchronizedContext<CONTEXT>>& context)
        : _fOptions{options}
        , _fContext{context}
    {
        RequireNotNull (_fContext);
    }
    template <typename OPTIONS, derived_from<Context> CONTEXT>
    inline Time::TimePointSeconds InstrumentRep_COMMON<OPTIONS, CONTEXT>::_GetCaptureContextTime () const
    {
        AssertNotNull (_fContext);
        return _GetCaptureContextTime (_fContext->cget ().cref ());
    }
    template <typename OPTIONS, derived_from<Context> CONTEXT>
    inline Time::TimePointSeconds InstrumentRep_COMMON<OPTIONS, CONTEXT>::_GetCaptureContextTime (const CONTEXT& lockedContext) const
    {
        return lockedContext.fCaptureContextAt.value_or (fInstrumentCreatedAt_);
    }
    template <typename OPTIONS, derived_from<Context> CONTEXT>
    void InstrumentRep_COMMON<OPTIONS, CONTEXT>::_NoteCompletedCapture (Time::TimePointSeconds at)
    {
        AssertNotNull (_fContext);
        typename Foundation::Execution::Synchronized<CONTEXT>::WriteLock contextLock = _fContext->rwget ();
        _NoteCompletedCapture (contextLock.rwref (), at);
    }
    template <typename OPTIONS, derived_from<Context> CONTEXT>
    void InstrumentRep_COMMON<OPTIONS, CONTEXT>::_NoteCompletedCapture (CONTEXT& lockedContext, Time::TimePointSeconds at)
    {
        lockedContext.fCaptureContextAt = at;
    }

}
