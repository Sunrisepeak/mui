# AGENTS.md — magent

The rules of the whole system (layers, single owners, agent-native design, determinism, code style, tests, records) are the system's `AGENTS.md`, published in [meng-engine/.github](https://github.com/meng-engine/.github); they hold here in full. This file adds what holds in this repository only.

## What this repository is

- The agent kernel, layer 0 beside mlibs: where agents find a program and talk to it, for any subject. Every engine's subject is served through it; nobody else implements an endpoint, a session or the envelope.
- Its layout is the system's for a repository (design 2026-12-20): the core at the root (`src/`, the package `meng.agent`), packages with a stated reason in `modules/` (`control`: what a subject's owner needs without the kernel; `cts`: the suite), this repository's own tool in `tools/`.
- Packages take the system's namespace: `meng.agent`, `meng.agent.control`, `meng.agent.cts`; namespaces `meng::agent`, `meng::agent::control`. The repository is magent.

## Rules of this repository

- **The model is openas's.** Actors, effects, envelopes and authorisation are as openas defines them; a change of the model is a pull request to openas first, then here.
- **No request reaches the owner's state from another thread.** Connections are read in the background; requests are served at the owner's safe point.
- **Nothing reaches a subject undecided.** Each operation is decided by its declared effect, the actor and the session before it runs; a refusal is an answer, never a silent skip.
- **Every error carries its ways out**, and the words an agent reads are the catalogs' own data.
- **A new capability of the kernel arrives with its second consumer** (the plan's §3.2) and with the suite's cases that hold it.

## Checks

Run through the governor (90% of the machine at most): `magent-devtools govern -- mcpp …`.

| What | Command |
|---|---|
| The repositories below, beside it (after a clone, and when its manifests take new commits) | `mcpp run magent-devtools -p tools/devtools -- lower` |
| Lint (last line `lint: 0 problem(s)`) | `mcpp run magent-devtools -p tools/devtools -- lint`; `lint --self-test` |
| The kernel, control and the suite | `magent-devtools govern -- mcpp test --workspace --profile ci` |
| The surfaces | `magent-devtools api -p <member> --check` (`api.omui.txt`) |
| CI | `magent-devtools ci plan` (lanes in `.github/ci.lanes.xdef.json`) |

## Records

- [STATUS.md](STATUS.md): this repository's open tasks and reds, at most 200 lines, a row a task (≤ 600 characters, with its evidence).
- A commit is one checkpoint with its evidence in the body; its subject at most 100 characters. Work arrives on the `design` branch's pull request; it merges with a merge commit only at release quality, after mlibs.
- Detail lives in [docs/](docs); the README, like each package's, stays within 50 lines.
