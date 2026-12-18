/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#include "Stroika/Foundation/StroikaPreComp.h"

#include <map>
#include <system_error>

#include "Stroika/Foundation/Characters/Format.h"
#include "Stroika/Foundation/Characters/ToString.h"
#include "Stroika/Foundation/Common/GUID.h"
#include "Stroika/Foundation/Debug/Trace.h"
#include "Stroika/Foundation/Execution/Synchronized.h"
#include "Stroika/Foundation/Execution/Thread.h"
#include "Stroika/Foundation/IO/FileSystem/FileInputStream.h"
#include "Stroika/Foundation/IO/FileSystem/FileOutputStream.h"
#include "Stroika/Foundation/IO/FileSystem/ThroughTmpFileWriter.h"
#include "Stroika/Foundation/Memory/BlockAllocated.h"
#include "Stroika/Foundation/Time/Duration.h"

#include "LocalDocumentDB.h"

using namespace Stroika::Foundation;

using namespace Characters;
using namespace Containers;
using namespace Debug;
using namespace DataExchange;
using namespace Database;
using namespace Database::Document::LocalDocumentDB;
using namespace Execution;
using namespace Time;

using Database::Document::EngineProperties;
using Database::Document::Filter;
using Database::Document::IDType;
using Database::Document::Projection;
using Database::Document::Private_::AsStored;

// Set to 1 to turn on aggressive noisy DbgTrace in this module
#define USE_NOISY_TRACE_IN_THIS_MODULE_ 0

using Common::GUID;
using Database::Document::EngineProperties;

namespace {

    template <InternallySynchronized SYNC_STYLE>
    using MyMaybeLock_ =
        conditional_t<SYNC_STYLE == InternallySynchronized::eNotKnownInternallySynchronized, Debug::AssertExternallySynchronizedChecker, recursive_mutex>;
    static_assert (Common::StdCompat::BasicLockable<MyMaybeLock_<InternallySynchronized::eNotKnownInternallySynchronized>>);
    static_assert (Common::StdCompat::BasicLockable<MyMaybeLock_<InternallySynchronized::eInternallySynchronized>>);

    /*
     *  Store collections entirely in RAM.
     *     \note   \em Thread-Safety  depends on InternallySynchronized
     */
    template <InternallySynchronized SYNC_STYLE>
    struct MemoryDatabaseRep_ final : Database::Document::LocalDocumentDB::IRep {

        using CollectionRep_ = Mapping<GUID, Document::Document>;

        const Document::LocalDocumentDB::Options fOptions_;
        // not first: @see qCompilerAndStdLib_NO_UNIQUE_ADDR_REALLYREALLY_Buggy
        Stroika_ATTRIBUTE_NO_UNIQUE_ADDRESS mutable MyMaybeLock_<SYNC_STYLE> fMaybeLock_; // mutable cuz this is what we lock to assure internal sync for const/non-const methods
        // Each collection, by name - in a std::map, not a Mapping: the reference it gives to a stored collection lets a change be
        // made where the collection lives, so nothing clones it, nor takes it out to change and puts it back (@see #1344). Each
        // collection is still a copy-on-write Mapping, so one a caller still holds a copy of (a GetAll's) is cloned on its next change.
        map<String, CollectionRep_> fCollections_;

        // The collection named name - a copy, sharing the stored one (copy-on-write: cheap) - or none, empty
        CollectionRep_ LookupValue_ (const String& name) const
        {
            auto i = fCollections_.find (name);
            return i == fCollections_.end () ? CollectionRep_{} : i->second;
        }

        struct MyCollectionRep_ final : Document::Collection::IRep {
            const shared_ptr<MemoryDatabaseRep_> fConnectionRep_; // save to bump reference count (so lifetime of collection always >= lifetime of documentDB)
            const String fTableName_;

