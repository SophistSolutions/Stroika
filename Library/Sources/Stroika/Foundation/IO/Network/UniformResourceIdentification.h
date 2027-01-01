/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#ifndef _Stroika_Foundation_IO_Network_UniformResourceIdentification_h_
#define _Stroika_Foundation_IO_Network_UniformResourceIdentification_h_ 1

#include "Stroika/Foundation/StroikaPreComp.h"

#include <compare>

#include <string>

#include "Stroika/Foundation/Characters/SensitiveData.h"
#include "Stroika/Foundation/Characters/String.h"
#include "Stroika/Foundation/Common/Common.h"
#include "Stroika/Foundation/Common/Compare.h"
#include "Stroika/Foundation/Containers/Mapping.h"
#include "Stroika/Foundation/Containers/SequencedAssociation.h"
#include "Stroika/Foundation/Containers/SequencedMapping.h"
#include "Stroika/Foundation/IO/Network/InternetAddress.h"
#include "Stroika/Foundation/IO/Network/Port.h"

/**
 *  \file
 *
 *  \note Code-Status:  <a href="Code-Status.md#Release">Release</a>
 *
 * TODO:
 *      @todo   Add PREDEFINED namespace and list predefined protocols
 *              o   HTTP
 *              o   HTTPS
 *              o   FTP
 *              o   FILE
 *          (only do with new stroika string class so we can use low-cost constants)
 *
 *      @todo   Need more regression tests
 */

namespace Stroika::Foundation::IO::Network::UniformResourceIdentification {

    using Characters::String;

    /**
     *  \par Base RFC References
     *       \note http://www.ietf.org/rfc/rfc1738.txt - Uniform Resource Locators (URL) - 1994
     *             original FULL URL spec
     *
     *       \note http://tools.ietf.org/html/rfc1808 - Relative Uniform Resource Locators - 1995
     *             original FULL URL spec
     *
     *       \note https://tools.ietf.org/html/rfc3986 - Uniform Resource Identifier (URI): Generic Syntax - 2005
     *             Updates: 1738; Obsoletes 2732, 2396, 1808
     *             (so combines relative and absolute)
     *
     *  Each RFC uses its own terminology for the parts of a URL. We the most recent of these RFCs for our primary terminology:
     *      https://tools.ietf.org/html/rfc3986#section-3.2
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
     *  \par Empty String versus optional 'missing' !has_value
     *
     *      For the various optional pieces of a URL (or URI), we could represent this as
     *      an empty string, or call the feature optional, and return nullopt.
     *
     *      We COULD allow for EITHER, but that would be clearly needlessly confusing.
     *      PRO USE of optional
     *          o   its the normal way (since C++17) to represent that something is there, or not (string empty is a throwback
     *              sentinel value approach)
     *          o   Some objects (like port#, or authority) have formatting constraints and using optional makes
     *              clear that IF it exists its of the right form, and else it just doesn't exist (small point)
     *      CONS USE of optional
     *          o   Backward compatibility with earlier versions of the API are a bit of a pain, as the old API used
     *              string and string.empty () in many places.
     *      Performance:
     *          o   optional more often avoids allocating memory, but is larger, so probably a wash
     *      Choice:
     *          o   API will use optional<> for sub-elements of URL and URI that may or may not be present, and
     *              if a string value is provided (not nullopt) - then it MUST be a legal value (not empty typically).
     *              So, for example, Authority.Get/SetUserInfo () - MUST be either nullopt or a non-empty string.
     *          o   Exception - because the https://tools.ietf.org/html/rfc3986#page-11 explicitly says the path is not optional
     *              
     *              "A path is always defined for a URI, though the defined path may be empty (zero length)"
     *
     *              So the Path in Stroika does not use optional.
     *
     *  \note   As<> (ePCTEncoded) versus As<> (ePlainText)
     *          Percent-encoding is the exchange format of an Authority or a URI: from its plain text, a program could not tell the
     *          pieces apart, to get back the original. So their As<> defaults to ePCTEncoded, whatever the type of string: that text can
     *          be sent or stored, and parsed again. Plain text is for a person to read, and a caller asks for it:
     *          As<String> (ePlainText). To forget that shows a person a %20; were it the default, to forget would send a broken URI.
     *
     *          A Host or a UserInfo makes sense in either form, so its As<> has no default: a caller says which. Plain text is what its
     *          constructor takes, and what takes a plain name (DNS, given a host's); percent-encoded is what its Parse () takes, and
     *          what goes in a URI.
     *
     *          (Before Stroika v3.0d27, each defaulted to plain text for a String, and to ePCTEncoded for a string; and ePlainText was
     *          named eDecoded.)
     *
     *          One SLIGHT exception is the ToString() method, which is just for debugging, and there we emit what will be easier/better
     *          for debugging, and don't worry about reversibility.
     * 
     *          \see also StringPCTEncodedFlag flag
     */

