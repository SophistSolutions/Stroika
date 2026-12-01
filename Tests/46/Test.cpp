/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
//  TEST    Foundation::IO::Other
#include "Stroika/Foundation/StroikaPreComp.h"

#include <atomic>
#include <functional>
#include <iostream>
#include <thread>

#if qStroika_Platform_POSIX
#include <fcntl.h>
#include <signal.h>
#include <unistd.h>
#endif

#include "Stroika/Foundation/Characters/ToString.h"
#include "Stroika/Foundation/Containers/Set.h"
#include "Stroika/Foundation/Debug/Assertions.h"
#include "Stroika/Foundation/Debug/Trace.h"
#include "Stroika/Foundation/Debug/Visualizations.h"
#include "Stroika/Foundation/Execution/Finally.h"
#include "Stroika/Foundation/Execution/Process.h"
#include "Stroika/Foundation/Execution/Sleep.h"
#include "Stroika/Foundation/Execution/Thread.h"
#include "Stroika/Foundation/IO/FileSystem/DirectoryIterable.h"
#include "Stroika/Foundation/IO/FileSystem/DirectoryIterator.h"
#include "Stroika/Foundation/IO/FileSystem/FileInputStream.h"
#include "Stroika/Foundation/IO/FileSystem/FileOutputStream.h"
#include "Stroika/Foundation/IO/FileSystem/FileSystem.h"
#include "Stroika/Foundation/IO/FileSystem/MountedFilesystem.h"
#include "Stroika/Foundation/IO/FileSystem/WellKnownLocations.h"

#include "Stroika/Frameworks/Test/TestHarness.h"

using std::byte;

using namespace Stroika::Foundation;
using namespace Stroika::Foundation::Characters::Literals;
using namespace Stroika::Foundation::IO::FileSystem;

using namespace Stroika::Frameworks;

#if qStroika_HasComponent_googletest
namespace {
    GTEST_TEST (Foundation_IO_FileSystem, Test1_DirectoryIterator_)
    {
        Debug::TraceContextBumper ctx{"Test1_DirectoryIterator_"};
        {
            Debug::TraceContextBumper ctx1{"simple test"};
            for (DirectoryIterator i{WellKnownLocations::GetTemporary ()}; not i.AtEnd (); ++i) {
                DbgTrace ("filename = {}"_f, *i);
            }
        }
        {
            Debug::TraceContextBumper ctx1{"t2"};
            DirectoryIterator         i{WellKnownLocations::GetTemporary ()};
            for (DirectoryIterator i2 = i; not i2.AtEnd (); ++i2) {
                DbgTrace ("filename = {}"_f, *i2);
            }
        }
    }
}

namespace {
    GTEST_TEST (Foundation_IO_FileSystem, Test2_DirectoryIterable_)
    {
        Debug::TraceContextBumper ctx{"Test2_DirectoryIterable_"};
        for (filesystem::path filename : DirectoryIterable{WellKnownLocations::GetTemporary ()}) {
            DbgTrace ("filename = {}"_f, filename);
        }
        {
            Debug::TraceContextBumper                      ctx1{"test-known-dir"};
            static const Containers::Set<filesystem::path> kFileNamesForDir_{L"foo.txt", L"bar.png", L"t3.txt", L"blag.nope"};
            static const filesystem::path                  kTestSubDir_ =
                WellKnownLocations::GetTemporary () /
                ("Regtest-write-files-" + Characters::ToString (Execution::GetCurrentProcessID ())).As<filesystem::path> ();
            (void)filesystem::remove_all (kTestSubDir_);
            [[maybe_unused]] auto&& cleanup = Execution::Finally ([] () noexcept {
                std::error_code ignored{};
                (void)filesystem::remove_all (kTestSubDir_, ignored);
            });
            create_directories (kTestSubDir_);
            kFileNamesForDir_.Apply ([] (filesystem::path i) { IO::FileSystem::FileOutputStream::New (kTestSubDir_ / i); });
            //DbgTrace (L"kTestSubDir_=%s", Characters::ToString (kTestSubDir_).c_str ());
            //DbgTrace (L"kFileNamesForDir_=%s", Characters::ToString (kFileNamesForDir_).c_str ());
            //DbgTrace (L"DirectoryIterable (kTestSubDir_)=%s", Characters::ToString (DirectoryIterable (kTestSubDir_)).c_str ());
            EXPECT_TRUE (Containers::Set<filesystem::path>::EqualsComparer{}(kFileNamesForDir_, DirectoryIterable (kTestSubDir_)));
            {
                Containers::Set<filesystem::path> answers1;
                Containers::Set<filesystem::path> answers2;
                DirectoryIterable                 tmp{kTestSubDir_};
                Traversal::Iterator<filesystem::path> i2 = tmp.end (); // we had a bug with copying iterator - when refcnt != 1 - hangs - never advances... Windows only
                for (Traversal::Iterator<filesystem::path> i = tmp.begin (); i != tmp.end (); ++i) {
                    answers1 += *i;
                    i2 = i;
                    answers2 += *i;
                }
                EXPECT_TRUE (kFileNamesForDir_ == answers1);
                EXPECT_TRUE (kFileNamesForDir_ == answers2);
            }
        }
    }
}

