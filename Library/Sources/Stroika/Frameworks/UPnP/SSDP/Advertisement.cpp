/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#include "Stroika/Frameworks/StroikaPreComp.h"

#include <cmath>

#include "Stroika/Foundation/Characters/Format.h"
#include "Stroika/Foundation/Characters/Number.h"
#include "Stroika/Foundation/Characters/StringBuilder.h"
#include "Stroika/Foundation/Characters/ToString.h"
#include "Stroika/Foundation/Debug/Trace.h"
#include "Stroika/Foundation/Streams/BinaryToText.h"
#include "Stroika/Foundation/Streams/ExternallyOwnedSpanInputStream.h"
#include "Stroika/Foundation/Streams/MemoryStream.h"
#include "Stroika/Foundation/Streams/TextToBinary.h"
#include "Stroika/Foundation/Time/DateTime.h"

#include "Stroika/Frameworks/UPnP/SSDP/Common.h"

#include "Advertisement.h"

using std::byte;

using namespace Stroika::Foundation;
using namespace Stroika::Foundation::DataExchange;
using namespace Stroika::Foundation::Streams;
using namespace Stroika::Foundation::IO::Network;

using namespace Stroika::Frameworks;
using namespace Stroika::Frameworks::UPnP;
using namespace Stroika::Frameworks::UPnP::SSDP;

/*
 ********************************************************************************
 ****************************** SSDP::Advertisement *****************************
 ********************************************************************************
 */

String Advertisement::ToString () const
{
    Characters::StringBuilder sb;
    sb << "{"sv;
    if (fAlive) {
        sb << "alive : "sv << fAlive;
    }
    sb << ", USN : "sv << fUSN;
    sb << ", location : "sv << fLocation;
    sb << ", server : "sv << fServer;
    sb << ", target : "sv << fTarget;
    if (fMaxAge) {
        sb << ", maxAge : "sv << *fMaxAge;
    }
    sb << ", rawHeaders : "sv << fRawHeaders;
    if (fReceivedOn) {
        sb << ", receivedOn : "sv << *fReceivedOn;
    }
    if (fReceivedAt) {
        sb << ", receivedAt : "sv << *fReceivedAt;
    }
    sb << "}"sv;
    return sb;
}

ObjectVariantMapper Advertisement::kMapperGetter_ ()
{
    ObjectVariantMapper mapper;
    mapper.AddCommonType<Set<String>> ();
    mapper.AddCommonType<optional<Set<String>>> ();
    mapper.AddCommonType<optional<Time::Duration>> ();
    mapper.AddClass<Advertisement> ({
        {"Alive"sv, &Advertisement::fAlive},
        {"USN"sv, &Advertisement::fUSN},
        {"Server"sv, &Advertisement::fServer},
        {"Target"sv, &Advertisement::fTarget},
        {"Raw-Headers"sv, &Advertisement::fRawHeaders},
        {"Max-Age"sv, &Advertisement::fMaxAge},
    });
    return mapper;
};

/*
 ********************************************************************************
 ******************************* SSDP::Serialize ********************************
 ********************************************************************************
 */

Memory::BLOB SSDP::Serialize (const String& headLine, SearchOrNotify searchOrNotify, const Advertisement& ad,
                              const optional<IO::Network::SocketAddress>& notifyGroup)
{
    using namespace Characters::Literals;
    Require (not headLine.Contains ("\n"));
    Require (not headLine.Contains ("\r"));
    Require (headLine.StartsWith ("NOTIFY") or (headLine == "HTTP/1.1 200 OK"));
    Streams::MemoryStream::Ptr<byte> out = Streams::MemoryStream::New<byte> ();
    Streams::TextToBinary::Writer::Ptr textOut = Streams::TextToBinary::Writer::New (out, UnicodeExternalEncodings::eUTF8, ByteOrderMark::eDontInclude);

    // the headers the UPnP Device Architecture gives each, in its order: an ssdp:byebye says only what is going away; a search
    // answer goes to the asker, not to a multicast group (so no HOST), and says neither alive nor byebye (so no NTS)
    bool notify = searchOrNotify == SearchOrNotify::Notify;
    bool byebye = notify and ad.fAlive.has_value () and not *ad.fAlive;
    textOut.Write ("{}\r\n"_f(headLine));
    if (notify) {
        IO::Network::SocketAddress group = notifyGroup.value_or (SSDP::V4::kSocketAddress);
        textOut.Write (
            "Host: {}\r\n"_f(IO::Network::UniformResourceIdentification::Authority{group.GetInternetAddress (), group.GetPort ()}.As<String> ()));
    }
    if (not byebye) {
        textOut.Write ("Cache-Control: max-age={}\r\n"_f(std::llround (ad.fMaxAge.value_or (kDefaultMaxAge).count ())));
    }
    if (not notify) {
        textOut.Write ("Date: {}\r\n"_f(Time::DateTime::NowUTC ().Format (Time::DateTime::kHTTPDateFormat))); // when it was sent - recommended
        textOut.Write ("EXT:\r\n"sv); // with no value - required, for UPnP 1.0 control points
    }
    if (not byebye) {
        // As<String> (), as formatting the URI itself uses its ToString (), which is for debugging: it hides the query's values
        textOut.Write ("Location: {}\r\n"_f(ad.fLocation.As<String> ()));
    }
    if (notify and ad.fAlive.has_value ()) {
        textOut.Write (*ad.fAlive ? "NTS: ssdp:alive\r\n"sv : "NTS: ssdp:byebye\r\n"sv);
    }
    if (not byebye and not ad.fServer.empty ()) {
        textOut.Write ("Server: {}\r\n"_f(ad.fServer));
    }
    if (notify) {
        textOut.Write ("NT: {}\r\n"_f(ad.fTarget));
    }
    else {
        textOut.Write ("ST: {}\r\n"_f(ad.fTarget));
    }
    textOut.Write ("USN: {}\r\n"_f(ad.fUSN));

    // Terminate list of headers
    textOut.Write ("\r\n"sv);

    // need flush API on

    return out.As<Memory::BLOB> ();
}

