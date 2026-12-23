// A sketch solved (`:sketch`): dimensions met with the places nearest what was drawn, the same bits each time; which
// constraints contradict, by number; what can still move; arcs, tangents and angles; its region with the parts' names; and
// how long a sketch of 50 elements and 100 constraints takes.
import std;
import mlibs.shape;
import mlibs.math;
import mcpplibs.mtest;

using namespace mcpplibs::mtest;
namespace shape = mlibs::shape;
namespace geom = mlibs::geom;
namespace math = mlibs::math;
using shape::Id, shape::Relation, math::Vec2d;

namespace {

constexpr double pi = std::numbers::pi;
bool close_to(double value, double wanted, double share = 1e-9) { return std::abs(value - wanted) <= share * std::max(1.0, std::abs(wanted)); }

// A rectangle drawn by hand, not quite square: its corners a b c d and its sides, held level and upright and sized by
// the parameters "width" and "height".
struct Box {
    shape::Sketch sketch;
    Id a, b, c, d, lower, right, upper, left, width, height;
};
Box box() {
    Box out;
    shape::Sketch& s = out.sketch;
    out.a = s.point({0.3, -0.2}), out.b = s.point({117, 2}), out.c = s.point({119, 83}), out.d = s.point({-1, 78});
    out.lower = s.line(out.a, out.b, "lower"), out.right = s.line(out.b, out.c, "right"), out.upper = s.line(out.c, out.d, "upper"), out.left = s.line(out.d, out.a, "left");
    s.constrain(Relation::horizontal, out.lower), s.constrain(Relation::horizontal, out.upper);
    s.constrain(Relation::vertical, out.right), s.constrain(Relation::vertical, out.left);
    out.width = s.dimension(Relation::distance, "width", out.a, out.b);
    out.height = s.dimension(Relation::distance, "height", out.a, out.d);
    s.set("width", 120), s.set("height", 80);
    return out;
}
Vec2d at(const shape::Sketch& sketch, Id id) { return sketch.element(id)->at; }
double far(Vec2d one, Vec2d other) { return std::hypot(one.x - other.x, one.y - other.y); }

}  // namespace

