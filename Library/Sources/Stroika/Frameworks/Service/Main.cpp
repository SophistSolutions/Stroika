/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#include "Stroika/Frameworks/StroikaPreComp.h"

#include <algorithm>
#include <cstdlib>
#include <fstream>
#include <sstream>

#if qStroika_Platform_POSIX
#include <fcntl.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>
#endif

#if qStroika_Platform_Windows
#include "Stroika/Foundation/Execution/Platform/Windows/Exception.h"
#endif

#include "Stroika/Foundation/Characters/Format.h"
#include "Stroika/Foundation/Characters/Number.h"
#include "Stroika/Foundation/Characters/SDKString.h"
#include "Stroika/Foundation/Characters/ToString.h"
#include "Stroika/Foundation/Containers/Common.h"
#include "Stroika/Foundation/Debug/Assertions.h"
#include "Stroika/Foundation/Debug/Trace.h"
#include "Stroika/Foundation/Execution/CommandLine.h"
#include "Stroika/Foundation/Execution/Exceptions.h"
#include "Stroika/Foundation/Execution/Finally.h"
#include "Stroika/Foundation/Execution/Module.h"
#include "Stroika/Foundation/Execution/OperationNotSupportedException.h"
#include "Stroika/Foundation/Execution/Process.h"
#include "Stroika/Foundation/Execution/ProcessRunner.h"
#include "Stroika/Foundation/Execution/SignalHandlers.h"
#include "Stroika/Foundation/Execution/Sleep.h"
#include "Stroika/Foundation/Execution/Synchronized.h"
#include "Stroika/Foundation/Execution/Throw.h"
#include "Stroika/Foundation/Execution/Timeout.h"
#include "Stroika/Foundation/IO/FileSystem/WellKnownLocations.h"
#include "Stroika/Foundation/Memory/BlockAllocated.h"
#include "Stroika/Foundation/Streams/iostream/FStreamSupport.h"

#include "Main.h"

using namespace Stroika::Foundation;
using namespace Stroika::Foundation::Characters;
using namespace Stroika::Foundation::Containers;
using namespace Stroika::Foundation::Execution;
using namespace Stroika::Foundation::Memory;

using namespace Stroika::Frameworks;
using namespace Stroika::Frameworks::Service;

// Set to 1 to turn on aggressive noisy DbgTrace in this module
#define USE_NOISY_TRACE_IN_THIS_MODULE_ 0

namespace {
    // safe to declare here because we cannot start the threads before main...
    const String kServiceRunThreadName_ = "Service 'Run' thread"sv;

    /*
     *  A signal asking the service to stop - SIGINT or SIGTERM; on Windows Ctrl+C's SIGINT or Ctrl+Break's SIGBREAK. The first
     *  aborts the MainLoop's thread, so it unwinds. Another from the keyboard - not SIGTERM - ends the process at once, as the
     *  signal does by default (@see Main, "Stopping and reloading").
     */
    void OnStopSignal_ (SignalID signum, atomic<bool>* stopRequested, const Thread::Ptr& runThread)
    {
        if (not stopRequested->exchange (true)) {
            if (runThread != nullptr) {
                runThread.Abort ();
            }
        }
        else if (signum != SIGTERM) {
            DbgTrace ("{} again, so ending the process at once"_f, SignalToName (signum));
            SignalHandlerRegistry::sThe.SetSignalHandlers (signum); // none: the signal's default action, ending the process
#if qStroika_Platform_POSIX
            (void)::kill (::getpid (), signum); // to the process: raise would send it to this thread alone, which may block it
#else
            (void)::raise (signum);
#endif
        }
    }

    const Mapping<CommandLine::Option, Main::CommandArgs::MajorOperation>& Map2Major_ ()
    {
        using MajorOperation = Main::CommandArgs::MajorOperation;
        using CommandOptions = Main::CommandOptions;
        static const Mapping<CommandLine::Option, MajorOperation> kMap2Major_{
            {CommandOptions::kInstall, MajorOperation::eInstall},
            {CommandOptions::kUnInstall, MajorOperation::eUnInstall},
            {CommandOptions::kRunAsService, MajorOperation::eRunServiceMain},
            {CommandOptions::kRunDirectly, MajorOperation::eRunDirectly},
            {CommandOptions::kStart, MajorOperation::eStart},
            {CommandOptions::kStop, MajorOperation::eStop},
            {CommandOptions::kForcedStop, MajorOperation::eForcedStop},
            {CommandOptions::kRestart, MajorOperation::eRestart},
            {CommandOptions::kForcedRestart, MajorOperation::eForcedRestart},
            {CommandOptions::kReloadConfiguration, MajorOperation::eReloadConfiguration},
            {CommandOptions::kPause, MajorOperation::ePause},
            {CommandOptions::kContinue, MajorOperation::eContinue},
        };
        return kMap2Major_;
    }
}

/*
 ********************************************************************************
 *********************** Service::Main::CommandArgs *****************************
 ********************************************************************************
 */

Main::CommandArgs::CommandArgs (const CommandLine::OptionValues& args)
{
    Iterable<CommandLine::Option> allMajorsSet = Map2Major_ ().Keys ().Where ([&] (const CommandLine::Option& o) { return args.Has (o); });
    switch (allMajorsSet.size ()) {
        case 0:
            break; // current code doesn't throw here but maybe should?
        case 1:
            fMajorOperation = Map2Major_ ()[Memory::ValueOf (allMajorsSet.First ())];
            break;
        default:
            Throw (InvalidCommandLineArgument{"Only one major command-line option can be specified at a time"sv});
    }
    if (optional<String> runFor = args.GetArgument (CommandOptions::kRunFor)) {
        double seconds = *args.GetArgument<double> (CommandOptions::kRunFor); // throws InvalidCommandLineArgument if not a number
        if (not(seconds >= 0)) {                                              // also catches nan, which Number::Parse reads
            Throw (InvalidCommandLineArgument{"Command line argument {}: \"{}\" is not a number of seconds, 0 or more"_f(
                                                  CommandOptions::kRunFor.GetArgumentDescription (), *runFor),
                                              *runFor});
        }
        fRunFor = Time::Duration{seconds};
    }
}

