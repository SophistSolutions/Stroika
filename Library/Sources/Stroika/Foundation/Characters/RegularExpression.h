/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#ifndef _Stroika_Foundation_Characters_RegularExpression_h_
#define _Stroika_Foundation_Characters_RegularExpression_h_ 1

#include "Stroika/Foundation/StroikaPreComp.h"

#include <regex>

#include "Stroika/Foundation/Characters/String.h"
#include "Stroika/Foundation/Containers/Sequence.h"

/**
 *  \file
 */

namespace Stroika::Foundation::Characters {

    /**
     *  \brief RegularExpression is a compiled regular expression which can be used to match on a String class
     *
     *  This class is a simple wrapper on the std::wregex class.
     */
    class RegularExpression {
    public:
        /**
         *  \note   We chose ECMAScript as a default, to match what stdC++ chose as the default.
         */
        enum class SyntaxType {
            /**
             *  http://en.cppreference.com/w/cpp/regex/ecmascript
             */
            eECMAScript = regex_constants::ECMAScript,

            /**
             *  https://pubs.opengroup.org/onlinepubs/9699919799/basedefs/V1_chap09.html#tag_09_03
             */
            eBasic = regex_constants::basic,

            /**
             * https://pubs.opengroup.org/onlinepubs/9699919799/basedefs/V1_chap09.html#tag_09_04
             */
            eExtended = regex_constants::extended,

            /**
             *  https://pubs.opengroup.org/onlinepubs/9699919799/utilities/awk.html#tag_20_06_13_04
             */
            eAwk = regex_constants::awk,

            /**
             *  https://pubs.opengroup.org/onlinepubs/9699919799/utilities/grep.html
             */
            eGrep  = regex_constants::grep,
            eEGrep = regex_constants::egrep,

            eDEFAULT = eECMAScript,
        };
        using SyntaxType::eAwk;
        using SyntaxType::eBasic;
        using SyntaxType::eECMAScript;
        using SyntaxType::eEGrep;
        using SyntaxType::eExtended;
        using SyntaxType::eGrep;

    public:
        /**
         *  \note RegularExpression {} creates a special regular expression that matches nothing.
         *  \note RegularExpression (String re) throws std::regex_error () if provided an invalid regular expression.
         *  \note The default syntax is ECMAScript.
         * 
         *  \par Example Usage
         *      \code
         *          // see http://en.cppreference.com/w/cpp/regex/ecmascript
         *          const auto kSingleWhitespaceChar = RegularExpression{"[[:space:]]"sv};
         *          const auto kSeriesOfWhitespaceCharacters = RegularExpression{"\\s+"sv};
         *      \endcode
         */
        explicit RegularExpression ();
        explicit RegularExpression (SyntaxType syntaxType, const String& re, CompareOptions co = eWithCase);
        explicit RegularExpression (const String& re, CompareOptions co = eWithCase);
        RegularExpression (const wregex& regEx);
        RegularExpression (wregex&& regEx);

    public:
        /**
         *   Predefined regular expression that matches nothing.
         *
         *   \note Never destroyed (Stroika_ATTRIBUTE_NEVER_DESTROYED), so it may be used even while statics are destroyed,
         *         after main returns
         *   \note Equivalent to
         *       \code
         *           const  RegularExpression   kMatchNone ("(?!)");   // OR
         *           const  RegularExpression   kMatchNoneAlternative{};
         *       \endcode
         */
        static const RegularExpression& kNONE;

    public:
        /**
         *   Predefined regular expression that matches anything.
         *
         *   \note Never destroyed (Stroika_ATTRIBUTE_NEVER_DESTROYED), so it may be used even while statics are destroyed,
         *         after main returns
         *   \note Equivalent to
         *       \code
         *           const  RegularExpression   kAny {".*"};
         *       \endcode
         */
        static const RegularExpression& kAny;

    public:
        nonvirtual const wregex& GetCompiled () const;

    private:
        wregex fCompiledRegExp_;

