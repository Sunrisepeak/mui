// mlibs.math's polar form of a 2D linear map (ML1): decomposed and composed back within rounding, its ends exact,
// the shorter turn (or more), scales log-linearly, a reflection kept, and the same bits on every platform.
import std;
import mlibs.math;
import mcpplibs.mtest;

using namespace mcpplibs::mtest;
using namespace mlibs::math;

namespace {

double furthest(const std::array<double, 4>& one, const std::array<double, 4>& other) {
    double out = 0;
    for (std::size_t index = 0; index < 4; ++index) out = std::max(out, std::abs(one[index] - other[index]));
    return out;
}

// A rotation by `angle` after a stretch [sx k; k sy].
std::array<double, 4> made(double angle, double sx, double sy, double shear, bool reflected = false) {
    return compose({.angle = angle, .sx = sx, .sy = sy, .shear = shear, .reflected = reflected});
}

}  // namespace

UTest cases{"math polar", [] {
    "decomposed and composed back, within rounding, over many maps"_test = [] {
        SplitMix64 random{7};
        double worst = 0;
        for (int round = 0; round < 2000; ++round) {
            const double a = unit24(random.next()) * 6 - 3, b = unit24(random.next()) * 6 - 3, c = unit24(random.next()) * 6 - 3, d = unit24(random.next()) * 6 - 3;
            const auto back = compose(polar(a, b, c, d));
            worst = std::max(worst, furthest(back, {a, b, c, d}));
            const Polar p = polar(a, b, c, d);
            expect(p.reflected == (a * d - b * c < 0));
            if (!p.reflected) expect(p.sx >= -1e-12 && p.sy >= -1e-12) << "a stretch's diagonal is not negative";
        }
        expect(worst < 1e-12) << worst;
    };

    "a turn and a stretch read back as given"_test = [] {
        const Polar p = polar(0, 2, -2, 0);  // a quarter turn, twice the size
        expect(std::abs(p.angle - det::half_pi) < 1e-15 && std::abs(p.sx - 2) < 1e-15 && std::abs(p.sy - 2) < 1e-15 && std::abs(p.shear) < 1e-15);
        const Polar q = polar(1, 0, 0, -1);  // a mirror in x
        expect(q.reflected && std::abs(q.angle) < 1e-15 && std::abs(q.sx - 1) < 1e-15 && std::abs(q.sy - 1) < 1e-15);
    };

    "between two: the ends exactly, the angle along the shorter turn, the scale log-linearly"_test = [] {
        const Polar from = polar(1, 0, 0, 1), to = polar(0, 2, -2, 0);
        expect(furthest(compose(interpolate(from, to, 0)), compose(from)) == 0);
        expect(furthest(compose(interpolate(from, to, 1)), compose(to)) < 1e-15);
        const Polar half = interpolate(from, to, 0.5);
        expect(std::abs(half.angle - det::pi / 4) < 1e-15 && std::abs(half.sx - std::sqrt(2.0)) < 1e-15) << half.angle << " " << half.sx;
        // The shorter way round: from 170° to −170° is 20°, not 340°.
        const Polar left = polar(det::cos(170 * det::pi / 180), det::sin(170 * det::pi / 180), -det::sin(170 * det::pi / 180), det::cos(170 * det::pi / 180));
        const Polar right = polar(det::cos(-170 * det::pi / 180), det::sin(-170 * det::pi / 180), -det::sin(-170 * det::pi / 180), det::cos(-170 * det::pi / 180));
        const Polar middle = interpolate(left, right, 0.5);
        expect(std::abs(std::abs(det::fmod(middle.angle, det::two_pi)) - det::pi) < 1e-12) << middle.angle;
        // A whole turn more when asked.
        expect(std::abs(interpolate(from, to, 1, 1).angle - (det::half_pi + det::two_pi)) < 1e-12);
    };

    "a turn keeps a part's size the whole way: a drawing turned and grown is never squeezed through a line"_test = [] {
        const auto from = made(0.1, 1, 1, 0), to = made(2.9, 1.5, 1.5, 0);
        const Polar one = polar(from[0], from[1], from[2], from[3]), other = polar(to[0], to[1], to[2], to[3]);
        for (int step = 0; step <= 20; ++step) {
            const auto between = compose(interpolate(one, other, step / 20.0));
            const double size = std::sqrt(std::abs(between[0] * between[3] - between[1] * between[2]));
            const double expected = std::exp(std::log(1.5) * step / 20.0);
            expect(std::abs(size - expected) < 1e-12) << step << ": " << size;
        }
    };

    "the same bits on every platform (pinned)"_test = [] {
        const Polar p = interpolate(polar(0.3, -1.2, 0.8, 0.5), polar(-1.1, 0.4, 0.2, 1.7), 0.37);
        const auto m = compose(p);
        std::uint64_t mixed = 0;
        for (const double value : m) mixed = mixed * 1000003u ^ std::bit_cast<std::uint64_t>(value);
        mixed ^= std::bit_cast<std::uint64_t>(p.angle);
        expect(mixed == 0xb9cf039838244d29ull) << std::format("{:016x}", mixed);  // pinned with GCC 16 on x86-64
    };
}};