DISABLE_COMPILER_MSC_WARNING_START (4996);
DISABLE_COMPILER_GCC_WARNING_START ("GCC diagnostic ignored \"-Wdeprecated-declarations\"");
DISABLE_COMPILER_CLANG_WARNING_START ("clang diagnostic ignored \"-Wdeprecated-declarations\"");
Main::CommandArgs::CommandArgs (const CommandLine& cmdLine)
{
    Iterable<CommandLine::Option> allMajorsSet = Map2Major_ ().Keys ().Where ([&] (CommandLine::Option o) { return cmdLine.Has (o); });
    switch (allMajorsSet.size ()) {
        case 0:
            break; // current code doesn't throw here but maybe should?
        case 1:
            fMajorOperation = Map2Major_ ()[Memory::ValueOf (allMajorsSet.First ())];
            break;
        default:
            Throw (InvalidCommandLineArgument{"Only one major command-line option can be specified at a time"sv});
    }
    if (auto o = cmdLine.GetArgument (CommandOptions::kRunFor)) {
        fRunFor = Time::Duration{Number::ParseQuietly<Time::DurationSeconds::rep> (*o).value_or (NAN)};
    }
}
DISABLE_COMPILER_MSC_WARNING_END (4996);
DISABLE_COMPILER_GCC_WARNING_END ("GCC diagnostic ignored \"-Wdeprecated-declarations\"");
DISABLE_COMPILER_CLANG_WARNING_END ("clang diagnostic ignored \"-Wdeprecated-declarations\"");

/*
 ********************************************************************************
 ******************* Service::Main::IApplicationRep *****************************
 ********************************************************************************
 */

bool Main::IApplicationRep::HandleCommandLineArgument (const String& /*s*/)
{
    return false;
}

void Main::IApplicationRep::OnReReadConfigurationRequest ()
{
    //  fMustReReadConfig = true;
}

String Main::IApplicationRep::GetServiceStatusMessage () const
{
    return String{};
}

/*
 ********************************************************************************
 ********************* Main::IServiceIntegrationRep *****************************
 ********************************************************************************
 */

bool Main::IServiceIntegrationRep::HandleCommandLineArgument (const String& s)
{
    return _GetAttachedAppRep ()->HandleCommandLineArgument (s);
}

/*
 ********************************************************************************
 ********************************* Service::Main ********************************
 ********************************************************************************
 */

shared_ptr<Main::IServiceIntegrationRep> Main::mkDefaultServiceIntegrationRep ()
{
#if qStroika_Platform_POSIX
    return MakeSharedPtr<BasicUNIXServiceImpl> ();
#elif qStroika_Platform_Windows
    return MakeSharedPtr<WindowsService> ();
#else
    return MakeSharedPtr<RunNoFrillsService> ();
#endif
}

Main::Main (const shared_ptr<IApplicationRep>& rep, const shared_ptr<IServiceIntegrationRep>& serviceIntegrationRep)
    : fServiceRep_{serviceIntegrationRep}
{
    RequireNotNull (rep);
    RequireNotNull (serviceIntegrationRep);
    SignalHandlerRegistry::SafeSignalsManager::AssertEstablished (); // its stop and reload handlers run on its thread
    serviceIntegrationRep->_Attach (rep);
}

Main::~Main ()
{
    fServiceRep_->_Attach (nullptr);
}

void Main::Run (const CommandArgs& args, const Streams::OutputStream::Ptr<Character>& out)
{
    for (const String& i : args.fUnusedArguments) {
        fServiceRep_->HandleCommandLineArgument (i);
    }
    if (not args.fMajorOperation.has_value ()) {
        Throw (InvalidCommandLineArgument{"No recognized operation"sv});
    }
    switch (*args.fMajorOperation) {
        case CommandArgs::MajorOperation::eInstall: {
            if (out != nullptr) {
                out.Write ("Installing..."sv);
            }
            Install ();
            if (out != nullptr) {
                out.Write ("done\n"sv);
            }
        } break;
        case CommandArgs::MajorOperation::eUnInstall: {
            if (out != nullptr) {
                out.Write ("UnInstalling..."sv);
            }
            UnInstall ();
            if (out != nullptr) {
                out.Write ("done\n"sv);
            }
        } break;
        case CommandArgs::MajorOperation::eRunServiceMain: {
            RunAsService ();
        } break;
        case CommandArgs::MajorOperation::eRunDirectly: {
            RunDirectly (args.fRunFor);
        } break;
        case CommandArgs::MajorOperation::eStart: {
            if (out != nullptr) {
                out.Write ("Starting..."sv);
            }
            constexpr Time::DurationSeconds kTimeout_{30.0s}; // a vaguely reasonable default - apps can override by handling before calling Run
            Start (kTimeout_);
            if (out != nullptr) {
                out.Write ("done\n"sv);
            }
        } break;
        case CommandArgs::MajorOperation::eStop: {
            if (out != nullptr) {
                out.Write ("Stopping..."sv);
            }
            constexpr Time::DurationSeconds kTimeout_{30.0s}; // a vaguely reasonable default - apps can override by handling before calling Run
            Stop (kTimeout_);
            if (out != nullptr) {
                out.Write ("done\n"sv);
            }
        } break;
        case CommandArgs::MajorOperation::eForcedStop: {
            AssertNotImplemented ();
            //ForcedStop ();
        } break;
        case CommandArgs::MajorOperation::eRestart: {
            if (out != nullptr) {
                out.Write ("Restarting..."sv);
            }
            constexpr Time::DurationSeconds kTimeout_{30.0}; // a vaguely reasonable default - apps can override by handling before calling Run
            Restart (kTimeout_);
            if (out != nullptr) {
                out.Write ("done\n"sv);
            }
        } break;
        case CommandArgs::MajorOperation::eForcedRestart: {
            ForcedRestart ();
        } break;
        case CommandArgs::MajorOperation::eReloadConfiguration: {
            ReReadConfiguration ();
        } break;
        case CommandArgs::MajorOperation::ePause: {
            Pause ();
        } break;
        case CommandArgs::MajorOperation::eContinue: {
            Continue ();
        } break;
        default: {
            AssertNotReached ();
        } break;
    }
}

