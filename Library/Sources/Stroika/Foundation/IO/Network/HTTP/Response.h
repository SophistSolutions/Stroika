/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#ifndef _Stroika_Foundation_IO_Network_HTTP_Response_h_
#define _Stroika_Foundation_IO_Network_HTTP_Response_h_ 1

#include "Stroika/Foundation/StroikaPreComp.h"

#include "Stroika/Foundation/Characters/SensitiveData.h"
#include "Stroika/Foundation/Characters/String.h"
#include "Stroika/Foundation/Common/Common.h"
#include "Stroika/Foundation/Common/Property.h"
#include "Stroika/Foundation/DataExchange/InternetMediaType.h"
#include "Stroika/Foundation/Debug/AssertExternallySynchronizedChecker.h"
#include "Stroika/Foundation/IO/Network/HTTP/Headers.h"
#include "Stroika/Foundation/IO/Network/HTTP/Status.h"
#include "Stroika/Foundation/IO/Network/URI.h"

/*
 *  \note Code-Status:  <a href="Code-Status.md#Late-Alpha">Late-Alpha</a>
 */

namespace Stroika::Foundation::IO::Network::HTTP {

    using Characters::String;
    using DataExchange::InternetMediaType;

    /**
     *  \note Satisfies Concepts:
     *      o   not copyable<Response>
     *      o   movable<Response>
     * 
     *  \note   \em Thread-Safety   <a href="Thread-Safety.md#C++-Standard-Thread-Safety">C++-Standard-Thread-Safety</a>
     */
    class Response {
        Stroika_PropertyOwner (Response);

    public:
        Response (const Response&) = delete;
        Response (Response&& src)  = default;
        Response (const optional<Headers>& initialHeaders = {});

    public:
        ~Response () = default;

    public:
        nonvirtual Response& operator= (const Response&)         = delete;
        nonvirtual Response& operator= (Response&& rhs) noexcept = default;

#if qStroika_Foundation_Debug_AssertExternallySynchronizedChecker_Enabled
    public:
        /**
         *  Allow users of the Headers object to have it share a 'assure externally synchronized' context.
         *
         *  \see AssertExternallySynchronizedChecker::SetAssertExternallySynchronizedCheckerContext
         */
        nonvirtual void SetAssertExternallySynchronizedCheckerContext (const shared_ptr<Debug::AssertExternallySynchronizedChecker::SharedContext>& sharedContext);
#endif

    public:
        /**
         *  Allow readonly access to the Headers object. This is just checked (assertions) for re-entrancy.
         *  It can be called in any state (during transaction or after).
         * 
         * \note - this returns an INTERNAL POINTER to the Response, so be SURE to remember this with respect to
         *         thread safety, and lifetime (thread safety checked/enforced in debug builds with SetAssertExternallySynchronizedCheckerContext);
         */
        Stroika_ReadOnlyProperty (const IO::Network::HTTP::Headers&, headers, GetHeaders_);

    public:
        /**
         *  Allow reference to the headers (modify access) - but do so in the context where we assure single threading
         *  and that this is only done while the transaction is in progress.
         * 
         * It is legal to call anytime before Flush. Illegal to call after flush. 
         * It is legal to call to replace existing headers values (the overload taking Headers).
         * 
         * \note - this returns an INTERNAL POINTER to the Response, so be SURE to remember this with respect to
         *         thread safety, and lifetime (thread safety checked/enforced in debug builds with SetAssertExternallySynchronizedCheckerContext);
         */
        nonvirtual IO::Network::HTTP::Headers& rwHeaders ();
        nonvirtual void                        rwHeaders (const IO::Network::HTTP::Headers& newHeaders); ///< \brief replace all the headers

    public:
        /**
         *  \brief the status. use statusAndOverrideReason to also specify a non-default status reason
         * 
         * The Default Status is 200 IO::Network::HTTP::StatusCodes::kOK.
         *
         * Setting the status clears any override reason.
         *
         * @see statusAndOverrideReason
         */
        Stroika_Property (Status, status, GetStatus_, SetStatus_);

    protected:
        using _StatusAndOverrideReason = tuple<Status, optional<String>>; // statusAndOverrideReason's type: Stroika_Property's T has no comma

    public:
        /**
         *  \brief Status value (OK), and status.item2 is an optional string override reason
         * 
         * The Default Status is 200 IO::Network::HTTP::StatusCodes::kOK.
         *
         * The overrideReason - if specified (not empty) will be used associated with the given status in the HTTP response, and otherwise one will
         * be automatically generated based on the status.
         */
        Stroika_Property (_StatusAndOverrideReason, statusAndOverrideReason, GetStatusAndOverrideReason_, SetStatusAndOverrideReason_);

    public:
        /**
         *  Access the HTTP request body Content-Type, if any given
         *  A short-hand, equivalent to fetching headers().contentType(), provided because this is such a commonly accessed part of Request.
         */
        Stroika_Property (optional<InternetMediaType>, contentType, GetContentType_, SetContentType_);

    public:
        /**
         *  \note SensitiveData: masked by default - passed on to its headers
         *  @see Characters::ToString ();
         */
        nonvirtual String ToString (Characters::SensitiveData sensitiveData = Characters::eMaskSensitiveData) const;

    private:
        nonvirtual const IO::Network::HTTP::Headers& GetHeaders_ () const;
        nonvirtual Status                            GetStatus_ () const;
        nonvirtual void                              SetStatus_ (Status newStatus);
        nonvirtual optional<InternetMediaType> GetContentType_ () const;
        nonvirtual void                        SetContentType_ (const optional<InternetMediaType>& newContentType);
        nonvirtual _StatusAndOverrideReason    GetStatusAndOverrideReason_ () const;
        nonvirtual void                        SetStatusAndOverrideReason_ (const _StatusAndOverrideReason& newStatusAndOverrideReason);

    protected:
        Stroika_ATTRIBUTE_NO_UNIQUE_ADDRESS Debug::AssertExternallySynchronizedChecker _fThisAssertExternallySynchronized;

    private:
        tuple<Status, optional<String>> fStatusAndOverrideReason_;
        IO::Network::HTTP::Headers      fHeaders_;
    };

}

/*
 ********************************************************************************
 ***************************** Implementation Details ***************************
 ********************************************************************************
 */
#include "Response.inl"

#endif /*_Stroika_Foundation_IO_Network_HTTP_Response_h_*/
