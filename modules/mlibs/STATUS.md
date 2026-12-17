# STATUS — mlibs

This repository's open tasks and reds, at most 200 lines; a row a task (at most 600 characters, with its evidence). Dated facts; what is done is in the commits. Started 2026-12-18 from the system's record of the same tasks.

## Tasks

| Task | State | Evidence and what is left |
|---|---|---|
| CF1 shaping is a slot | done (local, 4dfc00fb) | `mlibs.text` keeps faces, fallback, bidi, breaks, layout and the cell measure (`mlibs::unicode::columns`); `mlibs.text.harfbuzz` (stable) is the provider, installed by a host's `shaping` feature. Without a shaper text lays out to nothing, said as unsupported |
| CF3 (B9) the faces cut to what is shown | in progress (step 1) | `mlibs.text.subset` (7 cases; bytes in and out, std alone). A site's faces cut to its pages' characters: the documents template 5,215,252 B → 835,784 (gzip 347,131); glyph ids are kept, so tables by glyph id do not shrink. Next: a renumbering cut with the layout tables pruned, or WOFF2; the bar (static text ≤ 0.3 MB) not met |
| UI2 Markdown written from the tree parses back | done (local) | `mlibs::markdown::to_markdown`: 807 of md4c's 808 examples written and parsed give the same HTML (CommonMark 652 of 652), every page of the documentation too. Open: reading any tree as Markdown without the component needs the model apart from its parser (AG5) |
| ST6 delivery | done (published) | `mlibs.delivery` (preview): a file as stored and as sent, budgets by pattern, the delivery manifest; a route readable at most 100,000 B sent or the build fails naming it |
| RL4 (RC3.11) project rules and profiles | in progress | `mlibs.project` (preview): general and workspace rules; profiles are owners' data (`*.profile.xdef.ts`: conditions over a package, with doc and fix). Owed: the templates from the release (RC3.1) |
| SP4 (D-312) the tools by repository | in progress | `mlibs.devtools` (lint, ci, govern, api, docs, closure, consumer, lead, gpu; `mlibs-devtools`) is the base of each repository's own tool; the lint's data (capability owners, licences) is carried by each repository. Next: each repository's lanes data |
| SP6 its repository's shape | done (local) | README, twin, AGENTS, STATUS, docs/, the export's `modules/` and `tests/` READMEs; `mui-system split mlibs` writes them at the root |

## Reds

None open of this repository's own. The environment rows that touch every repository's CI (9, 50, 67) are in the system's list in [mui](https://github.com/Sunrisepeak/mui).