            MyCollectionRep_ (const shared_ptr<MemoryDatabaseRep_>& connectionRep, const String& collectionName)
                : fConnectionRep_{connectionRep}
                , fTableName_{collectionName}
            {
            }
            virtual String GetName () const override
            {
                scoped_lock critSec{fConnectionRep_->fMaybeLock_};
                return fTableName_;
            }
            virtual IDType Add (const Document::Document& v) override
            {
#if USE_NOISY_TRACE_IN_THIS_MODULE_
                TraceContextBumper ctx{"LocalDocumentDB::MemoryDatabaseRep_::MyCollectionRep_::Add"};
#endif
                scoped_lock critSec{fConnectionRep_->fMaybeLock_};
                return fConnectionRep_->WrapExecute_ (
                    [&] () {
                        optional<VariantValue> vID = v.Lookup (Document::kID);
                        Require (not vID.has_value () or fConnectionRep_->fOptions_.fAddAllowsExternallySpecifiedIDs);
                        GUID               id      = vID.has_value () ? GUID{vID->As<String> ()} : GUID::GenerateNew ();
                        Document::Document doc2Add = AsStored (v);
                        if (vID) {
                            doc2Add.Remove (Document::kID); // already in parent KEY so don't store redundantly
                        }
                        fConnectionRep_->fCollections_[fTableName_].Add (id, doc2Add); // in place (made, if missing)
                        return id.ToString ();
                    },
                    fTableName_, true);
            }
            virtual optional<Document::Document> Get (const IDType& id, const optional<Projection>& projection) override
            {
#if USE_NOISY_TRACE_IN_THIS_MODULE_
                TraceContextBumper ctx{"LocalDocumentDB::MemoryDatabaseRep_::MyCollectionRep_::Get"};
#endif
                scoped_lock critSec{fConnectionRep_->fMaybeLock_};
                return fConnectionRep_->WrapExecute_ (
                    [&] () {
                        optional<Document::Document> r = fConnectionRep_->LookupValue_ (fTableName_).Lookup (GUID{id});
                        if (r) {
                            r->Add (Document::kID, id);
                        }
                        if (projection and r) {
                            r = projection->Apply (*r);
                        }
                        return r;
                    },
                    fTableName_, false);
            }
            virtual Sequence<Document::Document> GetAll (const optional<Filter>& filter, const optional<Projection>& projection) override
            {
#if USE_NOISY_TRACE_IN_THIS_MODULE_
                TraceContextBumper ctx{"LocalDocumentDB::MemoryDatabaseRep_::MyCollectionRep_::GetAll", "filter={}, projection={}"_f, filter, projection};
#endif
                scoped_lock critSec{fConnectionRep_->fMaybeLock_};
                return fConnectionRep_->WrapExecute_ (
                    [&] () {
                        return fConnectionRep_->LookupValue_ (fTableName_)
                            .template Map<Sequence<Document::Document>> (
                                [&] (const KeyValuePair<GUID, Document::Document>& kvp) -> optional<Document::Document> {
                                    Document::Document d = kvp.fValue;
                                    d.Add (Document::kID, kvp.fKey.ToString ());
                                    if (filter and not filter->Matches (d)) {
                                        return nullopt; // skip cuz didn't match filter
                                    }
                                    else {
                                        if (projection) {
                                            d = projection->Apply (d);
                                        }
                                        return d;
                                    }
                                });
                    },
                    fTableName_, false);
            }
            virtual void Update (const IDType& id, const Document::Document& newV, const optional<Set<String>>& onlyTheseFields) override
            {
#if USE_NOISY_TRACE_IN_THIS_MODULE_
                TraceContextBumper ctx{"LocalDocumentDB::MemoryDatabaseRep_::MyCollectionRep_::Update"};
#endif
                scoped_lock critSec{fConnectionRep_->fMaybeLock_};
                fConnectionRep_->WrapExecute_ (
                    [&] () {
                        Document::Document uploadDoc = AsStored (newV);
                        if (onlyTheseFields) {
                            uploadDoc.RetainAll (*onlyTheseFields);
                        }
                        static const auto kExcept1_           = Execution::Exception<runtime_error>{"no such table"sv};
                        static const auto kNoSuchIDException_ = Execution::Exception<runtime_error>{"no such id"sv};
                        auto              ci                  = fConnectionRep_->fCollections_.find (fTableName_);
                        if (ci == fConnectionRep_->fCollections_.end ()) {
                            Execution::Throw (kExcept1_);
                        }
                        CollectionRep_&    collection = ci->second; // changed in place
                        Document::Document d2Update   = onlyTheseFields ? collection.LookupChecked (id, kNoSuchIDException_) : uploadDoc;
                        // any fields listed in onlyTheseFields, but not present in newV need to be removed
                        if (onlyTheseFields) {
                            d2Update.AddAll (uploadDoc);
                            Set<String> removeMe = *onlyTheseFields - newV.Keys ();
                            d2Update.RemoveAll (removeMe);
                        }
                        d2Update.RemoveIf (Document::kID);
                        collection.Add (id, d2Update);
                    },
                    fTableName_, true);
            }
            virtual void Remove (const IDType& id) override
            {
#if USE_NOISY_TRACE_IN_THIS_MODULE_
                TraceContextBumper ctx{"LocalDocumentDB::MemoryDatabaseRep_::MyCollectionRep_::Remove"};
#endif
                scoped_lock critSec{fConnectionRep_->fMaybeLock_};
                fConnectionRep_->WrapExecute_ (
                    [&] () {
                        if (auto ci = fConnectionRep_->fCollections_.find (fTableName_); ci != fConnectionRep_->fCollections_.end ()) {
                            ci->second.RemoveIf (id); // in place
                        }
                    },
                    fTableName_, true);
            }
        };

        struct MyTransactionRep_ final : Database::Document::Transaction::IRep {
            virtual void Commit () override
            {
                // nothing todo
            }
            virtual void Rollback () override
            {
                AssertNotImplemented ();
            }
            virtual Disposition GetDisposition () const override
            {
                return Disposition::eCompleted;
            }
        };

