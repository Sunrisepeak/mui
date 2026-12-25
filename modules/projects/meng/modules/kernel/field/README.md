# meng.field

The air and what moves it, as one more carrier of [meng.matter](../matter): a sparse lattice of coarse cells, made in blocks of 8³ only where something is. Each cell is an instance of matter and the standard laws run between neighbouring cells as on bodies and particles; what the carrier adds is the wind, which warm air makes and which carries the heat.

```cpp
import meng.field;
namespace field = meng::field;

auto air = field::Field::make(program, {.air = *program.material("air"), .wind = {2, 0, 0}}).value();
air.cover({0, 2, 0}, 6);                                    // cells about a place
air.set(*air.cell_at({0, 0.5f, 0}), temperature, hot);      // a quantity applied
air.step(guests);                                           // the laws across cells and guests, then the wind
air.wind_at({0, 3, 0});                                     // what a body or a particle there is pushed by
```

- **Wind**: buoyancy from warmth, a return toward the far wind, self-advection, pressure iterations, then the temperature advected.
- **Guests**: another carrier's instances for a step (bodies, particles), with pairs among them and where each is.
- **Determinism**: cells and pairs in a fixed order, floats without contraction: the same bits everywhere; a copy is a branch.

Behind: a coarse grid, no obstacles in the wind (bodies do not block it), heat capacity not by volume.

## Agent surface

Subject `air` (`meng.field.air@0.1`), feature `agent`; a place is `[x, y, z]` in metres. Observation: `air.observe` (cells, wind, each channel's range, within a budget), `air.at`. Operations: `air.set`, `air.step`, `air.seek`; `air.branch` previews. Causes: `air.explain` says which laws held and what flowed in and out of a cell. Authority: decided by openas first. Not yet: the source back across carriers. Catalog: [air.ops.xdef.ts](air.ops.xdef.ts), order of use [air.ops.md](src/agent/air.ops.md).

`mcpp test -p meng.field` holds it to the agent contract and lights a fire through the session.

## Experimental

- **Target**: the ambient carrier of matter — air, heat, wetness and wind — giving physical magnitudes under the same laws as the other carriers, on the CPU reference and the GPU.
- **Now**: the sparse lattice of 8³ blocks, buoyancy, semi-Lagrangian advection, a fixed count of pressure iterations; Glade the one work that uses it, beside meng.dynamics' `rigid3-matter`.
- **Gap**: no radiation (R11b's P1 channel); magnitudes not checked against hand physics; no GPU path.
- **Limits**: a coarse grid (1 m cells); bodies do not block the wind; a cell is one instance of matter (its heat capacity not by its volume); the CPU only.
- **Graduation to preview**: R11's magnitudes within tolerance, a contract suite run on every tier-1 row, a second consumer.
