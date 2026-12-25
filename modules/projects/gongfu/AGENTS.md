# AGENTS.md — gongfu

The rules of the whole system (layers, single owners, agent-native design, determinism, code style, tests, records) are the system's `AGENTS.md`, published in [meng-engine/.github](https://github.com/meng-engine/.github); they hold here in full. This file adds what holds in this repository only.

## What this repository is

- A fighting-game framework, layer 3, labelled experimental (D-199). The core (`src/`, the root package) depends on the standard library alone; presentation and the studio use mlibs, mrender and hanim. It depends on neither meng nor omui; the fighting work in the showcase composes them.
- In 0.1.0 its members are verified and closed, not extended (D-256).

## Rules of this repository

- **Fixed point in the simulation**: Q16.16 in 32 bits, no float; a frame is 1/60 s; a save is one copy of the state, and a rollback replays to the same bytes (the 10,000-rollback test's hash is pinned on every platform).
- **Characters are data**: fighters and systems are files, compiled with every problem at its line and column; a stale bake fails the build and names the command that fixes it. The simulation never samples an animation.
- **Pictures and sounds read the state and its events**: drawing is a pure function of them; nothing in the core knows a device.
- **Quality is judged side by side** with Street Fighter 6 (hit feel, readability, rollback) — 2D against 3D the only allowance; the Experimental section says the gap as measured.
- **Agents play as people do**: the same pads, a declared tier; the studio's operations are a catalog with its tasks.

## Checks

Run through the governor (90% of the machine at most): `gongfu-devtools govern -- mcpp …`.

| What | Command |
|---|---|
| The repositories below, beside it (after a clone, and when its manifests take new commits) | `mcpp run gongfu-devtools -p tools/devtools -- lower` |
| Lint (last line `lint: 0 problem(s)`) | `mcpp run gongfu-devtools -p tools/devtools -- lint`; `lint --self-test` |
| The core's tests | `gongfu-devtools govern -- mcpp test -p gongfu` |
| Every member | `gongfu-devtools govern -- mcpp test --workspace --profile ci` |
| Surfaces, pages, CI | `gongfu-devtools docs --check`; `ci plan` (lanes in `.github/ci.lanes.xdef.json`) |

## Records

- [STATUS.md](STATUS.md): this repository's open tasks and reds, at most 200 lines, a row a task (≤ 600 characters, with its evidence).
- A commit is one checkpoint with its evidence in the body; its subject at most 100 characters. Work arrives on the `design` branch's pull request; it merges with a merge commit only at release quality, after mlibs, mrender and hanim.
- Detail lives in [docs/](docs); the README, like each package's, stays within 50 lines.