String Main::GetServiceStatusMessage () const
{
    Debug::TraceContextBumper traceCtx{"Stroika::Frameworks::Service::Main::GetServiceStatusMessage"};
    const wchar_t             kTAB[] = L"    "; // use spaces instead of tab so formatting independent of tabstop settings
    ServiceDescription        svd    = GetServiceDescription ();
    wstringstream             tmp;
    tmp << L"Service '" << svd.fPrettyName.As<wstring> () << "'" << endl;
    switch (GetState ()) {
        case State::eStopped:
            tmp << kTAB << L"State:  " << kTAB << kTAB << kTAB << kTAB << "STOPPED" << endl;
            break;
        case State::eRunning:
            tmp << kTAB << L"State:  " << kTAB << kTAB << kTAB << kTAB << "Running" << endl;
            if (GetServiceIntegrationFeatures ().Contains (ServiceIntegrationFeatures::eGetServicePID)) {
                tmp << kTAB << L"PID:    " << kTAB << kTAB << kTAB << kTAB << GetServicePID () << endl;
            }
            break;
        case State::ePaused:
            tmp << kTAB << L"State:  " << kTAB << kTAB << kTAB << kTAB << "PAUSED" << endl;
            if (GetServiceIntegrationFeatures ().Contains (ServiceIntegrationFeatures::eGetServicePID)) {
                tmp << kTAB << L"PID:    " << kTAB << kTAB << kTAB << kTAB << GetServicePID () << endl;
            }
            break;
        default:
            AssertNotReached ();
    }
    DbgTrace ("returning status: ({})"_f, tmp.str ());
    return tmp.str ();
}

void Main::RunAsService ()
{
    Debug::TraceContextBumper traceCtx{"Stroika::Frameworks::Service::Main::RunAsService"};
    GetServiceRep_ ()._RunAsService ();
}

void Main::RunDirectly (const optional<Time::Duration>& runFor)
{
    Debug::TraceContextBumper traceCtx{"Stroika::Frameworks::Service::Main::RunDirectly"};
    GetServiceRep_ ()._RunDirectly (runFor);
}

void Main::ForcedRestart ([[maybe_unused]] Time::DurationSeconds timeout, [[maybe_unused]] Time::DurationSeconds unforcedStopTimeout)
{
    AssertNotImplemented ();
}

void Main::ReReadConfiguration ()
{
    Debug::TraceContextBumper traceCtx{"Stroika::Frameworks::Service::Main::ReReadConfiguration"};
#if qStroika_Platform_Windows
    AssertNotImplemented ();
#elif qStroika_Platform_POSIX
    [[maybe_unused]] pid_t pid = GetServicePID ();
    Assert (pid != 0); // maybe throw if non-zero???
    ThrowPOSIXErrNoIfNegative (::kill (GetServicePID (), Main::BasicUNIXServiceImpl::kSIG_ReReadConfiguration));
#else
    AssertNotImplemented ();
#endif
}

void Main::Pause ()
{
    AssertNotImplemented ();
}

void Main::Continue ()
{
    AssertNotImplemented ();
}

Main::ServiceDescription Main::GetServiceDescription () const
{
    return GetAppRep_ ().GetServiceDescription ();
}

void Main::Restart (Time::DurationSeconds timeout)
{
    Debug::TraceContextBumper ctx{"Stroika::Frameworks::Service::Main::Restart", "timeout = {}"_f, timeout};

    /////// @TODO FIX - WRONG HANDLING OF TIMEOUT
    Stop (timeout);
    Start (timeout);
#if 0
    Time::DurationSeconds endAt =   Time::GetTickCount () + timeout;
    IgnoreExceptionsForCall (Stop (timeout));
#if qStroika_Platform_POSIX
    // REALY should WAIT for server to stop and only do this it fails -
    unlink (_sAppRep->_GetPIDFileName ().AsSDKString ().c_str ());
#endif
    Start (endAt - Time::GetTickCount ());
#endif
}

/*
 ********************************************************************************
 **************** Service::Main::LoggerServiceWrapper ***************************
 ********************************************************************************
 */

Main::LoggerServiceWrapper::LoggerServiceWrapper (const shared_ptr<Main::IServiceIntegrationRep>& delegateTo)
    : fDelegateTo_{delegateTo}
{
    RequireNotNull (delegateTo);
}

void Main::LoggerServiceWrapper::_Attach (const shared_ptr<IApplicationRep>& appRep)
{
    fDelegateTo_->_Attach (appRep);
}

shared_ptr<Main::IApplicationRep> Main::LoggerServiceWrapper::_GetAttachedAppRep () const
{
    return fDelegateTo_->_GetAttachedAppRep ();
}

Set<Main::ServiceIntegrationFeatures> Main::LoggerServiceWrapper::_GetSupportedFeatures () const
{
    return fDelegateTo_->_GetSupportedFeatures ();
}

Main::State Main::LoggerServiceWrapper::_GetState () const
{
    return fDelegateTo_->_GetState ();
}

void Main::LoggerServiceWrapper::_Install ()
{
    Logger::sThe.Log (Logger::eNotice, "Installing service..."_f);
    try {
        fDelegateTo_->_Install ();
    }
    catch (...) {
        Logger::sThe.Log (Logger::eError, "Failed to install - {} - aborting..."_f, current_exception ());
        ReThrow ();
    }
}

void Main::LoggerServiceWrapper::_UnInstall ()
{
    Logger::sThe.Log (Logger::eNotice, "UnInstalling service..."_f);
    try {
        fDelegateTo_->_UnInstall ();
    }
    catch (...) {
        Logger::sThe.Log (Logger::eError, "Failed to uninstall - {} - aborting..."_f, current_exception ());
        ReThrow ();
    }
}

void Main::LoggerServiceWrapper::_RunAsService ()
{
    Logger::sThe.Log (Logger::eInfo, "Service starting..."_f); // only info level cuz inside app RunAs
    try {
        fDelegateTo_->_RunAsService ();
    }
    catch (...) {
        Logger::sThe.Log (Logger::eError, "Exception running service - {} - aborting..."_f, current_exception ());
        ReThrow ();
    }
    Logger::sThe.Log (Logger::eNotice, "Service stopped normally"_f);
}

void Main::LoggerServiceWrapper::_RunDirectly (const optional<Time::Duration>& runFor)
{
    Logger::sThe.Log (Logger::eNotice, "Service starting in Run-Direct (non service) mode."_f);
    try {
        fDelegateTo_->_RunDirectly (runFor);
    }
    catch (...) {
        Logger::sThe.Log (Logger::eError, "Exception running service in direct mode - {} - aborting..."_f, current_exception ());
        ReThrow ();
    }
    Logger::sThe.Log (Logger::eNotice, "Service stopped normally"_f);
}

void Main::LoggerServiceWrapper::_Start (Time::DurationSeconds timeout)
{
    fDelegateTo_->_Start (timeout);
}

void Main::LoggerServiceWrapper::_Stop (Time::DurationSeconds timeout)
{
    fDelegateTo_->_Stop (timeout);
}

