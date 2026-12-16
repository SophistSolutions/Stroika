/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#include "Stroika/Foundation/StroikaPreComp.h"

#include "Stroika/Foundation/Characters/StringBuilder.h"
#include "Stroika/Foundation/Characters/ToString.h"
#include "Stroika/Foundation/Containers/SortedMapping.h"
#include "Stroika/Foundation/Memory/BlockAllocated.h"

#include "Writer.h"

using std::byte;

using namespace Stroika::Foundation;
using namespace Stroika::Foundation::Characters;
using namespace Stroika::Foundation::DataExchange;
using namespace Stroika::Foundation::Streams;

using Characters::Character;
using Containers::SortedMapping;
using Memory::MakeSharedPtr;

/*
 * TODO:
 *      No known issues
 */

namespace {
    // Writer::Options, and what follows from them
    struct OptionValues_ final : Variant::JSON::Writer::Options {
        OptionValues_ (const Variant::JSON::Writer::Options& o)
            : Variant::JSON::Writer::Options{o}
        {
            if (not fPrettyPrint) {
                fSpacesPerIndent = 0;
            }
            if (fSpacesPerIndent != 0) {
                fIndentSpace = String{" "sv}.Repeat (fSpacesPerIndent);
            }
        }
        String fIndentSpace;
    };
}

namespace {
    /*
     *  The JSON text, gathered and handed to the output stream in large pieces: each Write to a stream has a cost of its own (a
     *  virtual call, and in Debug builds checks of its own), too much to pay for each bracket, comma, line end and indent of a
     *  large document. Handed on each time kWriteAt_ is reached, so a huge document needs little more memory than that.
     */
    class TextOut_ {
    public:
        TextOut_ (const function<void (span<const char8_t>)>& writeTo)
            : fWriteTo_{writeTo}
        {
        }
        TextOut_ (const TextOut_&) = delete;
        template <typename TEXT>
        void Write (const TEXT& text)
        {
            fText_.Append (text);
            if (fText_.data ().size () >= kWriteAt_) [[unlikely]] {
                Flush ();
            }
        }
        // hands on all gathered so far - so call it once the whole document is written
        void Flush ()
        {
            fWriteTo_ (fText_.data ());
            fText_.clear ();
        }

    private:
        static constexpr size_t kWriteAt_{16 * 1024}; // UTF-8 code units

        function<void (span<const char8_t>)> fWriteTo_;
        StringBuilder<>                      fText_; // UTF-8, so for a byte stream already the bytes to write
    };
}

/*
 ********************************************************************************
 ********************* DataExchange::JSON::PrettyPrint **************************
 ********************************************************************************
 */