    /**
     *  \brief The form a text is in, or is wanted in: plain text, or percent-encoded, as in a URI's text
     *
     *  Each name says what the text is, not what to do with it: SetFragment ("a%26b"sv, ePCTEncoded) is given a fragment that is
     *  percent-encoded already.
     *
     *  The note on As<>, above, says which default to ePCTEncoded, and why.
     *
     *  \note - SEE https://github.com/SophistSolutions/Stroika/issues/1132 (STK-1000) -- issue about maybe needed more nuanced approach
     *         PERHAPS add another flag eDecodedUNICODEButEncodeSOMETUFFNeededToUnparseDisambiguate (not sure that ever happens)?
     *         (OK - I do have an example - the # character - and maybe sometimes ? character??? - (# in query for example - comes before fragment).
     */
    enum class StringPCTEncodedFlag {
        ePlainText,  ///< \brief The text itself, with nothing percent-encoded: "a page"
        ePCTEncoded, ///< \brief As in a URI's text (RFC 3986's pct-encoded): "a%20page"

        // DEPRECATED - kept only so code written for older Stroika versions keeps compiling
        eDecoded [[deprecated ("Since Stroika v3.0d27 - use ePlainText")]] = ePlainText,
    };

    /**
     *  From https://tools.ietf.org/html/rfc3986#section-3.1
     *      Scheme names consist of a sequence of characters beginning with a
     *      letter and followed by any combination of letters, digits, plus
     *      ("+"), period ("."), or hyphen ("-").  Although schemes are case-
     *      insensitive, the canonical form is lowercase ...
     *
     *  \note schemes cannot include a ':' character
     *
     * TODO:
     *      @todo   MABYE add "SCHEME REGISTER"
     *              { string, isSecure, isHttpIsh } -na dif httpish req certain methods get GethOst etc for httpish schemes
     *
     *  \note <a href="Design-Overview.md#Comparisons">Comparisons</a>:
     *          o   Standard Stroika Comparison support (operator<=>,operator==, etc);
     *
     *          o   schemes are case-insensitive  @see https://tools.ietf.org/html/rfc3986#section-3.1
     */
    class SchemeType : public String {
        using inherited = String;

    public:
        template <Characters::IConvertibleToString STRINGISH_T>
        SchemeType (STRINGISH_T&& s);
        SchemeType (const SchemeType&) noexcept = default;
        SchemeType (SchemeType&&) noexcept      = default;

    public:
        nonvirtual SchemeType& operator= (const SchemeType&) = default;
        nonvirtual SchemeType& operator= (SchemeType&&)      = default;

    public:
        /**
         */
        nonvirtual SchemeType Normalize () const;

    public:
        /**
         */
        nonvirtual void Validate () const;

    public:
        /**
         *  Returns true iff its a KNOWN secure protocol, like https, ssh, ftps, etc. By secure, this generally means that it is TLS based.
         *  \note for unrecognized schema, this may produce a WAG so just take it as a hint.
         */
        nonvirtual bool IsSecure () const;

    public:
        /**
         */
        nonvirtual weak_ordering operator<=> (const SchemeType& rhs) const; // weak: schemes compare case-insensitively

    public:
        /**
         */
        nonvirtual bool operator== (const SchemeType& rhs) const;

    private:
        static weak_ordering TWC_ (const SchemeType& lhs, const SchemeType& rhs); // utility code share between c++17 and c++20 versions

    public:
        nonvirtual optional<PortType> GetDefaultPort () const;
    };

    /**
     * FROM https://tools.ietf.org/html/rfc3986#section-3.2.2:
     *      The host subcomponent of authority is identified by an IP literal
     *      encapsulated within square brackets, an IPv4 address in dotted-
     *      decimal form, or a registered name.  The host subcomponent is case-
     *      insensitive.
     *
     *  This class is ALWAYS either (mutually exclusive) registerName, or internetAddress.
     *
     *  \note <a href="Design-Overview.md#Comparisons">Comparisons</a>:
     *          o   Standard Stroika Comparison support (operator<=>,operator==, etc);
     *
     *              note that when comparing hosts, if they are registered names, they are compared case insensitively.
     *              @see https://tools.ietf.org/html/rfc3986#section-6.2.2.1
     */
    class Host {
    public:
        static constexpr auto ePlainText  = StringPCTEncodedFlag::ePlainText;
        static constexpr auto ePCTEncoded = StringPCTEncodedFlag::ePCTEncoded;