void Main::LoggerServiceWrapper::_ForcedStop (Time::DurationSeconds timeout)
{
    fDelegateTo_->_ForcedStop (timeout);
}

pid_t Main::LoggerServiceWrapper::_GetServicePID () const
{
    return fDelegateTo_->_GetServicePID ();
}

#if qStroika_Platform_POSIX
/*
 ********************************************************************************
 ******************* Service::Main::BasicUNIXServiceImpl ************************
 ********************************************************************************
 */

Main::BasicUNIXServiceImpl::BasicUNIXServiceImpl ()
    : fOurSignalHandler_{[this] (SignalID signum) { SafeThreadSignalHandler_ (signum); }, SignalHandler::eOnSafeThread}
{
    if constexpr (USE_NOISY_TRACE_IN_THIS_MODULE_) {
        DbgTrace ("Main::BasicUNIXServiceImpl::BasicUNIXServiceImpl: this={}"_f, static_cast<const void*> (this));
    }
}

Main::BasicUNIXServiceImpl::~BasicUNIXServiceImpl ()
{
    if constexpr (USE_NOISY_TRACE_IN_THIS_MODULE_) {
        DbgTrace ("Main::BasicUNIXServiceImpl::~BasicUNIXServiceImpl: this={}"_f, static_cast<const void*> (this));
    }
    Require (fAppRep_.load () == nullptr);
}

void Main::BasicUNIXServiceImpl::_Attach (const shared_ptr<IApplicationRep>& appRep)
{
#if USE_NOISY_TRACE_IN_THIS_MODULE_
    Debug::TraceContextBumper traceCtx{"Stroika::Frameworks::Service::Main::BasicUNIXServiceImpl::_Attach"};
#endif
    Thread::SuppressInterruptionInContext suppressInterruption; // this must run to completion - it only blocks waiting for subsidiary thread to finish
    Require ((appRep == nullptr and fAppRep_.load () != nullptr) or (fAppRep_.load () == nullptr and fAppRep_.load () != appRep));
    Thread::Ptr p = fRunThread_.load ();
    if (p != nullptr) {
        p.AbortAndWaitForDone ();
        fRunThread_.store (nullptr);
    }
    fAppRep_ = appRep;
}

shared_ptr<Main::IApplicationRep> Main::BasicUNIXServiceImpl::_GetAttachedAppRep () const
{
    return fAppRep_.load ();
}

Set<Main::ServiceIntegrationFeatures> Main::BasicUNIXServiceImpl::_GetSupportedFeatures () const
{
    Set<Main::ServiceIntegrationFeatures> result;
    result.Add (Main::ServiceIntegrationFeatures::eGetServicePID);
    return result;
}

Main::State Main::BasicUNIXServiceImpl::_GetState () const
{
#if USE_NOISY_TRACE_IN_THIS_MODULE_
    Debug::TraceContextBumper traceCtx{"Stroika::Frameworks::Service::Main::_GetState"};
#endif
    // @todo - maybe not qutie right - but a good approx ... review...
    if (_GetServicePID () > 0) {
        if constexpr (USE_NOISY_TRACE_IN_THIS_MODULE_) {
            DbgTrace ("State::eRunning"_f);
        }
        return State::eRunning;
    }
    if constexpr (USE_NOISY_TRACE_IN_THIS_MODULE_) {
        DbgTrace ("State::eStopped"_f);
    }
    return State::eStopped;
}

void Main::BasicUNIXServiceImpl::_Install ()
{
    Throw (OperationNotSupportedException{"Install"sv});
}

void Main::BasicUNIXServiceImpl::_UnInstall ()
{
    Throw (OperationNotSupportedException{"UnInstall"sv});
}

void Main::BasicUNIXServiceImpl::_RunAsService ()
{
    Debug::TraceContextBumper ctx{"Stroika::Frameworks::Service::Main::BasicUNIXServiceImpl::_RunAsService"};
    // a pid file naming this very process is stale: left by an earlier run whose process ID this one got again - as PID 1, in a
    // container restarted after docker kill
    if (pid_t running = _GetServicePID (); running > 0 and running != GetCurrentProcessID ()) {
        Throw (Exception{"Service Already Running"sv});
    }

    shared_ptr<IApplicationRep> appRep = fAppRep_.load ();
    RequireNotNull (appRep); // must call Attach_ first

    // The run thread before the signal handlers: SIGINT's and SIGTERM's (SafeThreadSignalHandler_) aborts it
    fStopRequested_ = false;
    fRunThread_.store (Thread::New ([appRep] () { appRep->MainLoop ([] () {}); }, Thread::eAutoStart, kServiceRunThreadName_));
    [[maybe_unused]] auto&& cleanupSigHanders = Execution::Finally ([this] () noexcept {
        Thread::SuppressInterruptionInContext suppressThreadInterupts;
        SetupSignalHandlers_ (false);
    });
    SetupSignalHandlers_ (true);

    [[maybe_unused]] auto&& cleanup = Finally ([this] () noexcept {
        Thread::SuppressInterruptionInContext suppressThreadInterupts;
        try {
            (void)::unlink (_GetPIDFileName ().c_str ());
        }
        catch (...) {
            DbgTrace ("Service::Main: removing the PID file failed: {}"_f, current_exception ());
        }
    });
    {
        ofstream out;
        Streams::iostream::OpenOutputFileStream (&out, _GetPIDFileName ());
        out << GetCurrentProcessID () << endl;
    }
    if (_GetServicePID () <= 0) {
        Throw (Exception{"Unable to create process ID tracking file {}"_f(_GetPIDFileName ())});
    }
    if (_GetServicePID () != GetCurrentProcessID ()) {
        Throw (Exception{"Unable to create process ID tracking file {} (race?)"_f(_GetPIDFileName ())});
    }
    fRunThread_.load ().Join ();
}

void Main::BasicUNIXServiceImpl::_RunDirectly (const optional<Time::Duration>& runFor)
{
    shared_ptr<IApplicationRep> appRep = fAppRep_.load ();
    RequireNotNull (appRep); // must call Attach_ first
    // The run thread before the signal handlers, as for _RunAsService
    fStopRequested_ = false;
    fRunThread_.store (Thread::New ([appRep] () { appRep->MainLoop ([] () {}); }, Thread::eAutoStart, kServiceRunThreadName_));
    [[maybe_unused]] auto&& cleanupSigHanders = Execution::Finally ([this] () noexcept {
        Thread::SuppressInterruptionInContext suppressThreadInterupts;
        SetupSignalHandlers_ (false);
    });
    SetupSignalHandlers_ (true);
    Thread::Ptr        t = fRunThread_.load ();
    Thread::CleanupPtr stopper{Thread::CleanupPtr::eAbortBeforeWaiting}; // another thread to stop the mainloop after runFor
    if (runFor) {
        stopper = Thread::New (
            [t, &runFor] () {
                Sleep (*runFor);
                t.Abort ();
            },
            Thread::eAutoStart);
    }
    t.Join ();
}

