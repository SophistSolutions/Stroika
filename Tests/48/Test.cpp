/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
//  TEST    Foundation::IO::FileSystem
#include "Stroika/Foundation/StroikaPreComp.h"

#include <cstdlib>
#include <iostream>

#if qStroika_Platform_POSIX
#include <fcntl.h>
#include <unistd.h>
#elif qStroika_Platform_Windows
#include <fcntl.h>
#include <io.h>

#include <thread>
#endif

#include "Stroika/Foundation/Characters/ToString.h"
#include "Stroika/Foundation/Containers/Set.h"
#include "Stroika/Foundation/Debug/Assertions.h"
#include "Stroika/Foundation/Debug/Trace.h"
#include "Stroika/Foundation/Debug/Visualizations.h"
#include "Stroika/Foundation/Execution/Exceptions.h"
#include "Stroika/Foundation/Execution/Finally.h"
#include "Stroika/Foundation/Execution/Process.h"
#include "Stroika/Foundation/IO/FileSystem/DirectoryIterable.h"
#include "Stroika/Foundation/IO/FileSystem/DirectoryIterator.h"
#include "Stroika/Foundation/IO/FileSystem/FileInputStream.h"
#include "Stroika/Foundation/IO/FileSystem/FileOutputStream.h"
#include "Stroika/Foundation/IO/FileSystem/FileSystem.h"
#include "Stroika/Foundation/IO/FileSystem/MountedFilesystem.h"
#include "Stroika/Foundation/IO/FileSystem/TemporaryFile.h"
#include "Stroika/Foundation/IO/FileSystem/ThroughTmpFileWriter.h"
#include "Stroika/Foundation/IO/FileSystem/WellKnownLocations.h"
#include "Stroika/Foundation/Memory/BLOB.h"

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

    GTEST_TEST (Foundation_IO_FileSystem, FileInputStreamReadOfAPipeSeesAnAbort_)
    {
        Debug::TraceContextBumper ctx{"FileInputStreamReadOfAPipeSeesAnAbort_"};
        int                       fds[2];
#if qStroika_Platform_POSIX
        ASSERT_EQ (::pipe (fds), 0);
#elif qStroika_Platform_Windows
        ASSERT_EQ (::_pipe (fds, 4096, _O_BINARY), 0);
#endif
        [[maybe_unused]] auto&& cleanup = Execution::Finally ([&] () noexcept {
#if qStroika_Platform_POSIX
            ::close (fds[1]);
#elif qStroika_Platform_Windows
            ::_close (fds[1]);
#endif
        });
        auto in = FileInputStream::New (fds[0], FileStream::AdoptFDPolicy::eCloseOnDestruction, FileInputStream::eNotSeekable);
        Stroika::Frameworks::Test::ExpectAbortEnds (
            [&] () {
                byte buf[10];
                (void)in.ReadBlocking (span{buf}); // blocks: nothing is written to the pipe, so there is nothing to read
            },
            [&] () {
        // called only if the abort did not end the read: a byte to read lets it return
#if qStroika_Platform_POSIX
                // not (void)::write: g++ ignores that cast for warn_unused_result, which glibc puts on write () with _FORTIFY_SOURCE
                [[maybe_unused]] auto n = ::write (fds[1], "x", 1);
#elif qStroika_Platform_Windows
                [[maybe_unused]] auto n = ::_write (fds[1], "x", 1);
#endif
            });
    }
    GTEST_TEST (Foundation_IO_FileSystem, FileOutputStreamWriteToAFullPipeSeesAnAbort_)
    {
        Debug::TraceContextBumper ctx{"FileOutputStreamWriteToAFullPipeSeesAnAbort_"};
        int                       fds[2];
        char                      chunk[4096]{};
#if qStroika_Platform_POSIX
        ASSERT_EQ (::pipe (fds), 0);
        [[maybe_unused]] auto&& cleanup = Execution::Finally ([&] () noexcept { ::close (fds[0]); });
        // fill the pipe - in big writes, then single bytes, to the last byte - so a write blocks
        int flags = ::fcntl (fds[1], F_GETFL);
        ASSERT_EQ (::fcntl (fds[1], F_SETFL, flags | O_NONBLOCK), 0);
        for (size_t n : {sizeof (chunk), size_t{1}}) {
            while (::write (fds[1], chunk, n) > 0) {
            }
        }
        ASSERT_EQ (::fcntl (fds[1], F_SETFL, flags), 0);
#elif qStroika_Platform_Windows
        ASSERT_EQ (::_pipe (fds, 4096, _O_BINARY), 0);
        [[maybe_unused]] auto&& cleanup = Execution::Finally ([&] () noexcept {
            if (fds[0] >= 0) {
                ::_close (fds[0]);
            }
        });
        // fill the pipe: in no-wait mode a write that does not fit completes at once with 0 bytes written
        HANDLE writeEnd = reinterpret_cast<HANDLE> (::_get_osfhandle (fds[1]));
        DWORD  mode     = PIPE_NOWAIT;
        ASSERT_TRUE (::SetNamedPipeHandleState (writeEnd, &mode, nullptr, nullptr));
        for (DWORD n : {static_cast<DWORD> (sizeof (chunk)), DWORD{1}}) {
            DWORD written = 0;
            while (::WriteFile (writeEnd, chunk, n, &written, nullptr) and written != 0) {
            }
        }
        mode = PIPE_WAIT;
        ASSERT_TRUE (::SetNamedPipeHandleState (writeEnd, &mode, nullptr, nullptr));
#endif
        auto out = FileOutputStream::New (fds[1], FileStream::AdoptFDPolicy::eCloseOnDestruction);
        Stroika::Frameworks::Test::ExpectAbortEnds (
            [&] () {
                byte b{0};
                out.Write (span{&b, 1}); // blocks: the pipe is full, and nothing reads from it
            },
            [&] () {
        // called only if the abort did not end the write: make room for it, so the write returns
#if qStroika_Platform_POSIX
                ::fcntl (fds[0], F_SETFL, ::fcntl (fds[0], F_GETFL) | O_NONBLOCK);
                while (::read (fds[0], chunk, sizeof (chunk)) > 0) {
                }
#elif qStroika_Platform_Windows
                // closing the read end fails the blocked write (a broken pipe)
                ::_close (fds[0]);
                fds[0] = -1;
#endif
            });
    }

    GTEST_TEST (Foundation_IO_FileSystem, FileInputStreamDontBlockOnAPipeWithNoData_)
    {
        Debug::TraceContextBumper ctx{"FileInputStreamDontBlockOnAPipeWithNoData_"};
        int                       fds[2];
#if qStroika_Platform_Windows
        ASSERT_EQ (::_pipe (fds, 4096, _O_BINARY), 0);
#else
        ASSERT_EQ (::pipe (fds), 0);
#endif
        auto writeEnd = [&] () {
#if qStroika_Platform_Windows
            return ::_write (fds[1], "xyz", 3);
#else
            return ::write (fds[1], "xyz", 3);
#endif
        };
        auto in = FileInputStream::New (fds[0], FileStream::AdoptFDPolicy::eCloseOnDestruction, FileInputStream::eNotSeekable);
        byte buf[10];
        // nothing written yet: these must return at once, not block
        EXPECT_FALSE (in.ReadNonBlocking (span{buf}).has_value ());
        EXPECT_FALSE (in.AvailableToRead ().has_value ());
        [[maybe_unused]] auto n = writeEnd ();
        EXPECT_TRUE (in.AvailableToRead ().has_value ());
        auto r = in.ReadNonBlocking (span{buf});
        ASSERT_TRUE (r.has_value ());
        EXPECT_EQ (r->size (), 3u);
        EXPECT_FALSE (in.ReadNonBlocking (span{buf}).has_value ()); // drained
#if qStroika_Platform_Windows
        ::_close (fds[1]);
#else
        ::close (fds[1]);
#endif
        // the write end closed: end of input is something to read, so a non-blocking read returns 0 bytes, not nullopt
        auto atEnd = in.ReadNonBlocking (span{buf});
        ASSERT_TRUE (atEnd.has_value ());
        EXPECT_EQ (atEnd->size (), 0u);
    }
    GTEST_TEST (Foundation_IO_FileSystem, FileInputStreamDontBlockOnARegularFileHasData_)
    {
        Debug::TraceContextBumper ctx{"FileInputStreamDontBlockOnARegularFileHasData_"};
        filesystem::path          file    = WellKnownLocations::GetTemporary () / "Stroika-FileSystemTest-DontBlock.bin";
        [[maybe_unused]] auto&&   cleanup = Execution::Finally ([&] () noexcept {
            error_code ec;
            filesystem::remove (file, ec);
        });
        {
            auto out = FileOutputStream::New (file);
            out.Write (Memory::BLOB::FromRaw (string{"hello"}));
        }
        auto in = FileInputStream::New (file);
        EXPECT_TRUE (in.AvailableToRead ().has_value ());
        byte buf[10];
        auto r = in.ReadNonBlocking (span{buf});
        ASSERT_TRUE (r.has_value ());
        EXPECT_EQ (r->size (), 5u);
    }

    /*
     *  The internally synchronized file streams lock a mutex in each method, and the rep's own methods call others of the stream
     *  (Close calls IsOpen), so the lock must be one a thread can take again.
     */
    GTEST_TEST (Foundation_IO_FileSystem, InternallySynchronizedFileStreams_WriteReadCloseDoNotDeadlock_)
    {
        Debug::TraceContextBumper ctx{"InternallySynchronizedFileStreams_WriteReadCloseDoNotDeadlock_"};
        filesystem::path          folder = WellKnownLocations::GetTemporary () / "Stroika-FileSystemTest-InternallySynchronized";
        filesystem::remove_all (folder);
        [[maybe_unused]] auto&& cleanup = Execution::Finally ([&] () noexcept {
            error_code ec;
            filesystem::remove_all (folder, ec);
        });
        filesystem::create_directories (folder);
        filesystem::path file = folder / "a.bin";
        {
            auto out = FileOutputStream::New (Execution::InternallySynchronized::eInternallySynchronized, file);
            out.Write (Memory::BLOB::FromRaw (string{"hello"}));
            out.Close ();
            EXPECT_FALSE (out.IsOpen ());
        }
        {
            auto in = FileInputStream::New (Execution::InternallySynchronized::eInternallySynchronized, file);
            byte buf[10];
            EXPECT_EQ (in.ReadBlocking (span{buf}).size (), 5u);
            EXPECT_EQ (in.ReadBlocking (span{buf}).size (), 0u); // EOF
            in.Close ();
            EXPECT_FALSE (in.IsOpen ());
        }
    }

    /*
     *  AvailableToRead () returns 0 at the end of the stream (@see InputStream::Ptr::ReadAllAvailable), never a guess of 1.
     */
    GTEST_TEST (Foundation_IO_FileSystem, FileInputStreamAvailableToReadIsZeroAtEndOfFile_)
    {
        Debug::TraceContextBumper ctx{"FileInputStreamAvailableToReadIsZeroAtEndOfFile_"};
        filesystem::path          folder = WellKnownLocations::GetTemporary () / "Stroika-FileSystemTest-AvailableToRead";
        filesystem::remove_all (folder);
        [[maybe_unused]] auto&& cleanup = Execution::Finally ([&] () noexcept {
            error_code ec;
            filesystem::remove_all (folder, ec);
        });
        filesystem::create_directories (folder);
        filesystem::path file = folder / "a.bin";
        FileOutputStream::New (file).Write (Memory::BLOB::FromRaw (string{"hello"}));
        auto in = FileInputStream::New (file);
        EXPECT_GT (in.AvailableToRead ().value_or (0), 0u);
        byte buf[10];
        EXPECT_EQ (in.ReadBlocking (span{buf}).size (), 5u);
        EXPECT_EQ (in.AvailableToRead (), optional<size_t>{0u}); // EOF
        EXPECT_EQ (in.ReadBlocking (span{buf}).size (), 0u);
    }

    // The blocking seek of any stream: SeekBlocking where the stream has one (an InputStream::Ptr or StreamReader, whose Seek takes a
    // NoDataAvailableHandling), else Seek (an OutputStream::Ptr: a write's seek never waits for data)
    template <typename STREAM>
    Streams::SeekOffsetType SeekBlocking_ (STREAM&& s, Streams::Whence whence, Streams::SignedSeekOffsetType offset)
    {
        if constexpr (requires { s.SeekBlocking (whence, offset); }) {
            return s.SeekBlocking (whence, offset);
        }
        else {
            return s.Seek (whence, offset);
        }
    }

    /*
     *  A file's offsets run from 0 to its size, the end included: a Seek to one of them succeeds, and a Seek outside them throws
     *  range_error - whatever the Whence - leaving the offset where it was (@see Streams::Stream, "Seeking").
     */
    template <typename STREAM>
    void CheckFileSeekRule_ (const STREAM& s, Streams::SeekOffsetType length)
    {
        using Streams::SignedSeekOffsetType;
        using Streams::Whence;
        const SignedSeekOffsetType len = static_cast<SignedSeekOffsetType> (length);
        auto arg = [&] (Whence whence, SignedSeekOffsetType target, SignedSeekOffsetType cur) -> SignedSeekOffsetType {
            switch (whence) {
                case Whence::eFromStart:
                    return target;
                case Whence::eFromCurrent:
                    return target - cur;
                case Whence::eFromEnd:
                    return target - len;
            }
            return 0;
        };
        for (Whence whence : {Whence::eFromStart, Whence::eFromCurrent, Whence::eFromEnd}) {
            SeekBlocking_ (s, Whence::eFromStart, 1);
            EXPECT_EQ (SeekBlocking_ (s, whence, arg (whence, len, 1)), length);
            EXPECT_EQ (s.GetOffset (), length);
            SeekBlocking_ (s, Whence::eFromStart, 1);
            EXPECT_EQ (SeekBlocking_ (s, whence, arg (whence, 0, 1)), 0u);
            for (SignedSeekOffsetType from : {SignedSeekOffsetType{1}, SignedSeekOffsetType{0}, len}) {
                SeekBlocking_ (s, Whence::eFromStart, from);
                EXPECT_THROW (SeekBlocking_ (s, whence, arg (whence, len + 1, from)), range_error);
                EXPECT_EQ (s.GetOffset (), static_cast<Streams::SeekOffsetType> (from));
                EXPECT_THROW (SeekBlocking_ (s, whence, arg (whence, -1, from)), range_error);
                EXPECT_EQ (s.GetOffset (), static_cast<Streams::SeekOffsetType> (from));
            }
        }
    }
    GTEST_TEST (Foundation_IO_FileSystem, FileStreams_SeekOutsideTheFileThrowsRangeError_OffsetUnchanged_)
    {
        Debug::TraceContextBumper ctx{"FileStreams_SeekOutsideTheFileThrowsRangeError_OffsetUnchanged_"};
        filesystem::path          folder = WellKnownLocations::GetTemporary () / "Stroika-FileSystemTest-SeekRule";
        filesystem::remove_all (folder);
        [[maybe_unused]] auto&& cleanup = Execution::Finally ([&] () noexcept {
            error_code ec;
            filesystem::remove_all (folder, ec);
        });
        filesystem::create_directories (folder);
        filesystem::path file = folder / "a.bin";
        {
            auto out = FileOutputStream::New (file);
            out.Write (Memory::BLOB::FromRaw (string{"abcdefghijklmnopqrstuvwxyz"}));
            CheckFileSeekRule_ (out, 26);
        }
        EXPECT_EQ (filesystem::file_size (file), 26u); // refused seeks left the file as it was
        auto in = FileInputStream::New (file);
        CheckFileSeekRule_ (in, 26);
        in.SeekBlocking (0);
        EXPECT_EQ (in.RemainingLength (), optional<Streams::SeekOffsetType>{26u}); // what a seek past the end could no longer break
    }

    /*
     *  A temporary file's name is not the same in each run, nor in each process - two processes in one folder must not try the
     *  same names in the same order: ::srand (1) before each of two creates gives each what every process starts with, were
     *  the names ::rand ()'s.
     */
    GTEST_TEST (Foundation_IO_FileSystem, CreateTmpFile_NotTheSameNameEachRun_)
    {
        Debug::TraceContextBumper ctx{"CreateTmpFile_NotTheSameNameEachRun_"};
        filesystem::path          folder = WellKnownLocations::GetTemporary () / "Stroika-FileSystemTest-CreateTmpFile";
        filesystem::remove_all (folder);
        filesystem::create_directories (folder / "a");
        filesystem::create_directories (folder / "b");
        [[maybe_unused]] auto&& cleanup = Execution::Finally ([&] () noexcept {
            error_code ec;
            filesystem::remove_all (folder, ec);
        });
        ::srand (1);
        filesystem::path first = CreateTmpFile ("t.txt"sv, folder / "a");
        ::srand (1);
        filesystem::path second = CreateTmpFile ("t.txt"sv, folder / "b");
        EXPECT_NE (first.filename (), second.filename ());
    }

    /*
     *  The error f () throws - none if it throws none; and anything but a system_error fails the test.
     */
    template <typename F>
    error_code ErrorThrownBy_ (F&& f)
    {
        try {
            f ();
        }
        catch (const system_error& e) {
            return e.code ();
        }
        catch (const exception& e) {
            ADD_FAILURE () << "threw something which is not a system_error: " << e.what ();
        }
        return {};
    }

