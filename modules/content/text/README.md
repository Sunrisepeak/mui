# mlibs.text

A text engine (module `mlibs.text`): fallback, bidi, line breaking, paragraphs, carets, editing and formulas over a shaper a program installs. Label: **stable**.

```cpp
import mlibs.text;
import mlibs.text.harfbuzz;                        // the shaper where pixels are drawn
mlibs::text::harfbuzz::install();                  // or omui::run and the headless host do
```

- **Shaping** is a provider's, at the slot `mlibs.text.shaper`; without one text lays out to nothing, and a terminal uses the cell measure (`mlibs::text::cells`) with no HarfBuzz linked.
- **Paragraphs**: bidi (SheenBidi), UAX #14 breaks, alignment, ellipsis, styled ranges, carets and selection by grapheme.
- **Glyphs as geometry** (`outline`, `color_layers`); it knows no renderer ([mrender.text](../../projects/mrender/modules/text) rasterises).
- **Formulas** (feature `math`): LaTeX to a tree with addresses, set by TeX's appendix G, and MathML Core both ways. On 278 formulas against XeLaTeX in the same face, width is off by 0.0003 em on average (worst 0.020) <!-- claim:text.formula-layout -->.
- **Editing**: `TextEditor` with IME composition and coalesced undo.
- The default fonts are in [fonts](fonts); a face cut to the characters a product shows is [mlibs.text.subset](subset).

Its tests are the cell measure, the absent shaper, editing and formulas over a made-up MATH table; shaping with fonts is tested in [harfbuzz](harfbuzz). Details: [text and formulas](../../mlibs/docs/text.md).
