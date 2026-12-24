# mrender.text

Text as the renderer draws it. [mlibs.text](../../../../content/text) shapes and lays out text and gives glyphs as geometry (`FontCollection::outline`, `color_layers`); it knows no renderer (convergence plan §5.3). This package is the renderer's side:

- **`GlyphCache`** — the renderer's `GlyphSource` over a `FontCollection`: outlines rasterised by [mrender.raster](../../src/raster) per size and subpixel phase (quarter pixels, which it says: `mask_phases()`, so a renderer that keeps masks keeps one a phase), colour glyphs (COLR v0) composed from the font's palette into premultiplied images, so text pixels are as deterministic as any other shape.
- **`paint(paragraph, list, origin)`** — a laid-out paragraph's glyph runs (id, position and provenance — byte, grapheme, word, line, D-68) and decorations into a [display list](../../src/vector): one `DrawGlyphs` a run, its glyphs written in place into the list's arena, nothing else allocated.

- **`math::paint(formula, font, list, origin, paint)`** (feature `math`, module `mrender.text.math`) — a formula laid out by mlibs.text (`mlibs::text::math::layout`) drawn as glyphs and rules, each inside its node (`begin_node` with the formula's node id) — an item's own colour (`\color`, `\colorbox`) over the given paint, backgrounds under the glyphs, `\cancel`'s diagonals as stroked lines, `\reflectbox`'s glyphs mirrored — so a frame keeping object ids answers the term under a pixel: `formula.by_id(frame.at(x, y).object)` (tests/math_render_test.cpp: a letter, an exponent, the fraction bar and the radical sign each found by their pixels; `x^2` → `x^3` changes only pixels of the exponent's box that the exponent or nobody drew).

```cpp
import mrender.text;

mrender::text::GlyphCache glyphs(fonts);
mrender::text::paint(paragraph, list, {10, 10});
cpu.render(list, surface, {nullptr, &glyphs});
```

Its layer is content (tools/lint's path table): it depends on text, which is above graphics. Tests pin the pixels of mixed scripts, emoji and per-glyph styles (the same hashes the tests had inside mlibs.text before the split).
