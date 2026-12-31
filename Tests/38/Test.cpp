/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
//  TEST    Foundation::Database
#include "Stroika/Foundation/StroikaPreComp.h"

#include <iostream>
#include <random>

#if qStroika_HasComponent_mongocxxdriver
DISABLE_COMPILER_MSC_WARNING_START (4166) // avoid warning of buggy usage cdecl on CTOR/DTOR- only shows up on x86 MSVC compilers
#include <bsoncxx/builder/basic/document.hpp>
#include <bsoncxx/types.hpp>
#include <mongocxx/client.hpp>
#include <mongocxx/uri.hpp>
DISABLE_COMPILER_MSC_WARNING_END (4166)
#endif

#include "Stroika/Foundation/Characters/Format.h"
#include "Stroika/Foundation/Characters/StringBuilder.h"
#include "Stroika/Foundation/Characters/ToString.h"
#include "Stroika/Foundation/Common/Property.h"
#include "Stroika/Foundation/Common/Version.h"
#include "Stroika/Foundation/DataExchange/InternetMediaTypeRegistry.h"
#include "Stroika/Foundation/DataExchange/ObjectVariantMapper.h"
#include "Stroika/Foundation/DataExchange/TypedBLOB.h"
#include "Stroika/Foundation/Database/Document/Connection.h"
#include "Stroika/Foundation/Database/Document/LocalDocumentDB.h"
#include "Stroika/Foundation/Database/Document/MongoDBClient.h"
#include "Stroika/Foundation/Database/Document/ObjectCollection.h"
#include "Stroika/Foundation/Database/Document/SQLite.h"
#include "Stroika/Foundation/Database/SQL/ORM/Schema.h"
#include "Stroika/Foundation/Database/SQL/ORM/TableConnection.h"
#include "Stroika/Foundation/Database/SQL/ORM/Versioning.h"
#include "Stroika/Foundation/Database/SQL/SQLite.h"
#include "Stroika/Foundation/Database/SQL/Utils.h"
#include "Stroika/Foundation/Debug/Sanitizer.h"
#include "Stroika/Foundation/Debug/Trace.h"
#include "Stroika/Foundation/Debug/Visualizations.h"
#include "Stroika/Foundation/Execution/CommandLine.h"
#include "Stroika/Foundation/Execution/LazyInitialized.h"
#include "Stroika/Foundation/Execution/Module.h"
#include "Stroika/Foundation/Execution/Sleep.h"
#include "Stroika/Foundation/Execution/Thread.h"
#include "Stroika/Foundation/IO/FileSystem/FileSystem.h"
#include "Stroika/Foundation/IO/FileSystem/TemporaryFile.h"
#include "Stroika/Foundation/IO/FileSystem/WellKnownLocations.h"
#include "Stroika/Foundation/Time/Duration.h"

#include "Stroika/Frameworks/Test/TestHarness.h"

using namespace Stroika::Foundation;
using namespace Stroika::Foundation::Characters;
using namespace Stroika::Foundation::Containers;
using namespace Stroika::Foundation::Common;
using namespace Stroika::Foundation::Database;
using namespace Stroika::Foundation::DataExchange;
using namespace Stroika::Foundation::Debug;
using namespace Stroika::Foundation::Execution;
using namespace Stroika::Foundation::IO::Network;
using namespace Stroika::Foundation::Memory;
using namespace Stroika::Foundation::Time;

using namespace Stroika::Frameworks;

// Set to 1 to turn on aggressive noisy DbgTrace in this module
#define USE_NOISY_TRACE_IN_THIS_MODULE_ 0

namespace {
    /*
     *  docker run --rm --name mongodb -d -p 27017:27017 -e MONGO_INITDB_ROOT_USERNAME=admin -e MONGO_INITDB_ROOT_PASSWORD=pass mongo:latest
     */
    [[maybe_unused]] optional<String> sMongoConnectionString_;
}

#if qStroika_HasComponent_googletest
#if qStroika_HasComponent_sqlite
namespace {
    // Bad example (for now) without Bind - just formatting sql lines
    namespace RegressionTest1_sqlite_ScansDBTest_ {
        namespace Private_ {
            using namespace Database::SQL::SQLite;
            enum class ScanKindType_ {
                Background,
                Reference,
                Sample,
            };
            constexpr Stroika::Foundation::Common::EnumBounds<ScanKindType_> EnumBoundsOf (ScanKindType_)
            {
                return {ScanKindType_::Background, ScanKindType_::Sample};
            }
            using ScanIDType_                 = uint64_t;
            using SpectrumType_               = Mapping<double, double>;
            using PersistenceScanAuxDataType_ = Mapping<String, String>;
            struct DB {
            public:
                DB (const filesystem::path& testDBFile)
                {
                    try {
                        fDB_ = Connection::New (Connection::Options{.fDBPath = testDBFile});
                        InitialSetup_ (fDB_);
                    }
                    catch (...) {
                        DbgTrace ("Error {} experiment DB: {}: {}"_f, L"opening"sv, testDBFile, current_exception ());
                        ReThrow ();
                    }
                }
                DB ()
                {
                    try {
                        fDB_ = Connection::New (Connection::Options{.fInMemoryDB = ""sv});
                        InitialSetup_ (fDB_);
                    }
                    catch (...) {
                        DbgTrace ("Error {} experiment DB: {}: {}"_f, L"opening"sv, L"MEMORY"sv, current_exception ());
                        ReThrow ();
                    }
                }
                DB (const DB&)                       = delete;
                nonvirtual DB& operator= (const DB&) = delete;
                nonvirtual ScanIDType_ ScanPersistenceAdd (const DateTime& ScanStart, const DateTime& ScanEnd, const optional<String>& ScanLabel,
                                                           ScanKindType_ scanKind, const optional<SpectrumType_>& rawSpectrum)
                {
                    // @todo write rawSpectrum isntead of hardwired string...
                    constexpr bool kUseBind_ = true;
                    if (kUseBind_) {
                        Statement s{fDB_, "insert into Scans (StartAt, EndAt, ScanTypeIDRef, RawScanData, ScanLabel) Values (:StartAt, "
                                          ":EndAt, :ScanTypeIDRef, :RawScanData, :ScanLabel);"};
                        s.Bind (":StartAt"sv, ScanStart.AsUTC ().Format (DateTime::kISO8601Format));
                        s.Bind (":EndAt"sv, ScanEnd.AsUTC ().Format (DateTime::kISO8601Format));
                        s.Bind (":ScanTypeIDRef"sv, (int)scanKind);
                        if (rawSpectrum) {
                            s.Bind (":RawScanData"sv,
                                    VariantValue{"SomeLongASCIIStringS\r\r\n\t'omeLongASCIIStringSomeLongASCIIStringSomeLongASCIIString"sv});
                        }
                        if (ScanLabel) {
                            s.Bind (":ScanLabel", VariantValue{*ScanLabel});
                        }
                        s.GetNextRow ();
                    }
                    else {
                        String insertSQL = [&] () {
                            StringBuilder sb;
                            sb += "insert into Scans (StartAt, EndAt, ScanTypeIDRef, RawScanData, ScanLabel)"sv;
                            sb += "select "sv;
                            sb += "'"sv + ScanStart.AsUTC ().Format (DateTime::kISO8601Format) + "',"sv;
                            sb += "'"sv + ScanEnd.AsUTC ().Format (DateTime::kISO8601Format) + "',"sv;
                            sb += "{}"_f((int)scanKind) + ","sv;
                            if (rawSpectrum) {
                                sb += "'" + Database::SQL::Utils::QuoteStringForDB ("SomeLongASCIIStringS\r\r\n\t'omeLongASCIIStringSomeLongASCIIStringSomeLongASCIIString"sv) +
                                      "',"sv;
                            }
                            else {
                                sb += "NULL,"sv;
                            }
                            if (ScanLabel) {
                                sb += "'"sv + Database::SQL::Utils::QuoteStringForDB (*ScanLabel) + "'"sv;
                            }
                            else {
                                sb += "NULL"sv;
                            }
                            sb += ";";
                            return sb;
                        }();
                        fDB_.Exec (insertSQL);
                    }
                    Statement s{fDB_, "SELECT MAX(ScanId) FROM Scans;"sv};
                    DbgTrace ("Statement: {}"_f, Characters::ToString (s));
                    return s.GetNextRow ()->Lookup ("MAX(ScanId)"sv)->As<ScanIDType_> ();
                }
                nonvirtual optional<ScanIDType_> GetLastScan (ScanKindType_ scanKind)
                {
                    auto r1 = GetLastScan_Explicit_ (scanKind);
                    auto r2 = GetLastScan_Bind_ (scanKind);
                    EXPECT_TRUE (r1 == r2);
                    return r2;
                }
                nonvirtual optional<ScanIDType_> GetLastScan_Explicit_ (ScanKindType_ scanKind)
                {
                    Statement s{fDB_, "select MAX(ScanId) from Scans where ScanTypeIDRef='{}';"_f((int)scanKind)};
                    DbgTrace ("Statement: {}"_f, Characters::ToString (s));
                    if (optional<Statement::Row> r = s.GetNextRow ()) {
                        if constexpr (USE_NOISY_TRACE_IN_THIS_MODULE_) {
                            DbgTrace ("ROW: {}"_f, Characters::ToString (*r));
                        }
                        return r->Lookup ("MAX(ScanId)")->As<ScanIDType_> ();
                    }
                    return nullopt;
                }
                nonvirtual optional<ScanIDType_> GetLastScan_Bind_ (ScanKindType_ scanKind)
                {
                    Statement s{fDB_, "select MAX(ScanId) from Scans where ScanTypeIDRef=:ScanKind;"};
                    s.Bind (":ScanKind", VariantValue{(int)scanKind});
                    DbgTrace ("Statement: {}"_f, Characters::ToString (s));
                    if (optional<Statement::Row> r = s.GetNextRow ()) {
                        if constexpr (USE_NOISY_TRACE_IN_THIS_MODULE_) {
                            DbgTrace ("ROW: {}"_f, *r);
                        }
                        return r->Lookup ("MAX(ScanId)")->As<ScanIDType_> ();
                    }
                    return nullopt;
                }
                static void InitialSetup_ (Database::SQL::SQLite::Connection::Ptr db)
                {
                    // @todo rewrite this using Bind()
                    TraceContextBumper ctx{"ScanDB_::DB::InitialSetup_"};
                    bool               created          = false;
                    constexpr Version  kCurrentVersion_ = Version{1, 0, VersionStage::Alpha, 0};
                    SQL::ORM::ProvisionForVersion (
                        db, kCurrentVersion_,
                        initializer_list<SQL::ORM::TableProvisioner>{
                            {"ScanTypes"sv,
                             [&created] (SQL::Connection::Ptr c, optional<Version> v, [[maybe_unused]] Version targetDBVersion) -> void {
                                 // for now no upgrade support
                                 if (not v) {
                                     created = true;
                                     c.Exec ("create table 'ScanTypes' "
                                             "("
                                             "ScanTypeId tinyint Primary Key,"
                                             "TypeName varchar(255) not null"
                                             ");");
                                     c.Exec ("insert into ScanTypes (ScanTypeId, TypeName) select {}, 'Reference';"_f((int)ScanKindType_::Reference));
                                     c.Exec ("insert into ScanTypes (ScanTypeId, TypeName) select {}, 'Sample';"_f((int)ScanKindType_::Sample));
                                     c.Exec ("insert into ScanTypes (ScanTypeId, TypeName) select {}, 'Background';"_f((int)ScanKindType_::Background));
                                 }
                             }},
                            {"Scans"sv,
                             [&created] (SQL::Connection::Ptr c, optional<Version> v, [[maybe_unused]] Version targetDBVersion) -> void {
                                 // for now no upgrade support
                                 if (not v) {
                                     created = true;
                                     c.Exec ("create table 'Scans'"
                                             "("
                                             "ScanId integer Primary Key AUTOINCREMENT,"
                                             "StartAt Datetime not null,"
                                             "EndAt Datetime not null,"
                                             "ScanTypeIDRef tinyint not null,"
                                             "ScanLabel varchar,"
                                             "Foreign key (ScanTypeIDRef) References ScanTypes (ScanTypeId)"
                                             ");");
                                     c.Exec ("Alter table Scans add column RawScanData BLOB;");
                                 }
                             }},
                            {"ScanSet"sv,
                             [&created] (SQL::Connection::Ptr c, optional<Version> v, [[maybe_unused]] Version targetDBVersion) -> void {
                                 // for now no upgrade support
                                 if (not v) {
                                     created = true;
                                     c.Exec ("Create table ScanSet"
                                             "("
                                             "ScanSetID bigint,"
                                             "ScanIDRef integer,"
                                             "Foreign key (ScanIdRef) References Scans(ScanId)"
                                             ");");
                                     c.Exec ("Alter table Scans add column DependsOnScanSetIdRef bigint references ScanSet(ScanSetID);");
                                 }
                             }},
                            {"AuxData"sv,
                             [&created] (SQL::Connection::Ptr c, optional<Version> v, [[maybe_unused]] Version targetDBVersion) -> void {
                                 // for now no upgrade support
                                 if (not v) {
                                     created = true;
                                     c.Exec ("Create table AuxData"
                                             "("
                                             "ScanSetIDRef bigint Primary Key,"
                                             "Results varchar,"
                                             "Foreign key (ScanSetIDRef) References ScanSet(ScanSetID)"
                                             ");");
                                 }
                             }},
                        });
                    if (created) {
                        DbgTrace ("Initialized new experiment DB: {}"_f, db);
                    }
                    else {
                        DbgTrace ("Opened experiment DB: {}"_f, db);
                    }
                }
                Database::SQL::SQLite::Connection::Ptr fDB_;
            };
        }

        GTEST_TEST (Foundation_Database, RegressionTest1_SQL_sqlite_ScansDBTest_)
        {
            //static const     DateTime   kScanStartTime4Reference_   = DateTime::Now ();
            static const DateTime kScanStartTime4Reference_ =
                DateTime{Date{Year{2020}, April, day{1}}, TimeOfDay{4, 0, 0}, Timezone::kUTC}; // hardwired data to be able to ccompare DBs
            using namespace Private_;
            TraceContextBumper ctx{"ScanDB::DB::RunTest"};
            auto               test = [] (Private_::DB& db, unsigned nTimesRanBefore) {
                db.fDB_->Exec ("select * from ScanTypes;");
                {
                    Statement s{db.fDB_, "select * from ScanTypes;"};
                    DbgTrace ("Statement: {}"_f, Characters::ToString (s));
                    while (optional<Statement::Row> r = s.GetNextRow ()) {
                        DbgTrace ("ROW: {}"_f, Characters::ToString (*r));
                    }
                }
                DbgTrace ("Latest Reference={}"_f, db.GetLastScan (ScanKindType_::Reference).value_or (static_cast<ScanIDType_> (-1)));
                SpectrumType_      spectrum;
                const unsigned int kNRecordsAddedPerTestCall = 100;
                for (int i = 0; i < kNRecordsAddedPerTestCall; ++i) {
                    DateTime scanStartTime = kScanStartTime4Reference_ - 100ms;
                    DateTime scanEndTime   = kScanStartTime4Reference_;
                    ScanIDType_ sid = db.ScanPersistenceAdd (scanStartTime, scanEndTime, String{"Hi Mom"}, ScanKindType_::Reference, spectrum);
                    Verify (sid == *db.GetLastScan (ScanKindType_::Reference));
                    Verify (sid == nTimesRanBefore * kNRecordsAddedPerTestCall + i + 1);
                    if constexpr (USE_NOISY_TRACE_IN_THIS_MODULE_) {
                        DbgTrace ("ScanPersistenceAdd returned id={}, and laserScan reported={}"_f, (int)sid,
                                  (int)db.GetLastScan (ScanKindType_::Reference).value_or (-1));
                    }
                }
            };
            {
                // re-open the file several times and assure right number of records present
                filesystem::path dbFileName = IO::FileSystem::WellKnownLocations::GetTemporary () / "foo.db";
                (void)remove (dbFileName);
                for (unsigned int i = 0; i < 5; ++i) {
                    Private_::DB db{dbFileName};
                    test (db, i);
                }
            }
            {
                Private_::DB db{};
                test (db, 0);
            }
        }
    }

    namespace RegressionTest2_sqlite_EmployeesDB_with_threads_ {

        using namespace Database::SQL::SQLite;

        namespace Private_ {

            Connection::Ptr SetupDB_ (const Connection::Options& options)
            {
                TraceContextBumper  ctx{"RegressionTest2_sqlite_EmployeesDB_with_threads_::SetupDB_"};
                Connection::Options o = options;
                o.fBusyTimeout        = 1s; // a 1 second busy timeout for these tests
                auto conn             = Connection::New (o);
                EXPECT_TRUE (Math::NearlyEquals (conn.busyTimeout ().As<double> (), 1.0));
                constexpr Version kCurrentVersion_ = Version{1, 0, VersionStage::Alpha, 0};
                SQL::ORM::ProvisionForVersion (conn, kCurrentVersion_,
                                               initializer_list<SQL::ORM::TableProvisioner>{
                                                   {"EMPLOYEES"sv,
                                                    [] (SQL::Connection::Ptr c, optional<Version> v, [[maybe_unused]] Version targetDBVersion) -> void {
                                                        // for now no upgrade support
                                                        if (not v) {
                                                            c.Exec ("CREATE TABLE EMPLOYEES("
                                                                    "ID INTEGER PRIMARY KEY AUTOINCREMENT,"
                                                                    "NAME           TEXT    NOT NULL,"
                                                                    "AGE            INT     NOT NULL,"
                                                                    "ADDRESS        CHAR(50),"
                                                                    "SALARY         REAL,"
                                                                    "STILL_EMPLOYED INT"
                                                                    ");");
                                                        }
                                                    }},
                                                   {"PAYCHECKS"sv,
                                                    [] (SQL::Connection::Ptr c, optional<Version> v, [[maybe_unused]] Version targetDBVersion) -> void {
                                                        // for now no upgrade support
                                                        if (not v) {
                                                            c.Exec ("CREATE TABLE PAYCHECKS("
                                                                    "ID INTEGER PRIMARY KEY AUTOINCREMENT NOT NULL,"
                                                                    "EMPLOYEEREF INT NOT NULL,"
                                                                    "AMOUNT REAL,"
                                                                    "DATE TEXT"
                                                                    ");");
                                                        }
                                                    }},
                                               });
                return conn;
            }

