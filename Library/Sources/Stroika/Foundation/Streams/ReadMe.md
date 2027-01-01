# Stroika::[Foundation](../)::Streams

This folder contains all the Stroika Library [Foundation](../)::Streams source code.

## Overview

A stream is a sequence of elements made available over time: usually `std::byte` or `Character`, but any copyable type.
An input stream is read, an output stream written, and an input-output stream both - in one of two quite different ways
(see "Input-output streams: two kinds", below).

- **A blocking API, with no mode.** Every read blocks until it has data - unless that one call asks not to. Nothing
  switches a stream into a non-blocking mode, as Berkeley sockets' `O_NONBLOCK`, Java NIO's `configureBlocking` or Rust's
  `set_nonblocking` do, so code never meets a stream that behaves otherwise than it was written for. So:
  - You write plain blocking code - far simpler to write, read and debug, with the state of an operation on the stack.
  - It is safe to cancel: a blocked read is a cancellation point - aborting its thread (`Execution::Thread::Ptr::Abort ()`)
    ends it, with `Thread::AbortException`.
  - Code given a stream never has to handle both behaviors. Only a stream's implementer (its rep) handles both.
  - When you need non-blocking, it is there, per call: `ReadNonBlocking ()`, or `Read (..., eDontBlock)`, returns
    `expected<span, EWouldBlock>` - would-block is the error side, other failures still throw.
- **Smart pointers.** A stream is made by a `New ()` and used through a `Ptr`: copying a `Ptr` copies a reference to the
  same stream, sharing its data and its offset. When its last `Ptr` goes, the stream is destroyed, and it releases what it
  holds (e.g. a file stream closes its file) - so a caller need not call `Close ()`.
- **Offsets count elements** - bytes in a stream of `byte`, characters in a stream of `Character`.

## Input-output streams: two kinds

An `InputOutputStream::Ptr` is an input stream and an output stream in one object. Its two sides are related in one of
two quite different ways - which look the same in code, so code written for one kind is easily wrong for the other:

|                               | Connected: one sequence of data                                                     | Separate: two streams                                                   |
| ----------------------------- | ----------------------------------------------------------------------------------- | ----------------------------------------------------------------------- |
| Examples                      | `MemoryStream`, `SharedMemoryStream`                                                | `IO::Network::SocketStream`, `Cryptography::SSL::SocketStream`          |
| A read returns                | what was written - by you, or by another thread                                     | what the peer sent - never your own writes                              |
| A read at the end of the data | `MemoryStream`: EOF, until more is written; `SharedMemoryStream`: waits for more    | waits for the peer to send more (EOF once the peer closes its side)     |
| Offsets                       | the read and write offsets are positions in the same data                           | unrelated: each counts its own side                                     |
| Seeking                       | yes                                                                                 | no                                                                      |
| `CloseWrite ()`               | no more is coming: a reader at the end gets EOF (`SharedMemoryStream` stops waiting) | a half close: the peer reads EOF, and you can still read its reply      |

## Examples

  ~~~
  // Read a text file, line by line (decoded by its byte order mark, else as UTF-8)
  for (String line : BinaryToText::Reader::New (IO::FileSystem::FileInputStream::New (path)).ReadLines ()) {
      ...
  }

  // Write a VariantValue to a file, as JSON
  Variant::JSON::Writer{}.Write (v, IO::FileSystem::FileOutputStream::New (path));

  // Read a stream a block at a time - at least one element per read (perhaps fewer than asked), an empty span at EOF
  byte buf[1024];
  for (span<byte> r = in.ReadBlocking (span{buf}); not r.empty (); r = in.ReadBlocking (span{buf})) {
      ...
  }

  // Read what a socket has, without waiting
  byte buf[1024];
  if (auto r = socketStream.ReadNonBlocking (span{buf})) {
      // *r: the bytes read - empty at EOF
  }
  else {
      // nothing has arrived yet (r.error () is EWouldBlock)
  }
  ~~~