    public:
        // DEPRECATED - kept only so code written for older Stroika versions keeps compiling
        [[deprecated ("Since Stroika v3.0d14 - use SyntaxType before the regexp")]]
        explicit RegularExpression (const String& re, SyntaxType syntaxType, CompareOptions co = eWithCase)
            : RegularExpression (syntaxType, re, co)
        {
        }
    };
    Stroika_ATTRIBUTE_NEVER_DESTROYED inline const RegularExpression& RegularExpression::kNONE = *new RegularExpression{};
    Stroika_ATTRIBUTE_NEVER_DESTROYED inline const RegularExpression& RegularExpression::kAny  = *new RegularExpression{".*"sv};

    /**
     *  \brief One match of a RegularExpression in a String, as String::FindEachMatch () returns it: the text and position of its
     *         FULL match and of each of its SUBMATCHES.
     *
     *  The full match is what the whole pattern matched (std::regex's group 0); the submatches are what each parenthesized group
     *  matched, from group 1, in group order.
     *
     *  A position is {start, end}: Character indexes in the String searched, end one past the last Character - so SubString
     *  (start, end) of that String is the text. A group that took no part in the match (e.g. the first in "(a)|(b)" matching
     *  "b") has the text "" and no position (nullopt); a group that matched the empty string has the text "" and a position
     *  {start, start}.
     */
    class RegularExpressionMatch {
    public:
        /**
         *  \pre fullMatchPosition.first <= fullMatchPosition.second
         *  \pre subMatchPositions.size () == subMatches.size ()
         */
        RegularExpressionMatch (const String& fullMatch, pair<size_t, size_t> fullMatchPosition, const Containers::Sequence<String>& subMatches,
                                const Containers::Sequence<optional<pair<size_t, size_t>>>& subMatchPositions);

    public:
        /**
         *  \brief The full match's text: what the whole pattern matched.
         */
        nonvirtual String GetFullMatch () const;

    public:
        /**
         *  \brief The full match's {start, end} in the String searched: SubString (start, end) of that String is GetFullMatch ().
         *
         *  \pre made with positions - as FindEachMatch () makes it - not by a DEPRECATED constructor
         */
        nonvirtual pair<size_t, size_t> GetFullMatchPosition () const;

    public:
        /**
         *  \brief Each submatch's text, from group 1, in group order - "" for a group that took no part in the match.
         */
        nonvirtual Containers::Sequence<String> GetSubMatches () const;

    public:
        /**
         *  \brief Each submatch's {start, end} in the String searched, in the order of GetSubMatches () - nullopt for a group that
         *         took no part in the match.
         *
         *  \pre made with positions - as FindEachMatch () makes it - not by a DEPRECATED constructor
         */
        nonvirtual Containers::Sequence<optional<pair<size_t, size_t>>> GetSubMatchPositions () const;

    private:
        String                                               fFullMatch_;
        optional<pair<size_t, size_t>>                       fFullMatchPosition_; // nullopt only when made by a DEPRECATED constructor
        Containers::Sequence<String>                         fSubMatches_;
        Containers::Sequence<optional<pair<size_t, size_t>>> fSubMatchPositions_;

    public:
        // DEPRECATED - kept only so code written for older Stroika versions keeps compiling
        [[deprecated ("Since Stroika v3.0d26 - give the positions too, as FindEachMatch does")]]
        RegularExpressionMatch (const String& fullMatch, const Containers::Sequence<String>& subMatches = {})
            : fFullMatch_{fullMatch}
            , fSubMatches_{subMatches}
        {
        }
    };

    inline namespace Literals {
        /**
         *  \brief user defined literal for RegularExpression. These are always of type RegularExpression::SyntaxType::eDEFAULT (ie eECMAScript)
         * 
         *  \pre FOR 'char' overload, argument REQUIRES all text is ASCII (uses String::FromStringConstant)
         */
        RegularExpression operator""_RegEx (const char* str, size_t len);
        RegularExpression operator""_RegEx (const wchar_t* str, size_t len);
        RegularExpression operator""_RegEx (const char8_t* str, size_t len);
        RegularExpression operator""_RegEx (const char16_t* str, size_t len);
        RegularExpression operator""_RegEx (const char32_t* str, size_t len);
    }

}

/*
 ********************************************************************************
 ***************************** Implementation Details ***************************
 ********************************************************************************
 */
#include "RegularExpression.inl"

#endif /*_Stroika_Foundation_Characters_RegularExpression_h_*/
