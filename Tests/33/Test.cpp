/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
//  TEST    Foundation::Cryptography
#include "Stroika/Foundation/StroikaPreComp.h"

#include <iostream>

#if qStroika_HasComponent_OpenSSL
#include <openssl/pem.h>
#include <openssl/ssl.h>
#include <openssl/x509.h>
#endif

#if qStroika_Platform_Windows
#include <windows.h>
#if qStroika_HasComponent_ATLMFC
#include <atlenc.h>
#endif
#endif

#include "Stroika/Foundation/Characters/Format.h"
#include "Stroika/Foundation/Characters/ToString.h"
#include "Stroika/Foundation/Common/Endian.h"
#include "Stroika/Foundation/Common/GUID.h"
#include "Stroika/Foundation/Containers/Common.h"
#include "Stroika/Foundation/Containers/MultiSet.h"
#include "Stroika/Foundation/Cryptography/Digest/Algorithm/CRC32.h"
#include "Stroika/Foundation/Cryptography/Digest/Algorithm/Jenkins.h"
#include "Stroika/Foundation/Cryptography/Digest/Algorithm/MD5.h"
#include "Stroika/Foundation/Cryptography/Digest/Algorithm/SuperFastHash.h"
#include "Stroika/Foundation/Cryptography/Digest/Hash.h"
#include "Stroika/Foundation/Cryptography/Encoding/Algorithm/AES.h"
#include "Stroika/Foundation/Cryptography/Encoding/Algorithm/Base64.h"
#include "Stroika/Foundation/Cryptography/Encoding/Algorithm/Hex.h"
#include "Stroika/Foundation/Cryptography/Encoding/Algorithm/RC4.h"
#include "Stroika/Foundation/Cryptography/Encoding/OpenSSLCryptoStream.h"
#include "Stroika/Foundation/Cryptography/Format.h"
#include "Stroika/Foundation/Cryptography/PKI/Certificate.h"
#include "Stroika/Foundation/Cryptography/PKI/PEMFile.h"
#include "Stroika/Foundation/Cryptography/Providers/OpenSSL/LibraryContext.h"
#include "Stroika/Foundation/Cryptography/SSL/SocketStream.h"
#include "Stroika/Foundation/DataExchange/BadFormatException.h"
#include "Stroika/Foundation/Debug/Assertions.h"
#include "Stroika/Foundation/Debug/Visualizations.h"
#include "Stroika/Foundation/Execution/Module.h"
#include "Stroika/Foundation/Execution/ProcessRunner.h"
#include "Stroika/Foundation/Execution/Sleep.h"
#include "Stroika/Foundation/Execution/Thread.h"
#include "Stroika/Foundation/Execution/WaitableEvent.h"
#include "Stroika/Foundation/IO/FileSystem/FileInputStream.h"
#include "Stroika/Foundation/IO/FileSystem/TemporaryFile.h"
#include "Stroika/Foundation/IO/Network/InternetAddress.h"
#include "Stroika/Foundation/IO/Network/SocketStream.h"
#include "Stroika/Foundation/Memory/BLOB.h"
#include "Stroika/Foundation/Memory/Optional.h"
#include "Stroika/Foundation/Memory/StackBuffer.h"
#include "Stroika/Foundation/Streams/BinaryToText.h"
#include "Stroika/Foundation/Streams/ExternallyOwnedSpanInputStream.h"
#include "Stroika/Foundation/Streams/MemoryStream.h"
#include "Stroika/Foundation/Streams/TextToBinary.h"
#include "Stroika/Foundation/Streams/iostream/SerializeItemToBLOB.h"

#include "Stroika/Frameworks/Test/TestHarness.h"

using std::byte;

using namespace Stroika::Foundation;
using namespace Stroika::Foundation::Characters;
using namespace Stroika::Foundation::Containers;
using namespace Stroika::Foundation::Common;
using namespace Stroika::Foundation::Cryptography;
using namespace Stroika::Foundation::Cryptography::Providers;
using namespace Stroika::Foundation::Streams;

using namespace Stroika::Frameworks;

using Common::GUID;
using Memory::BLOB;

// Set to 1 to turn on aggressive noisy DbgTrace in this module
#define USE_NOISY_TRACE_IN_THIS_MODULE_ 0

#if qStroika_HasComponent_googletest
namespace {
    uint32_t ToLE_ (uint32_t n)
    {
        return EndianConverter<uint32_t> (n, GetEndianness (), Endian::eLittle);
    }
}

namespace {
    namespace Base64Test {

#if qStroika_Platform_Windows && qStroika_HasComponent_ATLMFC
        using Encoding::Algorithm::LineBreak;
        vector<byte> DecodeBase64_ATL_ (const string& s)
        {
            int                       dataSize1 = ATL::Base64DecodeGetRequiredLength (static_cast<int> (s.length ()));
            Memory::StackBuffer<byte> buf1{static_cast<size_t> (dataSize1)};
            if (ATL::Base64Decode (s.c_str (), static_cast<int> (s.length ()), reinterpret_cast<BYTE*> (buf1.begin ()), &dataSize1)) {
                return vector<byte>{buf1.begin (), buf1.begin () + dataSize1};
            }
            return vector<byte>{};
        }
        string EncodeBase64_ATL_ (const vector<byte>& b, LineBreak lb)
        {
            size_t totalSize = b.size ();
            if (totalSize != 0) {
                Memory::StackBuffer<char> relBuf{0};
                int                       relEncodedSize = ATL::Base64EncodeGetRequiredLength (static_cast<int> (totalSize));
                relBuf.GrowToSize (relEncodedSize);
                EXPECT_TRUE (ATL::Base64Encode (reinterpret_cast<const BYTE*> (Containers::Start (b)), static_cast<int> (totalSize),
                                                relBuf.data (), &relEncodedSize));
                relBuf[relEncodedSize] = '\0';
                if (lb == LineBreak::eCRLF_LB) {
                    return static_cast<const char*> (relBuf);
                }
                else {
                    EXPECT_EQ (lb, LineBreak::eLF_LB);
                    string result;
                    result.reserve (relEncodedSize);
                    for (int i = 0; i < relEncodedSize; ++i) {
                        if (relBuf[i] == '\r') {
                            result.push_back ('\n');
                            ++i; // skip LF
                        }
                        else {
                            result.push_back (relBuf[i]);
                        }
                    }
                    return result;
                }
            }
            return string{};
        }
#endif

        inline void VERIFY_ATL_ENCODEBASE64_ ([[maybe_unused]] const vector<byte>& bytes)
        {
            using namespace Encoding::Algorithm;
#if qStroika_Platform_Windows && qStroika_HasComponent_ATLMFC
            EXPECT_EQ (Base64::Encode (ExternallyOwnedSpanInputStream::New<byte> (span{bytes}),
                                       (Base64::Options{.fLineBreak = Base64::LineBreak::eCRLF_LB})),
                       EncodeBase64_ATL_ (bytes, Base64::LineBreak::eCRLF_LB));
            EXPECT_EQ (Base64::Encode (ExternallyOwnedSpanInputStream::New<byte> (span{bytes}),
                                       (Base64::Options{.fLineBreak = Base64::LineBreak::eLF_LB})),
                       EncodeBase64_ATL_ (bytes, Base64::LineBreak::eLF_LB));
#endif
        }
        inline void VERIFY_ATL_DECODE_ ()
        {
#if qStroika_Platform_Windows
#else
#endif
        }

        void VERIFY_ENCODE_DECODE_BASE64_IDEMPOTENT_ (const vector<byte>& bytes)
        {
            EXPECT_EQ (Encoding::Algorithm::Base64::Decode (Encoding::Algorithm::Base64::Encode (ExternallyOwnedSpanInputStream::New<byte> (span{bytes}))),
                       bytes);
        }

        void DO_ONE_REGTEST_BASE64_ (const string& base64EncodedString, const vector<byte>& originalUnEncodedBytes)
        {
            EXPECT_TRUE (Encoding::Algorithm::Base64::Encode (ExternallyOwnedSpanInputStream::New<byte> (span{originalUnEncodedBytes})) == base64EncodedString);
            EXPECT_TRUE (Encoding::Algorithm ::Base64::Decode (base64EncodedString) == originalUnEncodedBytes);
            {
                // eNone_LB: the same, on one line - and read back
                using namespace Encoding::Algorithm;
                string oneLine = base64EncodedString;
                erase_if (oneLine, [] (char c) { return c == '\r' or c == '\n'; });
                EXPECT_EQ (Base64::Encode (ExternallyOwnedSpanInputStream::New<byte> (span{originalUnEncodedBytes}),
                                           Base64::Options{.fLineBreak = Base64::LineBreak::eNone_LB}),
                           oneLine);
                EXPECT_TRUE (Base64::Decode (oneLine) == originalUnEncodedBytes);
            }
            VERIFY_ATL_ENCODEBASE64_ (originalUnEncodedBytes);
            VERIFY_ENCODE_DECODE_BASE64_IDEMPOTENT_ (originalUnEncodedBytes);
        }
    }
}

GTEST_TEST (Foundation_Cryptography, Base64Test)
{
    Debug::TraceContextBumper ctx{"::Base64Test"};
    using namespace Base64Test;

    {
        const char kSrc[]        = "This is a good test\r\n"
                                   "We eat wiggly worms.\r\n"
                                   "\r\n"
                                   "That is a very good thing.****^^^#$#AS\r\n";
        const char kEncodedVal[] = "VGhpcyBpcyBhIGdvb2QgdGVzdA0KV2UgZWF0IHdpZ2dseSB3b3Jtcy4NCg0KVGhhdCBpcyBhIHZl\r\ncnkgZ29vZCB0aGl"
                                   "uZy4qKioqXl5eIyQjQVMNCg==";
        DO_ONE_REGTEST_BASE64_ (kEncodedVal, vector<byte>{(const byte*)kSrc, (const byte*)kSrc + ::strlen (kSrc)});
    }

    {
        const char kSrc[] =
            "{\\rtf1 \\ansi {\\fonttbl {\\f0 \\fnil \\fcharset163 Times New Roman;}}{\\colortbl \\red0\\green0\\blue0;}\r\n"
            "{\\*\\listtable{\\list \\listtemplateid12382 {\\listlevel \\levelnfc23 \\leveljc0 \\levelfollow0 \\levelstartat1 "
            "\\levelindent0 {\\leveltext \\levelnfc23 \\leveltemplateid17421 \\'01\\u8226  ?;}\\f0 \\fi-360 \\li720 \\jclisttab "
            "\\tx720 }\\listid292 }}\r\n"
            "{\\*\\listoverridetable{\\listoverride \\listid292 \\listoverridecount0 \\ls1 }}\r\n"
            "{\\*\\generator Sophist Solutions, Inc. Led RTF IO Engine - 3.1b2x;}\\pard \\plain \\f0 \\fs24 \\cf0 Had hay fever "
            "today. Not terrible, but several times. And I think a bit yesterda\r\n"
            "y.}";
        const char kEncodedVal[] = "e1xydGYxIFxhbnNpIHtcZm9udHRibCB7XGYwIFxmbmlsIFxmY2hhcnNldDE2MyBUaW1lcyBOZXcg\r\n"
                                   "Um9tYW47fX17XGNvbG9ydGJsIFxyZWQwXGdyZWVuMFxibHVlMDt9DQp7XCpcbGlzdHRhYmxle1xs\r\n"
                                   "aXN0IFxsaXN0dGVtcGxhdGVpZDEyMzgyIHtcbGlzdGxldmVsIFxsZXZlbG5mYzIzIFxsZXZlbGpj\r\n"
                                   "MCBcbGV2ZWxmb2xsb3cwIFxsZXZlbHN0YXJ0YXQxIFxsZXZlbGluZGVudDAge1xsZXZlbHRleHQg\r\n"
                                   "XGxldmVsbmZjMjMgXGxldmVsdGVtcGxhdGVpZDE3NDIxIFwnMDFcdTgyMjYgID87fVxmMCBcZmkt\r\n"
                                   "MzYwIFxsaTcyMCBcamNsaXN0dGFiIFx0eDcyMCB9XGxpc3RpZDI5MiB9fQ0Ke1wqXGxpc3RvdmVy\r\n"
                                   "cmlkZXRhYmxle1xsaXN0b3ZlcnJpZGUgXGxpc3RpZDI5MiBcbGlzdG92ZXJyaWRlY291bnQwIFxs\r\n"
                                   "czEgfX0NCntcKlxnZW5lcmF0b3IgU29waGlzdCBTb2x1dGlvbnMsIEluYy4gTGVkIFJURiBJTyBF\r\n"
                                   "bmdpbmUgLSAzLjFiMng7fVxwYXJkIFxwbGFpbiBcZjAgXGZzMjQgXGNmMCBIYWQgaGF5IGZldmVy\r\n"
                                   "IHRvZGF5LiBOb3QgdGVycmlibGUsIGJ1dCBzZXZlcmFsIHRpbWVzLiBBbmQgSSB0aGluayBhIGJp\r\n"
                                   "dCB5ZXN0ZXJkYQ0KeS59";
        DO_ONE_REGTEST_BASE64_ (kEncodedVal, vector<byte> ((const byte*)kSrc, (const byte*)kSrc + ::strlen (kSrc)));
    }

    {
        const char kSrc[]        = "()'asdf***Adasdf a";
        const char kEncodedVal[] = "KCknYXNkZioqKkFkYXNkZiBh";
        DO_ONE_REGTEST_BASE64_ (kEncodedVal, vector<byte>{(const byte*)kSrc, (const byte*)kSrc + ::strlen (kSrc)});
    }
}

