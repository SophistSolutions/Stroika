/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#include "Stroika/Foundation/StroikaPreComp.h"

#include <bit>
#include <cinttypes>
#include <limits>
#include <random>

#if qStroika_Platform_POSIX
#include <sys/random.h>
#endif

#include "Stroika/Foundation/Characters/CString/Utilities.h"
#include "Stroika/Foundation/Characters/Format.h"
#include "Stroika/Foundation/DataExchange/CheckedConverter.h"
#include "Stroika/Foundation/DataExchange/DefaultSerializer.h"
#include "Stroika/Foundation/Memory/BLOB.h"

#include "GUID.h"

using namespace Stroika::Foundation;
using namespace Stroika::Foundation::Common;
using namespace Stroika::Foundation::Characters;

// Set to 1 to turn on aggressive noisy DbgTrace in this module
#define USE_NOISY_TRACE_IN_THIS_MODULE_ 0

#define G32 "%8" SCNx32
#define G16 "%4" SCNx16
#define G8 "%2" SCNx8

/*
 ********************************************************************************
 *********************************** Common::GUID *******************************
 ********************************************************************************
 */

Common::GUID Common::GUID::mk_ (const string& src)
{
    Common::GUID r;

    // Allow on parsing EITHER {} delimited, or not
    DISABLE_COMPILER_MSC_WARNING_START (4996) // MSVC SILLY WARNING ABOUT USING swscanf_s
    int nchars = -1;
    int nFields = ::sscanf (src.c_str (), "{" G32 "-" G16 "-" G16 "-" G8 G8 "-" G8 G8 G8 G8 G8 G8 "}%n", &r.Data1, &r.Data2, &r.Data3,
                            &r.Data4[0], &r.Data4[1], &r.Data4[2], &r.Data4[3], &r.Data4[4], &r.Data4[5], &r.Data4[6], &r.Data4[7], &nchars);
    if (nFields != 11 || nchars != 38) {
        nchars = -1;
        nFields = ::sscanf (src.c_str (), G32 "-" G16 "-" G16 "-" G8 G8 "-" G8 G8 G8 G8 G8 G8 "%n", &r.Data1, &r.Data2, &r.Data3,
                            &r.Data4[0], &r.Data4[1], &r.Data4[2], &r.Data4[3], &r.Data4[4], &r.Data4[5], &r.Data4[6], &r.Data4[7], &nchars);
    }
    DISABLE_COMPILER_MSC_WARNING_END (4996) // MSVC SILLY WARNING ABOUT USING swscanf_s
    if (nFields != 11 and nchars != 36) {
        static const auto kException_ = DataExchange::BadFormatException{"Badly formatted GUID"sv};
        Execution::Throw (kException_);
    }
    return r;
}

Common::GUID::GUID (const Memory::BLOB& src)
{
    if (src.size () != 16) {
        static const auto kException_ = DataExchange::BadFormatException{"GUID from BLOB must be 16 bytes"sv};
        Execution::Throw (kException_);
    }
    ::memcpy (this, src.begin (), 16);
}

Characters::String Common::GUID::ToString () const
{
    return "{:08x}-{:04x}-{:04x}-{:02x}{:02x}-{:02x}{:02x}{:02x}{:02x}{:02x}{:02x}"_f(Data1, Data2, Data3, Data4[0], Data4[1], Data4[2],
                                                                                      Data4[3], Data4[4], Data4[5], Data4[6], Data4[7]);
}

Common::GUID::operator Memory::BLOB () const
{
    Assert ((end () - begin ()) == 16);
    return Memory::BLOB{begin (), end ()};
}

Common::GUID Common::GUID::GenerateNew () noexcept
{
    // every random bit straight from the OS's cryptographically secure generator, as RFC 9562 asks: a pseudo-random engine
    // seeded from it makes no more different GUIDs than its seed has values
    Stroika_ATTRIBUTE_INDETERMINATE array<std::byte, 16> randomData;
#if qStroika_Platform_POSIX
    // getentropy, not random_device: libstdc++'s (as of g++ 16) draws from x86's RDSEED, retrying while it fails - slow where
    // it fails often, as on AMD Zen 5
#if qCompilerAndStdLib_MaybeUninitializedConstMember_Buggy
    bool haveRandomData = ::getentropy (randomData.data (), sizeof (randomData)) == 0;
#else
    bool haveRandomData = ::getentropy (randomData.data (), randomData.size ()) == 0; // fails only where Linux lacks getrandom (before 3.17)
#endif
#else
    bool haveRandomData = false;
#endif
    if (not haveRandomData) {
        random_device rd; // the standard library's nearest to the OS's generator (MSVC's is rand_s)
        static_assert (random_device::min () == 0 and random_device::max () == numeric_limits<uint32_t>::max ()); // 32 bits a draw
        randomData = bit_cast<array<std::byte, 16>> (array<uint32_t, 4>{rd (), rd (), rd (), rd ()});
    }
    // an RFC 9562 version 4 UUID: random but for its version and variant bits (in RFC 9562's byte order)
    randomData[6] = (randomData[6] & std::byte{0x0f}) | std::byte{0x40}; // version 4
    randomData[8] = (randomData[8] & std::byte{0x3f}) | std::byte{0x80}; // variant: RFC 9562
    return FromRFC9562Bytes (randomData);
}

/*
 ********************************************************************************
 ************** DataExchange::DefaultSerializer<Common::GUID> *******************
 ********************************************************************************
 */

Memory::BLOB DataExchange::DefaultSerializer<Common::GUID>::operator() (const Common::GUID& arg) const
{
    return Memory::BLOB{arg.begin (), arg.end ()};
}