namespace {
    void Indent_ (const OptionValues_& options, TextOut_& out, int indentLevel)
    {
        // if test not needed, but speed tweak (especially since incorporates options.fPrettyPrint check
        if (options.fSpacesPerIndent != 0) {
            constexpr bool kSpeedTweak_ = true;
            if constexpr (kSpeedTweak_) {
                for (int i = 0; i < indentLevel; ++i) {
                    out.Write (options.fIndentSpace);
                }
            }
            else {
                out.Write (options.fIndentSpace.Repeat (indentLevel));
            }
        }
    }
}
namespace {
    void PrettyPrint_ (const OptionValues_& options, const VariantValue& v, TextOut_& out, int indentLevel);
    void PrettyPrint_Null_ (const OptionValues_& /*options*/, TextOut_& out)
    {
        out.Write ("null"sv);
    }
    void PrettyPrint_ (const OptionValues_& /*options*/, bool v, TextOut_& out)
    {
        if (v) {
            out.Write ("true"sv);
        }
        else {
            out.Write ("false"sv);
        }
    }
    void PrettyPrint_ (const OptionValues_& /*options*/, VariantValue::IntegerType v, TextOut_& out)
    {
        static_assert (same_as<VariantValue::IntegerType, long long int>, "the format below is %lld");
        Stroika_ATTRIBUTE_INDETERMINATE wchar_t buf[1024];
        (void)::swprintf (buf, std::size (buf), L"%lld", v);
        out.Write (buf);
    }
    void PrettyPrint_ (const OptionValues_& /*options*/, VariantValue::UnsignedIntegerType v, TextOut_& out)
    {
        static_assert (same_as<VariantValue::UnsignedIntegerType, unsigned long long int>, "the format below is %llu");
        Stroika_ATTRIBUTE_INDETERMINATE wchar_t buf[1024];
        (void)::swprintf (buf, std::size (buf), L"%llu", v);
        out.Write (buf);
    }
    void PrettyPrint_ (const OptionValues_& options, const String& v, TextOut_& out);
    void PrettyPrint_ (const OptionValues_& options, VariantValue::FloatType v, TextOut_& out)
    {
        String tmp{Characters::ToString (v, options.fFloatOptions)};
        if (isnan (v) or isinf (v)) {
            Require (options.fAllowNANInf);
            PrettyPrint_ (options, tmp, out);
        }
        else {
            out.Write (tmp);
        }
    }
    template <typename CHARITERATOR>
    void PrettyPrint_ (const OptionValues_& /*options*/, CHARITERATOR start, CHARITERATOR end, TextOut_& out)
    {
        // A backslash can be followed by "\/bfnrtu (@ see http://www.ecma-international.org/publications/files/ECMA-ST/ECMA-404.pdf)
        out.Write ('\"');
        for (auto i = start; i != end; ++i) {
            switch (*i) {
                case '\"':
                    out.Write ("\\\""sv);
                    break;
                case '\b':
                    out.Write ("\\b"sv);
                    break;
                case '\f':
                    out.Write ("\\f"sv);
                    break;
                case '\n':
                    out.Write ("\\n"sv);
                    break;
                case '\r':
                    out.Write ("\\r"sv);
                    break;
                case '\t':
                    out.Write ("\\t"sv);
                    break;
                case '\\':
                    out.Write ("\\\\"sv);
                    break;
                default:
                    // JSON rule is Any code point except " or \ or control character. So OK to emit most large unicode chars - just not control chars
                    Character c = *i;
                    if (c.IsSurrogatePair ()) [[unlikely]] {
                        Stroika_ATTRIBUTE_INDETERMINATE wchar_t buf[20];
                        (void)::swprintf (buf, std::size (buf), L"\\u%04x\\u%04x", c.GetSurrogatePair ().first, c.GetSurrogatePair ().second);
                        out.Write (buf);
                    }
                    else if (c.IsControl ()) [[unlikely]] {
                        wchar_t buf[10];
                        (void)::swprintf (buf, std::size (buf), L"\\u%04x", static_cast<char16_t> (c.GetCharacterCode ()));
                        out.Write (buf);
                    }
                    else {
                        out.Write (c);
                    }
                    break;
            }
        }
        out.Write ('\"');
    }
    void PrettyPrint_ (const OptionValues_& options, const wstring& v, TextOut_& out)
    {
        PrettyPrint_ (options, v.begin (), v.end (), out);
    }
    void PrettyPrint_ (const OptionValues_& options, const String& v, TextOut_& out)
    {
        Memory::StackBuffer<char32_t> ignored;
        span<const char32_t>          p = v.GetData (&ignored);
        PrettyPrint_ (options, p.data (), p.data () + p.size (), out);
    }
    void PrettyPrint_ (const OptionValues_& options, const vector<VariantValue>& v, TextOut_& out, int indentLevel)
    {
        out.Write ('[');
        if (options.fPrettyPrint) {
            out.Write (options.fLineTermination);
        }
        for (auto i = v.begin (); i != v.end (); ++i) {
            Indent_ (options, out, indentLevel + 1);
            PrettyPrint_ (options, *i, out, indentLevel + 1);
            if (i + 1 != v.end ()) {
                out.Write (',');
            }
            if (options.fPrettyPrint) {
                out.Write (options.fLineTermination);
            }
        }
        Indent_ (options, out, indentLevel);
        out.Write (']');
    }
    void PrettyPrint_ (const OptionValues_& options, const Mapping<String, VariantValue>& v, TextOut_& out, int indentLevel)
    {
        out.Write ('{');
        if (options.fPrettyPrint) {
            out.Write (options.fLineTermination);
        }
        Mapping<String, VariantValue> vv{v};
        if (options.fCanonicalize) {
            vv = SortedMapping<String, VariantValue>{vv};
        }
        for (auto i = vv.begin (); i != vv.end ();) {
            Indent_ (options, out, indentLevel + 1);
            PrettyPrint_ (options, i->fKey, out);
            out.Write (" : "sv);
            PrettyPrint_ (options, i->fValue, out, indentLevel + 1);
            ++i;
            if (i != vv.end ()) {
                out.Write (',');
            }
            if (options.fPrettyPrint) {
                out.Write (options.fLineTermination);
            }
        }
        Indent_ (options, out, indentLevel);
        out.Write ('}');
    }
    void PrettyPrint_ (const OptionValues_& options, const VariantValue& v, TextOut_& out, int indentLevel)
    {
        switch (v.GetType ()) {
            case VariantValue::eNull:
                PrettyPrint_Null_ (options, out);
                break;
            case VariantValue::eBoolean:
                PrettyPrint_ (options, v.As<bool> (), out);
                break;
            case VariantValue::eInteger:
                PrettyPrint_ (options, v.As<VariantValue::IntegerType> (), out);
                break;
            case VariantValue::eUnsignedInteger:
                PrettyPrint_ (options, v.As<VariantValue::UnsignedIntegerType> (), out);
                break;
            case VariantValue::eFloat:
                PrettyPrint_ (options, v.As<VariantValue::FloatType> (), out);
                break;
            case VariantValue::eMap:
                PrettyPrint_ (options, v.As<Mapping<String, VariantValue>> (), out, indentLevel);
                break;
            case VariantValue::eArray:
                PrettyPrint_ (options, v.As<vector<VariantValue>> (), out, indentLevel);
                break;
            default:
                PrettyPrint_ (options, v.As<String> (), out);
        }
    }
}