        MemoryDatabaseRep_ ()                          = delete;
        MemoryDatabaseRep_ (const MemoryDatabaseRep_&) = delete;
        MemoryDatabaseRep_ ([[maybe_unused]] const Document::LocalDocumentDB::Options& options)
            : fOptions_{options}
        {
            TraceContextBumper ctx{"LocalDocumentDB::MemoryDatabaseRep_::MemoryDatabaseRep_"};
            //Assert (shared_from_this ().get () == this); // only support allocating with make_shared - cannot check here cuz object not yet fully constructed
        }
        virtual shared_ptr<const EngineProperties> GetEngineProperties () const override
        {
            struct MyEngineProperties_ final : EngineProperties {
                virtual String GetEngineName () const override
                {
                    return "LocalDocumentDB.MemoryDB"sv;
                }
            };
            static const shared_ptr<const EngineProperties> kProps_ = Memory::MakeSharedPtr<const MyEngineProperties_> ();
            return kProps_;
        }
        virtual Database::Document::Connection::Options GetOptions () const override
        {
            return fOptions_;
        }
        // A cheap estimate, not an exact count, of the space a value takes: a scalar the size VariantValue holds it in, text or a
        // BLOB its length, and an array or map the sum of its parts (keys too), each part with a few bytes of overhead.
        static uintmax_t EstimateSize_ (const VariantValue& vv)
        {
            switch (vv.GetType ()) {
                case VariantValue::Type::eNull:
                    return 0;
                case VariantValue::Type::eBoolean:
                    return sizeof (bool);
                case VariantValue::Type::eInteger:
                    return sizeof (VariantValue::IntegerType);
                case VariantValue::Type::eUnsignedInteger:
                    return sizeof (VariantValue::UnsignedIntegerType);
                case VariantValue::Type::eFloat:
                    return sizeof (VariantValue::FloatType);
                case VariantValue::Type::eDate:
                    return sizeof (Date);
                case VariantValue::Type::eDateTime:
                    return sizeof (DateTime);
                case VariantValue::Type::eBLOB:
                    return vv.As<Memory::BLOB> ().size ();
                case VariantValue::Type::eString:
                    return vv.As<String> ().size ();
                case VariantValue::Type::eArray: {
                    uintmax_t total{};
                    for (const VariantValue& i : vv.As<Sequence<VariantValue>> ()) {
                        total += EstimateSize_ (i) + 4;
                    }
                    return total;
                }
                case VariantValue::Type::eMap:
                    return EstimateSize_ (vv.As<Mapping<String, VariantValue>> ());
            }
            AssertNotReached ();
            return 0;
        }
        // a map's estimate - or a document's - as above
        static uintmax_t EstimateSize_ (const Mapping<String, VariantValue>& m)
        {
            uintmax_t total{};
            for (const KeyValuePair<String, VariantValue>& i : m) {
                total += i.fKey.size () + 3 + EstimateSize_ (i.fValue) + 4;
            }
            return total;
        }
        virtual uintmax_t GetSpaceConsumed () const override
        {
            scoped_lock declareContext{fMaybeLock_};
            uintmax_t   totalSize{};
            // WAG/Weak but adequate Estimate
            for (const auto& [name, collection] : fCollections_) {
                totalSize += name.size () + 3;
                for (const KeyValuePair<GUID, Document::Document>& di : collection) {
                    totalSize += 20; // for GUID
                    totalSize += EstimateSize_ (di.fValue);
                }
            }
            return totalSize;
        }
        virtual Set<String> GetCollections () override
        {
            scoped_lock declareContext{fMaybeLock_};
            Set<String> result;
            for (const auto& i : fCollections_) {
                result.Add (i.first);
            }
            return result;
        }
        virtual Document::Collection::Ptr CreateCollection (const String& name) override
        {
            scoped_lock declareContext{fMaybeLock_};
            fCollections_.try_emplace (name); // nothing, if there already
            return GetCollection (name);
        }
        virtual void DropCollection (const String& name) override
        {
            scoped_lock declareContext{fMaybeLock_};
            fCollections_.erase (name);
        }
        virtual Document::Collection::Ptr GetCollection (const String& name) override
        {
            scoped_lock declareContext{fMaybeLock_};
            Require (fCollections_.contains (name));
            return Document::Collection::Ptr{
                Memory::MakeSharedPtr<MyCollectionRep_> (Debug::UncheckedDynamicPointerCast<MemoryDatabaseRep_> (shared_from_this ()), name)};
        }
        virtual Document::Transaction mkTransaction () override
        {
            return Document::Transaction{make_unique<MyTransactionRep_> ()};
        }
        virtual void Flush () override
        {
            // nothing todo - all in memory
        }
        template <typename FUN>
        inline auto WrapExecute_ (FUN&& f, const optional<String>& collectionName, bool write) -> invoke_result_t<FUN>
        {
            return Document::Connection::Private_::WrapLoggingExecuteHelper_ (forward<FUN> (f), this, fOptions_, collectionName, write);
        }
    };

    /*
     *  Store collections in json file (leveraging MemoryDatabaseRep_ internally).
     *     \note   \em Thread-Safety   <a href='#Internally-Synchronized-Thread-Safety'>Internally-Synchronized-Thread-Safety</a>
     */
    template <InternallySynchronized SYNC_STYLE>
    struct SingleFileDatabaseRep_ final : Database::Document::LocalDocumentDB::IRep {

        const filesystem::path fExternalFile_;
        shared_ptr<MemoryDatabaseRep_<SYNC_STYLE>> fMemoryDB_; // already internally synrchonized, must be shared_ptr cuz it uses shared_from_this
        const DataExchange::Variant::Reader fReader_;
        const DataExchange::Variant::Writer fWriter_;
        const bool                          fFlushOnEachWrite_;
        bool                                fDirty_{true}; // if true, we have changes that haven't yet been flushed to disk
        const bool                          fReadOnly_{false};
        const OpertionCallbackPtr           fOperationLoggingCallback_{nullptr};
#if qStroika_Platform_Windows
        const optional<Time::DurationSeconds> fRetryOnSharingViolationFor_;
#endif

