# mlibs.math

The repository's mathematics, one implementation each (D-87, [math-fighter design](../../../.agents/docs/2026-10-29-math-fighter-tech-design.md) §3). An independent component (D-55): the standard library only. It grows only with users: curves, vectors, fixed point and batches come when something uses them.

```cpp
import mlibs.math;

const double y = mlibs::math::det::sin(x);            // the same bits everywhere
mlibs::math::SplitMix64 rng{seed};
const double u = mlibs::math::unit24(rng.next());      // [0, 1)
const double v = mlibs::math::unit53(mlibs::math::mix64(key));   // a number from a key, no stream
```

| Partition | |
|---|---|
| `:det` | Elementary functions with the same bits on every platform: exp, log, sin, cos, atan, atan2, asin, acos, cbrt, pow (fdlibm, the five correctly rounded operations only), sqrt, abs, clamp, mix, exact truncating `fmod`, and π. Moved from `hanim:math`: `hanim::dm` is this namespace. |
| `:vector` | `Vec2` (two floats: a position, a velocity, a direction in the plane), arithmetic by component, `dot`, `cross`. The one definition a solver family, the particles and what couples them name; the three-dimensional types and linear algebra join here with the 3D work. |
| `:linear` | Three dimensions: `Vec3`, `Vec4`, `Quat` (`about` an axis, a product, `rotate`, `mix` (normalised) and `slerp` (even angular speed) by the shorter arc, `aligned`, `angle_between`, `between` two directions (the least turn), `log` and `exp`, `squad` through keys with `squad_control`), `Mat4` (columns, a column vector on the right; `translation`, `scaling`, `rotation`, `inverse`, `point`, `direction`), `Transform` (`decompose` a matrix into it, `mix` two: the rotation by slerp), `look_at`, `perspective`, `perspective_reversed` (reversed depth, no far plane), `orthographic`. Right-handed, +Y up, a camera along −Z, depth 0 … 1. What is built from an angle uses `det::sin` and `det::cos`: the same bits everywhere (pinned in `linear_test`) |
| `:polar` | A 2D linear map `[a c; b d]` as a turn and a stretch: `polar` (rotation · reflection · symmetric stretch), `compose` back, `interpolate` two along them — the angle by the shorter turn (or more whole turns), the scales log-linearly, the shear linearly; what an arc turn between two drawings moves along (hanim's `turn`). With `det::` functions: the same bits everywhere (pinned in `polar_test`) |
| `:random` | splitmix64: `golden`, its finaliser `finalize`, `mix64` (a stream's output for a state: a number from a key), the stream `SplitMix64`, and `unit24` / `unit53` ([0, 1) from a number's top bits). |
| `:color` | `color::relative_luminance(r,g,b)` for finite normalized sRGB and `color::contrast_ratio(luma_a,luma_b)`; shared [WCAG readability math](https://www.w3.org/WAI/WCAG22/Understanding/contrast-minimum.html), using deterministic `pow`; the display's curve (sRGB) both ways, `linear_of_display`, `display_of_linear`, `linear_of_byte`, `byte_of_linear`, the one implementation (lint `owner`). And the colour of a state (D-168): `color::Shade` — a base colour a row of a key channel, its grain by `mix32` of the item's place, tints toward a colour along a channel's range, the light of those that emit — with `shade_of`, `shade_run`, `check`, in whole numbers over channel-major `uint32` data (a lattice's cells, a cloud's particles alike; the arithmetic is stated in meng.cellular's CONTRACT.md). |

Determinism is said by the namespace: `det::` is bit-exact everywhere; the random functions are integer arithmetic. The package is built without fused multiply-adds or fast-math.

`tests/math_test.cpp`: splitmix64 against Vigna's reference stream (and the first output at compile time), `mix64` as a stream's output, the ways to [0, 1); `det`'s bits pinned over a sweep.

A package does not write its own splitmix64 or fdlibm: the lint rule `math` points it here.

`det::fmod(x, y)` retains the dividend's sign and signed zero. It uses the
same exact finite remainder operation as the trigonometric reducer, avoiding
the cancellation and overflow of `x - y * floor(x/y)` at extreme ratios.
Invalid domains return a canonical quiet NaN; an infinite divisor retains a
finite dividend. The raster dash walker uses this common operation to wrap
large finite offsets. Its CTS includes exact integer witnesses at the largest
finite double and subnormal phases; no caller implements another reducer.

The package and public import are `mlibs.math`.