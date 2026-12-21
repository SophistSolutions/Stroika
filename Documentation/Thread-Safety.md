# Thread Safety {#Thread-Safety}

Stroika classes respect several different levels of thread safety:

## Principle

- <a href='#C++-Standard-Thread-Safety'>C++-Standard-Thread-Safety</a>
  
  This is by FAR the most common, and represents how the C++ standard library approaches thread safety.

- <a href='#Internally-Synchronized-Thread-Safety'>Internally-Synchronized-Thread-Safety</a>

  Certain utiltiies that are meant for sharing data between threads, manage their state/synchronization
  fully internally.

- <a href='#C++-Standard-Thread-Safety-For-Envelope-But-Ambiguous-Thread-Safety-For-Letter'>C++-Standard-Thread-Safety-For-Envelope-But-Ambiguous-Thread-Safety-For-Letter</a>

  Standard C++ thread safety for the envelope, but whether underlying shared rep is synchronized depends on how that rep was allocated.


## Less Common


- <a href='#C++-Standard-Thread-Safety-For-Envelope-Letter-Internally-Synchronized'>C++-Standard-Thread-Safety-For-Envelope-Letter-Internally-Synchronized</a>

- <a href='#C++-Standard-Thread-Safety-For-Envelope-Plus-Must-Externally-Synchronize-Letter'>C++-Standard-Thread-Safety-For-Envelope-Plus-Must-Externally-Synchronize-Letter</a>

- <a href='#Thread-Safety-Rules-Depends-On-Subtype'>Thread-Safety-Rules-Depends-On-Subtype</a>

## Writing such code

- <a href='#Writing-Internally-Synchronized-Code'>Writing internally synchronized code</a> - the habits for code that
  shares state between threads





---

## <a name='C++-Standard-Thread-Safety'>C++-Standard-Thread-Safety</a>

