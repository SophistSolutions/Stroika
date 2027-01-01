/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */

namespace Stroika::Foundation::DataExchange::Variant::CharacterDelimitedLines {

    /*
     ********************************************************************************
     ******************** CharacterDelimitedLines::Reader ***************************
     ********************************************************************************
     */

#if qCompilerAndStdLib_default_member_initializer_needed_within_enclosing_class_Buggy
    inline Reader::Reader ()
        : Reader{Options{}}
    {
    }
#endif
    inline Iterable<Sequence<String>> Reader::ReadMatrix (const Traversal::Iterable<Characters::Character>& in) const
    {
        return ReadMatrix (_ToCharacterReader (in));
    }
    inline Iterable<Sequence<String>> Reader::ReadMatrix (istream& in) const
    {
        return ReadMatrix (_ToByteReader (in));
    }
    inline Iterable<Sequence<String>> Reader::ReadMatrix (wistream& in) const
    {
        return ReadMatrix (_ToCharacterReader (in));
    }

    //////////////////////////// DEPRECATED BELOW.../////////////////////////////
    inline Reader::Reader (const Set<Character>& columnDelimiters, bool trimTokens)
        : Reader{Options{.fColumnDelimiters = columnDelimiters, .fMergeDelimiters = true, .fQuoteCharacter = nullopt, .fTrimTokens = trimTokens}}
    {
    }

}
