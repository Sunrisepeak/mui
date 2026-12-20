// mlibs.geom.outline (step 1): the four ways of combining under both rules, every point traced to
// its source, the same bytes twice.
import std;
import mlibs.geom;
import mlibs.geom.outline;
import mlibs.hash;
import mcpplibs.mtest;

using namespace mcpplibs::mtest;
namespace geom = mlibs::geom;

namespace {

geom::PathData rectangle(float left, float top, float width, float height) {
    geom::PathData out;
    out.verbs = {geom::PathVerb::move, geom::PathVerb::line, geom::PathVerb::line,
                 geom::PathVerb::line, geom::PathVerb::close};
    out.points = {{left, top},
                  {left + width, top},
                  {left + width, top + height},
                  {left, top + height}};
    return out;
}

// A circle of four cubics (the usual 0.5523 handles).
geom::PathData circle(float cx, float cy, float radius) {
    constexpr float k = 0.5522847498f;
    const float r = radius, h = radius * k;
    geom::PathData out;
    out.verbs = {geom::PathVerb::move,  geom::PathVerb::cubic, geom::PathVerb::cubic,
                 geom::PathVerb::cubic, geom::PathVerb::cubic, geom::PathVerb::close};
    out.points = {{cx + r, cy},     {cx + r, cy + h}, {cx + h, cy + r}, {cx, cy + r},
                  {cx - h, cy + r}, {cx - r, cy + h}, {cx - r, cy},     {cx - r, cy - h},
                  {cx - h, cy - r}, {cx, cy - r},     {cx + h, cy - r}, {cx + r, cy - h},
                  {cx + r, cy}};
    return out;
}

double area(const geom::Combined& combined) {
    return geom::enclosed_area(combined.path.view());
}

std::uint64_t digest(const geom::Combined& combined) {
    mlibs::hash::Fnv1a hash;
    for (const auto verb : combined.path.verbs)
        hash.byte(static_cast<std::uint8_t>(verb));
    for (const auto& point : combined.path.points)
        hash.f32(point.x).f32(point.y);
    for (const auto& origin : combined.origins) {
        hash.byte(static_cast<std::uint8_t>(origin.source)).u64(origin.verb).f64(origin.t);
        for (const auto end : origin.ends)
            hash.u64(end);
    }
    return hash.value();
}

}  // namespace

UTest outline_four_ways{"two squares, the four ways: areas exact on the grid", [] {
                            const auto one = rectangle(0, 0, 2, 2), other = rectangle(1, 1, 2, 2);
                            const std::pair<geom::Combine2D, double> cases[] =
                                {{geom::Combine2D::unite, 7},
                                 {geom::Combine2D::subtract, 3},
                                 {geom::Combine2D::intersect, 1},
                                 {geom::Combine2D::exclude, 6}};
                            for (const auto& [how, expected] : cases) {
                                const auto result = geom::combine(one.view(), other.view(), how);
                                expect(result.has_value()) << (result ? "" : result.error());
                                if (!result)
                                    continue;
                                expect(area(*result) == expected)
                                    << std::format("area {} (expected {})", area(*result),
                                                   expected);
                                expect(result->origins.size() == result->path.points.size())
                                    << "one origin a point";
                            }
                        }};

