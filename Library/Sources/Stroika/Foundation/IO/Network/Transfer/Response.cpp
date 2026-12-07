/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#include "Stroika/Foundation/StroikaPreComp.h"

#include "Stroika/Foundation/Characters/CodeCvt.h"
#include "Stroika/Foundation/Characters/Format.h"
#include "Stroika/Foundation/Characters/StringBuilder.h"
#include "Stroika/Foundation/Characters/ToString.h"
#include "Stroika/Foundation/DataExchange/InternetMediaTypeRegistry.h"
#include "Stroika/Foundation/DataExchange/Variant/JSON/Reader.h"
#include "Stroika/Foundation/Debug/Trace.h"
#include "Stroika/Foundation/IO/Network/HTTP/Headers.h"
#include "Stroika/Foundation/IO/Network/HTTP/Methods.h"
#include "Stroika/Foundation/Streams/BinaryToText.h"

#include "Response.h"

using std::byte;

using namespace Stroika::Foundation;
using namespace Stroika::Foundation::Characters;
using namespace Stroika::Foundation::IO;
using namespace Stroika::Foundation::IO::Network;
using namespace Stroika::Foundation::IO::Network::Transfer;
using namespace Stroika::Foundation::Memory;
using namespace Stroika::Foundation::Streams;

/*
 ********************************************************************************
 ********************* Transfer::Response::SSLResultInfo ************************
 ********************************************************************************
 */

String Response::SSLResultInfo::ToString () const
{
    StringBuilder sb;
    sb << "{"sv;
    sb << "subjectCommonName: "sv << fSubjectCommonName << ","sv;
    sb << "subjectCompanyName: "sv << fSubjectCompanyName << ","sv;
    sb << "issuer: "sv << fIssuer << ","sv;
    sb << "sha256Fingerprint: "sv << fSHA256Fingerprint.AsHex () << ","sv;
    sb << "validationStatus: "sv << fValidationStatus;
    sb << "}"sv;
    return sb;
}

/*
 ********************************************************************************
 ******************************* Transfer::Response *****************************
 ********************************************************************************
 */

Response::Response (const BLOB& data, HTTP::Status status, const Mapping<String, String>& headers, const optional<SSLResultInfo>& sslInfo)
    : fData_{data}
    , fStatus_{status}
    , fServerEndpointSSLInfo_{sslInfo}
{
    for (const auto& [name, value] : headers) {
        try {
            fHeaders_.Add (name, value);
        }
        catch (...) {
            // what a server sent: a value HTTP::Headers cannot read is left out, rather than making the whole response unreadable
            DbgTrace ("Transfer::Response: left out header {}: {} - {}"_f, name, value, current_exception ());
        }
    }
}

Response::Response (const BLOB& data, HTTP::Status status, const HTTP::Headers& headers, const optional<SSLResultInfo>& sslInfo)
    : fData_{data}
    , fHeaders_{headers}
    , fStatus_{status}
    , fServerEndpointSSLInfo_{sslInfo}
{
}

optional<InternetMediaType> Response::GetContentType () const
{
    return fHeaders_.contentType ();
}

optional<Charset> Response::GetCharset () const
{
    if (optional<String> hi = fHeaders_.LookupOne (String::FromStringConstant (HTTP::HeaderName::kContentType))) {
        Stroika_ATTRIBUTE_NEVER_DESTROYED static const RegularExpression& kLBL_ = *new RegularExpression{";[ ]*charset="_RegEx};
        if (optional<pair<size_t, size_t>> oi = hi->Find (kLBL_)) {
            return Charset{hi->SubString (oi->second)};
        }
    }
    return nullopt;
}

String Response::ToString (SensitiveData sensitiveData) const
{
    StringBuilder sb;
    sb << "{"sv;
    sb << "headers: "sv << Characters::ToString (fHeaders_, sensitiveData) << ","sv;
    sb << "status: "sv << fStatus_ << ","sv;
    sb << "serverEndpointSSLInfo_: "sv << fServerEndpointSSLInfo_;
    sb << "}"sv;
    return sb;
}

DataExchange::VariantValue Response::GetBodyVariantValue ()
{
    if (auto oct = GetContentType ()) {
        if (DataExchange::InternetMediaTypeRegistry::sThe.IsA (DataExchange::InternetMediaTypes::kJSON, *oct)) {
            return DataExchange::Variant::JSON::Reader{}.Read (GetData ());
        }
    }
    static const auto kExcept_ = Execution::Exception<runtime_error>{"Unrecognized content type"sv};
    Execution::Throw (kExcept_);
}

TypedBLOB Response::GetTypedData () const
{
    return TypedBLOB{.fData = GetData (), .fType = GetContentType ()};
}

InputStream::Ptr<byte> Response::GetDataBinaryInputStream () const
{
    if (not fDataBinaryInputStream_.has_value ()) {
        fDataBinaryInputStream_ = fData_.As<InputStream::Ptr<byte>> ();
    }
    return *fDataBinaryInputStream_;
}

InputStream::Ptr<Character> Response::GetDataTextInputStream () const
{
    if (not fDataTextInputStream_.has_value ()) {
        fDataTextInputStream_ = Streams::BinaryToText::Reader::New (
            GetDataBinaryInputStream (), GetCharset () ? Characters::CodeCvt<>{*GetCharset ()} : Characters::CodeCvt<>{});
    }
    return *fDataTextInputStream_;
}
