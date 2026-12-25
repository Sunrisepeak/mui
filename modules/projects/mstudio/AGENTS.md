# AGENTS.md — Meng Studio

The rules of the whole system (layers, single owners, agent-native design, determinism, code style, tests, records) are the system's `AGENTS.md`, published in [meng-engine/.github](https://github.com/meng-engine/.github); they hold here in full. This file adds what holds in this repository only.

## What this repository is

- Live Design's product (D-294), layer 5: the designer and its adapters, the development player and host, the evaluations. Its kernel (history, sources, workspaces, claims, the replay format) is mlibs'; the runtime's substrate (the designer slot and its suite, the sources' interface, incremental evaluation, the Replayer) is omui's.
- Nothing below depends on it: omui and meng find it at run time by its contributions (D-313); a project without it keeps hot reload and the agent endpoint.

## Rules of this repository

- **What runs is the runtime's, what develops is the product's**: a capability a released application needs goes to omui (or mlibs), never here.
- **Edit to pixels within one frame**: the designer passes omui's slot suite (`omui.player.cts`: an edit on screen the frame after its answer, commit, discard, a refusal with its way out) in its own tests, at every train upgrade with omui.
- **TypeScript source is the one truth**: agents send code or `design.*` operations; the designer writes them back to the source; the history is git's and loses nothing.
- **The operation names are protocol**: `design.*` and MCP's `design_*` do not change; a new verb goes into `design.ops.xdef.ts` with the tasks that use it.
- **The design's course is presented by hanim**, separate from its state (the show, the film); measurements of a show come from a twin, never from the person's window.
- **Evaluations use what they judge**: a real agent in an empty directory, the outcome checked on the subject's state, an unavailable agent recorded as neither pass nor failure.

## Checks

Run through the governor (90% of the machine at most) with this repository's own tool: `mcpp run mstudio-devtools -p tools/devtools -- govern -- mcpp …`. The layout is the system's (D-327): the core at the root (`src/`), the programs people type in `apps/`, the packages in `modules/`, this repository's tools in `tools/`.

| What | Command |
|---|---|
| The repositories below, beside it (after a clone, and when its manifests take new commits) | `mcpp run mstudio-devtools -p tools/devtools -- lower` |
| Lint (last line `lint: 0 problem(s)`) | `mcpp run mstudio-devtools -p tools/devtools -- lint`; `lint --self-test` |
| The designer's tests (the slot suite among them) | `mstudio-devtools govern -- mcpp test -p mstudio.designer` |
| Every member | `mstudio-devtools govern -- mcpp test --workspace --profile ci` (the development host's end-to-end case runs mcpp itself: alone) |
| Live Design's evaluations | omui's `eval tasks run design`, `eval coldstart` |
| CI | `ci plan` (lanes in `.github/ci.lanes.xdef.json`) |

## Records

- [STATUS.md](STATUS.md): this repository's open tasks and reds, at most 200 lines, a row a task (≤ 600 characters, with its evidence).
- A commit is one checkpoint with its evidence in the body; its subject at most 100 characters. Work arrives on the `design` branch's pull request; it merges with a merge commit only at release quality, after omui.
- Detail lives in [docs/](docs); the README, like each package's, stays within 50 lines.