#if qStroika_Platform_POSIX
    /*
     *  Close () reports a failure of the close itself - the one error a destructor cannot throw.
     */
    GTEST_TEST (Foundation_IO_FileSystem, FileOutputStreamCloseThrowsIfTheCloseFails_)
    {
        Debug::TraceContextBumper ctx{"FileOutputStreamCloseThrowsIfTheCloseFails_"};
        int                       fds[2];
        ASSERT_EQ (::pipe (fds), 0);
        [[maybe_unused]] auto&& cleanup = Execution::Finally ([&] () noexcept { ::close (fds[0]); });
        auto                    out     = FileOutputStream::New (fds[1], FileStream::AdoptFDPolicy::eCloseOnDestruction);
        ASSERT_EQ (::close (fds[1]), 0); // behind the stream's back: its own close then fails (EBADF)
        EXPECT_TRUE (ErrorThrownBy_ ([&] () { out.Close (); }) == errc::bad_file_descriptor);
        EXPECT_FALSE (out.IsOpen ()); // the descriptor is gone whether or not the close succeeded, so the destructor must not close it again
    }

    /*
     *  Close () closes the stream even when its flush fails (an fsync of a pipe does), then reports that failure: a retry could
     *  otherwise find the failed flush's error cleared, and so succeed, though the data was lost.
     */
    GTEST_TEST (Foundation_IO_FileSystem, FileOutputStreamCloseClosesEvenIfTheFlushFails_)
    {
        Debug::TraceContextBumper ctx{"FileOutputStreamCloseClosesEvenIfTheFlushFails_"};
        int                       fds[2];
        ASSERT_EQ (::pipe (fds), 0);
        [[maybe_unused]] auto&& cleanup = Execution::Finally ([&] () noexcept { ::close (fds[0]); });
        auto out = FileOutputStream::New (fds[1], FileStream::AdoptFDPolicy::eCloseOnDestruction, FileOutputStream::eNotSeekable,
                                          FileOutputStream::eToDisk);
        EXPECT_NE (ErrorThrownBy_ ([&] () { out.Close (); }), error_code{}); // fsync of a pipe fails
        EXPECT_FALSE (out.IsOpen ());
        EXPECT_EQ (::fcntl (fds[1], F_GETFD), -1); // really closed
        EXPECT_EQ (errno, EBADF);
    }
