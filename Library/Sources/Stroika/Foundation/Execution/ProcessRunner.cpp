/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#include "Stroika/Foundation/StroikaPreComp.h"

#include <array>
#include <sstream>
#include <vector>

#if qStroika_Platform_POSIX
#include <fcntl.h>
#include <signal.h>
#include <spawn.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>
#endif
#if qStroika_Platform_MacOS
#include <dirent.h>
#endif

#include "Stroika/Foundation/Characters/CString/Utilities.h"
#include "Stroika/Foundation/Characters/Format.h"
#include "Stroika/Foundation/Characters/RegularExpression.h"
#include "Stroika/Foundation/Characters/StringBuilder.h"
#include "Stroika/Foundation/Characters/ToString.h"
#include "Stroika/Foundation/Containers/Sequence.h"
#include "Stroika/Foundation/Debug/Trace.h"
#if qStroika_Platform_Windows
#include "Stroika/Foundation/Execution/Platform/Windows/Exception.h"
#endif
#include "Stroika/Foundation/Execution/Activity.h"
#include "Stroika/Foundation/Execution/CommandLine.h"
#include "Stroika/Foundation/Execution/Exceptions.h"
#include "Stroika/Foundation/Execution/Finally.h"
#include "Stroika/Foundation/Execution/Module.h"
#if qStroika_Platform_POSIX
#include "Stroika/Foundation/Execution/Platform/POSIX/SignalBlock.h"
#endif
#include "Stroika/Foundation/Execution/Sleep.h"
#include "Stroika/Foundation/Execution/Thread.h"
#include "Stroika/Foundation/Execution/WaitForIOReady.h"
#include "Stroika/Foundation/IO/FileSystem/FileSystem.h"
#include "Stroika/Foundation/IO/FileSystem/FileUtils.h"
#include "Stroika/Foundation/IO/FileSystem/WellKnownLocations.h"
#include "Stroika/Foundation/Memory/BlockAllocated.h"
#include "Stroika/Foundation/Memory/Common.h"
#include "Stroika/Foundation/Memory/StackBuffer.h"
#include "Stroika/Foundation/Streams/BinaryToText.h"
#include "Stroika/Foundation/Streams/MemoryStream.h"
#include "Stroika/Foundation/Streams/TextToBinary.h"

#include "ProcessRunner.h"

using std::byte;
using std::vector;

using namespace Stroika::Foundation;
using namespace Stroika::Foundation::Characters;
using namespace Stroika::Foundation::Containers;
using namespace Stroika::Foundation::Debug;
using namespace Stroika::Foundation::Execution;
using namespace Stroika::Foundation::Streams;
using namespace Stroika::Foundation::Traversal;

using Debug::TraceContextBumper;
using Memory::MakeSharedPtr;
using Memory::StackBuffer;

// Set to 1 to turn on aggressive noisy DbgTrace in this module
#define USE_NOISY_TRACE_IN_THIS_MODULE_ 0

#if USE_NOISY_TRACE_IN_THIS_MODULE_
#include <fstream>
#endif

#if qStroika_Platform_POSIX
namespace {
    // no-except cuz the exception will show up in tracelog, and nothing useful to do, and could be quite bad to except cuz mostly used
    // in cleanup, and could cause leaks
    inline void CLOSE_ (int& fd) noexcept
    {
        if (fd >= 0) [[likely]] {
            // once, and its result ignored: on Linux and macOS a close that reports EINTR has closed fd anyway, so a retry
            // could close one another thread has just been given
            (void)::close (fd);
            fd = -1;
        }
    }

    /*
     *  A new pipe's two ends, as ::pipe () gives them - read, then write - but both close-on-exec: so a program another thread
     *  starts meanwhile (as system () or popen () do) inherits neither - one holding a pipe's write end would keep its reader from
     *  ever seeing its end. The child given an end as its 0, 1 or 2 gets it all the same: dup2 clears the flag on the copy.
     */
    array<int, 2> MakePipe_ ()
    {
        array<int, 2> fds{};
#if qStroika_Platform_MacOS
        // macOS has no pipe2 (POSIX 2024; seen through 26.5): set just after, the flag narrows the window, but cannot close it.
        // Verify, not a throw, which would leak both ends: F_SETFD fails only on a bad descriptor
        Handle_ErrNoResultInterruption ([&] () -> int { return ::pipe (fds.data ()); });
        Verify (::fcntl (fds[0], F_SETFD, FD_CLOEXEC) != -1);
        Verify (::fcntl (fds[1], F_SETFD, FD_CLOEXEC) != -1);
#else
        Handle_ErrNoResultInterruption ([&] () -> int { return ::pipe2 (fds.data (), O_CLOEXEC); });
#endif
        return fds;
    }
}
#endif

#if qStroika_Platform_POSIX
namespace {
    pid_t DoFork_ ()
    {
        // we may want to use vfork or some such. But for AIX, it appears best to use f_fork
        //      https://www.ibm.com/support/knowledgecenter/ssw_aix_72/com.ibm.aix.basetrf1/fork.htm
        //  -- LGP 2016-03-31
        return ::fork ();
    }

    /*
     *  ::write () - but a write to a pipe whose reader has closed it fails with EPIPE, and raises no SIGPIPE, whose default action
     *  would end this process. No flag reaches a pipe's write, as MSG_NOSIGNAL does a socket's send. So:
     *      1.  SIGPIPE is blocked in this thread - the SIGPIPE a write raises is sent to the thread that wrote, so it stays pending
     *          (as POSIX requires; macOS sends it to the process, so there the pipe raises none - @see where it is made)
     *      2.  the write
     *      3.  if it failed with EPIPE, its SIGPIPE is taken (sigwait) - once unblocked, it would be delivered after all
     *  Step 3 has two guards. A SIGPIPE pending before the write is not the write's - one kind of signal does not queue, so the
     *  write's merged into it - and is left for its owner. And with SIGPIPE ignored, the system may discard it at once, so none
     *  is pending - where sigwait would wait forever (macOS has no sigtimedwait, which could time out).
     *
     *  sigemptyset and the like are macros on macOS: no ::
     */
    ssize_t WriteRaisingNoSIGPIPE_ (int fd, const void* data, size_t size)
    {
        auto sigpipePending = [] () {
            sigset_t pending;
            (void)::sigpending (&pending);
            return sigismember (&pending, SIGPIPE) == 1;
        };
        ssize_t result;
        int     writeErrno;
        {
            Execution::Platform::POSIX::ScopedBlockCurrentThreadSignal blockSIGPIPE{SIGPIPE}; // 1

            bool pendingBefore = sigpipePending ();
            result             = ::write (fd, data, size); // 2
            writeErrno         = errno;
            if (result < 0 and writeErrno == EPIPE and not pendingBefore and sigpipePending ()) { // 3, and its guards
                sigset_t sigpipe;
                (void)sigemptyset (&sigpipe);
                (void)sigaddset (&sigpipe, SIGPIPE);
                int taken;
                (void)::sigwait (&sigpipe, &taken);
            }
        }
        errno = writeErrno;
        return result;
    }
}
#endif

#if qStroika_Platform_POSIX
extern char** environ;

/*
 *  posix_spawn starts a program without fork's copy of this process: quicker from a big process, with none of our code run in a
 *  forked copy of a multithreaded process (where only async-signal-safe calls are safe), and a program that cannot be started is
 *  posix_spawn's own error, not a child's failing exit. It is used where it can do all of the child's setup - changing its
 *  directory, and closing this process's other descriptors, take glibc 2.34's or macOS's extensions - for a child given no umask,
 *  which nothing sets in a spawn. Otherwise (AIX, say), fork and exec do it.
 */
#if qStroika_Platform_MacOS
#define qPosixSpawnCanSetUpChild_ 1
#elif defined(__GLIBC__)
#define qPosixSpawnCanSetUpChild_ __GLIBC_PREREQ (2, 34)
#else
#define qPosixSpawnCanSetUpChild_ 0
#endif

#if qPosixSpawnCanSetUpChild_
namespace {
    /*
     *  Starts the program as the fork path does: its stdin, stdout and stderr the descriptors given, and none other of this
     *  process's; with environment envp; in directory cwd; in a session of its own if detached; with SIGPIPE at its default
     *  action, and no signal blocked (@see the fork path, for why). A program that cannot be started is posix_spawnp's error, thrown.
     */
    pid_t SpawnChild_ (const char* exe, char* const argv[], char* const envp[], const char* cwd, const int (&childStdIO)[3], bool detached)
    {
        auto check = [] (int r) {
            if (r != 0) [[unlikely]] {
                ThrowPOSIXErrNo (r);
            }
        };
        posix_spawn_file_actions_t actions;
        check (::posix_spawn_file_actions_init (&actions));
        [[maybe_unused]] auto&& destroyActions = Finally ([&] () noexcept { (void)::posix_spawn_file_actions_destroy (&actions); });
        for (int fd = 0; fd < 3; ++fd) {
            check (::posix_spawn_file_actions_adddup2 (&actions, childStdIO[fd], fd));
        }
        for (int fd : childStdIO) {
            if (fd > 2) {
                check (::posix_spawn_file_actions_addclose (&actions, fd)); // it is the child's 0, 1 or 2 now
            }
        }
#if qStroika_Platform_MacOS
        // and POSIX_SPAWN_CLOEXEC_DEFAULT, below, closes every other descriptor
#if __MAC_OS_X_VERSION_MIN_REQUIRED >= 260000
        check (::posix_spawn_file_actions_addchdir (&actions, cwd));
#else
        check (::posix_spawn_file_actions_addchdir_np (&actions, cwd));
#endif
#else
        check (::posix_spawn_file_actions_addclosefrom_np (&actions, 3));
        check (::posix_spawn_file_actions_addchdir_np (&actions, cwd));
#endif

        posix_spawnattr_t attributes;
        check (::posix_spawnattr_init (&attributes));
        [[maybe_unused]] auto&& destroyAttributes = Finally ([&] () noexcept { (void)::posix_spawnattr_destroy (&attributes); });
        sigset_t                sigpipe;
        (void)sigemptyset (&sigpipe); // not ::sigemptyset - a macro on macOS, as sigaddset is
        (void)sigaddset (&sigpipe, SIGPIPE);
        check (::posix_spawnattr_setsigdefault (&attributes, &sigpipe));
        sigset_t noSignals;
        (void)sigemptyset (&noSignals);
        check (::posix_spawnattr_setsigmask (&attributes, &noSignals));
        short flags = POSIX_SPAWN_SETSIGDEF | POSIX_SPAWN_SETSIGMASK;
#if qStroika_Platform_MacOS
        flags |= POSIX_SPAWN_CLOEXEC_DEFAULT;
#endif
        if (detached) {
            flags |= POSIX_SPAWN_SETSID;
        }
        check (::posix_spawnattr_setflags (&attributes, flags));

        pid_t pid{};
        check (::posix_spawnp (&pid, exe, &actions, &attributes, argv, envp));
        return pid;
    }
}
#endif
#endif

