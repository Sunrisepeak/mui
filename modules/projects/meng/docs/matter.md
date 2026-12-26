# Matter: laws as data

`meng.matter` says what things are made of, what state each instance carries and what laws change it. A law reads properties, never a material's name, so a material that only states its properties takes part in everything. Physics moves things; chemistry changes state. Fire does not know wood: it raises a temperature, and whatever has fuel, an ignition point below that temperature and oxygen beside it burns. The arithmetic of a step is [CONTRACT.md](../modules/kernel/matter/CONTRACT.md).

## A definition

```ts
// world.matter.xdef.ts: data, evaluated to the JSON snapshot the kernel reads
import { defineMatter } from "omui/define";
export default defineMatter({
  materials: {
    air:  { phase: "gas", density: 1.2, oxygen: 1 },
    wood: { density: 600, ignition: 570, fuel: 400, heat: 80, burnt: "ash" },
    ash:  { phase: "granular", density: 400 },
    // water, steam, ice ...
  },
  laws: [
    { transfer: "temperature", by: "thermal" },
    { when: "wetness > 0", raise: { ignition: "wetness * 40" } },
    { when: "temperature >= ignition && burned < fuel && near.oxygen > 0", add: { burned: "burn_rate" }, flag: "burning" },
    { when: "phase == liquid && boiling > 0 && temperature >= boiling", become: "boiled" },
  ],
});
```

```cpp
import meng.matter.json;   // the kernel and a definition from its JSON snapshot
namespace matter = meng::matter;

auto program = matter::prepare_document(snapshot, "world.matter.xdef.json");   // problems by JSON pointer
// or matter::standard(): the standard definition, carried in the module
std::vector<std::uint32_t> state = program->fresh(instances, *program->material("air")), next = state;
program->place(state, instances, 7, *program->material("wood"));
matter::Workspace workspace;
std::vector<matter::Event> events;
if (auto stepped = program->step({instances, pairs}, state, next, workspace, &events)) state.swap(next);   // one tick
```

## The model

| Term | Meaning |
|---|---|
| Column | A property every material has a value of: a number with a unit and range, a phase, or a material (what it becomes). Standard columns cover mechanics, heat, burning, water, electricity and what a material becomes (`frozen`, `melted`, `boiled`, `condensed`, `burnt`). A definition adds its own |
| Material | A row; what it does not say is the column's default |
| Channel | What each instance carries, unsigned 32-bit: `material`, `temperature`, `wetness`, `charge`, `burned`, `burning`, `damage`, `pressure`, `phase_heat`, and a definition's own. A channel may start from a property, reset on conversion, and name the events of leaving 0 and returning |
| Law | A *transfer* (a channel flows between neighbours from more to less, by the lesser of their two values of a property, counted the same at both ends), a *reaction* (where a condition holds, channels are added to, taken from or set, a flag raised; with `become`, a conversion into the material its own property names), an *adjustment* (a property as other laws read it, raised or lowered by state), or a *move* |
| Condition | Comparisons joined by `&&`, between sums of channels, properties, `near.` sums over neighbours and whole numbers; a term times a whole number, divided by a power of two. Written in units (`temperature >= 373` is kelvin). Forms a law cannot state (`\|\|`, a product of two names, division by 3) are refused at their column |
| Carrier | Whoever has instances and says which are beside which, with a weight: lattice cells, bodies and contacts, particles, samples of an ambient field. How much each instance holds (`capacity`) shares a transfer over it; how much of it reacts (`exposed`) scales what is extensive |
| Program | The definition prepared once into an immutable plan: names resolved, values checked, conditions parsed; refused with a code, a JSON pointer and what to write instead |

**No law names a material.** `material == wood` or `become: "steam"` is refused (`matter.names-material`). A special case that must name one says `recipe: true`, and `Program::recipes()` counts them; the count should stay near none.

**Whole numbers, in units.** Every value a law reads is an unsigned 32-bit integer and every sum saturates, so a step is the same bits on every machine. A column or channel has a number of bits after the point (`fraction`): temperature is stored in 256ths of a kelvin, so a small flow still flows.

## One step

Every law reads the step's input; nothing one law writes is seen by another in the same step.

1. **near**: what some law reads of the neighbours, summed by weight;
2. **flows**: each transfer, pair by pair, the same amount lost at one end and gained at the other;
3. **laws**: per instance, its properties as its state leaves them, then every reaction and conversion that holds;
4. **commit**: per channel, the first `set`, plus what is added, less what is taken, less what flowed out, plus what flowed in; a conversion changes the material and resets the channels that say so;
5. **events**: an instance became another material, or a named channel left 0 or returned to it.

