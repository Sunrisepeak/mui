# mlibs.text.fonts.han

A font pack for [mlibs.text](../..): Noto Sans SC (variable weight), subset to GB 2312 and CJK punctuation, for Simplified Chinese text. Label: **stable**.

```toml
mlibs.text.fonts.han = "0.1.0"
```

- A program that depends on it carries `NotoSansSC.ttf` and its licence files in its `fonts/`; one that does not, does not.
- `FontCollection::default_file` finds it beside the program, or in this directory in a checkout.
- Licence: SIL OFL 1.1 (`OFL-notosanssc.txt`).

The packs and their sources: [the default fonts](../README.md).