#if qStroika_Platform_Windows
namespace {
    class AutoHANDLE_ {
    public:
        AutoHANDLE_ (HANDLE h = INVALID_HANDLE_VALUE)
            : fHandle{h}
        {
        }
        AutoHANDLE_ (const AutoHANDLE_&) = delete;
        ~AutoHANDLE_ ()
        {
            Close ();
        }
        AutoHANDLE_& operator= (const AutoHANDLE_& rhs)
        {
            if (this != &rhs) {
                Close ();
                fHandle = rhs.fHandle;
            }
            return *this;
        }
        operator HANDLE () const
        {
            return fHandle;
        }
        HANDLE* operator& ()
        {
            return &fHandle;
        }
        void Close ()
        {
            if (fHandle != INVALID_HANDLE_VALUE) {
                Verify (::CloseHandle (fHandle));
                fHandle = INVALID_HANDLE_VALUE;
            }
        }
        void ReplaceHandleAsNonInheritable ()
        {
            HANDLE result = INVALID_HANDLE_VALUE;
            Verify (::DuplicateHandle (::GetCurrentProcess (), fHandle, ::GetCurrentProcess (), &result, 0, FALSE, DUPLICATE_SAME_ACCESS));
            Verify (::CloseHandle (fHandle));
            fHandle = result;
        }

    public:
        HANDLE fHandle;
    };
    inline void SAFE_HANDLE_CLOSER_ (HANDLE* h)
    {
        RequireNotNull (h);
        if (*h != INVALID_HANDLE_VALUE) {
            Verify (::CloseHandle (*h));
            *h = INVALID_HANDLE_VALUE;
        }
    }
}
#endif

namespace {
    template <Common::IAnyOf<char, wchar_t> CHAR_T>
    struct String2ContigArrayCStrs_ {
        StackBuffer<CHAR_T>                       fBytesBuffer;
        StackBuffer<CHAR_T*, 10 * sizeof (void*)> fPtrsBuffer;
        String2ContigArrayCStrs_ (const Iterable<basic_string<CHAR_T>>& data)
        {
            StackBuffer<size_t> argsIdx;
            size_t              bufferIndex = 0;
            for (const basic_string<CHAR_T>& i : data) {
                fBytesBuffer.push_back (span{i});
                fBytesBuffer.push_back ('\0');
                argsIdx.push_back (bufferIndex);
                bufferIndex = fBytesBuffer.GetSize ();
            }
            fBytesBuffer.push_back ('\0'); // not sure - maybe not needed for UNIX, but needed on windows (cuz not using double fPtrsBuffer)
            auto freeze = fBytesBuffer.begin ();
            for (size_t i : argsIdx) {
                fPtrsBuffer.push_back (freeze + i);
            }
            fPtrsBuffer.push_back (nullptr);
        }
        String2ContigArrayCStrs_ ()                                = delete;
        String2ContigArrayCStrs_ (const String2ContigArrayCStrs_&) = delete;
        String2ContigArrayCStrs_ (String2ContigArrayCStrs_&&)      = delete;
    };
}

#if qStroika_Platform_Windows
namespace {
// still unsure if needed/useful - I now think the PeekNamedPipe stuff is NOT needed, but
// I can turn it on if needed -- LGP 2009-05-07
//#define   qUsePeekNamedPipe_   1
#ifndef qUsePeekNamedPipe_
#define qUsePeekNamedPipe_ 0
#endif
    /*
     *  This code should all work with the smaller buffer sizes, but is more efficient with larger buffers.
     *  Just set to use the smaller buffers to stress test and debug.
     *
     *  There is some subtle but serious bug with my pipe code - and that APPEARS to just be that
     *  WaitForMultipleObjects doesn't work with PIPEs.
     *
     *  I COULD just rewrite a lot of this code to NOT use PIPES - but actual files. That might solve the problem
     *  because they never 'fill up'.
     *
     *  Alternatively - it might be that my switch to ASYNC mode (PIPE_NOWAIT) was a bad idea. Maybe if I got
     *  rid of that - the WAIT code could be made to work? Not sure.
     *
     *  Anyhow - this appears to be adequate for now...
     *
     *          -- LGP 2006-10-17
     */
    constexpr size_t kPipeBufSize_ = 256 * 1024;
    constexpr size_t kReadBufSize_ = 32 * 1024;
}
#endif

/*
 ********************************************************************************
 ***************** Execution::ProcessRunner::Exception **************************
 ********************************************************************************
 */

String ProcessRunner::Exception::mkMsg_ (const String& errorMessage, const optional<String>& stderrSubset,
                                         const optional<ExitStatusType>& wExitStatus, const optional<SignalID>& wTermSig)
{
    StringBuilder sb;
    sb << errorMessage;
    {
        StringBuilder extraMsg;
        if (wExitStatus) {
            extraMsg << "exit status {}"_f(int (*wExitStatus));
        }
        if (wTermSig) {
            if (not extraMsg.empty ()) {
                extraMsg << ", "sv;
            }
            extraMsg << "terminated by signal {}"_f(int (*wTermSig));
        }
        if (not extraMsg.empty ()) {
            sb << ": "sv << extraMsg;
        }
    }
    if (stderrSubset) {
        sb << " (captured stderr: "sv
           << stderrSubset->ReplaceAll ("\\s+"_RegEx, " "sv).LimitLength (100, StringShorteningPreference::ePreferKeepRight) << ")"sv;
    }
    return sb;
}

/*
 ********************************************************************************
 **************** Execution::ProcessRunner::ProcessResultType *******************
 ********************************************************************************
 */

void ProcessRunner::ProcessResultType::ThrowIfFailed ()
{
    if (fExitStatus and *fExitStatus != 0) {
        Throw (Exception{"Child process failed"sv, nullopt, *fExitStatus});
    }
    if (fTerminatedByUncaughtSignalNumber and *fTerminatedByUncaughtSignalNumber != 0) {
        Throw (Exception{"Child process failed"sv, nullopt, nullopt, *fTerminatedByUncaughtSignalNumber});
    }
}

String ProcessRunner::ProcessResultType::ToString () const
{
    StringBuilder sb;
    sb << "{"sv;
    if (fExitStatus) {
        sb << "exitStatus: "sv << fExitStatus;
    }
    if (fTerminatedByUncaughtSignalNumber) {
        if (fExitStatus) {
            sb << ", "sv;
        }
        sb << "terminatedByUncaughtSignalNumber: "sv << fTerminatedByUncaughtSignalNumber;
    }
    sb << "}"sv;
    return sb;
}

/*
 ********************************************************************************
 **************** Execution::ProcessRunner::BackgroundProcess *******************
 ********************************************************************************
 */

ProcessRunner::BackgroundProcess::BackgroundProcess ()
    : fRep_{MakeSharedPtr<Rep_> ()}
{
}

void ProcessRunner::BackgroundProcess::PropagateIfException () const
{
    AssertExternallySynchronizedChecker::ReadContext declareContext{fThisAssertExternallySynchronized_};
    Thread::Ptr                                      t{fRep_->fProcessRunner};
    t.ThrowIfDoneWithException ();
    if (auto o = GetProcessResult ()) {
        o->ThrowIfFailed (); // a program that ran and failed does not make the thread throw
    }
}

void ProcessRunner::BackgroundProcess::WaitForStarted (Time::DurationSeconds timeout) const
{
    // tmphack impl
    Time::TimePointSeconds runUntil = Time::GetTickCount () + timeout;
    do {
        if (auto pr = GetChildProcessID ()) {
            return;
        }
        Sleep (1);
    } while (runUntil > Time::GetTickCount ());
}

void ProcessRunner::BackgroundProcess::WaitForDone (Time::DurationSeconds timeout) const
{
    AssertExternallySynchronizedChecker::ReadContext declareContext{fThisAssertExternallySynchronized_};
    Thread::Ptr                                      t{fRep_->fProcessRunner};
    t.WaitForDone (timeout);
}

void ProcessRunner::BackgroundProcess::Join (Time::DurationSeconds timeout) const
{
    AssertExternallySynchronizedChecker::ReadContext declareContext{fThisAssertExternallySynchronized_};
    Thread::Ptr                                      t{fRep_->fProcessRunner};
    t.Join (timeout);
    PropagateIfException ();
}

void ProcessRunner::BackgroundProcess::JoinUntil (Time::TimePointSeconds timeoutAt) const
{
    AssertExternallySynchronizedChecker::ReadContext declareContext{fThisAssertExternallySynchronized_};
    Thread::Ptr                                      t{fRep_->fProcessRunner};
    t.JoinUntil (timeoutAt);
    PropagateIfException ();
}

void ProcessRunner::BackgroundProcess::Terminate ()
{
    TraceContextBumper                               ctx{"ProcessRunner::BackgroundProcess::Terminate"};
    AssertExternallySynchronizedChecker::ReadContext declareContext{fThisAssertExternallySynchronized_};
    // @todo? set thread to null when done -
    //
    // @todo - probably not 100% right (esp error checking!!!
    //
    // holding the child state's lock: the runner cannot reap the child meanwhile, after which its PID may be another process's
    auto child = fRep_->fDetailedRunnableRep_->cget ();
    if (child->fChildGone) {
        return;
    }
    if (optional<pid_t> o = child->fRunningPID) {
#if qStroika_Platform_POSIX
        ::kill (*o, SIGTERM);
#elif qStroika_Platform_Windows
        // @todo - if this OpenProcess gives us any trouble, we can return the handle directory from the 'CreateRunnable' where we invoke the process
        HANDLE processHandle = ::OpenProcess (PROCESS_TERMINATE, false, *o);
        if (processHandle != nullptr) {
            ::TerminateProcess (processHandle, 1);
            ::CloseHandle (processHandle);
        }
        else {
            DbgTrace ("::OpenProcess returned null: GetLastError () = {}"_f, GetLastError ());
        }
#else
        AssertNotImplemented ();
#endif
    }
}

