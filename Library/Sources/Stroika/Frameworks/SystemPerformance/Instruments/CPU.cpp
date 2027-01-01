/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#include "Stroika/Frameworks/StroikaPreComp.h"

#include <filesystem>
#include <optional>

#if qStroika_Platform_Windows
#include <Windows.h>
#endif

#include "Stroika/Foundation/Characters/Number.h"
#include "Stroika/Foundation/Characters/ToString.h"
#include "Stroika/Foundation/Common/SystemConfiguration.h"
#include "Stroika/Foundation/DataExchange/Variant/CharacterDelimitedLines/Reader.h"
#include "Stroika/Foundation/DataExchange/Variant/JSON/Writer.h"
#include "Stroika/Foundation/Debug/AssertExternallySynchronizedChecker.h"
#include "Stroika/Foundation/Debug/Assertions.h"
#include "Stroika/Foundation/Execution/Exceptions.h"
#include "Stroika/Foundation/Execution/ProcessRunner.h"
#include "Stroika/Foundation/Execution/Synchronized.h"
#include "Stroika/Foundation/IO/FileSystem/FileInputStream.h"
#include "Stroika/Foundation/Math/Common.h"
#include "Stroika/Foundation/Memory/BlockAllocated.h"
#include "Stroika/Foundation/Streams/MemoryStream.h"
#include "Stroika/Frameworks/SystemPerformance/Support/InstrumentHelpers.h"

#include "CPU.h"

using namespace Stroika::Foundation;
using namespace Stroika::Foundation::Characters;
using namespace Stroika::Foundation::Containers;
using namespace Stroika::Foundation::DataExchange;
using namespace Stroika::Foundation::Execution;
using namespace Stroika::Foundation::Memory;

using namespace Stroika::Frameworks;
using namespace Stroika::Frameworks::SystemPerformance;

using Instruments::CPU::Info;
using Instruments::CPU::Options;

// Set to 1 to turn on aggressive noisy DbgTrace in this module
#define USE_NOISY_TRACE_IN_THIS_MODULE_ 0

#ifndef qUseWMICollectionSupport_
#define qUseWMICollectionSupport_ qStroika_Platform_Windows
#endif

#if qUseWMICollectionSupport_
#include "Stroika/Frameworks/SystemPerformance/Support/WMICollector.h"

using SystemPerformance::Support::WMICollector;
#endif

#if qUseWMICollectionSupport_
namespace {
    const String kInstanceName_{""sv};

    const String kProcessorQueueLength_{"Processor Queue Length"sv};
}
#endif

/*
 ********************************************************************************
 **************************** Instruments::CPU::Info ****************************
 ********************************************************************************
 */

String Instruments::CPU::Info::ToString () const
{
    return DataExchange::Variant::JSON::Writer{}.WriteAsString (CPU::Instrument::kObjectVariantMapper.FromObject (*this));
}

namespace {
    template <typename CONTEXT>
    using InstrumentRepBase_ = SystemPerformance::Support::InstrumentRep_COMMON<Options, CONTEXT>;
}

#if qStroika_Frameworks_SystemPerformance_CPU_SupportLoadAverage
namespace {
    template <typename ELT>
    double EstimateRunQFromLoadAveArray_ (Time::DurationSeconds::rep backNSeconds, ELT loadAveArray[3])
    {
        // NB: Currently this is TOO simple. We should probably fit a curve to 3 points and use that to extrapolate. Maybe just fit 4 line segments?
        Require (backNSeconds >= 0);
        double backNMinutes = backNSeconds / 60.0;
        if (backNMinutes <= 1) {
            return static_cast<double> (loadAveArray[0]);
        }
        else if (backNMinutes <= 5) {
            double distFrom1 = (backNMinutes - 1);
            double distFrom5 = (5.0 - backNMinutes);
            return static_cast<double> (loadAveArray[0]) * (1.0 - distFrom1 / 4) + static_cast<double> (loadAveArray[1]) * (1.0 - distFrom5 / 4);
        }
        else if (backNMinutes <= 15) {
            double distFrom5  = (backNMinutes - 5);
            double distFrom15 = (15.0 - backNMinutes);
            return static_cast<double> (loadAveArray[1]) * (1.0 - distFrom5 / 10) + static_cast<double> (loadAveArray[2]) * (1.0 - distFrom15 / 10);
        }
        else {
            return static_cast<double> (loadAveArray[2]);
        }
    }
}
#endif

