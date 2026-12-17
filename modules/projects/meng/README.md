# meng

An agent-native game engine system in which people and agents develop and play as equals.

![A hearth in a cavern of matter: fire on wood, sand and water, every pixel a cell under the same laws](kernel/matter/media/hearth.png)

## Signature features

| Feature | Label | Evidence |
|---|---|---|
| Deterministic simulation, replay and branching by default: a world is a value, restored and run again to the same bits frame by frame | preview | [coupling_test](kernel/matter/cts/tests/cts/coupling_test.cpp), [runtime_test](game/runtime/tests/runtime_test.cpp) |
| Laws, not scripts: physics moves, chemistry changes state; a law names properties, never a material, and runs on cells, bodies, particles and the air alike | preview | [the matter suite](kernel/matter/cts), [ladder_test](kernel/matter/cts/tests/cts/ladder_test.cpp) |
| Agents play as people do: the same actions, declared fairness tiers, authorised through openas | preview | [runtime_test](game/runtime/tests/runtime_test.cpp), [playtest_test](game/playtest/tests/playtest_test.cpp) |
| Agents develop as people do: a game runs headless, every subsystem a subject an agent observes and controls | preview | [world.ops.xdef.ts](game/runtime/world.ops.xdef.ts), [the Inspector](tools/inspector/README.md) |
| One command over every project's toolkit: `meng` | experimental | [meng.cli](tools/cli/README.md) |

## Start

```toml
[dependencies]
meng.matter = { git = "https://github.com/meng-engine/meng", rev = "…" }  # the commit the train names
```

A cavern of matter with a fire of its own — a floor, a post of wood alight at its foot, a crate afloat in a pool; what burns, floats and falls follows from the laws:

<!-- code: kernel/matter/cts/tests/cts/ladder_test.cpp#cavern -->
```cpp
// A cavern with a fire of its own: a floor, a post of wood alight at its foot, a crate afloat in a pool.
std::unique_ptr<bodies::MatterWorld> cavern() {
    auto world = *bodies::MatterWorld::make(standard(), {.shape = {96, 56}, .tile = {16, 16}, .seed = 5, .fill = "air"});
    world->place({0, 50, 96, 6}, material("stone"));
    world->place({20, 36, 3, 14}, material("wood"));
    world->set(*standard().channel("temperature"), {20, 48, 3, 2}, 1000 * 256);
    world->place({56, 42, 2, 8}, material("stone")), world->place({88, 42, 2, 8}, material("stone"));
    world->place({58, 44, 30, 6}, material("water"));
    world->place({68, 38, 5, 4}, material("wood"));
    (void)world->carve({68, 38, 5, 4});
    return world;
}
```

## Agent surface

Every subsystem is a subject of the agent kernel with its catalog: `world` (a running game: state, steps, an agent player's lane; [world.ops.xdef.ts](game/runtime/world.ops.xdef.ts)), `matter` and `field` (cells; [kernel/cellular](kernel/cellular)), `body` and `rigid3` ([kernel/dynamics](kernel/dynamics)), `air` ([kernel/field](kernel/field)), `particles`, `nav`. Each answers `describe`; a world forks, so an agent tries a verb on a branch before doing it. The command `meng` (and `meng mcp`) reaches them all.

## Packages

Twenty-seven packages in two halves with omui between them, and the tools; one row a package with its label is [docs/packages.md](docs/packages.md).

| Half | Packages |
|---|---|
| [kernel](kernel/README.md) (below the UI) | simulation: [matter](kernel/matter) (laws, its suite, the lab), [cellular](kernel/cellular) (and its device kernel), [dynamics](kernel/dynamics), [field](kernel/field), [particles](kernel/particles); media: [audio](kernel/audio), [video](kernel/video) |
| [game](game/README.md) (above the UI) | [world](game/world), [runtime](game/runtime), [playtest](game/playtest), [input](game/input), [nav](game/nav), [ui](game/ui) (the bridge, the one package that knows omui) |
| [tools](tools/README.md) | `meng` (the total entry), `meng-inspector`, `meng-audition`, `meng-devtools` |

## Status

Preview: matter, the lattice, 2D and 3D rigid bodies, audio and space, video, the material lab, the game layer. Experimental: the air as a carrier, particles as matter, rollback over a network, the total entry and the audition. Labels with evidence: [docs/status.md](docs/status.md).

### Known limitations

- **Weaker machines** (foundation): D-187 is measured on the development machine's RTX 4080; integrated GPUs and mobile devices are unverified.
- **The air and particles as matter** (foundation): experimental; their target and gap are in [docs/status.md](docs/status.md).
- **Rollback over a network** (specialised): `meng.net` has the rollback, no transport.

## In the system

Layer 4: the engine and the toolchain's total entry. Depends on [mlibs](https://github.com/meng-engine/mlibs), [mrender](https://github.com/meng-engine/mrender), [hanim](https://github.com/Sunrisepeak/hanim) and, in the bridge `meng.ui` alone, [omui](https://github.com/meng-engine/omui). Its kernels need no UI; a game runs headless. Used by the [showcase](https://github.com/meng-engine/showcase), [site](https://github.com/meng-engine/site) and the toolkits it finds at run time ([gongfu](https://github.com/meng-engine/gongfu)'s studio, [Meng Studio](https://github.com/meng-engine/mstudio)). The train: [mui](https://github.com/Sunrisepeak/mui).

## Licence

Apache-2.0 (`LICENSE`).
