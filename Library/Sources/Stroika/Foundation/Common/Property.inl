/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#include "Stroika/Foundation/Debug/Assertions.h"

/*
 ********************************************************************************
 *********************** Stroika_Property's private macros **********************
 ********************************************************************************
 */

// Property.h's public macros expand to these. They are defined after those macros, which is fine: a macro's body is
// expanded only where the macro is used, by which time the whole header has been read.

// a property's OWNER: with C++26 reflection the class its NAME_Property_ is declared in, else what Stroika_PropertyOwner names
#if defined(__cpp_impl_reflection) and __cpp_impl_reflection >= 202506L
#define Stroika_Private_PropertyOwnerType_(NAME) [:std::meta::parent_of (^^NAME##_Property_):]
#else
#define Stroika_Private_PropertyOwnerType_(NAME) Stroika_Private_PropertyOwner_
#endif

// OWNER's member functions GETTER and SETTER, as the lambdas Stroika_Property_WithLambdas takes. The setter's return type names
// its call, so a v no SETTER overload takes makes NAME = v not compile, rather than fail inside the lambda
#define Stroika_Private_PropertyCallGetter_(GETTER) [] (const auto& owner) -> decltype (auto) { return owner.GETTER (); }
#define Stroika_Private_PropertyCallSetter_(SETTER)                                                                                        \
    [] (auto& owner, auto&& v) -> decltype (owner.SETTER (std::forward<decltype (v)> (v))) {                                               \
        return owner.SETTER (std::forward<decltype (v)> (v));                                                                              \
    }

// reading a property: NAME () and the conversion to T return kGetter_ (owner)
#define Stroika_Private_PropertyRead_(T)                                                                                                   \
    using value_type = T;                                                                                                                  \
    value_type operator() () const                                                                                                         \
    {                                                                                                                                      \
        static_assert (std::is_same_v<std::remove_cvref_t<decltype (kGetter_ (Owner_ ()))>, std::remove_cvref_t<value_type>>,              \
                       "Stroika_Property: GETTER returns other than T");                                                                   \
        return kGetter_ (Owner_ ());                                                                                                       \
    }                                                                                                                                      \
    operator value_type () const                                                                                                           \
    {                                                                                                                                      \
        return kGetter_ (Owner_ ());                                                                                                       \
    }

// writing a property: NAME = v and NAME (v) call kSetter_ (owner, v), for any v it takes
#define Stroika_Private_PropertyWrite_(NAME)                                                                                               \
    /* O, OWNER as a template parameter, so the setter's call is checked once OWNER is complete (clang checks at once) */                  \
    template <typename VALUE, typename O = OwnerType_>                                                                                     \
        requires (not std::is_same_v<std::remove_cvref_t<VALUE>, NAME##_Property_> and                                                     \
                  requires (O& o, VALUE&& v) { kSetter_ (o, std::forward<VALUE> (v)); })                                                   \
    NAME##_Property_& operator= (VALUE&& v)                                                                                                \
    {                                                                                                                                      \
        kSetter_ (Owner_ (), std::forward<VALUE> (v));                                                                                     \
        return *this;                                                                                                                      \
    }                                                                                                                                      \
    template <typename VALUE, typename O = OwnerType_>                                                                                     \
        requires (requires (O& o, VALUE&& v) { kSetter_ (o, std::forward<VALUE> (v)); })                                                   \
    void operator() (VALUE&& v)                                                                                                            \
    {                                                                                                                                      \
        kSetter_ (Owner_ (), std::forward<VALUE> (v));                                                                                     \
    }

