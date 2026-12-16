/*
 * Copyright(c) Sophist Solutions, Inc. 1990-2026.  All rights reserved
 */
#ifndef _Stroika_Foundation_Characters_StringBuilder_h_
#define _Stroika_Foundation_Characters_StringBuilder_h_ 1

#include "Stroika/Foundation/StroikaPreComp.h"

#include "Stroika/Foundation/Characters/String.h"
#include "Stroika/Foundation/Debug/AssertExternallySynchronizedChecker.h"
#include "Stroika/Foundation/Memory/InlineBuffer.h"

/**
 *  \file
 *
 *  \note Code-Status:  <a href="Code-Status.md#Beta">Beta</a>
 *
 * TODO:
 *      @todo   Think about how to add support for STL manipulator/inserters like endl;
 * 
 *      @todo   Consider adding (back) reserve/capacity methods, but be sure to document these are in units of 
 *              BufferElementType not characters.
 */
namespace Stroika::Foundation::Characters {
    template <typename T>
    String UnoverloadedToString (const T& t);
    namespace Private_ {
        // whether Characters::ToString takes these arguments (ToString.h) - defined in ToString.inl
        template <typename T, typename... ARGS>
        struct HasToStringDefault_;
    }
}

namespace Stroika::Foundation::Characters {

    /**
     *  \brief Support for StringBuilder: the options of its OPTIONS template parameter
     */
    namespace StringBuilderSupport {

        /**
         *  \brief rarely used  directly - defaults generally fine
         *
         *  BUF_CHAR_T of char32_t probably does better if definitely using a lot of wide unicode characters.
         *  BUF_CHAR_T of char8_t probably best for mostly ASCII text. Note - GetAt/SetAt very slow
         *  unless using char32_t.
         *
         *  Maybe easy to support all at once.
         */
        template <IUNICODECanAlwaysConvertTo BUF_CHAR_T = char8_t, size_t INLINE_BUF_SIZE = 128>
        struct Options {
            /**
             *  Note that kInlineBufferSize is measured in 'buffer elements' - not (necessarily the same as) bytes or Characters.
             */
            static constexpr size_t kInlineBufferSize = INLINE_BUF_SIZE;

            /**
             */
            using BufferElementType = BUF_CHAR_T;
        };

    }

    /**
     *  \brief Similar to String, but intended to more efficiently construct a String. Mutable type (String is largely immutable).
     * 
     *  Has operator String() co can be used by value most places you can use a String.
     * 
     *  @see String
     *  @see .Net StringBuilder - http://msdn.microsoft.com/en-us/library/system.text.stringbuilder(v=vs.110).aspx
     *  @see Java StringBuilder - http://docs.oracle.com/javase/7/docs/api/java/lang/StringBuilder.html
     *
     *  \note   \em Thread-Safety   <a href="Thread-Safety.md#C++-Standard-Thread-Safety">C++-Standard-Thread-Safety</a>
     * 
     *  \note pointless to ever create StringBuilder and not use, so [[nodiscard]] appropriate
     */
    template <typename OPTIONS = StringBuilderSupport::Options<>>
    class [[nodiscard]] StringBuilder {
    public:
        /**
         */
        using value_type = Character;

    public:
        static constexpr size_t kInlineBufferSize = OPTIONS::kInlineBufferSize;

    public:
        using BufferElementType = typename OPTIONS::BufferElementType;
        static_assert (IUNICODECanAlwaysConvertTo<BufferElementType>);

    public:
        /**
         */
        StringBuilder () noexcept            = default;
        StringBuilder (const StringBuilder&) = default;
        StringBuilder (const String& initialValue);
        template <IUNICODECanUnambiguouslyConvertFrom CHAR_T>
        StringBuilder (span<const CHAR_T> initialValue);

    public:
        nonvirtual StringBuilder& operator= (const StringBuilder& rhs) = default;
        template <convertible_to<String> T>
        nonvirtual StringBuilder& operator= (const T& rhs);

