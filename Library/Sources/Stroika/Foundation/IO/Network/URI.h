/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#ifndef _Stroika_Foundation_IO_Network_URI_h_
#define _Stroika_Foundation_IO_Network_URI_h_ 1

#include "Stroika/Foundation/StroikaPreComp.h"

#include <compare>
#include <string>

#include "Stroika/Foundation/Characters/SensitiveData.h"
#include "Stroika/Foundation/Characters/String.h"
#include "Stroika/Foundation/Common/Common.h"
#include "Stroika/Foundation/Common/Compare.h"
#include "Stroika/Foundation/Containers/Mapping.h"
#include "Stroika/Foundation/Debug/AssertExternallySynchronizedChecker.h"
#include "Stroika/Foundation/IO/Network/InternetAddress.h"
#include "Stroika/Foundation/IO/Network/UniformResourceIdentification.h"

/**
 *  \file
 *
 *  \note Code-Status:  <a href="Code-Status.md#Beta">Beta</a>
 */

namespace Stroika::Foundation::IO::Network {

    using Characters::String;

    /**
     *  \par RFC Reference
     *       \note https://tools.ietf.org/html/rfc3986 - Uniform Resource Identifier (URI): Generic Syntax - 2005
     *             Updates: 1738; Obsoletes 2732, 2396, 1808
     *             (so combines relative and absolute)
     *
     *  A URI is EITHER a URL, or a relative reference to a URL. This definition is VERY MUCH LESS THAN CLEAR,
     *  but the closest I can infer from:
     *      https://tools.ietf.org/html/rfc3986
     *
     *          A URI can be further classified as a locator, a name, or both.  The
     *          term "Uniform Resource Locator" (URL) refers to the subset of URIs
     *          that, in addition to identifying a resource, provide a means of
     *          locating the resource by describing its primary access mechanism
     *          (e.g., its network "location").
     *
     *  From:
     *      https://tools.ietf.org/html/rfc3986#section-3
     *
     *          The generic URI syntax consists of a hierarchical sequence of
     *          components referred to as the scheme, authority, path, query, and
     *          fragment
     *          ...
     *         The following are two example URIs and their component parts:
     *
     *               foo://example.com:8042/over/there?name=ferret#nose
     *               \_/   \______________/\_________/ \_________/ \__/
     *                |           |            |            |        |
     *             scheme     authority       path        query   fragment
     *                |   _____________________|__
     *               / \ /                        \
     *               urn:example:animal:ferret:nose
     *
     *  \note This code does not currently (as of v2.1d23) address https://tools.ietf.org/html/rfc3986#appendix-C - URI delimiting (finding the boundaries of the URI from
     *        surrounding text).
     *
     *  \note   One subtlety with the URI syntax is that:
     *          https://tools.ietf.org/html/rfc3986#section-3.3
     *              If a URI contains an authority component, then the path component
     *              must either be empty or begin with a slash ("/") character
     *          If you look at the syntax/BNF, this makes sense. But logically, it makes no sense. The specification of an authority
     *          then PROHIBITS the specification of a relative path.
     *
     *          But - I don't get to write the specs ;-).
     *
     *          So this class triggers throws if you ever attempt to specify a non-empty path that doesn't start with /
     *          on a URI that has an authority.
     *
     *          This poses some difficulties for code that wants to update BOTH the authority and the path of a URI (which do you do first - tricky).
     *          But its easy enough to avoid by re-constructing the URI from scratch using the URI (individual components) constructor.
     *      
     *  \par Percent-encoding
     *      Percent-encoding is a URI's exchange format: how it is written to be sent to another program, or stored, and what parsing
     *      one takes. So it is what As<> () gives, unless asked for plain text (ePlainText), to show to a person.
     *
     *      A program works with a URI's parts as plain text, and they are percent-encoded for it when the URI is written out. But the
     *      fragment is used in both forms, so a call that gives or takes it says which.
     *
     *      Taking a URI apart:
     *      \code
     *          URI u{"https://example.com/a%20page?name=Joe&tag=a%26b&tag=c#section%202"sv};
     *          u.GetPath ();                       // "/a page"
     *          u.LookupQueryArg ("tag"sv);         // "a&b": the first value of that name
     *          u.GetQuery ()->LookupAll ("tag"sv); // "a&b", "c"
     *          u.GetFragment (URI::ePlainText);    // "section 2"
     *          u.GetFragment (URI::ePCTEncoded);   // "section%202"
     *          u.As<String> ();                    // to send, or to store: "https://example.com/a%20page?name=Joe&tag=a%26b&tag=c#section%202"
     *          u.As<String> (URI::ePlainText);     // to show to a person:  "https://example.com/a page?name=Joe&tag=a%26b&tag=c#section%202"
     *      \endcode
     *
     *      Building the same one:
     *      \code
     *          URI        u{"https://example.com"sv};
     *          URI::Query q{""sv};
     *          q.AddField ("name"sv, "Joe"sv);
     *          q.AddField ("tag"sv, "a&b"sv);
     *          q.AddField ("tag"sv, "c"sv);
     *          u.SetPath ("/a page"sv);
     *          u.SetQuery (q);
     *          u.SetFragment ("section 2"sv, URI::ePlainText);
     *      \endcode
     *
     *      Or by the constructor, which takes the path as plain text, but the query and the fragment as in the URI's text:
     *      \code
     *          URI u{"https"sv, URI::Authority{URI::Host{"example.com"sv}}, "/a page"sv, "name=Joe&tag=a%26b&tag=c"sv, "section%202"sv};
     *      \endcode
     *
     *      Why each is as it is:
     *          o   The exchange format: the path "/what?" is written "/what%3F", as whoever read "/what?" would take its '?' to begin
     *              the query.
     *          o   The path: it is compared with other plain text, like a file's name or a route. Only a %2F is lost: "/a%2Fb" is the
     *              same URI as "/a/b".
     *          o   The query's names and values: a Query keeps them apart, so nothing is lost. In the query's text, only the %26 says
     *              that "tag=a%26b" is one field, not two (RFC 3986, section 2.4).
     *          o   The fragment: "section 2" is plain text. But "state=a%26b&x=1" makes sense only percent-encoded: decoded, it is
     *              "state=a&b&x=1". So a caller says which. (And so for a Host's and a UserInfo's As<> (): DNS takes a host's plain
     *              name, but a URI's text has it percent-encoded.)
     *
     *      A query or a fragment given as percent-encoded text may have mistakes in it: a character that must be percent-encoded, but is
     *      not (a space, a '#', one that is not ASCII, or a '%' with no two hex digits after it). Each is encoded when the URI is
     *      written out, and what was encoded already is left alone: the query "x=100%&y=a b&z=50%25" is written
     *      "x=100%25&y=a%20b&z=50%25".
     *
     *  \note <a href="Design-Overview.md#Comparisons">Comparisons</a>:
     *        o static_assert (totally_ordered<URI>);
     */
    class URI {
    public:
        using Authority = UniformResourceIdentification::Authority;