namespace {
    /*
     *  Hex (base16): RFC 4648's test vectors (section 10) - written in lower case, read in either - spaces between bytes, what is
     *  not hex refused, every byte there and back; and BLOB's AsHex and FromHex, which forward to it.
     */
    GTEST_TEST (Foundation_Cryptography, Hex_)
    {
        Debug::TraceContextBumper ctx{"Hex_"};
        using namespace Encoding::Algorithm;
        auto bytesOf = [] (string_view s) { return BLOB{as_bytes (span<const char>{s})}; };
        for (auto [text, hex] : initializer_list<pair<string_view, string_view>>{
                 {""sv, ""sv}, {"f"sv, "66"sv}, {"fo"sv, "666f"sv}, {"foo"sv, "666f6f"sv}, {"foobar"sv, "666f6f626172"sv}}) {
            EXPECT_EQ (Hex::Encode (bytesOf (text)), hex);
            EXPECT_EQ (Hex::Decode (hex), bytesOf (text));
        }
        EXPECT_EQ (Hex::Decode ("666F6F626172"sv), bytesOf ("foobar"sv)); // as the RFC writes it
        EXPECT_EQ (Hex::Decode ("66 6f 6f"sv), bytesOf ("foo"sv));
        EXPECT_EQ (Hex::Decode (String{"666f6f"sv}), bytesOf ("foo"sv));
        EXPECT_THROW (Hex::Decode ("666"sv), DataExchange::BadFormatException); // a byte's second digit missing
        EXPECT_THROW (Hex::Decode ("6g"sv), DataExchange::BadFormatException);
        vector<byte> all;
        for (unsigned int i = 0; i < 256; ++i) {
            all.push_back (static_cast<byte> (i));
        }
        EXPECT_EQ (Hex::Decode (Hex::Encode (BLOB{all})), BLOB{all});
        // BLOB's, forwarding to it
        const BLOB foobar = bytesOf ("foobar"sv);
        EXPECT_EQ (foobar.AsHex (), "666f6f626172"sv);
        EXPECT_EQ (foobar.AsHex (2), "666f"sv); // just the first 2 bytes
        EXPECT_EQ (BLOB::FromHex ("666F6F626172"), foobar);
    }
}

namespace {
    GTEST_TEST (Foundation_Cryptography, MD5Test)
    {
        Debug::TraceContextBumper ctx{"MD5Test::DoRegressionTests_"};

        // really this is a test of high level tools used in orig Cryptography::MD5 module, but these are really
        // generic utilities...
        using DIGESTER_ = Digest::Digester<Digest::Algorithm::MD5>;
        {
            const char kSrc[]        = "This is a very good test of a very good test";
            const char kEncodedVal[] = "08c8888b86d6300ade93a10095a9083a";
            EXPECT_EQ (Cryptography::Format<string> (Digest::ComputeDigest<Digest::Algorithm::MD5> ((const byte*)kSrc, (const byte*)kSrc + ::strlen (kSrc))),
                       kEncodedVal);
        }
        {
            int    tmp = 3;
            string digestStr =
                Cryptography::Format<string> (Digest::ComputeDigest<Digest::Algorithm::MD5> (Streams::iostream::SerializeItemToBLOB (tmp)));
            EXPECT_EQ (digestStr, "eccbc87e4b5ce2fe28308fd9f2a7baf3");
        }
        {
            int tmp = 3;
            EXPECT_EQ ((Digest::Hash<int, DIGESTER_, string>{}(tmp)), "edcfae989540fd42e4b8556d5b723bb6");
        }
    }
}

namespace {
    GTEST_TEST (Foundation_Cryptography, HashMisc)
    {
        Debug::TraceContextBumper ctx{"HashMisc::DoRegressionTests_"};
        using namespace Cryptography::Digest;

        using namespace Characters;
        {
            EXPECT_TRUE ((Hash<String>{}("x") != Hash<String>{}("y"))); // practically this should never fail if not absolutely required
            EXPECT_TRUE ((Hash<String>{"somesalt"}("x") != Hash<String>{}("x")));
            EXPECT_TRUE ((Hash<String>{"somesalt"}("x") == Hash<String>{"somesalt"}("x")));

            EXPECT_TRUE ((Hash<String, DefaultHashDigester, DefaultHashDigester::ReturnType>{}("x") == Hash<String>{}("x")));
            struct altStringSerializer {
                auto operator() (String s)
                {
                    wstring ws = s.As<wstring> ();
                    return s.empty () ? BLOB{} : BLOB{(const byte*)ws.c_str (), (const byte*)ws.c_str () + 1};
                };
            };
            //constexpr auto altStringSerializer = [] (const String& s) { return s.empty () ? BLOB{} : BLOB ((const byte*)s.c_str (), (const byte*)s.c_str () + 1); };
            EXPECT_TRUE ((Hash<String, DefaultHashDigester, DefaultHashDigester::ReturnType, altStringSerializer>{}("xxx") != Hash<String>{}("xxx")));
            EXPECT_TRUE ((Hash<String, DefaultHashDigester, DefaultHashDigester::ReturnType, altStringSerializer>{}("x1") ==
                          Hash<String, DefaultHashDigester, DefaultHashDigester::ReturnType, altStringSerializer>{}("x2")));
        }
        {
            auto ec1{make_error_code (std::errc::already_connected)};
            auto ec2{make_error_code (std::errc::directory_not_empty)};
            auto hasher = Hash<error_code, SystemHashDigester<error_code>>{};
            VerifyTestResultWarning (hasher (ec1) != hasher (ec2));
            EXPECT_TRUE ((hasher (ec1) == hash<error_code>{}(ec1)));
            EXPECT_TRUE ((hasher (ec2) == hash<error_code>{}(ec2)));
        }
        {
            using namespace IO::Network;
            auto hasher = Hash<InternetAddress>{};
            VerifyTestResultWarning ((hasher (InternetAddress{"192.168.243.3"}) != hasher (InternetAddress{"192.168.243.4"})));
        }
    }
}

namespace {
    GTEST_TEST (Foundation_Cryptography, DigestAltResults)
    {
        Debug::TraceContextBumper ctx{"{}...DigestAltResults"};
        using namespace Cryptography::Digest;

        // Exercise uses of ConvertResult()
        {
            using namespace Memory;
            using namespace DataExchange;
            using namespace IO::Network;
            auto                  digesterWithDefaultResult  = Digester<Digest::Algorithm::SuperFastHash>{};
            auto                  digesterWithResult_uint8_t = Digester<Digest::Algorithm::SuperFastHash, uint8_t>{};
            auto                  digesterWithResult_GUID_t  = Digester<Digest::Algorithm::SuperFastHash, GUID>{};
            BLOB                  value2Hash                 = DefaultSerializer<InternetAddress>{}(InternetAddress{"192.168.244.33"});
            auto                  h1                         = digesterWithDefaultResult (value2Hash);
            uint8_t               h2                         = digesterWithResult_uint8_t (value2Hash);
            std::array<byte, 40>  h3 = ComputeDigest<Digest::Algorithm::SuperFastHash, std::array<byte, 40>> (value2Hash);
            [[maybe_unused]] GUID h4 = digesterWithResult_GUID_t (value2Hash);

            /*
             *  NOTE - basically ALL these tests vary on a number of parameters
             *      o   some values involve casts of integers of byte array data which depends on endianness
             *      but otherwise I dont think these values should float/vary (thus the EXPECT_TRUE tests).
             * Not important/promised these values will remain constant, but if serialize and hash dont change, they will, and those are unlikely to change
             * so if these fail, either something relevant changed or bug...
             */
            EXPECT_TRUE (h1 == 808390013);
            EXPECT_TRUE (h2 == 125);
            EXPECT_TRUE (h3[0] == 0x7d_b and h3[1] == 0x0d_b and h3[39] == 0_b);
            EXPECT_TRUE ((Digester<Digest::Algorithm::SuperFastHash, string>{}(value2Hash) == "0x808390013"));
        }

        {
            // copy array to smaller type
            using namespace DataExchange;
            using namespace IO::Network;
            auto    digesterWithDefaultResult  = Digester<Digest::Algorithm::MD5>{};
            auto    digesterWithResult_uint8_t = Digester<Digest::Algorithm::MD5, uint8_t>{};
            BLOB    value2Hash                 = DefaultSerializer<InternetAddress>{}(InternetAddress{"192.168.244.33"});
            auto    h1                         = digesterWithDefaultResult (value2Hash);
            uint8_t h2                         = digesterWithResult_uint8_t (value2Hash);
            EXPECT_TRUE (h2 == h1[0]);
            auto digesterWithResult_string = Digester<Digest::Algorithm::MD5, string>{};
            // Not important/promised these values will remain constant, but if serialize and hash dont change, they will, and those are unlikely to change
            // so if these fail, either something relevant changed or bug...
            EXPECT_EQ (digesterWithResult_string (value2Hash), "4fa4ac89a4c435e7899a53afa9fcdc5b");
            EXPECT_EQ ((Digester<Digest::Algorithm::MD5, String>{}(value2Hash)), "4fa4ac89a4c435e7899a53afa9fcdc5b");
        }
        {
            using namespace IO::Network;
            auto    hasherWithDefaultResult  = Hash<InternetAddress, Digester<Digest::Algorithm::SuperFastHash>>{};
            auto    hasherWithResult_uint8_t = Hash<InternetAddress, Digester<Digest::Algorithm::SuperFastHash>, uint8_t>{};
            auto    value2Hash               = InternetAddress{"192.168.244.33"};
            auto    h1                       = hasherWithDefaultResult (value2Hash);
            uint8_t h2                       = hasherWithResult_uint8_t (value2Hash);
            auto    hasherWithResult_array40 = Hash<InternetAddress, Digester<Digest::Algorithm::SuperFastHash>, std::array<byte, 40>>{};
            std::array<byte, 40> h3          = hasherWithResult_array40 (value2Hash);
            // Not important/promised these values will remain constant, but if serialize and hash dont change, they will, and those are unlikely to change
            // so if these fail, either something relevant changed or bug...
            EXPECT_TRUE (h1 == 808390013);
            EXPECT_TRUE (h2 == 125);
            EXPECT_TRUE (h3[0] == byte{0x7d} and h3[1] == byte{0x0d} and h3[39] == byte{0});
        }
        {
            // verify can do digest of an Iterable<T>
            Characters::String    s1 = "abc";
            [[maybe_unused]] auto r1 = Digest::ComputeDigest<Digest::Algorithm::MD5> (s1);
            [[maybe_unused]] auto r2 = Digest::ComputeDigest<Digest::Algorithm::SuperFastHash> (s1);
            [[maybe_unused]] auto r3 = Digest::ComputeDigest<Digest::Algorithm::SuperFastHash> ("abc"_k);
        }
    }
}

namespace {
    template <typename DIGESTER>
    void DoCommonDigesterTest_ (const byte* dataStart, const byte* dataEnd, uint32_t answer)
    {
        EXPECT_TRUE (DIGESTER{}(dataStart, dataEnd) == answer);
        EXPECT_TRUE (DIGESTER{}(BLOB{dataStart, dataEnd}.As<Streams::InputStream::Ptr<byte>> ()) == answer);
    }

    GTEST_TEST (Foundation_Cryptography, Digest_CRC32_)
    {
        Debug::TraceContextBumper ctx{"{}::Digest_CRC32_"};
        using namespace Cryptography::Digest;

        // @todo -- RETHINK IF RESULTS SB SAME REGARDLESS OF ENDIAN - NOT CONSISTENT!!!! --LGP 2015-08-26 -- AIX
        {
            // This result identical to that computed by http://www.zorc.breitbandkatze.de/crc.html -- LGP 2013-10-31
            const char kSrc[] = "This is a very good test of a very good test";
            DoCommonDigesterTest_<Digester<Algorithm::CRC32>> ((const byte*)kSrc, (const byte*)kSrc + ::strlen (kSrc), 3692548919);
            DoCommonDigesterTest_<Digester<Algorithm::CRC32, uint32_t>> ((const byte*)kSrc, (const byte*)kSrc + ::strlen (kSrc), 3692548919);
        }
    }
}

namespace {
    GTEST_TEST (Foundation_Cryptography, Digest_Jenkins_)
    {
        using namespace Cryptography::Digest;

        Debug::TraceContextBumper ctx{"...Digest_Jenkins_"};

        using USE_DIGESTER_ = Digester<Algorithm::Jenkins>;
        {
            EXPECT_TRUE ((Cryptography::Digest::Hash<int, USE_DIGESTER_>{}(ToLE_ (1)) == 10338022));
            EXPECT_TRUE ((Cryptography::Digest::Hash<string, USE_DIGESTER_>{}("1") == 2154528969));
            EXPECT_TRUE ((Cryptography::Digest::Hash<Characters::String, USE_DIGESTER_>{}("1") == 2154528969));
            EXPECT_TRUE ((Cryptography::Digest::Hash<string, USE_DIGESTER_>{"mysalt"}("1") == 1355707049));
            EXPECT_TRUE ((Cryptography::Digest::Hash<int, USE_DIGESTER_>{}(ToLE_ (93993)) == 1748544338));
        }
        {
            const char kSrc[] = "This is a very good test of a very good test";
            DoCommonDigesterTest_<USE_DIGESTER_> ((const byte*)kSrc, (const byte*)kSrc + ::strlen (kSrc), 2786528596);
        }
    }
}

