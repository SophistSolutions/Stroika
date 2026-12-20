/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#ifndef _Stroika_Foundation_Database_Document_SQLite_h_
#define _Stroika_Foundation_Database_Document_SQLite_h_ 1

#include "Stroika/Foundation/StroikaPreComp.h"

#include <filesystem>
#include <optional>

#if qStroika_HasComponent_sqlite
#include <sqlite/sqlite3.h>
#endif

#include "Stroika/Foundation/Characters/String.h"
#include "Stroika/Foundation/Common/Property.h"
#include "Stroika/Foundation/Containers/Mapping.h"
#include "Stroika/Foundation/Containers/Sequence.h"
#include "Stroika/Foundation/DataExchange/VariantValue.h"
#include "Stroika/Foundation/Database/Document/Collection.h"
#include "Stroika/Foundation/Database/Document/Connection.h"
#include "Stroika/Foundation/Database/Document/EngineProperties.h"
#include "Stroika/Foundation/Database/Document/Transaction.h"
#include "Stroika/Foundation/Debug/AssertExternallySynchronizedChecker.h"
#include "Stroika/Foundation/Execution/Synchronized.h"
#include "Stroika/Foundation/IO/Network/URI.h"
#include "Stroika/Foundation/Time/Duration.h"

/**
 *  \file
 *
 *  \note Code-Status:  <a href="Code-Status.md#Alpha">Alpha</a>
 *
 *  TODO
 *      @todo   Create SQLite Exception class and use sqlite3_errstr () to generate good string 
 *              message (that seems to return threadsafe static const strings)
 */

namespace Stroika::Foundation::Database::Document::SQLite {

    using Characters::String;
    using Containers::Mapping;
    using Containers::Sequence;
    using DataExchange::VariantValue;
    using IO::Network::URI;
    using Time::Duration;

#if qStroika_HasComponent_sqlite

    /**
     *  This defines what options SQLite was compiled with.
     * 
     *  For a full list of possible options, see <https://www.sqlite.org/compile.html>
     *  (though we only capture a limited subset of these). To check the rest, callers
     *  can use ::sqlite3_compileoption_used ()
     * 
     *  Fields correspond to names looked up with ::sqlite3_compileoption_used () - only this is constexpr (and an incomplete replica).
     *  This is checked to correspond to the sqlite3_compileoption_used() values at startup with assertions.
     * 
     *      \todo   Find a better way to define! We want this to be available as a constexpr object. But the defines 
     *              are just done in the .c file that gets defined and the API to lookup values is very non-constexpr.
     * 
     *              So instead we take a good guess at the values (based on defaults and #defines done in this file)
     *              and check with asserts we got the right value.
     */
    class CompiledOptions final {
    public:
        /**
         *  c++ #define SQLITE_ENABLE_NORMALIZE (not in docs file but does appear as a compile time option - we need to check)
         */
        bool ENABLE_NORMALIZE;

        /**
         *  SQLITE_THREADSAFE = 0, 1, 2 (0 means no)
         */
        uint8_t THREADSAFE;

        /**
         *  SQLITE_ENABLE_JSON1 = true (required)
         */

        /**
         *  Defined constexpr
         */
        static const CompiledOptions kThe;
    };

    /**
     *  https://www.sqlite.org/pragma.html#pragma_journal_mode
     * 
     *  In my experience, it appears WAL provides the best performance, for multithreaded applications.
     *      \see https://sqlite.org/wal.html
     *              "WAL provides more concurrency as readers do not block writers and a writer"
     *              "does not block readers. Reading and writing can proceed concurrently."
     */
    enum JournalModeType {
        eDelete,
        eTruncate,
        ePersist,
        eMemory,
        eWAL,
        eWAL2,
        eOff
    };

    /**
     *  \brief SQLite::Connection namespace contains SQL::Connection::Ptr subclass, specific to SQLite, and ::New function factory.
     */
    namespace Connection {

        using namespace Database::Document::Connection;

        class IRep;