UTest
    outline_curves{"a circle and a square: areas within the flattening, every point traced", [] {
                       const auto disc = circle(0, 0, 10), square = rectangle(0, 0, 20, 20);
                       const double pi = 3.14159265358979323846;
                       const double disc_area = geom::enclosed_area(disc.view());
                       // Chords inside the curve: the area lost is at most the perimeter times the
                       // flattening's tolerance.
                       const double bound = 2 * pi * 10 * (1.0 / 64);
                       expect(std::abs(disc_area - pi * 100) < bound)
                           << std::format("the disc flattened: {} (pi r^2 {}, within {})",
                                          disc_area, pi * 100, bound);
                       const auto common =
                           geom::combine(disc.view(), square.view(), geom::Combine2D::intersect);
                       expect(common && std::abs(area(*common) - disc_area / 4) < 0.01)
                           << "a quarter of the disc";
                       const auto united =
                           geom::combine(disc.view(), square.view(), geom::Combine2D::unite);
                       expect(united && std::abs(area(*united) - (400 + disc_area * 3 / 4)) < 0.01)
                           << "the square and three quarters of the disc";
                       // A square whose edges cross the arc away from the curves' ends: two
                       // crossings.
                       const auto offset = rectangle(5, 5, 20, 20);
                       const auto crossed =
                           geom::combine(disc.view(), offset.view(), geom::Combine2D::intersect);
                       expect(crossed.has_value());
                       if (!crossed)
                           return;
                       const auto& traced_result = *crossed;
                       std::size_t crossings = 0, traced = 0;
                       for (std::size_t at = 0; at < traced_result.origins.size(); ++at) {
                           const auto& origin = traced_result.origins[at];
                           const auto& point = traced_result.path.points[at];
                           if (origin.source == geom::Origin::Source::crossing) {
                               ++crossings;
                               bool ends_known = true;
                               for (const auto end : origin.ends)
                                   ends_known = ends_known && end < traced_result.ends.size();
                               expect(ends_known) << "a crossing's segments are flattened points "
                                                     "of the two outlines";
                               continue;
                           }
                           const auto& source =
                               origin.source == geom::Origin::Source::first ? disc : offset;
                           expect(origin.verb < source.verbs.size() && origin.t >= 0 &&
                                  origin.t <= 1)
                               << "a verb of its outline and a parameter";
                           if (origin.source == geom::Origin::Source::first &&
                               source.verbs[origin.verb] == geom::PathVerb::cubic) {
                               // The point is the cubic at its parameter, to the grid.
                               std::size_t first_point = 0;
                               for (std::size_t verb = 0; verb < origin.verb; ++verb)
                                   first_point += source.verbs[verb] == geom::PathVerb::cubic   ? 3
                                                  : source.verbs[verb] == geom::PathVerb::close ? 0
                                                                                                : 1;
                               const double t = origin.t, u = 1 - t;
                               const auto& p = source.points;
                               const double x = u * u * u * p[first_point - 1].x +
                                                3 * u * u * t * p[first_point].x +
                                                3 * u * t * t * p[first_point + 1].x +
                                                t * t * t * p[first_point + 2].x;
                               const double y = u * u * u * p[first_point - 1].y +
                                                3 * u * u * t * p[first_point].y +
                                                3 * u * t * t * p[first_point + 1].y +
                                                t * t * t * p[first_point + 2].y;
                               expect(std::abs(x - point.x) < 1e-3 && std::abs(y - point.y) < 1e-3)
                                   << "it is the curve at its parameter";
                               ++traced;
                           }
                       }
                       expect(crossings == 2 && traced > 4)
                           << std::format("two crossings, {} points traced to the arc", traced);
                   }};

UTest outline_rules{"one outline over itself: nonzero and even-odd differ", [] {
                        geom::PathData twice = rectangle(0, 0, 2, 2);
                        const auto second = rectangle(1, 0, 2, 2);
                        twice.verbs.insert(twice.verbs.end(), second.verbs.begin(),
                                           second.verbs.end());
                        twice.points.insert(twice.points.end(), second.points.begin(),
                                            second.points.end());
                        const geom::PathData nothing;
                        const auto nonzero =
                            geom::combine(twice.view(), nothing.view(), geom::Combine2D::unite,
                                          geom::FillRule::nonzero);
                        const auto even_odd =
                            geom::combine(twice.view(), nothing.view(), geom::Combine2D::unite,
                                          geom::FillRule::even_odd);
                        expect(nonzero && area(*nonzero) == 6)
                            << "nonzero: the overlap counted once";
                        expect(even_odd && geom::enclosed_area(even_odd->path.view()) == 4)
                            << "even-odd: the overlap is a hole";
                        expect(geom::enclosed_area(twice.view(), geom::FillRule::even_odd) == 4 &&
                               geom::enclosed_area(twice.view()) == 6)
                            << "the areas";
                    }};

