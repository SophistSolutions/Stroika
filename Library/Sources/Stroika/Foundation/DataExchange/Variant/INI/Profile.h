/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#ifndef _Stroika_Foundation_DataExchange_INI_Profile_h_
#define _Stroika_Foundation_DataExchange_INI_Profile_h_ 1

#include "Stroika/Foundation/StroikaPreComp.h"

#include "Stroika/Foundation/Characters/String.h"
#include "Stroika/Foundation/Common/Common.h"
#include "Stroika/Foundation/Containers/SequencedMapping.h"
#include "Stroika/Foundation/DataExchange/VariantValue.h"

/**
 *  \file
 */

namespace Stroika::Foundation::DataExchange::Variant::INI {

    using Containers::SequencedMapping;

    /**
     *  Each 'section' of an INI file consists of name/value pairs.
     */
    struct Section {
        /**
         *  In the order added - for a Profile Reader read, the file's order, which Writer writes back.
         */
        SequencedMapping<String, String> fProperties;

        bool operator== (const Section& rhs) const = default;

        /**
         *  @see Characters::ToString ();
         */
        nonvirtual String ToString () const;
    };

    /**
     *  An INI file is a series of sections - one of which maybe unnamed, and the remaining are named.
     */
    struct Profile {
        Section fUnnamedSection;

        /**
         *  In the order added, as Section::fProperties.
         */
        SequencedMapping<String, Section> fNamedSections;

        bool operator== (const Profile& rhs) const = default;

        /**
         *  @see Characters::ToString ();
         */
        nonvirtual String ToString () const;
    };

    /**
     *  Map back and forth between Profile object, and structured VariantValue. If the VariantValue is not
     *  in the format of a legal Profile, this function (arg VariantValue) will throw.
     */
    Profile      Convert (const VariantValue& v);
    VariantValue Convert (const Profile& p);

}

/*
 ********************************************************************************
 ***************************** Implementation Details ***************************
 ********************************************************************************
 */
#include "Profile.inl"

#endif /*_Stroika_Foundation_DataExchange_INI_Profile_h_*/
