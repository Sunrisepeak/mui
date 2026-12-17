# STATUS — mrender

This repository's open tasks and reds, at most 200 lines; a row a task (at most 600 characters, with its evidence). Dated facts; what is done is in the commits. Started 2026-12-18 from the system's record of the same tasks.

## Tasks

| Task | State | Evidence and what is left |
|---|---|---|
| FE3 the stroke gap; a CPU frame allocates nothing | done; the ledger round owed | strokes-500 a frame 10.17 → 8.85 ms, Skia 10.27 in alternating rounds (1.16× ahead, min of 10, machine load 8–16; 2026-11-27); picture unchanged. A frame drawn again: 6,367 allocations → 0 (`cpu_frame_alloc_test`); 12 frame benches none slower. Owed: the ledger rerun on a quiet machine; NEON |
| Closure item 9, independent use | owed | the probe (a consumer of the published packages outside the tree) builds from paths; from published packages once the channel publishes them (closure page, 2026-11-18) |
| Fidelity and KTX2 on devices (M6.3's rest) | open | the render-fidelity scenarios outside their bound; KTX2 blocks sampled on the device; KTX2 pictures with alpha as blocks (the shader would multiply straight alpha after sampling) |
| Zoom (D-188) | open | the kept run for the primitives other than paths; banding and curve areas |
| Direct3D 12 and a real browser's device | unverified | implemented to the contract; no row runs them (platform table) |

## Reds

Kind: R regression, E environment, F flaky or time, T test expectation.

| # | Failure | Where; since | Kind | State |
|---|---|---|---|---|
| 87 | `mesh.glass` against the reference's exact way: 18.7% of the ball's pixels further than 6 levels | the measure; 2026-11-15 | T | open: the bound is the measurement, to be lowered by the work |
| 102 | macOS `mesh.blocks`: Apple's paravirtual device draws the KTX2 floor 406 of 129,600 pixels past 6 levels from the reference (bound 0.2%), the same picture as light already 387 — its sampling of the sRGB sizes, not the blocks | macOS CI; run 43718991717 | R | the case holds blocks to the same picture as light on one device (RTX 4080: 0 apart) and ≤ 0.05% more from the reference; Apple's sRGB sampling open |
| 171 | a glyph's mask is placed a quarter pixel off where its fraction is in [7/8, 1): `phase_of` floors to four phases, the last bucket not wrapped to the next pixel's first | `drawing_test` of omui's Web host (62 levels); 2026-11-27 | quality (mrender.text) | open: wrapping it moves every text golden; the Web test compares each glyph at its exact fraction (≤ 5 levels) meanwhile |
