/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#include "Stroika/Foundation/StroikaPreComp.h"

#include <cmath>
#include <limits>
#include <system_error>

#include "Stroika/Foundation/Characters/Format.h"
#include "Stroika/Foundation/Characters/ToString.h"
#include "Stroika/Foundation/Common/GUID.h"
#include "Stroika/Foundation/DataExchange/Variant/JSON/Reader.h"
#include "Stroika/Foundation/DataExchange/Variant/JSON/Writer.h"
#include "Stroika/Foundation/Database/Private/SQLiteLibrary.h"
#include "Stroika/Foundation/Debug/Trace.h"
#include "Stroika/Foundation/Execution/Exceptions.h"
#include "Stroika/Foundation/Memory/BlockAllocated.h"
#include "Stroika/Foundation/Streams/ExternallyOwnedSpanInputStream.h"
#include "Stroika/Foundation/Time/Duration.h"

#include "SQLite.h"

using std::byte;

using namespace Stroika::Foundation;

using namespace Characters;
using namespace Containers;
using namespace Common;
using namespace Debug;
using namespace DataExchange;
using namespace Database;
using namespace Database::Document::SQLite;
using namespace Execution;
using namespace Time;

using Database::Document::EngineProperties;
using Database::Document::Filter;
using Database::Document::IDType;
using Database::Document::Projection;
using Database::Document::Private_::AsStored;

using Database::Document::kID;
using Database::Document::kOnlyIDs;

// Set to 1 to turn on aggressive noisy DbgTrace in this module
#define USE_NOISY_TRACE_IN_THIS_MODULE_ 0

using Database::Document::EngineProperties;

#if qStroika_HasComponent_sqlite
namespace {
    [[noreturn]] void ThrowSQLiteError_ (int errCode, sqlite3* sqliteConnection)
    {
        Require (errCode != SQLITE_OK);
        optional<String> errMsgDetails;
        if (sqliteConnection != nullptr) {
            errMsgDetails = String::FromUTF8 (::sqlite3_errmsg (sqliteConnection));
        }
        switch (errCode) {
            case SQLITE_BUSY: {
                DbgTrace ("SQLITE_BUSY"_f); //  The database file is locked
                ThrowError (errc::device_or_resource_busy);
            } break;
            case SQLITE_LOCKED: {
                DbgTrace ("SQLITE_LOCKED"_f); //  A table in the database is locked
                ThrowError (errc::device_or_resource_busy);
            } break;
            case SQLITE_CONSTRAINT: {
                if (errMsgDetails) {
                    Throw (Exception{"SQLITE_CONSTRAINT: {}"_f(errMsgDetails)});
                }
                else {
                    static const auto kEx_ = Exception{"SQLITE_CONSTRAINT"sv};
                    Throw (kEx_);
                }
            } break;
            case SQLITE_TOOBIG: {
                static const auto kEx_ = Exception{"SQLITE_TOOBIG"sv};
                Throw (kEx_);
            } break;
            case SQLITE_FULL: {
                DbgTrace ("SQLITE_FULL"_f);
                ThrowError (errc::no_space_on_device);
            } break;
            case SQLITE_READONLY: {
                static const auto kEx_ = Exception{"SQLITE_READONLY"sv};
                Throw (kEx_);
            } break;
            case SQLITE_MISUSE: {
                if (errMsgDetails) {
                    Throw (Exception{"SQLITE_MISUSE: {}"_f(errMsgDetails)});
                }
                else {
                    static const auto kEx_ = Exception{"SQLITE_MISUSE"sv};
                    Throw (kEx_);
                }
            } break;
            case SQLITE_ERROR: {
                if (errMsgDetails) {
                    Throw (Exception{"SQLITE_ERROR: {}"_f(errMsgDetails)});
                }
                else {
                    static const auto kEx_ = Exception{"SQLITE_ERROR"sv};
                    Throw (kEx_);
                }
            } break;
            case SQLITE_NOMEM: {
                DbgTrace ("SQLITE_NOMEM translated to bad_alloc"_f);
                Throw (bad_alloc{});
            } break;
        }
        if (errMsgDetails) {
            Throw (Exception{"SQLite Error: {} (code {})"_f(errMsgDetails, errCode)});
        }
        else {
            Throw (Exception{"SQLite Error: {}"_f(errCode)});
        }
    }
    void ThrowSQLiteErrorIfNotOK_ (int errCode, sqlite3* sqliteConnection)
    {
        static_assert (SQLITE_OK == 0);
        if (errCode != SQLITE_OK) [[unlikely]] {
            ThrowSQLiteError_ (errCode, sqliteConnection);
        }
    }

    /*
     *  Simple utility to be able to use lambdas with arbitrary captures more easily with SQLite c API
     */
    template <invocable<int, char**, char**> CB>
    struct SQLiteCallback_ {
        CB fCallback_;

        using STATIC_FUNCTION_TYPE = int (*) (void*, int, char**, char**);

        SQLiteCallback_ (CB&& cb)
            : fCallback_{forward<CB> (cb)}
        {
        }
        STATIC_FUNCTION_TYPE GetStaticFunction ()
        {
            return STATICFUNC_;
        }
        void* GetData ()
        {
            return this;
        }
        /**
         *  Rethrow whatever the callback threw, once sqlite3's frames are gone - call this after sqlite3_exec, before
         *  making anything of the code it returned.
         */
        void ThrowIfCapturedException ()
        {
            if (fCapturedException_ != nullptr) [[unlikely]] {
                rethrow_exception (fCapturedException_);
            }
        }

    private:
        // the callback's exception, as thrown - so rethrown whole: a throw of *pointer-to-base would slice it
        exception_ptr fCapturedException_;

        /*
         *  The callback can throw - it is handed raw bytes from the database to make Strings of - and the exception must
         *  not escape into sqlite3, whose frames lie between here and sqlite3_exec. sqlite3 is C, so its functions are
         *  nounwind, and with -flto the unwind tables for them go away: the unwinder then finds no handler at all and
         *  terminates. So catch it here, return non-zero (which is how sqlite3_exec is told to stop), and rethrow from
         *  ThrowIfCapturedException.
         */
        static int STATICFUNC_ (void* SQLiteCallbackData, int argc, char** argv, char** azColName) noexcept
        {
            SQLiteCallback_* sqc = reinterpret_cast<SQLiteCallback_*> (SQLiteCallbackData);
            if (sqc->fCapturedException_ == nullptr) [[likely]] {
                try {
                    return sqc->fCallback_ (argc, argv, azColName);
                }
                catch (...) {
                    sqc->fCapturedException_ = current_exception ();
                }
            }
            return 1; // anything non-zero aborts the sqlite3_exec
        }
    };

    // not reference counted; caller responsibility to destroy before db connection
    struct MyPreparedStatement_ {
        MyPreparedStatement_ () = default;
        MyPreparedStatement_ (::sqlite3* db, const String& statement)
        {
            RequireNotNull (db);
#if USE_NOISY_TRACE_IN_THIS_MODULE_
            TraceContextBumper ctx{"MyPreparedStatement_", "sql={}"_f, statement};
#endif
            const char* pzTail = nullptr;
            string utfStatement = statement.AsUTF8<string> (); // subtle - need explicit named temporary (in debug builds) so we can check assertion after - which points inside utfStatement
            ThrowSQLiteErrorIfNotOK_ (::sqlite3_prepare_v2 (db, utfStatement.c_str (), -1, &fObj_, &pzTail), db);
            Assert (pzTail != nullptr);
            Require (*pzTail == '\0'); // else argument string had cruft at the end or was a compound statement, not allowed by SQLite and this api/mechanism
            EnsureNotNull (fObj_);
        }
        MyPreparedStatement_ (const MyPreparedStatement_&)     = delete;
        MyPreparedStatement_ (MyPreparedStatement_&&) noexcept = default;
        ~MyPreparedStatement_ ()
        {
            if (fObj_ != nullptr) {
                (void)::sqlite3_finalize (fObj_); // ignore result - errors indicate error on last evaluation of prepared statement, not on deletion of it
            }
        }
        MyPreparedStatement_& operator= (const MyPreparedStatement_&) = delete;
        MyPreparedStatement_& operator= (MyPreparedStatement_&& rhs) noexcept
        {
            fObj_     = rhs.fObj_;
            rhs.fObj_ = nullptr;
            return *this;
        };
        operator ::sqlite3_stmt* () const
        {
            return fObj_;
        }

    private:
        ::sqlite3_stmt* fObj_{nullptr};
    };
    static_assert (movable<MyPreparedStatement_>);
    static_assert (not copyable<MyPreparedStatement_>);

