/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#include "Stroika/Frameworks/StroikaPreComp.h"

#include <iostream>

#include "Stroika/Foundation/Characters/ToString.h"
#include "Stroika/Foundation/DataExchange/Archive/Reader.h"
#include "Stroika/Foundation/DataExchange/Archive/Writer.h"
#if qStroika_HasComponent_LZMA
#include "Stroika/Foundation/DataExchange/Archive/7z/Reader.h"
#endif
#if qStroika_HasComponent_zlib
#include "Stroika/Foundation/DataExchange/Archive/Zip/Reader.h"
#include "Stroika/Foundation/DataExchange/Archive/Zip/Writer.h"
#endif
#include "Stroika/Foundation/Debug/Trace.h"
#include "Stroika/Foundation/Debug/Visualizations.h"
#include "Stroika/Foundation/Execution/CommandLine.h"
#include "Stroika/Foundation/IO/FileSystem/FileInputStream.h"
#include "Stroika/Foundation/IO/FileSystem/FileOutputStream.h"
#include "Stroika/Foundation/IO/FileSystem/PathName.h"
#include "Stroika/Foundation/Streams/BinaryToText.h"
#include "Stroika/Foundation/Streams/MemoryStream.h"

using namespace std;

using namespace Stroika::Foundation;
using namespace Stroika::Foundation::Characters;
#if qStroika_HasComponent_LZMA || qStroika_HasComponent_zlib
using namespace Stroika::Foundation::DataExchange;
#endif
using namespace Stroika::Foundation::Execution;
using namespace Stroika::Foundation::Streams;

using Containers::Sequence;
using Memory::BLOB;

namespace {
    struct Options_ {
        enum class Operation {
            eList,
            eExtract,
            eCreate,
            eUpdate
        };
        Operation                  fOperation;
        filesystem::path           fArchiveFileName;
        filesystem::path           fOutputDirectory; // applies only if extract
        optional<Sequence<String>> fFiles2Add;
        optional<bool>             fNoFailOnMissingLibrary; // for regression tests
    };

    using StandardCommandLineOptions::kHelp;

    const CommandLine::Option kNoFailOnMissingO_{.fLongName       = "no-fail-on-missing-library"sv,
                                                 .fHelpOptionText = "just warns when we fail because of missing library"sv};
    const CommandLine::Option kListO_{.fLongName = "list"sv, .fHelpOptionText = "prints all the files in the argument archive"sv};
    const CommandLine::Option kCreateO_{.fLongName = "create"sv, .fHelpOptionText = "creates the argument ARCHIVE-FILE and adds the argument FILE(s) to it"sv};
    const CommandLine::Option kExtractO_{
        .fLongName = "extract"sv, .fHelpOptionText = "extracts all the files from the argument ARCHIVE-FILE to the directory given by --outputDirectory"sv};
    const CommandLine::Option kUpdateO_{.fLongName = "update"sv,
                                        .fHelpOptionText = "adds the argument FILE(s) to the argument ARCHIVE-FILE (not yet implemented)"sv};
    const CommandLine::Option kArchiveFileO_{
        .fRequired       = true,
        .fHelpArgName    = "ARCHIVE-FILE"sv,
        .fHelpOptionText = "ARCHIVE-FILE can be the single character - to designate stdin"sv // NYI stdin part...
    };
    const CommandLine::Option kOtherFilenamesO_{
        .fRepeatable  = true,
        .fHelpArgName = "FILE"sv,
    };
    const CommandLine::Option kOutputDirO_{
        .fLongName = "outputDirectory"sv, .fSupportsArgument = true, .fDefaultArgument = "."sv, .fHelpOptionText = "Where --extract writes the files"sv};

    const initializer_list<CommandLine::Option> kAllOptions_{
        kHelp, kNoFailOnMissingO_, kListO_, kCreateO_, kExtractO_, kUpdateO_, kOutputDirO_, kArchiveFileO_, kOtherFilenamesO_,
    };

    // Emits errors to stderr, and Usage, etc, if needed, and not Optional<> has_value()
    optional<Options_> ParseOptions_ (const CommandLine& cmdLine, const CommandLine::OptionValues& args)
    {
        Options_ result{};
        if (Sequence<CommandLine::Option>{kListO_, kCreateO_, kExtractO_, kUpdateO_}
                .Where ([&] (const CommandLine::Option& o) { return args.Has (o); })
                .size () > 1) {
            cerr << "Only one operation at a time: --list, --create, --extract or --update" << endl;
            cerr << cmdLine.GenerateUsage (kAllOptions_);
            return optional<Options_>{};
        }
        if (args.Has (kListO_)) {
            result.fOperation = Options_::Operation::eList;
        }
        else if (args.Has (kCreateO_)) {
            result.fOperation = Options_::Operation::eCreate;
        }
        else if (args.Has (kExtractO_)) {
            result.fOperation = Options_::Operation::eExtract;
        }
        else if (args.Has (kUpdateO_)) {
            result.fOperation = Options_::Operation::eUpdate;
        }
        else {
            cerr << "Missing operation" << endl;
            cerr << cmdLine.GenerateUsage (kAllOptions_);
            return optional<Options_>{};
        }
        result.fArchiveFileName = Memory::ValueOf (args.GetArgument<filesystem::path> (kArchiveFileO_));
        result.fFiles2Add       = args.GetArguments (kOtherFilenamesO_);
        result.fOutputDirectory = args.GetArgumentValue<filesystem::path> (kOutputDirO_);
        // @todo add more.. - update support etc...
        result.fNoFailOnMissingLibrary = args.Has (kNoFailOnMissingO_);
        return result;
    }
}

