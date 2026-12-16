/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#include "Stroika/Foundation/StroikaPreComp.h"

#if qStroika_HasComponent_zlib
#include <zlib.h>
#endif

#include "Stroika/Foundation/Characters/Format.h"
#include "Stroika/Foundation/DataExchange/Archive/Zip/Private_minizip_.h"
#include "Stroika/Foundation/DataExchange/BadFormatException.h"
#include "Stroika/Foundation/Debug/AssertExternallySynchronizedChecker.h"
#include "Stroika/Foundation/Streams/MemoryStream.h"

#include "Reader.h"

using namespace Stroika::Foundation;
using namespace Stroika::Foundation::Characters;
using namespace Stroika::Foundation::Containers;
using namespace Stroika::Foundation::DataExchange;
using namespace Stroika::Foundation::DataExchange::Archive;
using namespace Stroika::Foundation::Execution;
using namespace Stroika::Foundation::Streams;

using std::byte;

#if qStroika_HasComponent_zlib
using namespace Stroika::Foundation::DataExchange::Archive::Zip::Private_;

namespace {
    /*
     *  minizip's view of fInStream_. A callback keeps fInStream_'s exception and returns minizip's error value: unwinding through
     *  minizip would leak what it allocated around the call. RethrowStreamFailure () rethrows it once minizip has returned.
     */
    struct MyZipLibInStream_ final : zlib_filefunc64_def {
        InputStream::Ptr<byte> fInStream_;
        exception_ptr          fFailure_;
#if qStroika_Foundation_Debug_AssertionsChecked
        bool fOpened_{false};
#endif
        MyZipLibInStream_ (const InputStream::Ptr<byte>& in)
            : fInStream_{in}
        {
            this->zopen64_file = [] (voidpf opaqueStream, const void* /*filename*/, int /*mode*/) -> voidpf {
                MyZipLibInStream_* myThis = reinterpret_cast<MyZipLibInStream_*> (opaqueStream);
#if qStroika_Foundation_Debug_AssertionsChecked
                Assert (not myThis->fOpened_);
                myThis->fOpened_ = true;
#endif
                return myThis;
            };
            this->zread_file = [] (voidpf opaqueStream, [[maybe_unused]] voidpf stream, void* buf, uLong size) -> uLong {
                Require (opaqueStream == stream); // our use is one stream per zlib_filefunc64_def object
                MyZipLibInStream_* myThis = reinterpret_cast<MyZipLibInStream_*> (opaqueStream);
#if qStroika_Foundation_Debug_AssertionsChecked
                Assert (myThis->fOpened_);
#endif
                return myThis->Guarded_ (
                    [&] () {
                        size_t sz = myThis->fInStream_.ReadBlocking (span{reinterpret_cast<byte*> (buf), size}).size ();
                        Assert (sz <= size);
                        return static_cast<uLong> (sz);
                    },
                    uLong{0});
            };
            this->zwrite_file = [] (voidpf /*opaque*/, voidpf /*stream*/, const void* /*buf*/, uLong /*size*/) -> uLong {
                RequireNotReached (); // read only zip
                return static_cast<uLong> (UNZ_PARAMERROR);
            };
            this->ztell64_file = [] (voidpf opaqueStream, [[maybe_unused]] voidpf stream) -> ZPOS64_T {
                Require (opaqueStream == stream); // our use is one stream per zlib_filefunc64_def object
                MyZipLibInStream_* myThis = reinterpret_cast<MyZipLibInStream_*> (opaqueStream);
#if qStroika_Foundation_Debug_AssertionsChecked
                Assert (myThis->fOpened_);
#endif
                return myThis->Guarded_ ([&] () { return ZPOS64_T{myThis->fInStream_.GetOffset ()}; }, static_cast<ZPOS64_T> (-1));
            };
            this->zseek64_file = [] (voidpf opaqueStream, [[maybe_unused]] voidpf stream, ZPOS64_T offset, int origin) -> long {
                Require (opaqueStream == stream); // our use is one stream per zlib_filefunc64_def object
                MyZipLibInStream_* myThis = reinterpret_cast<MyZipLibInStream_*> (opaqueStream);
#if qStroika_Foundation_Debug_AssertionsChecked
                Assert (myThis->fOpened_);
#endif
                Whence whence;
                switch (origin) {
                    case ZLIB_FILEFUNC_SEEK_SET:
                        whence = eFromStart;
                        break;
                    case ZLIB_FILEFUNC_SEEK_CUR:
                        whence = eFromCurrent;
                        break;
                    case ZLIB_FILEFUNC_SEEK_END:
                        whence = eFromEnd;
                        break;
                    default:
                        AssertNotReached ();
                        return UNZ_PARAMERROR;
                }
                return myThis->Guarded_ (
                    [&] () {
                        myThis->fInStream_.SeekBlocking (whence, offset);
                        return long{UNZ_OK};
                    },
                    -1L);
            };
            this->zclose_file = [] ([[maybe_unused]] voidpf opaqueStream, [[maybe_unused]] voidpf stream) -> int {
#if qStroika_Foundation_Debug_AssertionsChecked
                Require (opaqueStream == stream); // our use is one stream per zlib_filefunc64_def object
                MyZipLibInStream_* myThis = reinterpret_cast<MyZipLibInStream_*> (opaqueStream);
                Assert (myThis->fOpened_);
                myThis->fOpened_ = false;
#endif
                return UNZ_OK;
            };
            this->zerror_file = [] (voidpf opaqueStream, [[maybe_unused]] voidpf stream) -> int {
                Require (opaqueStream == stream); // our use is one stream per zlib_filefunc64_def object
                MyZipLibInStream_* myThis = reinterpret_cast<MyZipLibInStream_*> (opaqueStream);
#if qStroika_Foundation_Debug_AssertionsChecked
                Assert (myThis->fOpened_);
#endif
                return myThis->fFailure_ == nullptr ? 0 : -1; // minizip asks after a short read: an error, or the end?
            };
            this->opaque = this;
        }
        ~MyZipLibInStream_ ()
        {
#if qStroika_Foundation_Debug_AssertionsChecked
            Assert (not fOpened_);
#endif
        }
        void RethrowStreamFailure ()
        {
            if (exception_ptr e = exchange (fFailure_, nullptr)) [[unlikely]] {
                Execution::ReThrow (e);
            }
        }