## Reading ([InputStream.h](InputStream.h))

- `ReadBlocking (span)` returns at least one element - perhaps fewer than asked - or an empty span at EOF.
  `ReadAll ()` reads to EOF, `ReadLines ()` reads text by line, `ReadRaw<T> ()` reads binary records.
- A [StreamReader](StreamReader.h) has the same API, with significantly better performance: make one of the stream, and read
  through that.
- Reach first for `ReadBlocking ()` - and `SeekBlocking ()` to seek: plain blocking code is the simplest to write, read
  and debug, and it returns the span itself, with no `expected` to unwrap. A read has two other spellings, each for a
  reason: `ReadNonBlocking ()`, for code that must not wait, and `Read (span, blockFlag)`, for code that passes on its
  caller's choice, as a wrapper stream does (with only the named forms, it would have to branch on the flag). A seek has
  the same three: `SeekBlocking ()`, `SeekNonBlocking ()` and `Seek (..., blockFlag)`.
- EOF is an ordinary return (an empty span). `EOFException` means the data ended where it must not: a compressed stream
  cut off, a record half read. Other failures (an I/O error, a decryption error) throw.
- `AvailableToRead ()`: how many elements a read can return without blocking - 0 at EOF, nullopt if not known.
  `RemainingLength ()`: elements left to the end, where that is known.
- For many small reads, `StreamReader` buffers ahead and is much faster. To read a stream that cannot seek (e.g. a socket)
  through a `StreamReader`, construct it with `StreamReaderSupport::Options{.fSynchronizeToUnderlyingStream = false}`. The
  reader can then peek, seek back a short way (up to `fLookBack` elements), and read lines (`ReadLine ()`), all from what
  it has already read ahead; it leaves the stream wherever that read-ahead got to.

## Writing ([OutputStream.h](OutputStream.h))

