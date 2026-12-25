# mlibs design

## The problem

Every engine needs the same base: mathematics that agrees across machines, data whose errors have places, a contract for a GPU, text, time, state that can be replayed. An engine that keeps its own copy disagrees with the others (other bits, another error shape, another replay) and carries dependencies it does not use. mlibs holds what has no domain, once, so that an engine takes what it uses and no more.

## The model

```text
content   text · layout · markdown · i18n                     uses base and gfx
gfx       rhi (device interface and its suite) · shader       uses base
base      data · mathematics · geometry · stepping · formats · networking · tooling
utils     small tools in one package; the standard library alone
          every package reaches only downward (lint `layers`, `member-dag`)
```

Tools and tests sit on top: `tools/devtools` (the repositories' common tool) and `tests/features`. [packages.md](packages.md) has one row a package.

## Groups and admission

- **base** knows nothing of interfaces, graphics or games. **gfx** holds pure interfaces and general toolchains; backends are other repositories' packages. **content** holds text and what is made of it.
- A package is cut by library or product, not by file. A second package needs a reason (a dependency, a platform, a licence or a build stage to keep apart) and says it in its manifest (`separate`).
- **utils** takes what has no domain, is small, has no third-party dependency to isolate and is not published alone. It leaves for a package of its own when it has a cohesive API others use or needs a dependency.
- A library becomes a project of its own when it has a one-sentence definition, signature features with evidence, two independent consumers, a frozen v1 API, an operation catalog with tasks, a conformance suite, documents and benchmarks.

## Rules every library keeps

- **Modules.** No macros and no headers outside `native/` partitions. Third-party libraries are used through module wraps; no GPL or AGPL.
- **Errors are values.** `std::expected`, a domain's codes in one shape (`mlibs.error`): `domain.code`, what went wrong, the way out. No exceptions or RTTI in core code.
- **Determinism where it is said.** `math`, `utils`, `geom`, `dynamics`, `layout`, `text` and `i18n` use no libm transcendental, no fast-math and no fused multiply-add (the identity's `deterministic`).
- **Pure interfaces.** A device, a text shaper and an image decoder are contracts; a provider is installed by a program's root ([compose.md](compose.md)).
- **Labels.** Stable is source-compatible within 0.1.x; preview is complete in its stated scope and may change; experimental states its target and gap. A stable package that uses a preview one says so (`lower`). A stable package's surface is committed as `api.omui.txt`.

## Contracts and where they live

| Contract | Package | Kept by |
|---|---|---|
| Same bits everywhere | `mlibs.math` | pinned sweeps in its tests |
| Error and time shapes | `mlibs.error`, `mlibs.time` (in [utils](../../base/utils)) | `mlibs.cts` error cases |
| Conformance: pass, fail, unsupported | `mlibs.cts` | each owner's suite |
| GPU device, commands, validation | `mlibs.rhi` | `mlibs.rhi.cts`, run by every backend |
| Shaders to device descriptions | `mlibs.shader` | binding convention checked from SPIR-V |
| Slots, providers, compositions | `mlibs.compose` | lint `compose`, slot cases |
| Declared data: files, snapshots, checks | `mlibs.xdef`, `mlibs.ts` | `xdef check`, lint `data-format` |
| Stepping, checkpoints, replay | `mlibs.simulation` | [simulation contract](../../base/simulation/CONTRACT.md) |
| State machines over a timeline | `mlibs.statechart` | replay and allocation tests |

## Conformance

A suite lives with the owner of its contract, as a function that declares cases against the subject it is given; each implementation runs it in its own tests. Cases have stable ids and a level: S (semantics), A (identical bits), B (within a declared tolerance). Unsupported comes only from the subject's capabilities and never counts as passed. Runner, selection and reports are mtest's. Four contracts belong to no one engine and live in [cts](../../base/cts): preparation (a refusal leaves the engine as it was), the world as a value (same steps, same hash; image, restore, branch), error codes, and slots.

## Time and state

[simulation](../../base/simulation) is the fixed-step substrate: clocks, checkpoints and inputs, seek, replay, rollback and branches. It holds no solver; a model is a copyable state and a `step`. [dynamics](../../base/dynamics) is the generic solver core that steps on it. [statechart](statechart.md) is a second kernel because its time is continuous: a dwell falls due between frames and only changes are recorded. [pipeline](../../base/pipeline) orders the stages of a frame and holds the one frame-budget governor, whose decision is an input that a replay puts back.

## Decisions

| Decision | Reason | Not taken |
|---|---|---|
| Elementary functions are fdlibm's in `math::det` | Platform libm differs in the last bit, which breaks pinned hashes and replay | the platform's libm |
| The device interface is here, backends elsewhere | A program that records or computes carries no graphics library | a package with its backends |
| Providers are installed at typed slots by the root | The linker leaves out what is not named; absent and unsupported are one state | services found by name at run time |
| Declared data is TypeScript evaluated to canonical JSON | One authoring language with types; readers below the interface take JSON | a format of our own; TOML |
| Suites on mtest, no runner of their own | One runner; "unsupported" cannot pass | a runner in each library |
| utils builds every tool, with no feature per tool | A feature set per selection of members recompiles the graph (measured) | a feature per tool |
| Third-party libraries behind module wraps | No headers or macros leak into a consumer; licences are checked once | including the headers |

## What bounds it

- Layer 0: the standard library and published third-party libraries; no other repository of the system.
- Closures held by lint: `simulation` and `dynamics` link the standard library and `utils`; `statechart` also `expr`; `lottie` also `json`; `text` never links a renderer.
- Hot paths allocate nothing once prepared (arena, state machines, the governor) and a trace that is off costs one atomic load.

## Topics

[Composition](compose.md) · [declared data](data.md) · [geometry](geometry.md) · [HTTP, WebSocket and TLS](http.md) · [state machines](statechart.md) · [text](text.md) · [sound analysis](signal.md) · [projects and their rules](project.md) · [the repository tool](devtools.md)
