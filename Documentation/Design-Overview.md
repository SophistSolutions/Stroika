# Design Overview {#Design-Overview}

## Assertions

Stroika makes extensive use of assertions to help assure correct code, and to document how to use the Stroika library.

Nearly every API has pre-requisite &#39;Require&#39; statements, and &#39;Ensure&#39; statements which make promises about the state of the object (in methods) or return values. This provides not only documentation, but executable documentation – which makes it much easier to develop correct Stroika applications.

### Debug Builds

In debug builds, all Stroika Assertions are checked – evaluated at runtime, and problems cause the program to abort, or drop into a debugger. These are _not_ recoverable (not subject to turning into exceptions or ignoring).

Debug builds are typically 2 or 3 times slower than release builds (this factor can vary a great deal depending on your program).

It is recommended programs be developed mostly with Debug builds, and transition to release builds more towards the end of a release cycle (but always use a mix of both).

### Release Builds

Release builds have zero overhead from assertions. The conditions are never evaluated, so checking them has no runtime cost (though they can still change the generated code - see below).

This is very important to understand, because it the zero cost of assertion checking in the final delivered product helps encourage more use of assertions (by removing the excuse that the check would make the program seem slow for users). And it contributes to why Stroika is a very high performance framework.

### Release Builds and [[assume]]

In Release builds, `Assert`, `Require` and `Ensure` expand to `[[assume (condition)]]` wherever the compiler supports it - g++ 13 and later and clang 19 and later, even in C++20 mode - and to `__assume (condition)` on MSVC. The condition is still never evaluated, but the optimizer may treat it as a known fact.

**Why.** An assertion states something the code already relies on being true. Telling the optimizer so costs nothing to write, and compilers are only beginning to make use of `[[assume]]`, so the benefit should grow over time without touching the code.

