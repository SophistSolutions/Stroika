/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#include "Stroika/Frameworks/StroikaPreComp.h"

#include "Stroika/Foundation/Characters/ToString.h"
#include "Stroika/Foundation/DataExchange/InternetMediaType.h"
#include "Stroika/Foundation/DataExchange/InternetMediaTypeRegistry.h"
#include "Stroika/Foundation/Debug/TimingTrace.h"
#include "Stroika/Foundation/IO/FileSystem/Common.h"
#include "Stroika/Foundation/IO/FileSystem/FileInputStream.h"
#include "Stroika/Foundation/IO/Network/HTTP/ClientErrorException.h"
#include "Stroika/Foundation/IO/Network/HTTP/Headers.h"
#include "Stroika/Foundation/IO/Network/HTTP/Methods.h"
#include "Stroika/Foundation/Streams/InputStream.h"
#include "Stroika/Foundation/Time/Clock.h"
#include "Stroika/Foundation/Time/DateTime.h"

#include "FileSystemRequestHandler.h"

using std::byte;

using namespace Stroika::Foundation;
using namespace Stroika::Foundation::Characters::Literals;
using namespace Stroika::Foundation::Containers;
using namespace Stroika::Foundation::IO::FileSystem;
using namespace Stroika::Foundation::Execution;
using namespace Stroika::Foundation::Memory;
using namespace Stroika::Foundation::Streams;

using namespace Stroika::Frameworks;
using namespace Stroika::Frameworks::WebServer;

using IO::Network::HTTP::ClientErrorException;
using Time::DateTime;

// Set to 1 to turn on aggressive noisy DbgTrace in this module
#define USE_NOISY_TRACE_IN_THIS_MODULE_ 0

namespace {
    struct FSRouterRep_ final {
        filesystem::path                              fFSRoot_;
        String                                        fURLPrefix2Strip_;
        Sequence<filesystem::path>                    fDefaultIndexFileNames;
        vector<pair<RegularExpression, CacheControl>> fCacheControlSettings;
        optional<filesystem::path>                    fFallbackFile_;

