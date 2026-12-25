# meng.dynamics

The engine's solved simulation: rigid bodies in 2D (Box2D) and 3D (Jolt) under one contract, what a body is made of, and bodies as agents' subjects. Deterministic, stepped on `mlibs.simulation`'s timeline, with no renderer and no interface; soft bodies and collision are `mlibs.dynamics`. Detail: [dynamics](../../../docs/dynamics.md).

```cpp
namespace rigid3 = meng::dynamics::rigid3;
auto world = rigid3::World::make();                                            // 1/60 s steps
const auto crate = world->add({.at = {0, 4, 0}}, rigid3::Shape::box({0.5f, 0.5f, 0.5f}), material);
world->step();
const auto saved = world->save();   // restore() and branch() run on to the same bits
```

| Feature | Gives |
|---|---|
| `matter` | A body's numbers read from [meng.matter](../matter)'s table |
| `rigid`, `rigid3` | The 2D and 3D families: joints, characters, rays, contacts as a step's output |
| `rigid3-matter`, `rigid3-scene` | Matter on bodies, and bodies with particles in one air |
| `design` | A world's documents as a designed subject |
| `agent`, `rigid3-agent` | The `body` and `rigid3` subjects |
| `cts` | The families' conformance cases (`meng.dynamics.rigid@1`) |

## Edges

A consumer links only the family it takes. A 2D save is valid for the same Box2D version only, and two worlds at one state do not write one image: compare `state_hash`. Articulation, fluids, FEM and MPM are not here.

## Agent surface

- Subjects and addresses: `body` (`meng.dynamics.body@0.1`, one soft body) and `rigid3` (`meng.dynamics.rigid3@0.1`, bodies by id, places in metres).
- Observation: centre, speed, contacts, joints, characters, rays and casts, within a budget.
- Operations: push, drive a motor, walk and jump, step and seek; a branch previews.
- Authority: decided by openas first. Causes and source are not there and are reported unsupported.

Catalogs: [body.ops.xdef.ts](body.ops.xdef.ts), [rigid3.ops.xdef.ts](rigid3.ops.xdef.ts); order of use [body.ops.md](src/agent/body.ops.md).

`mcpp test -p meng.dynamics` runs the rigid families' tests, the solver conformance suite on the CPU reference (`meng.dynamics.cts`) and the agent contract on the subjects.
