# mlibs.ts

TypeScript with no tool: types blanked to the JavaScript under them, and declared data modules evaluated, deterministic and bounded, to the JSON they stand for.

```cpp
import mlibs.ts;
// strip_types(source): the JavaScript with types replaced by spaces; lines and columns kept.
// evaluate(file, options): {kind, json} of a data module's default export.
```

| Part | What |
|---|---|
| `:strip` | the erasable subset; anything else is a problem saying what to write; checks no types |
| `:host` | one place that speaks to QuickJS-ng: module graph, limits, errors at source positions |
| `:data` | data modules to JSON: no clock, random or I/O; time, memory and stack bounded |
| `:source` | where a value is written, and `set`, `insert`, `remove`, `move`, `rename` that keep the rest byte for byte |

It knows no kind: a define module (`"openmui/define"`, a project's own) is its owner's, given with the options. Type checking is `tsc`'s (`omui check`). A computed value is refused for editing, with its place and the ways out.

Details: [declared data](../../mlibs/docs/data.md). Test: `mcpp test -p mlibs.ts`.
