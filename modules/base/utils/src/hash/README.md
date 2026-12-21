# mlibs.hash

FNV-1a, once for the whole repository: the determinism hashes tests pin, content hashes (a display list, a surface, a frame's inputs), cache keys and generated ids. And SHA-256 (FIPS 180-4) and SHA-1 where another tool states a digest: a pinned download, a release's checksums, the sources a probe compiled, a WebSocket handshake's accept key — `mlibs::hash::sha256_hex(bytes)`, `sha1(bytes)`, or `Sha256().bytes(…).hex()` in pieces. An independent component (D-55): the standard library only.

```cpp
import mlibs.hash;

mlibs::hash::Fnv1a h;
h.text("frame").u64(17).f32(0.5f);
std::println("{}", h.hex());                       // what a test pins
const auto key = mlibs::hash::fnv1a(path);            // a stable key from a name
const auto id = mlibs::hash::fnv1a32("file.cpp:12");  // a short generated id
```

- **FNV-1a over bytes** (offset basis `0xcbf29ce484222325`, prime `0x100000001b3`) is what every pinned hash in openmui is: the same value on every platform and compiler. `byte`, `bytes`, `text`, `str` (the bytes and the length, one string of a sequence), `u64`, `i64`, `f64`, `f32` (its bits widened to eight bytes) and `le` (a value's low bytes): numbers go in as little-endian bytes, so a hash never depends on the machine's byte order.
- **Two other ways in, named apart:** `word` folds a whole value in with one multiply (quicker, for keys kept in memory and running checksums; not the FNV-1a of its bytes), and `object` hashes an object's own bytes (for types without padding).
- **FNV-1a 32** (`Fnv1a32`, `fnv1a32`) for short generated ids.
- **SHA-256 and SHA-1** (`sha256`, `sha256_hex`, `sha1`) for digests other tools compare with: a file's `sha256sum`, a picture's digest in a report, a WebSocket handshake's accept key (RFC 6455 names SHA-1). Identity and integrity only, never secrets; FIPS 180's examples and RFC 6455's are checked in the test.

- **An append-only chain** (`Chain`, `verify`, `Head`): each entry's link holds the SHA-256 of the previous link's hash, its index (eight little-endian bytes) and the entry's SHA-256 (`link_hash`). Bytes in, links out, no domain: a fact book, an asset manifest or a train's record keeps its entries as it likes, and the head (count and last hash) is what a reader keeps, signed by the writer. `verify` finds, at the first place it went wrong, an entry changed (`altered`), entries or links in another's place (`reordered`), a link that does not follow from the one before (`forged`), the end cut off or the whole rewritten after the head was taken (`truncated`), more than the head counts (`extended`) and entries and links of different numbers (`unmatched`), each with a sentence that says what to do; `Chain::resume` carries on from links kept elsewhere only if they verify (`tests/hash/chain_test.cpp`). A record that is text keeps a link or a head as 64 hex digits (`hex`, `digest_of_hex`) and a break's fault as its word (`fault_name`); meng.agent's book of facts is the first such record.

FNV's own reference vectors are checked at compile time (`static_assert`) and in `tests/hash_test.cpp`, with each way a value goes in written out by hand. `mlibs.testing` hashes with this package, so those tests use plain checks.

A package does not write its own FNV-1a: the lint rule `hash` points it here.

The package and public import are `mlibs.hash`.