        struct MyCollectionRep_ final : Document::Collection::IRep {
            const shared_ptr<SingleFileDatabaseRep_>         fDBRep_; // save to bump reference count (lifetime safety), and to force write
            const String                                     fName_;
            shared_ptr<Database::Document::Collection::IRep> fDelegateToInMemoryDB_; // inside memorydb

            MyCollectionRep_ (const shared_ptr<SingleFileDatabaseRep_>& dbRep, const String& name,
                              const shared_ptr<Database::Document::Collection::IRep>& delgateImplTo)
                : fDBRep_{dbRep}
                , fName_{name}
                , fDelegateToInMemoryDB_{delgateImplTo}
            {
            }
            virtual String GetName () const override
            {
                return fName_;
            }
            virtual IDType Add (const Document::Document& v) override
            {
#if USE_NOISY_TRACE_IN_THIS_MODULE_
                TraceContextBumper ctx{"LocalDocumentDB::SingleFileDatabaseRep_::MyCollectionRep_::Add"};
#endif
                scoped_lock critSec{fDBRep_->fMemoryDB_->fMaybeLock_};
                return fDBRep_->WrapExecute_ (
                    [&] () {
                        auto id = fDelegateToInMemoryDB_->Add (v);
                        fDBRep_->DataChangedSoMaybeWrite2Disk ();
                        return id;
                    },
                    fName_, true);
            }
            virtual optional<Document::Document> Get (const IDType& id, const optional<Projection>& projection) override
            {
#if USE_NOISY_TRACE_IN_THIS_MODULE_
                TraceContextBumper ctx{"LocalDocumentDB::SingleFileDatabaseRep_::MyCollectionRep_::Get"};
#endif
                scoped_lock critSec{fDBRep_->fMemoryDB_->fMaybeLock_};
                return fDBRep_->WrapExecute_ ([&] () { return fDelegateToInMemoryDB_->Get (id, projection); }, fName_, false);
            }
            virtual Sequence<Document::Document> GetAll (const optional<Filter>& filter, const optional<Projection>& projection) override
            {
#if USE_NOISY_TRACE_IN_THIS_MODULE_
                TraceContextBumper ctx{"LocalDocumentDB::SingleFileDatabaseRep_::MyCollectionRep_::GetAll", "filter={}, projection={}"_f,
                                       filter, projection};
#endif
                return fDBRep_->WrapExecute_ ([&] () { return fDelegateToInMemoryDB_->GetAll (filter, projection); }, fName_, false);
            }
            virtual void Update (const IDType& id, const Document::Document& newV, const optional<Set<String>>& onlyTheseFields) override
            {
#if USE_NOISY_TRACE_IN_THIS_MODULE_
                TraceContextBumper ctx{"LocalDocumentDB::SingleFileDatabaseRep_::MyCollectionRep_::Update"};
#endif
                scoped_lock critSec{fDBRep_->fMemoryDB_->fMaybeLock_};
                fDBRep_->WrapExecute_ (
                    [&] () {
                        fDelegateToInMemoryDB_->Update (id, newV, onlyTheseFields);
                        fDBRep_->DataChangedSoMaybeWrite2Disk ();
                    },
                    fName_, true);
            }
            virtual void Remove (const IDType& id) override
            {
#if USE_NOISY_TRACE_IN_THIS_MODULE_
                TraceContextBumper ctx{"LocalDocumentDB::SingleFileDatabaseRep_::MyCollectionRep_::Remove"};
#endif
                scoped_lock critSec{fDBRep_->fMemoryDB_->fMaybeLock_};
                fDBRep_->WrapExecute_ (
                    [&] () {
                        fDelegateToInMemoryDB_->Remove (id);
                        fDBRep_->DataChangedSoMaybeWrite2Disk ();
                    },
                    fName_, true);
            }
        };

        struct MyTransactionRep_ final : Database::Document::Transaction::IRep {
            virtual void Commit () override
            {
                // nothing todo
            }
            virtual void Rollback () override
            {
                AssertNotImplemented ();
            }
            virtual Disposition GetDisposition () const override
            {
                return Disposition::eCompleted;
            }
        };

        static Document::LocalDocumentDB::Options stripOptionsForMemDB_ (Document::LocalDocumentDB::Options o)
        {
            o.fOperationLoggingCallback = nullptr;
            return o;
        }

