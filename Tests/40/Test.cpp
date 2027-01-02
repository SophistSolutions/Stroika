/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
//  TEST    Foundation::Execution::ProcessRunner
#include "Stroika/Foundation/StroikaPreComp.h"

#include <array>
#include <cstdlib>
#include <fstream>
#include <functional>
#include <iostream>
#if qStroika_Platform_POSIX
#include <unistd.h>
#elif qStroika_Platform_Windows
#include <Windows.h>
#endif

#include "Stroika/Foundation/Characters/Format.h"
#include "Stroika/Foundation/Containers/Concrete/Mapping_Array.h"
#include "Stroika/Foundation/Debug/Trace.h"
#include "Stroika/Foundation/Debug/Valgrind.h"
#include "Stroika/Foundation/Debug/Visualizations.h"
#include "Stroika/Foundation/Execution/Finally.h"
#include "Stroika/Foundation/Execution/ProcessRunner.h"
#if qStroika_Platform_POSIX
#include "Stroika/Foundation/Execution/Platform/POSIX/SignalBlock.h"
#include "Stroika/Foundation/Execution/SignalHandlers.h"
#endif
#include "Stroika/Foundation/Execution/Module.h"
#include "Stroika/Foundation/Execution/Sleep.h"
#include "Stroika/Foundation/IO/FileSystem/FileUtils.h"
#include "Stroika/Foundation/IO/FileSystem/TemporaryFile.h"
#include "Stroika/Foundation/Streams/BinaryToText.h"
#include "Stroika/Foundation/Streams/MemoryStream.h"
#include "Stroika/Foundation/Streams/SharedMemoryStream.h"

#include "Stroika/Frameworks/Test/TestHarness.h"

using std::byte;

using namespace Stroika::Foundation;
using namespace Stroika::Foundation::Characters;
using namespace Stroika::Foundation::Execution;

using namespace Stroika::Frameworks;

#if qStroika_HasComponent_googletest

namespace {
    GTEST_TEST (Foundation_Execution_ProcessRunner, SETUP)
    {
        static const Iterable<String> kCmds_{"awk"_k, "bash"_k, "echo"_k, "grep"_k, "make"_k};
        //system ("echo hi mom");
        for (auto i : kCmds_) {
            if (not FindExecutableInPath (i.As<filesystem::path> ())) {
                // If running under debugger, consider adding:
                //      Visual Studio (Windows):
                //          PATH=%PATH%;C:\tools\msys64\usr\bin\;c:\tools\msys64\mingw64\bin\ (or similar)
                //          to Debugging/Environment settings for debugger
                Stroika::Frameworks::Test::WarnTestIssue ("{} not found in path ({})"_f(i, kPath ()));
            }
        }
    }
}

namespace {
    GTEST_TEST (Foundation_Execution_ProcessRunner, EchoHiMom)
    {
        Debug::TraceContextBumper ctx{"EchoHiMom"}; // quickie simple test
        {
            ProcessRunner pr{"echo hi mom"};
            String        out = get<0> (pr.Run (""));
            EXPECT_EQ (out.Trim (), "hi mom");
        }
        {
            ProcessRunner pr{"echo hi mom"};
            auto [stdOutStr, stdErrStr] = pr.Run (""); // structured binding example
            EXPECT_EQ (stdOutStr.Trim (), "hi mom");
            EXPECT_EQ (stdErrStr, "");
        }
        {
            // bash should work fine on windows, as long as in path (msys or cygwin) - see earlier checks (SETUP)
            ProcessRunner pr{CommandLine{CommandLine::WrapInShell::eBash, "echo hi mom"}};
            String        out = get<0> (pr.Run (""));
            EXPECT_EQ (out.Trim (), "hi mom");
        }
#if qStroika_Platform_Windows
        {
            ProcessRunner pr{CommandLine{CommandLine::WrapInShell::eWindowsCMD, "echo hi mom"}};
            String        out = get<0> (pr.Run (""));
            EXPECT_EQ (out.Trim (), "hi mom");
        }
#endif
    }
}

namespace {
    GTEST_TEST (Foundation_Execution_ProcessRunner, EchoPATH)
    {
        Debug::TraceContextBumper ctx{"EchoPATH"}; // quickie simple test

#if qStroika_Platform_POSIX
        {
            // not sure why this fails on WINDOZE?? --LGP 2024-12-07
            ProcessRunner pr{CommandLine{CommandLine::WrapInShell::eBash, "echo $PATH"}};
            String        out = get<0> (pr.Run (""));
            DbgTrace ("out='{}'"_f, out.Trim ());
            EXPECT_TRUE (not out.Trim ().empty ());
        }
#endif
#if qStroika_Platform_Windows
        {
            ProcessRunner pr{CommandLine{CommandLine::WrapInShell::eWindowsCMD, "echo %PATH%"}};
            String        out = get<0> (pr.Run (""));
            DbgTrace ("out='{}'"_f, out.Trim ());
            EXPECT_TRUE (not out.Trim ().empty ());
        }
#endif
    }
}

