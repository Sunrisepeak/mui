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
                                       digest(*pinned) == 0xb293401318a37809ull)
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
