/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */

namespace Stroika::Frameworks::SystemPerformance {

    /*
     ********************************************************************************
     *********************** SystemPerformance::CaptureSet **************************
     ********************************************************************************
     */

    inline Duration CaptureSet::GetRunPeriod_ () const
    {
        return fPeriod_;
    }
    inline void CaptureSet::SetRunPeriod_ (const Duration& newRunPeriod)
    {
        fPeriod_ = newRunPeriod;
    }
    inline Set<Instrument> CaptureSet::GetInstruments_ () const
    {
        return fInstruments_;
    }
    inline void CaptureSet::SetInstruments_ (const Set<Instrument>& newInstruments)
    {
        fInstruments_ = newInstruments;
    }
    inline void CaptureSet::AddInstrument (const Instrument& i)
    {
        fInstruments_.Add (i);
    }

}