namespace {
    GTEST_TEST (Foundation_Execution_ProcessRunner, EchoUSER)
    {
        Debug::TraceContextBumper ctx{"EchoUSER"}; // quickie simple test
        {
            ProcessRunner pr{CommandLine{CommandLine::WrapInShell::eBash, "echo $USER"}};
            String        out = get<0> (pr.Run (""));
            DbgTrace ("out='{}'"_f, out.Trim ());
            //EXPECT_TRUE (not out.Trim ().empty ());   not always set, set by login, so if user logged in, but for test shells, maybe not? (bash -c vs -l)
        }
#if qStroika_Platform_Windows
        {
            ProcessRunner pr{CommandLine{CommandLine::WrapInShell::eWindowsCMD, "echo %USERNAME%"}};
            String        out = get<0> (pr.Run (""));
            DbgTrace ("out='{}'"_f, out.Trim ());
            EXPECT_TRUE (not out.Trim ().empty ());
        }
#endif
    }
}

namespace {
    GTEST_TEST (Foundation_Execution_ProcessRunner, RunInBackgroundDetached)
    {
        Debug::TraceContextBumper        ctx{"RunInBackgroundDetached"};
        Time::TimePointSeconds           startTime = Time::GetTickCount ();
        ProcessRunner::BackgroundProcess bpr =
            ProcessRunner{CommandLine{CommandLine::WrapInShell::eBash, "sleep 60"}, ProcessRunner::Options{.fDetached = true}}.RunInBackground ();
        bpr.WaitForStarted ();
        Time::TimePointSeconds startedBy = Time::GetTickCount ();
        EXPECT_TRUE (bpr.GetChildProcessID ().has_value ());
        EXPECT_TRUE ((startedBy - startTime) < Time::DurationSeconds{10}); // should be quick
    }
}

namespace {
    /*
     *  WaitForStarted () returns once there is a child process; it throws if the program could not be started, or on timeout
     */
    GTEST_TEST (Foundation_Execution_ProcessRunner, WaitForStarted_)
    {
        Debug::TraceContextBumper ctx{"WaitForStarted_"};
        // Under valgrind (3.26), glibc's posix_spawn reports success even if there is no such program: its child then exits with 127
        if (not Debug::IsRunningUnderValgrind ()) {
            // no such program: this throws what stopped it, as Join () does - long before the timeout
            ProcessRunner::BackgroundProcess bp = ProcessRunner{"/no/such/program"}.RunInBackground ();
            try {
                bp.WaitForStarted (30s);
                ADD_FAILURE () << "a program that could not be started must throw";
            }
            catch (const system_error& e) {
                EXPECT_TRUE (IsA (e, errc::no_such_file_or_directory)) << Characters::ToString (e).AsNarrowSDKString ();
            }
            EXPECT_EQ (bp.GetChildProcessID (), nullopt);
            EXPECT_ANY_THROW (bp.WaitForStarted (30s)); // asked again: again
        }
        {
            // a program that fails once started: that is no failure to start it, even if it has ended already
            ProcessRunner::BackgroundProcess bp = ProcessRunner{"bash -c \"exit 3\""}.RunInBackground ();
            EXPECT_NO_THROW (bp.WaitForStarted (60s));
            EXPECT_TRUE (bp.GetChildProcessID ().has_value ());
            EXPECT_NO_THROW (bp.WaitForDone (60s));
            EXPECT_NO_THROW (bp.WaitForStarted (0s)); // started already, so there is nothing to wait for
        }
        {
            // it returns only if there is a child process: a timeout too short for one to start throws
            ProcessRunner::BackgroundProcess bp = ProcessRunner{"sleep 60"}.RunInBackground ();
            try {
                bp.WaitForStarted (0s);
                EXPECT_TRUE (bp.GetChildProcessID ().has_value ());
            }
            catch (const system_error& e) {
                EXPECT_TRUE (IsA (e, errc::timed_out)) << Characters::ToString (e).AsNarrowSDKString ();
            }
            bp.WaitForStarted (60s);
            EXPECT_TRUE (bp.GetChildProcessID ().has_value ());
            bp.Terminate ();
        }
    }
}

namespace {
    GTEST_TEST (Foundation_Execution_ProcessRunner, ChildHoldsNoOtherHandle)
    {
        // A child gets its stdin, stdout and stderr - no other handle of this process, inheritable or not. Here, a pipe's
        // inheritable write end: a child holding it would keep its read end from reaching end-of-file until the child exits
        // (a detached one: whenever it likes) - as one holding this process's own stdout keeps a reader of that waiting.
        Debug::TraceContextBumper ctx{"ChildHoldsNoOtherHandle"};
        // how long, once this process closes the pipe's write end, reading its other end takes to reach end-of-file - with a
        // child started (start) while the write end was open
        auto timeToEndOfFile = [] (const std::function<ProcessRunner::BackgroundProcess ()>& start) {
#if qStroika_Platform_Windows
            HANDLE              readEnd{};
            HANDLE              writeEnd{};
            SECURITY_ATTRIBUTES inheritable{.nLength = sizeof (SECURITY_ATTRIBUTES), .bInheritHandle = true};
            Verify (::CreatePipe (&readEnd, &writeEnd, &inheritable, 0));
#else
            int fds[2]; // both ends inheritable: no O_CLOEXEC
            Verify (::pipe (fds) == 0);
#endif
            start ().WaitForStarted ();
            Time::TimePointSeconds closedAt = Time::GetTickCount ();
#if qStroika_Platform_Windows
            ::CloseHandle (writeEnd);
            byte  b{};
            DWORD n{};
            (void)::ReadFile (readEnd, &b, 1, &n, nullptr); // returns at end-of-file (ERROR_BROKEN_PIPE)
            ::CloseHandle (readEnd);
#else
            ::close (fds[1]);
            byte b{};
            EXPECT_EQ (::read (fds[0], &b, 1), 0); // end-of-file
            ::close (fds[0]);
#endif
            return Time::GetTickCount () - closedAt;
        };
        EXPECT_LT (
            timeToEndOfFile ([] () {
                return ProcessRunner{CommandLine{CommandLine::WrapInShell::eBash, "sleep 20"}, ProcessRunner::Options{.fDetached = true}}.RunInBackground ();
            }),
            10s)
            << "a detached child";
        {
            Streams::MemoryStream::Ptr<byte>           out = Streams::MemoryStream::New<byte> ();
            optional<ProcessRunner::BackgroundProcess> bp;
            EXPECT_LT (timeToEndOfFile ([&] () {
                           bp = ProcessRunner{"sleep 20"}.RunInBackground (nullptr, out);
                           return *bp;
                       }),
                       10s)
                << "a child whose output this process reads";
            bp->Terminate ();
        }
    }
}