// every property's class's own: only OWNER makes, copies and assigns one, and Owner_ () finds it
#define Stroika_Private_PropertyCommon_(NAME)                                                                                              \
private:                                                                                                                                   \
    /* only OWNER makes, copies and assigns one - its copy or assignment copies nothing: the value lives in OWNER */                       \
    friend OwnerType_;                                                                                                                     \
    NAME##_Property_ ()                        = default;                                                                                  \
    NAME##_Property_ (const NAME##_Property_&) = default;                                                                                  \
    NAME##_Property_ (NAME##_Property_&&)      = default;                                                                                  \
    NAME##_Property_& operator= (const NAME##_Property_&)                                                                                  \
    {                                                                                                                                      \
        return *this;                                                                                                                      \
    }                                                                                                                                      \
    NAME##_Property_& operator= (NAME##_Property_&&)                                                                                       \
    {                                                                                                                                      \
        return *this;                                                                                                                      \
    }                                                                                                                                      \
    OwnerType_& Owner_ ()                                                                                                                  \
    {                                                                                                                                      \
        return *Stroika::Foundation::Memory::GetObjectOwningField (this, &OwnerType_::NAME);                                               \
    }                                                                                                                                      \
    const OwnerType_& Owner_ () const                                                                                                      \
    {                                                                                                                                      \
        return *Stroika::Foundation::Memory::GetObjectOwningField (this, &OwnerType_::NAME);                                               \
    }

// reading a static property: NAME () and the conversion to T return OWNER's static GETTER ()
#define Stroika_Private_StaticPropertyRead_(T, GETTER)                                                                                     \
    using value_type = T;                                                                                                                  \
    value_type operator() () const                                                                                                         \
    {                                                                                                                                      \
        static_assert (std::is_same_v<std::remove_cvref_t<decltype (GETTER ())>, std::remove_cvref_t<value_type>>,                         \
                       "Stroika_StaticProperty: GETTER returns other than T");                                                             \
        return GETTER ();                                                                                                                  \
    }                                                                                                                                      \
    operator value_type () const                                                                                                           \
    {                                                                                                                                      \
        return GETTER ();                                                                                                                  \
    }

// writing a static property: NAME = v and NAME (v) call OWNER's static SETTER (v). They take a T, where an instance property's take any
// v a SETTER overload takes: that check names SETTER through OWNER's type, which a static property does not know
#define Stroika_Private_StaticPropertyWrite_(NAME, SETTER)                                                                                 \
    const NAME##_Property_& operator= (const value_type& v) const                                                                          \
    {                                                                                                                                      \
        SETTER (v);                                                                                                                        \
        return *this;                                                                                                                      \
    }                                                                                                                                      \
    void operator() (const value_type& v) const                                                                                            \
    {                                                                                                                                      \
        SETTER (v);                                                                                                                        \
    }

/// <summary>
//////////////////////////// DEPRECATED BELOW.../////////////////////////////
/// </summary>

/*
 *  DEPRECATED since Stroika v3.0d26, with the Common::Property family below - use Stroika_Property. A macro cannot be marked
 *  [[deprecated]], so these just remain, until removed.
 */
#ifndef qStroika_Foundation_Common_Property_EmbedThisInProperties
#if qCompilerAndStdLib_function_dependency_too_complex_Buggy
#define qStroika_Foundation_Common_Property_EmbedThisInProperties 1
#else
#define qStroika_Foundation_Common_Property_EmbedThisInProperties 0
#endif
#endif

#if qStroika_Foundation_Common_Property_EmbedThisInProperties
#define qStroika_Foundation_Common_Property_ExtraCaptureStuff this
#define qStroika_Foundation_Common_Property_OuterObjPtr(property, propertyPtrToMember) this
#else
#define qStroika_Foundation_Common_Property_ExtraCaptureStuff
#define qStroika_Foundation_Common_Property_OuterObjPtr(property, propertyPtrToMember)                                                     \
    Memory::GetObjectOwningField (property, propertyPtrToMember)
#endif

namespace Stroika::Foundation::Common {

    DISABLE_COMPILER_MSC_WARNING_START (4996);
    DISABLE_COMPILER_GCC_WARNING_START ("GCC diagnostic ignored \"-Wdeprecated-declarations\"");
    DISABLE_COMPILER_CLANG_WARNING_START ("clang diagnostic ignored \"-Wdeprecated-declarations\"");

    struct [[deprecated ("Since Stroika v3.0d26 use Stroika_Property")]] PropertyCommon {
        template <typename TT>
        static constexpr bool kIsMutableType = not is_const_v<remove_reference_t<TT>> and is_reference_v<TT>;

        enum class PropertyChangedEventResultType {
            eSilentlyCutOffProcessing,
            eContinueProcessing,
        };
    };

    template <typename T>
    concept IPropertyMutatable = PropertyCommon::kIsMutableType<T>;