    /*
     *  The column's text as SQLite holds it, UTF-8 - empty for a NULL. Valid only until the statement next steps or resets, or
     *  another call converts this column (https://www.sqlite.org/c3ref/column_blob.html).
     */
    span<const char> ExtractColumnUTF8_ (::sqlite3_stmt* statement, unsigned int col)
    {
        RequireNotNull (statement);
        Require (col < static_cast<unsigned int> (::sqlite3_column_count (statement)));
        const char* t = reinterpret_cast<const char*> (::sqlite3_column_text (statement, static_cast<int> (col)));
        if (t == nullptr) [[unlikely]] {
            switch (int colType = ::sqlite3_column_type (statement, col)) {
                case SQLITE_NULL:
                    // DbgTrace ("extractcoltext col={} ct={}, returning null string for NULL result"_f, col, ::sqlite3_column_type (statement, col));
                    return {};
                default:
                    Throw (Execution::Exception<runtime_error>{"Expected text column but got column type {}"_f(colType)});
            }
        }
        return span{t, static_cast<size_t> (::sqlite3_column_bytes (statement, static_cast<int> (col)))}; // after sqlite3_column_text: that text's length
    }
    String ExtractColumnText_ (::sqlite3_stmt* statement, unsigned int col)
    {
        return String::FromUTF8 (ExtractColumnUTF8_ (statement, col));
    }
    /*
     *  The column's JSON, parsed from the column's own bytes - no String made of it first. NULL or "" reads as an empty
     *  document (null), not a syntax error.
     */
    VariantValue ExtractColumnJSON_ (::sqlite3_stmt* statement, unsigned int col)
    {
        static const auto kJSONReader_ = Variant::JSON::Reader{};
        span<const char>  json         = ExtractColumnUTF8_ (statement, col);
        return json.empty () ? VariantValue{} : kJSONReader_.Read (Streams::ExternallyOwnedSpanInputStream::New<byte> (json));
    }
}

/*
 ********************************************************************************
 *************************** SQLite::CompiledOptions ****************************
 ********************************************************************************
 */

namespace {
    struct VerifyFlags_ {
        VerifyFlags_ ()
        {
            Assert (CompiledOptions::kThe.ENABLE_NORMALIZE == !!::sqlite3_compileoption_used ("ENABLE_NORMALIZE"));
            Assert (CompiledOptions::kThe.THREADSAFE == !!::sqlite3_compileoption_used ("THREADSAFE"));
#if SQLITE_VERSION_NUMBER < 3038000
            Assert (::sqlite3_compileoption_used ("ENABLE_JSON1"));
#else
            Assert (!::sqlite3_compileoption_used ("OMIT_JSON1"));
#endif
        }
    } sVerifyFlags_;
}

namespace {
    /*
     *  The JSON path of a document's field, as an SQL string literal - for json_extract (json, '$.a'). Written into the
     *  statement's text, not bound as a parameter, so that an index on the same json_extract expression can serve the query
     *  (SQLite matches an index's expression to a query's by their text). The literal's one escape - a quote doubled - keeps
     *  any field name inside it.
     *
     *  \note a dot in a field name names a nested field (as MongoDB reads one)
     */
    String JSONPathLiteral_ (const String& fieldName)
    {
        return "'$."sv + fieldName.ReplaceAll ("'"sv, "''"sv) + "'"sv;
    }

    /*
     *  The JSON path of the document's top-level field named key, as JSONPathLiteral_ gives one: the key quoted in the path - a
     *  dot in it is then part of the name - with JSON's escape for a quote or backslash in it (which SQLite 3.54 reads)
     */
    String JSONKeyPathLiteral_ (const String& key)
    {
        return JSONPathLiteral_ ("\""sv + key.ReplaceAll ("\\"sv, "\\\\"sv).ReplaceAll ("\""sv, "\\\""sv) + "\""sv);
    }

    /*
     *  name as an SQL identifier: quoted, with SQL's escape for a quote in it (doubled) - so any text, a quote or SQL in
     *  it too, is the name, never read as SQL
     */
    String SQLIdentifier_ (const String& name)
    {
        return "\""sv + name.ReplaceAll ("\""sv, "\"\""sv) + "\""sv;
    }

    /*
     *  Bind v - an integer, float or string - to the statement's index'th parameter (counting from 1).
     */
    void BindParameter_ (::sqlite3* db, ::sqlite3_stmt* statement, int index, const VariantValue& v)
    {
        switch (v.GetType ()) {
            case VariantValue::eInteger:
                ThrowSQLiteErrorIfNotOK_ (::sqlite3_bind_int64 (statement, index, v.As<long long> ()), db);
                break;
            case VariantValue::eFloat:
                ThrowSQLiteErrorIfNotOK_ (::sqlite3_bind_double (statement, index, v.As<double> ()), db);
                break;
            default: {
                Require (v.GetType () == VariantValue::eString);
                string text = v.As<String> ().AsUTF8<string> ();
                ThrowSQLiteErrorIfNotOK_ (::sqlite3_bind_text (statement, index, text.c_str (), static_cast<int> (text.length ()), SQLITE_TRANSIENT), db);
            } break;
        }
    }

    /*
     *  A where clause, with a ? for each value it compares with, and those values - bound, never written into the statement,
     *  so no value can change what the statement does.
     */
    struct SQLWhereClause_ {
        String                 fSQL;
        Sequence<VariantValue> fParameters;
    };

    /*
     *  The SQL for a document's field, in a filter - the one place a field becomes an SQL expression, as an index on one
     *  (CREATE INDEX) will take it from here too: SQLite uses an index on an expression only for that same expression. kID
     *  is the id column - as its text, where that is an INTEGER rowid, so it compares as a document's ID does.
     */
    String FieldSQL_ (const String& fieldName, bool textIDs)
    {
        if (fieldName == Database::Document::kID) {
            return textIDs ? "id"_k : "CAST (id AS TEXT)"_k;
        }
        return "json_extract (json, {})"_f(JSONKeyPathLiteral_ (fieldName));
    }

    /*
     *  SQL doing what Comparison<relation>{lhs, value}.Matches does - or nullopt where SQL cannot, so Matches must. Beside
     *  the comparison, json_type keeps out a field of another kind, which SQL's own rules let through: json_extract gives
     *  true as 1, an array or map as its JSON text, and any number is less than any text. textIDs: the id column is TEXT,
     *  not an INTEGER rowid.
     */
    optional<SQLWhereClause_> ComparisonSQL_ (Document::FilterElements::Relation relation, const Document::FilterElements::FieldName& lhs,
                                              const VariantValue& value, bool textIDs)
    {
        using Document::FilterElements::Relation;
        String op;
        switch (relation) {
            case Relation::eEquals:
                op = "="_k;
                break;
            case Relation::eLess:
                op = "<"_k;
                break;
            case Relation::eLessOrEqual:
                op = "<="_k;
                break;
            case Relation::eGreater:
                op = ">"_k;
                break;
            case Relation::eGreaterOrEqual:
                op = ">="_k;
                break;
        }
        String field = FieldSQL_ (lhs, textIDs);
        if (lhs == Database::Document::kID) {
            String id = value.As<String> ();
            if (relation == Relation::eEquals and not textIDs) {
                // an INTEGER rowid: id = ? finds the row by its rowid (SQL converts the text bound to an integer) - and would
                // match "010" too, which comparing the ID as text, as Matches does, keeps out
                return SQLWhereClause_{.fSQL = "id = ? and {} = ?"_f(field), .fParameters = {id, id}};
            }
            return SQLWhereClause_{.fSQL = "{} {} ?"_f(field, op), .fParameters = {id}}; // a TEXT id: one walk of the primary key
        }
        String path    = JSONKeyPathLiteral_ (lhs);
        auto   compare = [&] (const VariantValue& sqlValue, const String& jsonTypes) {
            return SQLWhereClause_{.fSQL = "{} {} ? and json_type (json, {}) in ({})"_f(field, op, path, jsonTypes), .fParameters = {sqlValue}};
        };
        switch (value.GetType ()) {
            case VariantValue::eNull:
                Assert (relation == Relation::eEquals); // Comparison's \pre, checked as the Filter was made
                return SQLWhereClause_{.fSQL = "ifnull (json_type (json, {}), 'null') = 'null'"_f(path)}; // a null, or no such field
            case VariantValue::eBoolean:
                Assert (relation == Relation::eEquals);
                return SQLWhereClause_{.fSQL = "json_type (json, {}) = '{}'"_f(path, value.As<bool> () ? "true"sv : "false"sv)};
            case VariantValue::eInteger:
                return compare (value, "'integer', 'real'"_k);
            case VariantValue::eUnsignedInteger:
                if (value.As<unsigned long long> () <= static_cast<unsigned long long> (numeric_limits<sqlite3_int64>::max ())) {
                    return compare (VariantValue{value.As<long long> ()}, "'integer', 'real'"_k);
                }
                return nullopt; // past SQLite's integers
            case VariantValue::eFloat:
                if (isfinite (value.As<double> ())) {
                    return compare (value, "'integer', 'real'"_k);
                }
                return nullopt;
            case VariantValue::eString:
            case VariantValue::eDate:
            case VariantValue::eDateTime:
                return compare (AsStored (value), "'text'"_k); // a Date or DateTime as stored
            default:
                return nullopt;
        }
    }