namespace {
    GTEST_TEST (Foundation_Execution_ProcessRunner, Terminate)
    {
        // Terminate () ends a running child - here, long before it would end itself
        Debug::TraceContextBumper        ctx{"Terminate"};
        ProcessRunner::BackgroundProcess bp = ProcessRunner{"sleep 60"}.RunInBackground ();
        bp.WaitForStarted ();
        bp.Terminate ();
        EXPECT_NO_THROW (bp.WaitForDone (10s)) << "still running 10 seconds after Terminate ()";
#if qStroika_Platform_POSIX
        if (optional<ProcessRunner::ProcessResultType> r = bp.GetProcessResult ()) {
            EXPECT_TRUE (r->fTerminatedByUncaughtSignalNumber == SIGTERM) << Characters::ToString (*r).AsNarrowSDKString ();
        }
#endif
    }
}

namespace {
    GTEST_TEST (Foundation_Execution_ProcessRunner, AbortWhileChildRuns_)
    {
        // The last BackgroundProcess going aborts its runner thread, and waits for it: that ends the child, rather than wait
        // for it to exit - here, a child that closed its output (so the runner waits for its exit, not its output)
        Debug::TraceContextBumper ctx{"AbortWhileChildRuns_"};
        Time::TimePointSeconds    startedAt = Time::GetTickCount ();
        optional<pid_t>           childPID;
        {
#if qStroika_Platform_POSIX
            ProcessRunner pr{CommandLine{CommandLine::WrapInShell::eBash, "exec sleep 60 >/dev/null 2>&1"}};
#else
            ProcessRunner pr{"sleep 60"};
#endif
            ProcessRunner::BackgroundProcess bp = pr.RunInBackground ();
            bp.WaitForStarted ();
            childPID = bp.GetChildProcessID ();
            Execution::Sleep (500ms); // for the runner to be waiting for it
        }
        EXPECT_LT (Time::GetTickCount () - startedAt, 30s) << "waited for the child to exit";
#if qStroika_Platform_POSIX
        ASSERT_TRUE (childPID.has_value ());
        EXPECT_TRUE (::kill (*childPID, 0) != 0 and errno == ESRCH) << "the child runs on (or is unreaped)";
#endif
    }
}

namespace {
    GTEST_TEST (Foundation_Execution_ProcessRunner, EchoHiMomThroughIntraStroikaPipe)
    {
        Debug::TraceContextBumper        ctx{"EchoHiMomThroughIntraStroikaPipe"};
        Streams::MemoryStream::Ptr<byte> myStdOut = Streams::MemoryStream::New<byte> ();
        ProcessRunner                    pr1{"echo hi mom"};
        ProcessRunner                    pr2{"cat"};

        Streams::MemoryStream::Ptr<byte> pipe   = Streams::MemoryStream::New<byte> ();
        Streams::MemoryStream::Ptr<byte> pr2Out = Streams::MemoryStream::New<byte> ();
        pr1.Run (nullptr, pipe); // use RunInBackground to have this running WHILE p2 running
        pr2.Run (pipe, pr2Out);

        String out = String::FromUTF8 (pr2Out.As<string> ());
        EXPECT_EQ (out.Trim (), "hi mom");
    }
}

namespace {
    GTEST_TEST (Foundation_Execution_ProcessRunner, CatMemoryBLOB2BLOB)
    {
        Debug::TraceContextBumper        ctx{"CatMemoryBLOB2BLOB"};
        ProcessRunner                    pr{"cat"};
        Memory::BLOB                     kData_{Memory::BLOB::FromRaw ("this is a test")};
        Streams::MemoryStream::Ptr<byte> processStdIn  = Streams::MemoryStream::New<byte> (kData_);
        Streams::MemoryStream::Ptr<byte> processStdOut = Streams::MemoryStream::New<byte> ();
        pr.Run (processStdIn, processStdOut);
        EXPECT_EQ (processStdOut.ReadAll (), kData_);
    }
}

