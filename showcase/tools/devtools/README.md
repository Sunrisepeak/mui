# showcase.devtools

The showcase's tool, `showcase-devtools`: the repositories' common commands ([mlibs.devtools](../../../tools/devtools)) for this repository — `lint`, `ci plan` and `ci request`, `govern`, `api`, `docs` and the rest — and the showcase's own: the benchmarks against the best of each field (`bench`), moved from omui's tool (design 2026-12-17 §5.1). The competitors are pinned beside them (`bench/competitors`); a page is driven through omui's page driver (`omui.devtools.browser`, `omui.devtools.cdp`) and a window's pictures read through `omui.devtools.x11`. The system's tool composes the same commands with the rest of the tree's.

```sh
showcase-devtools bench competitors [--ledger [--rounds N] [--dry-run]]   # our side built, the pinned competitors installed, every comparison run
showcase-devtools bench apps …          # whole applications side by side (Slint, Flutter, NSH), measured from outside their processes
showcase-devtools bench windows …       # a window on this machine's display (EN2, D-187): the games', Meng Studio's with agents beside it
showcase-devtools bench sites …         # sites of documents side by side (ST7): oweb, VitePress, Astro Starlight, mdBook
showcase-devtools bench material3 OUT   # Material 3's controls in four states, the competitor's side of the controls' review
showcase-devtools bench materials       # the controls' comparison material: ours from the quality lab beside Material 3's
```

`bench sites` measures one corpus — oweb's minimal documents, named `oweb:templates/docs/pages` in `bench/competitors/sites/sites.bench.xdef.json` and found beside this repository — built by each side at its pin. A round is, for each side in turn, a build from nothing written (the wall time of the side's own command) and a cold visit of every route in headless Chromium on the catalogue's connection and processor (Lighthouse's mobile profile): the bytes transferred, the requests, what the first paint waits for, the first and the largest contentful paint, the time long tasks blocked, when a page's program had drawn it. The first round also measures what was written (as stored, as a static host sends it) and visits each route with scripts off. `--ledger` judges the rounds' samples into the lead ledger (`site.*` of the project `oweb`).

`bench windows` opens each window of `bench/windows.bench.xdef.json` on the monitor named and measures its frames from outside its process. A scenario's `agents` work beside the person while it is measured, each on a connection of its own to the window's endpoint: its requests in turn, the next once the last is answered and `every_ms` has passed; the samples give how many were sent, answered, refused and failed, and the answers' p50 and p99 (Meng Studio's `three-agents`, the design 2026-12-20 §20 item 5). An argument `{copy:REPOSITORY/PATH}` is a directory of the tree copied afresh for each launch, so what a program writes stays out of the tree.

`bench materials` writes `target/compare-material/{omui,material3}/<control>.png`: ours from the components' quality lab (omui's `quality_lab_test`), Material 3's from `bench material3`, four states each in a strip (`mlibs::image::side_by_side`) — the material the comparison set `components` names.
