/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */

namespace Stroika::Foundation::Database::Document {

    /*
     ********************************************************************************
     ********************* Document::FilterElements::Comparison *********************
     ********************************************************************************
     */

    template <FilterElements::Relation RELATION>
    inline bool FilterElements::Comparison<RELATION>::Matches (const Database::Document::Document& doc) const
    {
        return Private_::Matches (RELATION, fLHS, fRHS, doc);
    }
    template <FilterElements::Relation RELATION>
    inline String FilterElements::Comparison<RELATION>::ToString () const
    {
        return Private_::ToString (RELATION, fLHS, fRHS);
    }

    /*
     ********************************************************************************
     ******************************* Document::Filter *******************************
     ********************************************************************************
     */

    inline Sequence<FilterElements::Operation> Filter::GetConjunctionOperations () const
    {
        return fConjunction_;
    }

}