/*
 ********************************************************************************
 ************************** DataExchange::JSON::Writer **************************
 ********************************************************************************
 */

class Variant::JSON::Writer::Rep_ final : public Variant::Writer::_IRep, Memory::UseBlockAllocationIfAppropriate<Rep_> {
public:
    OptionValues_ fOptions_;
    Rep_ (const Options& options)
        : fOptions_{options}
    {
    }
    Rep_ (const OptionValues_& options)
        : fOptions_{options}
    {
    }
    virtual optional<filesystem::path> GetDefaultFileSuffix () const override
    {
        return ".json"sv;
    }
    virtual void Write (const VariantValue& v, const OutputStream::Ptr<byte>& out) const override
    {
        TextOut_ textOut{[&out] (span<const char8_t> text) { out.Write (as_bytes (text)); }}; // UTF-8, with no byte order mark
        PrettyPrint_ (fOptions_, v, textOut, 0);
        if (fOptions_.fPrettyPrint) {
            textOut.Write (fOptions_.fLineTermination); // a single elt not LF terminated, but the entire doc should be.
        }
        textOut.Flush ();
    }
    virtual void Write (const VariantValue& v, const OutputStream::Ptr<Character>& out) const override
    {
        TextOut_ textOut{[&out] (span<const char8_t> text) { out.Write (text); }};
        PrettyPrint_ (fOptions_, v, textOut, 0);
        textOut.Flush ();
    }
};

#if qCompilerAndStdLib_default_member_initializer_needed_within_enclosing_class_Buggy
Variant::JSON::Writer::Writer ()
    : Writer{Options{}}
{
}
#endif

Variant::JSON::Writer::Writer (const Options& options)
    : inherited{MakeSharedPtr<Rep_> (options)}
{
}