        FSRouterRep_ (const filesystem::path& filesystemRoot, const optional<String>& urlPrefix2Strip, const Sequence<filesystem::path>& defaultIndexFileNames,
                      const optional<Sequence<pair<RegularExpression, CacheControl>>>& cacheControlSettings, const optional<filesystem::path>& fallbackFile)
            : fFSRoot_{filesystem::canonical (filesystemRoot)}
            , fURLPrefix2Strip_{urlPrefix2Strip.value_or ("/"sv)}
            , fDefaultIndexFileNames{defaultIndexFileNames}
            , fFallbackFile_{fallbackFile}
        {
            if (cacheControlSettings) {
                for (const auto& i : *cacheControlSettings) {
                    fCacheControlSettings.push_back (i);
                }
            }
        }
        void HandleMessage (Message& m, bool& handled)
        {
            Debug::TimingTrace ttrc{"FSRouterRep_::HandleMessage", 1ms}; // prelim - gather info on whether worth supporting ETAGs etc - why is this sometimes somewhat slow

            /*
             * @todo rewrite to incrementally copy file from stream, not read all into RAM
             */
            using DataExchange::InternetMediaTypeRegistry;
            if (optional<String> urlHostRelPath = ExtractURLHostRelPath_ (m)) {
                filesystem::path fn{fFSRoot_ / urlHostRelPath->As<filesystem::path> ()};
                String           servedRelPath = *urlHostRelPath; // the path the cache rules match: the served file's
                if (fFallbackFile_ and not filesystem::exists (fn)) {
                    fn            = fFSRoot_ / *fFallbackFile_;
                    servedRelPath = String{fFallbackFile_->generic_u8string ()};
                }

#if USE_NOISY_TRACE_IN_THIS_MODULE_
                Debug::TraceContextBumper ctx{
                    Stroika_Foundation_Debug_OptionalizeTraceArgs ("...FileSystemRequestHandler...HandleMessage", "relURL={}, serving fn={}"_f,
                                                                   m.request ().url ().GetAuthorityRelativeResource (), fn)};
#endif
                try {
                    Response&              response = m.rwResponse ();
                    InputStream::Ptr<byte> in{FileInputStream::New (fn)};
                    if (optional<InternetMediaType> oMediaType = InternetMediaTypeRegistry::sThe.GetAssociatedContentType (fn.extension ())) {
                        response.contentType = *oMediaType;
                        if constexpr (USE_NOISY_TRACE_IN_THIS_MODULE_) {
                            DbgTrace ("content-type: {}"_f, *oMediaType);
                        }
                    }
                    ApplyCacheControl_ (response, servedRelPath);
                    if (ApplyLastModified_ (m, fn)) {
                        handled = true; // 304 Not Modified: the file is not read
                        return;
                    }
                    response.write (in.ReadAll ());
                    handled = true;
                }
                catch (const system_error& e) {
                    if (Execution::IsA (e, errc::no_such_file_or_directory)) {
                        Assert (not handled);
                        handled = false; // Router itself will issue Throw (ClientErrorException{HTTP::StatusCodes::kNotFound});
                    }
                    else {
                        ReThrow ();
                    }
                }
            }
        }
        void ApplyCacheControl_ (Response& r, const String& urlRelPath) const
        {
            for (const auto& i : fCacheControlSettings) {
                if (urlRelPath.Matches (i.first)) {
                    r.rwHeaders ().cacheControl = i.second;
                    break; // just apply first
                }
            }
        }
        /*
         *  Sets Last-Modified to the file's modification time, and returns true if the request is a conditional one that file
         *  satisfies, so the response is 304 Not Modified (set here) and has no body: a GET or HEAD whose If-Modified-Since is not
         *  earlier than that time, compared to the whole second as an HTTP date has no fractions (RFC 9110 section 13.1.3). An
         *  If-None-Match takes precedence - the ETag check, in Connection - and an If-Modified-Since that is not an HTTP date is ignored.
         */
        static bool ApplyLastModified_ (Message& m, const filesystem::path& fn)
        {
            const auto lastModified = chrono::floor<chrono::seconds> (Time::clock_cast<chrono::system_clock> (filesystem::last_write_time (fn)));
            Response& response = m.rwResponse ();
            response.rwHeaders ().Add (String{HTTP::HeaderName::kLastModified}, DateTime{lastModified}.Format (DateTime::kHTTPDateFormat));
            const Request& request = m.request ();
            if (request.headers ().ifNoneMatch () or (request.httpMethod () != HTTP::Methods::kGet and request.httpMethod () != HTTP::Methods::kHead)) {
                return false;
            }
            optional<String> ifModifiedSince = request.headers ().LookupOne (String{HTTP::HeaderName::kIfModifiedSince});
            if (not ifModifiedSince) {
                return false;
            }
            auto since = DateTime::ParseQuietly (*ifModifiedSince, DateTime::kHTTPDateFormat);
            if (not since or lastModified > chrono::floor<chrono::seconds> (since->As<chrono::system_clock::time_point> ())) {
                return false;
            }
            response.status          = HTTP::StatusCodes::kNotModified; // this assignment automatically prevents sending data
            response.autoComputeETag = false;                           // an ETag is the digest of the body, which a 304 never reads
            return true;
        }
        optional<String> ExtractURLHostRelPath_ (const Message& m) const
        {
            const Request& request        = m.request ();
            String         urlHostRelPath = request.url ().Normalize (URI::NormalizationStyle::eAggressive).GetAbsPath<String> ();
            Assert (not urlHostRelPath.Contains ("/../")); // so no escape magic - normalize assures
            if (not fURLPrefix2Strip_.empty ()) {
                if (urlHostRelPath.StartsWith (fURLPrefix2Strip_)) {
                    urlHostRelPath = urlHostRelPath.SubString (fURLPrefix2Strip_.length ());
                    if (urlHostRelPath.StartsWith ("/"sv)) {
                        urlHostRelPath = urlHostRelPath.SubString (1);
                    }
                }
                else {
                    return nullopt;
                }
            }
            if ((urlHostRelPath.empty () or urlHostRelPath.EndsWith ('/')) and not fDefaultIndexFileNames.empty ()) {
                //@todo tmphack - need to try a bunch and look for 'access'
                urlHostRelPath = urlHostRelPath + String{fDefaultIndexFileNames[0]};
            }
            return urlHostRelPath;
        }
    };
}

/*
 ********************************************************************************
 *********************** WebServer::FileSystemRequestHandler ********************
 ********************************************************************************
 */

FileSystemRequestHandler::FileSystemRequestHandler (const filesystem::path& filesystemRoot, const Options& options)
    : RequestHandler{[rep = MakeSharedPtr<FSRouterRep_> (filesystemRoot, options.fURLPrefix2Strip, Memory::NullCoalesce (options.fDefaultIndexFileNames),
                                                         options.fCacheControlSettings, options.fFallbackFile)] (
                         Message& m, const Sequence<String>&, bool& handled) -> void { rep->HandleMessage (m, handled); }}
{
    DbgTrace ("fDefaultIndexFileNames={}"_f, options.fDefaultIndexFileNames);
}