From [ http://www.open-std.org/JTC1/SC22/WG21/docs/papers/2013/n3690.pdf section 17.6.5.9 /3 ]

> A C++ standard library function shall not directly or indirectly modify objects (1.10) accessible by threads other
> than the current thread unless the objects are accessed directly or indirectly via the function's non-const arguments, including this.

So basically this means you can call multiple read operations on the object without concern (threadsafe), but mixing read and write
must be somehow externally synchronized (suggestion - see Execution::Synchronized<>, or std::mutex<>)

_Most_ Stroika code follows this principle.

_Most_ such Stroika classes also protect their internal representation integrity with Debug::AssertExternallySynchronized in Debug builds


#### Examples:
  - Characters::String


---

## <a name='Internally-Synchronized-Thread-Safety'>Internally-Synchronized-Thread-Safety</a>

Callers can freely mix readers and writers. The class automatically
manages assuring maintainance of a consistent internal state.

Note also that this automatic synchonization MAY be maintained using mutexes,
or possibly via transactional memories, or other techniques.

#### Examples:
  - Execution::BlockingQueue
  - template <> class Cache::SynchronizedLRUCache
  - Execution::Logger

---

## <a name='C++-Standard-Thread-Safety-For-Envelope-Letter-Internally-Synchronized'>C++-Standard-Thread-Safety-For-Envelope-Letter-Internally-Synchronized</a>

This (the envelope 'Ptr' class) has all the constraints of <a href='C++-Standard-Thread-Safety'>C++-Standard-Thread-Safety</a>.

The underlying rep stream is internally synchronized, so it can be used safely from multiple threads, without any additional checking/worries.

#### Notes
  - Because the envelope follows C++-Standard-Thread-Safety, constness of its methods follows the implied thread safety rules

#### Examples:
  - Execution::Thread

---

## <a name='C++-Standard-Thread-Safety-For-Envelope-Plus-Must-Externally-Synchronize-Letter'>C++-Standard-Thread-Safety-For-Envelope-Plus-Must-Externally-Synchronize-Letter</a>

This (the envelope 'Ptr' class) has all the constraints of <a href='C++-Standard-Thread-Safety'>C++-Standard-Thread-Safety</a>.

Plus, the caller must somehow arrange to synchonize access to the underlying object pointed to by the Ptr. So if the underlying object (e.g. Stream) is shared (more than one thread accessing a copy of its rep)
the caller must somehow synchonize those accesses.

Typically the rep will check via Debug::AssertExternallySynchronized.

#### Notes
  - Because the envelope follows C++-Standard-Thread-Safety, constness of its methods follows the implied thread safety rules

---

## <a name='C++-Standard-Thread-Safety-For-Envelope-But-Ambiguous-Thread-Safety-For-Letter'>C++-Standard-Thread-Safety-For-Envelope-But-Ambiguous-Thread-Safety-For-Letter</a>

This (the envelope 'Ptr' class) has all the constraints of <a href='C++-Standard-Thread-Safety'>C++-Standard-Thread-Safety</a>.

This threadsafety means the object is:
  - <a href='#C++-Standard-Thread-Safety-For-Envelope-Letter-Internally-Synchronized'>C++-Standard-Thread-Safety-For-Envelope-Letter-Internally-Synchronized</a> OR
  - <a href='#C++-Standard-Thread-Safety-For-Envelope-Plus-Must-Externally-Synchronize-Letter'>C++-Standard-Thread-Safety-For-Envelope-Plus-Must-Externally-Synchronize-Letter</a>

You just cannot tell which based on the type itself (you need to know the type of the underlying contained letter object).

If or the type of synchronization required on the underlying 'letter' or 'rep' depends on the source of that object. See the OBJECT::New () static method used to construct that
shared rep object.

#### Examples:
  - template <typename ELEMENT_TYPE> class InputStream<ELEMENT_TYPE>::Ptr

    The underlying shared part of the input stream could be internally synhconized or not, depending on how it was created.

---

## <a name='Thread-Safety-Rules-Depends-On-Subtype'>Thread-Safety-Rules-Depends-On-Subtype</a>

For this abstract class, the thread safety rules are left ambiguous. The type of synchronization required for this object depends on the (concrete) subtype.

Depending on the subclass, this might be:
  - <a href='#C++-Standard-Thread-Safety'>C++-Standard-Thread-Safety</a> OR
  - <a href='#Internally-Synchronized-Thread-Safety'>Internally-Synchronized-Thread-Safety</a>

#### Examples:
  - template <typename ELEMENT_TYPE> class OutputStream<ELEMENT_TYPE>::_IRep;

    Some sub-types will be internally synchronized, and others C++-Standard-Thread-Safety

---

## <a name='Writing-Internally-Synchronized-Code'>Writing internally synchronized code</a>

Code that shares state between threads - an internally synchronized class, or a thread working beside its owner - gets
its locking right more easily than its timing. Each habit below would have prevented a real Stroika bug
([#1205](https://github.com/SophistSolutions/Stroika/issues/1205) has their stories).

### Shared state and its lock

- **Keep shared state in an `Execution::Synchronized`** - and state sharing an invariant (two lists that must agree) in
  ONE, of a struct: `Synchronized<State_>`. With more than one lock, write their order beside them.
- **Name every lock.** Read the whole value with `load ()`, write it with `store ()`, and for several steps - a check
  and the action it decides - hold one named lock object, in a block of its own:
  ```c++
  {
      Synchronized<Mapping<String, int>>::WriteLock counts = fCounts_.rwget ();
      if (counts->ContainsKey (k)) {
          counts->Add (k, n);
      }
  }
  ```
  Each `load ()` and `store ()` is a lock of its own, so `s.store (s.load () + 1)` loses any update another thread makes
  between its read and its write; `++s.rwget ().rwref ()` cannot, as it holds one lock throughout.
- **Never lock a Synchronized again while holding it**, in any mode - a second read lock on a `std::shared_mutex` is
  undefined behavior (on Windows, a deadlock once a writer waits). Debug builds assert it. `RecursiveSynchronized` is
  the last resort, for re-entry by design.
- **A read lock means no writes** - not even a "harmless" one: a cache that erased an expired entry under its shared
  lock freed it twice when two readers found it.
- **A `Synchronized<shared_ptr<T>>` guards the pointer, not the object**: under a read lock, `->` still reaches a
  non-const `T`. Choose by what is shared: not shared, `Synchronized<T>`; shared but never changed in place,
  `Synchronized<shared_ptr<const T>>` (a writer swaps in a new one); shared and changed in place,
  `shared_ptr<Synchronized<T>>`, so all its sharers share its lock.

Synchronized.h has tables for choosing among its kinds, and for reading then writing what that read decided.

### Holding a lock

- **Never block while holding a lock**: no waiting for a thread to finish, no waiting for another lock or an event, and
  no calling user code (a callback) or another component - any of which may need the lock you hold. Gather what the
  call needs under the lock, release it, then make the call. Watch for the waits that hide: a `Thread::CleanupPtr`
  waits for its thread when it is destroyed, so letting one go out of scope - or assigning over it - while holding a
  lock waits for that thread under the lock.
- **Re-check after re-locking**: never write back a copy taken before the lock was released - look it up again. A timer
  removed while its callback ran came back that way.
- **Locks are not fair.** No standard mutex - nor a `Synchronized` built on one - gives the lock to the thread that has
  waited longest: a thread that releases it and at once takes it again wins nearly every time, as the waiting thread must
  first be woken. So a loop that does nothing but call a locked method can keep another thread out for minutes. Pace such a
  loop, as a real poller is paced - a brief sleep between calls. A test reading a database in such a loop, while another
  thread added to it, ran for an hour on a CI runner.
- **A recursive mutex only where re-entry is by design.** Code re-entered while it holds its lock may find its own state
  half-changed, so prefer a plain mutex: lock at the public entry points, and call unlocked helpers inside. Use a
  recursive one where the locked code calls back into itself by design, and say why beside it - e.g. the
  InternallySynchronized stream wrappers (below), and the internally synchronized Database::Document reps.

#### The InternallySynchronized stream wrappers

`Streams::InternallySynchronizedInputStream::New<REP> (...)` (and its Output and InputOutput siblings) makes a subclass
of the stream's rep, overriding each method to lock, then call the rep's own. The rep's methods call its other methods
(`Require (IsOpenRead ())`, a `CloseWrite` that checks `IsOpenWrite ()`); those are virtual, so they come back through
the wrapper and lock again on the same thread - so its mutex is recursive. The re-entry is only a stream calling its
own methods, the same code it runs single-threaded, never another object's callback. The design costs nothing unless
a stream is made internally synchronized, which is rare.

Rejected, and why:
- **Composition** - the wrapper holds the stream and forwards to it, so the stream's own calls never reach the lock,
  and a plain mutex would do: a special Ptr's extra methods (`BufferedOutputStream::Ptr::SetBufferSize`, `Abort`)
  reach their stream by downcasting the Ptr's rep, which would then be the wrapper.
- **Locking in the Ptr**, around each call into the rep: a check on every call of every stream, for a rare case.
- **Reps never calling their own virtual methods**, so a plain mutex would do: a convention across every rep that
  nothing enforces - a rep that breaks it deadlocks again.

The wrapper cannot know a rep's own virtual methods, beyond its stream interface's - those a special Ptr's extra methods
call, as above - so it does not lock them. The Output wrapper's rep, `InternallySynchronizedOutputStream::Rep`, is public
for this: a rep with such methods makes its internally synchronized form a class derived from it, which overrides each of
them to hold the wrapper's lock, from `_GetCriticalSection ()` - the same lock, or they would not exclude the stream's
other calls. `BufferedOutputStream::New (eInternallySynchronized, ...)` does.

The InputOutput wrapper takes one lock for every call by default, so a `Read` waiting for data holds it, and another
thread's `Write` waits till that `Read` returns. A rep whose read and write sides share no state - a socket's - asks for
`FullDuplexOptions`: each side then has its own lock, and the calls about the whole stream (`CloseRead`, `CloseWrite`,
`IsSeekable`) take both, through `std::scoped_lock`, which cannot deadlock taking two. `SocketStream::New
(eInternallySynchronized, ...)` does. It cannot be the default: the wrapper cannot tell whether a rep's two sides share
state - a `MemoryStream`'s do.

### Threads and cancellation

A Stroika thread can be canceled - aborted, by `Thread::Ptr::Abort ()` - which standard C++ offers only as a
`std::stop_token` that the thread's own code must check. An abort is cooperative: the aborted thread throws
`Thread::AbortException` at its next cancellation point - a function, usually one that blocks, that checks for an abort:
`Sleep`, a `WaitableEvent` or `BlockingQueue` wait, socket and stream reads and writes (each documented ***Cancellation
Point***). Code with a long loop of its own calls `Thread::CheckForInterruption ()` in it. Thread.h has the details.

- **Code a thread runs expects an `AbortException` at each cancellation point**, and unwinds cleanly from it: its locks
  held as lock objects, which release as they unwind, and no shared state left half changed.
- **Locking a mutex is not a cancellation point** - nor is a `std::condition_variable` wait - so a thread blocked on a
  lock cannot be aborted out of it. That is why waiting for a thread that may need a lock you hold deadlocks, even if
  you abort the thread first.
- **A wait that must not throw** - in a destructor, or a `noexcept` `Remove` - uses `std::condition_variable`:
  `Execution::ConditionVariable`'s waits are cancellation points.
- **A thread cannot wait for itself**: a stop-and-wait path its own callbacks can reach checks whether it is that
  thread, and then only aborts. `Thread::Ptr`'s waits require that they are not called on the thread they wait for.
- **Declare a thread member last**, so it is destroyed first - before what its thread uses. It is constructed last too,
  so everything its thread reads - a callback into its owner - is set up in the member initializers before it, never in
  the constructor body.

### Callbacks

- **Every callback registry says what unregistering guarantees** - whether removing a callback waits for a call under
  way - and tests both removing one while it runs and removing one from inside it. `Execution::CallbackRegistry` gives
  the usual answer: callbacks are called holding no lock, and `Remove` waits for a call under way, except from within it.

### State a const method changes

Concurrent `const` calls are safe (<a href='#C++-Standard-Thread-Safety'>C++-Standard-Thread-Safety</a>), so anything a
`const` method changes is shared state:
- a cache, or a third-party object reused across calls - held as its library documents it thread-safe (a Xerces
  grammar pool shared by parsers needs `lockPool`);
- a copy-on-write rep's "am I the only owner?" check, which must be an acquire;
- a Debug-only counter in a rep that copies share, which must be atomic.

### Checking

ThreadSanitizer finds what review misses: CI's full runs include a ThreadSanitizer job, as do the release regression
runs.