void Main::BasicUNIXServiceImpl::_Start (Time::DurationSeconds timeout)
{
    Debug::TraceContextBumper traceCtx{"Stroika::Frameworks::Service::Main::Start", "timeout = {}"_f, timeout};

    Time::TimePointSeconds timeoutAt = Time::GetTickCount () + timeout;

    // REALLY should use GETSTATE - and return state based on if PID file exists...
    if (_GetServicePID () > 0) {
        Throw (Exception{"Cannot Start service because its already running"sv});
    }

#if 1
    filesystem::path exePath = GetEXEPath ();
    ProcessRunner{exePath, Sequence<String>{{String{exePath}, "--"sv + String{CommandNames::kRunAsService}}}, ProcessRunner::Options{.fDetached = true}}
        .RunInBackground ();
#else
    (void)Execution::DetachedProcessRunner (Execution::GetEXEPath (), Sequence<String>{{String{}, ("--"sv + String{CommandNames::kRunAsService})}});
#endif

    while (_GetServicePID () <= 0) {
        Sleep (500ms);
        ThrowTimeoutExceptionAfter (timeoutAt);
    }
}

void Main::BasicUNIXServiceImpl::_Stop (Time::DurationSeconds timeout)
{
#if USE_NOISY_TRACE_IN_THIS_MODULE_
    Debug::TraceContextBumper traceCtx{L"Stroika::Frameworks::Service::Main::BasicUNIXServiceImpl::_Stop", L"timeout=%e", timeout};
#endif
    bool kInProc_ = false;
    if (kInProc_) {
        /// kill running....
    }
    else {
        Time::TimePointSeconds timeoutAt = Time::GetTickCount () + timeout;
        // Send signal to server to stop
        if (_GetServicePID () > 0) {
            if constexpr (USE_NOISY_TRACE_IN_THIS_MODULE_) {
                DbgTrace ("Service running - so sending SIGTERM signal"_f);
            }
            ThrowPOSIXErrNoIfNegative (::kill (_GetServicePID (), SIGTERM));

            Time::DurationSeconds waitFor = 0.001s; // wait just a little at first but then progressively longer (avoid busy wait)
            while (_GetServicePID () > 0) {
                Sleep (waitFor);
                if (waitFor < timeout and waitFor < 5s) {
                    waitFor *= 2;
                }
                if constexpr (USE_NOISY_TRACE_IN_THIS_MODULE_) {
                    DbgTrace ("still waiting for timeout/completion"_f);
                }
                ThrowTimeoutExceptionAfter (timeoutAt);
            }
        }
        // in case not cleanly stopped before
        // @todo RETHINK - not really necessary and a possible race (if lots of starts/stops done)
        (void)::unlink (_GetPIDFileName ().c_str ());
    }
}

void Main::BasicUNIXServiceImpl::_ForcedStop (Time::DurationSeconds timeout)
{
    Debug::TraceContextBumper traceCtx{"Stroika::Frameworks::Service::Main::BasicUNIXServiceImpl::_ForcedStop"};
    // Send signal to server to stop
    pid_t svcPID = _GetServicePID ();
    if (svcPID > 0) {
        ThrowPOSIXErrNoIfNegative (::kill (_GetServicePID (), SIGKILL));
    }
    // REALY should WAIT for server to stop and only do this it fails -
    (void)::unlink (_GetPIDFileName ().c_str ());
}

pid_t Main::BasicUNIXServiceImpl::_GetServicePID () const
{
    ifstream in{_GetPIDFileName ()};
    if (in) {
        pid_t n = 0;
        in >> n;
        if (IsProcessRunning (n)) {
            return n;
        }
    }
    return 0;
}

void Main::BasicUNIXServiceImpl::SetupSignalHandlers_ (bool install)
{
    if (install) {
        SignalHandlerRegistry::sThe.AddSignalHandler (SIGINT, fOurSignalHandler_);
        SignalHandlerRegistry::sThe.AddSignalHandler (SIGTERM, fOurSignalHandler_);
        SignalHandlerRegistry::sThe.AddSignalHandler (kSIG_ReReadConfiguration, fOurSignalHandler_);
    }
    else {
        SignalHandlerRegistry::sThe.RemoveSignalHandler (SIGINT, fOurSignalHandler_);
        SignalHandlerRegistry::sThe.RemoveSignalHandler (SIGTERM, fOurSignalHandler_);
        SignalHandlerRegistry::sThe.RemoveSignalHandler (kSIG_ReReadConfiguration, fOurSignalHandler_);
    }
}

filesystem::path Main::BasicUNIXServiceImpl::_GetPIDFileName () const
{
    return IO::FileSystem::WellKnownLocations::GetRuntimeVariableData () /
           (fAppRep_.load ()->GetServiceDescription ().fRegistrationName + ".pid"sv).As<filesystem::path> ();
}

void Main::BasicUNIXServiceImpl::_CleanupDeadService ()
{
    Debug::TraceContextBumper traceCtx{"Stroika::Frameworks::Service::Main::_CleanupDeadService"};
    // REALY should WAIT for server to stop and only do this it fails -
    (void)::unlink (_GetPIDFileName ().c_str ());
}

void Main::BasicUNIXServiceImpl::SafeThreadSignalHandler_ (SignalID signum)
{
    // NOTE - this is only safe due to the use of SignalHandlerRegistry::SafeSignalsManager
    Debug::TraceContextBumper traceCtx{Stroika_Foundation_Debug_OptionalizeTraceArgs (
        "Stroika::Frameworks::Service::Main::BasicUNIXServiceImpl::SafeThreadSignalHandler_", "signal = {}"_f, SignalToName (signum))};
    // VERY PRIMITIVE IMPL FOR NOW -- LGP 2011-09-24
    switch (signum) {
        case SIGINT:
        case SIGTERM: {
            OnStopSignal_ (signum, &fStopRequested_, fRunThread_.load ());
        } break;
        case kSIG_ReReadConfiguration: {
            DbgTrace ("Invoking fAppRep->OnReReadConfigurationRequest ()"_f);
            fAppRep_.load ()->OnReReadConfigurationRequest ();
        } break;
    }
}
#endif