    /**
     * Break the given Stroika filter into parts that can be remoted to SQLite db, and parts that must be handled locally
     */
    tuple<optional<SQLWhereClause_>, optional<Filter>> Partition_ (const optional<Filter>& filter, bool textIDs)
    {
        if (filter) {
            /*
             *  The top level conjunction's comparisons of a field with a value go to SQLite; the rest - a comparison of two
             *  fields, or of a value SQL cannot compare as Matches does - stay for Matches, on the rows SQLite returns.
             */
            Sequence<Document::FilterElements::Operation> clientSideOps;
            StringBuilder                                 whereClause;
            Sequence<VariantValue>                        parameters;
            for (Document::FilterElements::Operation op : filter->GetConjunctionOperations ()) {
                optional<SQLWhereClause_> sql = visit (
                    [&] (const auto& comparison) -> optional<SQLWhereClause_> {
                        if (const Document::FilterElements::Value* rhsValue = get_if<Document::FilterElements::Value> (&comparison.fRHS)) {
                            return ComparisonSQL_ (comparison.kRelation, comparison.fLHS, *rhsValue, textIDs);
                        }
                        return nullopt;
                    },
                    op);
                if (sql) {
                    if (not whereClause.empty ()) {
                        whereClause << " and "sv;
                    }
                    whereClause << sql->fSQL;
                    parameters += sql->fParameters;
                }
                else {
                    clientSideOps += op; // keep for client side
                }
            }
            if (not whereClause.empty ()) {
                // if we moved any to server side, then return the filterDoc and the client side ops
                return make_tuple (SQLWhereClause_{.fSQL = whereClause.str (), .fParameters = parameters},
                                   clientSideOps.empty () ? optional<Filter>{} : make_optional (Filter{clientSideOps}));
            }
            // else no change
            return make_tuple (nullopt, filter);
        }
        return make_tuple (nullopt, nullopt);
    }
}

namespace {
    /**
     * Break the given Stroika projection into parts that can be handled in SQLite, and parts that must be handled locally.
     * The SQLite part is what to select - two columns, JSON arrays of the fields' values and of their JSON types (null where
     * the document has no such field, so a missing field is told from one holding null), or "" for none (a projection of
     * just the ID, which the id column holds) - and the names of the fields, in the arrays' order.
     */
    tuple<optional<tuple<String, Sequence<String>>>, optional<Projection>> Partition_ (const optional<Projection>& p)
    {
        if (p) {
            /*
             *  json_extract appears to only support 'include' and not 'omit' operations
             */
            tuple<Document::Projection::Flag, Set<String>> fields = p->GetFields ();
            // Require (get<1> (fields).size () >= 1); // cannot (usefully) project to null-space (can cuz id handled elsewhere now)
            if (get<Document::Projection::Flag> (fields) == Document::Projection::Flag::eInclude) {
                StringBuilder    projectionQuery;
                StringBuilder    typesQuery;
                Sequence<String> fieldNames;
                for (String f : get<1> (fields)) {
                    if (f == Document::kID) {
                        continue; // not in the JSON: the id column, selected with every row, holds it
                    }
                    if (fieldNames.empty ()) {
                        projectionQuery << "json_extract(json,"sv;
                        typesQuery << "json_array("sv;
                    }
                    else {
                        projectionQuery << ","sv;
                        typesQuery << ","sv;
                    }
                    projectionQuery << JSONPathLiteral_ (f); // a path each: json_extract (json, '$.a', '$.b') gives an array of their values
                    typesQuery << "json_type(json,"sv << JSONPathLiteral_ (f) << ")"sv; // SQL NULL where the field is missing
                    fieldNames.push_back (f);
                }
                if (fieldNames.size () == 1) {
                    // json_extract gives JSON - that array - only for two or more paths; for one, an SQL value (a String
                    // unquoted, true as 1): so one path is given twice
                    projectionQuery << ","sv << JSONPathLiteral_ (fieldNames[0]);
                }
                if (not fieldNames.empty ()) {
                    projectionQuery << "),"sv << typesQuery << ")"sv;
                }
                return make_tuple (make_tuple (projectionQuery, fieldNames), nullopt);
            }
            else {
                return make_tuple (nullopt, p); // cannot optimize exclude (yet)
            }
        }
        return make_tuple (nullopt, nullopt);
    }
    // called with the result of a statement after a 'step' operation that produced a ROW.
    // And assumes the row contains data from the Partition_ algorithm above; includeID: whether the document gets its id
    Document::Document ExtractRowValueAfterStep_ (::sqlite3_stmt* statement, unsigned int dataCol, const IDType& id, bool includeID,
                                                  const optional<tuple<String, Sequence<String>>>& sqliteProjection,
                                                  const optional<Projection>&                      remainingProjection)
    {
        /*
         *      https://www.sqlite.org/json1.html
         *          "There is a subtle incompatibility between the json_extract() function in SQLite and the json_extract() function in MySQL. The MySQL version of json_extract() always returns JSON. The SQLite version of json_extract() only returns JSON if there are two or more PATH arguments"
         */
        VariantValue       valueReadBackFromDB = ExtractColumnJSON_ (statement, dataCol);
        Document::Document dr;
        if (sqliteProjection == nullopt) {
            dr = valueReadBackFromDB.As<Mapping<String, VariantValue>> ();
        }
        else {
            auto arrayOfFieldNames = get<Sequence<String>> (*sqliteProjection);
            if (not arrayOfFieldNames.empty ()) { // else a projection of just the ID: nothing selected from the JSON
                Assert (valueReadBackFromDB.GetType () == VariantValue::eArray);
                Sequence<VariantValue> values = valueReadBackFromDB.As<Sequence<VariantValue>> ();
                Sequence<VariantValue> types  = ExtractColumnJSON_ (statement, dataCol + 1).As<Sequence<VariantValue>> ();
                Assert (values.size () == max<size_t> (arrayOfFieldNames.size (), 2)); // one field's path is given twice
                Assert (types.size () == arrayOfFieldNames.size ());
                for (size_t i = 0; i < arrayOfFieldNames.size (); ++i) {
                    if (types[i] != nullptr) { // else the document has no such field
                        dr.Add (arrayOfFieldNames[i], values[i]);
                    }
                }
            }
        }
        if (includeID) {
            dr.Add (Document::kID, id);
        }
        if (remainingProjection) {
            dr = remainingProjection->Apply (dr);
        }
        return dr;
    };
}

namespace {
    using Connection::Options;

    template <InternallySynchronized SYNC_STYLE>
    using MyMaybeLock_ =
        conditional_t<SYNC_STYLE == InternallySynchronized::eNotKnownInternallySynchronized, Debug::AssertExternallySynchronizedChecker, recursive_mutex>;
    static_assert (Common::StdCompat::BasicLockable<MyMaybeLock_<InternallySynchronized::eNotKnownInternallySynchronized>>);
    static_assert (Common::StdCompat::BasicLockable<MyMaybeLock_<InternallySynchronized::eInternallySynchronized>>);

    template <Execution::InternallySynchronized SYNC_STYLE>
    struct ConnectionRep_ final : Database::Document::SQLite::Connection::IRep {

        const Options fOptions_;
        const bool    fAllowUserDefinedRowID_{false};
#if qCompilerAndStdLib_NO_UNIQUE_ADDR_REALLYREALLY_Buggy
        // held so sqlite shuts down only after fDB_ closes (@see Database::Private_::SQLiteLibrary)
        shared_ptr<Database::Private_::SQLiteLibrary> fSQLiteLibrary_{Database::Private_::SQLiteLibrary::Reference ()};
        ::sqlite3*                                    fDB_{};
        // last: this class's base has such a member too (IRep's fAssertExternallySynchronizedChecker)
        Stroika_ATTRIBUTE_NO_UNIQUE_ADDRESS mutable MyMaybeLock_<SYNC_STYLE> fMaybeLock_; // mutable cuz this is what we lock to assure internal sync for const/non-const methods
#else
        Stroika_ATTRIBUTE_NO_UNIQUE_ADDRESS mutable MyMaybeLock_<SYNC_STYLE> fMaybeLock_; // mutable cuz this is what we lock to assure internal sync for const/non-const methods
        // held so sqlite shuts down only after fDB_ closes (@see Database::Private_::SQLiteLibrary)
        shared_ptr<Database::Private_::SQLiteLibrary> fSQLiteLibrary_{Database::Private_::SQLiteLibrary::Reference ()};
        ::sqlite3*                                    fDB_{};
#endif