namespace {
    DataExchange::Archive::Reader::Ptr OpenArchive_ ([[maybe_unused]] const filesystem::path& archiveName)
    {
// @todo - must support other formats, have a registry, and autodetect
#if qStroika_HasComponent_LZMA
        if (String{archiveName}.EndsWith (".7z"sv, Characters::eCaseInsensitive)) {
            return Archive::_7z::Reader::New (IO::FileSystem::FileInputStream::New (archiveName));
        }
#endif
#if qStroika_HasComponent_zlib
        if (String{archiveName}.EndsWith (".zip"sv, Characters::eCaseInsensitive)) {
            return Archive::Zip::Reader::New (IO::FileSystem::FileInputStream::New (archiveName));
        }
#endif
        Throw (Exception{"Unrecognized format"sv});
    }
}

namespace {
    DataExchange::Archive::Writer::Ptr CreateWritingArchive_ ([[maybe_unused]] const filesystem::path& archiveName)
    {
#if qStroika_HasComponent_zlib
        // for now require just zip
        if (String{archiveName}.EndsWith (".zip"sv, Characters::eCaseInsensitive)) {
            return DataExchange::Archive::Zip::Writer::New (IO::FileSystem::FileOutputStream::New (archiveName));
        }
#endif
        Throw (Exception{"Unrecognized format"sv});
    }
}

namespace {
    void ListArchive_ (const filesystem::path& archiveName)
    {
        for (String i : OpenArchive_ (archiveName).GetContainedFiles ()) {
            cout << i << endl;
        }
    }
    void ExtractArchive_ (const filesystem::path& archiveName, const filesystem::path& toDirectory)
    {
        Debug::TraceContextBumper ctx{"ExtractArchive_",
                                      Stroika_Foundation_Debug_OptionalizeTraceArgs ("(archiveName={}, toDir={})"_f, archiveName, toDirectory)};
        DataExchange::Archive::Reader::Ptr archive{OpenArchive_ (archiveName)};
        for (String i : archive.GetContainedFiles ()) {
            String           srcFileName = i;
            filesystem::path trgFileName = toDirectory / srcFileName.As<filesystem::path> ();
            BLOB             b           = archive.GetData (srcFileName);
            create_directories (trgFileName.parent_path ());
            IO::FileSystem::FileOutputStream::Ptr ostream = IO::FileSystem::FileOutputStream::New (trgFileName);
            ostream.Write (b);
        }
    }
    void CreateArchive_ (const filesystem::path& archiveName, const Sequence<String>& files2Add)
    {
        Debug::TraceContextBumper ctx{"CreateArchive_",
                                      Stroika_Foundation_Debug_OptionalizeTraceArgs ("(archiveName={}, files2Add={})"_f, archiveName, files2Add)};
        DataExchange::Archive::Writer::Ptr archive = CreateWritingArchive_ (archiveName);
        for (String f2a : files2Add) {
            archive.Add (f2a, IO::FileSystem::FileInputStream::New (f2a.As<filesystem::path> ()).ReadAll ());
        }
    }
}

int main (int argc, const char* argv[])
{
    try {
        CommandLine               cmdLine{argc, argv};
        Debug::TraceContextBumper ctx{"main", "argv={}"_f, cmdLine};

        CommandLine::ExpectedOptionValues args = cmdLine.ApplyOptionsQuietly (kAllOptions_);
        if (not args) {
            cerr << ToString (args.error ()) << endl;
            cerr << cmdLine.GenerateUsage (kAllOptions_);
            return EXIT_FAILURE;
        }
        if (args->Has (kHelp)) {
            cerr << cmdLine.GenerateUsage (kAllOptions_);
            return EXIT_SUCCESS;
        }

        optional<Options_> o = ParseOptions_ (cmdLine, *args);
        if (not o) {
            return EXIT_FAILURE;
        }
        try {
            switch (o->fOperation) {
                case Options_::Operation::eList:
                    ListArchive_ (o->fArchiveFileName);
                    break;
                case Options_::Operation::eExtract:
                    ExtractArchive_ (o->fArchiveFileName, o->fOutputDirectory);
                    break;
                case Options_::Operation::eCreate:
                    CreateArchive_ (o->fArchiveFileName, o->fFiles2Add.value_or (Sequence<String>{}));
                    break;
                default:
                    cerr << "that option NYI" << endl;
                    return EXIT_FAILURE;
            }
        }
        catch (...) {
#if not qStroika_HasComponent_LZMA or not qStroika_HasComponent_zlib
            // this build cannot read every archive format: the regression tests pass --no-fail-on-missing-library for that
            if (o->fNoFailOnMissingLibrary.value_or (false) and Characters::ToString (current_exception ()).Contains ("Unrecognized format"sv)) {
                cerr << "{} - ignored (--no-fail-on-missing-library)"_f(current_exception ()) << endl;
                return EXIT_SUCCESS;
            }
#endif
            throw; // the outer catch reports it
        }
        return EXIT_SUCCESS;
    }
    catch (...) {
        IgnoreExceptionsForCall (cerr << endl << "EXCEPTION: {}"_f(current_exception ()) << endl);
        return EXIT_FAILURE;
    }
}
