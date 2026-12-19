/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#ifndef _Stroika_Framework_SystemPerformance_Capturer_h_
#define _Stroika_Framework_SystemPerformance_Capturer_h_ 1

#include "Stroika/Frameworks/StroikaPreComp.h"

#include "Stroika/Foundation/Common/Property.h"
#include "Stroika/Foundation/Containers/Collection.h"
#include "Stroika/Foundation/Containers/Set.h"
#include "Stroika/Foundation/Execution/CallbackRegistry.h"
#include "Stroika/Foundation/Execution/Synchronized.h"
#include "Stroika/Foundation/Execution/ThreadPool.h"
#include "Stroika/Foundation/Execution/WaitableEvent.h"
#include "Stroika/Foundation/Time/Duration.h"

#include "Stroika/Frameworks/SystemPerformance/CaptureSet.h"
#include "Stroika/Frameworks/SystemPerformance/Measurement.h"

/*
 * TODO:
 *      @todo   Somehow make captrueset comparable, so that we can use it as a KEY with mreasumrnes
 *              and then store latest for each captureset.
 *
 *              Then combine into one massive measuremnets list fMeasurmentsMapping.Values() (once
 *              we have impelemtend values() on mapping).
 *
 *      @todo   make it optional storing the most recent measurement set.
 *
 *      @todo   Use threadpool CORRECTLY!. Maybe push ALL measurements into
 *              threadpool at just the right time, and then paralell process as much as the threadpool size allows.
 *              That seems the best appraoch! Default to theadpool size of one! One recurring task in threadpool
 *              would be to re-schedule rest of measurements...
 */

namespace Stroika::Frameworks::SystemPerformance {

    using namespace Stroika::Foundation;
    using Characters::String;
    using Containers::Collection;
    using Containers::Set;
    using Time::Duration;

    /**
     *  A Capturer is a utility you MAY wish to use the the SystemPerformance framework. It provides some
     *  fairly handy default mechanisms to manage (possibly multiple) CaptureSets, and either store the last result
     *  for each, or to run callbacks on those results.
     *
     *  This also runs its capturing on a (single) background thread (so that captures / averages are over a consistent time interval). 
     *  This has implications for how much its able to keep up with and maintain all the measurements in question.
     *
     *  Note - there is no reason you cannot use the rest of the SystemPerformance framework without this class,
     *  if its pattern doesn't meet your needs.
     * 
     *  \pre  Debug::AppearsDuringMainLifetime() at all points during the Capturer lifetime since it owns threads.
     *
     *  \pre  not destroyed from one of its own measurements callbacks (AddMeasurementsCallback): they run on its capturing thread,
     *        which destroying it aborts, then waits for - and a thread never waits for itself (Thread asserts it).
     *
     *  \par Example Usage
     *      This example shows using capturer with callbacks, and raw mode - treating the measurements as 'untyped'
     *      VariantValue objects.
     * 
     *      \code
     *          Capturer capturer;
     *          {
     *              CaptureSet cs;
     *              cs.runPeriod = 15s;
     *              for (Instrument i : SystemPerformance::GetAllInstruments ()) {
     *                  cs.AddInstrument (i);
     *              }
     *              capturer.AddCaptureSet (cs);
     *          }
     *          capturer.AddMeasurementsCallback ([oneLineMode] (MeasurementSet ms) {
     *              cout << "    Measured-At: " << ms.fMeasuredAt.ToString () << endl;
     *              for (Measurement mi : ms.fMeasurements) {
     *                  cout << "    " << mi.fType.GetPrintName () << ": " << Serialize_ (mi.fValue, oneLineMode) << endl;
     *              }
     *          });
     *          // run til timeout and then fall out...
     *          IgnoreExceptionsForCall (Execution::WaitableEvent{}.Wait (runFor));
     *      \endcode
     * 
     *  \par Example Usage
     *      This example shows using capturer, running in the background at regular time intervals, and allows callers to capture bits
     *      of performance status (like to report in web service) - just reporting the latest captured data as of when called.
     * 
     *      \code
     *          struct MyCapturer_ : Capturer {
     *          public:
     *              Instruments::CPU::Instrument     fCPUInstrument;
     *              Instruments::Process::Instrument fProcessInstrument;
     *              MyCapturer_ ()
     *                  : fProcessInstrument{Instruments::Process::Options{
     *                      .fRestrictToPIDs           = Set<pid_t>{Execution::GetCurrentProcessID ()},
     *                  }}
     *              {
     *                  AddCaptureSet (CaptureSet{30s, {fCPUInstrument, fProcessInstrument}});
     *              }
     *          };
     * 
     *          MyCapturer_ capturer;  // capturer internally synrchonized so no need for extra sync...; must must respect Require (Debug::AppearsDuringMainLifetime ());
     *
     *          // Now do from any thread as often as desired, reporting latest data:
     *          auto     measurements = capturer.GetMostRecentMeasurements (); // capture results on a regular cadence with MyCapturer, and just report the latest stats
     *          DateTime now          = DateTime::Now ();
     *          optional<double> runQLength;
     *          optional<double> totalCPUUsage;
     *          if (auto om = capturer.fCPUInstrument.MeasurementAs<Instruments::CPU::Info> (measurements)) {
     *              runQLength    = om->fRunQLength;
     *              totalCPUUsage = om->fTotalCPUUsage;
     *          }
     *          optional<Duration> processUptime;
     *          optional<double>   averageCPUTimeUsed;
     *          optional<uint64_t> workingOrResidentSetSize;
     *          optional<double>   combinedIORate;
     *          if (auto om = capturer.fProcessInstrument.MeasurementAs<Instruments::Process::Info> (measurements)) {
     *              Assert (om->size () == 1);
     *              Instruments::Process::ProcessType thisProcess = (*om)[Execution::GetCurrentProcessID ()];
     *              if (auto o = thisProcess.fProcessStartedAt) {
     *                  processUptime = now - *o;
     *              }
     *              averageCPUTimeUsed       = thisProcess.fAverageCPUTimeUsed;
     *              workingOrResidentSetSize = Memory::NullCoalesce (thisProcess.fWorkingSetSize, thisProcess.fResidentMemorySize);
     *              combinedIORate           = thisProcess.fCombinedIOWriteRate;
     *          }
     *      \endcode
     *
     *  \note   \em Thread-Safety   <a href="Thread-Safety.md#Internally-Synchronized-Thread-Safety">Internally-Synchronized-Thread-Safety</a>
     */
    class Capturer {
        Stroika_PropertyOwner (Capturer);

