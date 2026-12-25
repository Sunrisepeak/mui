# The repository tool

[`mlibs.devtools`](../../../tools/devtools) is the checks that every repository of the system runs on itself, as a library and its program `mlibs-devtools`. A repository's own tool, `<repository>-devtools`, is these commands with its own checks added.

| Command | What |
|---|---|
| `lint` | the repository's rules (`--rule`, `--list`, `--self-test`) |
| `govern` | a command held within a share of the machine |
| `ci` | CI's lanes: plan and request them; read a run against the red list; run the tests in blocks |
| `api` | a package's exported surface, printed, written or checked |
| `docs`, `closure` | the generated pages of the user documents, checked for currency |
| `lead` | the ledger that judges our side against competitors |
| `gpu` | a device for the GPU tests |
| `consumer` | out-of-tree probes of what a product brings |
| `incremental`, `llvm`, `lower`, `rename`, `size` | a second build changes nothing; CI's LLVM locally; the repositories below; a rename; a program's bytes by owner |

## lint

The rules are C++ here, not scripts. They cover the sources' text (macros, headers, platform, naming, the capability owners from `tools/lint/capabilities.owners.xdef.json`, one implementation of each ability: two files may not hold 100 words of implementation alike), the manifests (layering, project and member DAGs, layout, licences, platforms, pins, closures, composition), imports, and data and documents (schemas, operations, agent surface, status, maturity, the platform table, the lead ledger, committed surfaces, workflows, guide code, declared data). A line marked `OWNER-OK:` or `REPEAT-OK:` keeps a deliberate exception with its reason; a known duplicate with `until` is said without counting. `--self-test` plants each violation in a workspace of its own and shows that the rule catches it and nothing else does.

## govern

`mlibs-devtools govern -- mcpp test --workspace` keeps the compilers, assemblers and linkers of all its descendants at most `--jobs` at once (by default 90% of the cores, and of the memory at about 2.25 GB a compile), fewer while available memory is under `--memory-floor` (10%), and runs at low CPU and I/O priority. The newest beyond the limit are paused and continued as the oldest finish; test programs and build tools are never paused, since a test may measure time. Interrupting it continues what is paused and passes the request on. Every local build and test runs through it. On Windows the command runs with its job count alone.

## ci

`ci run <number>` reads a run from GitHub, `ci log <file>` a saved log; each failing member, program and case shows its first lines and the rows of the red list that name it, else `NEW` (exit 1; 2 when the run cannot be read).

`.github/ci.lanes.xdef.json` lists the lanes (a matrix row, a job or a workflow) with what each checks and its runner minutes, and the groups. A selection is names separated by spaces or commas: a name adds, `-name` takes away, `none` empties. A push runs lint alone; a commit asks for more with `CI: <lanes>` in its last paragraph; `ci request <selection>` asks by hand. A matrix is refused until this machine has checked the same tree: the steps in the catalogue's `before` are recorded in `target/preflight.report.xdef.json`.

## api and docs

A stable package commits `api.omui.txt`: the declarations its module interfaces export, one a line, bodies left out. `api --check` fails when the surface and the file differ. `docs` writes the maturity, experimental and reference pages from the packages' labels and READMEs; `closure` writes each project's closure checklist. `--check` fails when a page is not current.

## lead

`lead sample` runs a benchmark and records its lines; `verdict` pairs our series with each competitor's round by round, takes the median ratio with a seeded 95 % bootstrap interval, takes the strongest competitor and judges from the interval's lower end (below 0.95 behind, from 1.2 ahead, from 10 far ahead, par between); `capability` records a capability against competitors; `docs` writes the pages; `check` holds signature features to the ledger.

## gpu, consumer, incremental

`gpu` without `--real` is CI's software device (lavapipe on Linux and Windows, Metal on macOS); with `--real` it is this machine's NVIDIA GPU, and performance numbers come only from that. It requires a device rather than skipping (`OMUI_REQUIRE_GPU=1`). `consumer <probe>` makes a fresh project outside the repository from its fixture under `tools/ci/`, builds and runs it as a user's would, and audits what mcpp resolved and compiled. `incremental` builds twice and fails when the second, unchanged, rewrote a compilation output.