String ProcessRunner::BackgroundProcess::ToString () const
{
    StringBuilder sb;
    sb << "{"sv;
    if (fRep_ and fRep_->fDetailedRunnableRep_) {
        auto child = fRep_->fDetailedRunnableRep_->load ();
        sb << "processID: "sv << child.fRunningPID;
        sb << ", processResult: "sv << child.fProcessResult;
    }
    sb << "}"sv;
    return sb;
}

/*
 ********************************************************************************
 ************************** Execution::ProcessRunner ****************************
 ********************************************************************************
 */

namespace {
    Mapping<SDKString, SDKString> getEnv_ ()
    {
        return kRawEnvironment ();
    }
    Mapping<SDKString, SDKString> getEnv_ (const Mapping<SDKString, SDKString>& r)
    {
        return r;
    }
    Mapping<SDKString, SDKString> getEnv_ (const Mapping<String, String>& env)
    {
        Mapping<SDKString, SDKString> r;
        for (auto i : env) {
            r.Add (i.fKey.AsSDKString (), i.fValue.AsSDKString ());
        }
        return r;
    }
    Mapping<SDKString, SDKString> getEnv_ (const Sequence<filesystem::path>& replacePath)
    {
        Mapping<SDKString, SDKString> r = getEnv_ ();
#if qStroika_Platform_POSIX
        SDKString path = replacePath.Join<SDKString> ([] (const filesystem::path& p) -> SDKString { return p; }, SDKString{":"sv});
#elif qStroika_Platform_Windows
        SDKString path = replacePath.Join<SDKString> ([] (const filesystem::path& p) -> SDKString { return p; }, SDKString{L";"sv});
#endif
        r.Add (SDKSTR ("PATH"), path);
        return r;
    }
    // the environment Options::fEnvironment gives the child - nullopt: this process's
    optional<Mapping<SDKString, SDKString>> ChildEnvironment_ (const ProcessRunner::Options& options)
    {
        if (options.fEnvironment) {
            return visit ([] (const auto& e) { return getEnv_ (e); }, *options.fEnvironment);
        }
        return nullopt;
    }
    // the strings of an environment block: "name=value" for each variable
    Iterable<SDKString> EnvironmentStrings_ (const Iterable<KeyValuePair<SDKString, SDKString>>& environment)
    {
        return environment.Map<Iterable<SDKString>> (
            [] (const KeyValuePair<SDKString, SDKString>& kvp) { return kvp.fKey + SDKSTR ("=") + kvp.fValue; });
    }
}

#if qStroika_Platform_Windows
namespace {
    /*
     *  An environment's variables in the order Windows requires of a child's environment block: "All strings in the
     *  environment block must be sorted alphabetically by name. The sort is case-insensitive, Unicode order, without regard to
     *  locale." (https://learn.microsoft.com/en-us/windows/win32/procthread/changing-environment-variables) - so ordinal,
     *  ignoring case, as Windows matches names (@see kRawEnvironment).
     */
    Iterable<KeyValuePair<SDKString, SDKString>> SortedAsWindowsRequires_ (const Mapping<SDKString, SDKString>& environment)
    {
        return environment.OrderBy ([] (const KeyValuePair<SDKString, SDKString>& lhs, const KeyValuePair<SDKString, SDKString>& rhs) {
#if qStroika_Foundation_Characters_SDKUseswchar_t
            return ::CompareStringOrdinal (lhs.fKey.c_str (), static_cast<int> (lhs.fKey.size ()), rhs.fKey.c_str (),
                                           static_cast<int> (rhs.fKey.size ()), TRUE) == CSTR_LESS_THAN;
#else
            return String::LessComparer{eCaseInsensitive}(String::FromSDKString (lhs.fKey), String::FromSDKString (rhs.fKey));
#endif
        });
    }
}
#endif

ProcessRunner::ProcessRunner (const String& commandLine, const Options& o)
    : ProcessRunner{commandLine.ContainsAny ({'\'', '\"', '<', '>', '|', '$', '{', '}'}) ? CommandLine{kDefaultShell, commandLine} : CommandLine{commandLine}, o}
{
}

void ProcessRunner::Run (const InputStream::Ptr<byte>& in, const OutputStream::Ptr<byte>& out, const OutputStream::Ptr<byte>& error,
                         Time::DurationSeconds timeout) const
{
    TraceContextBumper ctx{"ProcessRunner::Run"};
    Require (not fOptions_.fDetached);
    auto            activity = LazyEvalActivity ([this] () -> String { return "running '{}'"_f(this->GetCommandLine ()); });
    DeclareActivity currentActivity{&activity};
    if (timeout == Time::kInfinity) {
        auto [runable, results] = CreateDetailedRunnable_ (in, out, error);
        runable (); // after runnable called, results should be ready
        results->load ().fProcessResult.value_or (ProcessResultType{}).ThrowIfFailed ();
    }
    else {
        // Use 'BackgroundProcess' to get a thread we can interrupt when time is up, for timeout
        BackgroundProcess       bp      = RunInBackground (in, out, error);
        [[maybe_unused]] auto&& cleanup = Finally ([&] () noexcept { bp.Terminate (); });
        bp.Join (timeout); // throws if it times out, or the process failed
    }
}

void ProcessRunner::Run (optional<ProcessResultType>* processResult, ProgressMonitor::Updater /*progress*/, Time::DurationSeconds timeout) const
{
    TraceContextBumper ctx{"ProcessRunner::Run"}; //DEPREACTED API.... LOSE
    if (timeout == Time::kInfinity) {
        if (processResult == nullptr) {
            CreateSimpleRunnable_ (fStdIn_, fStdOut_, fStdErr_) ();
        }
        else {
            auto [runnable, prDetails] = CreateDetailedRunnable_ (fStdIn_, fStdOut_, fStdErr_);
#if qCompilerAndStdLib_NamedAutoLocalBindingNotCapturable_Buggy
            auto                    pd2     = prDetails;
            [[maybe_unused]] auto&& cleanup = Finally ([&] () noexcept { *processResult = pd2->load ().fProcessResult; });
#else
            [[maybe_unused]] auto&& cleanup = Finally ([&] () noexcept { *processResult = prDetails->load ().fProcessResult; });
#endif
            runnable ();
        }
    }
    else {
        if (processResult == nullptr) {
            Thread::Ptr t = Thread::New (CreateSimpleRunnable_ (fStdIn_, fStdOut_, fStdErr_), Thread::eAutoStart, "ProcessRunner thread"_k);
            t.Join (timeout);
        }
        else {
            auto [runnable, prDetails] = CreateDetailedRunnable_ (fStdIn_, fStdOut_, fStdErr_);
#if qCompilerAndStdLib_NamedAutoLocalBindingNotCapturable_Buggy
            auto                    pd2     = prDetails;
            [[maybe_unused]] auto&& cleanup = Finally ([&] () noexcept { *processResult = pd2->load ().fProcessResult; });
#else
            [[maybe_unused]] auto&& cleanup = Finally ([&] () noexcept { *processResult = prDetails->load ().fProcessResult; });
#endif
            Thread::Ptr t = Thread::New (runnable, Thread::eAutoStart, "ProcessRunner thread"_k);
            t.Join (timeout);
        }
    }
}

auto ProcessRunner::Run (const String& cmdStdInValue, const StringOptions& stringOpts, Time::DurationSeconds timeout) const -> tuple<String, String>
{
    AssertExternallySynchronizedChecker::ReadContext declareContext{fThisAssertExternallySynchronized_};
    MemoryStream::Ptr<byte>                          useStdIn  = MemoryStream::New<byte> ();
    MemoryStream::Ptr<byte>                          useStdOut = MemoryStream::New<byte> ();
    MemoryStream::Ptr<byte>                          useStdErr = MemoryStream::New<byte> ();

    auto mkReadStream = [&] (const InputStream::Ptr<byte>& readFromBinStrm) {
        return stringOpts.fInputCodeCvt ? BinaryToText::Reader::New (readFromBinStrm, *stringOpts.fInputCodeCvt)
                                        : BinaryToText::Reader::New (readFromBinStrm);
    };
    try {
        // Prefill stream
        if (not cmdStdInValue.empty ()) {
            auto outStream = stringOpts.fOutputCodeCvt ? TextToBinary::Writer::New (useStdIn, *stringOpts.fOutputCodeCvt)
                                                       : TextToBinary::Writer::New (useStdIn);
            outStream.Write (cmdStdInValue);
        }
        Assert (useStdIn.GetReadOffset () == 0);

        Run (useStdIn, useStdOut, useStdErr, timeout);

        // get and return results from 'useStdOut' etc
        Assert (useStdOut.GetReadOffset () == 0);
        Assert (useStdErr.GetReadOffset () == 0);
        return make_tuple (mkReadStream (useStdOut).ReadAll (), mkReadStream (useStdErr).ReadAll ());
    }
    catch (const Exception& e) {
        String out = mkReadStream (useStdOut).ReadAll ();
        String err = mkReadStream (useStdErr).ReadAll ();
        DbgTrace ("Captured stdout: {}"_f, out);
        DbgTrace ("Captured stderr: {}"_f, err);
        Throw (Exception{e.fFailureMessage, err, e.fExitStatus, e.fTermSignal});
        Throw (Exception{this->fArgs_.As<String> (), "{}: output: {}, stderr: {}"_f(e.As<String> (), out, err)});
    }
    catch (...) {
        String out = mkReadStream (useStdOut).ReadAll ();
        String err = mkReadStream (useStdErr).ReadAll ();
        DbgTrace ("Captured stdout: {}"_f, out);
        DbgTrace ("Captured stderr: {}"_f, err);
        exception_ptr e = current_exception ();
        Throw (NestedException{"{} (stderr: {})"_f(e, err), e});
    }
}

