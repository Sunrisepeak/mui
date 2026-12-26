# showcase.bench.competitors

Both sides of the comparisons with the best of each field: the same work by our engine and by the competitor, on one machine, with the method and the numbers kept. A lead is claimed per metric, from ratios measured side by side.

```sh
showcase-devtools bench competitors                        # our side built, competitors installed at their pins, everything run
showcase-devtools bench competitors --ledger --rounds 15   # the lead ledger
```

| Directory | What |
|---|---|
| [src](src) | our side: hanim and mrender programs, native and WebAssembly |
| [js](js), [py](py) | their side, pinned: GSAP, three.js, Skia, resvg, Rive, ThorVG, rlottie, librosa, Manim |
| [apps](apps) | whole applications: omui beside Slint, Flutter and NSH |
| [formula](formula) | hanim's side of a formula animation beside Manim's |
| [sites](sites) | sites of documents: oweb beside VitePress, Starlight and mdBook |
| [terminal](terminal) | the smallest terminal application: omui beside ratatui, FTXUI and Ink |

The metrics are listed in [lead.metrics.xdef.json](lead.metrics.xdef.json); the engine comparisons (motion, a state machine, a 3D seek, a formula, Lottie, vector raster, Markdown) are in [the document](../../../showcase/docs/benchmarks/comparisons.md).

It measures what it says: no page's frame, no GPU and no platform it did not run on.