    public:
        using Host = UniformResourceIdentification::Host;

    public:
        using SchemeType = UniformResourceIdentification::SchemeType;

    public:
        using Query = UniformResourceIdentification::Query;

    public:
        using StringPCTEncodedFlag        = UniformResourceIdentification::StringPCTEncodedFlag;
        static constexpr auto ePlainText  = StringPCTEncodedFlag::ePlainText;
        static constexpr auto ePCTEncoded = StringPCTEncodedFlag::ePCTEncoded;

    public:
        /**
         *  This checks and throws if arguments are invalid our out of range (e.g. a scheme with a colon in it will trigger a throw).
         *
         *  These will raise exceptions if anything illegal in the URL specification.
         *
         *  Constructor from String(or string) and no other arguments, is equivalent to calling URI::Parse ()
         * 
         *  Copy and Move constructors/assignment operators are noexcept because the underlying objects are, but 
         *  the default constructor is NOT noexcept because the instance always allocates at least a string (could be remedied, but not as of now).
         * 
         *  \note URL/0 is treated as of empty path and nullopt for authority, query, scheme, fragment.
         *
         *  \note The path is given decoded, but the query and the fragment percent-encoded: @see "Percent-encoding" above.
         *
         *  \todo https://github.com/SophistSolutions/Stroika/issues/884 (STK-750)
         *        noexcept - unclear why I cannot declare copy constructor and copy assignment operators as noexcept
         *        on GCC. THIS compiles fine, but then later bits of code that use it fail to compile (g++ 9 at least).
         */
        URI () = default;
        URI (const optional<SchemeType>& scheme, const optional<Authority>& authority, const String& path = String{},
             const optional<String>& query = nullopt, const optional<String>& fragment = nullopt);
        //URI (const string& encodedURI);
        template <Characters::IConvertibleToString STRISH_TYPE>
        URI (STRISH_TYPE&& encodedURI);
        URI (const URI&) = default;
        // clang-format off
        URI (URI&&) noexcept = default;
        // clang-format on

