/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#include "Stroika/Foundation/StroikaPreComp.h"

#include "Stroika/Foundation/DataExchange/StructuredStreamEvents/ObjectReader.h"
#include "Stroika/Foundation/DataExchange/XML/SAXReader.h"
#include "Stroika/Foundation/Memory/BlockAllocated.h"

#include "Fault.h"

using namespace Stroika::Foundation;
using namespace Stroika::Foundation::Characters;
using namespace Stroika::Foundation::DataExchange;
using namespace Stroika::Foundation::DataExchange::StructuredStreamEvents;
using namespace Stroika::Foundation::IO;
using namespace Stroika::Foundation::IO::Network;
using namespace Stroika::Foundation::IO::Network::SOAP;

// Set to 1 to turn on aggressive noisy DbgTrace in this module
#define USE_NOISY_TRACE_IN_THIS_MODULE_ 0

/*
 ********************************************************************************
 ********************** Network::SOAP::Deserialize_Fault ************************
 ********************************************************************************
 */

optional<Fault> SOAP::Deserialize_Fault ([[maybe_unused]] const Streams::InputStream::Ptr<byte>& from)
{
#if qStroika_Foundation_DataExchange_XML_SupportParsing
    using namespace ObjectReader;
    static const Registry kSOAPTypeMapper_ = [] () -> Registry {
        //      using   namespace DataExchange::StructuredStreamEvents;
        Registry mapper;
        mapper.AddCommonType<String> ();
        mapper.AddCommonReader_Class<Fault> ({
            {Name{"faultcode"sv}, &Fault::faultcode},
            {Name{"faultstring"sv}, &Fault::faultstring},
        });
        return mapper;
    }();
    Fault result;
    try {
        IConsumerDelegateToContext ctx{kSOAPTypeMapper_,
                                       Memory::MakeSharedPtr<ReadDownToReader> (kSOAPTypeMapper_.MakeContextReader (&result), Name{"Fault"sv})};
#if qStroika_Foundation_DataExchange_StructuredStreamEvents_SupportTracing
        if constexpr (USE_NOISY_TRACE_IN_THIS_MODULE_) {
            ctx.fContext.fTraceThisReader = true;
        }
#endif
        XML::SAXParse (from, &ctx);

        return result;
    }
    catch (...) {
        // not a bug, but a feature...
        return nullopt;
    }
#else
    return nullopt;
#endif
}