UTest outline_deterministic{"the same outlines give the same bytes; what is refused", [] {
                                const auto disc = circle(3.25f, -1.5f, 7.75f),
                                           other = circle(-2, 4, 6);
                                for (const auto how :
                                     {geom::Combine2D::unite, geom::Combine2D::subtract,
                                      geom::Combine2D::intersect, geom::Combine2D::exclude}) {
                                    const auto one = geom::combine(disc.view(), other.view(), how,
                                                                   geom::FillRule::even_odd);
                                    const auto again = geom::combine(disc.view(), other.view(), how,
                                                                     geom::FillRule::even_odd);
                                    expect(one && again && digest(*one) == digest(*again))
                                        << "twice the same";
                                }
                                const auto pinned = geom::combine(disc.view(), other.view(),
                                                                  geom::Combine2D::exclude);
                                expect(pinned.has_value());
                                // Pinned: the result on this build is the result on every build
                                // (the grid decides exactly).
                                expect(pinned && pinned->path.points.size() == 108 &&
                                       digest(*pinned) == 0xd6a5dfbbbc7fb909ull)
                                    << std::format("exclusive or of two discs pinned: {} points, "
                                                   "{:016x}",
                                                   pinned ? pinned->path.points.size() : 0,
                                                   pinned ? digest(*pinned) : 0);
                                geom::PathData broken;
                                broken.verbs = {geom::PathVerb::line};
                                broken.points = {{1, 1}};
                                expect(!geom::combine(broken.view(), disc.view(),
                                                      geom::Combine2D::unite))
                                    << "a path without its move";
                                const auto huge = rectangle(0, 0, 3e30f, 1);
                                const auto refused =
                                    geom::combine(huge.view(), disc.view(), geom::Combine2D::unite);
                                expect(!refused &&
                                       refused.error().find("too large") != std::string::npos)
                                    << "a coordinate the grid cannot hold";
                            }};

namespace {

std::uint64_t digest(const geom::Restored& restored) {
    mlibs::hash::Fnv1a hash;
    for (const auto verb : restored.path.verbs)
        hash.byte(static_cast<std::uint8_t>(verb));
    for (const auto& point : restored.path.points)
        hash.f32(point.x).f32(point.y);
    for (const auto& piece : restored.pieces)
        hash.byte(piece.traced ? 1 : 0)
            .byte(static_cast<std::uint8_t>(piece.source))
            .u64(piece.verb)
            .f64(piece.from)
            .f64(piece.to);
    return hash.value();
}

// The cubic `verb` of a path at t, and its start's index among the points.
std::pair<double, double> cubic_at(const geom::PathData& path, std::size_t verb, double t) {
    std::size_t first_point = 0;
    for (std::size_t at = 0; at < verb; ++at)
        first_point += path.verbs[at] == geom::PathVerb::cubic   ? 3
                       : path.verbs[at] == geom::PathVerb::close ? 0
                                                                 : 1;
    const double u = 1 - t;
    const auto& p = path.points;
    return {u * u * u * p[first_point - 1].x + 3 * u * u * t * p[first_point].x +
                3 * u * t * t * p[first_point + 1].x + t * t * t * p[first_point + 2].x,
            u * u * u * p[first_point - 1].y + 3 * u * u * t * p[first_point].y +
                3 * u * t * t * p[first_point + 1].y + t * t * t * p[first_point + 2].y};
}

}  // namespace