        SingleFileDatabaseRep_ ()                              = delete;
        SingleFileDatabaseRep_ (const SingleFileDatabaseRep_&) = delete;
        SingleFileDatabaseRep_ ([[maybe_unused]] const Document::LocalDocumentDB::Options&   options,
                                const Document::LocalDocumentDB::Options::SingleFileStorage& sfOptions)
            : fExternalFile_{sfOptions.fFile}
            , fMemoryDB_{make_shared<MemoryDatabaseRep_<SYNC_STYLE>> (stripOptionsForMemDB_ (options))}
            , fReader_{get<DataExchange::Variant::Reader> (sfOptions.fSerialization)}
            , fWriter_{get<DataExchange::Variant::Writer> (sfOptions.fSerialization)}
            , fFlushOnEachWrite_{sfOptions.fFlushOnEachWrite}
            , fDirty_{not fFlushOnEachWrite_}
            , fReadOnly_{sfOptions.fReadOnly}
            , fOperationLoggingCallback_{options.fOperationLoggingCallback}
#if qStroika_Platform_Windows
            , fRetryOnSharingViolationFor_{sfOptions.fRetryOnSharingViolationFor}
#endif
        {
            TraceContextBumper ctx{"LocalDocumentDB::SingleFileDatabaseRep_::SingleFileDatabaseRep_"};
            if (not sfOptions.fForceCreateNew) {
                DoReadFromFS ();
            }
        }
        virtual ~SingleFileDatabaseRep_ () override
        {
            if (fDirty_) {
                // a destructor cannot pass a failure on: a caller who must know the changes were written calls Flush () first (@see New)
                try {
                    DoWriteToFS ();
                }
                catch (...) {
                    DbgTrace ("LocalDocumentDB: writing {} as the connection closed failed - its changes are lost: {}"_f, fExternalFile_,
                              current_exception ());
                }
            }
        }
        virtual shared_ptr<const EngineProperties> GetEngineProperties () const override
        {
            struct MyEngineProperties_ final : EngineProperties {
                virtual String GetEngineName () const override
                {
                    return "LocalDocumentDB.SingleFile"sv;
                }
            };
            static const shared_ptr<const EngineProperties> kProps_ = Memory::MakeSharedPtr<const MyEngineProperties_> ();
            return kProps_;
        }
        virtual Database::Document::Connection::Options GetOptions () const override
        {
            scoped_lock                             declareContext{fMemoryDB_->fMaybeLock_};
            Database::Document::Connection::Options o = fMemoryDB_->GetOptions ();
            o.fOperationLoggingCallback               = fOperationLoggingCallback_;
            return o;
        }
        virtual uintmax_t GetSpaceConsumed () const override
        {
            if (fDirty_) {
                IgnoreExceptionsExceptThreadAbortForCall (const_cast<SingleFileDatabaseRep_*> (this)->DoWriteToFS ()); // cannot get size otherwise
            }
            error_code ignoredEC;
            return filesystem::file_size (fExternalFile_, ignoredEC);
        }
        virtual Set<String> GetCollections () override
        {
            return fMemoryDB_->GetCollections ();
        }
        virtual Document::Collection::Ptr CreateCollection (const String& name) override
        {
            scoped_lock declareContext{fMemoryDB_->fMaybeLock_};
            return WrapExecute_ (
                [&] () {
                    fMemoryDB_->CreateCollection (name);
                    DataChangedSoMaybeWrite2Disk ();
                    return GetCollection (name);
                },
                name, true);
        }
        virtual void DropCollection (const String& name) override
        {
            scoped_lock declareContext{fMemoryDB_->fMaybeLock_};
            WrapExecute_ (
                [&] () {
                    fMemoryDB_->DropCollection (name);
                    DataChangedSoMaybeWrite2Disk ();
                },
                name, true);
        }
        virtual Document::Collection::Ptr GetCollection (const String& name) override
        {
            scoped_lock               declareContext{fMemoryDB_->fMaybeLock_};
            Document::Collection::Ptr memDBCollection = fMemoryDB_->GetCollection (name);
            return Document::Collection::Ptr{Memory::MakeSharedPtr<MyCollectionRep_> (
                Debug::UncheckedDynamicPointerCast<SingleFileDatabaseRep_> (shared_from_this ()), name, memDBCollection)};
        }
        virtual Document::Transaction mkTransaction () override
        {
            return Document::Transaction{make_unique<MyTransactionRep_> ()};
        }
        virtual void Flush () override
        {
            DoWriteToFS ();
        }
        void DoReadFromFS ()
        {
            using namespace IO::FileSystem;
#if USE_NOISY_TRACE_IN_THIS_MODULE_
            TraceContextBumper ctx{"LocalDocumentDB::SingleFileDatabaseRep_::DoReadFromFS", "path={}"_f, fExternalFile_};
#endif
            scoped_lock declareContext{fMemoryDB_->fMaybeLock_};
            if (filesystem::exists (fExternalFile_)) {
                fMemoryDB_->fCollections_.clear ();
                for (KeyValuePair<String, VariantValue> collectionAndDocument :
                     fReader_.Read (FileInputStream::New (fExternalFile_)).template As<Mapping<String, VariantValue>> ()) {
                    fMemoryDB_->fCollections_.insert_or_assign (
                        collectionAndDocument.fKey,
                        collectionAndDocument.fValue.As<Mapping<String, VariantValue>> ().template Map<Mapping<GUID, Document::Document>> (
                            [&] (const KeyValuePair<String, VariantValue>& kvp) -> KeyValuePair<GUID, Document::Document> {
                                return {GUID{kvp.fKey}, kvp.fValue.As<Document::Document> ()};
                            }));
                }
            }
        }
        void DataChangedSoMaybeWrite2Disk ()
        {
            if (fFlushOnEachWrite_) {
                DoWriteToFS ();
            }
            else {
                fDirty_ = true;
            }
        }
        void DoWriteToFS ()
        {
#if USE_NOISY_TRACE_IN_THIS_MODULE_
            TraceContextBumper ctx{"LocalDocumentDB::SingleFileDatabaseRep_::DoWriteToFS", "path={}"_f, fExternalFile_};
#endif
            if (not this->fReadOnly_) {
                scoped_lock declareContext{fMemoryDB_->fMaybeLock_};
                using namespace IO::FileSystem;
                ThroughTmpFileWriter                  tmpFile{fExternalFile_};
                IO::FileSystem::FileOutputStream::Ptr outStream = IO::FileSystem::FileOutputStream::New (tmpFile.GetFilePath ());
                Mapping<String, VariantValue>         collectionsAsVV;
                for (const auto& [name, collectionValue] : fMemoryDB_->fCollections_) {
                    Mapping<String, VariantValue> collWithStringKey;
                    for (const KeyValuePair<GUID, Document::Document>& kvp : collectionValue) {
                        collWithStringKey.Add (kvp.fKey.ToString (), VariantValue{kvp.fValue});
                    }
                    collectionsAsVV.Add (name, VariantValue{collWithStringKey});
                }
                this->fWriter_.Write (VariantValue{collectionsAsVV}, outStream);
                outStream.Close (); // close like this so we can throw exception - cannot throw if we count on DTOR
#if qStroika_Platform_Windows
                tmpFile.fRetryOnSharingViolationFor = fRetryOnSharingViolationFor_;
#endif
                tmpFile.Commit (); // any exceptions cause the tmp file to be automatically cleaned up
            }
            fDirty_ = false;
        }
        template <typename FUN>
        inline auto WrapExecute_ (FUN&& f, const optional<String>& collectionName, bool write) -> invoke_result_t<FUN>
        {
            if (fOperationLoggingCallback_) {
                Database::Document::Connection::Options o = fMemoryDB_->GetOptions ();
                o.fOperationLoggingCallback               = fOperationLoggingCallback_;
                return Document::Connection::Private_::WrapLoggingExecuteHelper_ (forward<FUN> (f), this, o, collectionName, write);
            }
            else {
                return f ();
            }
        }
    };