ProcessRunner::BackgroundProcess ProcessRunner::RunInBackground (const InputStream::Ptr<byte>& in, const OutputStream::Ptr<byte>& out,
                                                                 const OutputStream::Ptr<byte>& error) const
{
    TraceContextBumper ctx{"ProcessRunner::RunInBackground"};
    if (fOptions_.fDetached) {
        Require (in == nullptr and out == nullptr and error == nullptr); // may lift this restriction in future releases --LGP 2026-01-16
    }
    BackgroundProcess result;
    auto [runnable, prDetails]          = CreateDetailedRunnable_ (in, out, error);
    result.fRep_->fDetailedRunnableRep_ = prDetails;
    if (fOptions_.fDetached) {
        runnable ();
    }
    else {
        result.fRep_->fProcessRunner = Thread::New (runnable, Thread::eAutoStart, "ProcessRunner background thread"sv);
    }
    return result;
}

ProcessRunner::BackgroundProcess ProcessRunner::RunInBackground (ProgressMonitor::Updater /*progress*/) const
{
    TraceContextBumper ctx{"ProcessRunner::RunInBackground"}; // DEPRECATED OVERLOAD
    BackgroundProcess  result;
    auto [runnable, prDetails]          = CreateDetailedRunnable_ (fStdIn_, fStdOut_, fStdErr_);
    result.fRep_->fDetailedRunnableRep_ = prDetails;
    if (fOptions_.fDetached) {
        runnable ();
    }
    else {
        result.fRep_->fProcessRunner = Thread::New (runnable, Thread::eAutoStart, "ProcessRunner background thread"sv);
    }
    return result;
}

ProcessRunner::BackgroundProcess ProcessRunner::RunInBackground (const Streams::InputStream::Ptr<byte>&    in,
                                                                 const Streams::OutputStream::Ptr<byte>&   out,
                                                                 const Streams::OutputStream::Ptr<byte>&   error,
                                                                 [[maybe_unused]] ProgressMonitor::Updater progress) const
{
    TraceContextBumper ctx{"ProcessRunner::RunInBackground"}; // DEPRECATED OVERLOAD
    return RunInBackground (in, out, error);
}

[[deprecated ("Since Stroika v3.0d23d")]] void ProcessRunner::Run (const Streams::InputStream::Ptr<byte>&  in,
                                                                   const Streams::OutputStream::Ptr<byte>& out,
                                                                   const Streams::OutputStream::Ptr<byte>& error,
                                                                   ProgressMonitor::Updater /*progress*/, Time::DurationSeconds timeout) const
{
    TraceContextBumper ctx{"ProcessRunner::Run"}; // DEPRECATED OVERLOAD
    return Run (in, out, error, timeout);
}
[[deprecated ("Since Stroika v3.0d23d")]] tuple<Characters::String, Characters::String>
ProcessRunner::Run (const Characters::String& cmdStdInValue, const StringOptions& stringOpts, ProgressMonitor::Updater /*progress*/,
                    Time::DurationSeconds timeout) const
{
    TraceContextBumper ctx{"ProcessRunner::Run"}; // DEPRECATED OVERLOAD
    return Run (cmdStdInValue, stringOpts, timeout);
}

#if qStroika_Platform_MacOS
namespace {
    void closefrom_ (int lowfd)
    {
        DIR* dir = ::opendir ("/dev/fd");
        if (dir == nullptr) {
            // Fallback to a blind loop if /dev/fd isn't accessible
            int maxFD = ::getdtablesize ();
            for (int i = lowfd; i < maxFD; i++) {
                ::close (i);
            }
            return;
        }
        for (struct dirent* entry; (entry = ::readdir (dir)) != nullptr;) {
            char* endptr = nullptr;
            long  fd     = ::strtol (entry->d_name, &endptr, 10);
            // Ensure it's a valid numerical file descriptor
            if (*endptr == '\0' and fd >= lowfd and fd != ::dirfd (dir)) {
                ::close (static_cast<int> (fd));
            }
        }
        ::closedir (dir);
    }
}
#endif

