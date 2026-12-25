# AGENTS.md — oweb

The rules of the whole system (layers, single owners, agent-native design, determinism, code style, tests, records) are the system's `AGENTS.md`, published in [meng-engine/.github](https://github.com/meng-engine/.github); they hold here in full. This file adds what holds in this repository only.

## What this repository is

- A site framework on omui, layer 4, beside the game layer: neither knows the other (D-275). It depends on omui and mlibs; nothing of meng, Meng Studio or a work.
- One product with its command (`oweb`); its duties are directories of `src/` (D-99); `templates/docs` is the documents template and its sample.

## Rules of this repository

- **A page's own HTML is its data** (D-284): the projection from the tree is lossless and read back; no Markdown source, state or parser is shipped beside it. Every route's HTML and Markdown read back to its source's document in a test.
- **One answer at every door**: the command, a built site's files (`llms.txt`, `index.md`, the tables), a page's tools and a connection answer the same reading operations (D-265).
- **Reading never takes the program**: scrolling, find, selection and links work with no script; a page loads its program only when its route says (`load`).
- **Budgets hold**: a route readable within its budget as sent, or the build fails naming it; a link that leads nowhere is not built.
- **References are generated**, never copied: a route may name a catalog and is written from it at each build.

## Checks

Run through the governor (90% of the machine at most): `oweb-devtools govern -- mcpp …`.

| What | Command |
|---|---|
| The repositories below, beside it (after a clone, and when its manifests take new commits) | `mcpp run oweb-devtools -p tools/devtools -- lower` |
| Lint (last line `lint: 0 problem(s)`) | `mcpp run oweb-devtools -p tools/devtools -- lint`; `lint --self-test` |
| The builder's tests | `oweb-devtools govern -- mcpp test -p oweb` |
| Every member | `oweb-devtools govern -- mcpp test --workspace --profile ci` |
| In a browser | omui's `check takeover`, `check doors` (headless Chromium) |
| Surfaces, pages, CI | `oweb-devtools api -p <member> --check`; `docs --check`; `ci plan` (lanes in `.github/ci.lanes.xdef.json`) |

## Records

- [STATUS.md](STATUS.md): this repository's open tasks and reds, at most 200 lines, a row a task (≤ 600 characters, with its evidence).
- A commit is one checkpoint with its evidence in the body; its subject at most 100 characters. Work arrives on the `design` branch's pull request; it merges with a merge commit only at release quality, after omui.
- Detail lives in [docs/](docs); the README, like each package's, stays within 50 lines.
