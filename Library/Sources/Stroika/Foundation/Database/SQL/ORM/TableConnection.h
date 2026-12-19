/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#ifndef _Stroika_Foundation_Database_SQL_ORM_TableConnection_h_
#define _Stroika_Foundation_Database_SQL_ORM_TableConnection_h_ 1

#include "Stroika/Foundation/StroikaPreComp.h"

#include "Stroika/Foundation/Common/GUID.h"
#include "Stroika/Foundation/Common/Property.h"
#include "Stroika/Foundation/DataExchange/ObjectVariantMapper.h"
#include "Stroika/Foundation/Database/SQL/Connection.h"
#include "Stroika/Foundation/Database/SQL/ORM/Schema.h"
#include "Stroika/Foundation/Database/SQL/Statement.h"
#include "Stroika/Foundation/Debug/AssertExternallySynchronizedChecker.h"

/**
 *  \file
 *
 *  \note Code-Status:  <a href="Code-Status.md#Alpha">Alpha</a>
 *
 */

namespace Stroika::Foundation::Database::SQL::ORM {

    using namespace Containers;
    using namespace DataExchange;

    /**
     *  \brief Support for TableConnection: its traits
     */
    namespace TableConnectionSupport {

        /**
         */
        template <typename T, typename ID_TYPE = Common::GUID>
        struct DefaultTraits {
            using IDType = ID_TYPE;
            static VariantValue ID2VariantValue (const IDType& id)
            {
                if constexpr (is_convertible_v<IDType, Memory::BLOB> or same_as<IDType, Common::GUID>) {
                    return VariantValue{static_cast<Memory::BLOB> (id)};
                }
                else if constexpr (same_as<IDType, IO::Network::URI>) {
                    return VariantValue{id.template As<Characters::String> ()};
                }
                else if constexpr (is_convertible_v<IDType, Characters::String>) {
                    return VariantValue{static_cast<Characters::String> (id)};
                }
                else {
                    //static_assert (false, "specify your own ID2VariantValue function for this type");
                    AssertNotReached ();
                    return VariantValue{};
                }
            }
        };

    }

    /**
     *  \brief TableConnection<T> wraps a database Connection::Ptr with information to map c++ objects to/from SQL database objects, and provides a series of common, building block queries (CRUD)
     *
     *  Generally, these functions use the (constructor provided) tableSchema to know the layout/shape of the SQL data
     *  and the (constructor provided) ObjectVariantMapper to map arguments and results between c++ T objects and
     *  VariantValue objects.
     * 
     *  Together, this means you can simple Read, Write, Update, etc C++ objects directly from a SQL database,
     *  with all intervening mapping of data handled inside the TableConnection (via the Schema::Table and
     *  ObjectVariantMapper objects provided in the TableConnection::CTOR).
     * 
     *  \note we choose to create/cache the statements in the constructor and re-use them. We COULD
     *        lazy create (which would work better if you use only a small subset of the methods). But then
     *        we would incurr a cost checking each time (locking), so unclear if lazy creation is worth it.
     *
     *  \note   \em Thread-Safety   <a href="Thread-Safety.md#C++-Standard-Thread-Safety-For-Envelope-But-Ambiguous-Thread-Safety-For-Letter">C++-Standard-Thread-Safety-For-Envelope-But-Ambiguous-Thread-Safety-For-Letter/a>
     *          But though each connection can only be accessed from a single thread at a time, the underlying database may be
     *          threadsafe (even if accessed across processes).
     */
    template <typename T, typename TRAITS = TableConnectionSupport::DefaultTraits<T>>
    class TableConnection {
        Stroika_PropertyOwner (TableConnection);

    public:
        /**
         * Optionally passed to TableConnection for the purpose of logging
         */
        enum Operation {
            eStartingRead,
            eCompletedRead,
            eStartingWrite,
            eCompletedWrite,
            eNotifyError
        };

    public:
        /**
         * Optionally passed to TableConnection for the purpose of logging; 
         * note exception_ptr is only provided for eNotifyError, and is typically current_exception () but can be nullptr
         */
        using OpertionCallbackPtr = function<void (Operation op, const TableConnection* tableConn, const Statement* s, const exception_ptr& e)>;