#if qStroika_Platform_Linux
namespace {
    struct POSIXSysTimeCaptureContext_ {
        double user;
        double nice;
        double system;
        double idle;
        double iowait;
        double irq;
        double softirq;
        double steal;
        double guest;
        double guest_nice;
    };

    struct _Context : SystemPerformance::Support::Context {
        // The system's times the next capture's rates are averaged from, and when they were read. A capture sooner than
        // fMinimumAveragingInterval after them gives no rates, and leaves them: else captures that close together would never give any
        struct Baseline {
            POSIXSysTimeCaptureContext_ fTimes;
            Time::TimePointSeconds      fAt;
        };
        optional<Baseline> fBaseline;
    };

    struct InstrumentRep_Linux_ : InstrumentRepBase_<_Context> {

        using InstrumentRepBase_<_Context>::InstrumentRepBase_;

        /*
         *  /proc/stat
         *      EXAMPLE:
         *          lewis@LewisLinuxDevVM2:~$ cat /proc/stat
         *          cpu  361378 1170 50632 2812384 5609 3 2684 0 0 0
         *          cpu0 202907 894 27261 1382587 3014 3 2672 0 0 0
         *          cpu1 158471 276 23371 1429797 2595 0 12 0 0 0
         *
         *  From http://man7.org/linux/man-pages/man5/proc.5.html
         *
         *        kernel/system statistics.  Varies with architecture.  Common
         *         entries include:
         *
         *         cpu  3357 0 4313 1362393
         *              The amount of time, measured in units of USER_HZ
         *              (1/100ths of a second on most architectures, use
         *              sysconf(_SC_CLK_TCK) to obtain the right value), that
         *              the system spent in various states:
         *
         *              user   (1) Time spent in user mode.
         *
         *              nice   (2) Time spent in user mode with low priority
         *                       (nice).
         *
         *              system (3) Time spent in system mode.
         *
         *              idle   (4) Time spent in the idle task.  This value
         *                       should be USER_HZ times the second entry in the
         *                       /proc/uptime pseudo-file.
         *
         *              iowait (since Linux 2.5.41)
         *                   (5) Time waiting for I/O to complete.
         *
         *              irq (since Linux 2.6.0-test4)
         *                   (6) Time servicing interrupts.
         *
         *              softirq (since Linux 2.6.0-test4)
         *                       (7) Time servicing softirqs.
         *
         *              steal (since Linux 2.6.11)
         *                            (8) Stolen time, which is the time spent in
         *                           other operating systems when running in a
         *                           virtualized environment
         *
         *              guest (since Linux 2.6.24)
         *                            (9) Time spent running a virtual CPU for guest
         *                            operating systems under the control of the Linux
         *                           kernel.
         *
         *              guest_nice (since Linux 2.6.33)
         *                            (10) Time spent running a niced guest (virtual
         *                            CPU for guest operating systems under the
         *                             control of the Linux kernel).
         *
         */
        static POSIXSysTimeCaptureContext_ GetSysTimes_ ()
        {
            POSIXSysTimeCaptureContext_                            result{};
            DataExchange::Variant::CharacterDelimitedLines::Reader reader{
                {.fColumnDelimiters = {' ', '\t'}, .fMergeDelimiters = true, .fQuoteCharacter = nullopt, .fMultiPass = false}};
            static const filesystem::path kFileName_{"/proc/stat"sv};
            // Note - /procfs files always unseekable
            for (const Sequence<String>& line :
                 reader.ReadMatrix (IO::FileSystem::FileInputStream::New (kFileName_, IO::FileSystem::FileInputStream::eNotSeekable))) {
                if constexpr (USE_NOISY_TRACE_IN_THIS_MODULE_) {
                    DbgTrace ("in Instruments::CPU::capture_GetSysTimes_ linesize={}, line[0]={}"_f, line.size (), line.empty () ? ""_k : line[0]);
                }
                size_t sz = line.size ();
                if (sz >= 5 and line[0] == "cpu"sv) {
                    result.user   = Number::ParseQuietly<double> (line[1]).value_or (NAN);
                    result.nice   = Number::ParseQuietly<double> (line[2]).value_or (NAN);
                    result.system = Number::ParseQuietly<double> (line[3]).value_or (NAN);
                    result.idle   = Number::ParseQuietly<double> (line[4]).value_or (NAN);
                    if (sz >= 6) {
                        result.iowait = Number::ParseQuietly<double> (line[5]).value_or (NAN);
                    }
                    if (sz >= 7) {
                        result.irq = Number::ParseQuietly<double> (line[6]).value_or (NAN);
                    }
                    if (sz >= 8) {
                        result.softirq = Number::ParseQuietly<double> (line[7]).value_or (NAN);
                    }
                    if (sz >= 9) {
                        result.steal = Number::ParseQuietly<double> (line[8]).value_or (NAN);
                    }
                    break; // once found no need to read the rest...
                }
            }
            return result;
        }
        struct CPUUsageTimes_ {
            double fProcessCPUUsage;
            double fTotalCPUUsage;
        };
        nonvirtual Info _InternalCapture ()
        {
            Info result;
            // the CPU usage between the system's times at baseline and at newVal
            auto getCPUTime = [] (const POSIXSysTimeCaptureContext_& baseline, const POSIXSysTimeCaptureContext_& newVal) -> optional<CPUUsageTimes_> {
                // from http://stackoverflow.com/questions/23367857/accurate-calculation-of-cpu-usage-given-in-percentage-in-linux
                //      Idle=idle+iowait
                //      NonIdle=user+nice+system+irq+softirq+steal
                //      Total=Idle+NonIdle # first line of file for all cpus
                double idleTime = 0;
                idleTime += (newVal.idle - baseline.idle);
                idleTime += (newVal.iowait - baseline.iowait);

                double processNonIdleTime = 0;
                processNonIdleTime += (newVal.user - baseline.user);
                processNonIdleTime += (newVal.nice - baseline.nice);
                processNonIdleTime += (newVal.system - baseline.system);

                double nonIdleTime = processNonIdleTime;
                nonIdleTime += (newVal.irq - baseline.irq);
                nonIdleTime += (newVal.softirq - baseline.softirq);

                double totalTime = idleTime + nonIdleTime;
                if (totalTime <= 0) {
                    return nullopt; // no time counted between them
                }
                double totalProcessCPUUsage = processNonIdleTime / totalTime;
                double totalCPUUsage        = nonIdleTime / totalTime;
                return CPUUsageTimes_{totalProcessCPUUsage, totalCPUUsage};
            };
            POSIXSysTimeCaptureContext_       times       = GetSysTimes_ ();
            Synchronized<_Context>::WriteLock contextLock = _fContext->rwget (); // this capture's results, recorded together
            _Context&                         context     = contextLock.rwref ();
            // read holding the lock: so no other copy's capture records a later time in the context between them
            Time::TimePointSeconds now = Time::GetTickCount ();
#if qStroika_Frameworks_SystemPerformance_CPU_SupportLoadAverage
            {
                double loadAve[3];
                int    lr = ::getloadavg (loadAve, std::size (loadAve));
                if (lr == 3) {
                    result.fLoadAverage = Info::LoadAverage{loadAve[0], loadAve[1], loadAve[2]};
                    result.fRunQLength  = EstimateRunQFromLoadAveArray_ ((now - _GetCaptureContextTime (context)).count (), loadAve);
                    Memory::AccumulateIf<double> (&result.fRunQLength, Common::GetNumberOfLogicalCPUCores (),
                                                  std::divides{}); // fRunQLength counts length normalized 0..1 with 1 menaing ALL CPU CORES
                }
                else {
                    DbgTrace ("getloadave failed - with result = {}"_f, lr);
                }
            }
#endif
            // the rates are averaged since the baseline - if that was at least fMinimumAveragingInterval ago
            const _Context::Baseline* was =
                context.fBaseline and now - context.fBaseline->fAt >= _fOptions.fMinimumAveragingInterval ? &*context.fBaseline : nullptr;
            if (was != nullptr) {
                if (optional<CPUUsageTimes_> tmp = getCPUTime (was->fTimes, times)) {
                    unsigned int nLogicalCores   = Common::GetNumberOfLogicalCPUCores ();
                    result.fTotalProcessCPUUsage = tmp->fProcessCPUUsage * nLogicalCores;
                    result.fTotalCPUUsage        = tmp->fTotalCPUUsage * nLogicalCores;
                    result.fTotalLogicalCores    = nLogicalCores;
                }
            }
            if (was != nullptr or not context.fBaseline) {
                context.fBaseline = _Context::Baseline{times, now};
            }
            _NoteCompletedCapture (context);
            return result;
        }
    };
}
#endif

