/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#include "Stroika/Foundation/StroikaPreComp.h"

#include "Stroika/Foundation/Characters/Format.h"
#include "Stroika/Foundation/Characters/ToString.h"
#include "Stroika/Foundation/Containers/SequencedMapping.h"
#include "Stroika/Foundation/DataExchange/BadFormatException.h"
#include "Stroika/Foundation/IO/Network/UniformResourceIdentification.h"
#include "Stroika/Foundation/Memory/BlockAllocated.h"
#include "Stroika/Foundation/Streams/BinaryToText.h"
#include "Stroika/Foundation/Streams/StreamReader.h"
#include "Stroika/Foundation/Streams/TextToBinary.h"

#include "Reader.h"

using namespace Stroika::Foundation;
using namespace Stroika::Foundation::Common;
using namespace Stroika::Foundation::DataExchange;
using namespace Stroika::Foundation::DataExchange::Variant;
using namespace Stroika::Foundation::DataExchange::Variant::FormURLEncoded;
using namespace Stroika::Foundation::Streams;

using Characters::Character;
using Characters::String;
using Containers::Sequence;
using Containers::SequencedMapping;
using Containers::Set;
using Memory::MakeSharedPtr;
using Traversal::Iterable;

// Set to 1 to turn on aggressive noisy DbgTrace in this module
#define USE_NOISY_TRACE_IN_THIS_MODULE_ 0
/*
 ********************************************************************************
 ****************** DataExchange::::FormURLEncoded::Reader **********************
 ********************************************************************************
 */

class FormURLEncoded::Reader::Rep_ final : public Variant::Reader::_IRep, public Memory::UseBlockAllocationIfAppropriate<Rep_> {
public:
    Rep_ () = default;
    virtual optional<filesystem::path> GetDefaultFileSuffix () const override
    {
        return nullopt;
    }
    virtual VariantValue Read (const InputStream::Ptr<byte>& in) const override
    {
        // in the order read; a name repeated has its last value, in its first place
        return VariantValue{ReadAssociation (in).Map<SequencedMapping<String, VariantValue>> (
            [] (auto i) { return KeyValuePair<String, VariantValue>{i.fKey, VariantValue{i.fValue}}; })};
    }
    virtual VariantValue Read (const InputStream::Ptr<Character>& in) const override
    {
        return Read (Streams::TextToBinary::Reader::New (in)); // text is read as its UTF-8 bytes: ReadAssociation, below, says why
    }
    /*
     *  This reads bytes, and text is turned into bytes to be read - not bytes into text - because the format is defined on bytes
     *  (https://url.spec.whatwg.org/#urlencoded-parsing): a parser splits the bytes into names and values, turns each %XX into one
     *  byte, and only then decodes UTF-8. A character that is not ASCII is several bytes, usually each a %XX of its own (%C3%A9 is one
     *  character), so a value is text only once those are decoded. That standard has text encoded as UTF-8 first too, and then
     *  parsed as bytes.
     *
     *  A request's body comes as bytes, so this also saves converting them all to Characters, and back again to decode each %XX.
     */
    nonvirtual SequencedAssociation<String, String> ReadAssociation (const InputStream::Ptr<byte>& in) const
    {
#if USE_NOISY_TRACE_IN_THIS_MODULE_
        Debug::TraceContextBumper ctx{"DataExchange::Variant::FormURLEncoded::Reader::Rep_::ReadMatrix"};
#endif
        SequencedAssociation<String, String> result;
        // reads to the end, so there is no read-ahead to give back: 'in' need not be seekable
        Streams::StreamReader<byte> streamReader{in, {.fSynchronizeToUnderlyingStream = false}};
        auto                        toString = [] (span<byte> bytes) {
            // https://url.spec.whatwg.org/#application/x-www-form-urlencoded says map '+' to space, but thats not part of URL-encode apparently
            for (auto&& c : bytes) {
                if (c == static_cast<byte> ('+')) {
                    c = static_cast<byte> (' ');
                }
            }
            u8string asU8Str{reinterpret_cast<const char8_t*> (bytes.data ()), bytes.size ()};
            return IO::Network::UniformResourceIdentification::PCTDecode2String (asU8Str);
        };
        while (not streamReader.IsAtEOF ()) {
            Memory::InlineBuffer<byte> lineBuf;
            span<byte>                 line = streamReader.ReadBlocking (&lineBuf, static_cast<byte> ('&'));
            if (not line.empty ()) {
                if (auto eqSign = find (line.begin (), line.end (), static_cast<byte> ('=')); eqSign != line.end ()) {
                    // add a=b
                    result.Add (toString (line.subspan (0, eqSign - line.begin ())), toString (line.subspan (eqSign + 1 - line.begin ())));
                }
                else {
                    // add a=
                    result.Add (toString (line), String{});
                }
            }
        }
        return result;
    }
};
FormURLEncoded::Reader::Reader ()
    : inherited{MakeSharedPtr<Rep_> ()}
{
}

SequencedAssociation<String, String> FormURLEncoded::Reader::ReadAssociation (const InputStream::Ptr<byte>& in) const
{
    return Debug::UncheckedDynamicCast<const Rep_&> (_ConstGetRep ()).ReadAssociation (in);
}

SequencedAssociation<String, String> FormURLEncoded::Reader::ReadAssociation (const InputStream::Ptr<Character>& in) const
{
    return ReadAssociation (Streams::TextToBinary::Reader::New (in)); // the text as UTF-8, as Read takes it
}
