# AGENTS.md — the system's rules

The rules that hold in every repository of the meng system (`meng-engine/*` and `Sunrisepeak/hanim`). A repository's own `AGENTS.md` adds what holds there only; where the two differ in scope, both hold. Decision numbers (D-…) are plain identifiers.

## 1. Idea

- **One semantic tree, many renderings.** Pixels, accessibility, agents and tests are views of the same tree; a capability is a node, a property or an operation of the tree before it is drawn.
- **People and agents are both first-class users**, as developers, as developers of products, and as end users. Batch work, tests and play favour the agent; people look, point, adjust and decide. An agent asks the person when it should.
- **Specification first.** The contract an agent can discover, observe and control is defined before the GUI or TUI that presents it; every public API has levels L0 (one call), L1 (parameters), L2 (composition), L3 (explicit preparation and inspection) and L4 (extension), all on one execution path.
- **Dependencies point downward.** Five layers: mlibs and mpal; mrender; hanim; omui and gongfu; oweb and meng; above them mstudio, showcase and site. A repository depends only on repositories of lower layers; the order of work and of merging follows it (D-231, D-298). Cycles are forbidden between packages, projects and repositories, tests included.
- **One owner per capability.** Math and random in `mlibs.math`, hashes in `mlibs.hash`, devices in `mlibs.rhi`, all rendering in mrender, all general animation in hanim, windows, input and UI in omui. A capability found missing is added to its owner, never copied.
- **Four levels.** General foundation, general part, specialised, concrete application. A thing sits at the most general level where it holds; each level uses only what the levels above it publish; a limitation names the level that fixes it.
- **Works verify the engines.** Showcases and sites use public capabilities only; a gap goes back to the engine.

## 2. Agent-native architecture

- Every engine offers six primitives from its data model up: state, observation, control, time, causality, and identity with authorisation. The agent core (`mlibs.agent`) lies below every engine; a new engine or module writes its README's "Agent surface" before its implementation.
- An agent finishes a whole task without a GUI and reviews real offscreen pixels from the same renderer. Observation is semantic first, any region as an image when needed, exact data as SVG; there is no computer use.
- The system teaches itself (D-186): without any installed skill, an agent finds, learns and uses a tool from its endpoint; `describe` gives an introduction and typical tasks, every refusal and failure carries a way out, logs and diagnostics are queryable facts, capabilities are searchable by intent. These texts are catalogue data under the contract's conformance suite. Skills hold only procedures.
- Interaction models belong to openas; MCP, WebMCP and A2UI are adapters. Authority is the person's: development mode gives a trusted session every declared capability; release scope is what the developer allows, intersected with the user's configuration; delegation never widens authority and records identity, chain and result.
- Live Design: the application is its own designer; the TypeScript source is the only source of truth; the design history can be committed, branched and replayed.

## 3. Determinism, observability, performance

- Pure animation is a function of time; stateful parts step on an explicit clock with checkpoints and replay. The world is a value: copying forks it. Every new subsystem has trace, logs and a benchmark budget.
- **CPU and GPU are two paths of one contract** (D-184): the CPU is the deterministic reference, the GPU another target of the same kernel; authoritative state runs on the GPU only when it is bit-identical.
- Every plug-in kind is called per stage or per batch, never per node or per pixel, and has a conformance suite (`mlibs.cts`; results are pass, fail or unsupported; unavailable never counts as pass), a trace and a log category.
- **Lead; parity is the floor** (D-185). A design tries, in order: an original idea from the problem and this system's own architecture; recent research combined with existing capabilities; only then the best practice of the field. A design document records what each level tried. A feature states its strongest competitor, the measured difference, the technique and its source, and numbers from real hardware. Without a same-method measurement, parity is not claimed.
- **Frame floor** (D-187): at least 120 fps on a discrete GPU (frame p99 ≤ 8.3 ms, CPU and GPU time together), at least 60 fps on integrated graphics, mobile and browsers (p99 ≤ 16.7 ms). Scenes below it are recorded as reds and fixed, not lowered in quality or in benchmark. Zoom is fast, exact and does not swap pictures (D-188). Software rasterisation gives no performance data.
- A threshold is only tightened by measurement; an expectation is never changed to pass.

## 4. Code