#if qStroika_Platform_Windows
namespace {
    struct WinSysTimeCaptureContext_ {
        double IdleTime;
        double KernelTime;
        double UserTime;
    };
    struct _Context : SystemPerformance::Support::Context {
        // The system's times the next capture's rates are averaged from, and when they were read. A capture sooner than
        // fMinimumAveragingInterval after them gives no rates, and leaves them: else captures that close together would never give any
        struct Baseline {
            WinSysTimeCaptureContext_ fTimes;
            Time::TimePointSeconds    fAt;
        };
        optional<Baseline> fBaseline;
#if qUseWMICollectionSupport_
        WMICollector fSystemWMICollector_{"System"sv, {kInstanceName_}, {kProcessorQueueLength_}};
#endif
    };

    struct InstrumentRep_Windows_ : InstrumentRepBase_<_Context> {

        using InstrumentRepBase_<_Context>::InstrumentRepBase_;

        nonvirtual Info _InternalCapture ()
        {
            Info result;
#if qUseWMICollectionSupport_
            _fContext->rwget ()->fSystemWMICollector_.Collect ();
            Memory::CopyToIf (&result.fRunQLength, _fContext->rwget ()->fSystemWMICollector_.PeekCurrentValue (kInstanceName_, kProcessorQueueLength_));
            // "if a computer has multiple processors, you need to divide this value by the number of processors servicing the workload"
            Memory::AccumulateIf<double> (&result.fRunQLength, Common::GetNumberOfLogicalCPUCores (), std::divides{}); // both normalized so '1' means all logical cores
#endif
            auto getSysTimes = [] () -> WinSysTimeCaptureContext_ {
                auto getAsSeconds = [] (const ::FILETIME& ft) {
                    ::ULARGE_INTEGER ui;
                    ui.LowPart  = ft.dwLowDateTime;
                    ui.HighPart = ft.dwHighDateTime;
                    return static_cast<double> (ui.QuadPart) / 10000000; // convert from 100-nanosecond units
                };
                ::FILETIME curIdleTime_{};
                ::FILETIME curKernelTime_{};
                ::FILETIME curUserTime_{};
                Verify (::GetSystemTimes (&curIdleTime_, &curKernelTime_, &curUserTime_));
                return WinSysTimeCaptureContext_{getAsSeconds (curIdleTime_), getAsSeconds (curKernelTime_), getAsSeconds (curUserTime_)};
            };
            // the CPU usage between the system's times at baseline and at newVal
            auto getCPUTime = [] (const WinSysTimeCaptureContext_& baseline, const WinSysTimeCaptureContext_& newVal) -> optional<double> {
                double idleTimeOverInterval   = newVal.IdleTime - baseline.IdleTime;
                double kernelTimeOverInterval = newVal.KernelTime - baseline.KernelTime;
                double userTimeOverInterval   = newVal.UserTime - baseline.UserTime;
                /*
                 *  This logic seems queer (sys = kern + user, and why doesnt denominator include idletime?), but is cribbed from
                 *      http://en.literateprograms.org/CPU_usage_%28C,_Windows_XP%29
                 *      http://www.codeproject.com/Articles/9113/Get-CPU-Usage-with-GetSystemTimes
                 *  Must be that idle time is somehow INCLUDED in either kernel or user time.
                 */
                double sys = kernelTimeOverInterval + userTimeOverInterval;
                if (sys <= 0) {
                    return nullopt; // no time counted between them
                }
                double cpu = 1 - idleTimeOverInterval / sys;
                return cpu * Common::GetNumberOfLogicalCPUCores ();
            };
            WinSysTimeCaptureContext_         times       = getSysTimes ();
            Time::TimePointSeconds            now         = Time::GetTickCount ();
            Synchronized<_Context>::WriteLock contextLock = _fContext->rwget (); // this capture's results, recorded together
            _Context&                         context     = contextLock.rwref ();
            // the rates are averaged since the baseline - if that was at least fMinimumAveragingInterval ago
            const _Context::Baseline* was =
                context.fBaseline and now - context.fBaseline->fAt >= _fOptions.fMinimumAveragingInterval ? &*context.fBaseline : nullptr;
            if (was != nullptr) {
                result.fTotalCPUUsage = getCPUTime (was->fTimes, times);
            }
            result.fTotalProcessCPUUsage = result.fTotalCPUUsage; // @todo fix - WMI - remove irq time etc from above? Or add into above if missing (See counter PRocessor/% Interrupt time) - not from System - but Processor - so new collector object
            result.fTotalLogicalCores = Common::GetNumberOfLogicalCPUCores ();
            if (was != nullptr or not context.fBaseline) {
                context.fBaseline = _Context::Baseline{times, now};
            }
            _NoteCompletedCapture (context);
            return result;
        }
    };
}
#endif

