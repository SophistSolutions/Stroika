/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
//  TEST    Foundation::Streams
#include "Stroika/Foundation/StroikaPreComp.h"

#include <cstring>
#include <fstream>
#include <functional>
#include <iostream>
#include <sstream>

#include "Stroika/Foundation/Characters/CharacterEncodingException.h"
#include "Stroika/Foundation/Debug/Visualizations.h"
#include "Stroika/Foundation/Execution/ProgressMonitor.h"
#include "Stroika/Foundation/Execution/Thread.h"
#include "Stroika/Foundation/IO/FileSystem/FileInputStream.h"
#include "Stroika/Foundation/IO/FileSystem/TemporaryFile.h"
#include "Stroika/Foundation/Math/Common.h"
#include "Stroika/Foundation/Memory/BLOB.h"
#include "Stroika/Foundation/Memory/Common.h"
#include "Stroika/Foundation/Streams/BinaryToText.h"
#include "Stroika/Foundation/Streams/BufferedInputStream.h"
#include "Stroika/Foundation/Streams/BufferedOutputStream.h"
#include "Stroika/Foundation/Streams/Copy.h"
#include "Stroika/Foundation/Streams/ExternallyOwnedSpanInputStream.h"
#include "Stroika/Foundation/Streams/InputSubStream.h"
#include "Stroika/Foundation/Streams/IterableToInputStream.h"
#include "Stroika/Foundation/Streams/LoggingInputOutputStream.h"
#include "Stroika/Foundation/Streams/MemoryStream.h"
#include "Stroika/Foundation/Streams/OutputStream.h"
#include "Stroika/Foundation/Streams/SharedMemoryStream.h"
#include "Stroika/Foundation/Streams/StreamReader.h"
#include "Stroika/Foundation/Streams/TextToBinary.h"
#include "Stroika/Foundation/Streams/ToSeekableInputStream.h"
#include "Stroika/Foundation/Streams/iostream/InputStreamFromStdIStream.h"
#include "Stroika/Foundation/Streams/iostream/OutputStreamFromStdOStream.h"

#include "Stroika/Frameworks/Test/TestHarness.h"

using namespace Stroika::Foundation;
using namespace Stroika::Foundation::Streams;
using namespace Stroika::Foundation::Streams::iostream;

using namespace Stroika::Frameworks;

using std::byte;

#if qStroika_HasComponent_googletest
namespace {
    GTEST_TEST (Foundation_Streams, BasicBinaryInputStream_)
    {
        {
            MemoryStream::Ptr<byte> s = MemoryStream::New<byte> ();
            EXPECT_NE (s, nullptr);
            EXPECT_TRUE (s.IsSeekable ());
        }
        {
            const char              kData[] = "1";
            MemoryStream::Ptr<byte> s       = MemoryStream::New<byte> (as_bytes (span{kData}));
            EXPECT_NE (s, nullptr);
            EXPECT_TRUE (s.IsSeekable ());
            byte result[100] = {byte{0}};
            EXPECT_EQ (s.ReadBlocking (span{result}).size (), 2u);
            EXPECT_EQ (to_integer<char> (result[0]), '1');
            EXPECT_EQ (to_integer<char> (result[1]), '\0');
        }
    }
}

namespace {
    GTEST_TEST (Foundation_Streams, BasicBinaryOutputStream_)
    {
        {
            MemoryStream::Ptr<byte> s = MemoryStream::New<byte> ();
            EXPECT_NE (s, nullptr);
            EXPECT_TRUE (s.IsSeekable ());
        }
        {
            MemoryStream::Ptr<byte> s = MemoryStream::New<byte> ();
            EXPECT_NE (s, nullptr);
            EXPECT_TRUE (s.IsSeekable ());

            using namespace Memory;
            constexpr byte kData_[] = {3_b, 53_b, 43_b, 23_b, 3_b};
            s.Write (span{kData_});
            Memory::BLOB b = s.As<Memory::BLOB> ();
            EXPECT_TRUE (b.size () == sizeof (kData_));
            EXPECT_TRUE (b == Memory::BLOB{span{kData_}});
        }
    }
}

namespace {
    GTEST_TEST (Foundation_Streams, BasicBinaryInputOutputStream_)
    {
        {
            MemoryStream::Ptr<byte> s = MemoryStream::New<byte> ();
            EXPECT_TRUE (s != nullptr);
            EXPECT_TRUE (s.IsSeekable ());
            EXPECT_TRUE (static_cast<InputStream::Ptr<byte>> (s).IsSeekable ());
            EXPECT_TRUE (static_cast<OutputStream::Ptr<byte>> (s).IsSeekable ());
        }
        {
            MemoryStream::Ptr<byte> s = MemoryStream::New<byte> ();
            EXPECT_TRUE (s != nullptr);

            const uint8_t kData_[] = {3, 53, 43, 23, 3};
            s.Write (span{kData_});
            Memory::BLOB b = s.As<Memory::BLOB> ();
            EXPECT_EQ (b.size (), sizeof (kData_));
            EXPECT_EQ (b, Memory::BLOB (std::begin (kData_), std::end (kData_)));
        }
        {
            MemoryStream::Ptr<byte> s = MemoryStream::New<byte> ();
            EXPECT_EQ (s.GetReadOffset (), 0);
            EXPECT_EQ (s.GetWriteOffset (), 0);
            const uint8_t kData_[] = {3, 53, 43, 23, 3};
            s.Write (span{kData_});
            EXPECT_EQ (s.GetReadOffset (), 0u);
            EXPECT_EQ (s.GetWriteOffset (), sizeof (kData_));
            byte bArr[1024];
            Verify (s.ReadBlocking (span{bArr}).size () == sizeof (kData_));
            EXPECT_EQ (s.GetReadOffset (), sizeof (kData_));
            EXPECT_EQ (s.GetWriteOffset (), sizeof (kData_));
            EXPECT_EQ ((Memory::BLOB{std::begin (bArr), std::begin (bArr) + s.GetReadOffset ()}),
                       (Memory::BLOB{std::begin (kData_), std::end (kData_)}));
        }
    }
}

namespace {
    GTEST_TEST (Foundation_Streams, BinaryOutputStreamFromOStreamAdapter_)
    {
        {
            stringstream                          s;
            OutputStreamFromStdOStream::Ptr<byte> so       = OutputStreamFromStdOStream::New<byte> (s);
            const char                            kData_[] = "ddasdf3294234";
            so.Write (span{kData_, ::strlen (kData_)});
            EXPECT_TRUE (s.str () == kData_);
        }
    }
}

namespace {
    // A std::streambuf that discards what is written to it, counting how often it is asked to sync (flush).
    struct SyncCountingStreamBuf_ : std::streambuf {
        int fSyncCount{0};
        int sync () override
        {
            ++fSyncCount;
            return 0;
        }
        int_type overflow (int_type c) override
        {
            return traits_type::not_eof (c);
        }
        std::streamsize xsputn (const char*, std::streamsize n) override
        {
            return n;
        }
    };
    GTEST_TEST (Foundation_Streams, BufferedOutputStream_FlushesInnerStreamOnlyOnFlush_)
    {
        SyncCountingStreamBuf_                buf;
        std::ostream                          os{&buf};
        OutputStreamFromStdOStream::Ptr<byte> inner = OutputStreamFromStdOStream::New<byte> (os);
        BufferedOutputStream::Ptr<byte>       out   = BufferedOutputStream::New<byte> (inner);
        const vector<byte>                    kData (100 * 1024);
        out.Write (span{kData}); // overflows the buffer (at least 16K) several times
        EXPECT_EQ (buf.fSyncCount, 0);
        out.Flush ();
        EXPECT_EQ (buf.fSyncCount, 1);
    }
}

namespace {
    GTEST_TEST (Foundation_Streams, BufferedOutputStream_ZeroSizeBuffer_WritesThrough_)
    {
        Debug::TraceContextBumper ctx{"BufferedOutputStream_ZeroSizeBuffer_WritesThrough_"};
        // a zero-size buffer means no buffering: each Write goes straight to the inner stream
        MemoryStream::Ptr<byte>         inner = MemoryStream::New<byte> ();
        BufferedOutputStream::Ptr<byte> out   = BufferedOutputStream::New<byte> (inner, 0);
        const vector<byte>              kData (26, byte{'x'});
        out.Write (span{kData});
        EXPECT_EQ (inner.As<Memory::BLOB> ().size (), kData.size ());
        out.Write (span{kData}.subspan (0, 3));
        EXPECT_EQ (inner.As<Memory::BLOB> ().size (), kData.size () + 3);
    }
}

namespace {
    GTEST_TEST (Foundation_Streams, BufferedOutputStream_InternallySynchronized_ReturnsBufferedOutputStreamPtr_)
    {
        Debug::TraceContextBumper ctx{"BufferedOutputStream_InternallySynchronized_ReturnsBufferedOutputStreamPtr_"};
        // New (eInternallySynchronized, ...) is declared to return a BufferedOutputStream::Ptr, for each buffer size class
        const vector<byte> kData (20 * 1024, byte{'x'});
        for (optional<size_t> bufferSize : {optional<size_t>{100}, optional<size_t>{5000}, optional<size_t>{}}) {
            MemoryStream::Ptr<byte>         inner = MemoryStream::New<byte> ();
            BufferedOutputStream::Ptr<byte> out   = BufferedOutputStream::New<byte> (Execution::eInternallySynchronized, inner, bufferSize);
            out.Write (span{kData});
            out.Flush ();
            EXPECT_EQ (inner.As<Memory::BLOB> ().size (), kData.size ()) << "bufferSize " << (bufferSize ? *bufferSize : 0);
        }
        {
            // a zero-size buffer (only Flush is exercised here)
            MemoryStream::Ptr<byte>         inner = MemoryStream::New<byte> ();
            BufferedOutputStream::Ptr<byte> out   = BufferedOutputStream::New<byte> (Execution::eInternallySynchronized, inner, 0);
            out.Flush ();
        }
    }
}

namespace {
    GTEST_TEST (Foundation_Streams, BufferedOutputStream_BufferSizeAndAbortOfEveryRepSize_)
    {
        // New makes a different rep for no buffer, a small one, and a large one
        for (optional<size_t> bufSize : {optional<size_t>{0}, optional<size_t>{100}, optional<size_t>{}, optional<size_t>{64 * 1024}}) {
            MemoryStream::Ptr<byte> inner = MemoryStream::New<byte> ();
            {
                BufferedOutputStream::Ptr<byte> out = BufferedOutputStream::New<byte> (inner, bufSize);
                EXPECT_GE (out.GetBufferSize (), bufSize.value_or (0));
                out.SetBufferSize (10 * 1024);
                EXPECT_GE (out.GetBufferSize (), 10u * 1024);
                const byte kByte{1};
                out.Write (span{&kByte, 1});
                out.Abort ();
            }
            EXPECT_TRUE (inner.As<Memory::BLOB> ().empty ());
        }
    }
}

namespace {
    namespace TestBasicTextOutputStream_ {
        namespace Private_ {
            using Characters::Character;
            using Characters::String;
            void T1_ ()
            {
                MemoryStream::Ptr<Character> out = MemoryStream::New<Character> ();
                out << "abc";
                EXPECT_TRUE (out.As<String> () == "abc");
                out << "123";
                EXPECT_TRUE (out.As<String> () == "abc123");
            }
            void T2_ ()
            {
                MemoryStream::Ptr<Character> out = MemoryStream::New<Character> ();
                out << "abc";
                EXPECT_TRUE (out.As<String> () == "abc");
                out << "123";
                EXPECT_TRUE (out.As<String> () == "abc123");
                out.SeekWrite (2);
                out.SeekRead (3); // safe but irrelevant, as we don't read
                out << "C";
                EXPECT_TRUE (out.As<String> () == "abC123");
            }
        }
    }
    GTEST_TEST (Foundation_Streams, TestBasicTextOutputStream_)
    {
        using namespace TestBasicTextOutputStream_;
        Private_::T1_ ();
        Private_::T2_ ();
    }
}

namespace {
    GTEST_TEST (Foundation_Streams, TextReaderFromIterableAndString)
    {
        using Characters::Character;
        using Characters::String;
        {
            Traversal::Iterable<Character> s  = String{"This"};
            BinaryToText::Reader::Ptr      tr = BinaryToText::Reader::New (s);
            EXPECT_TRUE (tr.ReadAll () == "This");
        }
        {
            EXPECT_TRUE ((BinaryToText::Reader::New (String{"hello world"}).ReadAll () == "hello world"));
        }
    }
}

namespace {
    GTEST_TEST (Foundation_Streams, TextReaderFromBLOB)
    {
        using Characters::Character;
        using Characters::String;
        {
            Memory::BLOB              s  = Memory::BLOB::FromRaw (u8"Testing 1, 2, 3");
            BinaryToText::Reader::Ptr tr = BinaryToText::Reader::New (s);
            EXPECT_EQ (tr.ReadAll (), "Testing 1, 2, 3");
        }
    }

    /*
     *  A seekable text reader whose source has nothing yet answers a non-blocking read with the unexpected EWouldBlock - and reads the text
     *  once it comes. Before Stroika v3.0d26 it threw EWouldBlock, where InputStream's IRep::Read promises it is returned.
     */
    GTEST_TEST (Foundation_Streams, TextReaderSeekable_NothingYet_ReadNonBlocking_)
    {
        using Characters::Character;
        InputOutputStream::Ptr<byte> source = SharedMemoryStream::New<byte> ();
        // an explicit CodeCvt: the default looks for a byte order mark, so would wait for the first bytes
        BinaryToText::Reader::Ptr tr =
            BinaryToText::Reader::New (source, Characters::CodeCvt<>{Characters::UnicodeExternalEncodings::eUTF8}, SeekableFlag::eSeekable);
        Character buf[3];
        EXPECT_FALSE (tr.ReadNonBlocking (span{buf}).has_value ());
        source.Write (as_bytes (span{"hi", 2}));
        auto r = tr.ReadNonBlocking (span{buf});
        ASSERT_TRUE (r.has_value ());
        EXPECT_EQ (Characters::String{*r}, "hi");
    }

    /*
     *  A seekable text reader's read into a small buffer returns a span of that buffer. Before Stroika v3.0d26 it returned a
     *  span of its own temporary buffer, gone once Read returned - though it had copied the text into the caller's.
     */
    GTEST_TEST (Foundation_Streams, TextReaderSeekable_SmallReadReturnsCallersBuffer_)
    {
        using Characters::Character;
        BinaryToText::Reader::Ptr tr = BinaryToText::Reader::New (MemoryStream::New<byte> (as_bytes (span{"hello", 5})), SeekableFlag::eSeekable);
        Character       buf[3];
        span<Character> r = tr.ReadBlocking (span{buf});
        ASSERT_EQ (r.data (), buf); // first: the old span's text was a dead stack buffer's
        EXPECT_EQ (Characters::String{r}, "hel");
    }

    // Seek (eFromEnd, n) is relative to the end of the text, whatever has been read so far.
    GTEST_TEST (Foundation_Streams, TextReaderSeekable_SeekFromEnd_)
    {
        using Characters::Character;
        BinaryToText::Reader::Ptr tr = BinaryToText::Reader::New (MemoryStream::New<byte> (as_bytes (span{"abcdef", 6})), SeekableFlag::eSeekable);
        EXPECT_EQ (tr.SeekBlocking (Whence::eFromEnd, -1), 5u);
        optional<Character> c = tr.ReadBlocking ();
        ASSERT_TRUE (c.has_value ());
        EXPECT_EQ (c->GetCharacterCode (), U'f');
        EXPECT_EQ (tr.SeekBlocking (Whence::eFromEnd, -6), 0u);
        c = tr.ReadBlocking ();
        ASSERT_TRUE (c.has_value ());
        EXPECT_EQ (c->GetCharacterCode (), U'a');
    }

    /*
     *  Text read from bytes that carry no byte order mark, with no encoding named, is UTF-8 - whatever the program's global
     *  locale; a byte order mark, where there is one, says what it is instead (@see Characters::ByteOrderMark).
     */
    GTEST_TEST (Foundation_Streams, TextReaderDefaultsToUTF8_)
    {
        using Characters::String;
        // c a f e-acute space, and two CJK ideographs - as code points, and below as bytes, since C++ source stays ASCII
        constexpr char32_t kCodePoints_[] = {'c', 'a', 'f', 0xE9, ' ', 0x65E5, 0x672C};
        const String       kText_{span{kCodePoints_}};
        // kText_ as UTF-8, with no byte order mark, and with one
        constexpr uint8_t kUTF8_[]        = {'c', 'a', 'f', 0xC3, 0xA9, ' ', 0xE6, 0x97, 0xA5, 0xE6, 0x9C, 0xAC};
        constexpr uint8_t kUTF8WithBOM_[] = {0xEF, 0xBB, 0xBF, 'c', 'a', 'f', 0xC3, 0xA9, ' ', 0xE6, 0x97, 0xA5, 0xE6, 0x9C, 0xAC};
        // and as UTF-16LE, with its byte order mark
        constexpr uint8_t kUTF16LEWithBOM_[] = {0xFF, 0xFE, 'c', 0, 'a', 0, 'f', 0, 0xE9, 0, ' ', 0, 0xE5, 0x65, 0x2C, 0x67};
        EXPECT_EQ (BinaryToText::Convert (Memory::BLOB{as_bytes (span{kUTF8_})}), kText_);
        EXPECT_EQ (BinaryToText::Reader::New (Memory::BLOB{as_bytes (span{kUTF8_})}).ReadAll (), kText_);
        EXPECT_EQ (BinaryToText::Convert (Memory::BLOB{as_bytes (span{kUTF8WithBOM_})}), kText_);
        EXPECT_EQ (BinaryToText::Convert (Memory::BLOB{as_bytes (span{kUTF16LEWithBOM_})}), kText_);
        // a byte order mark with nothing after it is still read as one
        constexpr uint8_t kUTF16LEBOMAlone_[] = {0xFF, 0xFE};
        EXPECT_EQ (BinaryToText::Convert (Memory::BLOB{as_bytes (span{kUTF16LEBOMAlone_})}), String{});
        // with ByteOrderMarkOr: a byte order mark still decides, and without one its fIfNone does
        constexpr uint8_t                   kUTF16LE_[] = {'c', 0, 'a', 0, 'f', 0, 0xE9, 0, ' ', 0, 0xE5, 0x65, 0x2C, 0x67};
        const BinaryToText::ByteOrderMarkOr kElseUTF16LE_{Characters::CodeCvt<>{Characters::UnicodeExternalEncodings::eUTF16_LE}};
        EXPECT_EQ (BinaryToText::Convert (Memory::BLOB{as_bytes (span{kUTF16LE_})}, kElseUTF16LE_), kText_);
        EXPECT_EQ (BinaryToText::Reader::New (Memory::BLOB{as_bytes (span{kUTF16LE_})}, kElseUTF16LE_).ReadAll (), kText_);
        EXPECT_EQ (BinaryToText::Convert (Memory::BLOB{as_bytes (span{kUTF8WithBOM_})}, kElseUTF16LE_), kText_);
    }

