# Each engine beside the best of its field

`showcase.bench.competitors` ([tests/bench/competitors](../../../tests/bench/competitors)) does the same work in our engines and in the best of each field, on one machine, natively and as WebAssembly, with the method and the numbers here. A lead is claimed per metric, against the strongest competitor, and only from ratios measured side by side. Absolute times are one machine's.

```sh
showcase-devtools bench competitors                        # our side built (native, Web), competitors installed at their pins, everything run
showcase-devtools bench competitors --ledger --rounds 15   # the lead ledger: sides alternating in one job, judged by ratio
```

**The lead ledger.** [`lead.metrics.xdef.json`](../../../tests/bench/competitors/lead.metrics.xdef.json) lists each project's metrics (measured, planned, or pending a device). Each round runs our side and each competitor alternately; `mlibs-devtools lead` pairs them by round, takes the ratio (theirs ÷ ours where lower is better), its median and a seeded 95 % bootstrap interval against the strongest, and judges from the interval's lower end: below 0.95 behind, below 1.2 par, below 10 ahead, else far ahead. A verdict is a line of the ledger.

## Interactive motion: 1000 values a frame

`js/gsap-1000.mjs` and `src/motion.cpp`: 1000 values, each retargeted every 30th frame, advanced one 60 Hz frame at a time. hanim drives spring channels of an Engine; GSAP has no spring, so it uses an elastic ease with `overwrite`. Measured 2026-11-07, three runs each:

| | mean ms | p50 | p95 | max |
|---|---:|---:|---:|---:|
| hanim, WebAssembly in node 26.7.0 | 0.028 | 0.020 | 0.025 | 1.5 |
| GSAP 3.15.1 in the same node (after 300 warm-up frames) | 0.135 | 0.042 | 0.058 | 3.7 |
| hanim, native (GCC 16) | 0.018 | 0.011 | 0.013–0.030 | 1.5 |

Node has no page, layout or paint. Springs and an elastic ease are not the same curve.

## A state machine: hanim and Rive

`js/rive-switch.mjs` and `src/machine.cpp`: Rive's light switch example, 1000 of them, each turned every 30th frame and advanced at 60 Hz. Measured 2026-12-21, 15 rounds alternating:

| | mean ms | p50 | p95 | WebAssembly B |
|---|---:|---:|---:|---:|
| hanim's machine, WebAssembly | 0.055 | 0.048 | 0.086 | 851,233 |
| Rive 2.61.0 lite WebAssembly | 0.735 | 0.673 | 1.032 | 939,774 |
| hanim's machine, native | 0.032 | 0.026 | 0.052 | — |

Ledger `machine.switch-1000.web.mean_ms`: ahead, 13.0× [9.72, 13.6]; `runtime_bytes` par. hanim's places are one digest natively and on the Web and a machine sought back gives earlier places; Rive's state machine cannot be sought. Rive's native runtime is not measured, and neither side draws.

## A 3D animation sought: hanim, three.js, Blender

`js/seek.mjs` and `py/seek.py` with `src/seek.cpp`: 64 joints, three channels keyed 121 times over 4 s, sought to 2000 times. A side whose joints are more than 0.001 from the reference is refused. Measured 2026-12-22, 15 rounds:

| | a seek, median | p95 | furthest from hanim's joints |
|---|---:|---:|---:|
| hanim, WebAssembly | 4.3 µs | 4.5 µs | the native bits |
| three.js 0.188.0 | 12.8 µs | 14.0 µs | 1.9e-6 |
| hanim, native | 1.9 µs | 2.0 µs | — |
| Blender 4.5.15, `frame_set` | 90 µs | 98 µs | 3.1e-4 |

Ledger `scene3d.seek-64x121.web.median_us`: ahead of three.js, 2.92× [2.83, 3.02]. Blender's `frame_set` evaluates its whole dependency graph, so no ledger row compares against it. Nothing is drawn.

## A formula animation: hanim and Manim

[`formula/`](../../../tests/bench/competitors/formula) (`showcase.bench.formula`, native only) and `py/formula.py`: x² + 1 → x³ + 1 over one second at 60 frames a second, 854 × 480, one CPU thread. hanim.math matches the formulas by structure; Manim matches parts as strings. Measured 2026-12-20, 15 rounds:

| | median frame | p95 | setting the two formulas |
|---|---:|---:|---:|
| hanim (GCC 16) | 0.114 ms | 0.120 | 1.0 ms |
| Manim 0.19.0, Cairo | 0.948 ms | 1.199 | 10.3 ms |