    public:
        nonvirtual URI& operator= (const URI&)     = default;
        nonvirtual URI& operator= (URI&&) noexcept = default;

    public:
        /**
         *  This takes argument string url, with possibly % encoded characters, according to https://tools.ietf.org/html/rfc3986
         *  The input character set is always ASCII (but may encode UCS after %PCT substitutions).
         *  If not handed ASCII text, an exception will be thrown.
         */
        static URI Parse (const String& rawURL);

    public:
        /**
         *  Same as URI::Parse () - except that it starts looking at the Path part - and will not interpret the leading bits as part of a scheme or authority
         */
        static URI ParseRelative (const String& rawRelativeURL);

    public:
        /**
         *  This returns true if this is relative URI (either network relative or host-relative), and false if
         *  it contains a scheme.
         *
         *      From https://tools.ietf.org/html/rfc3986#section-4.1
         *
         *          URI-reference = URI / relative-ref
         *
         *          A URI-reference is either a URI or a relative reference.  If the
         *          URI-reference's prefix does not match the syntax of a scheme followed
         *          by its colon separator, then the URI-reference is a relative
         *          reference.
         *          ...
         *          A relative reference that begins with two slash characters is termed
         *          a network-path reference; such references are rarely used.  A
         *          relative reference that begins with a single slash character is
         *          termed an absolute-path reference.  A relative reference that does
         *          not begin with a slash character is termed a relative-path reference
         *
         *  \note Even if something is NOT a relative reference, it may not have a host/authority:
         *          e.g.
         *              mailto:John.Doe@example.com
         */
        nonvirtual bool IsRelativeReference () const;

    public:
        /**
         *  Always returns a valid (or empty) protocol/URL scheme - according to http://www.ietf.org/rfc/rfc1738.txt
         */
        nonvirtual optional<SchemeType> GetScheme () const;

    public:
        /**
         *  \par Example Usage
         *      \code
         *          URI u;
         *          u.SetScheme (URI::SchemeType{"http"});
         *      \endcode
         */
        nonvirtual void SetScheme (const optional<SchemeType>& scheme);
        nonvirtual void SetScheme (const SchemeType& scheme);

    public:
        /**
         *  The authority of a URI is basically the hostname (+ optional port and user info)
         */
        nonvirtual optional<Authority> GetAuthority () const;

    public:
        /**
         */
        nonvirtual void SetAuthority (const optional<Authority>& authority);

    public:
        /**
         *  Get the best guess possible for the port#, based on the given port, and given the scheme. Will return a bogus
         *  port number (like 80) if not enough information given.
         */
        nonvirtual PortType GetPortValue () const;

    public:
        /*
         *  The path MAY or MAY NOT start with a /, and it may be empty.
         *
         *  \note - the path is already decoded (% decoding and character set decoded)
         */
        nonvirtual String GetPath () const;

    public:
        /**
         *  \note - the path is a UNICODE string, and should not be url-encoded.
         */
        nonvirtual void SetPath (const String& path);

    public:
        /**
         *  Return just the scheme and authority part of the URI (as a URI). This is useful for HTTP for example,
         *  as it was what is needed to define/create the connection.
         */
        nonvirtual URI GetSchemeAndAuthority () const;

    public:
        /**
         *  \brief Return the (PCT etc encoded if a string) data AFTER the authority, but not including the fragment
         *
         *  @aliases GetHostRelativePathPlusQuery
         *
         *  This returns the path + the query (omitting authority, scheme, and fragment).
         *
         *  RETURN_TYPE may be:
         *      o   String (default)
         *      o   string (because its all ASCII return since ENCODED)
         *      o   URI (in which case it just copies the path, and query elements)
         */
        template <Common::IAnyOf<String, string, URI> RETURN_TYPE = String>
        nonvirtual RETURN_TYPE GetAuthorityRelativeResource () const;

    public:
        /**
         *  \brief Return the path component, excluding any text after the final /.
         *
         *  @aliases GetHostRelPathDir
         *
         *  This value maybe a full UNICODE String, and is NOT PCT encoded.
         */
        nonvirtual String GetAuthorityRelativeResourceDir () const;

