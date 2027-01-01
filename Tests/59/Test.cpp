/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
//  TEST    Frameworks::UPnP
#include "Stroika/Frameworks/StroikaPreComp.h"

#include <iostream>
#include <map>
#include <set>

#include "Stroika/Foundation/Characters/ToString.h"
#include "Stroika/Foundation/Common/GUID.h"
#include "Stroika/Foundation/Containers/Collection.h"
#include "Stroika/Foundation/Containers/Sequence.h"
#include "Stroika/Foundation/Containers/Set.h"
#include "Stroika/Foundation/DataExchange/BadFormatException.h"
#include "Stroika/Foundation/DataExchange/InternetMediaType.h"
#include "Stroika/Foundation/DataExchange/TypedBLOB.h"
#include "Stroika/Foundation/DataExchange/XML/Common.h" // for qStroika_Foundation_DataExchange_XML_SupportDOM and SupportParsing
#include "Stroika/Foundation/Debug/Assertions.h"
#include "Stroika/Foundation/Debug/Trace.h"
#include "Stroika/Foundation/Debug/Visualizations.h"
#include "Stroika/Foundation/Execution/Finally.h"
#include "Stroika/Foundation/Execution/IntervalTimer.h"
#include "Stroika/Foundation/Execution/Sleep.h"
#include "Stroika/Foundation/Execution/Synchronized.h"
#include "Stroika/Foundation/Execution/Thread.h"
#include "Stroika/Foundation/Execution/WaitForIOReady.h"
#include "Stroika/Foundation/Execution/WaitableEvent.h"
#include "Stroika/Foundation/IO/Network/ConnectionlessSocket.h"
#include "Stroika/Foundation/IO/Network/HTTP/Methods.h"
#include "Stroika/Foundation/IO/Network/HTTP/Status.h"
#include "Stroika/Foundation/IO/Network/Interface.h"
#include "Stroika/Foundation/IO/Network/Transfer/Connection.h"
#include "Stroika/Foundation/Time/DateTime.h"
#if qStroika_HasComponent_libxml2
#include "Stroika/Foundation/DataExchange/XML/Providers/LibXML2.h"
#endif
#if qStroika_HasComponent_xerces
#include "Stroika/Foundation/DataExchange/XML/Providers/Xerces.h"
#endif

#include "Stroika/Frameworks/Test/TestHarness.h"
#include "Stroika/Frameworks/UPnP/DataTypes.h"
#include "Stroika/Frameworks/UPnP/Device.h"
#include "Stroika/Frameworks/UPnP/DeviceDescription.h"
#include "Stroika/Frameworks/UPnP/GENA/Publisher.h"
#include "Stroika/Frameworks/UPnP/GENA/Subscriber.h"
#include "Stroika/Frameworks/UPnP/SOAP/Action.h"
#include "Stroika/Frameworks/UPnP/SSDP/Advertisement.h"
#include "Stroika/Frameworks/UPnP/SSDP/Client/CachingListener.h"
#include "Stroika/Frameworks/UPnP/SSDP/Client/Listener.h"
#include "Stroika/Frameworks/UPnP/SSDP/Client/Search.h"
#include "Stroika/Frameworks/UPnP/SSDP/Common.h"
#include "Stroika/Frameworks/UPnP/SSDP/Server/BasicServer.h"
#include "Stroika/Frameworks/UPnP/SSDP/Server/LocationProvider.h"
#include "Stroika/Frameworks/UPnP/SSDP/Server/PeriodicNotifier.h"
#include "Stroika/Frameworks/UPnP/ServiceDescription.h"
#include "Stroika/Frameworks/WebServer/ConnectionManager.h"
#include "Stroika/Frameworks/WebServer/Router.h"

using namespace Stroika::Foundation;
using namespace Stroika::Foundation::Characters;
using namespace Stroika::Foundation::IO::Network;

using namespace Stroika::Frameworks;
using namespace Stroika::Frameworks::UPnP;

#if qStroika_HasComponent_googletest
namespace {
    GTEST_TEST (Frameworks_UPnP, SSDP_Notify_RoundTrip_)
    {
        Debug::TraceContextBumper ctx{"SSDP_Notify_RoundTrip_"};
        for (bool alive : {true, false}) {
            SSDP::Advertisement a;
            a.fAlive    = alive;
            a.fUSN      = "uuid:315caae0-1335-57bf-a178-24c9ee756627::upnp:rootdevice"sv;
            a.fLocation = URI{"http://192.168.1.2:8080/device.xml"sv};
            a.fServer   = "Linux/6.8 UPnP/1.0 StroikaTest/1.0"sv;
            a.fTarget   = SSDP::kTarget_UPNPRootDevice;

            Memory::BLOB data = SSDP::Serialize ("NOTIFY * HTTP/1.1"sv, SSDP::SearchOrNotify::Notify, a);

            String              headLine;
            SSDP::Advertisement b;
            SSDP::DeSerialize (data, &headLine, &b);
            EXPECT_EQ (headLine, "NOTIFY * HTTP/1.1"sv);
            EXPECT_EQ (b.fAlive, a.fAlive);
            EXPECT_EQ (b.fUSN, a.fUSN);
            EXPECT_EQ (b.fLocation, alive ? a.fLocation : URI{}); // an ssdp:byebye says neither where the device was, nor what it ran
            EXPECT_EQ (b.fServer, alive ? a.fServer : String{});
            EXPECT_EQ (b.fTarget, a.fTarget);
            // and every header the packet carried is kept, raw
            EXPECT_EQ (b.fRawHeaders.LookupValue ("Host"sv), "239.255.255.250:1900"sv);
            EXPECT_EQ (b.fRawHeaders.LookupValue ("NTS"sv), alive ? "ssdp:alive"sv : "ssdp:byebye"sv);
        }
    }

    GTEST_TEST (Frameworks_UPnP, SSDP_MaxAge_)
    {
        Debug::TraceContextBumper ctx{"SSDP_MaxAge_"};
        // an announcement must say it is good until at least the next one - and the UPnP Device Architecture says its
        // CACHE-CONTROL max-age SHOULD be at least 1800 seconds
        SSDP::Advertisement a;
        a.fAlive    = true;
        a.fUSN      = "uuid:315caae0-1335-57bf-a178-24c9ee756627::upnp:rootdevice"sv;
        a.fLocation = URI{"http://192.168.1.2:8080/device.xml"sv};
        a.fTarget   = SSDP::kTarget_UPNPRootDevice;
        String              headLine;
        SSDP::Advertisement b;
        SSDP::DeSerialize (SSDP::Serialize ("NOTIFY * HTTP/1.1"sv, SSDP::SearchOrNotify::Notify, a), &headLine, &b);
        EXPECT_EQ (b.fRawHeaders.LookupValue ("Cache-Control"sv), "max-age=1800"sv);
        EXPECT_EQ (b.fMaxAge, Time::Duration{1800.0});

        // its own, when it has one
        a.fMaxAge = Time::Duration{900.0};
        SSDP::DeSerialize (SSDP::Serialize ("NOTIFY * HTTP/1.1"sv, SSDP::SearchOrNotify::Notify, a), &headLine, &b);
        EXPECT_EQ (b.fMaxAge, a.fMaxAge);

        // and read however another device writes it
        static const char kOtherDevice_[] = "NOTIFY * HTTP/1.1\r\nHOST: 239.255.255.250:1900\r\nCACHE-CONTROL: max-age = 120\r\nNT: "
                                            "upnp:rootdevice\r\nNTS: ssdp:alive\r\n\r\n";
        SSDP::DeSerialize (Memory::BLOB::FromRaw (kOtherDevice_, std::size (kOtherDevice_) - 1), &headLine, &b);
        EXPECT_EQ (b.fMaxAge, Time::Duration{120.0});

        // and kept by Advertisement::kMapper
        EXPECT_EQ (SSDP::Advertisement::kMapper->ToObject<SSDP::Advertisement> (SSDP::Advertisement::kMapper->FromObject (b)).fMaxAge, b.fMaxAge);
    }

    /*
     *  Each SSDP packet has the headers the UPnP Device Architecture gives it: a NOTIFY's HOST is the multicast group it goes
     *  to; an ssdp:byebye has no CACHE-CONTROL, LOCATION or SERVER; a search answer has EXT and DATE, and no HOST or NTS (it goes
     *  to the asker, not to a group).
     */
    GTEST_TEST (Frameworks_UPnP, SSDP_Serialize_Headers_)
    {
        Debug::TraceContextBumper ctx{"SSDP_Serialize_Headers_"};
        SSDP::Advertisement       a;
        a.fAlive    = true;
        a.fUSN      = "uuid:315caae0-1335-57bf-a178-24c9ee756627::upnp:rootdevice"sv;
        a.fLocation = URI{"http://192.168.1.2:8080/device.xml"sv};
        a.fServer   = "Linux/6.8 UPnP/1.0 StroikaTest/1.0"sv;
        a.fTarget   = SSDP::kTarget_UPNPRootDevice;
        // a header of the packet - SSDP's, like HTTP's, are named in any case
        auto header = [] (const Memory::BLOB& packet, const String& name) -> optional<String> {
            String              headLine;
            SSDP::Advertisement d;
            SSDP::DeSerialize (packet, &headLine, &d);
            for (const auto& kv : d.fRawHeaders) {
                if (String::ThreeWayComparer{Characters::eCaseInsensitive}(kv.fKey, name) == 0) {
                    return kv.fValue;
                }
            }
            return nullopt;
        };

        Memory::BLOB alive = SSDP::Serialize ("NOTIFY * HTTP/1.1"sv, SSDP::SearchOrNotify::Notify, a, SSDP::V4::kSocketAddress);
        for (string_view h : {"Host"sv, "Cache-Control"sv, "Location"sv, "NT"sv, "NTS"sv, "Server"sv, "USN"sv}) {
            EXPECT_TRUE (header (alive, h)) << "ssdp:alive has " << h;
        }
        EXPECT_EQ (header (alive, "Host"sv), String{"239.255.255.250:1900"sv});
        // and IPv6's group, for IPv6
        optional<String> host6 = header (SSDP::Serialize ("NOTIFY * HTTP/1.1"sv, SSDP::SearchOrNotify::Notify, a, SSDP::V6::kSocketAddress), "Host"sv);
        EXPECT_EQ (host6 ? host6->ToLowerCase () : String{}, String{"[ff02::c]:1900"sv});

        a.fAlive            = false;
        Memory::BLOB byebye = SSDP::Serialize ("NOTIFY * HTTP/1.1"sv, SSDP::SearchOrNotify::Notify, a);
        for (string_view h : {"Host"sv, "NT"sv, "NTS"sv, "USN"sv}) {
            EXPECT_TRUE (header (byebye, h)) << "ssdp:byebye has " << h;
        }
        for (string_view h : {"Cache-Control"sv, "Location"sv, "Server"sv}) {
            EXPECT_FALSE (header (byebye, h)) << "ssdp:byebye has no " << h;
        }

        a.fAlive            = true; // (and ignored there)
        Memory::BLOB answer = SSDP::Serialize ("HTTP/1.1 200 OK"sv, SSDP::SearchOrNotify::SearchResponse, a);
        EXPECT_EQ (header (answer, "EXT"sv), String{}) << "a search answer has EXT, with no value";
        EXPECT_FALSE (header (answer, "Host"sv)) << "a search answer has no HOST";
        EXPECT_FALSE (header (answer, "NTS"sv)) << "a search answer has no NTS";
        for (string_view h : {"Cache-Control"sv, "Location"sv, "Server"sv, "ST"sv, "USN"sv}) {
            EXPECT_TRUE (header (answer, h)) << "a search answer has " << h;
        }
        // LOCATION: the URL as it is, percent-encoded
        a.fLocation = URI{"http://192.168.1.2:8080/my%20device.xml?id=a%26b"sv};
        EXPECT_EQ (header (SSDP::Serialize ("HTTP/1.1 200 OK"sv, SSDP::SearchOrNotify::SearchResponse, a), "Location"sv),
                   "http://192.168.1.2:8080/my%20device.xml?id=a%26b"sv);
        // and DATE: when it was sent, as an HTTP date
        optional<String> date = header (answer, "Date"sv);
        ASSERT_TRUE (date) << "a search answer has DATE";
        auto sent = Time::DateTime::ParseQuietly (*date, Time::DateTime::kHTTPDateFormat);
        ASSERT_TRUE (sent) << "a search answer's DATE is an HTTP date";
        EXPECT_EQ (sent->Format (Time::DateTime::kHTTPDateFormat), *date); // in the one form an HTTP date is written in
        EXPECT_LT (std::abs ((Time::DateTime::Now () - *sent).count ()), 60) << "a search answer's DATE is when it was sent";
    }

    GTEST_TEST (Frameworks_UPnP, Device_Mapper_)
    {
        // each field serialized under a name saying what it holds - and back
        Debug::TraceContextBumper ctx{"Device_Mapper_"};
        Device                    d;
        d.fDeviceID = "315CAAE0-668D-47C7-A178-24C9EE756627"sv;
        d.fLocation = URI{"http://192.168.1.2:8080/device.xml"};
        d.fServer   = "Linux/6.1 UPnP/1.0 Stroika/3.0"sv;
        Containers::Mapping<String, DataExchange::VariantValue> m =
            Device::kMapper.FromObject (d).As<Containers::Mapping<String, DataExchange::VariantValue>> ();
        EXPECT_EQ (m.Keys ().As<Containers::Set<String>> (), (Containers::Set<String>{"Device-ID"sv, "Location"sv, "Server"sv}));
        EXPECT_EQ (m.LookupValue ("Device-ID"sv).As<String> (), "315caae0-668d-47c7-a178-24c9ee756627"sv); // a GUID's text: lower case
        EXPECT_EQ (m.LookupValue ("Location"sv).As<String> (), d.fLocation.As<String> ());
        Device back = Device::kMapper.ToObject<Device> (Device::kMapper.FromObject (d));
        EXPECT_EQ (back.fDeviceID, d.fDeviceID);
        EXPECT_EQ (back.fLocation, d.fLocation);
        EXPECT_EQ (back.fServer, d.fServer);
    }

    GTEST_TEST (Frameworks_UPnP, DeviceDescription_RoundTrip_)
    {
        Debug::TraceContextBumper ctx{"DeviceDescription_RoundTrip_"};
        DeviceDescription         dd;
        dd.fPresentationURL  = URI{"http://www.sophists.com/100%25%20caf%C3%A9?x=a%26b"sv};
        dd.fDeviceType       = "urn:sophists.com:device:deviceType:1.0"sv;
        dd.fManufactureName  = "Sophist Solutions, Inc."sv;
        dd.fFriendlyName     = "Stroika regression test device"sv;
        dd.fManufacturingURL = URI{"http://www.sophists.com/"sv};
        dd.fModelDescription = "long user-friendly title"sv;
        dd.fModelName        = "model name"sv;
        dd.fModelNumber      = "model number"sv;
        dd.fModelURL         = URI{"http://www.sophists.com/"sv};
        dd.fSerialNumber     = "manufacturer's serial number"sv;
        dd.fUDN              = "uuid:315caae0-1335-57bf-a178-24c9ee756627"sv;
        dd.fServices =
            Containers::Collection<DeviceDescription::Service>{DeviceDescription::Service{.fServiceType = "urn:schemas-upnp-org:service:SwitchPower:1"sv,
                                                                                          .fServiceID = "urn:upnp-org:serviceId:SwitchPower"sv,
                                                                                          .fSCPDURL = URI{"/SwitchPower/description.xml"sv},
                                                                                          .fControlURL  = URI{"/SwitchPower/control"sv},
                                                                                          .fEventSubURL = URI{"/SwitchPower/events"sv}}};

        Memory::BLOB xml = UPnP::Serialize (dd);
        DbgTrace ("xml: {}"_f, String::FromUTF8 (xml.As<string> ()));
#if qStroika_Foundation_DataExchange_XML_SupportParsing
        DeviceDescription back = UPnP::DeSerialize (xml);
        EXPECT_EQ (back.fURLBase, nullopt); // a device built on Stroika sends none
        EXPECT_EQ (back.fPresentationURL, dd.fPresentationURL);
        EXPECT_EQ (back.fDeviceType, dd.fDeviceType);
        EXPECT_EQ (back.fManufactureName, dd.fManufactureName);
        EXPECT_EQ (back.fFriendlyName, dd.fFriendlyName);
        EXPECT_EQ (back.fManufacturingURL, dd.fManufacturingURL);
        EXPECT_EQ (back.fModelDescription, dd.fModelDescription);
        EXPECT_EQ (back.fModelName, dd.fModelName);
        EXPECT_EQ (back.fModelNumber, dd.fModelNumber);
        EXPECT_EQ (back.fModelURL, dd.fModelURL);
        EXPECT_EQ (back.fSerialNumber, dd.fSerialNumber);
        EXPECT_EQ (back.fUDN, dd.fUDN);
        // and its service, with each of its URLs
        optional<DeviceDescription::Service> service = back.fServices ? back.fServices->First () : nullopt;
        EXPECT_TRUE (service.has_value () and back.fServices->size () == 1);
        if (service) {
            const DeviceDescription::Service was = *dd.fServices->First ();
            EXPECT_EQ (service->fServiceType, was.fServiceType);
            EXPECT_EQ (service->fServiceID, was.fServiceID);
            EXPECT_EQ (service->fSCPDURL, was.fSCPDURL);
            EXPECT_EQ (service->fControlURL, was.fControlURL);
            EXPECT_EQ (service->fEventSubURL, was.fEventSubURL);
        }
#else
        Stroika::Frameworks::Test::WarnTestIssue (
            "DeviceDescription_RoundTrip_ only checks Serialize: this configuration has no XML parser");
#endif
    }

    /*
     *  An older (UPnP 1.0) device's <URLBase>: read into fURLBase, and the description's relative URLs resolve against it,
     *  not against where the description was read from - as a control point must (UPnP Device Architecture 1.0). An empty one
     *  is none; one that is not a URL is taken for none, rather than failing the read.
     */
    GTEST_TEST (Frameworks_UPnP, DeviceDescription_URLBase_)
    {
        Debug::TraceContextBumper ctx{"DeviceDescription_URLBase_"};
#if not qStroika_Foundation_DataExchange_XML_SupportParsing
        GTEST_SKIP () << "no XML parser built in (neither libxml2 nor Xerces)";
#endif
        auto read = [] (const String& urlBase) {
            string xml = "<?xml version=\"1.0\"?><root xmlns=\"urn:schemas-upnp-org:device-1-0\"><specVersion><major>1</major>"
                         "<minor>0</minor></specVersion>{}<device><deviceType>urn:schemas-upnp-org:device:BinaryLight:1</deviceType>"
                         "<friendlyName>a UPnP 1.0 light</friendlyName><manufacturer>m</manufacturer><modelName>n</modelName>"
                         "<UDN>uuid:315caae0-1335-57bf-a178-24c9ee756628</UDN><serviceList><service>"
                         "<serviceType>urn:schemas-upnp-org:service:SwitchPower:1</serviceType>"
                         "<serviceId>urn:upnp-org:serviceId:SwitchPower</serviceId><SCPDURL>SwitchPower.xml</SCPDURL>"
                         "<controlURL>/upnp/control</controlURL><eventSubURL>/upnp/event</eventSubURL></service></serviceList>"
                         "</device></root>"_f(urlBase)
                             .AsUTF8<string> ();
            return UPnP::DeSerialize (Memory::BLOB{as_bytes (span{xml})});
        };
        const URI location{"http://192.168.1.5:5000/description.xml"sv}; // where it was read from
        // with one: each URL is relative to it
        const DeviceDescription dd = read ("<URLBase>http://192.168.1.5:49152/</URLBase>"sv);
        EXPECT_EQ (dd.fURLBase, URI{"http://192.168.1.5:49152/"sv});
        ASSERT_TRUE (dd.fServices and dd.fServices->size () == 1);
        const DeviceDescription::Service s    = *dd.fServices->First ();
        const URI                        base = dd.fURLBase.value_or (location);
        EXPECT_EQ (base.Combine (s.fControlURL), URI{"http://192.168.1.5:49152/upnp/control"sv});
        EXPECT_EQ (base.Combine (s.fSCPDURL), URI{"http://192.168.1.5:49152/SwitchPower.xml"sv});
        // without one, or with an empty one: relative to where it was read from
        EXPECT_EQ (read (""sv).fURLBase, nullopt);
        EXPECT_EQ (read ("<URLBase> </URLBase>"sv).fURLBase, nullopt);
        EXPECT_EQ (read (""sv).fURLBase.value_or (location).Combine (s.fControlURL), URI{"http://192.168.1.5:5000/upnp/control"sv});
        // one that is not a URL (not ASCII): taken for none
        EXPECT_EQ (read (L"<URLBase>http://\u00e9/</URLBase>"sv).fURLBase, nullopt);
    }

    /*
     *  Resolve makes each of a description's URLs absolute - against its fURLBase if it has one, else where it was read from -
     *  leaving one already absolute as it is, and an empty one (a service with no events) empty; and clears fURLBase.
     */
    GTEST_TEST (Frameworks_UPnP, DeviceDescription_Resolve_)
    {
        Debug::TraceContextBumper ctx{"DeviceDescription_Resolve_"};
        const URI                 location{"http://192.168.1.5:5000/dev/description.xml"sv}; // where it was read from
        DeviceDescription         dd;
        dd.fPresentationURL  = URI{"/presentation"sv};
        dd.fManufacturingURL = URI{"http://www.example.com/"sv}; // absolute already
        dd.fModelURL         = URI{"model.html"sv};
        dd.fIcons            = Containers::Collection<DeviceDescription::Icon>{DeviceDescription::Icon{.fURL = URI{"icons/48.png"sv}}};
        dd.fServices         = Containers::Collection<DeviceDescription::Service>{
            DeviceDescription::Service{.fServiceID   = "urn:upnp-org:serviceId:SwitchPower"sv,
                                       .fSCPDURL     = URI{"SwitchPower.xml"sv},
                                       .fControlURL  = URI{"/upnp/control"sv},
                                       .fEventSubURL = URI{"/upnp/event"sv}},
            // and one with no events: its fEventSubURL empty
            DeviceDescription::Service{.fServiceID = "urn:upnp-org:serviceId:Silent"sv, .fSCPDURL = URI{"Silent.xml"sv}, .fControlURL = URI{"/upnp/silent"sv}}};
        auto service = [] (const DeviceDescription& d, const String& id) {
            return *d.fServices->First ([&] (const DeviceDescription::Service& s) { return s.fServiceID == id; });
        };
        // without a URLBase: relative to where it was read from
        {
            const DeviceDescription r = dd.Resolve (location);
            EXPECT_EQ (r.fURLBase, nullopt);
            EXPECT_EQ (r.fPresentationURL, URI{"http://192.168.1.5:5000/presentation"sv});
            EXPECT_EQ (r.fManufacturingURL, URI{"http://www.example.com/"sv});
            EXPECT_EQ (r.fModelURL, URI{"http://192.168.1.5:5000/dev/model.html"sv});
            EXPECT_EQ (r.fIcons->First ()->fURL, URI{"http://192.168.1.5:5000/dev/icons/48.png"sv});
            const DeviceDescription::Service switchPower = service (r, "urn:upnp-org:serviceId:SwitchPower"sv);
            EXPECT_EQ (switchPower.fSCPDURL, URI{"http://192.168.1.5:5000/dev/SwitchPower.xml"sv});
            EXPECT_EQ (switchPower.fControlURL, URI{"http://192.168.1.5:5000/upnp/control"sv});
            EXPECT_EQ (switchPower.fEventSubURL, URI{"http://192.168.1.5:5000/upnp/event"sv});
            EXPECT_EQ (service (r, "urn:upnp-org:serviceId:Silent"sv).fEventSubURL, URI{}); // not the base, as Combine would make it
            EXPECT_EQ (r.Resolve (URI{"http://10.0.0.1/"sv}).fModelURL, r.fModelURL);       // once absolute, it stays so
        }
        // with one: relative to it instead
        {
            dd.fURLBase               = URI{"http://192.168.1.5:49152/"sv};
            const DeviceDescription r = dd.Resolve (location);
            EXPECT_EQ (r.fURLBase, nullopt);
            EXPECT_EQ (r.fModelURL, URI{"http://192.168.1.5:49152/model.html"sv});
            EXPECT_EQ (service (r, "urn:upnp-org:serviceId:SwitchPower"sv).fControlURL, URI{"http://192.168.1.5:49152/upnp/control"sv});
        }
    }

    /*
     *  A device as another stack writes one: its elements in another order, a vendor's (DLNA's) elements - one inside a list -
     *  and an embedded <deviceList>, which DeviceDescription has no field for, with mixed content in it. What it knows is read,
     *  the rest skipped. And a URL that is not one, an icon size that is not a number, an element given twice (the last read)
     *  and text where nothing is declared, do not fail the whole description.
     */
    GTEST_TEST (Frameworks_UPnP, DeviceDescription_Others_)
    {
        Debug::TraceContextBumper ctx{"DeviceDescription_Others_"};
#if not qStroika_Foundation_DataExchange_XML_SupportParsing
        GTEST_SKIP () << "no XML parser built in (neither libxml2 nor Xerces)";
#endif
        constexpr string_view   kDevice_ = R"(<?xml version="1.0"?>
<root xmlns="urn:schemas-upnp-org:device-1-0" xmlns:dlna="urn:schemas-dlna-org:device-1-0">
  <specVersion><major>1</major><minor>0</minor></specVersion>
  <device>
    a device's stray text
    <UDN>uuid:315caae0-1335-57bf-a178-24c9ee756629</UDN>
    <deviceType>urn:schemas-upnp-org:device:InternetGatewayDevice:1</deviceType>
    <friendlyName>a router</friendlyName>
    <manufacturer>m</manufacturer>
    <manufacturerURL>http://[192.168.1.1/</manufacturerURL>
    <modelName>n</modelName>
    <modelNumber>1</modelNumber>
    <modelNumber>2</modelNumber>
    <dlna:X_DLNADOC>DMS-1.50</dlna:X_DLNADOC>
    <iconList><icon><mimetype>image/png</mimetype><width>48</width><height>32</height><depth>24</depth><url>/i.png</url></icon><icon><mimetype>image/jpeg</mimetype><width>48px</width><height>48</height><depth>24</depth><url>/i.jpg</url></icon></iconList>
    <serviceList>stray text<service><serviceType>urn:schemas-upnp-org:service:Layer3Forwarding:1</serviceType><serviceId>urn:upnp-org:serviceId:L3Forwarding1</serviceId><SCPDURL>/l3f.xml</SCPDURL><controlURL>/l3f</controlURL><eventSubURL>/l3fe</eventSubURL></service><dlna:X_note>a vendor's</dlna:X_note></serviceList>
    <deviceList><device><deviceType>urn:schemas-upnp-org:device:WANDevice:1</deviceType><friendlyName>a <b>WAN</b> device</friendlyName></device></deviceList>
    <presentationURL>http://192.168.1.1/</presentationURL>
  </device>
</root>
)";
        const DeviceDescription dd       = UPnP::DeSerialize (Memory::BLOB{as_bytes (span{kDevice_})});
        EXPECT_EQ (dd.fUDN, "uuid:315caae0-1335-57bf-a178-24c9ee756629"sv);
        EXPECT_EQ (dd.fDeviceType, "urn:schemas-upnp-org:device:InternetGatewayDevice:1"sv);
        EXPECT_EQ (dd.fFriendlyName, "a router"sv); // not the embedded device's
        EXPECT_EQ (dd.fManufactureName, "m"sv);
        EXPECT_EQ (dd.fModelName, "n"sv);
        EXPECT_EQ (dd.fModelNumber, "2"sv); // given twice: the last
        EXPECT_EQ (dd.fPresentationURL, URI{"http://192.168.1.1/"sv});
        EXPECT_EQ (dd.fManufacturingURL, URI{}); // not a URL: read as an empty one
        ASSERT_TRUE (dd.fIcons and dd.fIcons->size () == 2);
        auto iconAt = [&] (const URI& url) { return dd.fIcons->First ([&] (const DeviceDescription::Icon& i) { return i.fURL == url; }); };
        optional<DeviceDescription::Icon> png = iconAt (URI{"/i.png"sv});
        ASSERT_TRUE (png);
        EXPECT_EQ (png->fMimeType, InternetMediaType{"image/png"sv});
        EXPECT_EQ (png->fHorizontalPixels, uint16_t{48});
        EXPECT_EQ (png->fVerticalPixels, uint16_t{32});
        EXPECT_EQ (png->fColorDepth, uint16_t{24});
        optional<DeviceDescription::Icon> jpeg = iconAt (URI{"/i.jpg"sv});
        ASSERT_TRUE (jpeg);
        EXPECT_EQ (jpeg->fHorizontalPixels, DeviceDescription::Icon{}.fHorizontalPixels); // not a number: absent, so its default
        ASSERT_TRUE (dd.fServices and dd.fServices->size () == 1);
        const DeviceDescription::Service service = *dd.fServices->First ();
        EXPECT_EQ (service.fServiceID, "urn:upnp-org:serviceId:L3Forwarding1"sv);
        EXPECT_EQ (service.fControlURL, URI{"/l3f"sv});
    }

    GTEST_TEST (Frameworks_UPnP, ServiceDescription_RoundTrip_)
    {
        Debug::TraceContextBumper ctx{"ServiceDescription_RoundTrip_"};
        using SD = ServiceDescription;
        // each part of an SCPD: in and out arguments (one a retval), an action with none, a state variable not evented, one with
        // allowed values (one XML must quote), and one with an allowed range
        const SD sd{
            .fActions = {SD::Action{.fName = "SetTarget"sv, .fArguments = {{.fName = "newTargetValue"sv, .fRelatedStateVariable = "Target"sv}}},
                         SD::Action{.fName = "GetStatus"sv,
                                    .fArguments = {{.fName = "ResultStatus"sv, .fDirection = SD::Argument::Direction::eOut, .fRetval = true, .fRelatedStateVariable = "Status"sv}}},
                         SD::Action{.fName = "Reset"sv}},
            .fStateVariables = {SD::StateVariable{.fName = "Target"sv, .fDataType = "boolean"sv, .fDefaultValue = "0"sv, .fSendEvents = false},
                                SD::StateVariable{.fName = "Status"sv, .fDataType = "boolean"sv, .fDefaultValue = "0"sv},
                                SD::StateVariable{.fName = "Mode"sv, .fDataType = "string"sv, .fAllowedValues = {"Auto"sv, "R&D <x>"sv}},
                                SD::StateVariable{.fName     = "Level"sv,
                                                  .fDataType = "ui1"sv,
                                                  .fAllowedValueRange = SD::AllowedValueRange{.fMinimum = "0"sv, .fMaximum = "100"sv, .fStep = "5"sv}}}};
        Memory::BLOB xml = Serialize (sd);
        DbgTrace ("xml: {}"_f, String::FromUTF8 (xml.As<string> ()));
#if qStroika_Foundation_DataExchange_XML_SupportParsing
        SD back;
        DeSerialize (xml, &back);
        EXPECT_EQ (back, sd) << back.ToString ().AsNarrowSDKString ();
#else
        Stroika::Frameworks::Test::WarnTestIssue (
            "ServiceDescription_RoundTrip_ only checks Serialize: this configuration has no XML parser");
#endif
    }

    GTEST_TEST (Frameworks_UPnP, ServiceDescription_ArgumentDirectionNamed_)
    {
        // printed by its name, not as a number (its XML spelling - in or out - is ServiceDescription's own: ServiceDescription_RoundTrip_)
        using Direction = ServiceDescription::Argument::Direction;
        EXPECT_EQ (Characters::ToString (Direction::eOut), "Out");
        EXPECT_EQ ("{}"_f(Direction::eIn), "In");
    }