namespace {
    GTEST_TEST (Foundation_Cryptography, Digester_MD5_)
    {
        using namespace Cryptography::Digest;

        Debug::TraceContextBumper ctx{"...Digester_MD5_"};

        using USE_DIGESTER_ = Digester<Algorithm::MD5>;
        {
            const char kSrc[]        = "This is a very good test of a very good test";
            const char kEncodedVal[] = "08c8888b86d6300ade93a10095a9083a";
            EXPECT_TRUE ((Cryptography::Digest::Hash<string, USE_DIGESTER_, string>{}(kSrc)) == kEncodedVal);
        }
        {
            using namespace Characters; // fails due to qCompilerAndStdLib_SpaceshipAutoGenForOpEqualsForCommonGUID_Buggy
            EXPECT_TRUE (Cryptography::Format<String> (Hash<string, USE_DIGESTER_>{}("x")) == "9dd4e461268c8034f5c8564e155c67a6");
            EXPECT_TRUE (Cryptography::Format<string> (Hash<string, USE_DIGESTER_>{}("x")) == "9dd4e461268c8034f5c8564e155c67a6");
            EXPECT_TRUE ((GUID{Hash<string, USE_DIGESTER_>{}("x")} == GUID{"61e4d49d-8c26-3480-f5c8-564e155c67a6"}));
            EXPECT_TRUE ((Hash<string, USE_DIGESTER_, GUID>{}("x") == GUID{"61e4d49d-8c26-3480-f5c8-564e155c67a6"}));
        }
    }
}

namespace {
    GTEST_TEST (Foundation_Cryptography, Digester_SuperFastHash_)
    {
        using namespace Cryptography::Digest;
        Debug::TraceContextBumper ctx{"...Digester_SuperFastHash_"};

        // @todo -- RETHINK IF RESULTS SB SAME REGARDLESS OF ENDIAN - NOT CONSISTENT!!!! --LGP 2015-08-26 -- AIX
        using USE_DIGESTER_ = Digester<Algorithm::SuperFastHash>;
        {
            EXPECT_TRUE ((Cryptography::Digest::Hash<int, USE_DIGESTER_>{}(ToLE_ (1)) == 3282063817u)); // value before 2.1b10 was 422304363
            EXPECT_TRUE ((Cryptography::Digest::Hash<int, USE_DIGESTER_>{}(ToLE_ (93993)) == 2783293987u)); // value before 2.1b10 was 2489559407
        }
        {
            // special case where these collide (USED TO BUT NO LONGER DO DUE TO CHANGE IN what amounts to SEED in 2.1b10)
            const char kSrc1[] = "        90010";
            DoCommonDigesterTest_<USE_DIGESTER_> ((const byte*)kSrc1, (const byte*)kSrc1 + ::strlen (kSrc1), 4253059698u); // value before 2.1b10 was 375771507
            const char kSrc2[] = "        10028";
            DoCommonDigesterTest_<USE_DIGESTER_> ((const byte*)kSrc2, (const byte*)kSrc2 + ::strlen (kSrc2), 1644096207u); // value before 2.1b10 was 375771507
        }
        {
            const char kSrc[] = "This is a very good test of a very good test";
            DoCommonDigesterTest_<USE_DIGESTER_> ((const byte*)kSrc, (const byte*)kSrc + ::strlen (kSrc), 1796287867u); // value before 2.1b10 was 1181771593
        }
    }
}

namespace {
    GTEST_TEST (Foundation_Cryptography, EnumerateOpenSSLAlgorithmsInContexts_)
    {
#if qStroika_HasComponent_OpenSSL
        Debug::TraceContextBumper ctx{"...EnumerateOpenSSLAlgorithmsInContexts_"};
        Set<String>               defaultContextAvailableCipherAlgorithms =
            OpenSSL::LibraryContext::sDefault.availableCipherAlgorithms ().Map<Set<String>> ([] (auto i) { return i.name (); });
        Set<String> defaultContextStandardCipherAlgorithms =
            OpenSSL::LibraryContext::sDefault.standardCipherAlgorithms ().Map<Set<String>> ([] (auto i) { return i.name (); });
        Set<String> defaultContextAvailableDigestAlgorithms =
            OpenSSL::LibraryContext::sDefault.availableDigestAlgorithms ().Map<Set<String>> ([] (auto i) { return i.name (); });
        Set<String> defaultContextStandardDigestAlgorithms =
            OpenSSL::LibraryContext::sDefault.standardDigestAlgorithms ().Map<Set<String>> ([] (auto i) { return i.name (); });

        DbgTrace ("defaultContextAvailableCipherAlgorithms = #{} {}"_f, defaultContextAvailableCipherAlgorithms.size (),
                  Characters::ToString (defaultContextAvailableCipherAlgorithms));
        DbgTrace ("defaultContextStandardCipherAlgorithms = #{} {}"_f, defaultContextStandardCipherAlgorithms.size (),
                  Characters::ToString (defaultContextStandardCipherAlgorithms));
        DbgTrace ("defaultContextAvailableDigestAlgorithms = #{} {}"_f, defaultContextAvailableDigestAlgorithms.size (),
                  Characters::ToString (defaultContextAvailableDigestAlgorithms));
        DbgTrace ("defaultContextStandardDigestAlgorithms = #{} {}"_f, defaultContextStandardDigestAlgorithms.size (),
                  Characters::ToString (defaultContextStandardDigestAlgorithms));

        // worth noting if these fail
        if (not defaultContextAvailableCipherAlgorithms.ContainsAny (defaultContextStandardCipherAlgorithms)) {
            Stroika::Frameworks::Test::WarnTestIssue ("defaultContextAvailableCipherAlgorithms missing standard algorithms: {}"_f(
                defaultContextStandardCipherAlgorithms - defaultContextAvailableCipherAlgorithms));
        }
        if (not defaultContextAvailableDigestAlgorithms.ContainsAny (defaultContextStandardDigestAlgorithms)) {
            Stroika::Frameworks::Test::WarnTestIssue ("defaultContextAvailableDigestAlgorithms missing standard algorithms: {}"_f(
                defaultContextStandardDigestAlgorithms - defaultContextAvailableDigestAlgorithms));
        }
        // for openssl v3 could also check with legacy provider loaded...
#else
        GTEST_SKIP () << "built without OpenSSL";
#endif
    }
}

namespace {
    GTEST_TEST (Foundation_Cryptography, AllSSLEncryptionRoundtrip)
    {
        using namespace Cryptography::Encoding;
        using namespace Cryptography::Encoding::Algorithm;
        Debug::TraceContextBumper ctx{"...AllSSLEncryptionRoundtrip"};

#if qStroika_HasComponent_OpenSSL
        using namespace Stroika::Foundation::Cryptography::Encoding;

        auto roundTripTester_ = [] (const OpenSSLCryptoParams& cryptoParams, BLOB src) -> void {
            BLOB encodedData = OpenSSLInputStream::New (cryptoParams, Direction::eEncrypt, src.As<Streams::InputStream::Ptr<byte>> ()).ReadAll ();
            BLOB decodedData =
                OpenSSLInputStream::New (cryptoParams, Direction::eDecrypt, encodedData.As<Streams::InputStream::Ptr<byte>> ()).ReadAll ();
            EXPECT_EQ (src, decodedData);
        };

        const char        kKey1_[]        = "Mr Key";
        const char        kKey2_[]        = "One Very Very Very Long key 123";
        static const BLOB kPassphrases_[] = {
            BLOB::FromRaw (kKey1_, std::size (kKey1_) - 1),
            BLOB::FromRaw (kKey2_, std::size (kKey2_) - 1),
        };

        constexpr char kSrc1_[] = "This is a very good test of a very good test";
        constexpr char kSrc2_[] = "";
        constexpr char kSrc3_[] = "We eat wiggly worms. That was a very good time to eat the worms. They are awesome!";
        constexpr char kSrc4_[] = "0123456789";

        static const BLOB kTestMessages_[] = {BLOB::FromRaw (kSrc1_, std::size (kSrc1_) - 1), BLOB::FromRaw (kSrc2_, std::size (kSrc2_) - 1),
                                              BLOB::FromRaw (kSrc3_, std::size (kSrc3_) - 1), BLOB::FromRaw (kSrc4_, std::size (kSrc4_) - 1)};

        static const Set<String> kLastSeenAllFailingCiphers_ = {"AES-128-OCB"sv,
                                                                "AES-128-XTS"sv,
                                                                "AES-192-OCB"sv,
                                                                "AES-256-OCB"sv,
                                                                "AES-256-XTS"sv,
                                                                "ARIA-128-CCM"sv,
                                                                "ARIA-128-GCM"sv,
                                                                "ARIA-192-CCM"sv,
                                                                "ARIA-192-GCM"sv,
                                                                "ARIA-256-CCM"sv,
                                                                "ARIA-256-GCM"sv,
// It appears these failures ONLY happen on X86 and x64 systems --LGP 2021-12-10
// no idea why these work on windows, but fail on Unix... --LGP 2021-09-14
#if qStroika_Platform_POSIX && (defined(__x86__) || defined(__x86_64__))
                                                                "AES-256-CBC-HMAC-SHA256"sv,
                                                                "AES-256-CBC-HMAC-SHA1"sv,
                                                                "AES-128-CBC-HMAC-SHA256"sv,
                                                                "AES-128-CBC-HMAC-SHA1"sv,
#endif
#if OPENSSL_VERSION_MAJOR == 4
                                                                "ChaCha20-Poly1305"sv,
#endif
                                                                "id-aes128-CCM"sv,
                                                                "id-aes128-GCM"sv,
                                                                "id-aes128-wrap"sv,
                                                                "id-aes192-CCM",
                                                                "id-aes192-GCM"sv,
                                                                "id-aes192-wrap"sv,
                                                                "id-aes256-CCM"sv,
                                                                "id-aes256-GCM"sv,
                                                                "id-aes256-wrap"sv,
                                                                "id-smime-alg-CMS3DESwrap"sv};

        Set<String> providers2Try{OpenSSL::LibraryContext::kDefaultProvider};
        if constexpr (OPENSSL_VERSION_NUMBER >= 0x30000000L) {
            providers2Try += OpenSSL::LibraryContext::kLegacyProvider;
        }
        // the legacy provider's module as this configuration's OpenSSL build put it, beside Tests (Builds/<configuration>/lib/
        // ossl-modules) - absent where the configuration uses the system's OpenSSL, which finds its own, or the test runs
        // away from its build
        filesystem::path configurationModules     = Execution::GetEXEDir ().parent_path () / "lib" / "ossl-modules";
        bool             haveConfigurationModules = filesystem::is_directory (configurationModules);
        if (haveConfigurationModules) {
            OpenSSL::LibraryContext::sDefault.SetProviderModuleDirectory (configurationModules);
        }
        for (String provider : providers2Try) {
            Debug::TraceContextBumper ctxp{Stroika_Foundation_Debug_OptionalizeTraceArgs ("trying provider", "provider={}"_f, provider)};
            shared_ptr<OpenSSL::LibraryContext::TemporarilyAddProvider> providerAdder;
            try {
#if qCompilerAndStdLib_Sanitizer_ASAN_With_OpenSSL3_LoadLegacyProvider_Buggy
                if (not(Debug::kBuiltWithAddressSanitizer and provider == OpenSSL::LibraryContext::kLegacyProvider)) {
                    providerAdder = make_shared<OpenSSL::LibraryContext::TemporarilyAddProvider> (&OpenSSL::LibraryContext::sDefault, provider);
                }
#else
                providerAdder = make_shared<OpenSSL::LibraryContext::TemporarilyAddProvider> (&OpenSSL::LibraryContext::sDefault, provider);
#endif
            }
            catch (...) {
                if (provider == OpenSSL::LibraryContext::kLegacyProvider) {
                    if (haveConfigurationModules) {
                        ADD_FAILURE () << "Loading provider={} from {}: {}"_f(provider, configurationModules, current_exception ());
                    }
                    else {
                        DbgTrace ("Skipping provider={}, due to exception: {}"_f, provider, Characters::ToString (current_exception ()));
                    }
                }
                else {
                    Stroika::Frameworks::Test::WarnTestIssue ("Skipping provider={}, due to exception: {}"_f(provider, current_exception ()));
                }
                continue;
            }
            unsigned int                  nCipherTests{};
            unsigned int                  nFailures{};
            MultiSet<String>              failingCiphers;
            Set<String>                   skippedCiphers; // never tested, so neither failing nor passing
            [[maybe_unused]] const size_t totalDigestAlgorithms = OpenSSL::LibraryContext::sDefault.availableDigestAlgorithms ().size ();
            for (CipherAlgorithm ci : OpenSSL::LibraryContext::sDefault.availableCipherAlgorithms ()) {
                // No idea why, but we get a hard fail (uncatchable exception from ASAN) - if we test these on raspi with ASAN (maybe rethrow of execpt caught to print it?) -- LGP 2023-11-07
#ifdef __arm__
                constexpr bool kArm_ = true;
#else
                constexpr bool kArm_ = false;
#endif
                DISABLE_COMPILER_MSC_WARNING_START (4127) // warning C4127: conditional expression is constant - VS2022 (19.44), not VS2026 (19.51)
                if (kArm_ and Debug::kBuiltWithAddressSanitizer and
                    (
                        // clang-format off
                        ci.name () == "id-aes128-GCM" or ci.name () == "id-aes192-GCM" or ci.name () == "id-aes256-GCM"
                        or ci.name () == "AES-128-XTS" or  ci.name () == "AES-256-XTS"
                        or ci.name () == "id-aes128-CCM" or ci.name () == "id-aes192-CCM" or ci.name () == "id-aes256-CCM" 
                        or ci.name () == "id-aes128-wrap" or ci.name () == "id-aes192-wrap" or ci.name () == "id-aes256-wrap" 
                        or ci.name () == "AES-128-OCB" or  ci.name () == "AES-192-OCB" or ci.name () == "AES-256-OCB"
                        or ci.name () == "ARIA-128-GCM" or ci.name () == "ARIA-192-GCM" or ci.name () == "ARIA-256-GCM"
                        or ci.name () == "ARIA-128-CCM" or ci.name () == "ARIA-192-CCM" or ci.name () == "ARIA-256-CCM"
                        or ci.name () == "id-smime-alg-CMS3DESwrap"
                        // clang-format on
                        )) {
                    DbgTrace ("Skipping ci='{}' on raspi/asan"_f, ci.name ());
                    skippedCiphers.Add (ci.name ());
                    continue;
                }
                DISABLE_COMPILER_MSC_WARNING_END (4127)
                for (DigestAlgorithm di : OpenSSL::LibraryContext::sDefault.availableDigestAlgorithms ()) {
                    DbgTrace ("Testing ci={}, di={}"_f, ci, di);
                    size_t nFailsForThisCipherDigestCombo{};
                    for (BLOB passphrase : kPassphrases_) {
                        for (BLOB inputMessage : kTestMessages_) {
                            ++nFailsForThisCipherDigestCombo;
                            ++nCipherTests;
                            try {
#if USE_NOISY_TRACE_IN_THIS_MODULE_
                                Debug::TraceContextBumper ctx{"roundtriptesting", "ci={}, di={}"_f, ci, di};
#else
                                // some ciphers fail for every digest, passphrase and message: thousands of exceptions, whose traces, each
                                // with a backtrace, take most of a Debug build's time here - the catch below traces what failed, and how
                                Debug::TraceContextSuppressor suppressTraceInThisBlock;
#endif
                                OpenSSLCryptoParams cryptoParams{ci, OpenSSL::EVP_BytesToKey{ci, di, passphrase}};
                                roundTripTester_ (cryptoParams, inputMessage);
                            }
                            catch (...) {
                                if (di.name () == "SHAKE128" or di.name () == "SHAKE256") {
                                    // Since openssl 3.4.0 - these appear to fail in the digest itself - not sure we care - so ignore at least in this regression test...
                                    // ignore --LGP 2024-11-18
                                    continue;
                                }
                                nFailures++;
                                failingCiphers.Add (Characters::ToString (ci));
                                DbgTrace ("For Test ({}, {}): Ignoring exception: {}"_f, ci, di, current_exception ());
                                if (not kLastSeenAllFailingCiphers_.Contains (ci.name ())) {
                                    DbgTrace ("***new failure"_f);
                                }
                            }
                        }
                    }
                    if (nFailsForThisCipherDigestCombo != 0 and nFailsForThisCipherDigestCombo != std::size (kPassphrases_) * std::size (kTestMessages_)) {
                        // maybe this cipher/digest combo fails only on some inputs
                        Stroika::Frameworks::Test::WarnTestIssue ("Cipher {}, Digest {} failed {} times (not {})"_f(
                            ci, di, nFailsForThisCipherDigestCombo, std::size (kPassphrases_) * std::size (kTestMessages_)));
                    }
                }
            }
            /*
             *  If any tests fail, check:
             *      (1) is this a new failure, or one we've examined before
             *             report new failures as a warning (generally cuz new version of openssl and maybe algorithm deprecated).
             *      (2) is this a standard algorithm failing (usually more serious, but sometimes even these get deprecated
             *          in new openssl releases).
             */
            if (not skippedCiphers.empty ()) {
                SkipTestPart ("{} ciphers not tested on arm with ASAN (see kArm_), for provider {}"_f(skippedCiphers.size (), provider));
            }
            if (nFailures != 0) {
                Set<String> allCiphers{
                    OpenSSL::LibraryContext::sDefault.availableCipherAlgorithms ().Map<Set<String>> ([] (auto i) { return i.name (); })};
                Set<String> passingCiphers = allCiphers - failingCiphers.Elements () - skippedCiphers;
                // A skipped cipher cannot fail, so do not report a known-failing one as fixed ("remove-failures") just for being skipped
                Set<String> expectedFailingCiphers = kLastSeenAllFailingCiphers_ - skippedCiphers;
                if (expectedFailingCiphers != Set<String>{failingCiphers.Elements ()}) {
                    // Look at why each failed - but if innocuous, then add to list of known failures. This generally comes up only
                    // when we upgrade to new major openssl release.
                    Stroika::Frameworks::Test::WarnTestIssue (
                        "For provider={}, nCipherTests={}, nFailures={}, new-failures={}, remove-failures={}, "
                        "failingCiphers={}, passing-ciphrs={}"_f(provider, nCipherTests, nFailures, Set<String>{failingCiphers.Elements ()} - expectedFailingCiphers,
                                                                 expectedFailingCiphers - failingCiphers.Elements (), failingCiphers, passingCiphers));
                }
                static const Set<String> kStandardCipherAlgorithmNames{
                    OpenSSL::LibraryContext::sDefault.standardCipherAlgorithms ().Map<Set<String>> ([] (auto i) { return i.name (); })};
                if (failingCiphers.Elements () ^ kStandardCipherAlgorithmNames) {
                    Stroika::Frameworks::Test::WarnTestIssue ("For provider={}, some standard ciphers failed: {}"_f(
                        provider, failingCiphers.Elements () ^ kStandardCipherAlgorithmNames));
                }
            }
        }
#else
        GTEST_SKIP () << "built without OpenSSL";
#endif
    }
}

