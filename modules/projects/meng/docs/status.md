# meng's status

## Labels in 0.1

Each package's manifest says its label (`maturity`, D-189). Preview: complete within its stated scope, its interface may change. Experimental: ships with its target, gap, limits and graduation written in its README's Experimental section (D-199).

| Capability | Label | Packages | Evidence |
|---|---|---|---|
| Matter, the lattice, 2D and 3D rigid bodies, audio and space, the material lab | preview | `meng.matter`, `meng.cellular`, `meng.dynamics`, `meng.audio*`, `meng.matter.lab` | [the matter suite's coupling_test](../modules/kernel/matter/cts/tests/cts/coupling_test.cpp), [rigid_test](../modules/kernel/dynamics/tests/rigid_test.cpp), [rigid3_test](../modules/kernel/dynamics/tests/rigid3_test.cpp) |
| Video: frames and a sound track encoded on exact counts | preview | `meng.video`, `meng.video.webm`, `meng.video.tool` | [video](../modules/kernel/video/README.md) |
| The game layer: runtime, playtest, input, the UI bridge, navigation, chunked worlds | preview | `meng.runtime`, `meng.playtest`, `meng.input`, `meng.ui`, `meng.nav`, `meng.world` | [runtime_test](../modules/game/runtime/tests/runtime_test.cpp), [playtest_test](../modules/game/playtest/tests/playtest_test.cpp), [chunked_test](../modules/game/world/tests/chunked_test.cpp) |
| The air as a carrier, particles as matter, 3D emergence | experimental | `meng.field`, `meng.particles` | [field](../modules/kernel/field/README.md), [particles](../modules/kernel/particles/README.md) |
| Rollback netcode | experimental | `meng.net` (`meng.runtime`'s feature `net`) | [runtime](../modules/game/runtime/README.md), [net_test](../modules/game/runtime/tests/net_test.cpp) |
| The total entry, the audition | experimental | `meng.cli`, `meng.audition` | [meng.cli](../apps/meng/README.md), [audition](../modules/audition/README.md) |
| The Inspector | stable | `meng.inspector` | [inspector](../apps/meng-inspector/README.md) |

`meng.dynamics`' core (springs, collision, XPBD) is used by stable `hanim`; its families (2D, 3D, scene) are preview.

## Platforms

Each capability on each platform is real, software, unverified or unsupported (D-201); the system's table is the site's [platforms page](https://github.com/meng-engine/site/blob/HEAD/docs/en/platforms.md). D-187's frame rates are measured on the development machine's RTX 4080; integrated GPUs and mobile devices are unverified.

## In 0.1

meng's members are verified and closed in 0.1.0, not extended (D-256): the experimental modules pass their basic gate (built on the tier-1 platforms, one headless check, the Experimental section).