    public:
        /**
         *  The registeredName is plain text, not percent-encoded: Parse () takes that.
         *
         *  Technically according to https://tools.ietf.org/html/rfc3986#section-3.2.2, the registered-name
         *  maybe empty, but for the sake of consistency with the rest of this module, we intead represent
         *  this using optional<Host> and say that the optional host is missing.
         *
         *  So, \pre not registeredName.empty ()
         * 
         *  \todo https://github.com/SophistSolutions/Stroika/issues/884 (STK-750)
         *        noexcept - unclear why I cannot declare copy constructor and copy assignment operators as noexcept
         *        on GCC. THIS compiles fine, but then later bits of code that use it fail to compile (g++ 9 at least).
         */
        Host (const String& registeredName);
        Host (const InternetAddress& addr);
        Host (const Host&)     = default;
        Host (Host&&) noexcept = default;

    private:
        Host () = default;

    public:
        nonvirtual Host& operator= (const Host&)     = default;
        nonvirtual Host& operator= (Host&&) noexcept = default;

    public:
        /**
         *  This takes argument a possibly %-encoded name, or [] encoded internet addresses etc, and produces a properly parsed host object
         *  This may throw if given an invalid raw URL hostname value. The text need not be all ASCII (e.g. an IRI host name):
         *  characters that are not ASCII are part of the registered name as they are, and %-encoded bytes decode as UTF-8.
         *
         *  Require (not rawURLHostnameText.empty ());  // use optional instead, and treat empty text as invalid. NB " " is OK.
         */
        static Host Parse (const String& rawURLHostnameText);

    public:
        /**
         *  See https://tools.ietf.org/html/rfc3986#section-6.2.2
         */
        nonvirtual Host Normalize () const;

    public:
        /*
         *  Returns missing if its not a  registered name (DNS name).
         *
         *  \note always AsRegisteredName () or AsInternetAddress () returns a value;
         */
        nonvirtual optional<String> AsRegisteredName () const;

    public:
        /**
         *  Returns missing if its not an InternetAddress
         *
         *  \note always AsRegisteredName () or AsInternetAddress () returns a value;
         */
        nonvirtual optional<InternetAddress> AsInternetAddress () const;

    public:
        /**
         *  \brief Returns the hostname, either as plain text or percent-encoded, as some form of printed derivitive string. If the result type is 'std::string' - throws if data not ASCII;
         * 
         *  if (pctEncoded == StringPCTEncodedFlag::ePlainText)
         *      Returns the plain hostname (nothing percent-encoded): a registered name, as DNS::sThe.GetHostAddresses () takes it, or an
         *      ipv4 address, or an ipv6 address in [].
         *  if (pctEncoded == StringPCTEncodedFlag::ePCTEncoded)
         *      Returns encoded result (%-encoding host names, and wrapping [] around ipv6 addresses).
         *
         *  \par Example Usage
         *      \code
         *          auto locAddrs = IO::Network::DNS::sThe.GetHostAddresses (host.As<String> (StringPCTEncodedFlag::ePlainText));
         *      \endcode
         */
        template <typename RESULT_TYPE = String>
        nonvirtual RESULT_TYPE As (StringPCTEncodedFlag pctEncoded) const
            requires (same_as<RESULT_TYPE, String> or same_as<RESULT_TYPE, string>);

    public:
        /**
         */
        nonvirtual weak_ordering operator<=> (const Host& rhs) const; // weak: registered names compare case-insensitively

    public:
        /**
         */
        nonvirtual bool operator== (const Host& rhs) const;

    private:
        static weak_ordering TWC_ (const Host& lhs, const Host& rhs); // utility code share between c++17 and c++20 versions

    public:
        /**
         *  For debugging purposes: don't count on the format.
         *  @see Characters::ToString ()
         */
        nonvirtual String ToString () const;

    private:
        // Throws if cannot parse/illegal
        static pair<optional<String>, optional<InternetAddress>> ParseRaw_ (const String& raw);

    private:
        static String EncodeAsRawURL_ (const String& registeredName);
        static String EncodeAsRawURL_ (const InternetAddress& ipAddr);

    private:
        String                    fEncodedName_;
        optional<String>          fRegisteredName_;
        optional<InternetAddress> fInternetAddress_;

