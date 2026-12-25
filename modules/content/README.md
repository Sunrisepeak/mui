# modules/content

Text and what is made of it: shaping and paragraphs, layout, Markdown, internationalisation.

Depends on [base](../base) and [gfx](../gfx) (glyphs go into display lists). Used by the interface and projects above.

| Package | |
|---|---|
| [text](text) | `mlibs.text`: fallback, shaping through a slot, bidi, line breaking, paragraphs, carets, editing, formulas |
| [layout](layout) | `mlibs.layout`: flexbox, grid, stack and absolute layout, incremental and deterministic |
| [markdown](markdown) | `mlibs.markdown`: CommonMark and GFM to blocks and inline marks over md4c; HTML in and out; streaming append |
| [i18n](i18n) | `mlibs.i18n`: locales, plurals, numbers, dates, MessageFormat 2; CLDR packs beside it |

Start with [text](text/README.md).
