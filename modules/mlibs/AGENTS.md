# AGENTS.md — mlibs

The rules of the whole system (layers, single owners, agent-native design, determinism, code style, tests, records) are the system's `AGENTS.md`, published in [meng-engine/.github](https://github.com/meng-engine/.github); they hold here in full. This file adds what holds in this repository only.

## What this repository is

- The libraries, interfaces and tool under every engine, layer 0: `modules/base` (foundations), `modules/gfx` (the device interface and shaders), `modules/content` (text, layout, Markdown, locales), `tools/devtools` (the repositories' common tool), `tests/features`. It depends on the standard library and published third-party libraries only; no other repository of the system.
- [mpal](https://github.com/meng-engine/mpal) is beside it, in a repository of its own.

## Rules of this repository

- **Nothing here knows a domain**: no interface, renderer, game, animation or fighter. A capability with a domain's meaning goes to the project that owns it; a thing general to two projects comes down here (D-179).
- **One owner each**: mathematics and random in `mlibs.math`, hashes in `mlibs.utils`, the agent kernel in `meng.agent`, device descriptions in `mlibs.rhi`. A second copy elsewhere is the finding (lints `math`, `hash`, `motion`).
- **Pure interfaces**: `mlibs.rhi` and the text shaper's slot are contracts; backends and providers are other packages and other repositories, injected by the host.
- **Deterministic where it says so**: the packages the identity lists (`mlibs.math`, `geom`, `layout`, `text`, `i18n`, `dynamics`, `utils`) use no libm transcendental, no fast-math and no fused multiply-add.
- **Small closures hold**: `mlibs.simulation` and `mlibs.dynamics` link the standard library and `mlibs.utils` only; `meng.agent` knows no engine (the identity's `closures`).
- **A tool for the repositories is a tool here**: a check every repository needs is a command of `mlibs.devtools`; each repository's own tool is that library with its own checks.

## Checks

Run through the governor (90% of the machine at most): `mlibs-devtools govern -- mcpp …`.

| What | Command |
|---|---|
| Lint (last line `lint: 0 problem(s)`) | `mcpp run mlibs-devtools -p tools/devtools -- lint`; `lint --self-test` |
| A package's tests | `mlibs-devtools govern -- mcpp test -p mlibs.math` |
| Device tests as CI runs them | `mlibs-devtools gpu -- mcpp test -p mlibs.rhi.cts` (lavapipe; `--real` for this machine's GPU) |
| Every member | `mlibs-devtools govern -- mcpp test --workspace --profile ci` |
| Exported surfaces, generated pages | `mlibs-devtools api -p <member> --check`; `mlibs-devtools docs --check` |
| What a commit runs on CI | `mlibs-devtools ci plan` (lanes in `.github/ci.lanes.xdef.json`; a push runs lint, `CI: <lanes>` in the commit's last paragraph asks for more) |

## Records

- [STATUS.md](STATUS.md): this repository's open tasks and reds, at most 200 lines, a row a task (≤ 600 characters, with its evidence).
- A commit is one checkpoint with its evidence in the body; its subject at most 100 characters. Work arrives on the `design` branch's pull request; it merges to `main` with a merge commit only when the repository is at release quality; it is first, every other repository is above it.
- Detail lives in [docs/](docs); the README, like each package's, stays within 50 lines.