            void PeriodicallyUpdateEmployeesTable_ (Connection::Ptr conn)
            {
                TraceContextBumper ctx{"RegressionTest2_sqlite_EmployeesDB_with_threads_::PeriodicallyUpdateEmployeesTable_"};

                Statement addEmployeeStatement{conn, "INSERT INTO EMPLOYEES (NAME,AGE,ADDRESS,SALARY,STILL_EMPLOYED) values (:NAME, :AGE, "
                                                     ":ADDRESS, :SALARY, :STILL_EMPLOYED);"};

                // Add Initial Employees
                addEmployeeStatement.Execute (initializer_list<Statement::ParameterDescription>{
                    {":NAME", "Paul"},
                    {":AGE", 32},
                    {":ADDRESS", "California"},
                    {":SALARY", 20000.00},
                    {":STILL_EMPLOYED", 1},
                });
                addEmployeeStatement.Execute (initializer_list<Statement::ParameterDescription>{
                    {":NAME", "Allen"},
                    {":AGE", 25},
                    {":ADDRESS", "Texas"},
                    {":SALARY", 15000.00},
                    {":STILL_EMPLOYED", 1},
                });
                addEmployeeStatement.Execute (initializer_list<Statement::ParameterDescription>{
                    {":NAME", "Teddy"},
                    {":AGE", 23},
                    {":ADDRESS", "Norway"},
                    {":SALARY", 20000.00},
                    {":STILL_EMPLOYED", 1},
                });
                addEmployeeStatement.Execute (initializer_list<Statement::ParameterDescription>{
                    {":NAME", "Mark"},
                    {":AGE", 25},
                    {":ADDRESS", "Rich-Mond"},
                    {":SALARY", 65000.00},
                    {":STILL_EMPLOYED", 1},
                });
                addEmployeeStatement.Execute (initializer_list<Statement::ParameterDescription>{
                    {":NAME", "David"},
                    {":AGE", 27},
                    {":ADDRESS", "Texas"},
                    {":SALARY", 85000.00},
                    {":STILL_EMPLOYED", 1},
                });
                addEmployeeStatement.Execute (initializer_list<Statement::ParameterDescription>{
                    {":NAME", "Kim"},
                    {":AGE", 22},
                    {":ADDRESS", "South-Hall"},
                    {":SALARY", 45000.00},
                    {":STILL_EMPLOYED", 1},
                });
                addEmployeeStatement.Execute (initializer_list<Statement::ParameterDescription>{
                    {":NAME", "James"},
                    {":AGE", 24},
                    {":ADDRESS"sv, "Houston"},
                    {":SALARY"sv, 10000.00},
                    {":STILL_EMPLOYED"sv, 1},
                });

                default_random_engine         generator;
                uniform_int_distribution<int> distribution{1, 6};

                Statement getAllActiveEmployees{conn, "Select ID,NAME from EMPLOYEES where STILL_EMPLOYED=1;"};

                Statement fireEmployee{conn, "Update EMPLOYEES Set STILL_EMPLOYED=0 where ID=:ID;"};

                // then keep adding/removing people randomly (but dont really remove just mark no longer employed so we
                // can REF in paycheck table
                while (true) {
                    static const Sequence<String>    kNames_{"Joe", "Phred", "Barny", "Sue", "Anne"};
                    uniform_int_distribution<int>    namesDistr{0, static_cast<int> (kNames_.size () - 1)};
                    uniform_int_distribution<int>    ageDistr{25, 50};
                    static const Sequence<String>    kAddresses{"Houston", "Pittsburg", "New York", "Paris", "California"};
                    uniform_int_distribution<int>    addressesDistr{0, static_cast<int> (kAddresses.size () - 1)};
                    uniform_real_distribution<float> salaryDistr{10000.00, 50000.00};

                    try {
                        uniform_int_distribution<int> whatTodoDistr{0, 3};
                        switch (whatTodoDistr (generator)) {
                            case 0:
                            case 1: {
                                String name = kNames_[namesDistr (generator)];
                                DbgTrace ("Adding employee {}"_f, name);
                                addEmployeeStatement.Execute (initializer_list<Statement::ParameterDescription>{
                                    {":NAME"sv, name},
                                    {":AGE"sv, ageDistr (generator)},
                                    {":ADDRESS"sv, kAddresses[addressesDistr (generator)]},
                                    {":SALARY"sv, salaryDistr (generator)},
                                    {":STILL_EMPLOYED"sv, 1},
                                });
                            } break;
                            case 2: {
                                // Look somebody up, and fire them
                                Sequence<tuple<VariantValue, VariantValue>> activeEmps = getAllActiveEmployees.GetAllRows (0, 1);
                                if (not activeEmps.empty ()) {
                                    uniform_int_distribution<int>     empDistr{0, static_cast<int> (activeEmps.size () - 1)};
                                    tuple<VariantValue, VariantValue> killMe = activeEmps[empDistr (generator)];
                                    DbgTrace ("Firing employee: {}, {}"_f, get<0> (killMe).As<int> (), get<1> (killMe).As<String> ());
                                    fireEmployee.Execute (initializer_list<Statement::ParameterDescription>{{":ID", get<0> (killMe).As<int> ()}});
                                }
                            } break;
                        }
                    }
                    catch (...) {
                        // no need to check for ThreadAbort excepton, since Sleep is a cancellation point
                        DbgTrace ("Exception processing SQL - this should generally not happen: {}"_f, current_exception ());
                    }

                    Sleep (100ms); // **cancellation point**
                }
            }

            void PeriodicallyWriteChecksForEmployeesTable_ (Connection::Ptr conn)
            {
                TraceContextBumper ctx{"RegressionTest2_sqlite_EmployeesDB_with_threads_::PeriodicallyWriteChecksForEmployeesTable_"};
                Statement addPaycheckStatement{conn,
                                               "INSERT INTO PAYCHECKS (EMPLOYEEREF,AMOUNT,DATE) values (:EMPLOYEEREF, :AMOUNT, :DATE);"};
                Statement getAllActiveEmployees{conn, "Select ID,NAME,SALARY from EMPLOYEES where STILL_EMPLOYED=1;"};

                while (true) {
                    try {
                        for (auto employee : getAllActiveEmployees.GetAllRows (0, 1, 2)) {
                            int    id     = get<0> (employee).As<int> ();
                            String name   = get<1> (employee).As<String> ();
                            double salary = get<2> (employee).As<double> ();
                            DbgTrace ("Writing paycheck for employee #{} ({}) amount {}"_f, id, name, salary);
                            addPaycheckStatement.Execute (initializer_list<Statement::ParameterDescription>{
                                {":EMPLOYEEREF", id},
                                {":AMOUNT", salary / 12},
                                {":DATE", DateTime::Now ().Format (DateTime::kISO8601Format)},
                            });
                        }
                    }
                    catch (...) {
                        // no need to check for ThreadAbort excepton, since Sleep is a cancellation point
                        DbgTrace ("Exception processing SQL - this should generally not happen: {}"_f, Characters::ToString (current_exception ()));
                    }
                    Sleep (200ms); // **cancellation point**
                }
            }

            void ThreadTest_ (const Connection::Options& options)
            {
                TraceContextBumper ctx{"RegressionTest2_sqlite_EmployeesDB_with_threads_::ThreadTest_"};
                /*
                 *  Create threads for each of our activities.
                 *  When the waitable even times out, the threads will automatically be 'canceled' as they go out of scope.
                 */
                Connection::Ptr    conn1 = SetupDB_ (options); // serialize construction of connections so no race creating/setting up DB
                Connection::Ptr    conn2 = SetupDB_ (options);
                Thread::CleanupPtr updateEmpDBThread{
                    Thread::CleanupPtr::eAbortBeforeWaiting,
                    Thread::New ([=] () { PeriodicallyUpdateEmployeesTable_ (conn1); }, Thread::eAutoStart, "Update Employee Table")};
                Thread::CleanupPtr writeChecks{
                    Thread::CleanupPtr::eAbortBeforeWaiting,
                    Thread::New ([=] () { PeriodicallyWriteChecksForEmployeesTable_ (conn2); }, Thread::eAutoStart, "Write Checks")};
                WaitableEvent{}.WaitQuietly (2s); // 20 rounds or so of one, 10 of the other
            }

        }

        GTEST_TEST (Foundation_Database, RegressionTest2_SQL_sqlite_EmployeesDB_with_threads_)
        {
            if (Debug::IsRunningUnderValgrind () and qStroika_Foundation_Debug_AssertionsChecked) {
                GTEST_SKIP () << "too slow under valgrind, in builds with assertions";
            }
            TraceContextBumper ctx{"RegressionTest2_SQL_sqlite_EmployeesDB_with_threads_::DoIt"};
            using namespace Database::SQL::SQLite;
            auto dbPath = IO::FileSystem::WellKnownLocations::GetTemporary () / "threads-test.db";
            (void)std::filesystem::remove (dbPath);
            Private_::ThreadTest_ (Connection::Options{.fDBPath = dbPath, .fThreadingMode = Connection::Options::ThreadingMode::eMultiThread});
        }
    }

    namespace RegressionTest3_sqlite_EmployeesDB_with_ORM_and_threads_ {

        using namespace SQL::ORM;
        using namespace SQL::SQLite;

        namespace Private_ {

            struct Employee {
                optional<int> ID{};
                String        fName;
                int           fAge{};
                String        fAddress;
                double        fSalary{};
                bool          fStillEmployed{};

                static const LazyInitialized<ObjectVariantMapper> kMapper;
            };
            const LazyInitialized<ObjectVariantMapper> Employee::kMapper{[] () {
                ObjectVariantMapper mapper;
                mapper.AddCommonType<optional<int>> ();
                mapper.AddClass<Employee> (
                    {
                        {"id"sv, &Employee::ID},
                        {"Name"sv, &Employee::fName},
                        {"Age"sv, &Employee::fAge},
                        {"Address"sv, &Employee::fAddress},
                        {"Salary"sv, &Employee::fSalary},
                        {"Still-Employed"sv, &Employee::fStillEmployed},
                    },
                    {.fOmitNullEntriesInFromObject = false});
                return mapper;
            }};

            struct Paycheck {
                optional<int> ID{};
                int           fEmployeeRef;
                double        fAmount{};
                Time::Date    fDate;

                static const LazyInitialized<ObjectVariantMapper> kMapper;
            };
            const LazyInitialized<ObjectVariantMapper> Paycheck::kMapper{[] () {
                ObjectVariantMapper mapper;
                mapper.AddCommonType<optional<int>> ();
                mapper.AddClass<Paycheck> (
                    {
                        {"id"sv, &Paycheck::ID},
                        {"Employee-Ref"sv, &Paycheck::fEmployeeRef},
                        {"Amount"sv, &Paycheck::fAmount},
                        {"Date"sv, &Paycheck::fDate},
                    },
                    {.fOmitNullEntriesInFromObject = false});
                return mapper;
            }};

            /**
             *  Combine all the ObjectVariantMappers for the objects we use in this database into one, and
             *  AMEND any mappers as needed to accommodate possible changes in the mappings (like representing
             *  some things as strings vs. BLOBs etc).
             */
            const LazyInitialized<ObjectVariantMapper> kDBObjectMapper_{[] () {
                ObjectVariantMapper mapper;
                mapper += Employee::kMapper;
                mapper += Paycheck::kMapper;
                return mapper;
            }};

            /*
             * Define the schema, and how to map between the VariantValue objects and the database
             * for the EMPLOYEES table.
             */
            const Schema::Table kEmployeesTableSchema_{
                "EMPLOYEES"sv,
                /*
                 *  use the same names as the ObjectVariantMapper for simpler mapping, or specify an alternate name
                 *  for ID, just as an example.
                 */
                // clang-format off
                Collection<Schema::Field>{
                {.fName = "ID"sv, .fVariantValueName = "id"sv, .fRequired = true, .fVariantValueType = VariantValue::eInteger, .fIsKeyField = true, .fDefaultExpression = Schema::Field::kDefaultExpression_AutoIncrement}
                , {.fName = "NAME"sv, .fVariantValueName = "Name"sv, .fVariantValueType = VariantValue::eString}
                , {.fName = "AGE"sv, .fVariantValueName = "Age"sv, .fVariantValueType = VariantValue::eInteger}
                , {.fName = "ADDRESS"sv, .fVariantValueName = "Address"sv, .fVariantValueType = VariantValue::eString}
                , {.fName = "SALARY"sv, .fVariantValueName = "Salary"sv, .fVariantValueType = VariantValue::eFloat}
                , {.fName = "STILL_EMPLOYED"sv, .fVariantValueName = "Still-Employed"sv, .fVariantValueType = VariantValue::eInteger}
                },
                Schema::CatchAllField{}};

            /*
             * Define the schema, and how to map between the VariantValue objects and the database
             * for the PAYCHECKS table.
             */
            const Schema::Table kPaychecksTableSchema_{
                "PAYCHECKS"sv,
                Collection<Schema::Field>{
                {.fName = "ID"sv, .fVariantValueName = "id"sv, .fRequired = true, .fVariantValueType = VariantValue::eInteger, .fIsKeyField = true, .fDefaultExpression = Schema::Field::kDefaultExpression_AutoIncrement}
                , {.fName = "EMPLOYEEREF"sv, .fVariantValueName = "Employee-Ref"sv, .fRequired = true,  .fVariantValueType = VariantValue::eInteger}
                , {.fName = "AMOUNT"sv, .fVariantValueName = "Amount"sv, .fVariantValueType = VariantValue::eFloat}
                , {.fName = "DATE"sv, .fVariantValueName = "Date"sv, .fVariantValueType = VariantValue::eDate}
             }};
            // clang-format on

            /*
             * Create database connection, with hook to establish the database schema,
             * (and soon to provide database schema upgrades as needed)
             */
            Connection::Ptr SetupDB_ (const Connection::Options& options)
            {
                TraceContextBumper  ctx{"RegressionTest3_sqlite_EmployeesDB_with_ORM_and_threads_::SetupDB_"};
                Connection::Options o = options;
                o.fBusyTimeout        = 1s; // a 1 second busy timeout for these tests
                auto conn             = Connection::New (o);
                EXPECT_TRUE (Math::NearlyEquals (conn.busyTimeout ().As<double> (), 1.0));
                constexpr Version kCurrentVersion_ = Version{1, 0, VersionStage::Alpha, 0};
                SQL::ORM::ProvisionForVersion (conn, kCurrentVersion_,
                                               Traversal::Iterable<SQL::ORM::Schema::Table>{kEmployeesTableSchema_, kPaychecksTableSchema_});
                return conn;
            }

            /*
             * Example thread making updates to the employees table.
             */
            void PeriodicallyUpdateEmployeesTable_ (Connection::Ptr conn)
            {
                TraceContextBumper ctx{"RegressionTest3_sqlite_EmployeesDB_with_ORM_and_threads_::PeriodicallyUpdateEmployeesTable_"};

                auto employeeTableConnection = make_unique<SQL::ORM::TableConnection<Employee>> (conn, kEmployeesTableSchema_, kDBObjectMapper_);

                // Add Initial Employees
                // @todo use __cpp_designated_initializers when we can assume it
                employeeTableConnection->AddNew (Employee{nullopt, "Paul", 32, "California", 20000.00, true});
                employeeTableConnection->AddNew (Employee{nullopt, "Allen", 25, "Texas", 15000.00, true});
                employeeTableConnection->AddNew (Employee{nullopt, "Teddy", 23, "Norway", 20000.00, true});
                employeeTableConnection->AddNew (Employee{nullopt, "Mark", 25, "Rich-Mond", 65000.00, true});
                employeeTableConnection->AddNew (Employee{nullopt, "David", 27, "Texas", 85000.00, true});
                employeeTableConnection->AddNew (Employee{nullopt, "Kim", 22, "South-Hall", 45000.00, true});
                employeeTableConnection->AddNew (Employee{nullopt, "James", 24, "Houston", 10000.00, true});

                default_random_engine         generator;
                uniform_int_distribution<int> distribution{1, 6};

                // then keep adding/removing people randomly (but dont really remove just mark no longer employed so we
                // can REF in paycheck table
                while (true) {
                    static const Sequence<String>    kNames_{"Joe", "Phred", "Barny", "Sue", "Anne"};
                    uniform_int_distribution<int>    namesDistr{0, static_cast<int> (kNames_.size () - 1)};
                    uniform_int_distribution<int>    ageDistr{25, 50};
                    static const Sequence<String>    kAddresses{"Houston", "Pittsburg", "New York", "Paris", "California"};
                    uniform_int_distribution<int>    addressesDistr{0, static_cast<int> (kAddresses.size () - 1)};
                    uniform_real_distribution<float> salaryDistr{10000.00, 50000.00};

                    try {
                        uniform_int_distribution<int> whatTodoDistr{0, 3};
                        switch (whatTodoDistr (generator)) {
                            case 0:
                            case 1: {
                                String name = kNames_[namesDistr (generator)];
                                DbgTrace ("Adding employee {}"_f, name);
                                employeeTableConnection->AddNew (Employee{nullopt, name, ageDistr (generator),
                                                                          kAddresses[addressesDistr (generator)], salaryDistr (generator), true});
                            } break;
                            case 2: {
                                // Look somebody up, and fire them
                                auto activeEmps = employeeTableConnection->GetAll ();
                                if (not activeEmps.empty ()) {
                                    uniform_int_distribution<int> empDistr{0, static_cast<int> (activeEmps.size () - 1)};
                                    Employee                      killMe = activeEmps[empDistr (generator)];
                                    Assert (killMe.ID.has_value ());
                                    DbgTrace ("Firing employee: {}, {}"_f, *killMe.ID, killMe.fName);
                                    killMe.fStillEmployed = false;
                                    employeeTableConnection->Update (killMe);
                                }
                            } break;
                        }
                    }
                    catch (...) {
                        // no need to check for ThreadAbort excepton, since Sleep is a cancellation point
                        DbgTrace ("Exception processing SQL - this should generally not happen: {}"_f, current_exception ());
                    }

                    Sleep (100ms); // **cancellation point**
                }
            }