namespace {
    // Run and RunInBackground are const: several threads may run one ProcessRunner at once, each run with its own streams
    GTEST_TEST (Foundation_Execution_ProcessRunner, SeveralThreadsRunOneProcessRunnerAtOnce_)
    {
        Debug::TraceContextBumper ctx{"SeveralThreadsRunOneProcessRunnerAtOnce_"};
        const ProcessRunner       pr{"cat"};
        array<String, 4>          outputs;
        Sequence<Thread::Ptr>     threads;
        for (size_t i = 0; i < outputs.size (); ++i) {
            threads += Thread::New ([&pr, &outputs, i] () { outputs[i] = get<0> (pr.Run ("run {}"_f(i))); }, Thread::eAutoStart);
        }
        const Memory::BLOB               kBackgroundData_ = Memory::BLOB::FromRaw ("run in the background");
        Streams::MemoryStream::Ptr<byte> backgroundOut    = Streams::MemoryStream::New<byte> ();
        ProcessRunner::BackgroundProcess bp = pr.RunInBackground (Streams::MemoryStream::New<byte> (kBackgroundData_), backgroundOut);
        for (const Thread::Ptr& t : threads) {
            t.Join ();
        }
        bp.Join ();
        for (size_t i = 0; i < outputs.size (); ++i) {
            EXPECT_EQ (outputs[i], "run {}"_f(i));
        }
        EXPECT_EQ (backgroundOut.ReadAll (), kBackgroundData_);
    }
}

namespace {
    namespace LargeDataSentThroughPipe_Test5_ {
        namespace Private_ {
            const Memory::BLOB k1K_   = Memory::BLOB::FromRaw ("0123456789abcdef").Repeat (1024 / 16);
            const Memory::BLOB k1MB_  = k1K_.Repeat (1024);
            const Memory::BLOB k16MB_ = k1MB_.Repeat (16);

            void SingleProcessLargeDataSend_ ()
            {
                Memory::BLOB testBLOB = (Debug::IsRunningUnderValgrind () && qStroika_Foundation_Debug_AssertionsChecked) ? k1K_ : k16MB_;
                Streams::MemoryStream::Ptr<byte> myStdIn  = Streams::MemoryStream::New<byte> (testBLOB);
                Streams::MemoryStream::Ptr<byte> myStdOut = Streams::MemoryStream::New<byte> ();
                ProcessRunner                    pr{"cat"};
                pr.Run (myStdIn, myStdOut);
                EXPECT_EQ (myStdOut.ReadAll (), testBLOB);
            }
        }
    }
    GTEST_TEST (Foundation_Execution_ProcessRunner, LargeDataSentThroughPipe)
    {
        Debug::TraceContextBumper ctx{"LargeDataSentThroughPipe"};
        LargeDataSentThroughPipe_Test5_::Private_::SingleProcessLargeDataSend_ ();
    }
}

namespace {
    GTEST_TEST (Foundation_Execution_ProcessRunner, LargeDataSentThroughPipeBackgroundProcess)
    {
        Debug::TraceContextBumper ctx{"LargeDataSentThroughPipeBackgroundProcess"};
        const Memory::BLOB        k1K_   = Memory::BLOB::FromRaw ("0123456789abcdef").Repeat (1024 / 16);
        const Memory::BLOB        k1MB_  = k1K_.Repeat (1024);
        const Memory::BLOB        k16MB_ = k1MB_.Repeat (16);

        auto SingleProcessLargeDataSend_ = [&] () {
            Assert (k1MB_.size () == 1024 * 1024);
            Streams::SharedMemoryStream::Ptr<byte> myStdIn =
                Streams::SharedMemoryStream::New<byte> (); // note must use SharedMemoryStream cuz we want to distinguish EOF from no data written yet
            Streams::SharedMemoryStream::Ptr<byte> myStdOut = Streams::SharedMemoryStream::New<byte> ();
            ProcessRunner                          pr{"cat"};
            ProcessRunner::BackgroundProcess       bg = pr.RunInBackground (myStdIn, myStdOut);
            Execution::Sleep (1);
            EXPECT_TRUE (not myStdOut.AvailableToRead ().has_value ()); // sb no data available, but NOT EOF
            Memory::BLOB testBLOB = (Debug::IsRunningUnderValgrind () && qStroika_Foundation_Debug_AssertionsChecked) ? k1K_ : k16MB_;
            myStdIn.Write (testBLOB);
            try {
                // Test waits can fail under some circumstances
                bg.WaitForDone (1ms); // this must fail because we haven't closed stdin
                EXPECT_TRUE (false);
            }
            catch (...) {
                // good - ignore
            }
            myStdIn.CloseWrite (); // so cat process can finish
            bg.WaitForDone ();
            myStdOut.CloseWrite (); // one process done, no more writes to this stream
            EXPECT_EQ (myStdOut.ReadAll (), testBLOB);
        };

        SingleProcessLargeDataSend_ ();
    }
}

namespace {
    // A child that ends its input before taking all of it - exiting early, as head can: the rest is not sent, and the run ends
    // with the child's own result, here success - as Python's and Go's do. The child's end is not met with SIGPIPE (this program
    // leaves its default action, which would end it), nor with writing the rest forever (the timeout ends that, failing the test)
    GTEST_TEST (Foundation_Execution_ProcessRunner, ChildEndsItsInputEarly_)
    {
        Debug::TraceContextBumper ctx{"ChildEndsItsInputEarly_"};
        const Memory::BLOB k4MB_ = Memory::BLOB::FromRaw ("0123456789abcdef").Repeat (4 * 1024 * 1024 / 16); // more than a pipe holds
        ProcessRunner      pr{CommandLine{CommandLine::WrapInShell::eBash, "exit 0"}};
        pr.Run (Streams::MemoryStream::New<byte> (k4MB_), nullptr, nullptr, 60s);
    }
}

