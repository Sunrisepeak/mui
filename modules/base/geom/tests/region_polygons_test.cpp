// `combine(Region, Region, …)` held to polygons combined on an integer grid (Clipper2) over 24,000 seeded cases: 6,000 pairs,
// each the four ways. The pairs are the ones that break such code — edges shared whole and in part, arcs of one circle over
// one another, tangent circles, an edge through the other's corner, lines a hair from parallel, a contour equal to another,
// holes that touch, results combined again — at sizes from 10⁻³ to 10⁴. Each result: closed bit for bit (`check`), no two
// of its edges crossing, its area the polygons' within what flattening leaves, and the four ways adding up. Then beside
// Skia's PathOps (tests/data/pathops.json, written by tests/bench/competitors/js/pathops.mjs): the same outlines combined
// the same ways, both held to the polygons.
import std;
import mlibs.geom;
import mlibs.json;
import mlibs.math;
import mcpplibs.mwrap.clipper2;  // the reference: another library's combining
import mcpplibs.mtest;

using namespace mcpplibs::mtest;
namespace geom = mlibs::geom;
using geom::Combine, geom::Contour, geom::Edge, geom::Region, mlibs::math::Vec2d;

namespace {

constexpr double pi = std::numbers::pi;

struct Random {
    mlibs::math::SplitMix64 stream;
    std::uint64_t bits() { return stream.next(); }
    int    below(int count) { return static_cast<int>(bits() % static_cast<std::uint64_t>(count)); }
    double share() { return mlibs::math::unit53(bits()); }
    double between(double low, double high) { return low + (high - low) * share(); }
};

Edge line(Vec2d to, std::uint32_t part = 0) { return {.kind = Edge::Kind::line, .to = to, .part = part}; }
Region polygon(std::vector<Vec2d> corners, const std::string& name) {
    Contour contour{corners.front(), {}};
    for (std::size_t at = 1; at < corners.size(); ++at) contour.edges.push_back(line(corners[at]));
    contour.edges.push_back(line(corners.front()));
    return {{std::move(contour)}, {name}};
}
// A slice of a circle from `begin`, `span` of it (in twelfths of a turn), closed through the middle or straight across.
Region slice(Vec2d middle, double radius, int begin, int span, bool through_middle, const std::string& name) {
    const auto at = [&](int twelfths) {
        const double angle = pi / 6 * twelfths;
        return middle + Vec2d{std::cos(angle), std::sin(angle)} * radius;
    };
    const Vec2d start = at(begin), end = at(begin + span);
    Contour contour{start, {{.kind = Edge::Kind::arc, .to = end, .first = middle, .part = 0}}};
    if (through_middle) contour.edges.push_back(line(middle));
    contour.edges.push_back(line(start));
    return {{std::move(contour)}, {name}};
}
Region with_hole(Region region, const Region& hole) {
    auto out = geom::combine(region, hole, Combine::subtract);
    return out ? std::move(*out) : region;
}

// Whole numbers: edges fall on one another and circles touch.
Region on_grid(Random& random, const std::string& name) {
    const double x = random.below(10), y = random.below(10);
    Region out = random.below(2) ? geom::rectangle({x, y}, {x + 1 + random.below(7), y + 1 + random.below(7)}) : geom::disc({x, y}, 1 + random.below(5), name);
    if (random.below(3) == 0) out = with_hole(std::move(out), geom::disc({x + random.below(4), y + random.below(4)}, 1 + random.below(3), name + "-hole"));
    return out;
}
// The pair of one kind of trouble.
std::pair<Region, Region> pair_of(int kind, Random& random) {
    switch (kind) {
    case 0: return {on_grid(random, "a"), on_grid(random, "b")};
    case 1: {  // one side shared, in whole or in part
        const double y = random.below(6), height = 1 + random.below(5), other_y = random.below(8), other_height = 1 + random.below(5);
        return {geom::rectangle({0, y}, {4, y + height}), geom::rectangle({random.below(2) ? 4.0 : 0.0, other_y}, {random.below(2) ? 8.0 : 9.0, other_y + other_height})};
    }
    case 2: {  // arcs of one circle over one another
        const Vec2d middle{static_cast<double>(random.below(5)), static_cast<double>(random.below(5))};
        const double radius = 1 + random.below(4);
        Region one = slice(middle, radius, random.below(12), 1 + random.below(10), random.below(2), "a");
        Region other = random.below(5) == 0 ? geom::disc(middle, radius, "b") : slice(middle, radius, random.below(12), 1 + random.below(10), random.below(2), "b");
        return {std::move(one), std::move(other)};
    }
    case 3: {  // circles that touch, outside one another or within
        const std::array<Vec2d, 6> ways{{{1, 0}, {0, 1}, {0.6, 0.8}, {-0.8, 0.6}, {-1, 0}, {0.28, -0.96}}};
        const Vec2d way = ways[static_cast<std::size_t>(random.below(6))];
        const double first = 1 + random.below(5), second = 1 + random.below(5);
        const double far = random.below(2) ? first + second : std::abs(first - second);
        const Vec2d middle{static_cast<double>(random.below(7)), static_cast<double>(random.below(7))};
        Region one = geom::disc(middle, first, "a");
        if (random.below(3) == 0) one = with_hole(geom::rectangle(middle - Vec2d{9, 9}, middle + Vec2d{9, 9}), one);
        return {std::move(one), geom::disc(middle + way * far, second, "b")};
    }
    case 4: {  // an edge through the other's corner
        const Vec2d corner{static_cast<double>(2 + random.below(4)), static_cast<double>(2 + random.below(4))};
        const Vec2d way{static_cast<double>(1 + random.below(3)), static_cast<double>(random.below(7) - 3)};
        const Vec2d aside{static_cast<double>(random.below(9) - 4), static_cast<double>(1 + random.below(5))};
        Region other = polygon({corner - way * (1 + random.below(2)), corner + way * (1 + random.below(2)), corner + aside}, "b");
        return {geom::rectangle({0, 0}, corner), std::move(other)};
    }
    case 5: {  // lines a hair from parallel
        const std::array<double, 5> hairs{1e-12, 1e-10, 1e-8, 1e-6, 1e-3};
        const auto hair = [&] { return hairs[static_cast<std::size_t>(random.below(5))] * (random.below(2) ? 10 : -10); };
        Region other = polygon({{static_cast<double>(random.below(3)), hair()}, {10 + static_cast<double>(random.below(3) - 1), hair()}, {10 + hair(), 6 + static_cast<double>(random.below(3))}, {hair(), 6}}, "b");
        return {geom::rectangle({0, 0}, {10, 6}), std::move(other)};
    }
    case 6: {  // the same contour again: as it was, the other way round, or with its sides cut in two
        Region one = on_grid(random, "a");
        Region other = one;
        for (std::string& name : other.parts) name += "-again";
        if (random.below(2))
            for (Contour& contour : other.contours) {
                Contour back{contour.from, {}};
                for (std::size_t at = contour.edges.size(); at-- > 0;) {
                    const Vec2d from = at ? contour.edges[at - 1].to : contour.from;
                    Edge edge = geom::piece_of(from, contour.edges[at], 1, 0);
                    edge.to = from;
                    back.edges.push_back(edge);
                }
                contour = std::move(back);
            }
        if (random.below(2))
            for (Contour& contour : other.contours) {
                Contour cut{contour.from, {}};
                Vec2d from = contour.from;
                for (const Edge& edge : contour.edges) {
                    const double share = random.below(2) ? 0.5 : 0.25;
                    const Vec2d middle = geom::point_at(from, edge, share);
                    cut.edges.push_back(geom::piece_of(from, edge, 0, share));
                    cut.edges.back().to = middle;
                    cut.edges.push_back(geom::piece_of(from, edge, share, 1));
                    cut.edges.back().to = edge.to;
                    from = edge.to;
                }
                contour = std::move(cut);
            }
        return {std::move(one), std::move(other)};
    }
    case 7: {  // holes that touch the edge and one another
        const double r = 1 + random.below(3);
        Region plate = geom::rectangle({0, 0}, {12, 8});
        plate = with_hole(plate, geom::disc({r, static_cast<double>(2 + random.below(5))}, r, "h"));
        plate = with_hole(plate, geom::disc({static_cast<double>(2 + random.below(9)), 8 - r}, r, "i"));
        plate = with_hole(plate, geom::rectangle({static_cast<double>(random.below(9)), 0}, {static_cast<double>(9 + random.below(4)), 2}));
        return {std::move(plate), random.below(2) ? geom::disc({static_cast<double>(random.below(13)), static_cast<double>(random.below(9))}, r, "b") : on_grid(random, "b")};
    }
    case 8: {  // in general place: turned quadrilaterals, discs, curves
        const auto one = [&](const std::string& name) {
            const Vec2d at{random.between(0, 10), random.between(0, 10)};
            const int sort = random.below(3);
            if (sort == 0) return geom::disc(at, random.between(0.5, 5), name);
            const double turn = random.between(0, 2 * pi);
            std::vector<Vec2d> corners;
            for (int corner = 0; corner < 4; ++corner) {
                const double angle = turn + pi / 2 * corner + random.between(-0.5, 0.5), far = random.between(1, 6);
                corners.push_back(at + Vec2d{std::cos(angle), std::sin(angle)} * far);
            }
            Region out = polygon(corners, name);
            if (sort == 2) {
                Edge& bent = out.contours[0].edges[1];
                const Vec2d from = out.contours[0].edges[0].to;
                bent = {.kind = random.below(2) ? Edge::Kind::quadratic : Edge::Kind::cubic, .to = bent.to,
                        .first = from + Vec2d{random.between(-2, 2), random.between(-2, 2)}, .second = bent.to + Vec2d{random.between(-2, 2), random.between(-2, 2)}};
            }
            return out;
        };
        return {one("a"), one("b")};
    }
    default: {  // what came of combining, combined again
        Region one = on_grid(random, "a"), other = on_grid(random, "c");
        for (int round = 0; round < 2; ++round)
            if (auto out = geom::combine(one, on_grid(random, std::format("a{}", round)), static_cast<Combine>(random.below(4))); out && !out->contours.empty()) one = std::move(*out);
        return {std::move(one), std::move(other)};
    }
    }
}

// The region at `scale` times the size, `shift` away.
Region moved(Region region, double scale, Vec2d shift) {
    const auto place = [&](Vec2d at) { return at * scale + shift; };
    for (Contour& contour : region.contours) {
        contour.from = place(contour.from);
        for (Edge& edge : contour.edges) edge.to = place(edge.to), edge.first = place(edge.first), edge.second = place(edge.second);
    }
    return region;
}
double extent(const Region& one, const Region& other, Vec2d& low) {
    Vec2d high{-1e300, -1e300};
    low = {1e300, 1e300};
    for (const Region* region : {&one, &other})
        for (const Contour& contour : region->contours) {
            Vec2d from = contour.from;
            for (const Edge& edge : contour.edges) {
                for (const double t : {0.0, 0.25, 0.5, 0.75}) {
                    const Vec2d at = geom::point_at(from, edge, t);
                    low = {std::min(low.x, at.x), std::min(low.y, at.y)}, high = {std::max(high.x, at.x), std::max(high.y, at.y)};
                }
                from = edge.to;
            }
        }
    return std::max({high.x - low.x, high.y - low.y, 1e-300});
}
// The region as polygons on a grid, from `origin`, no further than `within` from it; and how long its edges are.
Clipper2Lib::Paths64 flattened(const Region& region, Vec2d origin, double within, double grid, double& length) {
    Clipper2Lib::Paths64 out;
    for (const Contour& contour : region.contours) {
        Vec2d from = contour.from;
        Clipper2Lib::Path64& polygon = out.emplace_back();
        for (std::size_t index = 0; index < contour.edges.size(); ++index) {
            const Edge& edge = contour.edges[index];
            length += geom::length(contour, index);
            int pieces = 1;
            if (edge.kind == Edge::Kind::arc) {
                const double radius = *geom::radius(contour, index), sweep = geom::length(contour, index) / radius;
                pieces = 1 + static_cast<int>(sweep / std::sqrt(8 * within / radius));
            } else if (edge.kind != Edge::Kind::line) {
                pieces = 1 + static_cast<int>(std::sqrt(geom::length(contour, index) / within));
            }
            for (int piece = 1; piece <= pieces; ++piece) {
                const Vec2d at = (geom::point_at(from, edge, static_cast<double>(piece) / pieces) - origin) * (1 / grid);
                polygon.emplace_back(std::llround(at.x), std::llround(at.y));
            }
            from = edge.to;
        }
    }
    return out;
}
// What the two enclose combined.
double enclosed(const Clipper2Lib::Paths64& one, const Clipper2Lib::Paths64& other, Combine how, geom::FillRule rule, double grid) {
    using Clipper2Lib::ClipType;
    constexpr std::array ways{ClipType::Union, ClipType::Difference, ClipType::Intersection, ClipType::Xor};
    double area = 0;
    for (const auto& contour : Clipper2Lib::BooleanOp(ways[static_cast<std::size_t>(how)], rule == geom::FillRule::nonzero ? Clipper2Lib::FillRule::NonZero : Clipper2Lib::FillRule::EvenOdd, one, other))
        area += Clipper2Lib::Area(contour);
    return std::abs(area) * grid * grid;
}
// Two of its edges cross: they meet somewhere that is an end of neither, and not alongside.
bool crosses(const Region& region, double within) {
    struct Placed {
        Vec2d from;
        Edge  edge;
    };
    std::vector<Placed> all;
    for (const Contour& contour : region.contours) {
        Vec2d from = contour.from;
        for (const Edge& edge : contour.edges) all.push_back({from, edge}), from = edge.to;
    }
    const auto distance = [](Vec2d one, Vec2d other) { return std::hypot(one.x - other.x, one.y - other.y); };
    for (std::size_t one = 0; one < all.size(); ++one)
        for (std::size_t other = one + 1; other < all.size(); ++other) {
            const auto &[from, edge] = all[one];
            const auto &[start, next] = all[other];
            for (const geom::Meeting& meeting : geom::meetings(from, edge, start, next, within)) {
                const bool end_of_one = distance(meeting.at, from) <= 16 * within || distance(meeting.at, edge.to) <= 16 * within;
                const bool end_of_other = distance(meeting.at, start) <= 16 * within || distance(meeting.at, next.to) <= 16 * within;
                if (end_of_one && end_of_other) continue;
                const Vec2d way = geom::direction_at(from, edge, meeting.one), other_way = geom::direction_at(start, next, meeting.other);
                const double sine = std::abs(way.x * other_way.y - way.y * other_way.x) / std::max(std::hypot(way.x, way.y) * std::hypot(other_way.x, other_way.y), 1e-300);
                if (sine > 1e-3) return true;
            }
            // The same stretch twice.
            const Vec2d middle = geom::point_at(from, edge, 0.5), other_middle = geom::point_at(start, next, 0.5);
            if (distance(middle, other_middle) <= within) return true;
        }
    return false;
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
    if (const std::string again = geom::text_of(*read); again != text || geom::names_of(*read) != names) {
        std::size_t at = 0;
        while (at < text.size() && at < again.size() && text[at] == again[at]) ++at;
        const std::size_t begin = text.rfind('A', at);
        return "differs: was " + text.substr(begin > 250 ? begin - 250 : 0, 400) + "\n        now " + again.substr(begin > 250 ? begin - 250 : 0, 400);
    }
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

struct Tally {
    std::size_t cases = 0, refused = 0, broken = 0, crossed = 0, off = 0, unbalanced = 0, lost = 0;
    double      worst = 0;  // of the area's distance from the polygons', as a share of what is left to them
};

void hold(const Region& one, const Region& other, double scale, Tally& tally, std::string_view what) {
    Vec2d low;
    const double size = extent(one, other, low), fine = 2e-5 * size;
    double length = 0;
    const double grid = 1e-8 * size;
    const auto first = flattened(one, low, fine, grid, length), second = flattened(other, low, fine, grid, length);
    const double left = length * (fine + grid) + 1e-9 * size * size;
    std::array<double, 4> area{};
    bool all = true;
    for (const Combine how : {Combine::unite, Combine::subtract, Combine::intersect, Combine::exclude}) {
        ++tally.cases;
        const auto out = geom::combine(one, other, how);
        const auto report = [&](std::string_view why) {
            if (tally.refused + tally.broken + tally.crossed + tally.off + tally.unbalanced + tally.lost <= 6) std::println("    {} {} at {:g}: {}", what, geom::name_of(how), scale, why);
        };
        if (!out) {
            ++tally.refused, all = false, report(out.error());
            continue;
        }
        if (const auto checked = geom::check(*out); !checked) ++tally.broken, report(checked.error());
        if (const std::string lost = round_trip(*out); !lost.empty()) ++tally.lost, report(lost);
        // (At the fineness `combine` tells places apart: a ten thousand millionth of the size.)
        if (crosses(*out, 1e-10 * size)) ++tally.crossed, report("two edges cross");
        area[static_cast<std::size_t>(how)] = geom::area(*out);
        const double reference = enclosed(first, second, how, geom::FillRule::even_odd, grid);
        const double apart = std::abs(area[static_cast<std::size_t>(how)] - reference);
        tally.worst = std::max(tally.worst, apart / left);
        if (apart > left) ++tally.off, report(std::format("area {:.12g}, the polygons' {:.12g}", area[static_cast<std::size_t>(how)], reference));
    }
    if (!all) return;
    // (Contours that cross themselves, as some of the curved ones here do, are measured as `combine` draws them.)
    const auto whole = [](const Region& region) {
        const auto drawn = geom::combine(region, {}, Combine::unite);
        return drawn ? geom::area(*drawn) : 0;
    };
    const double a = whole(one), b = whole(other), allowed = 1e-8 * size * size;
    const auto [unite, subtract, intersect, exclude] = area;
    if (std::abs(unite + intersect - a - b) > allowed || std::abs(subtract - (a - intersect)) > allowed || std::abs(exclude - (unite - intersect)) > allowed) {
        ++tally.unbalanced;
        if (tally.unbalanced <= 4) std::println("    {} at {:g}: the four ways do not add up: {} {} {} {} of {} {}", what, scale, unite, subtract, intersect, exclude, a, b);
    }
}

}  // namespace

static UTest cases{"mlibs.geom region and polygons", [] {

    "24,000 seeded cases agree with the polygons, stay closed and do not cross"_test = [] {
        const std::array<std::string_view, 10> kinds{"grid", "shared side", "one circle", "tangent circles", "through a corner", "near parallel", "the same again", "touching holes", "general", "again"};
        const std::array<double, 7> scales{1e-3, 1e-2, 0.37, 1, 25, 1e3, 1e4};
        std::array<Tally, 10> tallies;
        for (int round = 0; round < 6000; ++round) {
            Random random{{static_cast<std::uint64_t>(round) * 0x2545f4914f6cdd1dull + 12345}};
            const int kind = round % 10;
            auto [one, other] = pair_of(kind, random);
            const double scale = scales[static_cast<std::size_t>(random.below(7))];
            const Vec2d shift = random.below(3) == 0 ? Vec2d{random.between(-20, 20) * scale, random.between(-20, 20) * scale} : Vec2d{};
            const Region first = moved(one, scale, shift), second = moved(other, scale, shift);
            if (!geom::check(first) || !geom::check(second)) continue;
            for (const Region* given : {&first, &second})
                if (const std::string lost = round_trip(*given); !lost.empty() && ++tallies[static_cast<std::size_t>(kind)].lost <= 2) std::println("    given: {}", lost);
            hold(first, second, scale, tallies[static_cast<std::size_t>(kind)], std::format("{} #{}", kinds[static_cast<std::size_t>(kind)], round));
        }
        Tally all;
        for (std::size_t kind = 0; kind < 10; ++kind) {
            const Tally& tally = tallies[kind];
            std::println("    {:<18} {:>5} cases: {} refused, {} open, {} crossing, {} off the polygons, {} not adding up, {} not the same as text; {:.3f} of what is left to them", kinds[kind], tally.cases, tally.refused, tally.broken, tally.crossed,
                         tally.off, tally.unbalanced, tally.lost, tally.worst);
            all.cases += tally.cases, all.refused += tally.refused, all.broken += tally.broken, all.crossed += tally.crossed, all.off += tally.off, all.unbalanced += tally.unbalanced, all.lost += tally.lost;
        }
        expect(all.cases >= 20000u) << all.cases;
        expect(eq(all.refused, std::size_t{0}));
        expect(eq(all.broken, std::size_t{0}));
        expect(eq(all.crossed, std::size_t{0}));
        expect(eq(all.off, std::size_t{0}));
        expect(eq(all.unbalanced, std::size_t{0}));
        expect(eq(all.lost, std::size_t{0}));
    };

    "beside Skia's PathOps: the same cases, the areas against the polygons"_test = [] {
        const std::filesystem::path file = std::filesystem::path(std::source_location::current().file_name()).parent_path() / "data" / "pathops.json";
        std::ifstream in(file, std::ios::binary);
        const std::string text{std::istreambuf_iterator<char>(in), {}};
        const auto document = mlibs::json::Document::parse(text, "pathops.json");
        expect(document.has_value()) << (document ? "" : document.error().text());
        if (!document) return;
        double ours_worst = 0, theirs_worst = 0;
        std::size_t cases = 0;
        for (const auto& item : document->root()["cases"].items()) {
            const auto words = [&](std::string_view key) { return item[key].text().value_or(""); };
            const auto rule_of = [&](std::string_view key) { return words(key) == "evenodd" ? geom::FillRule::even_odd : geom::FillRule::nonzero; };
            const auto how = geom::combine_named(words("op"));
            const auto drawn = [&](std::string_view key, geom::FillRule rule) {
                const auto path = geom::parse_path_data(words(key));
                return path ? geom::region_of(path->view(), rule) : std::unexpected(path.error().message);
            };
            const auto first = drawn("first", rule_of("rule")), second = drawn("second", rule_of("rule"));
            const auto theirs = words("result").empty() ? std::expected<Region, std::string>{} : drawn("result", rule_of("result_rule"));  // (nothing is written for nothing)
            expect(first && second && theirs && how) << words("name") << words("op");
            if (!first || !second || !theirs || !how) continue;
            const auto ours = geom::combine(*first, *second, *how);
            expect(ours.has_value()) << words("name") << (ours ? "" : ours.error());
            if (!ours) continue;
            Vec2d low;
            double length = 0;
            const double size = extent(*first, *second, low), fine = 1e-7 * size, grid = 1e-9 * size;
            const auto one = flattened(*first, low, fine, grid, length), other = flattened(*second, low, fine, grid, length);
            const double truth = enclosed(one, other, *how, geom::FillRule::even_odd, grid), scale = std::max(truth, 1.0);
            const double our_error = std::abs(geom::area(*ours) - truth) / scale, their_error = std::abs(geom::area(*theirs) - truth) / scale;
            ours_worst = std::max(ours_worst, our_error), theirs_worst = std::max(theirs_worst, their_error);
            expect(our_error <= (length * (fine + grid) + 1e-9 * size * size) / scale) << std::format("{} {} {}: off by {:.3e}, PathOps by {:.3e}", words("name"), words("op"), words("rule"), our_error, their_error);
            ++cases;
        }
        expect(eq(cases, std::size_t{64}));
        std::println("  {} cases: the worst relative error of the area {:.3e}, PathOps {:.3e}", cases, ours_worst, theirs_worst);
    };
}};
