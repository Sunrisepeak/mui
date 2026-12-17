# tools

mlibs' tools: what every repository of the system checks itself with. A project's own tools live with the project (omui's command line, MCP server and generator in its `tools/`); the system's tool, `mui-system`, lives in the system's repository.

| Package | |
|---|---|
| [devtools](devtools) | `mlibs.devtools`: the repositories' common tool and its program `mlibs-devtools` — `lint` checks a repository's rules, `ci` plans CI's lanes and reads a run against the red list, `govern` holds a build within 90% of the machine, `api` and `docs` keep the exported surfaces and pages current; each repository's own tool (`<repository>-devtools`) is this library with its own checks |

[lint](lint) holds the tables the rules read beside each repository's own (an identity's `lint`): the capability owners and the licences, which every repository carries, and the C99 check of `openmui.h`.

## Use

`mlibs-devtools govern -- mcpp test -p <member>` runs a local build or test within 90% of the machine: `MCPP_JOBS` at most 90% of the cores and of what 90% of the memory holds at about 2.25 GB a compile, at low CPU and I/O priority, the whole process tree held to that count.

`mlibs-devtools gpu` gives the device tests a GPU: CI's software device (lavapipe; Metal on macOS) written to `$GITHUB_ENV`, or with `--real` this machine's NVIDIA GPU — performance numbers come from it, not from lavapipe.

`mlibs-devtools lint` checks the rules (`--list`, `--self-test`); `mlibs-devtools ci plan` says what a commit runs on CI and for how many minutes.
