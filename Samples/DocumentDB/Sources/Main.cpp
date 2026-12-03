/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#include "Stroika/Frameworks/StroikaPreComp.h"

#include <cstdlib>
#include <functional>
#include <iostream>

#include "Stroika/Foundation/Database/Document/LocalDocumentDB.h"
#include "Stroika/Foundation/Database/Document/MongoDBClient.h"
#include "Stroika/Foundation/Database/Document/SQLite.h"
#include "Stroika/Foundation/Debug/Visualizations.h"
#include "Stroika/Foundation/Execution/Activity.h"
#include "Stroika/Foundation/Execution/CommandLine.h"
#include "Stroika/Foundation/Execution/Module.h"
#include "Stroika/Foundation/IO/FileSystem/WellKnownLocations.h"
#include "Stroika/Foundation/Memory/Optional.h"

#include "ComputerNetwork.h"
#include "EmployeesDB.h"

using namespace std;

using namespace Stroika::Foundation;
using namespace Stroika::Foundation::Characters;
using namespace Stroika::Foundation::Database;
using namespace Stroika::Foundation::Execution;

namespace {
    // runs one sample, saying what it is doing - and, if it fails, why; the next sample runs either way
    void RunSample_ (const String& name, const function<void ()>& sample)
    {
        try {
            const Activity<> activity{"performing {}"_f(name)};
            DeclareActivity  da{&activity};
            cerr << "Starting {}:"_f(name) << endl;
            sample ();
            cerr << "done." << endl;
        }
        catch (...) {
            cerr << "\t{}"_f(current_exception ()) << endl;
        }
    }
}

