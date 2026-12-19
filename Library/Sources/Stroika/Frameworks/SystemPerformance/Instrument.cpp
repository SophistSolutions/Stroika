/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#include "Stroika/Frameworks/StroikaPreComp.h"

#include "Instrument.h"

using namespace Stroika::Frameworks;
using namespace Stroika::Frameworks::SystemPerformance;

using Debug::AssertExternallySynchronizedChecker;

/*
 ********************************************************************************
 ******************** SystemPerformance::Instrument *****************************
 ********************************************************************************
 */

Instrument::Instrument (InstrumentNameType instrumentName, unique_ptr<IRep>&& capturer, const Set<MeasurementType>& capturedMeasurements,
                        const Mapping<type_index, MeasurementType>& typeToMeasurementTypeMap, const DataExchange::ObjectVariantMapper& objectVariantMapper)
    : fInstrumentName_{instrumentName}
    , fType2MeasurementTypes_{typeToMeasurementTypeMap}
    , fCapturedMeasurementTypes_{capturedMeasurements}
    , fObjectVariantMapper_{objectVariantMapper}
    , fCaptureRep_{move (capturer)}
{
}

shared_ptr<Instrument::ICaptureContext> Instrument::GetContext_ () const
{
    AssertExternallySynchronizedChecker::ReadContext readLock{fThisAssertExternallySynchronized_};
    return fCaptureRep_->GetContext ();
}

void Instrument::SetContext_ (const shared_ptr<ICaptureContext>& newContext)
{
    AssertExternallySynchronizedChecker::WriteContext declareContext{fThisAssertExternallySynchronized_};
    fCaptureRep_->SetContext (newContext);
}

InstrumentNameType Instrument::GetInstrumentName_ () const
{
    AssertExternallySynchronizedChecker::ReadContext readLock{fThisAssertExternallySynchronized_};
    return fInstrumentName_;
}

Set<MeasurementType> Instrument::GetCapturedMeasurementTypes_ () const
{
    AssertExternallySynchronizedChecker::ReadContext readLock{fThisAssertExternallySynchronized_};
    return fCapturedMeasurementTypes_;
}

DataExchange::ObjectVariantMapper Instrument::GetObjectVariantMapper_ () const
{
    AssertExternallySynchronizedChecker::ReadContext readLock{fThisAssertExternallySynchronized_};
    return fObjectVariantMapper_;
}

auto Instrument::GetType2MeasurementTypes_ () const -> Type2MeasurementTypes_
{
    AssertExternallySynchronizedChecker::ReadContext readLock{fThisAssertExternallySynchronized_};
    return fType2MeasurementTypes_;
}

Instrument& Instrument::operator= (Instrument&& rhs) noexcept
{
    AssertExternallySynchronizedChecker::WriteContext declareContext{fThisAssertExternallySynchronized_};
    AssertExternallySynchronizedChecker::WriteContext declareWriteContext2{rhs.fThisAssertExternallySynchronized_};
    fInstrumentName_           = move (rhs.fInstrumentName_);
    fCaptureRep_               = move (rhs.fCaptureRep_);
    fType2MeasurementTypes_    = move (rhs.fType2MeasurementTypes_);
    fCapturedMeasurementTypes_ = move (rhs.fCapturedMeasurementTypes_);
    fObjectVariantMapper_      = move (rhs.fObjectVariantMapper_);
    return *this;
}

Instrument& Instrument::operator= (const Instrument& rhs)
{
    AssertExternallySynchronizedChecker::WriteContext declareContext{fThisAssertExternallySynchronized_};
    AssertExternallySynchronizedChecker::ReadContext  readLock{rhs.fThisAssertExternallySynchronized_};
    fInstrumentName_           = rhs.fInstrumentName_;
    fCaptureRep_               = rhs.fCaptureRep_->Clone ();
    fType2MeasurementTypes_    = rhs.fType2MeasurementTypes_;
    fCapturedMeasurementTypes_ = rhs.fCapturedMeasurementTypes_;
    fObjectVariantMapper_      = rhs.fObjectVariantMapper_;
    return *this;
}
