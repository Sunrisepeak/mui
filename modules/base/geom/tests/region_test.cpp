// A region of the plane by its exact edges (`:region`): areas, centroids and lengths against their closed forms (to
// 10⁻¹² of them), what `check` refuses and why, a path to a region and back, and the edges as curves.
import std;
import mlibs.geom;
import mlibs.math;
import mcpplibs.mtest;

using namespace mcpplibs::mtest;
namespace geom = mlibs::geom;
using geom::Contour, geom::Edge, geom::Region, mlibs::math::Vec2d;

namespace {

constexpr double pi = std::numbers::pi;

bool close_to(double value, double wanted, double share = 1e-12) { return std::abs(value - wanted) <= share * std::max(1.0, std::abs(wanted)); }
bool close_to(Vec2d value, Vec2d wanted, double share = 1e-12) { return close_to(value.x, wanted.x, share) && close_to(value.y, wanted.y, share); }

Edge line(Vec2d to, std::uint32_t part = 0) { return {.kind = Edge::Kind::line, .to = to, .part = part}; }
Edge arc(Vec2d to, Vec2d middle, bool clockwise = false, std::uint32_t part = 0) { return {.kind = Edge::Kind::arc, .to = to, .first = middle, .clockwise = clockwise, .part = part}; }
Region one(Contour contour) { return {{std::move(contour)}, {"edge"}}; }

double length_of(const Region& region) {
    double sum = 0;
    for (const Contour& contour : region.contours)
        for (std::size_t edge = 0; edge < contour.edges.size(); ++edge) sum += geom::length(contour, edge);
    return sum;
}
// A rectangle with its corners rounded, counter-clockwise, about `middle`.
Region rounded(Vec2d middle, double wide, double tall, double radius) {
    const double x = wide / 2, y = tall / 2, r = radius;
    const auto at = [&](double across, double up) { return middle + Vec2d{across, up}; };
    return one({at(-x + r, -y),
                {line(at(x - r, -y)), arc(at(x, -y + r), at(x - r, -y + r)), line(at(x, y - r)), arc(at(x - r, y), at(x - r, y - r)), line(at(-x + r, y)), arc(at(-x, y - r), at(-x + r, y - r)),
                 line(at(-x, -y + r)), arc(at(-x + r, -y), at(-x + r, -y + r))}});
}

}  // namespace

