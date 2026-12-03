/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#include "Stroika/Foundation/Debug/Assertions.h"

namespace Stroika::Foundation::Execution {

    /*
     ********************************************************************************
     ******************************** SignalHandler *********************************
     ********************************************************************************
     */

    inline SignalHandler::SignalHandler (void (*signalHandler) (SignalID) noexcept, Type type)
        : fType_{type}
        , fCall_{in_place_type<void (*) (SignalID)>, signalHandler}
    {
    }
    inline SignalHandler::SignalHandler (void (*signalHandler) (SignalID), Type type)
        : fType_{type}
        , fCall_{in_place_type<void (*) (SignalID)>, signalHandler}
    {
        Require (signalHandler == SIG_IGN or type == Type::eOnSafeThread); // otherwise use the overload taking a noexcept function
    }
    inline SignalHandler::SignalHandler (const function<void (SignalID)>& signalHandler, Type type)
        : fType_{type}
        , fCall_{in_place_type<function<void (SignalID)>>, signalHandler}
    {
        Require (type == Type::eOnSafeThread); // one run in the signal handler is a noexcept function pointer - see the constructors' docs
    }
    constexpr SignalHandler::SignalHandler (IgnoredTag_) noexcept
        : fType_{Type::eInSignalHandler}
        , fCall_{in_place_type<void (*) (SignalID)>, nullptr}
        , fIdentity_{}
    {
    }
    inline SignalHandler::Type SignalHandler::GetType () const
    {
        return fType_;
    }
    inline void SignalHandler::operator() (SignalID i) const
    {
        visit ([i] (const auto& f) { f (i); }, fCall_);
    }
    inline strong_ordering SignalHandler::operator<=> (const SignalHandler& rhs) const
    {
        if (strong_ordering cmp = fType_ <=> rhs.fType_; cmp != 0) {
            return cmp;
        }
        return fIdentity_ <=> rhs.fIdentity_;
    }
    inline bool SignalHandler::operator== (const SignalHandler& rhs) const
    {
        return fType_ == rhs.fType_ and fIdentity_ == rhs.fIdentity_;
    }

    /*
     ********************************************************************************
     ****************** SignalHandlerRegistry::SafeSignalsManager *******************
     ********************************************************************************
     */

    inline void SignalHandlerRegistry::SafeSignalsManager::AssertEstablished () noexcept
    {
        Require (sTheRepForSignalHandler_.load () != nullptr); // none: construct a SignalHandlerRegistry::SafeSignalsManager first, in main ()
    }

    /// <summary>
    //////////////////////////// DEPRECATED BELOW.../////////////////////////////
    /// </summary>

    inline SignalHandler::SignalHandler (void (*signalHandler) (SignalID) noexcept)
        : SignalHandler{signalHandler, Type::eOnSafeThread}
    {
    }
    inline SignalHandler::SignalHandler (void (*signalHandler) (SignalID))
        : SignalHandler{signalHandler, Type::eOnSafeThread}
    {
    }
    inline SignalHandler::SignalHandler (const function<void (SignalID)>& signalHandler)
        : SignalHandler{signalHandler, Type::eOnSafeThread}
    {
    }

}

namespace Stroika::Foundation::Execution {
    Common::StroikaNaming EnumNamingRule (SignalHandler::Type);
}