#endif

    /*
     *  A file name that fits - 255 characters, the longest most file systems allow - but not once a temporary file's "-NNNN" is
     *  added to it. On Windows (no long path support) the whole path is then longer than MAX_PATH, which fails it first.
     */
    filesystem::path LongestFileName_ ()
    {
        return string (250, 'a') + ".json";
    }

    /*
     *  CreateTmpFile retries only a name already taken: any other failure throws at once, saying why.
     */
    GTEST_TEST (Foundation_IO_FileSystem, CreateTmpFile_ThrowsWhyItFailed_)
    {
        Debug::TraceContextBumper ctx{"CreateTmpFile_ThrowsWhyItFailed_"};
        filesystem::path          folder = WellKnownLocations::GetTemporary () / "Stroika-FileSystemTest-CreateTmpFile-Fails";
        filesystem::remove_all (folder);
        filesystem::create_directories (folder);
        [[maybe_unused]] auto&& cleanup = Execution::Finally ([&] () noexcept {
            error_code ec;
            filesystem::remove_all (folder, ec);
        });

        error_code ec = ErrorThrownBy_ ([&] () { (void)CreateTmpFile ("t.txt"sv, folder / "missing"); });
        EXPECT_TRUE (Execution::IsA (ec, errc::no_such_file_or_directory)) << ec.message ();
        ec = ErrorThrownBy_ ([&] () { (void)CreateTmpFile (String{LongestFileName_ ()}, folder); });
#if qStroika_Platform_POSIX
        EXPECT_TRUE (Execution::IsA (ec, errc::filename_too_long)) << ec.message ();
#else
        EXPECT_TRUE (ec and not Execution::IsA (ec, errc::file_exists)) << ec.message ();
#endif
    }

    /*
     *  ThroughTmpFileWriter writes a file whole: its temporary file, beside the real one (so Commit's rename stays on one file
     *  system), replaces the real one on Commit.
     */
    GTEST_TEST (Foundation_IO_FileSystem, ThroughTmpFileWriter_WriteThenCommit_)
    {
        Debug::TraceContextBumper ctx{"ThroughTmpFileWriter_WriteThenCommit_"};
        filesystem::path          folder = WellKnownLocations::GetTemporary () / "Stroika-FileSystemTest-ThroughTmpFileWriter";
        filesystem::remove_all (folder);
        [[maybe_unused]] auto&& cleanup = Execution::Finally ([&] () noexcept {
            error_code ec;
            filesystem::remove_all (folder, ec);
        });

        filesystem::path realFile = folder / "a.b.json"; // its folder is made by ThroughTmpFileWriter
        for (const char* text : {"first", "second"}) {   // the second replaces the first
            ThroughTmpFileWriter tmpFile{realFile};
            EXPECT_EQ (tmpFile.GetTmpFilePath ().parent_path (), folder);
            EXPECT_TRUE (filesystem::is_regular_file (tmpFile.GetTmpFilePath ()));
            FileOutputStream::New (tmpFile.GetFilePath ()).Write (Memory::BLOB::FromRaw (string{text})); // the stream, let go here, is closed before Commit
            tmpFile.Commit ();
            EXPECT_EQ (FileInputStream::New (realFile).ReadAll ().As<string> (), text);
        }
        EXPECT_EQ (distance (filesystem::directory_iterator{folder}, filesystem::directory_iterator{}), 1); // no temporary file left
    }