- `Write ()` blocks until it has written every element: there is no partial or non-blocking write (#1130).
- A stream flushes itself when it is closed or destroyed, so you need not call `Flush ()`. But it is good practice to call
  `Flush ()` or `Close ()` when you are done: they throw a failure (a full disk, a peer gone), where a destructor's flush
  can only suppress it - it shows only in the log.

## Seeking ([Stream.h](Stream.h), "Seeking", has the full rule)

- `IsSeekable ()`: a file and a `MemoryStream` can seek; a socket, a pipe and a decompressing stream cannot.
- A seekable stream's offsets run from 0 to its length. A `Seek ()` to a target outside that throws `range_error`, at the
  `Seek ()`, leaving the offset unchanged - every stream checks the target before it moves. Other failures in a seek (an
  I/O error) promise nothing about where the offset is left.
- To seek in a stream that cannot: `ToSeekableInputStream::New (in)` keeps what it reads, so it can go back. It keeps all
  of it - or, with `{.fLookBack = n}`, only the last n elements, enough for a reader that goes back only a short way (e.g.
  a decompressor).
- A seek can wait for data (a stream made seekable reads ahead to its target), so `SeekNonBlocking ()` reports
  would-block as reads do.

## Kinds of streams

- **In memory:** `MemoryStream` (write, then read it back), `SharedMemoryStream` (a pipe between threads),
  `ExternallyOwnedSpanInputStream`, `IterableToInputStream`.
- **Files and sockets:** `IO::FileSystem::FileInputStream` / `FileOutputStream`,
  [IO::Network::SocketStream](../IO/Network/SocketStream.h), [Cryptography::SSL::SocketStream](../Cryptography/SSL/SocketStream.h).
- **Text:** `BinaryToText::Reader` decodes bytes into `Character`s; `TextToBinary::Writer` encodes them. Formatting text
  is not a stream's job.
- **Wrappers:** `BufferedInputStream`, `BufferedOutputStream`, `InputSubStream` (a range of another stream),
  `LoggingInputOutputStream`.
  `Close ()` on a wrapper closes the stream it wraps. Letting a wrapper go (destroying it, or `reset ()` on its last
  `Ptr`) only drops its own `Ptr` to that stream, which stays open while anything else holds a `Ptr` to it. So to stop
  using a view into a stream that continues (e.g. an `InputSubStream` over a connection), let it go rather than closing it.
- **Transforms:** [DataExchange::Compression](../DataExchange/Compression/) (Deflate, GZip, ZStd) and
  [Cryptography::Encoding](../Cryptography/Encoding/OpenSSLCryptoStream.h) (encryption).
- **std iostreams:** `iostream::InputStreamFromStdIStream`, `iostream::OutputStreamFromStdOStream`.

## Thread safety

- By default a stream is used by one thread at a time, like a std container: the `Ptr` follows the C++ standard's rules,
  and the stream behind it is not internally synchronized - Debug builds assert on overlapping use.
- `New (eInternallySynchronized, ...)` (most streams have one) puts a mutex around each of the stream's calls, so threads
  can share it. It locks that stream's calls only - not a stream it reads from or writes to. `SharedMemoryStream` is
  internally synchronized by default.
- @see [Thread-Safety.md](../../../../../Documentation/Thread-Safety.md), "The InternallySynchronized stream wrappers".

## Writing a stream

This is a large difference from std iostreams, where writing a stream of your own (a `std::streambuf`) is notoriously
hard. Here an input stream is a handful of plain virtual methods - `Read`, `GetReadOffset`, `IsSeekable`, `CloseRead`,
`IsOpenRead` (and `SeekRead` if it can seek, `AvailableToRead` if it cannot) - and an output stream likewise.

Derive a rep from `InputStream::IRep<T>` (or `OutputStream::IRep<T>`, or both), and return a `Ptr` to it from your
`New ()`. The `Ptr` checks the preconditions (open, a non-empty buffer), so the rep need not. Its contract (the IRep
docs in [InputStream.h](InputStream.h) and [OutputStream.h](OutputStream.h)):

- `Read (span, blockFlag)` returns at least one element, or an empty span only at EOF. With `eDontBlock`, rather than
  wait it returns `unexpected<EWouldBlock>` - it never throws `EWouldBlock`.
- A read that blocks is a cancellation point: it must end when its thread is aborted.
- `SeekRead ()` only if `IsSeekable ()`: an offset outside the stream throws `range_error`.
- A stream that cannot seek must override `AvailableToRead ()` (the default reads, then seeks back).

## Compared with other stream libraries

|                       | Stroika                               | std iostreams            | .NET                               | Java                                    | Rust                                   |
| --------------------- | ------------------------------------- | ------------------------ | ---------------------------------- | --------------------------------------- | -------------------------------------- |
| Non-blocking reads    | per call - no mode                    | none                     | async methods (`ReadAsync`)        | NIO: a channel mode (`configureBlocking`) | a mode (`set_nonblocking`)             |
| Would-block reported  | `expected<..., EWouldBlock>`          | -                        | -                                  | NIO: a read of 0                        | `ErrorKind::WouldBlock`                |
| Cancel a blocked read | abort its thread                      | no                       | async methods (`CancellationToken`) | NIO: an interrupt closes the channel    | no                                     |
| Errors                | exceptions                            | state flags, or exceptions | exceptions                        | exceptions                              | `Result`                               |
| Text                  | a stream of `Character`, through the `BinaryToText::Reader` / `TextToBinary::Writer` adapters | the same stream, formatted | `TextReader` / `TextWriter`      | `Reader` / `Writer`                     | bytes; `read_to_string`, `lines`       |
| Seek past the end     | `range_error`                         | allowed (a file)         | allowed                            | allowed                                 | allowed                                |
| A stream variable is  | a shared `Ptr` (reference)            | the stream, not copyable | a reference                        | a reference                             | the stream (owned)                     |

## Not yet

- Non-blocking writes (#1130).
- A deadline for a blocking read or write - per thread (#1354, planned for 3.0d27).
