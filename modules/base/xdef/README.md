# mlibs.xdef

Declared data's container: a data file's name (`<name>.<kind>.xdef.<ts|json|jsonl>`), its format identifier (`<kind>@<major>`) and composition by stable ids. The standard library alone.

```cpp
import mlibs.xdef;
// format_problem(text, kind, major): a reader's first check of a snapshot's `$format`, whatever JSON reader it uses.
```

- It knows no kind's fields: a kind's define module, reader and suite are its owner's.
- Its [tool](tool) holds the kinds' registry, the canonical snapshot, the checker and the migration; `xdef` is that tool's program. A runtime reader so carries no evaluator.
- The feature `compose` (module `mlibs.xdef.compose`) merges documents (`$from`, `$layers`, `$override`, `$variants`, `$lazy`) and says where each value was written; it takes `mlibs.json`.
- Within a major only fields are added. `xdef` is an internal code name; its suffix is persisted, so renaming it would need a migration.

The rules: [declared data](../../mlibs/docs/data.md).