            /*
             * Example thread making updates to the paychecks table (while consulting the employees table).
             */
            void PeriodicallyWriteChecksForEmployeesTable_ (Connection::Ptr conn)
            {
                TraceContextBumper ctx{
                    "RegressionTest3_sqlite_EmployeesDB_with_ORM_and_threads_::PeriodicallyWriteChecksForEmployeesTable_"};
                auto employeeTableConnection = make_unique<SQL::ORM::TableConnection<Employee>> (conn, kEmployeesTableSchema_, kDBObjectMapper_);
                auto paycheckTableConnection = make_unique<SQL::ORM::TableConnection<Paycheck>> (conn, kPaychecksTableSchema_, kDBObjectMapper_);
                while (true) {
                    try {
                        for (auto employee : employeeTableConnection->GetAll ()) {
                            Assert (employee.ID != nullopt);
                            DbgTrace ("Writing paycheck for employee #{} ({}) amount {}"_f, *employee.ID, employee.fName, employee.fSalary);
                            paycheckTableConnection->AddNew (Paycheck{nullopt, *employee.ID, employee.fSalary / 12, DateTime::Now ().GetDate ()});
                        }
                    }
                    catch (...) {
                        // no need to check for ThreadAbort excepton, since Sleep is a cancellation point
                        DbgTrace ("Exception processing SQL - this should generally not happen: {}"_f, current_exception ());
                    }
                    Sleep (200ms); // **cancellation point**
                }
            }

            void ThreadTest_ (const Connection::Options& options)
            {
                TraceContextBumper ctx{"RegressionTest3_sqlite_EmployeesDB_with_ORM_and_threads_::ThreadTest_"};
                /*
                 *  Create threads for each of our activities.
                 *  When the waitable even times out, the threads will automatically be 'canceled' as they go out of scope.
                 */
                Connection::Ptr    conn1 = SetupDB_ (options); // serialize construction of connections so no race creating/setting up DB
                Connection::Ptr    conn2 = SetupDB_ (options);
                Thread::CleanupPtr updateEmpDBThread{
                    Thread::CleanupPtr::eAbortBeforeWaiting,
                    Thread::New ([=] () { PeriodicallyUpdateEmployeesTable_ (conn1); }, Thread::eAutoStart, "Update Employee Table")};
                Thread::CleanupPtr writeChecks{
                    Thread::CleanupPtr::eAbortBeforeWaiting,
                    Thread::New ([=] () { PeriodicallyWriteChecksForEmployeesTable_ (conn2); }, Thread::eAutoStart, "Write Checks")};
                WaitableEvent{}.WaitQuietly (2s); // 20 rounds or so of one, 10 of the other
            }
        }

        GTEST_TEST (Foundation_Database, RegressionTest3_SQL_sqlite_EmployeesDB_with_ORM_and_threads_)
        {
            TraceContextBumper ctx{"RegressionTest3_SQL_sqlite_EmployeesDB_with_ORM_and_threads_::DoIt"};
            if (Debug::IsRunningUnderValgrind () and qStroika_Foundation_Debug_AssertionsChecked) {
                GTEST_SKIP () << "too slow under valgrind, in builds with assertions";
            }
            using namespace Database::SQL::SQLite;
            auto dbPath = IO::FileSystem::WellKnownLocations::GetTemporary () / "threads-and-orm-test.db";
            (void)std::filesystem::remove (dbPath);
            Private_::ThreadTest_ (Connection::Options{.fDBPath = dbPath, .fThreadingMode = Connection::Options::ThreadingMode::eMultiThread});
        }
    }

    /*
     *  A table whose ID is a URI finds a row by it: the ID it looks for is the text the ObjectVariantMapper stored
     */
    GTEST_TEST (Foundation_Database, SQL_ORM_URI_ID_)
    {
        TraceContextBumper ctx{"SQL_ORM_URI_ID_"};
        using namespace SQL::ORM;
        struct Page {
            URI    fURL;
            String fTitle;
        };
        ObjectVariantMapper mapper;
        mapper.AddCommonType<URI> ();
        mapper.AddClass<Page> ({{"url"sv, &Page::fURL}, {"title"sv, &Page::fTitle}});
        const Schema::Table kPages_{
            "PAGES"sv, Collection<Schema::Field>{{.fName = "url"sv, .fRequired = true, .fVariantValueType = VariantValue::eString, .fIsKeyField = true},
                                                 {.fName = "title"sv, .fVariantValueType = VariantValue::eString}}};
        auto conn = SQL::SQLite::Connection::New (SQL::SQLite::Connection::Options{.fInMemoryDB = ""sv});
        ProvisionForVersion (conn, Version{1, 0, VersionStage::Alpha, 0}, Traversal::Iterable<Schema::Table>{kPages_});
        TableConnection<Page, TableConnectionSupport::DefaultTraits<Page, URI>> pages{conn, kPages_, mapper};

        const URI url{"https://example.com/100%25/what%3F/caf%C3%A9?x=a%26b"sv};
        pages.AddNew (Page{url, "first"sv});
        optional<Page> found = pages.Get (url);
        ASSERT_TRUE (found);
        EXPECT_EQ (found->fURL, url);
        EXPECT_EQ (found->fTitle, "first"sv);
        EXPECT_FALSE (pages.Get (URI{"https://example.com/100%25"sv}));
        pages.Delete (url);
        EXPECT_FALSE (pages.Get (url));
    }

    namespace SQLite_OpenModes_ {
        // what f () threw, or nullopt if it threw nothing
        template <typename F>
        optional<String> Thrown_ (F&& f)
        {
            try {
                (void)f ();
                return nullopt;
            }
            catch (...) {
                return Characters::ToString (current_exception ());
            }
        }
        GTEST_TEST (Foundation_Database, SQLite_OpenModes_)
        {
            TraceContextBumper ctx{"SQLite_OpenModes_"};
            auto               dbPath = IO::FileSystem::WellKnownLocations::GetTemporary () / "open-modes-test.db";
            (void)std::filesystem::remove (dbPath);
            {
                using SQL::SQLite::Connection::New;
                using Options = SQL::SQLite::Connection::Options;
                // A missing file: eReadOnly and eReadWrite fail saying they cannot open it, not SQLITE_MISUSE (#1262), and create nothing
                for (Options::OpenMode m : {Options::OpenMode::eReadOnly, Options::OpenMode::eReadWrite}) {
                    optional<String> e = Thrown_ ([&] () { return New (Options{.fDBPath = dbPath, .fOpenMode = m}); });
                    EXPECT_TRUE (e and e->Contains ("unable to open database file"sv)) << Characters::ToString (e);
                    EXPECT_FALSE (std::filesystem::exists (dbPath));
                }
                // eReadWriteCreate creates it; eReadWrite then writes to it; eReadOnly reads it, and cannot write
                New (Options{.fDBPath = dbPath, .fOpenMode = Options::OpenMode::eReadWriteCreate}).Exec ("CREATE TABLE t (x INTEGER);"sv);
                EXPECT_TRUE (std::filesystem::exists (dbPath));
                New (Options{.fDBPath = dbPath, .fOpenMode = Options::OpenMode::eReadWrite}).Exec ("INSERT INTO t (x) VALUES (1);"sv);
                auto readOnly = New (Options{.fDBPath = dbPath, .fOpenMode = Options::OpenMode::eReadOnly});
                EXPECT_NO_THROW (readOnly.Exec ("SELECT x FROM t;"sv));
                optional<String> e = Thrown_ ([&] () { readOnly.Exec ("INSERT INTO t (x) VALUES (2);"sv); });
                EXPECT_TRUE (e and e->Contains ("readonly"sv, eCaseInsensitive)) << Characters::ToString (e);
            }
            (void)std::filesystem::remove (dbPath);
            {
                // The Document SQLite connection opens the same way
                using Document::SQLite::Connection::New;
                using Options = Document::SQLite::Connection::Options;
                for (Options::OpenMode m : {Options::OpenMode::eReadOnly, Options::OpenMode::eReadWrite}) {
                    optional<String> e = Thrown_ ([&] () { return New (Options{.fDBPath = dbPath, .fOpenMode = m}); });
                    EXPECT_TRUE (e and e->Contains ("unable to open database file"sv)) << Characters::ToString (e);
                    EXPECT_FALSE (std::filesystem::exists (dbPath));
                }
                EXPECT_NO_THROW (New (Options{.fDBPath = dbPath, .fOpenMode = Options::OpenMode::eReadWriteCreate}));
                EXPECT_TRUE (std::filesystem::exists (dbPath));
            }
            (void)std::filesystem::remove (dbPath);
        }
        GTEST_TEST (Foundation_Database, SQLite_NonASCIINames_)
        {
            // A database whose path, or in-memory name, is not ASCII (#1265: on Windows, a path outside the code page threw,
            // and one inside it would not open)
            TraceContextBumper ctx{"SQLite_NonASCIINames_"};
            auto dbPath = IO::FileSystem::WellKnownLocations::GetTemporary () / std::filesystem::path{u"open-\u03A9-zo\u00EB-test.db"};
            (void)std::filesystem::remove (dbPath);
            {
                using SQL::SQLite::Connection::New;
                using Options      = SQL::SQLite::Connection::Options;
                optional<String> e = Thrown_ ([&] () { New (Options{.fDBPath = dbPath}).Exec ("CREATE TABLE t (x INTEGER);"sv); });
                EXPECT_FALSE (e) << Characters::ToString (e);
                EXPECT_TRUE (std::filesystem::exists (dbPath));
                e = Thrown_ ([&] () {
                    New (Options{.fDBPath = dbPath, .fOpenMode = Options::OpenMode::eReadWrite}).Exec ("INSERT INTO t (x) VALUES (1);"sv);
                });
                EXPECT_FALSE (e) << Characters::ToString (e);
                // two in-memory databases whose names differ only in characters that are not ASCII stay two
                optional<SQL::SQLite::Connection::Ptr> first;
                e = Thrown_ ([&] () {
                    first = New (Options{.fInMemoryDB = String{u"\u6C34"}});
                    first->Exec ("CREATE TABLE t (x INTEGER);"sv);
                    New (Options{.fInMemoryDB = String{u"\u706B"}}).Exec ("CREATE TABLE t (x INTEGER);"sv);
                });
                EXPECT_FALSE (e) << Characters::ToString (e);
            }
            (void)std::filesystem::remove (dbPath);
            {
                using Document::SQLite::Connection::New;
                using Options      = Document::SQLite::Connection::Options;
                optional<String> e = Thrown_ ([&] () { (void)New (Options{.fDBPath = dbPath}); });
                EXPECT_FALSE (e) << Characters::ToString (e);
                EXPECT_TRUE (std::filesystem::exists (dbPath));
            }
            (void)std::filesystem::remove (dbPath);
        }
    }

    namespace SQLite_ConcurrencyDefaults_ {
        using namespace Database::SQL::SQLite;
        GTEST_TEST (Foundation_Database, SQL_SQLite_ConcurrencyDefaults)
        {
            TraceContextBumper ctx{"SQL_SQLite_ConcurrencyDefaults"};
            using OpenMode = Connection::Options::OpenMode;
            // the values in table t, in order
            auto valuesIn = [] (Connection::Ptr c) {
                vector<int> r;
                for (const VariantValue& v : c.mkStatement ("SELECT x FROM t ORDER BY x;"sv).GetAllRows (0)) {
                    r.push_back (v.As<int> ());
                }
                return r;
            };
            {
                // WAL by default - so a reader's open transaction does not block a writer
                IO::FileSystem::ScopedTmpFile dbFileName{"SQLConcurrencyDefaults-TEST-sqlite.db"};
                Connection::Ptr               reader = Connection::New (Connection::Options{.fDBPath = dbFileName});
                EXPECT_EQ (reader->GetJournalMode (), JournalModeType::eWAL);
                reader.Exec ("CREATE TABLE t (x INTEGER); INSERT INTO t (x) VALUES (1);"sv);
                Connection::Ptr writer = Connection::New (Connection::Options{.fDBPath = dbFileName, .fBusyTimeout = 0.1s});
                {
                    Transaction t{reader, Transaction::eDeferred};
                    EXPECT_EQ (valuesIn (reader), (vector<int>{1}));
                    EXPECT_NO_THROW (writer.Exec ("INSERT INTO t (x) VALUES (2);"sv));
                    t.Commit ();
                }
                EXPECT_EQ (valuesIn (reader), (vector<int>{1, 2}));
                // a read-only connection opens it, and keeps its mode; its transaction (IMMEDIATE by default) only reads
                EXPECT_NO_THROW ({
                    Connection::Ptr readOnly = Connection::New (Connection::Options{.fDBPath = dbFileName, .fOpenMode = OpenMode::eReadOnly});
                    EXPECT_EQ (readOnly->GetJournalMode (), JournalModeType::eWAL);
                    Transaction t{readOnly};
                    EXPECT_EQ (valuesIn (readOnly), (vector<int>{1, 2}));
                    t.Commit ();
                });
            }
            {
                // a read-only connection to a database in another mode keeps that mode too - it cannot change it
                IO::FileSystem::ScopedTmpFile dbFileName{"SQLConcurrencyDefaults-TEST-sqlite-delete.db"};
                Connection::New (Connection::Options{.fDBPath = dbFileName, .fJournalMode = JournalModeType::eDelete}).Exec ("CREATE TABLE t (x INTEGER);"sv);
                EXPECT_NO_THROW (EXPECT_EQ (Connection::New (Connection::Options{.fDBPath = dbFileName, .fOpenMode = OpenMode::eReadOnly})->GetJournalMode (),
                                            JournalModeType::eDelete));
            }
            // an in-memory or temporary database keeps its own mode: SQLite allows no WAL there
            EXPECT_EQ (Connection::New (Connection::Options{.fInMemoryDB = ""sv})->GetJournalMode (), JournalModeType::eMemory);
            EXPECT_EQ (Connection::New (Connection::Options{.fTemporaryDB = "t"sv})->GetJournalMode (), JournalModeType::eDelete);
            {
                // a transaction (IMMEDIATE by default) that reads, and then writes, commits though another connection
                // tries to write in between: that write waits for the transaction to end - here, with its short busy
                // timeout, giving up
                IO::FileSystem::ScopedTmpFile dbFileName{"SQLConcurrencyDefaults-TEST-sqlite-immediate.db"};
                Connection::Ptr conn = Connection::New (Connection::Options{.fDBPath = dbFileName, .fJournalMode = JournalModeType::eWAL});
                conn.Exec ("CREATE TABLE t (x INTEGER);"sv);
                Connection::Ptr other =
                    Connection::New (Connection::Options{.fDBPath = dbFileName, .fBusyTimeout = 0.1s, .fJournalMode = JournalModeType::eWAL});
                {
                    Transaction t{conn};
                    EXPECT_EQ (valuesIn (conn), (vector<int>{}));
                    EXPECT_ANY_THROW (other.Exec ("INSERT INTO t (x) VALUES (2);"sv));
                    EXPECT_NO_THROW (conn.Exec ("INSERT INTO t (x) VALUES (1);"sv));
                    EXPECT_NO_THROW (t.Commit ());
                }
                EXPECT_EQ (valuesIn (conn), (vector<int>{1}));
            }
        }
    }

    namespace SQLite_FailedCommit_ {
        using namespace Database::SQL::SQLite;
        GTEST_TEST (Foundation_Database, SQL_SQLite_FailedCommit)
        {
            // A COMMIT that fails - here on a deferred foreign key - leaves SQLite's transaction open: the Transaction is
            // not done, so its destructor rolls it back, and the connection can begin another
            TraceContextBumper ctx{"SQL_SQLite_FailedCommit"};
            Connection::Ptr    conn = Connection::New (Connection::Options{.fInMemoryDB = ""sv});
            conn.Exec ("PRAGMA foreign_keys = ON; CREATE TABLE parent (id INTEGER PRIMARY KEY); "
                       "CREATE TABLE child (p INTEGER REFERENCES parent (id) DEFERRABLE INITIALLY DEFERRED);"sv);
            {
                Transaction t{conn};
                conn.Exec ("INSERT INTO child (p) VALUES (1);"sv);
                EXPECT_ANY_THROW (t.Commit ());
            }
            EXPECT_NO_THROW ({
                Transaction t{conn};
                conn.Exec ("INSERT INTO parent (id) VALUES (1);"sv);
                t.Commit ();
            });
            EXPECT_EQ (conn.mkStatement ("SELECT count(*) FROM child;"sv).GetAllRows (0), (Sequence<VariantValue>{0}));
        }
    }

    namespace SQLite_ConnectionHeldInStatic_ {
        // Left open, so each closes during static destruction - in no particular order relative to Stroika's own statics. What
        // this tests is that the program then exits cleanly (#1276: sqlite was shut down first, and a Windows Debug build
        // asserted in sqlite3_close)
        SQL::SQLite::Connection::Ptr      sSQLConnection_;
        Document::SQLite::Connection::Ptr sDocumentConnection_{nullptr};
        GTEST_TEST (Foundation_Database, SQLite_ConnectionHeldInStatic_)
        {
            TraceContextBumper ctx{"SQLite_ConnectionHeldInStatic_"};
            sSQLConnection_ = SQL::SQLite::Connection::New (SQL::SQLite::Connection::Options{.fInMemoryDB = "held-in-static-sql"sv});
            sSQLConnection_.Exec ("CREATE TABLE t (x INTEGER);"sv);
            sDocumentConnection_ =
                Document::SQLite::Connection::New (Document::SQLite::Connection::Options{.fInMemoryDB = "held-in-static-document"sv});
            (void)sDocumentConnection_.CreateCollection ("c"sv);
        }
    }
}
#endif

#if qStroika_HasComponent_mongocxxdriver
GTEST_TEST (Foundation_Database, SimpleMongoDBClientTest_)
{
    TraceContextBumper ctx{"SimpleMongoDBClientTest_"};
    if (sMongoConnectionString_) {
        String connectionString = *sMongoConnectionString_;
        using namespace Database::Document;
        using namespace Database::Document::MongoDBClient;

        Activator activator{Activator::eAllowReactivateFlag}; // must exist while using this library

        {
            try {
                AdminConnection::Ptr p = AdminConnection::New (AdminConnection::Options{.fConnectionTarget = connectionString});
                Set<String>          d = p->GetDatabases ();
                DbgTrace ("d={}"_f, d);
                auto ping = p.run_command ({{"ping", 1}});
                DbgTrace ("ping={}"_f, ping);
            }
            catch (...) {
                // test warning no mongo on address X so test skipped
                Stroika::Frameworks::Test::WarnTestIssue (Characters::ToString (current_exception ()));
                GTEST_SKIP () << "could not connect to the mongo server";
            }
        }

        try {
            const String kTestDBName_ = "MyTestDB"sv;
            auto         adminDB      = AdminConnection::New (AdminConnection::Options{.fConnectionTarget = connectionString});
            IgnoreExceptionsForCall (adminDB.DropDatabase (kTestDBName_));
            adminDB.CreateDatabase (kTestDBName_);
            Database::Document::Connection::Ptr p =
                MongoDBClient::Connection::New (MongoDBClient::Connection::Options{.fConnectionTarget = connectionString, .fDatabase = kTestDBName_});
            EXPECT_EQ (p.GetCollections ().size (), 0u);
            p->CreateCollection ("blah");
            DbgTrace ("collections={}"_f, p->GetCollections ());
            EXPECT_EQ (p.GetCollections (), Set<String>{"blah"});
            Database::Document::Collection::Ptr blah       = p.GetCollection ("blah");
            const Database::Document::Document  kTestObj1_ = Mapping<String, VariantValue>{{"x", 7}};
            auto                                id         = blah.Add (kTestObj1_);
            DbgTrace ("Added doc {}"_f, id);
            Database::Document::Document roundTripped = blah.Get (id).value_or (Database::Document::Document{});
            DbgTrace ("roundTripped  get value={}"_f, roundTripped);
            //EXPECT_EQ (kTestObj1_, roundTripped);
            auto rrs = blah.GetAll ();
            DbgTrace ("rrs  get value={}"_f, rrs);
        }
        catch (...) {
            SkipTestPart ("the mongo server threw on the test operations");
        }
    }
    else {
        GTEST_SKIP () << "no mongo server to test against: set MONGO_CONNECTION_STRING or pass --mongoConnectionString";
    }
}
#endif

