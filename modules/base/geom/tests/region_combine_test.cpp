// Two regions combined (`combine(Region, Region, …)`): plates with holes against closed forms (to 10⁻⁹), holes that touch or
// cross the edge or each other, contours nested, arcs tangent to lines, shapes with nothing in common, the parts' names, and
// the same input the same bits; then many pairs on whole numbers, where edges fall on one another, held to what must add up.
import std;
import mlibs.geom;
import mlibs.math;
import mcpplibs.mtest;

using namespace mcpplibs::mtest;
namespace geom = mlibs::geom;
using geom::Combine, geom::Edge, geom::Region, mlibs::math::Vec2d;

namespace {

constexpr double pi = std::numbers::pi;

bool close_to(double value, double wanted, double share = 1e-9) { return std::abs(value - wanted) <= share * std::max(1.0, std::abs(wanted)); }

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

Region combined(const Region& one, const Region& other, Combine how) {
    auto out = geom::combine(one, other, how);
    expect(out.has_value()) << (out ? "" : out.error());
    if (!out) return {};
    const auto checked = geom::check(*out);
    expect(checked.has_value()) << (checked ? "" : checked.error());
    const std::string lost = round_trip(*out);
    expect(lost.empty()) << lost;
    return std::move(*out);
}
std::set<std::string> names(const Region& region) { return {region.parts.begin(), region.parts.end()}; }
// The walls of one part, as their lengths added.
double wall(const Region& region, std::string_view part) {
    double sum = 0;
    for (const geom::Contour& contour : region.contours)
        for (std::size_t edge = 0; edge < contour.edges.size(); ++edge)
            if (region.parts[contour.edges[edge].part] == part) sum += geom::length(contour, edge);
    return sum;
}
Region plate() { return geom::rectangle({0, 0}, {120, 80}); }
// What of a circle lies past a straight edge `inside` from its middle.
double past(double radius, double inside) { return radius * radius * std::acos(inside / radius) - inside * std::sqrt(radius * radius - inside * inside); }

}  // namespace