    template <typename T>
    class [[deprecated ("Since Stroika v3.0d26 use Stroika_ReadOnlyProperty - or, for a static one, Stroika_StaticReadOnlyProperty")]]
    ReadOnlyProperty {
    public:
        using value_type = T;

    public:
        ReadOnlyProperty ()                        = delete;
        ReadOnlyProperty (const ReadOnlyProperty&) = delete;
        ReadOnlyProperty (ReadOnlyProperty&&)      = delete;
        template <qCompilerAndStdLib_RequiresNotMatchXXXDefined_1_BWA (invocable<const ReadOnlyProperty<T>*>) G>
        constexpr ReadOnlyProperty (G getter)
            qCompilerAndStdLib_RequiresNotMatchXXXDefined_2_BWA (requires (convertible_to<invoke_result_t<G, const ReadOnlyProperty<T>*>, T>));

    public:
        nonvirtual ReadOnlyProperty& operator= (const ReadOnlyProperty&)  = delete;
        nonvirtual ReadOnlyProperty& operator= (const ReadOnlyProperty&&) = delete;

    public:
        nonvirtual T Get () const
            requires (not IPropertyMutatable<T>);
        nonvirtual T Get ()
            requires (IPropertyMutatable<T>);

    public:
        nonvirtual operator const T () const
            requires (not IPropertyMutatable<T>);
        nonvirtual operator T ()
            requires (IPropertyMutatable<T>);

    public:
        nonvirtual const T operator() () const
            requires (not IPropertyMutatable<T>);
        nonvirtual T operator() ()
            requires (IPropertyMutatable<T>);

    private:
        const function<T (const ReadOnlyProperty*)> fGetter_;
    };

    template <typename T>
    class [[deprecated ("Since Stroika v3.0d26 use Stroika_Property")]] WriteOnlyProperty {
    public:
        using value_type = T;

    public:
        WriteOnlyProperty ()                         = delete;
        WriteOnlyProperty (const WriteOnlyProperty&) = delete;
        WriteOnlyProperty (WriteOnlyProperty&&)      = delete;

        template <qCompilerAndStdLib_RequiresNotMatchXXXDefined_1_BWA (invocable<WriteOnlyProperty<T>*, T>) S>
        constexpr WriteOnlyProperty (S setter);

    public:
        nonvirtual WriteOnlyProperty& operator= (ArgByValueType<T> value);
        nonvirtual WriteOnlyProperty& operator= (const WriteOnlyProperty&)  = delete;
        nonvirtual WriteOnlyProperty& operator= (const WriteOnlyProperty&&) = delete;

    public:
        nonvirtual void Set (ArgByValueType<T> value);

    public:
        nonvirtual void operator() (ArgByValueType<T> value);

    private:
        const function<void (WriteOnlyProperty*, ArgByValueType<T>)> fSetter_;
    };

    template <typename T>
    class [[deprecated ("Since Stroika v3.0d26 use Stroika_Property - or, for a static one, Stroika_StaticProperty")]] Property
        : public ReadOnlyProperty<T>,
          public WriteOnlyProperty<remove_cvref_t<T>> {
    public:
        using base_value_type    = T;
        using decayed_value_type = remove_cvref_t<T>;

    public:
        Property ()                = delete;
        Property (const Property&) = delete;
        Property (Property&&)      = delete;
        template <invocable<const ReadOnlyProperty<T>*> G, invocable<WriteOnlyProperty<remove_cvref_t<T>>*, remove_cvref_t<T>> S>
        Property (G getter, S setter)
            requires (convertible_to<invoke_result_t<G, const ReadOnlyProperty<T>*>, T>);

    public:
        nonvirtual Property& operator= (ArgByValueType<decayed_value_type> value);
        nonvirtual Property& operator= (const Property& value);
        nonvirtual Property& operator= (const Property&&) = delete;

    public:
        template <typename TT>
        nonvirtual bool operator== (const TT& rhs) const;

    public:
        using ReadOnlyProperty<T>::operator();
        using ReadOnlyProperty<T>::Get;

    public:
        using WriteOnlyProperty<decayed_value_type>::Set;
        using WriteOnlyProperty<decayed_value_type>::operator();
    };