    // Store each collection in a folder under the root folder
    // Mostly intrinsically internally synchronized, but maybe could use locks here. Corner cases?
    // like update, while adds happening. Won't cause CORRUPTION, but unclear what guarantees we want
    // to offer about what completes before what?
    template <InternallySynchronized SYNC_STYLE>
    struct DirectoryFilesystemDatabaseRep_ final : Database::Document::LocalDocumentDB::IRep {
        const Document::LocalDocumentDB::Options fOptions_;
        const filesystem::path                   fRoot_;
        const DataExchange::Variant::Reader      fReader_;
        const DataExchange::Variant::Writer      fWriter_;
#if qStroika_Platform_Windows
        const optional<Time::DurationSeconds> fRetryOnSharingViolationFor_;
#endif

        struct MyCollectionRep_ final : Document::Collection::IRep {
            const shared_ptr<DirectoryFilesystemDatabaseRep_> fDBRep_; // save to bump reference count (lifetime safety)
            const String                                      fName_;
            const filesystem::path                            fCollectionRoot_;

            MyCollectionRep_ (const shared_ptr<DirectoryFilesystemDatabaseRep_>& dbRep, const String& name)
                : fDBRep_{dbRep}
                , fName_{name}
                , fCollectionRoot_{dbRep->GetCollectionFilePath_ (name)}
            {
            }
            virtual String GetName () const override
            {
                return fName_;
            }
            virtual IDType Add (const Document::Document& v) override
            {
#if USE_NOISY_TRACE_IN_THIS_MODULE_
                TraceContextBumper ctx{"LocalDocumentDB::DirectoryFilesystemDatabaseRep_::MyCollectionRep_::Add"};
#endif
                optional<VariantValue> vID = v.Lookup (Document::kID);
                Require (not vID.has_value () or fDBRep_->fOptions_.fAddAllowsExternallySpecifiedIDs);
                GUID id = vID.has_value () ? GUID{vID->As<String> ()} : GUID::GenerateNew ();
                fDBRep_->WrapExecute_ (
                    [&] () {
                        Document::Document doc2Add = AsStored (v);
                        if (vID) {
                            doc2Add.Remove (Document::kID); // already in parent KEY so don't store redundantly
                        }
                        DoWriteToFS_ (id, VariantValue{doc2Add});
                    },
                    fName_, true);
                return id.As<IDType> ();
            }
            virtual optional<Document::Document> Get (const IDType& id, const optional<Projection>& projection) override
            {
#if USE_NOISY_TRACE_IN_THIS_MODULE_
                TraceContextBumper ctx{"LocalDocumentDB::DirectoryFilesystemDatabaseRep_::MyCollectionRep_::Get"};
#endif
                return fDBRep_->WrapExecute_ (
                    [&] () -> optional<Document::Document> {
                        if (auto od = DoReadFromFS_ (GUID{id})) {
                            Document::Document d = *od;
                            d.Add (Document::kID, id);
                            if (projection) {
                                d = projection->Apply (d);
                            }
                            return d;
                        }
                        return nullopt;
                    },
                    fName_, false);
            }
            virtual Sequence<Document::Document> GetAll (const optional<Filter>& filter, const optional<Projection>& projection) override
            {
#if USE_NOISY_TRACE_IN_THIS_MODULE_
                TraceContextBumper ctx{"LocalDocumentDB::DirectoryFilesystemDatabaseRep_::MyCollectionRep_::GetAll",
                                       "filter={}, projection={}"_f, filter, projection};
#endif
                return fDBRep_->WrapExecute_ (
                    [&] () {
                        Sequence<Document::Document> result;
                        for (const auto& entry : filesystem::directory_iterator{fCollectionRoot_}) {
                            if (entry.path ().extension () == ".json"sv) { // Check if the entry is a JSON file
                                Document::Document d =
                                    fDBRep_->fReader_.Read (IO::FileSystem::FileInputStream::New (entry.path ())).template As<Document::Document> ();
                                d.Add (Document::kID, entry.path ().stem ().string ());
                                if (not filter or filter->Matches (d)) {
                                    if (projection) {
                                        d = projection->Apply (d);
                                    }
                                    result += d;
                                }
                            }
                        }
                        return result;
                    },
                    fName_, false);
            }
            virtual void Update (const IDType& id, const Document::Document& newV, const optional<Set<String>>& onlyTheseFields) override
            {
#if USE_NOISY_TRACE_IN_THIS_MODULE_
                TraceContextBumper ctx{"LocalDocumentDB::DirectoryFilesystemDatabaseRep_::MyCollectionRep_::Update",
                                       "id={},newV={}, onlyTheseFields={}"_f, id, newV, onlyTheseFields};
#endif
                fDBRep_->WrapExecute_ (
                    [&] () {
                        Document::Document updatedDoc =
                            onlyTheseFields ? Memory::ValueOfOrThrow (DoReadFromFS_ (id), Execution::Exception<runtime_error>{"no such id"sv})
                                            : AsStored (newV);
                        Document::Document updateWithDoc = AsStored (newV);
                        if (onlyTheseFields) {
                            updateWithDoc.RetainAll (*onlyTheseFields);
                        }
                        updatedDoc.AddAll (updateWithDoc);
                        if (onlyTheseFields) {
                            // any fields listed in onlyTheseFields, but not present in newV need to be removed
                            Set<String> removeMe = *onlyTheseFields - newV.Keys ();
                            updatedDoc.RemoveAll (removeMe);
                        }
                        DoWriteToFS_ (GUID{id}, VariantValue{updatedDoc});
                    },
                    fName_, true);
            }
            virtual void Remove (const IDType& id) override
            {
#if USE_NOISY_TRACE_IN_THIS_MODULE_
                TraceContextBumper ctx{"LocalDocumentDB::DirectoryFilesystemDatabaseRep_::MyCollectionRep_::Remove", "id={}"_f, id};
#endif
                fDBRep_->WrapExecute_ ([&] () { (void)filesystem::remove (GetDocumentFilePath_ (GUID{id})); }, fName_, true);
            }
            filesystem::path GetDocumentFilePath_ (const GUID& id) const
            {
                return fCollectionRoot_ / (id.As<String> () + ".json"sv).As<filesystem::path> ();
            }
            optional<Document::Document> DoReadFromFS_ (const GUID& id)
            {
                using namespace IO::FileSystem;
                filesystem::path docFilePath = GetDocumentFilePath_ (id);
#if USE_NOISY_TRACE_IN_THIS_MODULE_
                TraceContextBumper ctx{"LocalDocumentDB::DirectoryFilesystemDatabaseRep_::DoReadFromFS", "path={}"_f, docFilePath};
#endif
                if (filesystem::exists (docFilePath)) {
                    return fDBRep_->fReader_.Read (FileInputStream::New (docFilePath)).template As<Document::Document> ();
                }
                return nullopt;
            }
            void DoWriteToFS_ (const GUID& id, const VariantValue& vv)
            {
                filesystem::path docFilePath = GetDocumentFilePath_ (id);
#if USE_NOISY_TRACE_IN_THIS_MODULE_
                TraceContextBumper ctx{"LocalDocumentDB::DirectoryFilesystemDatabaseRep_::DoWriteToFS", "path={}"_f, docFilePath};
#endif
                using namespace IO::FileSystem;
                ThroughTmpFileWriter                  tmpFile{docFilePath};
                IO::FileSystem::FileOutputStream::Ptr outStream = IO::FileSystem::FileOutputStream::New (tmpFile.GetFilePath ());
                fDBRep_->fWriter_.Write (vv, outStream);
                outStream.Close (); // close like this so we can throw exception - cannot throw if we count on DTOR
#if qStroika_Platform_Windows
                tmpFile.fRetryOnSharingViolationFor = fDBRep_->fRetryOnSharingViolationFor_;
#endif
                tmpFile.Commit (); // any exceptions cause the tmp file to be automatically cleaned up
            }
        };