#if qStroika_Platform_POSIX
// @todo Good Candidate for REWRITE - this is a MESS!
void ProcessRunner::Process_Runner_POSIX_ (const shared_ptr<DetailedRunnableRep_>& runneeDetails, const optional<filesystem::path>& executable,
                                           const CommandLine& cmdLine, const ProcessRunner::Options& options, const InputStream::Ptr<byte>& in,
                                           const OutputStream::Ptr<byte>& out, const OutputStream::Ptr<byte>& err)
{
    optional<mode_t>   umask  = options.fChildUMask;
    filesystem::path   useCWD = options.fWorkingDirectory.value_or (IO::FileSystem::WellKnownLocations::GetTemporary ());
    TraceContextBumper ctx{"{}::Process_Runner_POSIX_", Stroika_Foundation_Debug_OptionalizeTraceArgs (
                                                            "...,cmdLine='{}',currentDir='{}',..."_f, cmdLine,
                                                            String{useCWD}.LimitLength (50, StringShorteningPreference::ePreferKeepRight))};

    // track the last few bytes of stderr to include in possible exception messages
    Stroika_ATTRIBUTE_INDETERMINATE char trailingStderrBuf[256];
    char*                                trailingStderrBufNextByte2WriteAt = begin (trailingStderrBuf);
    size_t                               trailingStderrBufNWritten{};

    /*
     *  NOTE:
     *      From http://linux.die.net/man/2/pipe
     *          "The array pipefd is used to return two file descriptors referring to the ends
     *          of the pipe. pipefd[0] refers to the read end of the pipe. pipefd[1] refers to
     *          the write end of the pipe"
     */
    array<int, 2>           jStdin{-1, -1};
    array<int, 2>           jStdout{-1, -1};
    array<int, 2>           jStderr{-1, -1};
    [[maybe_unused]] auto&& cleanup = Finally ([&] () noexcept {
        ::CLOSE_ (jStdin[0]);
        ::CLOSE_ (jStdin[1]);
        ::CLOSE_ (jStdout[0]);
        ::CLOSE_ (jStdout[1]);
        ::CLOSE_ (jStderr[0]);
        ::CLOSE_ (jStderr[1]);
    });
    if (in) {
        jStdin = MakePipe_ ();
#if qStroika_Platform_MacOS
        /*
         *  POSIX has the SIGPIPE a write raises sent to the thread that wrote, which WriteRaisingNoSIGPIPE_ relies on - but macOS
         *  (seen through 26.5) sends it to the process, where any thread not blocking SIGPIPE may take it, and end the process.
         *  So there, the pipe this process writes the child's input to raises none.
         */
        ThrowPOSIXErrNoIfNegative (::fcntl (jStdin[1], F_SETNOSIGPIPE, 1));
#endif
    }
    else {
        // /dev/null is not close-on-exec, unlike the pipes: another program holding it blocks nothing, and it may be this process's
        // own 0, 1 or 2 (if closed), where a dup2 onto itself need not clear the flag
        jStdin[0] = ::open ("/dev/null", O_RDONLY);
    }
    if (out) {
        jStdout = MakePipe_ ();
    }
    else {
        jStdout[1] = ::open ("/dev/null", O_WRONLY);
    }
    if (err) {
        jStderr = MakePipe_ ();
    }
    else {
        jStderr[1] = ::open ("/dev/null", O_WRONLY);
    }
    // assert cuz code below needs to be more careful if these can overlap 0..2
    Assert (in == nullptr or (jStdin[0] >= 3 and jStdin[1] >= 3));
    Assert (out == nullptr or (jStdout[0] >= 3 and jStdout[1] >= 3));
    Assert (err == nullptr or (jStderr[0] >= 3 and jStderr[1] >= 3));
    DbgTrace ("jStdout[0-CHILD] = {} and jStdout[1-PARENT] = {}"_f, jStdout[0], jStdout[1]);

    /*
     *  Note: Important to do all this code before the fork, because once we fork, we, lose other threads
     *  but share copy of RAM, so they COULD have mutexes locked! And we could deadlock waiting on them, so after
     *  fork, we are VERY limited as to what we can safely do.
     */
    const char* thisEXEPath_cstr = nullptr;
    char**      thisEXECArgv     = nullptr;

    String2ContigArrayCStrs_<char> execDataArgs{
        cmdLine.GetArguments ().Map<Iterable<string>> ([] (auto si) { return si.AsNarrowSDKString (); })};
    // the program run: executable, if given - else args[0], which is in either case the name the program sees as its argv[0]
    thisEXEPath_cstr = executable ? executable->c_str () : execDataArgs.fBytesBuffer.data ();
    thisEXECArgv     = execDataArgs.fPtrsBuffer.data ();

    /*
     *  The child's environment, if Options::fEnvironment gives it one. Then a program named without a directory is looked for
     *  in the child's PATH, as env (1) would run it - and then, as posix_spawnp and execvp look, in this process's.
     */
    optional<Mapping<SDKString, SDKString>>    childEnvironment = ChildEnvironment_ (options);
    unique_ptr<String2ContigArrayCStrs_<char>> childEnvironmentBlock;
    char**                                     childEnviron = nullptr; // nullptr: this process's
    filesystem::path                           childEXEPath;
    if (childEnvironment) {
        childEnvironmentBlock = make_unique<String2ContigArrayCStrs_<char>> (EnvironmentStrings_ (*childEnvironment));
        childEnviron          = childEnvironmentBlock->fPtrsBuffer.data ();
        if (string_view{thisEXEPath_cstr}.find ('/') == string_view::npos) {
            Sequence<filesystem::path> childPath;
            if (optional<SDKString> p = childEnvironment->Lookup (SDKSTR ("PATH"))) {
                childPath = String::FromSDKString (*p).Tokenize ({':'}).Map<Sequence<filesystem::path>> (
                    [] (const String& dir) { return dir.As<filesystem::path> (); });
            }
            if (optional<filesystem::path> exe = FindExecutableInPath (thisEXEPath_cstr, childPath + kPath ())) {
                childEXEPath     = *exe;
                thisEXEPath_cstr = childEXEPath.c_str ();
            }
        }
    }

    const bool spawn = qPosixSpawnCanSetUpChild_ and not umask; // @see qPosixSpawnCanSetUpChild_

    /*
     *  If the file is not accessible, and using fork/exec, we wont find that out til the execvp,
     *  and then there wont be a good way to propagate the error back to the caller.
     *
     *  @todo for now - this code only checks access for absolute/full path, and we should also check using
     *        PATH and https://linux.die.net/man/3/execvp confstr(_CS_PATH)
     */
    if (not spawn and thisEXEPath_cstr[0] == '/' and ::access (thisEXEPath_cstr, R_OK | X_OK) < 0) {
        errno_t e = errno; // save in case overwritten
        if constexpr (USE_NOISY_TRACE_IN_THIS_MODULE_) {
            DbgTrace ("failed to access exe path so throwing: exe path='{}'"_f, String::FromNarrowSDKString (thisEXEPath_cstr));
        }
        ThrowPOSIXErrNo (e);
    }

    pid_t childPID{};
#if qPosixSpawnCanSetUpChild_
    if (spawn) {
        childPID = SpawnChild_ (thisEXEPath_cstr, thisEXECArgv, childEnviron == nullptr ? environ : childEnviron, useCWD.c_str (),
                                {jStdin[0], jStdout[1], jStderr[1]}, options.fDetached);
    }
    else
#endif
    {
        childPID = DoFork_ ();
        ThrowPOSIXErrNoIfNegative (childPID);
        if (childPID == 0) {
            if (umask) {
                (void)::umask (*umask);
            }
            try {
                /*
                 *  In child process. Don't DBGTRACE here, or do anything that could raise an exception. In the child process
                 *  this would be bad...
                 */
                DISABLE_COMPILER_GCC_WARNING_START ("GCC diagnostic ignored \"-Wunused-result\"")
                (void)::chdir (useCWD.c_str ());
                DISABLE_COMPILER_GCC_WARNING_END ("GCC diagnostic ignored \"-Wunused-result\"")
                if (options.fDetached) {
                    /*
                     *  See http://pubs.opengroup.org/onlinepubs/007904875/functions/setsid.html
                     *  This is similar to setpgrp () but makes doing setpgrp unnecessary.
                     *  This is also similar to setpgid (0, 0) - but makes doing that unneeded.
                     *
                     *  Avoid signals like SIGHUP when the terminal session ends as well as potentially SIGTTIN and SIGTTOU
                     *
                     *  @see http://stackoverflow.com/questions/8777602/why-must-detach-from-tty-when-writing-a-linux-daemon
                     *
                     *  Tried using 
                     *      #if defined _DEFAULT_SOURCE
                     *              daemon (0, 0);
                     *      #endif
                     *      to workaround systemd defaulting to KillMode=control-group
                     */
                    (void)::setsid ();
                }
                {
                    /*
                     *  move arg stdin/out/err to 0/1/2 file-descriptors. Don't bother with variants that can handle errors/exceptions cuz we cannot really here...
                     */
                    int useSTDIN  = jStdin[0];
                    int useSTDOUT = jStdout[1];
                    int useSTDERR = jStderr[1];
                    Assert (useSTDIN >= 0 and useSTDOUT >= 0 and useSTDERR >= 0); // parent can have -1 FDs, but child always has legit FDs
                    ::close (0);
                    ::close (1);
                    ::close (2);
                    ::dup2 (useSTDIN, 0);
                    ::dup2 (useSTDOUT, 1);
                    ::dup2 (useSTDERR, 2);
                    ::close (jStdin[0]);
                    ::close (jStdin[1]);
                    ::close (jStdout[0]);
                    ::close (jStdout[1]);
                    ::close (jStderr[0]);
                    ::close (jStderr[1]);
                }
                constexpr bool kCloseAllExtraneousFDsInChild_ = true;
                if (kCloseAllExtraneousFDsInChild_) {
                    // close all but stdin, stdout, and stderr in child fork
#if qStroika_Platform_MacOS
                    ::closefrom_ (3);
#else
                    ::closefrom (3);
#endif
                }
                {
                    /*
                     *  The program starts with the signal state a shell would give it, not this process's: SIGPIPE's default action
                     *  - this process may ignore it, for its own writes, and an ignored signal stays ignored across exec - and no
                     *  signal blocked, as the forking thread's mask would carry over too. Not every ignored signal: an ignored
                     *  SIGHUP is how nohup has its program survive a hangup.
                     */
                    struct sigaction defaultAction{};
                    defaultAction.sa_handler = SIG_DFL;
                    (void)::sigaction (SIGPIPE, &defaultAction, nullptr);
                    sigset_t noSignals;
                    (void)sigemptyset (&noSignals); // not ::sigemptyset - a macro on macOS
                    (void)::sigprocmask (SIG_SETMASK, &noSignals, nullptr);
                }
                if (childEnviron != nullptr) {
                    environ = childEnviron; // which execvp passes
                }
                [[maybe_unused]] int r = ::execvp (thisEXEPath_cstr, thisEXECArgv);
#if USE_NOISY_TRACE_IN_THIS_MODULE_
                {
                    ofstream myfile;
                    myfile.open ("/tmp/Stroika-ProcessRunner-Exec-Failed-Debug-File.txt");
                    myfile << "thisEXEPath_cstr = " << thisEXEPath_cstr << endl;
                    myfile << "r = " << r << " and errno = " << errno << endl;
                }
#endif
                ::_exit (EXIT_FAILURE);
            }
            catch (...) {
                ::_exit (EXIT_FAILURE);
            }
        }
    }
    // we got here, the spawn succeeded, or the fork succeeded, and we are the parent process
    Assert (childPID > 0);
    int status     = 0;
    int waitResult = 0;
    try {
        constexpr size_t kStackBufReadAtATimeSize_ = 10 * 1024;

        if constexpr (USE_NOISY_TRACE_IN_THIS_MODULE_) {
            DbgTrace ("In Parent Fork: child process PID={}"_f, childPID);
        }
        if (runneeDetails != nullptr) {
            runneeDetails->rwget ()->fRunningPID = childPID;
        }
        /*
         * WE ARE PARENT
         */
        int& useSTDIN  = jStdin[1];
        int& useSTDOUT = jStdout[0];
        int& useSTDERR = jStderr[0];
        {
            CLOSE_ (jStdin[0]);
            CLOSE_ (jStdout[1]);
            CLOSE_ (jStderr[1]);
        }

        // To incrementally read from stderr and stderr as we write to stdin, we must assure
        // our pipes are non-blocking
        if (useSTDIN != -1) {
            ThrowPOSIXErrNoIfNegative (::fcntl (useSTDIN, F_SETFL, fcntl (useSTDIN, F_GETFL, 0) | O_NONBLOCK));
        }
        if (useSTDOUT != -1) {
            ThrowPOSIXErrNoIfNegative (::fcntl (useSTDOUT, F_SETFL, fcntl (useSTDOUT, F_GETFL, 0) | O_NONBLOCK));
        }
        if (useSTDERR != -1) {
            ThrowPOSIXErrNoIfNegative (::fcntl (useSTDERR, F_SETFL, fcntl (useSTDERR, F_GETFL, 0) | O_NONBLOCK));
        }

        // Throw if any errors except EINTR (which is ignored) or EAGAIN (would block)
        auto readALittleFromProcess = [&] (int fd, const OutputStream::Ptr<byte>& stream, bool write2StdErrCache, bool* eof = nullptr,
                                           bool* maybeMoreData = nullptr) -> void {
            if (fd == -1) {
                if (maybeMoreData != nullptr) {
                    *maybeMoreData = false;
                }
                if (eof != nullptr) {
                    *eof = true;
                }
                return;
            }
            Stroika_ATTRIBUTE_INDETERMINATE uint8_t buf[kStackBufReadAtATimeSize_];
            int                                     nBytesRead = 0; // int cuz we must allow for errno = EAGAIN error result = -1,
#if USE_NOISY_TRACE_IN_THIS_MODULE_
            int skipedThisMany{};
#endif
            while ((nBytesRead = ::read (fd, buf, sizeof (buf))) > 0) {
                Assert (nBytesRead <= sizeof (buf));
                if (stream != nullptr) {
                    stream.Write (span{buf, static_cast<size_t> (nBytesRead)});
                }
                if (write2StdErrCache) {
                    for (size_t i = 0; i < nBytesRead; ++i) {
                        Assert (&trailingStderrBuf[0] <= trailingStderrBufNextByte2WriteAt and trailingStderrBufNextByte2WriteAt < end (trailingStderrBuf));
                        *trailingStderrBufNextByte2WriteAt = buf[i];
                        ++trailingStderrBufNWritten;
                        ++trailingStderrBufNextByte2WriteAt;
                        if (trailingStderrBufNextByte2WriteAt == end (trailingStderrBuf)) {
                            trailingStderrBufNextByte2WriteAt = begin (trailingStderrBuf);
                        }
                        Assert (&trailingStderrBuf[0] <= trailingStderrBufNextByte2WriteAt and trailingStderrBufNextByte2WriteAt < end (trailingStderrBuf));
                    }
                }
#if USE_NOISY_TRACE_IN_THIS_MODULE_
                if (errno == EAGAIN) {
                    // If we get lots of EAGAINS, just skip logging them to avoid spamming the tracelog
                    if (skipedThisMany++ < 100) {
                        continue;
                    }
                    else {
                        DbgTrace ("skipped {} spamming EAGAINs"_f, skipedThisMany);
                        skipedThisMany = 0;
                    }
                }
                buf[(nBytesRead == std::size (buf)) ? (std::size (buf) - 1) : nBytesRead] = '\0';
                DbgTrace ("read from process (fd={}) nBytesRead = {}: {}"_f, fd, nBytesRead,
                          String::FromNarrowSDKString (reinterpret_cast<const char*> (buf)));
#endif
            }
            if constexpr (USE_NOISY_TRACE_IN_THIS_MODULE_) {
                DbgTrace ("from (fd={}) nBytesRead = {}, errno={}"_f, fd, nBytesRead, errno);
            }
            if (nBytesRead < 0) {
                if (errno != EINTR and errno != EAGAIN) {
                    ThrowPOSIXErrNo (errno);
                }
            }
            if (eof != nullptr) {
                *eof = (nBytesRead == 0);
            }
            if (maybeMoreData != nullptr) {
                *maybeMoreData = (nBytesRead > 0) or (nBytesRead < 0 and errno == EINTR);
            }
        };
        auto readSoNotBlocking = [&] (int fd, const OutputStream::Ptr<byte>& stream, bool write2StdErrCache) {
            bool maybeMoreData = true;
            while (maybeMoreData) {
                readALittleFromProcess (fd, stream, write2StdErrCache, nullptr, &maybeMoreData);
            }
        };
        auto readTilEOF = [&] (int fd, const OutputStream::Ptr<byte>& stream, bool write2StdErrCache) {
            if (fd == -1) {
                return;
            }
            WaitForIOReady waiter{fd};
            bool           eof = false;
            while (not eof) {
                (void)waiter.WaitQuietly (1s);
                readALittleFromProcess (fd, stream, write2StdErrCache, &eof);
            }
        };

        if (options.fDetached) {
            Assert (in == nullptr and useSTDOUT == -1 and useSTDERR == -1); // so should skip read/write
        }

        if (in != nullptr) {
            Stroika_ATTRIBUTE_INDETERMINATE byte stdinBuf[kStackBufReadAtATimeSize_];
            // read to 'in' til it reaches EOF (returns 0). But don't fully block, cuz we want to at least trickle in the stdout/stderr data
            // even if no input is ready to send to child.
            //
            // The child may end its input before taking all of it - exiting early, as head can. That is its choice, so the rest is not
            // sent, and the run goes on to the child's output and exit status - as Python's and Go's do.
            bool childEndedItsInput = false;
            while (not childEndedItsInput) {
                if (optional<span<byte>> bytesReadFromStdIn = in.ReadNonBlocking (span{stdinBuf})) {
                    Assert (bytesReadFromStdIn->size () <= std::size (stdinBuf));
                    if (bytesReadFromStdIn->empty ()) {
                        break;
                    }
                    else {
                        const byte* e = bytesReadFromStdIn->data () + bytesReadFromStdIn->size ();
                        for (const byte* i = bytesReadFromStdIn->data (); i != e;) {
                            // read stuff from stdout, stderr while pushing to stdin, so that we don't get the PIPE buf too full
                            readSoNotBlocking (useSTDOUT, out, false);
                            readSoNotBlocking (useSTDERR, err, true);
                            int bytesWritten = ThrowPOSIXErrNoIfNegative (Handle_ErrNoResultInterruption ([useSTDIN, i, e, &childEndedItsInput] () {
                                int tmp = static_cast<int> (WriteRaisingNoSIGPIPE_ (useSTDIN, i, e - i));
                                // NOTE: https://linux.die.net/man/2/write appears to indicate on pipe full, write could return 0, or < 0 with errno = EAGAIN, or EWOULDBLOCK
                                if (tmp < 0 and (errno == EAGAIN or errno == EWOULDBLOCK)) {
                                    tmp = 0;
                                }
                                else if (tmp < 0 and errno == EPIPE) {
                                    childEndedItsInput = true; // the child closed its end of the pipe
                                    tmp                = 0;
                                }
                                return tmp;
                            }));
                            if (childEndedItsInput) {
                                break;
                            }
                            Assert (bytesWritten >= 0);
                            Assert (bytesWritten <= (e - i));
                            i += bytesWritten;
                            if (bytesWritten == 0) {
                                // don't busy wait, but not clear how long to wait? Maybe should only sleep if readSoNotBlocking above returns no change
                                //
                                // OK - this is clearly wrong - @see https://github.com/SophistSolutions/Stroika/issues/725 (STK-589) - Fix performance of ProcessRunner - use select / poll instead of sleep when write to pipe returns 0
                                //
                                Sleep (1ms);
                            }
                        }
                    }
                }
                else {
                    // nothing on input stream, so pull from stdout, stderr, and wait a little to avoid busy-waiting
                    readSoNotBlocking (useSTDOUT, out, false);
                    readSoNotBlocking (useSTDERR, err, true);
                    Sleep (100ms);
                }
            }
        }
        // in case child process reads from its STDIN to EOF
        CLOSE_ (useSTDIN);

        readTilEOF (useSTDOUT, out, false);
        readTilEOF (useSTDERR, err, true);

        //  Wait for child if not detached (future versions might handle differently, we mix detached with not waiting for child to finish in this routine)
        if (not options.fDetached) {
            // reaped holding the child state's lock, and marked gone in the same step (@see DetailedRunnableState_::fChildGone)
            auto reapIfExited = [&] () -> int {
                if (runneeDetails == nullptr) {
                    return ::waitpid (childPID, &status, WNOHANG);
                }
                auto child  = runneeDetails->rwget ();
                int  result = ::waitpid (childPID, &status, WNOHANG);
                if (result != 0) {
                    child->fChildGone = true; // reaped - or failed, so no child of ours to signal either way
                }
                return result;
            };
            // polled, between sleeps: a blocking waitpid sees an abort only if its signal comes once it has blocked (#1195)
            Time::DurationSeconds pollEvery = 1ms;
            while ((waitResult = reapIfExited ()) == 0) {
                Sleep (pollEvery);
                pollEvery = min<Time::DurationSeconds> (pollEvery * 2, 100ms);
            }
        }
    }
    catch (...) {
        // an abort, or a failure passing its input or output: leave the child neither running nor unreaped (as on Windows) - reaped
        // holding the child state's lock, and marked gone in the same step (@see DetailedRunnableState_::fChildGone)
        if (not options.fDetached) {
            auto killAndReap = [childPID] () {
                (void)::kill (childPID, SIGKILL);
                while (::waitpid (childPID, nullptr, 0) < 0 and errno == EINTR) {
                }
            };
            if (runneeDetails == nullptr) {
                killAndReap ();
            }
            else {
                auto child = runneeDetails->rwget ();
                killAndReap ();
                child->fChildGone = true;
            }
        }
        ReThrow ();
    }
    // throw / warn if result other than child exited normally
    if (not options.fDetached) {
        // a failed waitpid (ECHILD: SIGCHLD ignored, so the child reaped already) leaves no exit status to report; thrown here,
        // outside the try, so its catch never kills a PID that may have been reused
        ThrowPOSIXErrNoIfNegative (waitResult);
        Assert (waitResult == childPID);
        if (runneeDetails != nullptr) {
            runneeDetails->rwget ()->fProcessResult = ProcessRunner::ProcessResultType{
                WIFEXITED (status) ? WEXITSTATUS (status) : optional<int>{}, WIFSIGNALED (status) ? WTERMSIG (status) : optional<int>{}};
        }
        else if (not WIFEXITED (status) or WEXITSTATUS (status) != 0) {
            // @todo fix this message
            DbgTrace ("childPID={}, waitResult={}, status={}, WIFEXITED={}, WEXITSTATUS={}, WIFSIGNALED={}"_f, static_cast<int> (childPID),
                      waitResult, status, WIFEXITED (status), WEXITSTATUS (status), WIFSIGNALED (status));
            StringBuilder stderrMsg;
            if (trailingStderrBufNWritten > std::size (trailingStderrBuf)) {
                stderrMsg << "..."sv;
                stderrMsg << String::FromLatin1 (Memory::ConstSpan (span{trailingStderrBufNextByte2WriteAt, end (trailingStderrBuf)}));
            }
            stderrMsg << String::FromLatin1 (Memory::ConstSpan (span{begin (trailingStderrBuf), trailingStderrBufNextByte2WriteAt}));
            Throw (ProcessRunner::Exception{"Spawned program"sv, stderrMsg.str (), WIFEXITED (status) ? WEXITSTATUS (status) : optional<uint8_t>{},
                                            WIFSIGNALED (status) ? WTERMSIG (status) : optional<uint8_t>{}});
        }
    }
}
#endif