#if qStroika_Platform_POSIX
namespace {
    // A program other code starts while a process runs - here a shell's background sleep, started by fork and exec, as system ()
    // does - inherits none of the pipes to it: so closing the process's input still ends it. A sleep holding the write end of
    // cat's input pipe would keep cat waiting for more until the sleep exited.
    GTEST_TEST (Foundation_Execution_ProcessRunner, PipesNotInheritedByOtherPrograms_)
    {
        Debug::TraceContextBumper              ctx{"PipesNotInheritedByOtherPrograms_"};
        Streams::SharedMemoryStream::Ptr<byte> myStdIn = Streams::SharedMemoryStream::New<byte> ();
        ProcessRunner::BackgroundProcess       bg      = ProcessRunner{"cat"}.RunInBackground (myStdIn);
        bg.WaitForStarted ();
        EXPECT_EQ (std::system ("sleep 10 &"), 0);
        myStdIn.CloseWrite ();
        try {
            bg.WaitForDone (5s);
        }
        catch (...) {
            ADD_FAILURE () << "cat did not end with its input: another program held the pipe to it";
        }
    }
}
#endif

namespace {
    GTEST_TEST (Foundation_Execution_ProcessRunner, TestFailureHandling)
    {
        Debug::TraceContextBumper ctx{"TestFailureHandling"};
        try {
            ProcessRunner pr{"mount /fasdkfjasdfjasdkfjasdklfjasldkfjasdfkj /dadsf/a/sdf/asdf//"};
            pr.Run ();
            EXPECT_TRUE (false);
        }
        catch (...) {
            DbgTrace ("got failure msg: {}"_f, current_exception ());
        }
    }
}

namespace {
    GTEST_TEST (Foundation_Execution_ProcessRunner, FailedRunThrowsAndCarriesExitStatus)
    {
        Debug::TraceContextBumper ctx{"FailedRunThrowsAndCarriesExitStatus"};
        /*
         *  https://github.com/SophistSolutions/Stroika/issues/148 (STK-11)
         *
         *  Distinct from TestFailureHandling above, which runs a command that cannot even START (and so
         *  proves only that *something* threw). The interesting case is a process that launches perfectly
         *  well and then exits non-zero: that must throw too, rather than silently returning as if it had
         *  worked, and the exception must carry the status so a caller can tell WHY.
         */
        {
            ProcessRunner pr{"bash -c \"exit 3\""};
            try {
                (void)pr.Run (""sv);
                ADD_FAILURE () << "a non-zero exit must throw";
            }
            catch (const ProcessRunner::Exception& e) {
                EXPECT_TRUE (e.fExitStatus.has_value ());
                if (e.fExitStatus) {
                    EXPECT_EQ (static_cast<int> (*e.fExitStatus), 3);
                }
                EXPECT_FALSE (e.fTermSignal.has_value ()); // exited, was not killed
            }
        }
        {
            // and stderr must reach the exception - that is what makes such a failure diagnosable at all
            ProcessRunner pr{"bash -c \"echo some-error-text 1>&2; exit 4\""};
            try {
                (void)pr.Run (""sv);
                ADD_FAILURE () << "a non-zero exit must throw";
            }
            catch (const ProcessRunner::Exception& e) {
                if (e.fExitStatus) {
                    EXPECT_EQ (static_cast<int> (*e.fExitStatus), 4);
                }
                EXPECT_TRUE (e.fStderrFragment.has_value ());
                if (e.fStderrFragment) {
                    EXPECT_TRUE (e.fStderrFragment->Contains ("some-error-text"sv));
                }
            }
        }
        {
            // ... and a process that exits zero must NOT throw (guards against over-eager failure detection)
            ProcessRunner pr{"bash -c \"exit 0\""};
            EXPECT_NO_THROW (pr.Run (""sv));
        }
        {
            // a timed Run fails the same way (#1261: a Debug build asserted instead)
            ProcessRunner pr{"bash -c \"echo some-error-text 1>&2; exit 3\""};
            try {
                (void)pr.Run (""sv, {}, Time::DurationSeconds{60});
                ADD_FAILURE () << "a non-zero exit must throw";
            }
            catch (const ProcessRunner::Exception& e) {
                EXPECT_TRUE (e.fExitStatus and static_cast<int> (*e.fExitStatus) == 3);
                EXPECT_TRUE (e.fStderrFragment and e.fStderrFragment->Contains ("some-error-text"sv));
            }
        }
        {
            // BackgroundProcess::Join () of a program that fails throws, as Run () does, and GetProcessResult () still has
            // the result; WaitForDone () then GetProcessResult () read it without throwing
            ProcessRunner::BackgroundProcess bp = ProcessRunner{"bash -c \"exit 5\""}.RunInBackground ();
            try {
                bp.Join (Time::DurationSeconds{60});
                ADD_FAILURE () << "Join () of a non-zero exit must throw";
            }
            catch (const ProcessRunner::Exception& e) {
                EXPECT_TRUE (e.fExitStatus and static_cast<int> (*e.fExitStatus) == 5);
            }
            optional<ProcessRunner::ProcessResultType> r = bp.GetProcessResult ();
            EXPECT_TRUE (r and r->fExitStatus and static_cast<int> (*r->fExitStatus) == 5);
            ProcessRunner::BackgroundProcess bp2 = ProcessRunner{"bash -c \"exit 6\""}.RunInBackground ();
            EXPECT_NO_THROW (bp2.WaitForDone (Time::DurationSeconds{60}));
            r = bp2.GetProcessResult ();
            EXPECT_TRUE (r and r->fExitStatus and static_cast<int> (*r->fExitStatus) == 6);
        }
#if qStroika_Platform_POSIX
        {
            // ... as does a timed Run of a program killed by a signal
            ProcessRunner pr{"bash -c \"kill -TERM $$\""};
            try {
                (void)pr.Run (""sv, {}, Time::DurationSeconds{60});
                ADD_FAILURE () << "death by a signal must throw";
            }
            catch (const ProcessRunner::Exception& e) {
                EXPECT_TRUE (e.fTermSignal == SIGTERM);
            }
        }
#endif
    }
}