        /**
         *  These are options used to create a database Connection::Ptr object (with Connection::New).
         *
         *  Since this is also how you create a database, in a sense, its those options too.
         */
        struct Options final : Database::Document::Connection::Options {
            /**
             * \brief use eInternallySynchronized to make letter internally synchronized
             * 
             *      \note this refers to in-process synchronization. Future flags/fields/options will be needed
             *            in other impls to assure cross-process synchronization (not sure if even appropriate for this impl but maybe something simple with flock).
             * 
             *      \note if set eNotKnownInternallySynchronized (the default), in debug mode, the system uses AssertExternallySynchronizedChecker
             *            to check for unsafe thread usage.
             */
            Execution::InternallySynchronized fInternallySynchronizedLetter{Execution::eNotKnownInternallySynchronized};

            /**
             *  NOTE - we choose to only support a PATH, and not the URI syntax, because the URI syntax is used to pass
             *  extra parameters (as from a GUI) and those can conflict with what is specified here (making it unclear or
             *  surprising how to interpret). @todo perhaps provide an API to 'parse' an SQLite URI into one of these Stroika
             *  SQLite options objects?
             * 
             *  \note - fInMemoryDB and fDBPath and fTemporaryDB are mutually exclusive options.
             */
            optional<filesystem::path> fDBPath;

            /**
             *  How the database is opened: what it may do, and what happens if fDBPath names no file - one field, not
             *  separate flags, so no combination that means nothing (read-only, yet create a missing file) can be asked for.
             *
             *  The sqlite3_open_v2 flags each mode passes:
             *      eImmutable          SQLITE_OPEN_READONLY (plus the immutable=1 URI parameter, once implemented)
             *      eReadOnly           SQLITE_OPEN_READONLY
             *      eReadWrite          SQLITE_OPEN_READWRITE
             *      eReadWriteCreate    SQLITE_OPEN_READWRITE - and on SQLITE_CANTOPEN, again with SQLITE_OPEN_CREATE added
             *
             *  \note before Stroika v3.0d26, this was the bools fImmutable, fReadOnly and fCreateDBPathIfDoesNotExist.
             *        That API had some advantages (like more orthogonality), but has the big disadvantage that many
             *        combinations of those options are nonsensical (like fImmutable and fCreateDBPathIfDoesNotExist), and with
             *        defaulting, it was easy to make mistakes.
             */
            enum class OpenMode {
                /**
                 *  Read-only, and the file is on read-only media, so not even another process changes it - SQLite's
                 *  "immutable" (https://www.sqlite.org/uri.html#uriimmutable). A missing file is an error.
                 *
                 *  \note NYI: opened as eReadOnly (immutable needs SQLite's URI syntax)
                 */
                eImmutable,

                /**
                 *  Updates fail, and a missing file is an error.
                 */
                eReadOnly,

                /**
                 *  A missing file is an error.
                 */
                eReadWrite,

                /**
                 *  A missing file is created, as an empty database.
                 */
                eReadWriteCreate,
            };

            /**
             *  \pre fInMemoryDB => fOpenMode == OpenMode::eReadWriteCreate
             */
            OpenMode fOpenMode{OpenMode::eReadWriteCreate};

            /**
             *  fTemporaryDB is just like fInMemoryDB, except that it will be written to disk. But its like temporaryDB in that
             *  it will be automatically deleted when this connection (that created it) closes.
             * 
             *  \note - fInMemoryDB and fDBPath and fTemporaryDB are mutually exclusive options.
             */
            optional<String> fTemporaryDB;

            /**
             *  If provided, the database will not be stored to disk, but just saved in memory. The name still must be provided to allow
             *  for sharing the same (in memory) database between different connections). If the name is the empty string (String{}) then
             *  it is guaranteed unique.
             * 
             *  \note - fInMemoryDB and fDBPath and fTemporaryDB are mutually exclusive options.
             * 
             *  \note using a named in-memory-db allows two separate threads in the same process, to share the same database.
             */
            optional<String> fInMemoryDB;

