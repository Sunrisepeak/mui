# mlibs.text.fonts.stix

A font pack for [mlibs.text](../..): STIX Two Math (OpenType MATH table), for setting formulas in a Times-like face; not in the fallback chain. Label: **stable**.

```toml
mlibs.text.fonts.stix = "0.1.0"
```

- A program that depends on it carries `STIXTwoMath-Regular.ttf` and its licence files in its `fonts/`; one that does not, does not.
- `FontCollection::default_file` finds it beside the program, or in this directory in a checkout.
- Licence: SIL OFL 1.1 (`OFL-stixtwomath.txt`).

The packs and their sources: [the default fonts](../README.md).