namespace {
    namespace DocumentDBTestBasics_ {
        using namespace Database::Document;
        void TestBasics1_ (Database::Document::Connection::Ptr p)
        {
            EXPECT_EQ (p.GetCollections ().size (), 0u);
            const String kCollectionName_ = "blah"sv;
            p->CreateCollection (kCollectionName_);
            EXPECT_EQ (p.GetCollections (), Set<String>{kCollectionName_});
            Database::Document::Collection::Ptr blah         = p.GetCollection (kCollectionName_);
            const Database::Document::Document  kTestObj1_   = Mapping<String, VariantValue>{{"x", 7}, {"y", 7}};
            Database::Document::IDType          id           = blah.Add (kTestObj1_);
            Database::Document::Document        roundTripped = blah.GetOrThrow (id, kOmitIDs);
            EXPECT_EQ (kTestObj1_, roundTripped);
            using DOC_ = Database::Document::Document;
            {
                Sequence<DOC_> rrs = blah.GetAll (nullopt, kOnlyIDs);
                EXPECT_EQ (rrs, (Sequence<DOC_>{DOC_{{kID, id}}}));
                const Database::Document::Document kTestObj1_Updated_ = Mapping<String, VariantValue>{{"x", 8}, {"z", "z"}};
                blah.Update (id, kTestObj1_Updated_); // only modify provided fields
                roundTripped = blah.GetOrThrow (id, kOmitIDs);
                EXPECT_EQ (roundTripped, (Mapping<String, VariantValue>{{"x", 8}, {"y", 7}, {"z", "z"}}));
                blah.Replace (id, kTestObj1_Updated_);
                roundTripped = blah.GetOrThrow (id, kOmitIDs);
                EXPECT_EQ (kTestObj1_Updated_, roundTripped);
            }
            {
                // test GetAll with projections, and filters...
                {
                    // Test test cases all have a single document:
                    const DOC_ kOneTestDoc_ = Mapping<String, VariantValue>{{"x", 8}, {kID, id}, {"z", "z"}};
                    EXPECT_EQ (blah.GetAll (), Sequence<DOC_>{kOneTestDoc_});

                    {
                        Sequence<DOC_> rrs =
#if qCompilerAndStdLib_XXXCLANG16Bug_Crasher_Buggy
                            blah.GetAll (Filter{{FilterElements::Equals{.fLHS = FilterElements::FieldName{"id"}, .fRHS = FilterElements::Value{id}}}})
#else
                            blah.GetAll (Filter{{FilterElements::Equals{.fLHS = FilterElements::FieldName{kID}, .fRHS = FilterElements::Value{id}}}})
#endif
                            ;
                        EXPECT_EQ (rrs, Sequence<DOC_>{kOneTestDoc_});
                    }
                    {
                        Sequence<DOC_> rrs = blah.GetAll (
                            Filter{{FilterElements::Equals{.fLHS = FilterElements::FieldName{"x"}, .fRHS = FilterElements::Value{8}}}});
                        EXPECT_EQ (rrs, Sequence<DOC_>{kOneTestDoc_});
                    }
                    {
                        Sequence<DOC_> rrs = blah.GetAll (
                            Filter{{FilterElements::Equals{.fLHS = FilterElements::FieldName{"x"}, .fRHS = FilterElements::Value{9}}}});
                        EXPECT_EQ (rrs, Sequence<DOC_>{});
                    }
                    // test conjunctions
#if !qCompilerAndStdLib_XXXCLANG16Bug_Crasher_Buggy
                    {
                        Sequence<DOC_> rrs = blah.GetAll (
                            Filter{{FilterElements::Equals{.fLHS = FilterElements::FieldName{"x"}, .fRHS = FilterElements::Value{8}},
                                    FilterElements::Equals{.fLHS = FilterElements::FieldName{"z"}, .fRHS = FilterElements::Value{"z"}}}});
                        EXPECT_EQ (rrs, Sequence<DOC_>{kOneTestDoc_});
                    }
#endif
#if !qCompilerAndStdLib_XXXCLANG16Bug_Crasher_Buggy
                    {
                        Sequence<DOC_> rrs = blah.GetAll (
                            Filter{{FilterElements::Equals{.fLHS = FilterElements::FieldName{"x"}, .fRHS = FilterElements::Value{8}},
                                    FilterElements::Equals{.fLHS = FilterElements::FieldName{"z"}, .fRHS = FilterElements::Value{"wrong"}}}});
                        EXPECT_EQ (rrs, Sequence<DOC_>{});
                    }
#endif

                    // Test with filter and projection
                    {
                        // a filter the database runs none of, or part of, leaving the rest to Matches - which needs the fields
                        // the projection drops
                        EXPECT_EQ (blah.GetAllIDs (Filter{
                                       {FilterElements::Equals{.fLHS = FilterElements::FieldName{"x"}, .fRHS = FilterElements::FieldName{"x"}}}}),
                                   Sequence<IDType>{id});
                        // and one it runs all of
                        Sequence<DOC_> rrs = blah.GetAll (
                            Filter{{FilterElements::Equals{.fLHS = FilterElements::FieldName{"x"}, .fRHS = FilterElements::Value{8}}}}, kOnlyIDs);
                        EXPECT_EQ (rrs, (Sequence<DOC_>{DOC_{{kID, id}}}));
                        EXPECT_EQ (blah.GetAllIDs (Filter{
                                       {FilterElements::Equals{.fLHS = FilterElements::FieldName{"x"}, .fRHS = FilterElements::Value{8}}}}),
                                   Sequence<IDType>{id});
                    }
                    {
                        Sequence<DOC_> rrs = blah.GetAll (
                            Filter{{FilterElements::Equals{.fLHS = FilterElements::FieldName{"x"}, .fRHS = FilterElements::Value{9}}}}, kOnlyIDs);
                        EXPECT_EQ (rrs, Sequence<DOC_>{});
                    }
                    {
                        Sequence<DOC_> rrs =
                            blah.GetAll (Filter{{FilterElements::Equals{.fLHS = FilterElements::FieldName{"x"}, .fRHS = FilterElements::Value{8}}}},
                                         Projection{Projection::eInclude, {kID, "z"}});
                        EXPECT_EQ (rrs, (Sequence<DOC_>{DOC_{{kID, id}, {"z", "z"}}}));
                        EXPECT_EQ (blah.Get (id, Projection{Projection::eInclude, {kID, "z"}}), (DOC_{{kID, id}, {"z", "z"}}));
                    }
                }
            }
        };

        void TestAddNewWithExternalKeysProvided_ (Database::Document::Connection::Ptr p)
        {
            Assert (p.GetOptions ().fAddAllowsExternallySpecifiedIDs); // caller must set this to test it!

            const String                        kCollectionName_ = "testy"sv;
            Database::Document::Collection::Ptr conn             = p->CreateCollection (kCollectionName_);

            EXPECT_TRUE (conn.GetAll ().empty ());

            using DOC_ = Database::Document::Document;
            {
                const DOC_ kOneTestDocWithNoID_ = Mapping<String, VariantValue>{{"x", 8}, {"z", "z"}};
                auto       id                   = conn.Add (kOneTestDocWithNoID_);
                DOC_       roundTripped         = conn.GetOrThrow (id);
                DOC_       expected             = Mapping<String, VariantValue>{{"x", 8}, {kID, id}, {"z", "z"}};
                EXPECT_EQ (roundTripped, expected);
            }
            {
                auto       id                 = Common::GUID::GenerateNew ().As<String> ();
                const DOC_ kOneTestDocWithID_ = Mapping<String, VariantValue>{{"x", 8}, {kID, id}, {"z", "z"}};
                EXPECT_EQ (conn.Add (kOneTestDocWithID_), id);
                DOC_ roundTripped = conn.GetOrThrow (id);
                EXPECT_EQ (roundTripped, kOneTestDocWithID_);
            }
            {
                // Replace is remove, then add newV using id - so an id not in the collection is added
                auto       id       = Common::GUID::GenerateNew ().As<String> ();
                const DOC_ kNewDoc_ = Mapping<String, VariantValue>{{"x", 9}};
                conn.Replace (id, kNewDoc_);
                DOC_ expected = Mapping<String, VariantValue>{{"x", 9}, {kID, id}};
                EXPECT_EQ (conn.Get (id), expected);
                // and replacing a document with what it already holds changes nothing, and is no error
                conn.Replace (id, kNewDoc_);
                EXPECT_EQ (conn.Get (id), expected);
            }
            {
                // AddOrUpdate of an ID not in the collection adds that document; of one in it, replaces it
                auto id = Common::GUID::GenerateNew ().As<String> ();
                EXPECT_EQ (conn.AddOrUpdate (DOC_{{kID, id}, {"x", 1}, {"y", 1}}), id);
                EXPECT_EQ (conn.Get (id), (DOC_{{kID, id}, {"x", 1}, {"y", 1}}));
                EXPECT_EQ (conn.AddOrUpdate (DOC_{{kID, id}, {"x", 2}}), id);
                EXPECT_EQ (conn.Get (id), (DOC_{{kID, id}, {"x", 2}}));
                // and of a document with no ID, adds it
                IDType newID = conn.AddOrUpdate (DOC_{{"x", 3}});
                EXPECT_EQ (conn.Get (newID), (DOC_{{kID, newID}, {"x", 3}}));
            }
        }

        // A filter's field names and values are data, whatever text they hold - quotes too: each matches only what is equal to it
        void TestFilterTextIsData_ (Database::Document::Connection::Ptr p)
        {
            using DOC_                            = Database::Document::Document;
            Database::Document::Collection::Ptr c = p->CreateCollection ("filtered"sv);
            const String                        kQuoted_{"O'Brien"sv};
            const String                        kInjection_{"' or '1'='1"sv};
            IDType                              quotedID    = c.Add (DOC_{{"name", kQuoted_}, {"n", VariantValue{}}, {"flag", false}});
            IDType                              injectionID = c.Add (DOC_{{"name", kInjection_}, {"n", 1}, {"flag", false}});
            IDType plainID  = c.Add (DOC_{{"name", "plain"}, {"n", 2}, {"flag", true}, {"f", 2.5}, {"it's", 3}});
            auto   idsWhere = [&] (const FilterElements::FieldName& field, const FilterElements::Value& value) {
                return c.GetAll (Filter{{FilterElements::Equals{.fLHS = field, .fRHS = value}}}).Map<Set<IDType>> ([] (const DOC_& d) {
                    return d.LookupValue (kID).As<String> ();
                });
            };
            EXPECT_EQ (idsWhere ("name"sv, FilterElements::Value{kQuoted_}), Set<IDType>{quotedID});
            EXPECT_EQ (idsWhere ("name"sv, FilterElements::Value{kInjection_}), Set<IDType>{injectionID});
            EXPECT_EQ (idsWhere (FilterElements::kID, FilterElements::Value{"x"_k + kInjection_}), Set<IDType>{});
            EXPECT_EQ (idsWhere (FilterElements::kID, FilterElements::Value{injectionID}), Set<IDType>{injectionID});
            EXPECT_EQ (idsWhere ("name') or 1=1 or ('1"sv, FilterElements::Value{"x"_k}), Set<IDType>{});
            // each type of value still matches what equals it
            EXPECT_EQ (idsWhere ("n"sv, FilterElements::Value{}), Set<IDType>{quotedID});
            EXPECT_EQ (idsWhere ("n"sv, FilterElements::Value{2}), Set<IDType>{plainID});
            EXPECT_EQ (idsWhere ("flag"sv, FilterElements::Value{true}), Set<IDType>{plainID});
            EXPECT_EQ (idsWhere ("f"sv, FilterElements::Value{2.5}), Set<IDType>{plainID});
            // and so are a projection's field names
            EXPECT_EQ (c.Get (plainID, Projection{Projection::eInclude, {kID, "it's"}}), (DOC_{{kID, plainID}, {"it's", 3}}));
            EXPECT_EQ (c.Get (plainID, Projection{Projection::eInclude, {kID, "name"}}), (DOC_{{kID, plainID}, {"name", "plain"}}));
            EXPECT_EQ (c.Get (plainID, Projection{Projection::eInclude, {kID, "flag"}}), (DOC_{{kID, plainID}, {"flag", true}}));
            EXPECT_EQ (c.Get (plainID, Projection{Projection::eInclude, {kID, "name", "n"}}), (DOC_{{kID, plainID}, {"name", "plain"}, {"n", 2}}));
        }

        // A projection gives what Projection::Apply gives - the fields it names, or all but those it omits - on every engine:
        // the id only where the projection keeps it, and a field the document lacks left out, not null
        void TestProjectionIsASubset_ (Database::Document::Connection::Ptr p)
        {
            using DOC_                             = Database::Document::Document;
            Database::Document::Collection::Ptr c  = p->CreateCollection ("projected"sv);
            IDType                              id = c.Add (DOC_{{"a", 1}, {"n", VariantValue{}}, {"s", "text"}});
            const DOC_                          whole{{kID, id}, {"a", 1}, {"n", VariantValue{}}, {"s", "text"}};
            for (const Projection& projection : {Projection{Projection::eInclude, {"a"}}, Projection{Projection::eInclude, {"a", "s"}},
                                                 Projection{Projection::eInclude, {"missing"}}, Projection{Projection::eInclude, {"a", "missing"}},
                                                 Projection{Projection::eInclude, {"n", "missing"}}, Projection{Projection::eInclude, {kID}},
                                                 Projection{Projection::eInclude, {kID, "a", "missing"}}, Projection{Projection::eOmit, {kID}},
                                                 Projection{Projection::eOmit, {"a"}}, Projection{Projection::eOmit, {kID, "a", "missing"}}}) {
                EXPECT_EQ (c.Get (id, projection), projection.Apply (whole)) << Characters::ToString (projection).AsNarrowSDKString ();
                EXPECT_EQ (c.GetAll (nullopt, projection), Sequence<DOC_>{projection.Apply (whole)})
                    << Characters::ToString (projection).AsNarrowSDKString ();
            }
        }

        // CreateIndex is advisory: an engine with indexes (SQLite, MongoDB) lists those it made, one without (the local engines)
        // none. Either way no filter's result changes, and creating an index the collection has, or dropping one it lacks, does
        // nothing - as does an index of kID alone, which every engine keeps.
#if qStroika_HasComponent_mongocxxdriver
        // A regex - written here by the driver, as Stroika writes none (VariantValue has no regex) - reads back as its pattern
        void TestMongoDBRegexRead_ (const String& connectionString, const String& dbName)
        {
            using bsoncxx::builder::basic::kvp;
            Database::Document::Collection::Ptr c =
                MongoDBClient::Connection::New (MongoDBClient::Connection::Options{.fConnectionTarget = connectionString, .fDatabase = dbName})
                    ->CreateCollection ("regex"sv);
            mongocxx::client                  client{mongocxx::uri{connectionString.AsUTF8<string> ()}};
            bsoncxx::builder::basic::document doc;
            doc.append (kvp ("re", bsoncxx::types::b_regex{"^a.c$", "i"}));
            auto   inserted = client[dbName.AsUTF8<string> ()]["regex"].insert_one (doc.view ());
            IDType id       = String{inserted->inserted_id ().get_oid ().value.to_string ()};
            EXPECT_EQ (c.Get (id)->LookupValue ("re"sv), VariantValue{"^a.c$"sv});
        }
#endif

        // An unsigned integer past int64's range - BSON's largest integer - round-trips: MongoDB keeps it as a Decimal128
        void TestMongoDBBigUnsigned_ (Database::Document::Connection::Ptr p)
        {
            using DOC_                            = Database::Document::Document;
            Database::Document::Collection::Ptr c = p->CreateCollection ("unsigned"sv);
            constexpr uint64_t                  kBig_{numeric_limits<uint64_t>::max ()};
            IDType                              id = c.Add (DOC_{{"big", VariantValue{kBig_}}, {"small", VariantValue{5u}}});
            DOC_                                d  = *c.Get (id);
            EXPECT_EQ (d.LookupValue ("big"sv).GetType (), VariantValue::eUnsignedInteger);
            EXPECT_EQ (d.LookupValue ("big"sv).As<uint64_t> (), kBig_);
            EXPECT_EQ (d.LookupValue ("small"sv).As<uint64_t> (), 5u);
        }

        void TestIndexes_ (Database::Document::Connection::Ptr p, bool hasIndexes)
        {
            using DOC_                            = Database::Document::Document;
            using Index                           = Database::Document::Index;
            Database::Document::Collection::Ptr c = p->CreateCollection ("indexed"sv);
            for (int i = 0; i < 10; ++i) {
                (void)c.Add (DOC_{{"a", i}, {"b", i % 3}});
            }
            const Filter kALessThan4_{{FilterElements::Less{.fLHS = FilterElements::FieldName{"a"}, .fRHS = FilterElements::Value{4}}}};
            const Index  byA{.fFields = {"a"}};
            const Index  byBThenA{.fFields = {"b", "a"}};
            EXPECT_EQ (c.GetIndexes (), Sequence<Index>{});
            c.CreateIndex (byA);
            c.CreateIndex (byA);
            c.CreateIndex (byBThenA);
            c.CreateIndex (Index{.fFields = {kID}});
            Sequence<Index> indexes = c.GetIndexes ();
            EXPECT_EQ (indexes.size (), hasIndexes ? 2u : 0u) << Characters::ToString (indexes).AsNarrowSDKString ();
            EXPECT_EQ (indexes.Contains (byA), hasIndexes);
            EXPECT_EQ (indexes.Contains (byBThenA), hasIndexes);
            EXPECT_EQ (c.GetAll (kALessThan4_).size (), 4u);
            c.DropIndex (byA);
            c.DropIndex (byA);
            c.DropIndex (Index{.fFields = {kID}});
            EXPECT_EQ (c.GetIndexes (), hasIndexes ? Sequence<Index>{byBThenA} : Sequence<Index>{});
            c.DropIndex (byBThenA);
            EXPECT_EQ (c.GetIndexes (), Sequence<Index>{});
            EXPECT_EQ (c.GetAll (kALessThan4_).size (), 4u);
        }