#if qStroika_Platform_Windows
void ProcessRunner::Process_Runner_Windows_ (const shared_ptr<DetailedRunnableRep_>& runneeDetails, const optional<filesystem::path>& executable,
                                             const CommandLine& cmdLine, const ProcessRunner::Options& options, const InputStream::Ptr<byte>& in,
                                             const OutputStream::Ptr<byte>& out, const OutputStream::Ptr<byte>& err)
{
    filesystem::path useCWD = options.fWorkingDirectory.value_or (IO::FileSystem::WellKnownLocations::GetTemporary ());
    TraceContextBumper ctx{"{}::Process_Runner_Windows_", Stroika_Foundation_Debug_OptionalizeTraceArgs (
                                                              "...,cmdLine='{}',currentDir={},..."_f, cmdLine,
                                                              String{useCWD}.LimitLength (50, StringShorteningPreference::ePreferKeepRight))};

    /*
     *  o   Build directory into which we can copy the JAR file plugin,
     *  o   create STDIN/STDOUT file handles to send/grab results
     *  o   Run the process, waiting for it to finish.
     *  o   Grab results from STDOUT file.
     *  o   Cleanup created directory.
     */

    // use AutoHANDLE so these are automatically closed at the end of the procedure, whether it ends normally or via
    // exception.
    AutoHANDLE_ jStdin[2]{INVALID_HANDLE_VALUE, INVALID_HANDLE_VALUE};
    AutoHANDLE_ jStdout[2]{INVALID_HANDLE_VALUE, INVALID_HANDLE_VALUE};
    AutoHANDLE_ jStderr[2]{INVALID_HANDLE_VALUE, INVALID_HANDLE_VALUE};

    PROCESS_INFORMATION processInfo{};
    processInfo.hProcess = INVALID_HANDLE_VALUE;
    processInfo.hThread  = INVALID_HANDLE_VALUE;

    // closed holding the child state's lock, and marked gone in the same step: once closed, the child's PID may be another process's
    // (@see DetailedRunnableState_::fChildGone)
    auto closeProcessHandles = [&] () {
        auto close = [&] () {
            SAFE_HANDLE_CLOSER_ (&processInfo.hProcess);
            SAFE_HANDLE_CLOSER_ (&processInfo.hThread);
        };
        if (runneeDetails == nullptr) {
            close ();
        }
        else {
            auto child = runneeDetails->rwget ();
            close ();
            child->fChildGone = true;
        }
    };

    try {
        {
            SECURITY_DESCRIPTOR sd{};
            Verify (::InitializeSecurityDescriptor (&sd, SECURITY_DESCRIPTOR_REVISION));
            Verify (::SetSecurityDescriptorDacl (&sd, true, 0, false));
            SECURITY_ATTRIBUTES sa = {sizeof (SECURITY_ATTRIBUTES), &sd, true};
            if (in) {
                Verify (::CreatePipe (&jStdin[1], &jStdin[0], &sa, kPipeBufSize_));
            }
            if (out) {
                Verify (::CreatePipe (&jStdout[1], &jStdout[0], &sa, kPipeBufSize_));
            }
            if (err) {
                Verify (::CreatePipe (&jStderr[1], &jStderr[0], &sa, kPipeBufSize_));
            }
            /*
             *  Make sure the ends of the pipe WE hang onto are not inheritable, because otherwise the READ
             *  wont return EOF (until the last one is closed).
             */
            if (in) {
                jStdin[0].ReplaceHandleAsNonInheritable ();
            }
            if (out) {
                jStdout[1].ReplaceHandleAsNonInheritable ();
            }
            if (err) {
                jStderr[1].ReplaceHandleAsNonInheritable ();
            }
        }

        STARTUPINFOEX startInfo{
            .StartupInfo = {
                .cb = sizeof (STARTUPINFOEX), .dwFlags = STARTF_USESTDHANDLES, .hStdInput = jStdin[1], .hStdOutput = jStdout[0], .hStdError = jStderr[0]}};

        DWORD createProcFlags{NORMAL_PRIORITY_CLASS};
        if (options.fCreateNoWindow) {
            createProcFlags |= CREATE_NO_WINDOW;
        }
        else if (options.fDetached) {
            // DETACHED_PROCESS ignored if CREATE_NO_WINDOW
            createProcFlags |= DETACHED_PROCESS;
        }

        /*
         *  The child inherits the stdin, stdout and stderr given it (the pipes above), and no other handle - as the POSIX child
         *  closes all but those (closefrom). CreateProcess's bInheritHandles alone passes it every inheritable handle in this
         *  process: another thread's child's pipe, or the pipe this process's own output goes to - which the child then holds
         *  open as long as it runs (a detached one, as long as it likes), so the reader at its other end waits for it.
         *  PROC_THREAD_ATTRIBUTE_HANDLE_LIST names those it gets.
         */
        HANDLE inherited[3];
        DWORD  nInherited{0};
        for (HANDLE h : {startInfo.StartupInfo.hStdInput, startInfo.StartupInfo.hStdOutput, startInfo.StartupInfo.hStdError}) {
            if (h != INVALID_HANDLE_VALUE) {
                inherited[nInherited++] = h;
            }
        }
        vector<byte>                 attributesBuffer;
        LPPROC_THREAD_ATTRIBUTE_LIST attributes{nullptr};
        [[maybe_unused]] auto&&      cleanup = Finally ([&] () noexcept {
            if (attributes != nullptr) {
                ::DeleteProcThreadAttributeList (attributes);
            }
        });
        if (nInherited != 0) {
            SIZE_T size{};
            (void)::InitializeProcThreadAttributeList (nullptr, 1, 0, &size); // fails, saying the size it needs
            attributesBuffer.resize (size);
            Execution::Platform::Windows::ThrowIfZeroGetLastError (
                ::InitializeProcThreadAttributeList (reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST> (attributesBuffer.data ()), 1, 0, &size));
            attributes = reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST> (attributesBuffer.data ());
            Execution::Platform::Windows::ThrowIfZeroGetLastError (::UpdateProcThreadAttribute (
                attributes, 0, PROC_THREAD_ATTRIBUTE_HANDLE_LIST, inherited, nInherited * sizeof (HANDLE), nullptr, nullptr));
            startInfo.lpAttributeList = attributes;
            createProcFlags |= EXTENDED_STARTUPINFO_PRESENT;
        }

        {
            bool bInheritHandles = nInherited != 0;

            Stroika_ATTRIBUTE_INDETERMINATE TCHAR cmdLineBuf[32768]; // crazy MSFT definition! - why this should need to be non-const!
            Characters::CString::Copy (cmdLineBuf, std::size (cmdLineBuf), cmdLine.As<String> ().AsSDKString ().c_str ());

            optional<Mapping<SDKString, SDKString>> childEnvironment = ChildEnvironment_ (options);

            // CreateProcess never searches the PATH for its lpApplicationName, so a program named without a directory is looked
            // for here: in the child's PATH, if Options::fEnvironment gives it one, then in this process's - as POSIX does.
            optional<filesystem::path> useEXEPath = executable;
            if (useEXEPath and not useEXEPath->has_parent_path ()) {
                Sequence<filesystem::path> childPath;
                if (childEnvironment) {
                    if (optional<SDKString> p = childEnvironment->Lookup (SDKSTR ("PATH"))) {
                        childPath = String::FromSDKString (*p).Tokenize ({';'}).Map<Sequence<filesystem::path>> (
                            [] (const String& dir) { return dir.As<filesystem::path> (); });
                    }
                }
                if (optional<filesystem::path> exe = FindExecutableInPath (*useEXEPath, childPath + kPath ())) {
                    useEXEPath = *exe;
                }
            }

            // WARN if EXE not in path...
            if constexpr (qStroika_Foundation_Debug_AssertionsChecked) {
                if (not useEXEPath) {
                    // not sure we want to do this? - since first thing could be magic interpreted by shell, like set
                    auto cmdArgs = cmdLine.GetArguments ();
                    if (cmdArgs.size () >= 1) {
                        filesystem::path exe2Find = cmdArgs[0].As<filesystem::path> ();
                        if (!FindExecutableInPath (exe2Find)) {
                            DbgTrace ("Warning: Cannot find exe '{}' in PATH ({})"_f, exe2Find, kPath ());
                        }
                    }
                }
            }

            unique_ptr<String2ContigArrayCStrs_<SDKChar>> envBuffer;
            LPVOID                                        lpEnvironment = nullptr;
            if (childEnvironment) {
                envBuffer = make_unique<String2ContigArrayCStrs_<SDKChar>> (EnvironmentStrings_ (SortedAsWindowsRequires_ (*childEnvironment)));
                lpEnvironment = envBuffer->fBytesBuffer.data (); // need to adjust createProcFlags for type used...
                if constexpr (same_as<SDKChar, wchar_t>) {
                    createProcFlags |= CREATE_UNICODE_ENVIRONMENT;
                }
            }

            // see https://learn.microsoft.com/en-us/windows/win32/api/processthreadsapi/nf-processthreadsapi-createprocessa
            // for complex rules for interpreting nullptr in appname (first) arg, and cmdLineBuf... But mostly - the idea - is
            // it runs the search path algorithm and tries to do the right thing
            Execution::Platform::Windows::ThrowIfZeroGetLastError (
                ::CreateProcess (useEXEPath == nullopt ? nullptr : useEXEPath->c_str (), cmdLineBuf, nullptr, nullptr, bInheritHandles,
                                 createProcFlags, lpEnvironment, useCWD.c_str (), &startInfo.StartupInfo, &processInfo));
        }

        if (runneeDetails != nullptr) {
            runneeDetails->rwget ()->fRunningPID = processInfo.dwProcessId;
        }

        {
            /*
             * Remove our copy of the stdin/stdout/stderr which belong to the child (so EOF will work properly).
             */
            jStdin[1].Close ();
            jStdout[0].Close ();
            jStderr[0].Close ();
        }

        AutoHANDLE_& useSTDIN = jStdin[0];
        Assert (jStdin[1] == INVALID_HANDLE_VALUE);
        AutoHANDLE_& useSTDOUT = jStdout[1];
        Assert (jStdout[0] == INVALID_HANDLE_VALUE);
        AutoHANDLE_& useSTDERR = jStderr[1];
        Assert (jStderr[0] == INVALID_HANDLE_VALUE);

        constexpr size_t kStackBufReadAtATimeSize_ = 10 * 1024;

        auto readAnyAvailableAndCopy2StreamWithoutBlocking = [] (HANDLE p, const OutputStream::Ptr<byte>& o) {
            if (p == INVALID_HANDLE_VALUE) {
                return;
            }
            byte buf[kReadBufSize_];
#if qUsePeekNamedPipe_
            DWORD nBytesAvail{};
#endif
            DWORD nBytesRead{};
            // Read normally blocks, we don't want to because we may need to write more before it can output
            // and we may need to timeout
            while (
#if qUsePeekNamedPipe_
                ::PeekNamedPipe (p, nullptr, nullptr, nullptr, &nBytesAvail, nullptr) and nBytesAvail != 0 and
#endif
                ::ReadFile (p, buf, sizeof (buf), &nBytesRead, nullptr) and nBytesRead > 0) {
                if (o != nullptr) {
                    o.Write (span{buf, nBytesRead});
                }
                if constexpr (USE_NOISY_TRACE_IN_THIS_MODULE_) {
                    buf[(nBytesRead == std::size (buf)) ? (std::size (buf) - 1) : nBytesRead] = byte{'\0'};
                    DbgTrace ("read from process (fd={}) nBytesRead = {}: {}"_f, p, nBytesRead, buf);
                }
            }
        };

        if (options.fDetached) {
            Assert (useSTDIN == INVALID_HANDLE_VALUE and useSTDOUT == INVALID_HANDLE_VALUE and useSTDERR == INVALID_HANDLE_VALUE); // so should skip read/write
            SAFE_HANDLE_CLOSER_ (&processInfo.hProcess);
            SAFE_HANDLE_CLOSER_ (&processInfo.hThread);
            return;
        }

        Assert (processInfo.hProcess != INVALID_HANDLE_VALUE); // not sure why I have if test here - think throw above should prevent this from being INVALID_HANDLE_VALUE --LGP 2026-01-16
        if (processInfo.hProcess != INVALID_HANDLE_VALUE) {
            {
                {
                    /*
                     * Set the pipe endpoints to non-blocking mode.
                     */
                    auto mkPipeNoWait_ = [] (HANDLE ioHandle) -> void {
                        if (ioHandle != INVALID_HANDLE_VALUE) {
                            DWORD mode = 0;
                            Verify (::GetNamedPipeHandleState (ioHandle, &mode, nullptr, nullptr, nullptr, nullptr, 0));
                            mode |= PIPE_NOWAIT;
                            Verify (::SetNamedPipeHandleState (ioHandle, &mode, nullptr, nullptr));
                        }
                    };
                    mkPipeNoWait_ (useSTDIN);
                    mkPipeNoWait_ (useSTDOUT);
                    mkPipeNoWait_ (useSTDERR);
                }

                /*
                 *  Fill child-process' stdin with the source document.
                 */
                if (in != nullptr) {
                    Stroika_ATTRIBUTE_INDETERMINATE byte stdinBuf[kStackBufReadAtATimeSize_];
                    // blocking read to 'in' til it reaches EOF (returns 0)
                    //
                    // The child may end its input before taking all of it - exiting early, as head can. That is its choice, so the
                    // rest is not sent, and the run goes on to the child's output and exit status - as Python's and Go's do.
                    bool childEndedItsInput = false;
                    while (not childEndedItsInput) {
                        size_t nbytes = in.ReadBlocking (span{stdinBuf}).size ();
                        if (nbytes == 0) {
                            break;
                        }
                        Assert (nbytes <= std::size (stdinBuf));
                        const byte* p = begin (stdinBuf);
                        const byte* e = p + nbytes;
                        while (p < e) {
                            DWORD written = 0;
                            if (::WriteFile (useSTDIN, p, Common::StdCompat::saturating_cast<DWORD> (e - p), &written, nullptr) == 0) {
                                DWORD lastErr = ::GetLastError ();
                                if (lastErr == ERROR_NO_DATA or lastErr == ERROR_BROKEN_PIPE) {
                                    childEndedItsInput = true; // the child closed its end of the pipe ("The pipe is being closed")
                                    break;
                                }
                                // sometimes we fail because the target process hasn't read enough and the pipe is full.
                                // Unfortunately - MSFT doesn't seem to have a single clear error message nor any clear
                                // documentation about what WriteFile () returns in this case... So there maybe other errors
                                // that are innocuous that may cause is to prematurely terminate our 'RunExternalProcess'.
                                //      -- LGP 2009-05-07
                                if (lastErr != ERROR_SUCCESS and lastErr != ERROR_NO_MORE_FILES and lastErr != ERROR_PIPE_BUSY) {
                                    DbgTrace ("in RunExternalProcess_ - throwing {} while fill in stdin"_f, lastErr);
                                    ThrowSystemErrNo (lastErr);
                                }
                            }
                            Assert (written <= static_cast<size_t> (e - p));
                            p += written;
                            // in case we are failing to write to the stdIn because of blocked output on an outgoing pipe
                            if (p < e) {
                                readAnyAvailableAndCopy2StreamWithoutBlocking (useSTDOUT, out);
                                readAnyAvailableAndCopy2StreamWithoutBlocking (useSTDERR, err);
                            }
                            if (p < e and written == 0) {
                                // if we have more to write, but that the target process hasn't consumed it yet - don't spin trying to
                                // send it data - back off a little
                                Sleep (100ms);
                            }
#if 0
                                    // Do timeout handling at a higher level
                                    if (Time::GetTickCount () > timeoutAt) {
                                        DbgTrace (_T ("process timed out (writing initial data) - so throwing up!"));
                                        // then we've timed out - kill the process and DON'T return the partial result!
                                        (void)::TerminateProcess (processInfo.hProcess, -1);    // if it exceeded the timeout - kill it (could already be done by now - in which case - this will be ignored - fine...
                                        Throw (Execution::Platform::Windows::Exception (ERROR_TIMEOUT));
                                    }
#endif
                        }
                    }
                }

                // in case invoked sub-process is reading, and waiting for EOF before processing...
                useSTDIN.Close ();
            }

            /*
             *  Must keep reading while waiting - in case the child emits so much information that it
             *  fills the OS PIPE buffer.
             */
            int timesWaited = 0;
            while (true) {
                /*
                 *  It would be nice to be able to WAIT on the PIPEs - but that doesn't appear to work when they
                 *  are in ASYNCRONOUS mode.
                 *
                 *  So - instead - just wait a very short period, and then retry polling the pipes for more data.
                 *          -- LGP 2006-10-17
                 */
                HANDLE events[1] = {processInfo.hProcess};

                // We don't want to busy wait too much, but if its fast (with java, that's rare ;-)) don't want to wait
                // too long needlessly...
                //
                // Also - its not exactly a busy-wait. Its just a wait between reading stuff to avoid buffers filling. If the
                // process actually finishes, it will change state and the wait should return immediately.
                double remainingTimeout = (timesWaited <= 5) ? 0.1 : 0.5;
                // alertable, so an abort (an APC) wakes it; the catch below then terminates the child
                DWORD waitResult = ::WaitForMultipleObjectsEx (static_cast<DWORD> (std::size (events)), events, false,
                                                               static_cast<int> (remainingTimeout * 1000), true);
                Thread::CheckForInterruption ();
                ++timesWaited;

                readAnyAvailableAndCopy2StreamWithoutBlocking (useSTDOUT, out);
                readAnyAvailableAndCopy2StreamWithoutBlocking (useSTDERR, err);
                switch (waitResult) {
                    case WAIT_OBJECT_0: {
                        if constexpr (USE_NOISY_TRACE_IN_THIS_MODULE_) {
                            DbgTrace ("external process finished (DONE)"_f);
                        }
                        //                              timeoutAt = -1.0f;  // force out of loop
                        goto DoneWithProcess;
                    } break;
                    case WAIT_TIMEOUT: {
                        DbgTrace ("still waiting for external process output (WAIT_TIMEOUT)"_f);
                    }
                }
            }

        DoneWithProcess:
            DWORD processExitCode{};
            Verify (::GetExitCodeProcess (processInfo.hProcess, &processExitCode));

            closeProcessHandles ();

            readAnyAvailableAndCopy2StreamWithoutBlocking (useSTDOUT, out);
            readAnyAvailableAndCopy2StreamWithoutBlocking (useSTDERR, err);

            if (runneeDetails == nullptr) {
                if (processExitCode != 0) {
                    Throw (ProcessRunner::Exception{"Child process failed"sv, nullopt, processExitCode});
                }
            }
            else {
#if USE_NOISY_TRACE_IN_THIS_MODULE_
                DbgTrace ("storing process status (ExitCode): {}"_f, static_cast<int> (processExitCode));
#else
                if (processExitCode != 0) {
                    DbgTrace ("storing process status (ExitCode): {}"_f, static_cast<int> (processExitCode));
                }
#endif
                runneeDetails->rwget ()->fProcessResult = ProcessRunner::ProcessResultType{static_cast<int> (processExitCode)};
            }
        }
    }
    catch (...) {
        // sadly and confusingly, CreateProcess() appears to set processInfo.hProcess and processInfo.hThread to nullptr - at least on some failures
        if (processInfo.hProcess != INVALID_HANDLE_VALUE and processInfo.hProcess != nullptr) {
            (void)::TerminateProcess (processInfo.hProcess, static_cast<UINT> (-1)); // if it exceeded the timeout - kill it
            closeProcessHandles ();
        }
        ReThrow ();
    }
}
#endif