namespace {
    GTEST_TEST (Foundation_IO_FileSystem, FileCreationDate)
    {
        Debug::TraceContextBumper ctx{"FileCreationDate"};
        // a file just made: created now, no later than its last modification - reported always on macOS and Windows, on Linux
        // only where the filesystem records it
        static const filesystem::path kFile_ =
            WellKnownLocations::GetTemporary () /
            ("Regtest-creation-date-" + Characters::ToString (Execution::GetCurrentProcessID ())).As<filesystem::path> ();
        [[maybe_unused]] auto&& cleanup = Execution::Finally ([] () noexcept {
            std::error_code ignored{};
            (void)filesystem::remove (kFile_, ignored);
        });
        time_t                  before  = Time::DateTime::Now ().As<time_t> ();
        IO::FileSystem::FileOutputStream::New (kFile_);
        optional<Time::DateTime> created = IO::FileSystem::Default ().GetFileCreationDate (kFile_);
        DbgTrace ("created={}"_f, created);
        if constexpr (qStroika_Platform_MacOS or qStroika_Platform_Windows) {
            EXPECT_TRUE (created.has_value ());
        }
        if (created) {
            EXPECT_GE (created->As<time_t> (), before - 1); // the filesystem's clock, a second's rounding apart
            EXPECT_LE (created->As<time_t> (), IO::FileSystem::Default ().GetFileLastModificationDate (kFile_).As<time_t> ());
        }
    }
}

