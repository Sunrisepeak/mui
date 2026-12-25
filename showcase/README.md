# showcase

Works built on the whole system, each a real tool with a signature shot that replays exactly, and the system's benchmarks.

![Quay's harbour at night: containers, lamps, rain and the beacon at the end of the breakwater, drawn by the CPU reference](quay/media/harbour.png)

## Signature features

| Feature | Label | Evidence |
|---|---|---|
| A game an agent plays as a person does: `world.state` says its controls and tasks, `world.observe`, `world.act` and `world.step` play it on a person's tier, and the agent contract's suite passes on it | preview | [swarm_test](swarm/headless/tests/swarm_test.cpp), [playtest_test](quay/tests/playtest_test.cpp) |
| The whole game is a value: a copy is a branch, a seek back replays bit for bit, the same inputs give the same checksum | preview | [sim_test (kiln)](kiln/tests/kiln/sim_test.cpp), [sim_test (quay)](quay/tests/sim_test.cpp) |
| A signature shot that replays exactly: Quay's frames on this machine's device held to the CPU reference (the lit beacon within 0.4% of its pixels) | preview | [device_test](quay/play/tests/device_test.cpp) |
| A film that is data: every frame drawn on its own is the same bytes, every shot a live scene, the film checked against its own acceptance | preview | [promo_test](promo-video/tests/promo_test.cpp) |
| The system's benchmarks with budgets, and the best of each field measured beside it | stable | [budgets_test](../tests/bench/tests/budgets_test.cpp), [competitors](../tests/bench/competitors) |

## Start

A work is run, not depended on. The fighting game, Quay's tests and Swarm played over lines by an agent:

```sh
mcpp run -p showcase.fighting
mcpp test -p showcase.quay
echo '{"op":"world.state"}' | swarm-play run --session game.jsonl
```

## Agent surface

Each game is a subject of the agent kernel (`meng.agent`): `world.state` (its controls, each with the `world.act` that holds it, and the tasks to begin with), `world.observe`, `world.act`, `world.step`. Over lines: `swarm-play run --session FILE`, `kiln-play run --session FILE`, `quay-play`; the session's file is the game, so its requests played again are the same bits. The breakout's catalog is [breakout.ops.xdef.ts](widget-breakout/breakout.ops.xdef.ts).

## Works

Each work has a README with its signature shot and a `dev-story.md`: how it was built with the framework, assets included, and a self-review. The members of each, one row a package: [docs/packages.md](docs/packages.md).

| Work | Label | What it is |
|---|---|---|
| [quay](quay) | preview | A watchkeeper on a harbour at night lights the beacon before the tide, past wardens that find people by what they hear and see (3D) |
| [kiln](kiln) | preview | Mui the pixel cat, a wand of fire, water and bombs, in caverns where everything is matter (2D) |
| [widget-breakout](widget-breakout) | preview | 《组件打砖块：闹鬼的设置》: the Settings panel is haunted and every control works |
| [promo-video](promo-video) | preview | openmui's film: sixty seconds and a fifteen-second cut, each shot a live scene |
| [fighting](fighting) | experimental | 格斗游戏, gongfu's match played from the keyboard or by an agent, with a training mode |
| [glade](glade) | experimental | A pocket valley of matter poked by a few verbs, answering by the laws |
| [swarm](swarm) | experimental | A small top-down shooter: waves that chase, three lives |
| [markdown-wall](../modules/projects/omui/apps/markdown-wall), [style-gallery](../modules/projects/omui/apps/style-gallery) | | omui's gallery of components (its repository's `gallery/`, not exported here) |
| [tools](tools) | stable | `showcase-devtools`: the repositories' common commands for this repository |

The benchmarks are `showcase.bench` (frame costs, pieces alone, budgets) and its competitors, in `tests/bench` here and `bench/` in the exported repository.

## Status

Preview, except fighting, Glade and Swarm (experimental) and the benchmarks (stable). The experimental works are built and tested on Linux x64 and have one headless check each; their README says what is missing. Platforms: [docs/status.md](docs/status.md).

### Known limitations

- **Kiln's window on a 120 Hz display** (application): CPU-bound at 41 frames a second; a frame is 21.9 ms, 18.9 of it drawing the list (red 177).
- **Quay's and Kiln's windows** (application): present 60 pictures a second on a 120 Hz display, the step rate (red 178).
- **Quay on the Web** (application): frame p99 83.2 ms in a real browser on the RTX 4080, against the bar 16.7 (red 179).

## In the system

Layer 5, a product: depends on [mlibs](https://github.com/meng-engine/mlibs), [mpal](https://github.com/meng-engine/mpal), [mrender](https://github.com/meng-engine/mrender), [hanim](https://github.com/Sunrisepeak/hanim), [omui](https://github.com/meng-engine/omui), [gongfu](https://github.com/meng-engine/gongfu), [oweb](https://github.com/meng-engine/oweb) and [meng](https://github.com/meng-engine/meng); nothing depends on it. A work consumes public capability only; a gap goes back to the owner.

## Licence

Apache-2.0 (`LICENSE`).