namespace {
    const MeasurementType kCPUMeasurment_ = MeasurementType{"CPU-Usage"sv};
}

namespace {
    struct CPUInstrumentRep_
#if qStroika_Platform_Linux
        : InstrumentRep_Linux_
#elif qStroika_Platform_Windows
        : InstrumentRep_Windows_
#else
        : InstrumentRepBase_<SystemPerformance::Support::Context>
#endif
    {
#if qStroika_Platform_Linux
        using inherited = InstrumentRep_Linux_;
#elif qStroika_Platform_Windows
        using inherited = InstrumentRep_Windows_;
#else
        using inherited = InstrumentRepBase_<SystemPerformance::Support::Context>;
#endif
        CPUInstrumentRep_ (const Options& options, const shared_ptr<_SynchronizedContext>& context = Memory::MakeSharedPtr<_SynchronizedContext> ())
            : inherited{options, context}
        {
            Require (_fOptions.fMinimumAveragingInterval > 0s);
        }
        virtual MeasurementSet Capture () override
        {
            Debug::TraceContextBumper ctx{"SystemPerformance::Instrument...CPU...CPUInstrumentRep_::Capture ()"};
            MeasurementSet            results;
            results.fMeasurements.Add (Measurement{
                kCPUMeasurment_, Instruments::CPU::Instrument::kObjectVariantMapper.FromObject (Capture_Raw (&results.fMeasuredAt))});
            return results;
        }
        nonvirtual Info Capture_Raw (Range<TimePointSeconds>* outMeasuredAt)
        {
            return Do_Capture_Raw<Info> ([this] () { return _InternalCapture (); }, outMeasuredAt);
        }
        virtual unique_ptr<IRep> Clone () const override
        {
            return make_unique<CPUInstrumentRep_> (_fOptions, _fContext);
        }
        nonvirtual Info _InternalCapture ()
        {
            AssertExternallySynchronizedChecker::WriteContext declareContext{*this};
#if USE_NOISY_TRACE_IN_THIS_MODULE_
            Debug::TraceContextBumper ctx{"Instruments::CPU::{}CPUInstrumentRep_::_InternalCapture"};
#endif
#if qStroika_Platform_Linux or qStroika_Platform_Windows
            Info result = inherited::_InternalCapture ();
#else
            Info result;
#endif
            return result;
        }
    };
}