static UTest cases{"mlibs.geom region", [] {

    "areas, centroids and lengths of lines and arcs are the closed forms', anywhere on the plane"_test = [] {
        const Region plate = geom::rectangle({0, 0}, {120, 80});
        expect(geom::check(plate).has_value());
        expect(close_to(geom::area(plate), 9600) && close_to(geom::centroid(plate), {60, 40}) && close_to(length_of(plate), 400));
        for (const Vec2d at : {Vec2d{30, 20}, Vec2d{-4000.125, 1234.5}}) {
            const Region round = geom::disc(at, 4);
            expect(geom::check(round).has_value());
            expect(close_to(geom::area(round), 16 * pi)) << geom::area(round);
            expect(close_to(geom::centroid(round), at));
            expect(close_to(length_of(round), 8 * pi)) << length_of(round);
            expect(geom::radius(round.contours[0], 0) && close_to(*geom::radius(round.contours[0], 0), 4));
        }
        // Half a disc, drawn either way round: an arc and the line across.
        for (const bool clockwise : {false, true}) {
            const double up = clockwise ? -1 : 1;
            const Region half = one({{7, 3}, {arc({1, 3}, {4, 3}, clockwise), line({7, 3})}});
            expect(geom::check(half).has_value());
            expect(close_to(geom::area(half), pi * 9 / 2)) << geom::area(half);
            expect(close_to(geom::centroid(half), {4, 3 + up * 4 * 3 / (3 * pi)})) << geom::centroid(half).y;
            expect(close_to(length_of(half), 3 * pi + 6));
        }
        const Region bracket = rounded({1000, -2000}, 40, 20, 5);
        expect(close_to(geom::area(bracket), 800 - (4 - pi) * 25)) << geom::area(bracket);
        expect(close_to(geom::centroid(bracket), {1000, -2000}));
        expect(close_to(length_of(bracket), 2 * (30 + 10) + 2 * pi * 5));
    };

    "a contour within another is a hole in it, whichever way it is drawn, and one within a hole is matter again"_test = [] {
        Region plate = geom::rectangle({0, 0}, {120, 80});
        const Region hole = geom::disc({30, 20}, 4, "hole");
        for (const bool clockwise : {false, true}) {
            Region drawn = plate;
            drawn.parts.push_back("hole");
            Contour contour = hole.contours[0];
            contour.edges[0].part = 4, contour.edges[0].clockwise = clockwise;
            drawn.contours.push_back(contour);
            expect(close_to(geom::area(drawn), 9600 - 16 * pi)) << geom::area(drawn);
            expect(close_to(geom::centroid(drawn), {(9600 * 60 - 16 * pi * 30) / (9600 - 16 * pi), (9600 * 40 - 16 * pi * 20) / (9600 - 16 * pi)}));
            expect(!geom::holds(drawn, {30, 20}) && geom::holds(drawn, {30, 26}) && !geom::holds(drawn, {130, 20}));
            // An island in the hole.
            drawn.contours.push_back({{31, 20}, {arc({31, 20}, {30, 20}, false, 4)}});
            expect(close_to(geom::area(drawn), 9600 - 16 * pi + pi)) << geom::area(drawn);
            expect(geom::holds(drawn, {30, 20}));
        }
    };

    "Béziers: area and centroid by their polynomials, length to the closed form"_test = [] {
        const Region bow = one({{0, 0}, {{.kind = Edge::Kind::quadratic, .to = {2, 0}, .first = {1, 2}}, line({0, 0})}});
        expect(geom::check(bow).has_value());
        expect(close_to(geom::area(bow), 4.0 / 3)) << geom::area(bow);
        expect(close_to(geom::centroid(bow), {1, 0.4})) << geom::centroid(bow).y;
        expect(close_to(length_of(bow), (2 * std::sqrt(5.0) + std::asinh(2.0)) / 2 + 2)) << length_of(bow);
        const Region hump = one({{0, 0}, {{.kind = Edge::Kind::cubic, .to = {1, 0}, .first = {0, 1}, .second = {1, 1}}, line({0, 0})}});
        expect(close_to(geom::area(hump), 0.6)) << geom::area(hump);
        expect(close_to(geom::centroid(hump), {0.5, 9.0 / 28})) << geom::centroid(hump).y;
        expect(geom::holds(hump, {0.5, 0.7}) && !geom::holds(hump, {0.5, 0.76}) && !geom::holds(hump, {0.02, 0.7}));
    };

    "check says what is wrong, where, and what to do"_test = [] {
        const Region plate = geom::rectangle({0, 0}, {2, 1});
        const auto says = [](const Region& region, std::string_view words) {
            const auto checked = geom::check(region);
            return !checked && checked.error().contains(words);
        };
        Region broken = plate;
        broken.contours[0].edges[1].to.x = std::numeric_limits<double>::quiet_NaN();
        expect(says(broken, "contour 0, edge 1: a number that is not finite"));
        broken = plate;
        broken.contours[0].edges.pop_back();
        expect(says(broken, "does not end where the contour began"));
        broken = plate;
        broken.contours[0].edges[0].to = broken.contours[0].from;
        expect(says(broken, "an edge of no length"));
        broken = plate;
        broken.contours[0].edges[2].part = 9;
        expect(says(broken, "not one of the region's"));
        broken = plate;
        broken.parts[1] = "";
        expect(says(broken, "part 1 has no name"));
        broken = plate;
        broken.parts[1] = "top";
        expect(says(broken, "the faces of a plate"));
        expect(says(one({{2, 0}, {arc({0, 3}, {0, 0}), line({2, 0})}}), "not as far from its middle"));
        expect(says({{{{0, 0}, {}}}, {}}, "has no edges"));
        expect(geom::check(Region{}).has_value());
    };

    "a path is a region, and the region a path again"_test = [] {
        geom::PathData path = *geom::parse_path_data("M0 0 H10 V5 H0 Z M2 1 V4 H8 V1 Z");
        const Region drawn = geom::region_of(path.view());
        expect(geom::check(drawn).has_value());
        expect(eq(drawn.contours.size(), std::size_t{2}) && eq(drawn.parts.size(), std::size_t{8}) && drawn.parts[0] == "edge-1" && drawn.parts[7] == "edge-8");
        expect(close_to(geom::area(drawn), 50 - 18));
        const Region again = geom::region_of(geom::path_of(drawn).view());
        expect(again == drawn) << "lines come back as they were";
        // Two the same way round: under nonzero the inner one adds nothing, under even-odd it is a hole.
        const geom::PathData both = *geom::parse_path_data("M0 0 H10 V5 H0 Z M2 1 H8 V4 H2 Z");
        expect(close_to(geom::area(geom::region_of(both.view())), 50) && close_to(geom::area(geom::region_of(both.view(), geom::FillRule::even_odd)), 32));
        expect(eq(geom::region_of(both.view()).parts.size(), std::size_t{4}));
        // Curves keep their kind; a circle comes back as its four cubics, within a path's floats of it.
        const geom::PathData curves = *geom::parse_path_data("M0 0 Q1 2 2 0 C2 -1 0 -1 0 0");
        const Region bent = geom::region_of(curves.view());
        expect(eq(bent.contours[0].edges.size(), std::size_t{2}) && bent.contours[0].edges[0].kind == Edge::Kind::quadratic && bent.contours[0].edges[1].kind == Edge::Kind::cubic);
        const Region round = geom::region_of(geom::path_of(geom::disc({3, 4}, 2)).view());
        expect(eq(round.contours[0].edges.size(), std::size_t{4}) && close_to(geom::area(round), 4 * pi, 3e-4)) << geom::area(round);
        expect(geom::region_of({}).contours.empty());
    };

    "edges as curves: places, ways, pieces and the shortest way between two"_test = [] {
        const Vec2d from{3, 0};
        const Edge quarter = arc({0, 3}, {0, 0});
        expect(close_to(geom::point_at(from, quarter, 0.5), {3 / std::sqrt(2.0), 3 / std::sqrt(2.0)}) && geom::point_at(from, quarter, 1) == quarter.to);
        const Edge piece = geom::piece_of(from, quarter, 2.0 / 3, 1.0 / 3);
        expect(piece.clockwise && close_to(piece.to, {3 * std::cos(pi / 6), 1.5}));
        const Edge bend{.kind = Edge::Kind::cubic, .to = {4, 0}, .first = {1, 3}, .second = {3, -3}};
        const Vec2d start = geom::point_at({0, 0}, bend, 0.25);
        const Edge part = geom::piece_of({0, 0}, bend, 0.25, 0.75);
        for (const double t : {0.0, 0.3, 1.0}) expect(close_to(geom::point_at(start, part, t), geom::point_at({0, 0}, bend, 0.25 + 0.5 * t)));
        // A circle and a line past it, then two circles.
        const Edge round = arc({1, 0}, {0, 0});
        const geom::Between past = geom::distance_between({1, 0}, round, {-5, 3}, line({5, 3}));
        expect(close_to(past.length, 2) && close_to(past.one, {0, 1}, 1e-9) && close_to(past.other, {0, 3}, 1e-9)) << past.length;
        const geom::Between apart = geom::distance_between({1, 0}, round, {12, 0}, arc({12, 0}, {10, 0}));
        expect(close_to(apart.length, 7)) << apart.length;
        expect(geom::distance_between({0, 0}, line({2, 2}), {0, 2}, line({2, 0})).length == 0);
        const auto tangent = geom::meetings({1, 0}, round, {-5, 1}, line({5, 1}), 1e-9);
        expect(eq(tangent.size(), std::size_t{1}) && close_to(tangent[0].at, {0, 1}, 1e-9));
        const auto crossing = geom::meetings({0, 0}, {.kind = Edge::Kind::quadratic, .to = {2, 0}, .first = {1, 2}}, {0, 0.75}, line({2, 0.75}), 1e-9);
        expect(eq(crossing.size(), std::size_t{2}) && close_to(crossing[0].at.y, 0.75, 1e-9) && close_to(std::abs(crossing[0].at.x - 1), 0.5, 1e-9));
    };
}};
