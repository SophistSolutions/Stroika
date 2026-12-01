/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */

#include "Stroika/Foundation/Characters/Format.h"
#include "Stroika/Foundation/Debug/Trace.h"

namespace Stroika::Foundation::Debug {

    /*
     ********************************************************************************
     ***************************** Debug::TimingTrace *******************************
     ********************************************************************************
     */

    inline TimingTrace::TimingTrace ([[maybe_unused]] Time::DurationSeconds warnIfLongerThan)
#if qStroika_Foundation_Debug_DefaultTracingOn
        : WhenTimeExceeded{warnIfLongerThan, [this] (Time::DurationSeconds timeTaken) noexcept {
                               if (fShowIfTimeExceeded_) {
                                   DbgTrace (Characters::FormatString{"(timeTaken={})"}, timeTaken);
                               }
                           }}
#endif
    {
    }
    inline TimingTrace::TimingTrace ([[maybe_unused]] const char* label, [[maybe_unused]] Time::DurationSeconds warnIfLongerThan)
#if qStroika_Foundation_Debug_DefaultTracingOn
        : WhenTimeExceeded{warnIfLongerThan, [=, this] (Time::DurationSeconds timeTaken) noexcept {
                               if (fShowIfTimeExceeded_) {
                                   DbgTrace (Characters::FormatString{"{} (timeTaken={})"}, Characters::String{label}, timeTaken);
                               }
                           }}
#endif
    {
    }
    inline TimingTrace::TimingTrace ([[maybe_unused]] const wchar_t* label, [[maybe_unused]] Time::DurationSeconds warnIfLongerThan)
#if qStroika_Foundation_Debug_DefaultTracingOn
        : WhenTimeExceeded{warnIfLongerThan, [=, this] (Time::DurationSeconds timeTaken) noexcept {
                               if (fShowIfTimeExceeded_) {
                                   DbgTrace (Characters::FormatString{"{} (timeTaken={})"}, label, timeTaken);
                               }
                           }}
#endif
    {
    }
    inline TimingTrace::TimingTrace ([[maybe_unused]] const Characters::String& label, [[maybe_unused]] Time::DurationSeconds warnIfLongerThan)
#if qStroika_Foundation_Debug_DefaultTracingOn
        : WhenTimeExceeded{warnIfLongerThan, [=, this] (Time::DurationSeconds timeTaken) noexcept {
                               if (fShowIfTimeExceeded_) {
                                   DbgTrace (Characters::FormatString{"{} (timeTaken={})"}, label, timeTaken);
                               }
                           }}
#endif
    {
    }
    inline void TimingTrace::Suppress ()
    {
#if qStroika_Foundation_Debug_DefaultTracingOn
        fShowIfTimeExceeded_ = false;
#endif
    }

}