namespace {
    GTEST_TEST (Foundation_Cryptography, OpenSSLDeriveKeyTests_)
    {
        using namespace Cryptography::Encoding;
        using namespace Cryptography::Encoding::Algorithm;
        Debug::TraceContextBumper ctx{"...OpenSSLDeriveKeyTests_"};

#if qStroika_HasComponent_OpenSSL
        using Characters::String;
        using namespace Stroika::Foundation::Cryptography::Encoding;

        auto checkNoSalt = [] (CipherAlgorithm cipherAlgorithm, DigestAlgorithm digestAlgorithm, const String& password, const DerivedKey& expected) {
            unsigned int nRounds = 1; // command-line tool uses this
            DerivedKey   dk      = OpenSSL::EVP_BytesToKey{cipherAlgorithm, digestAlgorithm, password, nRounds};
            DbgTrace ("dk={}; expected={}"_f, Characters::ToString (dk), Characters::ToString (expected));
            EXPECT_TRUE (dk == expected);
        };
        auto checkWithSalt = [] (CipherAlgorithm cipherAlgorithm, DigestAlgorithm digestAlgorithm, const String& password, const BLOB& salt,
                                 const DerivedKey& expected) {
            unsigned int nRounds = 1; // command-line tool uses this
            DerivedKey   dk      = OpenSSL::EVP_BytesToKey{cipherAlgorithm, digestAlgorithm, password, nRounds, salt};
            DbgTrace ("dk={}; expected={}"_f, dk, expected);
            EXPECT_TRUE (dk == expected);
        };

        // openssl rc4 -P -k mypass -md md5 -nosalt
        //      key=A029D0DF84EB5549C641E04A9EF389E5
        checkNoSalt (OpenSSL::CipherAlgorithms::kRC4, OpenSSL::DigestAlgorithms::kMD5, "mypass",
                     DerivedKey{BLOB::FromHex ("A029D0DF84EB5549C641E04A9EF389E5"), BLOB{}});

        // openssl rc4 -P -k mypass  -md md5 -S 0102030405060708
        //  salt=0102030405060708
        //  key=56BDFF04895C5D16F5E3F68737000092
        checkWithSalt (OpenSSL::CipherAlgorithms::kRC4, OpenSSL::DigestAlgorithms::kMD5, "mypass", BLOB::FromHex ("0102030405060708"),
                       DerivedKey{BLOB::FromHex ("56BDFF04895C5D16F5E3F68737000092"), BLOB{}});

        // openssl blowfish -P -k mypass -md sha1 -nosalt
        //      key=E727D1464AE12436E899A726DA5B2F11
        //      iv =D8381B26923E0415
        checkNoSalt (OpenSSL::CipherAlgorithms::kBlowfish, OpenSSL::DigestAlgorithms::kSHA1, "mypass",
                     DerivedKey{BLOB::FromHex ("E727D1464AE12436E899A726DA5B2F11"), BLOB::FromHex ("D8381B26923E0415")});

        // openssl aes-256-cbc -P -k mypass -md md5 -nosalt
        //      key=A029D0DF84EB5549C641E04A9EF389E5A10CE9C4682486F8622F2F18E7291367
        //      iv =541F477059FAEFD57328A0B0D22F2A20
        checkNoSalt (OpenSSL::CipherAlgorithms::kAES_256_CBC, OpenSSL::DigestAlgorithms::kMD5, "mypass",
                     DerivedKey{BLOB::FromHex ("A029D0DF84EB5549C641E04A9EF389E5A10CE9C4682486F8622F2F18E7291367"),
                                BLOB::FromHex ("541F477059FAEFD57328A0B0D22F2A20")});

        // openssl aes-128-ofb -P -k mypass -md sha1 -S 1122334455667788
        //      salt=1122334455667788
        //      key=36237DC4B90DD237329731E85EE5BB5A
        //      iv =35F1A763D974A002DB1721B8F25498E6
        checkWithSalt (OpenSSL::CipherAlgorithms::kAES_128_OFB, OpenSSL::DigestAlgorithms::kSHA1, "mypass", BLOB::FromHex ("1122334455667788"),
                       DerivedKey{BLOB::FromHex ("36237DC4B90DD237329731E85EE5BB5A"), BLOB::FromHex ("35F1A763D974A002DB1721B8F25498E6")});
#else
        GTEST_SKIP () << "built without OpenSSL";
#endif
    }
}

namespace {
    GTEST_TEST (Foundation_Cryptography, OpenSSLEncryptDecryptTests_)
    {
        using namespace Cryptography::Encoding;
        using namespace Cryptography::Encoding::Algorithm;
        Debug::TraceContextBumper ctx{"...OpenSSLEncryptDecryptTests_"};

#if qStroika_HasComponent_OpenSSL
        using Characters::String;
        using namespace Stroika::Foundation::Cryptography::Encoding;

        auto checkNoSalt = [] (CipherAlgorithm cipherAlgorithm, DigestAlgorithm digestAlgorithm, const String& password, const BLOB& src,
                               const BLOB& expected) {
            if (OpenSSL::LibraryContext::sDefault.availableCipherAlgorithms ().Contains (cipherAlgorithm)) {
                unsigned int nRounds = 1; // command-line tool uses this
                OpenSSLCryptoParams cryptoParams{cipherAlgorithm, OpenSSL::EVP_BytesToKey{cipherAlgorithm, digestAlgorithm, password, nRounds}};
                DbgTrace ("dk={}"_f, OpenSSL::EVP_BytesToKey{cipherAlgorithm, digestAlgorithm, password, nRounds});
                BLOB encodedData = OpenSSLInputStream::New (cryptoParams, Direction::eEncrypt, src.As<Streams::InputStream::Ptr<byte>> ()).ReadAll ();
                BLOB decodedData =
                    OpenSSLInputStream::New (cryptoParams, Direction::eDecrypt, encodedData.As<Streams::InputStream::Ptr<byte>> ()).ReadAll ();
                DbgTrace ("src={}; encodedData={}; expected={}; decodedData={}"_f, Characters::ToString (src), encodedData, expected, decodedData);
                EXPECT_EQ (encodedData, expected);
                EXPECT_EQ (src, decodedData);
            }
        };

        //  echo apples and pears| od -t x1 --width=64
        //      0000000 61 70 70 6c 65 73 20 61 6e 64 20 70 65 61 72 73 0d 0a
        //
        //  echo apples and pears| openssl rc4 -md md5 -e -k abc -nosalt -P
        //      key=900150983CD24FB0D6963F7D28E17F72
        //
        //  echo apples and pears| openssl rc4 -md md5 -e -k abc -nosalt | openssl rc4 -md md5 -d -k abc -nosalt
        //      apples and pears
        //
        //  echo apples and pears| openssl rc4 -md md5 -e -k abc -nosalt | od -t x1 --width=64
        //      0000000 4a 94 99 ac 55 f7 a2 8b 1b ca 75 62 f6 9a cf de 41 9d
        //
        checkNoSalt (OpenSSL::CipherAlgorithms::kRC4, OpenSSL::DigestAlgorithms::kMD5, "abc",
                     BLOB::FromHex ("61 70 70 6c 65 73 20 61 6e 64 20 70 65 61 72 73 0d 0a"),
                     BLOB::FromHex ("4a 94 99 ac 55 f7 a2 8b 1b ca 75 62 f6 9a cf de 41 9d"));

        //  echo hi mom| od -t x1 --width=64
        //      0000000 68 69 20 6d 6f 6d 0d 0a
        //  echo hi mom| openssl bf -e -k aaa -nosalt | openssl bf -d -k aaa -nosalt
        //      hi mom
        //  echo hi mom| openssl bf -md md5 -k aaa -nosalt | od -t x1 --width=64
        //      0000000 29 14 4a db 4e ce 20 45 09 56 e8 13 65 2f e8 d6
        checkNoSalt (OpenSSL::CipherAlgorithms::kBlowfish, OpenSSL::DigestAlgorithms::kMD5, "aaa",
                     BLOB::FromHex ("68 69 20 6d 6f 6d 0d 0a"), BLOB::FromHex ("29 14 4a db 4e ce 20 45 09 56 e8 13 65 2f e8 d6"sv));

        //  echo hi mom| od -t x1 --width=64
        //      0000000 68 69 20 6d 6f 6d 0d 0a
        //   echo hi mom| openssl aes-128-cbc -md md5 -k aaa -nosalt | od -t x1 --width=64
        //      0000000 6b 95 c9 eb 68 5e c3 7f 4f e4 86 99 55 1d 05 53
        checkNoSalt (OpenSSL::CipherAlgorithms::kAES_128_CBC, OpenSSL::DigestAlgorithms::kMD5, "aaa",
                     BLOB::FromHex ("68 69 20 6d 6f 6d 0d 0a"sv), BLOB::FromHex ("6b 95 c9 eb 68 5e c3 7f 4f e4 86 99 55 1d 05 53"));
#else
        GTEST_SKIP () << "built without OpenSSL";
#endif
    }
}

