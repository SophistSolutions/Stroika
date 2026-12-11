/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#include "Stroika/Foundation/StroikaPreComp.h"

#include <regex>

#include "Stroika/Foundation/Containers/Sequence.h"

#include "RegularExpression.h"

using namespace Stroika::Foundation;
using namespace Stroika::Foundation::Characters;

namespace {
    regex_constants::syntax_option_type mkOption_ (RegularExpression::SyntaxType st, CompareOptions co)
    {
        regex_constants::syntax_option_type f = static_cast<regex_constants::syntax_option_type> (st);
        if (co == eCaseInsensitive) {
            f |= regex_constants::icase;
        }
        f |= regex_constants::optimize;
        return f;
    }
}

/*
 ********************************************************************************
 ********************** Characters::RegularExpression ***************************
 ********************************************************************************
 */

RegularExpression::RegularExpression (SyntaxType syntaxType, const String& re, CompareOptions co)
    : fCompiledRegExp_{re.As<wstring> (), mkOption_ (syntaxType, co)}
{
}

/*
 ********************************************************************************
 ***************** Characters::RegularExpressionMatch ***************************
 ********************************************************************************
 */

RegularExpressionMatch::RegularExpressionMatch (const String& fullMatch, pair<size_t, size_t> fullMatchPosition,
                                                const Containers::Sequence<String>&                         subMatches,
                                                const Containers::Sequence<optional<pair<size_t, size_t>>>& subMatchPositions)
    : fFullMatch_{fullMatch}
    , fFullMatchPosition_{fullMatchPosition}
    , fSubMatches_{subMatches}
    , fSubMatchPositions_{subMatchPositions}
{
    Require (fullMatchPosition.first <= fullMatchPosition.second);
    Require (subMatchPositions.size () == subMatches.size ());
}

String RegularExpressionMatch::GetFullMatch () const
{
    return fFullMatch_;
}

pair<size_t, size_t> RegularExpressionMatch::GetFullMatchPosition () const
{
    Require (fFullMatchPosition_.has_value ());
    return *fFullMatchPosition_;
}

Containers::Sequence<String> RegularExpressionMatch::GetSubMatches () const
{
    return fSubMatches_;
}

Containers::Sequence<optional<pair<size_t, size_t>>> RegularExpressionMatch::GetSubMatchPositions () const
{
    Require (fFullMatchPosition_.has_value ());
    return fSubMatchPositions_;
}
