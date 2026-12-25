# omui.theme

Themes as data: a `*.theme.xdef.ts` file declares whole sets of design tokens, and overlays that change only what they name.

```cpp
theme::library().add(json, "brand.theme.xdef.json");          // what brand.theme.xdef.ts evaluates to
theme::apply(rt, {"dark", "compact", "reduced_motion"});      // or from a script: theme("dark", "compact")
```

| Kind | What it is |
|---|---|
| Theme | A whole set of tokens, or what it changes in the one it `extends` |
| Overlay | A layer over any theme: a density, reduced motion |
| Scheme | A light and a dark theme, taken by the person's preference |
| Marks, acts | How participants look, and how what they do is shown |

- Components read tokens alone, so the semantic tree is the same under every composition.
- A theme that extends, and every overlay, changes only tokens that exist; `backgruond` is an error with its correction.
- Every mistake in a file is reported in one reading, at its JSON pointer. A broken edit changes nothing.
- `apply_style(runtime, name, scope)` gives a style to one part of a window.

| Package | Themes |
|---|---|
| [default](packs/default) | light, dark, the scheme `system`, reduced_motion |
| [compact](packs/compact) | the compact density |
| [neutral](packs/neutral) | greys without a hue, for tools that show pictures |
| [styles](packs/styles) | glass, neon, retro CRT, ink on paper, liquid; fluent, cupertino, material |

Limit: `themes()` does not list schemes. The file's form: [docs/themes.md](../../docs/themes.md).