            /**
             *  @see https://www.sqlite.org/compile.html#threadsafe
             * 
             *  Note this refers to the threading mode for the underlying database. A Connection object is always single-threaded/externally
             *  synchronized.
             */
            enum class ThreadingMode {
                /**
                 *   SQLITE_OPEN_FULLMUTEX
                 *  In this mode, all mutexes are disabled and SQLite is unsafe to use in more than a single thread at once
                 */
                eSingleThread,

                /**
                 *  SQLITE_OPEN_NOMUTEX
                 *  In this mode, SQLite can be safely used by multiple threads provided that no single database connection is used simultaneously in two or more threads.
                 *  (Stroika Debug::AssertExternallySynchronizedChecker enforces this)
                 * 
                 * This may not always be available depending on how SQLite was compiled, but we dont have access to SQLITE_THREADSAFE at compile time
                 * (it is seen only compiling sqlite's own C file: ThirdPartyComponents/sqlite/Amalgamation/CMakeLists.txt);
                 * call sqlite3_threadsafe, to see if this is enabled
                 */
                eMultiThread,

                /**
                 *  SQLITE_OPEN_FULLMUTEX
                 *  In serialized mode, SQLite can be safely used by multiple threads with no restriction.
                 *  (note even in this mode, each connection is Debug::AssertExternallySynchronizedChecker)
                 * 
                 * This may not always be available depending on how SQLite was compiled, but we dont have access to SQLITE_THREADSAFE at compile time
                 * (it is seen only compiling sqlite's own C file: ThirdPartyComponents/sqlite/Amalgamation/CMakeLists.txt);
                 * call sqlite3_threadsafe, to see if this is enabled
                 * 
                 *  \note Use of this API, as of Stroika 2.1b12, may result in poor error messages, due to how errors are stored (and maybe other such
                 *        issues - maybe we need to do lock around call to each function to avoid making this mode nearly pointless).
                 */
                eSerialized,
            };
            ThreadingMode fThreadingMode{kDefault_ThreadingMode};

            /**
             *  I'm quite unsure I have this right, since seems to work so badly (frequent busy timeouts) - but from the docs this seems
             *  clear to be the best answer (best fit with the rest of how Stroika works).
             */
            static inline constexpr auto kDefault_ThreadingMode = ThreadingMode::eMultiThread;

            /**
             *  This can generally be ignored, and primarily affects low level OS interface locking choices.
             *  @see https://www.sqlite.org/vfs.html
             */
            optional<String> fVFS;

            /**
             *  How long a statement waits for a lock another connection holds - in this process or another - before failing
             *  with SQLITE_BUSY (thrown as errc::device_or_resource_busy). It matters only when the database has more than one
             *  connection. SQLite's own default is 0s (fail at once); in tests, that gave sporadic busy errors.
             *
             *  @see also https://www.sqlite.org/c3ref/busy_timeout.html
             *
             *  \note SQLite does not wait where waiting could deadlock: a transaction that has read, and then writes while
             *        another connection writes, fails at once with SQLITE_BUSY however long this is - and the longer the other
             *        connection waits, the more such failures. So Transaction begins IMMEDIATE by default (taking the write
             *        lock at its start, waiting for it here); a DEFERRED transaction that reads and then writes can still fail so.
             */
            Duration fBusyTimeout{kBusyTimeout_Default};

            /**
             */
            static constexpr inline chrono::seconds kBusyTimeout_Default = 10s;

