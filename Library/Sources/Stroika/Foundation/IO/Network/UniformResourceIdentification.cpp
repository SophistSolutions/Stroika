/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#include "Stroika/Foundation/Characters/Number.h"
#include "Stroika/Foundation/StroikaPreComp.h"

#include "Stroika/Foundation/Characters/CString/Utilities.h"
#include "Stroika/Foundation/Characters/Format.h"
#include "Stroika/Foundation/Characters/RegularExpression.h"
#include "Stroika/Foundation/Characters/ToString.h"
#include "Stroika/Foundation/Containers/Support/ReserveTweaks.h"
#include "Stroika/Foundation/Execution/Exceptions.h"
#include "Stroika/Foundation/Execution/Throw.h"

#include "UniformResourceIdentification.h"

// Set to 1 to turn on aggressive noisy DbgTrace in this module
#define USE_NOISY_TRACE_IN_THIS_MODULE_ 0

using namespace Stroika::Foundation;
using namespace Stroika::Foundation::Characters;
using namespace Stroika::Foundation::Containers;
using namespace Stroika::Foundation::IO;
using namespace Stroika::Foundation::IO::Network;
using namespace Stroika::Foundation::IO::Network::UniformResourceIdentification;

namespace {
    constexpr bool IsHexDigit_ (char8_t c)
    {
        return (c >= '0' and c <= '9') or (c >= 'a' and c <= 'f') or (c >= 'A' and c <= 'F');
    }
    inline uint8_t ConvertReadSingleHexDigit_ (char digit)
    {
        static const auto kException_ = Execution::Exception<runtime_error>{"illegal hex digit"sv};
        if (isupper (digit)) {
            digit = static_cast<char> (tolower (digit));
        }
        if (isdigit (digit)) {
            return static_cast<uint8_t> (digit - '0');
        }
        else if (islower (digit)) {
            if (digit > 'f') {
                Execution::Throw (kException_);
            }
            return static_cast<uint8_t> (10 + (digit - 'a'));
        }
        else {
            Execution::Throw (kException_);
        }
    }
}

/*
 ********************************************************************************
 *************** UniformResourceIdentification::SchemeType **********************
 ********************************************************************************
 */

SchemeType SchemeType::Normalize () const
{
    // replace all uppercase with lowercase - don't validate here
    return ToLowerCase ();
}

void SchemeType::Validate () const
{
    // https://tools.ietf.org/html/rfc3986#appendix-A  -- scheme        = ALPHA *( ALPHA / DIGIT / "+" / "-" / "." )
    for (Characters::Character c : *this) {
        if (not c.IsASCII () or not(c.IsAlphabetic () or c.IsDigit () or c == '-' or c == '.' or c == '+')) [[unlikely]] {
            static const auto kException_ = Execution::Exception<runtime_error>{"bad character in URI scheme"sv};
            Execution::Throw (kException_);
        }
    }
}

bool SchemeType::IsSecure () const
{
    SchemeType ns = Normalize ();
    return ns == "https"sv or ns == "ftps"sv or ns == "ldaps"sv or ns == "ssh"sv;
}

optional<PortType> SchemeType::GetDefaultPort () const
{
    // From http://www.iana.org/assignments/port-numbers
    static const Mapping<String, PortType> kPredefined_{String::EqualsComparer{eCaseInsensitive},
                                                        {
                                                            {"http"sv, static_cast<PortType> (80)},
                                                            {"https"sv, static_cast<PortType> (443)},
                                                            {"ldap"sv, static_cast<PortType> (389)},
                                                            {"ldaps"sv, static_cast<PortType> (636)},
                                                            {"ftp"sv, static_cast<PortType> (21)},
                                                            {"ftps"sv, static_cast<PortType> (990)},
                                                        }};
    return kPredefined_.Lookup (*this);
}

weak_ordering SchemeType::TWC_ (const SchemeType& lhs, const SchemeType& rhs)
{
    using namespace Characters;
    return String::ThreeWayComparer{eCaseInsensitive}(lhs, rhs);
}

/*
 ********************************************************************************
 ************************************ Host **************************************
 ********************************************************************************
 */