#if qStroika_Foundation_DataExchange_XML_SupportDOM and qStroika_Foundation_DataExchange_XML_SupportSchema and qStroika_Foundation_DataExchange_XML_SupportParsing
    /*
     *  What Serialize writes, held against the schemas UPnP publishes. Until this, the two descriptions were only ever
     *  read back by Stroika's own reader - which proves they round-trip, not that anyone else would accept them.
     *
     *  Both halves matter. A device description holds against device-1-0.xsd exactly as published. An SCPD holds
     *  against service-1-0.xsd only once its sendEvents/multicast enumerations are widened to the values the
     *  specification gives them, which is the one correction ServiceDescriptionSchema makes and the reason a test for
     *  sendEvents="no" is here: as published, the schema refuses it, and so refuses every real device.
     */
    GTEST_TEST (Frameworks_UPnP, DescriptionsValidateAgainstPublishedSchemas_)
    {
        Debug::TraceContextBumper ctx{"DescriptionsValidateAgainstPublishedSchemas_"};
        // named with no provider, each gives Stroika's default one's schema - the form nearly every caller wants
        EXPECT_TRUE (UPnP::DeviceDescriptionSchema () != nullptr);
        EXPECT_TRUE (UPnP::ServiceDescriptionSchema () != nullptr);
        Containers::Sequence<const DataExchange::XML::Providers::IXMLProvider*> providers{nullptr}; // nullptr: whichever is default
#if qStroika_HasComponent_libxml2
        providers += &DataExchange::XML::Providers::LibXML2::kDefaultProvider;
#endif
#if qStroika_HasComponent_xerces
        providers += &DataExchange::XML::Providers::Xerces::kDefaultProvider;
#endif
        // every field a DeviceDescription has - the optional ones are where an element lands in the wrong place
        DeviceDescription dd;
        dd.fURLBase          = URI{"http://192.168.1.5:49152/"sv};
        dd.fPresentationURL  = URI{"http://www.sophists.com/"sv};
        dd.fDeviceType       = "urn:sophists.com:device:deviceType:1.0"sv;
        dd.fManufactureName  = "Sophist Solutions, Inc."sv;
        dd.fFriendlyName     = "Stroika regression test device"sv;
        dd.fManufacturingURL = URI{"http://www.sophists.com/"sv};
        dd.fModelDescription = "long user-friendly title"sv;
        dd.fModelName        = "model name"sv;
        dd.fModelNumber      = "model number"sv;
        dd.fModelURL         = URI{"http://www.sophists.com/"sv};
        dd.fSerialNumber     = "manufacturer's serial number"sv;
        dd.fUDN              = "uuid:315caae0-1335-57bf-a178-24c9ee756627"sv;
        dd.fUPC              = "123456789012"sv;
        dd.fIcons            = Containers::Collection<DeviceDescription::Icon>{
            DeviceDescription::Icon{.fMimeType = InternetMediaType{"image/png"sv}, .fURL = URI{"/icon.png"sv}}};
        dd.fServices =
            Containers::Collection<DeviceDescription::Service>{DeviceDescription::Service{.fServiceType = "urn:schemas-upnp-org:service:SwitchPower:1"sv,
                                                                                          .fServiceID = "urn:upnp-org:serviceId:SwitchPower"sv,
                                                                                          .fSCPDURL = URI{"/SwitchPower/description.xml"sv},
                                                                                          .fControlURL  = URI{"/SwitchPower/control"sv},
                                                                                          .fEventSubURL = URI{"/SwitchPower/events"sv}}};
        // every part of an SCPD: in and out arguments (one a retval), an action with none, a state variable not
        // evented, one with allowed values (one XML must quote), and one with an allowed range
        using SD = ServiceDescription;
        const SD sd{
            .fActions = {SD::Action{.fName = "SetTarget"sv, .fArguments = {{.fName = "newTargetValue"sv, .fRelatedStateVariable = "Target"sv}}},
                         SD::Action{.fName = "GetStatus"sv,
                                    .fArguments = {{.fName = "ResultStatus"sv, .fDirection = SD::Argument::Direction::eOut, .fRetval = true, .fRelatedStateVariable = "Status"sv}}},
                         SD::Action{.fName = "Reset"sv}},
            .fStateVariables = {SD::StateVariable{.fName = "Target"sv, .fDataType = "boolean"sv, .fDefaultValue = "0"sv, .fSendEvents = false},
                                SD::StateVariable{.fName = "Status"sv, .fDataType = "boolean"sv, .fDefaultValue = "0"sv},
                                SD::StateVariable{.fName = "Mode"sv, .fDataType = "string"sv, .fAllowedValues = {"Auto"sv, "R&D <x>"sv}},
                                SD::StateVariable{.fName     = "Level"sv,
                                                  .fDataType = "ui1"sv,
                                                  .fAllowedValueRange = SD::AllowedValueRange{.fMinimum = "0"sv, .fMaximum = "100"sv, .fStep = "5"sv}}}};
        for (const DataExchange::XML::Providers::IXMLProvider* p : providers) {
            const DataExchange::XML::Options kXMLOptions_{.fProvider = p};
            const DeviceDescription::Options kPlainDevice_{.fXMLOptions = kXMLOptions_};
            const DeviceDescription::Options kValidatingDevice_{.fXMLOptions          = kXMLOptions_,
                                                                .fValidateReadAgainst = UPnP::DeviceDescriptionSchema (kXMLOptions_)};
            const SD::Options kValidatingService_{.fXMLOptions = kXMLOptions_, .fValidateReadAgainst = UPnP::ServiceDescriptionSchema (kXMLOptions_)};
            {
                const Memory::BLOB written = UPnP::Serialize (dd, kPlainDevice_);
                EXPECT_NO_THROW (UPnP::DeSerialize (written, kValidatingDevice_)) << written.As<string> ();
                EXPECT_EQ (UPnP::DeSerialize (written, kValidatingDevice_).fUDN, dd.fUDN) << "and still reads as itself";
                EXPECT_EQ (UPnP::DeSerialize (written, kValidatingDevice_).fURLBase, dd.fURLBase);
            }
            {
                const Memory::BLOB written = Serialize (sd, SD::Options{.fXMLOptions = kXMLOptions_});
                SD                 back;
                EXPECT_NO_THROW (DeSerialize (written, &back, kValidatingService_)) << written.As<string> ();
                EXPECT_EQ (back, sd) << back.ToString ().AsNarrowSDKString ();
            }
            {
                // sendEvents="no" - what a real device sends, and what service-1-0.xsd AS PUBLISHED refuses
                constexpr string_view kRealWorld_ =
                    "<?xml version=\"1.0\"?>"
                    "<scpd xmlns=\"urn:schemas-upnp-org:service-1-0\"><specVersion><major>1</major><minor>0</minor></specVersion>"
                    "<actionList><action><name>GetTotalBytesSent</name><argumentList><argument><name>NewTotalBytesSent</name>"
                    "<direction>out</direction><relatedStateVariable>TotalBytesSent</relatedStateVariable></argument>"
                    "</argumentList></action></actionList>"
                    "<serviceStateTable><stateVariable sendEvents=\"no\"><name>TotalBytesSent</name><dataType>ui4</dataType>"
                    "</stateVariable></serviceStateTable></scpd>"sv;
                SD back;
                EXPECT_NO_THROW (DeSerialize (Memory::BLOB{as_bytes (span{kRealWorld_})}, &back, kValidatingService_));
                EXPECT_EQ (back.fStateVariables.size (), 1u);
                EXPECT_FALSE (back.fStateVariables[0].fSendEvents);
            }
            {
                // and a description that is NOT one is refused - so the above is validation passing, not validation absent
                constexpr string_view kNotADevice_ =
                    "<?xml version=\"1.0\"?><root xmlns=\"urn:schemas-upnp-org:device-1-0\"><device><nonsense/></device></root>"sv;
                EXPECT_ANY_THROW (UPnP::DeSerialize (Memory::BLOB{as_bytes (span{kNotADevice_})}, kValidatingDevice_));
                // but read without a schema, as by default, it is tolerated - UPnP devices in the field are loose
                EXPECT_NO_THROW (UPnP::DeSerialize (Memory::BLOB{as_bytes (span{kNotADevice_})}, kPlainDevice_));
            }
        }
    }

    /*
     *  Each schema accessor compiles once per provider, and keeps it: asked again, it gives the very schema it gave before -
     *  and each provider, and each of SOAP's two envelope schemas, has its own.
     */
    GTEST_TEST (Frameworks_UPnP, SchemasCompiledOncePerProvider_)
    {
        EXPECT_EQ (UPnP::DeviceDescriptionSchema ().GetRep (), UPnP::DeviceDescriptionSchema ().GetRep ());
        EXPECT_EQ (UPnP::ServiceDescriptionSchema ().GetRep (), UPnP::ServiceDescriptionSchema ().GetRep ());
        EXPECT_EQ (WebService::SOAP::EnvelopeSchema ().GetRep (), WebService::SOAP::EnvelopeSchema ().GetRep ());
        EXPECT_EQ (WebService::SOAP::EnvelopeSchema ({}, false).GetRep (), WebService::SOAP::EnvelopeSchema ({}, false).GetRep ());
        EXPECT_NE (WebService::SOAP::EnvelopeSchema ({}, true).GetRep (), WebService::SOAP::EnvelopeSchema ({}, false).GetRep ());
#if qStroika_HasComponent_libxml2 and qStroika_HasComponent_xerces
        const DataExchange::XML::Options kLibXML2_{.fProvider = &DataExchange::XML::Providers::LibXML2::kDefaultProvider};
        const DataExchange::XML::Options kXerces_{.fProvider = &DataExchange::XML::Providers::Xerces::kDefaultProvider};
        EXPECT_EQ (UPnP::DeviceDescriptionSchema (kXerces_).GetRep (), UPnP::DeviceDescriptionSchema (kXerces_).GetRep ());
        EXPECT_NE (UPnP::DeviceDescriptionSchema (kLibXML2_).GetRep (), UPnP::DeviceDescriptionSchema (kXerces_).GetRep ());
#endif
    }

    /*
     *  What Serialize writes is checked by default (Options::fValidateWrite), with each provider: a description its schema
     *  refuses throws, and with the check off is written as asked - and still reads back.
     */
    GTEST_TEST (Frameworks_UPnP, DescriptionsCheckedAsWritten_)
    {
        Debug::TraceContextBumper                                               ctx{"DescriptionsCheckedAsWritten_"};
        Containers::Sequence<const DataExchange::XML::Providers::IXMLProvider*> providers{nullptr}; // nullptr: whichever is default
#if qStroika_HasComponent_libxml2
        providers += &DataExchange::XML::Providers::LibXML2::kDefaultProvider;
#endif
#if qStroika_HasComponent_xerces
        providers += &DataExchange::XML::Providers::Xerces::kDefaultProvider;
#endif
        // a device with no services: device-1-0 requires a <service>
        DeviceDescription noServices;
        noServices.fDeviceType      = "urn:schemas-upnp-org:device:BinaryLight:1"sv;
        noServices.fManufactureName = "Sophist Solutions, Inc."sv;
        noServices.fFriendlyName    = "Stroika regression test lamp"sv;
        noServices.fModelName       = "model name"sv;
        noServices.fUDN             = "uuid:315caae0-1335-57bf-a178-24c9ee756628"sv;
        // a state variable of a vendor's own data type: service-1-0 allows only UPnP's
        using SD = ServiceDescription;
        const SD vendorType{.fStateVariables = {SD::StateVariable{.fName = "Target"sv, .fDataType = "x-vendor-boolean"sv}}};
        for (const DataExchange::XML::Providers::IXMLProvider* p : providers) {
            const DataExchange::XML::Options kXMLOptions_{.fProvider = p};
            EXPECT_THROW (UPnP::Serialize (noServices, DeviceDescription::Options{.fXMLOptions = kXMLOptions_}), DataExchange::BadFormatException);
            const Memory::BLOB writtenAnyway =
                UPnP::Serialize (noServices, DeviceDescription::Options{.fXMLOptions = kXMLOptions_, .fValidateWrite = false});
            EXPECT_EQ (UPnP::DeSerialize (writtenAnyway, DeviceDescription::Options{.fXMLOptions = kXMLOptions_}).fUDN, noServices.fUDN);
            EXPECT_THROW (Serialize (vendorType, SD::Options{.fXMLOptions = kXMLOptions_}), DataExchange::BadFormatException);
            SD back;
            DeSerialize (Serialize (vendorType, SD::Options{.fXMLOptions = kXMLOptions_, .fValidateWrite = false}), &back,
                         SD::Options{.fXMLOptions = kXMLOptions_});
            EXPECT_EQ (back, vendorType) << back.ToString ().AsNarrowSDKString ();
        }
    }
#endif

#if qStroika_Foundation_DataExchange_XML_SupportParsing
    GTEST_TEST (Frameworks_UPnP, ServiceDescription_Others_)
    {
        Debug::TraceContextBumper ctx{"ServiceDescription_Others_"};
        using SD = ServiceDescription;
        // as another stack writes one: an argument's elements in another order, a vendor's elements and attributes, no
        // sendEvents (so yes), a <retval> with text in it, and text in a list
        constexpr string_view kSCPD_ = R"(<?xml version="1.0" encoding="utf-8"?>
<scpd xmlns="urn:schemas-upnp-org:service-1-0" xmlns:v="urn:vendor-example">
  <specVersion><major>1</major><minor>1</minor></specVersion>
  <actionList>
    <action>
      <name>GetVolume</name>
      <argumentList>
        <argument><name>Channel</name><direction>in</direction><relatedStateVariable>A_ARG_TYPE_Channel</relatedStateVariable></argument>
        <argument><name>CurrentVolume</name><relatedStateVariable>Volume</relatedStateVariable><retval /><direction>out</direction></argument>
        <v:extra>a vendor's, in a list</v:extra>
      </argumentList>
      <v:note>a vendor's - <b>with</b> mixed content</v:note>
    </action>
    <action>
      <name>GetMute</name>
      <argumentList>
        <argument><name>CurrentMute</name><direction>out</direction><retval>1</retval><relatedStateVariable>Mute</relatedStateVariable></argument>
      </argumentList>
    </action>
  </actionList>
  <serviceStateTable>
    stray text
    <stateVariable sendEvents="no" multicast="no"><name>A_ARG_TYPE_Channel</name><dataType>string</dataType><allowedValueList><allowedValue>Master</allowedValue><allowedValue>LF</allowedValue></allowedValueList></stateVariable>
    <stateVariable><name>Volume</name><dataType>ui2</dataType><allowedValueRange><minimum>0</minimum><maximum>100</maximum></allowedValueRange></stateVariable>
  </serviceStateTable>
</scpd>
)";
        SD                    sd;
        DeSerialize (Memory::BLOB{as_bytes (span{kSCPD_})}, &sd);
        const SD expected{
            .fActions = {SD::Action{.fName = "GetVolume"sv,
                                    .fArguments = {{.fName = "Channel"sv, .fRelatedStateVariable = "A_ARG_TYPE_Channel"sv},
                                                   {.fName = "CurrentVolume"sv, .fDirection = SD::Argument::Direction::eOut, .fRetval = true, .fRelatedStateVariable = "Volume"sv}}},
                         SD::Action{.fName = "GetMute"sv,
                                    .fArguments = {{.fName = "CurrentMute"sv, .fDirection = SD::Argument::Direction::eOut, .fRetval = true, .fRelatedStateVariable = "Mute"sv}}}},
            .fStateVariables = {
                SD::StateVariable{.fName = "A_ARG_TYPE_Channel"sv, .fDataType = "string"sv, .fSendEvents = false, .fAllowedValues = {"Master"sv, "LF"sv}},
                SD::StateVariable{.fName = "Volume"sv, .fDataType = "ui2"sv, .fAllowedValueRange = SD::AllowedValueRange{.fMinimum = "0"sv, .fMaximum = "100"sv}}}};
        EXPECT_EQ (sd, expected) << sd.ToString ().AsNarrowSDKString ();
    }

    /*
     *  ServiceDescription::Options::fXMLOptions is honoured reading - so one library's UPnP need not use the provider another's does, and nullptr
     *  means Stroika's default. Writing uses no provider, so what is written reads back whichever reads it.
     */
    GTEST_TEST (Frameworks_UPnP, ServiceDescription_XMLProviderOption_)
    {
        Debug::TraceContextBumper ctx{"ServiceDescription_XMLProviderOption_"};
        using SD = ServiceDescription;
        const SD sd{.fActions = {SD::Action{.fName = "SetTarget"sv, .fArguments = {{.fName = "newTargetValue"sv, .fRelatedStateVariable = "Target"sv}}}},
                    .fStateVariables = {SD::StateVariable{.fName = "Target"sv, .fDataType = "boolean"sv, .fAllowedValues = {"0"sv, "1"sv}}}};
        Containers::Sequence<const DataExchange::XML::Providers::IXMLProvider*> providers{nullptr}; // nullptr: whichever is default
#if qStroika_HasComponent_libxml2
        providers += &DataExchange::XML::Providers::LibXML2::kDefaultProvider;
#endif
#if qStroika_HasComponent_xerces
        providers += &DataExchange::XML::Providers::Xerces::kDefaultProvider;
#endif
        EXPECT_GE (providers.size (), 2u) << "this build configured no XML provider at all?";
        const Memory::BLOB written = Serialize (sd);
        for (const DataExchange::XML::Providers::IXMLProvider* p : providers) {
            SD back;
            DeSerialize (written, &back, SD::Options{.fXMLOptions = {.fProvider = p}});
            EXPECT_EQ (back, sd) << back.ToString ().AsNarrowSDKString ();
        }
    }
#endif

    /*
     *  UPnP's data types: each written as UPnP writes it, and read back; read as UPnP says to - a boolean in each of its spellings,
     *  an integer with a + and leading zeros, spaces round any but a string or char - and refused when not one: out of range, or
     *  not a number at all.
     */
    GTEST_TEST (Frameworks_UPnP, DataTypes_)
    {
        Debug::TraceContextBumper ctx{"DataTypes_"};
        using namespace UPnP::DataTypes;
        auto roundTrip = []<typename T> (const T& v, const String& text) {
            EXPECT_EQ (ToText (v), text);
            EXPECT_EQ (FromText<T> (text), v) << text.AsNarrowSDKString ();
        };
        roundTrip (true, "1"sv);
        roundTrip (false, "0"sv);
        roundTrip (uint8_t{255}, "255"sv);
        roundTrip (uint32_t{4294967295u}, "4294967295"sv);
        roundTrip (int8_t{-128}, "-128"sv);
        roundTrip (int32_t{-5}, "-5"sv);
        roundTrip (int64_t{9007199254740993}, "9007199254740993"sv);
        roundTrip (0.1, "0.1"sv);
        roundTrip (1e300, "1E+300"sv);
        roundTrip (2.5f, "2.5"sv);
        roundTrip (Characters::Character{'x'}, "x"sv);
        roundTrip (String{"a < b"sv}, "a < b"sv); // as it is: quoting it is XML's job
        roundTrip (Time::Date{chrono::year{2026}, chrono::October, chrono::day{8}}, "2026-10-08"sv);
        roundTrip (Time::TimeOfDay{14, 30, 5}, "14:30:05"sv);
        roundTrip (Memory::BLOB{0x01, 0xfe, 0x7f}, "Af5/"sv);
        roundTrip (URI{"http://192.168.1.2:8080/device.xml"sv}, "http://192.168.1.2:8080/device.xml"sv);
        roundTrip (URI{"http://192.168.1.2/100%25%20caf%C3%A9?x=a%26b"sv}, "http://192.168.1.2/100%25%20caf%C3%A9?x=a%26b"sv);
        roundTrip (Common::GUID{"61e4d49d-8c26-3480-f5c8-564e155c67a6"sv}, "61e4d49d-8c26-3480-f5c8-564e155c67a6"sv);
        {
            // a dateTime, read back as written - with its time zone
            const Time::DateTime dt{Time::Date{chrono::year{2026}, chrono::October, chrono::day{8}}, Time::TimeOfDay{14, 30, 5}, Time::Timezone::kUTC};
            EXPECT_EQ (FromText<Time::DateTime> (ToText (dt)), dt) << ToText (dt).AsNarrowSDKString ();
        }
        // read as UPnP says to
        for (String t : {"1"sv, "true"sv, "TRUE"sv, "yes"sv, " 1 "sv}) {
            EXPECT_EQ (FromText<bool> (t), true) << t.AsNarrowSDKString ();
        }
        for (String t : {"0"sv, "false"sv, "No"sv}) {
            EXPECT_EQ (FromText<bool> (t), false) << t.AsNarrowSDKString ();
        }
        EXPECT_FALSE (FromText<bool> ("2"sv).has_value ());
        EXPECT_EQ (FromText<uint16_t> ("+007"sv), uint16_t{7});
        EXPECT_FALSE (FromText<uint8_t> ("256"sv).has_value ()); // out of range
        EXPECT_FALSE (FromText<uint8_t> ("-1"sv).has_value ());
        EXPECT_FALSE (FromText<int32_t> ("12abc"sv).has_value ());
        EXPECT_FALSE (FromText<int32_t> (""sv).has_value ());
        EXPECT_EQ (FromText<int32_t> ("-5"sv), -5);
        EXPECT_FALSE (FromText<int32_t> ("+-5"sv).has_value ()); // a sign at most once
        EXPECT_EQ (FromText<double> ("-1.5E-3"sv), -1.5e-3);
        EXPECT_FALSE (FromText<double> ("NaN"sv).has_value ()); // UPnP has neither
        EXPECT_FALSE (FromText<double> ("INF"sv).has_value ());
        EXPECT_FALSE (FromText<double> ("one"sv).has_value ());
        EXPECT_EQ (FromText<String> (" a "sv), " a "sv); // a string as it is
        EXPECT_FALSE (FromText<Characters::Character> ("ab"sv).has_value ());
        EXPECT_FALSE (FromText<Common::GUID> ("not a uuid"sv).has_value ());

        // a value of another data type than its C++ type's default: the data type given
        const Memory::BLOB bytes{0x01, 0xfe, 0x7f};
        EXPECT_EQ (ToText (bytes, DataType::eBinHex), "01fe7f"sv);
        EXPECT_EQ (FromText<Memory::BLOB> ("01fe7f"sv, DataType::eBinHex), bytes);
        EXPECT_EQ (ToText (1.0 / 3, DataType::eFixed14_4), "0.3333"sv); // no more than 4 digits after the point
        EXPECT_EQ (ToText (2.5, DataType::eFixed14_4), "2.5"sv);
        EXPECT_EQ (ToText (100.0, DataType::eFixed14_4), "100"sv);
        {
            const Time::DateTime dt{Time::Date{chrono::year{2026}, chrono::October, chrono::day{8}}, Time::TimeOfDay{14, 30, 5}, Time::Timezone::kUTC};
            EXPECT_EQ (ToText (dt, DataType::eDateTime), "2026-10-08T14:30:05"sv); // no time zone
        }
        EXPECT_EQ (FromText<Time::TimeOfDay> ("14:30:05+01:00"sv, DataType::eTimeTZ), (Time::TimeOfDay{14, 30, 5})); // its zone dropped

        // a value of a data type learned as it runs: a Value of its C++ type
        EXPECT_EQ (FromText ("255"sv, DataType::eUI1), (Value{in_place_type<uint8_t>, uint8_t{255}}));
        EXPECT_FALSE (FromText ("256"sv, DataType::eUI1).has_value ());
        EXPECT_EQ (FromText ("yes"sv, DataType::eBoolean), Value{true});
        EXPECT_EQ (ToText (Value{in_place_type<uint16_t>, uint16_t{7}}), "7"sv);

        // each data type named as a service's description names it, and back
        EXPECT_EQ (Characters::ToString (DataType::eFixed14_4), "fixed.14.4"sv);
        for (const auto& [t, name] : Common::kDefaultNames<DataType>) {
            EXPECT_EQ (Common::kDefaultNames<DataType>.PeekValue (name), t);
        }
        EXPECT_EQ (Common::kDefaultNames<DataType>.PeekValue (L"dateTime.tz"), DataType::eDateTimeTZ);
        EXPECT_FALSE (Common::kDefaultNames<DataType>.PeekValue (L"ui16").has_value ());
    }

#if qStroika_Foundation_DataExchange_XML_SupportDOM
    GTEST_TEST (Frameworks_UPnP, SOAP_RoundTrip_)
    {
        Debug::TraceContextBumper ctx{"SOAP_RoundTrip_"};
        const String              kServiceType_{"urn:schemas-upnp-org:service:SwitchPower:1"sv};
        const String              kAwkward_{u"R&D <\"caf\u00e9\"> 'x'"sv}; // what XML must quote, and not ASCII
        const SOAP::ActionRequest request{.fServiceType = kServiceType_,
                                          .fAction      = "SetTarget"sv,
                                          .fArguments   = {{"newTargetValue"sv, "1"sv}, {"Note"sv, kAwkward_}, {"Empty"sv, String{}}}};
        EXPECT_EQ (request.GetSOAPAction (), "\"urn:schemas-upnp-org:service:SwitchPower:1#SetTarget\""sv);
        {
            SOAP::ActionRequest back;
            SOAP::DeSerialize (SOAP::Serialize (request), &back);
            EXPECT_EQ (back, request) << back.ToString ().AsNarrowSDKString ();
            EXPECT_EQ (back.LookupArgument ("Note"sv), kAwkward_);
            EXPECT_FALSE (back.LookupArgument ("Missing"sv).has_value ());
        }
        for (const SOAP::ActionResponse& response :
             {SOAP::ActionResponse{.fServiceType = kServiceType_, .fAction = "GetStatus"sv, .fArguments = {{"ResultStatus"sv, "1"sv}, {"Note"sv, kAwkward_}}},
              SOAP::ActionResponse{.fServiceType = kServiceType_, .fAction = "SetTarget"sv}}) { // and with no out arguments
            SOAP::ActionResponse back;
            SOAP::DeSerialize (SOAP::Serialize (response), &back);
            EXPECT_EQ (back, response) << back.ToString ().AsNarrowSDKString ();
        }
        {
            const SOAP::ActionError error{.fErrorCode = SOAP::ActionError::kInvalidArgs, .fErrorDescription = kAwkward_};
            SOAP::ActionError       back;
            SOAP::DeSerialize (SOAP::Serialize (error), &back);
            EXPECT_EQ (back, error) << back.ToString ().AsNarrowSDKString ();
        }
    }

    // as other stacks write them: other prefixes, line breaks and spaces, an encoding, an argument with attributes, an empty one
    // as <x/>, and a fault's UPnPError with a prefix - each Envelope with an encodingStyle, which SOAP's own schema forbids
    constexpr string_view kOthersRequest_ = R"(<?xml version="1.0" encoding="utf-8"?>
<SOAP-ENV:Envelope xmlns:SOAP-ENV="http://schemas.xmlsoap.org/soap/envelope/" SOAP-ENV:encodingStyle="http://schemas.xmlsoap.org/soap/encoding/">
  <SOAP-ENV:Body>
    <m:SetVolume xmlns:m="urn:schemas-upnp-org:service:RenderingControl:1">
      <InstanceID>0</InstanceID>
      <Channel xmlns:dt="urn:schemas-microsoft-com:datatypes" dt:dt="string">Master</Channel>
      <DesiredVolume>42</DesiredVolume>
      <Comment/>
    </m:SetVolume>
  </SOAP-ENV:Body>
</SOAP-ENV:Envelope>
)";
    constexpr string_view kOthersFault_   = R"(<?xml version="1.0"?>
<soap:Envelope xmlns:soap="http://schemas.xmlsoap.org/soap/envelope/" soap:encodingStyle="http://schemas.xmlsoap.org/soap/encoding/">
 <soap:Body>
  <soap:Fault>
   <faultcode>soap:Client</faultcode>
   <faultstring>UPnPError</faultstring>
   <detail>
    <u:UPnPError xmlns:u="urn:schemas-upnp-org:control-1-0">
     <u:errorCode> 718 </u:errorCode>
     <u:errorDescription>ConflictInMappingEntry</u:errorDescription>
    </u:UPnPError>
   </detail>
  </soap:Fault>
 </soap:Body>