namespace {
    GTEST_TEST (Foundation_Execution_ProcessRunner, AutomaticWrapInBashOrCmdShellForPipesInShell)
    {
        Debug::TraceContextBumper ctx{"AutomaticWrapInBashOrCmdShellForPipesInShell"};
        const String              kCmdLine_ = "echo a | grep a"sv;
        {
            Streams::MemoryStream::Ptr<byte> processStdOut = Streams::MemoryStream::New<byte> ();
            ProcessRunner                    pr{kCmdLine_}; // automatically translated to cmd /c or bash -c
            pr.Run (nullptr, processStdOut);
            EXPECT_EQ (Streams::BinaryToText::Reader::New (processStdOut).ReadAll ().Trim (), "a");
        }
        {
            ProcessRunner pr{kCmdLine_};
            auto          result = get<0> (pr.Run (""sv)); // input ignored by echo a
            EXPECT_EQ (result.Trim (), "a");
        }
    }
}

namespace {
    GTEST_TEST (Foundation_Execution_ProcessRunner, MakeVersionViaAwkPipe)
    {
        Debug::TraceContextBumper ctx{"MakeVersionViaAwkPipe"};
        // Needs real make and awk, which a minimal environment (e.g. a bare test container) may lack.
        if (not FindExecutableInPath ("make") or not FindExecutableInPath ("awk")) {
            Stroika::Frameworks::Test::WarnTestIssue ("MakeVersionViaAwkPipe skipped: needs make and awk, which are not both in path ({})"_f(kPath ()));
            GTEST_SKIP () << "needs make and awk, which are not both in PATH";
        }
        {
            // using bash appears to work on all supported platforms
            ProcessRunner pr{CommandLine{CommandLine::WrapInShell::eBash, "\"{}\" -version | \"{}\" 'NR == 1 {{print $3}}'"_f("make"_k, "awk"_k)}};
            auto [stdOutStr, stdErrStr] = pr.Run (""sv);
            EXPECT_TRUE (not stdOutStr.empty ());
            EXPECT_TRUE (stdErrStr.empty ());
        }
        {
            // can use full path or just plain name (if in path) for make/awk
            // EXCEPT small issue on cygwin version of awk - which is symbolic link, and cygwin symbolic links dont work when run under DOS, so
            // map the filename in that case
            String awk2Use = "awk"_k;
#if qStroika_Platform_Windows
            if (auto op = FindExecutableInPath ("awk")) {
                if (IO::FileSystem::is_cygwin_symlink (*op)) {
                    awk2Use = String{IO::FileSystem::read_cygwin_symlink (*op)};
                }
            }
#endif

            ProcessRunner pr{"\"{}\" -version | \"{}\" 'NR == 1 {{print $3}}'"_f("make"_k, awk2Use)};
            try {
                auto [stdOutStr, stdErrStr] = pr.Run (""sv);
                EXPECT_TRUE (not stdOutStr.empty ());
                EXPECT_TRUE (stdErrStr.empty ());
            }
            catch (...) {
                // note: awk fails on cygwin, because its run under CMD (above) and awk is a symbolic link (which cmd
                // appears to not handle properly)
                // --LGP 2024-12-27
                Stroika::Frameworks::Test::WarnTestIssue ("exception during ProcessRunner {}: {}"_f(pr.GetCommandLine (), current_exception ()));
            }
        }
    }
}

