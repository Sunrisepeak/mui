# Declared data

Contracts, catalogs, themes and project definitions are declared in TypeScript and evaluated to JSON. The JSON is the canonical form that tools and runtime readers take. No project's data needs a project above it to be read.

| Package | What |
|---|---|
| [mlibs.ts](../../base/ts) | TypeScript with no tool: types blanked, data modules evaluated, the script host, values placed and changed |
| [mlibs.json](../../base/json) | JSON with places: pointers, problems at line and column, three-way merge |
| [mlibs.xdef](../../base/xdef) | the container: file names, `$format`, composition; the standard library alone |
| [mlibs.xdef.tool](../../base/xdef/tool) | the kinds' registry, canonical snapshots, the checker, the migration; the program `xdef` |
| [mlibs.ops](../../base/ops) | an operation catalog to its C++ table, listing and reference; `ops-gen` |
| [mlibs.schema](../../base/schema) | a structure declared once: generated plain C++, JSON, checks and differences |

## Types blanked

`strip_types(source)` gives the JavaScript left when every type is replaced by spaces, with every line break kept, so an error's line and column are the TypeScript's and no source map exists. The subset is the erasable one (TypeScript's `erasableSyntaxOnly` with `verbatimModuleSyntax`). What is not erasable (`enum`, `namespace` with code, parameter properties, `import x =`, `export =`, `<T>value`, decorators) is a problem that says what to write instead. It checks no types. A test makes esbuild produce the same JavaScript from the stripped text as from the source, for every `.ts` file of the repository.

## The script host

One `Host` speaks to QuickJS-ng: a context with its module graph and limits (time for each entry, heap, stack). `Language::plain` has no `Date`, no randomness and no I/O, so it gives the same answer every time (content, plugins); `Language::full` is the whole language (an application's scripts). Modules are registered by name or are files imported by path inside a root. Values in and out are nothing, boolean, integer, real or text; errors carry file, line and column in the source as written.

## Data modules

```ts
import { defineContract } from "openmui/define";
export default defineContract({ caption_button: { role: "button" } });
```

`evaluate(file, options)` gives `{kind, json}`: the define function's kind and the value as JSON, keys in the module's order. The default export holds only objects, arrays, strings, finite numbers, booleans and `null`; a function, `undefined`, `NaN`, a `Map` or a cycle is a problem at its JSON pointer. A loop that does not end runs out of its time. The same engine compiles into a page, so a tool there reads a project's modules; an application's page takes their JSON from its build.

## The container

1. A file's name is `<name>.<kind>.xdef.<ts|json|jsonl>`: a data module, a snapshot or data a tool writes, or records a line each.
2. A format is `<kind>@<major>`. In a snapshot it is the top-level `"$format"`, first, and a reader checks it before it reads (`format_problem`). A tool's own document may name its format by its own field.
3. Each kind has one owner, one major version and at most one define module, registered in the owner's manifest; a kind with two owners is a problem.

   ```toml
   [package.metadata.openmui.xdef]
   kinds   = { config = 1, ops = 1 }
   modules = { "omui/define" = ["config", "ops"] }   # where a data module imports define<Kind> from
   ```

4. Within a major only fields are added; a new major comes with its owner's migration.
5. A snapshot is one object `{"$format": …, "<kind>": value}`, the module's key order, compact UTF-8 and a final line break: the same declaration gives the same bytes.

`xdef kinds`, `snapshot`, `check` and `migrate` (the earlier `.omui.` suffix) are the tool's commands. `check` holds that no file keeps the earlier suffix, every kind is registered, and every committed snapshot names its format and matches what its module evaluates to.

## Composition

With the feature `compose` a document is made of others by stable ids: `$from` (an instance), `$layers` (laid over, weakest first), `$override` (fields of an entry by `id`), `$variants` (named overrides a reader chooses) and `{"$lazy": file}`. From weakest to strongest: `$from`, layers, the object itself, overrides, variants. Objects merge by member, arrays whose elements all have an `id` merge by id (`"$remove": true` takes one out), others are replaced. `origin(pointer)` says where each value was written and how it came. Cycles, an override naming no entry and an unknown variant are problems.

## Values changed where they are written

`source::place(text, pointer)` says where a JSON pointer's value is written, in JSON or a module's TypeScript, as a literal or computed. `set`, `insert`, `remove`, `move` and `rename` splice into the literal and leave the rest byte for byte, so a change and its inverse give the text back; a computed value is refused with its line and the two ways out (change the code, or override it in a layer). In a project's modules (`xdef contents`, `set`, `insert`), the literal that made each object is found by running the project with every literal numbered; the tool keeps a change only if evaluating again gives the value asked, and lists every other value that changed with it.

## Catalogs and schemas

`ops-gen <product>.ops.xdef.ts` writes the C++ table of operations (names, effects, parameters, result, cost, undo, cancellation), the tools' listing (JSON), the reference (Markdown) and, with `--js`, a page's interface; `--check` exits 1 when an output is stale. The kernel that serves catalogs is [magent](https://github.com/meng-engine/magent)'s.

`schema-gen <name>.schema.xdef.ts` writes a plain C++ struct per component, laid out by alignment with no hidden padding, its table of fields (name, type, offset, unit, range, default), and TypeScript declarations. One table reads values to and from JSON, checks a parameter, names changed fields and fills defaults. A suite (`mlibs.schema.roundtrip@1`) checks any table. Code is generated rather than reflected, so it can be reviewed and is the same on every compiler. A changed or removed field is a new major.