static UTest cases{"mlibs.shape sketch", [] {

    "dimensions are met and lines held, nearest the places drawn, the same bits each time"_test = [] {
        const Box drawn = box();
        const auto solved = shape::solve(drawn.sketch);
        expect(solved.has_value()) << (solved ? "" : solved.error().reason);
        if (!solved) return;
        const shape::Sketch& s = solved->sketch;
        expect(close_to(far(at(s, drawn.a), at(s, drawn.b)), 120) && close_to(far(at(s, drawn.a), at(s, drawn.d)), 80));
        expect(std::abs(at(s, drawn.a).y - at(s, drawn.b).y) < 1e-10 && std::abs(at(s, drawn.b).x - at(s, drawn.c).x) < 1e-10);
        // It can still be moved as a whole: two ways, every point, and it stays about where it was drawn.
        expect(eq(solved->freedom, std::size_t{2})) << solved->freedom;
        expect(eq(solved->movable.size(), std::size_t{4}));
        const auto centre = [&](const shape::Sketch& of) { return (at(of, drawn.a) + at(of, drawn.b) + at(of, drawn.c) + at(of, drawn.d)) * 0.25; };
        const Vec2d middle = centre(s), was = centre(drawn.sketch);
        expect(far(middle, was) < 1e-6) << middle.x << " " << middle.y << " drawn " << was.x << " " << was.y;
        const auto again = shape::solve(drawn.sketch);
        expect(again->sketch == solved->sketch) << "the same bits";
        // Solved again from the answer, the answer stays.
        const auto from = shape::solve(drawn.sketch, &solved->sketch);
        for (const Id id : {drawn.a, drawn.b, drawn.c, drawn.d}) expect(far(at(from->sketch, id), at(s, id)) < 1e-9);
    };

    "what is not sized can still move, and it says what"_test = [] {
        Box drawn = box();
        std::erase_if(drawn.sketch.constraints, [&](const shape::Constraint& each) { return each.id == drawn.height; });
        const auto solved = shape::solve(drawn.sketch);
        expect(solved.has_value() && eq(solved->freedom, std::size_t{3})) << (solved ? solved->freedom : 0);
        // A radius given: the circle no longer grows, its middle still moves.
        shape::Sketch with = drawn.sketch;
        const Id middle = with.point({10, 10}), round = with.circle(middle, 3, "hole");
        auto loose = shape::solve(with);
        expect(loose && eq(loose->freedom, std::size_t{3 + 3}) && std::ranges::contains(loose->movable, round));
        with.dimension(Relation::radius, 4, round);
        auto held = shape::solve(with);
        expect(held && eq(held->freedom, std::size_t{3 + 2}) && !std::ranges::contains(held->movable, round) && std::ranges::contains(held->movable, middle));
        expect(held && close_to(held->sketch.element(round)->radius, 4));
    };

    "constraints that cannot all hold are named, and only those"_test = [] {
        Box drawn = box();
        const Id other = drawn.sketch.dimension(Relation::distance, 100, drawn.a, drawn.b);
        const auto two = shape::solve(drawn.sketch);
        expect(!two.has_value());
        if (!two) expect(two.error().contradicting == std::vector<Id>{drawn.width, other}) << two.error().reason;
        expect(!two && two.error().reason.contains("cannot all hold") && two.error().reason.contains("(distance)"));
        // Level and upright at once, and a length: three.
        shape::Sketch line;
        const Id a = line.point({0, 0}), b = line.point({5, 1}), ab = line.line(a, b);
        const Id level = line.constrain(Relation::horizontal, ab), upright = line.constrain(Relation::vertical, ab), length = line.dimension(Relation::distance, 5, a, b);
        line.constrain(Relation::coincident, a, ab);
        const auto three = shape::solve(line);
        expect(!three && three.error().contradicting == std::vector<Id>{level, upright, length});
        // What is wrong before anything is solved names the one.
        shape::Sketch wrong;
        const Id p = wrong.point({0, 0}), bad = wrong.constrain(Relation::parallel, p, p);
        const auto refused = shape::solve(wrong);
        expect(!refused && refused.error().contradicting == std::vector<Id>{bad} && refused.error().reason.contains("two lines"));
        shape::Sketch unnamed;
        const Id q = unnamed.point({0, 0}), r = unnamed.point({1, 0});
        unnamed.dimension(Relation::distance, "gap", q, r);
        expect(shape::solve(unnamed).error().reason.contains("no parameter \"gap\""));
    };

    "two dimensions that differ are found among hundreds of constraints, while a person waits for it"_test = [] {
        shape::Sketch stairs;
        Id last = stairs.point({0, 0}), wanted = 0;
        std::vector<Id> points{last};
        for (int step = 0; step < 80; ++step) {
            const auto from = at(stairs, last);
            const Id next = stairs.point(step % 2 ? Vec2d{from.x, from.y + 5} : Vec2d{from.x + 8, from.y});
            stairs.constrain(step % 2 ? Relation::vertical : Relation::horizontal, stairs.line(last, next));
            const Id size = stairs.dimension(Relation::distance, step % 2 ? 5 : 8, last, next);
            if (step == 41) wanted = size;
            points.push_back(last = next);
        }
        expect(shape::solve(stairs).has_value());
        const Id other = stairs.dimension(Relation::distance, 6, points[41], points[42]);
        const auto began = std::chrono::steady_clock::now();
        const auto refused = shape::solve(stairs);
        const double took = std::chrono::duration<double>(std::chrono::steady_clock::now() - began).count();
        expect(!refused && refused.error().contradicting == std::vector<Id>{wanted, other}) << (refused ? "solved" : refused.error().reason);
        std::println("    161 constraints, the two that differ found in {:.2f} s", took);
    };

    "a point fixed, or a line's ends, is held where drawn: a sketch sized and held has no way left to move"_test = [] {
        Box drawn = box();
        drawn.sketch.constrain(Relation::fixed, drawn.a);
        const auto solved = shape::solve(drawn.sketch);
        expect(solved.has_value()) << (solved ? "" : solved.error().reason);
        if (!solved) return;
        expect(eq(solved->freedom, std::size_t{0}) && solved->movable.empty()) << solved->freedom;
        expect(far(at(solved->sketch, drawn.a), at(drawn.sketch, drawn.a)) < 1e-10 && close_to(far(at(solved->sketch, drawn.a), at(solved->sketch, drawn.b)), 120));
        // A dragged point moves nothing of a held sketch.
        shape::Sketch dragged = drawn.sketch;
        dragged.element(drawn.c)->at = {200, 200};
        const auto still = shape::solve(dragged, &solved->sketch);
        expect(still && far(at(still->sketch, drawn.c), at(solved->sketch, drawn.c)) < 1e-8);
        // Both ends of a line held, and a length that is not theirs: a contradiction, by number.
        shape::Sketch held;
        const Id p = held.point({0, 0}), q = held.point({10, 0}), pq = held.line(p, q);
        const Id both = held.constrain(Relation::fixed, pq), length = held.dimension(Relation::distance, 7, p, q);
        const auto refused = shape::solve(held);
        expect(!refused && refused.error().contradicting == std::vector<Id>{both, length}) << (refused ? "solved" : refused.error().reason);
        expect(!shape::solve(drawn.sketch).value().sketch.constraints.empty() && shape::name_of(Relation::fixed) == "fixed");
    };

    "what can hold but was not reached says so, not that it contradicts; further starts find it"_test = [] {
        // A point as far from two held ones as they cannot be on the line it was drawn on: from there, no step leaves the line.
        shape::Sketch s;
        const Id a = s.point({0, 0}), b = s.point({10, 0}), p = s.point({5, 0});
        s.constrain(Relation::fixed, a), s.constrain(Relation::fixed, b);
        s.dimension(Relation::distance, 6, p, a), s.dimension(Relation::distance, 6, p, b);
        const auto found = shape::solve(s);
        expect(found.has_value()) << (found ? "" : found.error().reason);
        if (found) expect(close_to(far(at(found->sketch, p), {0, 0}), 6) && close_to(far(at(found->sketch, p), {10, 0}), 6) && std::abs(at(found->sketch, p).y) > 3);
        expect(shape::solve(s).value().sketch == found->sketch) << "the same further starts, the same answer";
        const auto alone = shape::solve(s, nullptr, {.restarts = 0});
        expect(!alone && alone.error().contradicting.empty() && alone.error().reason.contains("draw it nearer") && alone.error().reason.contains("furthest off"));
        // Too few steps to get there: the same, whatever the further starts.
        const Box drawn = box();
        const auto hurried = shape::solve(drawn.sketch, nullptr, {.steps = 1, .restarts = 6});
        expect(!hurried && hurried.error().contradicting.empty() && hurried.error().reason.contains("not met from where the sketch was drawn")) << (hurried ? "solved" : hurried.error().reason);
        // And two lengths no triangle has are told as what they are.
        shape::Sketch flat;
        const Id x = flat.point({0, 0}), y = flat.point({10, 0}), z = flat.point({5, 1});
        flat.constrain(Relation::fixed, x), flat.constrain(Relation::fixed, y);
        const Id one = flat.dimension(Relation::distance, 1, z, x), two = flat.dimension(Relation::distance, 1, z, y);
        const auto none = shape::solve(flat);
        expect(!none && std::ranges::contains(none.error().contradicting, one) && std::ranges::contains(none.error().contradicting, two)) << (none ? "solved" : none.error().reason);
    };

    "a slot: two lines and two arcs, tangent and as large; its area, its names"_test = [] {
        shape::Sketch s;
        const Id p = s.point({0.5, -5}), q = s.point({31, -4.8}), r = s.point({30.2, 5.3}), t = s.point({-0.2, 4.6}), left = s.point({0, 0.1}), right = s.point({30, 0});
        const Id lower = s.line(p, q, "lower"), upper = s.line(r, t, "upper");
        const Id end = s.arc(right, q, r, false, "end"), start = s.arc(left, t, p, false, "start");
        s.constrain(Relation::horizontal, lower), s.constrain(Relation::horizontal, upper), s.constrain(Relation::horizontal, left, right);
        for (const Id line : {lower, upper})
            for (const Id arc : {start, end}) s.constrain(Relation::tangent, line, arc);
        s.constrain(Relation::equal, start, end);
        s.dimension(Relation::radius, 6, start);
        s.dimension(Relation::distance, 40, left, right);
        const auto solved = shape::solve(s);
        expect(solved.has_value()) << (solved ? "" : solved.error().reason);
        if (!solved) return;
        const auto region = shape::region_of(solved->sketch);
        expect(region.has_value()) << (region ? "" : region.error());
        if (!region) return;
        expect(close_to(geom::area(*region), 40 * 12 + 36 * pi)) << geom::area(*region);
        expect(eq(region->contours.size(), std::size_t{1}) && std::set<std::string>{region->parts.begin(), region->parts.end()} == std::set<std::string>{"lower", "upper", "start", "end"});
        const auto named = shape::region_of(solved->sketch, "slot");
        expect(named && named->parts.front().starts_with("slot."));
    };

    "an angle, a point held to a line and a circle, circles that touch; a dragged point goes where it can"_test = [] {
        shape::Sketch s;
        const Id a = s.point({0, 0}), b = s.point({10, 0.5}), c = s.point({6, 7});
        const Id ab = s.line(a, b), ac = s.line(a, c);
        s.constrain(Relation::horizontal, ab);
        const Id angle = s.dimension(Relation::angle, 60, ab, ac);
        s.dimension(Relation::distance, 10, a, b), s.dimension(Relation::distance, 8, a, c);
        const auto turned = shape::solve(s);
        expect(turned.has_value()) << (turned ? "" : turned.error().reason);
        if (turned) {
            const Vec2d way = at(turned->sketch, c) - at(turned->sketch, a);
            expect(close_to(std::atan2(way.y, way.x), pi / 3, 1e-8) && angle > 0);
        }
        shape::Sketch rings;
        const Id m = rings.point({0, 0}), n = rings.point({9, 0.3}), k = rings.point({3, 0.1});
        const Id big = rings.circle(m, 6), small = rings.circle(n, 2.6);
        rings.constrain(Relation::tangent, big, small), rings.dimension(Relation::radius, 6, big), rings.dimension(Relation::radius, 2, small);
        rings.constrain(Relation::coincident, k, big);
        const auto touching = shape::solve(rings);
        expect(touching && close_to(far(at(touching->sketch, m), at(touching->sketch, n)), 8) && close_to(far(at(touching->sketch, k), at(touching->sketch, m)), 6));
        // Drag a corner of the rectangle: its sides follow, its size stays; where it can go, it goes.
        const Box drawn = box();
        const auto first = shape::solve(drawn.sketch);
        shape::Sketch dragged = drawn.sketch;
        dragged.element(drawn.c)->at = {130, 90};
        const auto moved = shape::solve(dragged, &first->sketch);
        expect(moved && close_to(far(at(moved->sketch, drawn.a), at(moved->sketch, drawn.b)), 120));
        expect(moved && at(moved->sketch, drawn.c).x > at(first->sketch, drawn.c).x + 2 && at(moved->sketch, drawn.c).y > at(first->sketch, drawn.c).y + 1.5);
    };

    "open outlines and branches are refused with what to do"_test = [] {
        shape::Sketch s;
        const Id a = s.point({0, 0}), b = s.point({1, 0}), c = s.point({1, 1});
        s.line(a, b), s.line(b, c);
        expect(!shape::region_of(s) && shape::region_of(s).error().contains("close the outline"));
        s.line(c, a);
        expect(shape::region_of(s).has_value());
        const Id d = s.point({2, 2});
        s.line(a, d), s.line(d, b);
        expect(!shape::region_of(s) && shape::region_of(s).error().contains("which way the outline goes"));
        // Points made one by a constraint close an outline too.
        shape::Sketch joined;
        const Id p = joined.point({0, 0}), q = joined.point({4, 0}), r = joined.point({0, 3}), again = joined.point({0.1, 0.1});
        joined.line(p, q), joined.line(q, r), joined.line(r, again);
        joined.constrain(Relation::coincident, again, p);
        const auto solved = shape::solve(joined);
        expect(solved && close_to(geom::area(shape::region_of(solved->sketch).value()), 0.5 * 4 * 3, 0.05));
    };

    "50 elements under 100 constraints, solved as something is dragged"_test = [] {
        // A comb of 24 sides (48 elements) and two circles, every side level or upright and sized, points held off sides.
        shape::Sketch s;
        std::vector<Vec2d> corners;
        for (int tooth = 0; tooth < 5; ++tooth) {
            const double x = tooth * 20.0;
            corners.insert(corners.end(), {{x, 30}, {x + 10, 30}, {x + 10, 10}, {x + 20, 10}});
        }
        corners.insert(corners.end(), {{100, 30}, {110, 30}, {110, 0}, {0, 0}});
        std::uint64_t state = 5;
        std::vector<Id> points, lines;
        for (std::size_t at = 0; at < 24; ++at) {
            const double dx = (math::unit53(math::mix64(++state)) - 0.5) * 0.2, dy = (math::unit53(math::mix64(++state)) - 0.5) * 0.2;
            points.push_back(s.point({corners[at].x + dx, corners[at].y + dy}));
        }
        for (std::size_t at = 0; at < 24; ++at) lines.push_back(s.line(points[at], points[(at + 1) % 24]));
        const Id m = s.point({5, 20}), n = s.point({45, 20});
        const Id one = s.circle(m, 2), two = s.circle(n, 2);
        s.dimension(Relation::radius, 2, one), s.constrain(Relation::equal, one, two);
        for (std::size_t at = 0; at < 24; ++at) {
            const Vec2d from = corners[at], to = corners[(at + 1) % 24];
            s.constrain(from.y == to.y ? Relation::horizontal : Relation::vertical, lines[at]);
            s.dimension(Relation::distance, far(from, to), points[at], points[(at + 1) % 24]);
        }
        // And how far some corners are from some sides, as drawn: what is already held, said again.
        for (std::size_t at = 0; s.constraints.size() < 100; ++at) {
            const std::size_t line = (at * 7) % 24, point = (at * 5 + 3) % 24;
            const Vec2d a = corners[line], b = corners[(line + 1) % 24], p = corners[point];
            const double off = std::abs((b.x - a.x) * (p.y - a.y) - (b.y - a.y) * (p.x - a.x)) / far(a, b);
            if (off > 1) s.dimension(Relation::distance, off, points[point], lines[line]);
        }
        expect(eq(s.elements.size(), std::size_t{52})) << s.elements.size();
        auto last = shape::solve(s);
        expect(last.has_value()) << (last ? "" : last.error().reason);
        if (!last) return;
        std::vector<double> took;
        for (int drag = 0; drag < 60; ++drag) {
            shape::Sketch moved = s;
            moved.element(m)->at = {5 + 0.05 * drag, 20 + 0.02 * drag};
            // Each drag is timed three times and the quickest taken: the solve is the same each time, what else the machine
            // does is not its cost.
            double quickest = std::numeric_limits<double>::infinity();
            std::expected<shape::Solved, shape::Unsolved> next = std::unexpected(shape::Unsolved{});
            for (int time = 0; time < 3; ++time) {
                const auto begun = std::chrono::steady_clock::now();
                next = shape::solve(moved, &last->sketch);
                quickest = std::min(quickest, std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - begun).count());
            }
            took.push_back(quickest);
            expect(next.has_value());
            if (next) last = std::move(next);
        }
        std::ranges::sort(took);
        std::println("    {} elements, {} constraints: {:.3f} ms at the median, {:.3f} ms at most", s.elements.size(), s.constraints.size(), took[30], took.back());
        // The bar (2 ms) is a release build's (§15.8); what is not optimised is held to twenty times it, so a slip is seen.
        expect(lt(took[30], 40.0)) << took[30];
    };
}};