    /*
     *  Text in a named code page - Windows-1252, which CodeCvt has a built-in table for on every platform.
     */
    GTEST_TEST (Foundation_Streams, TextReaderCodePage_)
    {
        using Characters::String;
        // c a f e-acute, in Windows-1252
        constexpr uint8_t           kCP1252_[]     = {'c', 'a', 'f', 0xE9};
        constexpr char32_t          kCodePoints_[] = {'c', 'a', 'f', 0xE9};
        const Characters::CodeCvt<> kCP1252Cvt_{Characters::WellKnownCodePages::kANSI};
        EXPECT_EQ (BinaryToText::Convert (Memory::BLOB{as_bytes (span{kCP1252_})}, kCP1252Cvt_), String{span{kCodePoints_}});
        EXPECT_EQ (BinaryToText::Reader::New (Memory::BLOB{as_bytes (span{kCP1252_})}, kCP1252Cvt_).ReadAll (), String{span{kCodePoints_}});
    }

    /*
     *  CodeCvt<>::PlatformDefault (): on Windows the ANSI code page - so a legacy file, with no byte order mark, reads as Windows
     *  programs read it. ASCII reads as itself everywhere.
     */
    GTEST_TEST (Foundation_Streams, TextReaderPlatformDefault_)
    {
        using Characters::String;
        const BinaryToText::ByteOrderMarkOr kElsePlatformDefault_{Characters::CodeCvt<>::PlatformDefault ()};
        constexpr uint8_t                   kASCII_[] = {'p', 'l', 'a', 'i', 'n'};
        EXPECT_EQ (BinaryToText::Convert (Memory::BLOB{as_bytes (span{kASCII_})}, kElsePlatformDefault_), String{"plain"sv});
#if qStroika_Platform_Windows
        // c a f e-acute, in Windows-1252
        constexpr uint8_t  kCP1252_[]     = {'c', 'a', 'f', 0xE9};
        constexpr char32_t kCodePoints_[] = {'c', 'a', 'f', 0xE9};
        if (::GetACP () == 1252) {
            EXPECT_EQ (BinaryToText::Convert (Memory::BLOB{as_bytes (span{kCP1252_})}, kElsePlatformDefault_), String{span{kCodePoints_}});
        }
        else {
            Stroika::Frameworks::Test::WarnTestIssue (
                "TextReaderPlatformDefault_'s Windows-1252 check skipped: this system's ANSI code page is not 1252");
        }
#endif
    }

    // e-acute, and the Unicode replacement character
    constexpr Characters::Character kEAcute_{char32_t{0xE9}};
    constexpr Characters::Character kReplacement_{char32_t{0xFFFD}};
    // UTF-8, an invalid character read as kReplacement_ - so input ending inside a character too
    Characters::CodeCvt<> UTF8Replacing_ ()
    {
        return Characters::CodeCvt<>{Characters::UnicodeExternalEncodings::eUTF8, {.fInvalidCharacterReplacement = kReplacement_}};
    }

    /*
     *  A multibyte character read a character at a time - into a buffer of one character, smaller than the character's bytes -
     *  by each kind of reader. Before Stroika v3.0d26 that failed a Require in Debug builds, and spun forever in Release (#1318).
     */
    GTEST_TEST (Foundation_Streams, TextReader_MultibyteReadOneAtATime_)
    {
        constexpr uint8_t kUTF8_[] = {0xC3, 0xA9, '\n'}; // e-acute, then a newline
        auto              check    = [&] (const InputStream::Ptr<Characters::Character>& tr, const char* what) {
            EXPECT_TRUE (tr.ReadBlocking () == kEAcute_) << what;
            EXPECT_TRUE (tr.ReadBlocking () == Characters::Character{'\n'}) << what;
            EXPECT_FALSE (tr.ReadBlocking ().has_value ()) << what;
        };
        check (BinaryToText::Reader::New (MemoryStream::New<byte> (as_bytes (span{kUTF8_})), SeekableFlag::eNotSeekable), "unseekable");
        check (BinaryToText::Reader::New (MemoryStream::New<byte> (as_bytes (span{kUTF8_})), SeekableFlag::eSeekable, BinaryToText::Reader::eReadAheadNever),
               "seekable, no read-ahead");
        check (BinaryToText::Reader::New (MemoryStream::New<byte> (as_bytes (span{kUTF8_})), SeekableFlag::eSeekable), "seekable");
        EXPECT_EQ (BinaryToText::Reader::New (MemoryStream::New<byte> (as_bytes (span{kUTF8_})), SeekableFlag::eSeekable, BinaryToText::Reader::eReadAheadNever)
                       .ReadLine (),
                   Characters::String{u"\u00E9\n"});
    }

    /*
     *  Input that ends inside a character (cut off) - as a junk network packet may: the bytes left are a decoding error - or,
     *  with a replacement character, that character. Before Stroika v3.0d26 reading them failed a Require in Debug builds,
     *  and spun forever in Release (#1318).
     */
    GTEST_TEST (Foundation_Streams, TextReader_InputEndsInsideCharacter_)
    {
        using Characters::CharacterEncodingException;
        using Characters::String;
        constexpr uint8_t kCutOff_[] = {'a', 0xC3}; // "a", then the first of e-acute's two bytes
        EXPECT_THROW (BinaryToText::Convert (Memory::BLOB{as_bytes (span{kCutOff_})}), CharacterEncodingException);
        {
            // a character at a time: "a", then the error
            auto tr = BinaryToText::Reader::New (MemoryStream::New<byte> (as_bytes (span{kCutOff_})), SeekableFlag::eNotSeekable);
            EXPECT_TRUE (tr.ReadBlocking () == Characters::Character{'a'});
            EXPECT_THROW (tr.ReadBlocking (), CharacterEncodingException);
        }
        constexpr char32_t kReplaced_[] = {'a', 0xFFFD};
        EXPECT_EQ (BinaryToText::Convert (Memory::BLOB{as_bytes (span{kCutOff_})}, UTF8Replacing_ ()), String{span{kReplaced_}});
        {
            auto tr = BinaryToText::Reader::New (MemoryStream::New<byte> (as_bytes (span{kCutOff_})), UTF8Replacing_ (), SeekableFlag::eNotSeekable);
            EXPECT_TRUE (tr.ReadBlocking () == Characters::Character{'a'});
            EXPECT_TRUE (tr.ReadBlocking () == kReplacement_);
            EXPECT_FALSE (tr.ReadBlocking ().has_value ());
        }
        {
            // a line at a time, as SSDP reads a packet
            constexpr char kPacket_[] = "NOTIFY * HTTP/1.1\r\nX: a\xC3";
            auto           tr         = BinaryToText::Reader::New (Memory::BLOB{as_bytes (span{kPacket_, sizeof (kPacket_) - 1})});
            EXPECT_EQ (tr.ReadLine (), "NOTIFY * HTTP/1.1\r\n");
            EXPECT_THROW (tr.ReadLine (), CharacterEncodingException);
        }
    }

    /*
     *  An invalid byte, then a valid one, read a character at a time with a replacement character: the two bytes make two
     *  characters, though the caller has room for one - the second comes with the next read.
     */
    GTEST_TEST (Foundation_Streams, TextReader_InvalidByteReadOneAtATime_)
    {
        constexpr uint8_t kInvalid_[] = {0xC3, 'A'}; // a lead byte, then not the byte that must follow it
        auto tr = BinaryToText::Reader::New (MemoryStream::New<byte> (as_bytes (span{kInvalid_})), UTF8Replacing_ (), SeekableFlag::eNotSeekable);
        EXPECT_TRUE (tr.ReadBlocking () == kReplacement_);
        EXPECT_TRUE (tr.ReadBlocking () == Characters::Character{'A'});
        EXPECT_FALSE (tr.ReadBlocking ().has_value ());
    }

    /*
     *  AvailableToRead: 0 at the end of the input, nullopt while the bytes so far make no whole character, and otherwise how many
     *  characters can be read without blocking. Before Stroika v3.0d26, it failed a Require in Debug builds (and spun forever in
     *  Release) at the end of the input, and wherever its bytes made no whole character (#1318).
     */
    GTEST_TEST (Foundation_Streams, TextReader_AvailableToRead_)
    {
        const Characters::CodeCvt<> kUTF8_{Characters::UnicodeExternalEncodings::eUTF8};
        EXPECT_EQ (BinaryToText::Reader::New (MemoryStream::New<byte> (span<const byte>{}), kUTF8_, SeekableFlag::eNotSeekable).AvailableToRead (), 0u);
        {
            constexpr uint8_t kUTF8EAcute_[] = {0xC3, 0xA9};
            auto tr = BinaryToText::Reader::New (MemoryStream::New<byte> (as_bytes (span{kUTF8EAcute_})), kUTF8_, SeekableFlag::eNotSeekable);
            EXPECT_EQ (tr.AvailableToRead (), 1u);
            EXPECT_TRUE (tr.ReadBlocking () == kEAcute_);
            EXPECT_EQ (tr.AvailableToRead (), 0u);
        }
        {
            // a source with part of a character so far: nothing to read yet - until the rest comes
            InputOutputStream::Ptr<byte> source = SharedMemoryStream::New<byte> ();
            auto                         tr     = BinaryToText::Reader::New (source, kUTF8_, SeekableFlag::eNotSeekable);
            source.Write (as_bytes (span{"\xC3", 1}));
            EXPECT_FALSE (tr.AvailableToRead ().has_value ());
            source.Write (as_bytes (span{"\xA9", 1}));
            EXPECT_EQ (tr.AvailableToRead (), 1u);
            EXPECT_TRUE (tr.ReadBlocking () == kEAcute_);
        }
        {
            // a seekable reader, sought back over what it has read: that is available, whatever is left upstream
            auto tr = BinaryToText::Reader::New (MemoryStream::New<byte> (as_bytes (span{"ab", 2})), kUTF8_, SeekableFlag::eSeekable);
            EXPECT_EQ (tr.ReadAll (), "ab");
            EXPECT_EQ (tr.AvailableToRead (), 0u);
            tr.SeekBlocking (0);
            EXPECT_EQ (tr.AvailableToRead (), 2u);
        }
    }
}

namespace {
    GTEST_TEST (Foundation_Streams, BinaryReaderFromText_)
    {
        Debug::TraceContextBumper ctx{"BinaryReaderFromText_"};
        // text as its UTF-8 bytes, in a stream that can seek, as TextToBinary::Reader::New (Iterable<Character>) promises - before
        // Stroika v3.0d25 it could not, so every Debug build aborted there (as in XML::DOM::Document::New (String))
        InputStream::Ptr<byte> in = TextToBinary::Reader::New (Characters::String{"hello world"});
        EXPECT_TRUE (in.IsSeekable ());
        const Memory::BLOB kHelloWorld_{as_bytes (span{"hello world"sv})};
        EXPECT_EQ (in.ReadAll (), kHelloWorld_);
        in.SeekBlocking (0);
        EXPECT_EQ (in.ReadAll (), kHelloWorld_);
    }
}

namespace {
    GTEST_TEST (Foundation_Streams, BinaryReaderFromText_InLargePieces_)
    {
        Debug::TraceContextBumper ctx{"BinaryReaderFromText_InLargePieces_"};
        using Characters::Character;
        using Characters::String;
        // a read gives as much of the text as surely fits - not one character's bytes, which made a parser of them slow (and,
        // with boost::json's precise numbers as of boost 1.92, reallocate its number buffer for each byte)
        const String           kText_ = String{"0123456789"sv}.Repeat (10);
        InputStream::Ptr<byte> in     = TextToBinary::Reader::New (IterableToInputStream::New<Character> (kText_));
        byte                   buf[1024];
        EXPECT_EQ (in.ReadBlocking (span{buf}).size (), kText_.size ());
        // and each character's bytes come whole and in order, whatever the buffer - smaller than one character's, too
        const String       kMixed_{U"a\u00e9\u20ac\U0001F600z"sv}; // 1, 2, 3 and 4 bytes in UTF-8
        const Memory::BLOB kMixedUTF8_{as_bytes (span{u8"a\u00e9\u20ac\U0001F600z"sv})};
        for (size_t bufSize : {1, 2, 3, 4, 5, 7, 1024}) {
            InputStream::Ptr<byte> mixedIn = TextToBinary::Reader::New (IterableToInputStream::New<Character> (kMixed_));
            Memory::BLOB           got;
            for (span<byte> r; not(r = mixedIn.ReadBlocking (span{buf, bufSize})).empty ();) {
                got = got + Memory::BLOB{r};
            }
            EXPECT_EQ (got, kMixedUTF8_) << bufSize;
        }
    }
}

namespace {
    GTEST_TEST (Foundation_Streams, SharedMemoryStream_Doc_Example_Test8)
    {
        using namespace Execution;
        SharedMemoryStream::Ptr<unsigned int> pipe = SharedMemoryStream::New<unsigned int> ();
        unsigned                              sum{};
        static constexpr unsigned int         kStartWith{1};
        static constexpr unsigned int         kUpToInclusive_{1000};
        Thread::Ptr                           consumer = Thread::New (
            [&] () {
                while (auto o = pipe.ReadBlocking ()) {
                    sum += *o;
                }
            },
            Thread::eAutoStart);
        Thread::Ptr producer = Thread::New (
            [&] () {
                for (unsigned int i = kStartWith; i <= kUpToInclusive_; ++i) {
                    pipe.Write (i);
                };
                pipe.CloseWrite (); // critical or consumer hangs on final read
            },
            Thread::eAutoStart);
        Thread::WaitForDone ({consumer, producer});
        Assert (sum == (1 + kUpToInclusive_) * (kUpToInclusive_ - 1 + 1) / 2); // not a race
    }
}

namespace {
    GTEST_TEST (Foundation_Streams, Streams_Copy_Test9)
    {
        using Characters::Character;
        using Characters::String;
        MemoryStream::Ptr<Character> in = MemoryStream::New<Character> ();
        in << "abc";
        EXPECT_TRUE (in.As<String> () == "abc");

        MemoryStream::Ptr<Character> out = MemoryStream::New<Character> ();
        Streams::CopyAll<Character> (in, out);
        EXPECT_TRUE (out.As<String> () == "abc");
    }
}

namespace {
    GTEST_TEST (Foundation_Streams, IOStreamSeekBug)
    {
        // short input stream caused issue with BinaryToText::Reader reading BOM, setting EOF/Fail flag which seek back didn't clear
        {
            stringstream tmp;
            tmp << "3";
            auto in = Streams::iostream::InputStreamFromStdIStream::New<byte> (tmp);

            auto r = in.ReadAll ();
            EXPECT_EQ (r.size (), 1u);
        }
        {
            stringstream tmp;
            tmp << "3";
            auto inb = Streams::iostream::InputStreamFromStdIStream::New<byte> (tmp);
            auto in  = BinaryToText::Reader::New (inb, SeekableFlag::eSeekable);
            auto r   = in.ReadAll ();
            EXPECT_EQ (r.size (), 1u);
        }
    }
}

namespace {
    GTEST_TEST (Foundation_Streams, TextReaderBug)
    {
        Debug::TraceContextBumper ctx{"TextReaderBug"};
        {
            constexpr unsigned char TESTOUT_UTF16[] = {0x50, 0x00, 0x72, 0x00, 0x61, 0x00, 0x61, 0x00, 0x74, 0x00, 0x20, 0x00, 0x36,
                                                       0x00, 0x2e, 0x00, 0x34, 0x00, 0x2e, 0x00, 0x32, 0x00, 0x33, 0x00, 0x20, 0x00,
                                                       0x28, 0x00, 0x4f, 0x00, 0x63, 0x00, 0x74, 0x00, 0x6f, 0x00, 0x62, 0x00, 0x65,
                                                       0x00, 0x72, 0x00, 0x20, 0x00, 0x32, 0x00, 0x37, 0x00, 0x20, 0x00, 0x32, 0x00,
                                                       0x30, 0x00, 0x32, 0x00, 0x34, 0x00, 0x29, 0x00, 0x0d, 0x00, 0x0a, 0x00};
            auto tr = Streams::BinaryToText::Reader::New (Memory::BLOB{span{TESTOUT_UTF16}}, Characters::UnicodeExternalEncodings::eUTF16_LE);
            auto s = tr.ReadAll ();
            // Triggered TWO bugs - the CodeCvt.inl - r.fSourceConsumed * sizeof (SERIALIZED_CHAR_T) issue, and
            // a Bug with BLOB stream code (BLOB :: As<binarystream> () needs to hold onto shared_ptr refcnt of BLOB
            // cuz in above test - it goes out of scope while STREAM still in use.
            EXPECT_EQ (s, "Praat 6.4.23 (October 27 2024)\r\n");
        }
    }
}
namespace {
    constexpr char   kABCs_[]  = "abcdefghijklmnopqrstuvwxyz";
    constexpr size_t kABCsLen_ = sizeof (kABCs_) - 1; // no trailing NUL

    /*
     *  ToSeekableInputStream::New () returns its argument unchanged when that argument is already
     *  seekable, so the source stream MUST be non-seekable or none of the caching code these tests
     *  exercise is even reached. Reads it all forward (which is what accumulates the cache), then
     *  seeks back to the start, ready to re-read out of that cache.
     */
    InputStream::Ptr<byte> MkSeekableOverCachedABCs_ (stringstream& backing)
    {
        InputStream::Ptr<byte> nonSeekable = InputStreamFromStdIStream::New<byte> (backing, eNotSeekable);
        EXPECT_FALSE (nonSeekable.IsSeekable ());
        InputStream::Ptr<byte> s = ToSeekableInputStream::New<byte> (nonSeekable);
        EXPECT_TRUE (s.IsSeekable ());
        byte   all[kABCsLen_];
        size_t nRead = 0;
        while (nRead < kABCsLen_) {
            span<byte> r = s.ReadBlocking (span{all + nRead, kABCsLen_ - nRead});
            if (r.empty ()) {
                break;
            }
            nRead += r.size ();
        }
        EXPECT_EQ (nRead, kABCsLen_);
        EXPECT_EQ (std::memcmp (all, kABCs_, kABCsLen_), 0);
        EXPECT_EQ (s.GetOffset (), kABCsLen_);
        EXPECT_EQ (s.SeekBlocking (0), 0u);
        return s;
    }

    // Read until EOF in pieces of at most 'chunk' elements; returns the total read.
    size_t ReadAllInPieces_ (const InputStream::Ptr<byte>& s, span<byte> into, size_t chunk)
    {
        size_t n = 0;
        while (n < into.size ()) {
            size_t want = into.size () - n;
            if (want > chunk) {
                want = chunk;
            }
            span<byte> r = s.ReadBlocking (into.subspan (n, want));
            if (r.empty ()) {
                break;
            }
            n += r.size ();
        }
        return n;
    }
}