namespace {
    GTEST_TEST (Foundation_Cryptography, OpenSSLCryptoParams_CustomInitializer_)
    {
        // OpenSSLCryptoParams (function<void (EVP_CIPHER_CTX*, Direction)>) lets a caller set up the cipher context itself.
        // Its definition was compiled out by a stale #if (qHas_OpenSSL) from 2015 until 2026-09, so calling it failed to link.
        Debug::TraceContextBumper ctx{"...OpenSSLCryptoParams_CustomInitializer_"};
#if qStroika_HasComponent_OpenSSL
        using namespace Cryptography::Encoding;
        using namespace Cryptography::Encoding::Algorithm;
        CipherAlgorithm     alg = OpenSSL::CipherAlgorithms::kAES_128_CBC;
        OpenSSLCryptoParams builtin{alg, OpenSSL::EVP_BytesToKey{alg, OpenSSL::DigestAlgorithms::kMD5, Characters::String{"aaa"}, 1}};
        unsigned int        calls = 0;
        OpenSSLCryptoParams custom{[&] (::EVP_CIPHER_CTX* c, Direction d) {
            ++calls;
            builtin.fInitializer (c, d);
        }};
        // same key and data as OpenSSLEncryptDecryptTests_: echo hi mom| openssl aes-128-cbc -md md5 -k aaa -nosalt
        BLOB src     = BLOB::FromHex ("68 69 20 6d 6f 6d 0d 0a");
        BLOB encoded = OpenSSLInputStream::New (custom, Direction::eEncrypt, src.As<Streams::InputStream::Ptr<byte>> ()).ReadAll ();
        EXPECT_EQ (encoded, BLOB::FromHex ("6b 95 c9 eb 68 5e c3 7f 4f e4 86 99 55 1d 05 53"));
        EXPECT_EQ (OpenSSLInputStream::New (custom, Direction::eDecrypt, encoded.As<Streams::InputStream::Ptr<byte>> ()).ReadAll (), src);
        EXPECT_TRUE (calls >= 2) << calls; // the custom initializer really ran, once per direction
#else
        GTEST_SKIP () << "built without OpenSSL";
#endif
    }
}

namespace {
    GTEST_TEST (Foundation_Cryptography, OpenSSLOutputStream_Close_WritesFinalBlock_)
    {
        // The encrypting output stream's final (padding) block goes out when it is closed or destroyed - and a Flush in
        // between only pushes out what is complete, so more can be written after it.
        Debug::TraceContextBumper ctx{"...OpenSSLOutputStream_Close_WritesFinalBlock_"};
#if qStroika_HasComponent_OpenSSL
        using namespace Cryptography::Encoding;
        CipherAlgorithm     alg = OpenSSL::CipherAlgorithms::kAES_128_CBC;
        OpenSSLCryptoParams params{alg, OpenSSL::EVP_BytesToKey{alg, OpenSSL::DigestAlgorithms::kMD5, Characters::String{"aaa"}, 1}};
        const BLOB          part1   = BLOB::FromHex ("68 69 20 6d 6f 6d 0d 0a 68 69 20 6d 6f 6d 0d 0a 68 69 20 6d");
        const BLOB          part2   = BLOB::FromHex ("6f 6d 0d 0a 61 62 63");
        const BLOB          all     = part1 + part2;
        auto                decrypt = [&] (const BLOB& encrypted) {
            return OpenSSLInputStream::New (params, Direction::eDecrypt, encrypted.As<Streams::InputStream::Ptr<byte>> ()).ReadAll ();
        };
        {
            // Write, then Close (no Flush)
            Streams::MemoryStream::Ptr<byte> store = Streams::MemoryStream::New<byte> ();
            Streams::OutputStream::Ptr<byte> enc   = OpenSSLOutputStream::New (params, Direction::eEncrypt, store);
            enc.Write (all);
            enc.Close ();
            EXPECT_EQ (decrypt (store.As<BLOB> ()), all);
        }
        {
            // Write, Flush, Write, Close
            Streams::MemoryStream::Ptr<byte> store = Streams::MemoryStream::New<byte> ();
            Streams::OutputStream::Ptr<byte> enc   = OpenSSLOutputStream::New (params, Direction::eEncrypt, store);
            enc.Write (part1);
            enc.Flush ();
            enc.Write (part2);
            enc.Close ();
            EXPECT_EQ (decrypt (store.As<BLOB> ()), all);
        }
        {
            // Write, Flush, then just let it go out of scope
            Streams::MemoryStream::Ptr<byte> store = Streams::MemoryStream::New<byte> ();
            {
                Streams::OutputStream::Ptr<byte> enc = OpenSSLOutputStream::New (params, Direction::eEncrypt, store);
                enc.Write (all);
                enc.Flush ();
            }
            EXPECT_EQ (decrypt (store.As<BLOB> ()), all);
        }
#else
        GTEST_SKIP () << "built without OpenSSL";
#endif
    }
}

namespace {
    GTEST_TEST (Foundation_Cryptography, OpenSSLInputStream_Close_)
    {
        Debug::TraceContextBumper ctx{"...OpenSSLInputStream_Close_"};
#if qStroika_HasComponent_OpenSSL
        using namespace Cryptography::Encoding;
        CipherAlgorithm     alg = OpenSSL::CipherAlgorithms::kAES_128_CBC;
        OpenSSLCryptoParams params{alg, OpenSSL::EVP_BytesToKey{alg, OpenSSL::DigestAlgorithms::kMD5, Characters::String{"aaa"}, 1}};
        Streams::InputStream::Ptr<byte> in =
            OpenSSLInputStream::New (params, Direction::eEncrypt, BLOB::FromHex ("68 69 20 6d 6f 6d").As<Streams::InputStream::Ptr<byte>> ());
        EXPECT_TRUE (in.IsOpen ());
        in.Close ();
        EXPECT_FALSE (in.IsOpen ());
#else
        GTEST_SKIP () << "built without OpenSSL";
#endif
    }
}

namespace {
    GTEST_TEST (Foundation_Cryptography, AESTest_)
    {
        using namespace Cryptography::Encoding;
        using namespace Cryptography::Encoding::Algorithm;
        Debug::TraceContextBumper ctx{"...AESTest_"};

        {
            /**
             *      echo -n "This is a very good test of a very good test" | od -t x1 --width=100
             *          0000000 2d 6e 20 22 54 68 69 73 20 69 73 20 61 20 76 65 72 79 20 67 6f 6f 64 20 74 65 73 74 20 6f 66 20 61 20 76 65 72 79 20 67 6f 6f 64 20 74 65 73 74 22 20 0d 0a
             *
             *      echo -n "This is a very good test of a very good test" | openssl enc -k password -e -aes-256-cbc -nosalt | od -t x1 --width=100
             *          0000000 62 d2 eb f6 ee 92 4f 7f 1d 5e 70 d0 dc 90 cc 3a b2 37 f5 d6 2c e4 42 d9 34 50 5b 6c fc 89 5b da c9 ab 29 5b ef d2 87 b6 07 0f df 55 f5 43 21 7b 0c cc 4a 2f d6 d8 25 d7 73 ed a9 1c 48 15 96 cd
             */
            const BLOB srcText =
                BLOB::FromHex ("2d 6e 20 22 54 68 69 73 20 69 73 20 61 20 76 65 72 79 20 67 6f 6f 64 20 74 65 73 74 20 6f 66 20 61 "
                               "20 76 65 72 79 20 67 6f 6f 64 20 74 65 73 74 22 20 0d 0a");
            const BLOB encResult =
                BLOB::FromHex ("62 d2 eb f6 ee 92 4f 7f 1d 5e 70 d0 dc 90 cc 3a b2 37 f5 d6 2c e4 42 d9 34 50 5b 6c fc 89 5b da c9 "
                               "ab 29 5b ef d2 87 b6 07 0f df 55 f5 43 21 7b 0c cc 4a 2f d6 d8 25 d7 73 ed a9 1c 48 15 96 cd");
#if qStroika_HasComponent_OpenSSL
            const OpenSSL::DerivedKey kDerivedKey =
                OpenSSL::EVP_BytesToKey{OpenSSL::CipherAlgorithms::kAES_256_CBC (), OpenSSL::DigestAlgorithms::kMD5, "password"};
            // HORRIBLE MESS OF AN API! -
            // @todo - FIX
            EXPECT_TRUE (EncodeAES (kDerivedKey, srcText, AESOptions::e256_CBC) == encResult);
            EXPECT_TRUE (DecodeAES (kDerivedKey, encResult, AESOptions::e256_CBC) == srcText);
#else
            GTEST_SKIP () << "built without OpenSSL";
#endif
        }
    }
}

namespace {
    GTEST_TEST (Foundation_Cryptography, SelfSignedCert)
    {
#if qStroika_HasComponent_OpenSSL
        using namespace Cryptography::PKI;
        using Time::DateTime;
        using Traversal::Range;
        Debug::TraceContextBumper ctx{"::SelfSignedCert"};
        DateTime                  now = DateTime{DateTime::Now ().As<time_t> ()}; // whole seconds, as a certificate's dates are
        Range<DateTime>           validDates{now, now + Time::Duration{"P1Y"sv}, Traversal::eFullyClosed};
        auto [pk, cert] = Certificate::New (Certificate::SelfSignedCertParams{
            .fValidDates = validDates, .fSubject = {.fCountry = "US"sv, .fOrganization = "MyCompany Inc."sv, .fCommonName = "localhost"sv}});
        DbgTrace ("pk={}"_f, pk);
        DbgTrace ("cert={}"_f, cert);
        EXPECT_EQ (cert.GetSubject ().fCommonName, "localhost"sv);
        EXPECT_EQ (cert.GetSubject ().fCountry, "US"sv);
        EXPECT_EQ (cert.GetSubject ().fOrganization, "MyCompany Inc."sv);
        EXPECT_EQ (cert.GetValidDates ().GetLowerBound (), now);
        EXPECT_TRUE (cert.GetValidDates ().Contains (now));
#else
        GTEST_SKIP () << "built without OpenSSL";
#endif
    }
}

namespace {
    GTEST_TEST (Foundation_Cryptography, SelfSignedCertCommonNameOnly)
    {
#if qStroika_HasComponent_OpenSSL
        using namespace Cryptography::PKI;
        Debug::TraceContextBumper ctx{"::SelfSignedCertCommonNameOnly"};
        auto [pk, cert] = Certificate::New (Certificate::SelfSignedCertParams{.fSubject = {.fCommonName = "localhost"sv}});
        EXPECT_EQ (cert.GetSubject ().fCommonName, "localhost"sv);
        EXPECT_TRUE (cert.GetSubject ().fCountry.empty ());
        EXPECT_TRUE (cert.GetSubject ().fOrganization.empty ());
#else
        GTEST_SKIP () << "built without OpenSSL";
#endif
    }
}

namespace {
    GTEST_TEST (Foundation_Cryptography, PEMFileIO)
    {
#if qStroika_HasComponent_OpenSSL
        using namespace Cryptography::PKI;
        using Time::DateTime;
        using Traversal::Range;
        Debug::TraceContextBumper ctx{"::PEMFileIO"};

        {
            DateTime        now = DateTime{DateTime::Now ().As<time_t> ()}; // whole seconds, as a certificate's dates are
            Range<DateTime> validDates{now, now + Time::Duration{"P1Y"sv}, Traversal::eFullyClosed};

            String commonName = "localhost"sv;
            String company    = "MyCompany Inc."sv;
            auto [pk, cert]   = Certificate::New (Certificate::SelfSignedCertParams{
                .fValidDates = validDates, .fSubject = {.fCountry = "US"sv, .fOrganization = company, .fCommonName = commonName}});

            PEMFile::Ptr pem = PEMFile::New ({pk, cert});
            DbgTrace ("pem={}"_f, pem);

            {
                PEMFile::Ptr newPEMFile = PEMFile::New (pem.GetData ()); // force 'write' of old PEM file as data, and construct just from the PEM data bytes
                Certificate::Ptr certOut = newPEMFile.GetByType<Certificate::Ptr> ().FirstValue (nullptr);
                PrivateKey::Ptr  pkeyOut = newPEMFile.GetByType<PrivateKey::Ptr> ().FirstValue (nullptr);
                DbgTrace ("read from file: cert={}"_f, certOut);
                DbgTrace ("read from file: pkey={}"_f, pkeyOut);
                EXPECT_NE (pkeyOut, nullptr);
                EXPECT_EQ (certOut.GetSubject ().fCommonName, commonName);
                EXPECT_EQ (certOut.GetSubject ().fOrganization, company);
                EXPECT_EQ (certOut.GetValidDates (), validDates);
            }
        }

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
            PEMFile::Ptr     pem  = PEMFile::New (f);
            Certificate::Ptr cert = pem.GetByType<Certificate::Ptr> ().FirstValue (nullptr);
            PrivateKey::Ptr  pkey = pem.GetByType<PrivateKey::Ptr> ().FirstValue (nullptr);
            DbgTrace ("read from file: cert={}"_f, cert);
            DbgTrace ("read from file: pkey={}"_f, pkey);
            EXPECT_NE (pkey, nullptr);
            EXPECT_EQ (cert.GetSubject ().fCommonName, commonName);
            EXPECT_EQ (cert.GetSubject ().fOrganization, company);
        }
        catch (...) {
            Stroika::Frameworks::Test::WarnTestIssue ("openssl commandline tool failure (installed?): {}"_f(current_exception ()));
        }
#else
        GTEST_SKIP () << "built without OpenSSL";
#endif
    }
}