namespace {
    GTEST_TEST (Foundation_IO_FileSystem, Test3_Pathnames_)
    {
        Debug::TraceContextBumper ctx{"Test3_Pathnames_"};
        auto                      testExtractDirAndBaseName_ = [] () {
// Tests from DOCS line in ExtractDirAndBaseName (except now with different values - cuz using filesystem::path::parent_path/filename
#if qStroika_Platform_POSIX
            EXPECT_TRUE ((filesystem::path (L"/usr/lib").parent_path () == L"/usr"));
            EXPECT_TRUE ((filesystem::path (L"/usr/lib").filename () == L"lib"));
            EXPECT_TRUE ((filesystem::path (L"/usr/").parent_path () == L"/usr"));
            EXPECT_TRUE ((filesystem::path (L"/usr/").filename () == L""));
            EXPECT_TRUE ((filesystem::path (L"usr").parent_path () == L""));
            EXPECT_TRUE ((filesystem::path (L"usr").filename () == L"usr"));
            EXPECT_TRUE ((filesystem::path (L"/").parent_path () == L"/"));
            EXPECT_TRUE ((filesystem::path (L"/").filename () == L""));
            EXPECT_TRUE ((filesystem::path (L".").parent_path () == L""));
            EXPECT_TRUE ((filesystem::path (L".").filename () == L"."));
            EXPECT_TRUE ((filesystem::path (L"..").parent_path () == L""));
            EXPECT_TRUE ((filesystem::path (L"..").filename () == L".."));
#elif qStroika_Platform_Windows
            EXPECT_TRUE ((filesystem::path{L"\\usr\\lib"}.parent_path () == L"\\usr"));
            EXPECT_TRUE ((filesystem::path (L"\\usr\\lib").filename () == L"lib"));
            EXPECT_TRUE ((filesystem::path (L"\\usr\\").parent_path () == L"\\usr"));
            EXPECT_TRUE ((filesystem::path (L"\\usr\\").filename () == L""));
            EXPECT_TRUE ((filesystem::path (L"usr").parent_path () == ""));
            EXPECT_TRUE ((filesystem::path (L"usr").filename () == L"usr"));
            EXPECT_TRUE ((filesystem::path (L"\\").parent_path () == L"\\"));
            EXPECT_TRUE ((filesystem::path (L"\\").filename () == L""));
            EXPECT_TRUE ((filesystem::path (L".").parent_path () == ""));
            EXPECT_TRUE ((filesystem::path (L".").filename () == L"."));
            EXPECT_TRUE ((filesystem::path (L"..").parent_path () == L""));
            EXPECT_TRUE ((filesystem::path (L"..").filename () == L".."));
            EXPECT_TRUE ((filesystem::path (L"c:\\h\\m.t").parent_path () == L"c:\\h"));
            EXPECT_TRUE ((filesystem::path (L"c:\\h\\m.t").filename () == L"m.t"));
#endif
        };
        auto testGetFileBaseName_ = [] () {
            EXPECT_TRUE (filesystem::path (L"foo").stem () == L"foo");
            EXPECT_TRUE (filesystem::path (L"foo.cpp").stem () == L"foo");
            EXPECT_TRUE (filesystem::path (L"foo.exe").stem () == L"foo");
            EXPECT_TRUE (filesystem::path (L".exe").stem () == L".exe");
#if qStroika_Platform_POSIX
            EXPECT_TRUE (filesystem::path (L"/tmp/.CPUBurner").stem () == L".CPUBurner");
#elif qStroika_Platform_Windows
            EXPECT_TRUE (filesystem::path (L"c:\\tmp\\.CPUBurner").stem () == L".CPUBurner");
#endif
        };
        testExtractDirAndBaseName_ ();
        testGetFileBaseName_ ();
    }
}

namespace {
    GTEST_TEST (Foundation_IO_FileSystem, Test4_MountedFilesystems_)
    {
        Debug::TraceContextBumper ctx{"Test4_MountedFilesystems_"};
        for (MountedFilesystemType i : IO::FileSystem::GetMountedFilesystems ()) {
            DbgTrace ("fs={}"_f, i);
        }
    }
}

namespace {
    GTEST_TEST (Foundation_IO_FileSystem, Test5_DisksPresent_)
    {
        Debug::TraceContextBumper ctx{"Test5_DisksPresent_"};
        for (auto i : IO::FileSystem::GetAvailableDisks ()) {
            DbgTrace ("d={}"_f, i);
        }
    }
}

