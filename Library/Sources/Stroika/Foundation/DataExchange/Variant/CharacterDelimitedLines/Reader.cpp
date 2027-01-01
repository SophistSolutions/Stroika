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
    Set<Character> fDelimiters_;
    bool           fTrimTokens_{false};
    Rep_ (const Set<Character>& columnDelimiters, bool trimTokens)
        : fDelimiters_{columnDelimiters}
        , fTrimTokens_{trimTokens}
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
        // Map<Iterable<...>> () is lazy: it splits a line as an iteration reaches it. The result may outlive this Reader, so the lambda
        // has copies of what it needs.
        return Sequence<String>{reader.ReadLines ()}.Map<Iterable<Sequence<String>>> (
            [delimiters = fDelimiters_, trimTokens = fTrimTokens_] (const String& line) -> Sequence<String> {
                Sequence<String> tokens{line.Tokenize (delimiters)};
                if (trimTokens) {
                    tokens = tokens.Map<Sequence<String>> ([] (auto i) { return i.Trim (); });
                }
                if constexpr (USE_NOISY_TRACE_IN_THIS_MODULE_) {
                    DbgTrace ("DataExchange::Variant::CharacterDelimitedLines::Reader::ReadMatrix: line={}, tokens={}"_f, line, tokens);
                }
                return tokens;
            });
    }
};
CharacterDelimitedLines::Reader::Reader (const Set<Character>& columnDelimiters, bool trimTokens)
    : inherited{MakeSharedPtr<Rep_> (columnDelimiters, trimTokens)}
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
