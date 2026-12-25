# Dynamics: solved simulation

`meng.dynamics` is the engine's solved simulation: rigid families in 2D and 3D, what a body is made of, and bodies as agents' subjects. It is deterministic, stepped on `mlibs.simulation`'s timeline, with no renderer and no interface. The solver core (swept collision, XPBD soft bodies, their inspection) is `mlibs.dynamics`, which this package builds on.

## Parts and features

| Part | Feature | What |
|---|---|---|
| materials | `matter` | `params_of(table, material, area)` reads mass, friction, restitution, compliance and shape stiffness from [matter](matter.md)'s table; a consumer with no materials takes no table |
| 2D rigid | `rigid` | Box2D 3.2 under this contract |
| 3D rigid | `rigid3` | Jolt Physics 5.6 under the same contract |
| matter on 3D bodies | `rigid3-matter` | `meng.dynamics.objects`: each body an instance of matter, the bodies touching its pairs, the air about it a bath until the air carrier gives it. Fire spreads to a body leaning on it; rain wets what is open to the sky; a body holds by its mass and reacts over its surface |
| bodies and particles | `rigid3-scene` | Two carriers as two groups of one field step |
| world design | `design` | The `world` documents of a directory read, checked and written back, as a designed subject |
| suite | `cts` | The families' conformance cases |
| agents | `agent`, `rigid3-agent` | The `body` and `rigid3` subjects |

A consumer that does not take a family links none of its library. Libraries are reached through `mwrap`.

## The rigid contract

```cpp
namespace rigid3 = meng::dynamics::rigid3;
auto world = rigid3::World::make();                        // 1/60 s, gravity along -y
const auto crate = world->add({.at = {0, 4, 0}}, rigid3::Shape::box({0.5f, 0.5f, 0.5f}), material);
world->step();
for (const rigid3::Contact& c : world->contacts()) { /* who met whom, where, how fast */ }
const auto saved = world->save();                          // the whole state at a step boundary
auto branch = world->branch();                             // a world of its own from here
world->restore(saved);                                     // every id still names its body
```

- **Rollback and branches, bit for bit.** A saved state restored and run again gives the uninterrupted run's bits. A 2D image is valid for the same Box2D version only, so it serves rollback, undo and branches within a run; what is kept across versions is the application's own state.
- **The suite** (`declare_rigid`, contract `meng.dynamics.rigid@1`): the world contract and ids across an image and a branch. On Jolt two worlds at one state also write one image; Box2D writes its structures as they lie in memory, so its family reports that case unsupported: compare states by `state_hash`. A damaged image is refused with the world unchanged.
- **The same bits everywhere.** Built cross-platform deterministic (no contraction, no fast math); the wraps' CI checks one scene on each desktop platform and wasm32, with several worker counts.
- **3D features.** Boxes, spheres, capsules, hulls, meshes as ground, compounds, sensors, fast bodies (`bullet`); joints as data on the world (fixed, hinge, slider, distance, point, cone) with motors; walking characters; rays, shapes and shape casts asked of the world; contacts and where characters stand are a step's output.

## World design

With `design`, the documents of a directory (`<name>.world.xdef.json` or `.ts`, `world@2`: settings and entities — bodies, characters, emitters of particles, components, behaviours — or a part another world instances) are a subject `world`: `tree`, `props`, `time`, `space` and `diff`, and writes that go where each value is written in the source, built before they are written and taken back as they were. A behaviour (`<name>.system.xdef.ts`, `system@1`) is compiled once into an `mlibs.expr` program; loops and blocks are refused. Catalog: [world.design.ops.xdef.ts](../modules/kernel/dynamics/world.design.ops.xdef.ts). Playing a world is [meng.runtime](game.md)'s.

## Agent subjects

| Subject | Operations | Catalog |
|---|---|---|
| `body` (`meng.dynamics.body@0.1`): one soft body | `observe`, `particles`, `contacts`; `push`; `step`, `seek`; `branch` | [body.ops.xdef.ts](../modules/kernel/dynamics/body.ops.xdef.ts), [body.ops.md](../modules/kernel/dynamics/src/agent/body.ops.md) |
| `rigid3` (`meng.dynamics.rigid3@0.1`): a 3D world, bodies by id, places in metres | `observe`, `bodies`, `joints`, `where`, `ground`, `ray`, `cast`; `push`, `drive`, `move`, `jump`; `step`, `seek`; `branch` | [rigid3.ops.xdef.ts](../modules/kernel/dynamics/rigid3.ops.xdef.ts) |

Observations fit a `budget` of bytes (contacts left out first, `more` counts them). **Causes** and **source** are not there yet and are reported unsupported. The 2D rigid family has no subject of its own: its worlds are reached through what holds them ([the world of matter](cellular.md)).

## Looking and measuring

`inspect`'s `report(body)` and `explain(body)` say in numbers and words what a body is doing. `tests/bench` holds `dynamics/softbody-24` and `-96` (no allocation a step) and the rigid families beside the solvers called directly, at the same places for every body and under a budget on the wrapper's cost.

Not yet: articulation, fluids, FEM, MPM, each its own feature when it comes.
