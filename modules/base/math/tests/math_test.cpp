// openmui.math: splitmix64 against its reference outputs, the ways a number
// becomes [0, 1); the elementary functions against <cmath> where the two must
// agree, and their bits pinned (the same on every platform: D-87's det).
import std;
import mlibs.math;
import mlibs.testing;
import mcpplibs.mtest;

using namespace mlibs::testing;
using namespace mcpplibs::mtest;
namespace math = mlibs::math;

UTest cases{"math", [] {

    "splitmix64: Vigna's reference stream; mix64 is a stream's output for its state"_test = [] {
        math::SplitMix64 rng{1234567};
        const std::array<std::uint64_t, 5> want{6457827717110365317ull, 3203168211198807973ull, 9817491932198370423ull, 4593380528125082431ull,
                                                16408922859458223821ull};
        std::uint64_t state = 1234567;
        for (const std::uint64_t w : want) {
            expect(eq(rng.next(), w));
            expect(eq(math::mix64(state), w));
            state += math::golden;
        }
    };

    "the README's start: a stream, a number from a key, a unit number, a sine"_test = [] {
        // docs: readme
        math::SplitMix64 rng{1234567};
        const auto first = rng.next();                       // 6457827717110365317, Vigna's reference stream
        const auto keyed = math::mix64(1234567);             // the same number from the key alone
        const double unit = math::unit53(first);             // [0, 1), never 1
        const double wave = math::det::sin(0.5);             // the same bits on every platform
        // docs: end
        expect(eq(first, std::uint64_t{6457827717110365317ull}));
        expect(eq(keyed, first));
        expect(unit >= 0.0 && unit < 1.0);
        expect(math::det::sin(0.5) == wave);
    };

    "[0, 1): from the top 24 or 53 bits, never 1"_test = [] {
        expect(math::unit24(0) == 0.0 && math::unit53(0) == 0.0);
        expect(math::unit24(~0ull) < 1.0 && math::unit53(~0ull) < 1.0);
        expect(math::unit24(1ull << 63) == 0.5 && math::unit53(1ull << 63) == 0.5);
    };

    "det: the functions' bits pinned, and within an ulp of <cmath> where both are exact"_test = [] {
        Hash h;
        for (int i = -200; i <= 200; ++i) {
            const double x = i * 0.0731;
            h.f64(math::det::sin(x)).f64(math::det::cos(x)).f64(math::det::atan(x)).f64(math::det::exp(x * 0.1)).f64(math::det::cbrt(x));
            if (x > 0) h.f64(math::det::log(x)).f64(math::det::pow(x, 1.7));
        }
        std::println("    det {}", h.hex());
        expect(eq(h.hex(), std::string("84bfa6c4324ae0ed")));  // GCC, LLVM, wasm: the same bits
        expect(math::det::sqrt(2.0) == std::sqrt(2.0)) << "sqrt is the IEEE operation";
        expect(std::abs(math::det::sin(0.5) - 0.479425538604203) < 1e-15 && std::abs(math::det::exp(1.0) - 2.718281828459045) < 1e-15) << "sin, exp";
        expect(math::det::mix(1.0, 3.0, 1.0) == 3.0) << "mix at 1 is its end exactly";
    };

    "gradient noise: zero on the lattice, smooth between, its slope exact, its range about ±1"_test = [] {
        using mlibs::math::gradient_noise;
        for (const auto [x, y] : std::array<std::array<double, 2>, 4>{{{0, 0}, {3, -7}, {-12, 5}, {1000, 1000}}})
            expect(gradient_noise(x, y, 7).value == 0) << "zero at a lattice point";
        double lowest = 0, highest = 0;
        for (int row = 0; row < 64; ++row)
            for (int column = 0; column < 64; ++column) {
                const double x = column * 0.173 - 5, y = row * 0.211 + 2;
                const auto sample = gradient_noise(x, y, 42);
                lowest = std::min(lowest, sample.value), highest = std::max(highest, sample.value);
                constexpr double step = 1e-6;
                const double slope_x = (gradient_noise(x + step, y, 42).value - gradient_noise(x - step, y, 42).value) / (2 * step);
                const double slope_y = (gradient_noise(x, y + step, 42).value - gradient_noise(x, y - step, 42).value) / (2 * step);
                expect(std::abs(slope_x - sample.dx) < 1e-6 && std::abs(slope_y - sample.dy) < 1e-6) << "the slope is the derivative";
            }
        expect(lowest > -1.1 && highest < 1.1 && highest - lowest > 1) << std::format("range {} to {}", lowest, highest);
        expect(gradient_noise(.5, .5, 1).value != gradient_noise(.5, .5, 2).value) << "another seed, another field";
    };

    "curl noise neither gathers nor spreads: its divergence is zero"_test = [] {
        for (const auto [x, y] : std::array<std::array<double, 2>, 3>{{{.3, .7}, {-4.2, 9.9}, {17.5, -3.25}}}) {
            constexpr double step = 1e-5;
            const double spread = (mlibs::math::curl_noise(x + step, y, 9)[0] - mlibs::math::curl_noise(x - step, y, 9)[0]) / (2 * step) +
                (mlibs::math::curl_noise(x, y + step, 9)[1] - mlibs::math::curl_noise(x, y - step, 9)[1]) / (2 * step);
            expect(std::abs(spread) < 1e-5) << std::format("divergence {} at ({}, {})", spread, x, y);
        }
    };

    "noise is the same bits on every platform"_test = [] {
        // Pinned on x86-64 Linux; every CI platform must reproduce them. Re-pinned when the
        // lattice hash became 32-bit (noise_key, so shaders compute the same lattice).
        expect(mlibs::math::noise_key(-3, 7, 2026) == mlibs::math::noise_key(-3, 7, 2026) && mlibs::math::noise_key(0, 0, 0) == 0xa0117be9u) << std::format("{:#010x}", mlibs::math::noise_key(0, 0, 0));
        expect(mlibs::math::gradient_noise(.37, 1.91, 2026).value == -0x1.d59320dd4e38p-2) << std::format("{:a}", mlibs::math::gradient_noise(.37, 1.91, 2026).value);
        expect(mlibs::math::curl_noise(-8.125, 3.5, 11)[0] == -0x1.caba83bcb592bp-1) << std::format("{:a}", mlibs::math::curl_noise(-8.125, 3.5, 11)[0]);
    };

    "a vector in the plane: components as written, arithmetic by component, constant expressions"_test = [] {
        constexpr math::Vec2 one{3, 4}, other{-1, 2};
        static_assert(one + other == math::Vec2{2, 6} && one - other == math::Vec2{4, 2} && one * 2.0f == math::Vec2{6, 8} && -one == math::Vec2{-3, -4});
        static_assert(math::dot(one, other) == 5.0f && math::cross(one, other) == 10.0f);
        static_assert(sizeof(math::Vec2) == 2 * sizeof(float) && std::is_trivially_copyable_v<math::Vec2>);
        expect(math::Vec2{} == math::Vec2{0, 0});
    };
}};
