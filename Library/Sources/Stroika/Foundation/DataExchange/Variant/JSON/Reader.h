/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#ifndef _Stroika_Foundation_DataExchange_Variant_JSON_Reader_h_
#define _Stroika_Foundation_DataExchange_Variant_JSON_Reader_h_ 1

#include "Stroika/Foundation/StroikaPreComp.h"

#include "Stroika/Foundation/Common/Common.h"
#include "Stroika/Foundation/DataExchange/Variant/Reader.h"
#include "Stroika/Foundation/DataExchange/VariantValue.h"
#include "Stroika/Foundation/Streams/InputStream.h"

/**
 *  \file
 *
 *  \note Code-Status:  <a href="Code-Status.md#Beta">Beta</a>
 *
 * TODO:
 *      @todo   Review \u style Unicode characters (such as "\uFDD0") parsing. Its mostly right, but
 *              some sloppiness about surrogates, versus 4-byte wchar_t, versus char16_, char32_t, etc.
 *
 *      @todo   Should be able to REDO code which currently uses wstring::iterator to use TextStream -
 *              its basically the same thing... (except for the issue of seekability)
 */

namespace Stroika::Foundation::DataExchange::Variant::JSON {

    /**
     */
    struct ReaderOptions {
        enum class Algorithm {
            eStroikaNative,
#if __has_include("boost/json.hpp")
            eBoost,
#endif

#if __has_include("boost/json.hpp")
            eDEFAULT = eBoost,
#else
            eDEFAULT = eStroikaNative,
#endif
        };
#if __has_include("boost/json.hpp")
        friend constexpr Common::EnumBounds<Algorithm> EnumBoundsOf (Algorithm)
        {
            return {Algorithm::eStroikaNative, Algorithm::eBoost};
        }
#else
        friend constexpr Common::EnumBounds<Algorithm> EnumBoundsOf (Algorithm)
        {
            return {Algorithm::eStroikaNative, Algorithm::eStroikaNative};
        }
#endif
        friend Common::StroikaNaming EnumNamingRule (Algorithm);
        using Algorithm::eStroikaNative;
#if __has_include("boost/json.hpp")
        using Algorithm::eBoost;
#endif

        /**
         *  The parser to use - by default boost's, where built in, else Stroika's own
         */
        Algorithm fPreferredAlgorithm{Algorithm::eDEFAULT};
    };
    using ReaderOptions::Algorithm::eStroikaNative;
#if __has_include("boost/json.hpp")
    using ReaderOptions::Algorithm::eBoost;
#endif

    /**
     *  \note   Our definition of the JSON format comes from:
     *          http://www.ecma-international.org/publications/files/ECMA-ST/ECMA-404.pdf
     *
     *          There are several variations. Please also note that http://jsonlint.com/ disallows
     *          json top level values other than array or object, but that doesn't appear to follow
     *          the standard as specified in ECMA.
     *
     *  Another good summary is http://json.org/
     *
     *  \note   Any JSON object can be represented as as VariantValue object, and unambiguously mapped back to the same JSON.
     *
     *  \note   An object's members read in the order the document gives them (into a Mapping_InsertionOrderedHashTable), so a
     *          document read and written back keeps its order - as JavaScript objects and Python dicts keep it. A key given twice
     *          reads as its last value, in its first place. Each parser (ReaderOptions::Algorithm) reads them so.
     *
     *  \note   A number reads as an integer where it is one that fits 64 bits, else as the nearest double - 0 where it is too small
     *          for one, as JSON's parsers read it (RFC 8259 has a parser approximate a number within the precision it has). One too
     *          large for a double is a BadFormatException, as is a malformed one: never infinity or NaN, which JSON cannot write as
     *          numbers - so a Writer can write whatever is read. Each parser (ReaderOptions::Algorithm) reads them so.
     *
     *  \note   Aliases: JSONReader, JSON Reader, JSON-Reader.
     *
     *  \note   If the inputStream which is 'Read' is seekable, it will automatically be positioned to the end
     *          of the argument JSON on successful exit. However, if its not seekable, it will be left in an arbitrary
     *          location (possibly well past the end of the valid JSON).
     * 
     *  \par Example Usage
     *      \code
     *          string  srcJSON  = "[101]"; // this srcJSON can be a stream, String, string or any of a number of sources (@see DataExchange::Variant::Read)
     *          VariantValue v1 = DataExchange::Variant::JSON::Reader{}.Read (srcJSON);
     *          // now unpack the result of the variant-value, with v1.GetType, v1.As<Sequence<VariantValue>> () etc...
     *      \endcode
     */
    class Reader : public Variant::Reader {
    private:
        using inherited = Variant::Reader;

    public:
        Reader (const ReaderOptions& options = {});

    private:
        class NativeRep_;
#if __has_include("boost/json.hpp")
        class BoostRep_;
#endif
        static shared_ptr<_IRep> mk_ (const ReaderOptions& options);
    };
}

/*
 ********************************************************************************
 ***************************** Implementation Details ***************************
 ********************************************************************************
 */

#endif /*_Stroika_Foundation_DataExchange_Variant_JSON_Reader_h_*/