/*
 ********************************************************************************
 ************************ Instruments::CPU::Instrument **************************
 ********************************************************************************
 */

const ObjectVariantMapper Instruments::CPU::Instrument::kObjectVariantMapper = [] () -> ObjectVariantMapper {
    ObjectVariantMapper mapper;
#if qStroika_Frameworks_SystemPerformance_CPU_SupportLoadAverage
    mapper.AddClass<Info::LoadAverage> ({
        {"1-minute"_k, &Info::LoadAverage::f1MinuteAve},
        {"5-minute"_k, &Info::LoadAverage::f5MinuteAve},
        {"15-minute"_k, &Info::LoadAverage::f15MinuteAve},
    });
    mapper.AddCommonType<optional<Info::LoadAverage>> ();
#endif
    mapper.AddClass<Info> ({
#if qStroika_Frameworks_SystemPerformance_CPU_SupportLoadAverage
        {"Load-Average"_k, &Info::fLoadAverage},
#endif
        {"Total-Logical-Cores"_k, &Info::fTotalLogicalCores},
        {"Total-Process-CPU-Usage"_k, &Info::fTotalProcessCPUUsage},
        {"Total-CPU-Usage"_k, &Info::fTotalCPUUsage},
        {"Run-Q-Length"_k, &Info::fRunQLength},
    });
    return mapper;
}();

Instruments::CPU::Instrument::Instrument (const Options& options)
    : SystemPerformance::Instrument{InstrumentNameType{"CPU"_k},
                                    make_unique<CPUInstrumentRep_> (options),
                                    {kCPUMeasurment_},
                                    {KeyValuePair<type_index, MeasurementType>{typeid (Info), kCPUMeasurment_}},
                                    kObjectVariantMapper}
{
}

/*
 ********************************************************************************
 ********* SystemPerformance::Instrument::CaptureOneMeasurement *****************
 ********************************************************************************
 */

template <>
Instruments::CPU::Info SystemPerformance::Instrument::CaptureOneMeasurement (Range<TimePointSeconds>* outMeasuredAt)
{
    Debug::TraceContextBumper ctx{"SystemPerformance::Instrument::CaptureOneMeasurement<CPU::Info>"};
    CPUInstrumentRep_*        myCap = dynamic_cast<CPUInstrumentRep_*> (fCaptureRep_.get ());
    AssertNotNull (myCap);
    return myCap->Capture_Raw (outMeasuredAt);
}
