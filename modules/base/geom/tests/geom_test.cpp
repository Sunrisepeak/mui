import std;
import mlibs.geom;
import mcpplibs.mtest;

using namespace mcpplibs::mtest;
namespace geom = mlibs::geom;

static_assert(geom::snap(0.5f, 1) == 1 && geom::snap(-0.51f, 1) == -1);
static_assert(geom::Rect{0, 0, 10, 10}.intersects(geom::Rect{5, 5, 1, 1}));

UTest cases{
    "geom", [] {
        "a colour as #rrggbb, its alpha where it says something"_test = [] {
            const geom::Color half = geom::Color::rgba8(0x12, 0xab, 0xff, 0x80);
            expect(geom::hex_text(geom::Color::hex(0x12abff)) == "#12abff" &&
                   geom::hex_text(half) == "#12abff80");
            expect(geom::hex_text(half, geom::HexAlpha::never) == "#12abff" &&
                   geom::hex_text(geom::Color::white(), geom::HexAlpha::always) == "#ffffffff");
            expect(geom::hex_text({2.0f, -1.0f, 0.5f, 1.0f}) == "#ff0080");
        };

        "a CSS colour by its name, any case"_test = [] {
            expect(geom::css_color("rebeccapurple") == std::uint32_t{0x663399} &&
                   geom::css_color("LightGoldenRodYellow") == std::uint32_t{0xfafad2});
            expect(geom::css_color("aliceblue") == std::uint32_t{0xf0f8ff} &&
                   geom::css_color("yellowgreen") == std::uint32_t{0x9acd32});
            expect(!geom::css_color("transparent") && !geom::css_color("aliceblu") &&
                   !geom::css_color("") && !geom::css_color("lightgoldenrodyellowx"));
        };

        "rounding is half up, negatives included"_test = [] {
            expect(eq(geom::snap(0.49f, 1), 0));
            expect(eq(geom::snap(-0.5f, 1), 0));
            expect(eq(geom::snap(10.25f, 2), 21));
            expect(eq(geom::snap(1.0f / 3.0f, 3), 1));
        };

        "rectangles that share an edge share it at every scale"_test = [] {
            for (float scale : {1.0f, 1.25f, 1.5f, 1.75f, 2.0f, 2.5f, 3.0f}) {
                float x = 0;
                geom::PixelRect prev{};
                for (int i = 0; i < 200; ++i) {
                    float w = 7.3f + static_cast<float>(i % 7) * 0.37f;
                    auto r = geom::snap(geom::Rect{x, 0, w, 10}, scale);
                    if (i > 0)
                        expect(eq(r.x, prev.x + prev.width));
                    prev = r;
                    x += w;
                }
            }
        };

        "rectangles"_test = [] {
            geom::Rect a{0, 0, 10, 10}, b{5, 5, 10, 10};
            expect(a.intersection(b) == geom::Rect{5, 5, 5, 5});
            expect(a.united(b) == geom::Rect{0, 0, 15, 15});
            expect(a.contains(geom::Point{0, 0}) && !a.contains(geom::Point{10, 5}));
            expect(a.contains(geom::Rect{1, 1, 9, 9}));
            expect(!a.intersects(geom::Rect{10, 0, 5, 5})) << "touching is not intersecting";
            expect(a.inset(geom::Insets::all(2)) == geom::Rect{2, 2, 6, 6});
            expect(a.inset(geom::Insets::all(2)).outset(geom::Insets::all(2)) == a);
        };

        "radii fit their box"_test = [] {
            auto r = geom::CornerRadii::all(50).fitted({10, 20});
            expect(r == geom::CornerRadii::all(5));
            expect(geom::CornerRadii::all(3).fitted({100, 100}) == geom::CornerRadii::all(3));
        };

        "colours"_test = [] {
            auto c = geom::Color::parse("#ff800080");
            auto p = c->premultiplied8();
            expect(eq(int(p[0]), 128));
            expect(eq(int(p[1]), 64));
            expect(eq(int(p[3]), 128));
            expect(geom::Color::parse("#fff") == geom::Color::white());
            expect(!geom::Color::parse("#ffff0").has_value());
        };

        "affine transforms"_test = [] {
            auto m = geom::Affine::translate(10, 5) * geom::Affine::scale(2, 3);
            expect(m.apply({1, 1}) == geom::Point{12, 8});
            auto back = m.inverse()->apply({12, 8});
            expect(near(back.x, 1, 1e-6));
            expect(near(back.y, 1, 1e-6));
            expect(!geom::Affine::scale(0, 1).inverse().has_value());
            expect(near(geom::Affine::scale(3, 2).max_scale(), 3, 1e-5));
            expect(geom::Affine::translate(1, 1).map({0, 0, 2, 2}) == geom::Rect{1, 1, 2, 2});
        };

        "a closed contour's exact area and centroid, whatever its orientation"_test = [] {
            struct Cubic {
                mlibs::geom::Point start, control1, control2, end;
            };
            const auto line = [](mlibs::geom::Point from, mlibs::geom::Point to) {
                return Cubic{from,
                             {from.x + (to.x - from.x) / 3, from.y + (to.y - from.y) / 3},
                             {from.x + 2 * (to.x - from.x) / 3, from.y + 2 * (to.y - from.y) / 3},
                             to};
            };
            // A 4 × 2 rectangle at (10, 20), counter-clockwise in a y-up sense.
            const std::array rectangle{line({10, 20}, {14, 20}), line({14, 20}, {14, 22}),
                                       line({14, 22}, {10, 22}), line({10, 22}, {10, 20})};
            const auto measured = mlibs::geom::measure(std::span<const Cubic>(rectangle));
            expect(std::abs(measured.area - 8) < 1e-12 &&
                   std::abs(measured.centroid_x - 12) < 1e-12 &&
                   std::abs(measured.centroid_y - 21) < 1e-12)
                << std::format("area {} at ({}, {})", measured.area, measured.centroid_x,
                               measured.centroid_y);
            std::array reversed{line({10, 20}, {10, 22}), line({10, 22}, {14, 22}),
                                line({14, 22}, {14, 20}), line({14, 20}, {10, 20})};
            const auto backwards = mlibs::geom::measure(std::span<const Cubic>(reversed));
            expect(std::abs(backwards.area + 8) < 1e-12 &&
                   std::abs(backwards.centroid_x - 12) < 1e-12)
                << "reversed: the same centre, the opposite sign";
            expect(std::abs(mlibs::geom::normalized_signed_area(std::span<const Cubic>(rectangle)) -
                            8.0 / 16) < 1e-12)
                << "area over the larger side squared";
            // A circle of radius 3 about (5, -2) from four cubics: π·9 within the approximation's
            // 1e-3.
            constexpr float k = 3 * 0.5522847498f;
            const std::array circle{Cubic{{8, -2}, {8, -2 + k}, {5 + k, 1}, {5, 1}},
                                    Cubic{{5, 1}, {5 - k, 1}, {2, -2 + k}, {2, -2}},
                                    Cubic{{2, -2}, {2, -2 - k}, {5 - k, -5}, {5, -5}},
                                    Cubic{{5, -5}, {5 + k, -5}, {8, -2 - k}, {8, -2}}};
            const auto round = mlibs::geom::measure(std::span<const Cubic>(circle));
            expect(std::abs(round.area - std::numbers::pi * 9) < 1e-2 &&
                   std::abs(round.centroid_x - 5) < 1e-6 && std::abs(round.centroid_y + 2) < 1e-6)
                << std::format("circle area {} at ({}, {})", round.area, round.centroid_x,
                               round.centroid_y);
        };
        "an arc-length table: lengths summed in order, the parameter at a length, in the plane and in space"_test =
            [] {
                struct Flat {
                    double x, y;
                };
                struct Deep {
                    double x, y, z;
                };
                // A quarter circle of radius 1 by its angle: the length π/2, the parameter
                // proportional to the length.
                const auto quarter = geom::ArcTable::measure(256, [](double t) {
                    return Flat{std::cos(t * 1.5707963267948966), std::sin(t * 1.5707963267948966)};
                });
                expect(quarter.steps() == 256u && quarter.lengths().front() == 0.0 &&
                       quarter.valid());
                expect(std::abs(quarter.length() - 1.5707963267948966) < 1e-5);
                for (const double share : {0.1, 0.5, 0.9})
                    expect(std::abs(quarter.parameter(share * quarter.length()) - share) < 1e-9);
                expect(quarter.parameter(-1) == 0.0 && quarter.parameter(10) == 1.0);
                // In space: a line whose parameter runs fast then slow; by length it is even.
                const auto line = geom::ArcTable::measure(64, [](double t) {
                    return Deep{t * t * 3, 0, -t * t * 4};
                });
                expect(std::abs(line.length() - 5.0) < 1e-12);
                expect(std::abs(line.parameter(1.25) - 0.5) < 2e-3);
                expect(!geom::ArcTable::of({0, 2, 1}).has_value() &&
                       !geom::ArcTable::of({1, 2}).has_value() &&
                       geom::ArcTable::of({0, 1, 1, 3}).has_value());
                expect(geom::ArcTable{}.parameter(3) == 0.0 && geom::ArcTable{}.length() == 0.0);
            };
        "adaptive sampling: every chord within the tolerance of the curve, points where it bends, breaks at poles and gaps, the same points twice"_test =
            [] {
                const auto wave = [](double x) { return 40 * std::sin(x) + 3 * std::sin(9 * x); };
                const auto sampled = geom::sample_function(0, 12, wave, {.tolerance = 0.25});
                expect(sampled.within && sampled.breaks == 0u &&
                       eq(sampled.pieces.size(), std::size_t{1}));
                // The curve between each two points, at 128 places, against their chord.
                double worst = 0;
                for (std::size_t index = 1; index < sampled.points.size(); ++index) {
                    const auto& from = sampled.points[index - 1];
                    const auto& to = sampled.points[index];
                    for (int step = 1; step < 128; ++step) {
                        const double x =
                            from.parameter + (to.parameter - from.parameter) * step / 128;
                        const double across = to.x - from.x, up = to.y - from.y;
                        worst = std::max(worst,
                                         std::abs((x - from.x) * up - (wave(x) - from.y) * across) /
                                             std::hypot(across, up));
                    }
                }
                // Even steps as fine as the finest chord it needed would take this many points.
                double finest = 12;
                for (std::size_t index = 1; index < sampled.points.size(); ++index)
                    finest = std::min(finest, sampled.points[index].parameter -
                                                  sampled.points[index - 1].parameter);
                std::println("    adaptive: {} points, at most {:.4f} from the curve (probes said "
                             "{:.4f}); even steps that fine: {}",
                             sampled.points.size(), worst, sampled.worst,
                             static_cast<int>(12 / finest));
                expect(worst <= 0.25 + 1e-9) << worst;
                expect(sampled.points.size() < static_cast<std::size_t>(12 / finest) / 2)
                    << "fewer points than even steps";
                expect(sampled.points.front().parameter == 0 &&
                       sampled.points.back().parameter == 12);
                // A pole: tan's graph is pieces, each its own; a gap (√x below 0): it begins where
                // it is defined.
                const auto tangent = geom::sample_function(-4, 4, [](double x) {
                    return std::abs(std::tan(x)) > 50 ? std::nan("") : std::tan(x);
                });
                expect(eq(tangent.pieces.size(), std::size_t{3}) &&
                       eq(tangent.breaks, std::size_t{2}));
                const auto root =
                    geom::sample_function(-2, 4, [](double x) { return std::sqrt(x); });
                expect(eq(root.pieces.size(), std::size_t{1}) &&
                       root.points.front().parameter >= 0 && root.points.front().parameter < 1e-6);
                // A jump (a step function) breaks there.
                const auto step =
                    geom::sample_function(-1, 1, [](double x) { return x < 0.3 ? 0.0 : 5.0; });
                expect(eq(step.pieces.size(), std::size_t{2}));
                // The same points, the same bits; a budget too small says so.
                const auto again = geom::sample_function(0, 12, wave, {.tolerance = 0.25});
                expect(again.points.size() == sampled.points.size() &&
                       std::ranges::equal(again.points, sampled.points,
                                          [](const auto& one, const auto& other) {
                                              return one.x == other.x && one.y == other.y &&
                                                     one.parameter == other.parameter;
                                          }));
                expect(!geom::sample_function(0, 12, wave, {.tolerance = 0.25, .most_points = 20})
                            .within);
                // In space of a parameter: a circle stays within its tolerance of the circle.
                struct Flat {
                    double x, y;
                };
                const auto circle =
                    geom::sample_curve(0, 6.283185307179586,
                                       [](double t) {
                                           return Flat{100 * std::cos(t), 100 * std::sin(t)};
                                       },
                                       {.tolerance = 0.1});
                double sagitta = 0;
                for (std::size_t index = 1; index < circle.points.size(); ++index) {
                    const auto& from = circle.points[index - 1];
                    const auto& to = circle.points[index];
                    sagitta = std::max(sagitta,
                                       100 - std::hypot((from.x + to.x) / 2, (from.y + to.y) / 2));
                }
                expect(sagitta <= 0.1 + 1e-9 && circle.points.size() < 200u)
                    << sagitta << " with " << circle.points.size();
            };
    }};
