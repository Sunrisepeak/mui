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

// How far two arcs of the same ends are from one another at most: a whole circle by its middle and radius; else at the
// middle of the arc, which lies on the chord's bisector (no sine or cosine, whose last places would be measured instead).
double arcs_apart(Vec2d from, const Edge& one, const Edge& other) {
    const auto radius = [&](const Edge& arc) { return std::hypot(from.x - arc.first.x, from.y - arc.first.y); };
    if (one.to == from) return std::hypot(one.first.x - other.first.x, one.first.y - other.first.y) + std::abs(radius(one) - radius(other));
    const Vec2d chord = one.to - from, middle = (from + one.to) * 0.5, aside = Vec2d{-chord.y, chord.x} * (1 / std::hypot(chord.x, chord.y));
    const Vec2d half = geom::point_at(from, one, 0.5) - middle;
    const double side = half.x * aside.x + half.y * aside.y > 0 ? 1 : -1;
    const auto apex = [&](const Edge& arc) { return (arc.first.x - middle.x) * aside.x + (arc.first.y - middle.y) * aside.y + side * radius(arc); };
    return std::abs(apex(one) - apex(other));
}
// Written as text, read and written again: the same text; lines and curves bit for bit, an arc's curve within 10⁻¹⁵ of the
// region's size (the largest of its numbers, arcs' middles among them) (arcs of one circle and name that follow one another are written, and read, as one).
std::string round_trip(const Region& region) {
    const std::string text = geom::text_of(region);
    const std::vector<std::string> names = geom::names_of(region);
    if (region.contours.empty()) return {};
    const auto read = geom::region_of(text, names);
    if (!read) return read.error() + " in " + text;
    if (geom::text_of(*read) != text || geom::names_of(*read) != names) return "written again it is " + geom::text_of(*read) + " not " + text;
    if (read->contours.size() != region.contours.size()) return "another number of contours: " + text;
    double size = 0;
    for (const geom::Contour& contour : region.contours)
        for (const Edge& edge : contour.edges)
            size = std::max({size, std::abs(edge.to.x), std::abs(edge.to.y), edge.kind == Edge::Kind::arc ? std::max(std::abs(edge.first.x), std::abs(edge.first.y)) : 0});
    for (std::size_t which = 0; which < region.contours.size(); ++which) {
        const geom::Contour &was = region.contours[which], &is = read->contours[which];
        if (was.edges.size() != is.edges.size()) continue;  // arcs joined: the text said so twice alike
        if (!(was.from == is.from)) return "begins elsewhere: " + text;
        Vec2d from = was.from;
        for (std::size_t at = 0; at < was.edges.size(); ++at) {
            const Edge &one = was.edges[at], &other = is.edges[at];
            if (one.kind != other.kind || !(one.to == other.to) || region.parts[one.part] != read->parts[other.part]) return "another edge: " + text;
            if (one.kind == Edge::Kind::arc) {
                if (const double off = arcs_apart(from, one, other); off > 1e-15 * size) return std::format("edge {} of contour {} moved by {} of size {}: {}", at, which, off, size, text);
            } else if ((one.kind != Edge::Kind::line && !(one.first == other.first)) || (one.kind == Edge::Kind::cubic && !(one.second == other.second))) {
                return "another curve: " + text;
            }
            from = one.to;
        }
    }
    return {};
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

    "a region as text: path data and a name for each edge; written, read, written, the same"_test = [] {
        const Region hole = geom::disc({30, 20}, 4, "hole-1");
        expect(geom::text_of(hole) == "M34 20 A4 4 0 1 1 26 20 A4 4 0 1 1 34 20 Z") << geom::text_of(hole);
        expect(geom::names_of(hole) == std::vector<std::string>{"hole-1", "hole-1"});
        const Region plate = geom::rectangle({0, 0}, {120, 80});
        expect(geom::text_of(plate) == "M0 0 L120 0 L120 80 L0 80 Z") << geom::text_of(plate);
        expect(geom::names_of(plate) == std::vector<std::string>{"lower", "right", "upper", "left"});
        const Region bend = one({{0, 0}, {{.kind = Edge::Kind::cubic, .to = {4, 0}, .first = {1, 3}, .second = {3, -3}}, {.kind = Edge::Kind::quadratic, .to = {0, 0}, .first = {2, -4.1}}}});
        for (const Region& region : {hole, plate, rounded({1000.25, -2000.125}, 40, 20, 5), bend, geom::disc({-7.5e3, 1e-3}, 0.1, "far"),
                                     one({{5, 0}, {arc({-5, 1e-7}, {0, 5e-8}), line({5, 0})}})}) {
            const std::string lost = round_trip(region);
            expect(lost.empty()) << lost;
        }
        // Read from the ways others write: relative, H and V, smooth curves, a rotated circle's arc; no names: edge-<n>.
        const auto read = geom::region_of("m10 10 h20 v10 h-20 z M50 10 c0 -5 10 -5 10 0 s10 5 10 0 q-5 8 -10 8 t-10 -8 Z M90 0 a5 5 30 0 1 10 0 a5 5 30 0 1 -10 0 z");
        expect(read.has_value()) << (read ? "" : read.error());
        if (read) {
            expect(eq(read->contours.size(), std::size_t{3}));
            expect(eq(read->contours[2].edges.size(), std::size_t{1}) && read->contours[2].edges[0].kind == Edge::Kind::arc) << "two halves of one circle are one edge";
            expect(read->parts.front() == "edge-1" && read->parts.size() == 4 + 4 + 1);
            expect(close_to(geom::area(*read), 200 + 25 * pi + geom::area({{read->contours[1]}, read->parts}), 1e-12));
        }
        const auto says = [](std::string_view text, std::vector<std::string> names, std::string_view words) {
            const auto read = geom::region_of(text, names);
            return !read && read.error().contains(words) && read.error().starts_with("at byte ");
        };
        expect(says("M0 0 A5 3 0 0 1 10 0 Z", {}, "is no circle"));
        expect(says("M0 0 L10 0 L10 10", {}, "left open"));
        expect(says("M0 0 L10 0 L10 10 M20 0 L30 0 L30 10 Z", {}, "left open"));
        expect(says("M0 0 L10 0 L10 10 Z", {"a", "b"}, "2 names for 3 edges"));
        expect(says("M0 0 L10 0 L10 10 Z", {"a", "b", "c", "d"}, "4 names for 3 edges"));
        expect(says("M0 0 L10", {}, "a lineto takes x y"));
        expect(says("M0 0 L10 0 L10 10 Z", {"a", "top", "c"}, "the faces of a plate"));
        expect(geom::region_of("M0 0 L10 0 L10 10 L0 0 Z").value().contours[0].edges.size() == 3) << "a line home before Z: Z draws nothing";
    };

    "a path is a region, and the region a path again"_test = [] {
        geom::PathData path = *geom::parse_path_data("M0 0 H10 V5 H0 Z M2 1 V4 H8 V1 Z");
        const Region drawn = geom::region_of(path.view()).value();
        expect(geom::check(drawn).has_value());
        expect(eq(drawn.contours.size(), std::size_t{2}) && eq(drawn.parts.size(), std::size_t{8}) && drawn.parts[0] == "edge-1" && drawn.parts[7] == "edge-8");
        expect(close_to(geom::area(drawn), 50 - 18));
        const Region again = geom::region_of(geom::path_of(drawn).view()).value();
        expect(again == drawn) << "lines come back as they were";
        // Two the same way round: under nonzero the inner one adds nothing, under even-odd it is a hole.
        const geom::PathData both = *geom::parse_path_data("M0 0 H10 V5 H0 Z M2 1 H8 V4 H2 Z");
        expect(close_to(geom::area(*geom::region_of(both.view())), 50) && close_to(geom::area(*geom::region_of(both.view(), geom::FillRule::even_odd)), 32));
        expect(eq(geom::region_of(both.view())->parts.size(), std::size_t{4}));
        // Curves keep their kind; a circle comes back as its four cubics, within a path's floats of it.
        const geom::PathData curves = *geom::parse_path_data("M0 0 Q1 2 2 0 C2 -1 0 -1 0 0");
        const Region bent = geom::region_of(curves.view()).value();
        expect(eq(bent.contours[0].edges.size(), std::size_t{2}) && bent.contours[0].edges[0].kind == Edge::Kind::quadratic && bent.contours[0].edges[1].kind == Edge::Kind::cubic);
        const Region round = geom::region_of(geom::path_of(geom::disc({3, 4}, 2)).view()).value();
        expect(eq(round.contours[0].edges.size(), std::size_t{4}) && close_to(geom::area(round), 4 * pi, 3e-4)) << geom::area(round);
        expect(geom::region_of(geom::PathView{})->contours.empty());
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