    public:
        /**
         *  Note - if the constructor is called with explicit capture-sets, then these are run once before the constructor returns
         *  (so the caller can read current value)
         */
        Capturer ();
        Capturer (const CaptureSet& cs);
        Capturer (const Capturer&) = delete;

    public:
        nonvirtual Capturer& operator= (const Capturer&) = delete;

    public:
        /**
         *  Read this anytime (for example if you don't want to bother with callbacks or if
         *  some other process needs to query the latest values from the instrument measurers.
         */
        Stroika_ReadOnlyProperty (MeasurementSet, mostRecentMeasurements, GetMostRecentMeasurements_);

    public:
        // DEPRECATED - kept only so code written for older Stroika versions keeps compiling
        [[deprecated ("Since Stroika v3.0d26 use mostRecentMeasurements")]] decltype (mostRecentMeasurements)& pMostRecentMeasurements{mostRecentMeasurements};

    public:
        /**
         */
        using NewMeasurementsCallbackType = function<void (const MeasurementSet&)>;

    public:
        /**
         *  \brief Names a callback AddMeasurementsCallback added, for RemoveMeasurementsCallback.
         */
        using MeasurementsCallbackID = Execution::CallbackRegistry<void (const MeasurementSet&)>::ID;

    public:
        /**
         *  \brief Call cb with each MeasurementSet captured from now on - on the capturing thread (and, for the first capture of
         *         a set AddCaptureSet adds, on its caller's), so cb must be thread-safe. An exception from it is logged (DbgTrace)
         *         and ignored: the other callbacks still get the measurements, and the capturing goes on. Never waits for a
         *         running callback.
         */
        nonvirtual MeasurementsCallbackID AddMeasurementsCallback (const NewMeasurementsCallbackType& cb);

    public:
        /**
         *  \brief Once this returns, that callback is not running, and is never called again - except that, called from within it,
         *         the call already under way finishes. So it waits for that callback, running on another thread: do not call it
         *         holding a lock that callback takes. Removing one not added (or already removed) does nothing.
         */
        nonvirtual void RemoveMeasurementsCallback (MeasurementsCallbackID cb);

    public:
        /**
         *  Setting it replaces every capture set; each is first run a runPeriod later.
         *
         *  \note any change to the capture sets starts every one's schedule over.
         */
        Stroika_Property (Collection<CaptureSet>, captureSets, GetCaptureSets_, SetCaptureSets_);

    public:
        /**
         *  Runs cs once (on this thread) before it returns, then each runPeriod after that.
         *
         *  \note any change to the capture sets starts every one's schedule over.
         */
        nonvirtual void AddCaptureSet (const CaptureSet& cs);

    private:
        nonvirtual MeasurementSet GetMostRecentMeasurements_ () const;
        nonvirtual Collection<CaptureSet> GetCaptureSets_ () const;
        nonvirtual void                   SetCaptureSets_ (const Collection<CaptureSet>& newCaptureSets);

    private:
        // starts the capturing thread unless it is running; called holding fCaptureSets_'s lock
        nonvirtual void StartRunner_ ();

    private:
        nonvirtual void Runner_ ();

    private:
        nonvirtual void RunnerOnce_ (const CaptureSet& cs);

    private:
        // FOR NOW - just assign/overwrite the latest measurement set, and call
        // callbacks as needed
        nonvirtual void UpdateMeasurementSet_ (const MeasurementSet& ms);

    private:
        Execution::Synchronized<Collection<CaptureSet>> fCaptureSets_;
        Execution::WaitableEvent fCaptureSetsChanged_; // set with each change to fCaptureSets_, so the capturing thread re-reads them at once
        Execution::CallbackRegistry<void (const MeasurementSet&)> fCallbacks_;
        Execution::Synchronized<MeasurementSet>                   fCurrentMeasurementSet_;
        Execution::ThreadPool fThreadPool_{Execution::ThreadPool::Options{.fThreadCount = 0, .fThreadPoolName = "SystemPerformanceCapturer"}}; // Subtle - construct last so auto-destructed first (shuts down threads)
    };

}

/*
 ********************************************************************************
 ***************************** Implementation Details ***************************
 ********************************************************************************
 */
#include "Capturer.inl"

#endif /*_Stroika_Framework_SystemPerformance_Capturer_h_*/