        // An Update naming fields changes just those - each to newV's value, or removed where newV has none - leaving the
        // document's other fields, and newV's fields not named, as they were; of a document not in the collection, it throws
        void TestPartialUpdate_ (Database::Document::Connection::Ptr p)
        {
            using DOC_                             = Database::Document::Document;
            using VVSeq_                           = Sequence<VariantValue>;
            using VVMap_                           = Mapping<String, VariantValue>;
            Database::Document::Collection::Ptr c  = p->CreateCollection ("partial"sv);
            IDType                              id = c.Add (DOC_{{"keep", 1}, {"set", 2}, {"remove", 3}, {"notNamed", 4}});
            c.Update (id, DOC_{{"set", "two"}, {"added", 5}, {"notNamed", 40}}, Set<String>{"set", "added", "remove"});
            const DOC_ kUpdated_{{"keep", 1}, {"set", "two"}, {"added", 5}, {"notNamed", 4}};
            EXPECT_EQ (c.GetOrThrow (id, kOmitIDs), kUpdated_);
            // naming no field changes nothing
            c.Update (id, DOC_{{"keep", 99}}, Set<String>{});
            EXPECT_EQ (c.GetOrThrow (id, kOmitIDs), kUpdated_);
            // the ID is no field: Update (newV) names each of newV's keys, the ID among them, and writes just the others
            c.Update (DOC_{{kID, id}, {"keep", 10}});
            EXPECT_EQ (c.GetOrThrow (id, kOmitIDs), (DOC_{{"keep", 10}, {"set", "two"}, {"added", 5}, {"notNamed", 4}}));
            // a name names a top-level field, whatever it holds - a dot, quotes, a backslash
            const String kOddName_{"a.b 'c' \"d\" \\e"sv};
            c.Update (id, DOC_{{kOddName_, 1}, {"a", 2}}, Set<String>{kOddName_, "a"});
            EXPECT_EQ (c.GetOrThrow (id, kOmitIDs), (DOC_{{"keep", 10}, {"set", "two"}, {"added", 5}, {"notNamed", 4}, {kOddName_, 1}, {"a", 2}}));
            c.Update (id, DOC_{}, Set<String>{kOddName_, "a"});
            EXPECT_EQ (c.GetOrThrow (id, kOmitIDs), (DOC_{{"keep", 10}, {"set", "two"}, {"added", 5}, {"notNamed", 4}}));
            // a value of each type reads back as it does written with the whole document
            const DateTime kNow_ = DateTime::Now ();
            const DOC_     kEveryType_{
                {"null", VariantValue{}},
                {"bool", true},
                {"integer", -3},
                {"unsigned", 3u},
                {"float", 0.1 + 0.2},
                {"date", kNow_.GetDate ()},
                {"datetime", kNow_},
                {"string", "text"},
                {"emptyString", ""},
                {"blob", Memory::BLOB{0x1, 0x2, 0x3}},
                {"array", VariantValue{VVSeq_{1, "two", VariantValue{VVSeq_{3}}}}},
                {"map", VariantValue{VVMap_{{"k", 1}, {"null", VariantValue{}}, {"empty", ""}, {"nested", VariantValue{VVMap_{{"k2", false}}}}}}},
            };
            IDType wholeID = c.Add (DOC_{{"keep", 1}});
            IDType partID  = c.Add (DOC_{{"keep", 1}});
            DOC_   whole   = kEveryType_;
            whole.Add ("keep"sv, 1);
            c.Replace (wholeID, whole);
            c.Update (partID, kEveryType_, Set<String>{kEveryType_.Keys ()});
            EXPECT_EQ (c.GetOrThrow (partID, kOmitIDs), c.GetOrThrow (wholeID, kOmitIDs));
            // and "" as "", not as null - at any depth
            const DOC_ kWholeRead_ = c.GetOrThrow (wholeID, kOmitIDs);
            EXPECT_EQ (kWholeRead_.LookupValue ("emptyString"sv).GetType (), VariantValue::eString);
            EXPECT_EQ (kWholeRead_.LookupValue ("map"sv).As<VVMap_> ().LookupValue ("empty"sv).GetType (), VariantValue::eString);
            // of a document not in the collection, an Update throws, adding nothing
            c.Remove (id);
            EXPECT_ANY_THROW (c.Update (id, DOC_{{"keep", 1}}, Set<String>{"keep"}));
            EXPECT_EQ (c.Get (id), nullopt);
        }

