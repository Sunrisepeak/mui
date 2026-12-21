# The default fonts

Part of rendering determinism (D-48): the default text of openmui renders with these files on every platform, never with whatever the system has.

Inter goes with every program (mlibs.text's own deploy). Every other font is a pack, a package of its own in its directory (D-214): a program carries the scripts it depends on — `mlibs.text.fonts.han` ([han](han)), `.arabic` ([arabic](arabic)), `.emoji` ([emoji](emoji)), `.mono` ([mono](mono)), or `mlibs.text.fonts` for all four (the site, the showcases, the readers of any text). `.math` ([math](math)) is the face formulas are set in, outside the fallback chain, taken by what sets formulas; `.stix` ([stix](stix)) is a second one, a Times-like face beside it. `FontCollection::default_file` finds a font beside the program or in its pack's directory here; a program built in a checkout without a pack draws it from the checkout, so the tests draw with the fixed set while a distribution carries only what it took.

| File | Font | Coverage | Licence |
|---|---|---|---|
| `Inter.ttf` | Inter (variable: opsz, wght) | Latin, Greek, Cyrillic — the UI face | SIL OFL 1.1 (`OFL-inter.txt`) |
| `mono/JetBrainsMono.ttf` | JetBrains Mono (variable: wght) | code | SIL OFL 1.1 (`OFL-jetbrainsmono.txt`) |
| `arabic/NotoSansArabic.ttf` | Noto Sans Arabic (variable: wdth, wght) | Arabic | SIL OFL 1.1 (`OFL-notosansarabic.txt`) |
| `han/NotoSansSC.ttf` | Noto Sans SC (variable: wght), subset to GB 2312 (6763 hanzi) and CJK punctuation | Simplified Chinese | SIL OFL 1.1 (`OFL-notosanssc.txt`) |
| `math/latinmodern-math.otf` | Latin Modern Math 1.959 (OpenType MATH) | formulas (not in the fallback chain: `mlibs.text.fonts.math`, taken by what sets formulas) | GUST Font License, an instance of the LPPL 1.3c (`GUST-FONT-LICENSE.txt`, `LPPL-1.3c.txt`) |
| `stix/STIXTwoMath-Regular.ttf` | STIX Two Math 2.12 (OpenType MATH) | formulas in a Times-like face (not in the fallback chain: `mlibs.text.fonts.stix`) | SIL OFL 1.1 (`OFL-stixtwomath.txt`) |
| `emoji/TwemojiMozilla.ttf` | Twemoji Mozilla 0.7.0 (COLR colour glyphs) | emoji | code Apache 2.0, graphics CC BY 4.0 (`LICENSE-TwemojiMozilla.md`) |

Sources: google/fonts (`ofl/inter`, `ofl/jetbrainsmono`, `ofl/notosansarabic`, `ofl/notosanssc`, `ofl/stixtwomath`: stipub/stixfonts' `fonts/static_ttf` at c4afdf3), mozilla/twemoji-colr release v0.7.0, CTAN `fonts/lm-math` 1.959 (the OpenType file unmodified, with the work's licence, README and manifest; its documentation and tests are at CTAN). SHA-256:

```
29160a80ff49ddcab2c97711247e08b1fab27a484a329ce8b813d820dc559031  Inter.ttf
48715a42ec242c21e9f02692891e147d022299a52e48d5e413e1a942193ffeda  JetBrainsMono.ttf
63111b5b2e074dd48cc67692e0a2726d86ee94c1c37fe8598257b7b4e87e869e  NotoSansArabic.ttf
f4a4f44e6d3c9a557ad4d467d7fb647a560a462e5919212e125329a33fdd4b38  NotoSansSC.ttf
6d90152ee0d29e82fe2a87793af5aa4b7ad13e6538360889e141e81ed299ee8e  TwemojiMozilla.ttf
6075562b771f8b82f0c179e363389684f2dd09de30038269e2628e504bd7be0f  latinmodern-math.otf
562551b15b836e6e01d1b7350909baf3c8c8d83260c1190fbf4544333e6936de  STIXTwoMath-Regular.ttf
```