namespace {
    GTEST_TEST (Foundation_IO_FileSystem, ToPath)
    {
#if qStroika_Foundation_Characters_AsPathAutoMapMSYSAndCygwin
        EXPECT_EQ (String{"/c/Sandbox"}.As<filesystem::path> (), filesystem::path{"c:/Sandbox"});
        EXPECT_EQ (String{"/cygdrive/c/Sandbox"}.As<filesystem::path> (), filesystem::path{"c:/Sandbox"});
        EXPECT_EQ (String{"/dapper"}.As<filesystem::path> (), filesystem::path{"/dapper"});
        EXPECT_EQ (String{"c:/Sandbox"}.As<filesystem::path> (), filesystem::path{"c:/Sandbox"});
        EXPECT_EQ (String{"c:\\Sandbox"}.As<filesystem::path> (), filesystem::path{"c:\\Sandbox"});
        EXPECT_EQ (String{"\\\\foo/bar"}.As<filesystem::path> (), filesystem::path{"\\\\foo/bar"});
#endif
    }

#if qStroika_Platform_POSIX
    namespace AbortBeforeFileIO_ {
        /*
         *  Runs io on a thread whose thread-abort signal is blocked - so the signal never arrives, as one that comes just before a
         *  blocking call is lost (#1195) - aborts the thread once io has had time to block, and expects io to end at once. If it
         *  does not, stop () unblocks it, so the thread ends.
         */
        void Check_ (const function<void ()>& io, const function<void ()>& stop)
        {
            atomic<bool> running{false};
            auto         t = Execution::Thread::New (
                [&] () {
                    sigset_t interruptSignal;
                    sigemptyset (&interruptSignal); // not ::sigemptyset - a macro on macOS
                    sigaddset (&interruptSignal, Execution::Thread::SignalUsedForThreadInterrupt ());
                    Verify (::pthread_sigmask (SIG_BLOCK, &interruptSignal, nullptr) == 0);
                    running = true;
                    io ();
                },
                Execution::Thread::eAutoStart);
            while (not running) {
                this_thread::yield ();
            }
            Execution::Sleep (250ms); // time for io to block - if it has not yet, it sees the abort before it, and nothing is tested
            t.Abort ();
            try {
                t.WaitForDone (5s);
            }
            catch (...) {
                ADD_FAILURE () << "the file stream call did not see the abort";
                stop ();
                t.WaitForDone ();
            }
        }
    }
    GTEST_TEST (Foundation_IO_FileSystem, FileInputStreamReadOfAPipeSeesAnAbort_)
    {
        Debug::TraceContextBumper ctx{"FileInputStreamReadOfAPipeSeesAnAbort_"};
        int                       fds[2];
        ASSERT_EQ (::pipe (fds), 0);
        [[maybe_unused]] auto&& cleanup = Execution::Finally ([&] () noexcept { ::close (fds[1]); });
        auto in = FileInputStream::New (fds[0], FileStream::AdoptFDPolicy::eCloseOnDestruction, FileInputStream::eNotSeekable);
        AbortBeforeFileIO_::Check_ (
            [&] () {
                byte buf[10];
                (void)in.ReadBlocking (span{buf}); // nothing comes
            },
            [&] () { (void)::write (fds[1], "x", 1); });
    }
    GTEST_TEST (Foundation_IO_FileSystem, FileOutputStreamWriteToAFullPipeSeesAnAbort_)
    {
        Debug::TraceContextBumper ctx{"FileOutputStreamWriteToAFullPipeSeesAnAbort_"};
        int                       fds[2];
        ASSERT_EQ (::pipe (fds), 0);
        [[maybe_unused]] auto&& cleanup = Execution::Finally ([&] () noexcept { ::close (fds[0]); });
        // fill the pipe - in big writes, then single bytes, to the last byte - so a write blocks
        int  flags = ::fcntl (fds[1], F_GETFL);
        char chunk[4096]{};
        ASSERT_EQ (::fcntl (fds[1], F_SETFL, flags | O_NONBLOCK), 0);
        for (size_t n : {sizeof (chunk), size_t{1}}) {
            while (::write (fds[1], chunk, n) > 0) {
            }
        }
        ASSERT_EQ (::fcntl (fds[1], F_SETFL, flags), 0);
        auto out = FileOutputStream::New (fds[1], FileStream::AdoptFDPolicy::eCloseOnDestruction);
        AbortBeforeFileIO_::Check_ (
            [&] () {
                byte b{0};
                out.Write (span{&b, 1}); // no room
            },
            [&] () {
                // drain the pipe, so the write can end
                ::fcntl (fds[0], F_SETFL, ::fcntl (fds[0], F_GETFL) | O_NONBLOCK);
                while (::read (fds[0], chunk, sizeof (chunk)) > 0) {
                }
            });
    }
#endif
}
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