    template <typename T>
    class [[deprecated ("Since Stroika v3.0d26 use Stroika_Property: its SETTER can do what a PropertyChangedEventHandler did")]]
    ExtendableProperty : public Property<T> {
    public:
        using typename Property<T>::decayed_value_type;
        using typename Property<T>::base_value_type;

    public:
        ExtendableProperty ()                          = delete;
        ExtendableProperty (const ExtendableProperty&) = delete;
        ExtendableProperty (ExtendableProperty&&)      = delete;
        template <qCompilerAndStdLib_RequiresNotMatchXXXDefined_1_BWA (invocable<const ExtendableProperty<T>*>) G,
                  qCompilerAndStdLib_RequiresNotMatchXXXDefined_1_BWA (invocable<ExtendableProperty<T>*, remove_cvref_t<T>>) S>
        ExtendableProperty (G getter, S setter)
            qCompilerAndStdLib_RequiresNotMatchXXXDefined_2_BWA (requires (convertible_to<invoke_result_t<G, const ExtendableProperty<T>*>, T>));

    public:
        nonvirtual ExtendableProperty& operator= (ArgByValueType<T> value);
        nonvirtual ExtendableProperty& operator= (const ExtendableProperty& value);
        nonvirtual ExtendableProperty& operator= (const ExtendableProperty&&) = delete;

    public:
        struct PropertyChangedEvent {
            decayed_value_type fPreviousValue;
            decayed_value_type fNewValue;
        };

    public:
        using PropertyChangedEventHandler = function<PropertyCommon::PropertyChangedEventResultType (const PropertyChangedEvent&)>;

    public:
        using PropertyReadEventHandlerArgAndReturnValue_ = conditional_t<is_reference_v<base_value_type>, decayed_value_type*, base_value_type>;

    public:
        using PropertyReadEventHandler = function<PropertyReadEventHandlerArgAndReturnValue_ (const PropertyReadEventHandlerArgAndReturnValue_&)>;

    public:
        ReadOnlyProperty<const std::forward_list<PropertyReadEventHandler>&> propertyReadHandlers;
        Property<forward_list<PropertyReadEventHandler>&>                    rwPropertyReadHandlers;

    public:
        ReadOnlyProperty<const std::forward_list<PropertyChangedEventHandler>&> propertyChangedHandlers;
        Property<forward_list<PropertyChangedEventHandler>&>                    rwPropertyChangedHandlers;

    private:
        forward_list<PropertyReadEventHandler>    fPropertyReadHandlers_;
        forward_list<PropertyChangedEventHandler> fPropertyChangedHandlers_;
    };

    /*
     ********************************************************************************
     ****************************** ReadOnlyProperty<T> *****************************
     ********************************************************************************
     */

    template <typename T>
    template <qCompilerAndStdLib_RequiresNotMatchXXXDefined_1_BWA (invocable<const ReadOnlyProperty<T>*>) G>
    constexpr ReadOnlyProperty<T>::ReadOnlyProperty (G getter)
        qCompilerAndStdLib_RequiresNotMatchXXXDefined_2_BWA (requires (convertible_to<invoke_result_t<G, const ReadOnlyProperty<T>*>, T>))
        : fGetter_ (getter) // no uniform initialization because this may involve conversions
    {
    }
    template <typename T>
    inline T ReadOnlyProperty<T>::Get () const
        requires (not IPropertyMutatable<T>)
    {
        return fGetter_ (this);
    }
    template <typename T>
    inline T ReadOnlyProperty<T>::Get ()
        requires (IPropertyMutatable<T>)
    {
        return fGetter_ (this);
    }
    template <typename T>
    inline ReadOnlyProperty<T>::operator const T () const
        requires (not IPropertyMutatable<T>)
    {
        return Get ();
    }
    template <typename T>
    inline ReadOnlyProperty<T>::operator T ()
        requires (IPropertyMutatable<T>)
    {
        return Get ();
    }
    template <typename T>
    inline const T ReadOnlyProperty<T>::operator() () const
        requires (not IPropertyMutatable<T>)
    {
        return Get ();
    }
    template <typename T>
    inline T ReadOnlyProperty<T>::operator() ()
        requires (IPropertyMutatable<T>)
    {
        return Get ();
    }

    /*
     ********************************************************************************
     ****************************** WriteOnlyProperty<T> ****************************
     ********************************************************************************
     */