    public:
        // DEPRECATED - kept only so code written for older Stroika versions keeps compiling
        [[deprecated ("Since Stroika v3.0d27 - use ePlainText")]] static constexpr auto eDecoded = StringPCTEncodedFlag::ePlainText;
        [[deprecated ("Since Stroika v3.0d5 - use As<String>(StringPCTEncodedFlag::ePlainText)")]] String AsDecoded () const
        {
            return As<String> (StringPCTEncodedFlag::ePlainText);
        }
        template <typename RESULT_TYPE = String>
        [[deprecated ("Since Stroika v3.0d5 - use As<String>(StringPCTEncodedFlag::ePCTEncoded)")]] RESULT_TYPE AsEncoded () const
        {
            return As<RESULT_TYPE> (StringPCTEncodedFlag::ePCTEncoded);
        }
    };

    /**
     * FROM https://tools.ietf.org/html/rfc3986#section-3.2.1:
     *      The userinfo subcomponent may consist of a user name and, optionally,
     *      scheme-specific information about how to gain authorization to access
     *      the resource.
     *
     *  No claims are made about case sensativity, so this is treated as case sensitive.
     *
     *  \note UserInfo may not contain an empty string (use optional<UserInfo> and nullopt for that)
     *
     *  \note <a href="Design-Overview.md#Comparisons">Comparisons</a>:
     *          o   Standard Stroika Comparison support (operator<=>,operator==, etc);
     *
     *          Because https://tools.ietf.org/html/rfc3986 says nothing about case sensativity or comparing userInfo,
     *          These are compared as case-senstive strings.
     */
    class UserInfo {
    public:
        static constexpr auto ePlainText  = StringPCTEncodedFlag::ePlainText;
        static constexpr auto ePCTEncoded = StringPCTEncodedFlag::ePCTEncoded;

    public:
        /**
         *  The decodedUserInfo is plain text, not percent-encoded: Parse () takes that.
         *
         *  Note, though https://tools.ietf.org/html/rfc3986#section-3.2.1 allows for an empty UserInfo, we instead
         *  handle that case with uses of UserInfo being optional<UserInfo>. So, we require that the decoded userInfo
         *  is not an empty string in this class.
         *
         *  \pre not decodedUserInfo.empty ()
         */
        UserInfo (const String& decodedUserInfo);
        UserInfo (const UserInfo&) noexcept = default;
        UserInfo (UserInfo&&) noexcept      = default;

    private:
        UserInfo () = default;

    public:
        nonvirtual UserInfo& operator= (const UserInfo&) noexcept = default;
        nonvirtual UserInfo& operator= (UserInfo&&) noexcept      = default;

    public:
        /**
         *  This takes argument the user info of a URI's text, possibly %-encoded, and produces a properly parsed UserInfo object
         *  This may throw if given invalid text.
         *
         *  \pre not rawURLUserInfo.empty ()        // use optional<UserInfo> {} instead
         */
        static UserInfo Parse (const String& rawURLUserInfo);

    public:
        /**
         *  \brief Returns the user info, either as plain text or percent-encoded, as some form of printed derivitive string. If the result type is 'std::string' - throws if data not ASCII;
         * 
         *  if (pctEncoded == StringPCTEncodedFlag::ePlainText)
         *      Returns the plain user info (nothing percent-encoded).
         *  if (pctEncoded == StringPCTEncodedFlag::ePCTEncoded)
         *      Returns encoded result (%-encoding user-info after converting to UTF8).
         *
         */
        template <typename RESULT_TYPE = String>
        nonvirtual RESULT_TYPE As (StringPCTEncodedFlag pctEncoded) const
            requires (same_as<RESULT_TYPE, String> or same_as<RESULT_TYPE, string>);

    public:
        /**
         */
        nonvirtual weak_ordering operator<=> (const UserInfo& rhs) const; // weak: compares the decoded text, not the encoded form kept ("a%62c", "abc")

    public:
        /**
         */
        nonvirtual bool operator== (const UserInfo& rhs) const;

    private:
        static weak_ordering TWC_ (const UserInfo& lhs, const UserInfo& rhs); // utility code share between c++17 and c++20 versions

    public:
        /**
         *  For debugging purposes: don't count on the format.
         *
         *  \note SensitiveData: masked by default - a password (what follows the first ':': RFC 3986's deprecated
         *        user:password) as '*'
         *  @see Characters::ToString ()
         */
        nonvirtual String ToString (Characters::SensitiveData sensitiveData = Characters::eMaskSensitiveData) const;

    private:
        // Throws if cannot parse/illegal
        static String ParseRaw_ (const String& raw);

    private:
        static String EncodeAsRawURL_ (const String& decodedName);

    private:
        String fEncodedUserInfo_;
        String fUserInfo_;