namespace {
    GTEST_TEST (Foundation_Cryptography, BasicSSLStream)
    {
#if qStroika_HasComponent_OpenSSL
        Debug::TraceContextBumper ctx{"::BasicSSLStream"};
        using namespace Cryptography::SSL;
        using namespace Cryptography::PKI;
        using namespace IO::Network;
        using namespace Streams;
        using namespace Execution;
        auto [pk, cert] = Certificate::New (Certificate::SelfSignedCertParams{
            .fSubject = {.fCountry = "US"sv, .fOrganization = "MyCompany Inc."sv, .fCommonName = "localhost"sv}});

        // Test doesn't matter if we do the read/write stuff in the client to the server or server to the client (could do both)
        bool writesInClient = false;

        // Test it doesn't matter which socket we treat as the 'client' and which we treat as the 'server'
        bool swapSockets = false;

#if qCompilerAndStdLib_NamedAutoLocalBindingNotCapturable_Buggy
        ConnectionOrientedStreamSocket::Ptr fromRawSocketBWA = nullptr;
        ConnectionOrientedStreamSocket::Ptr toRawSocketBWA   = nullptr;
        auto                                pkBWA            = pk;
        auto                                certBWA          = cert;
#endif

        auto runTest = [&] () {
            // both pairs equal - and can use EITHER as from and either as 'to'
            auto [fromRawSocket, toRawSocket] = ConnectionOrientedStreamSocket::NewPair (SocketAddress::INET);

#if qCompilerAndStdLib_NamedAutoLocalBindingNotCapturable_Buggy
            fromRawSocketBWA = fromRawSocket;
            toRawSocketBWA   = toRawSocket;
#endif

            if (swapSockets) {
                swap (fromRawSocket, toRawSocket);
            }

            auto doReaderSide = [] (Cryptography::SSL::SocketStream::Ptr p) {
                auto readingStream = BinaryToText::Reader::New (p);
                auto readData      = readingStream.ReadAll (); // waits for writer side to close
                EXPECT_EQ (readData, "Hello"sv);
            };
            auto doWriterSide = [] (Cryptography::SSL::SocketStream::Ptr p) {
                auto writingStream = TextToBinary::Writer::New (p);
                writingStream.Write ("Hello"sv);
                writingStream.Flush ();
                writingStream.Close (); // so ReadAll in doReaderSide doesn't block waiting for more data
            };

            // wrap sockets in SSL::SocketStream, and try basic reads/writes through SSL
            // Note these must run in separate threads for the SSL negotiation to work
            Thread::CleanupPtr clientThread{Thread::CleanupPtr::eDirectlyWait,
                                            Thread::New (
                                                [&] () {
                                                    ClientContext::Options clientOptions;
#if qCompilerAndStdLib_NamedAutoLocalBindingNotCapturable_Buggy
                                                    auto p = Cryptography::SSL::SocketStream::New (fromRawSocketBWA, clientOptions);
#else
                                                    auto p = Cryptography::SSL::SocketStream::New (fromRawSocket, clientOptions);
#endif
                                                    if (writesInClient) {
                                                        doWriterSide (p);
                                                    }
                                                    else {
                                                        doReaderSide (p);
                                                    }
                                                },
                                                Thread::eAutoStart, "client"sv)};
            Thread::CleanupPtr serverThread{Thread::CleanupPtr::eDirectlyWait,
                                            Thread::New (
                                                [&] () {
#if qCompilerAndStdLib_NamedAutoLocalBindingNotCapturable_Buggy
                                                    ServerContext::Options serverOptions{.fCertificate = make_tuple (pkBWA, certBWA)};
                                                    auto p = Cryptography::SSL::SocketStream::New (toRawSocketBWA, serverOptions);
#else
                                                    ServerContext::Options serverOptions{.fCertificate = make_tuple (pk, cert)};
                                                    auto p = Cryptography::SSL::SocketStream::New (toRawSocket, serverOptions);
#endif
                                                    if (writesInClient) {
                                                        doReaderSide (p);
                                                    }
                                                    else {
                                                        doWriterSide (p);
                                                    }
                                                },
                                                Thread::eAutoStart, "server"sv)};

            Thread::WaitForDone ({clientThread, serverThread});
            DbgTrace ("Test run completed"_f);
        };

        // try all 4 combinations
        writesInClient = false;
        swapSockets    = false;
        runTest ();

        writesInClient = false;
        swapSockets    = true;
        runTest ();

        writesInClient = true;
        swapSockets    = false;
        runTest ();

        writesInClient = true;
        swapSockets    = true;
        runTest ();
#else
        GTEST_SKIP () << "built without OpenSSL";
#endif
    }
}

#if qStroika_HasComponent_OpenSSL
namespace {
    GTEST_TEST (Foundation_Cryptography, SSLStreamWriteStillWorksAfterCloseRead_)
    {
        Debug::TraceContextBumper ctx{"SSLStreamWriteStillWorksAfterCloseRead_"};
        using namespace Streams;
        IO::Network::ConnectionOrientedStreamSocket::Ptr client = nullptr;
        IO::Network::ConnectionOrientedStreamSocket::Ptr server = nullptr;
        tie (client, server) = IO::Network::ConnectionOrientedStreamSocket::NewPair (IO::Network::SocketAddress::INET);
        Cryptography::SSL::ServerContext::Options serverOptions{
            .fCertificate = Cryptography::PKI::Certificate::New (Cryptography::PKI::Certificate::SelfSignedCertParams{
                .fSubject = {.fCountry = "US"sv, .fOrganization = "MyCompany Inc."sv, .fCommonName = "localhost"sv}})};
        // each side's handshake waits for the other's, so the server's side runs on its own thread
        optional<String>              serverReceived;
        Execution::Thread::CleanupPtr serverThread{Execution::Thread::CleanupPtr::eDirectlyWait,
                                                   Execution::Thread::New (
                                                       [&] () {
                                                           auto stream = Cryptography::SSL::SocketStream::New (server, serverOptions);
                                                           serverReceived = BinaryToText::Reader::New (stream).ReadAll (); // until the client's write side closes
                                                       },
                                                       Execution::Thread::eAutoStart)};
        auto                          stream = Cryptography::SSL::SocketStream::New (client, Cryptography::SSL::ClientContext::Options{});
        stream.CloseRead ();
        EXPECT_FALSE (stream.IsOpenRead ());
        EXPECT_TRUE (stream.IsOpenWrite ());
        stream.Write (as_bytes (span{"Hello"sv}));
        stream.CloseWrite ();
        Execution::Thread::WaitForDone ({serverThread});
        EXPECT_EQ (serverReceived, "Hello"sv);
    }
    GTEST_TEST (Foundation_Cryptography, SSLStreamHandshakeSeesAnAbort_)
    {
        Debug::TraceContextBumper                        ctx{"SSLStreamHandshakeSeesAnAbort_"};
        IO::Network::ConnectionOrientedStreamSocket::Ptr client = nullptr;
        IO::Network::ConnectionOrientedStreamSocket::Ptr server = nullptr;
        tie (client, server) = IO::Network::ConnectionOrientedStreamSocket::NewPair (IO::Network::SocketAddress::INET);
        Stroika::Frameworks::Test::ExpectAbortEnds (
            [&] () {
                // blocks: the handshake waits for the server's reply, and nothing on the server's end ever answers
                (void)Cryptography::SSL::SocketStream::New (client, Cryptography::SSL::ClientContext::Options{});
            },
            [&] () {
                // called only if the abort did not end the handshake: closing the server's end makes it fail, which ends it
                server.Close ();
            });
    }
    GTEST_TEST (Foundation_Cryptography, SSLStreamReadSeesAnAbort_)
    {
        Debug::TraceContextBumper                        ctx{"SSLStreamReadSeesAnAbort_"};
        IO::Network::ConnectionOrientedStreamSocket::Ptr client = nullptr;
        IO::Network::ConnectionOrientedStreamSocket::Ptr server = nullptr;
        tie (client, server) = IO::Network::ConnectionOrientedStreamSocket::NewPair (IO::Network::SocketAddress::INET);
        Cryptography::SSL::ServerContext::Options serverOptions{
            .fCertificate = Cryptography::PKI::Certificate::New (Cryptography::PKI::Certificate::SelfSignedCertParams{
                .fSubject = {.fCountry = "US"sv, .fOrganization = "MyCompany Inc."sv, .fCommonName = "localhost"sv}})};
        // the server's side, on its own thread (each side's handshake waits for the other's): it sends nothing till the test ends
        Execution::WaitableEvent      testOver;
        Execution::Thread::CleanupPtr serverThread{Execution::Thread::CleanupPtr::eDirectlyWait,
                                                   Execution::Thread::New (
                                                       [&] () {
                                                           auto stream = Cryptography::SSL::SocketStream::New (server, serverOptions);
                                                           testOver.Wait ();
                                                       },
                                                       Execution::Thread::eAutoStart)};
        // The client's handshake happens here, before ExpectAbortEnds, whose io makes only the call that blocks: an abort that
        // landed in the handshake would leave the server's handshake waiting forever for a client that has gone - and this
        // test waiting forever for the server's thread.
        auto stream = Cryptography::SSL::SocketStream::New (client, Cryptography::SSL::ClientContext::Options{});
        Stroika::Frameworks::Test::ExpectAbortEnds (
            [&] () {
                byte buf[10];
                (void)stream.ReadBlocking (span{buf}); // blocks: the server's side sends nothing
            },
            [&] () {
                // called only if the abort did not end the read: the server's thread ends and closes its stream, so the read
                // sees the end of the stream, and returns
                testOver.Set ();
            });
        testOver.Set ();
    }
    // A TLS stream's write to a connection the peer has closed throws - and raises no SIGPIPE, whose default action would end
    // this program (which leaves SIGPIPE's action as it is). Its writes reach the socket through OpenSSL, not the socket's own
    // Write. The first writes can succeed, till the peer's reset arrives.
    GTEST_TEST (Foundation_Cryptography, SSLStreamWriteToAPeerThatClosedThrows_)
    {
        Debug::TraceContextBumper                        ctx{"SSLStreamWriteToAPeerThatClosedThrows_"};
        IO::Network::ConnectionOrientedStreamSocket::Ptr client = nullptr;
        IO::Network::ConnectionOrientedStreamSocket::Ptr server = nullptr;
        tie (client, server) = IO::Network::ConnectionOrientedStreamSocket::NewPair (IO::Network::SocketAddress::INET);
        Cryptography::SSL::ServerContext::Options serverOptions{
            .fCertificate = Cryptography::PKI::Certificate::New (Cryptography::PKI::Certificate::SelfSignedCertParams{
                .fSubject = {.fCountry = "US"sv, .fOrganization = "MyCompany Inc."sv, .fCommonName = "localhost"sv}})};
        // the server's side, on its own thread (each side's handshake waits for the other's): it closes its end once connected
        Execution::Thread::CleanupPtr serverThread{Execution::Thread::CleanupPtr::eDirectlyWait,
                                                   Execution::Thread::New (
                                                       [&] () {
                                                           (void)Cryptography::SSL::SocketStream::New (server, serverOptions);
                                                           server.Close ();
                                                       },
                                                       Execution::Thread::eAutoStart)};
        auto                          stream = Cryptography::SSL::SocketStream::New (client, Cryptography::SSL::ClientContext::Options{});
        serverThread.Join ();
        const byte   kData_[1024]{};
        unsigned int failures = 0;
        for (Time::TimePointSeconds giveUpAt = Time::GetTickCount () + 10s; failures < 3 and Time::GetTickCount () < giveUpAt;) {
            try {
                stream.Write (span{kData_});
            }
            catch (const exception&) {
                ++failures;
            }
            Execution::Sleep (1ms);
        }
        EXPECT_EQ (failures, 3u);
    }
    // A TLS stream keeps open the socket it was made from: each end here lets go of its socket once its stream has it
    GTEST_TEST (Foundation_Cryptography, SSLStreamKeepsItsSocket_)
    {
        Debug::TraceContextBumper                        ctx{"SSLStreamKeepsItsSocket_"};
        IO::Network::ConnectionOrientedStreamSocket::Ptr client = nullptr;
        IO::Network::ConnectionOrientedStreamSocket::Ptr server = nullptr;
        tie (client, server) = IO::Network::ConnectionOrientedStreamSocket::NewPair (IO::Network::SocketAddress::INET);
        Cryptography::SSL::ServerContext::Options serverOptions{
            .fCertificate = Cryptography::PKI::Certificate::New (Cryptography::PKI::Certificate::SelfSignedCertParams{
                .fSubject = {.fCountry = "US"sv, .fOrganization = "MyCompany Inc."sv, .fCommonName = "localhost"sv}})};
        // the server's side, on its own thread (each side's handshake waits for the other's): it echoes what it reads
        Execution::Thread::CleanupPtr serverThread{Execution::Thread::CleanupPtr::eDirectlyWait,
                                                   Execution::Thread::New (
                                                       [&] () {
                                                           auto stream = Cryptography::SSL::SocketStream::New (server, serverOptions);
                                                           server      = nullptr;
                                                           byte buf[10];
                                                           stream.Write (stream.ReadBlocking (span{buf}));
                                                       },
                                                       Execution::Thread::eAutoStart)};
        auto                          stream = Cryptography::SSL::SocketStream::New (client, Cryptography::SSL::ClientContext::Options{});
        client                               = nullptr;
        const byte kData_[]{byte{1}, byte{2}, byte{3}};
        stream.Write (span{kData_});
        byte       buf[10];
        span<byte> received = stream.ReadBlocking (span{buf});
        EXPECT_TRUE (equal (received.begin (), received.end (), begin (kData_), end (kData_)));
    }
    // A TLS stream's non-blocking read reads the socket: it returns what has come, and nullopt only while nothing has
    GTEST_TEST (Foundation_Cryptography, SSLStreamReadNonBlocking_)
    {
        Debug::TraceContextBumper                        ctx{"SSLStreamReadNonBlocking_"};
        IO::Network::ConnectionOrientedStreamSocket::Ptr client = nullptr;
        IO::Network::ConnectionOrientedStreamSocket::Ptr server = nullptr;
        tie (client, server) = IO::Network::ConnectionOrientedStreamSocket::NewPair (IO::Network::SocketAddress::INET);
        Cryptography::SSL::ServerContext::Options serverOptions{
            .fCertificate = Cryptography::PKI::Certificate::New (Cryptography::PKI::Certificate::SelfSignedCertParams{
                .fSubject = {.fCountry = "US"sv, .fOrganization = "MyCompany Inc."sv, .fCommonName = "localhost"sv}})};
        const byte kData_[]{byte{1}, byte{2}, byte{3}};
        // the server's side, on its own thread (each side's handshake waits for the other's): it sends kData_ when told to
        Execution::WaitableEvent      send;
        Execution::Thread::CleanupPtr serverThread{Execution::Thread::CleanupPtr::eDirectlyWait,
                                                   Execution::Thread::New (
                                                       [&] () {
                                                           auto stream = Cryptography::SSL::SocketStream::New (server, serverOptions);
                                                           send.Wait ();
                                                           stream.Write (span{kData_});
                                                       },
                                                       Execution::Thread::eAutoStart)};
        auto                          stream = Cryptography::SSL::SocketStream::New (client, Cryptography::SSL::ClientContext::Options{});
        byte                          buf[10];
        EXPECT_FALSE (stream.ReadNonBlocking (span{buf}).has_value ()) << "nothing was sent yet";
        send.Set ();
        optional<span<byte>> received;
        for (Time::TimePointSeconds giveUpAt = Time::GetTickCount () + 10s; not received and Time::GetTickCount () < giveUpAt;) {
            if (auto r = stream.ReadNonBlocking (span{buf})) {
                received = *r;
            }
            Execution::Sleep (10ms);
        }
        ASSERT_TRUE (received.has_value ()) << "what the server sent was never read";
        EXPECT_TRUE (equal (received->begin (), received->end (), begin (kData_), end (kData_)));
    }
    // The two ends of a TLS connection made over a socket pair. A handshake waits for the other side's, so the server's side runs
    // on its own thread, which calls serverBody with its stream.
    struct SSLStreamPair_ {
        IO::Network::ConnectionOrientedStreamSocket::Ptr fClientSocket = nullptr;
        IO::Network::ConnectionOrientedStreamSocket::Ptr fServerSocket = nullptr;
        Execution::WaitableEvent                         fTestOver; // for a serverBody to wait for, when it has nothing more to do
        optional<Execution::Thread::CleanupPtr>          fServerThread;
        Cryptography::SSL::SocketStream::Ptr             fClientStream;

