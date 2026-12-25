# mlibs.schema

A structure declared once and read by everything that keeps, sends, compares or checks its values. Label: **preview**.

A component's fields are declared in TypeScript (`<name>.schema.xdef.ts`, kind `schema@1`); [`schema-gen`](tool) writes a plain C++ struct, its table and the TypeScript declarations. This package is what a reader takes, without the generator's evaluator.

```ts
import { defineSchema } from "mlibs/define";
export default defineSchema({ module: "game.parts", namespace: "game",
  components: { Health: { fields: { current: { type: "u16", unit: "hp", max: 999, default: 100 } } } } });
```

- **Types**: `bool`, `u8`…`i64`, `f32`, `f64`, `vec2`–`vec4`, `quat`, `id`, `choice`; a field may state unit, doc, min, max, default.
- **Layout**: by alignment, largest first; no hidden padding, so a value's bytes are its content.
- **One table**: `to_json`, `from_json` (a problem at its pointer writes nothing), `check`, `changed`, `fill_defaults`.
- **Suite** (feature `cts`, `mlibs.schema.roundtrip@1`): checks any table's JSON round trip and bounds.
- A changed or removed field is a new major, migrated by `xdef migrate`; adding one is an addition. Lint `schema` holds generated code to the declaration.

More in [declared data](../../mlibs/docs/data.md).