        struct CollectionRep_ final : Stroika::Foundation::Database::Document::Collection::IRep {
            shared_ptr<ConnectionRep_> fConnectionRep_; // save to bump reference count
            const String               fTableName_;
            const String               fTableNameSQL_; // fTableName_ as an SQL identifier (@see SQLIdentifier_)

            MyPreparedStatement_ fAddStatement_{};
            MyPreparedStatement_ fGetOneStatement_{};
            MyPreparedStatement_ fRemoveStatement_{};
            MyPreparedStatement_ fUpsertStatement_{};

            CollectionRep_ (const shared_ptr<ConnectionRep_>& connectionRep, const String& collectionName)
                : fConnectionRep_{connectionRep}
                , fTableName_{collectionName}
                , fTableNameSQL_{SQLIdentifier_ (collectionName)}
            {
            }
            virtual ~CollectionRep_ () = default;
            virtual String GetName () const override
            {
                return fTableName_;
            }
            virtual IDType Add (const Document::Document& v) override
            {
#if USE_NOISY_TRACE_IN_THIS_MODULE_
                TraceContextBumper ctx{"SQLite::CollectionRep_::Add"};
#endif
                Require (not v.ContainsKey (Database::Document::kID) or fConnectionRep_->fOptions_.fAddAllowsExternallySpecifiedIDs);
                scoped_lock declareContext{fConnectionRep_->fMaybeLock_};

                return fConnectionRep_->WrapExecute_ (
                    [&] () {
                        Document::Document jsonValue2Write = AsStored (v);

                        // Extract (or produce new) ID in fAllowUserDefinedRowID_ mode to use as top level ID
                        // but on NO case allow for ID in JSON
                        optional<IDType> id;
                        if (fConnectionRep_->fAllowUserDefinedRowID_) {
                            if (auto o = v.Lookup (Database::Document::kID)) {
                                id = o->As<String> ();
                                jsonValue2Write.RemoveIf (Database::Document::kID); // don't write ID to JSON
                            }
                            else {
                                id = Common::GUID::GenerateNew ().As<String> ();
                            }
                        }
                        Assert (not jsonValue2Write.ContainsKey (Database::Document::kID));

                        /**
                         *  UNCLEAR if this way of capturing row_id is threadsafe or not.
                         *  MAYBE OK if not using 'full mutex' mode on database connection? @todo FIGURE OUT!!!!
                         * 
                         * @todo: SIMONE suggests using GUID, and pre-computing the ID, and using that.
                         *      COULD just precompute the id (easier if SQLite had sequence type) - or do two inserts - lots of tricky ways.
                         *      none that efficient and clean and simple. I guess this is clean and simple and efficient, just probably a race
                         */
                        if (fAddStatement_ == nullptr) [[unlikely]] {
                            if (fConnectionRep_->fAllowUserDefinedRowID_) {
                                fAddStatement_ =
                                    MyPreparedStatement_{fConnectionRep_->fDB_, "insert into {} (id, json) values(?,?);"_f(fTableNameSQL_)};
                            }
                            else {
                                fAddStatement_ = MyPreparedStatement_{fConnectionRep_->fDB_, "insert into {} (json) values(?);"_f(fTableNameSQL_)};
                            }
                        }
                        // compact: indenting would make each row several times larger, to store, write and read
                        static const auto kJSONWriter_ = Variant::JSON::Writer{{.fPrettyPrint = false}};
                        // WriteAsBLOB instead of WriteAsString().AsUTF8() as slight speed tweak.
                        // bound as TEXT all the same: json_extract, in every filter and index, reads a BLOB as JSONB
                        Memory::BLOB jsonText = kJSONWriter_.WriteAsBLOB (VariantValue{jsonValue2Write});
                        ThrowSQLiteErrorIfNotOK_ (::sqlite3_reset (fAddStatement_), fConnectionRep_->fDB_);
                        if (fConnectionRep_->fAllowUserDefinedRowID_) {
                            ThrowSQLiteErrorIfNotOK_ (::sqlite3_bind_text (fAddStatement_, 1, id->AsUTF8<string> ().c_str (),
                                                                           static_cast<int> (id->AsUTF8 ().length ()), SQLITE_TRANSIENT),
                                                      fConnectionRep_->fDB_);
                        }
                        ThrowSQLiteErrorIfNotOK_ (::sqlite3_bind_text (fAddStatement_, fConnectionRep_->fAllowUserDefinedRowID_ ? 2 : 1,
                                                                       reinterpret_cast<const char*> (jsonText.data ()),
                                                                       static_cast<int> (jsonText.size ()), SQLITE_TRANSIENT),
                                                  fConnectionRep_->fDB_);
                        int rc = ::sqlite3_step (fAddStatement_);
                        if (rc != SQLITE_DONE) {
                            ThrowSQLiteErrorIfNotOK_ (rc, fConnectionRep_->fDB_);
                        }
                        return fConnectionRep_->fAllowUserDefinedRowID_ ? *id : "{}"_f(::sqlite3_last_insert_rowid (fConnectionRep_->fDB_));
                    },
                    fTableName_, true);
            }
            virtual optional<Document::Document> Get (const IDType& id, const optional<Projection>& projection) override
            {
#if USE_NOISY_TRACE_IN_THIS_MODULE_
                TraceContextBumper ctx{"SQLite::CollectionRep_::Get", "id={}, projection={}"_f, id, projection};
#endif
                scoped_lock declareContext{fConnectionRep_->fMaybeLock_};
                return fConnectionRep_->WrapExecute_ (
                    [&] () {
                        // locally construct MyPreparedStatement_ for case with projection, and/or cache statement for grabbing whole thing
                        bool includeID                                    = projection == nullopt or projection->Includes (Document::kID);
                        auto [sqliteProjection, remainingAfterProjection] = Partition_ (projection);
                        optional<MyPreparedStatement_> sqliteProjectionStatement;
                        bool                           ignoreResult = false;
                        if (sqliteProjection) {
                            // DbgTrace ("sqliteProjectionStatement:=  select {} from {} where id=?;"_f, get<String> (*sqliteProjection), fTableName_);
                            if (get<String> (*sqliteProjection).empty ()) {
                                sqliteProjectionStatement.emplace (fConnectionRep_->fDB_, "select NULL from {} where id=?;"_f(fTableNameSQL_));
                                ignoreResult = true;
                            }
                            else {
                                sqliteProjectionStatement.emplace (
                                    fConnectionRep_->fDB_, "select {} from {} where id=?;"_f(get<String> (*sqliteProjection), fTableNameSQL_));
                            }
                        }
                        else if (fGetOneStatement_ == nullptr) [[unlikely]] {
                            fGetOneStatement_ = MyPreparedStatement_{fConnectionRep_->fDB_, "select json from {} where id=?;"_f(fTableNameSQL_)};
                        }
                        ::sqlite3_stmt* useStatment = sqliteProjectionStatement.has_value () ? *sqliteProjectionStatement : fGetOneStatement_;
                        AssertNotNull (useStatment);

                        ThrowSQLiteErrorIfNotOK_ (::sqlite3_reset (useStatment), fConnectionRep_->fDB_);
                        string idAsUTFSTR = id.AsUTF8<string> ();
                        ThrowSQLiteErrorIfNotOK_ (::sqlite3_bind_text (useStatment, 1, idAsUTFSTR.c_str (),
                                                                       static_cast<int> (idAsUTFSTR.length ()), SQLITE_TRANSIENT),
                                                  fConnectionRep_->fDB_);

                        int                          rc = ::sqlite3_step (useStatment);
                        optional<Document::Document> result;
                        if (rc == SQLITE_ROW) [[likely]] {
                            if (ignoreResult) {
                                result = Document::Document{};
                                if (includeID) {
                                    result->Add (Document::kID, id);
                                }
                            }
                            else {
                                result = ExtractRowValueAfterStep_ (useStatment, 0u, id, includeID, sqliteProjection, remainingAfterProjection);
                            }
                            rc = ::sqlite3_step (useStatment);
                        }
                        if (rc != SQLITE_DONE) [[unlikely]] {
                            ThrowSQLiteErrorIfNotOK_ (rc, fConnectionRep_->fDB_);
                        }
                        return result;
                    },
                    fTableName_, false);
            }
            virtual Sequence<Document::Document> GetAll (const optional<Filter>& filter, const optional<Projection>& projection) override
            {
#if USE_NOISY_TRACE_IN_THIS_MODULE_
                TraceContextBumper ctx{"SQLite::CollectionRep_::GetAll", "filter={}, projection={}"_f, filter, projection};
#endif
                scoped_lock declareContext{fConnectionRep_->fMaybeLock_};
                return fConnectionRep_->WrapExecute_ (
                    [&] () {
                        // Optimize some important special cases
                        Sequence<Document::Document> result;
                        if (filter == nullopt and projection == nullopt) {
                            MyPreparedStatement_ statement{fConnectionRep_->fDB_, "select id,json from {};"_f(fTableNameSQL_)};
                            ThrowSQLiteErrorIfNotOK_ (::sqlite3_reset (statement), fConnectionRep_->fDB_);
                            int rc;
                            while ((rc = ::sqlite3_step (statement)) == SQLITE_ROW) {
                                String             id   = ExtractColumnText_ (statement, 0u);
                                Document::Document vDoc = ExtractColumnJSON_ (statement, 1u).As<Mapping<String, VariantValue>> ();
                                vDoc.Add (Document::kID, id);
                                result += vDoc;
                            }
                            if (rc != SQLITE_DONE) [[unlikely]] {
                                ThrowSQLiteErrorIfNotOK_ (rc, fConnectionRep_->fDB_);
                            }
                        }
                        else if (filter == nullopt and projection == kOnlyIDs) {
                            MyPreparedStatement_ statement{fConnectionRep_->fDB_, "select id from {};"_f(fTableNameSQL_)};
                            ThrowSQLiteErrorIfNotOK_ (::sqlite3_reset (statement), fConnectionRep_->fDB_);
                            int rc;
                            while ((rc = ::sqlite3_step (statement)) == SQLITE_ROW) {
                                String             id = ExtractColumnText_ (statement, 0u);
                                Document::Document vDoc;
                                vDoc.Add (Document::kID, id);
                                result += vDoc;
                            }
                            if (rc != SQLITE_DONE) [[unlikely]] {
                                ThrowSQLiteErrorIfNotOK_ (rc, fConnectionRep_->fDB_);
                            }
                        }
                        else {
                            // general case
                            auto [sqliteWhereClause, remainingFilter] = Partition_ (filter, fConnectionRep_->fAllowUserDefinedRowID_);

                            //DbgTrace ("sqliteWhereClause={}"_f, sqliteWhereClause);
                            //DbgTrace ("remainingFilter={}"_f, remainingFilter);
                            // if there is a remainingFilter (performed after SQLite) - we need to form full objects and then apply the filter at the end
                            // so the filter can access those fields. REALLY - we could do a little better than this in general, but this is a good first attempt
                            auto [sqliteProjection, remainingAfterProjection] =
                                remainingFilter ? make_tuple (nullopt, projection) : Partition_ (projection);
                            String selected = sqliteProjection == nullopt ? "json"_k : get<String> (*sqliteProjection);
                            if (selected.empty ()) {
                                selected = "NULL"_k; // a projection of just the ID: the id column holds it
                            }

                            MyPreparedStatement_ statement{
                                fConnectionRep_->fDB_,
                                "select id,{} from {} {};"_f(selected, fTableNameSQL_,
                                                             sqliteWhereClause == nullopt ? "" : ("where "_k + sqliteWhereClause->fSQL))};

                            ThrowSQLiteErrorIfNotOK_ (::sqlite3_reset (statement), fConnectionRep_->fDB_);
                            if (sqliteWhereClause) {
                                int parameterIndex = 1;
                                for (const VariantValue& v : sqliteWhereClause->fParameters) {
                                    BindParameter_ (fConnectionRep_->fDB_, statement, parameterIndex++, v);
                                }
                            }
                            int rc;
                            while ((rc = ::sqlite3_step (statement)) == SQLITE_ROW) {
                                String id = ExtractColumnText_ (statement, 0u);
                                // the projection left is applied below, after the filter left, which may compare fields it drops
                                Document::Document vDoc = ExtractRowValueAfterStep_ (
                                    statement, 1u, id, sqliteProjection == nullopt or projection->Includes (Document::kID), sqliteProjection, nullopt);
                                if (remainingFilter == nullopt or remainingFilter->Matches (vDoc)) {
                                    if (remainingAfterProjection) {
                                        vDoc = remainingAfterProjection->Apply (vDoc); // some attributes need to be projected after filter cuz maybe used in filtering
                                    }
                                    result += vDoc;
                                }
                            }
                            if (rc != SQLITE_DONE) [[unlikely]] {
                                ThrowSQLiteErrorIfNotOK_ (rc, fConnectionRep_->fDB_);
                            }
                        }
                        return result;
                    },
                    fTableName_, false);
            }
            virtual void Update (const IDType& id, const Document::Document& newV, const optional<Set<String>>& onlyTheseFields) override
            {
#if USE_NOISY_TRACE_IN_THIS_MODULE_
                TraceContextBumper ctx{"SQLite::CollectionRep_::Update"};
#endif
                scoped_lock declareContext{fConnectionRep_->fMaybeLock_};
                fConnectionRep_->WrapExecute_ (
                    [&] () {
                        // compact: indenting would make each row several times larger, to store, write and read
                        static const auto kJSONWriter_ = Variant::JSON::Writer{{.fPrettyPrint = false}};
                        if (onlyTheseFields) {
                            /*
                             *  One statement, so no other writer's change can come between reading the document and writing it back
                             *  (and be lost), and a document removed meanwhile is not re-created: json_remove drops each field named
                             *  that newV lacks, json_set writes the others. Each value is bound as the JSON text the whole document's
                             *  write gives it, which json () reads as JSON - so it reads back as it would written whole.
                             */
                            Sequence<VariantValue> parameters; // each value set, as JSON text; then the id
#if qCompilerAndStdLib_CTAD_without_initializer_in_lambda_Buggy
                            StringBuilder<> removedPaths;
                            StringBuilder<> setPathsAndValues;
#else
                            StringBuilder removedPaths;
                            StringBuilder setPathsAndValues;
#endif
                            for (const String& field : *onlyTheseFields) {
                                if (field == Document::kID) {
                                    continue; // never written to the JSON
                                }
                                if (optional<VariantValue> v = newV.Lookup (field)) {
                                    setPathsAndValues << ", "sv << JSONKeyPathLiteral_ (field) << ", json(?)"sv;
                                    parameters += VariantValue{kJSONWriter_.WriteAsString (AsStored (*v))};
                                }
                                else {
                                    removedPaths << ", "sv << JSONKeyPathLiteral_ (field);
                                }
                            }
                            String newJSON = "json"sv;
                            if (not removedPaths.empty ()) {
                                newJSON = "json_remove({}{})"_f(newJSON, removedPaths.str ());
                            }
                            if (not setPathsAndValues.empty ()) {
                                newJSON = "json_set({}{})"_f(newJSON, setPathsAndValues.str ());
                            }
                            parameters += VariantValue{id};
                            MyPreparedStatement_ statement{fConnectionRep_->fDB_, "update {} set json={} where id=?;"_f(fTableNameSQL_, newJSON)};
                            int parameterIndex = 1;
                            for (const VariantValue& p : parameters) {
                                BindParameter_ (fConnectionRep_->fDB_, statement, parameterIndex++, p);
                            }
                            int rc = ::sqlite3_step (statement);
                            if (rc != SQLITE_DONE) {
                                ThrowSQLiteErrorIfNotOK_ (rc, fConnectionRep_->fDB_);
                            }
                            if (::sqlite3_changes (fConnectionRep_->fDB_) == 0) {
                                static const bad_optional_access kNoSuchDocument_; // no document has this id
                                Throw (kNoSuchDocument_);
                            }
                        }
                        else {
                            // the row with this id gets this json - inserted, if there is none: a Replace of an id not in the collection adds it
                            Document::Document d2Update = AsStored (newV);
                            d2Update.RemoveIf (Document::kID); // never write this to the JSON
                            if (fUpsertStatement_ == nullptr) [[unlikely]] {
                                fUpsertStatement_ = MyPreparedStatement_{
                                    fConnectionRep_->fDB_,
                                    "insert into {} (id, json) values(?,?) on conflict (id) do update set json=excluded.json;"_f(fTableNameSQL_)};
                            }
                            Memory::BLOB r = kJSONWriter_.WriteAsBLOB (VariantValue{d2Update}); // UTF-8, bound as TEXT (as in Add)
                            ThrowSQLiteErrorIfNotOK_ (::sqlite3_reset (fUpsertStatement_), fConnectionRep_->fDB_);
                            string idText = id.AsUTF8<string> ();
                            ThrowSQLiteErrorIfNotOK_ (::sqlite3_bind_text (fUpsertStatement_, 1, idText.c_str (),
                                                                           static_cast<int> (idText.length ()), SQLITE_TRANSIENT),
                                                      fConnectionRep_->fDB_);
                            ThrowSQLiteErrorIfNotOK_ (::sqlite3_bind_text (fUpsertStatement_, 2, reinterpret_cast<const char*> (r.data ()),
                                                                           static_cast<int> (r.size ()), SQLITE_TRANSIENT),
                                                      fConnectionRep_->fDB_);
                            int rc = ::sqlite3_step (fUpsertStatement_);
                            if (rc != SQLITE_DONE) {
                                ThrowSQLiteErrorIfNotOK_ (rc, fConnectionRep_->fDB_);
                            }
                        }
                    },
                    fTableName_, true);
            }
            virtual void Remove (const IDType& id) override
            {
#if USE_NOISY_TRACE_IN_THIS_MODULE_
                TraceContextBumper ctx{"SQLite::CollectionRep_::Remove"};
#endif
                scoped_lock declareContext{fConnectionRep_->fMaybeLock_};
                if (fRemoveStatement_ == nullptr) [[unlikely]] {
                    fRemoveStatement_ = MyPreparedStatement_{fConnectionRep_->fDB_, "delete from {} where id=?;"_f(fTableNameSQL_)};
                }
                fConnectionRep_->WrapExecute_ (
                    [&] () {
                        ThrowSQLiteErrorIfNotOK_ (::sqlite3_reset (fRemoveStatement_), fConnectionRep_->fDB_);
                        string idText = id.AsUTF8<string> ();
                        ThrowSQLiteErrorIfNotOK_ (::sqlite3_bind_text (fRemoveStatement_, 1, idText.c_str (),
                                                                       static_cast<int> (idText.length ()), SQLITE_TRANSIENT),
                                                  fConnectionRep_->fDB_);
                        int rc = ::sqlite3_step (fRemoveStatement_);
                        if (rc != SQLITE_DONE) {
                            ThrowSQLiteErrorIfNotOK_ (rc, fConnectionRep_->fDB_);
                        }
                    },
                    fTableName_, true);
            }

