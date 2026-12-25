# Text and formulas

[`mlibs.text`](../../content/text) lays text out; it draws nothing and knows no renderer. Fonts, shaping and outlines come through the slot `mlibs.text.shaper`: [HarfBuzz's provider](../../content/text/harfbuzz) where pixels are drawn, a terminal's cell measure in the package itself. A program installs one; without a shaper a collection has no faces and lays text out to nothing.

## Text

- **Fonts**: files and data, variable instances by weight and italic, metrics; a default set in [fonts](../../content/text/fonts), one pack a script; fallback per grapheme cluster, emoji presentation to the colour face. With HarfBuzz a face is described from a few tables and read whole when first needed.
- **Paragraphs**: bidi (SheenBidi), script runs, shaping with features and language, UAX #14 breaking with hanging spaces and overflow breaks, line reordering, alignment, `max_lines` with an ellipsis, uniform line height, styled ranges and intrinsic widths.
- **Queries**: hit testing, carets, selection rectangles and vertical movement, bidi-aware, by grapheme cluster.
- **Cells**: `mlibs::text::cells` lays text on a terminal's grid; a glyph is its code point.
- **Glyphs as geometry**: `FontCollection::outline` and `color_layers` (COLR v0).
- **Editing**: `TextEditor` with grapheme selection, word movement, IME composition and coalesced undo.

The layout is the same on GCC, LLVM and the Windows target with the default fonts.

## Formulas (feature `math`, `mlibs.text.math`)

`parse` reads the LaTeX that KaTeX reads (symbols, fractions, radicals, delimiters, large and named operators, accents, alphabets, styles, colours, environments such as matrices, `cases`, `aligned` and numbered `align`, and macros expanded in place with each byte keeping its call's span); a refusal names the byte and the way out. Nodes have addresses by role (`0.sup`, `0.num.1`, `0.cell.1.0`), so `x^2` and `x^3` differ in one node. `layout` sets a formula by the TeXbook's appendix G with the face's OpenType MATH table through the slot, giving glyphs, rules and each node's box; the same formula and face give the same bytes.

MathML Core both ways: every node is one element MathML sets as it means, with the LaTeX as a TeX annotation, so reading the MathML back gives the same tree. MathML from elsewhere is read as MathML means it. Of KaTeX's support table, 968 of 1009 functions are read and laid out in Latin Modern Math; 39 of the rest are symbols that face has no glyph for, `\textcircled` and `\includegraphics` are not done. A formula nested deeper than 100 or expanding more than 1000 macros is refused.

## Against XeLaTeX, KaTeX and MathJax

On 278 formulas ([formula_test](../../content/text/harfbuzz/tests/formula_test.cpp); the corpus and its measures in `harfbuzz/tests/data/formulas`), against XeLaTeX in the same face with amsmath and unicode-math: width off by 0.0003 em on average (worst 0.020), height 0.0004 (0.080, one box XeTeX sets short of its ink; else 0.036), depth 0.0003 (0.036). Against KaTeX 0.19.1's height and depth in its own fonts, 0.044 on average. In STIX Two Math against XeLaTeX: width 0.0004 (0.037), height 0.0007 (0.043), depth 0.0005 (0.045). Against MathJax 3.2.2's width, height and depth in its own fonts, 0.154 on average; its pictures drawn beside ours at 48 px an em have 84 % of the ink within 0.04 em on average (median 94 %), the farthest where MathJax departs from TeX. <!-- claim:text.formula-layout -->