    public:
        /**
         *  \brief Return the GetPath () value, but assuring its an absolute path.
         *
         *  Return type maybe:
         *      String
         *      optional<String>
         *
         *  If return type is optional<String>, it will return nullopt when the path is NOT an absolute path.
         *  If return type is String, it will THROW when the path is not an absolute path.
         *
         *  In either case, the special case of GetPath ().empty () will be treated as '/'.
         *  So in either case, if a string is returned, its length always >= 1.
         */
        template <Common::IAnyOf<String, optional<String>> RETURN_VALUE = String>
        nonvirtual RETURN_VALUE GetAbsPath () const;

    public:
        /**
         *  \brief The query's fields (what follows the '?') - or nullopt, if the URI has no query
         *
         *  The Query gives their names and values as plain text. Its ComputeQueryString () gives their text as in the URI's,
         *  percent-encoded.
         */
        template <same_as<URI::Query> RETURN_TYPE = Query>
        nonvirtual optional<RETURN_TYPE> GetQuery () const;
        template <same_as<String> RETURN_TYPE>
        [[deprecated (
            "Since Stroika v3.0d27 - use GetQuery (), and for the text, percent-encoded, its Query's ComputeQueryString ()")]] optional<RETURN_TYPE>
        GetQuery () const;

    public:
        /**
         *  \brief Set the query's fields. Their names and values are given as they are: not percent-encoded
         *
         *  In the URI's text, each name and value is percent-encoded, as Query::ComputeQueryString () does.
         *
         *  \par Example Usage
         *      \code
         *          URI::Query q = u.GetQuery ().value_or (URI::Query{""sv});
         *          q.SetField ("x"sv, "a&b"sv);
         *          u.SetQuery (q); // in the URI's text: x=a%26b
         *      \endcode
         */
        nonvirtual void SetQuery (const optional<Query>& query);
        template <convertible_to<optional<String>> QUERY_TEXT>
        [[deprecated (
            "Since Stroika v3.0d27 - use a Query, whose names and values need no percent-encoding: this takes text that does")]] void
        SetQuery (const QUERY_TEXT& query)
            requires (not same_as<QUERY_TEXT, nullopt_t>);

    public:
        /**
         *  \brief The value of the query's field of that name - the first, if it is repeated - or nullopt, if there is none
         *
         *  A shortcut for url.GetQuery ()? url.GetQuery ()->Lookup (arg): nullopt
         *
         *  \see Query::LookupAll (), for every value of a name that may repeat
         */
        nonvirtual optional<String> LookupQueryArg (const String& arg) const;

    public:
        /**
         *  \brief The fragment (what follows the '#'): plain text (ePlainText), or as it is in the URI's text (ePCTEncoded)
         *
         *  \see "Percent-encoding" above, for which to ask for
         */
        nonvirtual optional<String> GetFragment (StringPCTEncodedFlag pctEncoded) const;
        [[deprecated ("Since Stroika v3.0d27 - use GetFragment (ePlainText), or GetFragment (ePCTEncoded), which this is")]] optional<String> GetFragment () const;

    public:
        /**
         *  \brief Set the fragment (what follows the '#'), given as plain text (ePlainText), or already percent-encoded (ePCTEncoded)
         *
         *  \see "Percent-encoding" above, for which to give
         *
         *  \par Example Usage
         *      \code
         *          u.SetFragment ("section 2"sv, URI::ePlainText);        // in the URI's text: #section%202
         *          u.SetFragment ("state=a%26b&x=1"sv, URI::ePCTEncoded); // in the URI's text: #state=a%26b&x=1
         *      \endcode
         */
        nonvirtual void SetFragment (const optional<String>& fragment, StringPCTEncodedFlag pctEncoded);
        [[deprecated ("Since Stroika v3.0d27 - use SetFragment (s, ePlainText), or SetFragment (s, ePCTEncoded), which this is")]] void
        SetFragment (const optional<String>& fragment);

    public:
        /**
         *  RFC 3986 lists a few specific normalizations to perform.
         *  https://en.wikipedia.org/wiki/URI_normalization lists a few more common ones, we also perform.
         */
        enum class NormalizationStyle {
            eRFC3986,

            /**
             *  This adds (from https://en.wikipedia.org/wiki/URI_normalization):
             *      o   Removing duplicate slashes
             */
            eAggressive,

            eDefault = eRFC3986,
        };
        friend constexpr Common::EnumBounds<NormalizationStyle> EnumBoundsOf (NormalizationStyle)
        {
            return {NormalizationStyle::eRFC3986, NormalizationStyle::eAggressive};
        }

