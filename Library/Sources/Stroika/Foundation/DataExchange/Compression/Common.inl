/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */

namespace Stroika::Foundation::DataExchange::Compression {

    /*
     ********************************************************************************
     ************************ DataExchange::Compression::Ptr ************************
     ********************************************************************************
     */

    inline Ptr::Ptr (const shared_ptr<IRep>& s)
        : shared_ptr<IRep>{s}
    {
    }
    inline Ptr::Ptr (shared_ptr<IRep>&& s) noexcept
        : shared_ptr<IRep>{move (s)}
    {
    }
    inline InputStream::Ptr<byte> Ptr::Transform (const InputStream::Ptr<byte>& src)
    {
        RequireNotNull (get ());
        return get ()->Transform (src);
    }
    inline BLOB Ptr::Transform (const BLOB& src)
    {
        InputStream::Ptr<byte> in     = src.As<InputStream::Ptr<byte>> ();
        BLOB                   result = Transform (in).ReadAll ();
        if (in.ReadBlocking ().has_value ()) { // the compressed data ended where the stream did, so a byte left is not part of it
            Execution::Throw (DataExchange::BadFormatException{"Data follows the end of the compressed data"sv});
        }
        return result;
    }
    inline auto Ptr::GetStats () const -> optional<Stats>
    {
        RequireNotNull (get ());
        return get ()->GetStats ();
    }

}
