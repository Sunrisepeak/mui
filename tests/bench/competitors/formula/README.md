# showcase.bench.formula

hanim's side of a formula animation beside Manim's (`py/formula.py`): x² + 1 → x³ + 1, then ten animations with that one first, each formula set by mlibs.text's math, matched by structure and drawn frame by frame on one CPU thread.

- `omui-bench-formula` runs the animations; `--corpus` draws mlibs.text's corpus of 278 formulas for comparison with MathJax's pictures.
- `mcpp test -p showcase.bench.formula` holds the corpus to MathJax's answers kept beside it.
- Native only: it sets formulas with HarfBuzz and Latin Modern Math, which the Web's programs do not take.

Results are in [the comparisons](../../../../showcase/docs/benchmarks/comparisons.md).