UTest
    outline_curves_back{"curves restored: each piece the original's part, crossings on both curves",
                        [] {
                            const auto disc = circle(0, 0, 10), square = rectangle(5, 5, 20, 20);
                            // Coarse flattening, then curves back: the area is the curves', not the
                            // chords'.
                            const geom::OutlineOptions coarse{.tolerance = 0.25f};
                            const auto chords = geom::combine(disc.view(), square.view(),
                                                              geom::Combine2D::intersect,
                                                              geom::FillRule::nonzero, coarse);
                            const auto curves =
                                geom::combine_curves(disc.view(), square.view(),
                                                     geom::Combine2D::intersect,
                                                     geom::FillRule::nonzero, coarse);
                            const auto fine =
                                geom::combine(disc.view(), square.view(),
                                              geom::Combine2D::intersect, geom::FillRule::nonzero,
                                              {.tolerance = 1.0f / 4096});
                            expect(chords && curves && fine);
                            if (!chords || !curves || !fine)
                                return;
                            const double reference = area(*fine);
                            const double chord_error = std::abs(area(*chords) - reference);
                            const double curve_error =
                                std::abs(geom::enclosed_area(curves->path.view(),
                                                             geom::FillRule::nonzero, 1.0f / 4096) -
                                         reference);
                            expect(chord_error > 0.05 && curve_error < 0.01) << std::
                                    format("the chords' area off by {}, the restored curves' by {}",
                                           chord_error, curve_error);
                            std::size_t cubics = 0, lines = 0;
                            for (const auto verb : curves->path.verbs) {
                                if (verb == geom::PathVerb::cubic)
                                    ++cubics;
                                if (verb == geom::PathVerb::line)
                                    ++lines;
                            }
                            expect(cubics == 1 && lines == 2 && curves->pieces.size() == 3)
                                << std::format("an arc and two edges ({} cubics, {} lines)", cubics,
                                               lines);
                            // Each piece is traced, and a cubic piece is the original's part: its
                            // middle is the original at the middle.
                            std::size_t point = 0;
                            for (std::size_t verb = 0, piece = 0; verb < curves->path.verbs.size();
                                 ++verb) {
                                const auto kind = curves->path.verbs[verb];
                                if (kind == geom::PathVerb::move) {
                                    ++point;
                                    continue;
                                }
                                if (kind == geom::PathVerb::close)
                                    continue;
                                const auto& traced = curves->pieces[piece++];
                                expect(traced.traced) << "every piece traced";
                                if (kind == geom::PathVerb::cubic) {
                                    const auto& p = curves->path.points;
                                    const geom::Point a = p[point - 1], b = p[point],
                                                      c = p[point + 1], d = p[point + 2];
                                    const double mx = (a.x + 3 * b.x + 3 * c.x + d.x) / 8,
                                                 my = (a.y + 3 * b.y + 3 * c.y + d.y) / 8;
                                    const auto [ox, oy] =
                                        cubic_at(traced.source == geom::Origin::Source::first
                                                     ? disc
                                                     : square,
                                                 traced.verb, (traced.from + traced.to) / 2);
                                    expect(traced.source == geom::Origin::Source::first &&
                                           std::abs(mx - ox) < 1e-3 && std::abs(my - oy) < 1e-3)
                                        << std::format("the arc's middle on the disc's cubic {} "
                                                       "({}, {} against {}, {})",
                                                       traced.verb, mx, my, ox, oy);
                                    // Its ends are the crossings: on the circle, within the grid.
                                    for (const auto& end : {a, d}) {
                                        const double radius = std::sqrt(double{end.x} * end.x +
                                                                        double{end.y} * end.y);
                                        expect(std::abs(radius - 10) < 2e-3)
                                            << std::format("an end on the circle ({})", radius);
                                    }
                                }
                                point += kind == geom::PathVerb::cubic ? 3 : 1;
                            }
                            const auto again =
                                geom::combine_curves(disc.view(), square.view(),
                                                     geom::Combine2D::intersect,
                                                     geom::FillRule::nonzero, coarse);
                            expect(again && digest(*again) == digest(*curves)) << "twice the same";
                        }};

UTest
    outline_curves_many{"two discs, the four ways: every piece traced, areas the curves'", [] {
                            const auto one = circle(3.25f, -1.5f, 7.75f), other = circle(-2, 4, 6);
                            const geom::OutlineOptions coarse{.tolerance = 0.25f};
                            for (const auto how :
                                 {geom::Combine2D::unite, geom::Combine2D::subtract,
                                  geom::Combine2D::intersect, geom::Combine2D::exclude}) {
                                const auto curves =
                                    geom::combine_curves(one.view(), other.view(), how,
                                                         geom::FillRule::nonzero, coarse);
                                const auto fine = geom::combine(one.view(), other.view(), how,
                                                                geom::FillRule::nonzero,
                                                                {.tolerance = 1.0f / 4096});
                                expect(curves && fine);
                                if (!curves || !fine)
                                    continue;
                                const bool all =
                                    std::ranges::all_of(curves->pieces, &geom::Piece::traced);
                                const double error = std::abs(
                                    geom::enclosed_area(curves->path.view(),
                                                        geom::FillRule::nonzero, 1.0f / 4096) -
                                    area(*fine));
                                std::println("  way {}: {} pieces, area off by {:.6f}",
                                             static_cast<int>(how), curves->pieces.size(), error);
                                expect(all && error < 1e-3) << std::
                                        format("way {}: {} pieces, all traced: {}, area off by {}",
                                               static_cast<int>(how), curves->pieces.size(), all,
                                               error);
                            }
                        }};