        struct MyTransactionRep_ final : Database::Document::Transaction::IRep {
            virtual void Commit () override
            {
                // nothing todo
            }
            virtual void Rollback () override
            {
                AssertNotImplemented ();
            }
            virtual Disposition GetDisposition () const override
            {
                return Disposition::eCompleted;
            }
        };

        filesystem::path GetCollectionFilePath_ (const String& collectionName) const
        {
            // @todo - in future - consider mapping name to URL-safe name
            // @todo use PCTEncode2String
            return fRoot_ / (collectionName.As<filesystem::path> ());
        }

        DirectoryFilesystemDatabaseRep_ ()                                       = delete;
        DirectoryFilesystemDatabaseRep_ (const DirectoryFilesystemDatabaseRep_&) = delete;
        DirectoryFilesystemDatabaseRep_ (const Document::LocalDocumentDB::Options&                       options,
                                         const Document::LocalDocumentDB::Options::DirectoryFileStorage& dfOptions)
            : fOptions_{options}
            , fRoot_{dfOptions.fRoot}
            , fReader_{get<DataExchange::Variant::Reader> (dfOptions.fSerialization)}
            , fWriter_{get<DataExchange::Variant::Writer> (dfOptions.fSerialization)}
#if qStroika_Platform_Windows
            , fRetryOnSharingViolationFor_{dfOptions.fRetryOnSharingViolationFor}
#endif
        {
            TraceContextBumper ctx{"LocalDocumentDB::DirectoryFilesystemDatabaseRep_::DirectoryFilesystemDatabaseRep_"};
            filesystem::create_directories (fRoot_);
            if (dfOptions.fForceCreateNew) {
                for (const auto& entry : filesystem::directory_iterator{fRoot_}) {
                    filesystem::remove_all (entry.path ());
                }
            }
        }
        virtual shared_ptr<const EngineProperties> GetEngineProperties () const override
        {
            struct MyEngineProperties_ final : EngineProperties {
                virtual String GetEngineName () const override
                {
                    return "LocalDocumentDB.Folder"sv;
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
            uintmax_t totalSize{};
            try {
                for (const auto& entry : filesystem::recursive_directory_iterator (fRoot_, filesystem::directory_options::skip_permission_denied)) {
                    // Check if the current entry is a regular file before getting its size
                    if (filesystem::is_regular_file (entry.status ())) {
                        // file_size() throws an exception or returns (uintmax_t)-1 on error
                        std::uintmax_t file_size = entry.file_size ();
                        totalSize += file_size;
                    }
                }
            }
            catch (const filesystem::filesystem_error& e) {
                DbgTrace ("suppressing error in GetSpaceConsumed () = returning zero: {}"_f, e);
                return 0;
            }
            return totalSize;
        }
        virtual Set<String> GetCollections () override
        {
            Set<String> result;
            for (const auto& entry : filesystem::directory_iterator{fRoot_}) {
                if (filesystem::is_directory (entry.path ())) { // Check if the entry is a directory
                    result += String{entry.path ().filename ()};
                }
            }
            return result;
        }
        virtual Document::Collection::Ptr CreateCollection (const String& name) override
        {
            return WrapExecute_ (
                [&] () {
                    filesystem::create_directories (GetCollectionFilePath_ (name));
                    return Document::Collection::Ptr{Memory::MakeSharedPtr<MyCollectionRep_> (
                        Debug::UncheckedDynamicPointerCast<DirectoryFilesystemDatabaseRep_> (shared_from_this ()), name)};
                },
                name, true);
        }
        virtual void DropCollection (const String& name) override
        {
            WrapExecute_ ([&] () { filesystem::remove_all (GetCollectionFilePath_ (name)); }, name, true);
        }
        virtual Document::Collection::Ptr GetCollection (const String& name) override
        {
            Require (GetCollections ().Contains (name));
            return Document::Collection::Ptr{Memory::MakeSharedPtr<MyCollectionRep_> (
                Debug::UncheckedDynamicPointerCast<DirectoryFilesystemDatabaseRep_> (shared_from_this ()), name)};
        }
        virtual Document::Transaction mkTransaction () override
        {
            return Document::Transaction{make_unique<MyTransactionRep_> ()};
        }
        virtual void Flush () override
        {
            // nothing todo - already flushed to FS on each operation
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
 *********************** SQL::LocalDocumentDB::New ******************************
 ********************************************************************************
 */

auto Document::LocalDocumentDB::New (const Options& options) -> Ptr
{
    switch (options.fInternallySynchronizedLetter) {
        case eInternallySynchronized:
            if (get_if<Options::MemoryStorage> (&options.fStorage)) {
                return Ptr{Memory::MakeSharedPtr<MemoryDatabaseRep_<eInternallySynchronized>> (options)};
            }
            else if (auto fop = get_if<Options::SingleFileStorage> (&options.fStorage)) {
                return Ptr{Memory::MakeSharedPtr<SingleFileDatabaseRep_<eInternallySynchronized>> (options, *fop)};
            }
            else if (auto dop = get_if<Options::DirectoryFileStorage> (&options.fStorage)) {
                return Ptr{Memory::MakeSharedPtr<DirectoryFilesystemDatabaseRep_<eInternallySynchronized>> (options, *dop)};
            }
            RequireNotReached ();
            return nullptr;
        case eNotKnownInternallySynchronized:
            if (get_if<Options::MemoryStorage> (&options.fStorage)) {
                return Ptr{Memory::MakeSharedPtr<MemoryDatabaseRep_<Execution::eNotKnownInternallySynchronized>> (options)};
            }
            else if (auto fop = get_if<Options::SingleFileStorage> (&options.fStorage)) {
                return Ptr{Memory::MakeSharedPtr<SingleFileDatabaseRep_<eNotKnownInternallySynchronized>> (options, *fop)};
            }
            else if (auto dop = get_if<Options::DirectoryFileStorage> (&options.fStorage)) {
                return Ptr{Memory::MakeSharedPtr<DirectoryFilesystemDatabaseRep_<eNotKnownInternallySynchronized>> (options, *dop)};
            }
            RequireNotReached ();
            return nullptr;
        default:
            RequireNotReached ();
            return nullptr;
    }

    AssertNotImplemented ();
    return nullptr;
}
