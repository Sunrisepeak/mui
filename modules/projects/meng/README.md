# meng

An agent-native game engine system in which people and agents develop and play as equals.

![A hearth in a cavern of matter: fire on wood, sand and water, every pixel a cell under the same laws](modules/kernel/matter/media/hearth.png)

## Signature features

| Feature | Label | Evidence |
|---|---|---|
| Worlds are values: saved, restored and run again to the same bits, frame by frame | preview | [coupling_test](modules/kernel/matter/cts/tests/cts/coupling_test.cpp), [runtime_test](modules/game/runtime/tests/runtime_test.cpp) |
| Laws, not scripts: a law names properties, never a material, and runs on cells, bodies, particles and air | preview | [the matter suite](modules/kernel/matter/cts), [ladder_test](modules/kernel/matter/cts/tests/cts/ladder_test.cpp) |
| Agents play as people do: the same actions, declared fairness tiers, authorised through openas | preview | [runtime_test](modules/game/runtime/tests/runtime_test.cpp), [playtest_test](modules/game/playtest/tests/playtest_test.cpp) |
| Agents develop as people do: games run headless, every subsystem a subject to observe and control | preview | [world.ops.xdef.ts](modules/game/runtime/world.ops.xdef.ts), [the Inspector](apps/meng-inspector/README.md) |
| One command over every project's toolkit: `meng` | experimental | [meng.cli](apps/meng/README.md) |

## Start

```toml
[dependencies]
meng.matter = { git = "https://github.com/meng-engine/meng", rev = "…" }  # the commit the train names
```

## Layout

| Directory | What it holds |
|---|---|
| [modules/kernel](modules/kernel/README.md) | Below the interface: matter, cellular, dynamics, field, particles, audio, video |
| [modules/game](modules/game/README.md) | Above it: world, runtime, playtest, input, nav, and `ui`, the one package that knows omui |
| [apps](apps/README.md), [tools](tools/README.md), [docs](docs/README.md) | `meng` and the Inspector; `meng-devtools`; [design](docs/design.md) ([中文](docs/design.zh.md)) and a document a topic |

## Agent surface

Every subsystem is a subject with a catalog: `world`, `matter`, `field`, `body`, `rigid3`, `air`, `particles`, `nav`, `lab`. Worlds fork, so an agent tries a move on a branch first. `meng` and `meng mcp` reach the toolkits.

## Status

Preview, apart from the air as a carrier, particles as matter, rollback over a network, the total entry and the audition, which are experimental ([status](docs/status.md)).

### Known limitations

- **Weaker machines** (foundation): frame rates are measured on a desktop discrete GPU; integrated GPUs and mobile devices are unverified.
- **The air and particles as matter** (foundation): experimental; their target and gap are in [docs/status.md](docs/status.md).
- **Rollback over a network** (specialised): `meng.net` has the rollback, no transport.

## In the system

Layer 4, the engine and the toolchain's total entry, on [mlibs](https://github.com/meng-engine/mlibs), [mrender](https://github.com/meng-engine/mrender), [hanim](https://github.com/Sunrisepeak/hanim) and, in `meng.ui` alone, [omui](https://github.com/meng-engine/omui). Apache-2.0.