pair<optional<String>, optional<InternetAddress>> Host::ParseRaw_ (const String& raw)
{
    Require (not raw.empty ());

    // See https://tools.ietf.org/html/rfc3986#section-3.2.2 for details of this algorithm
    if (raw[0].IsDigit ()) {
        // must be ipv4 address
        return pair<optional<String>, optional<InternetAddress>>{nullopt, InternetAddress{raw, InternetAddress::AddressFamily::V4}};
    }
    else if (raw[0] == '[') {
        // must be ipv6 address
        // must be surrounded with []
        if (raw.Last () != ']') {
            static const auto kException_ = Execution::Exception<runtime_error>{"IPV6 hostname in URL must be surrounded with []"sv};
            Execution::Throw (kException_);
        }
        return pair<optional<String>, optional<InternetAddress>>{nullopt, InternetAddress{raw.SubString (1, -1), InternetAddress::AddressFamily::V6}};
    }
    else {
        return pair<optional<String>, optional<InternetAddress>>{PCTDecode2String (raw), nullopt};
    }
}

Host Host::Normalize () const
{
    if (fRegisteredName_) {
        return Host{fRegisteredName_->ToLowerCase ()};
    }
    Assert (fInternetAddress_);
    return Host{*fInternetAddress_};
}

String Host::EncodeAsRawURL_ (const String& registeredName)
{
    // https://tools.ietf.org/html/rfc3986#appendix-A
    //reg-name      = *( unreserved / pct-encoded / sub-delims )
    static constexpr UniformResourceIdentification::PCTEncodeOptions kHostEncodeOptions_{true};
    return UniformResourceIdentification::PCTEncode2String (registeredName, kHostEncodeOptions_);
}

String Host::EncodeAsRawURL_ (const InternetAddress& ipAddr)
{
    // See https://tools.ietf.org/html/rfc3986#section-3.2.2 for details of this algorithm
    switch (ipAddr.GetAddressFamily ()) {
        case InternetAddress::AddressFamily::V4: {
            return ipAddr.As<String> ();
        } break;
        case InternetAddress::AddressFamily::V6: {
            return "["sv + ipAddr.As<String> () + "]"sv;
        } break;
        default: {
            WeakAssertNotImplemented ();
            // Probably need to use the V??? format - but this maybe the best we can do for now...
            return ipAddr.As<String> ();
        } break;
    }
}

String Host::ToString () const
{
    return Characters::ToString (As<String> (StringPCTEncodedFlag::ePlainText));
}

/*
 ********************************************************************************
 ************************************ UserInfo **********************************
 ********************************************************************************
 */

String UserInfo::ParseRaw_ (const String& raw)
{
    Require (not raw.empty ());
    // See https://tools.ietf.org/html/rfc3986#section-3.2.1 for details of this algorithm
    return PCTDecode2String (raw);
}

String UserInfo::EncodeAsRawURL_ (const String& decodedName)
{
    Require (not decodedName.empty ());
    // https://tools.ietf.org/html/rfc3986#appendix-A
    //userinfo      = *( unreserved / pct-encoded / sub-delims / ":" )
    static constexpr UniformResourceIdentification::PCTEncodeOptions kUserInfoEncodeOptions_{true};
    return UniformResourceIdentification::PCTEncode2String (decodedName, kUserInfoEncodeOptions_);
}

String UserInfo::ToString (SensitiveData sensitiveData) const
{
    return Characters::ToString ((sensitiveData == eMaskSensitiveData ? Private_::MaskPassword (*this) : *this).As<String> (ePlainText));
}

UserInfo UniformResourceIdentification::Private_::MaskPassword (const UserInfo& userInfo)
{
    // split as encoded, where a ':' in the user name is %-encoded
    String encoded = userInfo.As<String> (StringPCTEncodedFlag::ePCTEncoded);
    if (optional<size_t> colon = encoded.Find (':')) {
        return UserInfo::Parse (encoded.SubString (0, *colon + 1) + "*"sv);
    }
    return userInfo;
}

/*
 ********************************************************************************
 ********************************* Authority ************************************
 ********************************************************************************
 */

