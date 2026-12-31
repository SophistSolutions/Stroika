/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#ifndef _Stroika_Foundation_Execution_Platform_Windows_COM_h_
#define _Stroika_Foundation_Execution_Platform_Windows_COM_h_ 1

#include "Stroika/Foundation/StroikaPreComp.h"

#if qStroika_Platform_Windows
#include <Windows.h>

#include <objbase.h>
#else
#error "WINDOWS REQUIRED FOR THIS MODULE"
#endif

#include "Stroika/Foundation/Common/Common.h"

namespace Stroika::Foundation::Execution::Platform::Windows {

    /**
     */
    class COMInitializer {
    public:
        /**
         *  Declare one of these objects to have the scope/lifetime for which you want COM initialized.
         *
         *  The constructor calls CoInitializeEx (), and the destructor - on the same thread - calls CoUninitialize () to match
         *  it, only if it succeeded.
         *
         *  It fails with RPC_E_CHANGED_MODE where the thread has already initialized COM in the other mode. If
         *  (worksWithAnyCoInitFlag) then that is ignored: the thread keeps its mode, and this object does nothing - so COM lasts
         *  only as long as whoever initialized it keeps it so. Else the constructor throws.
         *
         *  \par Example Usage
         *      \code
         *          COMInitializer initCOMForScope { COINIT_APARTMENTTHREADED };
         *      \endcode
         *
         *  \par Example Usage
         *      \code
         *          COMInitializer initCOMForScope { COINIT_MULTITHREADED };
         *      \endcode
         *
         *  \note - if using MFC and/or OleInitialize(), users may wish to create a COMInitializer instance (with COINIT_APARTMENTTHREADED)
         *      very early, to assure application reliably sets up use of COINIT_APARTMENTTHREADED initialization.
         */
        COMInitializer () = delete;
        COMInitializer (COINIT initFlag = COINIT_APARTMENTTHREADED, bool worksWithAnyCoInitFlag = true);
        COMInitializer (const COMInitializer&) = delete;
        ~COMInitializer ();

    public:
        nonvirtual COMInitializer& operator= (const COMInitializer&) = delete;

    private:
        bool fNeedsShutdown_{false};
    };

}

/*
 ********************************************************************************
 ***************************** Implementation Details ***************************
 ********************************************************************************
 */
#include "COM.inl"

#endif /*_Stroika_Foundation_Execution_Platform_Windows_COM_h_*/