            /*
             *  The SQLite name of this collection's index on i's fields: a JSON array of the collection's name and the fields'
             *  - so unique in the database, as SQLite's index names must be, and read back by GetIndexes
             */
            String IndexName_ (const Document::Index& i) const
            {
                Sequence<VariantValue> nameAndFields{VariantValue{fTableName_}};
                for (const String& f : i.fFields) {
                    nameAndFields += VariantValue{f};
                }
                return Variant::JSON::Writer{{.fPrettyPrint = false}}.WriteAsString (VariantValue{nameAndFields});
            }
            virtual void CreateIndex (const Document::Index& i) override
            {
                StringBuilder expressions;
                for (const String& f : i.fFields) {
                    if (not expressions.empty ()) {
                        expressions << ", "sv;
                    }
                    // each field as a filter's SQL compares it: SQLite uses an index on an expression only for that expression
                    expressions << FieldSQL_ (f, fConnectionRep_->fAllowUserDefinedRowID_);
                }
                fConnectionRep_->Exec (
                    "create index if not exists {} on {} ({});"_f(SQLIdentifier_ (IndexName_ (i)), fTableNameSQL_, expressions.str ()));
            }
            virtual void DropIndex (const Document::Index& i) override
            {
                fConnectionRep_->Exec ("drop index if exists {};"_f(SQLIdentifier_ (IndexName_ (i))));
            }
            virtual Sequence<Document::Index> GetIndexes () override
            {
                scoped_lock declareContext{fConnectionRep_->fMaybeLock_};
                return fConnectionRep_->WrapExecute_ (
                    [&] () {
                        MyPreparedStatement_ statement{fConnectionRep_->fDB_, "select name from sqlite_master where type = 'index' and tbl_name = ?;"_k};
                        string tableName = fTableName_.AsUTF8<string> ();
                        ThrowSQLiteErrorIfNotOK_ (
                            ::sqlite3_bind_text (statement, 1, tableName.c_str (), static_cast<int> (tableName.length ()), SQLITE_TRANSIENT),
                            fConnectionRep_->fDB_);
                        Sequence<Document::Index> result;
                        int                       rc;
                        while ((rc = ::sqlite3_step (statement)) == SQLITE_ROW) {
                            // those CreateIndex made, named by IndexName_ - not another's (SQLite's own, for a constraint, say)
                            String                 name = ExtractColumnText_ (statement, 0);
                            Sequence<VariantValue> nameAndFields;
                            if (name.StartsWith ("["sv)) {
                                try {
                                    nameAndFields = Variant::JSON::Reader{}.Read (name).As<Sequence<VariantValue>> ();
                                }
                                catch (...) {
                                    // not a name IndexName_ gave
                                }
                            }
                            if (nameAndFields.size () >= 2 and nameAndFields[0] == VariantValue{fTableName_}) {
#if qCompilerAndStdLib_XXXCLANG16Bug_Crasher_Buggy
                                result += Document::Index{
                                    .fFields = nameAndFields.Skip (1).Map<Sequence<Document::FilterElements::FieldName>> (
                                        [] (const VariantValue& f) { return Document::FilterElements::FieldName (f.As<String> ()); })};
#else
                                result += Document::Index{
                                    .fFields = nameAndFields.Skip (1).Map<Sequence<Document::FilterElements::FieldName>> (
                                        [] (const VariantValue& f) { return Document::FilterElements::FieldName{f.As<String> ()}; })};
#endif
                            }
                        }
                        if (rc != SQLITE_DONE) [[unlikely]] {
                            ThrowSQLiteErrorIfNotOK_ (rc, fConnectionRep_->fDB_);
                        }
                        return result;
                    },
                    fTableName_, false);
            }
        };

