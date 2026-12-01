/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */

// Comment this in to turn on aggressive noisy DbgTrace in this module - though its Format.h include below then makes an include
// cycle: Format.h includes ToString.h, which (through Number.h and DataExchange/BadFormatException.h) includes Exceptions.h
//#define   Stroika_Foundation_Execution_Exceptions_USE_NOISY_TRACE_IN_THIS_MODULE_       1

#if Stroika_Foundation_Execution_Exceptions_USE_NOISY_TRACE_IN_THIS_MODULE_
#include "Stroika/Foundation/Characters/Format.h"
#include "Stroika/Foundation/Debug/Trace.h"
#endif

namespace Stroika::Foundation::Execution {

    namespace Private_::SystemErrorExceptionPrivate_ {
        Characters::String mkMsg_ (error_code errCode);
        Characters::String mkCombinedMsg_ (error_code errCode, const Characters::String& message);

        /*
         *  Shared by both TranslateException_ overloads - message is nullptr when the caller had none.
         *  The set of promotions implemented here is the one DOCUMENTED as guaranteed in Exceptions.h
         *  (@see ThrowError) - keep the two in sync.
         */
        void ThrowTranslatedExceptionIfNeeded_ (error_code errCode, const Characters::String* message = nullptr);
    }

    // forward declare for use below....to avoid #include of Thread.h
    namespace Thread {
        void CheckForInterruption ();
    }

    /*
     ********************************************************************************
     ******************************** ExceptionStringHelper *************************
     ********************************************************************************
     */

    inline Characters::String ExceptionStringHelper::GetBasicErrorMessage () const
    {
        return fRawErrorMessage_;
    }
    inline Characters::String ExceptionStringHelper::GetFullErrorMessage () const
    {
        EnsureBuilt_ ();
        return fFullErrorMessage_;
    }
    inline optional<Containers::Stack<Activity<>>> ExceptionStringHelper::GetActivities () const
    {
        return fActivities_;
    }
    template <>
    inline wstring ExceptionStringHelper::As () const
    {
        EnsureBuilt_ ();
        return fFullErrorMessage_.As<wstring> ();
    }
    template <>
    inline Characters::String ExceptionStringHelper::As () const
    {
        EnsureBuilt_ ();
        return fFullErrorMessage_;
    }
    inline const char* ExceptionStringHelper::_PeekAtNarrowSDKString () const
    {
        EnsureBuilt_ ();
        return fSDKCharString_.c_str ();
    }

    /*
     ********************************************************************************
     ********************************** Exception ***********************************
     ********************************************************************************
     */

    template <derived_from<exception> BASE_EXCEPTION>
    inline Exception<BASE_EXCEPTION>::Exception (const Characters::String& reasonForError)
        requires (default_initializable<BASE_EXCEPTION>)
        : ExceptionStringHelper{reasonForError}
        , inherited{}
    {
    }
    template <derived_from<exception> BASE_EXCEPTION>
    inline Exception<BASE_EXCEPTION>::Exception (const Characters::String& reasonForError)
        requires (not default_initializable<BASE_EXCEPTION> and constructible_from<BASE_EXCEPTION, const char*>)
        : ExceptionStringHelper{reasonForError}
        , inherited{""} // BASE needs a what_arg; its value is irrelevant since what () is overridden
    {
    }
    template <derived_from<exception> BASE_EXCEPTION>
    template <typename... BASE_EXCEPTION_ARGS>
    inline Exception<BASE_EXCEPTION>::Exception (const Characters::String& reasonForError, BASE_EXCEPTION_ARGS... baseExceptionArgs)
        : ExceptionStringHelper{reasonForError}
        , inherited{forward<BASE_EXCEPTION_ARGS> (baseExceptionArgs)...}
    {
    }
    template <derived_from<exception> BASE_EXCEPTION>
    const char* Exception<BASE_EXCEPTION>::what () const noexcept
    {
        return _PeekAtNarrowSDKString ();
    }

    /*
     ********************************************************************************
     ******************* RuntimeErrorException [[deprecated]] ***********************
     ********************************************************************************
     */

    /**
     *  \deprecated Since Stroika v3.0d25 - say Execution::Exception<runtime_error>, or whichever std exception type you
     *              actually mean (Exception<logic_error>, Exception<out_of_range>, ...). Since v3.0d25
     *              Exception<> supplies the base's what_arg itself, so this added nothing but a name - and a
     *              misleading one whenever BASE_EXCEPTION was not in fact a runtime_error.
     */
    template <derived_from<exception> BASE_EXCEPTION = runtime_error>
    class [[deprecated ("Since Stroika v3.0d25 - use Execution::Exception<runtime_error>")]] RuntimeErrorException
        : public Exception<BASE_EXCEPTION> {
    public:
        RuntimeErrorException (const Characters::String& msg)
            : Exception<BASE_EXCEPTION>{msg}
        {
        }
    };

    /*
     ********************************************************************************
     ******************************* NestedException ********************************
     ********************************************************************************
     */

    inline NestedException::NestedException (const Characters::String& msg, const exception_ptr& basedOnException)
        : Execution::Exception<runtime_error>{msg}
        , fBasedOnException{basedOnException}
    {
    }

    /*
     ********************************************************************************
     ***************************** SystemErrorException *****************************
     ********************************************************************************
     */