optional<Authority> Authority::Parse (const String& rawURLAuthorityText)
{
    if (rawURLAuthorityText.empty ()) {
        return nullopt;
    }
    optional<UserInfo> userInfo;
    // From https://tools.ietf.org/html/rfc3986#appendix-A
    //      authority     = [ userinfo "@" ] host [ ":" port ]
    //      host          = IP-literal / IPv4address / reg-name
    //      IP-literal    = "[" ( IPv6address / IPvFuture  ) "]"
    //      IPv6address   ...
    //      IPvFuture     = "v" 1*HEXDIG "." 1*( unreserved / sub-delims / ":" )
    //      IPv4address   = dec-octet "." dec-octet "." dec-octet "." dec-octet
    //      reg-name      = *( unreserved / pct-encoded / sub-delims )
    String remainingString2Parse = rawURLAuthorityText;
    {
        if (auto oat = remainingString2Parse.Find ('@')) {
            optional<String> encodedUserInfo = remainingString2Parse.SubString (0, *oat);
            if (encodedUserInfo) {
                userInfo = UserInfo::Parse (*encodedUserInfo);
            }
            remainingString2Parse = remainingString2Parse.SubString (*oat + 1);
        }
    }
    optional<Host> host;
    {
        String hostString;
        // here we are looking for characters that are [] (IP-literal) or IPv4address or reg-name characters
        // There are no 'colons' in reg-name, nor IPv4Address. The only possible : in hostname is inside an IP-Literal
        // so check for []
        if (remainingString2Parse.size () >= 2 and remainingString2Parse[0] == '[') {
            auto closeBracket = remainingString2Parse.Find (']'); // a close bracket cannot be in a legal IP-literal except at the end
            if (closeBracket) {
                hostString            = remainingString2Parse.SubString (0, *closeBracket + 1);
                remainingString2Parse = remainingString2Parse.SubString (*closeBracket + 1);
            }
            else {
                ;
                static const Execution::Exception<runtime_error> kException_{"no closing bracket in host part of authority of URI"sv};
                Execution::Throw (kException_);
            }
        }
        else {
            // since not IP-literal, any colons would be introducing a port#
            if (auto oPortColon = remainingString2Parse.Find (':')) {
                hostString            = remainingString2Parse.SubString (0, *oPortColon);
                remainingString2Parse = remainingString2Parse.SubString (*oPortColon);
            }
            else {
                hostString            = remainingString2Parse;
                remainingString2Parse = String{};
            }
        }
        host = hostString.empty () ? optional<Host>{} : Host::Parse (hostString);
    }
    optional<uint16_t> port;
    if (auto oPortColon = remainingString2Parse.Find (':')) {
        port = Characters::Number::ParseQuietly<uint16_t> (remainingString2Parse.SubString (*oPortColon + 1)).value_or (0);
    }
    return Authority{host, port, userInfo};
}

Authority Authority::Normalize () const
{
    return Authority{fHost_ ? fHost_->Normalize () : optional<Host>{}, fPort_, fUserInfo_};
}

template <>
String Authority::As (StringPCTEncodedFlag pctEncoded) const
{
    StringBuilder sb;
    if (fUserInfo_) {
        sb << fUserInfo_->As<String> (pctEncoded) << "@"sv;
    }
    if (fHost_) {
        sb << fHost_->As<String> (pctEncoded);
    }
    if (fPort_) {
        sb << ":"sv << static_cast<unsigned int> (*fPort_);
    }
    return sb;
}
template <>
string Authority::As (StringPCTEncodedFlag pctEncoded) const
{
    return As<String> (pctEncoded).AsASCII (); // may throw due to non-ascii characters...
}

String Authority::ToString (SensitiveData sensitiveData) const
{
    return Characters::ToString ((sensitiveData == eMaskSensitiveData ? Private_::MaskPassword (*this) : *this).As<String> (ePlainText));
}

Authority UniformResourceIdentification::Private_::MaskPassword (const Authority& authority)
{
    Authority result = authority;
    if (optional<UserInfo> userInfo = authority.GetUserInfo ()) {
        result.SetUserInfo (MaskPassword (*userInfo));
    }
    return result;
}

/*
 ********************************************************************************
 *********************************** Query **************************************
 ********************************************************************************
 */

namespace {
    // a field's name or value: '+' is a space, and %XX the byte XX (of its UTF-8) - as EncodeURLQueryStringField writes them.
    // A '%' that begins no %XX stays as it is: https://url.spec.whatwg.org/#percent-decode
    String DecodeURLQueryStringField_ (u8string field)
    {
        for (auto p = field.begin (); p != field.end (); ++p) {
            switch (*p) {
                case '+':
                    *p = ' ';
                    break;
                case '%': {
                    if (field.end () - p > 2 and IsHexDigit_ (*(p + 1)) and IsHexDigit_ (*(p + 2))) {
                        unsigned char newC = (ConvertReadSingleHexDigit_ (*(p + 1)) << 4) + ConvertReadSingleHexDigit_ (*(p + 2));
                        p                  = field.erase (p, p + 2);
                        *p                 = static_cast<char> (newC);
                    }
                    break;
                }
            }
        }
        return String::FromUTF8 (field);
    }
    // According to http://tools.ietf.org/html/rfc3986 - URLs need to be treated as UTF-8 before
    // doing % etc substitution
    // Note - not quite the same as PCTDecode (because of + expansion), and because of looking for = and collecting the fields (and cuz = can be pct encoded)
    void InitURLQueryDecoder_ (SequencedAssociation<String, String>* fields, const u8string& utf8Query)
    {
        size_t utfqLen = utf8Query.length ();
        for (size_t i = 0; i < utfqLen;) {
            size_t   e   = utf8Query.find ('&', i);
            u8string elt = utf8Query.substr (i, e - i);
            if (not elt.empty ()) {
                // a field with no '=' (?flag) has the empty value, as the WHATWG URL standard reads it
                size_t brk = elt.find ('=');
                fields->Add (DecodeURLQueryStringField_ (elt.substr (0, brk)),
                             brk == u8string::npos ? String{} : DecodeURLQueryStringField_ (elt.substr (brk + 1)));
            }
            if (e == String::npos) {
                break;
            }
            i = e + 1;
        }
    }
}
Query::Query (const String& query)
{
    InitURLQueryDecoder_ (&fFields_, query.AsUTF8<u8string> ());
}

