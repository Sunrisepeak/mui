# mlibs.schema

A structure declared once and read by everything that keeps, sends, compares or checks its values (D-388; [the world plan](../../../.agents/docs/2026-12-21-meng-world-design.md) §5.1). A component's fields are declared in TypeScript, `<name>.schema.xdef.ts` (the kind `schema@1`, `defineSchema` from `"mlibs/define"`); its generator, [`schema-gen`](tool), writes a plain C++ struct and its table, and the TypeScript declarations. This package is what a reader takes, without the generator's evaluator.

```ts
import { defineSchema } from "mlibs/define";
export default defineSchema({
  module: "game.parts", namespace: "game",
  components: {
    Health: { fields: { current: { type: "u16", unit: "hp", max: 999, default: 100 }, regen: { type: "f32", unit: "hp/s" } } },
  },
});
```

```cpp
game::Health health;                                                     // generated: plain, trivially copyable
std::string json = schema::to_json(game::Health_info, schema::bytes_of(health));
if (auto problem = schema::from_json(game::Health_info, node, schema::bytes_of(health), "/entities/3/components/Health")) …
```

- **Types**: `bool`, `u8` … `i64`, `f32`, `f64`, `vec2`, `vec3`, `vec4`, `quat` (lanes of f32), `id` (an entity's, u64), `choice` (one of its `values`, kept as its index). A field is a type's name, or `{ type, unit, doc, min, max, default, values }`.
- **Layout**: fields are laid out by alignment, largest first, declaration order among equals, so nothing is padded between them; the tail to the alignment is an explicit, zeroed array. A value's bytes are its content: a copy, a hash or a comparison of them is one of the value (`meng.world` snapshots copy them). The generated struct asserts its size and alignment.
- **The table** (`ComponentInfo`, `FieldInfo`): each field's name, type, offset, unit, range, default and words, in the declared order. The generated C++ holds it as constants (`<Name>_info`, `components`); a program without the C++ reads the snapshot (`Schema::read`), laid out the same.
- **Readers of the one table**: a value to and from JSON (`to_json`, `from_json`: a member no field has, a value of another type, one out of range or past the type is a problem at its pointer, and nothing is written), a parameter checked before an action runs (`check`), the fields two values differ in (`changed`), defaults (`fill_defaults`). The world document's components, its diff and merge by field, saves and rollback, network replication, an agent's view and its actions' parameters all read these.
- **Its first reader**: a world's directory (meng.dynamics.design) — a component a `<name>.schema.xdef.ts` beside the worlds declares is checked against its table when the world is read (a value past its range refuses the change that wrote it, at its pointer), and each of its fields is a typed property of the entity (`components.Health.current`: its type, unit and range), written where it is.
- **The round trip it promises** (feature `cts`, module `mlibs.schema.cts`, `mlibs.schema.roundtrip@1`): `declare_roundtrip(components, who)` checks any table — its defaults to JSON and back the same bytes, each field's bounds taken and a value past them refused at its pointer with nothing written, a member no field has refused, the one field changed named by `changed`, a parameter of the field's type checked and another refused.
- **Current**: lint `schema` holds every declaration readable and, where it names its code (`generated`), that code what schema-gen makes now.
- **Versions**: adding a field is an addition; a changed type or a removed field is a new major, migrated by `xdef migrate`.
- **Why generated, not reflected**: C++26 reflection is used only in `omui.reflect`; a generated layout can be reviewed, and is the same on every compiler.