        ConnectionRep_ (const Options& options)
            : fOptions_{options}
            , fAllowUserDefinedRowID_{options.fAddAllowsExternallySpecifiedIDs}
        {
            TraceContextBumper ctx{"SQLite::Connection::ConnectionRep_::ConnectionRep_"};

            int flags = 0;
            // https://www.sqlite.org/threadsafe.html explains the thread-safety stuff. Not sure I have it right, but hopefully --LGP 2023-09-13
            switch (options.fThreadingMode) {
                case Options::ThreadingMode::eSingleThread:
                    break;
                case Options::ThreadingMode::eMultiThread:
                    Require (CompiledOptions::kThe.THREADSAFE);
                    Require (::sqlite3_threadsafe ());
                    flags |= SQLITE_OPEN_NOMUTEX;
                    break;
                case Options::ThreadingMode::eSerialized:
                    Require (CompiledOptions::kThe.THREADSAFE);
                    Require (::sqlite3_threadsafe ());
                    flags |= SQLITE_OPEN_FULLMUTEX;
                    break;
            }

            switch (options.fOpenMode) {
                case Options::OpenMode::eImmutable:
                    WeakAssertNotImplemented (); // needs SQLite's URI syntax - so opened as eReadOnly
                    [[fallthrough]];
                case Options::OpenMode::eReadOnly:
                    flags |= SQLITE_OPEN_READONLY;
                    break;
                case Options::OpenMode::eReadWrite:
                case Options::OpenMode::eReadWriteCreate:
                    flags |= SQLITE_OPEN_READWRITE;
                    break;
            }

            string uriArg;
            if constexpr (qStroika_Foundation_Debug_AssertionsChecked) {
                [[maybe_unused]] int n{};
                if (options.fDBPath) {
                    ++n;
                }
                if (options.fTemporaryDB) {
                    ++n;
                }
                if (options.fInMemoryDB) {
                    ++n;
                }
                Require (n == 1); // exactly one of fDBPath, fTemporaryDB, fInMemoryDB must be provided
            }
            // sqlite3_open_v2 takes the name in UTF-8 - not generic_string () / AsNarrowSDKString (), which on Windows give the code page
            if (options.fDBPath) {
                u8string u8Path = options.fDBPath->generic_u8string ();
                uriArg          = string{u8Path.begin (), u8Path.end ()};
                if (uriArg[0] == ':') {
                    uriArg = "./" + uriArg; // SQLite docs warn to do this, to avoid issues with :memory or other extensions
                }
            }
            if (options.fTemporaryDB) {
                uriArg = string{};
                // According to https://sqlite.org/inmemorydb.html, temporary DBs appear to require empty name
                // @todo MAYBE fix to find a way to do named temporary DB? - or adjust API so no string name provided.
                Require (not options.fTemporaryDB->empty ());
            }
            if (options.fInMemoryDB) {
                // Not super clear why SQLITE_OPEN_URI needed, but the example in docs uses URI, and tracing through the SQLite open code
                // it appears to require a URI format, but not really documented as near as I can tell...--LGP 2025-03-31
                //
                //  NOTE -https://www.sqlite.org/sharedcache.html#dontuse says DONT USE SHAREDCACHE but not sure how todo shared memory DB
                //  without it? And it DOES tend to produce a lot of spurious SQLITE_BUSY errors - not sure what todo --LGP 2025-05-06
                //
                flags |= SQLITE_OPEN_MEMORY;
                flags |= SQLITE_OPEN_URI;
                flags |= SQLITE_OPEN_SHAREDCACHE;
                Require (options.fOpenMode == Options::OpenMode::eReadWriteCreate);
                uriArg = options.fInMemoryDB->AsUTF8<string> (); // often empty string
                if (uriArg.empty ()) {
                    uriArg = ":memory";
                }
                else {
                    u8string safeCharURI = IO::Network::UniformResourceIdentification::PCTEncode (u8string{uriArg.begin (), uriArg.end ()}, {});
                    uriArg = "file:" + string{safeCharURI.begin (), safeCharURI.end ()} + "?mode=memory&cache=shared";
                }
                // For now, it appears we ALWAYS create memory DBS when opening (so cannot find a way to open shared) - so always set created flag
            }

            int e;
            if ((e = ::sqlite3_open_v2 (uriArg.c_str (), &fDB_, flags, options.fVFS ? options.fVFS->AsNarrowSDKString ().c_str () : nullptr)) == SQLITE_CANTOPEN) {
                if (options.fOpenMode == Options::OpenMode::eReadWriteCreate) {
                    if (fDB_ != nullptr) {
                        Verify (::sqlite3_close (fDB_) == SQLITE_OK);
                        fDB_ = nullptr;
                    }
                    if ((e = ::sqlite3_open_v2 (uriArg.c_str (), &fDB_, SQLITE_OPEN_CREATE | flags,
                                                options.fVFS ? options.fVFS->AsNarrowSDKString ().c_str () : nullptr)) == SQLITE_OK) {
                        ; // if?
                    }
                }
            }
            if (e != SQLITE_OK) [[unlikely]] {
                [[maybe_unused]] auto&& cleanup = Finally ([this] () noexcept {
                    if (fDB_ != nullptr) {
                        Verify (::sqlite3_close (fDB_) == SQLITE_OK);
                    }
                });
                ThrowSQLiteError_ (e, fDB_);
            }
            SetBusyTimeout (options.fBusyTimeout);
            // a read-only connection keeps the database's journal mode: setting WAL, or leaving it, writes to the database
            if (options.fJournalMode and (options.fOpenMode == Options::OpenMode::eReadWrite or options.fOpenMode == Options::OpenMode::eReadWriteCreate)) {
                SetJournalMode (*options.fJournalMode);
            }
            EnsureNotNull (fDB_);
        }
        ~ConnectionRep_ ()
        {
            AssertNotNull (fDB_);
            Verify (::sqlite3_close (fDB_) == SQLITE_OK);
        }
        virtual shared_ptr<const EngineProperties> GetEngineProperties () const override
        {
            struct MyEngineProperties_ final : EngineProperties {
                virtual String GetEngineName () const override
                {
                    return "SQLite"sv;
                }
            };
            static const shared_ptr<const EngineProperties> kProps_ = Memory::MakeSharedPtr<const MyEngineProperties_> ();
            return kProps_;
        }
        virtual Database::Document::Connection::Options GetOptions () const override
        {
            return fOptions_;
        }
        virtual uintmax_t GetSpaceConsumed () const override
        {
            uintmax_t szTotal{};
            auto      incSize = [&] (const filesystem::path& p) {
                error_code ec{};
                uintmax_t  sz = filesystem::file_size (p, ec);
                if (!ec) {
                    szTotal += sz;
                }
            };
            if (fOptions_.fDBPath) {
                incSize (*fOptions_.fDBPath);
                incSize (filesystem::path{*fOptions_.fDBPath}.concat ("-journal"));
                incSize (filesystem::path{*fOptions_.fDBPath}.concat ("-shm"));
                incSize (filesystem::path{*fOptions_.fDBPath}.concat ("-wal"));
            }
            else {
                WeakAssertNotImplemented ();
            }
            return szTotal;
        }
        virtual Set<String> GetCollections () override
        {
            scoped_lock declareContext{fMaybeLock_};
            // treat named all tables as collections (maybe just count those with two columns id/json?).
            return WrapExecute_ (
                [&] () {
                    Set<String> results;
                    auto        callback = SQLiteCallback_{[&] ([[maybe_unused]] int argc, char** argv, [[maybe_unused]] char** azColName) {
                        Assert (argc == 1);
                        results.Add (String::FromUTF8 (argv[0]));
                        return SQLITE_OK;
                    }};
                    // a callback that threw stopped the exec itself, so its exception is the error - not whatever sqlite3 made of being stopped
                    int execResult = ::sqlite3_exec (fDB_, "SELECT name FROM sqlite_master WHERE type='table';",
                                                     callback.GetStaticFunction (), callback.GetData (), nullptr);
                    callback.ThrowIfCapturedException ();
                    ThrowSQLiteErrorIfNotOK_ (execResult, fDB_);
                    return results;
                },
                nullopt, false);
        }
        virtual Document::Collection::Ptr CreateCollection (const String& name) override
        {
            return WrapExecute_ (
                [&] () {
                    // NOTE - the ID is stored OUTSIDE of the json, and never INSIDE the json object
                    if (fAllowUserDefinedRowID_) {
                        Exec ("create table if not exists {} (id TEXT PRIMARY KEY, json NOT NULL) WITHOUT ROWID;"_f(SQLIdentifier_ (name)));
                    }
                    else {
                        Exec ("create table if not exists {} (id INTEGER PRIMARY KEY, json NOT NULL);"_f(SQLIdentifier_ (name)));
                    }
                    return Document::Collection::Ptr{
                        Memory::MakeSharedPtr<CollectionRep_> (Debug::UncheckedDynamicPointerCast<ConnectionRep_> (shared_from_this ()), name)};
                },
                name, true);
        }
        virtual void DropCollection (const String& name) override
        {
            WrapExecute_ ([&] () { Exec ("drop table {};"_f(SQLIdentifier_ (name))); }, name, true);
        }
        virtual Document::Collection::Ptr GetCollection (const String& name) override
        {
            scoped_lock declareContext{fMaybeLock_};
            Require (GetCollections ().Contains (name));
            return Document::Collection::Ptr{
                Memory::MakeSharedPtr<CollectionRep_> (Debug::UncheckedDynamicPointerCast<ConnectionRep_> (shared_from_this ()), name)};
        }
        virtual Document::Transaction mkTransaction () override
        {
            Connection::Ptr conn = Connection::Ptr{Debug::UncheckedDynamicPointerCast<Connection::IRep> (shared_from_this ())};
            return Database::Document::SQLite::Transaction{conn};
        }
        virtual void Exec (const String& sql) override
        {
            scoped_lock declareContext{fMaybeLock_};
            WrapExecute_ (
                [&] () {
                    int e = ::sqlite3_exec (fDB_, sql.AsUTF8<string> ().c_str (), nullptr, nullptr, nullptr);
                    if (e != SQLITE_OK) [[unlikely]] {
                        ThrowSQLiteErrorIfNotOK_ (e, fDB_);
                    }
                },
                nullopt, true);
        }
        virtual Duration GetBusyTimeout () const override
        {
            scoped_lock   declareContext{fMaybeLock_};
            optional<int> d;
            auto          callback = SQLiteCallback_{[&] ([[maybe_unused]] int argc, char** argv, [[maybe_unused]] char** azColName) {
                Assert (argc == 1);
                Assert (::strcmp (azColName[0], "timeout") == 0);
                int val = ::atoi (argv[0]);
                Assert (val >= 0);
                d = val;
                return SQLITE_OK;
            }};
            int execResult = ::sqlite3_exec (fDB_, "pragma busy_timeout;", callback.GetStaticFunction (), callback.GetData (), nullptr);
            callback.ThrowIfCapturedException ();
            ThrowSQLiteErrorIfNotOK_ (execResult, fDB_);
            Assert (d);
            return Duration{double (*d) / 1000.0};
        }
        virtual void SetBusyTimeout (const Duration& timeout) override
        {
            scoped_lock declareContext{fMaybeLock_};
            ThrowSQLiteErrorIfNotOK_ (::sqlite3_busy_timeout (fDB_, (int)(timeout.As<float> () * 1000)), fDB_);
        }
        virtual JournalModeType GetJournalMode () const override
        {
            scoped_lock      declareContext{fMaybeLock_};
            optional<string> d;
            auto             callback = SQLiteCallback_{[&] ([[maybe_unused]] int argc, char** argv, [[maybe_unused]] char** azColName) {
                Assert (argc == 1);
                Assert (::strcmp (azColName[0], "journal_mode") == 0);
                d = argv[0];
                return SQLITE_OK;
            }};
            int execResult = ::sqlite3_exec (fDB_, "pragma journal_mode;", callback.GetStaticFunction (), callback.GetData (), nullptr);
            callback.ThrowIfCapturedException ();
            ThrowSQLiteErrorIfNotOK_ (execResult, fDB_);
            Assert (d);
            if (d == "delete"sv) {
                return JournalModeType::eDelete;
            }
            if (d == "truncate"sv) {
                return JournalModeType::eTruncate;
            }
            if (d == "persist"sv) {
                return JournalModeType::ePersist;
            }
            if (d == "memory"sv) {
                return JournalModeType::eMemory;
            }
            if (d == "wal"sv) {
                return JournalModeType::eWAL;
            }
            if (d == "wal2"sv) {
                return JournalModeType::eWAL2;
            }
            if (d == "off"sv) {
                return JournalModeType::eOff;
            }
            AssertNotReached ();
            return JournalModeType::eDelete;
        }
        virtual void SetJournalMode (JournalModeType journalMode) override
        {
            scoped_lock declareContext{fMaybeLock_};
            switch (journalMode) {
                case JournalModeType::eDelete:
                    ThrowSQLiteErrorIfNotOK_ (::sqlite3_exec (fDB_, "pragma journal_mode = 'delete';", nullptr, 0, nullptr), fDB_);
                    break;
                case JournalModeType::eTruncate:
                    ThrowSQLiteErrorIfNotOK_ (::sqlite3_exec (fDB_, "pragma journal_mode = 'truncate';", nullptr, 0, nullptr), fDB_);
                    break;
                case JournalModeType::ePersist:
                    ThrowSQLiteErrorIfNotOK_ (::sqlite3_exec (fDB_, "pragma journal_mode = 'persist';", nullptr, 0, nullptr), fDB_);
                    break;
                case JournalModeType::eMemory:
                    ThrowSQLiteErrorIfNotOK_ (::sqlite3_exec (fDB_, "pragma journal_mode = 'memory';", nullptr, 0, nullptr), fDB_);
                    break;
                case JournalModeType::eWAL:
                    ThrowSQLiteErrorIfNotOK_ (::sqlite3_exec (fDB_, "pragma journal_mode = 'wal';", nullptr, 0, nullptr), fDB_);
                    break;
                case JournalModeType::eWAL2:
                    if (GetJournalMode () == JournalModeType::eWAL) {
                        ThrowSQLiteErrorIfNotOK_ (::sqlite3_exec (fDB_, "pragma journal_mode = 'delete';", nullptr, 0, nullptr), fDB_);
                    }
                    ThrowSQLiteErrorIfNotOK_ (::sqlite3_exec (fDB_, "pragma journal_mode = 'wal2';", nullptr, 0, nullptr), fDB_);
                    break;
                case JournalModeType::eOff:
                    ThrowSQLiteErrorIfNotOK_ (::sqlite3_exec (fDB_, "pragma journal_mode = 'off';", nullptr, 0, nullptr), fDB_);
                    break;
            }
        }

