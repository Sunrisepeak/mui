# The lattice and the world of matter

`meng.cellular` is prepared integer field rules for dense 2D grids: channels may hold material, phase, age or any state; the kernel has no built-in fire, game or interface. The same kernel carries [matter](matter.md), bodies made of cells, flying cells and a decorative layer. The words a step runs, boundaries and errors are [CONTRACT.md](../modules/kernel/cellular/CONTRACT.md); its agent subjects are [subjects](subjects.md).

## Programs

```cpp
import meng.cellular;
namespace ca = meng::cellular;
const std::array rules{ca::Rule{{ca::Condition::neighbors({0, {1, 1}}, ca::cardinal, {1, 4})},
                                {{0, ca::WriteKind::set, 1}}}};
auto program = ca::Program::prepare(1, rules);
if (!program) { /* code, rule and item */ return; }
auto result = program->step({width, height}, before, after);
if (result) before.swap(after);                                  // the host publishes one complete step
```

Fields are contiguous channel-major `uint32_t`. All predicates and writes read the same input; rules are ordered and the first match wins; conditions are ANDed; writes set, add or subtract saturating; untouched channels are copied. Preparation validates limits, infers the halo and owns the descriptor. A step is exact integer transitions, not a physical solver.

| Stage | What it adds |
|---|---|
| Rules | Counts over explicit offsets; also a neighbourhood's `sum`, `minimum` and `maximum`, and linear writes (terms of a cell or a neighbourhood times a factor, shifted) |
| Transfers | A quantity flowing between a cell and each neighbour, from more to less. Both ends compute the flow from the same two values; a transfer that could take more than a difference is refused at preparation, so what there is of the quantity stays |
| Reactions | One channel is a key into a table of rows and columns; every reaction that holds acts, adds and takes accumulate, a cell becomes the row its column names, and a column may be read as adjusted by the cell's state |
| Exchange | Cells that move in 2 × 2 blocks whose cut takes four positions over ticks: falls, slides, spreads, with a coin from `(seed, tick, block, row)`. Whole cells change places, so nothing is made or lost, and a cell moves at most one place a tick |

`Stages{.rules, .transfers, .reactions, .exchanges}` builds a program; the tick goes in the execution. A boundary is clamp, wrap or constant, and a constant one may be a bath with a value per channel (`open_to`). `push_on` gives the difference a field quantity makes across a rectangle.

## Sparse and parallel execution

Give `step` one byte a tile, kept between steps, and a tile at rest is not run. A tile sleeps when nothing in it or within reach changed (and, where cells move, when no block under any cut could move); the output is the same bits as with every tile run. `Program::wake` marks cells written from outside. With `.parallel = &each` the host's parallel-for runs tiles and blocks in pieces with the same bits; the kernel starts no thread. Times are in the `simulation/cellular-*` cases of tests/bench.

## Matter on the lattice

With the feature `matter`, `ca::lower(*matter::standard())` makes a lattice program: the materials' columns are the table, the transfers are transfers by a column, the adjustments, reactions and conversions the reactions stage. Without movement a step is the reference step's bits, held by [meng.matter.cts](../modules/kernel/matter/cts). With it cells change places by `density` and `phase`: a powder falls and slides, a liquid levels, a gas goes up, a solid stays (that is dynamics'). `events_between` says what became what; `Execution::happened` says which reaction did which named thing where.

## A world with bodies

The feature `rigid` (`meng.cellular.rigid`) makes a body a grid of solid cells that [dynamics](dynamics.md)' rigid family moves as one while the lattice keeps simulating its cells. `MatterWorld` steps the lattice, the rigid world and their coupling in order.

- What the lattice makes of a body's cells is the body's: a cell burnt or melted leaves it, and the body is remade of what is left or falls apart.
- Matter is conserved: what a body moves into changes places with the nearest free gas.
- The field acts on bodies: buoyancy cell by cell, drag, a blast's pressure. Densities are the table's: wood floats, iron sinks.
- The field's own solid cells are collision, rebuilt only where a tile changed.
- `save`, `restore` and `branch` cover the whole world; `mlibs::simulation::Branching<MatterWorld>` is it as a value. The result is deterministic, and sparse execution gives the same bits.

## Verbs, flying cells and decoration

- `verbs` (`meng.cellular.verbs`): `explode`, `heat`, `pour`, `vent`. Each places matter only where there is none and applies amounts; what follows is the laws'. `MatterWorld::converted()` counts cells written over something that was not gas, so a work can be held to turning nothing into anything.
- `particles` (`meng.cellular.particles`): a cell thrown by a law of motion (a pressure slope) or a `blast` flies with its whole state and is a cell again where it lands. Each material's cells in the field and in the air add up to the same.
- `decor` (`meng.cellular.decor`): a second field beside the world, stepped by the same laws, that reads the world and is never read by it: scenery that catches from a real fire. It is not saved or hashed; `restart` rebuilds it after a seek or a load.

![A world of matter with a floating crate, a burning plank and thrown sand](../modules/kernel/cellular/media/matter-world-240.png)

## On screen

[meng.cellular.present](../modules/kernel/cellular/present) turns a field into one image of an mrender `ImageStore`, a pixel a cell, by a palette or by a shade (a row's colour, grain, tints and emission, in whole numbers, the rule `mlibs.math` owns). Only changed tiles are recoloured, uploaded and redrawn, and the incremental frame equals the full one. With the feature `world`, `WorldPicture` adds two ladders, light (glow, baked flames, none) and scenery (alive, still), that a `Governor` lowers and raises; what the world is does not change, only how it is shown.

| glow, scenery alive | baked, still | none, still |
|---|---|---|
| ![](../modules/kernel/cellular/media/ladder-rich.png) | ![](../modules/kernel/cellular/media/ladder-baked.png) | ![](../modules/kernel/cellular/media/ladder-plain.png) |

## On the device

[meng.cellular.rhi](../modules/kernel/cellular/rhi) records the same prepared words as compute work on an `mlibs.rhi` device from one Slang source (SPIR-V and WGSL), for every encoding; a step is the CPU's bit for bit ([its contract](../modules/kernel/cellular/rhi/CONTRACT.md)), and `Painter` writes a field's pixels on the device. [Its suite](../modules/kernel/cellular/rhi/cts) compares every value of every stage, tick after tick. The adapter borrows a device and records commands; the host owns submission, state buffers and replay.

## Checking

`mcpp test -p meng.cellular` holds the kernel to an independent scalar oracle across tile orders and sizes, boundaries, saturation, failed writes and history reconstruction. The kernel imports no clock, device or renderer; taken alone it depends on the small foundation libraries. Trace category `simulation`, spans `simulation.cellular.prepare`, `step` and `tile`.