    public:
        // DEPRECATED - kept only so code written for older Stroika versions keeps compiling
        [[deprecated ("Since Stroika v3.0d27 - use ePlainText")]] static constexpr auto eDecoded = StringPCTEncodedFlag::ePlainText;
        [[deprecated ("Since Stroika v3.0d5 - use As<String>(StringPCTEncodedFlag::ePlainText)")]] String AsDecoded () const
        {
            return As<String> (StringPCTEncodedFlag::ePlainText);
        }
        template <typename RESULT_TYPE = String>
        [[deprecated ("Since Stroika v3.0d5 - use As<String>(StringPCTEncodedFlag::ePCTEncoded)")]] RESULT_TYPE AsEncoded () const
        {
            return As<RESULT_TYPE> (StringPCTEncodedFlag::ePCTEncoded);
        }
    };

    template <>
    String UserInfo::AsEncoded () const;
    template <>
    string UserInfo::AsEncoded () const;

    /**
     *  \brief Authority is roughly the part of a URL where you say the hostname (and portnumber etc) - part just after //
     *
     *  Based on https://tools.ietf.org/html/rfc3986#section-3.2
     *
     *  \note <a href="Design-Overview.md#Comparisons">Comparisons</a>:
     *          o   Standard Stroika Comparison support (operator<=>,operator==, etc);
     */
    class Authority {
    public:
        static constexpr auto ePlainText  = StringPCTEncodedFlag::ePlainText;
        static constexpr auto ePCTEncoded = StringPCTEncodedFlag::ePCTEncoded;

    public:
        /**
         *  \todo https://github.com/SophistSolutions/Stroika/issues/884 (STK-750)
         *        noexcept - unclear why I cannot declare copy constructor and copy assignment operators as noexect
         *        on GCC. THIS compiles fine, but then later bits of code that use it fail to compile (g++ 9 at least).
         */
        Authority (const optional<Host>& h = nullopt, const optional<PortType>& port = nullopt, const optional<UserInfo>& userInfo = nullopt);
        Authority (const Authority&)     = default;
        Authority (Authority&&) noexcept = default;

    public:
        nonvirtual Authority& operator= (const Authority&)     = default;
        nonvirtual Authority& operator= (Authority&&) noexcept = default;

    public:
        /**
         *  This takes argument a possibly %-encoded name, or [] encoded internet addresses etc, and produces a properly parsed host object
         *  This may throw if given an invalid raw URL hostname value. However, a 'missing' hostname is not an error, and will just
         *  return an Authority with HostName == nullopt.
         *
         *  \note - the argument rawURLAuthorityText must be valid ASCII, or this will throw
         *
         *  If the argument string is fully empty, this will return an empty optional authority. If its invalid/illegal, it will throw.
         */
        static optional<Authority> Parse (const String& rawURLAuthorityText);

    public:
        /**
         *  See https://tools.ietf.org/html/rfc3986#section-6.2.2
         */
        nonvirtual Authority Normalize () const;

    public:
        /**
         *  Supported conversion-targets (T):
         *      String - converts to the raw URI format (as it would appear in a web-browser or html link)
         */
        template <typename T>
        nonvirtual T As (StringPCTEncodedFlag pctEncoded = ePCTEncoded) const;

    public:
        /**
         *  note that https://tools.ietf.org/html/rfc3986#appendix-A sort if indicates that the host is NOT optional, but maybe empty
         *  Because of how combining works with base urls and full URLs, I think its clearer to represent the empty case of an empty 
         *  host as a missing host specificiation.
         */
        nonvirtual optional<Host> GetHost () const;

    public:
        /**
         */
        nonvirtual void SetHost (const optional<Host>& host);

    public:
        /**
         */
        nonvirtual optional<PortType> GetPort () const;

    public:
        /**
         */
        nonvirtual void SetPort (const optional<PortType>& port);

    public:
        /**
         * FROM https://tools.ietf.org/html/rfc3986#section-3.2.1:
         *      The userinfo subcomponent may consist of a user name and, optionally,
         *      scheme-specific information about how to gain authorization to access
         *      the resource
         *
         *  \note This value is typically missing (nullopt)
         */
        nonvirtual optional<UserInfo> GetUserInfo () const;

    public:
        /**
         *  @see GetUserInfo ()
         */
        nonvirtual void SetUserInfo (const optional<UserInfo>& userInfo);

    public:
        /**
         */
        nonvirtual weak_ordering operator<=> (const Authority& rhs) const; // weak: its host compares case-insensitively

    public:
        /**
         */
        nonvirtual bool operator== (const Authority& rhs) const;

    private:
        static weak_ordering TWC_ (const Authority& lhs, const Authority& rhs); // utility code share between c++17 and c++20 versions

