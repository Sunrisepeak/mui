# omui's tools

omui's own development tools; the programs for its users are in [apps/](../apps).

| Package | |
|---|---|
| [devtools](devtools) | `omui-devtools`: omui's own checks with the repositories' common commands (mlibs.devtools) — CI's acceptance steps (`check …`), the agents' evaluations (`eval …`), AT-SPI, the README media, a wasm program in a real page, the benchmarks (`bench …`) |
| [build](../../../../mcpp/build) | `omui.build`: the build plugins a package's `build.mcpp` imports — contracts, embedded data files, the closure, the dist-toy pack; a host module |
| `consumers` | Out-of-tree consumer probes: a fresh project depends on omui and hanim as a user's does |