A transfer whose neighbours could together take more than an instance has is refused before anything is written (`matter.unstable`), not clamped. A carrier that is `crowded` shares each pair's flow by the more crowded end.

**Why.** `Program::why(carrier, input, instance)` is the same step for one instance, keeping what the step discards: every law judged (held, or the comparison that failed first) with what it read, what each transfer carried to and from each neighbour, each neighbour's part of every near sum, and the channels after, bit for bit what `step` writes. It reads only the pairs that name the instance. `Causes` records it across carriers and `explain` walks back to where a thing began.

## Packs and laws that move

A pack is a document of the same form that says only what it adds. `overlay(base, pack)` and `standard_with(packs)` put them over a definition. A pack adds and never replaces: a column, channel or law of a name the base has is a clash, every clash is said, and the same row said twice the same way is not a clash. A pack may bring a law the world did not have.

A **move** law has no condition and changes no state: `{ name: "gravity", move: { toward: [0, 1], accel: 9.8 } }`, or down or up a channel's slope (`{ name: "pressure throws", move: { down: "pressure", from: 300, speed: 0.003 } }`), optionally scaled `by` a property. The step leaves it to the carriers, each of which moves what it holds. [packs/magnetism](../modules/kernel/matter/packs/magnetism.matter.xdef.ts) is a whole new law: a lodestone gives a field, the field spreads and fades, magnetic things are drawn up it. [packs/convection](../modules/kernel/matter/packs/convection.matter.xdef.ts) is one adjustment, warm air is lighter; it is not part of the standard definition. A gas does not leave a field, so a shaft to an open edge loses no heat faster with it.

Not yet: fields that act at a distance (a channel spreads between neighbours only).

## The standard definition and what comes of it

[standard.matter.xdef.ts](../modules/kernel/matter/standard.matter.xdef.ts) is 17 materials and their laws, none naming a material. Run on the lattice, with cells that move, it gives these without a scene rule: sand sinks through water and piles; oil comes up and lies on water and burns there; wood burns piece by piece and wet wood does not catch; water puts a fire out, becomes steam, rises and condenses; lava sets as stone and boils water; ice melts beside a fire; heat and charge go through iron and stop at what does not conduct; gunpowder, with its own oxygen and `blast`, throws what is loose; alcohol, added as two rows, floats, boils, catches and burns by the laws water and wood use ([emergence_test](../modules/kernel/matter/cts/tests/cts/emergence_test.cpp)).

## Carriers and conformance

A carrier takes the kernel without JSON (`default-features = false`) and adapts on its own side: [meng.cellular](cellular.md) lowers a program to the lattice's, `meng.dynamics` reads the mechanical columns, and [particles](../modules/kernel/particles) and [the air](../modules/kernel/field) step it over their own neighbourhoods. [meng.matter.cts](../modules/kernel/matter/cts) (contract `meng.matter.carrier@1`) steps small worlds by the reference and by a carrier and compares every value after every step: heat, fire, wetness, changes of phase, charge, mixtures of every material, values at the ends of 32 bits, a material added as rows and a definition of its own.

## What it looks like

A look is data too, apart from the laws: another pack changes the look and nothing of what happens. The feature `appearance` (module `meng.matter.appearance`) reads it; `standard_look(program)` or `look_document` give a `Look`.

```ts
import { defineAppearance } from "omui/define";
export default defineAppearance({
  phases:    { granular: { color: "#b9a377", grain: 0.16 } },        // a material no one named: by its phase
  materials: { wood: { color: "#8a5a2b", grain: 0.12 } },
  states: [ { name: "glows with heat", by: "temperature", from: 800, to: 1500, color: "#ff4a0c", mix: 0.85, emits: true } ],
});
```

A material takes the pack's colour and grain or, where the pack has never heard of it, its phase's. A state reads one channel along a range and moves the colour toward its own; `to` may be the thing's own property, `emits` makes it give light, `of` keeps it to some phases. A state never names a material. `Look::shade()` gives it as `mlibs.math`'s `color::Shade`, the one rule every carrier is drawn by.

![A hearth of matter drawn by the CPU renderer](../modules/kernel/matter/media/hearth.png)

## Using it

A definition and its plan hold no state: the state stepped is the carrier's, and an agent reaches it through the carrier's [subject](subjects.md). To design a definition, edit a row and watch a scene under it in [the material lab](matter-lab.md). Without it: write `*.matter.xdef.ts`, run `xdef snapshot`, call `prepare_document` and read the problems, check `describe()`, then run a small scene and read the channels by name.

Trace: category `simulation`, spans `simulation.matter.prepare` and `simulation.matter.step`.
