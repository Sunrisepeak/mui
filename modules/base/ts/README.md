# mlibs.ts

TypeScript with no tool, below every project: its types blanked to the JavaScript under them, here and on the Web, and declared data modules evaluated, deterministic and bounded, to the JSON they stand for (D-138, D-139, D-209).

It is the tool kernel's (stage 0, D-205): the generators, the lint, the runtime and every project's tools read TypeScript through it, so no project's data needs a project above it to be read. It knows no kind: a kind's define module (`"openmui/define"`, `"omui/define"`, a project's own) is its owner's, given with the options.

## Types blanked (`:strip`)

`strip_types(source)` gives the JavaScript left when every type is replaced by spaces. Every line break stays, so a line and column in an error are the TypeScript's, and there is no source map to keep. `compile(file)` and `compile_source(text, name)` give that JavaScript or the problems as `name:line:column: text`.

`imports(source)` reads a module's static imports without running it, using the same one-pass parser. For each statement, `export … from` and `import()` call it gives the module and the names taken, as that module exports them; type-only names are left out. `everything` marks `import * as`, `export *` and `import()`, which may use any name; an `import()` of a computed specifier is a module of unknown name. An application's build derives the components it carries from these imports (B7b).

- **The subset** is the erasable one: TypeScript 5.8's `erasableSyntaxOnly` with `verbatimModuleSyntax`, the subset Node runs as it is. That covers annotations, `interface`, `type`, `declare`, `as`, `satisfies`, `!`, generics, `implements`, access modifiers, overloads, `abstract` members, index signatures, `import type` and `type` specifiers.
- **What is not erasable** is a problem, with its place and what to write instead: `enum`, `namespace` with code, parameter properties, `import x =`, `export =`, `<T>value` and decorators. These are forms TypeScript would have to turn into other code.
- **How statements end** is kept. Where blanking would change it, a `;` goes into the blank: after a type that ends a statement, and where a whole statement or member goes. An arrow's return type over several lines has its `)` moved to the type's last column, since JavaScript allows no line break between `)` and `=>`.
- **It checks nothing.** Types are checked by tsc (`omui check`) against the `.d.ts` generated from the contracts.
- **How it works**: one pass of a skimming parser. It knows JavaScript's grammar well enough to tell where a type begins and ends, and builds nothing. Ambiguities are decided as TypeScript decides them: an arrow's head is tried and taken back when it is not one, and `f<T>(x)` is a call with type arguments only when what follows could not continue an expression. Its cost is linear. The tests hold it to a few milliseconds per thousand lines in an unoptimised build.
- **Its tests** check it byte for byte against its cases, and against esbuild. For every case, for `tests/typescript/corpus.ts` and for every `.ts` file in the repository, esbuild must make the same JavaScript of the stripped text as of the TypeScript.

## The script host (`:host`)

One place speaks to the script engine (QuickJS-ng). A `Host` is a context of its own with its module graph, limits and errors; what an owner lets a script do is the functions it adds and the modules it registers.

```cpp
Host host(Language::plain, {.time = std::chrono::milliseconds(500)}, {.root = project});
host.module("meng/audio", source);                      // an owner's module, imported by name
host.add("__meng", "knob", 3, [](Call& call) -> Answer {  // __meng.knob(…)
    const auto where = call.at();                         // the call in the script as written
    return Value(call.number(1));
});
const auto run = host.run(code, "/project/src/film.ts");  // the entry and what it imports
```

- **Two languages.** `Language::plain` is the language alone, the same answer every time (content, plugins); `Language::full` is the whole language (an application's scripts).
- **Modules** are registered by name (`module`), made when asked (`Modules::named`), or files imported by path, inside `Modules::root` when one is given. `change(file, text)` puts a text in a file's place; `loaded` and `dependents` say what was read and who imports it.
- **Limits.** A time for each entry into the script (0: none), its heap and its stack.
- **Errors** carry the message, the stack and `at`: file, line and column in the source as written (blanking the types keeps both).
- **Values** in and out are nothing, a boolean, an integer, a real number or a text; a function is kept by a `Ref`; a function that answers later returns `Pending`, a promise the host makes.

## Data modules (`:data`)

```ts
// caption_button.contract.xdef.ts
import { defineContract } from "openmui/define";
import { enumOf } from "./shared";

export default defineContract({
  caption_button: { role: "button", props: { kind: enumOf(["minimize", "close"], "close", "What it does.") } },
});
```

`evaluate(file, options)` gives `{kind, json}`: the define function's kind and the value as JSON text, keys in the module's order. That JSON is the canonical form the tools read. What a module may import by name is in `options.modules` (`{name, source}`); `define_module(kinds)` writes a define module's JavaScript for an owner's kinds.

- **The same answer every time.** The module runs on a script host of its own with the language alone. It has no `Date`, no `Math.random`, no `WeakRef` and no I/O.
- **Imports** are the named modules the options give and the module's own files by path, inside its directory (or `DataOptions::root`).
- **It stops.** Memory, stack and time are bounded; a loop that does not end runs out of its time.
- **Data only.** The default export must be a `{ kind, value }` (what a define function gives) holding objects, arrays, strings, finite numbers, booleans and `null`. A function, `undefined`, `NaN`, a `Map` or a cycle is a problem at its JSON pointer (`/props/kind/default: undefined is not data`).
- **On the Web too**, by the same engine compiled into the page: a tool that runs there (the workbench) reads a project's data modules as it does in a window. An application's page gets their JSON from its build and carries no engine: nothing in it calls `evaluate`.

## Where a value is written (`:source`)

`source::place(text, pointer)` says where the value a JSON pointer names is written in a document: a JSON text, or a data module's TypeScript (its default export, through the define call to its first argument and through a `const` the module names once). A value is written as itself (a literal) or computed (a call, a name used in several places, a spread, an operation, a template); a value under a computed one is placed at what computes it.

`set`, `insert`, `remove`, `move` and `rename` (an object member's key, its value and place kept) change a document at a pointer (D-389). A change is spliced into its literal and the rest stays byte for byte. What is added follows its neighbours' layout: on one line, or one an item a line at their indentation, after a trailing comma where they have one; a key is quoted in JSON and where the neighbours quote theirs. So a change and its inverse give the text back, and a line-based history merges what two people changed apart. A computed value is refused with its line, column and excerpt, and the two ways out: change the code there, or override it by id in a layer of its own (`mlibs.xdef`). `Code` is the lexed text (strings, templates, comments and regular expressions whole; TypeScript lexed as the JavaScript under it, every offset the same); `with_member`, `with_item` and `without_item` are the splices by a container's token, for an owner that finds the container its own way (omui's builder calls).

### In a project's modules (D-449)

What a project's code makes is found by the literal that wrote it. `contents` runs the project's files with every object and list literal numbered (`source::marked`; a file that does not run so is run as it is written) and says which one made each object and list of the data: `Export::made`, `Contents::literals`. From there `place`, `set` and `unset` take a value, and `insert`, `remove` and `move` a list's item, through whatever functions, spreads and imported names it went; a member a spread gives is written after it, over it. What a parameter, a loop's variable or a call gives is placed where it is computed, and refused. Whether the text written makes the value asked is known by evaluating again, which `mlibs.xdef.tool`'s `change` does before it keeps anything.