</soap:Envelope>
)";

    GTEST_TEST (Frameworks_UPnP, SOAP_Others_)
    {
        Debug::TraceContextBumper ctx{"SOAP_Others_"};
        const Memory::BLOB        request{as_bytes (span{kOthersRequest_})};
        const Memory::BLOB        fault{as_bytes (span{kOthersFault_})};
        SOAP::ActionRequest       r;
        SOAP::DeSerialize (request, &r);
        EXPECT_EQ (r.fServiceType, "urn:schemas-upnp-org:service:RenderingControl:1"sv);
        EXPECT_EQ (r.fAction, "SetVolume"sv);
        EXPECT_EQ (r.fArguments, (SOAP::Arguments{{"InstanceID"sv, "0"sv}, {"Channel"sv, "Master"sv}, {"DesiredVolume"sv, "42"sv}, {"Comment"sv, String{}}}))
            << r.ToString ().AsNarrowSDKString ();
        SOAP::ActionError e;
        SOAP::DeSerialize (fault, &e);
        EXPECT_EQ (e.fErrorCode, 718u);
        EXPECT_EQ (e.fErrorDescription, "ConflictInMappingEntry"sv);
        // and each read as what it is not
        SOAP::ActionResponse notAResponse;
        EXPECT_THROW (SOAP::DeSerialize (fault, &notAResponse), DataExchange::BadFormatException);
        EXPECT_THROW (SOAP::DeSerialize (request, &notAResponse), DataExchange::BadFormatException);
        SOAP::ActionRequest notARequest;
        EXPECT_THROW (SOAP::DeSerialize (fault, &notARequest), DataExchange::BadFormatException);
        SOAP::ActionError notAnError;
        EXPECT_THROW (SOAP::DeSerialize (request, &notAnError), DataExchange::BadFormatException);
        EXPECT_ANY_THROW (SOAP::DeSerialize (Memory::BLOB{as_bytes (span{"not XML"sv})}, &notARequest));
    }

#if qStroika_Foundation_DataExchange_XML_SupportParsing and qStroika_Foundation_DataExchange_XML_SupportSchema
    constexpr PortType kSOAPOptionsDevicePort_ = 8089; // on loopback only

    /*
     *  WebService::SOAP::Options reaches control messages: read and written with its fXMLOptions' provider, and - asked, with
     *  fValidateReadAgainst - checked against SOAP's envelope schema, as EnvelopeSchema gives it by default, corrected. That
     *  is the one UPnP needs: what Stroika writes carries encodingStyle on the Envelope, as UPnP requires (UPnP Device
     *  Architecture 1.1, Table 3-1, prohibits it on the Body), which SOAP's schema as published refuses. The other stacks'
     *  messages above hold to it too; one with an attribute SOAP allows nowhere on the Envelope is read by default and refused
     *  when checked, by DeSerialize and by HandleAction. Each provider checks with a schema it made, so this also shows the
     *  provider reaching the read (given another's, libxml2 fails a Require and Xerces checks nothing).
     */
    GTEST_TEST (Frameworks_UPnP, SOAP_Options_)
    {
        Debug::TraceContextBumper                                               ctx{"SOAP_Options_"};
        Containers::Sequence<const DataExchange::XML::Providers::IXMLProvider*> providers{nullptr}; // nullptr: whichever is default
#if qStroika_HasComponent_libxml2
        providers += &DataExchange::XML::Providers::LibXML2::kDefaultProvider;
#endif
#if qStroika_HasComponent_xerces
        providers += &DataExchange::XML::Providers::Xerces::kDefaultProvider;
#endif
        const Memory::BLOB othersRequest{as_bytes (span{kOthersRequest_})};
        const Memory::BLOB othersFault{as_bytes (span{kOthersFault_})};
        // other stacks' request, with an attribute SOAP allows nowhere on the Envelope: a lenient reader ignores it, a checking one refuses it
        string withStray{kOthersRequest_};
        withStray.insert (withStray.find ("SOAP-ENV:encodingStyle"), "SOAP-ENV:stray=\"1\" ");
        const Memory::BLOB        othersRequestWithStray{as_bytes (span{withStray})};
        const SOAP::ActionRequest mine{.fServiceType = "urn:schemas-upnp-org:service:RenderingControl:1"sv,
                                       .fAction      = "SetVolume"sv,
                                       .fArguments   = {{"DesiredVolume"sv, "42"sv}}};
        for (const DataExchange::XML::Providers::IXMLProvider* p : providers) {
            const DataExchange::XML::Options xmlOptions{.fProvider = p};
            const WebService::SOAP::Options  lenient{.fXMLOptions = xmlOptions};
            const WebService::SOAP::Options strict{.fXMLOptions = xmlOptions, .fValidateReadAgainst = WebService::SOAP::EnvelopeSchema (xmlOptions)};
            const WebService::SOAP::Options strictAsPublished{.fXMLOptions          = xmlOptions,
                                                              .fValidateReadAgainst = WebService::SOAP::EnvelopeSchema (xmlOptions, false)};
            // what Stroika writes carries encodingStyle on the Envelope, never the Body - whatever the options ask for
            for (WebService::SOAP::EncodingStyleAttribute asked :
                 {WebService::SOAP::EncodingStyleAttribute::eOnBody, WebService::SOAP::EncodingStyleAttribute::eOnEnvelope,
                  WebService::SOAP::EncodingStyleAttribute::eOmitted}) {
                const string written =
                    SOAP::Serialize (mine, WebService::SOAP::Options{.fXMLOptions = xmlOptions, .fEncodingStyleAttribute = asked}).As<string> ();
                EXPECT_TRUE (written.find ("encodingStyle") < written.find ("<s:Body")) << written;
                EXPECT_EQ (written.find ("encodingStyle", written.find ("<s:Body")), string::npos) << written;
            }
            // so it holds to the corrected schema, and not to the published one
            SOAP::ActionRequest back;
            SOAP::DeSerialize (SOAP::Serialize (mine, lenient), &back, strict);
            EXPECT_EQ (back, mine) << back.ToString ().AsNarrowSDKString ();
            EXPECT_THROW (SOAP::DeSerialize (SOAP::Serialize (mine, lenient), &back, strictAsPublished), DataExchange::BadFormatException);
            // other stacks' messages hold too
            SOAP::ActionRequest r;
            SOAP::DeSerialize (othersRequest, &r, strict);
            EXPECT_EQ (r.fAction, "SetVolume"sv);
            SOAP::ActionError e;
            SOAP::DeSerialize (othersFault, &e, strict);
            EXPECT_EQ (e.fErrorCode, 718u);
            // but one with a stray attribute is read only unchecked
            SOAP::DeSerialize (othersRequestWithStray, &r, lenient);
            EXPECT_EQ (r.fAction, "SetVolume"sv);
            EXPECT_THROW (SOAP::DeSerialize (othersRequestWithStray, &r, strict), DataExchange::BadFormatException);
        }
#if qStroika_HasComponent_libcurl or qStroika_HasComponent_WinHTTP
        // and a device's HandleAction: the lenient route does what has a stray attribute, the strict one refuses it - but does
        // what other stacks send
        using namespace Stroika::Frameworks::WebServer;
        const WebService::SOAP::Options strict{.fValidateReadAgainst = WebService::SOAP::EnvelopeSchema ()};
        atomic<unsigned int>            lenientDone{0};
        atomic<unsigned int>            strictDone{0};
        auto                            countDone = [] (atomic<unsigned int>& done) {
            return [&done] (const SOAP::ActionRequest&) -> SOAP::Arguments {
                ++done;
                return {};
            };
        };
        optional<ConnectionManager> device;
        try {
            device.emplace (
                SocketAddress{V4::kLocalhost, kSOAPOptionsDevicePort_},
                Containers::Sequence<Route>{Route{IO::Network::HTTP::MethodsRegEx::kPost, "lenient"_RegEx,
                                                  [&] (Message& m) { SOAP::HandleAction (m, mine.fServiceType, countDone (lenientDone)); }},
                                            Route{IO::Network::HTTP::MethodsRegEx::kPost, "strict"_RegEx, [&] (Message& m) {
                                                      SOAP::HandleAction (m, mine.fServiceType, countDone (strictDone), strict);
                                                  }}});
        }
        catch (...) {
            Stroika::Frameworks::Test::WarnTestIssue (
                "SOAP_Options_'s HandleAction part skipped - could not run its web server here: {}"_f(current_exception ())
                    .AsNarrowSDKString ()
                    .c_str ());
            return;
        }
        auto post = [&] (const String& path, const Memory::BLOB& message) {
            IO::Network::Transfer::Connection::Ptr c = IO::Network::Transfer::Connection::New ();
            c.SetSchemeAndAuthority (URI{"http://127.0.0.1:{}/"_f(kSOAPOptionsDevicePort_)}.GetSchemeAndAuthority ());
            IO::Network::Transfer::Request request;
            request.fMethod               = IO::Network::HTTP::Methods::kPost;
            request.fAuthorityRelativeURL = URI{path};
            request.SetTypedBLOB (DataExchange::TypedBLOB{.fData = message, .fType = WebService::SOAP::kContentType});
            return c.Send (request).GetStatus ();
        };
        EXPECT_EQ (post ("/lenient"sv, othersRequestWithStray), IO::Network::HTTP::StatusCodes::kOK);
        EXPECT_EQ (lenientDone.load (), 1u);
        EXPECT_EQ (post ("/strict"sv, othersRequestWithStray), IO::Network::HTTP::StatusCodes::kInternalError) << "refused: a Client fault";
        EXPECT_EQ (strictDone.load (), 0u);
        EXPECT_EQ (post ("/strict"sv, othersRequest), IO::Network::HTTP::StatusCodes::kOK);
        EXPECT_EQ (strictDone.load (), 1u);
        // what Stroika writes it does - and Invoke checks the answer as strictly
        SOAP::Invoke (URI{"http://127.0.0.1:{}/strict"_f(kSOAPOptionsDevicePort_)}, mine, strict);
        EXPECT_EQ (strictDone.load (), 2u);
#endif
    }
#endif

    constexpr PortType kSOAPDevicePort_ = 8086; // on loopback only

    /*
     *  UPnP's control end to end, over loopback: a control point's Invoke, and a device's HandleAction answering it - with the
     *  action's out arguments, or the ActionError its doAction throws, or Invalid Action for another service type's request; and
     *  415 for a request that is not text/xml. And HandleAction given the service's description - and its actions' handlers.
     */
    GTEST_TEST (Frameworks_UPnP, SOAP_InvokeAndHandleAction_)
    {
        Debug::TraceContextBumper ctx{"SOAP_InvokeAndHandleAction_"};
#if not qStroika_HasComponent_libcurl and not qStroika_HasComponent_WinHTTP
        GTEST_SKIP () << "no HTTP client built in (neither libcurl nor WinHTTP) - Invoke sends through one";
#endif
        using namespace Stroika::Frameworks::WebServer;
        const String kServiceType_{"urn:schemas-upnp-org:service:SwitchPower:1"sv};
        const URI    controlURL{"http://127.0.0.1:{}/control"_f(kSOAPDevicePort_)};
        const URI    checkedControlURL{"http://127.0.0.1:{}/checked"_f(kSOAPDevicePort_)};
        const URI    tableControlURL{"http://127.0.0.1:{}/table"_f(kSOAPDevicePort_)};
        // the checked and table routes' service: SwitchPower's actions - SetTarget, its in argument a boolean, GetStatus and GetTarget
        using SD            = ServiceDescription;
        constexpr auto kOut = SD::Argument::Direction::eOut;
        const SD       kDescription_{
            .fActions = {SD::Action{.fName = "SetTarget"sv, .fArguments = {{.fName = "newTargetValue"sv, .fRelatedStateVariable = "Target"sv}}},
                         SD::Action{.fName      = "GetStatus"sv,
                                    .fArguments = {{.fName = "ResultStatus"sv, .fDirection = kOut, .fRelatedStateVariable = "Status"sv}}},
                         SD::Action{.fName = "GetTarget"sv,
                                    .fArguments = {{.fName = "RetTargetValue"sv, .fDirection = kOut, .fRelatedStateVariable = "Target"sv}}}},
            .fStateVariables = {SD::StateVariable{.fName = "Target"sv, .fDataType = "boolean"sv, .fSendEvents = false},
                                SD::StateVariable{.fName = "Status"sv, .fDataType = "boolean"sv}}};
        atomic<unsigned int> checkedDone{0}; // the checked route's doAction's calls
        atomic<bool>         tableOn{false}; // the table route's light
        // the table route's handlers: SetTarget's and GetStatus's - none for GetTarget, though described
        const SOAP::ActionHandlers tableActions{
            {"SetTarget"sv,
             [&] (const SOAP::ActionRequest& r) -> SOAP::Arguments {
                 tableOn = *r.LookupArgument<bool> ("newTargetValue"sv);
                 return {};
             }},
            {"GetStatus"sv, [&] (const SOAP::ActionRequest&) -> SOAP::Arguments { return {{"ResultStatus"sv, tableOn.load ()}}; }}};
        optional<ConnectionManager> device;
        try {
            device.emplace (SocketAddress{V4::kLocalhost, kSOAPDevicePort_},
                            Containers::Sequence<Route>{
                                Route{IO::Network::HTTP::MethodsRegEx::kPost, "control"_RegEx,
                                      [&] (Message& m) {
                                          SOAP::HandleAction (m, kServiceType_, [] (const SOAP::ActionRequest& r) -> SOAP::Arguments {
                                              if (r.fAction == "Echo"sv) {
                                                  return r.fArguments;
                                              }
                                              if (r.fAction == "Refuse"sv) {
                                                  Execution::Throw (SOAP::ActionException{SOAP::ActionError::kActionFailed});
                                              }
                                              Execution::Throw (SOAP::ActionException{SOAP::ActionError::kInvalidAction});
                                          });
                                      }},
                                Route{IO::Network::HTTP::MethodsRegEx::kPost, "checked"_RegEx,
                                      [&] (Message& m) {
                                          SOAP::HandleAction (m, kServiceType_, kDescription_, [&] (const SOAP::ActionRequest&) -> SOAP::Arguments {
                                              ++checkedDone;
                                              return {};
                                          });
                                      }},
                                Route{IO::Network::HTTP::MethodsRegEx::kPost, "table"_RegEx,
                                      [&] (Message& m) { SOAP::HandleAction (m, kServiceType_, kDescription_, tableActions); }}});
        }
        catch (...) {
            Stroika::Frameworks::Test::WarnTestIssue (
                "SOAP_InvokeAndHandleAction_ skipped - could not run its web server here: {}"_f(current_exception ()).AsNarrowSDKString ().c_str ());
            return;
        }
        // done: its out arguments
        const SOAP::Arguments arguments{{"a"sv, "1"sv}, {"b"sv, "<&>"sv}};
        EXPECT_EQ (SOAP::Invoke (controlURL, {.fServiceType = kServiceType_, .fAction = "Echo"sv, .fArguments = arguments}),
                   (SOAP::ActionResponse{.fServiceType = kServiceType_, .fAction = "Echo"sv, .fArguments = arguments}));
        // not done: why not
        auto errorAt = [&] (const URI& url, const SOAP::ActionRequest& request) -> optional<SOAP::ActionError> {
            try {
                SOAP::Invoke (url, request);
            }
            catch (const SOAP::ActionException& e) {
                return e.GetError ();
            }
            return nullopt;
        };
        auto errorOf = [&] (const SOAP::ActionRequest& request) { return errorAt (controlURL, request); };
        EXPECT_EQ (errorOf ({.fServiceType = kServiceType_, .fAction = "Refuse"sv}),
                   (SOAP::ActionError{.fErrorCode = SOAP::ActionError::kActionFailed, .fErrorDescription = "Action Failed"sv}));
        EXPECT_EQ (errorOf ({.fServiceType = kServiceType_, .fAction = "Explode"sv}),
                   (SOAP::ActionError{.fErrorCode = SOAP::ActionError::kInvalidAction, .fErrorDescription = "Invalid Action"sv}));
        EXPECT_EQ (errorOf ({.fServiceType = "urn:schemas-upnp-org:service:Other:1"sv, .fAction = "Echo"sv}),
                   (SOAP::ActionError{.fErrorCode = SOAP::ActionError::kInvalidAction, .fErrorDescription = "Invalid Action"sv}));
        // checked against its service's description first: one it rules out is answered with why, and never done
        EXPECT_EQ (errorAt (checkedControlURL, {.fServiceType = kServiceType_, .fAction = "SetTarget"sv, .fArguments = {{"newTargetValue"sv, "maybe"sv}}}),
                   (SOAP::ActionError{.fErrorCode = SOAP::ActionError::kInvalidArgs, .fErrorDescription = "Invalid Args"sv}));
        EXPECT_EQ (errorAt (checkedControlURL, {.fServiceType = kServiceType_, .fAction = "Explode"sv}),
                   (SOAP::ActionError{.fErrorCode = SOAP::ActionError::kInvalidAction, .fErrorDescription = "Invalid Action"sv}));
        EXPECT_EQ (checkedDone.load (), 0u);
        EXPECT_FALSE ((errorAt (checkedControlURL, {.fServiceType = kServiceType_, .fAction = "SetTarget"sv, .fArguments = {{"newTargetValue"sv, true}}})
                           .has_value ()));
        EXPECT_EQ (checkedDone.load (), 1u);
        // checked, then done by its action's handler: 401 for an action not described, 602 for one described but with no handler
        EXPECT_EQ (errorAt (tableControlURL, {.fServiceType = kServiceType_, .fAction = "GetTarget"sv}),
                   (SOAP::ActionError{.fErrorCode        = SOAP::ActionError::kOptionalActionNotImplemented,
                                      .fErrorDescription = "Optional Action Not Implemented"sv}));
        EXPECT_EQ (errorAt (tableControlURL, {.fServiceType = kServiceType_, .fAction = "Explode"sv}),
                   (SOAP::ActionError{.fErrorCode = SOAP::ActionError::kInvalidAction, .fErrorDescription = "Invalid Action"sv}));
        EXPECT_EQ (errorAt (tableControlURL, {.fServiceType = kServiceType_, .fAction = "SetTarget"sv, .fArguments = {{"newTargetValue"sv, "maybe"sv}}}),
                   (SOAP::ActionError{.fErrorCode = SOAP::ActionError::kInvalidArgs, .fErrorDescription = "Invalid Args"sv}));
        SOAP::Invoke (tableControlURL, {.fServiceType = kServiceType_, .fAction = "SetTarget"sv, .fArguments = {{"newTargetValue"sv, true}}});
        EXPECT_EQ (SOAP::Invoke (tableControlURL, {.fServiceType = kServiceType_, .fAction = "GetStatus"sv}).LookupArgument<bool> ("ResultStatus"sv), true);
        // a control point keeping one connection for a device's actions, set up as it wants - still good after an error's answer
        IO::Network::Transfer::Connection::Ptr kept = IO::Network::Transfer::Connection::New ();
        kept.SetTimeout (30s);
        SOAP::Invoke (kept, tableControlURL, {.fServiceType = kServiceType_, .fAction = "SetTarget"sv, .fArguments = {{"newTargetValue"sv, false}}});
        EXPECT_THROW (SOAP::Invoke (kept, controlURL, {.fServiceType = kServiceType_, .fAction = "Refuse"sv}), SOAP::ActionException);
        EXPECT_EQ (SOAP::Invoke (kept, tableControlURL, {.fServiceType = kServiceType_, .fAction = "GetStatus"sv}).LookupArgument<bool> ("ResultStatus"sv),
                   false);
        // not text/xml: refused
        IO::Network::Transfer::Connection::Ptr c = IO::Network::Transfer::Connection::New ();
        c.SetSchemeAndAuthority (controlURL.GetSchemeAndAuthority ());
        IO::Network::Transfer::Request plain;
        plain.fMethod               = IO::Network::HTTP::Methods::kPost;
        plain.fAuthorityRelativeURL = URI{"/control"sv};
        plain.SetTypedBLOB (DataExchange::TypedBLOB{.fData = Memory::BLOB{as_bytes (span{"hello"sv})},
                                                    .fType = DataExchange::InternetMediaType{"text/plain"sv}});
        EXPECT_EQ (c.Send (plain).GetStatus (), IO::Network::HTTP::StatusCodes::kUnsupportedMediaType);
    }

    /*
     *  An action's arguments, each made from its C++ value - written as UPnP writes it - and read back as one; and none, read as
     *  a type it is not, or not there.
     */
    GTEST_TEST (Frameworks_UPnP, SOAP_TypedArguments_)
    {
        Debug::TraceContextBumper ctx{"SOAP_TypedArguments_"};
        const SOAP::ActionRequest request{
            .fServiceType = "urn:schemas-upnp-org:service:Dimming:1"sv,
            .fAction      = "SetLoadLevelTarget"sv,
            .fArguments   = {{"On"sv, true}, {"newLoadlevelTarget"sv, uint8_t{42}}, {"Ratio"sv, 0.25}, {"Room"sv, "kitchen"sv}}};
        EXPECT_EQ (request.fArguments[0].fValue, "1"sv);
        EXPECT_EQ (request.fArguments[1].fValue, "42"sv);
        SOAP::ActionRequest back;
        SOAP::DeSerialize (SOAP::Serialize (request), &back);
        EXPECT_EQ (back.LookupArgument<bool> ("On"sv), true);
        EXPECT_EQ (back.LookupArgument<uint8_t> ("newLoadlevelTarget"sv), uint8_t{42});
        EXPECT_EQ (back.LookupArgument<double> ("Ratio"sv), 0.25);
        EXPECT_EQ (back.LookupArgument ("Room"sv), "kitchen"sv);
        EXPECT_FALSE (back.LookupArgument<bool> ("newLoadlevelTarget"sv).has_value ()); // 42: not a boolean
        EXPECT_FALSE (back.LookupArgument<int8_t> ("Missing"sv).has_value ());
    }