namespace {
    GTEST_TEST (Foundation_Streams, ToSeekableInputStream_ReReadIntoLargerBuffer_)
    {
        Debug::TraceContextBumper ctx{"ToSeekableInputStream_ReReadIntoLargerBuffer_"};
        // A Read must never report more elements than exist, nor read past the end of the cache to produce them.
        stringstream           backing{kABCs_};
        InputStream::Ptr<byte> s = MkSeekableOverCachedABCs_ (backing);
        byte                   tooBig[kABCsLen_ * 4];
        span<byte>             got = s.ReadBlocking (span{tooBig});
        EXPECT_EQ (got.size (), kABCsLen_);
        EXPECT_EQ (std::memcmp (tooBig, kABCs_, kABCsLen_), 0);
        EXPECT_EQ (s.GetOffset (), kABCsLen_);
    }
}

namespace {
    GTEST_TEST (Foundation_Streams, ToSeekableInputStream_ReReadIntoSmallerBuffer_)
    {
        Debug::TraceContextBumper ctx{"ToSeekableInputStream_ReReadIntoSmallerBuffer_"};
        // A Read must never produce more elements than the caller asked for.
        stringstream           backing{kABCs_};
        InputStream::Ptr<byte> s = MkSeekableOverCachedABCs_ (backing);
        byte                   tooSmall[4];
        span<byte>             got = s.ReadBlocking (span{tooSmall});
        EXPECT_EQ (got.size (), sizeof (tooSmall));
        EXPECT_EQ (std::memcmp (tooSmall, kABCs_, sizeof (tooSmall)), 0);
        EXPECT_EQ (s.GetOffset (), sizeof (tooSmall));

        // and the rest of the cache still reads back correctly after that short read
        byte       rest[kABCsLen_];
        span<byte> got2 = s.ReadBlocking (span{rest});
        EXPECT_EQ (got2.size (), kABCsLen_ - sizeof (tooSmall));
        EXPECT_EQ (std::memcmp (rest, kABCs_ + sizeof (tooSmall), kABCsLen_ - sizeof (tooSmall)), 0);
    }
}

namespace {
    /*
     *  An InputStream::IRep::Read (eDontBlock) with nothing available yet - but not at EOF - returns the unexpected EWouldBlock (never
     *  throws it). Checks that a reading stream, layered over a source that has no data yet, passes that on, and then
     *  delivers the data once it arrives.
     */
    void CheckReadNonBlockingWouldBlockThenData_ (const InputStream::Ptr<byte>& s, SharedMemoryStream::Ptr<byte> source)
    {
        byte buf[10];
        try {
            EXPECT_FALSE (s.ReadNonBlocking (span{buf}).has_value ());
        }
        catch (const EWouldBlock&) {
            ADD_FAILURE () << "ReadNonBlocking threw EWouldBlock";
            return;
        }
        source.Write (as_bytes (span{"abc", 3}));
        auto got = s.ReadNonBlocking (span{buf});
        ASSERT_TRUE (got.has_value ());
        EXPECT_EQ (got->size (), 3u);
        EXPECT_EQ (std::memcmp (buf, "abc", 3), 0);
    }
    GTEST_TEST (Foundation_Streams, ToSeekableInputStream_ReadNonBlockingNoDataYet_)
    {
        Debug::TraceContextBumper ctx{"ToSeekableInputStream_ReadNonBlockingNoDataYet_"};
        auto                      source = SharedMemoryStream::New<byte> (SharedMemoryStream::Options{.fSeekable = false});
        CheckReadNonBlockingWouldBlockThenData_ (ToSeekableInputStream::New<byte> (source), source);
    }
    GTEST_TEST (Foundation_Streams, MakeInputStreamWithProgress_ReadNonBlockingNoDataYet_)
    {
        Debug::TraceContextBumper ctx{"MakeInputStreamWithProgress_ReadNonBlockingNoDataYet_"};
        auto                      source = SharedMemoryStream::New<byte> (SharedMemoryStream::Options{.fSeekable = false});
        CheckReadNonBlockingWouldBlockThenData_ (
            Execution::MakeInputStreamWithProgress<byte> (source, Execution::ProgressMonitor::Updater{nullptr}), source);
    }
    GTEST_TEST (Foundation_Streams, InputSubStream_ReadNonBlockingNoDataYet_)
    {
        Debug::TraceContextBumper ctx{"InputSubStream_ReadNonBlockingNoDataYet_"};
        // an end short of the buffer's size sends Read down the path that shortens the read to fit the end
        auto source = SharedMemoryStream::New<byte> ();
        CheckReadNonBlockingWouldBlockThenData_ (InputSubStream::New<byte> (source, nullopt, 5), source);
    }
}

