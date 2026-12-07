/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#include "Stroika/Foundation/StroikaPreComp.h"

#include "Stroika/Foundation/Characters/Format.h"
#include "Stroika/Foundation/Characters/String.h"
#include "Stroika/Foundation/Debug/Assertions.h"
#include "Stroika/Foundation/Debug/Trace.h"

#include "Stroika/Foundation/Execution/Throw.h"
#if qStroika_Platform_Windows
#include "Stroika/Foundation/Execution/Platform/Windows/Exception.h"
#endif

#include "DLLSupport.h"

// Set to 1 to turn on aggressive noisy DbgTrace in this module
#define USE_NOISY_TRACE_IN_THIS_MODULE_ 0

using namespace Stroika::Foundation;
using namespace Stroika::Foundation::Characters;
using namespace Stroika::Foundation::Execution;

using Debug::TraceContextBumper;

/*
 ********************************************************************************
 **************************** DLLSupport::DLLLoader *****************************
 ********************************************************************************
 */

namespace {
#if qStroika_Platform_POSIX
    // CAN RETURN NULL
    DLLHandle LoadDLL_ (const SDKChar* dllName, int flags)
    {
#if qStroika_Foundation_Characters_SDKUseswchar_t
        return ::dlopen (Characters::SDK2Narrow (dllName).c_str (), flags);
#else
        return ::dlopen (dllName, flags);
#endif
    }
#endif
#if qStroika_Platform_Windows
    // CAN RETURN NULL
    DLLHandle LoadDLL_ (const SDKChar* dllName)
    {
        return ::LoadLibrary (dllName);
    }
#endif

    void ThrowLoadErr_ ()
    {
        // @todo should do something to record the original DLL name
#if qStroika_Platform_POSIX
        // either main module or not found
        const char* err = ::dlerror ();
        if (err != nullptr) [[unlikely]] {
            Execution::Throw (DLLException{err});
        }
#endif
        Execution::ThrowSystemErrNo ();
    }
}

DLLLoader::DLLLoader (const SDKChar* dllName)
{
    if constexpr (USE_NOISY_TRACE_IN_THIS_MODULE_) {
        DbgTrace (SDKSTR ("DLLLoader - loading DLL {}"_f), dllName);
    }
    RequireNotNull (dllName);
#if qStroika_Platform_POSIX
    fModule_ = LoadDLL_ (dllName, RTLD_NOW);
#elif qStroika_Platform_Windows
    fModule_ = LoadDLL_ (dllName);
#endif
    if (fModule_ == nullptr) {
        ThrowLoadErr_ ();
    }
}

DLLLoader::DLLLoader (const SDKChar* dllName, const vector<filesystem::path>& searchPath)
{
    if constexpr (USE_NOISY_TRACE_IN_THIS_MODULE_) {
        DbgTrace (SDKSTR ("DLLLoader - loading DLL {} (with searchPath)"_f), dllName);
    }
    RequireNotNull (dllName);
#if qStroika_Platform_POSIX
    fModule_ = LoadDLL_ (dllName, RTLD_NOW);
#else
    fModule_ = LoadDLL_ (dllName);
#endif
    if (fModule_ == nullptr) {
        for (auto i = searchPath.begin (); i != searchPath.end (); ++i) {
            filesystem::path modulePath = *i / dllName;
#if qStroika_Platform_POSIX
            fModule_ = LoadDLL_ (modulePath.c_str (), RTLD_NOW);
#else
            fModule_ = LoadDLL_ (modulePath.c_str ());
#endif
            if (fModule_ != nullptr) {
                return;
            }
        }
    }
    if (fModule_ == nullptr) {
        ThrowLoadErr_ ();
    }
}

#if qStroika_Platform_POSIX
DLLLoader::DLLLoader (const SDKChar* dllName, int flags)
{
    if constexpr (USE_NOISY_TRACE_IN_THIS_MODULE_) {
        DbgTrace (SDKSTR ("DLLLoader - loading DLL {}, flags=0x{:x}"_f), dllName, flags);
    }
    RequireNotNull (dllName);
    fModule_ = LoadDLL_ (dllName, RTLD_NOW);
    if (fModule_ == nullptr) {
        ThrowLoadErr_ ();
    }
}

DLLLoader::DLLLoader (const SDKChar* dllName, const vector<filesystem::path>& searchPath, int flags)
{
    if constexpr (USE_NOISY_TRACE_IN_THIS_MODULE_) {
        DbgTrace (SDKSTR ("DLLLoader/3 - loading DLL {}, flags=0x{:x}"_f), dllName, flags);
    }
#if qStroika_Platform_POSIX
    fModule_ = LoadDLL_ (dllName, flags);
#else
    fModule_ = LoadDLL_ (dllName);
#endif
    if (fModule_ == nullptr) {
        for (auto i = searchPath.begin (); i != searchPath.end (); ++i) {
            filesystem::path modulePath = *i / dllName;
#if qStroika_Platform_POSIX
            fModule_ = LoadDLL_ (modulePath.c_str (), flags);
#else
            fModule_ = LoadDLL_ (modulePath.c_str ());
#endif
            if (fModule_ != nullptr) {
                return;
            }
        }
    }
    if (fModule_ == nullptr) {
        ThrowLoadErr_ ();
    }
}
#endif

DLLLoader::~DLLLoader ()
{
    if constexpr (USE_NOISY_TRACE_IN_THIS_MODULE_) {
        DbgTrace ("DLLLoader - unloading dll {}"_f, static_cast<const void*> (fModule_));
    }
    AssertNotNull (fModule_);
#if qStroika_Platform_Windows
    ::FreeLibrary (fModule_);
#else
    if (::dlclose (fModule_) != 0) [[unlikely]] {
        // a destructor cannot pass a failure on, and a failed unload leaves its caller nothing to do
        const char* err = ::dlerror ();
        DbgTrace ("DLLLoader: dlclose failed: {}"_f, err == nullptr ? String{} : String::FromNarrowSDKString (err));
    }
#endif
}