        template <typename FUN>
        inline auto WrapExecute_ (FUN&& f, const optional<String>& collectionName, bool write) -> invoke_result_t<FUN>
        {
            return Document::Connection::Private_::WrapLoggingExecuteHelper_ (forward<FUN> (f), this, fOptions_, collectionName, write);
        }
    };
}

/*
 ********************************************************************************
 *********************** SQL::SQLite::Connection::Ptr ***************************
 ********************************************************************************
 */

Document::SQLite::Connection::Ptr::Ptr (const shared_ptr<IRep>& src)
    : inherited{src}
    , busyTimeout{[qStroika_Foundation_Common_Property_ExtraCaptureStuff] ([[maybe_unused]] const auto* property) {
                      const Ptr* thisObj = qStroika_Foundation_Common_Property_OuterObjPtr (property, &Ptr::busyTimeout);
                      RequireNotNull (thisObj->operator->());
                      return thisObj->operator->()->GetBusyTimeout ();
                  },
                  [qStroika_Foundation_Common_Property_ExtraCaptureStuff] ([[maybe_unused]] auto* property, auto timeout) {
                      Ptr* thisObj = qStroika_Foundation_Common_Property_OuterObjPtr (property, &Ptr::busyTimeout);
                      RequireNotNull (thisObj->operator->());
                      thisObj->operator->()->SetBusyTimeout (timeout);
                  }}
    , journalMode{[qStroika_Foundation_Common_Property_ExtraCaptureStuff] ([[maybe_unused]] const auto* property) {
                      const Ptr* thisObj = qStroika_Foundation_Common_Property_OuterObjPtr (property, &Ptr::journalMode);
                      RequireNotNull (thisObj->operator->());
                      return thisObj->operator->()->GetJournalMode ();
                  },
                  [qStroika_Foundation_Common_Property_ExtraCaptureStuff] ([[maybe_unused]] auto* property, auto journalMode) {
                      Ptr* thisObj = qStroika_Foundation_Common_Property_OuterObjPtr (property, &Ptr::journalMode);
                      RequireNotNull (thisObj->operator->());
                      thisObj->operator->()->SetJournalMode (journalMode);
                  }}
{
#if qStroika_Foundation_Debug_AssertExternallySynchronizedChecker_Enabled
    if (src != nullptr) {
        _fAssertExternallySynchronizedChecker.SetAssertExternallySynchronizedCheckerContext (src->fAssertExternallySynchronizedChecker.GetSharedContext ());
    }
#endif
}

