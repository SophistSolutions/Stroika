/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#include "Stroika/Foundation/StroikaPreComp.h"

#include "Stroika/Foundation/Characters/Format.h"
#include "Stroika/Foundation/Characters/ToString.h"
#include "Stroika/Foundation/DataExchange/BadFormatException.h"
#include "Stroika/Foundation/Memory/BlockAllocated.h"
#include "Stroika/Foundation/Streams/BinaryToText.h"
#include "Stroika/Foundation/Streams/StreamReader.h"

#include "Reader.h"

using namespace Stroika::Foundation;
using namespace Stroika::Foundation::Characters::Literals;
using namespace Stroika::Foundation::DataExchange;
using namespace Stroika::Foundation::DataExchange::Variant;
using namespace Stroika::Foundation::DataExchange::Variant::CharacterDelimitedLines;
using namespace Stroika::Foundation::Streams;

using Characters::Character;
using Characters::String;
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

class CharacterDelimitedLines::Reader::Rep_ final : public Variant::Reader::_IRep, public Memory::UseBlockAllocationIfAppropriate<Rep_> {
public:
    const Options fOptions_;
    Rep_ (const Options& options)
        : fOptions_{options}
    {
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
        // A StreamReader, as in.ReadLines () reads a character at a time. This reads to the end, so there is no read-ahead to give back.
        StreamReader<Character> reader{in, {.fSynchronizeToUnderlyingStream = false}};
        // reader.ReadLines () is lazy, but it can be iterated only once, and only while 'reader' exists. So the Sequence reads all the lines
        // here, and the result can be iterated any number of times. Splitting them is still lazy: Map<Iterable<...>> () splits a line as
        // an iteration reaches it. The result may outlive this Reader, so the lambda has a copy of the options.
        return Sequence<String>{reader.ReadLines ()}.Map<Iterable<Sequence<String>>> (
            [options = fOptions_] (const String& line) { return SplitLine_ (line, options); });
    }

private:
    static Sequence<String> SplitLine_ (const String& line, const Options& options)
    {
        Sequence<String> tokens;
        if (options.fMergeDelimiters) {
            tokens = line.Tokenize (options.fColumnDelimiters);
        }
        else {
            size_t startOfToken = 0;
            for (size_t i = 0; i < line.size (); ++i) {
                if (options.fColumnDelimiters.Contains (line[i])) {
                    tokens.Append (line.SubString (startOfToken, i));
                    startOfToken = i + 1;
                }
            }
            tokens.Append (line.SubString (startOfToken)); // the last one, which no delimiter ends
        }
        if (options.fTrimTokens) {
            tokens = tokens.Map<Sequence<String>> ([] (const String& i) { return i.Trim (); });
        }
        if constexpr (USE_NOISY_TRACE_IN_THIS_MODULE_) {
            DbgTrace ("DataExchange::Variant::CharacterDelimitedLines::Reader::SplitLine_: line={}, tokens={}"_f, line, tokens);
        }
        return tokens;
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