#endif

    /*
     *  A request checked against its service's description, as a device does before doing its action (UPnP Device Architecture
     *  1.1, section 3.2.2): 401 for an action it does not have; 402 for in arguments that are not the action's - too few or too
     *  many, misnamed, out of order, or a value not of its data type; 601 for a value its state variable does not allow. Its
     *  actions are RenderingControl:1's SetVolume and SwitchPower:1's SetTarget and GetTarget.
     */
    GTEST_TEST (Frameworks_UPnP, SOAP_CheckRequest_)
    {
        Debug::TraceContextBumper ctx{"SOAP_CheckRequest_"};
        using SD            = ServiceDescription;
        constexpr auto kOut = SD::Argument::Direction::eOut;
        const SD       description{
            .fActions = {SD::Action{.fName      = "SetVolume"sv,
                                    .fArguments = {{.fName = "InstanceID"sv, .fRelatedStateVariable = "A_ARG_TYPE_InstanceID"sv},
                                                   {.fName = "Channel"sv, .fRelatedStateVariable = "A_ARG_TYPE_Channel"sv},
                                                   {.fName = "DesiredVolume"sv, .fRelatedStateVariable = "Volume"sv}}},
                         SD::Action{.fName = "SetTarget"sv, .fArguments = {{.fName = "newTargetValue"sv, .fRelatedStateVariable = "Target"sv}}},
                         SD::Action{.fName = "GetTarget"sv,
                                    .fArguments = {{.fName = "RetTargetValue"sv, .fDirection = kOut, .fRelatedStateVariable = "Target"sv}}}},
            .fStateVariables = {
                SD::StateVariable{.fName = "A_ARG_TYPE_InstanceID"sv, .fDataType = "ui4"sv, .fSendEvents = false},
                SD::StateVariable{.fName = "A_ARG_TYPE_Channel"sv, .fDataType = "string"sv, .fSendEvents = false, .fAllowedValues = {"Master"sv, "LF"sv, "RF"sv}},
                SD::StateVariable{.fName              = "Volume"sv,
                                  .fDataType          = "ui2"sv,
                                  .fSendEvents        = false,
                                  .fAllowedValueRange = SD::AllowedValueRange{.fMinimum = "0"sv, .fMaximum = "100"sv, .fStep = "1"sv}},
                SD::StateVariable{.fName = "Target"sv, .fDataType = "boolean"sv, .fSendEvents = false}}};
        // the error code CheckRequest throws for an action and its in arguments; 0 if it throws none
        auto errorOf = [&] (const String& action, const SOAP::Arguments& arguments) -> unsigned int {
            try {
                SOAP::CheckRequest ({.fServiceType = "urn:schemas-upnp-org:service:RenderingControl:1"sv, .fAction = action, .fArguments = arguments},
                                    description);
            }
            catch (const SOAP::ActionException& e) {
                return e.GetError ().fErrorCode;
            }
            return 0;
        };
        // the action's: passed
        EXPECT_EQ (errorOf ("SetVolume"sv, {{"InstanceID"sv, "0"sv}, {"Channel"sv, "Master"sv}, {"DesiredVolume"sv, "42"sv}}), 0u);
        EXPECT_EQ (errorOf ("SetVolume"sv, {{"InstanceID"sv, "0"sv}, {"Channel"sv, "RF"sv}, {"DesiredVolume"sv, "100"sv}}), 0u);
        EXPECT_EQ (errorOf ("SetTarget"sv, {{"newTargetValue"sv, "1"sv}}), 0u);
        EXPECT_EQ (errorOf ("GetTarget"sv, {}), 0u);
        // no such action
        EXPECT_EQ (errorOf ("SetMute"sv, {}), SOAP::ActionError::kInvalidAction);
        // not the action's arguments
        EXPECT_EQ (errorOf ("SetVolume"sv, {{"InstanceID"sv, "0"sv}, {"Channel"sv, "Master"sv}}), SOAP::ActionError::kInvalidArgs); // too few
        EXPECT_EQ (errorOf ("SetTarget"sv, {{"newTargetValue"sv, "1"sv}, {"Extra"sv, "1"sv}}), SOAP::ActionError::kInvalidArgs); // too many
        EXPECT_EQ (errorOf ("GetTarget"sv, {{"RetTargetValue"sv, "1"sv}}), SOAP::ActionError::kInvalidArgs); // an out argument, sent
        EXPECT_EQ (errorOf ("SetTarget"sv, {{"NewTargetValue"sv, "1"sv}}), SOAP::ActionError::kInvalidArgs); // misnamed
        EXPECT_EQ (errorOf ("SetVolume"sv, {{"Channel"sv, "Master"sv}, {"InstanceID"sv, "0"sv}, {"DesiredVolume"sv, "42"sv}}),
                   SOAP::ActionError::kInvalidArgs); // out of order
        // a value not of its data type
        EXPECT_EQ (errorOf ("SetTarget"sv, {{"newTargetValue"sv, "maybe"sv}}), SOAP::ActionError::kInvalidArgs);
        EXPECT_EQ (errorOf ("SetVolume"sv, {{"InstanceID"sv, "-1"sv}, {"Channel"sv, "Master"sv}, {"DesiredVolume"sv, "42"sv}}),
                   SOAP::ActionError::kInvalidArgs);
        EXPECT_EQ (errorOf ("SetVolume"sv, {{"InstanceID"sv, "0"sv}, {"Channel"sv, "Master"sv}, {"DesiredVolume"sv, "70000"sv}}),
                   SOAP::ActionError::kInvalidArgs); // not a ui2 at all
        // a value its state variable does not allow
        EXPECT_EQ (errorOf ("SetVolume"sv, {{"InstanceID"sv, "0"sv}, {"Channel"sv, "Bass"sv}, {"DesiredVolume"sv, "42"sv}}),
                   SOAP::ActionError::kArgumentValueOutOfRange); // not in its allowedValueList
        EXPECT_EQ (errorOf ("SetVolume"sv, {{"InstanceID"sv, "0"sv}, {"Channel"sv, "Master"sv}, {"DesiredVolume"sv, "101"sv}}),
                   SOAP::ActionError::kArgumentValueOutOfRange); // past its allowedValueRange
    }

    GTEST_TEST (Frameworks_UPnP, SSDP_SearchResponse_And_MSearch_Parse_)
    {
        Debug::TraceContextBumper ctx{"SSDP_SearchResponse_And_MSearch_Parse_"};
        {
            // a search response carries its target as ST, not NT
            SSDP::Advertisement a;
            a.fUSN                   = "uuid:315caae0-1335-57bf-a178-24c9ee756627::upnp:rootdevice"sv;
            a.fLocation              = URI{"http://192.168.1.2:8080/device.xml"sv};
            a.fServer                = "Linux/6.8 UPnP/1.0 StroikaTest/1.0"sv;
            a.fTarget                = SSDP::kTarget_UPNPRootDevice;
            Memory::BLOB        data = SSDP::Serialize ("HTTP/1.1 200 OK"sv, SSDP::SearchOrNotify::SearchResponse, a);
            String              headLine;
            SSDP::Advertisement b;
            SSDP::DeSerialize (data, &headLine, &b);
            EXPECT_EQ (headLine, "HTTP/1.1 200 OK"sv);
            EXPECT_EQ (b.fTarget, a.fTarget);
            EXPECT_EQ (b.fUSN, a.fUSN);
            EXPECT_EQ (b.fLocation, a.fLocation);
            EXPECT_EQ (b.fServer, a.fServer);
            EXPECT_EQ (b.fAlive, nullopt); // only a NOTIFY says alive or byebye
        }
        {
            // an M-SEARCH, as SearchResponder parses it
            constexpr string_view kMSearch_ =
                "M-SEARCH * HTTP/1.1\r\nHOST: 239.255.255.250:1900\r\nMAN: \"ssdp:discover\"\r\nMX: 2\r\nST: ssdp:all\r\n\r\n";
            String              headLine;
            SSDP::Advertisement b;
            SSDP::DeSerialize (Memory::BLOB{as_bytes (span{kMSearch_})}, &headLine, &b);
            EXPECT_EQ (headLine, "M-SEARCH * HTTP/1.1"sv);
            EXPECT_EQ (b.fTarget, SSDP::kTarget_SSDPAll);
            EXPECT_EQ (b.fRawHeaders.LookupValue ("MAN"sv), "\"ssdp:discover\""sv);
        }
        {
            // a Location that is not a URI is treated as missing - the rest of the packet still counts
            constexpr string_view kBadLocation_ =
                "HTTP/1.1 200 OK\r\nLOCATION: http://[not a uri\r\nST: upnp:rootdevice\r\nUSN: uuid:x::upnp:rootdevice\r\n\r\n";
            String              headLine;
            SSDP::Advertisement b;
            SSDP::DeSerialize (Memory::BLOB{as_bytes (span{kBadLocation_})}, &headLine, &b);
            EXPECT_EQ (b.fLocation, URI{});
            EXPECT_EQ (b.fTarget, SSDP::kTarget_UPNPRootDevice);
            EXPECT_EQ (b.fUSN, "uuid:x::upnp:rootdevice"sv);
        }
    }

    /*
     *  Packets real devices sent (captured on a LAN 2026-10-01, then anonymized: addresses moved to 192.0.2.x, and every
     *  UUID, MAC address and household id replaced) - every byte else as sent, quirks included: empty values ("EXT:"),
     *  odd spacing ("max-age = 1800"), header names starting with a digit or containing dots, quoted values with
     *  semicolons, and each vendor's own header order.
     */
    GTEST_TEST (Frameworks_UPnP, SSDP_RealDevicePackets_)
    {
        Debug::TraceContextBumper ctx{"SSDP_RealDevicePackets_"};
        struct Fixture_ {
            const char*    fName;
            const char*    fPacket;
            const char*    fHeadLine;
            const char*    fTarget;
            const char*    fUSN;
            const char*    fLocation;
            const char*    fServer;
            optional<bool> fAlive;
            size_t         fHeaderCount;
        };
        static const Fixture_ kFixtures_[] = {
            {"Sonos speaker",
             "HTTP/1.1 200 OK\r\n"
             "CACHE-CONTROL: max-age = 1800\r\n"
             "EXT:\r\n"
             "LOCATION: http://192.0.2.163:1400/xml/device_description.xml\r\n"
             "SERVER: Linux UPnP/1.0 Sonos/86.10-80260 (ZPS6)\r\n"
             "ST: upnp:rootdevice\r\n"
             "USN: uuid:RINCON_00000000000101400::upnp:rootdevice\r\n"
             "X-RINCON-HOUSEHOLD: Sonos_TestHousehold\r\n"
             "X-RINCON-BOOTSEQ: 4878\r\n"
             "BOOTID.UPNP.ORG: 4878\r\n"
             "X-RINCON-VARIANT: 2\r\n"
             "HOUSEHOLD.SMARTSPEAKER.AUDIO: Sonos_TestHousehold.TestHouseholdKey\r\n"
             "LOCATION.SMARTSPEAKER.AUDIO: lc_00000000000000000000000000000000\r\n"
             "SECURELOCATION.UPNP.ORG: https://192.0.2.163:1443/xml/device_description.xml\r\n"
             "X-SONOS-HHSECURELOCATION: https://192.0.2.163:1843/xml/device_description.xml\r\n"
             "\r\n",
             "HTTP/1.1 200 OK", "upnp:rootdevice", "uuid:RINCON_00000000000101400::upnp:rootdevice",
             "http://192.0.2.163:1400/xml/device_description.xml", "Linux UPnP/1.0 Sonos/86.10-80260 (ZPS6)", nullopt, 14},
            {"Samsung TV",
             "HTTP/1.1 200 OK\r\n"
             "CACHE-CONTROL: max-age=1800\r\n"
             "DATE: Thu, 01 Oct 2026 18:45:28 GMT\r\n"
             "EXT: \r\n"
             "LOCATION: http://192.0.2.25:7678/nservice/\r\n"
             "SERVER: Samsung-Linux/4.1, UPnP/1.0, Samsung_UPnP_SDK/1.0\r\n"
             "ST: upnp:rootdevice\r\n"
             "USN: uuid:00000000-0000-4000-8000-000000000001::upnp:rootdevice\r\n"
             "Content-Length: 0\r\n"
             "BOOTID.UPNP.ORG: 4\r\n"
             "\r\n",
             "HTTP/1.1 200 OK", "upnp:rootdevice", "uuid:00000000-0000-4000-8000-000000000001::upnp:rootdevice",
             "http://192.0.2.25:7678/nservice/", "Samsung-Linux/4.1, UPnP/1.0, Samsung_UPnP_SDK/1.0", nullopt, 9},
            {"Netgear switch",
             "HTTP/1.1 200 OK\r\n"
             "CACHE-CONTROL: max-age=120\r\n"
             "ST: upnp:rootdevice\r\n"
             "USN: uuid:00000000-0000-4000-8000-000000000002::upnp:rootdevice\r\n"
             "EXT:\r\n"
             "SERVER: Netgear_Switch UPnP/1.1 FANTASTIC4_V3/2.2.2\r\n"
             "LOCATION: http://192.0.2.9:43691/rootDesc.xml\r\n"
             "OPT: \"http://schemas.upnp.org/upnp/1/0/\"; ns=01\r\n"
             "01-NLS: 1767225678\r\n"
             "BOOTID.UPNP.ORG: 1767225678\r\n"
             "CONFIGID.UPNP.ORG: 1337\r\n"
             "\r\n",
             "HTTP/1.1 200 OK", "upnp:rootdevice", "uuid:00000000-0000-4000-8000-000000000002::upnp:rootdevice",
             "http://192.0.2.9:43691/rootDesc.xml", "Netgear_Switch UPnP/1.1 FANTASTIC4_V3/2.2.2", nullopt, 10},
            {"Chromecast",
             "HTTP/1.1 200 OK\r\n"
             "CACHE-CONTROL: max-age=1800\r\n"
             "DATE: Thu, 01 Oct 2026 18:45:37 GMT\r\n"
             "EXT:\r\n"
             "LOCATION: http://192.0.2.127:8008/ssdp/device-desc.xml\r\n"
             "OPT: \"http://schemas.upnp.org/upnp/1/0/\"; ns=01\r\n"
             "01-NLS: 00000000-0000-4000-8000-000000000003\r\n"
             "SERVER: Linux/5.15.170-android14-11-gf4a1f03072af, UPnP/1.0, Chromecast/1.6.18\r\n"
             "X-User-Agent: redsonic\r\n"
             "ST: upnp:rootdevice\r\n"
             "USN: uuid:00000000-0000-4000-8000-000000000004::upnp:rootdevice\r\n"
             "BOOTID.UPNP.ORG: 0\r\n"
             "CONFIGID.UPNP.ORG: 1\r\n"
             "\r\n",
             "HTTP/1.1 200 OK", "upnp:rootdevice", "uuid:00000000-0000-4000-8000-000000000004::upnp:rootdevice",
             "http://192.0.2.127:8008/ssdp/device-desc.xml", "Linux/5.15.170-android14-11-gf4a1f03072af, UPnP/1.0, Chromecast/1.6.18", nullopt, 12},
            {"Portable SDK for UPnP (libupnp)",
             "HTTP/1.1 200 OK\r\n"
             "CACHE-CONTROL: max-age=1900\r\n"
             "DATE: Thu, 01 Oct 2026 18:45:37 GMT\r\n"
             "EXT:\r\n"
             "LOCATION: http://192.0.2.39:50001/desc/device.xml\r\n"
             "OPT: \"http://schemas.upnp.org/upnp/1/0/\"; ns=01\r\n"
             "01-NLS: 00000000-0000-4000-8000-000000000005\r\n"
             "SERVER: Linux/4.4.302+, UPnP/1.0, Portable SDK for UPnP devices/1.12.1\r\n"
             "X-User-Agent: redsonic\r\n"
             "ST: upnp:rootdevice\r\n"
             "USN: uuid:00000000-0000-4000-8000-000000000006::upnp:rootdevice\r\n"
             "\r\n",
             "HTTP/1.1 200 OK", "upnp:rootdevice", "uuid:00000000-0000-4000-8000-000000000006::upnp:rootdevice",
             "http://192.0.2.39:50001/desc/device.xml", "Linux/4.4.302+, UPnP/1.0, Portable SDK for UPnP devices/1.12.1", nullopt, 10},
            {"Private Upnp SDK",
             "HTTP/1.1 200 OK\r\n"
             "CACHE-CONTROL: max-age=1800\r\n"
             "DATE: Thu, 01 Oct 2026 14:45:37 GMT\r\n"
             "EXT:\r\n"
             "X-User-Agent: redsonic\r\n"
             "LOCATION: http://192.0.2.19:80/upnp_device_desc.xml\r\n"
             "SERVER: Linux, UPnP/1.0, Private Upnp SDK\r\n"
             "ST: upnp:rootdevice\r\n"
             "USN: uuid:device_3_0-AMC000000000000000::upnp:rootdevice\r\n"
             "\r\n",
             "HTTP/1.1 200 OK", "upnp:rootdevice", "uuid:device_3_0-AMC000000000000000::upnp:rootdevice",
             "http://192.0.2.19:80/upnp_device_desc.xml", "Linux, UPnP/1.0, Private Upnp SDK", nullopt, 8},
            {"Windows UPnP Device Host NOTIFY",
             "NOTIFY * HTTP/1.1\r\n"
             "Host: 239.255.255.250:1900\r\n"
             "NT: urn:schemas-upnp-org:device:MediaRenderer:1\r\n"
             "NTS: ssdp:alive\r\n"
             "Location: http://192.0.2.48:2869/upnphost/udhisapi.dll?content=uuid:00000000-0000-4000-8000-000000000007\r\n"
             "USN: uuid:00000000-0000-4000-8000-000000000007::urn:schemas-upnp-org:device:MediaRenderer:1\r\n"
             "Cache-Control: max-age=1800\r\n"
             "Server: Microsoft-Windows/10.0 UPnP/1.0 UPnP-Device-Host/1.0\r\n"
             "OPT:\"http://schemas.upnp.org/upnp/1/0/\"; ns=01\r\n"
             "01-NLS: 00000000000000000000000000000000\r\n"
             "\r\n",
             "NOTIFY * HTTP/1.1", "urn:schemas-upnp-org:device:MediaRenderer:1", "uuid:00000000-0000-4000-8000-000000000007::urn:schemas-upnp-org:device:MediaRenderer:1",
             "http://192.0.2.48:2869/upnphost/udhisapi.dll?content=uuid:00000000-0000-4000-8000-000000000007",
             "Microsoft-Windows/10.0 UPnP/1.0 UPnP-Device-Host/1.0", true, 9},
        };
        for (const Fixture_& f : kFixtures_) {
            String              headLine;
            SSDP::Advertisement a;
            SSDP::DeSerialize (Memory::BLOB{as_bytes (span{string_view{f.fPacket}})}, &headLine, &a);
            EXPECT_EQ (headLine, String{f.fHeadLine}) << f.fName;
            EXPECT_EQ (a.fTarget, String{f.fTarget}) << f.fName;
            EXPECT_EQ (a.fUSN, String{f.fUSN}) << f.fName;
            EXPECT_EQ (a.fLocation, URI{String{f.fLocation}}) << f.fName;
            EXPECT_EQ (a.fServer, String{f.fServer}) << f.fName;
            EXPECT_EQ (a.fAlive, f.fAlive) << f.fName;
            EXPECT_EQ (a.fRawHeaders.size (), f.fHeaderCount) << f.fName;
        }
    }

    /*
     *  The ready-made location providers - what each advertises where.
     */
    GTEST_TEST (Frameworks_UPnP, SSDP_LocationProviders_)
    {
        Debug::TraceContextBumper ctx{"SSDP_LocationProviders_"};
        using namespace SSDP::Server;
        const InternetAddress kLAN_{"192.168.1.5"sv};
        const InternetAddress kOtherLAN_{"10.0.0.7"sv};
        const InternetAddress kV6_{"2001:db8::5"sv};
        const InternetAddress kV6LinkLocal_{"fe80::5"sv};
        auto                  at  = [] (const InternetAddress& a) { return LocationContext{a, nullopt}; };
        auto                  str = [] (const optional<URI>& u) { return u ? optional<String>{u->As<String> ()} : nullopt; };
        // LocationFromBindings: a wildcard binding covers its own family only; a specific one only its own address
        {
            LocationProvider p = LocationFromBindings (Containers::Sequence<SocketAddress>{SocketAddress{V4::kAddrAny, 8080}}, "/d.xml"sv);
            EXPECT_EQ (str (p (at (kLAN_))), "http://192.168.1.5:8080/d.xml"sv);
            EXPECT_EQ (str (p (at (kV6_))), nullopt); // the web server listens only on IPv4
        }
        {
            LocationProvider p = LocationFromBindings (Containers::Sequence<SocketAddress>{SocketAddress{V6::kAddrAny, 8080}}, "/d.xml"sv);
            EXPECT_EQ (str (p (at (kV6_))), "http://[2001:db8::5]:8080/d.xml"sv);
            EXPECT_EQ (str (p (at (kLAN_))), nullopt);
            EXPECT_EQ (str (p (at (kV6LinkLocal_))), nullopt); // its URL would need a zone naming OUR interface
        }
        {
            LocationProvider p =
                LocationFromBindings (Containers::Sequence<SocketAddress>{SocketAddress{V4::kAddrAny, 9090}, SocketAddress{kLAN_, 8080}});
            EXPECT_EQ (str (p (at (kLAN_))), "http://192.168.1.5:8080/"sv); // its own binding, not the wildcard
            EXPECT_EQ (str (p (at (kOtherLAN_))), "http://10.0.0.7:9090/"sv);
        }
        {
            LocationProvider p = LocationFromBindings (Containers::Sequence<SocketAddress>{SocketAddress{kLAN_, 8080}});
            EXPECT_EQ (str (p (at (kOtherLAN_))), nullopt); // listens on another network's address only
        }
        // FixedLocation: always that URL
        EXPECT_EQ (str (FixedLocation (URI{"https://device.example/d.xml"sv}) (at (kLAN_))), "https://device.example/d.xml"sv);
        // LocationFillingInHost: a host given is kept; a missing one is filled in - but never with a link-local IPv6 address
        EXPECT_EQ (str (LocationFillingInHost (URI{"http://device.example:8000/d.xml"sv}) (at (kLAN_))), "http://device.example:8000/d.xml"sv);
        const URI noHost{URI::SchemeType{"http"sv}, URI::Authority{nullopt, PortType{8080}}, "/d.xml"sv};
        EXPECT_EQ (str (LocationFillingInHost (noHost) (at (kLAN_))), "http://192.168.1.5:8080/d.xml"sv);
        EXPECT_EQ (str (LocationFillingInHost (noHost) (at (kV6_))), "http://[2001:db8::5]:8080/d.xml"sv);
        EXPECT_EQ (str (LocationFillingInHost (noHost) (at (kV6LinkLocal_))), nullopt);
    }

    /*
     *  A search is answered with this machine's address on the asker's own network - found by the asker's subnet - not the one
     *  the routing table picks: a VPN's route covering the LAN (a Tailscale subnet route, say) makes that the VPN's address, which
     *  the asker cannot reach (#1194). An asker further off, or link-local (on every interface's subnet), is left to the routing
     *  table - nullopt here.
     */
    GTEST_TEST (Frameworks_UPnP, SSDP_LocalAddressOnAskersNetwork_)
    {
        Debug::TraceContextBumper ctx{"SSDP_LocalAddressOnAskersNetwork_"};
        Interface                 lan;
        lan.fInterfaceID             = "lan"sv;
        lan.fBindings.fAddresses     = {InternetAddress{"192.168.1.2"sv}, InternetAddress{"2001:db8::2"sv}, InternetAddress{"fe80::2"sv}};
        lan.fBindings.fAddressRanges = {CIDR{"192.168.1.0/24"sv}, CIDR{"2001:db8::/64"sv}, CIDR{"fe80::/64"sv}};
        Interface vpn;
        vpn.fInterfaceID             = "vpn"sv;
        vpn.fBindings.fAddresses     = {InternetAddress{"100.101.102.103"sv}, InternetAddress{"fe80::3"sv}};
        vpn.fBindings.fAddressRanges = {CIDR{"100.64.0.0/10"sv}, CIDR{"fe80::/64"sv}};
        const Containers::Sequence<Interface> interfaces{vpn, lan};
        auto                                  onAskersNetwork = [&] (const char* asker) {
            return SSDP::Server::Private_::LocalAddressOnAskersNetwork (InternetAddress{asker}, interfaces);
        };
        EXPECT_EQ (onAskersNetwork ("192.168.1.5"), InternetAddress{"192.168.1.2"sv}); // on the LAN: the LAN address, whatever the routes say
        EXPECT_EQ (onAskersNetwork ("100.64.1.1"), InternetAddress{"100.101.102.103"sv});
        EXPECT_EQ (onAskersNetwork ("2001:db8::9"), InternetAddress{"2001:db8::2"sv});
        EXPECT_EQ (onAskersNetwork ("192.168.1.2"), InternetAddress{"192.168.1.2"sv}); // this machine, asking itself
        EXPECT_FALSE (onAskersNetwork ("10.0.0.5").has_value ());                      // further off
        EXPECT_FALSE (onAskersNetwork ("fe80::9").has_value ());                       // link-local: on both interfaces' subnet
    }

    /*
     *  A real SSDP exchange: our own BasicServer answering our own Search, both in this process (the server's responder
     *  turns multicast loopback on) - found by its device type, and by its service type: a device is advertised by each
     *  service type it has, too (UPnP Device Architecture 1.1, section 1.1.2).
     *
     *  Whether that can happen at all depends on the environment, not on Stroika: binding UDP 1900 may be refused, or the
     *  port shared with another SSDP service; multicast may be filtered (a firewall, a container network, macOS's Local
     *  Network privacy). So anything that keeps the exchange from happening is reported as a test issue, never a failure.
     *  What IS a failure: an answer that comes back wrong.
     *
     *  Its device and service types are unique to this run, so no other device on the network answers - and only our device's
     *  announcements (a few seconds of them, multicast with SSDP::kDefaultMulticastTTL) reach the network.
     */
    GTEST_TEST (Frameworks_UPnP, SSDP_Loopback_Search_)
    {
        Debug::TraceContextBumper                    ctx{"SSDP_Loopback_Search_"};
        Execution::IntervalTimer::Manager::Activator intervalTimerMgrActivator; // required by BasicServer
        const String                                 deviceID    = Common::GUID::GenerateNew ().As<String> ();
        const String                                 deviceType  = "urn:stroika-regression-test:device:SSDPLoopback-{}:1"_f(deviceID);
        const String                                 serviceType = "urn:stroika-regression-test:service:SSDPLoopback-{}:1"_f(deviceID);
        constexpr uint16_t                           kPort_      = 49152; // only advertised - nothing listens on it

        Device d;
        d.fDeviceID = deviceID;
        d.fServer   = SSDP::MakeServerHeaderValue ("StroikaRegressionTest/1.0"sv);
        const URI location{URI::SchemeType{"http"sv}, URI::Authority{nullopt, kPort_}, "/device.xml"sv}; // no host: each network's own
        DeviceDescription dd;
        dd.fDeviceType   = deviceType;
        dd.fFriendlyName = "Stroika regression test device"sv;
        dd.fUDN          = "uuid:" + deviceID;
        dd.fServices     = Containers::Collection<DeviceDescription::Service>{
            DeviceDescription::Service{.fServiceType = serviceType, .fServiceID = "urn:stroika-regression-test:serviceId:SSDPLoopback"sv}};

        // Synchronized: the search's callback, and the server's location provider, run on their own threads, not this one
        Execution::Synchronized<optional<SSDP::Advertisement>> found;
        Execution::WaitableEvent                               foundEvent;
        Execution::Synchronized<optional<SSDP::Advertisement>> foundByService; // by a search for its service type
        Execution::WaitableEvent                               foundByServiceEvent;
        // BasicServer's default provider, recording what each search response asks it
        Execution::Synchronized<Containers::Sequence<SSDP::Server::LocationContext>> askedFor;
        SSDP::Server::LocationProvider fillInHost          = SSDP::Server::LocationFillingInHost (location);
        SSDP::Server::LocationProvider recordingFillInHost = [&] (const SSDP::Server::LocationContext& c) {
            if (c.fAsker) {
                askedFor.rwget ()->Append (c);
            }
            return fillInHost (c);
        };
        try {
            using IO::Network::InternetProtocol::IP::IPVersionSupport;
            SSDP::Server::BasicServer server{d, dd, recordingFillInHost, SSDP::Server::BasicServer::Options{.fIPVersion = IPVersionSupport::eIPV4Only}};
            SSDP::Client::Search search{[&] (const SSDP::Advertisement& a) {
                                            if (a.fTarget == deviceType) {
                                                found.store (a);
                                                foundEvent.Set ();
                                            }
                                        },
                                        deviceType, nullopt, SSDP::Client::Search::Options{.fIPVersion = IPVersionSupport::eIPV4Only}};
            SSDP::Client::Search serviceSearch{[&] (const SSDP::Advertisement& a) {
                                                   if (a.fTarget == serviceType) {
                                                       foundByService.store (a);
                                                       foundByServiceEvent.Set ();
                                                   }
                                               },
                                               serviceType, nullopt, SSDP::Client::Search::Options{.fIPVersion = IPVersionSupport::eIPV4Only}};
            if (foundEvent.WaitQuietly (10s) == Execution::WaitableEvent::WaitStatus::eTriggered) {
                // it searched somewhere - and only where the default filter lets it
                EXPECT_FALSE (search.GetNetworkInterfaces ().empty ());
                EXPECT_TRUE (search.GetNetworkInterfaces ().All ([] (const Interface& i) { return SSDP::DefaultInterfaceFilter (i); }));
                (void)foundByServiceEvent.WaitQuietly (10s); // the exchange works here, so its service type must find it too
            }
        }
        catch (...) {
            Stroika::Frameworks::Test::WarnTestIssue ("SSDP_Loopback_Search_ skipped - could not run an SSDP server and search here: {}"_f(current_exception ())
                                                          .AsNarrowSDKString ()
                                                          .c_str ());
            return;
        }
        optional<SSDP::Advertisement> a = found.load ();
        if (not a) {
            Stroika::Frameworks::Test::WarnTestIssue (
                "SSDP_Loopback_Search_ skipped - our own device was not found within 10 seconds (this "
                "environment probably blocks multicast, or UDP 1900)");
            return;
        }
        DbgTrace ("found: {}"_f, a);
        EXPECT_EQ (a->fUSN, "uuid:{}::{}"_f(deviceID, deviceType));
        optional<SSDP::Advertisement> byService = foundByService.load ();
        EXPECT_TRUE (byService.has_value ()) << "found by its device type, but not by its service type";
        if (byService) {
            EXPECT_EQ (byService->fUSN, "uuid:{}::{}"_f(deviceID, serviceType));
            EXPECT_EQ (byService->fLocation.GetPath (), "/device.xml"sv);
        }
        EXPECT_EQ (a->fLocation.GetScheme (), URI::SchemeType{"http"sv});
        EXPECT_EQ (a->fLocation.GetPath (), "/device.xml"sv);
        optional<URI::Authority> authority = a->fLocation.GetAuthority ();
        EXPECT_TRUE (authority and authority->GetPort () == kPort_);
        Containers::Collection<InternetAddress> ourAddresses;
        for (const Interface& i : SystemInterfacesMgr{}.GetAll ()) {
            ourAddresses.AddAll (i.fBindings.fAddresses);
        }
        auto isOurs = [&] (const InternetAddress& ia) { return ia.IsLocalhostAddress () or ourAddresses.Contains (ia); };
        // the host filled in must be one of this machine's own addresses
        optional<InternetAddress> host = authority and authority->GetHost () ? authority->GetHost ()->AsInternetAddress () : nullopt;
        EXPECT_TRUE (host.has_value ()) << Characters::ToString (a->fLocation).AsNarrowSDKString ();
        if (host) {
            EXPECT_TRUE (isOurs (*host)) << Characters::ToString (*host).AsNarrowSDKString () << " is not one of this machine's addresses";
        }
        // and it is this machine's address as the asker reaches it - which, for a search from this machine (ours: others on
        // the network search too), is the very address the search came from
        Containers::Sequence<SSDP::Server::LocationContext> fromUs{
            askedFor.load ().Where ([&] (const SSDP::Server::LocationContext& c) { return isOurs (c.fAsker->GetInternetAddress ()); })};
        EXPECT_FALSE (fromUs.empty ());
        for (const SSDP::Server::LocationContext& c : fromUs) {
            EXPECT_EQ (c.fLocalAddress, c.fAsker->GetInternetAddress ()) << Characters::ToString (c).AsNarrowSDKString ();
        }
        EXPECT_TRUE (fromUs.Any ([&] (const SSDP::Server::LocationContext& c) { return c.fLocalAddress == host; }))
            << Characters::ToString (a->fLocation).AsNarrowSDKString ();
    }

    /*
     *  SSDP_Loopback_Search_, over IPv6: our own Search finds our own BasicServer (the group ff02::c, joined on each interface),
     *  which answers with a LOCATION on one of this machine's IPv6 addresses - never a link-local one, which a URL cannot use (so
     *  where an interface has only link-local IPv6, nothing is answered there). With no network SSDP talks on that has another
     *  IPv6 address, it is skipped; as there, anything else that keeps the exchange from happening is a test issue.
     */
    GTEST_TEST (Frameworks_UPnP, SSDP_Loopback_SearchIPv6_)
    {
        Debug::TraceContextBumper ctx{"SSDP_Loopback_SearchIPv6_"};
        if (not SystemInterfacesMgr{}.GetAll ().Any ([] (const Interface& i) {
                return SSDP::DefaultInterfaceFilter (i) and i.fBindings.fAddresses.Any ([] (const InternetAddress& ia) {
                    return ia.GetAddressFamily () == InternetAddress::AddressFamily::V6 and not ia.IsLinkLocalAddress ();
                });
            })) {
            GTEST_SKIP () << "no network SSDP talks on has an IPv6 address but link-local";
        }
        Execution::IntervalTimer::Manager::Activator intervalTimerMgrActivator; // required by BasicServer
        using IO::Network::InternetProtocol::IP::IPVersionSupport;
        const String deviceID   = Common::GUID::GenerateNew ().As<String> ();
        const String deviceType = "urn:stroika-regression-test:device:SSDPLoopbackIPv6-{}:1"_f(deviceID);
        Device       d;
        d.fDeviceID = deviceID;
        d.fServer   = SSDP::MakeServerHeaderValue ("StroikaRegressionTest/1.0"sv);
        const URI         location{URI::SchemeType{"http"sv}, URI::Authority{nullopt, uint16_t{49152}}, "/device.xml"sv}; // only advertised
        DeviceDescription dd;
        dd.fDeviceType   = deviceType;
        dd.fFriendlyName = "Stroika regression test device"sv;
        dd.fUDN          = "uuid:" + deviceID;
        Execution::Synchronized<optional<SSDP::Advertisement>> found; // Synchronized: the search's callback runs on its own thread
        Execution::WaitableEvent                               foundEvent;
        try {
            SSDP::Server::BasicServer server{d, dd, SSDP::Server::LocationFillingInHost (location),
                                             SSDP::Server::BasicServer::Options{.fIPVersion = IPVersionSupport::eIPV6Only}};
            SSDP::Client::Search      search{[&] (const SSDP::Advertisement& a) {
                                            if (a.fTarget == deviceType) {
                                                found.store (a);
                                                foundEvent.Set ();
                                            }
                                             },
                                             deviceType, nullopt, SSDP::Client::Search::Options{.fIPVersion = IPVersionSupport::eIPV6Only}};
            (void)foundEvent.WaitQuietly (10s);
        }
        catch (...) {
            Stroika::Frameworks::Test::WarnTestIssue (
                "SSDP_Loopback_SearchIPv6_ skipped - could not run an IPv6 SSDP server and search here: {}"_f(current_exception ())
                    .AsNarrowSDKString ()
                    .c_str ());
            return;
        }
        optional<SSDP::Advertisement> a = found.load ();
        if (not a) {
            Stroika::Frameworks::Test::WarnTestIssue (
                "SSDP_Loopback_SearchIPv6_ skipped - our own device was not found over IPv6 within 10 "
                "seconds (this environment probably blocks IPv6 multicast)");
            return;
        }
        DbgTrace ("found: {}"_f, a);
        EXPECT_EQ (a->fUSN, "uuid:{}::{}"_f(deviceID, deviceType));
        optional<URI::Authority>  authority = a->fLocation.GetAuthority ();
        optional<InternetAddress> host      = authority and authority->GetHost () ? authority->GetHost ()->AsInternetAddress () : nullopt;
        ASSERT_TRUE (host.has_value ()) << Characters::ToString (a->fLocation).AsNarrowSDKString ();
        EXPECT_EQ (host->GetAddressFamily (), InternetAddress::AddressFamily::V6) << Characters::ToString (*host).AsNarrowSDKString ();
        EXPECT_FALSE (host->IsLinkLocalAddress ()) << Characters::ToString (*host).AsNarrowSDKString ();
        EXPECT_TRUE (SystemInterfacesMgr{}.GetAll ().Any ([&] (const Interface& i) { return i.fBindings.fAddresses.Contains (*host); }))
            << Characters::ToString (*host).AsNarrowSDKString () << " is not one of this machine's addresses";
    }

    /*
     *  Our own Listener hearing our own BasicServer's NOTIFY, both in this process: the server sends one out of each network
     *  interface its Options::fInterfaces accepts, with that network's own address as its LOCATION, and the Listener listens on
     *  each. As in SSDP_Loopback_Search_, anything that keeps the exchange from happening is a test issue; a wrong NOTIFY is a
     *  failure.
     */
    GTEST_TEST (Frameworks_UPnP, SSDP_Loopback_Notify_)
    {
        Debug::TraceContextBumper                    ctx{"SSDP_Loopback_Notify_"};
        Execution::IntervalTimer::Manager::Activator intervalTimerMgrActivator; // required by BasicServer
        using IO::Network::InternetProtocol::IP::IPVersionSupport;
        constexpr uint16_t kPort_ = 49152; // only advertised - nothing listens on it
        const URI location{URI::SchemeType{"http"sv}, URI::Authority{nullopt, kPort_}, "/device.xml"sv}; // no host: each network's own

        // our Listener (on every interface) hearing our server, which advertises on the interfaces serverInterfaces accepts: the
        // NOTIFYs heard - or nullopt if the exchange could not happen here
        auto exchange = [&] (const SSDP::InterfaceFilter& serverInterfaces) -> optional<Containers::Sequence<SSDP::Advertisement>> {
            const String deviceID   = Common::GUID::GenerateNew ().As<String> ();
            const String deviceType = "urn:stroika-regression-test:device:SSDPLoopbackNotify-{}:1"_f(deviceID);
            Device       d;
            d.fDeviceID = deviceID;
            d.fServer   = SSDP::MakeServerHeaderValue ("StroikaRegressionTest/1.0"sv);
            DeviceDescription dd;
            dd.fDeviceType   = deviceType;
            dd.fFriendlyName = "Stroika regression test device"sv;
            dd.fUDN          = "uuid:" + deviceID;
            Execution::Synchronized<Containers::Sequence<SSDP::Advertisement>> heard; // Synchronized: the listener calls back on its own thread
            Execution::WaitableEvent heardEvent;
            try {
                // the listener first, so it hears the server's very first NOTIFYs (sent as it starts)
                SSDP::Client::Listener    listener{[&] (const SSDP::Advertisement& a) {
                                                    // its ssdp:alive NOTIFYs - not the byebye it says as it goes (SSDP_Loopback_Byebye_'s)
                                                    if (a.fTarget == deviceType and a.fAlive == true) {
                                                        heard.rwget ()->Append (a);
                                                        heardEvent.Set ();
                                                    }
                                                   },
                                                   SSDP::Client::Listener::Options{.fIPVersion = IPVersionSupport::eIPV4Only},
                                                   SSDP::Client::Listener::eAutoStart};
                SSDP::Server::BasicServer server{
                    d, dd, SSDP::Server::LocationFillingInHost (location),
                    SSDP::Server::BasicServer::Options{.fIPVersion = IPVersionSupport::eIPV4Only, .fInterfaces = serverInterfaces}};
                if (heardEvent.WaitQuietly (10s) == Execution::WaitableEvent::WaitStatus::eTriggered) {
                    Execution::Sleep (250ms); // and the ones out of the other interfaces - all sent before the server's constructor returned
                    EXPECT_FALSE (listener.GetNetworkInterfaces ().empty ());
                    EXPECT_FALSE (server.GetNetworkInterfaces ().empty ());
                    EXPECT_TRUE (server.GetNetworkInterfaces ().All ([&] (const Interface& i) { return serverInterfaces (i); }));
                }
            }
            catch (...) {
                Stroika::Frameworks::Test::WarnTestIssue (
                    "SSDP_Loopback_Notify_ skipped - could not run an SSDP server and listener here: {}"_f(current_exception ())
                        .AsNarrowSDKString ()
                        .c_str ());
                return nullopt;
            }
            Containers::Sequence<SSDP::Advertisement> notifies = heard.load ();
            if (notifies.empty ()) {
                Stroika::Frameworks::Test::WarnTestIssue (
                    "SSDP_Loopback_Notify_ skipped - our own NOTIFY was not heard within 10 seconds (this environment probably blocks "
                    "multicast, or UDP 1900)");
                return nullopt;
            }
            for (const SSDP::Advertisement& a : notifies) {
                DbgTrace ("heard: {}"_f, a);
                EXPECT_EQ (a.fAlive, true);
                EXPECT_EQ (a.fUSN, "uuid:{}::{}"_f(deviceID, deviceType));
                EXPECT_EQ (a.fLocation.GetPath (), "/device.xml"sv);
                optional<URI::Authority> authority = a.fLocation.GetAuthority ();
                EXPECT_TRUE (authority and authority->GetPort () == kPort_);
            }
            return notifies;
        };
        auto hostOf = [] (const SSDP::Advertisement& a) -> optional<InternetAddress> {
            optional<URI::Authority> authority = a.fLocation.GetAuthority ();
            return authority and authority->GetHost () ? authority->GetHost ()->AsInternetAddress () : nullopt;
        };
        const Containers::Sequence<Interface> interfaces{SystemInterfacesMgr{}.GetAll ()};
        auto                                  interfaceWith = [&] (const InternetAddress& a) {
            return interfaces.First ([&] (const Interface& i) { return i.fBindings.fAddresses.Contains (a); });
        };

        // on every interface (the default): each NOTIFY carries one of this machine's own addresses
        optional<Containers::Sequence<SSDP::Advertisement>> everywhere = exchange (SSDP::DefaultInterfaceFilter);
        if (not everywhere) {
            return;
        }
        Containers::Set<InternetAddress> hosts;
        for (const SSDP::Advertisement& a : *everywhere) {
            optional<InternetAddress> host = hostOf (a);
            EXPECT_TRUE (host and interfaceWith (*host)) << Characters::ToString (a.fLocation).AsNarrowSDKString () << " - not one of ours";
            if (host) {
                hosts += *host;
            }
        }
        DbgTrace ("on every interface: heard {} NOTIFYs, with LOCATION hosts {}"_f, everywhere->size (), hosts);

        // on one interface only - one we just heard from: every NOTIFY then carries that interface's address
        optional<Interface> only = hosts.empty () ? nullopt : interfaceWith (*hosts.First ());
        if (not only) {
            return; // (already a failure, above)
        }
        const Characters::String onlyID = only->fInterfaceID;
        if (optional<Containers::Sequence<SSDP::Advertisement>> there =
                exchange ([onlyID] (const Interface& i) { return SSDP::DefaultInterfaceFilter (i) and i.fInterfaceID == onlyID; })) {
            for (const SSDP::Advertisement& a : *there) {
                optional<InternetAddress> host = hostOf (a);
                EXPECT_TRUE (host and only->fBindings.fAddresses.Contains (*host))
                    << Characters::ToString (a.fLocation).AsNarrowSDKString () << " - not on " << onlyID.AsNarrowSDKString ();
            }
        }
    }

    // the first network interface SSDP talks on by default that has an IPv4 address - for a test sending out of just one
    optional<Interface> AnSSDPInterface_ ()
    {
        return SystemInterfacesMgr{}.GetAll ().First ([] (const Interface& i) {
            return SSDP::DefaultInterfaceFilter (i) and i.fBindings.fAddresses.Any ([] (const InternetAddress& a) {
                return a.GetAddressFamily () == InternetAddress::AddressFamily::V4;
            });
        });
    }

    // a socket to send M-SEARCHes from, out of via - and for our own server to hear. A new one for each question asked: then what
    // comes in on it answers that question, not one asked before - whose answers, each after a random wait, may still be coming
    ConnectionlessSocket::Ptr NewSearchSocket_ (const Interface& via)
    {
        ConnectionlessSocket::Ptr s = ConnectionlessSocket::New (SocketAddress::INET, Socket::DGRAM);
        s.SetMulticastLoopMode (true); // so our own server hears it
        s.SetMulticastInterface (via);
        return s;
    }

    /*
     *  A BasicServer that stops says so: an ssdp:byebye for each of its advertisements, out of each interface it announced on -
     *  so control points drop the device at once, rather than when its max-age (30 minutes) runs out - and no ssdp:alive after
     *  it. Its advertisements include one for each of its service types: once, however many of its services are of it (UPnP
     *  Device Architecture 1.1, section 1.1.2). Server and listener on one interface, so each NOTIFY is heard just once: on a
     *  machine with two on one network, one sent out of either comes in on the other too - by Wi-Fi, perhaps, which loses
     *  some - and the counts would not be exact. As in SSDP_Loopback_Notify_, anything that keeps the exchange from happening
     *  is a test issue.
     */
    GTEST_TEST (Frameworks_UPnP, SSDP_Loopback_Byebye_)
    {
        Debug::TraceContextBumper                    ctx{"SSDP_Loopback_Byebye_"};
        Execution::IntervalTimer::Manager::Activator intervalTimerMgrActivator; // required by BasicServer
        using IO::Network::InternetProtocol::IP::IPVersionSupport;
        const URI    location{URI::SchemeType{"http"sv}, URI::Authority{nullopt, uint16_t{49152}}, "/device.xml"sv}; // only advertised
        const String deviceID     = Common::GUID::GenerateNew ().As<String> ();
        const String deviceType   = "urn:stroika-regression-test:device:SSDPLoopbackByebye-{}:1"_f(deviceID);
        const String serviceType1 = "urn:stroika-regression-test:service:SSDPLoopbackByebye1-{}:1"_f(deviceID);
        const String serviceType2 = "urn:stroika-regression-test:service:SSDPLoopbackByebye2-{}:1"_f(deviceID);
        Device       d;
        d.fDeviceID = deviceID;
        d.fServer   = SSDP::MakeServerHeaderValue ("StroikaRegressionTest/1.0"sv);
        DeviceDescription dd;
        dd.fDeviceType   = deviceType;
        dd.fFriendlyName = "Stroika regression test device"sv;
        dd.fUDN          = "uuid:" + deviceID;
        dd.fServices     = Containers::Collection<DeviceDescription::Service>{
            // two services of one type, one of another
            DeviceDescription::Service{.fServiceType = serviceType1, .fServiceID = "urn:stroika-regression-test:serviceId:A"sv},
            DeviceDescription::Service{.fServiceType = serviceType1, .fServiceID = "urn:stroika-regression-test:serviceId:B"sv},
            DeviceDescription::Service{.fServiceType = serviceType2, .fServiceID = "urn:stroika-regression-test:serviceId:C"sv}};
        optional<Interface> via = AnSSDPInterface_ ();
        if (not via) {
            Stroika::Frameworks::Test::WarnTestIssue ("SSDP_Loopback_Byebye_ skipped - no network interface with an IPv4 address");
            return;
        }
        const SSDP::InterfaceFilter onlyVia = [id = via->fInterfaceID] (const Interface& i) { return i.fInterfaceID == id; };
        Execution::Synchronized<Containers::Sequence<SSDP::Advertisement>> heard; // Synchronized: the listener calls back on its own thread
        Execution::WaitableEvent                                           aliveHeard;
        Execution::WaitableEvent                                           byebyeHeard;
        // two sets of each, heard: an ssdp:alive (or ssdp:byebye) for each of its 5 advertisements - waiting 5 seconds at most
        auto waitForBothSets = [&] (bool alive) {
            auto count = [&] () { return heard.load ().Where ([&] (const SSDP::Advertisement& a) { return a.fAlive == alive; }).size (); };
            for (Time::TimePointSeconds giveUpAt = Time::GetTickCount () + 5s; count () < 2 * 5 and Time::GetTickCount () < giveUpAt;) {
                Execution::Sleep (10ms);
            }
        };
        try {
            SSDP::Client::Listener listener{[&] (const SSDP::Advertisement& a) {
                                                if (a.fUSN.Contains (deviceID)) { // any of its advertisements
                                                    heard.rwget ()->Append (a);
                                                    (a.fAlive == false ? byebyeHeard : aliveHeard).Set ();
                                                }
                                            },
                                            SSDP::Client::Listener::Options{.fIPVersion = IPVersionSupport::eIPV4Only, .fInterfaces = onlyVia},
                                            SSDP::Client::Listener::eAutoStart};
            {
                SSDP::Server::BasicServer server{d, dd, SSDP::Server::LocationFillingInHost (location),
                                                 SSDP::Server::BasicServer::Options{.fIPVersion = IPVersionSupport::eIPV4Only, .fInterfaces = onlyVia}};
                if (aliveHeard.WaitQuietly (10s) != Execution::WaitableEvent::WaitStatus::eTriggered) {
                    Stroika::Frameworks::Test::WarnTestIssue ("SSDP_Loopback_Byebye_ skipped - our own NOTIFY was not heard within 10 "
                                                              "seconds (this environment probably blocks multicast, or UDP 1900)");
                    return;
                }
                waitForBothSets (true);
            } // the server stops
            EXPECT_TRUE (byebyeHeard.WaitQuietly (10s) == Execution::WaitableEvent::WaitStatus::eTriggered)
                << "no ssdp:byebye heard after the server stopped";
            waitForBothSets (false);
            Execution::Sleep (250ms); // for anything after them
        }
        catch (...) {
            Stroika::Frameworks::Test::WarnTestIssue (
                "SSDP_Loopback_Byebye_ skipped - could not run an SSDP server and listener here: {}"_f(current_exception ())
                    .AsNarrowSDKString ()
                    .c_str ());
            return;
        }
        bool                      byebyeYet = false;
        Containers::Set<String>   aliveUSNs;
        map<String, unsigned int> byebyes; // by USN
        for (const SSDP::Advertisement& a : heard.load ()) {
            DbgTrace ("heard: {}"_f, a);
            if (a.fAlive == false) {
                byebyeYet = true;
                ++byebyes[a.fUSN];
                EXPECT_EQ (a.fLocation, URI{}); // a byebye says only what is going away
            }
            else {
                aliveUSNs += a.fUSN;
                EXPECT_FALSE (byebyeYet) << "an ssdp:alive after the ssdp:byebye: " << a.fUSN.AsNarrowSDKString ();
            }
        }
        // one for each of its advertisements: the root device, the device itself, its device type, and each of its service types -
        // each in as many ssdp:byebye as the root device, so a service type once however many of its services are of it
        const String rootDevice = "uuid:{}::upnp:rootdevice"_f(deviceID);
        for (const String& usn : {rootDevice, "uuid:{}"_f(deviceID), "uuid:{}::{}"_f(deviceID, deviceType),
                                  "uuid:{}::{}"_f(deviceID, serviceType1), "uuid:{}::{}"_f(deviceID, serviceType2)}) {
            EXPECT_TRUE (aliveUSNs.Contains (usn)) << "no ssdp:alive for " << usn.AsNarrowSDKString ();
            EXPECT_TRUE (byebyes.contains (usn)) << "no ssdp:byebye for " << usn.AsNarrowSDKString ();
            EXPECT_EQ (byebyes[usn], byebyes[rootDevice]) << "not as many ssdp:byebye for " << usn.AsNarrowSDKString () << " as for the root device";
        }
    }

    /*
     *  Each set of NOTIFYs goes out more than once, a short pause apart, as UDP loses packets (UPnP Device Architecture 1.1
     *  section 1.2.2) - the ssdp:alive set as the server starts, and the ssdp:byebye set as it stops: one
     *  byebye for each alive (section 1.2.3). Each interface's alive carries that interface's own LOCATION, so each
     *  advertisement's is heard more than once from each; its byebyes, with no LOCATION, more than once per interface. As in
     *  SSDP_Loopback_Notify_, anything that keeps the exchange from happening is a test issue.
     */
    GTEST_TEST (Frameworks_UPnP, SSDP_Loopback_RepeatedSets_)
    {
        Debug::TraceContextBumper                    ctx{"SSDP_Loopback_RepeatedSets_"};
        Execution::IntervalTimer::Manager::Activator intervalTimerMgrActivator; // required by BasicServer
        using IO::Network::InternetProtocol::IP::IPVersionSupport;
        const URI    location{URI::SchemeType{"http"sv}, URI::Authority{nullopt, uint16_t{49152}}, "/device.xml"sv}; // only advertised
        const String deviceID   = Common::GUID::GenerateNew ().As<String> ();
        const String deviceType = "urn:stroika-regression-test:device:SSDPLoopbackRepeatedSets-{}:1"_f(deviceID);
        Device       d;
        d.fDeviceID = deviceID;
        d.fServer   = SSDP::MakeServerHeaderValue ("StroikaRegressionTest/1.0"sv);
        DeviceDescription dd;
        dd.fDeviceType   = deviceType;
        dd.fFriendlyName = "Stroika regression test device"sv;
        dd.fUDN          = "uuid:" + deviceID;
        Execution::Synchronized<Containers::Sequence<SSDP::Advertisement>> heard; // Synchronized: the listener calls back on its own thread
        Execution::WaitableEvent                                           aliveHeard;
        size_t                                                             nInterfaces{};
        try {
            SSDP::Client::Listener listener{[&] (const SSDP::Advertisement& a) {
                                                if (a.fUSN.Contains (deviceID)) { // any of its advertisements
                                                    heard.rwget ()->Append (a);
                                                    if (a.fAlive == true) {
                                                        aliveHeard.Set ();
                                                    }
                                                }
                                            },
                                            SSDP::Client::Listener::Options{.fIPVersion = IPVersionSupport::eIPV4Only},
                                            SSDP::Client::Listener::eAutoStart};
            {
                SSDP::Server::BasicServer server{d, dd, SSDP::Server::LocationFillingInHost (location),
                                                 SSDP::Server::BasicServer::Options{.fIPVersion = IPVersionSupport::eIPV4Only}};
                if (aliveHeard.WaitQuietly (10s) != Execution::WaitableEvent::WaitStatus::eTriggered) {
                    Stroika::Frameworks::Test::WarnTestIssue ("SSDP_Loopback_RepeatedSets_ skipped - our own NOTIFY was not heard within "
                                                              "10 seconds (this environment probably blocks multicast, or UDP 1900)");
                    return;
                }
                nInterfaces = server.GetNetworkInterfaces ().size (); // its alive sets all went out before its constructor returned
            } // the server stops
            // its alive and byebye sets - two of each, of its 3 advertisements, from each interface - waiting 3 seconds at most; then
            // a moment more, as where two interfaces are on one network, some are heard twice, before others are heard at all
            for (Time::TimePointSeconds giveUpAt = Time::GetTickCount () + 3s;
                 heard.cget ()->size () < (2 + 2) * 3 * nInterfaces and Time::GetTickCount () < giveUpAt;) {
                Execution::Sleep (10ms);
            }
            Execution::Sleep (500ms);
        }
        catch (...) {
            Stroika::Frameworks::Test::WarnTestIssue (
                "SSDP_Loopback_RepeatedSets_ skipped - could not run an SSDP server and listener here: {}"_f(current_exception ())
                    .AsNarrowSDKString ()
                    .c_str ());
            return;
        }
        map<String, unsigned int> alives;     // by USN and LOCATION - one advertisement, from one interface
        map<String, set<String>>  interfaces; // by USN: the LOCATIONs it was heard with - an interface each
        map<String, unsigned int> byebyes;    // by USN
        for (const SSDP::Advertisement& a : heard.load ()) {
            if (a.fAlive == true) {
                String where = Characters::ToString (a.fLocation);
                ++alives[a.fUSN + " " + where];
                interfaces[a.fUSN].insert (where);
            }
            else {
                ++byebyes[a.fUSN];
            }
        }
        for (const auto& [usnWhere, n] : alives) {
            EXPECT_GE (n, 2u) << "ssdp:alive heard once only: " << usnWhere.AsNarrowSDKString ();
        }
        for (const String& usn : {"uuid:{}::upnp:rootdevice"_f(deviceID), "uuid:{}"_f(deviceID), "uuid:{}::{}"_f(deviceID, deviceType)}) {
            EXPECT_FALSE (interfaces[usn].empty ()) << "no ssdp:alive for " << usn.AsNarrowSDKString ();
            EXPECT_GE (byebyes[usn], 2 * interfaces[usn].size ()) << "ssdp:byebye heard once only, per interface: " << usn.AsNarrowSDKString ();
        }
    }

    /*
     *  Options::fMulticastTTL: our own search finds our own device, our own listener hears it announce itself, and our own
     *  CachingListener caches it, with the M-SEARCHes and the NOTIFYs multicast with a TTL other than the default. How far they would travel is not seen here (all in
     *  this process); that each goes out with its TTL was checked by capturing them. As in SSDP_Loopback_Search_, anything that
     *  keeps the exchange from happening is a test issue - seen as its failing with the default TTL too.
     */
    GTEST_TEST (Frameworks_UPnP, SSDP_Loopback_MulticastTTL_)
    {
        Debug::TraceContextBumper                    ctx{"SSDP_Loopback_MulticastTTL_"};
        Execution::IntervalTimer::Manager::Activator intervalTimerMgrActivator; // required by BasicServer
        using IO::Network::InternetProtocol::IP::IPVersionSupport;
        const URI location{URI::SchemeType{"http"sv}, URI::Authority{nullopt, uint16_t{49152}}, "/device.xml"sv}; // only advertised

        // with this TTL on the M-SEARCHes and the NOTIFYs: was our device found by our search, heard by our listener, and cached
        auto foundAndHeard = [&] (uint8_t ttl) -> tuple<bool, bool, bool> {
            const String deviceID   = Common::GUID::GenerateNew ().As<String> ();
            const String deviceType = "urn:stroika-regression-test:device:SSDPLoopbackMulticastTTL-{}:1"_f(deviceID);
            Device       d;
            d.fDeviceID = deviceID;
            d.fServer   = SSDP::MakeServerHeaderValue ("StroikaRegressionTest/1.0"sv);
            DeviceDescription dd;
            dd.fDeviceType   = deviceType;
            dd.fFriendlyName = "Stroika regression test device"sv;
            dd.fUDN          = "uuid:" + deviceID;
            Execution::WaitableEvent found;
            Execution::WaitableEvent heard;
            Execution::WaitableEvent cached;
            // the listener first, so it hears the server's very first NOTIFYs (sent as it starts)
            SSDP::Client::Listener listener{[&] (const SSDP::Advertisement& a) {
                                                if (a.fTarget == deviceType and a.fAlive == true) {
                                                    heard.Set ();
                                                }
                                            },
                                            SSDP::Client::Listener::Options{.fIPVersion = IPVersionSupport::eIPV4Only},
                                            SSDP::Client::Listener::eAutoStart};
            SSDP::Server::BasicServer server{d, dd, SSDP::Server::LocationFillingInHost (location),
                                             SSDP::Server::BasicServer::Options{.fIPVersion = IPVersionSupport::eIPV4Only, .fMulticastTTL = ttl}};
            SSDP::Client::Search          search{[&] (const SSDP::Advertisement& a) {
                                            if (a.fTarget == deviceType) {
                                                found.Set ();
                                            }
                                                 },
                                                 deviceType, nullopt,
                                                 SSDP::Client::Search::Options{.fIPVersion = IPVersionSupport::eIPV4Only, .fMulticastTTL = ttl}};
            SSDP::Client::CachingListener cache{[&] (const SSDP::Advertisement& a) {
                                                    if (a.fTarget == deviceType and a.fAlive == true) {
                                                        cached.Set ();
                                                    }
                                                },
                                                SSDP::Client::CachingListener::Options{.fListenerOptions = {.fIPVersion = IPVersionSupport::eIPV4Only},
                                                                                       .fSearchFor    = deviceType,
                                                                                       .fMulticastTTL = ttl},
                                                SSDP::Client::CachingListener::eAutoStart};

            const Time::TimePointSeconds giveUpAt  = Time::GetTickCount () + 10s;
            bool                         wasFound  = found.WaitUntilQuietly (giveUpAt) == Execution::WaitableEvent::WaitStatus::eTriggered;
            bool                         wasHeard  = heard.WaitUntilQuietly (giveUpAt) == Execution::WaitableEvent::WaitStatus::eTriggered;
            bool                         wasCached = cached.WaitUntilQuietly (giveUpAt) == Execution::WaitableEvent::WaitStatus::eTriggered;
            return {wasFound, wasHeard, wasCached};
        };

        tuple<bool, bool, bool> withTTL3{false, false, false};
        exception_ptr           threwWithTTL3;
        try {
            withTTL3 = foundAndHeard (3);
        }
        catch (...) {
            threwWithTTL3 = current_exception ();
        }
        if (withTTL3 != tuple{true, true, true}) {
            // is that the TTL's doing? Only if the same works with the default one
            try {
                if (foundAndHeard (SSDP::kDefaultMulticastTTL) != tuple{true, true, true}) {
                    Stroika::Frameworks::Test::WarnTestIssue (
                        "SSDP_Loopback_MulticastTTL_ skipped - even with the default TTL, our own device "
                        "was not found, heard and cached within "
                        "10 seconds (this environment probably blocks multicast, or UDP 1900)");
                    return;
                }
            }
            catch (...) {
                Stroika::Frameworks::Test::WarnTestIssue (
                    "SSDP_Loopback_MulticastTTL_ skipped - could not run an SSDP server, listener, search and cache here: {}"_f(current_exception ())
                        .AsNarrowSDKString ()
                        .c_str ());
                return;
            }
        }
        EXPECT_TRUE (threwWithTTL3 == nullptr) << "with TTL 3, threw: " << Characters::ToString (threwWithTTL3).AsNarrowSDKString ();
        EXPECT_TRUE (get<0> (withTTL3)) << "not found by our own search, its M-SEARCH sent with TTL 3";
        EXPECT_TRUE (get<1> (withTTL3)) << "not heard by our own listener, its NOTIFYs sent with TTL 3";
        EXPECT_TRUE (get<2> (withTTL3)) << "not cached by our own CachingListener, its M-SEARCHes sent with TTL 3";
    }

    /*
     *  One callOnFinds throwing does not keep the advertisement from the others, of a Listener or of a Search: the exception
     *  ended the loop calling them, so the callbacks after a thrower missed every advertisement it threw on. As in
     *  SSDP_Loopback_Notify_, anything that keeps the exchange from happening - the callback BEFORE the thrower getting
     *  nothing either - is a test issue.
     */
    GTEST_TEST (Frameworks_UPnP, SSDP_Loopback_CallbackThrows_)
    {
        Debug::TraceContextBumper                    ctx{"SSDP_Loopback_CallbackThrows_"};
        Execution::IntervalTimer::Manager::Activator intervalTimerMgrActivator; // required by BasicServer
        using IO::Network::InternetProtocol::IP::IPVersionSupport;
        const URI    location{URI::SchemeType{"http"sv}, URI::Authority{nullopt, uint16_t{49152}}, "/device.xml"sv}; // only advertised
        const String deviceID   = Common::GUID::GenerateNew ().As<String> ();
        const String deviceType = "urn:stroika-regression-test:device:SSDPLoopbackCallbackThrows-{}:1"_f(deviceID);
        Device       d;
        d.fDeviceID = deviceID;
        d.fServer   = SSDP::MakeServerHeaderValue ("StroikaRegressionTest/1.0"sv);
        DeviceDescription dd;
        dd.fDeviceType   = deviceType;
        dd.fFriendlyName = "Stroika regression test device"sv;
        dd.fUDN          = "uuid:" + deviceID;
        // an ssdp:alive (the Listener's) or a search answer (the Search's) for our device
        auto ours = [&] (const SSDP::Advertisement& a) { return a.fTarget == deviceType and a.fAlive != false; };

        // a callback before a throwing one, and one after it: each says when it gets one of ours
        struct BeforeAndAfter {
            Execution::WaitableEvent fBefore;
            Execution::WaitableEvent fAfter;
        };
        auto addCallbacks = [&] (auto& listenerOrSearch, BeforeAndAfter& got) {
            listenerOrSearch.AddOnFoundCallback ([&] (const SSDP::Advertisement& a) {
                if (ours (a)) {
                    got.fBefore.Set ();
                }
            });
            listenerOrSearch.AddOnFoundCallback ([&] (const SSDP::Advertisement& a) {
                if (ours (a)) {
                    Execution::Throw (Execution::Exception<>{"a regression test's callOnFinds, throwing"sv});
                }
            });
            listenerOrSearch.AddOnFoundCallback ([&] (const SSDP::Advertisement& a) {
                if (ours (a)) {
                    got.fAfter.Set ();
                }
            });
        };
        BeforeAndAfter byListener;
        BeforeAndAfter bySearch;
        try {
            SSDP::Client::Listener listener{SSDP::Client::Listener::Options{.fIPVersion = IPVersionSupport::eIPV4Only}};
            addCallbacks (listener, byListener);
            listener.Start (); // before the server, so it hears its very first NOTIFYs
            SSDP::Server::BasicServer server{d, dd, SSDP::Server::LocationFillingInHost (location),
                                             SSDP::Server::BasicServer::Options{.fIPVersion = IPVersionSupport::eIPV4Only}};
            SSDP::Client::Search      search{SSDP::Client::Search::Options{.fIPVersion = IPVersionSupport::eIPV4Only}};
            addCallbacks (search, bySearch);
            search.Start (deviceType);
            const Time::TimePointSeconds giveUpAt = Time::GetTickCount () + 10s;
            if (byListener.fBefore.WaitUntilQuietly (giveUpAt) != Execution::WaitableEvent::WaitStatus::eTriggered or
                bySearch.fBefore.WaitUntilQuietly (giveUpAt) != Execution::WaitableEvent::WaitStatus::eTriggered) {
                Stroika::Frameworks::Test::WarnTestIssue ("SSDP_Loopback_CallbackThrows_ skipped - our own device was not heard and found "
                                                          "within 10 seconds (this environment probably blocks multicast, or UDP 1900)");
                return;
            }
            // the callback after the thrower gets the very advertisement the one before it did (a second allows for a loaded machine)
            EXPECT_TRUE (byListener.fAfter.WaitQuietly (1s) == Execution::WaitableEvent::WaitStatus::eTriggered)
                << "the Listener's callback after a throwing one got nothing";
            EXPECT_TRUE (bySearch.fAfter.WaitQuietly (1s) == Execution::WaitableEvent::WaitStatus::eTriggered)
                << "the Search's callback after a throwing one got nothing";
        }
        catch (...) {
            Stroika::Frameworks::Test::WarnTestIssue (
                "SSDP_Loopback_CallbackThrows_ skipped - could not run an SSDP server, listener and search here: {}"_f(current_exception ())
                    .AsNarrowSDKString ()
                    .c_str ());
        }
    }

    /*
     *  A callOnFinds may destroy its own Listener, or Search ("found it - stop"): the destruction returns at once, and no other
     *  callback of it gets that advertisement. Before Stroika v3.0d26 the destruction waited for its own thread - forever. As in
     *  SSDP_Loopback_Notify_, anything that keeps the exchange from happening is a test issue.
     */
    GTEST_TEST (Frameworks_UPnP, SSDP_Loopback_DestroyedFromCallback_)
    {
        Debug::TraceContextBumper                    ctx{"SSDP_Loopback_DestroyedFromCallback_"};
        Execution::IntervalTimer::Manager::Activator intervalTimerMgrActivator; // required by BasicServer
        using IO::Network::InternetProtocol::IP::IPVersionSupport;
        const URI    location{URI::SchemeType{"http"sv}, URI::Authority{nullopt, uint16_t{49152}}, "/device.xml"sv}; // only advertised
        const String deviceID   = Common::GUID::GenerateNew ().As<String> ();
        const String deviceType = "urn:stroika-regression-test:device:SSDPLoopbackDestroyedFromCallback-{}:1"_f(deviceID);
        Device       d;
        d.fDeviceID = deviceID;
        d.fServer   = SSDP::MakeServerHeaderValue ("StroikaRegressionTest/1.0"sv);
        DeviceDescription dd;
        dd.fDeviceType   = deviceType;
        dd.fFriendlyName = "Stroika regression test device"sv;
        dd.fUDN          = "uuid:" + deviceID;
        // an ssdp:alive (the Listener's) or a search answer (the Search's) for our device
        auto ours = [&] (const SSDP::Advertisement& a) { return a.fTarget == deviceType and a.fAlive != false; };

        // the first callback destroys its owner on finding our device; the second notes if it is called after that
        struct Destroying {
            Execution::WaitableEvent fFound;
            Execution::WaitableEvent fDestroyed; // once the destruction returned
            atomic<bool>             fCalledAfter{false};
        };
        auto destroyOnFind = [&] (auto& owner, Destroying& got) {
            owner.load ()->AddOnFoundCallback ([&] (const SSDP::Advertisement& a) {
                if (ours (a)) {
                    if (auto o = owner.exchange (nullptr)) {
                        got.fFound.Set ();
                        delete o;
                        got.fDestroyed.Set ();
                    }
                }
            });
            owner.load ()->AddOnFoundCallback ([&] (const SSDP::Advertisement&) {
                if (got.fDestroyed.PeekIsSet ()) {
                    got.fCalledAfter = true;
                }
            });
        };
        Destroying                      byListener;
        Destroying                      bySearch;
        atomic<SSDP::Client::Listener*> listener{nullptr};
        atomic<SSDP::Client::Search*>   search{nullptr};
        [[maybe_unused]] auto&&         cleanup = Execution::Finally ([&] () noexcept {
            delete listener.exchange (nullptr); // those no callback destroyed
            delete search.exchange (nullptr);
        });
        try {
            listener = new SSDP::Client::Listener{SSDP::Client::Listener::Options{.fIPVersion = IPVersionSupport::eIPV4Only}};
            destroyOnFind (listener, byListener);
            listener.load ()->Start (); // before the server, so it hears its very first NOTIFYs
            SSDP::Server::BasicServer server{d, dd, SSDP::Server::LocationFillingInHost (location),
                                             SSDP::Server::BasicServer::Options{.fIPVersion = IPVersionSupport::eIPV4Only}};
            search = new SSDP::Client::Search{SSDP::Client::Search::Options{.fIPVersion = IPVersionSupport::eIPV4Only}};
            destroyOnFind (search, bySearch);
            search.load ()->Start (deviceType);
            const Time::TimePointSeconds giveUpAt = Time::GetTickCount () + 10s;
            if (byListener.fFound.WaitUntilQuietly (giveUpAt) != Execution::WaitableEvent::WaitStatus::eTriggered or
                bySearch.fFound.WaitUntilQuietly (giveUpAt) != Execution::WaitableEvent::WaitStatus::eTriggered) {
                Stroika::Frameworks::Test::WarnTestIssue (
                    "SSDP_Loopback_DestroyedFromCallback_ skipped - our own device was not heard and "
                    "found within 10 seconds (this environment probably blocks multicast, or UDP 1900)");
                return;
            }
            EXPECT_TRUE (byListener.fDestroyed.WaitQuietly (5s) == Execution::WaitableEvent::WaitStatus::eTriggered)
                << "the Listener's destruction, from its own callback, did not return";
            EXPECT_TRUE (bySearch.fDestroyed.WaitQuietly (5s) == Execution::WaitableEvent::WaitStatus::eTriggered)
                << "the Search's destruction, from its own callback, did not return";
            EXPECT_FALSE (byListener.fCalledAfter) << "the destroyed Listener's other callback got the NOTIFY";
            EXPECT_FALSE (bySearch.fCalledAfter) << "the destroyed Search's other callback got the answer";
        }
        catch (...) {
            Stroika::Frameworks::Test::WarnTestIssue (
                "SSDP_Loopback_DestroyedFromCallback_ skipped - could not run an SSDP server, listener and search here: {}"_f(current_exception ())
                    .AsNarrowSDKString ()
                    .c_str ());
        }
    }

    /*
     *  Adding a callback does not wait for a callOnFinds running on the Listener's, or the Search's, own thread. It did: the
     *  callbacks ran holding the lock AddOnFoundCallback takes - so a callOnFinds waiting for the thread adding one waited
     *  forever. As in SSDP_Loopback_Notify_, anything that keeps the exchange from happening is a test issue.
     */
    GTEST_TEST (Frameworks_UPnP, SSDP_Loopback_AddCallbackWhileOneRuns_)
    {
        Debug::TraceContextBumper                    ctx{"SSDP_Loopback_AddCallbackWhileOneRuns_"};
        Execution::IntervalTimer::Manager::Activator intervalTimerMgrActivator; // required by BasicServer
        using IO::Network::InternetProtocol::IP::IPVersionSupport;
        const URI    location{URI::SchemeType{"http"sv}, URI::Authority{nullopt, uint16_t{49152}}, "/device.xml"sv}; // only advertised
        const String deviceID   = Common::GUID::GenerateNew ().As<String> ();
        const String deviceType = "urn:stroika-regression-test:device:SSDPLoopbackAddCallbackWhileOneRuns-{}:1"_f(deviceID);
        Device       d;
        d.fDeviceID = deviceID;
        d.fServer   = SSDP::MakeServerHeaderValue ("StroikaRegressionTest/1.0"sv);
        DeviceDescription dd;
        dd.fDeviceType   = deviceType;
        dd.fFriendlyName = "Stroika regression test device"sv;
        dd.fUDN          = "uuid:" + deviceID;
        // an ssdp:alive (the Listener's) or a search answer (the Search's) for our device
        auto ours = [&] (const SSDP::Advertisement& a) { return a.fTarget == deviceType and a.fAlive != false; };

        // a callback that, given its first advertisement of ours, says so - then waits, up to 5 seconds, to be let go
        struct Waiting {
            atomic<bool>             fStarted{false};
            Execution::WaitableEvent fRunning;
            Execution::WaitableEvent fLetGo;
        };
        auto addWaitingCallback = [&] (auto& listenerOrSearch, Waiting& w) {
            listenerOrSearch.AddOnFoundCallback ([&] (const SSDP::Advertisement& a) {
                if (ours (a) and not w.fStarted.exchange (true)) {
                    w.fRunning.Set ();
                    w.fLetGo.WaitQuietly (5s);
                }
            });
        };
        // how long adding a callback takes, with w's running - then lets w's go
        auto secondsToAdd = [] (auto& listenerOrSearch, Waiting& w) {
            Time::TimePointSeconds start = Time::GetTickCount ();
            listenerOrSearch.AddOnFoundCallback ([] ([[maybe_unused]] const SSDP::Advertisement& a) {});
            Time::DurationSeconds took = Time::GetTickCount () - start;
            w.fLetGo.Set ();
            return took.count ();
        };
        auto notRunning = [] () {
            Stroika::Frameworks::Test::WarnTestIssue (
                "SSDP_Loopback_AddCallbackWhileOneRuns_ skipped - our own device was not heard "
                "or found within 10 seconds (this environment probably blocks multicast, or UDP 1900)");
        };
        // one at a time - each callback's 5 seconds run from its own start
        Waiting inListener;
        Waiting inSearch;
        try {
            SSDP::Client::Listener listener{SSDP::Client::Listener::Options{.fIPVersion = IPVersionSupport::eIPV4Only}};
            addWaitingCallback (listener, inListener);
            listener.Start (); // before the server, so it hears its very first NOTIFYs
            SSDP::Server::BasicServer server{d, dd, SSDP::Server::LocationFillingInHost (location),
                                             SSDP::Server::BasicServer::Options{.fIPVersion = IPVersionSupport::eIPV4Only}};
            if (inListener.fRunning.WaitQuietly (10s) != Execution::WaitableEvent::WaitStatus::eTriggered) {
                notRunning ();
                return;
            }
            EXPECT_LT (secondsToAdd (listener, inListener), 1.0) << "adding a callback to a Listener waited for a running one";

            SSDP::Client::Search search{SSDP::Client::Search::Options{.fIPVersion = IPVersionSupport::eIPV4Only}};
            addWaitingCallback (search, inSearch);
            search.Start (deviceType);
            if (inSearch.fRunning.WaitQuietly (10s) != Execution::WaitableEvent::WaitStatus::eTriggered) {
                notRunning ();
                return;
            }
            EXPECT_LT (secondsToAdd (search, inSearch), 1.0) << "adding a callback to a Search waited for a running one";
        }
        catch (...) {
            Stroika::Frameworks::Test::WarnTestIssue (
                "SSDP_Loopback_AddCallbackWhileOneRuns_ skipped - could not run an SSDP server, listener and search here: {}"_f(current_exception ())
                    .AsNarrowSDKString ()
                    .c_str ());
        }
    }

    /*
     *  A Listener that can listen on no interface (none its Options::fInterfaces accepts, or no network yet) is still made: it
     *  just hears nothing until there is one.
     */
    GTEST_TEST (Frameworks_UPnP, SSDP_Listener_NoInterface_)
    {
        Debug::TraceContextBumper ctx{"SSDP_Listener_NoInterface_"};
        SSDP::Client::Listener    listener{
            SSDP::Client::Listener::Options{.fInterfaces = [] ([[maybe_unused]] const Interface& i) { return false; }}};
        EXPECT_TRUE (listener.GetNetworkInterfaces ().empty ());
    }

    /*
     *  Joining the SSDP group again, on interfaces a socket has joined it on already, counts as joined - so when a network
     *  appears, the sockets already listening join it there too, keeping all else (before Stroika v3.0d25 a re-join failed - "already
     *  a member" - so new sockets were made instead, and what waited in the old ones was lost).
     */
    GTEST_TEST (Frameworks_UPnP, SSDP_JoinAgain_)
    {
        Debug::TraceContextBumper                                              ctx{"SSDP_JoinAgain_"};
        Containers::Sequence<pair<ConnectionlessSocket::Ptr, InternetAddress>> toJoin; // a socket for each SSDP group this host can have
        for (const SocketAddress& group : {SSDP::V4::kSocketAddress, SSDP::V6::kSocketAddress}) {
            try {
                bool                      v4 = group.GetAddressFamily () == SocketAddress::INET;
                ConnectionlessSocket::Ptr s  = ConnectionlessSocket::New (group.GetAddressFamily (), Socket::DGRAM);
                s.Bind (SocketAddress{v4 ? V4::kAddrAny : V6::kAddrAny, group.GetPort ()},
                        ConnectionlessSocket::BindFlags{.fShareWithCooperatingSockets = true});
                toJoin += make_pair (s, group.GetInternetAddress ());
            }
            catch (...) {
                DbgTrace ("SSDP_JoinAgain_: no socket for {} here: {}"_f, group, current_exception ());
            }
        }
        if (toJoin.empty ()) {
            Stroika::Frameworks::Test::WarnTestIssue ("SSDP_JoinAgain_ skipped - could not bind SSDP's sockets here");
            return;
        }
        auto ids = [] (const InterfacesByID& interfaces) {
            Containers::Set<String> result;
            for (const Interface& i : interfaces) {
                result += i.fInterfaceID;
            }
            return result;
        };
        InterfacesByID          first  = SSDP::Private_::UpdateMemberships (toJoin, SSDP::DefaultInterfaceFilter, InterfacesByID{});
        Containers::Set<String> joined = ids (first);
        if (joined.empty ()) {
            Stroika::Frameworks::Test::WarnTestIssue ("SSDP_JoinAgain_ skipped - no network interface to join SSDP's group on");
            return;
        }
        EXPECT_EQ (ids (SSDP::Private_::UpdateMemberships (toJoin, SSDP::DefaultInterfaceFilter, first)), joined)
            << "joined again (none gone, so none left), not counted as joined";
    }

    /*
     *  A Listener or Search moved from can still be destroyed: before Stroika v3.0d25 its destructor stopped the rep it had given
     *  up - a null one - and crashed.
     */
    GTEST_TEST (Frameworks_UPnP, SSDP_Client_MovedFrom_)
    {
        Debug::TraceContextBumper ctx{"SSDP_Client_MovedFrom_"};
        using IO::Network::InternetProtocol::IP::IPVersionSupport;
        try {
            {
                SSDP::Client::Listener movedFrom{SSDP::Client::Listener::Options{.fIPVersion = IPVersionSupport::eIPV4Only}};
                SSDP::Client::Listener movedTo{move (movedFrom)};
            }
            {
                SSDP::Client::Search movedFrom{SSDP::Client::Search::Options{.fIPVersion = IPVersionSupport::eIPV4Only}};
                SSDP::Client::Search movedTo{move (movedFrom)};
            }
        }
        catch (...) {
            Stroika::Frameworks::Test::WarnTestIssue (
                "SSDP_Client_MovedFrom_ skipped - could not make an SSDP listener and search here: {}"_f(current_exception ())
                    .AsNarrowSDKString ()
                    .c_str ());
        }
    }

    /*
     *  Following network changes costs no thread per SSDP object while the network stays as it is: they share LinkMonitor's
     *  (on POSIX - on Windows an OS registration, so not even that), and each has a thread of its own only while a burst of
     *  changes settles.
     */
    GTEST_TEST (Frameworks_UPnP, SSDP_FollowNetworkChanges_Threads_)
    {
        Debug::TraceContextBumper ctx{"SSDP_FollowNetworkChanges_Threads_"};
#if qStroika_Foundation_Execution_Thread_SupportThreadStatistics
        namespace Thread = Execution::Thread;
        const Containers::Set<Thread::IDType> before{Thread::GetStatistics ().fRunningThreads};
        auto                                  newThreads = [&] () {
            return Thread::GetStatistics ().fRunningThreads.Where ([&] (Thread::IDType id) { return not before.Contains (id); }).size ();
        };
        {
            // a Search and a Listener, as a control point has - not started, so with no threads of their own to search or listen
            SSDP::Client::Search   search{SSDP::Client::Search::Options{.fFollowNetworkChanges = true}};
            SSDP::Client::Listener listener{SSDP::Client::Listener::Options{.fFollowNetworkChanges = true}};
            EXPECT_LE (newThreads (), 1u) << "they share LinkMonitor's thread";
        }
        for (Time::TimePointSeconds giveUpAt = Time::GetTickCount () + 5s; newThreads () != 0 and Time::GetTickCount () < giveUpAt;) {
            Execution::Sleep (10ms);
        }
        EXPECT_EQ (newThreads (), 0u) << "and leave none behind";
#endif
    }

    /*
     *  A CachingListener keeps each advertisement - a USN at a LOCATION - from its ssdp:alive until its max-age runs out, or an
     *  ssdp:byebye withdraws its device (one, for any of the device's advertisements, withdraws them all); and tells its
     *  callbacks of each change, once. Told by NOTIFYs this test sends itself, each twice - so each arrives more than once, as a
     *  device's do - and out of the one interface it listens on: on a machine with two on one network, one sent out of either
     *  comes in on the other too, by Wi-Fi perhaps, late enough to come after the next. As in SSDP_Loopback_Notify_, anything
     *  that keeps the exchange from happening is a test issue.
     */
    GTEST_TEST (Frameworks_UPnP, SSDP_CachingListener_)
    {
        Debug::TraceContextBumper                    ctx{"SSDP_CachingListener_"};
        Execution::IntervalTimer::Manager::Activator intervalTimerMgrActivator; // required by CachingListener
        using IO::Network::InternetProtocol::IP::IPVersionSupport;
        using SSDP::Client::CachingListener;
        const String deviceID   = Common::GUID::GenerateNew ().As<String> ();
        const String rootUSN    = "uuid:{}::upnp:rootdevice"_f(deviceID);
        const String deviceUSN  = "uuid:{}"_f(deviceID);
        const String service    = "urn:schemas-upnp-org:service:SwitchPower:1"sv;
        const String serviceUSN = "uuid:{}::{}"_f(deviceID, service);
        const URI    location1  = URI::Parse ("http://127.0.0.1:49152/a.xml"sv); // only advertised
        const URI    location2  = URI::Parse ("http://127.0.0.1:49153/b.xml"sv);
        auto         alive      = [] (const String& target, const String& usn, const URI& location, Time::Duration maxAge) {
            SSDP::Advertisement a;
            a.fAlive    = true;
            a.fUSN      = usn;
            a.fLocation = location;
            a.fServer   = SSDP::MakeServerHeaderValue ("StroikaRegressionTest/1.0"sv);
            a.fTarget   = target;
            a.fMaxAge   = maxAge;
            return a;
        };
        auto byebye = [] (const String& target, const String& usn) {
            SSDP::Advertisement a;
            a.fAlive  = false;
            a.fUSN    = usn;
            a.fTarget = target;
            return a;
        };
        Execution::Synchronized<Containers::Sequence<SSDP::Advertisement>> told; // ours - Synchronized: the callback runs on its own thread

        auto waitForChanges = [&] (size_t n) {
            for (Time::TimePointSeconds giveUpAt = Time::GetTickCount () + 10s; told.load ().size () < n and Time::GetTickCount () < giveUpAt;) {
                Execution::Sleep (50ms);
            }
            return told.load ().size () >= n;
        };
        optional<Interface> via = AnSSDPInterface_ ();
        if (not via) {
            Stroika::Frameworks::Test::WarnTestIssue ("SSDP_CachingListener_ skipped - no network interface with an IPv4 address");
            return;
        }
        const SSDP::InterfaceFilter onlyVia = [id = via->fInterfaceID] (const Interface& i) { return i.fInterfaceID == id; };
        try {
            CachingListener cache{[&] (const SSDP::Advertisement& a) {
                                      if (a.fUSN.Contains (deviceID)) {
                                          told.rwget ()->Append (a);
                                      }
                                  },
                                  CachingListener::Options{.fListenerOptions = {.fIPVersion = IPVersionSupport::eIPV4Only, .fInterfaces = onlyVia},
                                                           .fSearchFor = nullopt},
                                  CachingListener::eAutoStart};
            auto            cached = [&] () {
                return Containers::Sequence<SSDP::Advertisement>{
                    cache.GetAdvertisements ().Where ([&] (const SSDP::Advertisement& a) { return a.fUSN.Contains (deviceID); })};
            };
            ConnectionlessSocket::Ptr sender = ConnectionlessSocket::New (SocketAddress::INET, Socket::DGRAM);
            sender.SetMulticastLoopMode (true); // so this process hears it
            sender.SetMulticastInterface (*via);
            auto notify = [&] (const SSDP::Advertisement& a) {
                Memory::BLOB packet = SSDP::Serialize ("NOTIFY * HTTP/1.1"sv, SSDP::SearchOrNotify::Notify, a, SSDP::V4::kSocketAddress);
                for (int i = 0; i < 2; ++i) {
                    sender.SendTo (packet, SSDP::V4::kSocketAddress);
                }
            };
            notify (alive ("upnp:rootdevice"sv, rootUSN, location1, 60s));
            if (not waitForChanges (1)) {
                Stroika::Frameworks::Test::WarnTestIssue ("SSDP_CachingListener_ skipped - our own NOTIFY was not heard within 10 seconds "
                                                          "(this environment probably blocks multicast, or UDP 1900)");
                return;
            }
            // the same USN at another LOCATION: an advertisement of its own
            notify (alive ("upnp:rootdevice"sv, rootUSN, location2, 60s));
            EXPECT_TRUE (waitForChanges (2));
            // heard again: kept longer - not added again - and kept as last heard
            const Time::TimePointSeconds heardAgainAt = Time::GetTickCount ();
            notify (alive ("upnp:rootdevice"sv, rootUSN, location1, 60s));
            Execution::Sleep (500ms);
            EXPECT_EQ (cached ().size (), 2u);
            EXPECT_TRUE (cached ().All ([] (const SSDP::Advertisement& a) { return a.fAlive == true; }));
            EXPECT_TRUE (cached ().Any ([&] (const SSDP::Advertisement& a) {
                return a.fLocation == location1 and a.fReceivedAt >= heardAgainAt;
            })) << Characters::ToString (cached ()).AsNarrowSDKString ();
            // another of the device's advertisements: one of its services
            notify (alive (service, serviceUSN, location1, 60s));
            EXPECT_TRUE (waitForChanges (3));
            // withdrawn: a byebye for one of the device's advertisements withdraws them all, at every LOCATION
            notify (byebye ("upnp:rootdevice"sv, rootUSN));
            EXPECT_TRUE (waitForChanges (6));
            EXPECT_EQ (cached ().size (), 0u);
            // expired: removed when its max-age runs out, with no ssdp:byebye
            const Time::TimePointSeconds sentAt = Time::GetTickCount ();
            notify (alive (deviceUSN, deviceUSN, location1, 1s));
            EXPECT_TRUE (waitForChanges (8));
            EXPECT_GE ((Time::GetTickCount () - sentAt).count (), 1.0);
            EXPECT_EQ (cached ().size (), 0u);
            // and it polls for nothing: each expiry is looked for when it is due - no timer repeats
            EXPECT_FALSE (Execution::IntervalTimer::Manager::sThe.GetAllRegisteredTasks ().Any (
                [] (const Execution::IntervalTimer::RegisteredTask& t) { return t.fFrequency.has_value (); }));
            // one kept as it goes - so a look for what has expired is due then
            notify (alive (deviceUSN, deviceUSN, location2, 60s));
            EXPECT_TRUE (waitForChanges (9));
            Execution::Sleep (500ms); // for anything after it
        }
        catch (...) {
            Stroika::Frameworks::Test::WarnTestIssue (
                "SSDP_CachingListener_ skipped - could not run an SSDP listener here: {}"_f(current_exception ()).AsNarrowSDKString ().c_str ());
            return;
        }
        // gone, it leaves no timer behind - though a look for what has expired was still to come
        EXPECT_EQ (Execution::IntervalTimer::Manager::sThe.GetAllRegisteredTasks ().size (), 0u);
        Containers::Sequence<SSDP::Advertisement> changes = told.load ();
        DbgTrace ("told: {}"_f, changes);
        // each change told once, in order - though each NOTIFY came twice; fAlive says which: added or removed
        ASSERT_EQ (changes.size (), 9u);
        EXPECT_TRUE (changes.All ([] (const SSDP::Advertisement& a) { return a.fReceivedAt.has_value (); }));
        auto is = [] (const SSDP::Advertisement& a, bool alive, const String& usn, const URI& location) {
            return a.fAlive == alive and a.fUSN == usn and a.fLocation == location;
        };
        EXPECT_TRUE (is (changes[0], true, rootUSN, location1));
        EXPECT_TRUE (is (changes[1], true, rootUSN, location2));
        EXPECT_TRUE (is (changes[2], true, serviceUSN, location1));
        // the byebye removes the device's every advertisement, in any order - each told as last heard (a byebye has no LOCATION)
        auto at      = [] (const String& usn, const URI& location) { return "{} at {}"_f(usn, location.As<String> ()); };
        auto removed = [&] (const SSDP::Advertisement& a) { return a.fAlive == false ? at (a.fUSN, a.fLocation) : String{}; };
        EXPECT_TRUE ((Containers::Set<String>{removed (changes[3]), removed (changes[4]), removed (changes[5])} ==
                      Containers::Set<String>{at (rootUSN, location1), at (rootUSN, location2), at (serviceUSN, location1)}));
        EXPECT_TRUE (is (changes[6], true, deviceUSN, location1));
        EXPECT_TRUE (is (changes[7], false, deviceUSN, location1));
        EXPECT_TRUE (is (changes[8], true, deviceUSN, location2));
    }

    /*
     *  A CachingListener's search finds what is there already - our own BasicServer, which announced itself before the
     *  CachingListener existed - and the server's ssdp:byebyes, as it stops, remove all that was found. As in
     *  SSDP_Loopback_Search_, anything that keeps the exchange from happening is a test issue.
     *
     *  It searches for the server's device type, unique to this run, so only our server answers: with ssdp:all, every device on
     *  a busy network answers too, and the search's thread can fall far enough behind that an answer from our server is read
     *  after its byebye - more than the 10 seconds CachingListener ignores such answers for, adding back what that removed
     *  (@see CachingListener, and SSDP_CachingListener_StaleSearchAnswer_).
     */
    /*
     *  A device on several networks can leave one and stay on the others (UPnP Device Architecture 1.1, section 1.2.3): its
     *  ssdp:byebye, sent only on the network it leaves, removes it from a CachingListener only there - so an advertisement heard
     *  on two networks stays until it is withdrawn on both. Sent out of two of this machine's interfaces (its own multicasts
     *  looped back, each arriving on the interface it went out of) - two separate networks, as a probe finds: a NOTIFY sent out of
     *  one of two bridged virtual switches arrives on both. On a machine with fewer, it is skipped.
     */
    GTEST_TEST (Frameworks_UPnP, SSDP_CachingListener_ByebyeOnOneNetwork_)
    {
        Debug::TraceContextBumper                    ctx{"SSDP_CachingListener_ByebyeOnOneNetwork_"};
        Execution::IntervalTimer::Manager::Activator intervalTimerMgrActivator; // required by CachingListener
        using IO::Network::InternetProtocol::IP::IPVersionSupport;
        using SSDP::Client::CachingListener;
        const String        deviceID = Common::GUID::GenerateNew ().As<String> ();
        const String        rootUSN  = "uuid:{}::upnp:rootdevice"_f(deviceID);
        SSDP::Advertisement alive;
        alive.fAlive    = true;
        alive.fUSN      = rootUSN;
        alive.fLocation = URI::Parse ("http://127.0.0.1:49152/c.xml"sv); // only advertised
        alive.fServer   = SSDP::MakeServerHeaderValue ("StroikaRegressionTest/1.0"sv);
        alive.fTarget   = "upnp:rootdevice"sv;
        alive.fMaxAge   = 60s;
        SSDP::Advertisement byebye;
        byebye.fAlive                    = false;
        byebye.fUSN                      = rootUSN;
        byebye.fTarget                   = "upnp:rootdevice"sv;
        ConnectionlessSocket::Ptr sender = ConnectionlessSocket::New (SocketAddress::INET, Socket::DGRAM);
        sender.SetMulticastLoopMode (true); // so this process hears it
        auto notifyOn = [&] (const Interface& i, const SSDP::Advertisement& a) {
            sender.SetMulticastInterface (i);
            sender.SendTo (SSDP::Serialize ("NOTIFY * HTTP/1.1"sv, SSDP::SearchOrNotify::Notify, a, SSDP::V4::kSocketAddress), SSDP::V4::kSocketAddress);
        };
        // two separate networks SSDP talks on, with IPv4: each interface hearing only what is sent out of it - not so two bridged
        // virtual switches, say, where what goes out of one arrives on the other too (one network, to SSDP)
        Containers::Sequence<Interface> separate;
        try {
            const String probeID  = Common::GUID::GenerateNew ().As<String> ();
            auto         probeUSN = [&] (const Interface& i) {
                return "uuid:{}-{}::upnp:rootdevice"_f(probeID, i.fIndex ? i.fIndex->GetNumber () : 0u);
            };
            Execution::Synchronized<Containers::Mapping<String, Containers::Set<String>>> heardOn; // each probe's USN: where it was heard
            SSDP::Client::Listener                                                        probe{[&] (const SSDP::Advertisement& a) {
                                             if (a.fUSN.Contains (probeID) and a.fReceivedOn) {
                                                 auto                    h     = heardOn.rwget ();
                                                 Containers::Set<String> where = h->LookupValue (a.fUSN);
                                                 where += *a.fReceivedOn;
                                                 h->Add (a.fUSN, where);
                                             }
                                                                                                },
                                                                                                SSDP::Client::Listener::Options{.fIPVersion = IPVersionSupport::eIPV4Only}, SSDP::Client::Listener::eAutoStart};
            const Containers::Sequence<Interface> withV4{SystemInterfacesMgr{}.GetAll ().Where ([] (const Interface& i) {
                return SSDP::DefaultInterfaceFilter (i) and i.fBindings.fAddresses.Any ([] (const InternetAddress& ia) {
                    return ia.GetAddressFamily () == InternetAddress::AddressFamily::V4;
                });
            })};
            for (const Interface& i : withV4) {
                SSDP::Advertisement a = alive;
                a.fUSN                = probeUSN (i);
                notifyOn (i, a);
            }
            Execution::Sleep (1s);
            for (const Interface& i : withV4) {
                if (heardOn.cget ()->LookupValue (probeUSN (i)) == Containers::Set<String>{i.fInterfaceID}) {
                    separate += i;
                }
            }
        }
        catch (...) {
            Stroika::Frameworks::Test::WarnTestIssue (
                "SSDP_CachingListener_ByebyeOnOneNetwork_ skipped - could not run an SSDP listener here: {}"_f(current_exception ())
                    .AsNarrowSDKString ()
                    .c_str ());
            return;
        }
        if (separate.size () < 2) {
            GTEST_SKIP () << "it needs two separate networks SSDP talks on, with IPv4";
        }
        const Interface                                                    on1 = separate[0];
        const Interface                                                    on2 = separate[1];
        Execution::Synchronized<Containers::Sequence<SSDP::Advertisement>> told; // ours - Synchronized: the callback runs on its own thread

        auto toldSize  = [&] () { return told.load ().size (); };
        auto waitUntil = [] (const function<bool ()>& done) {
            for (Time::TimePointSeconds giveUpAt = Time::GetTickCount () + 10s; not done () and Time::GetTickCount () < giveUpAt;) {
                Execution::Sleep (50ms);
            }
            return done ();
        };
        try {
            CachingListener cache{[&] (const SSDP::Advertisement& a) {
                                      if (a.fUSN.Contains (deviceID)) {
                                          told.rwget ()->Append (a);
                                      }
                                  },
                                  CachingListener::Options{.fListenerOptions = {.fIPVersion = IPVersionSupport::eIPV4Only}, .fSearchFor = nullopt},
                                  CachingListener::eAutoStart};
            auto            cached = [&] () {
                return cache.GetAdvertisements ().Where ([&] (const SSDP::Advertisement& a) { return a.fUSN.Contains (deviceID); }).size ();
            };
            // heard on both networks
            notifyOn (on1, alive);
            notifyOn (on2, alive);
            if (not waitUntil ([&] () { return toldSize () >= 1; })) {
                Stroika::Frameworks::Test::WarnTestIssue ("SSDP_CachingListener_ByebyeOnOneNetwork_ skipped - our own NOTIFY was not heard "
                                                          "within 10 seconds (this environment probably blocks multicast, or UDP 1900)");
                return;
            }
            Execution::Sleep (500ms); // for both
            // withdrawn on one: still in force on the other
            notifyOn (on1, byebye);
            Execution::Sleep (1s);
            EXPECT_EQ (cached (), 1u) << "withdrawn on " << on1.fInterfaceID.AsNarrowSDKString () << ", but not on "
                                      << on2.fInterfaceID.AsNarrowSDKString ();
            EXPECT_EQ (toldSize (), 1u);
            // withdrawn on both: gone
            notifyOn (on2, byebye);
            EXPECT_TRUE (waitUntil ([&] () { return toldSize () >= 2; }));
            EXPECT_EQ (cached (), 0u);
            Execution::Sleep (500ms); // for anything after it
        }
        catch (...) {
            Stroika::Frameworks::Test::WarnTestIssue (
                "SSDP_CachingListener_ByebyeOnOneNetwork_ skipped - could not run an SSDP listener here: {}"_f(current_exception ())
                    .AsNarrowSDKString ()
                    .c_str ());
            return;
        }
        Containers::Sequence<SSDP::Advertisement> changes = told.load ();
        DbgTrace ("told: {}"_f, changes);
        // added once, removed once - each saying where it was (last) heard
        ASSERT_EQ (changes.size (), 2u);
        EXPECT_EQ (changes[0].fAlive, true);
        EXPECT_EQ (changes[1].fAlive, false);
        for (const SSDP::Advertisement& a : changes) {
            EXPECT_TRUE (a.fReceivedOn == on1.fInterfaceID or a.fReceivedOn == on2.fInterfaceID) << Characters::ToString (a).AsNarrowSDKString ();
        }
    }

    GTEST_TEST (Frameworks_UPnP, SSDP_CachingListener_Search_)
    {
        Debug::TraceContextBumper                    ctx{"SSDP_CachingListener_Search_"};
        Execution::IntervalTimer::Manager::Activator intervalTimerMgrActivator; // required by BasicServer and CachingListener
        using IO::Network::InternetProtocol::IP::IPVersionSupport;
        using SSDP::Client::CachingListener;
        const URI    location{URI::SchemeType{"http"sv}, URI::Authority{nullopt, uint16_t{49152}}, "/device.xml"sv}; // only advertised
        const String deviceID   = Common::GUID::GenerateNew ().As<String> ();
        const String deviceType = "urn:stroika-regression-test:device:SSDPCachingListener-{}:1"_f(deviceID);
        Device       d;
        d.fDeviceID = deviceID;
        d.fServer   = SSDP::MakeServerHeaderValue ("StroikaRegressionTest/1.0"sv);
        DeviceDescription dd;
        dd.fDeviceType   = deviceType;
        dd.fFriendlyName = "Stroika regression test device"sv;
        dd.fUDN          = "uuid:" + deviceID;
        // a search for its device type finds that one of its advertisements (at each LOCATION)
        const Containers::Set<String>                                      usns{"uuid:{}::{}"_f(deviceID, deviceType)};
        Execution::Synchronized<Containers::Sequence<SSDP::Advertisement>> told; // ours - Synchronized: the callback runs on its own thread
        auto                                                               usnsTold = [&] (bool alive) {
            Containers::Set<String> result;
            for (const SSDP::Advertisement& a : told.load ()) {
                if (a.fAlive == alive) {
                    result += a.fUSN;
                }
            }
            return result;
        };
        auto waitUntil = [] (const function<bool ()>& done) {
            for (Time::TimePointSeconds giveUpAt = Time::GetTickCount () + 10s; not done () and Time::GetTickCount () < giveUpAt;) {
                Execution::Sleep (50ms);
            }
            return done ();
        };
        try {
            optional<SSDP::Server::BasicServer> server;
            server.emplace (d, dd, SSDP::Server::LocationFillingInHost (location),
                            SSDP::Server::BasicServer::Options{.fIPVersion = IPVersionSupport::eIPV4Only});
            // the NOTIFYs it starts with went out before its constructor returned: what the CachingListener has, its search found (the
            // wait is for copies of them that a network relays - an access point, from one of this machine's interfaces to another)
            Execution::Sleep (300ms);
            CachingListener cache{[&] (const SSDP::Advertisement& a) {
                                      if (a.fUSN.Contains (deviceID)) {
                                          told.rwget ()->Append (a);
                                      }
                                  },
                                  CachingListener::Options{.fListenerOptions = {.fIPVersion = IPVersionSupport::eIPV4Only}, .fSearchFor = deviceType},
                                  CachingListener::eAutoStart};
            if (not waitUntil ([&] () { return usnsTold (true).ContainsAll (usns); })) {
                Stroika::Frameworks::Test::WarnTestIssue ("SSDP_CachingListener_Search_ skipped - our own device was not found within 10 "
                                                          "seconds (this environment probably blocks multicast, or UDP 1900)");
                return;
            }
            // another answer (to its second M-SEARCH, 2 seconds in) - which the cache shows as heard again - waiting 3 seconds at most
            auto lastHeard = [&] () {
                optional<Time::TimePointSeconds> result;
                for (const SSDP::Advertisement& a : cache.GetAdvertisements ()) {
                    if (a.fUSN.Contains (deviceID) and a.fReceivedAt) {
                        result = max (result.value_or (*a.fReceivedAt), *a.fReceivedAt);
                    }
                }
                return result;
            };
            const optional<Time::TimePointSeconds> firstHeard = lastHeard ();
            for (Time::TimePointSeconds giveUpAt = Time::GetTickCount () + 3s; lastHeard () == firstHeard and Time::GetTickCount () < giveUpAt;) {
                Execution::Sleep (50ms);
            }
            // it stops: an ssdp:byebye for each advertisement. Answers still waiting then are dropped - its responder stops before its
            // ssdp:byebyes - so no answer crosses them
            server.reset ();
            EXPECT_TRUE (waitUntil ([&] () { return usnsTold (false).ContainsAll (usns); }));
            Execution::Sleep (500ms); // for anything after it
            EXPECT_FALSE (cache.GetAdvertisements ().Any ([&] (const SSDP::Advertisement& a) { return a.fUSN.Contains (deviceID); }));
        }
        catch (...) {
            Stroika::Frameworks::Test::WarnTestIssue (
                "SSDP_CachingListener_Search_ skipped - could not run an SSDP server and CachingListener here: {}"_f(current_exception ())
                    .AsNarrowSDKString ()
                    .c_str ());
            return;
        }
        // each advertisement found - at each LOCATION - added once, then removed once
        Containers::Sequence<SSDP::Advertisement> changes = told.load ();
        DbgTrace ("told: {}"_f, changes);
        std::map<pair<String, URI>, Containers::Sequence<bool>> alives;
        for (const SSDP::Advertisement& a : changes) {
            alives[make_pair (a.fUSN, a.fLocation)].Append (a.fAlive == true);
        }
        for (const auto& [key, alive] : alives) {
            EXPECT_EQ (alive, (Containers::Sequence<bool>{true, false}))
                << key.first.AsNarrowSDKString () << " at " << Characters::ToString (key.second).AsNarrowSDKString ();
        }
    }

    /*
     *  A search answer can arrive after the ssdp:byebye its device sent later - a device waits up to the M-SEARCH's MX to
     *  answer, and the answer comes on the search's socket and thread, the byebye on the listener's - and must not add the
     *  device back (for its max-age). A fake device - a socket on SSDP's port and group - catches the CachingListener's
     *  M-SEARCH, says ssdp:alive then ssdp:byebye, then answers that M-SEARCH. As in SSDP_Loopback_Notify_, anything that keeps
     *  the exchange from happening is a test issue.
     *
     *  All on one network interface: on a machine with two on one LAN (Ethernet and Wi-Fi, say), a NOTIFY sent out of one
     *  reaches the other too, relayed by the access point - at times 100 ms or more later, so after the byebye that followed
     *  it - and a CachingListener holds a device on each network on its own (@see SSDP_CachingListener_ByebyeOnOneNetwork_):
     *  that late copy adds the device back there (@see https://github.com/SophistSolutions/Stroika/issues/1244).
     */
    GTEST_TEST (Frameworks_UPnP, SSDP_CachingListener_StaleSearchAnswer_)
    {
        Debug::TraceContextBumper                    ctx{"SSDP_CachingListener_StaleSearchAnswer_"};
        Execution::IntervalTimer::Manager::Activator intervalTimerMgrActivator; // required by CachingListener
        using IO::Network::InternetProtocol::IP::IPVersionSupport;
        using SSDP::Client::CachingListener;
        const String        deviceID   = Common::GUID::GenerateNew ().As<String> ();
        const String        deviceType = "urn:stroika-regression-test:device:SSDPStaleAnswer-{}:1"_f(deviceID);
        const String        usn        = "uuid:{}::{}"_f(deviceID, deviceType);
        SSDP::Advertisement alive;
        alive.fAlive    = true;
        alive.fUSN      = usn;
        alive.fLocation = URI::Parse ("http://127.0.0.1:49152/d.xml"sv); // only advertised
        alive.fServer   = SSDP::MakeServerHeaderValue ("StroikaRegressionTest/1.0"sv);
        alive.fTarget   = deviceType;
        alive.fMaxAge   = 60s;
        SSDP::Advertisement byebye;
        byebye.fAlive  = false;
        byebye.fUSN    = usn;
        byebye.fTarget = deviceType;
        Execution::Synchronized<Containers::Sequence<SSDP::Advertisement>> told; // ours - Synchronized: the callback runs on its own thread

        auto toldSize  = [&] () { return told.load ().size (); };
        auto waitUntil = [] (const function<bool ()>& done) {
            for (Time::TimePointSeconds giveUpAt = Time::GetTickCount () + 10s; not done () and Time::GetTickCount () < giveUpAt;) {
                Execution::Sleep (50ms);
            }
            return done ();
        };
        try {
            // the one network interface it all happens on: the first SSDP would use, with IPv4
            optional<Interface> on = SystemInterfacesMgr{}.GetAll ().First ([] (const Interface& i) {
                return SSDP::DefaultInterfaceFilter (i) and i.fBindings.fAddresses.Any ([] (const InternetAddress& ia) {
                    return ia.GetAddressFamily () == InternetAddress::AddressFamily::V4;
                });
            });
            if (not on) {
                Stroika::Frameworks::Test::WarnTestIssue (
                    "SSDP_CachingListener_StaleSearchAnswer_ skipped - no network interface to join SSDP's group on");
                return;
            }
            const SSDP::InterfaceFilter onlyOn = [id = on->fInterfaceID] (const Interface& i) { return i.fInterfaceID == id; };
            ConnectionlessSocket::Ptr   device = ConnectionlessSocket::New (SocketAddress::INET, Socket::DGRAM);
            device.Bind (SocketAddress{V4::kAddrAny, SSDP::V4::kSocketAddress.GetPort ()},
                         ConnectionlessSocket::BindFlags{.fShareWithCooperatingSockets = true});
            device.SetMulticastLoopMode (true); // so this process hears its NOTIFYs
            device.SetMulticastInterface (*on); // and they go out where the CachingListener listens
            if (SSDP::Private_::UpdateMemberships (Containers::Sequence<pair<ConnectionlessSocket::Ptr, InternetAddress>>{make_pair (
                                                       device, SSDP::V4::kSocketAddress.GetInternetAddress ())},
                                                   onlyOn, InterfacesByID{})
                    .empty ()) {
                Stroika::Frameworks::Test::WarnTestIssue ("SSDP_CachingListener_StaleSearchAnswer_ skipped - could not join SSDP's group on {}"_f(on->fInterfaceID)
                                                              .AsNarrowSDKString ()
                                                              .c_str ());
                return;
            }
            CachingListener cache{[&] (const SSDP::Advertisement& a) {
                                      if (a.fUSN.Contains (deviceID)) {
                                          told.rwget ()->Append (a);
                                      }
                                  },
                                  CachingListener::Options{.fListenerOptions = {.fIPVersion = IPVersionSupport::eIPV4Only, .fInterfaces = onlyOn},
                                                           .fSearchFor = deviceType},
                                  CachingListener::eAutoStart};
            auto            cached = [&] () {
                return cache.GetAdvertisements ().Where ([&] (const SSDP::Advertisement& a) { return a.fUSN.Contains (deviceID); }).size ();
            };
            // catch its M-SEARCH - not answered yet
            optional<SocketAddress> searcher;
            for (Time::TimePointSeconds giveUpAt = Time::GetTickCount () + 10s;
                 not searcher and not Execution::WaitForIOReady<ConnectionlessSocket::Ptr>{device}.WaitQuietlyUntil (giveUpAt).empty ();) {
                std::byte           buf[8 * 1024];
                SocketAddress       from;
                String              headLine;
                SSDP::Advertisement a;
                SSDP::DeSerialize (Memory::BLOB{device.ReceiveFrom (span{buf}, 0, &from)}, &headLine, &a);
                if (headLine.StartsWith ("M-SEARCH"sv) and a.fTarget == deviceType) {
                    searcher = from;
                }
            }
            if (not searcher) {
                Stroika::Frameworks::Test::WarnTestIssue ("SSDP_CachingListener_StaleSearchAnswer_ skipped - its M-SEARCH was not heard "
                                                          "within 10 seconds (this environment probably blocks multicast, or UDP 1900)");
                return;
            }
            auto notify = [&] (const SSDP::Advertisement& a) {
                device.SendTo (SSDP::Serialize ("NOTIFY * HTTP/1.1"sv, SSDP::SearchOrNotify::Notify, a, SSDP::V4::kSocketAddress), SSDP::V4::kSocketAddress);
            };
            notify (alive);
            if (not waitUntil ([&] () { return toldSize () >= 1; })) {
                Stroika::Frameworks::Test::WarnTestIssue ("SSDP_CachingListener_StaleSearchAnswer_ skipped - our own NOTIFY was not heard "
                                                          "within 10 seconds (this environment probably blocks multicast, or UDP 1900)");
                return;
            }
            notify (byebye);
            EXPECT_TRUE (waitUntil ([&] () { return toldSize () >= 2; })) << "the ssdp:byebye did not remove it";
            // and now the answer to its M-SEARCH, sent before the byebye
            device.SendTo (SSDP::Serialize ("HTTP/1.1 200 OK"sv, SSDP::SearchOrNotify::SearchResponse, alive), *searcher);
            Execution::Sleep (1.5s);
            EXPECT_EQ (toldSize (), 2u) << "added back by a search answer that came after its ssdp:byebye";
            EXPECT_EQ (cached (), 0u);
        }
        catch (...) {
            Stroika::Frameworks::Test::WarnTestIssue (
                "SSDP_CachingListener_StaleSearchAnswer_ skipped - could not run an SSDP listener here: {}"_f(current_exception ())
                    .AsNarrowSDKString ()
                    .c_str ());
            return;
        }
    }

    /*
     *  A device answers a multicast M-SEARCH after a random wait of up to its MX seconds - each answer a wait of its own, so
     *  devices, and a device's several answers, do not all come at once - and ignores one with no MX (UPnP Device Architecture
     *  1.1, section 1.3.3). Told by M-SEARCHes this test sends our own BasicServer itself, out of one interface. As in
     *  SSDP_Loopback_Search_, anything that keeps the exchange from happening is a test issue.
     */
    GTEST_TEST (Frameworks_UPnP, SSDP_Loopback_SearchAnswerWaits_)
    {
        Debug::TraceContextBumper                    ctx{"SSDP_Loopback_SearchAnswerWaits_"};
        Execution::IntervalTimer::Manager::Activator intervalTimerMgrActivator; // required by BasicServer
        using IO::Network::InternetProtocol::IP::IPVersionSupport;
        const URI    location{URI::SchemeType{"http"sv}, URI::Authority{nullopt, uint16_t{49152}}, "/device.xml"sv}; // only advertised
        const String deviceID   = Common::GUID::GenerateNew ().As<String> ();
        const String deviceType = "urn:stroika-regression-test:device:SSDPAnswerWaits-{}:1"_f(deviceID);
        Device       d;
        d.fDeviceID = deviceID;
        d.fServer   = SSDP::MakeServerHeaderValue ("StroikaRegressionTest/1.0"sv);
        DeviceDescription dd;
        dd.fDeviceType          = deviceType;
        dd.fFriendlyName        = "Stroika regression test device"sv;
        dd.fUDN                 = "uuid:" + deviceID;
        optional<Interface> via = AnSSDPInterface_ ();
        if (not via) {
            Stroika::Frameworks::Test::WarnTestIssue (
                "SSDP_Loopback_SearchAnswerWaits_ skipped - no network interface with an IPv4 address");
            return;
        }
        try {
            SSDP::Server::BasicServer server{d, dd, SSDP::Server::LocationFillingInHost (location),
                                             SSDP::Server::BasicServer::Options{.fIPVersion = IPVersionSupport::eIPV4Only}};
            auto search = [] (const ConnectionlessSocket::Ptr& asker, const String& searchTarget, optional<unsigned int> mx) {
                String request = "M-SEARCH * HTTP/1.1\r\nHOST: 239.255.255.250:1900\r\nMAN: \"ssdp:discover\"\r\nST: {}\r\n{}\r\n"_f(
                    searchTarget, mx ? "MX: {}\r\n"_f(*mx) : String{});
                string utf8 = request.AsUTF8<string> ();
                asker.SendTo (as_bytes (span{utf8}), SSDP::V4::kSocketAddress);
            };
            // when each answer from our device came to asker, until until - or until enough have. Every device on the network answers
            // ssdp:all: theirs are skipped unparsed, as parsing each is slow in some builds, and ours would wait behind them
            const string deviceIDText = deviceID.AsASCII ();
            auto         answersUntil = [&] (const ConnectionlessSocket::Ptr& asker, Time::TimePointSeconds until,
                                             size_t enough = numeric_limits<size_t>::max ()) {
                Containers::Sequence<Time::TimePointSeconds> result;
                while (result.size () < enough and not Execution::WaitForIOReady<ConnectionlessSocket::Ptr>{asker}.WaitQuietlyUntil (until).empty ()) {
                    std::byte           buf[8 * 1024];
                    SocketAddress       from;
                    span<std::byte>     got = asker.ReceiveFrom (span{buf}, 0, &from);
                    String              headLine;
                    SSDP::Advertisement a;
                    if (string_view{reinterpret_cast<const char*> (got.data ()), got.size ()}.find (deviceIDText) == string_view::npos) {
                        continue;
                    }
                    SSDP::DeSerialize (Memory::BLOB{got}, &headLine, &a);
                    if (headLine.StartsWith ("HTTP/1.1 200"sv) and a.fUSN.Contains (deviceID)) {
                        result += Time::GetTickCount ();
                    }
                }
                return result;
            };
            // until the server hears us (it joins the multicast group on its own thread): search till it answers
            const ConnectionlessSocket::Ptr firstAsker = NewSearchSocket_ (*via);
            bool                            answered   = false;
            for (Time::TimePointSeconds giveUpAt = Time::GetTickCount () + 10s; not answered and Time::GetTickCount () < giveUpAt;) {
                search (firstAsker, deviceType, 1);
                answered = not answersUntil (firstAsker, Time::GetTickCount () + 0.5s, 1).empty ();
            }
            if (not answered) {
                Stroika::Frameworks::Test::WarnTestIssue (
                    "SSDP_Loopback_SearchAnswerWaits_ skipped - our own device did not answer within 10 "
                    "seconds (this environment probably blocks multicast, or UDP 1900)");
                return;
            }
            // no MX: ignored - so nothing comes to noMXAsker, in all the time the answers to the searches below take
            const ConnectionlessSocket::Ptr noMXAsker = NewSearchSocket_ (*via);
            search (noMXAsker, deviceType, nullopt);
            // MX 1: each answer - one for each of its advertisements (3), searched for ssdp:all - after a random wait of up to a second
            const ConnectionlessSocket::Ptr asker  = NewSearchSocket_ (*via);
            const Time::TimePointSeconds    sentAt = Time::GetTickCount ();
            for (int i = 0; i < 3; ++i) {
                search (asker, SSDP::kTarget_SSDPAll, 1);
            }
            Containers::Sequence<Time::TimePointSeconds> came = answersUntil (asker, sentAt + 3s);
            EXPECT_GE (came.size (), 3u * 3u); // (more if the OS hands the server a search more than once)
            if (came.empty ()) {
                return;
            }
            DbgTrace ("{} answers, {} to {} seconds after"_f, came.size (), (came.MinValue () - sentAt).count (),
                      (came.MaxValue () - sentAt).count ());
            EXPECT_GE ((came.MaxValue () - came.MinValue ()).count (), 0.1) << "all at once";
            EXPECT_LE ((came.MaxValue () - sentAt).count (), 2.5)
                << "longer than the MX (1 second) after, even allowing for slow processing";
            EXPECT_TRUE (answersUntil (noMXAsker, Time::GetTickCount ()).empty ()) << "answered a multicast M-SEARCH with no MX";
        }
        catch (...) {
            Stroika::Frameworks::Test::WarnTestIssue ("SSDP_Loopback_SearchAnswerWaits_ skipped - could not run an SSDP server here: {}"_f(current_exception ())
                                                          .AsNarrowSDKString ()
                                                          .c_str ());
        }
    }

    /*
     *  An M-SEARCH sent to this machine's own address - unicast - is answered at once, needing no MX (UPnP Device Architecture
     *  1.1, section 1.3.2), with the address it was sent to in the LOCATION: as the packet itself says, even if its HOST header
     *  names the multicast group, as some control points send (from which alone it was taken for multicast, and, with no MX,
     *  ignored). Told by M-SEARCHes this test sends our own BasicServer itself. As in SSDP_Loopback_Search_, anything that keeps
     *  the exchange from happening is a test issue.
     *
     *  And where a Listener binds the group's own address (Linux, macOS), with one beside the server - made after it, then
     *  before one - it is answered all the same: of the sockets sharing an address a unicast datagram reaches just one, and
     *  that must never be the Listener's, which drops M-SEARCHes. Unanswered then fails only if the Listener is shown to have
     *  taken it - the same search answered once it is gone; anything else on the machine is a test issue.
     */
    GTEST_TEST (Frameworks_UPnP, SSDP_Loopback_UnicastSearch_)
    {
        Debug::TraceContextBumper                    ctx{"SSDP_Loopback_UnicastSearch_"};
        Execution::IntervalTimer::Manager::Activator intervalTimerMgrActivator; // required by BasicServer
        using IO::Network::InternetProtocol::IP::IPVersionSupport;
        const URI    location{URI::SchemeType{"http"sv}, URI::Authority{nullopt, uint16_t{49152}}, "/device.xml"sv}; // only advertised
        const String deviceID   = Common::GUID::GenerateNew ().As<String> ();
        const String deviceType = "urn:stroika-regression-test:device:SSDPUnicastSearch-{}:1"_f(deviceID);
        Device       d;
        d.fDeviceID = deviceID;
        d.fServer   = SSDP::MakeServerHeaderValue ("StroikaRegressionTest/1.0"sv);
        DeviceDescription dd;
        dd.fDeviceType          = deviceType;
        dd.fFriendlyName        = "Stroika regression test device"sv;
        dd.fUDN                 = "uuid:" + deviceID;
        optional<Interface> via = AnSSDPInterface_ ();
        if (not via) {
            Stroika::Frameworks::Test::WarnTestIssue ("SSDP_Loopback_UnicastSearch_ skipped - no network interface with an IPv4 address");
            return;
        }
        const InternetAddress ours = *via->fBindings.fAddresses.First (
            [] (const InternetAddress& a) { return a.GetAddressFamily () == InternetAddress::AddressFamily::V4; });
        try {
            const SSDP::Server::BasicServer::Options serverOptions{.fIPVersion = IPVersionSupport::eIPV4Only};
            optional<SSDP::Server::BasicServer>      server{in_place, d, dd, SSDP::Server::LocationFillingInHost (location), serverOptions};
            // each question's socket, kept open to the end: an answer sent to a closed one can come back to the server as an error
            Containers::Sequence<ConnectionlessSocket::Ptr> askers;
            auto                                            newAsker = [&] () {
                askers += NewSearchSocket_ (*via);
                return *askers.Last ();
            };
            auto search = [&] (const ConnectionlessSocket::Ptr& asker, const SocketAddress& to, const String& host, optional<unsigned int> mx) {
                String request = "M-SEARCH * HTTP/1.1\r\nHOST: {}\r\nMAN: \"ssdp:discover\"\r\nST: {}\r\n{}\r\n"_f(
                    host, deviceType, mx ? "MX: {}\r\n"_f(*mx) : String{});
                string utf8 = request.AsUTF8<string> ();
                asker.SendTo (as_bytes (span{utf8}), to);
            };
            // our device's first answer to asker, by until - its LOCATION
            auto answerBy = [&] (const ConnectionlessSocket::Ptr& asker, Time::TimePointSeconds until) -> optional<URI> {
                while (not Execution::WaitForIOReady<ConnectionlessSocket::Ptr>{asker}.WaitQuietlyUntil (until).empty ()) {
                    std::byte           buf[8 * 1024];
                    SocketAddress       from;
                    String              headLine;
                    SSDP::Advertisement a;
                    SSDP::DeSerialize (Memory::BLOB{asker.ReceiveFrom (span{buf}, 0, &from)}, &headLine, &a);
                    if (headLine.StartsWith ("HTTP/1.1 200"sv) and a.fUSN.Contains (deviceID)) {
                        return a.fLocation;
                    }
                }
                return nullopt;
            };
            // until the server hears us (it joins the multicast group on its own thread) - a multicast search, answered
            auto heard = [&] () {
                const ConnectionlessSocket::Ptr asker    = newAsker ();
                bool                            answered = false;
                for (Time::TimePointSeconds giveUpAt = Time::GetTickCount () + 10s; not answered and Time::GetTickCount () < giveUpAt;) {
                    search (asker, SSDP::V4::kSocketAddress, "239.255.255.250:1900"sv, 1);
                    answered = answerBy (asker, Time::GetTickCount () + 0.5s).has_value ();
                }
                return answered;
            };
            if (not heard ()) {
                Stroika::Frameworks::Test::WarnTestIssue ("SSDP_Loopback_UnicastSearch_ skipped - our own device did not answer within 10 "
                                                          "seconds (this environment probably blocks multicast, or UDP 1900)");
                return;
            }
            // unicast, its HOST saying so: answered, with the address it was sent to
            const SocketAddress toOurs{ours, SSDP::V4::kSocketAddress.GetPort ()};
            auto                askUnicast = [&] (const String& host) {
                const ConnectionlessSocket::Ptr asker = newAsker ();
                search (asker, toOurs, host, nullopt);
                return answerBy (asker, Time::GetTickCount () + 1.5s);
            };
            optional<URI> answer = askUnicast ("{}:1900"_f(ours));
            if (not answer) {
                // a datagram sent to one address and port goes to just one of the sockets bound there - so to another SSDP stack's,
                // where one holds port 1900 too (Windows' SSDP Discovery service, say)
                Stroika::Frameworks::Test::WarnTestIssue (
                    "SSDP_Loopback_UnicastSearch_ skipped - a unicast M-SEARCH to {} did not reach our server "
                    "(another SSDP stack here holding port 1900?)"_f(toOurs)
                        .AsNarrowSDKString ()
                        .c_str ());
                return;
            }
            EXPECT_EQ (answer->GetAuthority ()->GetHost ()->AsInternetAddress (), ours);
            // unicast, though its HOST names the multicast group: answered all the same
            answer = askUnicast ("239.255.255.250:1900"sv);
            ASSERT_TRUE (answer.has_value ()) << "no answer to a unicast M-SEARCH whose HOST names the multicast group";
            EXPECT_EQ (answer->GetAuthority ()->GetHost ()->AsInternetAddress (), ours);
#if qStroika_Platform_Linux or qStroika_Platform_MacOS
            // with a Listener beside the server - made after it (Linux sends a unicast datagram to the last socket bound there), then
            // before one (macOS, to the first). Here a Listener binds the group's own address, so is never sent one; not on Windows,
            // which refuses a multicast bind (https://github.com/SophistSolutions/Stroika/issues/1220)
            using SSDP::Client::Listener;
            // unanswered beside a Listener is the Listener's doing only if, the Listener gone, the same search is answered - else
            // something else on this machine took it, an SSDP program started since: a test issue, not a failure
            auto answeredBeside = [&] (optional<Listener>& listener, const char* made) {
                auto answered = [&] () { return askUnicast ("{}:1900"_f(ours)).has_value (); };
                if (not answered ()) {
                    listener.reset ();
                    if (answered ()) {
                        ADD_FAILURE () << "a Listener made " << made << " the server took a unicast M-SEARCH";
                    }
                    else {
                        Stroika::Frameworks::Test::WarnTestIssue (
                            "SSDP_Loopback_UnicastSearch_: a unicast M-SEARCH stopped reaching our server (an SSDP program started here?)");
                    }
                }
            };
            optional<Listener> listener{in_place, Listener::Options{.fIPVersion = IPVersionSupport::eIPV4Only}};
            answeredBeside (listener, "after");
            listener.emplace (Listener::Options{.fIPVersion = IPVersionSupport::eIPV4Only});
            server.reset ();
            server.emplace (d, dd, SSDP::Server::LocationFillingInHost (location), serverOptions);
            if (heard ()) {
                answeredBeside (listener, "before");
            }
            else {
                Stroika::Frameworks::Test::WarnTestIssue ("SSDP_Loopback_UnicastSearch_: a server made again heard no multicast search");
            }
#endif
        }
        catch (...) {
            Stroika::Frameworks::Test::WarnTestIssue (
                "SSDP_Loopback_UnicastSearch_ skipped - could not run an SSDP server here: {}"_f(current_exception ()).AsNarrowSDKString ().c_str ());
        }
    }

    /*
     *  A device answers a search for an older version of its device or service type too, as that version - a :2 device answers a
     *  search for :1, with :1 in its ST and USN (UPnP Device Architecture 1.1, sections 1.3.2 and 1.3.3) - but not a search for a
     *  newer version than it has. Told by M-SEARCHes this test sends our own BasicServer itself, out of one interface. As in
     *  SSDP_Loopback_Search_, anything that keeps the exchange from happening is a test issue.
     */
    GTEST_TEST (Frameworks_UPnP, SSDP_Loopback_SearchOlderVersion_)
    {
        Debug::TraceContextBumper                    ctx{"SSDP_Loopback_SearchOlderVersion_"};
        Execution::IntervalTimer::Manager::Activator intervalTimerMgrActivator; // required by BasicServer
        using IO::Network::InternetProtocol::IP::IPVersionSupport;
        const URI    location{URI::SchemeType{"http"sv}, URI::Authority{nullopt, uint16_t{49152}}, "/device.xml"sv}; // only advertised
        const String deviceID = Common::GUID::GenerateNew ().As<String> ();
        // its device and service types, at the given version: the device's is at 2, its service's at 3
        auto deviceType = [&] (int version) -> String {
            return "urn:stroika-regression-test:device:SSDPVersions-{}:{}"_f(deviceID, version);
        };
        auto serviceType = [&] (int version) -> String {
            return "urn:stroika-regression-test:service:SSDPVersions-{}:{}"_f(deviceID, version);
        };
        Device d;
        d.fDeviceID = deviceID;
        d.fServer   = SSDP::MakeServerHeaderValue ("StroikaRegressionTest/1.0"sv);
        DeviceDescription dd;
        dd.fDeviceType   = deviceType (2);
        dd.fFriendlyName = "Stroika regression test device"sv;
        dd.fUDN          = "uuid:" + deviceID;
        dd.fServices     = Containers::Collection<DeviceDescription::Service>{
            DeviceDescription::Service{.fServiceType = serviceType (3), .fServiceID = "urn:stroika-regression-test:serviceId:SSDPVersions"sv}};
        optional<Interface> via = AnSSDPInterface_ ();
        if (not via) {
            Stroika::Frameworks::Test::WarnTestIssue (
                "SSDP_Loopback_SearchOlderVersion_ skipped - no network interface with an IPv4 address");
            return;
        }
        try {
            SSDP::Server::BasicServer server{d, dd, SSDP::Server::LocationFillingInHost (location),
                                             SSDP::Server::BasicServer::Options{.fIPVersion = IPVersionSupport::eIPV4Only}};
            auto                      search = [] (const ConnectionlessSocket::Ptr& asker, const String& searchTarget) {
                string request =
                    "M-SEARCH * HTTP/1.1\r\nHOST: 239.255.255.250:1900\r\nMAN: \"ssdp:discover\"\r\nST: {}\r\nMX: 1\r\n\r\n"_f(searchTarget).AsUTF8<string> ();
                asker.SendTo (as_bytes (span{request}), SSDP::V4::kSocketAddress);
            };
            // the answers from our device to asker until until - or until enough have come
            auto answersUntil = [&] (const ConnectionlessSocket::Ptr& asker, Time::TimePointSeconds until,
                                     size_t enough = numeric_limits<size_t>::max ()) {
                Containers::Sequence<SSDP::Advertisement> result;
                while (result.size () < enough and not Execution::WaitForIOReady<ConnectionlessSocket::Ptr>{asker}.WaitQuietlyUntil (until).empty ()) {
                    std::byte           buf[8 * 1024];
                    SocketAddress       from;
                    String              headLine;
                    SSDP::Advertisement a;
                    SSDP::DeSerialize (Memory::BLOB{asker.ReceiveFrom (span{buf}, 0, &from)}, &headLine, &a);
                    if (headLine.StartsWith ("HTTP/1.1 200"sv) and a.fUSN.Contains (deviceID)) {
                        result += a;
                    }
                }
                return result;
            };
            // until the server hears us (it joins the multicast group on its own thread): search for its own device type till it answers
            const ConnectionlessSocket::Ptr firstAsker = NewSearchSocket_ (*via);
            bool                            answered   = false;
            for (Time::TimePointSeconds giveUpAt = Time::GetTickCount () + 10s; not answered and Time::GetTickCount () < giveUpAt;) {
                search (firstAsker, deviceType (2));
                answered = not answersUntil (firstAsker, Time::GetTickCount () + 0.5s, 1).empty ();
            }
            if (not answered) {
                Stroika::Frameworks::Test::WarnTestIssue (
                    "SSDP_Loopback_SearchOlderVersion_ skipped - our own device did not answer within "
                    "10 seconds (this environment probably blocks multicast, or UDP 1900)");
                return;
            }
            // an older version of each type, and a newer one of the device's than it has - MX 1, so all answered within a second
            const ConnectionlessSocket::Ptr asker = NewSearchSocket_ (*via);
            for (const String& t : {deviceType (1), serviceType (2), deviceType (3)}) {
                search (asker, t);
            }
            Containers::Sequence<SSDP::Advertisement> came = answersUntil (asker, Time::GetTickCount () + 2.5s); // (allowing for slow processing)
            for (const SSDP::Advertisement& a : came) {
                DbgTrace ("answer: {}"_f, a);
                EXPECT_EQ (a.fUSN, "uuid:{}::{}"_f(deviceID, a.fTarget)) << "its USN names the type at the version its ST does";
            }
            auto answeredAs = [&] (const String& t) { return came.Any ([&] (const SSDP::Advertisement& a) { return a.fTarget == t; }); };
            EXPECT_TRUE (answeredAs (deviceType (1))) << "no answer to a search for an older version of its device type";
            EXPECT_TRUE (answeredAs (serviceType (2))) << "no answer to a search for an older version of its service type";
            EXPECT_FALSE (answeredAs (deviceType (3))) << "answered a search for a newer version of its device type than it has";
        }
        catch (...) {
            Stroika::Frameworks::Test::WarnTestIssue (
                "SSDP_Loopback_SearchOlderVersion_ skipped - could not run an SSDP server here: {}"_f(current_exception ())
                    .AsNarrowSDKString ()
                    .c_str ());
        }
    }

    /*
     *  A PeriodicNotifier waits a random 0 to 100 ms before its first NOTIFYs, so devices starting together - after a power cut,
     *  say - do not all announce at once (UPnP Device Architecture 1.1, section 1.2.2). Seen as how long each of several is heard
     *  after its construction began: not all the same. As in SSDP_Loopback_Notify_, anything that keeps the exchange from
     *  happening is a test issue.
     */
    GTEST_TEST (Frameworks_UPnP, SSDP_Loopback_NotifyInitialWait_)
    {
        Debug::TraceContextBumper                    ctx{"SSDP_Loopback_NotifyInitialWait_"};
        Execution::IntervalTimer::Manager::Activator intervalTimerMgrActivator; // required by PeriodicNotifier
        using IO::Network::InternetProtocol::IP::IPVersionSupport;
        const URI    location{URI::SchemeType{"http"sv}, URI::Authority{nullopt, uint16_t{49152}}, "/device.xml"sv}; // only advertised
        const String runID      = Common::GUID::GenerateNew ().As<String> ();
        optional<Interface> via = AnSSDPInterface_ ();
        if (not via) {
            Stroika::Frameworks::Test::WarnTestIssue (
                "SSDP_Loopback_NotifyInitialWait_ skipped - no network interface with an IPv4 address");
            return;
        }
        const SSDP::InterfaceFilter onlyVia = [id = via->fInterfaceID] (const Interface& i) { return i.fInterfaceID == id; };
        Execution::Synchronized<Containers::Mapping<String, Time::TimePointSeconds>> firstHeard; // by USN - Synchronized: the listener calls back on its own thread
        Containers::Sequence<Time::DurationSeconds> waits;
        try {
            SSDP::Client::Listener listener{[&] (const SSDP::Advertisement& a) {
                                                if (a.fUSN.Contains (runID) and a.fAlive == true) {
                                                    auto heard = firstHeard.rwget ();
                                                    if (not heard->ContainsKey (a.fUSN)) {
                                                        heard->Add (a.fUSN, Time::GetTickCount ());
                                                    }
                                                }
                                            },
                                            SSDP::Client::Listener::Options{.fIPVersion = IPVersionSupport::eIPV4Only},
                                            SSDP::Client::Listener::eAutoStart};
            for (int i = 0; i < 8; ++i) {
                SSDP::Advertisement a;
                a.fTarget                                = SSDP::kTarget_UPNPRootDevice;
                a.fUSN                                   = "uuid:{}-{}::upnp:rootdevice"_f(runID, i);
                a.fServer                                = SSDP::MakeServerHeaderValue ("StroikaRegressionTest/1.0"sv);
                const Time::TimePointSeconds   startedAt = Time::GetTickCount ();
                SSDP::Server::PeriodicNotifier notifier{
                    Containers::Sequence<SSDP::Advertisement>{a}, SSDP::Server::LocationFillingInHost (location),
                    SSDP::Server::PeriodicNotifier::Options{.fIPVersion = IPVersionSupport::eIPV4Only, .fInterfaces = onlyVia}};
                for (Time::TimePointSeconds giveUpAt = Time::GetTickCount () + 5s;
                     not firstHeard.cget ()->ContainsKey (a.fUSN) and Time::GetTickCount () < giveUpAt;) {
                    Execution::Sleep (10ms);
                }
                optional<Time::TimePointSeconds> heardAt = firstHeard.cget ()->Lookup (a.fUSN);
                if (not heardAt) {
                    Stroika::Frameworks::Test::WarnTestIssue (
                        "SSDP_Loopback_NotifyInitialWait_ skipped - our own NOTIFY was not heard within 5 "
                        "seconds (this environment probably blocks multicast, or UDP 1900)");
                    return;
                }
                waits += *heardAt - startedAt;
            } // each notifier says ssdp:byebye as it goes
        }
        catch (...) {
            Stroika::Frameworks::Test::WarnTestIssue (
                "SSDP_Loopback_NotifyInitialWait_ skipped - could not run an SSDP listener and notifier here: {}"_f(current_exception ())
                    .AsNarrowSDKString ()
                    .c_str ());
            return;
        }
        DbgTrace ("heard after: {}"_f, waits);
        EXPECT_GE ((waits.MaxValue () - waits.MinValue ()).count (), 0.015) << "all heard as soon after construction: no random wait";
        EXPECT_LE (waits.MaxValue ().count (), 1.0);
    }

    /*
     *  A PeriodicNotifier's NOTIFYs repeat after a random pause - between half its fRepeatInterval and all of it - so devices
     *  do not keep announcing together (UPnP Device Architecture 1.1, section 1.2.2: "a randomly-distributed interval"). Seen
     *  over a few seconds, with a short fRepeatInterval: the pauses between its rounds of NOTIFYs are not all the same. As in
     *  SSDP_Loopback_Notify_, anything that keeps the exchange from happening is a test issue.
     */
    GTEST_TEST (Frameworks_UPnP, SSDP_Loopback_NotifyRepeatSpread_)
    {
        Debug::TraceContextBumper                    ctx{"SSDP_Loopback_NotifyRepeatSpread_"};
        Execution::IntervalTimer::Manager::Activator intervalTimerMgrActivator; // required by PeriodicNotifier
        using IO::Network::InternetProtocol::IP::IPVersionSupport;
        constexpr Time::DurationSeconds kRepeatInterval_{0.5};
        const URI    location{URI::SchemeType{"http"sv}, URI::Authority{nullopt, uint16_t{49152}}, "/device.xml"sv}; // only advertised
        const String usn        = "uuid:{}::upnp:rootdevice"_f(Common::GUID::GenerateNew ().As<String> ());
        optional<Interface> via = AnSSDPInterface_ ();
        if (not via) {
            Stroika::Frameworks::Test::WarnTestIssue (
                "SSDP_Loopback_NotifyRepeatSpread_ skipped - no network interface with an IPv4 address");
            return;
        }
        const SSDP::InterfaceFilter onlyVia = [id = via->fInterfaceID] (const Interface& i) { return i.fInterfaceID == id; };
        Execution::Synchronized<Containers::Sequence<Time::TimePointSeconds>> heard; // when each of its NOTIFYs came - Synchronized: the listener calls back on its own thread
        try {
            SSDP::Client::Listener listener{[&] (const SSDP::Advertisement& a) {
                                                if (a.fUSN == usn and a.fAlive == true) {
                                                    heard.rwget ()->Append (Time::GetTickCount ());
                                                }
                                            },
                                            SSDP::Client::Listener::Options{.fIPVersion = IPVersionSupport::eIPV4Only},
                                            SSDP::Client::Listener::eAutoStart};
            SSDP::Advertisement    a;
            a.fTarget = SSDP::kTarget_UPNPRootDevice;
            a.fUSN    = usn;
            a.fServer = SSDP::MakeServerHeaderValue ("StroikaRegressionTest/1.0"sv);
            SSDP::Server::PeriodicNotifier notifier{Containers::Sequence<SSDP::Advertisement>{a}, SSDP::Server::LocationFillingInHost (location),
                                                    SSDP::Server::PeriodicNotifier::Options{.fFrequencyInfo = {.fRepeatInterval = kRepeatInterval_},
                                                                                            .fIPVersion  = IPVersionSupport::eIPV4Only,
                                                                                            .fInterfaces = onlyVia}};
            Execution::Sleep (5s);
        }
        catch (...) {
            Stroika::Frameworks::Test::WarnTestIssue (
                "SSDP_Loopback_NotifyRepeatSpread_ skipped - could not run an SSDP listener and notifier here: {}"_f(current_exception ())
                    .AsNarrowSDKString ()
                    .c_str ());
            return;
        }
        // each round of NOTIFYs is two sets, 100 ms apart - here a NOTIFY each, out of one interface - so a longer gap is a pause.
        // Leaving out the first: it follows the round sent as the notifier starts, which the timer does not time from
        Containers::Sequence<Time::DurationSeconds> pauses;
        optional<Time::TimePointSeconds>            last;
        bool                                        first = true;
        for (Time::TimePointSeconds t : heard.load ()) {
            if (last and t - *last > 0.2s) {
                if (not first) {
                    pauses += t - *last;
                }
                first = false;
            }
            last = t;
        }
        if (pauses.size () < 5) {
            Stroika::Frameworks::Test::WarnTestIssue ("SSDP_Loopback_NotifyRepeatSpread_ skipped - too few of our own NOTIFYs heard (this "
                                                      "environment probably blocks multicast, or UDP 1900)");
            return;
        }
        // and each round starts by listing the network interfaces - slow in some builds - which each pause so includes
        const Time::TimePointSeconds listingStarted = Time::GetTickCount ();
        (void)SystemInterfacesMgr{}.GetAll ();
        const Time::DurationSeconds listing = Time::GetTickCount () - listingStarted;
        DbgTrace ("pauses: {} (listing the interfaces: {})"_f, pauses, listing);
        EXPECT_GE (pauses.MinValue ().count (), kRepeatInterval_.count () / 2 - 0.05) << Characters::ToString (pauses).AsNarrowSDKString ();
        EXPECT_LE (pauses.MaxValue ().count (), kRepeatInterval_.count () + listing.count () + 0.15)
            << Characters::ToString (pauses).AsNarrowSDKString ();
        EXPECT_GE ((pauses.MaxValue () - pauses.MinValue ()).count (), 0.03)
            << "every pause the same: not random - " << Characters::ToString (pauses).AsNarrowSDKString ();
    }
}