        SSLStreamPair_ (const function<void (Cryptography::SSL::SocketStream::Ptr)>& serverBody)
        {
            tie (fClientSocket, fServerSocket) = IO::Network::ConnectionOrientedStreamSocket::NewPair (IO::Network::SocketAddress::INET);
            Cryptography::SSL::ServerContext::Options serverOptions{
                .fCertificate = Cryptography::PKI::Certificate::New (Cryptography::PKI::Certificate::SelfSignedCertParams{
                    .fSubject = {.fCountry = "US"sv, .fOrganization = "MyCompany Inc."sv, .fCommonName = "localhost"sv}})};
            fServerThread.emplace (
                Execution::Thread::CleanupPtr::eDirectlyWait,
                Execution::Thread::New ([this, serverOptions,
                                         serverBody] () { serverBody (Cryptography::SSL::SocketStream::New (fServerSocket, serverOptions)); },
                                        Execution::Thread::eAutoStart));
            fClientStream = Cryptography::SSL::SocketStream::New (fClientSocket, Cryptography::SSL::ClientContext::Options{});
        }
        ~SSLStreamPair_ ()
        {
            fTestOver.Set ();
        }

        // Writes into the client's socket, bypassing its TLS stream, till the socket takes no more: the server's side reads nothing, so
        // what the client then sends waits for room. (What the server's side would read is garbage, as it is not TLS.)
        void FillTheClientsSendDirection ()
        {
            fClientSocket.SetSendTimeout (200ms);
            // The kernel's buffers can still grow, or drain a little, after a first wait for room times out: done when five waits
            // in a row time out, even for one byte.
            const byte kChunk_[16 * 1024]{};
            size_t     chunkSize = sizeof (kChunk_);
            for (unsigned int timedOutInARow = 0; timedOutInARow < 5;) {
                try {
                    fClientSocket.Write (span{kChunk_, chunkSize});
                    timedOutInARow = 0;
                }
                catch (const system_error& e) {
                    if (e.code () != errc::timed_out) {
                        throw;
                    }
                    ++timedOutInARow;
                    chunkSize = 1;
                }
            }
            fClientSocket.SetSendTimeout (nullopt); // the TLS stream's own writes wait on that timeout too
        }

        // Ends whatever a call on the client's stream is waiting for: the server's side ends, and closes its socket - which, with
        // data it never read, resets the connection
        void ResetTheConnection ()
        {
            fTestOver.Set ();
            fServerThread->Join ();
            fServerSocket.Close ();
        }
    };

    // A TLS stream's CloseWrite () sends close_notify without waiting for room: when the socket takes no more, Thread::Abort () ends it
    GTEST_TEST (Foundation_Cryptography, SSLStreamCloseWriteSeesAnAbort_)
    {
        Debug::TraceContextBumper ctx{"SSLStreamCloseWriteSeesAnAbort_"};
        SSLStreamPair_            pair{[&] (Cryptography::SSL::SocketStream::Ptr) { pair.fTestOver.Wait (); }};
        pair.FillTheClientsSendDirection ();
        // the OS can still find room for close_notify (@see IfTheCallReturns)
        Stroika::Frameworks::Test::ExpectAbortEnds ([&] () { pair.fClientStream.CloseWrite (); }, [&] () { pair.ResetTheConnection (); },
                                                    Stroika::Frameworks::Test::IfTheCallReturns::eSkipWithWarning);
        EXPECT_FALSE (pair.fClientStream.IsOpenWrite ()) << "an abort ends CloseWrite with the stream closed for writing all the same";
    }
    // After CloseWrite the peer reads the end of the stream - from close_notify, with the connection still open
    GTEST_TEST (Foundation_Cryptography, SSLStreamCloseWriteGivesThePeerAnEOF_)
    {
        Debug::TraceContextBumper ctx{"SSLStreamCloseWriteGivesThePeerAnEOF_"};
        optional<String>          serverReceived;
        bool                      serverSawEOFAgain{};
        SSLStreamPair_            pair{[&] (Cryptography::SSL::SocketStream::Ptr stream) {
            serverReceived = Streams::BinaryToText::Reader::New (stream).ReadAll (); // until close_notify
            byte buf[10];
            serverSawEOFAgain = stream.ReadBlocking (span{buf}).empty ();
        }};
        pair.fClientStream.Write (as_bytes (span{"Hello"sv}));
        pair.fClientStream.CloseWrite ();
        pair.fServerThread->Join ();
        EXPECT_EQ (serverReceived, "Hello"sv);
        EXPECT_TRUE (serverSawEOFAgain);
        EXPECT_FALSE (pair.fClientStream.IsOpenWrite ());
        EXPECT_TRUE (pair.fClientStream.IsOpenRead ());
    }
    // Destroying a TLS stream does not wait for room to send close_notify
    GTEST_TEST (Foundation_Cryptography, SSLStreamDestroyedWithTheSocketFullDoesNotBlock_)
    {
        Debug::TraceContextBumper ctx{"SSLStreamDestroyedWithTheSocketFullDoesNotBlock_"};
        SSLStreamPair_            pair{[&] (Cryptography::SSL::SocketStream::Ptr) { pair.fTestOver.Wait (); }};
        pair.FillTheClientsSendDirection ();
        Execution::WaitableEvent      destroyed;
        Execution::Thread::CleanupPtr destroyer{Execution::Thread::CleanupPtr::eDirectlyWait, Execution::Thread::New (
                                                                                                  [&] () {
                                                                                                      pair.fClientStream = nullptr;
                                                                                                      destroyed.Set ();
                                                                                                  },
                                                                                                  Execution::Thread::eAutoStart)};
        if (destroyed.WaitQuietly (5s) != Execution::WaitableEvent::WaitStatus::eTriggered) {
            ADD_FAILURE () << "destroying the stream is waiting for room in the socket";
            pair.ResetTheConnection (); // ends the wait
        }
    }
    // A TLS stream knows without waiting when it is at the end of the stream - the peer's close_notify - and when not
    GTEST_TEST (Foundation_Cryptography, SSLStreamIsAtEOFWithoutBlocking_)
    {
        Debug::TraceContextBumper ctx{"SSLStreamIsAtEOFWithoutBlocking_"};
        Execution::WaitableEvent  send;
        Execution::WaitableEvent  close;
        SSLStreamPair_            pair{[&] (Cryptography::SSL::SocketStream::Ptr stream) {
            send.Wait ();
            stream.Write (as_bytes (span{"Hello"sv}));
            close.Wait ();
            stream.CloseWrite ();
            pair.fTestOver.Wait ();
        }};
        auto                      pollForAnswer = [&] () {
            optional<bool> r;
            for (Time::TimePointSeconds giveUpAt = Time::GetTickCount () + 10s; not r and Time::GetTickCount () < giveUpAt;) {
                r = pair.fClientStream.IsAtEOF (Streams::NoDataAvailableHandling::eDontBlock);
                Execution::Sleep (10ms);
            }
            return r;
        };
        EXPECT_FALSE (pair.fClientStream.IsAtEOF (Streams::NoDataAvailableHandling::eDontBlock).has_value ()) << "nothing sent yet";
        send.Set ();
        EXPECT_EQ (pollForAnswer (), false) << "what the server sent is there to read";
        byte       buf[10];
        span<byte> got = pair.fClientStream.ReadBlocking (span{buf});
        EXPECT_EQ (got.size (), 5u);
        EXPECT_FALSE (pair.fClientStream.IsAtEOF (Streams::NoDataAvailableHandling::eDontBlock).has_value ())
            << "the server has not closed";
        close.Set ();
        EXPECT_EQ (pollForAnswer (), true) << "the server's close_notify is the end of the stream";
        EXPECT_TRUE (pair.fClientStream.ReadBlocking (span{buf}).empty ());
        EXPECT_EQ (pair.fClientStream.IsAtEOF (Streams::NoDataAvailableHandling::eDontBlock), true) << "still";
    }
    // What a TLS stream has left to read, read to its end (a failure fails the test, not hangs it)
    string SSLReadToTheEnd_ (SSLStreamPair_& pair)
    {
        pair.fClientSocket.SetReceiveTimeout (10s);
        string received;
        byte   buf[2];
        for (span<byte> r; not(r = pair.fClientStream.ReadBlocking (span{buf})).empty ();) {
            received.append (reinterpret_cast<const char*> (r.data ()), r.size ());
        }
        return received;
    }
    // A TLS stream the peer ends with close_notify reads to its end, and EndedCleanly () says it ended cleanly
    GTEST_TEST (Foundation_Cryptography, SSLStreamEndedCleanlyAtCloseNotify_)
    {
        Debug::TraceContextBumper ctx{"SSLStreamEndedCleanlyAtCloseNotify_"};
        SSLStreamPair_            pair{[&] (Cryptography::SSL::SocketStream::Ptr stream) {
            stream.Write (as_bytes (span{"Hello"sv}));
            stream.CloseWrite (); // close_notify
            pair.fTestOver.Wait ();
        }};
        EXPECT_FALSE (pair.fClientStream.EndedCleanly ()) << "not read to its end yet";
        EXPECT_EQ (SSLReadToTheEnd_ (pair), "Hello");
        EXPECT_TRUE (pair.fClientStream.EndedCleanly ());
    }
    // A TLS stream whose peer drops the connection without close_notify reads to its end too - all that came - but EndedCleanly ()
    // says it did not end cleanly: the data may have been cut short
    GTEST_TEST (Foundation_Cryptography, SSLStreamDroppedConnectionEndsButNotCleanly_)
    {
        Debug::TraceContextBumper ctx{"SSLStreamDroppedConnectionEndsButNotCleanly_"};
        SSLStreamPair_            pair{[&] (Cryptography::SSL::SocketStream::Ptr stream) {
            stream.Write (as_bytes (span{"Hello"sv}));
            pair.fServerSocket.Close (); // the connection closes under the stream, which then sends nothing: no close_notify
            pair.fTestOver.Wait ();
        }};
        EXPECT_EQ (SSLReadToTheEnd_ (pair), "Hello");
        EXPECT_FALSE (pair.fClientStream.EndedCleanly ());
    }
    // A certificate hierarchy made once with openssl (EC P-256, valid 100 years - so nothing here expires): a root CA, an
    // intermediate CA it issued, and a leaf for localhost the intermediate issued.
    constexpr char kRootCertPEM_[]         = R"(-----BEGIN CERTIFICATE-----
MIIB7TCCAZOgAwIBAgIUHApig/9UWvpr6sisFwvS4erBAWMwCgYIKoZIzj0EAwIw
QzELMAkGA1UEBhMCVVMxFTATBgNVBAoMDFN0cm9pa2EgVGVzdDEdMBsGA1UEAwwU
U3Ryb2lrYSBUZXN0IFJvb3QgQ0EwIBcNMjYxMjE2MTcxNTE0WhgPMjEyNjExMjIx
NzE1MTRaMEMxCzAJBgNVBAYTAlVTMRUwEwYDVQQKDAxTdHJvaWthIFRlc3QxHTAb
BgNVBAMMFFN0cm9pa2EgVGVzdCBSb290IENBMFkwEwYHKoZIzj0CAQYIKoZIzj0D
AQcDQgAEB/mTFwgafkeruCgfRB13KTEViTbTdgSczqp1ljJhEayFel6ltfkZlUkt
fixcL90N4h/49O4+JEAocLaEMr4Qp6NjMGEwHQYDVR0OBBYEFCbiOrUCMtNNVP4G
eU6baxQDG5geMB8GA1UdIwQYMBaAFCbiOrUCMtNNVP4GeU6baxQDG5geMA8GA1Ud
EwEB/wQFMAMBAf8wDgYDVR0PAQH/BAQDAgEGMAoGCCqGSM49BAMCA0gAMEUCIHiE
e1Vqfgxi1kdCFSi6T6TmFkG70NFdmbDt+Q6UCUFIAiEA4rDUCwU0Z6PhaaMf0nPo
BDQOBqyYogQ8eosAuIjR4Js=
-----END CERTIFICATE-----
)";
    constexpr char kIntermediateCertPEM_[] = R"(-----BEGIN CERTIFICATE-----
