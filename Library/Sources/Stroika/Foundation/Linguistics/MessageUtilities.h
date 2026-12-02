/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#ifndef _Stroika_Foundation_Linguistics_MessageUtilities_h_
#define _Stroika_Foundation_Linguistics_MessageUtilities_h_ 1

#include "Stroika/Foundation/StroikaPreComp.h"

#include "Stroika/Foundation/Characters/String.h"
#include "Stroika/Foundation/Common/Common.h"
#include "Stroika/Foundation/Common/KeyValuePair.h"
#include "Stroika/Foundation/Containers/Sequence.h"
#include "Stroika/Foundation/Execution/Synchronized.h"

/**
 *
 *  \note Code-Status:  <a href="Code-Status.md#Alpha">Alpha</a>
 *
 * TODO:
 *      @todo   Very VERY primitive linguistic support, but this could easily evolve over time. Led has a bunch of
 *              linguistic code I could move here, and I'm sure I could dig up more...
 */

namespace Stroika::Foundation::Linguistics::MessageUtilities {

    using Characters::String;
    using Common::KeyValuePair;

    struct IRep {
        virtual ~IRep ()                                                                                                         = default;
        virtual bool                           AppliesToThisLocale (const locale& l) const                                       = 0;
        virtual pair<String, optional<String>> RemoveTrailingSentencePunctuation (const String& msg) const                       = 0;
        virtual String                         PluralizeNoun (const String& s, const optional<String>& sPlural, int count) const = 0;
        virtual String                         MakeNounSingular (const String& s) const                                          = 0;
    };

    /**
     */
    struct Impl_en : IRep {
        virtual bool                           AppliesToThisLocale (const locale& l) const override;
        virtual pair<String, optional<String>> RemoveTrailingSentencePunctuation (const String& msg) const override;
        virtual String                         PluralizeNoun (const String& s, const optional<String>& sPlural, int count) const override;
        virtual String                         MakeNounSingular (const String& s) const override;
    };

    /*
     *  Maps locales to MessageUtilities instances, that can be used to linguistically specifically update a message
     * 
     *  \note - methods come in two versions - one that takes a locale, and one that doesn't. If the locale is omitted,
     *          the default locale - locale{} - is used.
     * 
     *  \par Example Usage
     *      \code
     *          s = Linguistics::MessageUtilities::Manager::sThe.RemoveTrailingSentencePunctuation (s)
     *      \endcode
     * 
     *  \note   \em Thread-Safety   <a href="Thread-Safety.md#Internally-Synchronized-Thread-Safety">Internally-Synchronized-Thread-Safety</a>
     */
    class Manager {
    public:
        /**
         *  The Manager Stroika uses (exception messages, Date and Duration text). Assigning to it replaces it - internally
         *  synchronized: safe at any time, from any thread, even while others use it (a call under way finishes with the old
         *  handlers).
         *
         *  \par Example Usage
         *      \code
         *          // French where the locale is French (MyFrenchMessageUtilities_, an IRep), and English otherwise, as before
         *          using namespace Linguistics::MessageUtilities;
         *          Manager::sThe =
         *              Manager{Containers::Sequence<shared_ptr<const IRep>>{Memory::MakeSharedPtr<MyFrenchMessageUtilities_> ()}};
         *      \endcode
         */
        static Manager sThe;

    public:
        /**
         *  With no handlers given, every locale gets the English one (@see LookupHandler). A copy shares src's handlers.
         */
        constexpr Manager () = default;
        Manager (const Containers::Sequence<shared_ptr<const IRep>>& utilObjs);
        Manager (const Manager& src);

    public:
        /**
         *  Replaces this Manager's handlers with rhs's. Internally synchronized: safe at any time, from any thread, even while
         *  others use this one - a call under way finishes with the old handlers.
         */
        nonvirtual Manager& operator= (const Manager& rhs);

    public:
        /**
         *  Return a legal handler to use - even if before or after main. But prefer picking one based on the current
         *  locale (or argument locale) and what is installed with Configuration if its available.
         *
         *  This is generally unneeded, as you can call MakeNounSingular, RemoveTrailingSentencePunctuation directly (below).
         *  But if you have to make many calls in a row, caching the 'shared_ptr<const IRep>' - locale specific object - can improve
         *  performance.
         *
         *  \note   \em Thread-Safety   <a href="Thread-Safety.md#Internally-Synchronized-Thread-Safety">Internally-Synchronized-Thread-Safety</a>
         */
        nonvirtual shared_ptr<const IRep> LookupHandler (const locale& l = locale{}) const;

    public:
        /**
         *  Uses a MessageUtilities based on the current thread's locale, if called between the start and end of main, and
         *  otherwise uses an arbitrary one.
         * 
         *  \par Example Usage
         *      \code
         *          s = Linguistics::MessageUtilities::Manager::sThe.RemoveTrailingSentencePunctuation (s)
         *      \endcode
         */
        nonvirtual pair<String, optional<String>> RemoveTrailingSentencePunctuation (const String& msg) const;
        nonvirtual pair<String, optional<String>> RemoveTrailingSentencePunctuation (const locale& l, const String& msg) const;

    public:
        /**
         *  Implement current-ui-language-specific noun-pluralization logic for the given noun string (assuming the count of that noun
         *  is given (english rules - if count != 1 - append s, but we don't want that logic to proliferate through the app, so
         *  its easier to localize.
         *
         *  The variation with two strings - the second one is the explicit plural - just plugged in if the count is non-zero
         */
        nonvirtual String PluralizeNoun (const String& s, int count = 1000) const;
        nonvirtual String PluralizeNoun (const String& s, const String& sPlural, int count) const;
        nonvirtual String PluralizeNoun (const locale& l, const String& s, int count = 1000) const;
        nonvirtual String PluralizeNoun (const locale& l, const String& s, const String& sPlural, int count) const;

    public:
        /**
         * Take argument string (assumed noun) munge it so its singular (if it happened to have been plural).
         */
        nonvirtual String MakeNounSingular (const locale& l, const String& s) const;
        nonvirtual String MakeNounSingular (const String& s) const;

    private:
        struct Rep_;

    private:
        // The rep - made on first use, for a default-constructed Manager
        nonvirtual shared_ptr<const Rep_> GetRep_ () const;

    private:
        mutable Execution::Synchronized<shared_ptr<const Rep_>, Execution::SynchronizedSupport::DefaultTraits<Execution::SpinLock>> fRep_;
    };
    inline constinit Manager Manager::sThe;

}

/*
 ********************************************************************************
 ***************************** Implementation Details ***************************
 ********************************************************************************
 */
#include "MessageUtilities.inl"

#endif /*_Stroika_Foundation_Linguistics_MessageUtilities_h_*/
