# showcase.bench.competitors

Both sides of the comparisons with the best of each field (plan §10.4: a lead is claimed per metric, against the best, measured): the same work done by our engine and by the competitor, on one machine, with the method and the numbers kept here.

```sh
showcase-devtools bench competitors                        # builds our side natively and for the Web, installs the pinned competitors, runs everything
showcase-devtools bench competitors --ledger --rounds 15   # the lead ledger: 15 rounds, the sides alternating in one job, judged by ratio
```

**The lead ledger** (Part 2 plan §2, D-135). [`lead.metrics.xdef.json`](lead.metrics.xdef.json) is the reviewed list of every project's metrics — measured here, planned (no harness yet) or pending a device. `--ledger` runs our side and each competitor's alternately, round after round, in this one job; `mlibs-devtools lead` ([tools/devtools](../../../tools/devtools)) pairs them by round, takes the ratio a round (theirs ÷ ours where lower is better), its median and a seeded 95 % bootstrap interval, the strongest competitor (the lowest ratio), and judges from the interval's lower end: < 0.95 behind, < 1.2 par, < 10 ahead, else far ahead — an interval across a threshold takes the worse tier. Each verdict is a line of [`lead.ledger.xdef.jsonl`](../../../.agents/docs/evaluation/lead.ledger.xdef.jsonl), summarised in [`lead.md`](../../../.agents/docs/evaluation/lead.md). Only ratios measured side by side count; the absolute times below are one machine's. CI's Bench lane runs it every Monday (`.github/workflows/bench.yml`).

| | |
|---|---|
| [src](src) | our side, package `showcase.bench.competitors`: `omui-bench-motion`, `omui-bench-machine` and `omui-bench-seek` (hanim), `omui-bench-vector` (mrender), programs that run natively and as WebAssembly |
| [js](js) | their side, pinned in `package.json`: GSAP, three.js, Skia (through @napi-rs/canvas), resvg, Rive's lite WebAssembly runtime |
| [py](py) | their side, pinned in `requirements.txt`: ThorVG and rlottie, Lottie's native players (their C libraries through ctypes); a script the machine's own Blender runs |
| [apps](apps) | whole applications, both sides (`showcase-devtools bench apps`): omui in each world beside Slint, Flutter and NSH — size, start, memory, rest, a click, a live board and a scrolled list, each in a real window and measured from outside the process (C1, N2) |
| [terminal](terminal) | the smallest terminal application, both sides: the same counter with ratatui, FTXUI and Ink beside omui's `tests/size/terminal` — the program and what it needs at run time (CF1's F4; taken by hand, 2026-11-26) |
| [sites](sites) | sites of documents, both sides (`showcase-devtools bench sites`): the minimal documents built by oweb beside VitePress, Astro Starlight and mdBook — the build, what is written, each route visited cold in headless Chromium on Lighthouse's mobile profile, with scripts on and off (ST7) |

## Whole applications: omui beside Slint, Flutter and NSH

[apps](apps) (`showcase-devtools bench apps`): the same hello, counter, live board and 10,000-row list, each built at its pin, launched in a window of the harness's own X server and measured from outside the process (2026-11-19, 10 rounds; GL is Mesa's llvmpipe here, so every side draws on the CPU). In the default world (`app`): the program and the package are level with Slint's (17.70 against 17.47 MB, 8.42 against 8.62 MB packed) and smaller than Flutter's and NSH's; the start (324 ms cold, 84 warm against Slint's 160 and 70), the memory at rest (62.1 against 49.7 MiB private dirty) and the scrolled list (49.7 against 17.3 ms p95 between frames) are behind; a click to the next frame is 2.0 ms (Slint 1.4, Flutter 16.5, NSH 21–26). `minimal` (no GL) starts in 46 ms with 14.7 MiB. What it found, the method and every number: [apps/README.md](apps/README.md).

## The smallest terminal application: omui beside ratatui, FTXUI and Ink