    public:
        TableConnection () = delete;
        TableConnection (const Connection::Ptr& conn, const Schema::Table& tableSchema, const ObjectVariantMapper& objectVariantMapper,
                         const OpertionCallbackPtr& operationCallback = nullptr);
        TableConnection (const TableConnection& src);

    public:
        /**
         */
        Stroika_ReadOnlyProperty (Connection::Ptr, connection, GetConnection_);

    public:
        /**
         */
        Stroika_ReadOnlyProperty (Schema::Table, tableSchema, GetTableSchema_);

    public:
        /**
         */
        Stroika_ReadOnlyProperty (ObjectVariantMapper, objectVariantMapper, GetObjectVariantMapper_);

    public:
        /**
         */
        Stroika_ReadOnlyProperty (OpertionCallbackPtr, operationCallback, GetOperationCallback_);

    public:
        static const OpertionCallbackPtr kDefaultTracingOpertionCallback;

    public:
        /**
         *  Lookup the given object by ID. This does a select * from table where id=id, and maps the various
         *  SQL parameters that come back to a C++ object.
         */
        nonvirtual optional<T> Get (const VariantValue& id);
        nonvirtual optional<T> Get (const typename TRAITS::IDType& id);

    public:
        /**
         *  Get ALL the c++ objects in this table. This does a select * from table, and maps the various
         *  SQL parameters that come back to C++ objects.
         * 
         *  If optional onItemException is provided, each conversion to an object that results
         *  in an exception is passed to onItemException. It can rethrow, or eat the exception as desired.
         *  The function returns optional<T> - so the caller can either return the would-be object
         *  or skip it if the function returns nullopt;
         */
        nonvirtual Sequence<T> GetAll ();
        nonvirtual Sequence<T> GetAll (const function<optional<T> (const Statement::Row& r, const exception_ptr& e)>& onItemException);

    public:
        /**
         *  Convert the argument object to database form, and write it as a new row to the database. The ID is
         *  generally not provided as part of T (though it can be), as you generally supply a default creation rule for
         *  IDs in the Schema::Table.
         */
        nonvirtual void AddNew (const T& v);

    public:
        /**
         *  Equivilent to checking GetByID () to see if present, and either calling AddNew or Update().
         */
        nonvirtual void AddOrUpdate (const T& v);

    public:
        /**
         *  Use the ID field from the argument object to update all the OTHER fields of that object in the database.
         *  The ID field is known because of the Table::Schema, and must be valid (else this will fail).
         */
        nonvirtual void Update (const T& v);

    public:
        /**
         * \brief remove the given record from this table
         * 
         * \alias Remove ()
         * 
         * \note we use the name Delete here cuz that's more standard with SQL, but Delete and Remove are generally synonyms.
         */
        nonvirtual void Delete (const VariantValue& id);
        nonvirtual void Delete (const typename TRAITS::IDType& id);
        nonvirtual void Delete (const T& v);

    private:
        nonvirtual const Connection::Ptr& GetConnection_ () const;
        nonvirtual const Schema::Table&       GetTableSchema_ () const;
        nonvirtual const ObjectVariantMapper& GetObjectVariantMapper_ () const;
        nonvirtual const OpertionCallbackPtr& GetOperationCallback_ () const;

    private:
        Connection::Ptr                     fConnection_;
        shared_ptr<const EngineProperties>  fEngineProperties_;
        Schema::Table                       fTableSchema_;
        ObjectVariantMapper                 fObjectVariantMapper_;
        OpertionCallbackPtr                 fTableOpertionCallback_;
        Statement                           fGetByID_Statement_;
        Statement                           fGetAll_Statement_;
        Statement                           fAddNew_Statement_;
        Statement                           fUpdate_Statement_;
        Statement                           fDeleteByID_Statement_;
        Stroika_ATTRIBUTE_NO_UNIQUE_ADDRESS Debug::AssertExternallySynchronizedChecker fThisAssertExternallySynchronized_;

    private:
        template <typename FUN>
        nonvirtual void DoExecute_ (FUN&& f, Statement& s, bool write);
        nonvirtual void DoExecute_ (Statement& s, bool write);
    };

}

/*
 ********************************************************************************
 ***************************** Implementation Details ***************************
 ********************************************************************************
 */
#include "TableConnection.inl"

#endif /*_Stroika_Foundation_Database_SQL_ORM_TableConnection_h_*/