Query::Query (const u8string& query)
{
    InitURLQueryDecoder_ (&fFields_, query);
}

Query::Query (const Traversal::Iterable<Common::KeyValuePair<String, String>>& fields)
    : fFields_{fields}
{
}

void Query::SetField (const String& name, const String& value)
{
    bool placed = false;
    for (auto i = fFields_.begin (); i != fFields_.end ();) {
        if (i->fKey != name) {
            ++i;
        }
        else if (placed) {
            fFields_.Remove (i, &i); // a later field of that name
        }
        else {
            fFields_.Update (i, value, &i); // the first one: it keeps its place
            placed = true;
            ++i;
        }
    }
    if (not placed) {
        fFields_.Add (name, value);
    }
}

void Query::RemoveFieldIfAny (const String& name)
{
    fFields_.RemoveAll ([&] (const KeyValuePair<String, String>& field) { return field.fKey == name; });
}

String Query::ComputeQueryString () const
{
    u8string result;
    for (auto i = fFields_.begin (); i != fFields_.end (); ++i) {
        Containers::Support::ReserveTweaks::Reserve4Add1 (result);
        if (not result.empty ()) {
            result += u8"&";
        }
        //careful - need to encode first/second
        result += EncodeURLQueryStringField (i->fKey) + u8"=" + EncodeURLQueryStringField (i->fValue);
    }
    return String{result};
}

String Query::ToString (SensitiveData sensitiveData) const
{
    // could use ComputeQueryString, Characters::ToString (ComputeQueryString), or Characters::ToString (fFields_)
    // Chose this representation because it shows most characters 'decoded' (%xy)
    if (sensitiveData == eMaskSensitiveData) {
        return Characters::ToString (
            fFields_.Map ([] (const KeyValuePair<String, String>& field) { return KeyValuePair<String, String>{field.fKey, "*"sv}; }));
    }
    return Characters::ToString (fFields_);
}

strong_ordering Query::operator<=> (const Query& rhs) const
{
    return Iterable<KeyValuePair<String, String>>::SequentialThreeWayComparer<>{}(fFields_, rhs.fFields_);
}

/*
 ********************************************************************************
 ********** UniformResourceIdentification::EncodeURLQueryStringField ************
 ********************************************************************************
 */

u8string UniformResourceIdentification::EncodeURLQueryStringField (const String& s)
{
    //
    // According to http://tools.ietf.org/html/rfc3986 - URLs need to be treated as UTF-8 before
    // doing % etc substitution
    //
    // From http://tools.ietf.org/html/rfc3986#section-2.3
    //      unreserved  = ALPHA / DIGIT / "-" / "." / "_" / "~"
    u8string utf8Query = s.AsUTF8 ();
    u8string result;
    size_t   sLength = utf8Query.length ();
    result.reserve (sLength);
    for (size_t i = 0; i < sLength; ++i) {
        Containers::Support::ReserveTweaks::Reserve4Add1 (result);
        switch (utf8Query[i]) {
            case ' ':
                result += u8"+"sv;
                break;
            default: {
                char8_t ccode = utf8Query[i];
                if (isascii (ccode) and (isalnum (ccode) or (ccode == '-') or (ccode == '.') or (ccode == '_') or (ccode == '~'))) {
                    result += static_cast<char> (utf8Query[i]);
                }
                else {
                    result += CString::Format (u8"%%%.2X", ccode); // uppercase, as RFC 3986 (2.1) says a URI's producer should
                }
            }
        }
    }
    return result;
}

/*
 ********************************************************************************
 ****************** UniformResourceIdentification::PCTEncode ********************
 ********************************************************************************
 */