#if qStroika_Platform_Windows
    /*
     *  Commit retries, for fRetryOnSharingViolationFor, while another process (e.g. a virus scanner) holds the real file open
     *  without sharing it for delete, so the rename onto it fails: here a thread lets go of it after a short while.
     */
    GTEST_TEST (Foundation_IO_FileSystem, ThroughTmpFileWriter_CommitRetriesWhileTheRealFileIsHeldOpen_)
    {
        Debug::TraceContextBumper ctx{"ThroughTmpFileWriter_CommitRetriesWhileTheRealFileIsHeldOpen_"};
        filesystem::path          folder = WellKnownLocations::GetTemporary () / "Stroika-FileSystemTest-ThroughTmpFileWriter-Held";
        filesystem::remove_all (folder);
        [[maybe_unused]] auto&& cleanup = Execution::Finally ([&] () noexcept {
            error_code ec;
            filesystem::remove_all (folder, ec);
        });

        filesystem::path realFile = folder / "a.b.json";
        {
            ThroughTmpFileWriter tmpFile{realFile};
            FileOutputStream::New (tmpFile.GetFilePath ()).Write (Memory::BLOB::FromRaw (string{"first"}));
            tmpFile.Commit ();
        }

        // read and write sharing, but no FILE_SHARE_DELETE: replacing the file fails until this handle is closed
        HANDLE hold = ::CreateFileW (realFile.c_str (), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING,
                                     FILE_ATTRIBUTE_NORMAL, nullptr);
        ASSERT_NE (hold, INVALID_HANDLE_VALUE);
        thread                  releaser{[&] () {
            this_thread::sleep_for (300ms);
            ::CloseHandle (hold);
        }};
        [[maybe_unused]] auto&& joinReleaser = Execution::Finally ([&] () noexcept { releaser.join (); });

        ThroughTmpFileWriter tmpFile{realFile};
        FileOutputStream::New (tmpFile.GetFilePath ()).Write (Memory::BLOB::FromRaw (string{"second"}));
        tmpFile.fRetryOnSharingViolationFor = 10s; // far longer than the hold, so a slow machine still passes
        tmpFile.Commit ();
        EXPECT_EQ (FileInputStream::New (realFile).ReadAll ().As<string> (), "second");
    }
#endif

    /*
     *  ThroughTmpFileWriter throws where it cannot create its temporary file.
     */
    GTEST_TEST (Foundation_IO_FileSystem, ThroughTmpFileWriter_ThrowsWhereItCannotCreateItsTmpFile_)
    {
        Debug::TraceContextBumper ctx{"ThroughTmpFileWriter_ThrowsWhereItCannotCreateItsTmpFile_"};
        filesystem::path          folder = WellKnownLocations::GetTemporary () / "Stroika-FileSystemTest-ThroughTmpFileWriter-Fails";
        filesystem::remove_all (folder);
        [[maybe_unused]] auto&& cleanup = Execution::Finally ([&] () noexcept {
            error_code ec;
            filesystem::remove_all (folder, ec);
        });

        error_code ec = ErrorThrownBy_ ([&] () { [[maybe_unused]] ThroughTmpFileWriter tmpFile{folder / LongestFileName_ ()}; });
#if qStroika_Platform_POSIX
        EXPECT_TRUE (Execution::IsA (ec, errc::filename_too_long)) << ec.message ();
#else
        EXPECT_TRUE (ec and not Execution::IsA (ec, errc::file_exists)) << ec.message ();
#endif
    }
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