namespace {
    GTEST_TEST (Foundation_Streams, InputSubStream_SeekAndOffsetsRelativeToStart_)
    {
        Debug::TraceContextBumper ctx{"InputSubStream_SeekAndOffsetsRelativeToStart_"};
        // The sub-stream's offsets are 0 at its start, and its length is end - start.
        auto                   source = MemoryStream::New<byte> (as_bytes (span{kABCs_, kABCsLen_}));
        InputStream::Ptr<byte> s      = InputSubStream::New<byte> (source, 2, 8); // "cdefgh"
        EXPECT_TRUE (s.IsSeekable ());
        EXPECT_EQ (s.GetOffset (), 0u);
        EXPECT_EQ (s.RemainingLength (), 6u);
        byte two[2];
        EXPECT_EQ (s.ReadBlocking (span{two}).size (), 2u);
        EXPECT_EQ (std::memcmp (two, "cd", 2), 0);
        EXPECT_EQ (s.GetOffset (), 2u);
        EXPECT_EQ (s.RemainingLength (), 4u);
        EXPECT_EQ (s.SeekBlocking (0), 0u);
        EXPECT_EQ (s.GetOffset (), 0u);
        byte       all[10];
        span<byte> got = s.ReadBlocking (span{all});
        EXPECT_EQ (got.size (), 6u);
        EXPECT_EQ (std::memcmp (all, "cdefgh", 6), 0);
        EXPECT_EQ (s.RemainingLength (), 0u);
        EXPECT_EQ (s.SeekBlocking (eFromEnd, -1), 5u);
        EXPECT_EQ (s.ReadBlocking (span{two}).size (), 1u);
        EXPECT_EQ (std::memcmp (two, "h", 1), 0);
        EXPECT_EQ (s.SeekBlocking (eFromCurrent, -3), 3u);
        EXPECT_EQ (s.ReadBlocking (span{two}).size (), 2u);
        EXPECT_EQ (std::memcmp (two, "fg", 2), 0);
    }
    GTEST_TEST (Foundation_Streams, InputSubStream_NoEnd_SeekAndOffsetsRelativeToStart_)
    {
        Debug::TraceContextBumper ctx{"InputSubStream_NoEnd_SeekAndOffsetsRelativeToStart_"};
        auto                      source = MemoryStream::New<byte> (as_bytes (span{kABCs_, kABCsLen_}));
        InputStream::Ptr<byte>    s      = InputSubStream::New<byte> (source, 20, nullopt); // "uvwxyz"
        EXPECT_EQ (s.GetOffset (), 0u);
        EXPECT_EQ (s.RemainingLength (), 6u);
        EXPECT_EQ (s.SeekBlocking (eFromEnd, -2), 4u);
        byte two[2];
        EXPECT_EQ (s.ReadBlocking (span{two}).size (), 2u);
        EXPECT_EQ (std::memcmp (two, "yz", 2), 0);
        EXPECT_EQ (s.SeekBlocking (eFromStart, 1), 1u);
        EXPECT_EQ (s.ReadBlocking (span{two}).size (), 2u);
        EXPECT_EQ (std::memcmp (two, "vw", 2), 0);
        EXPECT_EQ (s.SeekBlocking (eFromCurrent, -1), 2u);
        EXPECT_EQ (s.GetOffset (), 2u);
    }
    GTEST_TEST (Foundation_Streams, InputSubStream_Unseekable_ReadsUpToStart_)
    {
        Debug::TraceContextBumper ctx{"InputSubStream_Unseekable_ReadsUpToStart_"};
        // over a stream that cannot seek, the sub-stream reads its way up to start: a few elements, and many buffers' worth
        string text;
        while (text.size () < 100'000) {
            text += kABCs_;
        }
        for (size_t start : {size_t{20}, size_t{70'000}}) {
            stringstream backing{text};
            InputStream::Ptr<byte> s = InputSubStream::New<byte> (InputStreamFromStdIStream::New<byte> (backing, eNotSeekable), start, nullopt);
            EXPECT_FALSE (s.IsSeekable ());
            EXPECT_EQ (s.GetOffset (), 0u);
            Memory::BLOB rest = s.ReadAll ();
            EXPECT_EQ (rest.size (), text.size () - start) << "start=" << start;
            EXPECT_EQ (std::memcmp (rest.data (), text.data () + start, min (rest.size (), text.size () - start)), 0) << "start=" << start;
        }
    }
    GTEST_TEST (Foundation_Streams, InputSubStream_StartThatCannotBeMet_Throws_)
    {
        Debug::TraceContextBumper ctx{"InputSubStream_StartThatCannotBeMet_Throws_"};
        // refused with range_error, whether or not the stream read can seek
        auto abcs = [] () { return MemoryStream::New<byte> (as_bytes (span{kABCs_, kABCsLen_})); };
        // start past the end of the stream read: in memory, in a file, and one that cannot seek
        EXPECT_THROW (InputSubStream::New<byte> (abcs (), kABCsLen_ + 1, nullopt), range_error);
        {
            IO::FileSystem::ScopedTmpFile f{"InputSubStream.txt"};
            ofstream{filesystem::path{f}, ios::binary} << kABCs_;
            EXPECT_THROW (InputSubStream::New<byte> (IO::FileSystem::FileInputStream::New (f), kABCsLen_ + 1, nullopt), range_error);
        }
        {
            stringstream backing{kABCs_};
            EXPECT_THROW (InputSubStream::New<byte> (InputStreamFromStdIStream::New<byte> (backing, eNotSeekable), kABCsLen_ + 1, nullopt), range_error);
        }
        // a stream that cannot seek, already read past start
        {
            stringstream           backing{kABCs_};
            InputStream::Ptr<byte> unseekable = InputStreamFromStdIStream::New<byte> (backing, eNotSeekable);
            byte                   ten[10];
            EXPECT_EQ (unseekable.ReadAll (span{ten}).size (), 10u);
            EXPECT_THROW (InputSubStream::New<byte> (unseekable, 5, nullopt), range_error);
        }
        // but a start at the stream's very end is met: the sub-stream is empty
        EXPECT_EQ (InputSubStream::New<byte> (abcs (), kABCsLen_, nullopt).ReadAll ().size (), 0u);
        {
            stringstream backing{kABCs_};
            EXPECT_EQ (
                InputSubStream::New<byte> (InputStreamFromStdIStream::New<byte> (backing, eNotSeekable), kABCsLen_, nullopt).ReadAll ().size (), 0u);
        }
    }
    GTEST_TEST (Foundation_Streams, InputSubStream_EndBeforeStart_IsEmpty_)
    {
        Debug::TraceContextBumper ctx{"InputSubStream_EndBeforeStart_IsEmpty_"};
        // an end before start - or, with no start given, before the current offset - makes an empty stream: its offset 0 is its end
        auto                   abcs = [] () { return MemoryStream::New<byte> (as_bytes (span{kABCs_, kABCsLen_})); };
        InputStream::Ptr<byte> s    = InputSubStream::New<byte> (abcs (), 10, 5);
        EXPECT_EQ (s.GetOffset (), 0u);
        EXPECT_EQ (s.RemainingLength (), 0u);
        EXPECT_EQ (s.ReadAll ().size (), 0u);
        EXPECT_EQ (s.SeekBlocking (0), 0u);
        EXPECT_EQ (s.SeekBlocking (eFromEnd, 0), 0u);
        InputStream::Ptr<byte> from10 = abcs ();
        EXPECT_EQ (from10.SeekBlocking (10), 10u);
        EXPECT_EQ (InputSubStream::New<byte> (from10, nullopt, 5).ReadAll ().size (), 0u);
    }
    GTEST_TEST (Foundation_Streams, InputSubStream_EndPastTheStreamsEnd_EndsWithIt_)
    {
        Debug::TraceContextBumper ctx{"InputSubStream_EndPastTheStreamsEnd_EndsWithIt_"};
        // an end past the end of the stream read is allowed: the sub-stream ends where that stream does - a seek from its end too
        InputStream::Ptr<byte> s = InputSubStream::New<byte> (MemoryStream::New<byte> (as_bytes (span{kABCs_, kABCsLen_})), 20, 100); // "uvwxyz"
        EXPECT_EQ (s.RemainingLength (), 6u);
        EXPECT_EQ (s.SeekBlocking (eFromEnd, -2), 4u);
        byte two[2];
        EXPECT_EQ (s.ReadBlocking (span{two}).size (), 2u);
        EXPECT_EQ (std::memcmp (two, "yz", 2), 0);
        EXPECT_EQ (s.ReadBlocking (span{two}).size (), 0u);
        // and reading a stream that cannot seek
        stringstream           backing{kABCs_};
        InputStream::Ptr<byte> u    = InputSubStream::New<byte> (InputStreamFromStdIStream::New<byte> (backing, eNotSeekable), 20, 100);
        Memory::BLOB           rest = u.ReadAll ();
        EXPECT_EQ (rest.size (), 6u);
        EXPECT_EQ (std::memcmp (rest.data (), "uvwxyz", min<size_t> (rest.size (), 6)), 0);
    }
    GTEST_TEST (Foundation_Streams, InputSubStream_InternallySynchronized_)
    {
        Debug::TraceContextBumper ctx{"InputSubStream_InternallySynchronized_"};
        // New (InternallySynchronized, ...) makes the same sub-stream, either way
        for (Execution::InternallySynchronized sync : {Execution::eInternallySynchronized, Execution::eNotKnownInternallySynchronized}) {
            InputStream::Ptr<byte> s = InputSubStream::New<byte> (sync, MemoryStream::New<byte> (as_bytes (span{kABCs_, kABCsLen_})), 2, 8);
            Memory::BLOB           all = s.ReadAll ();
            EXPECT_EQ (all.size (), 6u);
            EXPECT_EQ (std::memcmp (all.data (), "cdefgh", min<size_t> (all.size (), 6)), 0);
        }
    }
}

namespace {
    GTEST_TEST (Foundation_Streams, IterableToInputStream_PeekThenSeekToStart_ReadsEachElementOnce_)
    {
        Debug::TraceContextBumper ctx{"IterableToInputStream_PeekThenSeekToStart_ReadsEachElementOnce_"};
        // IsAtEOF () peeks, leaving the element put back; Seek (0) must not leave it to be read a second time.
        InputStream::Ptr<Characters::Character> s = IterableToInputStream::New<Characters::Character> (Characters::String{"abc"});
        EXPECT_FALSE (s.IsAtEOF ());
        s.SeekBlocking (0);
        EXPECT_EQ (s.ReadAll (), "abc"sv);
    }
    GTEST_TEST (Foundation_Streams, IterableToInputStream_PeekThenSeekForward_ReadsEachElementOnce_)
    {
        Debug::TraceContextBumper ctx{"IterableToInputStream_PeekThenSeekForward_ReadsEachElementOnce_"};
        // the put-back element is the one at the offset, so seeking past it must drop it
        InputStream::Ptr<Characters::Character> s = IterableToInputStream::New<Characters::Character> (Characters::String{"abc"});
        EXPECT_FALSE (s.IsAtEOF ());
        EXPECT_EQ (s.SeekBlocking (eFromStart, 1), 1u);
        EXPECT_EQ (s.GetOffset (), 1u);
        EXPECT_EQ (s.ReadAll (), "bc"sv);
    }
    GTEST_TEST (Foundation_Streams, IterableToInputStream_PeekThenSeekFromCurrent_ReadsEachElementOnce_)
    {
        Debug::TraceContextBumper ctx{"IterableToInputStream_PeekThenSeekFromCurrent_ReadsEachElementOnce_"};
        // eFromCurrent is relative to the offset the caller sees, which a peek does not move
        InputStream::Ptr<Characters::Character> s = IterableToInputStream::New<Characters::Character> (Characters::String{"abc"});
        EXPECT_FALSE (s.IsAtEOF ());
        EXPECT_EQ (s.SeekBlocking (eFromCurrent, 1), 1u);
        EXPECT_EQ (s.ReadAll (), "bc"sv);
        s.SeekBlocking (0);
        EXPECT_FALSE (s.IsAtEOF ());
        EXPECT_EQ (s.SeekBlocking (eFromCurrent, 0), 0u); // stays where it is, put-back element kept
        EXPECT_EQ (s.ReadAll (), "abc"sv);
    }
}

namespace {
    GTEST_TEST (Foundation_Streams, MemoryStream_OverwriteAfterReadingToEnd_)
    {
        Debug::TraceContextBumper ctx{"MemoryStream_OverwriteAfterReadingToEnd_"};
        MemoryStream::Ptr<byte>   s = MemoryStream::New<byte> ();
        s.Write (as_bytes (span{"abc", 3}));
        EXPECT_EQ (s.ReadAll ().size (), 3u);
        OutputStream::Ptr<byte>{s}.Seek (0);
        s.Write (as_bytes (span{"X", 1}));
        InputStream::Ptr<byte>{s}.SeekBlocking (0);
        EXPECT_EQ (s.ReadAll (), (Memory::BLOB{as_bytes (span{"Xbc", 3})}));
    }
    GTEST_TEST (Foundation_Streams, SharedMemoryStream_OverwriteAfterReadingToEnd_)
    {
        Debug::TraceContextBumper     ctx{"SharedMemoryStream_OverwriteAfterReadingToEnd_"};
        SharedMemoryStream::Ptr<byte> s = SharedMemoryStream::New<byte> ();
        s.Write (as_bytes (span{"abc", 3}));
        byte buf[3];
        EXPECT_EQ (s.ReadBlocking (span{buf}).size (), 3u); // an open SharedMemoryStream's ReadAll () would wait for more
        OutputStream::Ptr<byte>{s}.Seek (0);
        s.Write (as_bytes (span{"X", 1}));
        InputStream::Ptr<byte>{s}.SeekBlocking (0);
        EXPECT_EQ (s.ReadBlocking (span{buf}).size (), 3u);
        EXPECT_EQ (std::memcmp (buf, "Xbc", 3), 0);
    }
}

namespace {
    GTEST_TEST (Foundation_Streams, BufferedInputStream_SeekableOverSeekable_CanSeek_)
    {
        Debug::TraceContextBumper ctx{"BufferedInputStream_SeekableOverSeekable_CanSeek_"};
        // A stream that answers IsSeekable () true must actually support Seek ().
        InputStream::Ptr<byte> s = BufferedInputStream::New<byte> (MemoryStream::New<byte> (as_bytes (span{kABCs_, kABCsLen_})));
        EXPECT_TRUE (s.IsSeekable ());
        byte first[10];
        EXPECT_EQ (s.ReadBlocking (span{first}).size (), sizeof (first));
        EXPECT_EQ (std::memcmp (first, kABCs_, sizeof (first)), 0);
        EXPECT_EQ (s.GetOffset (), sizeof (first));
        EXPECT_EQ (s.SeekBlocking (0), 0u);
        EXPECT_EQ (s.GetOffset (), 0u);
        byte again[10];
        EXPECT_EQ (s.ReadBlocking (span{again}).size (), sizeof (again));
        EXPECT_EQ (std::memcmp (again, first, sizeof (first)), 0);
    }
}

namespace {
    GTEST_TEST (Foundation_Streams, BufferedInputStream_InternallySynchronized_ReturnsBufferedInputStreamPtr_)
    {
        Debug::TraceContextBumper ctx{"BufferedInputStream_InternallySynchronized_ReturnsBufferedInputStreamPtr_"};
        // New (eInternallySynchronized, ...) is declared to return a BufferedInputStream::Ptr, in every seekability case
        for (SeekableFlag seekable : {eSeekable, eNotSeekable}) {
            stringstream                   backing{kABCs_};
            BufferedInputStream::Ptr<byte> s = BufferedInputStream::New<byte> (
                Execution::eInternallySynchronized, InputStreamFromStdIStream::New<byte> (backing, eNotSeekable), seekable);
            EXPECT_EQ (s.IsSeekable (), seekable == eSeekable);
            byte head[4];
            EXPECT_EQ (s.ReadBlocking (span{head}).size (), sizeof (head));
            EXPECT_EQ (std::memcmp (head, kABCs_, sizeof (head)), 0);
        }
        BufferedInputStream::Ptr<byte> fromSeekable =
            BufferedInputStream::New<byte> (Execution::eInternallySynchronized, MemoryStream::New<byte> (as_bytes (span{kABCs_, kABCsLen_})), eSeekable);
        EXPECT_TRUE (fromSeekable.IsSeekable ());
    }
}

namespace {
    GTEST_TEST (Foundation_Streams, BufferedInputStream_InternallySynchronized_SeekableArgumentDefaulted_)
    {
        Debug::TraceContextBumper ctx{"BufferedInputStream_InternallySynchronized_SeekableArgumentDefaulted_"};
        // with no seekable argument, the buffered stream is seekable as its source is
        BufferedInputStream::Ptr<byte> s =
            BufferedInputStream::New<byte> (Execution::eInternallySynchronized, MemoryStream::New<byte> (as_bytes (span{kABCs_, kABCsLen_})));
        EXPECT_TRUE (s.IsSeekable ());
        byte head[4];
        EXPECT_EQ (s.ReadBlocking (span{head}).size (), sizeof (head));
        EXPECT_EQ (std::memcmp (head, kABCs_, sizeof (head)), 0);
    }
}

namespace {
    GTEST_TEST (Foundation_Streams, InputStream_ReadRaw_POD_)
    {
        Debug::TraceContextBumper ctx{"InputStream_ReadRaw_POD_"};
        struct Rec_ {
            int fA;
            int fB;
        };
        constexpr Rec_ kRecs_[3]{{1, 2}, {3, 4}, {5, 6}};
        {
            InputStream::Ptr<byte> s = MemoryStream::New<byte> (as_bytes (span{kRecs_}));
            Rec_                   r = s.ReadRaw<Rec_> ();
            EXPECT_EQ (r.fA, 1);
            EXPECT_EQ (r.fB, 2);
            EXPECT_EQ (s.GetOffset (), sizeof (Rec_));
        }
        {
            InputStream::Ptr<byte> s = MemoryStream::New<byte> (as_bytes (span{kRecs_}));
            Rec_                   buf[3];
            span<Rec_>             got = s.ReadRaw (span<Rec_>{buf});
            EXPECT_GE (got.size (), 1u);
            EXPECT_LE (got.size (), 3u);
            EXPECT_EQ (s.GetOffset (), got.size () * sizeof (Rec_));
            for (size_t i = 0; i < got.size (); ++i) {
                EXPECT_EQ (got[i].fA, kRecs_[i].fA);
                EXPECT_EQ (got[i].fB, kRecs_[i].fB);
            }
        }
        {
            // not enough bytes for one record: EOFException, saying whether any of the record was read
            auto partialReadOf = [] (InputStream::Ptr<byte> s) -> optional<bool> {
                try {
                    (void)s.ReadRaw<Rec_> ();
                }
                catch (const EOFException& e) {
                    return e.GetPartialReadCompleted ();
                }
                return nullopt; // did not throw
            };
            EXPECT_EQ (partialReadOf (MemoryStream::New<byte> (as_bytes (span{kRecs_}).subspan (0, sizeof (Rec_) - 1))), optional<bool>{true});
            EXPECT_EQ (partialReadOf (MemoryStream::New<byte> ()), optional<bool>{false}); // at the end already: none of it
        }
        {
            // WriteRaw writes the bytes ReadRaw reads back: one record (its type named), then a span of them
            MemoryStream::Ptr<byte> s = MemoryStream::New<byte> ();
            s.WriteRaw<Rec_> (kRecs_[0]);
            s.WriteRaw (span{kRecs_}.subspan (1));
            EXPECT_EQ (s.As<Memory::BLOB> (), Memory::BLOB{as_bytes (span{kRecs_})});
            for (const Rec_& expected : kRecs_) {
                Rec_ r = s.ReadRaw<Rec_> ();
                EXPECT_EQ (r.fA, expected.fA);
                EXPECT_EQ (r.fB, expected.fB);
            }
        }
    }
}

namespace {
    GTEST_TEST (Foundation_Streams, BufferedInputStream_UnSeekable_ReadsAndTracksOffset_)
    {
        Debug::TraceContextBumper ctx{"BufferedInputStream_UnSeekable_ReadsAndTracksOffset_"};
        // The eNotSeekable rep buffers upstream reads; it must still deliver every element in
        // order, and report the offset the CALLER is at - not how far it has pre-read upstream.
        stringstream backing{kABCs_};
        InputStream::Ptr<byte> s = BufferedInputStream::New<byte> (InputStreamFromStdIStream::New<byte> (backing, eNotSeekable), eNotSeekable);
        EXPECT_FALSE (s.IsSeekable ());
        byte head[4];
        EXPECT_EQ (s.ReadBlocking (span{head}).size (), sizeof (head));
        EXPECT_EQ (std::memcmp (head, kABCs_, sizeof (head)), 0);
        EXPECT_EQ (s.GetOffset (), sizeof (head));
        // the rest, in small pieces, all served out of the one buffer already filled upstream
        byte   rest[kABCsLen_];
        size_t n = ReadAllInPieces_ (s, span{rest, kABCsLen_ - sizeof (head)}, 3);
        EXPECT_EQ (n, kABCsLen_ - sizeof (head));
        EXPECT_EQ (std::memcmp (rest, kABCs_ + sizeof (head), n), 0);
        EXPECT_EQ (s.GetOffset (), kABCsLen_);
        // at EOF. (IsAtEOF () is not askable here - it peeks, which needs seekability; IsAtEOF (eDontBlock) is)
        byte past[4];
        EXPECT_TRUE (s.ReadBlocking (span{past}).empty ());
        EXPECT_EQ (s.GetOffset (), kABCsLen_);
    }
    GTEST_TEST (Foundation_Streams, InputStream_UnSeekable_IsAtEOF_DontBlock_)
    {
        Debug::TraceContextBumper ctx{"InputStream_UnSeekable_IsAtEOF_DontBlock_"};
        auto                      pipe = SharedMemoryStream::New<byte> (SharedMemoryStream::Options{.fSeekable = false});
        InputStream::Ptr<byte>    s    = pipe;
        EXPECT_FALSE (s.IsSeekable ());
        EXPECT_FALSE (s.IsAtEOF (eDontBlock).has_value ()); // nothing yet, and more may come
        pipe.Write (as_bytes (span{"ab", 2}));
        EXPECT_EQ (s.IsAtEOF (eDontBlock), optional<bool>{false});
        byte buf[2];
        EXPECT_EQ (s.ReadBlocking (span{buf}).size (), 2u); // IsAtEOF consumed nothing
        EXPECT_FALSE (s.IsAtEOF (eDontBlock).has_value ());
        pipe.CloseWrite ();
        EXPECT_EQ (s.IsAtEOF (eDontBlock), optional<bool>{true});
    }
}

namespace {
    GTEST_TEST (Foundation_Streams, BufferedInputStream_SeekableOverUnSeekable_SeekForwardPastBuffered_)
    {
        Debug::TraceContextBumper ctx{"BufferedInputStream_SeekableOverUnSeekable_SeekForwardPastBuffered_"};
        // Seeking forward reads ahead to the target, so what is read next is the element there.
        stringstream           backing{kABCs_};
        InputStream::Ptr<byte> s = BufferedInputStream::New<byte> (InputStreamFromStdIStream::New<byte> (backing, eNotSeekable), eSeekable);
        EXPECT_TRUE (s.IsSeekable ());
        EXPECT_EQ (s.SeekBlocking (5), 5u);
        EXPECT_EQ (s.GetOffset (), 5u);
        optional<byte> b = s.ReadBlocking ();
        ASSERT_TRUE (b.has_value ());
        EXPECT_EQ (to_integer<char> (*b), 'f');
        EXPECT_EQ (s.SeekBlocking (Whence::eFromCurrent, 3), 9u); // and again, relative to where it is
        b = s.ReadBlocking ();
        ASSERT_TRUE (b.has_value ());
        EXPECT_EQ (to_integer<char> (*b), 'j');
        EXPECT_EQ (s.SeekBlocking (1), 1u); // back inside what is buffered
        b = s.ReadBlocking ();
        ASSERT_TRUE (b.has_value ());
        EXPECT_EQ (to_integer<char> (*b), 'b');
        EXPECT_ANY_THROW (s.SeekBlocking (kABCsLen_ * 10)); // past the end of the source, which cannot be reached
    }
}

namespace {
    // an unseekable source that knows how much is left of it; its offsets count from 0 at its start
    template <typename ELEMENT_TYPE>
    class UnSeekableKnownLengthRep_ : public InputStream::IRep<ELEMENT_TYPE> {
    public:
        UnSeekableKnownLengthRep_ (span<const ELEMENT_TYPE> data)
            : fData_{data}
        {
        }
        virtual bool IsSeekable () const override
        {
            return false;
        }
        virtual void CloseRead () override
        {
            fOpen_ = false;
        }
        virtual bool IsOpenRead () const override
        {
            return fOpen_;
        }
        virtual SeekOffsetType GetReadOffset () const override
        {
            return fOffset_;
        }
        virtual optional<size_t> AvailableToRead () override
        {
            return fData_.size () - fOffset_;
        }
        virtual optional<SeekOffsetType> RemainingLength () override
        {
            return fData_.size () - fOffset_;
        }
        virtual Common::StdCompat::expected<span<ELEMENT_TYPE>, Streams::EWouldBlock> Read (span<ELEMENT_TYPE> intoBuffer, NoDataAvailableHandling) override
        {
            size_t n = Math::AtMost (intoBuffer.size (), fData_.size () - fOffset_);
            Memory::CopySpanData (fData_.subspan (fOffset_, n), intoBuffer);
            fOffset_ += n;
            return intoBuffer.subspan (0, n);
        }

    private:
        span<const ELEMENT_TYPE> fData_;
        size_t                   fOffset_{0};
        bool                     fOpen_{true};
    };

    GTEST_TEST (Foundation_Streams, BufferedInputStream_SeekableOverUnSeekable_RemainingLengthCountsFromWrapPoint_)
    {
        Debug::TraceContextBumper ctx{"BufferedInputStream_SeekableOverUnSeekable_RemainingLengthCountsFromWrapPoint_"};
        // Elements read from the source before it is wrapped are not part of the seekable stream: its offsets
        // and RemainingLength () count from the wrap point.
        InputStream::Ptr<byte> source{Memory::MakeSharedPtr<UnSeekableKnownLengthRep_<byte>> (as_bytes (span{kABCs_, kABCsLen_}))};
        EXPECT_FALSE (source.IsSeekable ());
        byte head[5];
        EXPECT_EQ (source.ReadBlocking (span{head}).size (), sizeof (head));
        InputStream::Ptr<byte> s = BufferedInputStream::New<byte> (source, eSeekable);
        EXPECT_TRUE (s.IsSeekable ());
        constexpr size_t kLeft = kABCsLen_ - sizeof (head);
        EXPECT_EQ (s.GetOffset (), 0u);
        EXPECT_EQ (s.RemainingLength (), kLeft);
        byte three[3];
        EXPECT_EQ (s.ReadBlocking (span{three}).size (), sizeof (three));
        EXPECT_EQ (s.GetOffset (), 3u);
        EXPECT_EQ (s.RemainingLength (), kLeft - 3);
        EXPECT_EQ (s.SeekBlocking (Whence::eFromEnd, 0), kLeft);
        EXPECT_EQ (s.GetOffset (), kLeft);
        EXPECT_EQ (s.RemainingLength (), 0u);
        EXPECT_EQ (s.SeekBlocking (Whence::eFromEnd, -2), kLeft - 2);
        optional<byte> b = s.ReadBlocking ();
        ASSERT_TRUE (b.has_value ());
        EXPECT_EQ (to_integer<char> (*b), 'y');
        EXPECT_EQ (s.SeekBlocking (0), 0u); // the first element after the wrap point
        b = s.ReadBlocking ();
        ASSERT_TRUE (b.has_value ());
        EXPECT_EQ (to_integer<char> (*b), 'f');
    }
}

namespace {
    GTEST_TEST (Foundation_Streams, BufferedInputStream_SeekableOverUnSeekable_SeekBeforeStartReadsNothing_)
    {
        Debug::TraceContextBumper ctx{"BufferedInputStream_SeekableOverUnSeekable_SeekBeforeStartReadsNothing_"};
        // A seek to before the first element fails at once - it does not first read the source to its end.
        InputStream::Ptr<byte> source{Memory::MakeSharedPtr<UnSeekableKnownLengthRep_<byte>> (as_bytes (span{kABCs_, kABCsLen_}))};
        byte                   head[3];
        EXPECT_EQ (source.ReadBlocking (span{head}).size (), sizeof (head));
        InputStream::Ptr<byte> s            = BufferedInputStream::New<byte> (source, eSeekable);
        SeekOffsetType         sourceOffset = source.GetOffset ();
        EXPECT_THROW (s.SeekBlocking (Whence::eFromCurrent, -1), range_error);
        EXPECT_THROW (s.SeekBlocking (Whence::eFromEnd, -static_cast<SignedSeekOffsetType> (kABCsLen_)), range_error);
        EXPECT_EQ (source.GetOffset (), sourceOffset);
        EXPECT_EQ (s.GetOffset (), 0u);
    }

    GTEST_TEST (Foundation_Streams, ToSeekableInputStream_OffsetsCountFromWrapPoint_)
    {
        Debug::TraceContextBumper ctx{"ToSeekableInputStream_OffsetsCountFromWrapPoint_"};
        // Elements read from the source before it is wrapped are not part of the seekable stream.
        InputStream::Ptr<byte> source{Memory::MakeSharedPtr<UnSeekableKnownLengthRep_<byte>> (as_bytes (span{kABCs_, kABCsLen_}))};
        byte                   head[2];
        EXPECT_EQ (source.ReadBlocking (span{head}).size (), sizeof (head));
        InputStream::Ptr<byte> s = ToSeekableInputStream::New<byte> (source);
        EXPECT_TRUE (s.IsSeekable ());
        EXPECT_EQ (s.GetOffset (), 0u);
        byte first[3];
        EXPECT_EQ (s.ReadBlocking (span{first}).size (), sizeof (first));
        EXPECT_EQ (std::memcmp (first, kABCs_ + 2, sizeof (first)), 0); // the 3rd source element first
        EXPECT_EQ (s.GetOffset (), 3u);
        EXPECT_EQ (s.SeekBlocking (0), 0u);
        byte again[3];
        EXPECT_EQ (s.ReadBlocking (span{again}).size (), sizeof (again));
        EXPECT_EQ (std::memcmp (again, first, sizeof (first)), 0);
        EXPECT_THROW (s.SeekBlocking (Whence::eFromCurrent, -4), range_error);
    }
}

namespace {
    GTEST_TEST (Foundation_Streams, ToSeekableInputStream_OffsetsCountFromWrapPoint_NonByteElements_)
    {
        Debug::TraceContextBumper ctx{"ToSeekableInputStream_OffsetsCountFromWrapPoint_NonByteElements_"};
        static const int          kInts_[] = {10, 11, 12, 13, 14, 15, 16, 17};
        InputStream::Ptr<int>     source{Memory::MakeSharedPtr<UnSeekableKnownLengthRep_<int>> (span<const int>{kInts_})};
        int                       head[2];
        EXPECT_EQ (source.ReadBlocking (span{head}).size (), 2u);
        InputStream::Ptr<int> s = ToSeekableInputStream::New<int> (source);
        EXPECT_TRUE (s.IsSeekable ());
        EXPECT_EQ (s.GetOffset (), 0u);
        int first[3];
        EXPECT_EQ (s.ReadBlocking (span{first}).size (), 3u);
        EXPECT_EQ (first[0], 12); // the 3rd source element first
        EXPECT_EQ (s.SeekBlocking (0), 0u);
        int again[3];
        EXPECT_EQ (s.ReadBlocking (span{again}).size (), 3u);
        EXPECT_EQ (again[0], 12);
        EXPECT_EQ (again[2], 14);
        EXPECT_EQ (s.SeekBlocking (Whence::eFromEnd, -1), 5u);
        EXPECT_EQ (s.ReadBlocking ().value_or (0), 17);
    }
}

namespace {
    GTEST_TEST (Foundation_Streams, ToSeekableInputStream_SeekPastEnd_)
    {
        Debug::TraceContextBumper ctx{"ToSeekableInputStream_SeekPastEnd_"};
        // Seeking beyond the end cannot be satisfied - the wrapper can only cache what upstream
        // actually has - so it must report that, NOT spin forever waiting for data that will
        // never arrive.
        stringstream           backing{kABCs_};
        InputStream::Ptr<byte> s = ToSeekableInputStream::New<byte> (InputStreamFromStdIStream::New<byte> (backing, eNotSeekable));
        EXPECT_TRUE (s.IsSeekable ());
        EXPECT_ANY_THROW (s.SeekBlocking (kABCsLen_ * 10));
    }
}

namespace {
    GTEST_TEST (Foundation_Streams, StreamReader_SeekForwardWithinStream_RemainingLengthAndIsAtEOFFollowOffset_)
    {
        Debug::TraceContextBumper ctx{"StreamReader_SeekForwardWithinStream_RemainingLengthAndIsAtEOFFollowOffset_"};
        // A reader sought ahead of what it has read, but inside the stream, is at that offset, and what remains is counted from there.
        InputStream::Ptr<byte> source = MemoryStream::New<byte> (as_bytes (span{kABCs_, kABCsLen_}));
        StreamReader<byte>     r{source, eGiveBackUnread};
        EXPECT_EQ (r.SeekBlocking (10), 10u);
        EXPECT_EQ (r.RemainingLength (), kABCsLen_ - 10);
        EXPECT_EQ (r.IsAtEOF (eDontBlock), optional<bool>{false});
        byte one[1];
        EXPECT_EQ (r.ReadBlocking (span{one}).size (), 1u);
        EXPECT_EQ (one[0], byte{'k'});
        EXPECT_EQ (r.SeekBlocking (kABCsLen_), kABCsLen_);
        EXPECT_EQ (r.RemainingLength (), 0u);
        EXPECT_EQ (r.IsAtEOF (eDontBlock), optional<bool>{true});
    }
    GTEST_TEST (Foundation_Streams, BufferedInputStream_SeekableOverSeekable_SeekForward_RemainingLengthAndIsAtEOFFollowOffset_)
    {
        Debug::TraceContextBumper ctx{"BufferedInputStream_SeekableOverSeekable_SeekForward_RemainingLengthAndIsAtEOFFollowOffset_"};
        InputStream::Ptr<byte>    s = BufferedInputStream::New<byte> (MemoryStream::New<byte> (as_bytes (span{kABCs_, kABCsLen_})));
        EXPECT_EQ (s.SeekBlocking (10), 10u);
        EXPECT_EQ (s.RemainingLength (), kABCsLen_ - 10);
        EXPECT_EQ (s.IsAtEOF (eDontBlock), optional<bool>{false});
        EXPECT_EQ (s.SeekBlocking (kABCsLen_), kABCsLen_);
        EXPECT_EQ (s.RemainingLength (), 0u);
        EXPECT_EQ (s.IsAtEOF (eDontBlock), optional<bool>{true});
    }
}

namespace {
    /*
     *  A seekable stream's offsets run from 0 to its length, the end included: a Seek to any of them succeeds, and a Seek to
     *  one outside throws range_error - whatever the Whence - leaving the offset where it was.
     */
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

    template <typename STREAM>
    void CheckSeekRule_ (STREAM& s, SeekOffsetType length)
    {
        const SignedSeekOffsetType len = static_cast<SignedSeekOffsetType> (length);
        // the argument that, from offset 'cur', makes the offset 'target' (it may be outside the stream)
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
            SCOPED_TRACE (whence == Whence::eFromStart ? "eFromStart" : whence == Whence::eFromCurrent ? "eFromCurrent" : "eFromEnd");
            // inside, the start and the end themselves included
            SeekBlocking_ (s, Whence::eFromStart, 1);
            EXPECT_EQ (SeekBlocking_ (s, whence, arg (whence, len, 1)), length);
            EXPECT_EQ (s.GetOffset (), length);
            SeekBlocking_ (s, Whence::eFromStart, 1);
            EXPECT_EQ (SeekBlocking_ (s, whence, arg (whence, 0, 1)), 0u);
            EXPECT_EQ (s.GetOffset (), 0u);
            SeekBlocking_ (s, Whence::eFromStart, 1);
            EXPECT_EQ (SeekBlocking_ (s, whence, arg (whence, len - 1, 1)), length - 1);
            // outside - from the middle, the start and the end
            for (SignedSeekOffsetType from : {SignedSeekOffsetType{1}, SignedSeekOffsetType{0}, len}) {
                SeekBlocking_ (s, Whence::eFromStart, from);
                EXPECT_THROW (SeekBlocking_ (s, whence, arg (whence, len + 1, from)), range_error);
                EXPECT_EQ (s.GetOffset (), static_cast<SeekOffsetType> (from));
                EXPECT_THROW (SeekBlocking_ (s, whence, arg (whence, -1, from)), range_error);
                EXPECT_EQ (s.GetOffset (), static_cast<SeekOffsetType> (from));
            }
        }
    }

    constexpr SeekOffsetType kSeekRuleLength_ = kABCsLen_;

    InputStream::Ptr<byte> MemoryABCs_ ()
    {
        return MemoryStream::New<byte> (as_bytes (span{kABCs_, kABCsLen_}));
    }

    struct SeekRuleRow_ {
        const char*       fName;
        function<void ()> fCheck;
    };
    const SeekRuleRow_ kSeekRuleRows_[] = {
        {"MemoryStream_Input",
         [] () {
             auto s = MemoryABCs_ ();
             CheckSeekRule_ (s, kSeekRuleLength_);
         }},
        {"MemoryStream_Output",
         [] () {
             MemoryStream::Ptr<byte> io = MemoryStream::New<byte> (as_bytes (span{kABCs_, kABCsLen_}));
             OutputStream::Ptr<byte> s  = io;
             s.Seek (Whence::eFromEnd, 0);
             CheckSeekRule_ (s, kSeekRuleLength_);
         }},
        {"SharedMemoryStream_Input",
         [] () {
             SharedMemoryStream::Ptr<byte> io = SharedMemoryStream::New<byte> ();
             io.Write (as_bytes (span{kABCs_, kABCsLen_}));
             InputStream::Ptr<byte> s = io;
             CheckSeekRule_ (s, kSeekRuleLength_);
         }},
        {"SharedMemoryStream_Output",
         [] () {
             SharedMemoryStream::Ptr<byte> io = SharedMemoryStream::New<byte> ();
             io.Write (as_bytes (span{kABCs_, kABCsLen_}));
             OutputStream::Ptr<byte> s = io;
             CheckSeekRule_ (s, kSeekRuleLength_);
         }},
        {"ExternallyOwnedSpanInputStream",
         [] () {
             InputStream::Ptr<byte> s = ExternallyOwnedSpanInputStream::New<byte> (as_bytes (span{kABCs_, kABCsLen_}));
             CheckSeekRule_ (s, kSeekRuleLength_);
         }},
        {"BLOB",
         [] () {
             InputStream::Ptr<byte> s = Memory::BLOB{as_bytes (span{kABCs_, kABCsLen_})}.As<InputStream::Ptr<byte>> ();
             CheckSeekRule_ (s, kSeekRuleLength_);
         }},
        {"IterableToInputStream",
         [] () {
             InputStream::Ptr<Characters::Character> s = IterableToInputStream::New<Characters::Character> (Characters::String{kABCs_});
             CheckSeekRule_ (s, kSeekRuleLength_);
         }},
        {"InputSubStream_WithEnd",
         [] () {
             InputStream::Ptr<byte> s = InputSubStream::New<byte> (MemoryABCs_ (), 2, 22);
             CheckSeekRule_ (s, 20);
         }},
        {"InputSubStream_NoEnd",
         [] () {
             InputStream::Ptr<byte> s = InputSubStream::New<byte> (MemoryABCs_ (), 6, nullopt);
             CheckSeekRule_ (s, 20);
         }},
        {"BufferedInputStream_OverSeekable",
         [] () {
             InputStream::Ptr<byte> s = BufferedInputStream::New<byte> (MemoryABCs_ ());
             CheckSeekRule_ (s, kSeekRuleLength_);
         }},
        {"BufferedInputStream_OverUnSeekable",
         [] () {
             stringstream backing{kABCs_};
             InputStream::Ptr<byte> s = BufferedInputStream::New<byte> (InputStreamFromStdIStream::New<byte> (backing, eNotSeekable), eSeekable);
             CheckSeekRule_ (s, kSeekRuleLength_);
         }},
        {"ToSeekableInputStream",
         [] () {
             stringstream           backing{kABCs_};
             InputStream::Ptr<byte> s = ToSeekableInputStream::New<byte> (InputStreamFromStdIStream::New<byte> (backing, eNotSeekable));
             CheckSeekRule_ (s, kSeekRuleLength_);
         }},
        {"StreamReader",
         [] () {
             InputStream::Ptr<byte> source = MemoryABCs_ ();
             StreamReader<byte>     s{source, eGiveBackUnread};
             CheckSeekRule_ (s, kSeekRuleLength_);
         }},
        {"BinaryToText_SeekableReader",
         [] () {
             InputStream::Ptr<Characters::Character> s = BinaryToText::Reader::New (MemoryABCs_ (), eSeekable);
             CheckSeekRule_ (s, kSeekRuleLength_);
         }},
        {"InputStreamFromStdIStream",
         [] () {
             stringstream           backing{kABCs_};
             InputStream::Ptr<byte> s = InputStreamFromStdIStream::New<byte> (backing, eSeekable);
             CheckSeekRule_ (s, kSeekRuleLength_);
         }},
        {"OutputStreamFromStdOStream",
         [] () {
             stringstream            backing;
             OutputStream::Ptr<byte> s = OutputStreamFromStdOStream::New<byte> (backing);
             s.Write (as_bytes (span{kABCs_, kABCsLen_}));
             CheckSeekRule_ (s, kSeekRuleLength_);
         }},
    };

    class SeekRule_ : public testing::TestWithParam<SeekRuleRow_> {};
    TEST_P (SeekRule_, OutsideTheStreamThrowsRangeError_OffsetUnchanged_)
    {
        Debug::TraceContextBumper ctx{"SeekRule_"};
        GetParam ().fCheck ();
    }
    INSTANTIATE_TEST_SUITE_P (Foundation_Streams, SeekRule_, testing::ValuesIn (kSeekRuleRows_),
                              [] (const testing::TestParamInfo<SeekRuleRow_>& info) { return string{info.param.fName}; });
}

namespace {
    GTEST_TEST (Foundation_Streams, InputStreamFromStdIStream_RemainingLength_)
    {
        Debug::TraceContextBumper ctx{"InputStreamFromStdIStream_RemainingLength_"};
        // A seekable istream's end is known, so what remains of it is; an unseekable one's is not.
        stringstream           backing{kABCs_};
        InputStream::Ptr<byte> seekable = InputStreamFromStdIStream::New<byte> (backing, eSeekable);
        EXPECT_EQ (seekable.RemainingLength (), optional<SeekOffsetType>{kABCsLen_});
        byte head[10];
        EXPECT_EQ (seekable.ReadBlocking (span{head}).size (), sizeof (head));
        EXPECT_EQ (seekable.RemainingLength (), optional<SeekOffsetType>{kABCsLen_ - sizeof (head)});
        EXPECT_EQ (seekable.GetOffset (), sizeof (head)); // asking did not move it
        stringstream           backing2{kABCs_};
        InputStream::Ptr<byte> unseekable = InputStreamFromStdIStream::New<byte> (backing2, eNotSeekable);
        EXPECT_EQ (unseekable.RemainingLength (), nullopt);
    }
}

namespace {
    GTEST_TEST (Foundation_Streams, OutputStreamFromStdOStream_CloseFlushes_)
    {
        Debug::TraceContextBumper ctx{"OutputStreamFromStdOStream_CloseFlushes_"};
        // a stream buffer's sync () is what an ostream's flush () calls
        struct CountingBuf_ : std::stringbuf {
            int fSyncs{0};
            int sync () override
            {
                ++fSyncs;
                return std::stringbuf::sync ();
            }
        };
        CountingBuf_            buf;
        std::ostream            os{&buf};
        OutputStream::Ptr<byte> out = OutputStreamFromStdOStream::New<byte> (os);
        out.Write (as_bytes (span{kABCs_, kABCsLen_}));
        EXPECT_EQ (buf.fSyncs, 0);
        out.Close ();
        EXPECT_GT (buf.fSyncs, 0);
        EXPECT_FALSE (out.IsOpen ());
    }
}

namespace {
    /*
     *  A streambuf handing out its data a piece at a time, as a pipe or socket does: asked for more than the piece it has, its
     *  underflow would have to wait for the next one.
     */
    struct PiecewiseStreamBuf_ : std::streambuf {
        PiecewiseStreamBuf_ (vector<string> pieces)
            : fPieces_{std::move (pieces)}
        {
        }
        int_type underflow () override
        {
            if (gptr () < egptr ()) {
                return traits_type::to_int_type (*gptr ());
            }
            if (fNext_ == fPieces_.size ()) {
                return traits_type::eof ();
            }
            ++fUnderflows;
            fCurrent_ = fPieces_[fNext_++];
            setg (fCurrent_.data (), fCurrent_.data (), fCurrent_.data () + fCurrent_.size ());
            return traits_type::to_int_type (*gptr ());
        }
        std::streamsize showmanyc () override
        {
            return egptr () - gptr ();
        }
        size_t fUnderflows{0}; // each one a wait, for the next piece
    private:
        vector<string> fPieces_;
        size_t         fNext_{0};
        string         fCurrent_;
    };
    GTEST_TEST (Foundation_Streams, InputStreamFromStdIStream_ReadReturnsWhatIsAvailable_)
    {
        PiecewiseStreamBuf_    buf{{"abc", "def"}};
        istream                in{&buf};
        InputStream::Ptr<byte> s = InputStreamFromStdIStream::New<byte> (in, eNotSeekable);
        byte                   into[100];
        // blocks for the first piece only: not for the second, that fills the rest of the buffer
        span<byte> got = s.ReadBlocking (span{into});
        EXPECT_EQ (string (reinterpret_cast<const char*> (got.data ()), got.size ()), "abc");
        EXPECT_EQ (buf.fUnderflows, 1u);
        got = s.ReadBlocking (span{into});
        EXPECT_EQ (string (reinterpret_cast<const char*> (got.data ()), got.size ()), "def");
        EXPECT_EQ (s.ReadBlocking (span{into}).size (), 0u);
    }
}

namespace {
    GTEST_TEST (Foundation_Streams, iostream_WideStreams_)
    {
        Debug::TraceContextBumper ctx{"iostream_WideStreams_"};
        using Characters::Character;
        using Characters::String;
        // A wide std stream holds UTF-16 where wchar_t is 16 bits (Windows), so the emoji - beyond the BMP - is two
        // wchar_ts there, and one elsewhere
        const String  kText_{U"a\U0001F600b\u00E9c"};
        const wstring kWide_ = kText_.As<wstring> ();
        {
            wstringstream                              out;
            OutputStreamFromStdOStream::Ptr<Character> w = OutputStreamFromStdOStream::New<Character> (out);
            w.Write (kText_);
            EXPECT_EQ (out.str (), kWide_);
        }
        {
            wstringstream in{kWide_};
            EXPECT_EQ (InputStreamFromStdIStream::New<Character> (in).ReadAll (), kText_);
        }
        {
            // a Character at a time, so where wchar_t is 16 bits the emoji's two wchar_ts are split across Reads
            wstringstream               in{kWide_};
            InputStream::Ptr<Character> r = InputStreamFromStdIStream::New<Character> (in, eNotSeekable);
            Characters::StringBuilder   sb;
            while (optional<Character> c = r.ReadBlocking ()) {
                sb << *c;
            }
            EXPECT_EQ (sb.str (), kText_);
        }
        {
            // seekable by default - so it can be read again
            wstringstream               in{kWide_};
            InputStream::Ptr<Character> r = InputStreamFromStdIStream::New<Character> (in);
            EXPECT_TRUE (r.IsSeekable ());
            EXPECT_EQ (r.ReadAll (2), kText_.SubString (0, 2));
            r.SeekBlocking (0);
            EXPECT_EQ (r.ReadAll (), kText_);
        }
    }
}

namespace {
    GTEST_TEST (Foundation_Streams, Close_ThenReset_)
    {
        Debug::TraceContextBumper ctx{"Close_ThenReset_"};
        {
            InputStream::Ptr<byte> in = MemoryStream::New<byte> (as_bytes (span{kABCs_, kABCsLen_}));
            in.Close ();
            in = nullptr;
            EXPECT_TRUE (in == nullptr);
        }
        {
            OutputStream::Ptr<byte> out = MemoryStream::New<byte> ();
            out.Close ();
            out = nullptr;
            EXPECT_TRUE (out == nullptr);
        }
        {
            InputOutputStream::Ptr<byte> io = MemoryStream::New<byte> ();
            io.Close ();
            io = nullptr;
            EXPECT_TRUE (io == nullptr);
        }
    }
}

namespace {
    GTEST_TEST (Foundation_Streams, Close_OutputStreamAlreadyClosed_)
    {
        Debug::TraceContextBumper ctx{"Close_OutputStreamAlreadyClosed_"};
        // closing an output stream twice is legal, as for an input stream
        stringstream            sink;
        OutputStream::Ptr<byte> outs[] = {MemoryStream::New<byte> (), BufferedOutputStream::New<byte> (MemoryStream::New<byte> ()),
                                          OutputStreamFromStdOStream::New<byte> (sink)};
        for (const OutputStream::Ptr<byte>& out : outs) {
            out.Close ();
            EXPECT_NO_THROW (out.Close ());
            EXPECT_FALSE (out.IsOpen ());
        }
        InputOutputStream::Ptr<byte> io = MemoryStream::New<byte> ();
        io.Close ();
        EXPECT_NO_THROW (io.Close ());
        EXPECT_NO_THROW (io.CloseWrite ());
        EXPECT_FALSE (io.IsOpenWrite ());
    }
}

namespace {
    /*
     *  Closing a stream that wraps another leaves it closed (not open), and closing it again is harmless.
     */
    template <typename T>
    void CheckCloseLeavesClosed_ (const InputStream::Ptr<T>& s)
    {
        EXPECT_TRUE (s.IsOpen ());
        s.Close ();
        EXPECT_FALSE (s.IsOpen ());
        s.Close ();
        EXPECT_FALSE (s.IsOpen ());
    }
    GTEST_TEST (Foundation_Streams, Close_WrapperInputStreams_)
    {
        Debug::TraceContextBumper ctx{"Close_WrapperInputStreams_"};
        auto                      memory = [] () { return MemoryStream::New<byte> (as_bytes (span{kABCs_, kABCsLen_})); };
        stringstream              backing{kABCs_};
        auto                      unseekable = [&] () { return InputStreamFromStdIStream::New<byte> (backing, eNotSeekable); };
        CheckCloseLeavesClosed_<byte> (BufferedInputStream::New<byte> (memory ()));                   // seekable over seekable
        CheckCloseLeavesClosed_<byte> (BufferedInputStream::New<byte> (unseekable (), eSeekable));    // seekable over unseekable
        CheckCloseLeavesClosed_<byte> (BufferedInputStream::New<byte> (unseekable (), eNotSeekable)); // unseekable
        CheckCloseLeavesClosed_<byte> (InputSubStream::New<byte> (memory (), nullopt, 5));
        CheckCloseLeavesClosed_<Characters::Character> (BinaryToText::Reader::New (memory ()));
        CheckCloseLeavesClosed_<byte> (TextToBinary::Reader::New (BinaryToText::Reader::New (memory ())));
    }
    GTEST_TEST (Foundation_Streams, Close_WrapperOutputStreams_)
    {
        Debug::TraceContextBumper ctx{"Close_WrapperOutputStreams_"};
        MemoryStream::Ptr<byte>   store = MemoryStream::New<byte> ();
        OutputStream::Ptr<byte>   out   = BufferedOutputStream::New<byte> (store);
        EXPECT_TRUE (out.IsOpen ());
        out.Write (as_bytes (span{kABCs_, kABCsLen_}));
        out.Close ();
        EXPECT_FALSE (out.IsOpen ());
        EXPECT_EQ (store.As<string> (), string{kABCs_});
    }
}

namespace {
    /*
     *  A logging stream passes reads and writes to the stream it wraps, and copies what was written to one log and what was
     *  read to the other - internally synchronized or not. Before Stroika v3.0d26 neither LoggingInputOutputStream::New
     *  compiled.
     */
    GTEST_TEST (Foundation_Streams, LoggingInputOutputStream_)
    {
        for (Execution::InternallySynchronized is : {Execution::eNotKnownInternallySynchronized, Execution::eInternallySynchronized}) {
            InputOutputStream::Ptr<byte> real     = SharedMemoryStream::New<byte> ();
            MemoryStream::Ptr<byte>      readLog  = MemoryStream::New<byte> ();
            MemoryStream::Ptr<byte>      writeLog = MemoryStream::New<byte> ();
            InputOutputStream::Ptr<byte> logged   = LoggingInputOutputStream::New<byte> (is, real, readLog, writeLog);
            logged.Write (as_bytes (span{"hello", 5}));
            byte buf[5];
            EXPECT_EQ (logged.ReadBlocking (span{buf}).size (), 5u);
            EXPECT_EQ (writeLog.As<string> (), "hello");
            EXPECT_EQ (readLog.As<string> (), "hello");
        }
    }
}

namespace {
    /*
     *  SeekNonBlocking () of a seekable stream over a source that has not yet supplied the target: the unexpected EWouldBlock,
     *  the offset unchanged; after more data arrives, the same call succeeds, at the right offset; past the end of a source
     *  closed for writing, range_error - not would-block - and the offset unchanged still. write () puts text in the source, close ()
     *  ends it.
     */
    template <typename ELEMENT_TYPE>
    void CheckSeekNonBlocking_ (const InputStream::Ptr<ELEMENT_TYPE>& s, const function<void (string_view)>& write, const function<void ()>& close)
    {
        // (an expected<..., EWouldBlock> cannot be assigned to - the exception holds a mutex - so each result is its own variable)
        ASSERT_TRUE (s.IsSeekable ());
        write ("abc");
        // not there yet
        EXPECT_FALSE (s.SeekNonBlocking (5).has_value ());
        EXPECT_EQ (s.GetOffset (), 0u);
        EXPECT_FALSE (s.SeekNonBlocking (eFromStart, 5).has_value ());
        EXPECT_EQ (s.GetOffset (), 0u);
        EXPECT_FALSE (s.SeekNonBlocking (eFromEnd, 0).has_value ()); // the end is not known till the source ends
        EXPECT_EQ (s.GetOffset (), 0u);
        // within what has arrived, it succeeds
        auto within = s.SeekNonBlocking (2);
        ASSERT_TRUE (within.has_value ());
        EXPECT_EQ (*within, 2u);
        EXPECT_EQ (s.GetOffset (), 2u);
        // and once the rest arrives, so does the retry
        write ("defg");
        auto retried = s.SeekNonBlocking (eFromCurrent, 3);
        ASSERT_TRUE (retried.has_value ());
        EXPECT_EQ (*retried, 5u);
        EXPECT_EQ (s.GetOffset (), 5u);
        ELEMENT_TYPE two[2];
        EXPECT_EQ (s.ReadBlocking (span{two}).size (), 2u); // the last two of the seven
        EXPECT_EQ (s.GetOffset (), 7u);
        // past the end so far: more might come
        EXPECT_FALSE (s.SeekNonBlocking (9).has_value ());
        EXPECT_EQ (s.GetOffset (), 7u);
        close ();
        // the source has ended: past its end is an error, and the offset stays
        EXPECT_THROW ((void)s.SeekNonBlocking (9), range_error);
        EXPECT_EQ (s.GetOffset (), 7u);
        EXPECT_THROW ((void)s.SeekNonBlocking (eFromEnd, 2), range_error);
        EXPECT_EQ (s.GetOffset (), 7u);
        auto fromEnd = s.SeekNonBlocking (eFromEnd, -2);
        ASSERT_TRUE (fromEnd.has_value ());
        EXPECT_EQ (*fromEnd, 5u);
        auto toStart = s.SeekNonBlocking (0);
        ASSERT_TRUE (toStart.has_value ());
        EXPECT_EQ (*toStart, 0u);
    }
    void CheckSeekNonBlockingOverUnSeekablePipe_ (const function<InputStream::Ptr<byte> (const InputStream::Ptr<byte>& pipe)>& wrap)
    {
        auto pipe = SharedMemoryStream::New<byte> (SharedMemoryStream::Options{.fSeekable = false});
        CheckSeekNonBlocking_<byte> (
            wrap (pipe), [&] (string_view text) { pipe.Write (as_bytes (span{text.data (), text.size ()})); }, [&] () { pipe.CloseWrite (); });
    }

