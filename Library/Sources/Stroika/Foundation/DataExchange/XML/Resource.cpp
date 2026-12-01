/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#include "Stroika/Foundation/StroikaPreComp.h"

#include "Stroika/Foundation/Memory/BlockAllocated.h"

#include "Resource.h"

using namespace Stroika::Foundation;
using namespace Stroika::Foundation::Characters;
using namespace Stroika::Foundation::Containers;
using namespace Stroika::Foundation::DataExchange;
using namespace Stroika::Foundation::DataExchange::XML;
using namespace Stroika::Foundation::DataExchange::XML::Resource;

using Memory::MakeSharedPtr;

/*
 ********************************************************************************
 ********************************* Resource::Name *******************************
 ********************************************************************************
 */

String Name::ToString () const
{
    StringBuilder sb;
    sb << "{";
    if (fNamespace) {
        sb << "namespace: "sv << *fNamespace;
    }
    if (fPublicID) {
        sb << ", publicID: "sv << *fPublicID;
    }
    if (fSystemID) {
        sb << ", systemID: "sv << *fSystemID;
    }
    if (sb.size () > 3) {             // so a comma there
        sb.ShrinkTo (sb.size () - 2); // lose comma
    }
    sb << "}"sv;
    return sb;
}

/*
 ********************************************************************************
 ************************** Resource::MemoryResolver ****************************
 ********************************************************************************
 */

ResolverPtr MemoryResolver::New (const Iterable<Definition>& defs)
{
    struct R final : IResolverRep {
        R (const Iterable<Definition>& defs)
            : fDefs_{defs}
        {
        }
        virtual optional<Definition> Lookup (const Name& n) const override
        {
            // Treat namespaces and publicids as higher-priority matchers (because old code did in HealthFrame - but not sure of reason)
            for (auto i : fDefs_) {
                if (n.fNamespace != nullopt and n.fNamespace == i.fName.fNamespace) {
                    return i;
                }
                if (n.fPublicID != nullopt and n.fPublicID == i.fName.fPublicID) {
                    return i;
                }
            }
            for (auto i : fDefs_) {
                if (n.fSystemID != nullopt and n.fSystemID == i.fName.fSystemID) {
                    return i;
                }
            }
            return nullopt;
        }
        Iterable<Definition> fDefs_;
    };
    return ResolverPtr{MakeSharedPtr<R> (defs)};
}
