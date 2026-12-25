# The field and matter subjects

A field of cells, and a world of matter, are subjects of the agent kernel (`meng.agent`): every operation is decided there first (openas), and the same requests give the same bits.

## `field`: cells as numbers

`meng.cellular.agent` (feature `agent`), interface `meng.cellular.field@0.1`. Catalog: [field.ops.xdef.ts](../modules/kernel/cellular/field.ops.xdef.ts); order of use: [field.ops.md](../modules/kernel/cellular/src/agent/field.ops.md).

| Aspect | |
|---|---|
| Addresses | A cell `[x, y]`, a region `[x, y, width, height]`, a channel its index; a frame is one thing done to the field |
| State | The cells, the steps run, which tiles sleep and the program, on a timeline copied whole; the hash covers all cells |
| Observation | `field.observe`: each channel of a region as least, most, sum and non-zero count, within a `budget` of bytes; `field.cells`: one channel of at most 4096 cells |
| Control | `field.place`: a channel set over a region, a frame of its own |
| Time | `field.step`, `field.seek` within the frames kept |
| Preview | `field.branch`: some steps ahead, a value placed first; the field untouched |
| Causes | `field.explain`: the edits on record that cover a cell (with the actor the session knows) and what the last step changed |
| Not here | Which rule wrote a cell for plain rules: reported unsupported |

## `matter`: in matter's words

Where the cells are matter a second subject stands beside `field` in the same session: `meng.cellular.matter.agent` (feature `matter-agent`), interface `meng.matter.lattice@0.1`. Materials and laws go by name, a law also by its pointer (`/laws/8`), amounts in the channel's unit. Catalog: [matter.ops.xdef.ts](../modules/kernel/cellular/matter.ops.xdef.ts); tasks: [matter.ops.md](../modules/kernel/cellular/src/matter/agent/matter.ops.md).

```cpp
auto world = cellular::matter_agent::World::make(*matter::standard(), {64, 48}, "air");
meng::agent::SubjectSession session({world->field.get(), world->matter.get()});
```

| Operation | What it does |
|---|---|
| `matter.describe` | Materials, channels with units, laws; one material's properties or one law as written |
| `matter.observe`, `matter.at` | A region's cells by material and each channel in its unit; one cell, with its properties where its state changes them |
| `matter.place`, `matter.apply` | A material over a region; a channel `set`, `add` or `take` |
| `matter.explain` | What is on record of a cell, each neighbour with a part followed to its own record, back to who applied what; with `law`, that law judged now |
| `matter.events` | The record as a stream: `ignite`, `go_out`, `melt`, `boil`, `freeze`, `condense`, `burn_out`, `placed`, `applied` |
| `matter.branch` | A copy some steps ahead, a material placed or a quantity applied first |

## The record of causes

At each frame's commit the field's `Witness` compares every cell with the cell it was a step ago, following movement with `Program::origins`. A cell whose material or named state changed is judged again by `Program::why` on the step's input, and what happened is kept: the law, up to 8 values it read, and up to 4 neighbours' parts, as who *gave*, who *took* and what was *beside* it. Edits are on record with their actor. The last 16384 records are kept (`Options::records_kept`); a seek drops what came after. Only awake tiles are looked at, and `why` is called only where something happened; a field no one watches pays nothing. [matter's CTS](../modules/kernel/matter/cts) holds the record to the reference step: what is on record of a step is exactly what the reference says happened in it, with cells at rest and moving.

## The world: the same subject over bodies

The `matter` subject stands on an interface, `agent::Lattice`. A field of its own also keeps time; a `MatterWorld`'s lattice does so through `rigid_agent::WorldLattice` (module `meng.cellular.rigid.agent`, feature `world-agent`), whose time is the game's. It adds to the record what the world's journal says: `blast`, `thrown`, `landed`, `left` (a cell no longer a body's), `dropped` (a still body that came loose, and what it had rested on).

`MatterWorld::watch(true)` makes each step keep a `Journal`: cells thrown and landed, cells that left a body, bodies split, gone and carried, edits from outside, and the lattice step's input and output. It is no part of the state, so a watched world is the same bits as one that is not.

Not yet: a cell a body carried is not followed; a body pushed by a blast or another body is reported as dropped without a cause; a branch's answer lists what the laws would do, not what would fly or fall.

## What happened in a step

Apart from the record, a step says what its reactions did that has a name: `Execution::happened` with up to 8 places a tile, a count of the rest, in tile order whatever ran it. With `matter`, `MatterWorld::happened()` and `events()` are the last step's (what a sound or a score listens to), `impacts()` what landed and `struck()` which bodies met something at speed. None of these is state: hear a step once.

## Tests

The subjects run under the agent kernel's contract suite in [present](../modules/kernel/cellular/present)'s `agent_test` (the `field` subject) and in [meng.matter.cts](../modules/kernel/matter/cts)'s `agent_test` (the `matter` subject: the chain of causes, why not, events, branches, the record against the kernel).