    public:
        /**
         *  Append the given argument characters to this buffer.
         * 
         *  argument characters can be given by
         *      o   span<unicode (or narrow ASCII) characters>
         *      o   const T* - nul-terminated array of unicode (or narrow ASCII) characters
         *      o   basic_string<unicode (or narrow ASCII) characters>
         *      o   basic_string_view<unicode (or narrow ASCII) characters>
         *      o   String
         *      o   Character
         * 
         *  This function appends as IF the argument was converted to a UNICODE string, and then
         *  appended.
         */
        template <IUNICODECanUnambiguouslyConvertFrom CHAR_T>
        nonvirtual void Append (span<const CHAR_T> s);
        template <IUNICODECanUnambiguouslyConvertFrom CHAR_T>
        nonvirtual void Append (span<CHAR_T> s);
        template <IUNICODECanUnambiguouslyConvertFrom CHAR_T>
        nonvirtual void Append (const CHAR_T* s);
        template <IStdBasicStringCompatibleCharacter CHAR_T>
        nonvirtual void Append (const basic_string<CHAR_T>& s)
            requires (IUNICODECanUnambiguouslyConvertFrom<CHAR_T>);
        template <IStdBasicStringCompatibleCharacter CHAR_T>
        nonvirtual void Append (const basic_string_view<CHAR_T>& s)
            requires (IUNICODECanUnambiguouslyConvertFrom<CHAR_T>);
        nonvirtual void Append (const String& s);
        template <IUNICODECanUnambiguouslyConvertFrom CHAR_T>
        nonvirtual void Append (CHAR_T c);

        // clang-format off
    public:
        /**
         *  @aliases Append
         */
        template <typename APPEND_ARG_T>
        nonvirtual auto operator+= (APPEND_ARG_T&& a)
            -> StringBuilder& requires (requires (StringBuilder& s, APPEND_ARG_T&& a) { s.Append (forward<APPEND_ARG_T> (a)); })
    #if qCompilerAndStdLib_template_Requires_templateDeclarationMatchesOutOfLine_Buggy
        {
            if constexpr (requires (StringBuilder& s, APPEND_ARG_T&& a) { s.Append (forward<APPEND_ARG_T> (a)); }) {
                Append (forward<APPEND_ARG_T> (a));
            }
            else {
                Append (Characters::UnoverloadedToString (forward<APPEND_ARG_T> (a)));
            }
            return *this;
        }
    #else
            ;
    #endif

    public:
        /**
         *  \brief same as str (): so a StringBuilder formats as its text, with _f and std::format alike
         */
        Characters::String ToString () const
        {
            return this->str ();
        }

    public:
        /**
         *  \brief Append a, if Append takes it (text, a character) - otherwise a as Characters::ToString writes it: a number,
         *         an enum by its name, a container, an optional, a filesystem::path, a type with a ToString () method
         *
         *  @aliases Append if that would work, and otherwise alias for Append (ToString(arg)), if that would work;
         *
         *  \par Example Usage
         *      \code
         *          StringBuilder sb;
         *          sb << "found "sv << 3 << " in "sv << Sequence<int>{1, 2, 3}; // sb.str () == "found 3 in [ 1, 2, 3 ]"
         *      \endcode
         *
         *  \note Allowed just for what Append or Characters::ToString takes. Two overloads, not one with an 'or': the second's test,
         *        Private_::HasToStringDefault_, is defined only in ToString.inl - and clang 15 asks an 'or's right side even when
         *        its left is satisfied, so appending text where that test is not yet defined (in ToString.inl, say) would fail there.
         *        So a translation unit appending only text need not include ToString.h.
         */
        template <typename APPEND_ARG_T>
        nonvirtual auto operator<< (APPEND_ARG_T&& a)
            -> StringBuilder& requires (requires (StringBuilder& s, APPEND_ARG_T&& a) { s.Append (forward<APPEND_ARG_T> (a)); })
        {
            Append (forward<APPEND_ARG_T> (a));
            return *this;
        }
        template <typename APPEND_ARG_T>
        nonvirtual auto operator<< (APPEND_ARG_T&& a)
            -> StringBuilder& requires (not requires (StringBuilder& s, APPEND_ARG_T&& a) { s.Append (forward<APPEND_ARG_T> (a)); } and Characters::Private_::HasToStringDefault_<const remove_cvref_t<APPEND_ARG_T>&>::value) ///< \brief a as Characters::ToString writes it
        {
            Append (Characters::UnoverloadedToString (forward<APPEND_ARG_T> (a)));
            return *this;
        }
        // clang-format on