namespace {
    // GENA's tests: a device's web server and a subscriber's, each on loopback - so no firewall in the way
    constexpr PortType kGENADevicePort_     = 8087;
    constexpr PortType kGENASubscriberPort_ = 8088;

    // a GENA request - SUBSCRIBE or UNSUBSCRIBE - to the test device's event URL, /event
    IO::Network::Transfer::Response GENARequest_ (const String& method, const Containers::Mapping<String, String>& headers)
    {
        using namespace IO::Network::Transfer;
        Connection::Ptr c = Connection::New ();
        c.SetSchemeAndAuthority (URI{URI::SchemeType{"http"sv}, URI::Authority{URI::Host{V4::kLocalhost}, kGENADevicePort_}});
        Request r;
        r.fMethod               = method;
        r.fAuthorityRelativeURL = URI::ParseRelative ("/event"sv);
        r.fOverrideHeaders      = IO::Network::HTTP::Headers{headers};
        return c.Send (r);
    }
    // a response header, by name - whatever its case
    String GENAHeader_ (const IO::Network::Transfer::Response& r, const String& name)
    {
        return r.GetHeaders ().LookupOne (name).value_or (String{}).Trim ();
    }

    /*
     *  GENA (UPnP Device Architecture 1.1, section 4): a control point SUBSCRIBEs at a service's event URL, and is sent a NOTIFY
     *  with each change of its evented variables - the first (SEQ 0) with all of them, as it is - till it UNSUBSCRIBEs, or its
     *  TIMEOUT runs out unrenewed. And the errors: 400 for a SID with an NT, 412 for an unknown SID, an NT not upnp:event, or no
     *  CALLBACK.
     */
    GTEST_TEST (Frameworks_UPnP, GENA_Publisher_)
    {
        Debug::TraceContextBumper ctx{"GENA_Publisher_"};
#if not qStroika_HasComponent_libcurl and not qStroika_HasComponent_WinHTTP
        GTEST_SKIP () << "no HTTP client built in (neither libcurl nor WinHTTP) - it subscribes, and is notified, through one";
#endif
        using namespace Stroika::Frameworks::WebServer;
        const String    kCallback = "<http://127.0.0.1:{}/callback>"_f(kGENASubscriberPort_);
        atomic<int>     status{0};
        GENA::Publisher events{[&] () { return Containers::Mapping<String, String>{{"Status"sv, "{}"_f(status.load ())}}; }};
        struct Event_ {
            String fSID;
            String fSEQ;
            String fBody;
        };
        Execution::Synchronized<Containers::Sequence<Event_>> heard;
        auto                                                  heardSize = [&] () { return heard.cget ()->size (); };
        auto heardWithSID = [&] (const String& sid) { return heard.load ().Where ([&] (const Event_& e) { return e.fSID == sid; }).size (); };
        auto waitUntil = [] (const function<bool ()>& done) {
            for (Time::TimePointSeconds giveUpAt = Time::GetTickCount () + 10s; not done () and Time::GetTickCount () < giveUpAt;) {
                Execution::Sleep (50ms);
            }
            return done ();
        };
        // only failing to run its web servers here skips it: every other failure is the test's
        optional<ConnectionManager> device;
        optional<ConnectionManager> subscriber;
        try {
            device.emplace (SocketAddress{V4::kLocalhost, kGENADevicePort_},
                            Containers::Sequence<Route>{
                                Route{"SUBSCRIBE|UNSUBSCRIBE"_RegEx, "event"_RegEx, [&] (Message& m) { events.HandleRequest (m); }}});
            subscriber.emplace (SocketAddress{V4::kLocalhost, kGENASubscriberPort_},
                                Containers::Sequence<Route>{Route{
                                    "NOTIFY"_RegEx, "callback"_RegEx, [&] (Message& m) {
                                        heard.rwget ()->Append (Event_{.fSID = m.request ().headers ().LookupOne ("SID"sv).value_or (String{}),
                                                                       .fSEQ = m.request ().headers ().LookupOne ("SEQ"sv).value_or (String{}),
                                                                       .fBody = String::FromUTF8 (m.rwRequest ().GetBody ().As<string> ())});
                                    }}});
        }
        catch (...) {
            Stroika::Frameworks::Test::WarnTestIssue (
                "GENA_Publisher_ skipped - could not run its web servers here: {}"_f(current_exception ()).AsNarrowSDKString ().c_str ());
            return;
        }
        // subscribed: its SID, the TIMEOUT asked, and its first event - SEQ 0, the state as it is
        IO::Network::Transfer::Response r =
            GENARequest_ ("SUBSCRIBE"sv, {{"CALLBACK"sv, kCallback}, {"NT"sv, "upnp:event"sv}, {"TIMEOUT"sv, "Second-300"sv}});
        ASSERT_TRUE (r.GetSucceeded ()) << r.GetStatus ();
        const String sid = GENAHeader_ (r, "SID"sv);
        EXPECT_TRUE (sid.StartsWith ("uuid:"sv)) << sid.AsNarrowSDKString ();
        EXPECT_EQ (GENAHeader_ (r, "TIMEOUT"sv), "Second-300"sv);
        ASSERT_TRUE (waitUntil ([&] () { return heardSize () >= 1; })) << "no first event";
        EXPECT_EQ (heard.cget ()->GetAt (0).fSID, sid);
        EXPECT_EQ (heard.cget ()->GetAt (0).fSEQ, "0"sv);
        EXPECT_TRUE (heard.cget ()->GetAt (0).fBody.Contains ("<Status>0</Status>"sv)) << heard.cget ()->GetAt (0).fBody.AsNarrowSDKString ();
        // a change: SEQ 1
        status = 1;
        events.Notify ({{"Status"sv, "1"sv}});
        ASSERT_TRUE (waitUntil ([&] () { return heardSize () >= 2; })) << "no event for the change";
        EXPECT_EQ (heard.cget ()->GetAt (1).fSEQ, "1"sv);
        EXPECT_TRUE (heard.cget ()->GetAt (1).fBody.Contains ("<Status>1</Status>"sv)) << heard.cget ()->GetAt (1).fBody.AsNarrowSDKString ();
        // renewed: the same SID, the new TIMEOUT
        r = GENARequest_ ("SUBSCRIBE"sv, {{"SID"sv, sid}, {"TIMEOUT"sv, "Second-600"sv}});
        EXPECT_TRUE (r.GetSucceeded ()) << r.GetStatus ();
        EXPECT_EQ (GENAHeader_ (r, "SID"sv), sid);
        EXPECT_EQ (GENAHeader_ (r, "TIMEOUT"sv), "Second-600"sv);
        // refused
        EXPECT_EQ (GENARequest_ ("SUBSCRIBE"sv, {{"SID"sv, sid}, {"NT"sv, "upnp:event"sv}}).GetStatus (), HTTP::StatusCodes::kBadRequest);
        EXPECT_EQ (GENARequest_ ("SUBSCRIBE"sv, {{"SID"sv, "uuid:no-such-subscription"sv}}).GetStatus (), HTTP::StatusCodes::kPreconditionFailed);
        EXPECT_EQ (GENARequest_ ("SUBSCRIBE"sv, {{"CALLBACK"sv, kCallback}, {"NT"sv, "upnp:other"sv}}).GetStatus (), HTTP::StatusCodes::kPreconditionFailed);
        EXPECT_EQ (GENARequest_ ("SUBSCRIBE"sv, {{"NT"sv, "upnp:event"sv}}).GetStatus (), HTTP::StatusCodes::kPreconditionFailed);
        // unsubscribed: no more events (@see below: by the end of the test, one would have come)
        EXPECT_TRUE (GENARequest_ ("UNSUBSCRIBE"sv, {{"SID"sv, sid}}).GetSucceeded ());
        EXPECT_EQ (GENARequest_ ("UNSUBSCRIBE"sv, {{"SID"sv, sid}}).GetStatus (), HTTP::StatusCodes::kPreconditionFailed);
        events.Notify ({{"Status"sv, "0"sv}});
        // a TIMEOUT run out, unrenewed: no more events either
        r = GENARequest_ ("SUBSCRIBE"sv, {{"CALLBACK"sv, kCallback}, {"NT"sv, "upnp:event"sv}, {"TIMEOUT"sv, "Second-1"sv}});
        EXPECT_EQ (GENAHeader_ (r, "TIMEOUT"sv), "Second-1"sv);
        const String sid2 = GENAHeader_ (r, "SID"sv);
        EXPECT_NE (sid2, sid);
        EXPECT_TRUE (waitUntil ([&] () { return heardWithSID (sid2) >= 1; })) << "no first event";
        Execution::Sleep (1.5s);
        events.Notify ({{"Status"sv, "1"sv}});
        Execution::Sleep (1s);
        EXPECT_EQ (heardWithSID (sid2), 1u) << "an event after its TIMEOUT";
        EXPECT_EQ (heardWithSID (sid), 2u) << "an event after UNSUBSCRIBE";
        EXPECT_EQ (heardSize (), 3u);
    }

#if qStroika_Foundation_DataExchange_XML_SupportDOM
    /*
     *  GENA's other side: a Subscriber, its callback URL at this machine's address facing the service (here, loopback), is told
     *  each event in SEQ order - the first with every variable - renews in time (a 2 second TIMEOUT here, so renewed each second:
     *  still told after 3), and is told nothing more once stopped, which unsubscribes. Both sides' connections are had from
     *  their Options' fConnectionFactory, each for where its request goes.
     */
    GTEST_TEST (Frameworks_UPnP, GENA_Subscriber_)
    {
        Debug::TraceContextBumper ctx{"GENA_Subscriber_"};
#if not qStroika_HasComponent_libcurl and not qStroika_HasComponent_WinHTTP
        GTEST_SKIP () << "no HTTP client built in (neither libcurl nor WinHTTP) - it subscribes, renews and unsubscribes through one";
#endif
        Execution::IntervalTimer::Manager::Activator intervalTimerMgrActivator; // required by Subscriber, to renew
        using namespace Stroika::Frameworks::WebServer;
        atomic<int> status{0};
        // each connection asked for, and where it goes
        Execution::Synchronized<Containers::Sequence<URI>> publisherConnectedTo;
        Execution::Synchronized<Containers::Sequence<URI>> subscriberConnectedTo;
        auto                                               noting = [] (Execution::Synchronized<Containers::Sequence<URI>>& connectedTo) {
            return [&connectedTo] (const URI& to) {
                connectedTo.rwget ()->Append (to);
                IO::Network::Transfer::Connection::Ptr c = IO::Network::Transfer::Connection::New ();
                c.SetTimeout (30s);
                return c;
            };
        };
        GENA::Publisher events{[&] () { return Containers::Mapping<String, String>{{"Status"sv, "{}"_f(status.load ())}}; },
                               GENA::Publisher::Options{.fConnectionFactory = noting (publisherConnectedTo)}};
        Execution::Synchronized<Containers::Sequence<GENA::Subscriber::Event>> told;
        auto                                                                   toldSize  = [&] () { return told.cget ()->size (); };
        auto                                                                   waitUntil = [] (const function<bool ()>& done) {
            for (Time::TimePointSeconds giveUpAt = Time::GetTickCount () + 10s; not done () and Time::GetTickCount () < giveUpAt;) {
                Execution::Sleep (50ms);
            }
            return done ();
        };
        // only failing to run its web servers here skips it: every other failure is the test's
        const URI eventURL{URI::SchemeType{"http"sv}, URI::Authority{URI::Host{V4::kLocalhost}, kGENADevicePort_}, "/event"sv};
        optional<ConnectionManager> device;
        optional<URI>               callbackURL;
        try {
            device.emplace (SocketAddress{V4::kLocalhost, kGENADevicePort_},
                            Containers::Sequence<Route>{
                                Route{"SUBSCRIBE|UNSUBSCRIBE"_RegEx, "event"_RegEx, [&] (Message& m) { events.HandleRequest (m); }}});
            callbackURL = GENA::Subscriber::MakeCallbackURL (eventURL, kGENASubscriberPort_, "/callback"sv);
            URI::Query forWhom{""sv};
            forWhom.AddField ("for"sv, "a&b"sv);
            callbackURL->SetQuery (forWhom); // the publisher is told the whole URL
        }
        catch (...) {
            Stroika::Frameworks::Test::WarnTestIssue (
                "GENA_Subscriber_ skipped - could not run its web servers here: {}"_f(current_exception ()).AsNarrowSDKString ().c_str ());
            return;
        }
        EXPECT_EQ (callbackURL->GetAuthority ()->GetHost ()->AsInternetAddress (), V4::kLocalhost) << "not the address facing it";
        GENA::Subscriber subscriber{eventURL, *callbackURL, [&] (const GENA::Subscriber::Event& e) { told.rwget ()->Append (e); },
                                    GENA::Subscriber::Options{.fTimeout = 2s, .fConnectionFactory = noting (subscriberConnectedTo)}};
        optional<ConnectionManager> control;
        try {
            control.emplace (
                SocketAddress{V4::kLocalhost, kGENASubscriberPort_},
                Containers::Sequence<Route>{Route{"NOTIFY"_RegEx, "callback"_RegEx, [&] (Message& m) { subscriber.HandleNotify (m); }}});
        }
        catch (...) {
            Stroika::Frameworks::Test::WarnTestIssue (
                "GENA_Subscriber_ skipped - could not run its web servers here: {}"_f(current_exception ()).AsNarrowSDKString ().c_str ());
            return;
        }
        subscriber.Start ();
        EXPECT_TRUE (subscriber.GetSID () and subscriber.GetSID ()->StartsWith ("uuid:"sv));
        ASSERT_TRUE (waitUntil ([&] () { return toldSize () >= 1; })) << "no first event";
        EXPECT_EQ (told.cget ()->GetAt (0).fSEQ, 0u);
        EXPECT_EQ (told.cget ()->GetAt (0).fVariables.LookupValue ("Status"sv), "0"sv);
        status = 1;
        events.Notify ({{"Status"sv, "1"sv}});
        ASSERT_TRUE (waitUntil ([&] () { return toldSize () >= 2; })) << "no event for the change";
        EXPECT_EQ (told.cget ()->GetAt (1).fSEQ, 1u);
        EXPECT_EQ (told.cget ()->GetAt (1).fVariables.LookupValue ("Status"sv), "1"sv);
        // past its TIMEOUT: renewed, so still told
        Execution::Sleep (3s);
        events.Notify ({{"Status"sv, "0"sv}});
        EXPECT_TRUE (waitUntil ([&] () { return toldSize () >= 3; })) << "not told after its TIMEOUT: not renewed";
        // stopped: unsubscribed, so told nothing more
        subscriber.Stop ();
        EXPECT_EQ (subscriber.GetSID (), nullopt);
        events.Notify ({{"Status"sv, "1"sv}});
        Execution::Sleep (1s);
        EXPECT_EQ (toldSize (), 3u) << "told after Stop";
        // a connection from the factories for each request: the subscriber's SUBSCRIBE, renewals and UNSUBSCRIBE to the event URL,
        // the publisher's NOTIFYs to the callback URL
        EXPECT_GE (subscriberConnectedTo.cget ()->size (), 3u);
        for (const URI& to : subscriberConnectedTo.load ()) {
            EXPECT_EQ (to, eventURL);
        }
        EXPECT_GE (publisherConnectedTo.cget ()->size (), 3u);
        for (const URI& to : publisherConnectedTo.load ()) {
            EXPECT_EQ (to, *callbackURL);
        }
    }
#endif
}
#endif

int main (int argc, const char* argv[])
{
    Test::Setup (argc, argv);
#if qStroika_HasComponent_googletest
    return RUN_ALL_TESTS ();
#else
    cerr << "[  SKIPPED ] every test - Stroika regression tests require building with google test feature" << endl;
#endif
}
