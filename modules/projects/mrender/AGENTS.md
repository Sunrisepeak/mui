# AGENTS.md — mrender

The rules of the whole system (layers, single owners, agent-native design, determinism, code style, tests, records) are the system's `AGENTS.md`, published in [meng-engine/.github](https://github.com/meng-engine/.github); they hold here in full. This file adds what holds in this repository only.

## What this repository is

- The renderer of the system, layer 1: every pixel of every engine and of omui is drawn here (layer composition, presenting, offscreen frames and captures included). Engines and omui describe content; they never draw.
- It depends on mlibs alone. Nothing here imports hanim, omui, meng or gongfu, tests included (lint `repo-dag`).

## Rules of this repository

- **The CPU is the reference.** Every rendering feature has a deterministic CPU path first; a device path is held to it pixel by pixel in a test, with the bound written in the test and only ever tightened by measurement (never raised to pass).
- **One graph.** A rendering feature records its passes into `mrender.graph`; no second resource scheduler or texture pool.
- **Devices through `mlibs.rhi` only.** Backends (`rhi/sdl`, `rhi/webgpu`, `rhi/webgl`) are this repository's implementations, injected by the host; nothing above them names SDL, WebGPU or WebGL.
- **Agents see what was drawn.** A new kind of drawing says where its pixels came from (`frame.at`) and keeps `frame.capture` exact; its operations go into a catalog (`*.ops.xdef.ts`) with the tasks that use them.
- **No fast-math, no floating-point contraction** in the rasteriser and its kin; a frame drawn again allocates nothing (`cpu_frame_alloc_test`).
- **Pictures in READMEs** are drawn by tests (`media/` of the package), under 1 MB.
- **Claims** against another renderer (Skia, resvg, ThorVG, Vello) are side-by-side measurements on real hardware, with the ledger entry beside them; software rasterisation is not a performance number.

## Checks

Run through the governor (90% of the machine at most): `mrender-devtools govern -- mcpp …`.

| What | Command |
|---|---|
| The repositories below, beside it (after a clone, and when its manifests take new commits) | `mcpp run mrender-devtools -p tools/devtools -- lower` |
| Lint (last line `lint: 0 problem(s)`) | `mcpp run mrender-devtools -p tools/devtools -- lint`; `lint --self-test` |
| A package's tests | `mrender-devtools govern -- mcpp test -p mrender` |
| Device tests as CI runs them | `mrender-devtools gpu -- mcpp test -p mrender.mesh.gpu.cts` (lavapipe; `--real` for this machine's GPU) |
| Every member | `mrender-devtools govern -- mcpp test --workspace --profile ci` |
| Exported surfaces, generated pages | `mrender-devtools api -p <member> --check`; `mrender-devtools docs --check` |
| What a commit runs on CI | `mrender-devtools ci plan` (lanes in `.github/ci.lanes.xdef.json`; a push runs lint, `CI: <lanes>` in the commit's last paragraph asks for more) |

## Records

- [STATUS.md](STATUS.md): this repository's open tasks and reds, at most 200 lines, a row a task (≤ 600 characters, with its evidence).
- A commit is one checkpoint with its evidence in the body; its subject at most 100 characters. Work arrives on the `design` branch's pull request; it merges to `main` with a merge commit only when the repository is at release quality, lower repositories first.
- Detail lives in [docs/](docs); the README, like each package's, stays within 50 lines.
