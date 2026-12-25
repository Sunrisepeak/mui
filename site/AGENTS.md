# AGENTS.md — site

The rules of the whole system (layers, single owners, agent-native design, determinism, code style, tests, records) are the system's `AGENTS.md`, published in [meng-engine/.github](https://github.com/meng-engine/.github); they hold here in full. This file adds what holds in this repository only.

## What this repository is

- The system's face, layer 5: one page and the documents behind it, one package (`site`) at the repository's root. It is built with the system's own parts (omui, oweb, mstudio's designer, hanim's show) and writes no engine code; nothing depends on it.
- `docs/` is the documents' content (`en`, `zh`), generated pages among them; the detail of the page is [src/README.md](src/README.md).

## Rules of this repository

- **The page is TypeScript, made by an agent in Live Design**: `src/main.ts` is the one source; the design's history ships as a replay the page plays in place. A change is a design step, not a hand edit the history cannot show.
- **The brand is fixed**: the logo is a plain circle around `mui`; the mascot is Mui's head in the same circle, pixel-style, each pixel a vector; no ellipse, no ears. Both are built from the framework's own vector code.
- **The page's states are pictures a test draws**: `media/` is written by `omui-devtools media site` from `tests/page_test.cpp`, never by hand; a picture that differs from what the test draws fails the media check.
- **Delivery is budgeted**: `delivery.budget.xdef.json` holds a cold visit and a route's bytes sent; a number only gets tighter by measurement, and a gap is a red, not a threshold change.
- **Motion is the framework's**: the page asks for a state, hanim presents it; unseen, the page rests and asks for no frame.
- **The documents are one tree in two languages**: every guide block is a region of a file CI runs or a command; English and Chinese headings match (lint `docs-code`).
- **A gap goes to the owner**: what the page needs and the framework lacks is made in omui, oweb, hanim or mlibs.

## Checks

Run through the governor (90% of the machine at most): `site-devtools govern -- mcpp …`.

| What | Command |
|---|---|
| The repositories below, beside it (after a clone, and when its manifests take new commits) | `mcpp run site-devtools -p tools/devtools -- lower` |
| Lint (last line `lint: 0 problem(s)`) | `mcpp run site-devtools -p tools/devtools -- lint`; `lint --self-test` |
| The page's tests | `site-devtools govern -- mcpp test -p site` |
| The pictures | `omui-devtools media site`; `media --check` |
| The page in a real browser, delivery and path | `omui-devtools check site` (serves it as Pages does, headless Chromium) |
| Generated documents | `site-devtools docs --check` |
| What a commit runs on CI | `site-devtools ci plan` (lanes in `.github/ci.lanes.xdef.json`; `CI: pages` asks for the site's lane) |

## Records

- [STATUS.md](STATUS.md): this repository's open tasks and reds, at most 200 lines, a row a task (≤ 600 characters, with its evidence).
- A commit is one checkpoint with its evidence in the body; its subject at most 100 characters. Work arrives on the `design` branch's pull request; it merges with a merge commit only at release quality, after the repositories it depends on.
- Detail lives in [docs/](../docs) and [src/README.md](src/README.md); the README, like each package's, stays within 50 lines.