        // A filter matches the same documents on every engine, whether the database runs its comparisons or Matches does
        // (FilterElements::Comparison says what each means): one table of documents, filters, and the documents each matches
        void TestFilterTable_ (Database::Document::Connection::Ptr p)
        {
            namespace FE = FilterElements;
            using DOC_   = Database::Document::Document;
            using FN_    = FE::FieldName;
            using V_     = FE::Value;
            const Date     kDay_{Year{2026}, December, day{7}};
            const DateTime kAfternoon_{kDay_, TimeOfDay{16, 0, 0}, Timezone::kUTC};
            const DateTime kMidnight_{kDay_, TimeOfDay{0, 0, 0}, Timezone::kUTC};
            const DateTime kNextMidnight_{Date{Year{2026}, December, day{8}}, TimeOfDay{0, 0, 0}, Timezone::kUTC};

            // times, for the field "t": stored in UTC, to the nanosecond - so in time order, whatever their zones
            const DateTime kNoon_{kDay_, TimeOfDay{12h}, Timezone::kUTC};
            const DateTime kJustAfterNoon_{kDay_, TimeOfDay{12h + 500ms}, Timezone::kUTC};
            const DateTime kHalfPastNoon_{kDay_, TimeOfDay{12h + 30min}, Timezone::kUTC};
            const DateTime kHalfPastNoonInNewYork_{kDay_, TimeOfDay{7h + 30min}, Timezone{-5 * 60}}; // the same moment
            const DateTime kOne_{kDay_, TimeOfDay{13h}, Timezone::kUTC};

            // arrays, for the field "arr" (not supported: a field holding one never matches)
            const VariantValue kNumbers_{Sequence<VariantValue>{1, 9}};
            const VariantValue kNullTrueRed_{Sequence<VariantValue>{VariantValue{}, true, "red"_k}};

            // each named by its "name"; added in this order, so their IDs are in this order too, as text - given here where the
            // engine allows, else generated (1, 2, ... 9)
            const Sequence<DOC_> kDocs_{
                DOC_{{"name", "a"}, {"n", 1}, {"m", 1}, {"s", "apple"}, {"b", true}, {"arr", 1}, {"t", kNoon_}},
                DOC_{{"name", "b"}, {"n", 2.5}, {"m", 3}, {"s", "banana"}, {"b", false}, {"t", kJustAfterNoon_}},
                DOC_{{"name", "c"}, {"n", 10u}, {"s", "Cherry"}, {"t", kHalfPastNoonInNewYork_}},
                DOC_{{"name", "d"}, {"n", "5"}, {"s", 5}},
                DOC_{{"name", "e"}, {"n", true}, {"s", VariantValue{}}},
                DOC_{{"name", "f"}, {"n", VariantValue{}}, {"s", kDay_}},
                DOC_{{"name", "g"}, {"s", kAfternoon_}, {"u", -9'223'372'036'854'775'803LL}}, // 2^63 + 5 - 2^64: kHuge_ cast to an int64
                DOC_{{"name", "h"}, {"n", -3}, {"s", "app"}, {"arr", kNumbers_}},
                DOC_{{"name", "i"}, {"n", 9'007'199'254'740'993LL}, {"arr", kNullTrueRed_}}, // n: 2^53 + 1, which no double holds
            };
            const unsigned long long kHuge_ = 9'223'372'036'854'775'813ULL; // 2^63 + 5: an unsigned past every int64
            const FN_                kN_{"n"};
            const FN_                kM_{"m"};
            const FN_                kS_{"s"};
            const FN_                kB_{"b"};
            const FN_                kU_{"u"};
            const FN_                kArr_{"arr"};
            const FN_                kT_{"t"};
            struct Row_ {
                Sequence<FE::Operation> fConjunction; // a kID comparison's value names a document: the test puts its ID there
                Set<String>             fMatches;     // the names of the documents the filter matches
            };
            const Sequence<Row_> kTable_{
                // numbers: exactly, integers and floats alike - and nothing else
                {{FE::Equals{kN_, V_{1}}}, {"a"}},
                {{FE::Equals{kN_, V_{1.0}}}, {"a"}},
                {{FE::Equals{kN_, V_{10}}}, {"c"}},
                {{FE::Less{kN_, V_{2.5}}}, {"a", "h"}},
                {{FE::LessOrEqual{kN_, V_{2.5}}}, {"a", "b", "h"}},
                {{FE::Greater{kN_, V_{2}}}, {"b", "c", "i"}},
                {{FE::GreaterOrEqual{kN_, V_{10u}}}, {"c", "i"}},
                {{FE::GreaterOrEqual{kN_, V_{1}}, FE::Less{kN_, V_{10}}}, {"a", "b"}},
                {{FE::Greater{kN_, V_{9'007'199'254'740'992.0}}}, {"i"}},
                {{FE::Equals{kN_, V_{9'007'199'254'740'992.0}}}, {}},
                {{FE::Equals{kU_, V_{kHuge_}}}, {}},
                {{FE::Less{kU_, V_{kHuge_}}}, {"g"}},
                {{FE::GreaterOrEqual{kU_, V_{kHuge_}}}, {}},
                // several comparisons of one field: each holds
                {{FE::Equals{kN_, V_{1}}, FE::Equals{kN_, V_{1}}}, {"a"}},
                {{FE::Equals{kN_, V_{1}}, FE::Equals{kN_, V_{2.5}}}, {}},
                {{FE::GreaterOrEqual{kN_, V_{1}}, FE::Less{kN_, V_{10}}, FE::Greater{kN_, V_{1}}}, {"b"}},
                // text: by code point, case-sensitive - a Date or DateTime as its ISO 8601 text
                {{FE::Equals{kS_, V_{"apple"_k}}}, {"a"}},
                {{FE::Less{kS_, V_{"apple"_k}}}, {"c", "f", "g", "h"}},
                {{FE::GreaterOrEqual{kS_, V_{"b"_k}}}, {"b"}},
                {{FE::Greater{kS_, V_{""_k}}}, {"a", "b", "c", "f", "g", "h"}},
                {{FE::Equals{kS_, V_{""_k}}}, {}},
                {{FE::Equals{kS_, V_{kDay_}}}, {"f"}},
                {{FE::GreaterOrEqual{kS_, V_{kMidnight_}}, FE::Less{kS_, V_{kNextMidnight_}}}, {"g"}},
                // a DateTime: in time order, to the nanosecond, whatever the zone it was written or compared in
                {{FE::Less{kT_, V_{kJustAfterNoon_}}}, {"a"}},
                {{FE::Greater{kT_, V_{kNoon_}}}, {"b", "c"}},
                {{FE::Equals{kT_, V_{kHalfPastNoon_}}}, {"c"}},
                {{FE::Equals{kT_, V_{kHalfPastNoonInNewYork_}}}, {"c"}},
                {{FE::GreaterOrEqual{kT_, V_{kJustAfterNoon_}}, FE::Less{kT_, V_{kOne_}}}, {"b", "c"}},
                // a field of another kind never matches: a number is not text, a bool or null no number
                {{FE::Equals{kN_, V_{"5"_k}}}, {"d"}},
                {{FE::Less{kN_, V_{"6"_k}}}, {"d"}},
                {{FE::Less{kS_, V_{6}}}, {"d"}},
                // not supported: a field holding an array never matches - where MongoDB alone would match it if any element did
                {{FE::Equals{kArr_, V_{1}}}, {"a"}},
                {{FE::Greater{kArr_, V_{3}}, FE::Less{kArr_, V_{5}}}, {}},
                {{FE::Less{kArr_, V_{10}}}, {"a"}},
                {{FE::Equals{kArr_, V_{}}}, {"b", "c", "d", "e", "f", "g"}},
                {{FE::Equals{kArr_, V_{true}}}, {}},
                {{FE::Equals{kArr_, V_{"red"_k}}}, {}},
                {{FE::Equals{kArr_, kN_}}, {"a"}},
                // Equals null: a null, or no such field; Equals a bool: that bool
                {{FE::Equals{kN_, V_{}}}, {"f", "g"}},
                {{FE::Equals{kS_, V_{}}}, {"e", "i"}},
                {{FE::Equals{kN_, V_{true}}}, {"e"}},
                {{FE::Equals{kB_, V_{true}}}, {"a"}},
                {{FE::Equals{kB_, V_{false}}}, {"b"}},
                // a field compared with another
                {{FE::Equals{kN_, kM_}}, {"a"}},
                {{FE::Less{kN_, kM_}}, {"b"}},
                // the ID, as text
                {{FE::Equals{FE::kID, V_{"c"_k}}}, {"c"}},
                {{FE::Equals{FE::kID, V_{"c"_k}}, FE::Equals{FE::kID, V_{"c"_k}}}, {"c"}},
                {{FE::Equals{FE::kID, V_{"c"_k}}, FE::Equals{FE::kID, V_{"d"_k}}}, {}},
                {{FE::GreaterOrEqual{FE::kID, V_{"b"_k}}, FE::Less{FE::kID, V_{"d"_k}}}, {"b", "c"}},
                {{FE::Greater{FE::kID, V_{"h"_k}}}, {"i"}},
                {{FE::LessOrEqual{FE::kID, V_{"a"_k}}}, {"a"}},
                {{FE::GreaterOrEqual{FE::kID, V_{"a"_k}}, FE::Less{FE::kID, V_{"e"_k}}, FE::Greater{kN_, V_{2}}}, {"b", "c"}},
            };

            Database::Document::Collection::Ptr c = p->CreateCollection ("table"sv);
            Mapping<String, IDType>             idOf; // each document's ID, by its name
            const bool                          givesIDs = p.GetOptions ().fAddAllowsExternallySpecifiedIDs;
            unsigned int                        n        = 0;
            optional<IDType>                    lastID;
            for (DOC_ d : kDocs_) {
                optional<IDType> given;
                if (givesIDs) {
                    given = "00000000-0000-0000-0000-{:012}"_f(++n); // a GUID: every engine takes one
                    d.Add (kID, *given);
                }
                IDType id = c.Add (d);
                // the rows below need the ID given, or IDs in the order added
                if (given) {
                    ASSERT_EQ (id, *given);
                }
                if (lastID) {
                    ASSERT_LT (*lastID, id);
                }
                lastID = id;
                idOf.Add (d.LookupValue ("name"sv).As<String> (), id);
            }
            auto withIDs = [&] (const FE::Operation& op) {
                return visit (
                    [&] (auto comparison) -> FE::Operation {
                        if (comparison.fLHS == FE::kID) {
                            comparison.fRHS = V_{idOf[get<V_> (comparison.fRHS).template As<String> ()]};
                        }
                        return comparison;
                    },
                    op);
            };
            auto namesOf = [] (const Iterable<DOC_>& docs) {
                return docs.Map<Set<String>> ([] (const DOC_& d) { return d.LookupValue ("name"sv).As<String> (); });
            };
            Sequence<DOC_> all = c.GetAll ();
            for (const Row_& row : kTable_) {
                Filter filter{row.fConjunction.Map<Sequence<FE::Operation>> (withIDs)};
                EXPECT_EQ (namesOf (c.GetAll (filter)), row.fMatches) << Characters::ToString (filter);
                // and the same documents' IDs, as a projection gets them
                EXPECT_EQ (Set<IDType> (c.GetAllIDs (filter)), row.fMatches.Map<Set<IDType>> ([&] (const String& name) { return idOf[name]; }))
                    << Characters::ToString (filter);
                // and Matches, given each document, says the same
                EXPECT_EQ (namesOf (all.Where ([&] (const DOC_& d) { return filter.Matches (d); })), row.fMatches) << Characters::ToString (filter);
            }
            // a DateTime reads back as it is stored: its moment in UTC, with all 9 digits of its fraction of a second
            EXPECT_EQ (c.GetOrThrow (idOf["c"]).LookupValue ("t"sv), VariantValue{"2026-12-07T12:30:00.000000000Z"_k});
        }

        // A comparison of the ID compares its text, however the database keeps it - MongoDB keeps an ID of 24 hex digits, as the
        // IDs it makes are, as an ObjectId, and others as strings: each matches the IDs Matches does (so not run on
        // LocalDocumentDB, which takes only GUIDs as IDs, and leaves every comparison to Matches)
        void TestIDComparisons_ (Database::Document::Connection::Ptr p)
        {
            namespace FE                          = FilterElements;
            using DOC_                            = Database::Document::Document;
            Database::Document::Collection::Ptr c = p->CreateCollection ("ids"sv);
            for (int i = 0; i < 3; ++i) {
                c.Add (DOC_{{"n", i}}); // an ID the engine makes
            }
            if (p.GetOptions ().fAddAllowsExternallySpecifiedIDs) {
                // 24 hex digits, and texts beside them
                for (const String& id : {"000000000000000000000000"_k, "0123456789abcdef01234567"_k, "0fffffffffffffffffffffff"_k,
                                         "100000000000000000000000"_k, "ffffffffffffffffffffffff"_k, "0123456789abcdef0123456"_k,
                                         "0123456789abcdef012345678"_k, "0"_k, "0f"_k, "0g"_k, "1"_k, "/"_k, "A"_k, "g"_k}) {
                    c.Add (DOC_{{kID, id}});
                }
            }
            const Sequence<IDType> kIDs_ = c.GetAllIDs ();
            const Sequence<DOC_>   kAll_ = c.GetAll ();
            auto                   idsOf = [] (const Iterable<DOC_>& docs) {
                return docs.Map<Set<IDType>> ([] (const DOC_& d) { return d.LookupValue (kID).As<String> (); });
            };
            auto check = [&] (const Filter& filter) {
                EXPECT_EQ (Set<IDType> (c.GetAllIDs (filter)), idsOf (kAll_.Where ([&] (const DOC_& d) { return filter.Matches (d); })))
                    << Characters::ToString (filter);
            };
            // compared with each ID, and with texts beside it: longer, in upper case, its first 10 characters, and those followed
            // by a character below the hex digits, between them, or above them - and a 24 character text of no hex digits, last
            Sequence<String> values{""_k, "/"_k, "0g"_k, "fg"_k, "g"_k, "ffffffffffffffffffffffffx"_k};
            for (const IDType& id : kIDs_) {
                String prefix = id.SubString (0, min<size_t> (id.size (), 10));
                for (const String& v : {id, id + "x"_k, id.ToUpperCase (), prefix, prefix + "-"_k, prefix + "G"_k, prefix + "g"_k}) {
                    values += v;
                }
            }
            values += "cpu/2026-12-07T00:00:00Z"_k;
            for (const String& v : values) {
                check (Filter{{FE::Equals{FE::kID, FE::Value{v}}}});
                check (Filter{{FE::Less{FE::kID, FE::Value{v}}}});
                check (Filter{{FE::LessOrEqual{FE::kID, FE::Value{v}}}});
                check (Filter{{FE::Greater{FE::kID, FE::Value{v}}}});
                check (Filter{{FE::GreaterOrEqual{FE::kID, FE::Value{v}}}});
            }
            // and ranges, from each ID to each
            for (const IDType& low : kIDs_) {
                for (const IDType& high : kIDs_) {
                    check (Filter{{FE::GreaterOrEqual{FE::kID, FE::Value{low}}, FE::Less{FE::kID, FE::Value{high}}}});
                    check (Filter{{FE::Greater{FE::kID, FE::Value{low + "x"_k}}, FE::LessOrEqual{FE::kID, FE::Value{high.ToUpperCase ()}}}});
                }
            }
            // from "0", before "1": the IDs starting with "0"
            EXPECT_EQ (Set<IDType> (c.GetAllIDs (Filter{{FE::GreaterOrEqual{FE::kID, FE::Value{"0"_k}}, FE::Less{FE::kID, FE::Value{"1"_k}}}})),
                       Set<IDType> (kIDs_.Where ([] (const IDType& id) { return id.StartsWith ("0"_k); })));
        }

#if qStroika_HasComponent_mongocxxdriver
        GTEST_TEST (Foundation_Database, DocumentDBTestBasics_mongocxxdriver)
        {
            TraceContextBumper ctx{"DocumentDBTestBasics_mongocxxdriver"};
            if (sMongoConnectionString_) {
                String connectionString = *sMongoConnectionString_;
                // Test against mongo connection (hardwired value or ENV VAR)
                using namespace Database::Document::MongoDBClient;

                Activator activator{Activator::eAllowReactivateFlag}; // must exist while using this library
                {
                    ConnectionPool connectionPool{connectionString}; // test connection-pool based access
                    try {
                        AdminConnection::Ptr  p    = AdminConnection::New (AdminConnection::Options{.fConnectionTarget = connectionPool});
                        Set<String>           d    = p->GetDatabases ();
                        [[maybe_unused]] auto ping = p.run_command ({{"ping", 1}});
                    }
                    catch (...) {
                        Stroika::Frameworks::Test::WarnTestIssue (Characters::ToString (current_exception ()));
                    }
                    {
                        const String kTestDBName_ = "MyTestDB"sv;
                        auto         adminDB      = AdminConnection::New (AdminConnection::Options{.fConnectionTarget = connectionPool});
                        IgnoreExceptionsForCall (adminDB.DropDatabase (kTestDBName_));
                        adminDB.CreateDatabase (kTestDBName_);
                        Database::Document::Connection::Ptr p = MongoDBClient::Connection::New (
                            MongoDBClient::Connection::Options{.fConnectionTarget = connectionPool, .fDatabase = kTestDBName_});
                        TestBasics1_ (p);
                    }
                    {
                        const String kTestDBName_ = "MyTestDB2"sv;
                        auto         adminDB      = AdminConnection::New (AdminConnection::Options{.fConnectionTarget = connectionPool});
                        IgnoreExceptionsForCall (adminDB.DropDatabase (kTestDBName_));
                        adminDB.CreateDatabase (kTestDBName_);
                        Database::Document::Connection::Ptr p = MongoDBClient::Connection::New (MongoDBClient::Connection::Options{
                            /*.fAddAllowsExternallySpecifiedIDs = true, */ .fConnectionTarget = connectionPool, .fDatabase = kTestDBName_});
                        TestAddNewWithExternalKeysProvided_ (p);
                    }
                    {
                        const String kTestDBName_ = "MyTestDB3"sv;
                        auto         adminDB      = AdminConnection::New (AdminConnection::Options{.fConnectionTarget = connectionPool});
                        IgnoreExceptionsForCall (adminDB.DropDatabase (kTestDBName_));
                        adminDB.CreateDatabase (kTestDBName_);
                        TestFilterTextIsData_ (MongoDBClient::Connection::New (
                            MongoDBClient::Connection::Options{.fConnectionTarget = connectionPool, .fDatabase = kTestDBName_}));
                    }
                    {
                        const String kTestDBName_ = "MyTestDB-projection"sv;
                        auto         adminDB      = AdminConnection::New (AdminConnection::Options{.fConnectionTarget = connectionPool});
                        IgnoreExceptionsForCall (adminDB.DropDatabase (kTestDBName_));
                        adminDB.CreateDatabase (kTestDBName_);
                        TestProjectionIsASubset_ (MongoDBClient::Connection::New (
                            MongoDBClient::Connection::Options{.fConnectionTarget = connectionPool, .fDatabase = kTestDBName_}));
                    }
                    {
                        const String kTestDBName_ = "MyTestDB-indexes"sv;
                        auto         adminDB      = AdminConnection::New (AdminConnection::Options{.fConnectionTarget = connectionPool});
                        IgnoreExceptionsForCall (adminDB.DropDatabase (kTestDBName_));
                        adminDB.CreateDatabase (kTestDBName_);
                        TestIndexes_ (MongoDBClient::Connection::New (
                                          MongoDBClient::Connection::Options{.fConnectionTarget = connectionPool, .fDatabase = kTestDBName_}),
                                      true);
                    }
                    {
                        const String kTestDBName_ = "MyTestDB-unsigned"sv;
                        auto         adminDB      = AdminConnection::New (AdminConnection::Options{.fConnectionTarget = connectionPool});
                        IgnoreExceptionsForCall (adminDB.DropDatabase (kTestDBName_));
                        adminDB.CreateDatabase (kTestDBName_);
                        TestMongoDBBigUnsigned_ (MongoDBClient::Connection::New (
                            MongoDBClient::Connection::Options{.fConnectionTarget = connectionPool, .fDatabase = kTestDBName_}));
                    }
                    {
                        const String kTestDBName_ = "MyTestDB-regex"sv;
                        auto         adminDB      = AdminConnection::New (AdminConnection::Options{.fConnectionTarget = connectionPool});
                        IgnoreExceptionsForCall (adminDB.DropDatabase (kTestDBName_));
                        adminDB.CreateDatabase (kTestDBName_);
                        TestMongoDBRegexRead_ (connectionString, kTestDBName_);
                    }
                    {
                        const String kTestDBName_ = "MyTestDB4"sv;
                        auto         adminDB      = AdminConnection::New (AdminConnection::Options{.fConnectionTarget = connectionPool});
                        IgnoreExceptionsForCall (adminDB.DropDatabase (kTestDBName_));
                        adminDB.CreateDatabase (kTestDBName_);
                        EXPECT_NO_THROW (TestPartialUpdate_ (MongoDBClient::Connection::New (
                            MongoDBClient::Connection::Options{.fConnectionTarget = connectionPool, .fDatabase = kTestDBName_})));
                    }
                    {
                        const String kTestDBName_ = "MyTestDB5"sv;
                        auto         adminDB      = AdminConnection::New (AdminConnection::Options{.fConnectionTarget = connectionPool});
                        IgnoreExceptionsForCall (adminDB.DropDatabase (kTestDBName_));
                        adminDB.CreateDatabase (kTestDBName_);
                        EXPECT_NO_THROW (TestFilterTable_ (MongoDBClient::Connection::New (
                            MongoDBClient::Connection::Options{.fConnectionTarget = connectionPool, .fDatabase = kTestDBName_})));
                    }
                    {
                        const String kTestDBName_ = "MyTestDB6"sv;
                        auto         adminDB      = AdminConnection::New (AdminConnection::Options{.fConnectionTarget = connectionPool});
                        IgnoreExceptionsForCall (adminDB.DropDatabase (kTestDBName_));
                        adminDB.CreateDatabase (kTestDBName_);
                        EXPECT_NO_THROW (TestIDComparisons_ (MongoDBClient::Connection::New (
                            MongoDBClient::Connection::Options{.fConnectionTarget = connectionPool, .fDatabase = kTestDBName_})));
                    }
                }
            }
            else {
                GTEST_SKIP () << "no mongo server to test against: set MONGO_CONNECTION_STRING or pass --mongoConnectionString";
            }
        }
#endif

#if qStroika_HasComponent_sqlite
        GTEST_TEST (Foundation_Database, DocumentDBTestBasics_sqlite)
        {
            TraceContextBumper ctx{"DocumentDBTestBasics_sqlite"};
            EXPECT_NO_THROW ({
                Database::Document::Connection::Ptr p = SQLite::Connection::New (SQLite::Connection::Options{.fTemporaryDB = "phred"sv});
                TestBasics1_ (p);
            });
            EXPECT_NO_THROW ({
                Database::Document::Connection::Ptr p =
                    SQLite::Connection::New (SQLite::Connection::Options{/*.fAddAllowsExternallySpecifiedIDs = true, */ .fTemporaryDB = "phred2"sv});
                TestAddNewWithExternalKeysProvided_ (p);
            });
            EXPECT_NO_THROW ({
                Database::Document::Connection::Ptr p = SQLite::Connection::New (SQLite::Connection::Options{.fInMemoryDB = ""sv});
                TestBasics1_ (p);
            });
            EXPECT_NO_THROW ({
                Database::Document::Connection::Ptr p =
                    SQLite::Connection::New (SQLite::Connection::Options{/*.fAddAllowsExternallySpecifiedIDs = true, */ .fInMemoryDB = ""sv});
                TestAddNewWithExternalKeysProvided_ (p);
            });
            EXPECT_NO_THROW ({
                IO::FileSystem::ScopedTmpFile       dbFileName{"DocumentDBTestBasics-TEST-sqlite.db"};
                Database::Document::Connection::Ptr p = SQLite::Connection::New (SQLite::Connection::Options{.fDBPath = dbFileName});
                TestBasics1_ (p);
            });
            EXPECT_NO_THROW ({
                IO::FileSystem::ScopedTmpFile       dbFileName{"DocumentDBTestBasics-TEST-sqlite.db"};
                Database::Document::Connection::Ptr p =
                    SQLite::Connection::New (SQLite::Connection::Options{/*.fAddAllowsExternallySpecifiedIDs = true, */ .fDBPath = dbFileName});
                TestAddNewWithExternalKeysProvided_ (p);
            });
            EXPECT_NO_THROW (TestFilterTextIsData_ (SQLite::Connection::New (SQLite::Connection::Options{.fInMemoryDB = ""sv})));
            EXPECT_NO_THROW (TestProjectionIsASubset_ (SQLite::Connection::New (SQLite::Connection::Options{.fInMemoryDB = ""sv})));
            EXPECT_NO_THROW (TestIndexes_ (SQLite::Connection::New (SQLite::Connection::Options{.fInMemoryDB = ""sv}), true));
            EXPECT_NO_THROW ({
                SQLite::Connection::Options options{.fInMemoryDB = ""sv};
                options.fAddAllowsExternallySpecifiedIDs = false; // the table's id is then an INTEGER
                TestIndexes_ (SQLite::Connection::New (options), true);
            });
            EXPECT_NO_THROW ({
                SQLite::Connection::Options options{.fInMemoryDB = ""sv};
                options.fAddAllowsExternallySpecifiedIDs = false; // the table's id is then an INTEGER
                TestProjectionIsASubset_ (SQLite::Connection::New (options));
            });
            EXPECT_NO_THROW ({
                SQLite::Connection::Options options{.fInMemoryDB = ""sv};
                options.fAddAllowsExternallySpecifiedIDs = false; // the table's id is then an INTEGER
                TestFilterTextIsData_ (SQLite::Connection::New (options));
            });
            EXPECT_NO_THROW (TestPartialUpdate_ (SQLite::Connection::New (SQLite::Connection::Options{.fInMemoryDB = ""sv})));
            EXPECT_NO_THROW ({
                SQLite::Connection::Options options{.fInMemoryDB = ""sv};
                options.fAddAllowsExternallySpecifiedIDs = false; // the table's id is then an INTEGER
                TestPartialUpdate_ (SQLite::Connection::New (options));
            });
            EXPECT_NO_THROW (TestFilterTable_ (SQLite::Connection::New (SQLite::Connection::Options{.fTemporaryDB = "table"sv})));
            EXPECT_NO_THROW ({
                SQLite::Connection::Options options{.fTemporaryDB = "table-integer-ids"sv};
                options.fAddAllowsExternallySpecifiedIDs = false; // the table's id is then an INTEGER
                TestFilterTable_ (SQLite::Connection::New (options));
            });
            EXPECT_NO_THROW (TestIDComparisons_ (SQLite::Connection::New (SQLite::Connection::Options{.fInMemoryDB = ""sv})));
            EXPECT_NO_THROW ({
                SQLite::Connection::Options options{.fInMemoryDB = ""sv};
                options.fAddAllowsExternallySpecifiedIDs = false; // the table's id is then an INTEGER
                TestIDComparisons_ (SQLite::Connection::New (options));
            });
        }
#endif

#if qStroika_HasComponent_sqlite
        GTEST_TEST (Foundation_Database, DocumentDB_AddOrUpdate_OneStep_sqlite)
        {
            // AddOrUpdate of an ID writes it in one step: another connection adding that ID right after any lookup AddOrUpdate
            // makes (from the operation callback) does not make it fail, and the document ends as AddOrUpdate wrote it
            TraceContextBumper ctx{"DocumentDB_AddOrUpdate_OneStep_sqlite"};
            using DOC_ = Database::Document::Document;
            IO::FileSystem::ScopedTmpFile dbFileName{"AddOrUpdate-TEST-sqlite.db"};
            SQLite::Connection::Ptr       other = SQLite::Connection::New (SQLite::Connection::Options{.fDBPath = dbFileName});
            (void)other->CreateCollection ("c"sv);
            const IDType                id = Common::GUID::GenerateNew ().As<String> ();
            SQLite::Connection::Options options{.fDBPath = dbFileName};
            options.fOperationLoggingCallback = [&] (Database::Document::Connection::Operation op, const Database::Document::Connection::Ptr&,
                                                     const optional<String>& collectionName, const exception_ptr&) {
                if (op == Database::Document::Connection::Operation::eCompletedRead and collectionName == "c"_k) {
                    IgnoreExceptionsForCall ((void)other.GetCollection ("c"sv).Add (DOC_{{kID, id}, {"by", "other"}}));
                }
            };
            Database::Document::Collection::Ptr c = SQLite::Connection::New (options).GetCollection ("c"sv);
            EXPECT_NO_THROW (c.AddOrUpdate (DOC_{{kID, id}, {"by", "this"}}));
            EXPECT_EQ (c.GetAll (), (Sequence<DOC_>{DOC_{{kID, id}, {"by", "this"}}}));
        }
        GTEST_TEST (Foundation_Database, DocumentDB_PartialUpdate_OneStep_sqlite)
        {
            // An Update naming fields writes them in one step: another connection removing the document right after any lookup
            // the Update makes (from the operation callback) - else right after the Update - leaves it removed, not re-created
            // from what the lookup read
            TraceContextBumper ctx{"DocumentDB_PartialUpdate_OneStep_sqlite"};
            using DOC_ = Database::Document::Document;
            IO::FileSystem::ScopedTmpFile dbFileName{"PartialUpdate-TEST-sqlite.db"};
            SQLite::Connection::Ptr       other = SQLite::Connection::New (SQLite::Connection::Options{.fDBPath = dbFileName});
            const IDType                  id    = other->CreateCollection ("c"sv).Add (DOC_{{"x", 1}, {"y", 1}});
            bool                          removed{false};
            SQLite::Connection::Options   options{.fDBPath = dbFileName};
            options.fOperationLoggingCallback = [&] (Database::Document::Connection::Operation op, const Database::Document::Connection::Ptr&,
                                                     const optional<String>& collectionName, const exception_ptr&) {
                if (op == Database::Document::Connection::Operation::eCompletedRead and collectionName == "c"_k and not removed) {
                    removed = true;
                    IgnoreExceptionsForCall (other.GetCollection ("c"sv).Remove (id));
                }
            };
            Database::Document::Collection::Ptr c = SQLite::Connection::New (options).GetCollection ("c"sv);
            IgnoreExceptionsForCall (c.Update (id, DOC_{{"x", 2}}, Set<String>{"x"}));
            if (not removed) {
                other.GetCollection ("c"sv).Remove (id);
            }
            EXPECT_EQ (other.GetCollection ("c"sv).Get (id), nullopt);
            // and an Update naming fields of the removed document throws, adding nothing
            EXPECT_ANY_THROW (c.Update (id, DOC_{{"x", 3}}, Set<String>{"x"}));
            EXPECT_EQ (other.GetCollection ("c"sv).Get (id), nullopt);
        }
        GTEST_TEST (Foundation_Database, DocumentDB_StoredJSON_sqlite)
        {
            // A row holds its document as compact JSON; and a row holding it pretty printed, as rows written before Stroika
            // v3.0d26 do, reads the same - by Get, and by GetAll unfiltered and filtered
            TraceContextBumper ctx{"DocumentDB_StoredJSON_sqlite"};
            using DOC_ = Database::Document::Document;
            IO::FileSystem::ScopedTmpFile       dbFileName{"StoredJSON-TEST-sqlite.db"};
            SQLite::Connection::Ptr             conn = SQLite::Connection::New (SQLite::Connection::Options{.fDBPath = dbFileName});
            Database::Document::Collection::Ptr c    = conn->CreateCollection ("c"sv);
            (void)c.Add (DOC_{{"x", 2}, {"y", VariantValue{Sequence<VariantValue>{3, 4}}}});
            {
                auto sqlConnection = Database::SQL::SQLite::Connection::New (Database::SQL::SQLite::Connection::Options{.fDBPath = dbFileName});
                Database::SQL::SQLite::Statement s{sqlConnection, "select json from c;"sv};
                String                           stored = s.GetNextRow ()->Lookup ("json"sv)->As<String> ();
                EXPECT_FALSE (stored.Contains ("\n"sv) or stored.Contains ("  "sv));
            }
            conn.Exec ("insert into c (id, json) values ('pretty', '{\n    \"x\" : 1,\n    \"y\" : [\n        2,\n        3\n    ]\n}\n');"sv);
            const DOC_ pretty{{kID, "pretty"}, {"x", 1}, {"y", VariantValue{Sequence<VariantValue>{2, 3}}}};
            EXPECT_EQ (c.Get ("pretty"sv), pretty);
            EXPECT_EQ (c.GetAll ().size (), 2u);
            EXPECT_TRUE (c.GetAll ().Contains (pretty));
            EXPECT_EQ (c.GetAll (Filter{{FilterElements::Equals{.fLHS = FilterElements::FieldName{"x"}, .fRHS = FilterElements::Value{1}}}}),
                       Sequence<DOC_>{pretty});
        }
        GTEST_TEST (Foundation_Database, DocumentDB_AddOrUpdate_TwoThreads_sqlite)
        {
            // two threads AddOrUpdate the same new IDs at once, on one internally synchronized connection: neither fails,
            // and each ID is one document
            TraceContextBumper ctx{"DocumentDB_AddOrUpdate_TwoThreads_sqlite"};
            using DOC_ = Database::Document::Document;
            SQLite::Connection::Options options{.fInternallySynchronizedLetter = Execution::eInternallySynchronized, .fInMemoryDB = ""sv};
            Database::Document::Collection::Ptr c = SQLite::Connection::New (options)->CreateCollection ("c"sv);
            Sequence<IDType>                    ids;
            for (int i = 0; i < 200; ++i) {
                ids += Common::GUID::GenerateNew ().As<String> ();
            }
            // each ID differs - else the count below is short with no write lost
            EXPECT_EQ (Set<IDType>{ids}.size (), ids.size ()) << "GUID::GenerateNew made the same ID twice";
            auto writeAll = [&] (const String& by) {
                for (const IDType& id : ids) {
                    (void)c.AddOrUpdate (DOC_{{kID, id}, {"by", by}});
                }
            };
            Thread::Ptr t = Thread::New ([&] () { writeAll ("t"sv); }, Thread::eAutoStart);
            EXPECT_NO_THROW (writeAll ("main"sv));
            EXPECT_NO_THROW (t.Join ());
            EXPECT_EQ (c.GetAll ().size (), ids.size ());
        }
#endif

#if qStroika_HasComponent_sqlite
        GTEST_TEST (Foundation_Database, DocumentDB_SQLite_ConcurrencyDefaults)
        {
            TraceContextBumper ctx{"DocumentDB_SQLite_ConcurrencyDefaults"};
            using DOC_ = Database::Document::Document;
            using SQLite::JournalModeType;
            using OpenMode = SQLite::Connection::Options::OpenMode;
            {
                // WAL by default - so a reader's open transaction does not block a writer
                IO::FileSystem::ScopedTmpFile dbFileName{"ConcurrencyDefaults-TEST-sqlite.db"};
                SQLite::Connection::Ptr       reader = SQLite::Connection::New (SQLite::Connection::Options{.fDBPath = dbFileName});
                EXPECT_EQ (reader->GetJournalMode (), JournalModeType::eWAL);
                Database::Document::Collection::Ptr readerC = reader->CreateCollection ("c"sv);
                (void)readerC.Add (DOC_{{"x", 1}});
                SQLite::Connection::Ptr writer = SQLite::Connection::New (SQLite::Connection::Options{.fDBPath = dbFileName, .fBusyTimeout = 0.1s});
                {
                    SQLite::Transaction t{reader, SQLite::Transaction::eDeferred};
                    EXPECT_EQ (readerC.GetAll ().size (), 1u);
                    EXPECT_NO_THROW ((void)writer.GetCollection ("c"sv).Add (DOC_{{"x", 2}}));
                    t.Commit ();
                }
                EXPECT_EQ (readerC.GetAll ().size (), 2u);
                // a read-only connection opens it, and keeps its mode
                EXPECT_NO_THROW (EXPECT_EQ (
                    SQLite::Connection::New (SQLite::Connection::Options{.fDBPath = dbFileName, .fOpenMode = OpenMode::eReadOnly})->GetJournalMode (),
                    JournalModeType::eWAL));
            }
            {
                // a read-only connection to a database in another mode keeps that mode too - it cannot change it
                IO::FileSystem::ScopedTmpFile dbFileName{"ConcurrencyDefaults-TEST-sqlite-delete.db"};
                (void)SQLite::Connection::New (SQLite::Connection::Options{.fDBPath = dbFileName, .fJournalMode = JournalModeType::eDelete})->CreateCollection ("c"sv);
                EXPECT_NO_THROW (EXPECT_EQ (
                    SQLite::Connection::New (SQLite::Connection::Options{.fDBPath = dbFileName, .fOpenMode = OpenMode::eReadOnly})->GetJournalMode (),
                    JournalModeType::eDelete));
            }
            {
                // a transaction (IMMEDIATE by default) that reads, and then writes, commits though another connection
                // tries to write in between: that write waits for the transaction to end - here, with its short busy
                // timeout, giving up
                IO::FileSystem::ScopedTmpFile dbFileName{"ConcurrencyDefaults-TEST-sqlite-immediate.db"};
                SQLite::Connection::Ptr       conn =
                    SQLite::Connection::New (SQLite::Connection::Options{.fDBPath = dbFileName, .fJournalMode = JournalModeType::eWAL});
                Database::Document::Collection::Ptr c     = conn->CreateCollection ("c"sv);
                SQLite::Connection::Ptr             other = SQLite::Connection::New (
                    SQLite::Connection::Options{.fDBPath = dbFileName, .fBusyTimeout = 0.1s, .fJournalMode = JournalModeType::eWAL});
                {
                    SQLite::Transaction t{conn};
                    EXPECT_EQ (c.GetAll ().size (), 0u);
                    EXPECT_ANY_THROW ((void)other.GetCollection ("c"sv).Add (DOC_{{"by", "other"}}));
                    EXPECT_NO_THROW ((void)c.Add (DOC_{{"by", "transaction"}}));
                    EXPECT_NO_THROW (t.Commit ());
                }
                EXPECT_EQ (c.GetAll ().size (), 1u);
            }
        }
#endif

#if qStroika_HasComponent_sqlite
        GTEST_TEST (Foundation_Database, DocumentDB_SQLite_TransactionHoldsConnection)
        {
            // On an internally synchronized connection, another thread's write during a transaction waits for it to end, so
            // is not part of it: rolling the transaction back keeps that write
            TraceContextBumper ctx{"DocumentDB_SQLite_TransactionHoldsConnection"};
            using DOC_ = Database::Document::Document;
            IO::FileSystem::ScopedTmpFile dbFileName{"TransactionHoldsConnection-TEST-sqlite.db"};
            SQLite::Connection::Ptr       conn = SQLite::Connection::New (
                SQLite::Connection::Options{.fInternallySynchronizedLetter = Execution::eInternallySynchronized, .fDBPath = dbFileName});
            Database::Document::Collection::Ptr c = conn->CreateCollection ("c"sv);
            atomic<bool>                        otherWriting{false};
            Thread::Ptr                         other = Thread::New ([&] () {
                otherWriting = true;
                (void)c.Add (DOC_{{"by", "other"}});
            });
            {
                SQLite::Transaction t{conn};
                (void)c.Add (DOC_{{"by", "transaction"}});
                other.Start ();
                while (not otherWriting) {
                    Execution::Sleep (1ms);
                }
                Execution::Sleep (200ms); // ample time for its Add to finish, were it not waiting for the transaction
                t.Rollback ();
            }
            other.Join ();
            EXPECT_EQ (c.GetAll ().Map<Sequence<String>> ([] (const DOC_& d) { return d.LookupValue ("by"sv).As<String> (); }),
                       Sequence<String>{"other"});
        }
#endif

#if qStroika_HasComponent_sqlite
        GTEST_TEST (Foundation_Database, DocumentDB_SQLite_FailedCommit)
        {
            // A COMMIT that fails - here on a deferred foreign key - leaves SQLite's transaction open: the Transaction is
            // not done, so its destructor rolls it back, and the connection can begin another
            TraceContextBumper ctx{"DocumentDB_SQLite_FailedCommit"};
            using DOC_ = Database::Document::Document;
            for (Execution::InternallySynchronized l : {Execution::eNotKnownInternallySynchronized, Execution::eInternallySynchronized}) {
                SQLite::Connection::Ptr conn =
                    SQLite::Connection::New (SQLite::Connection::Options{.fInternallySynchronizedLetter = l, .fInMemoryDB = ""sv});
                conn.Exec ("PRAGMA foreign_keys = ON; CREATE TABLE parent (id INTEGER PRIMARY KEY); "
                           "CREATE TABLE child (p INTEGER REFERENCES parent (id) DEFERRABLE INITIALLY DEFERRED);"sv);
                Database::Document::Collection::Ptr c = conn->CreateCollection ("c"sv);
                {
                    SQLite::Transaction t{conn};
                    (void)c.Add (DOC_{{"x", 1}});
                    conn.Exec ("INSERT INTO child (p) VALUES (1);"sv);
                    EXPECT_ANY_THROW (t.Commit ());
                }
                EXPECT_NO_THROW ({
                    SQLite::Transaction t{conn};
                    (void)c.Add (DOC_{{"x", 2}});
                    t.Commit ();
                });
                EXPECT_EQ (c.GetAll ().Map<Sequence<int>> ([] (const DOC_& d) { return d.LookupValue ("x"sv).As<int> (); }), Sequence<int>{2});
            }
        }
#endif

#if qStroika_HasComponent_sqlite
        GTEST_TEST (Foundation_Database, DocumentDB_SQLite_IndexUsedByFilter)
        {
            // SQLite uses an index CreateIndex made for a filter comparing that field: the filter's SQL (SQLite.cpp's
            // ComparisonSQL_, written out here) compares the same expression (FieldSQL_) the index is on
            TraceContextBumper                  ctx{"DocumentDB_SQLite_IndexUsedByFilter"};
            IO::FileSystem::ScopedTmpFile       dbFileName{"IndexUsedByFilter-TEST-sqlite.db"};
            Database::Document::Collection::Ptr c =
                SQLite::Connection::New (SQLite::Connection::Options{.fDBPath = dbFileName})->CreateCollection ("c"sv);
            c.CreateIndex (Database::Document::Index{.fFields = {"a"}});
            Database::SQL::SQLite::Connection::Ptr sql =
                Database::SQL::SQLite::Connection::New (Database::SQL::SQLite::Connection::Options{.fDBPath = dbFileName});
            Sequence<VariantValue> plan =
                sql.mkStatement ("EXPLAIN QUERY PLAN select id,json from \"c\" where json_extract (json, '$.\"a\"') < 4 and json_type (json, '$.\"a\"') in ('integer', 'real');"sv)
                    .GetAllRows (3);
            EXPECT_TRUE (plan.Any ([] (const VariantValue& step) { return step.As<String> ().Contains ("USING INDEX"sv); }))
                << Characters::ToString (plan).AsNarrowSDKString ();
        }

        GTEST_TEST (Foundation_Database, DocumentDB_SQLite_CollectionNameIsData)
        {
            // A collection's name may hold any text: a quote, or SQL, in it is part of the name, never read as SQL
            TraceContextBumper ctx{"DocumentDB_SQLite_CollectionNameIsData"};
            using DOC_                                  = Database::Document::Document;
            SQLite::Connection::Ptr             conn    = SQLite::Connection::New (SQLite::Connection::Options{.fInMemoryDB = ""sv});
            Database::Document::Collection::Ptr other   = conn->CreateCollection ("other"sv);
            const IDType                        otherID = other.Add (DOC_{{"x", 1}});
            for (const String& name : {"a\"b"_k, "c\" (id INTEGER PRIMARY KEY, json NOT NULL); DROP TABLE \"other\"; --"_k}) {
                Database::Document::Collection::Ptr c  = conn->CreateCollection (name);
                IDType                              id = c.Add (DOC_{{"x", 2}});
                EXPECT_EQ (c.Get (id), (DOC_{{kID, id}, {"x", 2}}));
                EXPECT_EQ (c.Get (id, Projection{Projection::eInclude, {kID, "x"}}), (DOC_{{kID, id}, {"x", 2}}));
                c.Replace (id, DOC_{{"x", 3}});
                c.Update (id, DOC_{{"y", 4}}, Set<String>{"y"});
                EXPECT_EQ (c.GetAll (), (Sequence<DOC_>{DOC_{{kID, id}, {"x", 3}, {"y", 4}}}));
                EXPECT_EQ (
                    c.GetAll (Filter{{FilterElements::Equals{.fLHS = FilterElements::FieldName{"x"}, .fRHS = FilterElements::Value{3}}}}).size (), 1u);
                EXPECT_EQ (c.GetAllIDs (), Sequence<IDType>{id});
                c.Remove (id);
                EXPECT_EQ (c.GetAll ().size (), 0u);
                EXPECT_TRUE (conn.GetCollections ().Contains (name));
                conn.DropCollection (name);
                EXPECT_FALSE (conn.GetCollections ().Contains (name));
            }
            EXPECT_EQ (conn.GetCollections (), Set<String>{"other"});
            EXPECT_EQ (other.Get (otherID), (DOC_{{kID, otherID}, {"x", 1}}));
        }
#endif

        GTEST_TEST (Foundation_Database, DocumentDBTestBasics_LocalDocumentDB_MemDB)
        {
            TraceContextBumper ctx{"DocumentDBTestBasics_LocalDocumentDB_MemDB"};
            EXPECT_NO_THROW ({
                Database::Document::Connection::Ptr p =
                    LocalDocumentDB::New (LocalDocumentDB::Options{.fStorage = LocalDocumentDB::Options::MemoryStorage{}});
                TestBasics1_ (p);
            });
            EXPECT_NO_THROW ({
                Database::Document::Connection::Ptr p = LocalDocumentDB::New (LocalDocumentDB::Options{
                    .fStorage = LocalDocumentDB::Options::MemoryStorage{/*.fAddAllowsExternallySpecifiedIDs = true, */}});
                TestAddNewWithExternalKeysProvided_ (p);
            });
            EXPECT_NO_THROW (
                TestFilterTextIsData_ (LocalDocumentDB::New (LocalDocumentDB::Options{.fStorage = LocalDocumentDB::Options::MemoryStorage{}})));
            EXPECT_NO_THROW (TestProjectionIsASubset_ (
                LocalDocumentDB::New (LocalDocumentDB::Options{.fStorage = LocalDocumentDB::Options::MemoryStorage{}})));
            EXPECT_NO_THROW (TestIndexes_ (LocalDocumentDB::New (LocalDocumentDB::Options{.fStorage = LocalDocumentDB::Options::MemoryStorage{}}), false));
            EXPECT_NO_THROW (
                TestPartialUpdate_ (LocalDocumentDB::New (LocalDocumentDB::Options{.fStorage = LocalDocumentDB::Options::MemoryStorage{}})));
            EXPECT_NO_THROW (TestFilterTable_ (LocalDocumentDB::New (LocalDocumentDB::Options{.fStorage = LocalDocumentDB::Options::MemoryStorage{}})));
        }
        GTEST_TEST (Foundation_Database, LocalDocumentDB_MemDB_GetSpaceConsumed)
        {
            TraceContextBumper ctx{"LocalDocumentDB_MemDB_GetSpaceConsumed"};
            // the estimate for a memory database holding just the one document d
            auto spaceFor = [] (const Database::Document::Document& d) {
                Database::Document::Connection::Ptr p =
                    LocalDocumentDB::New (LocalDocumentDB::Options{.fStorage = LocalDocumentDB::Options::MemoryStorage{}});
                p->CreateCollection ("c"sv).Add (d);
                return p.GetSpaceConsumed ();
            };
            using VVSeq_ = Sequence<VariantValue>;
            using VVMap_ = Mapping<String, VariantValue>;
            // a field of each VariantValue type
            const DateTime                     kNow_ = DateTime::Now ();
            const Database::Document::Document kEveryType_{
                {"null", VariantValue{}},
                {"bool", true},
                {"integer", -3},
                {"unsigned", 3u},
                {"float", 2.5},
                {"date", kNow_.GetDate ()},
                {"datetime", kNow_},
                {"string", "text"},
                {"blob", Memory::BLOB{0x1, 0x2, 0x3}},
                {"array", VariantValue{VVSeq_{1, "two", VariantValue{VVSeq_{3}}}}},
                {"map", VariantValue{VVMap_{{"k", 1}, {"nested", VariantValue{VVMap_{{"k2", false}}}}}}},
            };
            EXPECT_GT (spaceFor (kEveryType_), 0u);
            // more content estimates larger
            EXPECT_GT (spaceFor ({{"a", VariantValue{VVSeq_{1, 2, 3}}}}), spaceFor ({{"a", VariantValue{VVSeq_{1}}}}));
            EXPECT_GT (spaceFor ({{"m", VariantValue{VVMap_{{"k1", 1}, {"k2", 2}}}}}), spaceFor ({{"m", VariantValue{VVMap_{{"k1", 1}}}}}));
            EXPECT_GT (spaceFor ({{"s", "longer text"}}), spaceFor ({{"s", "text"}}));
        }
        GTEST_TEST (Foundation_Database, LocalDocumentDB_MemDB_GetSpaceConsumedWhileAdding)
        {
            // On an internally synchronized memory database, GetSpaceConsumed reads the collections while another thread adds to
            // them - each a whole: a Debug build's container checks catch a read racing a write
            TraceContextBumper                  ctx{"LocalDocumentDB_MemDB_GetSpaceConsumedWhileAdding"};
            Database::Document::Connection::Ptr p = LocalDocumentDB::New (LocalDocumentDB::Options{
                .fInternallySynchronizedLetter = Execution::eInternallySynchronized, .fStorage = LocalDocumentDB::Options::MemoryStorage{}});
            Database::Document::Collection::Ptr c = p->CreateCollection ("c"sv);
            atomic<bool>                        added{false};
            Thread::Ptr                         adder = Thread::New (
                [&] () {
                    for (int i = 0; i < 500; ++i) {
                        (void)c.Add (Database::Document::Document{{"i", i}});
                    }
                    added = true;
                },
                Thread::eAutoStart);
            uintmax_t last = 0;
            while (not added) {
                uintmax_t now = p.GetSpaceConsumed ();
                EXPECT_GE (now, last); // only adding: never less
                last = now;
                // a pause, so the adder can take the database's lock: a mutex is not fair, and a reader that takes it again at
                // once can keep the adder waiting for many minutes
                Execution::Sleep (1ms);
            }
            adder.Join ();
            EXPECT_GE (p.GetSpaceConsumed (), last);
        }
        GTEST_TEST (Foundation_Database, LocalDocumentDB_MemDB_FailedUpdateKeepsCollection)
        {
            // an Update that throws (no such document) leaves the collection as it was - its other documents still there
            TraceContextBumper                  ctx{"LocalDocumentDB_MemDB_FailedUpdateKeepsCollection"};
            Database::Document::Connection::Ptr p =
                LocalDocumentDB::New (LocalDocumentDB::Options{.fStorage = LocalDocumentDB::Options::MemoryStorage{}});
            Database::Document::Collection::Ptr c  = p->CreateCollection ("c"sv);
            String                              id = c.Add (Database::Document::Document{{"a", 1}});
            EXPECT_ANY_THROW (c.Update (Common::GUID::GenerateNew ().ToString (), Database::Document::Document{{"a", 2}}, Set<String>{"a"}));
            EXPECT_EQ (c.GetAll ().size (), 1u);
            EXPECT_EQ (c.Get (id)->LookupValue ("a"sv), VariantValue{1});
        }
        GTEST_TEST (Foundation_Database, DocumentDBTestBasics_LocalDocumentDB_SingleFileStorage)
        {
            TraceContextBumper ctx{"DocumentDBTestBasics_LocalDocumentDB_SingleFileStorage"};
            EXPECT_NO_THROW ({
                filesystem::path f = IO::FileSystem::WellKnownLocations::GetTemporary () / "trivialdb-test.json";
                filesystem::remove (f); // try with no file existing so consistent test results
                Database::Document::Connection::Ptr p =
                    LocalDocumentDB::New (LocalDocumentDB::Options{.fStorage = LocalDocumentDB::Options::SingleFileStorage{.fFile = f}});
                TestBasics1_ (p);
            });
            EXPECT_NO_THROW ({
                filesystem::path f = IO::FileSystem::WellKnownLocations::GetTemporary () / "trivialdb-test2.json";
                filesystem::remove (f); // try with no file existing so consistent test results
                Database::Document::Connection::Ptr p = LocalDocumentDB::New (LocalDocumentDB::Options{
                    /*.fAddAllowsExternallySpecifiedIDs = true, */ .fStorage = LocalDocumentDB::Options::SingleFileStorage{.fFile = f}});
                TestAddNewWithExternalKeysProvided_ (p);
            });
            EXPECT_NO_THROW ({
                filesystem::path f = IO::FileSystem::WellKnownLocations::GetTemporary () / "trivialdb-test3.json";
                filesystem::remove (f); // try with no file existing so consistent test results
                TestFilterTextIsData_ (
                    LocalDocumentDB::New (LocalDocumentDB::Options{.fStorage = LocalDocumentDB::Options::SingleFileStorage{.fFile = f}}));
            });
            EXPECT_NO_THROW ({
                filesystem::path f = IO::FileSystem::WellKnownLocations::GetTemporary () / "trivialdb-test4.json";
                filesystem::remove (f); // try with no file existing so consistent test results
                TestPartialUpdate_ (
                    LocalDocumentDB::New (LocalDocumentDB::Options{.fStorage = LocalDocumentDB::Options::SingleFileStorage{.fFile = f}}));
            });
            EXPECT_NO_THROW ({
                filesystem::path f = IO::FileSystem::WellKnownLocations::GetTemporary () / "trivialdb-test5.json";
                filesystem::remove (f); // try with no file existing so consistent test results
                TestFilterTable_ (LocalDocumentDB::New (LocalDocumentDB::Options{.fStorage = LocalDocumentDB::Options::SingleFileStorage{.fFile = f}}));
            });
        }
        GTEST_TEST (Foundation_Database, DocumentDBTestBasics_LocalDocumentDB_DirectoryFileStorage)
        {
            TraceContextBumper ctx{"DocumentDBTestBasics_LocalDocumentDB_DirectoryFileStorage"};
            EXPECT_NO_THROW ({
                filesystem::path f = IO::FileSystem::WellKnownLocations::GetTemporary () / "trivialdb-dir-test";
                filesystem::remove_all (f); // try with no dir existing so consistent test results
                Database::Document::Connection::Ptr p =
                    LocalDocumentDB::New (LocalDocumentDB::Options{.fStorage = LocalDocumentDB::Options::DirectoryFileStorage{.fRoot = f}});
                TestBasics1_ (p);
            });
            EXPECT_NO_THROW ({
                filesystem::path f = IO::FileSystem::WellKnownLocations::GetTemporary () / "trivialdb-dir-test";
                filesystem::remove_all (f); // try with no dir existing so consistent test results
                Database::Document::Connection::Ptr p = LocalDocumentDB::New (LocalDocumentDB::Options{
                    /*.fAddAllowsExternallySpecifiedIDs = true, */ .fStorage = LocalDocumentDB::Options::DirectoryFileStorage{.fRoot = f}});
                TestAddNewWithExternalKeysProvided_ (p);
            });
            EXPECT_NO_THROW ({
                filesystem::path f = IO::FileSystem::WellKnownLocations::GetTemporary () / "trivialdb-dir-test";
                filesystem::remove_all (f); // try with no dir existing so consistent test results
                TestFilterTextIsData_ (
                    LocalDocumentDB::New (LocalDocumentDB::Options{.fStorage = LocalDocumentDB::Options::DirectoryFileStorage{.fRoot = f}}));
            });
            EXPECT_NO_THROW ({
                filesystem::path f = IO::FileSystem::WellKnownLocations::GetTemporary () / "trivialdb-dir-test";
                filesystem::remove_all (f); // try with no dir existing so consistent test results
                TestPartialUpdate_ (
                    LocalDocumentDB::New (LocalDocumentDB::Options{.fStorage = LocalDocumentDB::Options::DirectoryFileStorage{.fRoot = f}}));
            });
            EXPECT_NO_THROW ({
                filesystem::path f = IO::FileSystem::WellKnownLocations::GetTemporary () / "trivialdb-dir-test";
                filesystem::remove_all (f); // try with no dir existing so consistent test results
                TestFilterTable_ (
                    LocalDocumentDB::New (LocalDocumentDB::Options{.fStorage = LocalDocumentDB::Options::DirectoryFileStorage{.fRoot = f}}));
            });
        }
        GTEST_TEST (Foundation_Database, DocumentDB_Filter_FieldEqualsField)
        {
            // Equals of a field with another field compares the two fields' values (Matches - what a database leaves to it)
            const Database::Document::Document doc         = Mapping<String, VariantValue>{{"x", 8}, {"y", 8}, {"z", 9}};
            auto                               fieldEquals = [&] (const String& lhs, const String& rhs) {
#if qCompilerAndStdLib_XXXCLANG16Bug_Crasher_Buggy
                return FilterElements::Equals{.fLHS = FilterElements::FieldName (lhs), .fRHS = FilterElements::FieldName (rhs)}.Matches (doc);
#else
                return FilterElements::Equals{.fLHS = FilterElements::FieldName{lhs}, .fRHS = FilterElements::FieldName{rhs}}.Matches (doc);
#endif
            };
            EXPECT_TRUE (fieldEquals ("x", "y"));
            EXPECT_FALSE (fieldEquals ("x", "z"));
            EXPECT_FALSE (fieldEquals ("x", "missing"));
        }
    }
}

namespace {
    namespace DocumentDB_ObjectCollection_ {

        using IDType = String;

        struct User {
            optional<IDType>    fID;
            optional<String>    fName;
            optional<String>    fEmail;
            optional<String>    fPhoneNumber;
            optional<TypedBLOB> fImage;
            optional<DateTime>  fDateTime;
            bool                operator== (const User&) const = default;
            nonvirtual String   ToString () const
            {
                return kMapper.FromObject (*this).ToString ();
            }
            static inline const ObjectVariantMapper kMapper = [] () {
                ObjectVariantMapper mapper;
                mapper.AddCommonType<TypedBLOB> ();
                mapper.AddCommonType<optional<TypedBLOB>> ();
                mapper.AddCommonType<DateTime> ();
                mapper.AddCommonType<optional<DateTime>> ();
                mapper.AddCommonType<IDType> ();
                mapper.AddCommonType<optional<IDType>> ();
                mapper.AddCommonType<optional<String>> ();
                mapper.AddClass<User> ({
                    {"id"sv, &User::fID},
                    {"email"sv, &User::fEmail},
                    {"name"sv, &User::fName},
                    {"phoneNumber"sv, &User::fPhoneNumber},
                    {"image"sv, &User::fImage},
                    {"dateTime"sv, &User::fDateTime},
                });
                return mapper;
            }();
        };

        using namespace Database::Document;

        void TestBasics1_ (Database::Document::Connection::Ptr p)
        {
            EXPECT_EQ (p.GetCollections ().size (), 0u);
            p->CreateCollection ("Users");
            EXPECT_EQ (p.GetCollections (), Set<String>{"Users"});
            auto userCollection = Database::Document::ObjectCollection::New<User> (p.GetCollection ("Users"), User::kMapper);
            EXPECT_EQ (userCollection.GetAll ().size (), 0u);
            String userIDAdded = userCollection.Add (User{.fName = "lewis", .fEmail = "lewis@sophists.com"});
            EXPECT_EQ (userCollection.GetAll ().size (), 1u);
            EXPECT_EQ (userCollection.Get (userIDAdded), (User{.fID = userIDAdded, .fName = "lewis", .fEmail = "lewis@sophists.com"}));
            userCollection.Update (userIDAdded, User{.fPhoneNumber = "123-4567"}, Set<String>{"phoneNumber"});
            EXPECT_EQ (userCollection.Get (userIDAdded),
                       (User{.fID = userIDAdded, .fName = "lewis", .fEmail = "lewis@sophists.com", .fPhoneNumber = "123-4567"}));
            {
                User emptyU = userCollection.GetOrThrow (userIDAdded, kOnlyIDs);
                EXPECT_EQ (emptyU.fID, userIDAdded);
                emptyU.fID = nullopt;
                EXPECT_EQ (emptyU, User{});
            }
            User u   = userCollection.GetOrThrow (userIDAdded);
            u.fImage = TypedBLOB{.fData = Memory::BLOB{0x1, 0x2, 0x3, 0x4}, .fType = InternetMediaTypes::kAudioMP3};
            u.fDateTime = Time::DateTime::NowUTC (); // since we write to database and read back, and DB stores in UTC, to make compare work reliably, start with UTC
            userCollection.Replace (userIDAdded, u);
            EXPECT_EQ (userCollection.Get (userIDAdded), u);
            EXPECT_EQ (userCollection.GetAll ().size (), 1u);
            userCollection.Remove (userIDAdded);
            EXPECT_EQ (userCollection.GetAll ().size (), 0u);
        };

#if qStroika_HasComponent_mongocxxdriver
        GTEST_TEST (Foundation_Database, DocumentDB_ObjectCollection_mongocxxdriver)
        {
            TraceContextBumper ctx{"DocumentDB_ObjectCollection_mongocxxdriver"};
            if (sMongoConnectionString_) {
                String connectionString = *sMongoConnectionString_;
                // Test against mongo connection (hardwired value or ENV VAR)
                using namespace Database::Document::MongoDBClient;
                Activator activator{Activator::eAllowReactivateFlag}; // must exist while using this library
                {
                    try {
                        AdminConnection::Ptr  p    = AdminConnection::New (AdminConnection::Options{.fConnectionTarget = connectionString});
                        Set<String>           d    = p->GetDatabases ();
                        [[maybe_unused]] auto ping = p.run_command ({{"ping", 1}});
                    }
                    catch (...) {
                        Stroika::Frameworks::Test::WarnTestIssue (Characters::ToString (current_exception ()));
                    }
                    EXPECT_NO_THROW ({
                        const String kTestDBName_ = "DocumentDBTestObjectCollection_"sv;
                        auto         adminDB      = AdminConnection::New (AdminConnection::Options{.fConnectionTarget = connectionString});
                        IgnoreExceptionsForCall (adminDB.DropDatabase (kTestDBName_));
                        adminDB.CreateDatabase (kTestDBName_);
                        Database::Document::Connection::Ptr p = MongoDBClient::Connection::New (
                            MongoDBClient::Connection::Options{.fConnectionTarget = connectionString, .fDatabase = kTestDBName_});
                        TestBasics1_ (p);
                    });
                }
            }
            else {
                GTEST_SKIP () << "no mongo server to test against: set MONGO_CONNECTION_STRING or pass --mongoConnectionString";
            }
        }
#endif

#if qStroika_HasComponent_sqlite
        GTEST_TEST (Foundation_Database, DocumentDB_ObjectCollection_sqlite)
        {
            TraceContextBumper ctx{"DocumentDB_ObjectCollection_sqlite"};
            EXPECT_NO_THROW ({
                SQLite::Connection::Options options = SQLite::Connection::Options{.fTemporaryDB = "phred"sv}; // need c++26 todo designated initializers of base classes!
                options.fAddAllowsExternallySpecifiedIDs = false;
                Database::Document::Connection::Ptr p    = SQLite::Connection::New (options);
                TestBasics1_ (p);
                options.fAddAllowsExternallySpecifiedIDs = true;
                p                                        = SQLite::Connection::New (options);
                TestBasics1_ (p);
            });
            EXPECT_NO_THROW ({
                SQLite::Connection::Options options      = SQLite::Connection::Options{.fInMemoryDB = ""sv};
                options.fAddAllowsExternallySpecifiedIDs = true;
                Database::Document::Connection::Ptr p    = SQLite::Connection::New (options);
                TestBasics1_ (p);
                options.fAddAllowsExternallySpecifiedIDs = false;
                p                                        = SQLite::Connection::New (options);
                TestBasics1_ (p);
            });
            EXPECT_NO_THROW ({
                IO::FileSystem::ScopedTmpFile dbFileName{"DocumentDBTestObjectCollection-TEST-sqlite.db"};
                SQLite::Connection::Options   options    = SQLite::Connection::Options{.fDBPath = dbFileName};
                options.fAddAllowsExternallySpecifiedIDs = false;
                Database::Document::Connection::Ptr p    = SQLite::Connection::New (options);
                TestBasics1_ (p);
            });
            EXPECT_NO_THROW ({
                IO::FileSystem::ScopedTmpFile dbFileName{"DocumentDBTestObjectCollection-TEST-sqlite-ext.db"};
                SQLite::Connection::Options   options    = SQLite::Connection::Options{.fDBPath = dbFileName};
                options.fAddAllowsExternallySpecifiedIDs = true;
                Database::Document::Connection::Ptr p    = SQLite::Connection::New (options);
                TestBasics1_ (p);
            });
        }
#endif

        GTEST_TEST (Foundation_Database, DocumentDB_ObjectCollection_LocalDocumentDB_MemoryStorage)
        {
            TraceContextBumper ctx{"DocumentDB_ObjectCollection_LocalDocumentDB_MemoryStorage"};
            EXPECT_NO_THROW ({
                Database::Document::Connection::Ptr p =
                    LocalDocumentDB::New (LocalDocumentDB::Options{.fStorage = LocalDocumentDB::Options::MemoryStorage{}});
                TestBasics1_ (p);
            });
        }
        GTEST_TEST (Foundation_Database, DocumentDB_ObjectCollection_LocalDocumentDB_SingleFileStorage)
        {
            TraceContextBumper ctx{"DocumentDB_ObjectCollection_LocalDocumentDB_SingleFileStorage"};
            EXPECT_NO_THROW ({
                filesystem::path f = IO::FileSystem::WellKnownLocations::GetTemporary () / "trivialdb-obj-test.json";
                filesystem::remove (f); // try with no file existing so consistent test results
                Database::Document::Connection::Ptr p =
                    LocalDocumentDB::New (LocalDocumentDB::Options{.fStorage = LocalDocumentDB::Options::SingleFileStorage{.fFile = f}});
                TestBasics1_ (p);
            });
        }
        GTEST_TEST (Foundation_Database, DocumentDB_ObjectCollection_LocalDocumentDB_DirectoryFileStorage)
        {
            TraceContextBumper ctx{"DocumentDB_ObjectCollection_LocalDocumentDB_DirectoryFileStorage"};
            EXPECT_NO_THROW ({
                filesystem::path f = IO::FileSystem::WellKnownLocations::GetTemporary () / "trivialdb-obj-dir-test";
                filesystem::remove_all (f); // try with no dir existing so consistent test results
                Database::Document::Connection::Ptr p =
                    LocalDocumentDB::New (LocalDocumentDB::Options{.fStorage = LocalDocumentDB::Options::DirectoryFileStorage{.fRoot = f}});
                TestBasics1_ (p);
            });
        }
    }
}

#if !qStroika_HasComponent_sqlite
GTEST_TEST (Foundation_Database, SQLite_)
{
    GTEST_SKIP () << "built without sqlite";
}
#endif
#if !qStroika_HasComponent_mongocxxdriver
GTEST_TEST (Foundation_Database, MongoDB_)
{
    GTEST_SKIP () << "built without mongocxxdriver";
}
#endif
#endif

int main (int argc, const char* argv[])
{
    const CommandLine::Option kMongoConnectionStringOpt_{
        .fLongName = "mongoConnectionString"sv, .fSupportsArgument = true, .fEnvironmentVariable = "MONGO_CONNECTION_STRING"sv};

    Sequence<String> args; // main's, less googletest's own (which Setup takes out)
    for (const string& a : Test::Setup (argc, argv)) {
        args += String::FromNarrowSDKString (a);
    }
    try {
        CommandLine::OptionValues options = CommandLine{args}.ApplyOptions ({kMongoConnectionStringOpt_});
        sMongoConnectionString_           = options.GetArgument (kMongoConnectionStringOpt_);
    }
    catch (...) {
        auto exc = current_exception ();
        cerr << "Usage: " << Characters::ToString (exc) << endl;
        exit (EXIT_FAILURE);
    }

#if qStroika_HasComponent_googletest
    return RUN_ALL_TESTS ();
#else
    cerr << "[  SKIPPED ] every test - Stroika regression tests require building with google test feature" << endl;
#endif
}
