# showcase's labels and platforms

The labels are each package's `maturity` in its manifest; [packages.md](packages.md) has one row a package. A work's label says how far it is from the release bar. The benchmarks are stable because their method and budgets are.

## Labels, with their evidence

| Work | Label | Evidence |
|---|---|---|
| Quay | preview | CPU reference and device (lavapipe, RTX 4080, Apple Paravirtual offscreen); [sim_test](../quay/tests/sim_test.cpp), [device_test](../quay/play/tests/device_test.cpp) |
| Kiln | preview | headless play, fork and causes; matter, cellular, 2D bodies; [sim_test](../kiln/tests/kiln/sim_test.cpp), [causes_test](../kiln/tests/kiln/causes_test.cpp) |
| Widget breakout | preview | a game of real components, rewindable, played by an agent; [agent_player_test](../widget-breakout/tests/game/agent_player_test.cpp) |
| The film | preview | rendered deterministically from its timeline; [promo_test](../promo-video/tests/promo_test.cpp) |
| Fighting | experimental | gongfu's 10,000-rollback determinism, a round played by an agent on a person's tier; [fight_test](../fighting/headless/tests/fight_test.cpp) |
| Glade | experimental | an agent reading only the view meets three of its four goals; [headless_test](../glade/headless/tests/headless_test.cpp) |
| Swarm | experimental | made from one prompt in 538 s and 55 turns; drawn and played in a window, no sound; [swarm_test](../swarm/headless/tests/swarm_test.cpp) |
| The benchmarks | stable | [budgets_test](../../tests/bench/tests/budgets_test.cpp) with [budgets.bench.xdef.json](../../tests/bench/budgets.bench.xdef.json) |

## Platforms

Linux x64, macOS arm64, Windows x64 and the Web are first-class. Tests and measurements that need a real display run on a 120 Hz monitor; performance numbers come from the real GPU, not from lavapipe. Where a work runs only on the native systems, its README says so.

## Known limitations

The README holds three (Kiln's window, the two windows' presents, Quay on the Web). Their measured detail and the others:

- **Kiln's window on a 120 Hz display** (application): 41.5 frames a second and 98% of a core; a frame is 21.9 ms, of which drawing the list is 18.9 (red 177).
- **Quay's window** (application): measured at 60 pictures a second on a 120 Hz display; a fix that draws at the display's rate is in the tree, its measurement is owed (red 178).
- **Quay on the Web** (application): frame p99 83.2 ms in headed Chromium with WebGPU on an RTX 4080 against 16.7; one run (red 179).
- **The experimental works** (application): Fighting, Glade and Swarm are built and tested on Linux x64 with one headless check each; their READMEs state target, gap, limits and graduation.