    public:
        /**
         */
        nonvirtual void push_back (Character c);

    public:
        /**
         *  returns number of characters (not bytes, not including any possible NUL-terminator)
         */
        nonvirtual size_t size () const noexcept;

    public:
        /**
         *  Returns true if this is an empty string (aka iff size () == 0);
         */
        nonvirtual bool empty () const noexcept;

    public:
        /**
         *  \note - this can be very slow if OPTIONS::BufferElementType != char32_t (but if StringBuilderSupport::Options<char32_t> its fast)
         */
        nonvirtual Character GetAt (size_t index) const noexcept;

    public:
        /**
         *  \note - this can be very slow if OPTIONS::BufferElementType != char32_t (but if StringBuilderSupport::Options<char32_t> its fast)
         */
        nonvirtual void SetAt (Character item, size_t index) noexcept;

    public:
        /**
         *  \brief return (read-only) Character object
         *
         *  @aliases GetAt (size_t i) const;
         * 
         *  \note this is very inefficient, unless using StringBuilderSupport::Options<char32_t> - in which case its quite fast
         */
        nonvirtual const Character operator[] (size_t i) const noexcept;

    public:
        /**
         *  Mimic the String::InsertAt API, except modify in place.
         */
        template <Common::IAnyOf<char, Character, String, span<const Character>, span<Character>> T>
        nonvirtual void InsertAt (T c, size_t at);

    public:
        /**
         *  Change the size of this object to sz = where sz must be <= size()
         */
        nonvirtual void ShrinkTo (size_t sz) noexcept;

    public:
        /**
         * Only specifically specialized variants are supported. Convert String losslessly into a
         *      o   String or
         *      o   wstring
         *      o   u8string
         *      o   u16string
         *      o   u32string
         */
        template <Common::IAnyOf<String, wstring, u8string, u16string, u32string> RESULT_T>
        nonvirtual RESULT_T As () const;

    public:
        /*
         *  (mostly) explicit operator T () provides an alternative syntax to As<> - depending on user
         *  preference or context. Note - its important that this is explicit - to avoid
         *  creating overload problems.
         */
        nonvirtual /*explicit*/ operator String () const;
        nonvirtual explicit     operator wstring () const;
        nonvirtual explicit     operator u8string () const;
        nonvirtual explicit     operator u16string () const;
        nonvirtual explicit     operator u32string () const;

        nonvirtual explicit operator span<const BufferElementType> () const;

    public:
        /**
         */
        nonvirtual void clear () noexcept;

    public:
        /**
         *  mimic wstringstream method
         */
        nonvirtual String str () const;

    public:
        /**
         *  \brief number of characters, not bytes or code-points
         * 
         *  @aliases size ()
         */
        nonvirtual size_t length () const noexcept;

    public:
        /**
         *  ONLY valid til the next non-const call to StringBuilder.
         *  See also GetData (to select a different charType).
         */
        nonvirtual span<BufferElementType> data ();
        nonvirtual span<const BufferElementType> data () const;