    template <typename T>
    template <qCompilerAndStdLib_RequiresNotMatchXXXDefined_1_BWA (invocable<WriteOnlyProperty<T>*, T>) S>
    constexpr WriteOnlyProperty<T>::WriteOnlyProperty (S setter)
        : fSetter_ (setter) // no uniform initialization because this may involve conversions
    {
    }
    template <typename T>
    inline void WriteOnlyProperty<T>::Set (ArgByValueType<T> value)
    {
        fSetter_ (this, value);
    }
    template <typename T>
    inline void WriteOnlyProperty<T>::operator() (ArgByValueType<T> value)
    {
        Set (value);
    }
    template <typename T>
    inline auto WriteOnlyProperty<T>::operator= (ArgByValueType<T> value) -> WriteOnlyProperty&
    {
        Set (value);
        return *this;
    }

    /*
     ********************************************************************************
     ******************************** Property<T> ***********************************
     ********************************************************************************
     */

    template <typename T>
    template <invocable<const ReadOnlyProperty<T>*> G, invocable<WriteOnlyProperty<remove_cvref_t<T>>*, remove_cvref_t<T>> S>
    inline Property<T>::Property (G getter, S setter)
        requires (convertible_to<invoke_result_t<G, const ReadOnlyProperty<T>*>, T>)
        : ReadOnlyProperty<T>{getter}
        , WriteOnlyProperty<decayed_value_type>{setter}
    {
    }
    template <typename T>
    inline auto Property<T>::operator= (ArgByValueType<decayed_value_type> value) -> Property&
    {
        WriteOnlyProperty<decayed_value_type>::operator= (value);
        return *this;
    }
    template <typename T>
    inline auto Property<T>::operator= (const Property& value) -> Property&
    {
        Set (value.Get ());
        return *this;
    }
    template <typename T>
    template <typename TT>
    inline bool Property<T>::operator== (const TT& rhs) const
    {
        return Get () == static_cast<T> (rhs);
    }

    /*
     ********************************************************************************
     ************************** ExtendableProperty<T> *******************************
     ********************************************************************************
     */