    GTEST_TEST (Foundation_Streams, BufferedInputStream_SeekNonBlocking_)
    {
        Debug::TraceContextBumper ctx{"BufferedInputStream_SeekNonBlocking_"};
        CheckSeekNonBlockingOverUnSeekablePipe_ (
            [] (const InputStream::Ptr<byte>& pipe) { return BufferedInputStream::New<byte> (pipe, eSeekable); });
    }
    GTEST_TEST (Foundation_Streams, BufferedInputStream_SeekableOverSeekable_SeekNonBlocking_)
    {
        Debug::TraceContextBumper ctx{"BufferedInputStream_SeekableOverSeekable_SeekNonBlocking_"};
        // its StreamReader passes the seek on to the stream under it, itself one that reads ahead
        CheckSeekNonBlockingOverUnSeekablePipe_ ([] (const InputStream::Ptr<byte>& pipe) {
            return BufferedInputStream::New<byte> (BufferedInputStream::New<byte> (pipe, eSeekable), eSeekable);
        });
    }
    GTEST_TEST (Foundation_Streams, InputSubStream_SeekNonBlocking_)
    {
        Debug::TraceContextBumper ctx{"InputSubStream_SeekNonBlocking_"};
        CheckSeekNonBlockingOverUnSeekablePipe_ ([] (const InputStream::Ptr<byte>& pipe) {
            return InputSubStream::New<byte> (BufferedInputStream::New<byte> (pipe, eSeekable), nullopt, nullopt);
        });
    }
    GTEST_TEST (Foundation_Streams, InputSubStream_AfterAStart_SeekNonBlocking_)
    {
        Debug::TraceContextBumper ctx{"InputSubStream_AfterAStart_SeekNonBlocking_"};
        // offsets count from the start of the sub stream, whose first element is the pipe's second: "xabc" ...
        auto                   pipe     = SharedMemoryStream::New<byte> (SharedMemoryStream::Options{.fSeekable = false});
        InputStream::Ptr<byte> buffered = BufferedInputStream::New<byte> (pipe, eSeekable);
        pipe.Write (as_bytes (span{"xabc", 4})); // the sub stream's construction reads up to its start
        InputStream::Ptr<byte> sub = InputSubStream::New<byte> (buffered, 1, nullopt);
        EXPECT_FALSE (sub.SeekNonBlocking (5).has_value ());
        EXPECT_EQ (sub.GetOffset (), 0u);
        pipe.Write (as_bytes (span{"defg", 4}));
        auto r = sub.SeekNonBlocking (5);
        ASSERT_TRUE (r.has_value ());
        EXPECT_EQ (*r, 5u);
        EXPECT_EQ (buffered.GetOffset (), 6u);
    }
    GTEST_TEST (Foundation_Streams, InputSubStream_ForcedEnd_SeekNonBlocking_)
    {
        Debug::TraceContextBumper ctx{"InputSubStream_ForcedEnd_SeekNonBlocking_"};
        auto                      pipe = SharedMemoryStream::New<byte> (SharedMemoryStream::Options{.fSeekable = false});
        InputStream::Ptr<byte>    sub  = InputSubStream::New<byte> (BufferedInputStream::New<byte> (pipe, eSeekable), nullopt, 5);
        pipe.Write (as_bytes (span{"abc", 3}));
        // a forced end at 5: the source need not end for that to be the end - but it has not supplied that much yet
        EXPECT_FALSE (sub.SeekNonBlocking (eFromEnd, 0).has_value ());
        EXPECT_EQ (sub.GetOffset (), 0u);
        pipe.Write (as_bytes (span{"de", 2}));
        auto r = sub.SeekNonBlocking (eFromEnd, 0);
        ASSERT_TRUE (r.has_value ());
        EXPECT_EQ (*r, 5u);
    }
    GTEST_TEST (Foundation_Streams, MakeInputStreamWithProgress_SeekNonBlocking_)
    {
        Debug::TraceContextBumper ctx{"MakeInputStreamWithProgress_SeekNonBlocking_"};
        CheckSeekNonBlockingOverUnSeekablePipe_ ([] (const InputStream::Ptr<byte>& pipe) {
            return Execution::MakeInputStreamWithProgress<byte> (BufferedInputStream::New<byte> (pipe, eSeekable),
                                                                 Execution::ProgressMonitor::Updater{nullptr});
        });
    }
    GTEST_TEST (Foundation_Streams, StreamReader_SeekNonBlocking_)
    {
        Debug::TraceContextBumper ctx{"StreamReader_SeekNonBlocking_"};
        auto                      pipe = SharedMemoryStream::New<byte> (SharedMemoryStream::Options{.fSeekable = false});
        StreamReader<byte>        r{BufferedInputStream::New<byte> (pipe, eSeekable), eGiveBackUnread};
        pipe.Write (as_bytes (span{"abc", 3}));
        EXPECT_FALSE (r.SeekNonBlocking (5).has_value ());
        EXPECT_EQ (r.GetOffset (), 0u);
        pipe.Write (as_bytes (span{"defg", 4}));
        auto s = r.SeekNonBlocking (5);
        ASSERT_TRUE (s.has_value ());
        EXPECT_EQ (*s, 5u);
        EXPECT_EQ (r.GetOffset (), 5u);
        EXPECT_FALSE (r.SeekNonBlocking (eFromEnd, 0).has_value ());
        EXPECT_EQ (r.GetOffset (), 5u);
        pipe.CloseWrite ();
        EXPECT_THROW ((void)r.SeekNonBlocking (9), range_error);
        EXPECT_EQ (r.GetOffset (), 5u);
        auto atEnd = r.SeekNonBlocking (eFromEnd, 0);
        ASSERT_TRUE (atEnd.has_value ());
        EXPECT_EQ (*atEnd, 7u);
    }
    GTEST_TEST (Foundation_Streams, TextReaderSeekable_SeekNonBlocking_)
    {
        Debug::TraceContextBumper    ctx{"TextReaderSeekable_SeekNonBlocking_"};
        InputOutputStream::Ptr<byte> source = SharedMemoryStream::New<byte> (SharedMemoryStream::Options{.fSeekable = false});
        // an explicit CodeCvt: the default looks for a byte order mark, so would wait for the first bytes
        BinaryToText::Reader::Ptr tr =
            BinaryToText::Reader::New (source, Characters::CodeCvt<>{Characters::UnicodeExternalEncodings::eUTF8}, SeekableFlag::eSeekable);
        CheckSeekNonBlocking_<Characters::Character> (
            tr, [&] (string_view text) { source.Write (as_bytes (span{text.data (), text.size ()})); }, [&] () { source.CloseWrite (); });
    }
    GTEST_TEST (Foundation_Streams, SeekNonBlocking_SeekThatCannotBlockIsSeek_)
    {
        Debug::TraceContextBumper ctx{"SeekNonBlocking_SeekThatCannotBlockIsSeek_"};
        // a MemoryStream's seek never waits: SeekNonBlocking () is Seek (), a target outside the stream included
        InputOutputStream::Ptr<byte> m = MemoryStream::New<byte> ();
        m.Write (as_bytes (span{"abcdef", 6}));
        InputStream::Ptr<byte> in = m;
        auto                   r  = in.SeekNonBlocking (eFromStart, 4);
        ASSERT_TRUE (r.has_value ());
        EXPECT_EQ (*r, 4u);
        EXPECT_THROW ((void)in.SeekNonBlocking (7), range_error);
        EXPECT_EQ (in.GetOffset (), 4u);
    }
}

namespace {
    // A stream that cannot seek (e.g. a SocketStream): a Seek () on it fails a Debug Require.
    InputStream::Ptr<byte> MakeUnseekableBytes_ (span<const byte> data)
    {
        InputStream::Ptr<byte> s = BufferedInputStream::New<byte> (MemoryStream::New<byte> (data), eNotSeekable);
        EXPECT_FALSE (s.IsSeekable ());
        return s;
    }
    InputStream::Ptr<Character> MakeUnseekableText_ (wstringstream& backing)
    {
        InputStream::Ptr<Character> s = InputStreamFromStdIStream::New<Character> (backing, eNotSeekable);
        EXPECT_FALSE (s.IsSeekable ());
        return s;
    }