namespace {
    GTEST_TEST (Foundation_Execution_ProcessRunner, MacOS_Mystery_Crasher_)
    {
        Debug::TraceContextBumper ctx{"MacOS_Mystery_Crasher_"};
        try {
            // @todo COULD add to PATH so we find the (our built) ThirdPartyComponents openssl (maybe - if we built it)
            // and use that one preferentially... - then maybe dont need bash trick...
            // --LGP 2025-01-04

            // Use ProcessRunner and external openssl to create self-signed cert
            // openssl req -new -x509 -days 365 -nodes -out cert.pem -keyout cert.pem
            IO::FileSystem::ScopedTmpFile f{"cert.pem"};
            using namespace Execution;
            String commonName = "localhost"sv;
            String company    = "MyCompany Inc."sv;
            // use bash cuz openssl not in my path, but is installed in msys (windows)
            // split path into dir/filename and only use filename cuz something getting confused about
            // finding filenames with paths (from here, not directly on commandline but PITA to debug and not the point of this test)
            ProcessRunner{CommandLine{CommandLine::WrapInShell::eBash,
                                      "openssl req -new -x509 -days 365 -nodes -out {} -keyout {}"_f(
                                          static_cast<filesystem::path> (f).filename (), static_cast<filesystem::path> (f).filename ())},
                          {.fWorkingDirectory = static_cast<filesystem::path> (f).parent_path ()}}
                .Run ("US\nMA\nSudbury\n{}\n\n{}\nlewis@sophists.com\n"_f(company, commonName));
        }
        catch (...) {
            Stroika::Frameworks::Test::WarnTestIssue ("openssl commandline tool failure (installed?): {}"_f(current_exception ()));
        }
    }
}

namespace {
    // The program run is the executable given, where one is: args[0] is then only the name the program sees as its argv[0] -
    // here, one naming no program at all
    GTEST_TEST (Foundation_Execution_ProcessRunner, ExecutableGivenRuns_)
    {
        Debug::TraceContextBumper ctx{"ExecutableGivenRuns_"};
#if qStroika_Platform_POSIX
        // One named without a directory is looked for in the PATH - the child's, where Options::fEnvironment gives one. Each
        // started both ways: by posix_spawn where it can, and - given a umask - by fork and exec.
        IO::FileSystem::ScopedTmpDir dir{"ExecutableGivenRuns_"};
        const filesystem::path       probe = static_cast<filesystem::path> (dir) / "stroika-executable-probe";
        ofstream{probe} << "#!/bin/sh\necho found\n";
        filesystem::permissions (probe, filesystem::perms::owner_all);
        Sequence<filesystem::path> path = kPath ();
        path += static_cast<filesystem::path> (dir);
        for (optional<mode_t> umask : {optional<mode_t>{}, optional<mode_t>{022}}) {
            auto run = [&] (const filesystem::path& executable, const Sequence<String>& args, const ProcessRunner::Options& options) {
                try {
                    return get<0> (ProcessRunner{executable, CommandLine{args}, options}.Run (""sv)).Trim ();
                }
                catch (...) {
                    ADD_FAILURE () << "{} did not run (umask set: {}): {}"_f(executable, umask.has_value (), current_exception ());
                    return String{};
                }
            };
            // sh -c's script prints its $0 - sh's argv[0]
            Sequence<String> shArgs{"stroika-no-such-program", "-c", "printf %s \"$0\""};
            EXPECT_EQ (run ("/bin/sh", shArgs, {.fChildUMask = umask}), "stroika-no-such-program");
            EXPECT_EQ (run ("sh", shArgs, {.fChildUMask = umask}), "stroika-no-such-program");
            EXPECT_EQ (run (probe.filename (), {"stroika-no-such-program"}, {.fEnvironment = path, .fChildUMask = umask}), "found");
        }
#elif qStroika_Platform_Windows
        optional<filesystem::path> cmd = FindExecutableInPath ("cmd.exe");
        ASSERT_TRUE (cmd.has_value ());
        auto [out, err] = ProcessRunner{*cmd, CommandLine{Sequence<String>{"stroika-no-such-program", "/c", "echo", "found"}}}.Run (""sv);
        EXPECT_EQ (out.Trim (), "found");
#endif
    }
}

#if qStroika_Platform_Windows
namespace {
    // A program given without a directory is looked for on the PATH, as on POSIX (CreateProcess does not search for it itself).
    GTEST_TEST (Foundation_Execution_ProcessRunner, BareExecutableNameFoundOnPATH_)
    {
        Debug::TraceContextBumper ctx{"BareExecutableNameFoundOnPATH_"};
        try {
            auto [out, err] = ProcessRunner{filesystem::path{"cmd.exe"}, CommandLine{Sequence<String>{"cmd.exe", "/c", "echo", "found"}}}.Run (""sv);
            EXPECT_EQ (out.Trim (), "found");
        }
        catch (...) {
            ADD_FAILURE () << "a bare executable name was not found on the PATH";
        }
    }
}
#endif

#if qStroika_Platform_Windows
namespace {
    // A child's environment block is sorted by name, ignoring case, as Windows requires - whatever order the Mapping given
    // iterates in. cmd's set lists the variables in the block's order.
    GTEST_TEST (Foundation_Execution_ProcessRunner, ChildEnvironmentSorted_)
    {
        Debug::TraceContextBumper     ctx{"ChildEnvironmentSorted_"};
        Mapping<SDKString, SDKString> environment = Containers::Concrete::Mapping_Array<SDKString, SDKString>{}; // in the order added
        environment.Add (SDKSTR ("STROIKA_ORDER_TEST_c"), SDKSTR ("3"));
        environment.Add (SDKSTR ("STROIKA_ORDER_TEST_B"), SDKSTR ("2"));
        environment.Add (SDKSTR ("STROIKA_ORDER_TEST_a"), SDKSTR ("1"));
        if (optional<SDKString> systemRoot = kRawEnvironment ().Lookup (SDKSTR ("SystemRoot"))) {
            environment.Add (SDKSTR ("SystemRoot"), *systemRoot);
        }
        auto [out, err] = ProcessRunner{CommandLine{CommandLine::WrapInShell::eWindowsCMD, "set STROIKA_ORDER_TEST_"},
                                        ProcessRunner::Options{.fEnvironment = environment}}
                              .Run (""sv);
        EXPECT_EQ (out.Tokenize ({'\r', '\n'}),
                   (Containers::Sequence<String>{"STROIKA_ORDER_TEST_a=1", "STROIKA_ORDER_TEST_B=2", "STROIKA_ORDER_TEST_c=3"}));
    }
}
#endif

