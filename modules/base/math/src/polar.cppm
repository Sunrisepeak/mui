// mlibs.math.api:polar — a 2D linear map as a turn and a stretch (its polar decomposition), and an interpolation
// along them: the angle along a turn, the scales log-linearly, the shear linearly. A part that turns between two
// drawings then moves along an arc instead of shrinking through a straight line (hanim's `turn`).
//
//     const auto from = mlibs::math::polar(1, 0, 0, 1);                       // [a c; b d]: x' = a x + c y, y' = b x + d y
//     const auto to = mlibs::math::polar(0, 2, -2, 0);                        // a quarter turn, twice the size
//     const auto half = mlibs::math::compose(mlibs::math::interpolate(from, to, 0.5));  // an eighth turn, √2 the size
//
// M = R(angle) · F · S: R a rotation, F a reflection of y when `reflected`, S = [sx k; k sy] symmetric (its scales
// on its diagonal). Built with det:: functions, so a decomposition is the same bits everywhere.
export module mlibs.math.api:polar;

import std;
import :det;

export namespace mlibs::math {

struct Polar {
    double angle = 0;           // radians, in (−π, π]
    double sx = 1, sy = 1;      // the stretch's diagonal
    double shear = 0;           // its off-diagonal
    bool   reflected = false;   // the map flips orientation (its determinant is negative)
};

// The polar form of [a c; b d].
[[nodiscard]] Polar polar(double a, double b, double c, double d) noexcept;
// Back to [a c; b d] (a, b, c, d in that order).
[[nodiscard]] std::array<double, 4> compose(const Polar& polar) noexcept;
// Between two: the angle along the shorter turn plus `turns` whole turns (signed), each scale log-linearly where both
// are positive (linearly otherwise), the shear linearly. Two of different orientation have no turn between them: their
// matrices are interpolated element by element.
[[nodiscard]] Polar interpolate(const Polar& from, const Polar& to, double t, int turns = 0) noexcept;

}  // namespace mlibs::math
