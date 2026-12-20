# hanim.math

Mathematical pictures as hanim objects: axes, a number line, a number plane, a function's graph, a parametric curve, a vector field — each an `ObjectDescription` of named parts, so the engine animates it as any other object (drawn in along its strokes, morphed, coloured) and an agent addresses a part by its name. Formulas join them from mlibs.text's formula layouts (design 2026-12-20 §25.2, F5). Experimental (D-199).

![A number plane with two graphs on it, y = 3 sin x · e^(−0.08x²) and tan x broken at its poles](media/graphs-on-a-plane.png)

```cpp
import hanim.math;
namespace math = hanim::math;

const math::Plane plane{.x = {-7, 7, 1}, .y = {-4, 4, 1}, .size = {640, 360}};
auto grid = *math::number_plane(plane);
auto wave = *math::function_graph(plane, [](double x) { return std::sin(x); });   // within ¼ px of the curve
auto swirl = *math::vector_field(plane, [](hanim::Vec2 at) { return hanim::Vec2{-at.y, at.x}; });
```

| Object | Parts |
|---|---|
| `axes(plane)` | `axes`, `axis.x`, `axis.y`, `tip.x`, `tip.y`, `ticks.x`, `ticks.y`: through the origin (or the nearer edge), a tick at each step |
| `number_line(range, start, length)` | `number-line`, `line`, `tip`, `ticks`, `minor-ticks` |
| `number_plane(plane)` | `number-plane`, `grid.minor`, `grid.x`, `grid.y` and the axes' parts over them |
| `function_graph(plane, f)` | `function-graph`, `graph` (a contour a piece) |
| `parametric_curve(plane, curve, from, to)` | `parametric-curve`, `curve` |
| `vector_field(plane, field)` | `vector-field`, `arrow.<i>.<j>` (i from the left, j from the bottom): the longest `longest` of the spacing, coloured by length |

Curves are sampled by mlibs.geom's `sample_curve` in the stage's pixels: each chord within the tolerance (¼ pixel by default) of the curve at its probes, points where it bends, broken where it leaves the plane, is not finite or jumps (tan x is pieces). The same function, the same points.

| | |
|---|---|
| ![axes](media/axes.png) | ![a number line](media/number-line.png) |
| ![a Lissajous figure](media/parametric-curve.png) | ![a vector field](media/vector-field.png) |

## Agent surface

Part of the engine's subject (`animation`, [hanim](../..)): a picture is an object, its parts addressed by the names above; an agent places, plays, seeks and reviews it through the engine's catalog. Refusals (`describe(MathError)`): an empty range, more ticks or arrows than a picture holds, a plane or option not finite, a curve beyond its point budget — each with its way out. Not here: numbers on the axes (formulas, F5); 3D surfaces and axes (§25.5 T5).

## Experimental (release 0.1, D-199)

- **Target**: the mathematical pictures of an explanatory video (Manim's `Axes`, `NumberPlane`, graphs, fields) as objects of hanim's one engine, seekable to the bit, with formulas that morph by structure.
- **Now**: six objects headless, drawn by the CPU reference through hanim's bridge ([math_test](tests/math_test.cpp)); the graph within its tolerance, broken at poles.
- **Gap**: no labels or formulas yet (F1–F5 wait for HarfBuzz's MATH interface); no 3D; no document kind in the studio (F7).
- **Limits**: a curve's tolerance is checked at its probes (a quarter, 0.38, the middle, three quarters of each chord), not proved; an arrow is a part (a field of 4096 at most).
- **Graduation to preview**: formulas and labels, the studio's `graph` documents, a second consumer.

```sh
mcpp test -p sunrisepeak.hanim.math
```