    GTEST_TEST (Foundation_Streams, StreamReader_SynchronizeFromUnderlyingStream_)
    {
        Debug::TraceContextBumper ctx{"StreamReader_SynchronizeFromUnderlyingStream_"};
        {
            // the reader goes on from where the stream is, with what the stream holds now - not what the reader cached before
            stringstream           backing{string (100, 'a')};
            InputStream::Ptr<byte> source = InputStreamFromStdIStream::New<byte> (static_cast<istream&> (backing), eSeekable);
            StreamReader<byte>     r{source, eGiveBackUnread};
            EXPECT_EQ (r.ReadBlocking (), static_cast<byte> ('a'));
            r.SynchronizeToUnderlyingStream ();
            EXPECT_EQ (source.ReadBlocking (), static_cast<byte> ('a'));
            SeekOffsetType sourceOffset = source.GetOffset ();
            EXPECT_EQ (sourceOffset, 2u);
            backing.seekp (0);
            backing << string (100, 'b');
            source.SeekBlocking (sourceOffset);
            r.SynchronizeFromUnderlyingStream ();
            EXPECT_EQ (r.GetOffset (), 2u);
            EXPECT_EQ (r.ReadBlocking (), static_cast<byte> ('b'));
            r.SeekBlocking (0); // what it read before the change, too
            EXPECT_EQ (r.ReadBlocking (), static_cast<byte> ('b'));
        }
        {
            // over a stream that cannot seek, what came before is gone
            InputStream::Ptr<byte> source = MakeUnseekableBytes_ (as_bytes (span{kABCs_, kABCsLen_}));
            StreamReader<byte>     r{source, eDiscardUnread};
            EXPECT_EQ (r.ReadBlocking (), static_cast<byte> ('a'));
            r.SynchronizeFromUnderlyingStream ();
            SeekOffsetType offset = r.GetOffset ();
            EXPECT_EQ (offset, source.GetOffset ());
            EXPECT_THROW (r.SeekBlocking (0), range_error);
            EXPECT_EQ (r.GetOffset (), offset);
        }
    }
    GTEST_TEST (Foundation_Streams, StreamReader_Options_GetOptionsReturnsWhatWasPassed_)
    {
        Debug::TraceContextBumper ctx{"StreamReader_Options_GetOptionsReturnsWhatWasPassed_"};
        InputStream::Ptr<byte>    source = MemoryStream::New<byte> (as_bytes (span{kABCs_, kABCsLen_}));
        {
            StreamReader<byte> r{source, eGiveBackUnread};
            EXPECT_EQ (r.GetUnreadFlag (), eGiveBackUnread);
            EXPECT_EQ (r.GetOptions ().fLookBack, optional<size_t>{1024});
        }
        {
            StreamReader<byte> r{source, eDiscardUnread};
            EXPECT_EQ (r.GetUnreadFlag (), eDiscardUnread);
        }
        {
            StreamReader<byte> r{source, eGiveBackUnread, {.fLookBack = nullopt}};
            EXPECT_FALSE (r.GetOptions ().fLookBack.has_value ());
        }
    }
    GTEST_TEST (Foundation_Streams, StreamReader_GiveBackUnread_PutsSeekableStreamBackAtTheReadersOffset_)
    {
        Debug::TraceContextBumper ctx{"StreamReader_GiveBackUnread_PutsSeekableStreamBackAtTheReadersOffset_"};
        InputStream::Ptr<byte>    source = MemoryStream::New<byte> (as_bytes (span{kABCs_, kABCsLen_}));
        {
            StreamReader<byte> r{source, eGiveBackUnread};
            byte               three[3];
            EXPECT_EQ (r.ReadBlocking (span{three}).size (), 3u); // reads ahead, so the stream is now farther along
            r.SynchronizeToUnderlyingStream ();
            EXPECT_EQ (source.GetOffset (), 3u);
            EXPECT_EQ (r.SeekBlocking (10), 10u);
        }
        EXPECT_EQ (source.GetOffset (), 10u); // the destructor synchronizes too
    }
    GTEST_TEST (Foundation_Streams, StreamReader_Unseekable_ReadAll_PeekThenRead_)
    {
        Debug::TraceContextBumper ctx{"StreamReader_Unseekable_ReadAll_PeekThenRead_"};
        {
            StreamReader<byte> r{MakeUnseekableBytes_ (as_bytes (span{kABCs_, kABCsLen_})), eDiscardUnread};
            byte               all[100];
            EXPECT_EQ (r.ReadAll (span{all}).size (), kABCsLen_);
            EXPECT_EQ (std::memcmp (all, kABCs_, kABCsLen_), 0);
            EXPECT_EQ (r.GetOffset (), kABCsLen_);
        }
        {
            StreamReader<byte> r{MakeUnseekableBytes_ (as_bytes (span{kABCs_, kABCsLen_})), eDiscardUnread};
            EXPECT_EQ (r.Peek (), optional<byte>{byte{'a'}});
            EXPECT_EQ (r.Peek (), optional<byte>{byte{'a'}});
            EXPECT_EQ (r.GetOffset (), 0u);
            EXPECT_EQ (r.ReadBlocking (), optional<byte>{byte{'a'}});
            EXPECT_EQ (r.Peek (), optional<byte>{byte{'b'}});
            EXPECT_EQ (r.ReadBlocking (), optional<byte>{byte{'b'}});
            EXPECT_EQ (r.GetOffset (), 2u);
            byte       three[3];
            span<byte> peeked = r.Peek (span{three}); // at least one element, perhaps fewer than asked
            ASSERT_FALSE (peeked.empty ());
            EXPECT_EQ (peeked[0], byte{'c'});
            EXPECT_EQ (r.GetOffset (), 2u);
            EXPECT_EQ (r.ReadBlocking (), optional<byte>{byte{'c'}});
        }
    }
    GTEST_TEST (Foundation_Streams, StreamReader_Unseekable_SeekBack_ServedFromTheCache_)
    {
        Debug::TraceContextBumper ctx{"StreamReader_Unseekable_SeekBack_ServedFromTheCache_"};
        StreamReader<byte>        r{MakeUnseekableBytes_ (as_bytes (span{kABCs_, kABCsLen_})), eDiscardUnread};
        byte                      five[5];
        EXPECT_EQ (r.ReadBlocking (span{five}).size (), 5u); // abcde
        EXPECT_EQ (r.SeekBlocking (eFromCurrent, -3), 2u);
        EXPECT_EQ (r.ReadBlocking (), optional<byte>{byte{'c'}});
        EXPECT_EQ (r.SeekBlocking (0), 0u);
        EXPECT_EQ (r.ReadBlocking (span{five}).size (), 5u);
        EXPECT_EQ (std::memcmp (five, "abcde", 5), 0);
        EXPECT_EQ (r.ReadBlocking (), optional<byte>{byte{'f'}}); // and on from where it had read to
    }
    GTEST_TEST (Foundation_Streams, StreamReader_Unseekable_SeekForward_ReadsAheadToTheTarget_)
    {
        Debug::TraceContextBumper ctx{"StreamReader_Unseekable_SeekForward_ReadsAheadToTheTarget_"};
        StreamReader<byte>        r{MakeUnseekableBytes_ (as_bytes (span{kABCs_, kABCsLen_})), eDiscardUnread};
        EXPECT_EQ (r.ReadBlocking (), optional<byte>{byte{'a'}});
        EXPECT_EQ (r.SeekBlocking (10), 10u);
        EXPECT_EQ (r.GetOffset (), 10u);
        EXPECT_EQ (r.ReadBlocking (), optional<byte>{byte{'k'}});
        EXPECT_EQ (r.SeekBlocking (eFromCurrent, 5), 16u);
        EXPECT_EQ (r.ReadBlocking (), optional<byte>{byte{'q'}});
        // back over what was skipped, which the reader read on the way
        EXPECT_EQ (r.SeekBlocking (11), 11u);
        EXPECT_EQ (r.ReadBlocking (), optional<byte>{byte{'l'}});
        // the end of the stream is a valid target; past it throws, leaving the offset where it was
        EXPECT_EQ (r.SeekBlocking (kABCsLen_), kABCsLen_);
        EXPECT_EQ (r.SeekBlocking (3), 3u);
        EXPECT_THROW ((void)r.SeekBlocking (kABCsLen_ + 1), range_error);
        EXPECT_EQ (r.GetOffset (), 3u);
        EXPECT_EQ (r.ReadBlocking (), optional<byte>{byte{'d'}});
    }
    GTEST_TEST (Foundation_Streams, StreamReader_Unseekable_SeekBackFromTheFarthestPointRead_1024ElementsIsAlwaysServed_)
    {
        Debug::TraceContextBumper ctx{"StreamReader_Unseekable_SeekBackFromTheFarthestPointRead_1024ElementsIsAlwaysServed_"};
        // read far enough to cycle the reader's cache blocks several times, in chunks that do not line up with them
        constexpr size_t kTotal_ = 400 * 1000;
        vector<byte>     data (kTotal_);
        for (size_t i = 0; i < kTotal_; ++i) {
            data[i] = static_cast<byte> (i % 251);
        }
        for (size_t chunk : {size_t{1}, size_t{7}, size_t{5000}, size_t{70000}}) {
            StreamReader<byte> r{MakeUnseekableBytes_ (span<const byte>{data}), eDiscardUnread};
            vector<byte>       buf (chunk);
            size_t             readSoFar = 0;
            while (readSoFar < kTotal_) {
                size_t n = r.ReadBlocking (span{buf}).size ();
                ASSERT_GT (n, 0u);
                readSoFar += n;
                // wherever we are, a seek back of 1024 from the farthest point read is served
                size_t back = min<size_t> (readSoFar, 1024);
                ASSERT_EQ (r.SeekBlocking (readSoFar - back), readSoFar - back);
                byte check[1024];
                for (size_t got = 0; got < back;) { // a read can return less than asked, at the end of a cache block
                    size_t n2 = r.ReadBlocking (span{check + got, back - got}).size ();
                    ASSERT_GT (n2, 0u);
                    got += n2;
                }
                ASSERT_EQ (std::memcmp (check, data.data () + readSoFar - back, back), 0);
                // read the rest of the way back to where we were
                while (r.GetOffset () < readSoFar) {
                    ASSERT_GT (r.ReadBlocking (span{check, 1}).size (), 0u);
                }
                if (chunk == 1 and readSoFar > 3000) {
                    break; // reading by ones is slow; enough to prove it
                }
            }
            if (chunk != 1) {
                EXPECT_EQ (r.GetOffset (), kTotal_);
            }
        }
    }
    GTEST_TEST (Foundation_Streams, StreamReader_Unseekable_IsAtEOF_)
    {
        Debug::TraceContextBumper ctx{"StreamReader_Unseekable_IsAtEOF_"};
        StreamReader<byte>        r{MakeUnseekableBytes_ (as_bytes (span{kABCs_, kABCsLen_})), eDiscardUnread};
        EXPECT_FALSE (r.IsAtEOF ());
        EXPECT_EQ (r.IsAtEOF (eDontBlock), optional<bool>{false});
        byte all[100];
        EXPECT_EQ (r.ReadAll (span{all}).size (), kABCsLen_);
        EXPECT_TRUE (r.IsAtEOF ());
        EXPECT_EQ (r.IsAtEOF (eDontBlock), optional<bool>{true});
        EXPECT_EQ (r.IsAtEOF (eBlockIfNoDataAvailable), optional<bool>{true});
        // and back in what it cached, it is not
        EXPECT_EQ (r.SeekBlocking (eFromCurrent, -2), kABCsLen_ - 2);
        EXPECT_EQ (r.IsAtEOF (eDontBlock), optional<bool>{false});
    }
    GTEST_TEST (Foundation_Streams, StreamReader_Unseekable_ReadLine_ReadLines_)
    {
        Debug::TraceContextBumper ctx{"StreamReader_Unseekable_ReadLine_ReadLines_"};
        struct Case_ {
            const wchar_t*             fText;
            vector<Characters::String> fLines;
        };
        const Case_ kCases_[] = {
            {L"a\nbc\n\nd", {"a\n", "bc\n", "\n", "d"}},
            {L"a\r\nbc\r\n\r\nd\r\n", {"a\r\n", "bc\r\n", "\r\n", "d\r\n"}},
            {L"a\rbc\r\rd", {"a\r", "bc\r", "\r", "d"}},
            {L"a\r\nb\r", {"a\r\n", "b\r"}}, // a CR at the very end
            {L"\r", {"\r"}},
            {L"a\n\r\nb\r\r\n", {"a\n", "\r\n", "b\r", "\r\n"}},
            {L"", {}},
        };
        for (const Case_& c : kCases_) {
            {
                wstringstream           backing{c.fText};
                StreamReader<Character> r{MakeUnseekableText_ (backing), eDiscardUnread};
                for (const Characters::String& l : c.fLines) {
                    EXPECT_EQ (r.ReadLine (), l);
                }
                EXPECT_TRUE (r.ReadLine ().empty ()); // empty iff EOF - and again
                EXPECT_TRUE (r.ReadLine ().empty ());
            }
            {
                wstringstream              backing{c.fText};
                StreamReader<Character>    r{MakeUnseekableText_ (backing), eDiscardUnread};
                vector<Characters::String> got;
                for (const Characters::String& l : r.ReadLines ()) {
                    got.push_back (l);
                }
                EXPECT_EQ (got, c.fLines);
            }
            {
                // a seekable stream, with the default options, reads lines the same
                wstringstream              backing{c.fText};
                StreamReader<Character>    r{InputStreamFromStdIStream::New<Character> (backing), eGiveBackUnread};
                vector<Characters::String> got;
                for (const Characters::String& l : r.ReadLines ()) {
                    got.push_back (l);
                }
                EXPECT_EQ (got, c.fLines);
            }
        }
        {
            // a line read, then Peek and Read, continue from where ReadLine left off
            wstringstream           backing{L"x\r\nyz"};
            StreamReader<Character> r{MakeUnseekableText_ (backing), eDiscardUnread};
            EXPECT_EQ (r.ReadLine (), "x\r\n");
            EXPECT_EQ (r.Peek (), optional<Character>{Character{'y'}});
            EXPECT_EQ (r.ReadBlocking (), optional<Character>{Character{'y'}});
            EXPECT_EQ (r.ReadLine (), "z");
        }
    }
}

namespace {
    /*
     *  A NUL character is an ordinary character in text - not the end of it. ReadLine () and ReadLines () return it in
     *  their lines, where EOF is only the end of the stream.
     */
    void CheckNULIsOrdinaryCharacter_ (const wstring& text, const vector<wstring>& lines)
    {
        vector<Characters::String> expected;
        for (const wstring& l : lines) {
            expected.push_back (Characters::String{wstring_view{l}});
        }
        for (bool seekable : {true, false}) {
            wstringstream               backing{text};
            InputStream::Ptr<Character> in = InputStreamFromStdIStream::New<Character> (backing, seekable ? eSeekable : eNotSeekable);
            if (seekable) {
                for (const Characters::String& l : expected) {
                    ASSERT_EQ (in.ReadLine (), l);
                }
                EXPECT_TRUE (in.ReadLine ().empty ()); // empty iff EOF
                in.SeekBlocking (eFromStart, 0);
            }
            vector<Characters::String> got;
            for (const Characters::String& l : in.ReadLines ()) {
                got.push_back (l);
            }
            EXPECT_EQ (got, expected) << (seekable ? "seekable" : "unseekable");
        }
        {
            wstringstream           backing{text};
            StreamReader<Character> r{MakeUnseekableText_ (backing), eDiscardUnread};
            for (const Characters::String& l : expected) {
                ASSERT_EQ (r.ReadLine (), l);
            }
            EXPECT_TRUE (r.ReadLine ().empty ());
        }
    }
    GTEST_TEST (Foundation_Streams, InputStream_ReadLine_ReadLines_NULIsAnOrdinaryCharacter_)
    {
        Debug::TraceContextBumper ctx{"InputStream_ReadLine_ReadLines_NULIsAnOrdinaryCharacter_"};
        CheckNULIsOrdinaryCharacter_ (wstring{L"a\0b\nc", 5}, {wstring{L"a\0b\n", 4}, L"c"});
        CheckNULIsOrdinaryCharacter_ (wstring{L"\0x\n", 3}, {wstring{L"\0x\n", 3}});
        CheckNULIsOrdinaryCharacter_ (wstring{L"a\n\0\nb", 5}, {L"a\n", wstring{L"\0\n", 2}, L"b"});
        CheckNULIsOrdinaryCharacter_ (wstring{L"a\r\0b\r\n", 6}, {L"a\r", wstring{L"\0b\r\n", 4}}); // a NUL after a CR is put back, as any other character
        CheckNULIsOrdinaryCharacter_ (wstring{L"a\0", 2}, {wstring{L"a\0", 2}});                    // a NUL as the last character
        CheckNULIsOrdinaryCharacter_ (wstring{L"a\r", 2}, {L"a\r"});                                // EOF after a CR is not a character
    }
}

namespace {
    // what the ReadAll () tests read, over a seekable source and over one that cannot seek
    template <typename FUNCTION>
    void ForBytesSeekableAndNot_ (FUNCTION&& f)
    {
        f (StreamReader<byte>{MemoryStream::New<byte> (as_bytes (span{kABCs_, kABCsLen_})), eGiveBackUnread});
        f (StreamReader<byte>{MakeUnseekableBytes_ (as_bytes (span{kABCs_, kABCsLen_})), eDiscardUnread});
    }
    template <typename FUNCTION>
    void ForTextSeekableAndNot_ (FUNCTION&& f)
    {
        {
            wstringstream backing{L"abcdefghijklmnopqrstuvwxyz"};
            f (StreamReader<Character>{InputStreamFromStdIStream::New<Character> (backing), eGiveBackUnread});
        }
        {
            wstringstream backing{L"abcdefghijklmnopqrstuvwxyz"};
            f (StreamReader<Character>{MakeUnseekableText_ (backing), eDiscardUnread});
        }
    }
    GTEST_TEST (Foundation_Streams, StreamReader_ReadAll_String_)
    {
        Debug::TraceContextBumper ctx{"StreamReader_ReadAll_String_"};
        ForTextSeekableAndNot_ ([] (StreamReader<Character>&& r) { EXPECT_EQ (r.ReadAll (), "abcdefghijklmnopqrstuvwxyz"); });
        ForTextSeekableAndNot_ ([] (StreamReader<Character>&& r) {
            EXPECT_EQ (r.ReadAll (5), "abcde"); // upTo stops short of EOF, and a second call continues
            EXPECT_EQ (r.ReadAll (5), "fghij");
            EXPECT_EQ (r.ReadAll (100), "klmnopqrstuvwxyz");
            EXPECT_EQ (r.ReadAll (), ""); // at EOF
        });
    }
    GTEST_TEST (Foundation_Streams, StreamReader_ReadAll_BLOB_)
    {
        Debug::TraceContextBumper ctx{"StreamReader_ReadAll_BLOB_"};
        const Memory::BLOB        kAll = Memory::BLOB{as_bytes (span{kABCs_, kABCsLen_})};
        ForBytesSeekableAndNot_ ([&] (StreamReader<byte>&& r) { EXPECT_EQ (r.ReadAll (), kAll); });
        ForBytesSeekableAndNot_ ([&] (StreamReader<byte>&& r) {
            EXPECT_EQ (r.ReadAll (5), Memory::BLOB{as_bytes (span{"abcde", 5})}); // upTo stops short of EOF, and a second call continues
            EXPECT_EQ (r.ReadAll (5), Memory::BLOB{as_bytes (span{"fghij", 5})});
            EXPECT_EQ (r.ReadAll (100), Memory::BLOB{as_bytes (span{"klmnopqrstuvwxyz", 16})});
            EXPECT_TRUE (r.ReadAll ().empty ()); // at EOF
        });
    }
    GTEST_TEST (Foundation_Streams, StreamReader_ReadAll_Span_)
    {
        Debug::TraceContextBumper ctx{"StreamReader_ReadAll_Span_"};
        ForBytesSeekableAndNot_ ([] (StreamReader<byte>&& r) {
            byte       buf[10];
            span<byte> got = r.ReadAll (span{buf}); // a buffer the stream can fill
            EXPECT_EQ (got.size (), 10u);
            EXPECT_EQ (got.data (), buf);
            EXPECT_EQ (std::memcmp (buf, kABCs_, 10), 0);
            byte       rest[100];
            span<byte> got2 = r.ReadAll (span{rest}); // a buffer longer than what is left: a shorter subspan
            EXPECT_EQ (got2.size (), kABCsLen_ - 10);
            EXPECT_EQ (got2.data (), rest);
            EXPECT_EQ (std::memcmp (rest, kABCs_ + 10, kABCsLen_ - 10), 0);
            EXPECT_EQ (r.GetOffset (), kABCsLen_);
            EXPECT_TRUE (r.ReadAll (span{rest}).empty ()); // at EOF
        });
        ForTextSeekableAndNot_ ([] (StreamReader<Character>&& r) {
            Character buf[10];
            EXPECT_EQ (r.ReadAll (span{buf}).size (), 10u);
            EXPECT_EQ (buf[9], Character{'j'});
            Character       rest[100];
            span<Character> got = r.ReadAll (span{rest});
            EXPECT_EQ (got.size (), 16u);
            EXPECT_EQ (rest[15], Character{'z'});
        });
    }
}

namespace {
    // the lines ReadLine () returns from text, each with its terminator - a bare CR, a bare LF, or CRLF
    vector<Characters::String> SplitLines_ (const wstring& text)
    {
        vector<Characters::String> result;
        size_t                     start = 0;
        for (size_t i = 0; i < text.size (); ++i) {
            if (text[i] == L'\r' and i + 1 < text.size () and text[i + 1] == L'\n') {
                ++i; // CRLF is one terminator
            }
            if (text[i] == L'\n' or text[i] == L'\r') {
                result.push_back (Characters::String{text.substr (start, i + 1 - start)});
                start = i + 1;
            }
        }
        if (start < text.size ()) {
            result.push_back (Characters::String{text.substr (start)}); // a last line with no terminator
        }
        return result;
    }
    // about n characters of lines of many lengths, empty ones too, ending in LF, CR and CRLF in turn
    wstring MakeLines_ (size_t n)
    {
        const wchar_t* const kTerminators_[] = {L"\n", L"\r", L"\r\n"};
        wstring              result;
        for (size_t i = 0; result.size () < n; ++i) {
            result += wstring (i % 300, static_cast<wchar_t> (L'a' + i % 26)) + kTerminators_[i % 3];
        }
        return result;
    }
    // reads text a line at a time, over a seekable source and over one that cannot seek: each line SplitLines_ says, then EOF
    void CheckReadLine_ (const wstring& text)
    {
        const vector<Characters::String> lines = SplitLines_ (text);
        auto                             check = [&] (StreamReader<Character>&& r) {
            for (const Characters::String& l : lines) {
                ASSERT_EQ (r.ReadLine (), l);
            }
            EXPECT_TRUE (r.ReadLine ().empty ()); // empty iff EOF - and again
            EXPECT_TRUE (r.ReadLine ().empty ());
        };
        {
            wstringstream backing{text};
            check (StreamReader<Character>{InputStreamFromStdIStream::New<Character> (backing), eGiveBackUnread});
        }
        {
            wstringstream backing{text};
            check (StreamReader<Character>{MakeUnseekableText_ (backing), eDiscardUnread});
        }
    }