static UTest cases{"mlibs.geom region combine", [] {

    "a plate with four holes: its area, its names, each hole a circle still"_test = [] {
        Region out = plate();
        const std::array<Vec2d, 4> at{{{10, 10}, {110, 10}, {110, 70}, {10, 70}}};
        for (std::size_t each = 0; each < 4; ++each) out = combined(out, geom::disc(at[each], 4, std::format("hole-{}", each + 1)), Combine::subtract);
        expect(close_to(geom::area(out), 9600 - 64 * pi)) << geom::area(out);
        expect(eq(out.contours.size(), std::size_t{5}));
        expect(names(out) == std::set<std::string>{"lower", "right", "upper", "left", "hole-1", "hole-2", "hole-3", "hole-4"});
        for (const geom::Contour& contour : out.contours) {
            if (contour.edges.size() != 1) continue;
            expect(contour.edges[0].kind == Edge::Kind::arc && contour.edges[0].clockwise && contour.edges[0].to == contour.from) << "a whole circle, a hole gone round clockwise";
            expect(close_to(*geom::radius(contour, 0), 4, 1e-12));
        }
        expect(!geom::holds(out, {10, 10}) && geom::holds(out, {60, 40}));
    };

    "a hole that touches the edge, one that crosses it, one a millionth past it, and a notch flush with it"_test = [] {
        const Region touching = combined(plate(), geom::disc({4, 40}, 4, "hole"), Combine::subtract);
        expect(close_to(geom::area(touching), 9600 - 16 * pi)) << geom::area(touching);
        expect(close_to(wall(touching, "hole"), 8 * pi) && close_to(wall(touching, "left"), 80));
        const Region across = combined(plate(), geom::disc({0, 40}, 4, "hole"), Combine::subtract);
        expect(close_to(geom::area(across), 9600 - 8 * pi)) << geom::area(across);
        expect(eq(across.contours.size(), std::size_t{1}) && close_to(wall(across, "hole"), 4 * pi) && close_to(wall(across, "left"), 72));
        // A thousandth past the edge is a notch that deep, not a hole that touches: no polygon on floats tells them apart.
        for (const double deep : {1e-3, 1e-6}) {
            const Region notched = combined(plate(), geom::disc({4 - deep, 40}, 4, "hole"), Combine::subtract);
            expect(close_to(geom::area(notched), 9600 - 16 * pi + past(4, 4 - deep), 1e-12)) << std::format("{:.17g}", geom::area(notched));
            expect(eq(notched.contours.size(), std::size_t{1})) << "a notch: one outline";
            expect(wall(notched, "left") < 80 - 1.9 * std::sqrt(2 * 4 * deep));
        }
        const Region flush = combined(plate(), geom::rectangle({100, 0}, {120, 10}), Combine::subtract);
        expect(close_to(geom::area(flush), 9400)) << geom::area(flush);
        // The two walls of the notch keep the names of the edges that cut it; the parts of one name are one part.
        expect(eq(flush.parts.size(), std::size_t{4}));
        expect(close_to(wall(flush, "lower"), 100) && close_to(wall(flush, "left"), 80 + 10) && close_to(wall(flush, "right"), 70) && close_to(wall(flush, "upper"), 120 + 20))
            << wall(flush, "lower") << " " << wall(flush, "left") << " " << wall(flush, "right") << " " << wall(flush, "upper");
    };

    "holes cut by one another, contours one within another, arcs tangent to lines"_test = [] {
        // Two holes of 5 whose middles are 6 apart share a lens.
        const double lens = 2 * 25 * std::acos(0.6) - 3 * std::sqrt(100.0 - 36);
        Region two = combined(plate(), geom::disc({40, 40}, 5, "one"), Combine::subtract);
        two = combined(two, geom::disc({46, 40}, 5, "two"), Combine::subtract);
        expect(close_to(geom::area(two), 9600 - 50 * pi + lens)) << geom::area(two);
        expect(eq(two.contours.size(), std::size_t{2}) && names(two).size() == 6);
        // A ring, and a boss in its middle.
        const Region ring = combined(geom::disc({0, 0}, 10, "outer"), geom::disc({0, 0}, 6, "inner"), Combine::subtract);
        const Region boss = combined(ring, geom::disc({0, 0}, 3, "boss"), Combine::unite);
        expect(close_to(geom::area(boss), pi * (100 - 36 + 9))) << geom::area(boss);
        expect(eq(boss.contours.size(), std::size_t{3}));
        // A slot: a bar with a disc at each end, tangent to its sides.
        Region slot = combined(geom::rectangle({0, -3}, {20, 3}), geom::disc({0, 0}, 3, "end"), Combine::unite);
        slot = combined(slot, geom::disc({20, 0}, 3, "end"), Combine::unite);
        expect(close_to(geom::area(slot), 120 + 9 * pi)) << geom::area(slot);
        expect(eq(slot.contours.size(), std::size_t{1}) && eq(slot.contours[0].edges.size(), std::size_t{4})) << slot.contours[0].edges.size();
        expect(names(slot) == std::set<std::string>{"lower", "upper", "end"} && close_to(wall(slot, "end"), 6 * pi));
        // Rounded corners: what is in the cross of two bars or in a disc at a corner.
        Region round = combined(geom::rectangle({5, 0}, {35, 20}), geom::rectangle({0, 5}, {40, 15}), Combine::unite);
        for (const Vec2d at : {Vec2d{5, 5}, Vec2d{35, 5}, Vec2d{35, 15}, Vec2d{5, 15}}) round = combined(round, geom::disc(at, 5, "corner"), Combine::unite);
        expect(close_to(geom::area(round), 800 - (4 - pi) * 25)) << geom::area(round);
        expect(eq(round.contours.size(), std::size_t{1}) && eq(round.contours[0].edges.size(), std::size_t{8})) << round.contours[0].edges.size();
        // Two discs that touch: two outlines, touching still.
        const Region pair = combined(geom::disc({0, 0}, 2, "a"), geom::disc({4, 0}, 2, "b"), Combine::unite);
        expect(close_to(geom::area(pair), 8 * pi) && eq(pair.contours.size(), std::size_t{2}));
    };

    "nothing in common, everything in common, and the four ways of two squares"_test = [] {
        const Region left = geom::rectangle({0, 0}, {2, 2}), far = geom::disc({10, 10}, 1, "far");
        expect(combined(left, far, Combine::intersect).contours.empty());
        expect(combined(left, far, Combine::subtract) == left);
        const Region both = combined(left, far, Combine::unite);
        expect(close_to(geom::area(both), 4 + pi) && eq(both.contours.size(), std::size_t{2}) && eq(both.parts.size(), std::size_t{5}));
        for (const auto how : {Combine::unite, Combine::intersect}) expect(combined(far, far, how) == far);
        for (const auto how : {Combine::subtract, Combine::exclude}) expect(combined(far, far, how).contours.empty());
        expect(combined({}, left, Combine::unite) == left && combined(left, {}, Combine::intersect).contours.empty());
        const Region one = geom::rectangle({0, 0}, {2, 2}), other = geom::rectangle({1, 1}, {3, 3});
        for (const auto& [how, area] : {std::pair{Combine::unite, 7.0}, {Combine::subtract, 3.0}, {Combine::intersect, 1.0}, {Combine::exclude, 6.0}})
            expect(close_to(geom::area(combined(one, other, how)), area, 1e-12)) << geom::name_of(how) << " " << geom::area(combined(one, other, how));
        Region broken = left;
        broken.parts[0] = "";
        expect(!geom::combine(left, broken, Combine::unite).has_value() && geom::combine(left, broken, Combine::unite).error().starts_with("the second region:"));
    };

    "curves are cut on themselves: what is inside and what is outside add up to the whole"_test = [] {
        const Region leaf = geom::region_of(geom::parse_path_data("M0 0 C10 20 30 20 40 0 Q20 -12 0 0 Z")->view());
        const Region cut = geom::rectangle({7, -20}, {23, 9});
        const Region inside = combined(leaf, cut, Combine::intersect), outside = combined(leaf, cut, Combine::subtract);
        expect(close_to(geom::area(inside) + geom::area(outside), geom::area(leaf))) << geom::area(inside) + geom::area(outside) - geom::area(leaf);
        for (const geom::Contour& contour : inside.contours)
            for (const Edge& edge : contour.edges) expect(edge.kind != Edge::Kind::arc);
        expect(std::ranges::any_of(inside.contours[0].edges, [](const Edge& edge) { return edge.kind == Edge::Kind::quadratic; }));
        const Region round = geom::disc({20, 0}, 9, "eye");
        const Region holed = combined(leaf, round, Combine::subtract), shared = combined(leaf, round, Combine::intersect);
        expect(close_to(geom::area(holed) + geom::area(shared), geom::area(leaf)));
    };

    "the same input, the same bits; the pieces' ends are one place"_test = [] {
        const Region one = combined(plate(), geom::disc({0, 40}, 13.5, "hole"), Combine::subtract);
        const Region other = combined(plate(), geom::disc({0, 40}, 13.5, "hole"), Combine::subtract);
        expect(one == other);
        for (const geom::Contour& contour : one.contours) expect(contour.edges.back().to == contour.from) << "closed, bit for bit";
    };

    "pairs on whole numbers, edges on edges and circles through corners: what must add up does"_test = [] {
        std::uint64_t state = 7;
        const auto next = [&](int below) { return static_cast<double>((state = state * 6364136223846793005ull + 1442695040888963407ull) >> 33) / 2147483648.0, static_cast<int>((state >> 40) % static_cast<std::uint64_t>(below)); };
        const auto piece = [&](std::string name) {
            const double x = next(12), y = next(12);
            Region out = next(2) ? geom::rectangle({x, y}, {x + 1 + next(8), y + 1 + next(8)}) : geom::disc({x, y}, 1 + next(5), name);
            if (next(3) == 0) {
                auto holed = geom::combine(out, geom::disc({x + next(4), y + next(4)}, 1 + next(3), name + "-hole"), Combine::subtract);
                if (holed) out = std::move(*holed);
            }
            return out;
        };
        std::size_t failed = 0;
        for (int round = 0; round < 600; ++round) {
            const Region one = piece("a"), other = piece("b");
            std::array<double, 4> area{};
            bool good = true;
            for (const Combine how : {Combine::unite, Combine::subtract, Combine::intersect, Combine::exclude}) {
                const auto out = geom::combine(one, other, how);
                good = good && out && geom::check(*out);
                if (out) area[static_cast<std::size_t>(how)] = geom::area(*out);
            }
            const double a = geom::area(one), b = geom::area(other);
            const auto [unite, subtract, intersect, exclude] = area;
            good = good && close_to(unite + intersect, a + b) && close_to(subtract, a - intersect) && close_to(exclude, unite - intersect);
            if (!good && ++failed < 4) std::println("    round {}: {} {} of {} {}, {} {} — {} {}", round, unite, intersect, a, b, subtract, exclude, geom::path_of(one).points.size(), geom::path_of(other).points.size());
        }
        expect(eq(failed, std::size_t{0}));
    };
}};