#if qStroika_Platform_POSIX
namespace {
    // A program starts with SIGPIPE's default action and no signal blocked, however this process treats them - an ignored
    // signal, and the forking thread's blocked ones, would otherwise carry over across exec. Each shell here signals itself: at
    // the signal's default action that ends it; ignored or blocked, it would go on to echo.
    GTEST_TEST (Foundation_Execution_ProcessRunner, ChildStartsWithDefaultSignalState_)
    {
        Debug::TraceContextBumper ctx{"ChildStartsWithDefaultSignalState_"};
        // each shell started both ways: by posix_spawn where it can, and - given a umask - by fork and exec
        auto expectKilledBy = [] (const String& script, SignalID signal) {
            for (optional<mode_t> umask : {optional<mode_t>{}, optional<mode_t>{022}}) {
                try {
                    auto [out, err] =
                        ProcessRunner{CommandLine{CommandLine::WrapInShell::eBash, script}, ProcessRunner::Options{.fChildUMask = umask}}.Run (""sv);
                    ADD_FAILURE () << "the shell (umask set: " << umask.has_value () << ") survived its own signal " << signal
                                   << ", and printed: " << out.AsNarrowSDKString ();
                }
                catch (const ProcessRunner::Exception& e) {
                    EXPECT_EQ (e.fTermSignal, optional<SignalID>{signal});
                }
            }
        };
        {
            Containers::Set<SignalHandler> saved = SignalHandlerRegistry::sThe.GetSignalHandlers (SIGPIPE);
            SignalHandlerRegistry::sThe.SetSignalHandlers (SIGPIPE, SignalHandlerRegistry::kIGNORED);
            [[maybe_unused]] auto&& restore = Finally ([&] () noexcept { SignalHandlerRegistry::sThe.SetSignalHandlers (SIGPIPE, saved); });
            expectKilledBy ("kill -PIPE $$; echo survived"sv, SIGPIPE);
        }
        {
            Platform::POSIX::ScopedBlockCurrentThreadSignal blockTERM{SIGTERM};
            expectKilledBy ("kill -TERM $$; echo survived"sv, SIGTERM);
        }
    }
    // A child given a umask starts with it
    GTEST_TEST (Foundation_Execution_ProcessRunner, ChildUMask_)
    {
        Debug::TraceContextBumper ctx{"ChildUMask_"};
        auto [out, err] = ProcessRunner{CommandLine{CommandLine::WrapInShell::eBash, "umask"}, ProcessRunner::Options{.fChildUMask = 077}}.Run (""sv);
        EXPECT_EQ (out.Trim (), "0077");
    }
    // A child given Options::fEnvironment starts with it: a Mapping, as its whole environment; a Sequence of directories, as its
    // PATH - where a program named without a directory is looked for, too. Each started both ways, as above.
    GTEST_TEST (Foundation_Execution_ProcessRunner, ChildEnvironment_)
    {
        Debug::TraceContextBumper    ctx{"ChildEnvironment_"};
        IO::FileSystem::ScopedTmpDir dir{"ChildEnvironment_"};
        const filesystem::path       probe = static_cast<filesystem::path> (dir) / "stroika-child-environment-probe";
        ofstream{probe} << "#!/bin/sh\necho found\n";
        filesystem::permissions (probe, filesystem::perms::owner_all);
        Sequence<filesystem::path> path = kPath ();
        path += static_cast<filesystem::path> (dir);
        for (optional<mode_t> umask : {optional<mode_t>{}, optional<mode_t>{022}}) {
            auto [out, err] =
                ProcessRunner{CommandLine{Sequence<String>{"/bin/sh", "-c", "printf %s \"$STROIKA_TEST_VARIABLE\""}},
                              ProcessRunner::Options{.fEnvironment = Mapping<String, String>{{"STROIKA_TEST_VARIABLE", "given"}}, .fChildUMask = umask}}
                    .Run (""sv);
            EXPECT_EQ (out, "given") << "umask set: " << umask.has_value ();
            try {
                auto [probeOut, probeErr] = ProcessRunner{CommandLine{Sequence<String>{String{probe.filename ()}}},
                                                          ProcessRunner::Options{.fEnvironment = path, .fChildUMask = umask}}
                                                .Run (""sv);
                EXPECT_EQ (probeOut.Trim (), "found") << "umask set: " << umask.has_value ();
            }
            catch (...) {
                ADD_FAILURE () << "the program in a directory only the child's PATH names did not run (umask set: {}): {}"_f(
                    umask.has_value (), current_exception ());
            }
        }
    }
}
#endif
#endif

int main (int argc, const char* argv[])
{
    Test::Setup (argc, argv);

#if qStroika_HasComponent_googletest
    return RUN_ALL_TESTS ();
#else
    cerr << "[  SKIPPED ] every test - Stroika regression tests require building with google test feature" << endl;
#endif
}