    public:
        /**
         *  For debugging purposes: don't count on the format.
         *
         *  \note SensitiveData: masked by default - a password in its user info as '*' (@see UserInfo::ToString)
         *  @see Characters::ToString ()
         */
        nonvirtual String ToString (Characters::SensitiveData sensitiveData = Characters::eMaskSensitiveData) const;

    private:
        optional<Host>     fHost_;
        optional<PortType> fPort_;
        optional<UserInfo> fUserInfo_;

    public:
        // DEPRECATED - kept only so code written for older Stroika versions keeps compiling
        [[deprecated ("Since Stroika v3.0d27 - use ePlainText")]] static constexpr auto eDecoded = StringPCTEncodedFlag::ePlainText;
    };

    /**
     *  \brief A URI's query, as its fields: names and values, in plain text. "tag=a%26b&page=2" has the fields tag, "a&b", and page, "2"
     *
     *  Most names are there once, and for those a Query is used much as a Mapping is: Lookup () gives a name's value, and SetField ()
     *  sets it.
     *
     *  But a name may be repeated: a form sends one field for each box checked (?tag=a&tag=b). A Query keeps every field, as
     *  FormURLEncoded::Reader does for the same form sent by POST. For such a name, LookupAll () gives every value, and Lookup () the
     *  first; AddField () adds one more, and SetField () leaves just one.
     *
     *  \par Example Usage
     *      \code
     *          URI::Query q{"tag=a&page=2&tag=b"sv};
     *          q.Lookup ("tag"sv);          // "a"
     *          q.LookupAll ("tag"sv);       // "a", "b"
     *          q.SetField ("page"sv, "3"sv);
     *          q.AddField ("tag"sv, "c"sv);
     *          q.ComputeQueryString ();     // "tag=a&page=3&tag=b&tag=c"
     *          q.SetField ("tag"sv, "d"sv);
     *          q.ComputeQueryString ();     // "tag=d&page=3"
     *      \endcode
     *
     *      Its fields from a container, and back:
     *      \code
     *          Mapping<String, String>              m{{"name", "Joe"}, {"x", "a&b"}};
     *          SequencedAssociation<String, String> a{{"tag", "a"}, {"page", "2"}, {"tag", "b"}};
     *          URI::Query{m}.ComputeQueryString (); // "name=Joe&x=a%26b", or x first: a Mapping promises no order
     *          URI::Query{a}.ComputeQueryString (); // "tag=a&page=2&tag=b": a SequencedAssociation keeps its order, and each tag
     *
     *          URI::Query q{"tag=a&page=2&tag=b"sv};
     *          SequencedAssociation<String, String> all = q.GetFields ();   // tag=a, page=2, tag=b
     *          Mapping<String, String>              last{q.GetFields ()};   // page=2, tag=b
     *      \endcode
     *      A Mapping holds one value for each name, so converting to it drops the duplicates: of a repeated name, it keeps the last
     *      value (where Lookup () gives the first).
     *
     *  \note Names and values are case sensitive, unlike a URI's scheme and host: "Tag=a" has no field named "tag"
     *        (https://www.rfc-editor.org/rfc/rfc3986#section-6.2.2.1). To look a name up whatever its case, get the fields as a
     *        Mapping with a case insensitive comparer:
     *      \code
     *          Mapping<String, String> m{String::EqualsComparer{Characters::eCaseInsensitive}, URI::Query{"Tag=a"sv}.GetFields ()};
     *          m.Lookup ("tag"sv); // "a"
     *      \endcode
     *
     *  \note The order of the fields is preserved: those parsed, as the query string gave them, then each one added.
     *        ComputeQueryString () writes them in that order, and editing a field leaves the others where they were (SetField on a
     *        field already there changes its value in place).
     *
     *        Often the order does not matter: it depends on whom you exchange the data with, and most look each field up by its name.
     *        It is preserved for those that care, e.g. for a signed URL, or a cache keyed by URL. If you do not care, get the fields
     *        as a Mapping: Mapping<String, String>{q.GetFields ()}.
     *
     *  \note <a href="Design-Overview.md#Comparisons">Comparisons</a>:
     *        o Standard Stroika Comparison support (operator<=>,operator==, etc);
     *        o Two are equal if they have the same names and values, in the same order: "a=1&b=2" does not equal "b=2&a=1" (operator==
     *          says how to compare them where the order does not matter). How their text was percent-encoded does not count: "a=%41"
     *          equals "a=A".
     *        o Which of two is less means nothing about them: queries have no natural order. operator<=> is there to sort them, or
     *          to use one as a key, and agrees with operator==: it compares their fields one after the other, by name, then value.
     *
     * According to http://tools.ietf.org/html/rfc3986 - URLs need to be treated as UTF-8 before doing % etc substitution, so support u8string overload.
     */
    class Query {
    public:
        /**
         *  \brief The fields in a query's text, which is percent-encoded, as in a URL: "x=a%26b" is a field x whose value is "a&b"
         *
         *  To build one from names and values that are not encoded, give them in a container (e.g. a Mapping), or AddField () each to
         *  an empty one, Query{""sv}.
         *
         *  A field with no '=' (?flag) has the empty value. A '%' that begins no %XX is itself, as in the URL standard
         *  (https://url.spec.whatwg.org/#percent-decode): "x=100%" is a field x whose value is "100%".
         *
         *  The String overload reads the String's UTF-8 encoding, as the u8string one does, so the text need not be all ASCII.
         */
        Query (const u8string& query);
        Query (const String& query); ///< \brief as the u8string overload, from the String's UTF-8 encoding
        explicit Query (const Traversal::Iterable<Common::KeyValuePair<String, String>>& fields); ///< \brief The names and values of a container (e.g. a Mapping, or a SequencedAssociation), in its iteration order - as they are, not percent-encoded
        Query (const Query&) noexcept = default;
        Query (Query&&) noexcept      = default;

