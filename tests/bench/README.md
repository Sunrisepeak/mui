# showcase.bench

The framework's benchmarks and the gate made of them: each is a case of mtest's, what it measured is the case's metrics, its budgets the case's bounds.

```sh
OMUI_BENCH=1 mcpp test -p showcase.bench --profile release budgets    # every benchmark, judged
OMUI_BENCH=quick mcpp test -p showcase.bench budgets                   # one pass of each, nothing judged
```

- Frames of a large dashboard, scrolling lists and walls, motion, simulation, rendering, text and the agent's snapshot.
- Budgets are for release builds ([budgets.bench.xdef.json](budgets.bench.xdef.json)); a case over one fails.
- [competitors](competitors) holds the same work in our engines and in the best of each field.

A run gives no result for a platform it did not run on, and software rasterisation is not performance data. The table of benchmarks, how to write one and the public-motion cases are in [the document](../../showcase/docs/benchmarks.md).