/*
 ********************************************************************************
 ************************** SQL::SQLite::Connection *****************************
 ********************************************************************************
 */

auto Document::SQLite::Connection::New (const Options& options) -> Ptr
{
    switch (options.fInternallySynchronizedLetter) {
        case Execution::eInternallySynchronized:
            return Ptr{Memory::MakeSharedPtr<ConnectionRep_<Execution::eInternallySynchronized>> (options)};
        case Execution::eNotKnownInternallySynchronized:
            return Ptr{Memory::MakeSharedPtr<ConnectionRep_<Execution::eNotKnownInternallySynchronized>> (options)};
        default:
            RequireNotReached ();
            return nullptr;
    }
}

/*
 ********************************************************************************
 ******************************* SQLite::Transaction ****************************
 ********************************************************************************
 */

struct Transaction::MyRep_ : public Database::Document::Transaction::IRep {
    MyRep_ (const Connection::Ptr& db, Flag f)
        : fConnectionPtr_{db}
    {
        if (auto rep = dynamic_cast<ConnectionRep_<Execution::eInternallySynchronized>*> (db.operator->())) {
            fConnectionLock_ = unique_lock{rep->fMaybeLock_};
        }
        switch (f) {
            case Flag::eDeferred:
                db->Exec ("BEGIN DEFERRED TRANSACTION;"sv);
                break;
            case Flag::eExclusive:
                db->Exec ("BEGIN EXCLUSIVE TRANSACTION;"sv);
                break;
            case Flag::eImmediate:
                db->Exec ("BEGIN IMMEDIATE TRANSACTION;"sv);
                break;
            default:
                RequireNotReached ();
        }
    }
    virtual void Commit () override
    {
        Require (not fCompleted_);
        // completed only once the COMMIT succeeds: one that fails leaves SQLite's transaction open, to commit again or roll
        // back - as the destructor does
        fConnectionPtr_->Exec ("COMMIT TRANSACTION;"sv);
        fCompleted_      = true;
        fConnectionLock_ = {}; // releases the connection, if held
    }
    virtual void Rollback () override
    {
        Require (not fCompleted_);
        fConnectionPtr_->Exec ("ROLLBACK TRANSACTION;"sv);
        fCompleted_      = true;
        fConnectionLock_ = {}; // releases the connection, if held
    }
    virtual Disposition GetDisposition () const override
    {
        // @todo record more info so we can report finer grained status ; try/catch in rollback/commit and dbgtraces
        return fCompleted_ ? Disposition::eCompleted : Disposition::eNone;
    }
    Connection::Ptr fConnectionPtr_;
    /*
     *  An internally synchronized connection's lock, held from BEGIN to COMMIT or ROLLBACK: SQLite's transaction is the
     *  connection's, so without it another thread's statements in between would become part of this transaction - and be
     *  undone by its rollback. They wait for it to end instead. (Recursive: this thread's own statements take it too.)
     */
    unique_lock<recursive_mutex> fConnectionLock_;
    bool                         fCompleted_{false};
};
Transaction::Transaction (const Connection::Ptr& db, Flag f)
    : inherited{make_unique<MyRep_> (db, f)}
{
}
#endif
