# AGENTS.md — showcase

The rules of the whole system (layers, single owners, agent-native design, determinism, code style, tests, records) are the system's `AGENTS.md`, published in [meng-engine/.github](https://github.com/meng-engine/.github); they hold here in full. This file adds what holds in this repository only.

## What this repository is

- The verification line (D-63), layer 5: the works built on the whole system and the system's benchmarks. It depends on every repository below it (see its identity); nothing depends on it.
- Its members: `works/` (the works, one directory each; here `showcase/<work>`), `bench/` (the benchmarks and the competitors' side; here `tests/bench`), `docs/benchmarks` (a recorded desktop run), `tools/devtools`.

## Rules of this repository

- **A work consumes, never builds an engine**: a gap goes back to the owner of the capability (mlibs, mrender, hanim, omui, gongfu, meng) and the work waits for it, or uses what is public.
- **A work is a real tool or a real game** (D-63), fun or useful first; the feature it shows is woven into it, never bolted on.
- **A signature shot replays exactly under the headless host**: the same inputs give the same bits; the README shows the shot, generated headlessly, under 1 MB a file.
- **A game is a subject an agent plays as a person does**: `world.state`, `world.observe`, `world.act`, `world.step`; the agent contract's suite passes on it. A game's simulation is a member of its own (`headless`) with no interface in its closure where the identity says so.
- **Each work has a `dev-story.md`**: how it was built with the framework, assets included, and a self-review; what generalises goes to the owner's best practices.
- **Benchmarks are measured, not scored**: each is a case of mtest's with budgets in `budgets.bench.xdef.json`; a budget is tightened by measurement, never loosened to pass; competitors are pinned and run in their own runtimes (the identity's `scripts`); numbers on the real GPU, not on software rasterisation.
- **Labels are honest**: an experimental work says its target, gap, limits and graduation in its README (lint `maturity`).

## Checks

Run through the governor (90% of the machine at most): `showcase-devtools govern -- mcpp …`.

| What | Command |
|---|---|
| The repositories below, beside it (after a clone, and when its manifests take new commits) | `mcpp run showcase-devtools -p tools/devtools -- lower` |
| Lint (last line `lint: 0 problem(s)`) | `mcpp run showcase-devtools -p tools/devtools -- lint`; `lint --self-test` |
| A work's tests | `showcase-devtools govern -- mcpp test -p showcase.quay` (its `.window` and `.play` members alone) |
| The benchmarks, judged | `OMUI_BENCH=1 showcase-devtools govern -- mcpp test -p showcase.bench --profile release budgets` |
| Every member | `showcase-devtools govern -- mcpp test --workspace --profile ci` |
| What a commit runs on CI | `showcase-devtools ci plan` (lanes in `.github/ci.lanes.xdef.json`; a push runs lint, `CI: <lanes>` in the commit's last paragraph asks for more) |

## Records

- [STATUS.md](STATUS.md): this repository's open tasks and reds, at most 200 lines, a row a task (≤ 600 characters, with its evidence).
- A commit is one checkpoint with its evidence in the body; its subject at most 100 characters. Work arrives on the `design` branch's pull request; it merges with a merge commit only at release quality, after the repositories it depends on.
- Detail lives in [docs/](docs); the README, like each package's, stays within 50 lines.