    GTEST_TEST (Foundation_Streams, StreamReader_ReadLine_LinesLongerThanACacheBlock_)
    {
        Debug::TraceContextBumper ctx{"StreamReader_ReadLine_LinesLongerThanACacheBlock_"};
        // a reader caches what it reads in blocks of some tens of thousands of characters, so each of these lines spans several
        constexpr size_t kLong_ = 200 * 1000;
        CheckReadLine_ (wstring (kLong_, L'a') + L"\n" + wstring (kLong_, L'b') + L"\r\n" + wstring (kLong_, L'c') + L"\r" + wstring (kLong_, L'd'));
    }
    GTEST_TEST (Foundation_Streams, StreamReader_ReadLine_TerminatorWhereTheCacheEnds_)
    {
        Debug::TraceContextBumper ctx{"StreamReader_ReadLine_TerminatorWhereTheCacheEnds_"};
        // a reader reads 8K characters at a time, into cache blocks of 64K (StreamReader's kDefaultReadBufferSize_ and
        // kMaxBufferedChunkSize_): so put each terminator where the first read ends, and where the first block does, and just
        // before and after them - a CRLF there has its CR as the last character cached, and its LF only after the cache is filled
        // again
        for (size_t cacheEnd : {size_t{8 * 1024}, size_t{64 * 1024}}) {
            for (size_t at = cacheEnd - 2; at <= cacheEnd + 1; ++at) {
                for (const wchar_t* terminatorThenMore : {L"\r\ny\n", L"\ry", L"\ny", L"\r\r\n"}) {
                    CheckReadLine_ (wstring (at, L'x') + terminatorThenMore);
                }
            }
        }
    }
    GTEST_TEST (Foundation_Streams, StreamReader_ReadLine_ManyLines_)
    {
        Debug::TraceContextBumper ctx{"StreamReader_ReadLine_ManyLines_"};
        // far more than a cache block of lines, then a last line with no terminator
        CheckReadLine_ (MakeLines_ (300 * 1000) + L"no terminator");
    }
    GTEST_TEST (Foundation_Streams, StreamReader_ReadLine_AfterASeekBack_)
    {
        Debug::TraceContextBumper ctx{"StreamReader_ReadLine_AfterASeekBack_"};
        // over a stream that cannot seek, a seek back this far is served from the look-back: blocks older than the two it reads into
        constexpr size_t                 kLookBack_ = 256 * 1024;
        const wstring                    text       = MakeLines_ (600 * 1000);
        const vector<Characters::String> lines      = SplitLines_ (text);
        auto                             check      = [&] (StreamReader<Character>&& r) {
            vector<SeekOffsetType> starts; // where each line starts
            for (const Characters::String& l : lines) {
                starts.push_back (r.GetOffset ());
                ASSERT_EQ (r.ReadLine (), l);
            }
            EXPECT_TRUE (r.ReadLine ().empty ());
            // back to the first line that starts within the look-back, and on from there to EOF again
            size_t first = static_cast<size_t> (
                find_if (starts.begin (), starts.end (), [&] (SeekOffsetType s) { return s >= text.size () - kLookBack_; }) - starts.begin ());
            ASSERT_LT (first, lines.size ());
            EXPECT_EQ (r.SeekBlocking (starts[first]), starts[first]);
            for (size_t i = first; i < lines.size (); ++i) {
                ASSERT_EQ (r.ReadLine (), lines[i]);
            }
            EXPECT_TRUE (r.ReadLine ().empty ());
        };
        {
            wstringstream backing{text};
            check (StreamReader<Character>{InputStreamFromStdIStream::New<Character> (backing), eGiveBackUnread});
        }
        {
            wstringstream backing{text};
            check (StreamReader<Character>{MakeUnseekableText_ (backing), eDiscardUnread, {.fLookBack = kLookBack_}});
        }
    }
    GTEST_TEST (Foundation_Streams, StreamReader_ReadBlocking_UpToSentinel_)
    {
        Debug::TraceContextBumper ctx{"StreamReader_ReadBlocking_UpToSentinel_"};
        // fields of many lengths, separated by '&': one far longer than a cache block, a '&' as the last element of the reader's
        // first read (8K, StreamReader's kDefaultReadBufferSize_) and one as the first of its second - and a last field with no '&'
        vector<vector<byte>> fields;
        for (size_t n : {size_t{8 * 1024 - 1}, size_t{0}, size_t{200 * 1000}, size_t{1}, size_t{64 * 1024}, size_t{3}}) {
            vector<byte> f (n);
            for (size_t i = 0; i < n; ++i) {
                f[i] = static_cast<byte> ('a' + i % 26);
            }
            fields.push_back (f);
        }
        vector<byte> data;
        for (size_t i = 0; i < fields.size (); ++i) {
            data.insert (data.end (), fields[i].begin (), fields[i].end ());
            if (i + 1 < fields.size ()) {
                data.push_back (byte{'&'});
            }
        }
        auto check = [&] (StreamReader<byte>&& r) {
            for (size_t i = 0; i < fields.size (); ++i) {
                Memory::InlineBuffer<byte> buf;
                span<byte>                 got = r.ReadBlocking (&buf, byte{'&'});
                ASSERT_TRUE (std::equal (got.begin (), got.end (), fields[i].begin (), fields[i].end ()));
                EXPECT_EQ (buf.size (), got.size () + (i + 1 < fields.size () ? 1 : 0)); // the buffer holds the sentinel too
            }
            Memory::InlineBuffer<byte> buf;
            EXPECT_TRUE (r.ReadBlocking (&buf, byte{'&'}).empty ()); // at EOF
        };
        check (StreamReader<byte>{MemoryStream::New<byte> (span<const byte>{data}), eGiveBackUnread});
        check (StreamReader<byte>{MakeUnseekableBytes_ (span<const byte>{data}), eDiscardUnread});
    }
}

namespace {
    // bytes 0, 1, ... 250, 0, 1, ...: what is at an offset says where it came from
    vector<byte> MakeCountingBytes_ (size_t n)
    {
        vector<byte> data (n);
        for (size_t i = 0; i < n; ++i) {
            data[i] = static_cast<byte> (i % 251);
        }
        return data;
    }
    // reads exactly into.size () elements (a read can return fewer than asked); false if the stream ends first
    template <typename READER>
    bool ReadExactly_ (READER& r, span<byte> into)
    {
        for (size_t got = 0; got < into.size ();) {
            size_t n = r.ReadBlocking (into.subspan (got)).size ();
            if (n == 0) {
                return false;
            }
            got += n;
        }
        return true;
    }