    private:
        /*
         *  f (), or failed if it throws - its exception kept for RethrowStreamFailure (). Once one has, every call fails, so
         *  minizip goes no further on what it read.
         */
        template <typename T>
        T Guarded_ (const invocable auto& f, T failed) noexcept
        {
            if (fFailure_ == nullptr) {
                try {
                    return f ();
                }
                catch (...) {
                    fFailure_ = current_exception ();
                }
            }
            return failed;
        }
    };
}

namespace {

    struct Rep_ final : public Reader::IRep {
        mutable MyZipLibInStream_ fInSeekStream_;
        unzFile                   fZipFile_;
        // a WriteContext even in a const method: each moves fZipFile_'s cursor (current entry, inflate state, fInSeekStream_)
        mutable Debug::AssertExternallySynchronizedChecker fThisAssertExternallySynchronized_;

        Rep_ (const InputStream::Ptr<byte>& in)
            : fInSeekStream_{in}
            , fZipFile_{unzOpen2_64 ("", &fInSeekStream_)}
        {
            if (fZipFile_ == nullptr) [[unlikely]] {
                fInSeekStream_.RethrowStreamFailure ();
                static const Execution::Exception<runtime_error> kException_{"failed to open zipfile"sv};
                Throw (kException_);
            }
        }
        ~Rep_ ()
        {
            AssertNotNull (fZipFile_);
            unzClose (fZipFile_);
        }
        // after a call into minizip: what a stream callback threw, else what err says
        void ThrowIfFailed_ (int err, const String& doing) const
        {
            fInSeekStream_.RethrowStreamFailure ();
            if (err != UNZ_OK) [[unlikely]] {
                Throw (Execution::Exception<runtime_error>{Format ("error {} with zipfile in {}"_f, err, doing)});
            }
        }
        /*
         *  Calls f with each entry's name (its UTF-8 bytes), from the first entry - wherever the last call left the current one -
         *  until f returns true; that entry is then the current one. Returns whether f did.
         *
         *  Not minizip's unzLocateFile_, which refuses a name of 256 bytes or more.
         */
        bool ForEachEntry_ (const invocable<string_view> auto& f) const
        {
            unz_global_info64 gi;
            ThrowIfFailed_ (unzGetGlobalInfo64 (fZipFile_, &gi), "unzGetGlobalInfo64"sv);
            string nameBuf (numeric_limits<uint16_t>::max (), '\0'); // holds any entry's name: its length is a 16-bit field (APPNOTE 4.4.10)
            for (ZPOS64_T i = 0; i < gi.number_entry; ++i) {
                ThrowIfFailed_ (i == 0 ? unzGoToFirstFile (fZipFile_) : unzGoToNextFile_ (fZipFile_), "unzGoToFirstFile/unzGoToNextFile_"sv);
                unz_file_info64 fileInfo;
                ThrowIfFailed_ (unzGetCurrentFileInfo64 (fZipFile_, &fileInfo, nameBuf.data (), static_cast<uLong> (nameBuf.size ()),
                                                         nullptr, 0, nullptr, 0),
                                "unzGetCurrentFileInfo64"sv);
                Assert (fileInfo.size_filename <= nameBuf.size ());
                // by its length: minizip adds no NUL to a name that fills nameBuf
                if (f (string_view{nameBuf.data (), static_cast<size_t> (fileInfo.size_filename)})) {
                    return true;
                }
            }
            return false;
        }
        virtual Set<String> GetContainedFiles () const override
        {
            Debug::AssertExternallySynchronizedChecker::WriteContext declareContext{fThisAssertExternallySynchronized_};
            Set<String>                                              result;
            ForEachEntry_ ([&] (string_view name) {
                if (not name.ends_with ('/')) { // only list files - not directories for now
                    // From https://pkware.cachefly.net/webdocs/casestudies/APPNOTE.TXT, must check bit 11 to see if really unicode, but not sure what code page if not unicode so just assume unicode!
#if qCompilerAndStdLib_span_requires_explicit_type_for_BLOBCVT_Buggy
                    result.Add (String::FromUTF8 (span<const char>{name}));
#else
                    result.Add (String::FromUTF8 (span{name}));
#endif
                }
                return false;
            });
#if 0
        // Keep temporarily, because we will want a traversal variant that captures this extra info
        uLong i;
        unz_global_info64 gi;
        int err;

        err = unzGetGlobalInfo64(uf, &gi);
        if (err != UNZ_OK)
            printf("error %d with zipfile in unzGetGlobalInfo \n", err);
        printf("  Length  Method     Size Ratio   Date    Time   CRC-32     Name\n");
        printf("  ------  ------     ---- -----   ----    ----   ------     ----\n");
        for (i = 0; i < gi.number_entry; ++i) {
            char filename_inzip[256];
            unz_file_info64 file_info;
            uLong ratio = 0;
            const char* string_method;
            char charCrypt = ' ';
            err = unzGetCurrentFileInfo64(uf, &file_info, filename_inzip, sizeof(filename_inzip), NULL, 0, NULL, 0);
            if (err != UNZ_OK) {
                printf("error %d with zipfile in unzGetCurrentFileInfo\n", err);
                break;
            }
            if (file_info.uncompressed_size > 0)
                ratio = (uLong)((file_info.compressed_size * 100) / file_info.uncompressed_size);

            /* display a '*' if the file is crypted */
            if ((file_info.flag & 1) != 0)
                charCrypt = '*';

            if (file_info.compression_method == 0)
                string_method = "Stored";
            else if (file_info.compression_method == Z_DEFLATED) {
                uInt iLevel = (uInt)((file_info.flag & 0x6) / 2);
                if (iLevel == 0)
                    string_method = "Defl:N";
                else if (iLevel == 1)
                    string_method = "Defl:X";
                else if ((iLevel == 2) or (iLevel == 3))
                    string_method = "Defl:F"; /* 2:fast , 3 : extra fast*/
            }
            else if (file_info.compression_method == Z_BZIP2ED) {
                string_method = "BZip2 ";
            }
            else
                string_method = "Unkn. ";

            Display64BitsSize(file_info.uncompressed_size, 7);
            printf("  %6s%c", string_method, charCrypt);
            Display64BitsSize(file_info.compressed_size, 7);
            printf(" %3lu%%  %2.2lu-%2.2lu-%2.2lu  %2.2lu:%2.2lu  %8.8lx   %s\n",
                   ratio,
                   (uLong)file_info.tmu_date.tm_mon + 1,
                   (uLong)file_info.tmu_date.tm_mday,
                   (uLong)file_info.tmu_date.tm_year % 100,
                   (uLong)file_info.tmu_date.tm_hour, (uLong)file_info.tmu_date.tm_min,
                   (uLong)file_info.crc, filename_inzip);
            if ((i + 1) < gi.number_entry) {
                err = unzGoToNextFile_ (uf);
                if (err != UNZ_OK) {
                    printf("error %d with zipfile in unzGoToNextFile\n", err);
                    break;
                }
            }
        }

        for (unsigned int i = 0; i < fDB_.NumFiles; i++) {
            if (not SzArEx_IsDir (&fDB_, i)) {
                size_t nameLen = ::SzArEx_GetFileNameUtf16 (&fDB_, i, nullptr);
                if (nameLen < 1) {
                    break;
                }
                Memory::StackBuffer<char16_t> fileName {Memory::eUninitiialized, nameLen};
                size_t z = ::SzArEx_GetFileNameUtf16 (&fDB_, i, reinterpret_cast<UInt16*> (&fileName[0]));
                result.Add (String{&fileName[0]});
            }
        }
#endif
            return result;
        }
        virtual InputStream::Ptr<byte> GetSource () const override
        {
            return fInSeekStream_.fInStream_;
        }
        virtual Memory::BLOB GetData (const String& fileName) const override
        {
            Debug::AssertExternallySynchronizedChecker::WriteContext declareContext{fThisAssertExternallySynchronized_};
            // See comments in GetContainedFiles about filename character encoding
            string fileNameUTF8 = fileName.AsUTF8<string> ();
            if (not ForEachEntry_ ([&] (string_view name) { return name == fileNameUTF8; })) [[unlikely]] {
                Throw (Execution::Exception<runtime_error>{Format ("File '{}' not found"_f, fileName)});
            }
            unz_file_info64 fileInfo;
            ThrowIfFailed_ (unzGetCurrentFileInfo64 (fZipFile_, &fileInfo, nullptr, 0, nullptr, 0, nullptr, 0), "unzGetCurrentFileInfo64"sv);
            if (fileInfo.compression_method != 0 and fileInfo.compression_method != Z_DEFLATED) [[unlikely]] {
                Throw (Execution::Exception<runtime_error>{Format ("File '{}' uses compression method {}; this reader reads only stored (0) and deflated (8)"_f,
                                                                   fileName, fileInfo.compression_method)});
            }
            const char* password = nullptr;
            ThrowIfFailed_ (unzOpenCurrentFilePassword (fZipFile_, password), "unzOpenCurrentFilePassword"sv);
            MemoryStream::Ptr<byte> tmpBuf = MemoryStream::New<byte> ();
            try {
                int err;
                do {
                    Stroika_ATTRIBUTE_INDETERMINATE byte buf[10 * 1024];
                    err = unzReadCurrentFile_ (fZipFile_, buf, static_cast<unsigned int> (std::size (buf)));
                    if (err < 0) [[unlikely]] {
                        fInSeekStream_.RethrowStreamFailure ();
                        Throw (Execution::Exception<runtime_error>{Format ("File '{}' error {} extracting"_f, fileName, err)});
                    }
                    else if (err > 0) {
                        Assert (static_cast<size_t> (err) <= std::size (buf));
                        tmpBuf.Write (span{buf, static_cast<size_t> (err)});
                    }
                } while (err > 0);
            }
            catch (...) {
                unzCloseCurrentFile_ (fZipFile_);
                throw;
            }
            // closing checks what was read against the entry's CRC
            if (int err = unzCloseCurrentFile_ (fZipFile_); err == UNZ_CRCERROR) [[unlikely]] {
                Throw (BadFormatException{Format ("File '{}' is damaged: its CRC does not match"_f, fileName)});
            }
            else {
                ThrowIfFailed_ (err, "unzCloseCurrentFile_"sv);
            }
            return tmpBuf.As<Memory::BLOB> ();
        }
    };
}

/*
 ********************************************************************************
 ***************** DataExchange::Archive::Zip::Reader::New **********************
 ********************************************************************************
 */

Archive::Reader::Ptr Archive::Zip::Reader::New (const InputStream::Ptr<byte>& readFrom)
{
    return Archive::Reader::Ptr{Memory::MakeSharedPtr<Rep_> (readFrom)};
}
#endif