#if qStroika_Platform_Windows
/*
 ********************************************************************************
 ************************* Service::Main::WindowsService ************************
 ********************************************************************************
 */

Main::WindowsService* Main::WindowsService::s_SvcRunningTHIS_ = nullptr;

Main::WindowsService::WindowsService ()
    : fOurSignalHandler_{[this] (SignalID signum) { SafeThreadSignalHandler_ (signum); }, SignalHandler::eOnSafeThread}
    , fServiceStatus_{}
{
    fServiceStatus_.dwServiceType      = SERVICE_WIN32_OWN_PROCESS;
    fServiceStatus_.dwCurrentState     = SERVICE_STOPPED;
    fServiceStatus_.dwControlsAccepted = SERVICE_ACCEPT_STOP;
}

void Main::WindowsService::_Attach (const shared_ptr<IApplicationRep>& appRep)
{
    Require ((appRep == nullptr and fAppRep_ != nullptr) or (fAppRep_ == nullptr and fAppRep_ != appRep));
    fAppRep_ = appRep;
}

shared_ptr<Main::IApplicationRep> Main::WindowsService::_GetAttachedAppRep () const
{
    return fAppRep_;
}

Set<Main::ServiceIntegrationFeatures> Main::WindowsService::_GetSupportedFeatures () const
{
    Set<Main::ServiceIntegrationFeatures> result;
    result.Add (Main::ServiceIntegrationFeatures::eGetServicePID);
    result.Add (Main::ServiceIntegrationFeatures::eInstall);
    return result;
}

Main::State Main::WindowsService::_GetState () const
{
    Debug::TraceContextBumper traceCtx{"Stroika::Frameworks::Service::Main::WindowsService::_GetState"};
    const DWORD               kServiceMgrAccessPrivs = SERVICE_QUERY_STATUS;
    SC_HANDLE                 hSCM                   = ::OpenSCManager (NULL, NULL, kServiceMgrAccessPrivs);
    Execution::Platform::Windows::ThrowIfZeroGetLastError (hSCM);
    [[maybe_unused]] auto&& cleanup1 = Finally ([hSCM] () noexcept {
        AssertNotNull (hSCM);
        ::CloseServiceHandle (hSCM);
    });
    SC_HANDLE               hService = ::OpenService (hSCM, GetSvcName_ ().c_str (), kServiceMgrAccessPrivs);
    Execution::Platform::Windows::ThrowIfZeroGetLastError (hService);
    [[maybe_unused]] auto&& cleanup2 = Finally ([hService] () noexcept {
        AssertNotNull (hService);
        ::CloseServiceHandle (hService);
    });

    const bool kUseQueryServiceStatusEx_ = false;
    if (kUseQueryServiceStatusEx_) {
        SERVICE_STATUS_PROCESS serviceProcess{};
        DWORD                  ignored = 0;
        Execution::Platform::Windows::ThrowIfZeroGetLastError (::QueryServiceStatusEx (
            hService, SC_STATUS_PROCESS_INFO, reinterpret_cast<LPBYTE> (&serviceProcess), sizeof (serviceProcess), &ignored));
        switch (serviceProcess.dwCurrentState) {
            case SERVICE_RUNNING:
                return Main::State::eRunning;
            case SERVICE_PAUSED:
                return Main::State::ePaused;
        }
    }
    else {
        SERVICE_STATUS serviceStatus{};
        Execution::Platform::Windows::ThrowIfZeroGetLastError (::QueryServiceStatus (hService, &serviceStatus));
        switch (serviceStatus.dwCurrentState) {
            case SERVICE_RUNNING:
                return Main::State::eRunning;
            case SERVICE_PAUSED:
                return Main::State::ePaused;
        }
    }
    return Main::State::eStopped;
}

void Main::WindowsService::_Install ()
{
    Debug::TraceContextBumper traceCtx{"Stroika::Frameworks::Service::Main::WindowsService::_Install"};

    const DWORD kServiceMgrAccessPrivs = SC_MANAGER_CREATE_SERVICE;
    String      cmdLineForRunSvc       = "\""sv + String{GetEXEPath ()} + "\" --"sv + CommandNames::kRunAsService;
    SC_HANDLE   hSCM                   = ::OpenSCManager (NULL, NULL, kServiceMgrAccessPrivs);
    Execution::Platform::Windows::ThrowIfZeroGetLastError (hSCM);
    [[maybe_unused]] auto&& cleanup = Execution::Finally ([hSCM] () noexcept {
        AssertNotNull (hSCM);
        ::CloseServiceHandle (hSCM);
    });

    DbgTrace ("registering with command-line: '{}', serviceName: '{}'"_f, cmdLineForRunSvc, GetSvcName_ ());
    SC_HANDLE hService = ::CreateService (hSCM, GetSvcName_ ().c_str (), fAppRep_->GetServiceDescription ().fPrettyName.AsSDKString ().c_str (),
                                          kServiceMgrAccessPrivs, SERVICE_WIN32_OWN_PROCESS, SERVICE_DEMAND_START, SERVICE_ERROR_NORMAL,
                                          cmdLineForRunSvc.AsSDKString ().c_str (), NULL, NULL, _T("RPCSS\0"), NULL, NULL);
    Execution::Platform::Windows::ThrowIfZeroGetLastError (hService);
}

void Main::WindowsService::_UnInstall ()
{
    Debug::TraceContextBumper traceCtx{"Stroika::Frameworks::Service::Main::WindowsService::_UnInstall"};

    const DWORD kServiceMgrAccessPrivs = SERVICE_STOP | DELETE;
    SC_HANDLE   hSCM                   = ::OpenSCManager (NULL, NULL, kServiceMgrAccessPrivs);
    Execution::Platform::Windows::ThrowIfZeroGetLastError (hSCM);
    [[maybe_unused]] auto&& cleanup1 = Execution::Finally ([hSCM] () noexcept {
        AssertNotNull (hSCM);
        ::CloseServiceHandle (hSCM);
    });

    SC_HANDLE hService = ::OpenService (hSCM, GetSvcName_ ().c_str (), kServiceMgrAccessPrivs);
    Execution::Platform::Windows::ThrowIfZeroGetLastError (hService);
    [[maybe_unused]] auto&& cleanup2 = Execution::Finally ([hService] () noexcept {
        AssertNotNull (hService);
        ::CloseServiceHandle (hService);
    });

    {
        SERVICE_STATUS status;
        // clang-format off
        if (not ::ControlService (hService, SERVICE_CONTROL_STOP, &status)) {
            DWORD e = ::GetLastError ();
            if (e != ERROR_SERVICE_NOT_ACTIVE) {
                Execution::ThrowSystemErrNo (e);
            }
        }
        // clang-format on
    }

    Execution::Platform::Windows::ThrowIfZeroGetLastError (::DeleteService (hService));
}