/*
 ********************************************************************************
 **************************** SSDP::DeSerialize *********************************
 ********************************************************************************
 */

void SSDP::DeSerialize (const Memory::BLOB& b, String* headLine, Advertisement* advertisement)
{
    using namespace Characters::Literals;
    RequireNotNull (headLine);
    RequireNotNull (advertisement);
    *advertisement = Advertisement{};

#if qCompilerAndStdLib_span_requires_explicit_type_for_BLOBCVT_Buggy
    BinaryToText::Reader::Ptr in = BinaryToText::Reader::New (ExternallyOwnedSpanInputStream::New<byte> (span<const byte>{b}));
#else
    BinaryToText::Reader::Ptr in = BinaryToText::Reader::New (ExternallyOwnedSpanInputStream::New<byte> (span{b}));
#endif

    *headLine = in.ReadLine ().Trim ();
    while (true) {
        String line = in.ReadLine ().Trim ();
        if (line.empty ()) {
            break;
        }

        // Need to simplify this code (stroika string util)
        String label;
        String value;
        if (optional<size_t> n = line.Find (':')) {
            label = line.SubString (0, *n);
            value = line.SubString (*n + 1).Trim ();
        }
        if (not label.empty ()) {
            advertisement->fRawHeaders.Add (label, value);
        }
        constexpr auto kLabelComparer_ = String::ThreeWayComparer{Characters::eCaseInsensitive};
        if (kLabelComparer_ (label, "Location"sv) == 0) {
            try {
                advertisement->fLocation = IO::Network::URI{value};
            }
            catch (...) {
                // an unparsable LOCATION is treated as missing - as one with no LOCATION header at all is - rather than
                // losing the rest of what the device said
                DbgTrace ("Ignoring unparsable SSDP Location {}: {}"_f, value, current_exception ());
            }
        }
        else if (kLabelComparer_ (label, "NT"sv) == 0 or kLabelComparer_ (label, "ST"sv) == 0) {
            // NT in a NOTIFY, ST in a search (and in a search response)
            advertisement->fTarget = value;
        }
        else if (kLabelComparer_ (label, "USN"sv) == 0) {
            advertisement->fUSN = value;
        }
        else if (kLabelComparer_ (label, "Server"sv) == 0) {
            advertisement->fServer = value;
        }
        else if (kLabelComparer_ (label, "Cache-Control"sv) == 0) {
            // how long the advertisement is good for: "max-age=1800" (the UPnP spec writes it "max-age = 1800")
            if (optional<size_t> i = value.Find ("max-age"sv, Characters::eCaseInsensitive)) {
                String rest = value.SubString (*i + "max-age"sv.size ()).LTrim ();
                if (rest.StartsWith ("="sv)) {
                    rest           = rest.SubString (1).LTrim ();
                    size_t nDigits = 0;
                    while (nDigits < rest.size () and rest[nDigits].IsDigit ()) {
                        ++nDigits;
                    }
                    if (nDigits != 0) {
                        advertisement->fMaxAge = Time::Duration{
                            static_cast<double> (Characters::Number::ParseQuietly<long long> (rest.SubString (0, nDigits)).value_or (0))};
                    }
                }
            }
        }
        else if (kLabelComparer_ (label, "NTS"sv) == 0) {
            constexpr auto kValueComparer_ = String::ThreeWayComparer{Characters::eCaseInsensitive};
            if (kValueComparer_ (value, "ssdp:alive"sv) == 0) {
                advertisement->fAlive = true;
            }
            else if (kValueComparer_ (value, "ssdp:byebye"sv) == 0) {
                advertisement->fAlive = false;
            }
        }
    }
}