**The cost.** A *wrong* assertion is undefined behavior in a Release build, not merely an unchecked condition: the optimizer may, for example, remove a later test of the same condition. In practice this adds little - code that relies on a condition misbehaves when it is false anyway - and a wrong assertion is a bug like any other, found and fixed the same way. Violating a `Require` is a bug in the caller: run Debug builds to find those. (C++26 contracts deliberately offer no "assume" semantic, for exactly this reason. Stroika's assertions are written carefully enough that it makes the other choice.)

**What compilers do with it today.**

- clang ignores any assumption whose condition might have side effects, such as a function call - which describes most of Stroika's - and warns (`-Wassume`) about each one. `Stroika_ATTRIBUTE_ASSUME` silences that warning for its own expansions only, so code using Stroika still gets it for its own `[[assume]]`s.
- Measured in September 2026 on the performance regression test (`Foundation::PERFORMANCE`, g++-16 Release with LTO): no measurable overall change, but individual benchmarks moved by as much as 20-40% in both directions. Assumptions change code generation (inlining, layout), and not always for the better.

**When chasing a Release-only failure**, one quick experiment is to rebuild with the assumptions removed (define `Stroika_ATTRIBUTE_ASSUME` empty in `Common/StdCompat.h`): if the failure goes away, look for a wrong assertion.

---

## Copy by Value

Objects in Stroika are overwhelmingly copy-by-value in semantics, though often copy-by-reference internally, for performance reasons.

For example

String a = L&quot;a&quot;;

String b = a;

b += L&quot;a&quot;;

Assert (a == L&quot;a&quot;);

This principle – copy by value almost everywhere – except where clearly marked by names to the contrary – helps make Stroika semantics visually obvious.

### Ptr objects are something of an exception

There are a few kinds of objects in Stroika that violate this rule about copy-by-value. Some objects only make sense to share. For example, Sockets don&#39;t make sense to copy by value. They are intrinsically associated with network endpoints that cannot be duplicated, and so &#39;copies&#39; are copies of the **pointer** to that object. To emphasize this, Stroika uses the naming convention of Ptr at the end of the name, or as the name, of such objects.

These objects often have methods of the thing they point to – with a variety of convenient overloads etc, but copying those objects logically just copies a reference (pointer) to the underlying shared object.

Examples of such things that are intrinsically (and named) &#39;Ptr&#39; objects include:

- Thread (Thread::Ptr)
- Socket (Socket::Ptr, as well as ConnectionlessSocket::Ptr etc)
- InputStream::Ptr, OutputStream::Ptr, etc…

### Iterator objects – halfway between by value and by reference/Ptr

Stroika also makes extensive use of Iterator objects – and these are logically copied by value, but they are also logically pointers &#39;into&#39; some associated container.

### SharedByValue\<T>

A very helpful template class used internally in Stroika is SharedByValue\<T>. You don&#39;t need to know about this, but it may be helpful in efficiently implementing by-value semantics with nearly by-reference performance impact.

SharedByValue implements &#39;copy-on-write&#39;, fairly simply and transparently. So you store your actual data in a &#39;rep&#39; (letter part of letter-envelope pattern), and when const methods are accessed, you simply dereference the pointer. Such objects can be copied for the performance cost of copying a shared_ptr\<T> - fairly cheap. The only time you pay (a significant) cost, is when you mutate one of these objects (which is already shared) – then you do the copying of the data behind the object.

Stroika's container library, for example, uses SharedByValue, so copying a Stroika Sequence<T> is generally much cheaper than copying a vector<T>. Similarly for String objects (vs std::string). Note however, while this makes copying much cheaper, it makes accessing the insides of a String or Sequence correspondingly more expensive than their vector/string counterparts.

---

## Const and Logical Const

Generally Stroika uses the idea of logical const for its objects, and freely uses mutable for fields to enforce that notion.

But there is one case where this is slightly vague, and at first glance, may appear not fully adhered to: Ptr objects.

Ptr objects are really combinations of two kinds of things – smart pointers – and short-hand accessors for the underlying thing.

Because of the C++ thread safety rules (always safe to access const methods from multiple threads at once so long as no writers, and the need for synchronization on writes) – and because these rules only apply literally and directly to the &#39;envelope&#39; part – or the smart-pointer part of the object, we use the constness on Ptr objects to refer to the ptr itself, and not thing pointed to.

We arguably COULD get rid of PTR objects and just use shared_ptr\<T> or shared_ptr\<const T\> - but then we would lose the convenience of having simple interfaces for reps, and more complex, overloading etc interfaces for calling.

---

## Synchronization (thread safety)

One reason it&#39;s very important to understand what values are copy-by-value, and what are copy-by-reference, is because of understanding thread safety.

All of Stroika is built to be &#39;thread safe&#39;, but automatically synchronizing all operations would create a high and almost pointless performance penalty.

Instead, Stroika mostly follows the C++ STL (Standard Template Library) thread safety convention, of having const methods always safe for multiple readers, and non-const methods ONLY safe with a single caller at a time.

But that only goes one level deep – the outer object you are accessing. For the special case of these &#39;Ptr&#39; objects, the user must also worry about synchronizing the internal shared &#39;rep&#39; objects. The way this is done varies from class to class, and look at the particular &#39;Ptr&#39; classes you are using to see. For example, Thread::Ptr internal rep objects are always internally synchronized (meaning the caller only need worry about synchronizing the Ptr object). Stream internal rep objects are by default, _not_ externally synchronized, but you can easily construct an internally synchronized stream with InternallySynchronizedInputStream\<T>::New () – for example (which creates a new delegating object with locks around each call).

And to synchronize any c++ object, you can always use the utility template Synchronized\<T> - to wrap access to the object. You can also use lock_guard\<>; etc, but Synchronized\<> makes accessing shared data in a thread-safe way MUCH simpler and more transparent (but only synchronizes the &#39;envelope&#39; – not the &#39;shared rep&#39; of &#39;Ptr&#39; objects. The habits for writing code that shares state between threads are in [Thread-Safety.md](Thread-Safety.md#Writing-Internally-Synchronized-Code).

See &#39;Thread Safety.md&#39; for more details.

### Ptr vs. Rep (e.g Streams) thread safety

In the several families of classes, such as Threads, Streams (InputStream, OutputStream etc), Sockets, and others using the letter-envelope paradigm, users must separately consider the thread safety of the letter and the envelope.

The envelope typically follows C++-Standard-Thread-Safety, but the thread safety rules applying to the letter (shared rep object) – depend on how that object was created. So see its Object::New () method for documentation on this.

### Debug::AssertExternallySynchronizedChecker\<T>

To document, and to help ensure that Stroika classes are used in a thread safe manner, the helper class Debug::AssertExternallySynchronizedChecker\<T> is used fairly consistently throughout Stroika to &#39;wrap&#39; objects in a thread-safety-checking envelope. This has no performance cost (space or runtime) in release builds, but has a significant (roughly 2x slowdown) in debug builds.

But it means that if your code runs correctly (without assertion errors) in Debug builds, it&#39;s probably thread safe.

This doesn&#39;t completely replace tools like thread-sanitizer, but it does help provide simpler, and clearer diagnostics directly when you are running your threaded applications.

---

## External Validation Tools

Tools like valgrind (memcheck), and sanitizers (address, undefined behavior, and thread sanitizer) are all regularly run as part of the Stroika regression test suite, and are a sensible addition Stroika-based development process.

They are especially useful to help validate that any subtle bugs aren&#39;t present ONLY in release builds, but not in debug builds (extremely rare, but it can happen).

All Stroika's regression tests are regularly run with valgrind and sanitizers.

---

## Where code goes: Foundation and Frameworks

The Foundation holds building blocks that depend on nothing outside the Foundation (but the standard library, and optional
third-party components); the Frameworks are domain-specific, and may depend on the Foundation and on each other. The Foundation
never depends on a Framework.

Dependencies alone do not place code, though: much that could live in the Foundation does not belong there. For network and
data-exchange code, what places it is what it is:

| Where | What belongs there | E.g. |
|---|---|---|
| Foundation::DataExchange | **Data formats**: a value to bytes and back - with no notion of a call, a peer or a transport | JSON, XML (DOM, SAX), INI, archives, compression |
| Foundation::Cryptography | **Keeping data secret and intact** - secret in a broad sense: encryption, strong to VERY WEAK (opaque to a parser, and to most readers); digests | AES, RC4, Base64, Hex; MD5, CRC32; PKI, SSL |
| Foundation::IO::Network | **Networking**: moving bytes, and their generic metadata, and the network itself - with no notion of a method call | sockets, URI, HTTP's headers and status codes, Transfer (an HTTP client); addresses, interfaces, DNS |
| Frameworks::WebServer | **Serving HTTP**: a server, and routing each request to its handler | ConnectionManager, Router |
| Frameworks::WebService | **RPC protocols**: a method call's request, response and error, a client making one, and a server dispatching one to code | JSON-RPC, SOAP, OpenAPI |

So an RPC protocol whose messages alone could live in the Foundation still goes in WebService: its server half needs the
WebServer, and a protocol is kept in one place. Each builds on a data format - JSON-RPC on Variant::JSON, SOAP on XML's DOM -
and a protocol built on another keeps only its own rules: UPnP's control (Frameworks::UPnP::SOAP) is SOAP's RPC with UPnP's
conventions on top, and takes the rest from WebService::SOAP. XML-RPC, if supported, would be a pair: its value encoding a
Variant format (as Variant::JSON), and its calls in WebService (as JSON-RPC).

And Base64 and Hex, though data formats use them, are Cryptography: very weak encryption - like rot13, they make bytes opaque,
to a parser and to most readers, with a cipher's API. Escaping that leaves text readable (XML's QuoteForXML, JSON's string
escapes) belongs to its format, in DataExchange.

---

## Data interchange: VariantValue

Most of Stroika's data code is built on
[DataExchange::VariantValue](../Library/Sources/Stroika/Foundation/DataExchange/VariantValue.h): a null, Boolean, number,
string, date, BLOB, array, or map from string to VariantValue. That is the data model nearly every system that exchanges or
scripts data has settled on - JSON and JavaScript, Python, SQL's values, BSON, CBOR, YAML - and so it is Stroika's lingua
franca between C++ types and the world outside.

Each format reads and writes VariantValue once, and each C++ type is mapped to and from it once, by an ObjectVariantMapper: N
formats and M types take N + M pieces of code, not N x M. The layers above lean on that - configuration files (OptionsFile), the
SQL and document databases, and the web service framework, which hands a service its request's arguments, and takes its result,
as C++ objects.

Why this design, which types it holds and why, and its limits: [DataExchange's
ReadMe](../Library/Sources/Stroika/Foundation/DataExchange/ReadMe.md#why-variantvalue).

---

## Coding Conventions

### Formatting

make format-code

I&#39;m not even slightly happy about the way this looks but I&#39;ve found no better alternative. At least its automated and consistent. It can be configured to use astyle or clang-format, but I&#39;ve found clang-format slightly less buggy.

### STL naming versus &quot;Studly Caps&quot; or &quot;CamelCase&quot;

I personally prefer the style &quot;CamelCase&quot; – probably because I first did object oriented programing in Object Pascal/MacApp – a few years back. Maybe there is another reason. But now it&#39;s a quite convenient – providing a subtle but readable visual distinction.

All (or nearly all) Stroika classes, and methods use essentially the same &#39;Studly Caps&#39; naming styled from MacApp, with a few minor deviations:

However, STL / stdc++ - has its own naming convention (basically all lower case, and \_), plus its own words it uses by analogy / convention throughout (e.g. begin, end, empty).

Stroika methods will start with an upper case letter, EXCEPT in the case where they method mimics for follows an existing STL pattern. If you see lower case, assume the function follows STL semantics. If you see CamelCase, you can assume it follows Stroika semantics.

For example:

String:: SubString () follows Stroika semantics (asserting if values out of range).

String::substr() follows the semantics of STL&#39;s basic_string\&lt;\&gt;::substr().

Note – this &#39;convention&#39; doesn&#39;t replace documentation (the behavior of each method is documented). It just provides the user/reader a quick subtle convenient visual cue which semantics to expect without reading the docs.

Examples of common STL methods which appear in Stroika code (with STL semantics):

- clear()
- empty()
- contains
- push_front
- push_back
- erase
- c_str()
- length()
- size()
- begin() // sort of – usually using Stroika iterators
- end() // ditto

### <a name="Importing-std"></a> Importing std

Stroika is a layer over the standard library, and its code uses std's names unqualified (`string`, `optional`, `""sv`).
So `namespace Stroika`, `Stroika::Foundation` and `Stroika::Frameworks` each contain `using namespace std;`
(Foundation/Common/Common.h, Frameworks/StroikaPreComp.h) - and so code that imports one of them imports std too:

```cpp
using namespace Stroika::Foundation;    // brings Stroika::Foundation's names, and std's
```

That is how Stroika's own .cpp files begin, and most applications: Stroika's CamelCase names rarely clash with std's.
No namespace nested deeper imports std: `using namespace Stroika::Foundation::Characters;` brings just Characters' names -
except `Common::StdCompat`, which is std plus stand-ins for what an older standard library lacks.

Where std's names do clash with an application's own (a global `count`, or Windows' `::byte`), import less - a
using-declaration (`using Stroika::Foundation::Characters::String;`), or a deeper namespace - or qualify the name.

### Name Prefixes and Suffixes

#### Prefixes

- the &#39;f&#39; prefix for data members (fields)
- &#39;k&#39; prefix for constants
- We use the &#39;e&#39; prefix for enumerators
- &#39;t&#39; prefix for thread_local variables
- &#39;s&#39; prefix for static varaibles.
- &#39;\_&#39; prefix for PROTECTED instance variables or functions
- 'I' prefix for concepts (since they essentially ACT as interfaces, but are used in a context where they cannot be confused with subclassable interfaces)
- 'q' prefix for preprocessor macros that name a value - configuration flags and constants, such as `qStroika_HasComponent_boost` or `qStroika_Foundation_Debug_AssertionsChecked` (see 'q' versus 'k' below)

#### Suffix

- &#39;\_&#39; suffix for PRIVATE instance variables or functions

#### 'q' versus 'k'

Both name constants, but a 'q' name is a macro and a 'k' name is a C++ constant, and the two must be handled differently - so it
pays to see at a glance which one you have:

- A macro works in `#if`, so it can select code, or configure a build from the command line. A C++ constant cannot - the
  preprocessor has finished before it exists - and is tested with `if constexpr` instead.
- A macro has no type and no scope. It is textual and global from its `#define` on, ignores namespaces, and can collide with any
  identifier in any other library. That is why 'q' names carry their namespace in the name: `qStroika_Foundation_...`.
- A named C++ module cannot export a macro (only header units carry them).

Function-like macros that act as language extensions - `Assert`, `Require`, `DbgTrace` - are named like the functions or keywords
they stand in for, not with 'q'.

#### Macro names

A macro ignores namespaces, is visible from its `#define` on in everything that includes it, can collide with any other
library's names, and cannot be exported from a C++ module at all. So a Stroika macro name should say that it is a macro,
that it is Stroika's, and where it belongs - without being so long that code using it often becomes hard to read. Those
pull against each other; these rules are how Stroika trades them off.

- **Value macros** - usable in `#if`: configuration flags, feature tests, constants - are named
  `qStroika_` + *scope* + `_` + *Name*:
  - The scope is the library and module that own it: `qStroika_Foundation_Execution_...`,
    `qStroika_Frameworks_WebServer_...`. Add a class or file after that only when it disambiguates
    (`qStroika_Foundation_Execution_Thread_SupportThreadStatistics`).
  - A few families describe the build rather than a module, so they have a fixed scope instead:
    - `qStroika_Platform_<Platform>` - *which* platform this is: OS and ABI identity (Windows, Win32, Win64, POSIX,
      Linux, MacOS), decided by the compiler's own predefined macros. Short, because it is tested everywhere - and
      short enough for rc.exe (below).
    - `qStroika_FeatureSupported_<Feature>` - *whether* a capability is available, whatever the platform (Valgrind, the
      /proc filesystem); it may depend on what is installed or configured. Code that needs a capability tests the
      capability, not a list of platforms - so supporting a new platform changes one definition, not every use.
    - `qStroika_HasComponent_<Component>` - an optional third-party component is present (set by configure).
    - `qStroika_Version_...`
    - `qCompilerAndStdLib_<What>_Buggy` - a compiler or standard-library bug workaround, all in
      Common/Private/CompilerAndStdLib_.h.
  - The Name is CamelCase. A flag reads as a predicate (`Has...`, `Supports...`, `Use...`). A standard name keeps its own
    spelling: `pid_t`, `wchar_t`, `cplusplus`.
- **Function-like and token macros** - they expand to code or attributes, so cannot be tested in `#if` - are named
  `Stroika_` + *scope* + `_` + *Name*, as in `Stroika_Foundation_Debug_ATTRIBUTE_NO_SANITIZE_ADDRESS`. Portable spellings
  of standard C++ attributes are a build-wide family, `Stroika_ATTRIBUTE_<Attribute>` (`Stroika_ATTRIBUTE_ASSUME (X)`,
  `Stroika_ATTRIBUTE_NO_UNIQUE_ADDRESS`). The exception is
  the short list that acts as language extensions (`Assert`, `Require`, `Ensure`, `Verify`, `DbgTrace`,
  `DISABLE_COMPILER_..._WARNING_START`/`_END`): they are named like the keywords or functions they stand in for, because
  they appear everywhere and have to read like code.
  The `Stroika_Property` macros (`Stroika_Property`, `Stroika_Property_WithLambdas`, `Stroika_ReadOnlyProperty`,
  `Stroika_ReadOnlyProperty_WithLambdas` and `Stroika_PropertyOwner`), which declare properties - as MSVC's
  `__declspec(property)` does - keep the `Stroika_` prefix but drop the scope, for the same reason.
- **Private macros** end in `_` (don't use or reference these outside the file or header that defines them - though the
  module's regression test may, to check its implementation). One that is defined and used in a single `.cpp` needs no
  prefix. One in a header keeps the prefix, and is `#undef`'d at the end of the header when it can be.
- **A macro users may set** is an `#ifndef`-guarded default, documented where it is defined as settable - typically by
  adding `-D...` to the configuration.
- **Length should shrink as use grows.** A long name is fine for an option set once in a configuration; it is not fine
  for a name tested all over the code. The short names are the build-wide families and the language-extension macros.
- **rc.exe** (the Windows resource compiler) truncates identifiers to 31 characters, so longer names that share their
  first 31 characters silently become one macro. A macro tested in a `.rc`-visible header must be unique in its first
  31 characters - or the header can test `defined(RC_INVOKED)`, since rc.exe runs only on Windows.
- **Renaming:** a macro cannot be marked `[[deprecated]]`, so the old name stays as a plain alias, `#define qOld qNew`, in
  a block marked `// DEPRECATED since 3.0dNN`, until the next 'a' release, and the commit carries an `UPGRADE NOTE:`. For
  a macro users may set, the default honors a user-set old name too (`#if defined(qOld)` then `#define qNew qOld`, and
  never redefine `qOld` then - macros expand lazily, so that would change `qNew` as well). Backward compatibility is the
  goal, not an absolute: where keeping an old name would compromise the forward-looking choice, document the break
  in the upgrade notes instead.

##### Rationale: modules

`import` brings in no macros, so every macro a Stroika user can test has to reach them through an ordinary header, even
in a module build. Because every public macro carries the prefix, `#define qStroika_` / `#define Stroika_` (plus the
language-extension list above) is the complete public macro surface - exactly the list a module build has to provide as
headers, and a list that can be checked mechanically. Anything else is private. Where `#if` is not actually needed,
prefer a `k` constant tested with `if constexpr` (see 'q' versus 'k'): it has a type, a namespace, and can be exported.

#### Case

- functions start with upper case (camelcase)
- local variables start with lower case (camelcase)
- properties start with lower case (camelcase) - because they are a hybrid between field and function, but syntactically you must treat them sometimes slightly differently than either, so this makes more clear what is going on. 'f' for plain field, and just starting with lower case to indicate a property.

####
Rationale

Note this slight variation of naming convention from the std c++ standard is helpful, in that it conveys information with practically no cost. The Stroika
functions will tend to have slightly different behavior and guarantees than std c++ (stl) counterparts, and the naming convention makes it a little easier to 
read code with the two libraries intermingled, knowing which style is in use. (for example, stl iterators have different requirements than Stroika ones, Stroika functions tend to use assertions (pre/post condition assertions), that STL/stdc++ libraries dont, etc).

### <a name="Support-namespaces"></a> Support and Private\_ namespaces

A namespace lists what most programs use. Two kinds of names are kept out of that list, each in a namespace of its own:

- **`Private_`** holds implementation details: hands off. There is one per namespace (not one per class); its contents change in
  any release, with no deprecation and no upgrade note, and its names end with `_`.
- **Support** holds names that are public, documented and deprecated before they are removed, but that an application seldom
  writes: traits, the option enums, tags and policy types used as template arguments, the concepts a template argument must
  meet, tuning constants, and helpers for those who implement or extend a class.
  - A **class** `X`'s support is the namespace **`XSupport`**, declared just before `X`, beside it:
    `Execution::SynchronizedSupport::WaitableTraits`, `Containers::KeyedCollectionSupport::DefaultTraits`.
  - A **namespace** `N`'s own support - for `N` as a whole, not for one of its classes - is **`N::Support`**:
    `Containers::Support::ReserveTweaks`.
  - Both are spelled "X's support", the only two ways C++ allows: a class cannot hold a namespace.
  - Inside `XSupport`, names do not repeat `X` - the namespace says whose they are. Traits and their concepts take the same
    names everywhere: `DefaultTraits` (what `X`'s `TRAITS` parameter defaults to), `ExplicitTraits` (every option spelled
    out), `ITraits` (the concept a `TRAITS` must meet), and `<What>Traits` for a named variant (`WaitableTraits`).
  - What most users of `X` write stays beside `X`: `QuickSynchronized` and `WaitableSynchronized` name their traits, so
    their users need not.

#### Rationale

A class cannot hold a namespace, and its own members cannot be its template arguments (the traits `Synchronized<T>` uses by
default cannot be members of `Synchronized<T>`), so a class's support goes beside it. Not under the namespace's `Support`, as
`Support::X`: that namespace would have the class's own name, so inside `Support` the name `X` finds the namespace, not the
class - with a `Support::ConditionVariable`, the code in `Support::Synchronized` could not name `ConditionVariable<...>`. And
every namespace would have a `Support`, ambiguous wherever two are imported with `using namespace`.

### Begin/End versus start/length

STL is reasonably consistent, with most APIs using T\* start, T\* end, but some APIs use length instead of end. The Stroika convention is to always use T\* start, T\* end.

#### Rationale

One, this gives more consistent expectations. That&#39;s especially important for APIs that use offsets (like String) – so that it&#39;s obvious the meaning of integer parameters.

And it avoids problems with overflow. For example, if you had an API like:

```c++
basic_string substr(
   size_type _Off = 0,
   size_type _Count = npos
) const
```

To map this to an internal representation you have todo:

char\* s = m_bufPtr + \_Off;

char\* e = m_bufPtr + \_Off + \_Count;

but if count was numeric_limits\&lt;size_t\&gt;::max(), then the e pointer computation would overflow. There are ways around this, but mixing the two styles creates a number of problems - but for implementations – and for use.

### Use ++prefix instead of postfix++ preferentially (and --prefix)

#### Rationale

It often doesn't matter which you use, but sematically postfix requires returning the previous
value which involves an extra copy. This CAN in PRINCIPLE be costly. So in things like
for loops for the re-init case, and anyplace else we dont really count on the postfix++, just
use prefix preferentially. Similarly for --;

See https://stackoverflow.com/questions/24901/is-there-a-performance-difference-between-i-and-i-in-c

### User-defined literals

- Stroika makes extensive use of the builtin `operator"" sv`, which produces (more efficient) String objects (really the STL version produces string_view but Stroika's String class converts string_view to a String more efficiently - reusing the space for the characters)

  Stroika also provides `operator"" _k` which does about the same thing (producing String_Constant) but we use internally and encourage use of operator"" sv (since its a standard and does about the same thing). `operator"" _k` is only provided as an option because there are a few cases of ambiguity where its helpful.

- `operator"" \_RegEx () can be used as a shortcut for defining regular expressions

  ```c++
  RegularExpression re = L"foo.*"_RegEx;
  ```

### Uniform initialization {} vs. older style paren initialization ()

- Generally prefer Uniform initialization syntax {} because

  - makes construction appear distint from function calls
  - rule about no narrowing/implicit conversions (MAYBE? helpful - unclear)

- DONT use uniform initialzation syntax with call to perfect forwarding in templates. The natural behavior
  with perfect forwarding is that you get the same effect with the wrapper object as you would have had with initializing
  the underlying (wrapped) object. But initializing that object generally would have allowed implicit conversions (esp int to size_t).

- VERY UNCERTAIN about this policy - as of 2020-08-07 - just an experimental plan.

### Smart Ptr objects dual to Reps, (was 'Quasi-namespace')

Why are Ptr objects &#39;struct&#39; / &#39;class&#39; instead of actual namespaces?

This is the use of a struct as a namespace. Now that C++ has namespaces, you might ask - why would anybody do this? The answer is that struct allows defining part of the namespace is PRIVATE, and part public. This can be sometimes useful,
and that is why Stroika occasionally uses this pattern.

Things like &#39;Stream&#39; or &#39;Socket&#39; – are just logical groupings

These logical groupings could have implemented using actual namespaces or just struct&#39;s acting as &#39;quasi&#39; namespaces.

Advantages of using &#39;namespace&#39;:

- This is logically the best fit
- There are a number of namespace specific features – inlining and importing namespaces to leverage

Advantages of using struct/class

- Namespaces offer no mechanism for private or protected access control, which for many of our uses is sometimes helpful
- Namespaces cannot be templated (classes/structs can) – which makes clearer the grouping between classes (e.g. InputStream\<char>::Ptr and InputStream\<char>::\_IRep more clearly related than InputStream::Ptr\<char> and InputStream::\_IRep\<char>).
- Classes provide their own mechanism for automated related lookup (nested classes see members from parents) – which is helpful

In the end – no very strong arguments, but for now I&#39;ve gone with &#39;struct/class&#39; in several places.

### New static methods and Factories

In Stroika, a New () is static method, which allocates an instance of some class, but returns some kind of shared_ptr/smart pointer to the type – not a bare C++ pointer.

Stroika doesn&#39;t make much use of the factory pattern, but occasionally – it is useful. If the type provided by the factory is exactly the type of a given class, then we generally use

```c++
struct T_Factory {
  static T_Factory sThe;   // the one T's constructors use - assign to it to change what they make
  T operator() () const;
};
```

That technique is used to control the default kind of containers (backend algorithm) that is used.

Or for Stream classes, the &#39;stream quasi namespace&#39; contains a New method to construct the actual stream, and the definition of the Ptr type – smart pointer – used to access the stream.


### static T::Parse () method versus T () constructor

A static Parse () is a named constructor from text - a date, a URL, a number: it returns the T, and throws if the text is not one,
as a constructor would. Its ParseQuietly () twin returns the T, or why not - an expected<T, E>, E what Parse throws (the type's
FormatException, or a DataExchange::BadFormatException). So Parse (s) is ThrowIfFailed (ParseQuietly (s)), and code expecting bad
text tests it (`if (auto d = Date::ParseQuietly (s, ...))`) or falls back (`Number::ParseQuietly<int> (s).value_or (0)`).

```c++
Date d = Date::Parse (text, Date::kISO8601Format);    // throws Date::FormatException if text is not a date
if (auto d = Date::ParseQuietly (text, Date::kISO8601Format)) {
    use (*d);
}
else {
    log (d.error ());                                    // why not
}
```

Why the plain name throws: it is what every other Stroika function does (the Quietly rule, below), so a reader knows from a name
alone whether a call can throw. And unlike Rust's or Swift's results, a C++ expected's * and -> are unchecked: `*T::Parse (s)` on
bad text would be undefined behavior, where a Parse () that throws cannot be misused.

Not every Parse () has a ParseQuietly (); one is added where a caller needs it. A Parse () that never fails - one that reads what it
understands and skips the rest, as HTTP's CacheControl::Parse () - needs none.

The static name Parse () rather than a constructor taking text also says so at the call: the text is parsed, not converted (perhaps
implicitly) into a T.


### <a name="Options-structs"></a> Options structs: plain fields with their defaults, not optional\<T>

An Options struct - the settings a class or function takes, as `Variant::JSON::Writer::Options` - declares each field as its
own type, with its default written in:

```c++
struct Options {
    bool         fPrettyPrint{true};
    unsigned int fSpacesPerIndent{4}; // ignored where fPrettyPrint is false
};
```

So the declaration is the default and its documentation in one place, and code reads a field as it is.

A field is `optional<T>` only where unset means something no value of T can say: a default computed from other fields, or at
run time (not a constant expression), or inherited from elsewhere.

#### Laying settings over a base: With

Where callers start from a base - a named constant, a context's defaults - and change a setting or two, give the struct a
`With`: a `constexpr` member returning a copy with the given settings replaced. Where each field has its own type, one variadic
`With` takes them by type, in any order - as `Characters::Number::FloatToStringOptions` does:

```c++
struct FloatToStringOptions {
    Notation             fNotation{Notation::eGeneral};
    Precision            fPrecision{Precision::MaxSignificantDigits (6)};
    PunctuationSpecifier fPunctuation{Punctuation{}};

    template <typename... ARGS>
    constexpr FloatToStringOptions With (ARGS&&... args) const; ///< a copy, each argument's field (the one of its type) set to it
};

ToString (x, FloatToStringOptions::kRoundTrip.With (Notation::eScientific));                // a constant, one setting changed
ToString (x, options.With (Precision::FixedFraction (2)));                                  // some options, the precision given
ToString (x, FloatToStringOptions{.fNotation = Notation::ePlain, .fPrecision = Precision::FixedFraction (2)}); // every setting, by name
```

Where two fields share a type (two `bool`s), name the setting instead: `WithPrettyPrint (false)`. A struct its callers build
whole at their use needs no `With` at all.

`With` is a member function, not a constructor, so the struct stays an aggregate - it keeps designated initializers, and is
`constexpr` wherever its fields are. ICU's NumberFormatter is set up the same way (`with ().notation (...).precision (...)`).

The cost: an Options struct nested in a class cannot be the default argument (`= {}`) of that class's members while it has
default member initializers - g++ and clang refuse it, MSVC allows it, and the standard has not settled it. So such a class
declares the natural `Writer (const Options& options = {})` only where the compiler allows it, and two constructors elsewhere,
behind `qCompilerAndStdLib_default_member_initializer_needed_within_enclosing_class_Buggy` (Common/Private/CompilerAndStdLib_.h
has the details, and the errors):

```c++
#if qCompilerAndStdLib_default_member_initializer_needed_within_enclosing_class_Buggy
    Writer ();
    Writer (const Options& options);
#else
    Writer (const Options& options = {});
#endif
```

with the extra `Writer ()`'s definition behind the same `#if`. An Options struct at namespace scope, or a free function's, has
no such problem.

#### Rationale

An `optional` field keeps its default twice - in the documentation ("defaults to true"), and in the code that resolves it
(`value_or (true)`) - and the two drift; and each reader of the field must resolve it again. Nor does `optional` make a struct
constexpr where plain fields would not: `optional<T>` is usable in constant expressions only where T is. Before Stroika v3.0d25,
`Variant::JSON::Writer::Options` was all `optional` fields.

`With`, rather than constructors that merge option sets or convert from each field's type: a constructor makes the struct no
longer an aggregate, so designated initializers go; merging needs every field `optional`, so that "not given" differs from
"given, as the default"; and a converting constructor builds an options object unasked - `ToString (x, eFixedPoint)` compiles
by constructing one. `With` changes only what it is given, so a field never needs to say "not given".


### <a name="Comparisons"></a> Comparisons: spaceship operator (operator<=>), operator== etc…

Stroika types generally support the c++20 operator== and operator<=> semantics and operators.

Many types declare this with:
  ~~~
  static_assert (totally_ordered\<xxx\>)
  ~~~

Other templated types, the comparability depends on that of the templated types.

For example - for KeyValuePair<>
  ~~~
  static_assert (totally_ordered<KEY_TYPE> and totally_ordered<VALUE_TYPE> ==> totally_ordered<KeyValuePair<KEY_TYPE, VALUE_TYPE>>)
  ~~~

But for many classes, for example, 'set' containers, it matters if the function argument is an equality comparer, or ordering comparer, and the C++ comparison syntax does't make that distinction (less and equal are two functions objects
that have the same 'signature' but one 'works' in a std::set, but the other fails pretty badly).

Stroika uses a utility class template ComparisonRelationDeclaration<> and some related classes and functions and types, to annotate function objects
and some concepts to filter, so you can declare the type of comparison relation function.

NOTE - if you use 'three-way-comparers', there is no need for that, as their function signature is enough to automatically detect what they are.
<a href="https://github.com/SophistSolutions/Stroika/issues/1112">Stroika containers and concepts for equality comparosn etc should automatically convert/handle operator<=></a>

### Using T= versus typedef

C++11 now supports a new typedef syntax – using T=…. This is nearly the same as typedef in terms of semantics.

Stroika code will generally use the using T = syntax in preference to typedef for two reasons:

- The using = syntax is slightly more powerful, in that it supports defining derivative template typdefs.
- And more importantly, I believe it makes code more readable, because the type of INTEREST is the one being defined = which appears first. What it maps to is often more complicated (why we define the typedef) – and one can often ignore that detail (or skim it).

### Procedure name suffixes for string return type

The Windows SDK uses the convention of appending a W to the end of a function name that uses wide characters, and an A to the name that uses the current operating system locale for code page.

In C++ (and Stroika) – this convention is also generally unneeded, because of the availability of overloading.

Stroika generally avoids this issue by returning String classes nearly everywhere – which are Unicode based. But as the Stroika String classes uses the rest of the Stroika infrastructure – including thread interruption, it&#39;s sometimes inconvenient for some low level coding to use those String classes.

But you cannot overload on return types.

For this reason, a handful of Stroika APIs follow the convention of a suffix of:

- \_U for wstring return
- \_N for string return, being interpreted as the &#39;narrow SDK code page&#39;
- \_A for string returns which are guaranteed to be ASCII

### Magic Statics (Initialization)

Instead of using ModuleInit\<> - which Stroika used until 2.1b7, we now use
a combination of magic-inits, in most places, but occasionally call_once() with atexit().

This MAY not be a great idea. Its a little simpler, and will look more standardized to most eyes. But the ModuleInit<> mechaism trades off performace at startup for later performance not having to check if initialized. So not sure its a good switch.

<https://stackoverflow.com/questions/26759511/do-magic-statics-guarantee-that-right-side-is-executed-only-once>

Generally, when you have a shared bit of static content and are sure its only accessed after main, you can store it as:

```c++
namespace {
  mutex sMyMutex_;  // for example
}
```

But if this may be used before main,

```c++
namespace {
  mutex& sMyMutex_Get_ ()
  {
    static mutex sMyMutex_;
    return sMyMutex_;
  }
}
```

**Destruction order.** Statics are destroyed in the reverse order of their construction ([basic.start.term]), so a static is safe to use from another's destructor if it was constructed first. Make sure of that by having the holder use it while constructing, or by defining it as an `inline` variable in a header the holder's file includes first - C++17's replacement for ModuleInit\<> (Debug/Trace.inl does this, as does each XML provider's `kDefaultProvider`). That fails when the holder reaches its dependency indirectly - through an interface, a choice made at run time, or an object its caller supplies - and takes hold of it only later: then nothing orders the two. For that, what is held must keep alive what it needs (shared ownership), as XML schemas and documents do with their provider since Stroika v3.0d25 - or do not keep it in a static.

### <a name="Application-lifetime"></a> Application lifetime

Memory has **application lifetime** when it stays valid, unchanged and at the same address, until the program ends: in practice a string literal, or a `static constexpr` array - static storage duration, and never written. A Stroika API that keeps a pointer to text, rather than copying it, requires it:

- `String::FromStringConstant`, and `"..."_k`
- `Common::EnumNameText::FromStringConstant`, for a name too long to hold in place
- `Characters::FormatString<wchar_t>`, which views its text

A String's copies share what it points at, and can be kept anywhere, so "as long as anything uses it" means, in practice, until the program ends. Break the rule and the behavior is undefined: it may well seem to work.

Stroika can check one case at run time: `Execution::IsAddressReadOnlyApplicationLifetime` tells whether memory is in the main executable's read-only image, where its literals are (another module's image does not count - it can be unloaded). String's constructors from a string view use it to share a literal's text rather than copy it; `Execution::MayHaveApplicationLifetime` - false only where Stroika can tell the memory does not have application lifetime - checks the requirement in Debug builds.

Names say ApplicationLifetime in full (`IsAddressReadOnlyApplicationLifetime`); docs say "application lifetime" (`\pre s has application lifetime`).

### class/method Final

- It does very little good (helps optimization sometimes but also can needlessly limit programmer options later)
- It CAN serve as a bit of DOCUMENTATION about what is intended to be extended or not (but unfortunately its not a good fit for this because you cannot say 'generally intended not to subclass' - just 'may not').
- So – Stroika use of final is haphazard – used when its clearly not going to be extended in CASE it might help performance, but rarely otherwise).

### Final Singleton objects (kThe, sThe)

Singleton objects are a common pattern. Stroika doesn't use them a ton, but some - in two forms, each named for what it is.

#### kThe: a constant singleton

```c++
struct EOFException ... {
  static const EOFException kThe;
};
```

A `kThe` never changes, so threads share it freely. Make it `constexpr` (or `constinit`) where its type allows: it then exists
before any code runs. Otherwise it is constructed during static initialization, in an order C++ leaves unspecified across files -
so code that may run before `main ()` (another static's initializer) must not use it. The exceptions' `kThe`
(`EOFException::kThe`, `Thread::AbortException::kThe`, ...) are of this second kind: `std::exception`'s constructor is `constexpr`
only from C++26 (`__cpp_lib_constexpr_exceptions`).

#### sThe: a mutable singleton

```c++
class Logger ... {
  static Logger sThe;
};

Logger::sThe.Log (...);                         // use it
InternetMediaTypeRegistry::sThe = myRegistry;   // replace it - where its type allows that
```

An `sThe` is the one instance of a service, and its methods are internally synchronized: safe to call from any thread.

Where replacing it makes sense, assigning to it is how: `operator=` is the replace hook, so the type itself controls replacement
(validates, synchronizes, notifies). Such a type promises:

- assignment is internally synchronized - safe while other threads use `sThe`;
- work already under way finishes with the old value (typically the type holds a `shared_ptr` to its rep: each use copies it,
  and assignment swaps it);
- a copy of `sThe` is an ordinary value (for a `Ptr`, a handle to the same rep) - only assigning *into* `sThe` replaces the global.

An `sThe` is mutable for one of two reasons, or both: it is changed in place (timers added to `IntervalTimer::Manager::sThe`, an
appender set on `Logger::sThe`), or it is replaced whole (`DNS::sThe = DNS::NativePlatform::New (options)`, another resolver;
`AppTmpFileManager::sThe = AppTmpFileManager{...}`). Only replacing it is done by assigning to it, and only then does `operator=`
make the promises above. Where replacing makes no sense, `operator=` is deleted (`Logger`'s); where the type also serves for
objects of its own (an `IntervalTimer::Manager` made for one's own timers), `sThe`'s documentation says instead that it is not for
assigning to - replacing `IntervalTimer::Manager::sThe`'s rep would silently drop every timer in it.

Make an `sThe` `constinit`: give its type a `constexpr` default constructor. It is then constant-initialized - it exists before any
code runs - so it is safe before `main ()` too. State whose type has no `constexpr` constructor (a `filesystem::path`, a `Mapping`)
goes in a private rep, made on its first use. The API stays the same; only when that state is made differs - at first use, so a
program that never uses the service never pays for it (`AppTmpFileManager` creates no directory), and a failure making it is an
exception from that call, not a `std::terminate` from a static's initializer. Hold the rep:

- where `operator=` replaces it, by `shared_ptr`, under a `SpinLock`: each use copies the pointer, so work under way keeps the old
  rep, and assignment swaps it;
- where `operator=` is deleted, by a pointer set once, on first use, and never replaced - cheaper: no lock or copy per use;
- where the whole state is one pointer that needs no keeping alive (a container factory's function, a plain function pointer),
  in an `atomic`: replacing it is one store, and using it one load, with no lock - as the factories sit on every container
  constructor's path.

Where none of that is possible, it is constructed during static initialization, in unspecified order: document
`\pre Debug::AppearsDuringMainLifetime ()` on what uses it, and `Require` it. (`AppearsDuringMainLifetime ()`, itself a static, can
answer true wrongly, but never false wrongly, so such a `Require` never fires falsely.)

At exit, an `sThe` must outlive every thread that uses it (Stroika's `AllThreadsDeadDetector_` checks that no Stroika thread outlives
`main ()`). Where that is a risk, an `sThe` whose destructor does nothing - its rep left for the process's end - avoids the question.

`Get ()` / `Set ()` static methods are the older spelling of `sThe`, deprecated where Stroika had them (`InternetMediaTypeRegistry`
since v3.0d10, `SignalHandlerRegistry` since v3.0d21, the container factories' `Default ()` / `Register ()` since v3.0d26): `sThe`
and its `operator=` are the language's own spelling of "the global,
and replacing it", with no accessors to write.

#### An exception: Led's Get () singletons

Led's singletons (GDI's `Globals` and `IME`, `IdleManager`, `EmbeddedObjectCreatorRegistry`, `Led_URLManager`,
`CommandNumberMapping`) keep Led's own older pattern - a `Get ()` making the object on first use - each saying so where it is
declared. Some are polymorphic (an app installs its own `Led_URLManager` subclass), which an `sThe` of the base type could not hold.
Not central to Led's design, and not a pattern to copy.

### Concepts usage

Stroika templates make substantial use of concepts to help provide documentation about expectations and better error messages.

Since concepts are largely 'interfaces' and syntactically, cannot be confused with abstract class 'interfaces', Stroika uses the naming convention
of starting each concept with the prefix 'I'.

#### Rules for writing concepts

Each of these was learned from a bug (v3.0d25). A concept that breaks one usually still compiles - it just answers wrongly, or answers
differently in different places.

1. **A concept must be able to say no.** In short: test it with a type it should reject - a negative `static_assert` beside it.
   A requires-expression that calls an unconstrained template with a declared return type (a `T&&, ARGS...` forwarder returning
   String) is satisfied by every type, since only that template's body fails - with an `auto` return type, the call is a hard
   error instead (rule 5). Characters::IToString asked whether `Characters::ToString (t)` compiled, so until v3.0d25 it was true
   of everything - and the code that branched on it (shared_ptr's 'print the address' fallback) could never run.

2. **Depend only on what is fixed by the time the concept can be asked.** In short: never on something declared after it - asked
   too early, it answers "no", and keeps answering "no" for the rest of the file. Fixed means the type's own definition (its
   members, bases and traits), or a set declared before the concept - not an overload set, or specializations, declared later.
   The standard makes a changed answer ill-formed, no diagnostic required: g++ reports it ("satisfaction value of atomic
   constraint changed"); MSVC and clang (18 to 21, tested 2026-10-08) keep the first answer silently. If the set has to come
   later - IToString's ToStringDefaults overloads - test it in a helper defined after the last of them
   (Characters::Private_::HasToStringDefault_), put any static_asserts on it after that, and keep a g++ build of everything.

3. **One name per concept, and qualify it inside nested namespaces.** In short: do not reuse a concept's name in a nested
   namespace. Unqualified name lookup stops at the innermost scope that declares the name. StringBuilder.h once declared its own
   Characters::Private_::IToString; inside Private_, an unqualified IToString then meant that one in each translation unit that
   included StringBuilder.h first.

4. **The same answer in every translation unit.** In short: whatever a concept checks about a type must be visible wherever the
   type is. Declare it with the type itself - its ToString member, its std::formatter specialization - in its own header, never
   in an optional one. Otherwise inline code that branches on the concept (`if constexpr (IToString<T>)`) compiles differently
   in different translation units: an ODR violation the linker resolves silently. Likewise, do not ask about an incomplete type
   (a static_assert inside the class's own body); put such checks after the class.

5. **A constraint that passes can still compile a body.** In short: if a concept checks a call to a function returning `auto`,
   that function's body must compile for every type the concept lets through. Checking the call instantiates the body to learn
   its type, so if the body does not compile, the question is a hard error, not "no". Make the body work for everything the
   constraint admits, or tighten the constraint. Sequence's `operator<=>` requires
   three_way_comparable<T>, which a double satisfies, but its body assumed strong_ordering until v3.0d25 - and clang-15,
   checking Synchronized<Sequence<TimePointSeconds>>'s own `operator<=>` constraint, compiled it.

### Quietly

Most Stroika functions throw when they fail: Wait (), Parse (), DNS's GetHostEntry ()... Where failure is common rather than
exceptional, an API has a 'Quietly' twin - the suffix, last in the name: it does what the plain one does, but returns its failure
instead of throwing. It returns the answer or why not, an expected<T, E> (every ParseQuietly (), DNS's GetHostEntryQuietly ()) - and
then the plain one is ThrowIfFailed of it - or, where there is no why worth saying, an optional<T> or a status (WaitQuietly ()).

### Deprecating old APIs

#### Use [[deprecated()]]

For many APIs (e.g. member functions) - we annotate the API with a deprecated attribute, and document the new API to be used instead.
We try to keep these around til the major version switch (e..g til we switch from 2.1b9 to 2.1rc, or 3.1a, to 3.1b, etc).

#### Use inline namespaces

For large sections of code which may change (e.g. the ORM or SQL APIs), we may version the entire API section with
inline namespaces

```c++
namespace Stroika::Foundation::Database::SQL:: inline v1 {
  // just add the inline v1 and a new section :v2 (to test backward compatabilty works)
  // Maybe provide #define to control if v1 or v2 is the default? Or maybe just quick test run
  // that all builds with one inline and then swtich to the other and require users to switch to explicitly add the 'v1'/v2 (and default to v2).
}
```

### Cosmetic Hint Macros

#### nonvirtual

```c++
struct b {
    virtual void f (){};
};
struct d : b {
    void f (){};
};
```

for this C++, f is really 'virtual'. It would be best if the compiler
warned that there was no 'override' directive, but at least some
compilers dont do that.

So when you see a function declaration WITHOUT a virtual or override, its not clear if that function is virtual or not.

Stroika uses the CONVENTION (sadly unenforced by the compilers)
of using the macro nonvirtual as a hint/reminder that the given function
is NOT virtual (not even implicitly because the base contains a virtual
with the same signature).

#### Stroika_ATTRIBUTE_NEVER_DESTROYED

```c++
Stroika_ATTRIBUTE_NEVER_DESTROYED static const RegularExpression& kWS_ = *new RegularExpression{"\\s+"sv};
```

A static is destroyed at exit, after main returns - but code can still run then (another static's destructor, a trace
or log line written at exit), and it must not use a static already destroyed. So a static such code may use is made
with new and never deleted. That looks like a leak, and is not one: the macro, which expands to nothing (as nonvirtual
does), says so where the static is declared. Nor do leak checkers report it - the static's reference still points to it.


### Range-based for loop (auto)

I really have NO IDEA what is best here. I've searched alot and found no clear guidance. But consistency appears a virtue, so I've come up with a policy and documented. Its NOT ALWAYS right, just a good default

This form makes clear the 'c' in the loop is readonly and just examined in the loop.
~~~c++
for (const auto& c : container) {...}     // this is used most of the time OR
for (const String& c : container) {...}   // assuming String is the value_type of the container
~~~

Using the explicit name just makes it a little easier sometimes to see in the code where 'c' is used what its type is.

When the 'c' value will be modified in place, or if I KNOW size is small/basic type, I may use
~~~c++
for (auto c : container) {...}    // OR
for (String c : container) {...}  // assuming container is container of <String>
~~~

I cannot see the utility - except maybe in templated code where you may want to forward values, things like
~~~c++
for (auto&& c : container) {...}    // why except maybe

for (auto&& c : container) { someapi (forward<T> (c)); }
~~~

NB - use of auto& c won't work with Stroika Iterator<> classes (since operator* returns const reference only as we don't allow updating containers by fiddling with the iterator only.
~~~c++
for (auto& c : container) {...}    // WONT WORK WITH STK ITERABLE<>
~~~