    public:
        /**
         *  \brief access a span of data located inside the StringBuilder. Return internal pointer, or pointer internal to possiblyUsedBuffer
         * 
         *  \note Lifetime of resulting span is ONLY until the next change to the StackBuffer OR the StringBuilder.
         *  \note The pointer MIGHT refer to data inside the (possibly resized) StackBuffer, or be internal to the StringBuilder
         * 
         *  The point of this queer API is too allow accessing the internal data by pointer, but allow StringBuilder to change
         *  its internal representation (not necessarily matching the kind of string being requested).
         * 
         *  \note Caller should ignore the size of possiblyUsedBuffer; its for internal use inside of GetData() - and may not match the size
         *        of the resulting string/span. Note also, the span will not in general be NUL-terminated.
         * 
         *  \note Why use this function?
         *        You would think the point of StringBuilder was to - well - build a string - right? So why not use the str() API.
         *        Well, that allocates memory, which must be freed, and that is not cost free. For some short-lived strings, it CAN
         *        be cheaper to just peek at the constructed in memory stack based String already being produced in this StringBuilder.
         *      
         *        But this needs to be done in a way with data hiding (so we can change the internal representation of the StringBuilder class as needed)
         *        and with respect for the possibility that the string could be large (so break out of any small-string optimizations).
         * 
         *        Passing in a reference to the 'StackBuffer' class is a compromise among all these considerations. The only cost
         *        is initializing a pointer, and checking that pointer on destruction, if no memory allocation is needed.
         * 
         *  \par Example Usage:
         *      \code
         *          Memory::StackBuffer<wchar_t> probablyIgnoredBuf;
         *          span<const wchar_t> s = sb.GetData (&probablyIgnoredBuf);
         *      \endcode
         * 
         *      \code
         *          Memory::StackBuffer<wchar_t> probablyIgnoredBuf;
         *          out.Write (sb.GetData (&probablyIgnoredBuf));
         *      \endcode
         */
        template <IUNICODECanUnambiguouslyConvertFrom CHAR_T>
        nonvirtual span<const CHAR_T> GetData (Memory::StackBuffer<CHAR_T>* probablyIgnoredBuf) const
            requires (not is_const_v<CHAR_T>);

    public:
        // @todo cleanup
        bool operator== (const String& rhs) const;
        bool operator== (const StringBuilder& rhs) const;

    public:
        // ape std::string API
        // @todo cleanup
        void erase (size_t from);
        void erase (size_t from, size_t count);

    private:
        Stroika_ATTRIBUTE_NO_UNIQUE_ADDRESS_VCFORCE Debug::AssertExternallySynchronizedChecker fAssertExternallySynchronized_;

    private:
        Memory::InlineBuffer<BufferElementType, kInlineBufferSize> fData_{}; // not nul-terminated

    private:
        /*
         *  Only meaningful when BufferElementType is char8_t, where ASCII text is stored as is (and so a String can be made from
         *  it without examining it again). True means everything in fData_ is known to be ASCII; false means it is, or may be,
         *  something else (set false by appending what is not known to be ASCII, and true again only by clear ()).
         */
        bool fKnownAllASCII_{true};

    private:
        /*
         *  Appends characters the caller knows are all ASCII, without examining them.
         */
        nonvirtual void AppendKnownASCII_ (span<const ASCII> s);
        nonvirtual void NoteMaybeNotASCII_ () noexcept;

    public:
        // DEPRECATED - kept only so code written for older Stroika versions keeps compiling
        [[deprecated ("Since Stroika v3.0d1, use span{} argument")]] StringBuilder (const wchar_t* start, const wchar_t* end)
        {
            Append (span{start, end});
        }
        [[deprecated ("Since Stroika v3.0d1, use span{} argument")]] void Append (const char16_t* s, const char16_t* e)
        {
            Append (span{s, e});
        }
        [[deprecated ("Since Stroika v3.0d1, use span{} argument")]] void Append (const char32_t* s, const char32_t* e)
        {
            Append (span{s, e});
        }
        [[deprecated ("Since Stroika v3.0d1, use span{} argument")]] void Append (const wchar_t* s, const wchar_t* e)
        {
            Append (span{s, e});
        }
        [[deprecated ("Since Stroika v3.0d1, use span{} argument")]] void Append (const Character* s, const Character* e)
        {
            Append (span{s, e});
        }
        template <typename RESULT_T>
        [[deprecated ("Since Stroika v3.0d2 - use As/0")]] void As (RESULT_T* into) const
            requires (same_as<RESULT_T, String> or same_as<RESULT_T, wstring>)
        {
            RequireNotNull (into);
            if constexpr (same_as<RESULT_T, String>) {
                *into = str ();
            }
            if constexpr (same_as<RESULT_T, wstring>) {
                *into = str ().template As<wstring> ();
            }
        }
    };

}

/*
 ********************************************************************************
 ***************************** Implementation Details ***************************
 ********************************************************************************
 */
#include "StringBuilder.inl"

#endif /*_Stroika_Foundation_Characters_StringBuilder_h_*/
