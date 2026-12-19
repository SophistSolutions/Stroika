# Stroika Library [Foundation](../)::Cache

This folder contains all the Stroika Library [Foundation](../)::Cache source code.

Cache objects are used to store data that can be otherwise reconstructed. The
purpose of a cache is to provide quick access to data - to avoid having to
recompute (or fetch) it. The difference between the different kinds of caches
revolve around what strategy they employ to throw items away, and to identify
what items are cached.

## Which cache to use

| Cache | Use it for | Finds an element by | Throws away | Storage, threads |
|---|---|---|---|---|
| [InlineCache](InlineCache.h) | A handful of elements (e.g. 1-4) a thread looks up constantly: a function called often, frequently with the same few inputs in a row | A test you pass: an exact match, or e.g. "this moment is in the span" | The oldest added - a lookup changes nothing | Held inline, no allocation; one thread only (a thread_local); its elements destroyed at the thread's exit |
| [LRUCache](LRUCache.h) | Many elements, found by key | Key: equality, optionally hashed | The least recently used - a lookup refreshes | On the heap; optionally internally synchronized |
| [TimedCache](TimedCache.h) | Elements that go stale with time | Key | Those older than a maximum age (since added, or optionally since last used), or past their expiry. Also the older CallerStalenessCache, whose allowed age is given at each lookup | On the heap; optionally internally synchronized |

Other:

- Memoizer - [Memoizer.h](Memoizer.h)

  Cache (expensive) computation results transparently, using one of the Stroika cache types as a backend/plugin.

- BloomFilter - [BloomFilter.h](BloomFilter.h)

  a Bloom filter is a probablistic set, which returns either "probably in set" or "definitely not in set"

- [Statistics.h](Statistics.h)

TODO:

- PROBABLY add a front-end to memcached, redis!!! Maybe it look like a stroika cache object!
