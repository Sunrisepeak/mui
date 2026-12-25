# mlibs.memory

The frame arena (no heap allocation in the steady state), generational handles and slot maps (stale handles are detected, not dereferenced), and `FunctionRef`. The standard library only.

```cpp
import mlibs.memory;
```

- `SlotStorage<T, H, InitialGeneration>` is the one slot and free-list owner; `SlotKey<Tag>` has a 32-bit index and a 64-bit generation (from 1); `SlotMap<T, Tag>` keeps `Handle<Tag>` (32 + 32 bits). At generation exhaustion a slot is retired for good, never wrapped.
- A limit bounds materialised slots, vacancies and retired ones included; it neither preallocates nor budgets bytes. Queries and traversal allocate nothing; handles stay stable while references may move.
- `try_insert(factory, capacity_error)` previews the handle, then calls `factory(handle)`. A full storage returns the error without calling it; a factory's failure leaves the storage unchanged. The factory may read the storage and must not mutate, swap, move or destroy it.
- Copies give independent staging states and `noexcept swap` publishes one on the owning thread. A moved-from storage is empty and keeps its limit.
- Mutation needs one owning thread or outside synchronisation. Traversal visits live slots in index order; erasing the current one is allowed, inserting or swapping is not.
- Keys are local to a storage, not global capabilities: a copy holds the same keys, a moved-from storage begins anew. A registry adds its own identity where keys must be told apart.

Run `mcpp test -p mlibs.memory`.
