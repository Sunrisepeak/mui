# tests

Tests across members; each package's own tests are in its `tests/`.

| Directory | |
|---|---|
| [size](size) | The least terminal applications, without and with their agent endpoint, each held to a byte budget |
| [plugins](plugins) | A third-party package built with the build plugins (`tools/build`), and its tests |
| [consumers](consumers) | Out-of-tree consumer probes: a fresh project depends on omui and hanim as a user's does |
