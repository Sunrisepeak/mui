# Interfaces as data

Both kinds are TypeScript data modules: the default export is one `define…` call, evaluated to JSON, which the library reads and checks. Every mistake is reported in one reading, with its pointer, its line and, where known, its correction. A file saved again replaces what it declared, whole or not at all.

## View documents

`omui.viewdoc` reads `*.view.xdef.ts`: signals, models, an interface of properties, and a tree of components.

| Form | Means |
|---|---|
| a constant | the property's value |
| `{ expr: … }` | a reactive expression over signals, models and the document's properties; `event` in handlers |
| `{ bind: … }` | two-way with a signal |
| `{ tr: … }` | a text of the catalogue |
| `if`/`then`/`else`, `for`/`body` | regions |
| `on: { activated: [ … ] }` | `set`, `emit` or a verb |

A document makes the elements a builder makes: its tree and its pixels are the builder's. The checker reports unknown components, properties, events, signals and names, wrong types and choices, a binding on what is not bindable, missing and repeated ids, two verbs on one activation, and expressions that do not parse or evaluate.

The feature `design` makes a directory of documents an agent's subject (`view`): `view.check`, `.set`, `.insert`, `.remove`, `.move`, `.edit`, with the author's text kept. A document is drawn in the states its fixtures give, side by side; an element only some states show is found in the one that shows it.

## Themes

`omui.theme` reads `*.theme.xdef.ts`.

- **A theme** is a whole set of tokens — colours, text styles, spacing, radii, shadows, motion — or what it changes in the one it `extends`.
- **An overlay** is a layer over any theme: a density, reduced motion.
- **A scheme** names a light and a dark theme and follows the person's preference.
- **Marks** and **acts** say how participants look and how what they do is shown.
- A theme that extends, and every overlay, changes only tokens that exist; a misspelt one is an error.
- Components read tokens alone, so the semantic tree is the same under every composition.

Packages: `default` (light, dark, `system`, reduced motion), `compact`, `neutral`, and `styles` (glass, neon, retro CRT, ink on paper, liquid, and the platforms' looks). `apply_style(runtime, name, scope)` gives a part of a window its own.
