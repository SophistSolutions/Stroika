/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */

namespace Stroika::Frameworks::WebServer {

    /*
     ********************************************************************************
     ********************* Framework::WebServer::Response ***************************
     ********************************************************************************
     */

    inline bool Response::GetAutoComputeETag_ () const
    {
        Debug::AssertExternallySynchronizedChecker::ReadContext declareContext{_fThisAssertExternallySynchronized};
        return fETagDigester_.has_value ();
    }
    inline void Response::SetAutoComputeETag_ (bool autoComputeETagValue)
    {
        Debug::AssertExternallySynchronizedChecker::WriteContext declareContext{_fThisAssertExternallySynchronized};
        Require (state () == State::ePreparingHeaders);
        Require (fBodyRawStreamLength_ == 0);
        if (autoComputeETagValue) {
            fETagDigester_ = ETagDigester_{};
        }
        else {
            fETagDigester_ = nullopt;
        }
    }
    inline optional<size_t> Response::GetAutomaticTransferChunkSize_ () const
    {
        Debug::AssertExternallySynchronizedChecker::ReadContext declareContext{_fThisAssertExternallySynchronized};
        return fAutoTransferChunkSize_;
    }
    inline void Response::SetAutomaticTransferChunkSize_ (const optional<size_t>& automaticTransferChunkSizeValue)
    {
        Debug::AssertExternallySynchronizedChecker::WriteContext declareContext{_fThisAssertExternallySynchronized};
        Require (state () == State::ePreparingHeaders);
        fAutoTransferChunkSize_ = automaticTransferChunkSizeValue;
    }
    inline optional<HTTP::ContentEncodings> Response::GetBodyEncoding_ () const
    {
        Debug::AssertExternallySynchronizedChecker::ReadContext declareContext{_fThisAssertExternallySynchronized};
        return fBodyEncoding_;
    }
    inline void Response::SetBodyEncoding_ (const optional<HTTP::ContentEncodings>& bodyEncodingValue)
    {
        Debug::AssertExternallySynchronizedChecker::WriteContext declareContext{_fThisAssertExternallySynchronized};
        fBodyEncoding_ = bodyEncodingValue;
    }
    inline bool Response::GetChunkedTransferMode_ () const
    {
        Debug::AssertExternallySynchronizedChecker::ReadContext declareContext{_fThisAssertExternallySynchronized};
        auto                                                    te = headers ().transferEncoding ();
        return te and te->Contains (HTTP::TransferEncoding::kChunked);
    }
    inline Characters::CodeCvt<> Response::GetCodeCvt_ () const
    {
        Debug::AssertExternallySynchronizedChecker::ReadContext declareContext{_fThisAssertExternallySynchronized};
        if (fCodeCvt_ == nullopt) {
            Debug::AssertExternallySynchronizedChecker::WriteContext declareContext2{const_cast<Response*> (this)->_fThisAssertExternallySynchronized};
            // https://github.com/SophistSolutions/Stroika/issues/1115 (STK-983)
            fCodeCvt_ = Characters::CodeCvt<>{fCodePage_};
        }
        return *fCodeCvt_;
    }
    inline Characters::CodePage Response::GetCodePage_ () const
    {
        Debug::AssertExternallySynchronizedChecker::ReadContext declareContext{_fThisAssertExternallySynchronized};
        return fCodePage_;
    }
    inline void Response::SetCodePage_ (const Characters::CodePage& codePageValue)
    {
        Debug::AssertExternallySynchronizedChecker::WriteContext declareContext{_fThisAssertExternallySynchronized};
        Require (headersCanBeSet ());
        Require (fBodyRawStreamLength_ == 0);
        bool diff  = fCodePage_ != codePageValue;
        fCodePage_ = codePageValue;
        if (diff) {
            if (auto ct = headers ().contentType ()) {
                rwHeaders ().contentType (AdjustContentTypeForCodePageIfNeeded_ (*ct));
            }
            fCodeCvt_ = nullopt;
        }
    }
    inline optional<InternetMediaType> Response::GetContentType_ () const
    {
        Debug::AssertExternallySynchronizedChecker::ReadContext declareContext{_fThisAssertExternallySynchronized};
        return headers ().contentType ();
    }
    inline void Response::SetContentType_ (const optional<InternetMediaType>& contentTypeValue)
    {
        Debug::AssertExternallySynchronizedChecker::WriteContext declareContext{_fThisAssertExternallySynchronized};
        rwHeaders ().contentType (contentTypeValue);
    }
    inline bool Response::GetHasEntityBody_ () const
    {
        Debug::AssertExternallySynchronizedChecker::ReadContext declareContext{_fThisAssertExternallySynchronized};
        if (fHeadMode_) {
            return false;
        }
        if (status () == HTTP::StatusCodes::kNotModified) {
            return false;
        }
        return fBodyRawStreamLength_ > 0; //??? - better way to tell???
    }
    inline bool Response::GetHeadersCanBeSet_ () const
    {
        Debug::AssertExternallySynchronizedChecker::ReadContext declareContext{_fThisAssertExternallySynchronized};
        return fState_ == State::ePreparingHeaders;
    }
    inline bool Response::GetHeadMode_ () const
    {
        Debug::AssertExternallySynchronizedChecker::ReadContext declareContext{_fThisAssertExternallySynchronized};
        return fHeadMode_;
    }
    inline void Response::SetHeadMode_ (bool headModeValue)
    {
        Debug::AssertExternallySynchronizedChecker::WriteContext declareContext{_fThisAssertExternallySynchronized};
        Require (fState_ == State::ePreparingHeaders);
        if (headModeValue) {
            fHeadMode_ = true;
        }
        else {
            Require (fHeadMode_ == headModeValue);
        }
    }
    inline optional<URI> Response::GetLocation_ () const
    {
        Debug::AssertExternallySynchronizedChecker::ReadContext declareContext{_fThisAssertExternallySynchronized};
        return headers ().location ();
    }
    inline void Response::SetLocation_ (const optional<URI>& locationValue)
    {
        Debug::AssertExternallySynchronizedChecker::WriteContext declareContext{_fThisAssertExternallySynchronized};
        rwHeaders ().location (locationValue);
    }
    inline bool Response::GetResponseAborted_ () const
    {
        Debug::AssertExternallySynchronizedChecker::ReadContext declareContext{_fThisAssertExternallySynchronized};
        return fAborted_;
    }
    inline bool Response::GetResponseCompleted_ () const
    {
        Debug::AssertExternallySynchronizedChecker::ReadContext declareContext{_fThisAssertExternallySynchronized};
        return fState_ == State::eCompleted;
    }
    inline bool Response::GetResponseStatusSent_ () const
    {
        Debug::AssertExternallySynchronizedChecker::ReadContext declareContext{_fThisAssertExternallySynchronized};
        return fState_ != State::ePreparingHeaders;
    }
    inline auto Response::GetState_ () const -> State
    {
        Debug::AssertExternallySynchronizedChecker::ReadContext declareContext{_fThisAssertExternallySynchronized};
        return fState_;
    }
    inline HTTP::Headers& Response::rwHeaders ()
    {
        Require (headersCanBeSet ());
        return inherited::rwHeaders ();
    }
    inline void Response::rwHeaders (const HTTP::Headers& newHeaders)
    {
        Require (headersCanBeSet ());
        inherited::rwHeaders (newHeaders);
    }
    inline Status Response::GetStatus_ () const
    {
        return inherited::status ();
    }
    inline void Response::SetStatus_ (Status newStatus)
    {
        Require (not responseStatusSent ());
        inherited::status (newStatus);
    }
    inline auto Response::GetStatusAndOverrideReason_ () const -> _StatusAndOverrideReason
    {
        return inherited::statusAndOverrideReason ();
    }
    inline void Response::SetStatusAndOverrideReason_ (const tuple<Status, optional<String>>& newStatusAndOverrideReason)
    {
        Require (not responseStatusSent ());
        inherited::statusAndOverrideReason (newStatusAndOverrideReason);
    }

