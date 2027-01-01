/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#ifndef _Stroika_Foundation_DataExchange_XML_Namespace_h_
#define _Stroika_Foundation_DataExchange_XML_Namespace_h_ 1

#include "Stroika/Foundation/StroikaPreComp.h"

#include "Stroika/Foundation/Characters/String.h"
#include "Stroika/Foundation/Containers/Mapping.h"
#include "Stroika/Foundation/Containers/Sequence.h"
#include "Stroika/Foundation/DataExchange/XML/Common.h"
#include "Stroika/Foundation/IO/Network/URI.h"

namespace Stroika::Foundation::DataExchange::XML {

    using Characters::String;
    using Containers::Mapping;
    using Containers::Sequence;
    using IO::Network::URI;

    /**
     *  \brief used to specify default namespace, and any n: prefixes applicable to elements.
     * 
     *  \note default namespace does NOT apply to attributes, only element names...
     */
    struct NamespaceDefinitions {
    public:
        NamespaceDefinitions () = default;
        NamespaceDefinitions (const optional<URI>& defaultNamespace, const Mapping<String, URI>& prefixedNamespaces = {});
        NamespaceDefinitions (const Mapping<String, URI>& prefixedNamespaces);

    public:
        nonvirtual bool operator== (const NamespaceDefinitions&) const = default;

    public:
        nonvirtual optional<URI> GetDefaultNamespace () const;

    public:
        nonvirtual Mapping<String, URI> GetPrefixedNamespaces () const;

    public:
        /**
         */
        nonvirtual String ToString () const;

    private:
        optional<URI>        fDefaultNamespace_;
        Mapping<String, URI> fPrefixedNS_;
    };

    /**
     *  \brief An element's or attribute's name (local-name, not including a prefix), plus the namespace that name is in
     *
     *  Reading <x:Why xmlns:x="urn:example:why"/> gives {.fName = "Why", .fNamespace = "urn:example:why"}
     *
     *  \note similar to NamespaceDefinition, but this refers to elements which may or may not have an associated namespace.
     *
     *  \note The one-argument CTOR takes anything a String can be built from, so that a literal can be passed wherever
     *        a NameWithNamespace is wanted - Append ("kid"sv) - which C++ allows only because that is a single
     *        user-defined conversion.
     */
    struct NameWithNamespace {
        /**
         *  \brief The LOCAL name - "Why" for <x:Why>
         */
        String fName;

        /**
         *  \brief The namespace fName is in, however the document said so - nullopt for a name in no namespace
         *
         *  A namespace is its exact text: two are the same only if their text is, with nothing in it percent-encoded or decoded
         *  (https://www.w3.org/TR/xml-names/, section 2.3). So give the URI the text that the document has.
         *
         *  \par Example Usage
         *      \code
         *          // the namespace in <doc xmlns="http://example.com/a%20name"/>
         *          URI ns{"http://example.com/a%20name"sv};
         *          ns.As<String> ();                // "http://example.com/a%20name": the document's text. This is looked up, and written
         *          ns.As<String> (URI::ePlainText); // "http://example.com/a name": easier to read, but a different namespace
         *
         *          doc.GetRootElement ().GetName () == NameWithNamespace{ns, "doc"sv}; // true
         *      \endcode
         *
         *  \note A few namespaces do not keep their text, as a URI holds its path decoded (@see IO::Network::URI,
         *        "Percent-encoding"). An XPath or an attribute's name does not find these in a document that has them, and an
         *        element added in one of them is written with the other text:
         *      \code
         *          URI{"http://www.w3.org/2000/09/xmldsig#"sv}.As<String> (); // "http://www.w3.org/2000/09/xmldsig": drops a '#' or '?' at the end
         *          URI{"http://example.com/%7Ejoe"sv}.As<String> ();          // "http://example.com/~joe": the path did not need that escape (nor %2F)
         *          URI{"http://example.com/%c3%a9"sv}.As<String> ();          // "http://example.com/%C3%A9": escapes are written in uppercase
         *          URI{"http://example.com/a name"sv}.As<String> ();          // "http://example.com/a%20name": no URI may have a space (nor a '{')
         *      \endcode
         */
        optional<URI> fNamespace;

        template <Characters::IConvertibleToString NAME_TYPE>
        NameWithNamespace (NAME_TYPE&& name);
        NameWithNamespace (const optional<URI>& ns, const String& name);

        bool operator== (const NameWithNamespace& rhs) const = default;
#if qCompilerAndStdLib_explicitly_defaulted_threeway_warning_Buggy
        DISABLE_COMPILER_CLANG_WARNING_START ("clang diagnostic ignored \"-Wdefaulted-function-deleted\"")
#endif
        auto operator<=> (const NameWithNamespace& rhs) const = default;
#if qCompilerAndStdLib_explicitly_defaulted_threeway_warning_Buggy
        DISABLE_COMPILER_CLANG_WARNING_END ("clang diagnostic ignored \"-Wdefaulted-function-deleted\"")
#endif
        /**
         */
        nonvirtual String ToString () const;
    };

    /**
     *  Common 'name/namespace' combo used internally in XML.
     */
    inline const NameWithNamespace kXMLNS{"http://www.w3.org/2000/xmlns/"sv, "xmlns"sv};

    /**
     *  \brief NameWithNamespace::fNamespace for a name in NO namespace - which XML spells as an empty namespace name, and
     *         a document writes as xmlns="" where a default namespace would otherwise be in scope
     *
     *  Distinct from kInheritNamespace, which these two are named apart from each other to make unmissable: an element
     *  saying nothing about its namespace takes its parent's, where one saying kNoNamespace takes none at all. Say which
     *  with these, never with the optional<URI> underneath - which of them is nullopt is only history (@see
     *  kInheritNamespace), and neither reading of a bare nullopt would be obvious.
     *
     *  \par Example Usage
     *      \code
     *          // SOAP 1.1 has a Fault's own children unqualified (section 4.4), inside an Envelope that is not
     *          faultElt.Append (NameWithNamespace{kNoNamespace, "faultcode"sv}, "s:Client"sv);
     *      \endcode
     *
     *  \note An ATTRIBUTE is in no namespace unless it carries a prefix, whatever default is in scope (XML Namespaces,
     *        section 6.2) - so for an attribute this is what an unprefixed name means anyway.
     */
    inline const optional<IO::Network::URI> kNoNamespace{IO::Network::URI{}};

    /**
     *  \brief NameWithNamespace::fNamespace for a name in whatever namespace the element it is created under is in - the
     *         default, and what a name constructed without a namespace means
     *
     *  Unlike kNoNamespace this is not an XML notion at all: a document only ever says a namespace or none. It is a
     *  convenience for BUILDING one, most of whose elements are in the same namespace as their parent, and it is nullopt
     *  only because that is what every name built without a namespace has always meant.
     */
    inline const optional<IO::Network::URI> kInheritNamespace{};

}

/*
 ********************************************************************************
 ***************************** Implementation Details ***************************
 ********************************************************************************
 */
#include "Namespace.inl"

#endif /*_Stroika_Foundation_DataExchange_XML_Namespace_h_*/