int main ([[maybe_unused]] int argc, [[maybe_unused]] const char* argv[])
{
    try {
        using namespace Database::Document;

        using namespace Stroika::Samples::Document;

#if qStroika_HasComponent_mongocxxdriver
        optional<String> mongoConnectionString;
#endif

        // handle command-line arguments
        {
            using namespace StandardCommandLineOptions;
            const CommandLine::Option kMongoConnectionStringOption_{
                .fLongName            = "mongoConnectionString"sv,
                .fSupportsArgument    = true,
                .fEnvironmentVariable = "MONGO_CONNECTION_STRING"sv,
                .fHelpOptionText      = "Connect to this mongo database for testing, eg: mongodb://admin:pass@localhost:27017"sv};

            const initializer_list<CommandLine::Option> kAllOptions_{kHelp,
#if qStroika_HasComponent_mongocxxdriver
                                                                     kMongoConnectionStringOption_
#endif
            };

            CommandLine                       cmdLine{argc, argv};
            CommandLine::ExpectedOptionValues args = cmdLine.ApplyOptionsQuietly (kAllOptions_);
            if (not args) {
                cerr << "{}"_f(args.error ()) << endl;
                cerr << cmdLine.GenerateUsage (kAllOptions_);
                return EXIT_FAILURE;
            }
            if (args->Has (kHelp)) {
                cerr << cmdLine.GenerateUsage (kAllOptions_);
                return EXIT_SUCCESS;
            }
#if qStroika_HasComponent_mongocxxdriver
            mongoConnectionString = args->GetArgument (kMongoConnectionStringOption_);
#endif
        }

#if qStroika_HasComponent_mongocxxdriver
        Database::Document::MongoDBClient::Activator activator{}; // must exist while using mongocxxclient library

        if (mongoConnectionString) {
            using namespace Stroika::Foundation::Database::Document::MongoDBClient;
            RunSample_ ("MongoDBClient networks sample"sv, [&] () {
                const String kTestDBName_ = "DocumentDB-Sample-Networks"sv;
                auto         adminDB      = AdminConnection::New (AdminConnection::Options{.fConnectionTarget = *mongoConnectionString});
                IgnoreExceptionsForCall (adminDB.DropDatabase (kTestDBName_));
                adminDB.CreateDatabase (kTestDBName_);
                ComputerNetworksModel ([=] () {
                    // can create a new connection each time
                    cerr << "\tConnecting to {} database {}"_f(*mongoConnectionString, kTestDBName_) << endl;
                    return MongoDBClient::Connection::New (
                        MongoDBClient::Connection::Options{.fConnectionTarget = *mongoConnectionString, .fDatabase = kTestDBName_});
                });
            });
            RunSample_ ("MongoDBClient employees sample"sv, [&] () {
                const String kTestDBName_ = "DocumentDB-Sample-Employees"sv;
                auto         adminDB      = AdminConnection::New (AdminConnection::Options{.fConnectionTarget = *mongoConnectionString});
                IgnoreExceptionsForCall (adminDB.DropDatabase (kTestDBName_));
                adminDB.CreateDatabase (kTestDBName_);
                Database::Document::Connection::Ptr internallySyncrhonizedConnection = MongoDBClient::Connection::New (MongoDBClient::Connection::Options{
                    .fInternallySynchronizedLetter = eInternallySynchronized, .fConnectionTarget = *mongoConnectionString, .fDatabase = kTestDBName_});
                EmployeesDB ([=] () {
                    cerr << "\tConnecting to {} database {}"_f(*mongoConnectionString, kTestDBName_) << endl;
                    return internallySyncrhonizedConnection; // each thread using same internally syncrhonized connection
                    // or can create a new connection each time in factory, and make them unsynchronized
                });
            });
        }
        else {
            cerr << "Warning: skipping mongodb test because no connection string specified on command-line nor environment variable" << endl;
        }
#endif

#if qStroika_HasComponent_sqlite
        // quick tests with in-memory DB
        RunSample_ ("sqlite document db networks sample, in memory"sv, [] () {
            const String kTestDBName_ = "DocumentDB-Sample-Networks"sv;
            ComputerNetworksModel ([=] () {
                cerr << "\tConnecting to sqlite memory db: {}"_f(kTestDBName_) << endl;
                return SQLite::Connection::New (SQLite::Connection::Options{.fInMemoryDB = kTestDBName_});
            });
        });
        RunSample_ ("sqlite document db employees sample, in memory"sv, [] () {
            const String kTestDBName_ = "DocumentDB-Sample-Employees"sv;
            EmployeesDB ([=] () {
                cerr << "\tConnecting to sqlite memory db: {}"_f(kTestDBName_) << endl;
                return SQLite::Connection::New (SQLite::Connection::Options{.fInMemoryDB = kTestDBName_});
            });
        });
        // or run same test on filesystem
        RunSample_ ("sqlite document db networks sample, in a file"sv, [] () {
            auto dbPath = IO::FileSystem::WellKnownLocations::GetTemporary () / "networks-test.db";
            remove (dbPath); // test assumes empty db
            ComputerNetworksModel ([=] () {
                cerr << "\tConnecting to sqlite  db: {}"_f(dbPath) << endl;
                return SQLite::Connection::New (SQLite::Connection::Options{.fDBPath = dbPath});
            });
        });
        RunSample_ ("sqlite document db employees sample, in a file"sv, [] () {
            auto dbPath = IO::FileSystem::WellKnownLocations::GetTemporary () / "employees-test.db";
            remove (dbPath); // test assumes empty db
            EmployeesDB ([=] () {
                cerr << "\tConnecting to sqlite  db: {}"_f(dbPath) << endl;
                return SQLite::Connection::New (SQLite::Connection::Options{.fDBPath = dbPath});
            });
        });
#endif

        // Try LocalDocumentDB
        RunSample_ ("trivial document db networks sample, in memory"sv, [] () {
            auto internallySynchronizedDBConnection = LocalDocumentDB::New (LocalDocumentDB::Options{
                .fInternallySynchronizedLetter = eInternallySynchronized, .fStorage = LocalDocumentDB::Options::MemoryStorage{}});
            ComputerNetworksModel ([=] () {
                cerr << "\tConnecting to trivial document db: memory" << endl;
                return internallySynchronizedDBConnection; // re-used multiple times from different threads
            });
        });
        RunSample_ ("trivial document db employees sample, in memory"sv, [] () {
            auto internallySynchronizedDBConnection = LocalDocumentDB::New (LocalDocumentDB::Options{
                .fInternallySynchronizedLetter = eInternallySynchronized, .fStorage = LocalDocumentDB::Options::MemoryStorage{}});
            EmployeesDB ([=] () {
                cerr << "\tConnecting to trivial document db: memory" << endl;
                return internallySynchronizedDBConnection; // re-used multiple times from different threads
            });
        });
        RunSample_ ("trivial document db employees sample, in a file"sv, [] () {
            filesystem::path p = IO::FileSystem::WellKnownLocations::GetTemporary () / "employees-trivialdb-test.json";
            auto             internallySynchronizedDBConnection = LocalDocumentDB::New (
                LocalDocumentDB::Options{.fInternallySynchronizedLetter = eInternallySynchronized,
                                         .fStorage = LocalDocumentDB::Options::SingleFileStorage{.fFile = p, .fForceCreateNew = true}});
            EmployeesDB ([=] () {
                cerr << "\tConnecting to trivial document db: {}"_f(p) << endl;
                return internallySynchronizedDBConnection; // re-used multiple times from different threads
            });
        });
        RunSample_ ("trivial document db employees sample, in a directory"sv, [] () {
            filesystem::path p = IO::FileSystem::WellKnownLocations::GetTemporary () / "employees-trivialdb-dir-test";
            auto             internallySynchronizedDBConnection = LocalDocumentDB::New (
                LocalDocumentDB::Options{.fInternallySynchronizedLetter = eInternallySynchronized,
                                         .fStorage = LocalDocumentDB::Options::DirectoryFileStorage{.fRoot = p, .fForceCreateNew = true}});
            EmployeesDB ([=] () {
                cerr << "\tConnecting to trivial document db: {}"_f(p) << endl;
                return internallySynchronizedDBConnection; // re-used multiple times from different threads
            });
        });

        return EXIT_SUCCESS;
    }
    catch (...) {
        IgnoreExceptionsForCall (cerr << endl << "EXCEPTION: {}"_f(current_exception ()) << endl);
        return EXIT_FAILURE;
    }
}
