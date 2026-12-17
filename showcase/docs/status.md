# showcase's labels and platforms

The labels are each package's `maturity` in its manifest; [packages.md](packages.md) has one row a package. A work's label says how far it is from the release bar; the benchmarks are stable because their method and budgets are.

## Labels, with their evidence

| Work | Label | Evidence |
|---|---|---|
| Quay | preview | CPU reference and device (lavapipe, RTX 4080, Apple Paravirtual offscreen); [sim_test](../quay/tests/sim_test.cpp), [device_test](../quay/play/tests/device_test.cpp) |
| Kiln | preview | headless play, fork and causes; matter, cellular, 2D bodies; [sim_test](../kiln/tests/kiln/sim_test.cpp), [causes_test](../kiln/tests/kiln/causes_test.cpp) |
| Widget breakout | preview | a game of real components, rewindable, played by an agent; [agent_player_test](../widget-breakout/tests/game/agent_player_test.cpp) |
| The promo video | preview | rendered deterministically from its timeline; [promo_test](../promo-video/tests/promo_test.cpp) |
| Fighting | experimental | gongfu's 10,000-rollback determinism, a round played by an agent on a person's tier; [fight_test](../fighting/headless/tests/fight_test.cpp) |
| Glade | experimental | four tasks played headless; [headless_test](../glade/headless/tests/headless_test.cpp) |
| Swarm | experimental | one prompt, 538 s, 55 turns; drawn and played in a window, no sound; [swarm_test](../swarm/headless/tests/swarm_test.cpp) |
| The benchmarks | stable | [budgets_test](../../tests/bench/tests/budgets_test.cpp) with [budgets.bench.xdef.json](../../tests/bench/budgets.bench.xdef.json) |

## Platforms

Linux x64, macOS arm64, Windows x64 and the Web are first-class. Each capability's verification state on each platform is the system's table, `docs/release.platforms.xdef.json` in [mui](https://github.com/Sunrisepeak/mui). A window's tests and measurements that need a real display run on HDMI-0 (120 Hz); performance numbers come from the real GPU, not from lavapipe.

## Known limitations

Each names the level it is solved at (D-179: foundation, part, specialised, application).

- **Kiln's window on a 120 Hz display** (application): 41.5 frames a second, 98% of a core; red 177.
- **Quay's and Kiln's windows** (application): 60 pictures a second on a 120 Hz display; Quay drawn at every refresh holds 120 at 24–25% of a core (uncommitted); red 178.
- **Quay on the Web** (application): frame p99 83.2 ms in headed Chromium with WebGPU on the RTX 4080 (bar 16.7); one run; red 179.
- **The experimental works** (application): their READMEs state target, gap, limits and graduation; their basic gate was run on Linux x64.