void Main::WindowsService::_RunAsService ()
{
    Debug::TraceContextBumper traceCtx{"Stroika::Frameworks::Service::Main::WindowsService::_RunAsService"};
    Assert (s_SvcRunningTHIS_ == nullptr);
    s_SvcRunningTHIS_ = this;

    // MSFT docs unclear on lifetime requirements on these args but for now assume data copied...
    SDKString           svcName = GetSvcName_ ();
    SERVICE_TABLE_ENTRY st[]    = {{const_cast<TCHAR*> (svcName.c_str ()), StaticServiceMain_}, {nullptr, nullptr}};
    if (::StartServiceCtrlDispatcher (st) == FALSE) {
        fServiceStatus_.dwWin32ExitCode = ::GetLastError ();
        if (fServiceStatus_.dwWin32ExitCode == ERROR_FAILED_SERVICE_CONTROLLER_CONNECT) {
            DbgTrace ("fServiceStatus_.dwWin32ExitCode = ERROR_FAILED_SERVICE_CONTROLLER_CONNECT"_f);
        }
        Execution::ThrowSystemErrNo (fServiceStatus_.dwWin32ExitCode); // nb: set to getlasterror result above
    }
}

void Main::WindowsService::_RunDirectly (const optional<Time::Duration>& runFor)
{
    shared_ptr<IApplicationRep> appRep = fAppRep_;
    // The run thread before the signal handlers: Ctrl+C's and Ctrl+Break's (SafeThreadSignalHandler_) aborts it. No SIGTERM or SIGHUP:
    // Windows sends a program neither (@see Main, "Stopping and reloading")
    fStopRequested_ = false;
    fRunThread_ = Execution::Thread::New ([appRep] () { appRep->MainLoop ([] () {}); }, Execution::Thread::eAutoStart, kServiceRunThreadName_);
    [[maybe_unused]] auto&& cleanupSigHanders = Execution::Finally ([this] () noexcept {
        Thread::SuppressInterruptionInContext suppressThreadInterupts;
        SignalHandlerRegistry::sThe.RemoveSignalHandler (SIGINT, fOurSignalHandler_);
        SignalHandlerRegistry::sThe.RemoveSignalHandler (SIGBREAK, fOurSignalHandler_);
    });
    SignalHandlerRegistry::sThe.AddSignalHandler (SIGINT, fOurSignalHandler_);
    SignalHandlerRegistry::sThe.AddSignalHandler (SIGBREAK, fOurSignalHandler_);
    Thread::CleanupPtr stopper{Thread::CleanupPtr::eAbortBeforeWaiting}; // another thread to stop the mainloop after runFor
    if (runFor) {
        stopper = Execution::Thread::New (
            [&] () {
                Execution::Sleep (*runFor);
                fRunThread_.Abort ();
            },
            Execution::Thread::eAutoStart);
    }
    fRunThread_.Join ();
}

void Main::WindowsService::_Start (Time::DurationSeconds timeout)
{
    // @todo - timeout not supported
    Debug::TraceContextBumper traceCtx{"Stroika::Frameworks::Service::Main::WindowsService::Start", "timeout = {}"_f, timeout};

    const DWORD kServiceMgrAccessPrivs = SERVICE_START;
    SC_HANDLE   hSCM                   = ::OpenSCManager (nullptr, nullptr, kServiceMgrAccessPrivs);
    Execution::Platform::Windows::ThrowIfZeroGetLastError (hSCM);
    [[maybe_unused]] auto&& cleanup1 = Execution::Finally ([hSCM] () noexcept {
        AssertNotNull (hSCM);
        ::CloseServiceHandle (hSCM);
    });
    SC_HANDLE               hService = ::OpenService (hSCM, GetSvcName_ ().c_str (), kServiceMgrAccessPrivs);
    Execution::Platform::Windows::ThrowIfZeroGetLastError (hService);
    [[maybe_unused]] auto&& cleanup2 = Execution::Finally ([hService] () noexcept {
        AssertNotNull (hService);
        ::CloseServiceHandle (hService);
    });

    DWORD    dwNumServiceArgs    = 0;
    LPCTSTR* lpServiceArgVectors = nullptr;
    Execution::Platform::Windows::ThrowIfZeroGetLastError (::StartService (hService, dwNumServiceArgs, lpServiceArgVectors));
}

void Main::WindowsService::_Stop ([[maybe_unused]] Time::DurationSeconds timeout)
{
    // @todo - timeout not supported
    Debug::TraceContextBumper traceCtx{"Stroika::Frameworks::Service::Main::WindowsService::_Stop"};
    const DWORD               kServiceMgrAccessPrivs = SERVICE_STOP;
    SC_HANDLE                 hSCM                   = ::OpenSCManager (NULL, NULL, kServiceMgrAccessPrivs);
    Execution::Platform::Windows::ThrowIfZeroGetLastError (hSCM);
    [[maybe_unused]] auto&& cleanup1 = Execution::Finally ([hSCM] () noexcept {
        AssertNotNull (hSCM);
        ::CloseServiceHandle (hSCM);
    });

    SC_HANDLE hService = ::OpenService (hSCM, GetSvcName_ ().c_str (), kServiceMgrAccessPrivs);
    Execution::Platform::Windows::ThrowIfZeroGetLastError (hService);
    [[maybe_unused]] auto&& cleanup2 = Execution::Finally ([hService] () noexcept {
        AssertNotNull (hService);
        ::CloseServiceHandle (hService);
    });

    {
        SERVICE_STATUS status;
        // clang-format off
        if (not ::ControlService (hService, SERVICE_CONTROL_STOP, &status)) {
            DWORD e = ::GetLastError ();
            if (e != ERROR_SERVICE_NOT_ACTIVE) {
                Execution::ThrowSystemErrNo (e);
            }
        }
        // clang-format on
    }
}

void Main::WindowsService::_ForcedStop ([[maybe_unused]] Time::DurationSeconds timeout)
{
    AssertNotImplemented ();
}