- **C++23**; C++26 reflection only in omui's `reflect` package. The format is the root `.clang-format` (4 spaces, 100 columns, braces on the same line, pointers by type); touched code follows it.
- **No macros** (modules, `inline constexpr`, `if constexpr`, `consteval`, `std::source_location`). Third-party headers appear only in `native/` implementation partitions. No exceptions and no RTTI in core code; errors are `std::expected`. Hot paths have no virtual calls and allocate nothing per frame. Animation, layout and raster modules disable fast-math and floating-point contraction.
- Names are readable words, not single letters (a short loop counter may be). Implementations live in module implementation units; interface units hold declarations.
- **Contracts first**: components and native modules begin as a contract; bindings are generated. Contracts, catalogues, themes, timelines and other data are TypeScript declarations evaluated deterministically to JSON snapshots, named `<name>.<kind>.xdef.{ts,json,jsonl}`; readers read only the snapshot. Shaders are `.slang`.
- **The scripting language is TypeScript or JavaScript only**, erasable syntax only, never in the per-frame path; performance-sensitive parts are C++ exposed to scripts.
- Tools with an operation catalogue derive their command line, MCP and protocol entries from it; small programs without one use `mcpplibs.cmdline`, the `App` written as one chained expression whose indentation is the subcommand tree.
- Interactive nodes have explicit ids not derived from their text. Components draw states; motion belongs to hanim. Platform code goes through `mcpplibs.os`; windows and input through SDL3. Third-party C libraries go through mwrap; no GPL or AGPL, LGPL only as an optional dynamically linked plug-in.
- Use an existing library before writing one (D-56). No compatibility layer: a rename or an API change is made once everywhere.
- Public names at the specification's level are `openmui`; the implementation's are `omui`. A package's identity is its primary module (`omui.core` is `import omui.core;`) and its path is its name; hanim's `sunrisepeak.hanim.*` is the stated exception (D-292).

## 5. Engineering

- The project file is `mcpp.toml`; build, test and package go through mcpp, tests through mtest. Tools are `<repository>-devtools` programs built on `mlibs.devtools`; development and auxiliary tools are C++ managed by mcpp, and a script exists only in the lint's allow-list.
- **Resource cap**: any heavy local work runs through `<repository>-devtools govern -- …`, which keeps compilers, tests and background jobs together within 90% of the machine's CPU and memory. Long jobs run in the background; no foreground polling by sleep.
- Profiles: `dev` for daily work; `ci` (no debug information, stripped) for full runs. Tests that share a package go in `tests/<name>/` with `[test] programs = "directory"`; logic that needs neither UI nor rendering is tested without them.
- **Features first; tests and acceptance take at most a quarter of the time.** A checkpoint runs only the tests it touches (its package, direct consumers); the full run happens when a group of work ends, when a shared base changes, and before a node.
- **Local first.** A checkpoint is complete on the evidence of the local machine (Linux x64, software and real GPU, the Web target that can be built here). A push runs lint only. The lanes in `.github/ci.lanes.xdef.json` run on request: the last paragraph of a commit message names them (`CI: macos windows`); `<repository>-devtools ci plan` states beforehand what a commit would run. CI exists for what the local machine cannot do.
- Acceptance has two views: a real operation and result without a GUI, and a real offscreen image for visual capabilities; animations are sampled over their whole course (ends, several middles, interruption, reversal).
- Real windows for measurements and tests are opened on the designated screen and capture only their own window; input is synthesised unless a check needs the real device.

## 6. Collaboration and records

- A repository's work arrives on the pull request of its `design` branch; branches are not rewritten (no rebase, no force push), because other repositories pin their commits. Merging to `main` uses a merge commit only, never squash, when the repository is at release quality, lower repositories first.
- A commit is one checkpoint: a whole capability, its scope and acceptance evidence in the body, its subject at most 100 characters. No attribution trailers.
- `STATUS.md` holds the repository's open tasks and reds in at most 200 lines, a row a task of at most 600 characters with its evidence; state is written as done, doable and not done (with what it waits for), and needing design or risky. A README is at most 100 lines; detail lives in `docs/`.
- A review of the whole (architecture, quality, platforms, stability, performance, size, consistency, reuse) is made every 20 checkpoints or at a major node; its findings become STATUS rows and next checkpoints.
- Documents state facts: neutral, dated, without a person's viewpoint or private detail. Comparisons are side by side with the compared project, stating ahead, level or behind.
- The specification (`openlifa/openmui`) and openas (`openlifa/openas`) change by small pull requests in their own repositories.

## 7. Release labels and verification

- A capability, not a package, carries a label: **stable**, **preview** or **experimental**; quality and API stability are two axes (D-189). A stable capability does not depend on preview or experimental ones. A module below its own standard ships as experimental with its goal kept; the minimum is a first-tier platform build and one headless check, and its README states target, gap, limits and conditions to graduate (D-199).
- Each capability on each platform is one of **real hardware**, **software**, **unverified** or **unsupported**. Unverified is not a pass, a red or evidence, and does not block a release; its root cause is checked before it is marked. Claims and leads in public text have evidence in a claims ledger. First-tier platforms: Linux x64, Web, macOS arm64, Windows x64; second tier: Linux arm64, Android (D-191).
- Layout: every repository has a README, this system's rules by reference, `AGENTS.md`, `STATUS.md`, an identity file `<repository>.project.xdef.ts` with its one-sentence summary, layer, dependencies, packages and programs, and CI lanes as data. Dependencies on lower repositories are pinned by git commit (D-295, D-311); the system's set of commits is its version train (D-296).
