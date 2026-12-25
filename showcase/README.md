# showcase

Works built on the whole system, each a real tool with a signature shot that replays exactly, and the system's benchmarks.

![Quay's harbour at night: containers, lamps, rain and the beacon at the end of the breakwater, drawn by the CPU reference](quay/media/harbour.png)

## Signature features

| Feature | Label | Evidence |
|---|---|---|
| A game an agent plays as a person does, with the agent contract's suite passing on it | preview | [swarm_test](swarm/headless/tests/swarm_test.cpp), [playtest_test](quay/tests/playtest_test.cpp) |
| The whole game is a value: a copy is a branch, a seek back replays bit for bit | preview | [sim_test (kiln)](kiln/tests/kiln/sim_test.cpp), [sim_test (quay)](quay/tests/sim_test.cpp) |
| A signature shot that replays: Quay on the device held to the CPU reference, the lit beacon within 0.4% of its pixels | preview | [device_test](quay/play/tests/device_test.cpp) |
| A film that is data, each frame the same bytes drawn alone, checked against its acceptance | preview | [promo_test](promo-video/tests/promo_test.cpp) |
| Budgeted benchmarks, and the best of each field measured beside | stable | [budgets_test](../tests/bench/tests/budgets_test.cpp), [competitors](../tests/bench/competitors) |

## Start

```sh
mcpp run -p showcase.fighting
echo '{"op":"world.state"}' | swarm-play run --session game.jsonl
```

## Layout

| Directory | What it holds |
|---|---|
| [quay](quay), [kiln](kiln), [widget-breakout](widget-breakout), [promo-video](promo-video), [fighting](fighting), [glade](glade), [swarm](swarm) | the works: a 3D night harbour, a 2D world of matter, a breakout, openmui's film, then three experimental games |
| [tools](tools), [benchmarks](../tests/bench) | `showcase-devtools`; `showcase.bench` and its competitors |
| [docs](docs) | [design](docs/design.md), [packages](docs/packages.md), [status](docs/status.md) and the works' and benchmarks' documents |

## Agent surface

Each game is a subject of the agent kernel: `world.state` (controls and first tasks), `world.observe`, `world.act`, `world.step`. Over lines, `swarm-play` and `kiln-play`; the session's file is the game, replayed to the same bits.

## Status

Preview, but fighting, Glade and Swarm are experimental and the benchmarks stable. Platforms: [docs/status.md](docs/status.md).

### Known limitations

- **Kiln's window on a 120 Hz display** (application): CPU-bound at 41 frames a second (red 177).
- **Quay's and Kiln's windows** (application): present 60 pictures a second on a 120 Hz display (red 178).
- **Quay on the Web** (application): frame p99 83.2 ms against 16.7 in a real browser on an RTX 4080 (red 179).

## In the system

A product above [mlibs](https://github.com/meng-engine/mlibs), [mpal](https://github.com/meng-engine/mpal), [magent](https://github.com/meng-engine/magent), [mrender](https://github.com/meng-engine/mrender), [hanim](https://github.com/Sunrisepeak/hanim), [omui](https://github.com/meng-engine/omui), [gongfu](https://github.com/meng-engine/gongfu), [oweb](https://github.com/meng-engine/oweb) and [meng](https://github.com/meng-engine/meng); nothing depends on it. A work uses public capability only. Apache-2.0 (`LICENSE`).
