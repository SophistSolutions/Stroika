/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#include "Stroika/Foundation/StroikaPreComp.h"

#include "Stroika/Foundation/Characters/Format.h"
#include "Stroika/Foundation/Characters/StringBuilder.h"
#include "Stroika/Foundation/Characters/ToString.h"
#include "Stroika/Foundation/DataExchange/BadFormatException.h"
#include "Stroika/Foundation/Execution/Throw.h"
#include "Stroika/Foundation/Memory/BlockAllocated.h"
#include "Stroika/Foundation/Streams/BinaryToText.h"
#include "Stroika/Foundation/Streams/StreamReader.h"
#include "Stroika/Foundation/Traversal/Generator.h"

#include "Reader.h"

using namespace Stroika::Foundation;
using namespace Stroika::Foundation::Characters::Literals;
using namespace Stroika::Foundation::DataExchange;
using namespace Stroika::Foundation::DataExchange::Variant;
using namespace Stroika::Foundation::DataExchange::Variant::CharacterDelimitedLines;
using namespace Stroika::Foundation::Streams;

using Characters::Character;
using Characters::String;
using Characters::StringBuilder;
using Containers::Sequence;
using Containers::Set;
using Memory::MakeSharedPtr;
using Traversal::Iterable;

// Set to 1 to turn on aggressive noisy DbgTrace in this module
#define USE_NOISY_TRACE_IN_THIS_MODULE_ 0

/*
 ********************************************************************************
 ************** DataExchange::::CharacterDelimitedLines::Reader *****************
 ********************************************************************************
 */

namespace {
    /*
     *  Reads the rows one at a time, each only when asked for.
     */
    class RowReader_ {
    public:
        RowReader_ (const InputStream::Ptr<Character>& in, const CharacterDelimitedLines::Reader::Options& options)
            : fOptions_{options} // A StreamReader, as in.ReadLine () reads a character at a time. What it reads ahead is not given back to 'in', which may not be
            // seekable.
            , fReader_{in, {.fSynchronizeToUnderlyingStream = false}}
        {
        }

    public:
        // nullopt if there are no more
        nonvirtual optional<Sequence<String>> ReadRow ()
        {
            String line = ReadLine_ ();
            if (line.empty ()) [[unlikely]] {
                return nullopt;
            }
            Sequence<String> row = fOptions_.fQuoteCharacter ? SplitLineWithQuotes_ (line) : SplitLine_ (line);
            ++fRowsRead_;
            if constexpr (USE_NOISY_TRACE_IN_THIS_MODULE_) {
                DbgTrace ("DataExchange::Variant::CharacterDelimitedLines::Reader: line={}, row={}"_f, line, row);
            }
            return row;
        }

    public:
        nonvirtual size_t GetRowsRead () const
        {
            return fRowsRead_;
        }

    private:
        // empty at the end of the stream
        nonvirtual String ReadLine_ ()
        {
            ++fLineNumber_;
            return fReader_.ReadLine ();
        }

    private:
        nonvirtual Sequence<String> SplitLine_ (const String& line) const
        {
            Sequence<String> tokens;
            if (fOptions_.fMergeDelimiters) {
                tokens = line.Tokenize (fOptions_.fColumnDelimiters);
            }
            else {
                size_t startOfToken = 0;
                for (size_t i = 0; i < line.size (); ++i) {
                    if (fOptions_.fColumnDelimiters.Contains (line[i])) {
                        tokens.Append (line.SubString (startOfToken, i));
                        startOfToken = i + 1;
                    }
                }
                tokens.Append (line.SubString (startOfToken)); // the last one, which no delimiter ends
            }
            if (fOptions_.fTrimTokens) {
                tokens = tokens.Map<Sequence<String>> ([] (const String& i) { return i.Trim (); });
            }
            return tokens;
        }

