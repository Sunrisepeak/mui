# mlibs.features

A feature selects one of two mutually exclusive module partitions, with no macro. Label: **stable**.

```cpp
import mlibs.features;   // exports the chosen partition `:sink`: constants a consumer branches on with `if constexpr`
```

| Feature | Partition |
|---|---|
| `sink-stdout` (default) | lines go straight out |
| `sink-memory` | lines are kept |

- Both provide the partition `mlibs.features:sink`, so the module system refuses both at once and neither.
- The other choice is an application's: `default-features = false` and `features = ["sink-memory"]` on its dependency line, built out of the workspace ([consumer](../../tools/ci/features-consumer)).

Run `mcpp test -p mlibs.features`.
