# mlibs.text.fonts.math

A font pack for [mlibs.text](../..): Latin Modern Math (OpenType MATH table), for setting formulas; not in the fallback chain. Label: **stable**.

```toml
mlibs.text.fonts.math = "0.1.0"
```

- A program that depends on it carries `latinmodern-math.otf` and its licence files in its `fonts/`; one that does not, does not.
- `FontCollection::default_file` finds it beside the program, or in this directory in a checkout.
- Licence: GUST Font License, an instance of the LPPL 1.3c (`GUST-FONT-LICENSE.txt`, `LPPL-1.3c.txt`).

The packs and their sources: [the default fonts](../README.md).