            /**
             *  The journal mode the connection sets as it opens; nullopt leaves the database's own (for a new database,
             *  SQLite's rollback journal, eDelete).
             *
             *  WAL by default: readers do not block a writer, nor a writer readers (https://sqlite.org/wal.html), so connections
             *  - threads, or other programs - share the database with fewer busy waits. A WAL database has two more files
             *  beside it while it is open, its -wal and -shm; and WAL does not work on a network file system. The mode is
             *  kept in the database file, so once WAL it stays WAL, whatever later connections ask.
             *
             *  Not set where it cannot be: an in-memory or temporary database keeps its own (SQLite allows no WAL there), and
             *  a connection opened read-only (eReadOnly, eImmutable) keeps the database's - setting WAL, or leaving it, writes
             *  to the database.
             *
             *  \note - see JournalModeType and Connection::Ptr::journalMode
             */
            optional<JournalModeType> fJournalMode{JournalModeType::eWAL};
        };

        /**
         *  Connection provides an API for accessing an SQLite database.
         *
         *  A new Connection::Ptr is typically created SQLite::Connection::New()
         *
         *  \note   A Connection::Ptr may be kept anywhere - in a static too, so closing during static destruction, in any order
         *          relative to Stroika's own statics: sqlite shuts down (sqlite3_shutdown) only once its last connection has closed.
         *
         *  \note   \em Thread-Safety   <a href="Thread-Safety.md#C++-Standard-Thread-Safety-For-Envelope-Plus-Must-Externally-Synchronize-Letter">C++-Standard-Thread-Safety-For-Envelope-Plus-Must-Externally-Synchronize-Letter</a>
         *          But though each connection can only be accessed from a single thread at a time, the underlying database may be
         *          threadsafe (even if accessed across processes) - depending on its construction Options::ThreadSafety
         *
         *          The Connection itself is standardC++ thread safety. The thread-safety of the underlying database depends on the setting
         *          of Options::fThreadingMode when the database is constructed.
         * 
         *          @see https://www.sqlite.org/threadsafe.html
         *          We set SQLITE_OPEN_NOMUTEX on open (so mode Multi-thread, but not Serialized).
         * 
         *          NOTE - two Connection::Ptr objects referring to the same underlying REP is NOT (probably) safe with SQLITE. But referring
         *          to the same database is safe.
         *
         */
        class Ptr : public Database::Document::Connection::Ptr {
            Stroika_PropertyOwner (Ptr);

        private:
            using inherited = Database::Document::Connection::Ptr;

        public:
            /**
             */
            Ptr (const Ptr& src);
            Ptr (const shared_ptr<IRep>& src);
            Ptr (nullptr_t);

        public:
            ~Ptr () = default;

        public:
            /**
             */
            nonvirtual Ptr& operator= (const Ptr& src);
            nonvirtual Ptr& operator= (Ptr&& src) noexcept;

        public:
            /**
             */
            nonvirtual IRep* operator->() const noexcept;

        public:
            /**
             *  When doing a query that would have failed due to SQL_BUSY timeout, SQLite will wait
             *  and retry up to this long, to avoid the timeout.
             */
            Stroika_Property (Duration, busyTimeout, GetBusyTimeout_, SetBusyTimeout_);

        public:
            /**
             *  This can significantly affect database performance, and reliability.
             */
            Stroika_Property (JournalModeType, journalMode, GetJournalMode_, SetJournalMode_);

        public:
            /**
             */
            nonvirtual void Exec (const String& sql);

        private:
            nonvirtual Duration        GetBusyTimeout_ () const;
            nonvirtual void            SetBusyTimeout_ (const Duration& timeout);
            nonvirtual JournalModeType GetJournalMode_ () const;
            nonvirtual void            SetJournalMode_ (JournalModeType newJournalMode);
        };

        /**
         *  \brief create an SQLite database connection object, guided by argument Options.
         */
        Ptr New (const Options& options);

