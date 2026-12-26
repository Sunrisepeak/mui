# meng.matter

What things are made of, the state each instance carries, and laws that read properties and never a material's name, so a material that only says its properties takes part in everything. Definitions are data; a step is the same bits on every machine. Detail: [matter](../../../docs/matter.md).

```cpp
import meng.matter.json;   // the kernel and a definition from its JSON snapshot
namespace matter = meng::matter;

auto program = matter::prepare_document(snapshot, "world.matter.xdef.json");   // or matter::standard()
std::vector<std::uint32_t> state = program->fresh(instances, *program->material("air")), next = state;
program->place(state, instances, 7, *program->material("wood"));
matter::Workspace workspace;
std::vector<matter::Event> events;
if (program->step({instances, pairs}, state, next, workspace, &events)) state.swap(next);
```

| It offers | |
|---|---|
| Definitions | Columns, materials, channels and laws (transfer, reaction, adjustment, move), laid over by packs |
| Explanation | `Program::why` says one instance's step: each law judged, what it read, what flowed from whom |
| Looks | Feature `appearance`: colours by material and phase, states that read a channel, as data |
| Carriers | Lattice cells, bodies, particles and air; [meng.matter.cts](cts) holds them to the reference step |

## Edges

The package holds no state and no renderer: a carrier keeps the state and moves what moves. Fields that act at a distance are not here. The arithmetic is [CONTRACT.md](CONTRACT.md).

## Agent surface

No subject of its own: an agent reaches a world through its carrier's subject (`matter` on the [lattice](../../../docs/subjects.md)). It gives `Program::describe`, the `defineMatter` types with located problems, `Look::describe`, a pure `prepare` to try a change on a copy, and `why`. Designing a definition is [the material lab](lab)'s.

`mcpp test -p meng.matter` runs the standard definition on rows and small grids and the preparation contract.
