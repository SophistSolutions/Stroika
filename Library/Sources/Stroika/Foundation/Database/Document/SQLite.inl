/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */

#include "Stroika/Foundation/Debug/Cast.h"

namespace Stroika::Foundation::Database::Document::SQLite {

#if qStroika_HasComponent_sqlite
    /*
     ********************************************************************************
     ****************************** SQLite::CompiledOptions *************************
     ********************************************************************************
     */

    inline constexpr CompiledOptions CompiledOptions::kThe{
#ifdef SQLITE_ENABLE_NORMALIZE
        .ENABLE_NORMALIZE = true
#else
        .ENABLE_NORMALIZE = false
#endif
#ifdef SQLITE_THREADSAFE
        ,
        .THREADSAFE = SQLITE_THREADSAFE
#elif defined(THREADSAFE)
        ,
        .THREADSAFE = THREADSAFE
#else
        , .THREADSAFE = 1
#endif
    };

    /*
     ********************************************************************************
     ****************************** SQLite::Connection::Ptr *************************
     ********************************************************************************
     */

    inline Connection::Ptr::Ptr (const Ptr& src)
        : Ptr{Debug::UncheckedDynamicPointerCast<IRep> (src)}
    {
    }
    inline Connection::Ptr::Ptr (nullptr_t)
        : Ptr{shared_ptr<IRep>{nullptr}}
    {
    }
    inline Connection::Ptr& Connection::Ptr::operator= (const Ptr& src)
    {
        inherited::operator= (src);
        return *this;
    }
    inline Connection::Ptr& Connection::Ptr::operator= (Ptr&& src) noexcept
    {
        inherited::operator= (move (src));
        return *this;
    }
    inline Connection::IRep* Connection::Ptr::operator->() const noexcept
    {
        return Debug::UncheckedDynamicPointerCast<IRep> (*this).get ();
    }
    inline Duration Connection::Ptr::GetBusyTimeout_ () const
    {
        RequireNotNull (this->operator->());
        return this->operator->()->GetBusyTimeout ();
    }
    inline void Connection::Ptr::SetBusyTimeout_ (const Duration& timeout)
    {
        RequireNotNull (this->operator->());
        this->operator->()->SetBusyTimeout (timeout);
    }
    inline JournalModeType Connection::Ptr::GetJournalMode_ () const
    {
        RequireNotNull (this->operator->());
        return this->operator->()->GetJournalMode ();
    }
    inline void Connection::Ptr::SetJournalMode_ (JournalModeType newJournalMode)
    {
        RequireNotNull (this->operator->());
        this->operator->()->SetJournalMode (newJournalMode);
    }
    inline void Connection::Ptr::Exec (const String& sql)
    {
        this->operator->()->Exec (sql);
    }
#endif

}
