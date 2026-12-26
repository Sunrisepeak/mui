# meng.cellular

Prepared integer field rules over dense 2D grids: immutable reads, bounded neighbourhoods, tiled writes, the same bits on any thread order and on a device. No built-in fire, game or interface: channels mean what the application says. Detail: [cellular](../../../docs/cellular.md).

```cpp
import meng.cellular;
namespace ca = meng::cellular;
const std::array rules{ca::Rule{{ca::Condition::neighbors({0, {1, 1}}, ca::cardinal, {1, 4})},
                                {{0, ca::WriteKind::set, 1}}}};
auto program = ca::Program::prepare(1, rules);
auto result = program->step({width, height}, before, after);
if (result) before.swap(after);          // the host publishes one complete step
```

| It offers | |
|---|---|
| Stages | Rules, conserving transfers, a table with reactions, cells that move in 2 x 2 blocks |
| Cost | Sparse execution (a tile at rest is not run) and a host parallel-for, same bits |
| Features | `matter` (lowered [meng.matter](../matter)), `rigid` (bodies of cells, `MatterWorld`), `verbs`, `particles`, `decor` |
| Agents | `agent` (the `field` subject), `matter-agent` and `world-agent` (the `matter` subject) |
| Beside it | [present](present) (on screen), [rhi](rhi) (on a device), [meng.matter.cts](../matter/cts) (held to the reference step) |

## Contract and edges

Exact integer transitions, not a physical or chemical solver: no float integration or ordered updates. Invalid shapes, boundaries or aliases fail before any write; the encoding and errors are [CONTRACT.md](CONTRACT.md). No streamed halo exchange, multi-cell movement arbitration or task pool.

## Agent surface

- Subject and addresses: `field` (`meng.cellular.field@0.1`, cells, regions, channels) and, for matter, `matter` (`meng.matter.lattice@0.1`, materials and laws by name).
- Observation: regions as numbers within a budget; `matter.explain` says why a cell is what it is.
- Operations and effects: place or apply over a region (a recorded frame), step, seek.
- Causes: edits with their actor and, for matter, the record of causes made at each commit.
- Preview: `field.branch` and `matter.branch` run a copy; the field is untouched.
- Authority: decided by openas before every operation. Plain rules have no record of which rule wrote a cell.

Both subjects, their catalogs and tasks: [subjects](../../../docs/subjects.md).

`mcpp test -p meng.cellular` holds the kernel to an independent oracle; `-p meng.cellular.present` and `-p meng.matter.cts` hold the subjects.
