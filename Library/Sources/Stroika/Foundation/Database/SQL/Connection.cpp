/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#include "Stroika/Foundation/StroikaPreComp.h"

#include "Stroika/Foundation/Database/SQL/Statement.h"
#include "Stroika/Foundation/Database/SQL/Transaction.h"

#include "Connection.h"

using namespace Stroika::Foundation;

using namespace Database;
using namespace Database::SQL;

/*
 ********************************************************************************
 ****************************** SQL::Connection::Ptr ****************************
 ********************************************************************************
 */

Statement Connection::Ptr::mkStatement (const String& sql)
{
    return _fRep->mkStatement (sql);
}

Transaction Connection::Ptr::mkTransaction ()
{
    return _fRep->mkTransaction ();
}