    private:
        /*
         *  As SplitLine_ (), where a column may be quoted. A quoted column may have a line break in it: then this reads the next line too.
         */
        nonvirtual Sequence<String> SplitLineWithQuotes_ (String line)
        {
            enum class State_ {
                eStartOfColumn, // nothing but whitespace so far
                eNotQuoted,
                eInsideQuotes,
                eQuoteInsideQuotes, // just after one: it closes the column, unless another follows
                eAfterQuotes,       // and whitespace
            };
            const Character    quote              = *fOptions_.fQuoteCharacter;
            const unsigned int startingLineNumber = fLineNumber_;
            State_             state              = State_::eStartOfColumn;
            Sequence<String>   row;
            StringBuilder      column;
            auto               endColumn = [&] () {
                bool quoted = state == State_::eQuoteInsideQuotes or state == State_::eAfterQuotes;
                row.Append (fOptions_.fTrimTokens and not quoted ? column.str ().Trim () : column.str ());
                column.clear ();
                state = State_::eStartOfColumn;
            };
            // where delimiters are merged, there is no column between two of them, nor after one that ends the line
            auto isMergedAway = [&] () { return fOptions_.fMergeDelimiters and state == State_::eStartOfColumn and column.empty (); };
            while (true) {
                for (Character c : line) {
                    if (state == State_::eInsideQuotes) {
                        if (c == quote) {
                            state = State_::eQuoteInsideQuotes;
                        }
                        else {
                            column.push_back (c);
                        }
                    }
                    else if (state == State_::eQuoteInsideQuotes and c == quote) {
                        column.push_back (c); // two stand for one
                        state = State_::eInsideQuotes;
                    }
                    else if (fOptions_.fColumnDelimiters.Contains (c)) {
                        if (not isMergedAway ()) {
                            endColumn ();
                        }
                    }
                    else if (c == quote and state == State_::eStartOfColumn and (fOptions_.fTrimTokens or column.empty ())) {
                        column.clear (); // of whitespace before the quote
                        state = State_::eInsideQuotes;
                    }
                    else if (state == State_::eQuoteInsideQuotes or state == State_::eAfterQuotes) {
                        if (not c.IsWhitespace ()) {
                            Execution::Throw (BadFormatException{"Text after a quoted column, before its delimiter"sv, fLineNumber_, nullopt, nullopt});
                        }
                        state = State_::eAfterQuotes;
                        if (not fOptions_.fTrimTokens) {
                            column.push_back (c);
                        }
                    }
                    else {
                        column.push_back (c);
                        if (not c.IsWhitespace ()) {
                            state = State_::eNotQuoted;
                        }
                    }
                }
                if (state != State_::eInsideQuotes) {
                    if (not isMergedAway ()) {
                        endColumn ();
                    }
                    return row;
                }
                line = ReadLine_ ();
                if (line.empty ()) {
                    Execution::Throw (BadFormatException{"A quoted column has no closing quote, in the row starting"sv, startingLineNumber,
                                                         nullopt, nullopt});
                }
            }
        }

    private:
        const CharacterDelimitedLines::Reader::Options fOptions_;
        StreamReader<Character>                        fReader_;
        unsigned int                                   fLineNumber_{0}; // of the last line read, the first being 1
        size_t                                         fRowsRead_{0};
    };
}

class CharacterDelimitedLines::Reader::Rep_ final : public Variant::Reader::_IRep, public Memory::UseBlockAllocationIfAppropriate<Rep_> {
public:
    const Options fOptions_;
    Rep_ (const Options& options)
        : fOptions_{options}
    {
        Require (not options.fQuoteCharacter or not options.fColumnDelimiters.Contains (*options.fQuoteCharacter));
    }
    virtual optional<filesystem::path> GetDefaultFileSuffix () const override
    {
        return ".txt"sv;
    }
    virtual VariantValue Read (const InputStream::Ptr<byte>& in) const override
    {
        return Read (Streams::BinaryToText::Reader::New (in));
    }
    virtual VariantValue Read (const InputStream::Ptr<Character>& in) const override
    {
        // @todo consider if this functional style is more clear than a nested for-loop. Was harder for me to
        // write this way, but that could be my inexperience... --LGP 2022-12-04
        return VariantValue{ReadMatrix (in).Map<Sequence<VariantValue>> ([] (const Sequence<String>& line) -> VariantValue {
            return VariantValue{line.Map<Iterable<VariantValue>> ([] (const String& i) { return VariantValue{i}; })};
        })};
    }
    nonvirtual Iterable<Sequence<String>> ReadMatrix (const InputStream::Ptr<Character>& in) const
    {
#if USE_NOISY_TRACE_IN_THIS_MODULE_
        Debug::TraceContextBumper ctx{"DataExchange::Variant::CharacterDelimitedLines::Reader::Rep_::ReadMatrix"};
#endif
        if (fOptions_.fMultiPass) {
            RowReader_                 rows{in, fOptions_};
            Sequence<Sequence<String>> result;
            while (optional<Sequence<String>> row = rows.ReadRow ()) {
                result.Append (*row);
            }
            return result;
        }
        // Every iteration reads from the same RowReader_, but counts for itself the rows it has had: if that differs, another iteration has
        // read on, and the row this one is to return next is gone.
        return Traversal::CreateGenerator<Sequence<String>> (
            [rows = MakeSharedPtr<RowReader_> (in, fOptions_), rowsSoFar = size_t{0}] () mutable -> optional<Sequence<String>> {
                Require (rowsSoFar == rows->GetRowsRead ()); // rows iterated more than once: that needs Options::fMultiPass
                ++rowsSoFar;
                return rows->ReadRow ();
            });
    }
};
CharacterDelimitedLines::Reader::Reader (const Options& options)
    : inherited{MakeSharedPtr<Rep_> (options)}
{
}

Iterable<Sequence<String>> CharacterDelimitedLines::Reader::ReadMatrix (const InputStream::Ptr<byte>& in) const
{
    return ReadMatrix (BinaryToText::Reader::New (in));
}

Iterable<Sequence<String>> CharacterDelimitedLines::Reader::ReadMatrix (const InputStream::Ptr<Character>& in) const
{
    return Debug::UncheckedDynamicCast<const Rep_&> (_ConstGetRep ()).ReadMatrix (in);
}