    public:
        nonvirtual Query& operator= (const Query&) = default;
        nonvirtual Query& operator= (Query&&)      = default;

    public:
        /**
         *  \brief Every field, in the order kept: those parsed, then each one added
         *
         *  \par Example Usage
         *      \code
         *          URI::Query q{"tag=a&page=2&tag=b"sv};
         *
         *          // every field, in order: tag=a, page=2, tag=b
         *          SequencedAssociation<String, String> all = q.GetFields ();
         *
         *          // as a Mapping, which drops the duplicates: it has one value for each name, the last - page=2, tag=b
         *          Mapping<String, String> m{q.GetFields ()};
         *          m.Lookup ("page"sv); // "2"
         *      \endcode
         *
         *  \note Where neither the order nor a repeated name matters to you, which is often, the Mapping is the simpler one to use.
         */
        nonvirtual Containers::SequencedAssociation<String, String> GetFields () const;

    public:
        /**
         *  \brief The value of the field of that name - the first, if it is repeated - or the empty string, if there is none
         *
         *  \see Lookup (), which tells a field that is missing from one whose value is empty
         */
        nonvirtual String operator() (const u8string& name) const;
        nonvirtual String operator() (const String& name) const; ///< \brief The first value of that name, or the empty string if there is none

    public:
        /**
         *  \brief Is there a field of that name, once or more?
         */
        nonvirtual bool HasField (const u8string& name) const;
        nonvirtual bool HasField (const String& name) const; ///< \brief Is there a field of that name, once or more?

    public:
        /**
         *  \brief The value of the field of that name - the first, if it is repeated - or nullopt, if there is none
         *
         *  \see LookupAll ()
         */
        nonvirtual optional<String> Lookup (const String& name) const;

    public:
        /**
         *  \brief Every value of that name, in the order kept - empty, if there is none
         *
         *  \see Lookup (), for a name that is not expected to repeat
         */
        nonvirtual Traversal::Iterable<String> LookupAll (const String& name) const;

    public:
        /**
         *  \brief Adds a field, last - even if there is one of that name already, which stays
         *
         *  Both are given as they are, not percent-encoded: ComputeQueryString () does that.
         *
         *  \note Before Stroika v3.0d27, it replaced the value of a field already there: that is SetField ().
         *
         *  \see SetField ()
         */
        nonvirtual void AddField (const String& name, const String& value);

    public:
        /**
         *  \brief Gives the name just this one value, as in a Mapping: any values it had are gone
         *
         *  The field takes the place of the name's first one, or goes last if there was none - as URLSearchParams.set () does in a
         *  browser (https://url.spec.whatwg.org/#dom-urlsearchparams-set).
         *
         *  Both are given as they are, not percent-encoded: ComputeQueryString () does that.
         *
         *  \see AddField (), which gives the name one more value
         */
        nonvirtual void SetField (const String& name, const String& value);

    public:
        /**
         *  \brief Removes every field of that name
         */
        nonvirtual void RemoveFieldIfAny (const u8string& name);
        nonvirtual void RemoveFieldIfAny (const String& name); ///< \brief Removes every field of that name

    public:
        /**
         * Return Stroika string, but all ascii characters
         *  http://tools.ietf.org/html/rfc3986
         */
        nonvirtual String ComputeQueryString () const;

