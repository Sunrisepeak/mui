# modules/base

The lowest layer group: **domain-agnostic foundations** (`mlibs.*`) that know nothing of interfaces, graphics or games.

Depends on: the standard library and third-party libraries. Used by: every other layer.

What belongs here: general-purpose libraries with no domain semantics. Small tools that are not yet a library of their own go to [utils](utils) as directories of one package (`mlibs.utils`, module names such as `mlibs.hash` unchanged; every tool is built, see its README), and move out into their own library once they grow a cohesive API or need their own third-party dependencies. Domain code does not belong here: it lives in the project that owns it under `modules/projects/` (target layout, see [modules](../README.md)). `hanim.core` and the solvers (`meng.simulation`, later `meng.dynamics`) are in their projects ([hanim](../projects/hanim), [meng](../projects/meng)).

| Package | |
|---|---|
| [build](build) | `mlibs.build`: the foundation's build plugins — planned edges, a tool built for the build, data files carried in the program as module partitions (`xdef embed`); omui's build plugins build on it (D-73, D-231) |
| [delivery](delivery) | `mlibs.delivery` (preview): a built directory as a static host sends it — each file's bytes and gzip bytes, budgets over patterns and their verdicts, the delivery manifest; a tool's shared library (0.1.0 plan RL7) |
| [expr](expr) | `mlibs.expr`: the expression language's one tree — CEL-compatible text, nodes with scalar literals, combinators, printing that parses back, diagnostics with a fix; evaluated by its readers (omui.expr over openmui values, meng.matter in fixed point; D-389) |
| [compose](compose) | `mlibs.compose` (preview): what a program is made of, chosen at its root — slots (typed, versioned contracts with one owner), providers, and compositions that say what is installed and, for what is absent, why and the way out (D-238) |
| [cts](cts) | `mlibs.cts`: what a conformance suite is written with, on mtest's conformance kind — cases with stable ids and levels S/A/B declared against a subject, passed/failed/unsupported (from capabilities only), comparisons with evidence, the preparation contract; suites live with their contract's owner, the runner and reports are mtest's |
| [dynamics](dynamics) | `mlibs.dynamics`: the generic solver core — swept collision, half-planes and one-way ledges, XPBD soft bodies, what a body is doing; deterministic, stepped on `mlibs.simulation` (hanim's engine and the engine's `meng.dynamics` build on it; D-133, D-231) |
| [simulation](simulation) | `mlibs.simulation`: the stepping substrate — fixed-step clocks, timelines of checkpoints and inputs (seek, replay, rollback), simulation tiers; no solver (D-133) |
| [statechart](statechart) | `mlibs.statechart` (preview): state machines no domain owns — hierarchical and parallel states, typed inputs and conditions, events, dwells; a run is a function of its input timeline (seek, replay, retention); hanim's animation states build on it (D-358) |
| [ops](ops) | `mlibs.ops`: an operation catalog (`<product>.ops.xdef.ts`, the kind `ops`) to its C++ table, its tools' listing and its reference; its program is `ops-gen` (stage 0, D-205). The kernel that serves the catalogs is [magent](https://github.com/meng-engine/magent)'s `meng.agent` |
| [shape](shape) | `mlibs.shape` (experimental): a part drawn flat and given a thickness — a constrained sketch, combined regions, a plate whose faces keep their names; measured, shown through `geom::Shape`, written as STL, SVG and DXF (D-417, D-418) |
| [geom](geom) | 2D geometry: points, rectangles, colours, affine transforms, pixel snapping |
| [input](input) | `mlibs.input`: the one input model — pointer, wheel, key, text, composition and gamepad events, each with its device's number; keys, modifiers and chords; the gamepad reader; the bindings of inputs to actions (omui.core, meng.input) |
| [memory](memory) | Frame arena, generational handles, slot maps, `FunctionRef` |
| [unicode](unicode) | Line breaking (UAX #14) and segmentation (UAX #29) without ICU |
| [pipeline](pipeline) | Pipelines of stage plugins over typed resources: checked, deterministic, traced, replaceable while running |
| [crypto](crypto) | `mlibs.crypto` (preview): keys, Ed25519 signatures and XChaCha20-Poly1305 over libsodium, private keys in the system keyring; Noise XX channels by Noise-C (feature `noise`); identity, remote collaboration and packaging share it |
| [signal](signal) | `mlibs.signal` (preview): what a sound says over time — onsets, beats and tempo, loudness (BS.1770) — as times in seconds with strengths, and the FFTs under them (pocketfft); the same bits everywhere |
| [http](http) | `mlibs.http` (preview): HTTP/1.1 for a program's own servers and clients — messages read with llhttp (chunked bodies, several on a connection, upgrades, limits before a byte is kept) and written, one whole message received from a connection; omui's bridge and devtools use it |
| [json](json) | `mlibs.json`: JSON documents with their places — nodes with JSON pointers, problems at line and column, did-you-mean; how the data files' JSON snapshots are read |
| [lottie](lottie) | `mlibs.lottie` (preview): Lottie animations as data — the Lottie Animation Community specification's model (1.0.1), read and written with the members it does not know kept, problems at JSON pointers; hanim maps it to its objects |
| [svg](svg) | `mlibs.svg` (preview): static SVG as data — the document model read with every problem at its line and column, lengths and transforms resolved, the shapes' outlines; text kept as data; hanim maps it |
| [project](project) | `mlibs.project`: a project as the tools see it — its packages from their manifests — and its health: the general rules every project keeps and the profiles owners add (D-205, D-207); `omui doctor` runs them |
| [schema](schema) | `mlibs.schema`: a structure declared once (`schema@1`) — its fields' table, generated as plain C++ without padding by `schema-gen` (`tool/`), values to and from JSON with each problem at its pointer, checks and differences; read by the world, saves, the network and agents (D-388) |
| [ts](ts) | `mlibs.ts`: TypeScript with no tool — types blanked to the JavaScript under them (lines and columns kept), declared data modules evaluated deterministically to JSON; the tool kernel's, a kind's define module its owner's (D-209) |
| [xdef](xdef) | `mlibs.xdef`: declared data's container — file names, `$format`, the kinds' registry each owner keeps in its manifest, canonical snapshots, and `xdef`, the reference evaluator and checker (D-209) |
| [image](image) | Image buffers, premultiplication, PNG, animated PNG, WebP and JPEG |
| [math](math) | Deterministic mathematics: elementary functions with the same bits everywhere (`det`), splitmix64 (`random`) |
| [mpal](mpal) | `mpal`: the services an operating system gives an application (notifications first), one contract on every platform, above `mcpplibs.os` (openkal → os → mpal); a package of its own, meant to leave the repository once its contracts settle |
| [utils](utils) | `mlibs.utils`: small tools, one directory each — hash (FNV-1a), log (categories, sinks, invariants), trace (spans, Chrome trace), testing (the checks of test programs) |

Start with [utils](utils/README.md) and [math](math/README.md).

The current canonical packages are `mlibs.utils` (modules
`mlibs.hash`, `mlibs.log`, `mlibs.trace`, `mlibs.testing`), `mlibs.math`,
`mlibs.geom`, `mlibs.input`, `mlibs.memory`, `mlibs.unicode`,
`mlibs.pipeline` and `mlibs.image`. Other foundations are still being
migrated; use their manifest identity. `mlibs` is a grouping, not an umbrella
dependency. See the [migration plan](../../.agents/docs/2026-11-05-product-namespace-migration-design.md).

## Labels in 0.1 (release plan §2.3)

mlibs is this layer with [gfx](../gfx) and [content](../content); each package's manifest says its label (`maturity`).

| Capability | Label | Packages | Evidence |
|---|---|---|---|
| Data: JSON with pointers, xdef snapshots, TypeScript evaluated to data | stable; the xdef command-line tool is preview | `mlibs.json`, `mlibs.xdef`, `mlibs.ts`, `mlibs.xdef.tool` | [json_test](json/tests/json_test.cpp), [xdef_test](xdef/tests/xdef_test.cpp) |
| Mathematics, geometry, memory, hashing, logs and traces, stepping, input | stable | `mlibs.math`, `mlibs.geom`, `mlibs.memory`, `mlibs.utils`, `mlibs.simulation`, `mlibs.pipeline`, `mlibs.input` | [math_test](math/tests/math_test.cpp), [simulation_test](simulation/tests/simulation_test.cpp), [input_test](input/tests/input_test.cpp) |
| The device interface and shaders | stable | `mlibs.rhi`, `mlibs.shader` | [rhi_test](../gfx/rhi/tests/rhi_test.cpp), [the device suite](../gfx/rhi/cts) |
| Text, layout, Markdown, locales | stable | `mlibs.text`, `mlibs.layout`, `mlibs.markdown`, `mlibs.i18n` | [text_test](../content/text/tests/text_test.cpp), [layout_test](../content/layout/tests/layout_test.cpp), [Markdown's conformance_test](../content/markdown/tests/conformance_test.cpp) |
| Workspaces as projects | preview | `mlibs.project` | [the project model](project) |

## Known limitations

Each names the level it is solved at (D-179: foundation, part, specialised, application).

- **Test helpers outside mtest** (foundation): `mlibs.testing` keeps three helpers (kept output directories among them) until mtest has their equivalents, then goes.
- **Workspaces as projects** (foundation): `mlibs.project` is preview; its model may change in 0.1.x.

## Closure exceptions

- **5**: mlibs is libraries without operations of their own: the projects' catalogs are served by magent's kernel (`meng.agent`), and mlibs' one program, `xdef`, is a small command declared with `mcpplibs.cmdline` (AGENTS §4: no catalog, no generated command line).