MIIB+DCCAZ6gAwIBAgIUf62Aw0or1zR49nNeQ7e8F6GxqVAwCgYIKoZIzj0EAwIw
QzELMAkGA1UEBhMCVVMxFTATBgNVBAoMDFN0cm9pa2EgVGVzdDEdMBsGA1UEAwwU
U3Ryb2lrYSBUZXN0IFJvb3QgQ0EwIBcNMjYxMjE2MTcxNTE0WhgPMjEyNjExMjIx
NzE1MTRaMEsxCzAJBgNVBAYTAlVTMRUwEwYDVQQKDAxTdHJvaWthIFRlc3QxJTAj
BgNVBAMMHFN0cm9pa2EgVGVzdCBJbnRlcm1lZGlhdGUgQ0EwWTATBgcqhkjOPQIB
BggqhkjOPQMBBwNCAAQLffBrMi/FuB8krh+Uv0jU1a5FSziHZA/igZw5vg1xX3w+
GqPzqwo4J3LX3DjRU5wIXjaWpxiDtBXVAhrflDO5o2YwZDASBgNVHRMBAf8ECDAG
AQH/AgEAMA4GA1UdDwEB/wQEAwIBBjAdBgNVHQ4EFgQU3UVrqZnZryjKRYusjcfU
N6LEqyYwHwYDVR0jBBgwFoAUJuI6tQIy001U/gZ5TptrFAMbmB4wCgYIKoZIzj0E
AwIDSAAwRQIgWrteIa45W84T/5hMfeeZMKutwcjdPqgzRRocPFHWr7ACIQCZe8XX
AIGTrLyfot/AKmMuVR2pBGEr/L1NG5Q3nUO1zQ==
-----END CERTIFICATE-----
)";
    constexpr char kLeafCertPEM_[]         = R"(-----BEGIN CERTIFICATE-----
MIICFDCCAbqgAwIBAgIUHG3pqTfn3Fpc8N9qtHJbjSafEtYwCgYIKoZIzj0EAwIw
SzELMAkGA1UEBhMCVVMxFTATBgNVBAoMDFN0cm9pa2EgVGVzdDElMCMGA1UEAwwc
U3Ryb2lrYSBUZXN0IEludGVybWVkaWF0ZSBDQTAgFw0yNjEyMTYxNzE1MTRaGA8y
MTI2MTEyMjE3MTUxNFowODELMAkGA1UEBhMCVVMxFTATBgNVBAoMDFN0cm9pa2Eg
VGVzdDESMBAGA1UEAwwJbG9jYWxob3N0MFkwEwYHKoZIzj0CAQYIKoZIzj0DAQcD
QgAE1RBcPGDjKzVzvHMiKFv6Vu1Er5aAWJYraw7fSY+nqqqPkcwXGlP+N1GHwUTw
CWmEEgfubABJt9T78jh9vMKJ26OBjDCBiTAJBgNVHRMEAjAAMAsGA1UdDwQEAwIH
gDATBgNVHSUEDDAKBggrBgEFBQcDATAaBgNVHREEEzARgglsb2NhbGhvc3SHBH8A
AAEwHQYDVR0OBBYEFJDo7/J+ViwrYRSwoM6td6g/P4S0MB8GA1UdIwQYMBaAFN1F
a6mZ2a8oykWLrI3H1DeixKsmMAoGCCqGSM49BAMCA0gAMEUCIFUykcY7ftIHHMLb
MZVgfuyGXWfN1oxSiLTPwuv6zqtbAiEAkS2stdW39SQLVVy4sj5b0tG1FB+zkKJ4
0EB/61se9lI=
-----END CERTIFICATE-----
)";
    constexpr char kLeafKeyPEM_[]          = R"(-----BEGIN PRIVATE KEY-----
MIGHAgEAMBMGByqGSM49AgEGCCqGSM49AwEHBG0wawIBAQQgUFylvwCRhjjQNmpB
V38nisw7Wn3nF27NkgEbje8n+LihRANCAATVEFw8YOMrNXO8cyIoW/pW7USvloBY
litrDt9Jj6eqqo+RzBcaU/43UYfBRPAJaYQSB+5sAEm31PvyOH28wonb
-----END PRIVATE KEY-----
)";

    // The result of a client trusting ONLY kRootCertPEM_ verifying what a server presenting the leaf - with chain after it - sends.
    struct ClientsViewOfServer_ {
        long   fVerifyResult;       // X509_V_OK, or why not
        size_t fCertificatesSent{}; // the certificates the server sent, the leaf included
    };
    ClientsViewOfServer_ ConnectTrustingOnlyTheRoot_ (const Sequence<Cryptography::PKI::Certificate::Ptr>& chain)
    {
        using namespace Cryptography::PKI;
        IO::Network::ConnectionOrientedStreamSocket::Ptr client = nullptr;
        IO::Network::ConnectionOrientedStreamSocket::Ptr server = nullptr;
        tie (client, server) = IO::Network::ConnectionOrientedStreamSocket::NewPair (IO::Network::SocketAddress::INET);
        Cryptography::SSL::ServerContext::Options serverOptions{
            .fCertificate = make_tuple (PEMFile::New (BLOB::FromRaw (kLeafKeyPEM_)).GetByType<PrivateKey::Ptr> ().FirstValue (nullptr),
                                        PEMFile::New (BLOB::FromRaw (kLeafCertPEM_)).GetByType<Certificate::Ptr> ().FirstValue (nullptr)),
            .fCertificateChain = chain};
        // each side's handshake waits for the other's, so the server's side runs on its own thread
        Execution::WaitableEvent      clientDone;
        Execution::Thread::CleanupPtr serverThread{Execution::Thread::CleanupPtr::eDirectlyWait,
                                                   Execution::Thread::New (
                                                       [&] () {
                                                           auto stream = Cryptography::SSL::SocketStream::New (server, serverOptions);
                                                           clientDone.Wait ();
                                                       },
                                                       Execution::Thread::eAutoStart)};
        auto                          onExit = Execution::Finally ([&] () noexcept { clientDone.Set (); });

        // Stroika's client context checks no certificate, so this client is OpenSSL's own - which, though told not to refuse
        // a certificate it cannot verify, still says (SSL_get_verify_result) whether it could
        unique_ptr<::SSL_CTX, decltype (&::SSL_CTX_free)> ctx{::SSL_CTX_new (::TLS_client_method ()), &::SSL_CTX_free};
        {
            BLOB rootPEM = BLOB::FromRaw (kRootCertPEM_);
            unique_ptr<::BIO, decltype (&::BIO_free)> bio{::BIO_new_mem_buf (rootPEM.begin (), static_cast<int> (rootPEM.size ())), &::BIO_free};
            unique_ptr<::X509, decltype (&::X509_free)> root{::PEM_read_bio_X509 (bio.get (), nullptr, nullptr, nullptr), &::X509_free};
            EXPECT_TRUE (root != nullptr);
            EXPECT_EQ (::X509_STORE_add_cert (::SSL_CTX_get_cert_store (ctx.get ()), root.get ()), 1);
        }
        ::SSL_CTX_set_verify (ctx.get (), SSL_VERIFY_NONE, nullptr);
        unique_ptr<::SSL, decltype (&::SSL_free)> ssl{::SSL_new (ctx.get ()), &::SSL_free};
        ::SSL_set_fd (ssl.get (), static_cast<int> (client.GetNativeSocket ()));
        int connectResult = 0;
        for (Time::TimePointSeconds giveUpAt = Time::GetTickCount () + 10s; Time::GetTickCount () < giveUpAt;) {
            connectResult = ::SSL_connect (ssl.get ());
            int e         = connectResult > 0 ? SSL_ERROR_NONE : ::SSL_get_error (ssl.get (), connectResult);
            if (e != SSL_ERROR_WANT_READ and e != SSL_ERROR_WANT_WRITE) {
                break;
            }
            Execution::Sleep (1ms);
        }
        EXPECT_EQ (connectResult, 1) << "the handshake failed";
        ClientsViewOfServer_ result{::SSL_get_verify_result (ssl.get ())};
        if (STACK_OF (X509) * sent{::SSL_get_peer_cert_chain (ssl.get ())}) {
            result.fCertificatesSent = static_cast<size_t> (sk_X509_num (sent));
        }
        return result;
    }
    GTEST_TEST (Foundation_Cryptography, SSLServerSendsItsCertificateChain_)
    {
        Debug::TraceContextBumper ctx{"SSLServerSendsItsCertificateChain_"};
        using namespace Cryptography::PKI;
        Certificate::Ptr intermediate = PEMFile::New (BLOB::FromRaw (kIntermediateCertPEM_)).GetByType<Certificate::Ptr> ().FirstValue (nullptr);
        {
            // without the intermediate, a client with only the root cannot tell the leaf is the root's
            ClientsViewOfServer_ v = ConnectTrustingOnlyTheRoot_ ({});
            EXPECT_EQ (v.fVerifyResult, X509_V_ERR_UNABLE_TO_GET_ISSUER_CERT_LOCALLY);
            EXPECT_EQ (v.fCertificatesSent, 1u);
        }
        {
            ClientsViewOfServer_ v = ConnectTrustingOnlyTheRoot_ ({intermediate});
            EXPECT_EQ (v.fVerifyResult, X509_V_OK);
            EXPECT_EQ (v.fCertificatesSent, 2u);
        }
    }
    // A PEM file holds any number of certificates and private keys, in any order - as a CA's chain file does
    GTEST_TEST (Foundation_Cryptography, PEMFileReadsEveryEntry_)
    {
        Debug::TraceContextBumper ctx{"PEMFileReadsEveryEntry_"};
        using namespace Cryptography::PKI;
        for (bool keyFirst : {true, false}) {
            string       text = keyFirst ? string{kLeafKeyPEM_} + kLeafCertPEM_ + kIntermediateCertPEM_ + kRootCertPEM_
                                         : string{kLeafCertPEM_} + kIntermediateCertPEM_ + kRootCertPEM_ + kLeafKeyPEM_;
            PEMFile::Ptr pem  = PEMFile::New (BLOB::FromRaw (text.data (), text.size ()));
            EXPECT_EQ (pem.GetByType<PrivateKey::Ptr> ().size (), 1u);
            Sequence<Certificate::Ptr> certs{pem.GetByType<Certificate::Ptr> ()};
            ASSERT_EQ (certs.size (), 3u);
            EXPECT_EQ (certs[0].GetSubject ().fCommonName, "localhost"sv);
            EXPECT_EQ (certs[1].GetSubject ().fCommonName, "Stroika Test Intermediate CA"sv);
            EXPECT_EQ (certs[2].GetSubject ().fCommonName, "Stroika Test Root CA"sv);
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