tuple<function<void ()>, shared_ptr<ProcessRunner::DetailedRunnableRep_>>
ProcessRunner::CreateDetailedRunnable_ (const InputStream::Ptr<byte>& in, const OutputStream::Ptr<byte>& out, const OutputStream::Ptr<byte>& err) const
{
#if USE_NOISY_TRACE_IN_THIS_MODULE_
    TraceContextBumper ctx{"ProcessRunner::CreateDetailedRunnable_"};
#endif
    AssertExternallySynchronizedChecker::ReadContext declareContext{fThisAssertExternallySynchronized_};
    auto                                             resultDetails = MakeSharedPtr<DetailedRunnableRep_> ();
    return make_tuple (
        [resultDetails, exe = this->fExecutable_, cmdLine = this->fArgs_, options = fOptions_, in, out, err] () {
#if USE_NOISY_TRACE_IN_THIS_MODULE_
            TraceContextBumper ctx{"ProcessRunner::CreateDetailedRunnable_::{}::Runner..."};
#endif
            auto            activity = LazyEvalActivity{[&] () { return "executing '{}'"_f(cmdLine); }};
            DeclareActivity currentActivity{&activity};
#if qStroika_Platform_POSIX
            Process_Runner_POSIX_ (resultDetails, exe, cmdLine, options, in, out, err);
#elif qStroika_Platform_Windows
            Process_Runner_Windows_ (resultDetails, exe, cmdLine, options, in, out, err);
#endif
        },
        resultDetails);
}

function<void ()> ProcessRunner::CreateSimpleRunnable_ (const InputStream::Ptr<byte>& in, const OutputStream::Ptr<byte>& out,
                                                        const OutputStream::Ptr<byte>& err) const
{
    TraceContextBumper ctx{"ProcessRunner::CreateSimpleRunnable_"};
    Assert (not fOptions_.fDetached); // for now at least, assume detached case handled in details create runner
    AssertExternallySynchronizedChecker::ReadContext declareContext{fThisAssertExternallySynchronized_};
    return [exe = this->fExecutable_, cmdLine = this->fArgs_, options = fOptions_, in, out, err] () {
#if USE_NOISY_TRACE_IN_THIS_MODULE_
        TraceContextBumper ctx{"ProcessRunner::CreateSimpleRunnable_::{}::Runner..."};
#endif
        auto            activity = LazyEvalActivity{[&] () { return "executing '{}'"_f(cmdLine); }};
        DeclareActivity currentActivity{&activity};
#if qStroika_Platform_POSIX
        Process_Runner_POSIX_ (nullptr, exe, cmdLine, options, in, out, err);
#elif qStroika_Platform_Windows
        Process_Runner_Windows_ (nullptr, exe, cmdLine, options, in, out, err);
#endif
    };
}