    inline SystemErrorException::SystemErrorException (error_code errCode)
        : SystemErrorException{errCode, Private_::SystemErrorExceptionPrivate_::mkMsg_ (errCode)}
    {
    }
    inline SystemErrorException::SystemErrorException (error_code errCode, const Characters::String& message)
        : inherited{Private_::SystemErrorExceptionPrivate_::mkCombinedMsg_ (errCode, message), errCode}
    {
    }
    inline SystemErrorException::SystemErrorException (int ev, const std::error_category& ecat)
        : SystemErrorException{error_code{ev, ecat}}
    {
    }
    inline SystemErrorException::SystemErrorException (int ev, const std::error_category& ecat, const Characters::String& message)
        : SystemErrorException{error_code{ev, ecat}, message}
    {
    }

    /*
     ********************************************************************************
     ******************************** ThrowPOSIXErrNo *******************************
     ********************************************************************************
     */

    inline void ThrowPOSIXErrNo (errno_t errNo)
    {
#if Stroika_Foundation_Execution_Exceptions_USE_NOISY_TRACE_IN_THIS_MODULE_
        using namespace Characters::Literals;
        Debug::TraceContextBumper tctx{"Execution::ThrowPOSIXErrNo", "{}"_f, errNo};
#endif
        Require (errNo != 0);
#if qStroika_Platform_POSIX
        error_code ec{errNo, system_category ()};
#else
        error_code ec{errNo, generic_category ()};
#endif
        ThrowError (ec);
    }

    /*
     ********************************************************************************
     ************************* ThrowPOSIXErrNoIfNegative ****************************
     ********************************************************************************
     */

    template <typename INT_TYPE>
    inline INT_TYPE ThrowPOSIXErrNoIfNegative (INT_TYPE returnCode)
    {
        if (returnCode < 0) [[unlikely]] {
            ThrowPOSIXErrNo (errno);
        }
        return returnCode;
    }

    /*
     ********************************************************************************
     ******************************** ThrowSystemErrNo ******************************
     ********************************************************************************
     */

    inline void ThrowSystemErrNo (int sysErr)
    {
#if Stroika_Foundation_Execution_Exceptions_USE_NOISY_TRACE_IN_THIS_MODULE_
        using namespace Characters::Literals;
        Debug::TraceContextBumper tctx{"Execution::ThrowSystemErrNo", "{}"_f, sysErr};
#endif
        Require (sysErr != 0);
#if qStroika_Platform_Windows
        ThrowError (error_code{sysErr, Platform::Windows::Win32_error_category ()}); // system_category (), plus what Microsoft's misses
#else
        ThrowError (error_code{sysErr, system_category ()});
#endif
    }

    /*
     ********************************************************************************
     ************************************ ThrowError ********************************
     ********************************************************************************
     */

    [[noreturn]] inline void ThrowError (error_code ec)
    {
        Require (ec != error_code{});
        Private_::SystemErrorExceptionPrivate_::ThrowTranslatedExceptionIfNeeded_ (ec); // [[noreturn]] for the promoted conditions
        Throw (SystemErrorException{ec});
    }
    [[noreturn]] inline void ThrowError (error_code ec, const Characters::String& message)
    {
        Require (ec != error_code{});
        Private_::SystemErrorExceptionPrivate_::ThrowTranslatedExceptionIfNeeded_ (ec, &message); // [[noreturn]] for the promoted conditions
        Throw (SystemErrorException{ec, message});
    }
    [[noreturn]] inline void ThrowError (errc ec)
    {
        Require (ec != errc{}); // errc has no zero enumerator, so errc{} is never a real error
        ThrowError (make_error_code (ec));
    }
    [[noreturn]] inline void ThrowError (errc ec, const Characters::String& message)
    {
        Require (ec != errc{});
        ThrowError (make_error_code (ec), message);
    }

    /*
     ********************************************************************************
     ****************************** ThrowSystemErrNo () *****************************
     ********************************************************************************
     */

#if qStroika_Platform_POSIX or qStroika_Platform_Windows
    [[noreturn]] inline void ThrowSystemErrNo ()
    {
#if qStroika_Platform_POSIX
        ThrowSystemErrNo (errno);
#elif qStroika_Platform_Windows
        ThrowSystemErrNo (::GetLastError ());
#endif
    }
#endif

    /*
     ********************************************************************************
     ************************ Handle_ErrNoResultInterruption ************************
     ********************************************************************************
     */

    template <invocable CALL>
    auto Handle_ErrNoResultInterruption (CALL&& call) -> decltype (call ())
    {
        Stroika_ATTRIBUTE_INDETERMINATE decltype (call ()) ret;
        do {
            Execution::Thread::CheckForInterruption (); // before call, never after it: thrown then, it would lose what call did
            ret = call ();
        } while (ret < 0 and errno == EINTR);
        return ThrowPOSIXErrNoIfNegative (ret);
    }

    /*
     ********************************************************************************
     ****************************** ThrowPOSIXErrNoIfNull ***************************
     ********************************************************************************
     */

    inline void ThrowPOSIXErrNoIfNull (void* returnValue)
    {
        if (returnValue == nullptr) [[unlikely]] {
            ThrowPOSIXErrNo (errno);
        }
    }

    /*
     ********************************************************************************
     ************************** TranslateExceptionToOptional ************************
     ********************************************************************************
     */

    template <typename F>
    inline auto TranslateExceptionToOptional (F&& f) -> optional<remove_cvref_t<invoke_result_t<F>>>
    {
        try {
            return f ();
        }
        catch (...) {
            //using namespace Characters::Literals;
            //DbgTrace ("Mapping exception in TranslateExceptionToOptional to nullopt: {}"_f, current_exception ());
            return nullopt;
        }
    }

}