    public:
        /**
         *  \brief An order to sort by, or to use a Query as a key. It means nothing else, but agrees with operator==
         */
        nonvirtual strong_ordering operator<=> (const Query& rhs) const;

    public:
        /**
         *  \brief Do they have the same names and values, in the same order? In a different order, they are not equal
         *
         *  So "a=1&b=2" does not equal "b=2&a=1": most servers answer both the same way, but one may not, and a comparison must not
         *  take two different URIs for the same one (RFC 3986, section 6.1). Where you know that the order does not matter, compare
         *  the fields as Mappings:
         *      \code
         *          Mapping<String, String>{q1.GetFields ()} == Mapping<String, String>{q2.GetFields ()}
         *      \endcode
         *
         *  \note Before Stroika v3.0d27, the order did not count.
         */
        nonvirtual bool operator== (const Query& rhs) const;

    public:
        /**
         *  For debugging purposes: don't count on the format.
         *
         *  \note SensitiveData: masked by default - each value as '*' (an API key, a token...)
         *  @see Characters::ToString ()
         */
        nonvirtual String ToString (Characters::SensitiveData sensitiveData = Characters::eMaskSensitiveData) const;

    private:
        Containers::SequencedAssociation<String, String> fFields_;

    public:
        // DEPRECATED - kept only so code written for older Stroika versions keeps compiling
        [[deprecated ("Since Stroika v3.0d27 - use GetFields (), Lookup () or LookupAll (): of a name repeated, this has only the last "
                      "value")]] Containers::SequencedMapping<String, String>
        GetMap () const;
    };

    namespace Private_ {
        // for SensitiveData::eMaskSensitiveData: a password in the user info - what follows the first ':' of its encoded form
        // (RFC 3986's deprecated user:password) - as '*'
        UserInfo  MaskPassword (const UserInfo& userInfo);
        Authority MaskPassword (const Authority& authority);
    }

    /*
     *  See http://tools.ietf.org/html/rfc3986
     *  This doesn't encode an entire URL, just a particular field
     */
    u8string EncodeURLQueryStringField (const String& s);

    /**
     *  See https://tools.ietf.org/html/rfc3986#appendix-A for the meaning of encodeGenDelims/encodeSubDelims
     *
     *  When called with a String, the string is first UTF8 encoded.
     *
     *  This is mostly used INTERNALLY in parsing URLs, and probably should not be used otherwise.
     */
    struct [[nodiscard]] PCTEncodeOptions {
        // From https://tools.ietf.org/html/rfc3986#appendix-A
        // sub-delims    = "!" / "$" / "&" / "'" / "(" / ")" / "*" / "+" / "," / ";" / "="
        // gen-delims    = ":" / "/" / "?" / "#" / "[" / "]" / "@"
        // pchar         = unreserved / pct-encoded / sub-delims / ":" / "@"
        // we always allow 'unreserved'
        bool allowSubDelims        = false;
        bool allowGenDelims        = false;
        bool allowPChar            = false; // sub-delims + ":" / "@"
        bool allowFragOrQueryChars = false; // pchar / "/" / "?"
        bool allowPathCharacters = false; // COMPLICATED - I THINK this means sub-delims + '/' (@ and : maybe sometimes allowed, but I think always safe to encode)
        bool allowPCTEncoded = false; // the text is percent-encoded already: a %XX in it stays, and only another '%' is encoded
    };
    u8string PCTEncode (const u8string& s, const PCTEncodeOptions& options);
    u8string PCTEncode (const String& s, const PCTEncodeOptions& options);
    String   PCTEncode2String (const String& s, const PCTEncodeOptions& options);

    /**
     *  PCTDecode2String () takes the result of PCTDecode, and treats it as UTF8 text, and converts a String from that.
     *  The String overload takes text that is not all ASCII too (e.g. an IRI): it decodes the String's UTF8 encoding,
     *  so each %XX is one byte of that encoding.
     */
    u8string PCTDecode (const u8string& s);
    String   PCTDecode2String (const u8string& s);
    String   PCTDecode2String (const String& s);

}

namespace std {
    template <>
    class hash<Stroika::Foundation::IO::Network::UniformResourceIdentification::Host> {
    public:
        size_t operator() (const Stroika::Foundation::IO::Network::UniformResourceIdentification::Host& arg) const;
    };
}

/*
 ********************************************************************************
 ***************************** Implementation Details ***************************
 ********************************************************************************
 */
#include "UniformResourceIdentification.inl"

#endif /*_Stroika_Foundation_IO_Network_UniformResourceIdentification_h_*/