UTest
    outline_offsets{"offsets: the joins, the ends, inward and outward, every point traced", [] {
                        const auto square = rectangle(0, 0, 2, 2);
                        const double pi = 3.14159265358979323846;
                        // Round joins and ends are chords within the tolerance (1/64): an arc of
                        // length L loses less than L / 64.
                        const auto offset_area = [](const geom::PathData& path, double distance,
                                                    geom::Join join, geom::Ends ends) {
                            const auto result =
                                geom::offset(path.view(), distance, {.join = join, .ends = ends});
                            return result ? area(*result) : -1.0;
                        };
                        expect(offset_area(square, 1, geom::Join::miter, geom::Ends::closed) == 16)
                            << "mitred outward: a square of 4";
                        expect(offset_area(square, 1, geom::Join::bevel, geom::Ends::closed) == 14)
                            << "bevelled: its corners cut";
                        const double rounded =
                            offset_area(square, 1, geom::Join::round, geom::Ends::closed);
                        expect(std::abs(rounded - (4 + 8 + pi)) < 2 * pi / 64)
                            << std::format("rounded: 4 + 8 + pi ({})", rounded);
                        expect(offset_area(square, -0.5, geom::Join::miter, geom::Ends::closed) ==
                               1)
                            << "inward: a square of 1";
                        expect(offset_area(square, -1.5, geom::Join::miter, geom::Ends::closed) ==
                               0)
                            << "inward past its middle: nothing";
                        expect(offset_area(square, 0.5, geom::Join::miter, geom::Ends::joined) == 8)
                            << "a band along it: 9 less 1";
                        geom::PathData line;
                        line.verbs = {geom::PathVerb::move, geom::PathVerb::line};
                        line.points = {{0, 0}, {10, 0}};
                        expect(offset_area(line, 1, geom::Join::miter, geom::Ends::butt) == 20)
                            << "an open line cut square at its ends";
                        expect(offset_area(line, 1, geom::Join::miter, geom::Ends::square) == 24)
                            << "its ends extended";
                        const double round_ends =
                            offset_area(line, 1, geom::Join::miter, geom::Ends::round);
                        expect(std::abs(round_ends - (20 + pi)) < 2 * pi / 64)
                            << std::format("its ends rounded: 20 + pi ({})", round_ends);
                        // A disc grown: every point is the disc's, moved; the area is the bigger
                        // disc's.
                        const auto disc = circle(0, 0, 10);
                        const auto grown =
                            geom::offset(disc.view(), 2, {.join = geom::Join::round});
                        expect(grown.has_value());
                        if (!grown)
                            return;
                        expect(std::abs(area(*grown) - pi * 144) < 2 * pi * 12 / 64)
                            << std::format("a disc of 12 ({})", area(*grown));
                        bool traced = !grown->origins.empty();
                        for (const auto& origin : grown->origins)
                            traced = traced && origin.source == geom::Origin::Source::first &&
                                     origin.verb < disc.verbs.size();
                        expect(traced) << "every point moved from a point of the disc";
                        const auto again =
                            geom::offset(disc.view(), 2, {.join = geom::Join::round});
                        expect(again && digest(*again) == digest(*grown)) << "twice the same";
                        expect(
                            !geom::offset(disc.view(), std::numeric_limits<double>::infinity()) &&
                            !geom::offset(disc.view(), 1, {.miter_limit = 0.5}))
                            << "an infinite distance, a miter limit below 1";
                    }};
