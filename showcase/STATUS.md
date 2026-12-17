# STATUS — showcase

This repository's open tasks and reds, at most 200 lines; a row a task (at most 600 characters, with its evidence). Dated facts; what is done is in the commits. Started 2026-12-18 from the system's record of the same tasks.

## Tasks

| Task | State | Evidence and what is left |
|---|---|---|
| EN1 (RC2.1) Quay's frame on the Web: p99 ≤ 16.7 ms in a real browser | measured, red 179 (partial) | `web_frame_test`, headed Chromium (Playwright 1248), WebGPU on the RTX 4080, 1920×1080, 300 frames, load 1.5–2.5, one run: p50 12.70 ms, p99 83.20, worst 112.9 (desktop bench 5.27). Not split into the wasm's CPU and the device's wait; no second run; Firefox not run |
| EN2 (D-187) Quay's and Kiln's windows on the real display | measured, reds 177–178 (partial) | `omui-devtools bench windows --screen HDMI-0`, release, 120 Hz, RTX 4080, load 2–5, one round. Quay 60.0 frames/s, interval p50/p99/max 16.67/17.23/33.11 ms; Kiln 41.5, 24.99/33.45/34.92, 98% of a core. Quay drawn at every refresh (uncommitted): 120.0, 8.33/≤9.7/≤11.7, 0 missed of ~960 |
| EN5 the experimental works' basic gate | done (local, 36f64339) | Fighting, Glade and Swarm built and tested on Linux x64, one headless check each; each README states target, gap, limits and graduation (lint `maturity`). Glade: four tasks headless; Swarm: one prompt, 538 s, 55 turns, drawn and played in a window, no sound |
| AG4 the promo on the show's path | in progress (steps 1–2 are omui's) | the film path exists (`omui-player --film-show`, `video@1`; the site's score in WebM). Next here: the promo rendered by it, and `eval animate` |
| The benchmarks' ledger | in progress | `showcase.bench` (frame costs, pieces alone, budgets) and its competitors (hanim beside GSAP, mrender beside Skia and resvg, applications beside Slint and Flutter); the lead ledger's records come from them; `docs/benchmarks/2026-10-28-desktop.bench.xdef.json` is a recorded desktop run (2026-10-28) |
| SP6 its repository's shape | done (local) | README, twin, AGENTS, STATUS, docs/, the export's `works/` README; `mui-system split showcase` writes them at the root |

## Reds

- **177** (Kiln's window is CPU-bound at 41–44 frames/s; display 120 Hz, D-187: 8.3 ms): a frame is 21.9 ms, 18.9 of it `renderer_.render` of the 768×384 list (108 commands, serial). Open: cause measured, no fix; lead: find the costly command kind, or draw the list on the device.
- **178** (Quay's and Kiln's windows present 60 pictures a second on a 120 Hz display): a launch can drop presents; the pacer's timer beats against the host's 60 Hz frames. Open: a fix in the tree (tests pass), the display's measurement owed: the pacer at the display's rate, poses blended.
- **179** (Quay on the Web p99 83.2 ms, bar 16.7): open; leads: the wasm at -O1, pipeline compiles, memory growth.