u8string UniformResourceIdentification::PCTEncode (const u8string& s, const PCTEncodeOptions& options)
{
    u8string result;
    size_t   sLength = s.length ();
    result.reserve (sLength);

    PCTEncodeOptions useOptions = options;
    if (useOptions.allowFragOrQueryChars) {
        useOptions.allowPChar = true;
    }
    if (useOptions.allowPChar) {
        useOptions.allowSubDelims = true;
    }
    if (useOptions.allowPathCharacters) {
        useOptions.allowSubDelims = true;
    }

    for (size_t i = 0; i < sLength; ++i) {
        const char8_t c = s[i]; // char8_t, not char: a signed char makes each byte of a non-ASCII character negative - %FFFFFFC3, not %C3
        bool          encode{true};

        // unreserved    = ALPHA / DIGIT / "-" / "." / "_" / "~" - ASCII only, so not isalpha/isdigit, which depend on the locale
        if ((c >= 'a' and c <= 'z') or (c >= 'A' and c <= 'Z') or (c >= '0' and c <= '9')) {
            encode = false;
        }
        switch (c) {
            case '-':
            case '.':
            case '_':
            case '~':
                encode = false;
        }

        if (useOptions.allowPCTEncoded) {
            // a %XX's '%' - its two digits need no encoding
            if (c == '%' and i + 2 < sLength and IsHexDigit_ (s[i + 1]) and IsHexDigit_ (s[i + 2])) {
                encode = false;
            }
        }
        if (useOptions.allowFragOrQueryChars) {
            switch (c) {
                case '/':
                case '?':
                    encode = false;
            }
        }
        if (useOptions.allowPChar) {
            switch (c) {
                case ':':
                case '@':
                    encode = false;
            }
        }
        if (useOptions.allowPathCharacters) {
            switch (c) {
                case '/':
                    encode = false;
            }
        }
        if (useOptions.allowGenDelims) {
            switch (c) {
                case ':':
                case '/':
                case '?':
                case '[':
                case ']':
                case '@':
                    encode = false;
            }
        }
        if (useOptions.allowSubDelims) {
            switch (c) {
                case '!':
                case '$':
                case '&':
                case '\'':
                case '(':
                case ')':
                case '*':
                case '+':
                case ',':
                case ';':
                case '=':
                    encode = false;
            }
        }
        if (encode) {
            Containers::Support::ReserveTweaks::Reserve4AddN (result, 3);
            result += CString::Format (u8"%%%.2X", c); // uppercase, as RFC 3986 (2.1) says a URI's producer should
        }
        else {
            Containers::Support::ReserveTweaks::Reserve4Add1 (result);
            result += c;
        }
    }
    return result;
}

u8string UniformResourceIdentification::PCTEncode (const String& s, const PCTEncodeOptions& options)
{
    return PCTEncode (s.AsUTF8<u8string> (), options);
}

String UniformResourceIdentification::PCTEncode2String (const String& s, const PCTEncodeOptions& options)
{
    return String::FromUTF8 (PCTEncode (s, options));
}

/*
 ********************************************************************************
 ************** UniformResourceIdentification::PCTDecode ************************
 ********************************************************************************
 */

u8string UniformResourceIdentification::PCTDecode (const u8string& s)
{
    u8string result;
    result.reserve (s.length ());
    for (auto p = s.begin (); p != s.end (); ++p) {
        switch (*p) {
            case '%': {
                if (s.end () - p > 2) {
                    unsigned char newC = (ConvertReadSingleHexDigit_ (*(p + 1)) << 4) + ConvertReadSingleHexDigit_ (*(p + 2));
                    p += 2;
                    result += (newC);
                }
                else {
                    static const auto kException_ = Execution::Exception<runtime_error>{"incomplete % encoded character in URI"sv};
                    Execution::Throw (kException_);
                }
            } break;
            default: {
                result += *p;
            } break;
        }
    }
    return result;
}

/*
 ********************************************************************************
 ************** UniformResourceIdentification::PCTDecode2String *****************
 ********************************************************************************
 */

String UniformResourceIdentification::PCTDecode2String (const u8string& s)
{
    return String::FromUTF8 (PCTDecode (s));
}

String UniformResourceIdentification::PCTDecode2String (const String& s)
{
    return String::FromUTF8 (PCTDecode (s.AsUTF8<u8string> ()));
}

/*
 ********************************************************************************
 * hash<Stroika::Foundation::IO::Network::UniformResourceIdentification::Host> **
 ********************************************************************************
 */

size_t std::hash<Stroika::Foundation::IO::Network::UniformResourceIdentification::Host>::operator() (
    const Stroika::Foundation::IO::Network::UniformResourceIdentification::Host& arg) const
{
    return hash<Characters::String>{}(arg.As<Characters::String> (UniformResourceIdentification::Host::ePlainText));
}
