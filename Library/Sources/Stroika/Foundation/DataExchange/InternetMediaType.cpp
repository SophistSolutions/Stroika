/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#include "Stroika/Foundation/StroikaPreComp.h"

#include "Stroika/Foundation/Characters/RegularExpression.h"
#include "Stroika/Foundation/Characters/ToString.h"
#include "Stroika/Foundation/Common/StdCompat.h"
#include "Stroika/Foundation/Containers/SortedMapping.h"
#include "Stroika/Foundation/DataExchange/BadFormatException.h"

#include "InternetMediaType.h"

using namespace Stroika::Foundation;
using namespace Stroika::Foundation::Characters;
using namespace Stroika::Foundation::DataExchange;
using namespace Stroika::Foundation::Execution;

/*
 ********************************************************************************
 **************************** InternetMediaType *********************************
 ********************************************************************************
 */

InternetMediaType::InternetMediaType (const String& ct)
{
    // @todo RECALL / DOCUMENT where I got this regexp from - roughly corresponds to https://tools.ietf.org/html/rfc2045#section-5.1

    // ROUGHLY based on
    //      grammar from RFC 2045 Section 5.1 and RFC 7231 Section 3.1.1.1
    // and
    //      https://tools.ietf.org/html/rfc2045#section-5.1
    //      https://tools.ietf.org/html/rfc7230#section-3.2.6
    //
    // but I'm not sure its really correct (but probably OK)
    // based on https://www.regextester.com/110183 and fiddling with that regexp to add suffix/params
    Stroika_ATTRIBUTE_NEVER_DESTROYED static const RegularExpression& kTopLevelMatcher_ =
        *new RegularExpression{"(^[-\\w.]+)/([-\\w.]+)(\\+[a-z]*)?(.*)"_RegEx};
    Containers::Sequence<String> matches;
    if (ct.Matches (kTopLevelMatcher_, &matches) and matches.length () >= 2) {
        fType_    = matches[0];
        fSubType_ = matches[1];
        if (matches.length () >= 3 and matches[2].length () > 1) {
            fSuffix_ = matches[2].SubString (1);
        }
        if (matches.length () == 4) {
            String moreParameters = matches[3];
            while (not moreParameters.empty ()) {
                Stroika_ATTRIBUTE_NEVER_DESTROYED static const RegularExpression& kParameterMatcher_ =
                    *new RegularExpression{"\\s*;\\s*([_\\-[:alnum:]]+)\\s*=\\s*(\\S+)(.*)"_RegEx};
                matches.clear ();
                if (moreParameters.Matches (kParameterMatcher_, &matches)) {
                    String pName  = matches[0];
                    String pValue = matches[1];
                    if (pValue.StartsWith ("\""_k) and pValue.EndsWith ("\""_k)) {
                        pValue = pValue.SubString (1, -1);
                    }
                    fParameters_.Add (pName, pValue);
                    if (matches.length () == 3) {
                        moreParameters = matches[2];
                    }
                    else {
                        break;
                    }
                }
                else {
                    break; // rest allowed - treated as comments
                }
            }
        }
    }
    else {
        static const auto kException_ = BadFormatException{"Badly formatted InternetMediaType"sv};
        Execution::Throw (kException_);
    }
}

String InternetMediaType::ToString () const
{
    return Characters::ToString (As<String> ()); // format this string as any other normal string
}

template <>
String InternetMediaType::As () const
{
    if (empty ()) {
        return String{};
    }
    StringBuilder sb;
    sb << fType_.GetPrintName () << "/"sv << fSubType_.GetPrintName ();
    if (fSuffix_) {
        sb << "+"sv << fSuffix_->GetPrintName ();
    }
    // each parameter as name=value, a value that is not a token quoted (RFC 9110, 5.6.4 and 5.6.6)
    static constexpr string_view kTokenPunctuation_ = "!#$%&'*+-.^_`|~"sv;
    auto                         isTokenChar        = [] (Character c) {
        return c.IsASCII () and (c.IsAlphaNumeric () or kTokenPunctuation_.find (c.GetAsciiCode ()) != string_view::npos);
    };
    for (const auto& p : fParameters_) {
        sb << "; "sv << p.fKey << "="sv;
        if (not p.fValue.empty () and p.fValue.All (isTokenChar)) {
            sb << p.fValue;
        }
        else {
            sb << "\""sv << p.fValue.ReplaceAll ("\\"sv, "\\\\"sv).ReplaceAll ("\""sv, "\\\""sv) << "\""sv;
        }
    }
    return sb;
}

strong_ordering InternetMediaType::THREEWAYCOMPARE_ (const InternetMediaType& rhs) const
{
    strong_ordering cmp = fType_ <=> rhs.fType_;
    if (cmp != strong_ordering::equal) {
        return cmp;
    }
    cmp = fSubType_ <=> rhs.fSubType_;
    if (cmp != strong_ordering::equal) {
        return cmp;
    }
    cmp = Common::StdCompat::compare_three_way{}(fSuffix_, rhs.fSuffix_);
    if (cmp != strong_ordering::equal) {
        return cmp;
    }
    if (fParameters_.empty () and rhs.fParameters_.empty ()) {
        return strong_ordering::equal; // very common case, shortcut
    }
    else {
        // expensive for rare case, but if we must compare parameters, need some standardized way to iterate over them (key)
        using namespace Containers;
        auto sortedMapping = [] (auto m) { return SortedMapping<String, String>{String::LessComparer{eCaseInsensitive}, m}; };
#if qCompilerAndStdLib_template_DefaultArgIgnoredWhenFailedDeduction_Buggy
        return Mapping<String, String>::SequentialThreeWayComparer{compare_three_way{}}(sortedMapping (fParameters_), sortedMapping (rhs.fParameters_));
#else
        return Mapping<String, String>::SequentialThreeWayComparer{}(sortedMapping (fParameters_), sortedMapping (rhs.fParameters_));
#endif
    }
}

/*
 ********************************************************************************
 ******** hash<Stroika::Foundation::DataExchange::InternetMediaType> ************
 ********************************************************************************
 */

size_t std::hash<Stroika::Foundation::DataExchange::InternetMediaType>::operator() (const Stroika::Foundation::DataExchange::InternetMediaType& arg) const
{
    return hash<wstring>{}(arg.As<wstring> ());
}

/*
 ********************************************************************************
 ****** DataExchange::DefaultSerializer<DataExchange::InternetMediaType> ********
 ********************************************************************************
 */

Memory::BLOB DataExchange::DefaultSerializer<InternetMediaType>::operator() (const InternetMediaType& arg) const
{
    return DefaultSerializer<String>{}(arg.As<String> ());
}