Ledger `playback.formula-morph.median_ms`: ahead, 13.3× [8.24, 13.6]. The same programs then play ten animations, that one first (`formula-segments`), and `omui-bench-formula --corpus` draws a corpus of 278 formulas beside MathJax 3.2.2. Manim needs LaTeX and dvisvgm (a machine with TeX outside kpathsea's defaults sets `TEXMF` and `TEXFORMATS`). Manim's OpenGL renderer and movie encoding are not measured.

## Lottie playback: one file, three players

`src/lottie.cpp` and `py/lottie.py`: 200 rounded rectangles moving, turning, scaling and fading for 2 s at 60 frames a second on 512 × 512, written as one Lottie file that all three play; every frame drawn whole on one thread in a scrambled order. Measured 2026-12-21, 15 rounds on a quiet machine:

| | median frame |
|---|---:|
| hanim (mlibs.lottie, hanim.lottie, mrender's CPU renderer) | 0.628 ms |
| ThorVG 1.0.4 (software, no worker threads) | 0.910 ms |

Ledger `playback.lottie-200.median_ms`: ahead, 1.45× [1.43, 1.45]; frame 60 against ThorVG's has mean difference 0.40 a channel and 0.002 % of pixels off. rlottie drops the turns and scales and is not compared. A frame whose layers overlap with opacity on several paints keeps its group in mrender. The corpus of files (`py/lottie_corpus.py`, `js/skottie.mjs`, `--corpus`) holds hanim to ThorVG and Skottie.

## Vector raster: three CPU renderers

`src/vector.cpp` makes five scenes and writes them as SVG and canvas calls: mrender's CPU renderer, Skia (@napi-rs/canvas 1.1.0) and resvg 2.6.2, 1024 × 1024, one thread. Ledger rounds, measured 2026-12-22, 15 rounds alternating, ms a frame:

| Scene | mrender | Skia | resvg | strongest ÷ mrender |
|---|---:|---:|---:|---|
| `fills-1000` (translucent blobs) | 7.31 | 13.25 | 30.50 | 1.78 [1.72, 1.82] |
| `gradients-200` | 5.94 | 7.99 | 20.68 | 1.32 [1.28, 1.48] |
| `small-5000` (triangles of 2–8 px) | 1.38 | 8.63 | 8.90 | 5.99 [5.74, 6.90] |
| `strokes-500` | 8.51 | 11.53 | 31.73 | 1.35 [1.25, 1.40] |
| `joins-300` | 7.18 | 11.34 | 37.14 | 1.58 [1.52, 1.81] |

Quality is each picture against `exact`: the scene drawn by Skia and resvg at 8× and box-filtered, the two averaged. A scene is judged only where the two references differ by less than the renderers do.

| Scene | references apart | mrender, resvg, Skia: mean difference from `exact` | judged |
|---|---:|---|---|
| `fills-1000` | 0.522 | 0.252, 0.328, 0.379 | no |
| `gradients-200` | 0.143 | 0.147, 0.171, 0.303 | no |
| `small-5000` | 0.024 | 0.034, 0.187, 0.197 | yes |
| `strokes-500` | 0.150 | 0.238, 0.839, 0.952 | yes |
| `joins-300` | 0.308 | 0.255, 0.390, 0.423 | no |

mrender's coverage is exact area on geometry flattened to 1/32 px. Its largest single differences are where a stroke turns tighter than its half-width. The GPU renderer beside Vello and the Web beside CanvasKit are not measured.

## Markdown to HTML

`src/markdown.cpp` and `js/markdown.mjs`: 1 MiB of the repository's Markdown to HTML in one node. Measured 2026-11-09, 10 rounds:

| | median | throughput |
|---|---:|---:|
| mlibs.markdown, WebAssembly | 12.8 ms | 83 MB/s |
| md4w 0.2.7 (md4c's own HTML writer) | 7.6–8.9 ms | 120+ MB/s |
| markdown-it 15.0.3 | 69.7 ms | 15 MB/s |
| mlibs.markdown, native | 9.9 ms | 108 MB/s |

mlibs.markdown builds a document of blocks and marks between md4c and the HTML: behind md4w (0.60×, in the ledger), 5.4× markdown-it's throughput.

## The sides

`src/` is ours (`showcase.bench.competitors`: `omui-bench-motion`, `-machine`, `-seek`, `-vector`, `-lottie`, `-beats`, `-markdown`), `js/` and `py/` are theirs, pinned (`package.json`, `requirements.txt`). `-beats` scores mlibs.signal's beats and onsets on GuitarSet beside librosa (`py/beats.py`); `js/pathops.mjs` is Skia's PathOps beside mlibs.geom's combine. Whole applications, sites of documents and the smallest terminal application have their own pages: [apps](apps.md), [sites](sites.md), [terminal](terminal.md).