        /**
         *  Connection provides an API for accessing an SQLite database.
         * 
         *  Typically don't use this directly, but use Connection::Ptr, a smart ptr wrapper on this interface.
         *
         *  \note   \em Thread-Safety   <a href="Thread-Safety.md#C++-Standard-Thread-Safety">C++-Standard-Thread-Safety</a>
         *          But though each connection can only be accessed from a single thread at a time, the underlying database may be
         *          threadsafe (even if accessed across processes) - depending on its construction OOptions::ThreadSafety
         *
         *          The Connection itself is standardC++ thread safety. The thread-safety of the underlying database depends on the setting
         *          of Options::fThreadingMode when the database is constructed.
         * 
         *          @see https://www.sqlite.org/threadsafe.html
         *          We set SQLITE_OPEN_NOMUTEX on open (so mode Multi-thread, but not Serialized).
         * 
         *          NOTE ALSO - its POSSIBLE we could lift this Debug::AssertExternallySynchronizedChecker code / restriction.
         *          But sqlite docs not super clear. Maybe I need to use their locking APIs myself internally to use
         *          those locks to make a sequence of bindings safe? But for now just don't assume this is threadsafe and we'll be OK.
         */
        class IRep : public Database::Document::Connection::IRep {
        public:
            /**
             *  Fetched dynamically with pragma busy_timeout;
             */
            virtual Duration GetBusyTimeout () const = 0;

        public:
            /**
             *  \pre timeout >= 0
             */
            virtual void SetBusyTimeout (const Duration& timeout) = 0;

        public:
            /**
             */
            virtual JournalModeType GetJournalMode () const = 0;

        public:
            /**
             */
            virtual void SetJournalMode (JournalModeType journalMode) = 0;

        public:
            /**
             */
            virtual void Exec (const String& sql) = 0;

        public:
            // last: @see qCompilerAndStdLib_NO_UNIQUE_ADDR_REALLYREALLY_Buggy
            Stroika_ATTRIBUTE_NO_UNIQUE_ADDRESS Debug::AssertExternallySynchronizedChecker fAssertExternallySynchronizedChecker;

        private:
            friend class Ptr;
        };

    }

    /**
     *  \see https://www.sqlite.org/lang_transaction.html
     * 
     *  \note Transactions are not required. This is for explicit transactions. If you omit
     *        using transactions, SQLite creates mini transactions automatically for each statement.
     *
     *  \note Nested transactions not supported
     *
     *  \note A transaction is its connection's (SQLite's transactions are per connection), so another thread's statement on
     *        that connection, between its start and its Commit or Rollback, would be part of it. So on an internally
     *        synchronized connection (Connection::Options::fInternallySynchronizedLetter) a transaction holds the
     *        connection's lock from start to end - other threads' calls wait for it - and must end on the thread that
     *        started it. On one that is not, the caller's synchronization must likewise cover the whole transaction.
     * 
     *  \todo Consider supporting SQLITE SAVEPOINT (like nested transaction)
     */
    class Transaction : public Database::Document::Transaction {
    private:
        using inherited = Database::Document::Transaction;

    public:
        enum Flag {
            /**
             *  Don't really start the transaction until the command to read/update the database.
             *
             *  \note a deferred transaction that reads, and then writes while another connection writes, fails at once with
             *        SQLITE_BUSY - it does not wait out the busy timeout (@see Connection::Options::fBusyTimeout).
             */
            eDeferred,

            /**
             *  Take the database's write lock as the transaction begins - waiting for it, up to the busy timeout, if another
             *  connection holds it. Other connections' writes then wait for this transaction to end; readers do not (in WAL mode).
             */
            eImmediate,

            /**
             *  Depends on WAL mode, but generally prevents other database connections from reading the
             *  database while the transaction is underway.
             */
            eExclusive,

            /**
             *  eImmediate: this layer's transactions are for grouping writes, and an immediate one that reads, then writes,
             *  cannot fail at the write because another connection wrote in between.
             */
            eDEFAULT = eImmediate
        };

    public:
        /**
         */
        Transaction () = delete;
        Transaction (const Connection::Ptr& db, Flag f = Flag::eDEFAULT);
        Transaction (const Transaction&) = delete;

    private:
        struct MyRep_;
    };
#endif

}

/*
 ********************************************************************************
 ***************************** Implementation Details ***************************
 ********************************************************************************
 */
#include "SQLite.inl"

#endif /*_Stroika_Foundation_Database_Document_SQLite_h_*/
