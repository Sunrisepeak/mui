# tools

mlibs' tools: what every repository of the system checks itself with.

| Directory | |
|---|---|
| [devtools](devtools) | `mlibs.devtools` and its program `mlibs-devtools`: lint, CI's lanes and runs, the machine's share, surfaces and pages; a repository's own tool is this library with its own checks |
| [lint](lint) | the tables the rules read beside each repository's own: capability owners and licences, which every repository carries, and the C99 check of `openmui.h` |
| `consumers` | Probes built outside the tree, as a user's project would be |

A project's own tools live with the project. `govern` runs a build or test within 90% of the machine; `gpu` gives the device tests a GPU (performance numbers come from a real one, not from lavapipe).