    template <typename T>
    template <qCompilerAndStdLib_RequiresNotMatchXXXDefined_1_BWA (invocable<const ExtendableProperty<T>*>) G,
              qCompilerAndStdLib_RequiresNotMatchXXXDefined_1_BWA (invocable<ExtendableProperty<T>*, remove_cvref_t<T>>) S>
    ExtendableProperty<T>::ExtendableProperty (G getter, S setter)
        qCompilerAndStdLib_RequiresNotMatchXXXDefined_2_BWA (requires (convertible_to<invoke_result_t<G, const ExtendableProperty<T>*>, T>))
        : Property<T>{[getter] ([[maybe_unused]] const auto* property) -> typename Property<T>::base_value_type {
                          // Subtle - but the 'property' here refers to 'this' (ExtendableProperty). The getter itself will want to extract the parent object, but
                          // unlike other getter/setters, here the auto property is already for this object.
                          const ExtendableProperty* thisObj = static_cast<const ExtendableProperty*> (property); // cannot use dynamic_cast without adding needless vtable to Property objects; static_cast needed (over reintepret_cast) to adjust sub-object pointer for multiple inheritance
                          AssertNotNull (thisObj);
                          if constexpr (is_reference_v<base_value_type>) { // see docs on PropertyReadEventHandlerArgAndReturnValue_
                              PropertyReadEventHandlerArgAndReturnValue_ value = &getter (property);
                              for (const auto& handler : thisObj->fPropertyReadHandlers_) {
                                  value = handler (value);
                              }
                              return *value;
                          }
                          else {
                              base_value_type value = getter (property);
                              for (const auto& handler : thisObj->fPropertyReadHandlers_) {
                                  value = handler (value);
                              }
                              return value;
                          }
                      },
                      [getter, setter] (auto* property, const auto& newValue) {
                          // Subtle - but the 'property' here refers to 'this' (ExtendableProperty). The getter itself will want to extract the parent object, but
                          // unlike other getter/setters, here the auto property is already for this object.
                          ExtendableProperty* thisObj = static_cast<ExtendableProperty*> (property); // cannot use dynamic_cast without adding needless vtable to Property objects; static_cast needed (over reintepret_cast) to adjust sub-object pointer for multiple inheritance
                          AssertNotNull (thisObj);
                          if (not thisObj->fPropertyChangedHandlers_.empty ()) {
                              T prevValue = getter (property);
                              for (const auto& handler : thisObj->fPropertyChangedHandlers_) {
                                  if (handler (PropertyChangedEvent{prevValue, newValue}) ==
                                      PropertyCommon::PropertyChangedEventResultType::eSilentlyCutOffProcessing) {
                                      return;
                                  }
                              }
                          }
                          setter (property, newValue);
                      }}
        , propertyReadHandlers{[qStroika_Foundation_Common_Property_ExtraCaptureStuff] (
                                   [[maybe_unused]] const auto* property) -> const std::forward_list<PropertyReadEventHandler>& {
            const ExtendableProperty* thisObj = qStroika_Foundation_Common_Property_OuterObjPtr (property, &ExtendableProperty::propertyReadHandlers);
            return thisObj->fPropertyReadHandlers_;
        }}
        , rwPropertyReadHandlers{
              [qStroika_Foundation_Common_Property_ExtraCaptureStuff] ([[maybe_unused]] const auto* property) -> std::forward_list<PropertyReadEventHandler>& {
                  ExtendableProperty* thisObj = const_cast<ExtendableProperty*> (
                      qStroika_Foundation_Common_Property_OuterObjPtr (property, &ExtendableProperty::rwPropertyReadHandlers));
                  return thisObj->fPropertyReadHandlers_;
              },
              [qStroika_Foundation_Common_Property_ExtraCaptureStuff] ([[maybe_unused]] auto* property, const auto& handlerList) {
                  ExtendableProperty* thisObj = qStroika_Foundation_Common_Property_OuterObjPtr (property, &ExtendableProperty::rwPropertyReadHandlers);
                  thisObj->fPropertyReadHandlers_ = handlerList;
              }}
        , propertyChangedHandlers{[qStroika_Foundation_Common_Property_ExtraCaptureStuff] (
                                      [[maybe_unused]] const auto* property) -> const std::forward_list<PropertyChangedEventHandler>& {
            const ExtendableProperty* thisObj = qStroika_Foundation_Common_Property_OuterObjPtr (property, &ExtendableProperty::propertyChangedHandlers);
            return thisObj->fPropertyChangedHandlers_;
        }}
        , rwPropertyChangedHandlers{
              [qStroika_Foundation_Common_Property_ExtraCaptureStuff] ([[maybe_unused]] const auto* property) -> std::forward_list<PropertyChangedEventHandler>& {
                  ExtendableProperty* thisObj = const_cast<ExtendableProperty*> (
                      qStroika_Foundation_Common_Property_OuterObjPtr (property, &ExtendableProperty::rwPropertyChangedHandlers));
                  return thisObj->fPropertyChangedHandlers_;
              },
              [qStroika_Foundation_Common_Property_ExtraCaptureStuff] ([[maybe_unused]] auto* property, const auto& handlerList) {
                  ExtendableProperty* thisObj =
                      qStroika_Foundation_Common_Property_OuterObjPtr (property, &ExtendableProperty::rwPropertyChangedHandlers);
                  thisObj->fPropertyChangedHandlers_ = handlerList;
              }}
    {
    }
    template <typename T>
    inline auto ExtendableProperty<T>::operator= (ArgByValueType<T> value) -> ExtendableProperty&
    {
        Property<T>::operator= (value);
        return *this;
    }
    template <typename T>
    inline auto ExtendableProperty<T>::operator= (const ExtendableProperty& value) -> ExtendableProperty&
    {
        Property<T>::operator= (value);
        return *this;
    }

    template <typename T>
    using ConstantProperty [[deprecated ("Since Stroika v3.0d16 use Execution::LazyInitialized")]] = Execution::LazyInitialized<T>;

    DISABLE_COMPILER_MSC_WARNING_END (4996);
    DISABLE_COMPILER_GCC_WARNING_END ("GCC diagnostic ignored \"-Wdeprecated-declarations\"");
    DISABLE_COMPILER_CLANG_WARNING_END ("clang diagnostic ignored \"-Wdeprecated-declarations\"");

}