    GTEST_TEST (Foundation_Streams, StreamReader_Unseekable_SeekPastTheEndOfALongStream_ReadsOnFromWhereItWas_)
    {
        Debug::TraceContextBumper ctx{"StreamReader_Unseekable_SeekPastTheEndOfALongStream_ReadsOnFromWhereItWas_"};
        // the seek reads the whole stream on the way to its end - far more than the reader keeps behind its offset
        const vector<byte> data = MakeCountingBytes_ (1000 * 1000);
        StreamReader<byte> r{MakeUnseekableBytes_ (span<const byte>{data}), eDiscardUnread};
        byte               ten[10];
        ASSERT_TRUE (ReadExactly_ (r, span{ten}));
        EXPECT_THROW ((void)r.SeekBlocking (data.size () + 1), range_error);
        EXPECT_EQ (r.GetOffset (), 10u);
        vector<byte> rest (data.size () - 10);
        ASSERT_TRUE (ReadExactly_ (r, span{rest}));
        EXPECT_EQ (std::memcmp (rest.data (), data.data () + 10, rest.size ()), 0);
        EXPECT_FALSE (r.ReadBlocking ().has_value ());
    }
    GTEST_TEST (Foundation_Streams, StreamReader_Unseekable_SeekNonBlockingForward_ThatWouldBlock_ReadsOnFromWhereItWasAndRetries_)
    {
        Debug::TraceContextBumper ctx{"StreamReader_Unseekable_SeekNonBlockingForward_ThatWouldBlock_ReadsOnFromWhereItWasAndRetries_"};
        const vector<byte>        data = MakeCountingBytes_ (400 * 1000);
        auto                      pipe = SharedMemoryStream::New<byte> (SharedMemoryStream::Options{.fSeekable = false});
        StreamReader<byte>        r{pipe, eDiscardUnread};
        pipe.Write (span<const byte>{data}.first (250 * 1000));
        byte five[5];
        ASSERT_TRUE (ReadExactly_ (r, span{five}));
        // it reads all the pipe has - far more than the reader keeps behind its offset - and would wait for the rest
        EXPECT_FALSE (r.SeekNonBlocking (300 * 1000).has_value ());
        EXPECT_EQ (r.GetOffset (), 5u);
        ASSERT_TRUE (ReadExactly_ (r, span{five}));
        EXPECT_EQ (std::memcmp (five, data.data () + 5, 5), 0);
        // and once the rest arrives, the retry gets there
        pipe.Write (span<const byte>{data}.subspan (250 * 1000));
        auto s = r.SeekNonBlocking (300 * 1000);
        ASSERT_TRUE (s.has_value ());
        EXPECT_EQ (*s, 300 * 1000u);
        EXPECT_EQ (r.ReadBlocking (), optional<byte>{data[300 * 1000]});
    }
    GTEST_TEST (Foundation_Streams, StreamReader_Unseekable_SeekBeforeWhereItStarted_ThrowsRangeError_)
    {
        Debug::TraceContextBumper ctx{"StreamReader_Unseekable_SeekBeforeWhereItStarted_ThrowsRangeError_"};
        InputStream::Ptr<byte>    source = MakeUnseekableBytes_ (as_bytes (span{kABCs_, kABCsLen_}));
        byte                      head[5];
        ASSERT_TRUE (ReadExactly_ (source, span{head}));
        StreamReader<byte> r{source, eDiscardUnread};
        EXPECT_EQ (r.GetOffset (), 5u);
        EXPECT_EQ (r.ReadBlocking (), optional<byte>{byte{'f'}});
        EXPECT_THROW ((void)r.SeekBlocking (4), range_error);
        EXPECT_THROW ((void)r.SeekBlocking (eFromCurrent, -2), range_error);
        EXPECT_EQ (r.GetOffset (), 6u);
        EXPECT_EQ (r.SeekBlocking (5), 5u); // where it started
        EXPECT_EQ (r.ReadBlocking (), optional<byte>{byte{'f'}});
    }
    GTEST_TEST (Foundation_Streams, StreamReader_Unseekable_SeekFromEnd_ReadsOnToTheEnd_)
    {
        Debug::TraceContextBumper ctx{"StreamReader_Unseekable_SeekFromEnd_ReadsOnToTheEnd_"};
        auto                      pipe = SharedMemoryStream::New<byte> (SharedMemoryStream::Options{.fSeekable = false});
        StreamReader<byte>        r{pipe, eDiscardUnread};
        pipe.Write (as_bytes (span{kABCs_, kABCsLen_}));
        EXPECT_FALSE (r.SeekNonBlocking (eFromEnd, -3).has_value ()); // its end is not known until the pipe ends
        EXPECT_EQ (r.GetOffset (), 0u);
        pipe.CloseWrite ();
        EXPECT_EQ (r.SeekBlocking (eFromEnd, -3), kABCsLen_ - 3);
        EXPECT_EQ (r.ReadBlocking (), optional<byte>{byte{'x'}});
        EXPECT_THROW ((void)r.SeekBlocking (eFromEnd, 1), range_error);
        EXPECT_EQ (r.SeekBlocking (0), 0u); // what it read on the way is kept
        EXPECT_EQ (r.ReadBlocking (), optional<byte>{byte{'a'}});
    }
    GTEST_TEST (Foundation_Streams, StreamReader_Unseekable_SeekFromEnd_KnownLength_)
    {
        Debug::TraceContextBumper ctx{"StreamReader_Unseekable_SeekFromEnd_KnownLength_"};
        StreamReader<byte>        r{MakeUnseekableBytes_ (as_bytes (span{kABCs_, kABCsLen_})), eDiscardUnread};
        EXPECT_EQ (r.SeekBlocking (eFromEnd, -3), kABCsLen_ - 3);
        EXPECT_EQ (r.ReadBlocking (), optional<byte>{byte{'x'}});
        EXPECT_THROW ((void)r.SeekBlocking (eFromEnd, -static_cast<SignedSeekOffsetType> (kABCsLen_) - 1), range_error);
        EXPECT_EQ (r.GetOffset (), kABCsLen_ - 2);
    }
    GTEST_TEST (Foundation_Streams, StreamReader_Unseekable_LookBack_SeekBackThatFarIsServedAfterReadingFarMore_)
    {
        Debug::TraceContextBumper ctx{"StreamReader_Unseekable_LookBack_SeekBackThatFarIsServedAfterReadingFarMore_"};
        // a look-back longer than the reader's blocks, so what it keeps spans several
        constexpr size_t   kLookBack_ = 150 * 1000;
        const vector<byte> data       = MakeCountingBytes_ (2 * 1000 * 1000);
        StreamReader<byte> r{MakeUnseekableBytes_ (span<const byte>{data}), eDiscardUnread, {.fLookBack = kLookBack_}};
        vector<byte>       buf (7919); // reads that do not line up with the reader's blocks
        vector<byte>       back (kLookBack_);
        size_t             nextCheck = 300 * 1000;
        while (r.GetOffset () < data.size ()) {
            size_t n = r.ReadBlocking (span{buf}).size ();
            ASSERT_GT (n, 0u);
            ASSERT_EQ (std::memcmp (buf.data (), data.data () + static_cast<size_t> (r.GetOffset ()) - n, n), 0);
            if (r.GetOffset () >= nextCheck) {
                // all the way back - twice, the second from partway, still that far from the farthest point read - and on again
                size_t farthest = static_cast<size_t> (r.GetOffset ());
                ASSERT_EQ (r.SeekBlocking (farthest - kLookBack_), farthest - kLookBack_);
                ASSERT_TRUE (ReadExactly_ (r, span{back}.first (kLookBack_ / 2)));
                ASSERT_EQ (r.SeekBlocking (farthest - kLookBack_), farthest - kLookBack_);
                ASSERT_TRUE (ReadExactly_ (r, span{back}));
                ASSERT_EQ (std::memcmp (back.data (), data.data () + farthest - kLookBack_, kLookBack_), 0);
                ASSERT_EQ (r.GetOffset (), farthest);
                nextCheck += 300 * 1000;
            }
        }
        EXPECT_EQ (r.GetOffset (), data.size ());
        EXPECT_FALSE (r.ReadBlocking ().has_value ());
    }
    GTEST_TEST (Foundation_Streams, StreamReader_Unseekable_LookBackNullopt_KeepsAll_)
    {
        Debug::TraceContextBumper ctx{"StreamReader_Unseekable_LookBackNullopt_KeepsAll_"};
        const vector<byte>        data = MakeCountingBytes_ (1000 * 1000);
        StreamReader<byte>        r{MakeUnseekableBytes_ (span<const byte>{data}), eDiscardUnread, {.fLookBack = nullopt}};
        vector<byte>              all (data.size ());
        ASSERT_TRUE (ReadExactly_ (r, span{all}));
        EXPECT_FALSE (r.ReadBlocking ().has_value ());
        EXPECT_EQ (r.SeekBlocking (0), 0u);
        ASSERT_TRUE (ReadExactly_ (r, span{all}));
        EXPECT_EQ (all, data);
    }
    GTEST_TEST (Foundation_Streams, ToSeekableInputStream_LookBack_OverUnseekable_ReadInOddChunksAcrossSeveralBlocks_)
    {
        Debug::TraceContextBumper ctx{"ToSeekableInputStream_LookBack_OverUnseekable_ReadInOddChunksAcrossSeveralBlocks_"};
        constexpr size_t          kLookBack_ = 100 * 1000;
        const vector<byte>        data       = MakeCountingBytes_ (1500 * 1000);
        InputStream::Ptr<byte> s = ToSeekableInputStream::New<byte> (MakeUnseekableBytes_ (span<const byte>{data}), {.fLookBack = kLookBack_});
        EXPECT_TRUE (s.IsSeekable ());
        const size_t kChunks_[] = {1, 4093, 65537, 3, 7919};
        vector<byte> buf (65537);
        for (size_t i = 0; s.GetOffset () < data.size (); ++i) {
            span<byte> got = s.ReadBlocking (span{buf}.first (kChunks_[i % size (kChunks_)]));
            ASSERT_FALSE (got.empty ());
            ASSERT_EQ (std::memcmp (got.data (), data.data () + static_cast<size_t> (s.GetOffset ()) - got.size (), got.size ()), 0);
            if (i % 7 == 6) {
                // back as far as the look-back reaches, and on again
                size_t farthest = static_cast<size_t> (s.GetOffset ());
                size_t target   = farthest > kLookBack_ ? farthest - kLookBack_ : 0;
                ASSERT_EQ (s.SeekBlocking (target), target);
                vector<byte> again (farthest - target);
                ASSERT_TRUE (ReadExactly_ (s, span{again}));
                ASSERT_EQ (std::memcmp (again.data (), data.data () + target, again.size ()), 0);
            }
        }
        EXPECT_EQ (s.GetOffset (), data.size ());
        EXPECT_TRUE (s.ReadBlocking (span{buf}).empty ());
    }
    GTEST_TEST (Foundation_Streams, ToSeekableInputStream_LookBack_SeekFromEnd_)
    {
        Debug::TraceContextBumper ctx{"ToSeekableInputStream_LookBack_SeekFromEnd_"};
        constexpr size_t          kLookBack_ = 1000;
        const vector<byte>        data       = MakeCountingBytes_ (300 * 1000);
        auto                      check      = [&] (const InputStream::Ptr<byte>& source) {
            InputStream::Ptr<byte> s = ToSeekableInputStream::New<byte> (source, {.fLookBack = kLookBack_});
            byte                   ten[10];
            ASSERT_TRUE (ReadExactly_ (s, span{ten}));
            EXPECT_EQ (s.SeekBlocking (eFromEnd, -100), data.size () - 100);
            byte last[100];
            ASSERT_TRUE (ReadExactly_ (s, span{last}));
            EXPECT_EQ (std::memcmp (last, data.data () + data.size () - 100, 100), 0);
            EXPECT_TRUE (s.ReadBlocking (span{ten}).empty ());
            // back as far as the look-back reaches from there
            EXPECT_EQ (s.SeekBlocking (eFromEnd, -static_cast<SignedSeekOffsetType> (kLookBack_)), data.size () - kLookBack_);
            vector<byte> tail (kLookBack_);
            ASSERT_TRUE (ReadExactly_ (s, span{tail}));
            EXPECT_EQ (std::memcmp (tail.data (), data.data () + data.size () - kLookBack_, kLookBack_), 0);
            EXPECT_THROW ((void)s.SeekBlocking (eFromEnd, 1), range_error);
        };
        // its length known
        check (MakeUnseekableBytes_ (span<const byte>{data}));
        // not known: read to the end to find it
        auto pipe = SharedMemoryStream::New<byte> (SharedMemoryStream::Options{.fSeekable = false});
        pipe.Write (span<const byte>{data});
        pipe.CloseWrite ();
        check (pipe);
    }
    GTEST_TEST (Foundation_Streams, BufferedInputStream_SeekableOverUnSeekable_LookBack_SeekNonBlocking_)
    {
        Debug::TraceContextBumper ctx{"BufferedInputStream_SeekableOverUnSeekable_LookBack_SeekNonBlocking_"};
        CheckSeekNonBlockingOverUnSeekablePipe_ (
            [] (const InputStream::Ptr<byte>& pipe) { return BufferedInputStream::New<byte> (pipe, eSeekable, {.fLookBack = 16}); });
    }
    GTEST_TEST (Foundation_Streams, BufferedInputStream_InternallySynchronized_LookBack_)
    {
        Debug::TraceContextBumper ctx{"BufferedInputStream_InternallySynchronized_LookBack_"};
        InputStream::Ptr<byte>    s = BufferedInputStream::New<byte> (
            Execution::eInternallySynchronized, MakeUnseekableBytes_ (as_bytes (span{kABCs_, kABCsLen_})), eSeekable, {.fLookBack = 4});
        EXPECT_TRUE (s.IsSeekable ());
        byte ten[10];
        ASSERT_TRUE (ReadExactly_ (s, span{ten}));
        EXPECT_EQ (s.SeekBlocking (eFromCurrent, -4), 6u);
        EXPECT_EQ (s.ReadBlocking (), optional<byte>{byte{'g'}});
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