    template <Characters::IConvertibleToString T>
    inline void Response::write (T&& s)
    {
        if constexpr (Common::IAnyOf<T, String&&, String>) {
            write (static_cast<const String&> (s));
        }
        else {
            write (String{s});
        }
    }
    inline void Response::write (const TypedBLOB& b)
    {
        this->contentType (b.fType);
        this->write (b.fData);
    }
    template <typename CHAR_T, typename... ARGS>
    inline void Response::write (const FormatString<CHAR_T>& f, ARGS&&... args)
    {
        write (f (args...));
    }
    template <Characters::IFormatLiteral FORMAT_LITERAL, typename... ARGS>
    inline void Response::write (const FORMAT_LITERAL& f, ARGS&&... args)
    {
        FORMAT_LITERAL::template CheckArgs<ARGS...> ();
        write (static_cast<const FormatString<wchar_t>&> (f), forward<ARGS> (args)...);
    }
    inline void Response::writeln (const String& e)
    {
        Debug::AssertExternallySynchronizedChecker::WriteContext declareContext{_fThisAssertExternallySynchronized};
        constexpr wchar_t                                        kEOL[] = L"\r\n";
        write (e);
        write (span{std::begin (kEOL), std::end (kEOL) - 1});
    }

}

namespace Stroika::Frameworks::WebServer {
    Foundation::Common::StroikaNaming EnumNamingRule (Response::State);
}
