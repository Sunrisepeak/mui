# AGENTS.md — meng

The rules of the whole system (layers, single owners, agent-native design, determinism, code style, tests, records) are the system's `AGENTS.md`, published in [meng-engine/.github](https://github.com/meng-engine/.github); they hold here in full. This file adds what holds in this repository only.

## What this repository is

- The game engine system, layer 4, in two halves with omui between them: `modules/kernel/` (simulation and media, below the interface) and `modules/game/` (the game layer, above it); `apps/` holds the toolchain's total entry `meng` and the Inspector.
- A kernel never depends on the game layer or omui; a game never needs omui and runs headless. Only the bridge `meng.ui` knows omui (D-162). Nothing here depends on gongfu, Meng Studio, oweb or a work; `meng` finds their toolkits at run time by contribution (D-313).

## Rules of this repository

- **Physics moves, chemistry changes state.** A law of `meng.matter` names properties, never a material (lint `matter`); a work places materials and applies amounts, it never turns one material into another by hand. New laws are data (properties, channels, laws, fields), stacked as packages.
- **One rule set on every carrier**: cells, bodies, particles and the air run the same laws; a carrier passes the matter suite (`meng.matter.cts`) bit for bit against the reference step.
- **Determinism first**: a world is a value — copying forks it, restoring and running again gives the same bits frame by frame; state that matters goes to a device only where the device's result is bit-identical (D-184).
- **Agents are players and developers**: every subsystem is a subject with a catalog (`*.ops.xdef.ts`) with its tasks; fairness tiers are declared, authorised through openas.
- **Sound and look emerge** from events and properties through each kernel's standard library, not per-work scripts.
- **0.1.0 closes, it does not extend**: meng's members are verified and closed; a new capability waits for 0.2.

## Checks

Run through the governor (90% of the machine at most): `meng-devtools govern -- mcpp …`.

| What | Command |
|---|---|
| The repositories below, beside it (after a clone, and when its manifests take new commits) | `mcpp run meng-devtools -p tools/devtools -- lower` |
| Lint (last line `lint: 0 problem(s)`) | `mcpp run meng-devtools -p tools/devtools -- lint`; `lint --self-test` |
| A package's tests | `meng-devtools govern -- mcpp test -p meng.matter` |
| Device kernels as CI runs them | `meng-devtools gpu -- mcpp test -p meng.cellular.rhi.cts` |
| Every member | `meng-devtools govern -- mcpp test --workspace --profile ci` |
| A game outside the tree | `meng-devtools consumer meng` |
| Surfaces, pages, CI | `meng-devtools api -p <member> --check`; `docs --check`; `ci plan` (lanes in `.github/ci.lanes.xdef.json`) |

## Records

- [STATUS.md](STATUS.md): this repository's open tasks and reds, at most 200 lines, a row a task (≤ 600 characters, with its evidence).
- A commit is one checkpoint with its evidence in the body; its subject at most 100 characters. Work arrives on the `design` branch's pull request; it merges with a merge commit only at release quality, after mlibs, mrender, hanim and omui.
- Detail lives in [docs/](docs); the README, like each package's, stays within 50 lines.
