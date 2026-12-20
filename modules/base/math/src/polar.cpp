// A 2D linear map's polar form (mlibs.math.api:polar).
module mlibs.math.api;

import std;

namespace mlibs::math {

Polar polar(double a, double b, double c, double d) noexcept {
    Polar out;
    out.reflected = a * d - b * c < 0;
    if (out.reflected) c = -c, d = -d;  // M · F: the y column flipped, orientation kept
    // The rotation nearest M (orientation kept) turns by atan2(b − c, a + d); the stretch is Rᵀ M.
    out.angle = (a + d == 0 && b - c == 0) ? 0.0 : det::atan2(b - c, a + d);
    const double cosine = det::cos(out.angle), sine = det::sin(out.angle);
    out.sx = cosine * a + sine * b;
    out.sy = -sine * c + cosine * d;
    // Rᵀ M is symmetric up to rounding: its two off-diagonal terms are the same value; their mean is kept.
    out.shear = ((cosine * c + sine * d) + (-sine * a + cosine * b)) / 2;
    return out;
}

std::array<double, 4> compose(const Polar& p) noexcept {
    const double cosine = det::cos(p.angle), sine = det::sin(p.angle);
    // R · S, then the y column flipped back.
    double a = cosine * p.sx - sine * p.shear, b = sine * p.sx + cosine * p.shear;
    double c = cosine * p.shear - sine * p.sy, d = sine * p.shear + cosine * p.sy;
    if (p.reflected) c = -c, d = -d;
    return {a, b, c, d};
}

Polar interpolate(const Polar& from, const Polar& to, double t, int turns) noexcept {
    if (from.reflected != to.reflected) {
        const auto one = compose(from), other = compose(to);
        std::array<double, 4> mixed{};
        for (std::size_t index = 0; index < 4; ++index) mixed[index] = one[index] + (other[index] - one[index]) * t;
        return polar(mixed[0], mixed[1], mixed[2], mixed[3]);
    }
    // The shorter turn: the difference brought into (−π, π].
    double delta = det::fmod(to.angle - from.angle, det::two_pi);
    if (delta > det::pi) delta -= det::two_pi;
    if (delta <= -det::pi) delta += det::two_pi;
    delta += det::two_pi * turns;
    const auto scale = [t](double one, double other) {
        if (one > 0 && other > 0) return det::exp(det::log(one) + (det::log(other) - det::log(one)) * t);
        return one + (other - one) * t;
    };
    Polar out;
    out.reflected = from.reflected;
    out.angle = from.angle + delta * t;
    out.sx = t == 1 ? to.sx : scale(from.sx, to.sx);
    out.sy = t == 1 ? to.sy : scale(from.sy, to.sy);
    out.shear = from.shear + (to.shear - from.shear) * t;
    if (t == 1) out.angle = from.angle + delta;
    return out;
}

}  // namespace mlibs::math