pid_t Main::WindowsService::_GetServicePID () const
{
    const DWORD kServiceMgrAccessPrivs = SERVICE_QUERY_STATUS;
    SC_HANDLE   hSCM                   = ::OpenSCManager (NULL, NULL, kServiceMgrAccessPrivs);
    Execution::Platform::Windows::ThrowIfZeroGetLastError (hSCM);
    [[maybe_unused]] auto&& cleanup1 = Execution::Finally ([hSCM] () noexcept {
        AssertNotNull (hSCM);
        ::CloseServiceHandle (hSCM);
    });
    SC_HANDLE               hService = ::OpenService (hSCM, GetSvcName_ ().c_str (), kServiceMgrAccessPrivs);
    Execution::Platform::Windows::ThrowIfZeroGetLastError (hService);
    [[maybe_unused]] auto&& cleanup2 = Execution::Finally ([hService] () noexcept {
        AssertNotNull (hService);
        ::CloseServiceHandle (hService);
    });

    SERVICE_STATUS_PROCESS serviceProcess{};
    DWORD                  ignored = 0;
    Execution::Platform::Windows::ThrowIfZeroGetLastError (
        ::QueryServiceStatusEx (hService, SC_STATUS_PROCESS_INFO, reinterpret_cast<LPBYTE> (&serviceProcess), sizeof (serviceProcess), &ignored));
    return serviceProcess.dwProcessId;
}

SDKString Main::WindowsService::GetSvcName_ () const
{
    RequireNotNull (fAppRep_); // must attach first
    return fAppRep_->GetServiceDescription ().fRegistrationName.AsSDKString ();
}

bool Main::WindowsService::IsInstalled_ () const noexcept
{
    Debug::TraceContextBumper traceCtx{"Stroika::Frameworks::Service::Main::WindowsService::IsInstalled_"};
    const DWORD               kServiceMgrAccessPrivs = SERVICE_QUERY_CONFIG;
    SC_HANDLE                 hSCM                   = ::OpenSCManager (NULL, NULL, kServiceMgrAccessPrivs);
    Execution::Platform::Windows::ThrowIfZeroGetLastError (hSCM);
    [[maybe_unused]] auto&& cleanup1 = Execution::Finally ([hSCM] () noexcept {
        AssertNotNull (hSCM);
        ::CloseServiceHandle (hSCM);
    });

    SC_HANDLE hService = ::OpenService (hSCM, GetSvcName_ ().c_str (), kServiceMgrAccessPrivs);
    Execution::Platform::Windows::ThrowIfZeroGetLastError (hService);
    [[maybe_unused]] auto&& cleanup2 = Execution::Finally ([hService] () noexcept {
        AssertNotNull (hService);
        ::CloseServiceHandle (hService);
    });
    return hService != NULL;
}

void Main::WindowsService::SetServiceStatus_ (DWORD dwState) noexcept
{
    DbgTrace ("SetServiceStatus_ ({})"_f, dwState);
    Assert (fServiceStatusHandle_ != nullptr);
    fServiceStatus_.dwCurrentState = dwState;
    ::SetServiceStatus (fServiceStatusHandle_, &fServiceStatus_);
}

void Main::WindowsService::ServiceMain_ ([[maybe_unused]] DWORD dwArgc, [[maybe_unused]] LPTSTR* lpszArgv) noexcept
{
    Debug::TraceContextBumper traceCtx{"Stroika::Frameworks::Service::Main::WindowsService::ServiceMain_"};
    ///@TODO - FIXUP EXCEPTION HANLDING HERE!!!

    // do file create stuff here
    //Logger::sThe.Log (Logger::eInfo, L"entering ServiceMain_");

    // Register the control request handler
    fServiceStatus_.dwCurrentState = SERVICE_START_PENDING;
    fServiceStatusHandle_          = ::RegisterServiceCtrlHandler (GetSvcName_ ().c_str (), StaticHandler_);
    Execution::Platform::Windows::ThrowIfZeroGetLastError (fServiceStatusHandle_);
    SetServiceStatus_ (SERVICE_START_PENDING);

    fServiceStatus_.dwWin32ExitCode = S_OK;
    fServiceStatus_.dwCheckPoint    = 0;
    fServiceStatus_.dwWaitHint      = 0;

    // When the Run function returns, the service has stopped.
    // about like this - FIX - KEEP SOMETHING SIMIALR
    shared_ptr<IApplicationRep> appRep = fAppRep_;
    fRunThread_ = Execution::Thread::New ([appRep] () { appRep->MainLoop ([] () {}); }, Execution::Thread::eAutoStart, kServiceRunThreadName_);
    //Logger::sThe.Log (Logger::eInfo, L"in ServiceMain_ about to set SERVICE_RUNNING");
    SetServiceStatus_ (SERVICE_RUNNING);

    try {
        fRunThread_.Join ();
    }
    catch (...) {
        DbgTrace ("mapping run-thread.Join () exception {} to dwWin32ExitCode=1"_f, current_exception ());
        fServiceStatus_.dwWin32ExitCode = 1; // some non-zero exit code
    }
    SetServiceStatus_ (SERVICE_STOPPED);
}

void WINAPI Main::WindowsService::StaticServiceMain_ (DWORD dwArgc, LPTSTR* lpszArgv) noexcept
{
    AssertNotNull (s_SvcRunningTHIS_);
    s_SvcRunningTHIS_->ServiceMain_ (dwArgc, lpszArgv);
}

void Main::WindowsService::OnStopRequest_ () noexcept
{
    /*
     *  WARNING - this maybe a race about setting status!!! - what if we get stop request when already stopped.
     *  THIS CODE NEEDS THREAD LOCKS!!!
     */
    if (fServiceStatus_.dwCurrentState == SERVICE_RUNNING) {
        SetServiceStatus_ (SERVICE_STOP_PENDING);
        fRunThread_.Abort ();
    }
}

void Main::WindowsService::SafeThreadSignalHandler_ (SignalID signum)
{
    OnStopSignal_ (signum, &fStopRequested_, fRunThread_);
}

void Main::WindowsService::Handler_ (DWORD dwOpcode) noexcept
{
    switch (dwOpcode) {
        case SERVICE_CONTROL_STOP:
            OnStopRequest_ ();
            break;
        default:
            // others ignored for now
            break;
    }
}

void WINAPI Main::WindowsService::StaticHandler_ (DWORD dwOpcode) noexcept
{
    AssertNotNull (s_SvcRunningTHIS_);
    s_SvcRunningTHIS_->Handler_ (dwOpcode);
}
#endif