[terminal](terminal): the same counter (a count and two buttons) built at each side's pin as its ecosystem builds a release, stripped (2026-11-26). omui's first tier is 3.39 MB (the system's C++ runtime; 1.94 MB at `-Oz`) against FTXUI's 0.33 MB, ratatui's 0.62 and Ink's 0.68 MB bundle (148.6 MB with Node): behind, and over the terminal design's 1 MB — a quarter of its code is the view's pixel parts, which a terminal never draws. Where the bytes are and what brings them down: [terminal/README.md](terminal/README.md).

## Interactive motion: 1000 values a frame

`js/gsap-1000.mjs` ↔ `src/motion.cpp`, motion/drive-1000's loop: 1000 values, every one retargeted every 30th frame, advanced one 60 Hz frame at a time, every value read. hanim: driven channels of an Engine on springs (`Drive::spring_to`, `Engine::advance`, `evaluate_driven`). GSAP has no spring: a tween with an overshooting ease (`elastic.out(1, 0.3)`, 0.5 s, `overwrite`), `gsap.updateRoot` per frame, its own ticker asleep.

| 2026-11-07, one machine (32 threads, Linux), three runs each | mean | p50 | p95 | max |
|---|---:|---:|---:|---:|
| hanim, WebAssembly (emscripten, release) in node 26.7.0 | 0.028 ms | 0.020 ms | 0.025 ms | 1.5 ms |
| GSAP 3.15.1 in the same node (V8; after 300 warm-up frames) | 0.135 ms | 0.042 ms | 0.058 ms | 3.7 ms |
| hanim, native (release, GCC 16) | 0.018 ms | 0.011 ms | 0.013–0.030 ms | 1.5 ms |

What it says: on the Web, in the same JavaScript engine, hanim's interactive mode does this work about 4.8× faster on average and 2× at the median and p95 than GSAP, and its worst frame (the one that retargets all 1000) is under half of GSAP's (1000 new tweens: ~3.6 ms; hanim's retarget keeps position and velocity in place). Natively it is a further 1.6× faster.

What it does not say: a browser's frame (node has no page, layout or paint; both sides write numbers, neither styles an element) — a page-level comparison, both driving 1000 elements' transforms, is next. Springs and an elastic ease are not the same curve; the work per value (a closed-form spring against an ease) is of the same order.

## An interactive state machine: hanim and Rive

`js/rive-switch.mjs` ↔ `src/machine.cpp`: Rive's light switch — its runtime's own example (`tests/unit_tests/assets/light_switch.riv`: a boolean `On`, the animation states `Off` and `On`, 200 ms linear transitions, entered by `On`) — 1000 of them. Rive's side writes that file itself with the light's x keyed (100 off, 300 on) where the example keys its opacity, the one change, since the runtime's JavaScript reads a node's x and not its opacity; hanim's side is the same chart as a `machine@1` (an input with its initial value, two states playing two sources, two transitions with a 0.2 s linear fade), the light's place the sources' places weighed. Every switch is turned over every 30th frame after the first (switch i at the frames where frame + i is a multiple of 30), each machine advanced a 60 Hz frame and the place read; 300 frames to warm up, 3000 measured. Rive: `@rive-app/canvas-advanced-lite` 2.61.0, its smallest WebAssembly runtime, `advanceAndApply` and the node's x a switch a frame, nothing drawn.

| 2026-12-21, one machine shared (1-minute load 60–63 on 32 threads), 15 rounds alternating (medians of the rounds) | mean | p50 | p95 | WebAssembly |
|---|---:|---:|---:|---:|
| hanim's machine, WebAssembly (emscripten, release) in node 26.7.0 | **0.055 ms** | 0.048 ms | 0.086 ms | 851,233 B |
| Rive 2.61.0, its lite WebAssembly runtime in the same node | 0.735 ms | 0.673 ms | 1.032 ms | 939,774 B |
| hanim's machine, native (release, GCC 16) | 0.032 ms | 0.026 ms | 0.052 ms | — |

What it says: in the same JavaScript engine hanim's machine does this work in 1/13 of Rive's time (ledger: `machine.switch-1000.web.mean_ms`, ahead, 13.0× [9.72, 13.6]; the p95 11.4× [9.20, 11.7]); Rive's state machines alone, the places not read (`--unread`), take about half of its frame, still about 7× hanim's whole one. What each side needs on the Web is level (`runtime_bytes`, par, 1.10×: hanim's program — the machine, the benchmark, its command line — against Rive's runtime, which also holds its renderer; their JavaScript beside it 82 KB and 49 KB). The two agree on the scene: the first switch's places (`--course N`) are Rive's to within 3.1e-5 (its single-precision floats), a frame earlier — hanim takes an input at the instant it is written, Rive at the advance after it. Determinism: hanim's 3.3 million places give one digest natively and on the Web, again on a second run, and a machine sought back to earlier frames gives their places; Rive's give one digest again in the same process, and its state machine cannot be sought (ledger: `hanim.one-engine`, Rive partial).

What it does not say: a page's frame (nothing is drawn or laid out on either side). Rive's side crosses from JavaScript into its runtime for each switch, as a page that drives Rive does; hanim's runs in WebAssembly throughout, as an omui application does. Rive's native runtime (rive-cpp) is not measured here.

## A 3D animation sought: hanim, three.js and Blender

`js/seek.mjs` and `py/seek.py` ↔ `src/seek.cpp` (EV4): a hierarchy of 64 joints, a translation, a rotation and a scale keyed 121 times over 4 s on each (linear, 30 a second), sought to 2000 times — in one order, then in another — with nothing played between. The keys are made by hanim's side from a fixed sequence and written for the others (`--data`), with what it leaves at 50 of the times (`--reference`): a side whose joints are further than 0.001 from those is refused, not timed. three.js 0.188.0: `AnimationMixer.setTime`, how a page sets a moment; every joint read, in the same node as hanim's WebAssembly. Blender 4.5.15: `Scene.frame_set` with its subframe, how Blender sets one; that call alone is timed, not the script's reading. hanim: `sample_raw`, a clip at a time, every joint written.

| 2026-12-22, one machine shared (1-minute load 30–33 on 32 threads), 15 rounds alternating (medians of the rounds) | a seek, median | p95 | furthest from hanim's joints |
|---|---:|---:|---:|
| hanim, WebAssembly (emscripten, release) in node 26.7.0 | **4.3 µs** | 4.5 µs | none: the native bits |
| three.js 0.188.0 in the same node | 12.8 µs | 14.0 µs | 1.9e-6 |
| hanim, native (release, GCC 16) | 1.9 µs | 2.0 µs | — |
| Blender 4.5.15, `frame_set` | 90 µs | 98 µs | 3.1e-4 |

What it says: in the same JavaScript engine hanim seeks this animation in a third of three.js's time (ledger: `scene3d.seek-64x121.web.median_us`, ahead, 2.92× [2.83, 3.02]). All three give a time the same bits in whichever order it is reached, hanim's the same natively and on the Web.

What it does not say: that hanim does what Blender does in 1/48 of its time, so the ledger has no such row. `frame_set` evaluates Blender's whole dependency graph — each object's animation, its place in the world under its parents, the copies its editors read — and that is what setting a moment costs there; hanim's figure is the clip's channels alone. Blender's quaternions are mixed component by component and not made of length 1, which is the 3.1e-4. Nothing is drawn on any side. A side that sits at rest is fast (Blender with its actions bound before they have a slot, 4.4 on: 36 µs), which is what the refusal above is for.

## A formula animation: hanim and Manim

[`formula/src/formula.cpp`](formula) (package `showcase.bench.formula`, native only: it sets formulas) ↔ `py/formula.py`: x² + 1 → x³ + 1 over one second at 60 frames a second into 854 × 480 on one CPU thread, the formula 264 px wide in both. hanim: mlibs.text sets both formulas in Latin Modern Math, hanim.math matches them by structure, the engine is sought, the frame recorded and drawn by mrender's CPU renderer. Manim Community 0.19.0: `TransformMatchingTex` between two `MathTex` (LaTeX and dvisvgm), its Cairo renderer, nothing written to a movie; its frame's clock runs from one frame handed to the file writer to the next (the animation interpolated, drawn, read back). Setting the formulas is timed apart (`setup_ms`; Manim's warm, its LaTeX cached). Frame 30 of each is written for a look (`DIR/formula-morph.{hanim,manim}.rgba`): hanim's x stays and only the exponent changes; Manim matches its parts as strings, so `x^2` and `x^3` differ and the x fades out and in with them.

The same programs then play ten formula animations (`formula-segments`, EV7): x² + 1 → x³ + 1, a² + b² → c², a numerator grown, e^{iπ} + 1 → 0, a sum to its closed form, √x → x^{1/2}, (a + b)² expanded, an integral to its value, sin²θ + cos²θ → 1 and f(x) = x² → f'(x) = 2x, each over one second as above, each first formula as wide in both (Manim scales both of a segment's formulas by one factor); the median frame over the 600 and each segment's (`segment_<n>_median_ms`). `omui-bench-formula --corpus` draws mlibs.text's 278-formula corpus beside MathJax 3.2.2's pictures (`js/mathjax.mjs`, pinned in `js/package.json`) and compares their ink; its test (`formula/tests/corpus_test.cpp`) holds it on MathJax's answers kept beside it. A machine whose TeX tree is not where kpathsea's defaults look runs Manim with `TEXMF` naming it (and `TEXFORMATS` a format made from `latex.ini`).

| 2026-12-20, one machine shared (1-minute load 47–51 on 32 threads), 15 rounds alternating (medians of the rounds) | median frame | p95 | setting the two formulas |
|---|---:|---:|---:|
| hanim (release, GCC 16) | **0.114 ms** | 0.120 | 1.0 ms |
| Manim 0.19.0, Cairo | 0.948 ms | 1.199 | 10.3 ms |

What it says: hanim draws a frame of this animation in 1/13 of Manim's time (ledger: `playback.formula-morph.median_ms`, ahead, 13.3× [8.24, 13.6]). Manim needs LaTeX and dvisvgm beside it: here the system's TeX Live 2023 with a LaTeX format built for the run (`TEXMF`, `TEXFORMATS` set), which `bench competitors` expects present. What it does not say: Manim's OpenGL renderer, or a movie encoded (both write frames only).

## Lottie playback: the same animation, three players

`src/lottie.cpp` ↔ `py/lottie.py`: 200 rounded rectangles, each moving through three places, turning, scaling and fading on the same cubic-bezier eases (easeInOutCubic), 2 s at 60 frames a second on a 512 × 512 stage — made from a seed and written as a Lottie file with mlibs.lottie's model and writer, which all three play: ThorVG and rlottie, and hanim from the same file (since 2026-12-21, the plan's EV2: read by mlibs.lottie, mapped by hanim.lottie, each frame recorded as a display list and drawn by mrender's CPU renderer; before, hanim played the same values as its own objects and programs). Every frame is drawn whole on one thread, visited in a scrambled order (frame 37·k mod 120: never the next frame), the clock round the recording and the drawing; frame 60 of each is compared with hanim's (`omui-bench-lottie --compare`). `omui-bench-lottie --out DIR --phases` says where hanim's frame goes: the frame recorded (hanim.lottie's values and the display list), mrender's drawing.

The Lottie corpus beside ThorVG (`py/lottie_corpus.py DIR FILE…`, then `omui-bench-lottie --corpus DIR --files SRC`): each file drawn by ThorVG at five moments of its course (its first frame, a quarter, half, three quarters, its last; at most 512 on the longer side; a process a file, so one it crashes on is recorded) and by hanim.lottie at the same frames; a frame agrees when at most 1 % of its pixels have a premultiplied channel more than 64 of 255 from ThorVG's. `node js/skottie.mjs DIR FILES` then draws the same frames by Skottie, the player the corpus was written for: where ThorVG parts from the format it says which picture is meant, and a frame that agrees with either is counted apart. One JSON line a file, then the corpus's fractions (the acceptance record `plan-h` HX1). ThorVG's wheel needs the toolchain's C++ runtime on `LD_LIBRARY_PATH`.

| 2026-11-16, one machine, 15 rounds alternating (medians of the rounds) | median frame | p95 | frame 60 against hanim's |
|---|---:|---:|---|
| hanim (release, GCC 16) | 1.072 ms | 1.124 | — |
| ThorVG 1.0.4 (software canvas, no worker threads) | **0.919 ms** | 0.953 | mean 0.40 a channel, 0.002 % of pixels > 16 off: the same picture |
| rlottie 1.3.8 | 39.8 ms | 40.0 | drawn without the turns and scales: not the same animation, not compared |

The calls through Python cost ThorVG 0.019 ms a frame (the same calls on one layer), counted in its time, not subtracted.

What it says: ThorVG plays this animation in 0.86× hanim's time (ledger: `playback.lottie-200.median_ms`, behind, [0.851, 0.867]). Where hanim's time goes (perf, 10 k samples): mrender's rasteriser — cells accumulated (scanline, line, band, sweep: ~36 %) and coverage composited (~27 %) — while hanim's evaluation (eases, the vector recording) is about a tenth. The gap is the same as the large fills' behind Skia below: the rasteriser's throughput, mrender's to close; hanim's own share is not where it lies. What it does not say: a GPU's frame (the same scene through mrender's GPU renderer is the comparison to make against ThorVG's WebGPU canvas next), or hanim's determinism and seeking, where a Lottie player has no equivalent to measure.

**2026-11-27, after the compositing work** (FE4; [the design](../../../.agents/docs/2026-11-27-cpu-raster-zero-alloc-strips-design.md) §2): mrender composites eight pixels a step with masked tails, and a solid fill no longer builds a gradient table. The same programs, before and after, alternating round by round with ThorVG in one job, 10 rounds, the machine shared (1-minute load 8.2–15.7): hanim 0.991 → **0.879 ms** a frame (the fastest round; the rounds' median 1.088 → 0.896), ThorVG 0.925 (median 0.942) — hanim's playback now 1.05× ThorVG's speed. Not yet the ledger's 15 quiet rounds (`--ledger`).

**2026-12-21, from the file** (the plan's EV2): hanim plays the Lottie file ThorVG plays — mlibs.lottie reads it, hanim.lottie maps it, a display list a frame, mrender's CPU renderer. A layer below full opacity was a group of its own, a 512² surface each in mrender's CPU renderer: 24.5 ms of drawing a frame. hanim.lottie now lays a shape layer that paints once (a normal blend, no masks) with its opacity on that paint, the same pixels: the frame records in 0.12 ms and draws in 0.52. Ledger, 15 rounds alternating on one quiet machine: hanim **0.628 ms** a frame (the rounds' median), ThorVG 0.910, **1.45×** [1.43, 1.45], ahead; frame 60 against ThorVG's, mean 0.40 a channel, 0.002 % of pixels off. What it does not say: a frame where layers overlap with opacity on several paints, which keeps its group (its cost is mrender's, whose CPU groups are not yet bounded by their content).

## Vector raster: the same paths, three CPU renderers

`src/vector.cpp` makes five scenes from seeds and writes each as SVG and as canvas calls; mrender's CPU renderer draws the display list, Skia's raster draws the canvas calls (@napi-rs/canvas 1.1.0: one call a path, the Path2D objects made before the clock), resvg 2.6.2 (tiny-skia) renders the SVG (parsed before the clock). 1024×1024, one thread each, the median of 15 frames after 3; then each picture against Skia's: the mean difference per channel and the pixels any channel of which is more than 8 of 255 away.

| 2026-11-07, one machine | mrender | Skia | resvg | mrender against Skia | resvg against Skia |
|---|---:|---:|---:|---|---|
| `fills-1000`: 1000 translucent blobs (6 cubics, radius 10–90) | 17.9 ms | **10.9** | 26.1 | 0.34, 0.68 % | 0.63, 0.81 % |
| `gradients-200`: 200 blobs, two-stop linear gradients | 16.6 | **7.1** | 19.9 | 0.28, 0.89 % | 0.27, 0.90 % |
| `small-5000`: 5000 opaque triangles of 2–8 px | **3.5** | 7.1 | 7.0 | 0.19, 1.43 % | 0.26, 2.19 % |
| `strokes-500`: open cubics 1–12 px wide, round caps and joins | 29.2 | **10.1** | 27.7 | 0.92, 7.26 % | 0.74, 5.11 % |
| `joins-300`: polylines with sharp corners, every join and cap, a third closed | 27.6 | **10.2** | 34.9 | 0.38, 1.25 % | 0.60, 1.98 % |

**2026-11-27, strokes-500** (FE3; [the design](../../../.agents/docs/2026-11-27-cpu-raster-zero-alloc-strips-design.md) §2): before and after the compositing of 2026-11-27 (eight pixels a step, masked tails, a row's piece read whole), the two programs alternating with Skia (`js/vector.mjs`) in one job, 10 rounds, load 8.2–15.7: mrender 10.17 → **8.85 ms** a frame (fastest round; median 11.07 → 8.94), Skia 10.27 (median 12.54) — 1.16× Skia's speed on the scene where it was 2.9× slower on 2026-11-07. The picture is the same bytes (0.238 from `exact`). The four-row strips the 2026-11-20 design proposed were built and measured and did not pay (the design's §2.3).

What it says: in quality mrender's CPU reference is as close to Skia as resvg is (closer on four scenes of five); in throughput it leads only where draws are many and small (2× Skia, whose figure includes a JavaScript call a path), and is 1.6–2.9× slower than Skia on large fills, gradients and strokes — faster than resvg except on curved strokes, where the two are level. No lead in raster throughput is claimed. The stroke rows are after this comparison's first finding: mrender's stroker made a polygon for every flattened segment and every join between them (94 ms for `strokes-500`, 9× Skia); it now makes one loop a contour, joins on the outer side of a turn and the offsets' meeting point (or Skia's pivot) on the inner — 3.2× faster, as close to Skia as before. Where two edges of one shape fall in the same pixel (a contour doubling back on itself) mrender's coverage adds them where Skia's supersampling counts the pixel once: the largest differences left.

**Against the picture itself** (2026-11-15, the release plan's RC2.8). Skia's 1× picture is an approximation too: its stroker offsets curves as quadratics within a tolerance, and its coverage and tiny-skia's (resvg's) are sampled — a renderer nearer the true shape is farther from Skia's. So each picture is also compared with `exact`: the scene drawn by Skia and by resvg at 8× the size, each box-filtered back over its 64 samples a pixel, the two averaged (kept beside the scene by its SVG's hash; `vector.mjs`). Skia's own 1× picture is then one of the compared, not the judge. How far the two 8× drawings are apart is printed too (`references_apart`): a margin between renderers smaller than that is not resolved, and such a scene is not a ledger metric.

| 2026-11-15, mean channel difference from `exact`, pixels > 8 off | references apart | mrender | resvg | Skia |
|---|---:|---|---|---|
| `fills-1000` | 0.522 | 0.252, 0.01 % | 0.328, 0.22 % | 0.379, 0.75 % |
| `gradients-200` | 0.143 | 0.147, 0.02 % | 0.171, 0.42 % | 0.303, 0.93 % |
| `small-5000` | 0.024 | **0.034**, 0.09 % | 0.187, 1.37 % | 0.197, 1.63 % |
| `strokes-500` | 0.150 | **0.238**, 0.62 % | 0.839, 6.78 % | 0.952, 7.95 % |
| `joins-300` | 0.308 | 0.255, 0.40 % | 0.390, 1.09 % | 0.423, 1.57 % |

What it says: mrender's coverage is exact area (FreeType's cells) on geometry flattened to 1/32 px, and where the reference resolves it that shows: on strokes it is 3.5× nearer the picture than resvg, with a tenth of the pixels off; on small triangles 5.5×. On fills, gradients and joins the two references are further apart than the renderers (the 8-bit compositing of hundreds of translucent layers rounds differently in Skia and tiny-skia, at any size): there no lead is claimed, only fewer pixels off. The `strokes-500.error` row above (behind resvg against Skia) measured closeness to Skia's approximation, which resvg — Skia's port — shares. What it does not hide: mrender's largest single differences are where a stroke turns tighter than its half-width (the inside of a hairpin): there the stroker's pivots overlap and the cells add what supersampling counts once — 73 pixels of the million more than 40 off on `strokes-500`, 71 of them darker. The fix is the stroker's (the inner side of a tight run collapsed to where its offsets cross), next to land with the pixel references it moves.

**Which reference judges quality (2026-12-22, GP2).** A scene's quality row in the ledger is the distance to `exact`, where the two 8× references resolve it: their difference is smaller than the margin between the renderers. The errors and the references' gaps of this date are those of 2026-11-15.

| scene | references apart | mrender, resvg against `exact` | judged quality row |
|---|---:|---|---|
| `small-5000` | 0.024 | 0.034, 0.187 | `raster.small-5000.exact_error` |
| `strokes-500` | 0.150 | 0.238, 0.839 | `raster.strokes-500.exact_error` |
| `fills-1000` | 0.522 | 0.252, 0.328 | none: not resolved |
| `gradients-200` | 0.143 | 0.147, 0.171 | none: not resolved |
| `joins-300` | 0.308 | 0.255, 0.390 | none: not resolved |

The five `raster.<scene>.error` rows are the distance to Skia's 1× picture. They were counted as the scenes' quality rows. They stay in the metric list, the ledger and the lead page with their verdicts, marked not core (`core: false`): on `small-5000` and `strokes-500` the `exact_error` row replaces them; the other three scenes have no judged quality row until a reference resolves them.

**The ledger's rounds (2026-12-22, GP1; commit `2beed261`).** 15 rounds, mrender and the other two alternating in one job, 5 measured frames after 3 a round, one machine (32 threads) while other sessions built (processors 29 % busy over the run). The vector scenes alone, so through `lead sample` and `lead verdict`: `bench competitors --key` does not select them.

| median of the 15 rounds, ms a frame | mrender | Skia | resvg | the strongest ÷ mrender [95 %] |
|---|---:|---:|---:|---|
| `fills-1000` | 7.31 | 13.25 | 30.50 | 1.78 [1.72, 1.82] |
| `gradients-200` | 5.94 | 7.99 | 20.68 | 1.32 [1.28, 1.48] |
| `small-5000` | 1.38 | 8.63 | 8.90 | 5.99 [5.74, 6.90] |
| `strokes-500` | 8.51 | 11.53 | 31.73 | 1.35 [1.25, 1.40] |
| `joins-300` | 7.18 | 11.34 | 37.14 | 1.58 [1.52, 1.81] |

The pictures are those of 2026-11-15 (`strokes-500` 0.238 from `exact`). `gradients-200` had become slower, 6.19 ms a frame: MR7 added a test a pixel to the linear gradient's row for the colour before its start. A row now looks for those pixels only where that colour differs from the table's first entry: 5.67 ms in 8 of 8 alternating runs, the same bytes. No stroker or rasteriser change was needed for `strokes-500`: the compositing of 2026-11-27 had closed it.

Next: where large fills spend their time in mrender's rasterizer (cells sorted per shape, 64-bit divisions per crossing) and its compositing; the same scenes on the GPU renderer beside Vello; the Web, as WebAssembly, beside Skia's CanvasKit.

## Markdown to HTML: 1 MiB of what people wrote here

`src/markdown.cpp` ↔ `js/markdown.mjs`: the repository's own Markdown (docs/, the site's content) repeated to 1 MiB, turned into HTML the whole way, in one node (V8). mlibs.markdown is built on md4c: its time is md4c's parse, the document of blocks and marks, and the HTML written from the document; md4w is md4c's own HTML writer as WebAssembly (with our gfm's flags; it also writes an anchor into each heading), markdown-it the most used JavaScript one.

| 2026-11-09, one machine, 10 interleaved rounds | median | throughput |
|---|---:|---:|
| mlibs.markdown, WebAssembly | 12.8 ms | 83 MB/s |
| md4w 0.2.7 (md4c's own HTML) | 7.6–8.9 ms | 120+ MB/s |
| markdown-it 15.0.3 | 69.7 ms | 15 MB/s |
| mlibs.markdown, native | 9.9 ms | 108 MB/s |

What it says: the document model costs: 0.60× md4c's straight-to-HTML (behind, in the ledger), 5.4× markdown-it. What the document buys — a renderer, an accessibility tree and an agent reading the same blocks, streaming append — is not in the number; making it cheaper is LD2's.

