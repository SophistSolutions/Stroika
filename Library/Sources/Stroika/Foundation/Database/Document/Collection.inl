/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#include "Stroika/Foundation/Characters/Format.h"
#include "Stroika/Foundation/Characters/ToString.h"
#include "Stroika/Foundation/Execution/Activity.h"
#include "Stroika/Foundation/Memory/Optional.h"

namespace Stroika::Foundation::Database::Document {

    /*
     ********************************************************************************
     ******************************* Document::Index ********************************
     ********************************************************************************
     */

    inline String Index::ToString () const
    {
        return Characters::ToString (fFields);
    }

}

namespace Stroika::Foundation::Database::Document::Collection {

    /*
     ********************************************************************************
     ************************* Document::Connection::Ptr ****************************
     ********************************************************************************
     */

    inline Ptr::Ptr (const shared_ptr<IRep>& src)
        : inherited{src}
    {
    }
    inline Ptr& Ptr::operator= (const Ptr& src)
    {
        inherited::operator= (src);
        return *this;
    }
    inline Ptr& Ptr::operator= (Ptr&& src) noexcept
    {
        inherited::operator= (src);
        return *this;
    }
    inline auto Ptr::operator== (const Ptr& rhs) const
    {
        return get () == rhs.get ();
    }
    inline bool Ptr::operator== (nullptr_t) const noexcept
    {
        return this->get () == nullptr;
    }
    inline String Ptr::GetName () const
    {
        using namespace Characters;
        return this->get ()->GetName ();
    }
    inline String Ptr::ToString () const
    {
        using namespace Characters;
        return Format ("{}"_f, static_cast<const void*> (this->get ()));
    }
    inline IDType Ptr::Add (const Document& v) const
    {
        return this->get ()->Add (v);
    }
    inline optional<Document> Ptr::Get (const IDType& id, const optional<Projection>& projection) const
    {
        using namespace Characters::Literals;
        auto activity =
            Execution::LazyEvalActivity{[&] () -> String { return "getting document from database collection '{}'"_f(GetName ()); }};
        Execution::DeclareActivity da{&activity};
        return this->get ()->Get (id, projection);
    }
    inline optional<Document> Ptr::Get (const Filter& filter, const optional<Projection>& projection) const
    {
        auto r = this->GetAll (filter, projection);
        if (r.size () > 1) {
            static auto kTooManyResultsException_ = Execution::Exception<runtime_error>{"too many results from DocumentDB Get() call"sv};
            Execution::Throw (kTooManyResultsException_);
        }
        if (r.size () == 0) {
            return nullopt;
        }
        return r[0];
    }
    inline Document Ptr::GetOrThrow (const IDType& id, const optional<Projection>& projection) const
    {
        static const auto kExcept_ = Execution::Exception<runtime_error>{"no such id"sv};
        return Memory::ValueOfOrThrow (Get (id, projection), kExcept_);
    }
    inline Document Ptr::GetOrThrow (const Filter& filter, const optional<Projection>& projection) const
    {
        static const auto kExcept_ = Execution::Exception<runtime_error>{"no such document"sv};
        return Memory::ValueOfOrThrow (Get (filter, projection), kExcept_);
    }
    inline Sequence<Document> Ptr::GetAll (const optional<Filter>& filter, const optional<Projection>& projection) const
    {
        using namespace Characters::Literals;
        auto activity = Execution::LazyEvalActivity{
            [&] () -> String { return "getting all matching documents from database collection '{}'"_f(GetName ()); }};
        Execution::DeclareActivity da{&activity};
        return this->get ()->GetAll (filter, projection);
    }
    inline Sequence<IDType> Ptr::GetAllIDs (const optional<Filter>& filter) const
    {
        return this->GetAll (filter, kOnlyIDs).Map<Sequence<IDType>> ([] (const Document& d) -> IDType {
            static const auto kExcept_ = Execution::Exception<runtime_error>{"no such id"sv};
            return d.LookupChecked (kID, kExcept_).As<String> ();
        });
    }
    inline void Ptr::Replace (const Document& newV) const
    {
        Replace (Memory::ValueOf (newV.Lookup (kID)).As<String> (), newV);
    }
    inline void Ptr::Replace (const IDType& id, const Document& newV) const
    {
        using namespace Characters::Literals;
        auto activity =
            Execution::LazyEvalActivity{[&] () -> String { return "updating document in database collection '{}'"_f(GetName ()); }};
        Execution::DeclareActivity da{&activity};
        this->get ()->Update (id, newV, nullopt);
    }
    inline void Ptr::Update (const Document& newV) const
    {
        Update (Memory::ValueOf (newV.Lookup (kID)).As<String> (), newV, Set<String>{newV.Keys ()});
    }
    inline void Ptr::Update (const Document& newV, const Set<String>& onlyTheseFields) const
    {
        Update (Memory::ValueOf (newV.Lookup (kID)).As<String> (), newV, onlyTheseFields);
    }
    inline void Ptr::Update (const IDType& id, const Document& newV) const
    {
        using namespace Characters::Literals;
        auto activity =
            Execution::LazyEvalActivity{[&] () -> String { return "updating document in database collection '{}'"_f(GetName ()); }};
        Execution::DeclareActivity da{&activity};
        this->get ()->Update (id, newV, Set<String>{newV.Keys ()});
    }
    inline void Ptr::Update (const IDType& id, const Document& newV, const Set<String>& onlyTheseFields) const
    {
        using namespace Characters::Literals;
        auto activity = Execution::LazyEvalActivity{[&] () -> String { return "updating document in database collection {}"_f(GetName ()); }};
        Execution::DeclareActivity da{&activity};
        this->get ()->Update (id, newV, onlyTheseFields);
    }
    inline void Ptr::Remove (const IDType& id) const
    {
        using namespace Characters::Literals;
        auto activity =
            Execution::LazyEvalActivity{[&] () -> String { return "removing document from database collection {}"_f(GetName ()); }};
        Execution::DeclareActivity da{&activity};
        this->get ()->Remove (id);
    }
    inline IDType Ptr::AddOrUpdate (const Document& v) const
    {
        if (auto oid = v.Lookup (kID)) {
            IDType id = oid->As<String> ();
            Replace (id, v); // adds the document if no document has this id - one step on each engine, with no lookup first
            return id;
        }
        return Add (v);
    }
    inline void Ptr::CreateIndex (const Index& i) const
    {
        using namespace Characters::Literals;
        Require (not i.fFields.empty ());
        Require (i.fFields.All ([] (const FilterElements::FieldName& f) { return FilterElements::IsTopLevelFieldName (f); }));
        if (i.fFields == Sequence<FilterElements::FieldName>{kID}) {
            return; // every engine keeps the IDs indexed
        }
        auto activity = Execution::LazyEvalActivity{[&] () -> String { return "creating an index in database collection {}"_f(GetName ()); }};
        Execution::DeclareActivity da{&activity};
        this->get ()->CreateIndex (i);
    }
    inline void Ptr::DropIndex (const Index& i) const
    {
        using namespace Characters::Literals;
        if (i.fFields.empty () or i.fFields == Sequence<FilterElements::FieldName>{kID}) {
            return; // no such index to drop
        }
        auto activity = Execution::LazyEvalActivity{[&] () -> String { return "dropping an index in database collection {}"_f(GetName ()); }};
        Execution::DeclareActivity da{&activity};
        this->get ()->DropIndex (i);
    }
    inline Sequence<Index> Ptr::GetIndexes () const
    {
        return this->get ()->GetIndexes ();
    }

    /*
     ********************************************************************************
     ************************** Document::Collection::IRep **************************
     ********************************************************************************
     */
    inline void IRep::CreateIndex ([[maybe_unused]] const Index& i)
    {
    }
    inline void IRep::DropIndex ([[maybe_unused]] const Index& i)
    {
    }
    inline Sequence<Index> IRep::GetIndexes ()
    {
        return {};
    }

}