    public:
        /**
         *  \brief Produce a normalized representation of the URI.
         *
         *  Since constructing the URI object already does a lot of this, some parts are not needed (like 
         *  Percent-Encoding Normalization, and character set conversion. But other parts are still useful/impactful (like tolower).
         *
         *  @see https://tools.ietf.org/html/rfc3986#section-6
         */
        nonvirtual URI Normalize (NormalizationStyle normalization = NormalizationStyle::eDefault) const;

    public:
        /**
         *  \brief The URI's text
         *
         *  pctEncoded:
         *      ePCTEncoded - the raw URI format (as it would appear in a web-browser or html link), all ASCII. Use this to send the
         *                    URI, or to store it: it parses back to an equal URI.
         *      ePlainText  - its path and authority as plain text, to show to a person. Its query and fragment keep their %XXs. It may
         *                    not be ASCII, and may not parse back.
         *
         *  Supported conversion-targets (T):
         *      String
         *      string - given ePlainText, throws if the text is not ASCII
         *
         *  \see "Percent-encoding" above
         */
        template <Common::IAnyOf<String, string> T>
        nonvirtual T As (StringPCTEncodedFlag pctEncoded = ePCTEncoded) const;

    private:
        nonvirtual String AsString_ (StringPCTEncodedFlag pctEncoded) const;

    private:
        static String EncodeQueryOrFragment_ (const String& held);

    public:
        /**
         *  Returns true iff one or more sub-elements have a value
         */
        nonvirtual explicit operator bool () const;

    public:
        /**
         *  \brief Combine **overridingURI** possibly relative url with this base url, to produce a new URI
         * 
         *  Combine a full URI with a (possibly) relative URI, to produce a new URI. Note - its completely legal for the argument uri
         *  to be a full url, in which case this returns its argument (taking no properties from 'this')
         *
         *      @see https://tools.ietf.org/html/rfc3986#section-5.2
         *
         *  Note - one special case - if the source URI is empty (if !u) - then just return the argument URI as the result (avoiding
         *  issues with having to always check if the source URI has a scheme. NOT - if you pass in a BAD src URI as 'this' - one without
         *  a scheme for example - you still get an exception thrown.
         * 
         *  \note *this is the 'baseURL' which the argument 'overrides' bits of (or all of).
         */
        nonvirtual URI Combine (const URI& overridingURI) const;

    public:
        /**
         */
        nonvirtual weak_ordering operator<=> (const URI& rhs) const; // weak: its scheme and host compare case-insensitively

    public:
        /**
         */
        nonvirtual bool operator== (const URI& rhs) const;

    private:
        static weak_ordering TWC_ (const URI& lhs, const URI& rhs); // utility code share between c++17 and c++20 versions

    public:
        /**
         *  For debugging purposes: don't count on the format.
         *
         *  \note SensitiveData: masked by default - a password in its user info, and each value of its query and fragment, as
         *        '*': http://user:*@host/path?apiKey=*&page=*
         */
        nonvirtual String ToString (Characters::SensitiveData sensitiveData = Characters::eMaskSensitiveData) const;

    private:
        static void CheckValidPathForAuthority_ (const optional<Authority>& authority, const String& path);

    private:
        optional<SchemeType>                fScheme_;    // aka protocol
        optional<Authority>                 fAuthority_; // aka host+port+username
        String                              fPath_;      // decoded; can be empty, but never missing (as documented), so not optional
        optional<String>                    fQuery_;     // percent-encoded
        optional<String>                    fFragment_;  // percent-encoded
        Stroika_ATTRIBUTE_NO_UNIQUE_ADDRESS Debug::AssertExternallySynchronizedChecker fThisAssertExternallySynchronized_;

    public:
        // DEPRECATED - kept only so code written for older Stroika versions keeps compiling
        [[deprecated ("Since Stroika v3.0d27 - use ePlainText")]] static constexpr auto eDecoded = StringPCTEncodedFlag::ePlainText;
    };
    static_assert (totally_ordered<URI>);

}

template <>
class std::hash<Stroika::Foundation::IO::Network::URI> {
public:
    size_t operator() (const Stroika::Foundation::IO::Network::URI& arg) const;
};

/*
 ********************************************************************************
 ***************************** Implementation Details ***************************
 ********************************************************************************
 */
#include "URI.inl"

#endif /*_Stroika_Foundation_IO_Network_URI_h_*/
