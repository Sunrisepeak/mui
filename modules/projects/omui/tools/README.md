# omui's tools

omui's toolkit (plan §4.5, D-203): what builds, runs and drives an omui application, kept with the project so that omui can be taken out on its own.

| Package | |
|---|---|
| [cli](cli) | `omui`: the one entry of an omui application — new, dev, run, build, test, package; agent (ls, describe, snapshot, act, invoke, wait), check, fmt, schema, mcp |
| [devtools](devtools) | `omui-devtools`: omui's own checks with the repositories' common commands (mlibs.devtools) — CI's acceptance steps (`check …`), the agents' evaluations (`eval …`), AT-SPI, the README media, a wasm program in a real page, the benchmarks (`bench …`) |
| [gen](gen) | `omui-gen`: the registry and contracts to the C ABI, C++ partitions, script stubs, schemas, operation catalogs; what the build plugins in `mcpp/` run |
| [mcp](mcp) | An MCP server for any running omui application; `--way` serves the semantic tools, or (for comparison, D-142) an accessibility tree or screenshots |
| [build](../../../../mcpp/build) | `omui.build`: the build plugins a package's `build.mcpp` imports — contracts, embedded data files, the closure, the dist-toy pack; a host module |

They depend on omui and the libraries beneath it (mlibs' tools among them), never on a tool of the system's repository (lint `splittable`).
