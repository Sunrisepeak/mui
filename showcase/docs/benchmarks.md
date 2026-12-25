# The framework's benchmarks

`showcase.bench` ([tests/bench](../../tests/bench)) is the framework's benchmarks and the gate made of them. Each benchmark is a case of mtest's (`tests/budgets_test.cpp`): what it measured is the case's metrics, its budgets ([budgets.bench.xdef.json](../../tests/bench/budgets.bench.xdef.json)) the case's bounds.

```sh
OMUI_BENCH=1 mcpp test -p showcase.bench --profile release budgets        # every benchmark, judged
OMUI_BENCH=quick mcpp test -p showcase.bench budgets                       # one pass of each, nothing judged
OMUI_BENCH=1 <the built budgets_test> 'bench.budgets/wall/*-gpu*'          # a case, a group or a pattern; numbers printed
OMUI_BENCH=1 OMUI_BENCH_TRACE=core/rows/swap <the built budgets_test> 'bench.budgets/core/rows/swap'   # and its spans as a table
```

The measuring is mtest's (`mcpplibs.mtest.bench`'s `laps`): each iteration timed by itself, less what it paused for, with the counters the body states and the allocations the program counts by replacing `operator new`. A result gives min, mean, p50, p95, p99 and max per iteration, the cost per item, heap allocations per iteration of the running thread and the body's counters. Under a runner they are in the run's record (`mtest analyze bench`, `mtest analyze trend`).

A budget names a benchmark, a metric (`p95_ms`, `ns_per_item`, `max_allocations`, a counter), its limit and why. Budgets are for release builds; a case over its budget fails.

## What is measured

Each benchmark says in one sentence what it measures where it is registered (`tests/bench/src`). The groups:

| Benchmarks | What |
|---|---|
| `ui/frame/*` | a frame of a 1000-node dashboard at 1920×1080 on the CPU: one value changes, all change, every card moves, the pointer sweeps, nothing to do (no allocation) |
| `ui/input/*` | 10,000 input events over 300 focusable boxes; the same with an agent's events among them |
| `ui/layout`, `ui/mount`, `ui/raster/*` | layout after the width changes; mount; a whole display list through the CPU renderer, on one thread and in bands |
| `ui/graph`, `ui/presence`, `ui/presentation`, `ui/outline-5000/*` | a large graph under the pointer, participants' actions, presentations, a 5,000-row tree scrolled or dragged |
| `core/*` | engine start, a counter's first frame and tap, 10,000 rows scrolled (CPU and GPU), a live dashboard, js-framework-benchmark's row operations |
| `agent/snapshot`, `text/*`, `markdown/*`, `trace/*`, `log/*` | the agent's snapshot as JSON; shaping, glyph motion and Markdown; tracing and logging when off |
| `motion/*` | 1000 values driven and set, switches, skeletal playback and crowds |
| `simulation/*`, `world/*`, `dynamics/*` | cellular and matter lattices, rigid bodies, navigation crowds, checkpoints, chunked worlds, soft bodies |
| `canvas/*`, `wall/*`, `canvas-kit/*` | walls of 1000 and 100,000 windows panned, zoomed, sharpened and streamed into; canvas behaviours |
| `render/*`, `glass/*`, `styles/*` | the CPU reference and device frames of meshes, particles, films, effects and style packs |
| `gongfu/*`, `breakout/*`, `game/quay-frame-1080p-gpu` | the games' simulation, rollback, seek and picture; Quay's frame on a device, p99 within 8.3 ms on a desktop GPU, not held on a software device |
| `audio/*` | mixing voices and automation |
| `public-motion/*` | the public geometry and material plans below |

## Writing one

```cpp
showcase::bench::add("ui/frame/mine", "what it measures", [](showcase::bench::State& s) {
    Scene scene;                       // setup: not timed
    while (s.next()) {                 // one iteration per pass
        scene.change();
        s.counter("nodes", scene.step().stats.nodes);
    }
});
```

## Public geometry and material plans

Ten `public-motion/` cases use the same harness and import only public `hanim.core`, `hanim.object`, `hanim.engine`, geometry, raster and vector APIs. All measure CPU wall-clock work; none submits GPU work, and each says so in its notes.

```sh
OMUI_BENCH=1 <the built budgets_test> bench.budgets/public-motion/program-seek-100x2
```

| Case | One iteration |
|---|---|
| `image-bindings-resolve-64` | 64 public image-effect bindings resolved, samples owned by the caller; no rendering |
| `program-seek-100x2` | 100 instances of a nested two-track plan sought through 17 times; one item is one object-track update; no steady-state allocation |
| `scoped-program-seek-100x2` | the same with two image scopes and five scope parameters each |
| `engine-advance-500` | 500 contour, transform and fill morphs with blur advanced and published; no steady-state allocation |
| `object-query-500` | 500 two-part objects resolved by name, their outlines viewed; no allocation |
| `shape-prepare-star32` | a 32-edge star to circle correspondence prepared (allocations are preparation costs) |
| `shape-sample-500` | every cubic of 500 objects sampled into preallocated buffers |
| `paint-prepare-16` | one material plan of 16 leaves prepared |
| `paint-sample-record-500` | 500 objects sampled and recorded into a reused display list arena |
| `draw-cpu-256` | a morph's geometry sampled, one fill recorded and drawn on a 256×256 canvas by the CPU renderer |

The workloads differ and must not be summed into one scene's cost. Allocation gates cover the warmed sampling, recording, query, engine and seek cases; preparation and CPU drawing have no zero-allocation gate. Latency limits are not set: each needs a frame allocation measured end to end.

A run on an Intel Core i9-13900K (GCC 16.1, release) gave p95 per iteration of 0.060 ms (`shape-prepare-star32`, 8 allocations), 0.061 ms (`shape-sample-500`, 0), 0.0004 ms (`paint-prepare-16`, 11), 0.197 ms (`paint-sample-record-500`, 0) and 1.80 ms (`draw-cpu-256`, about 1). These are local observations with no core pinning and no physical GPU.
