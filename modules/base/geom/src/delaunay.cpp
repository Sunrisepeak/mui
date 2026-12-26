module mlibs.geom.api;

import std;
import mlibs.math;
import mlibs.message;

namespace mlibs::geom {

namespace {

using Triangle = std::array<std::uint32_t, 3>;

// Twice the area of the triangle, above 0 where it goes round counter-clockwise.
double turn(Vec2 one, Vec2 two, Vec2 three) noexcept {
    return (static_cast<double>(two.x) - one.x) * (static_cast<double>(three.y) - one.y) - (static_cast<double>(two.y) - one.y) * (static_cast<double>(three.x) - one.x);
}

// Whether `inside` is within the circle through a triangle that goes round counter-clockwise, by more than rounding:
// of four points on one circle neither way of cutting them is better, and the one there is is kept.
bool in_circle(Vec2 one, Vec2 two, Vec2 three, Vec2 inside) noexcept {
    const auto from = [&](Vec2 point) { return std::array<double, 2>{static_cast<double>(point.x) - inside.x, static_cast<double>(point.y) - inside.y}; };
    const std::array<double, 2> a = from(one), b = from(two), c = from(three);
    const auto far = [](const std::array<double, 2>& each) { return each[0] * each[0] + each[1] * each[1]; };
    const double first = far(a) * (b[0] * c[1] - b[1] * c[0]), second = far(b) * (a[0] * c[1] - a[1] * c[0]), third = far(c) * (a[0] * b[1] - a[1] * b[0]);
    return first - second + third > 1e-12 * (std::abs(first) + std::abs(second) + std::abs(third));
}

}  // namespace

std::expected<Delaunay, std::string> Delaunay::of(std::span<const Vec2> points) {
    if (points.empty()) return std::unexpected(std::string("no points to join"));
    for (std::size_t each = 0; each < points.size(); ++each)
        if (!std::isfinite(points[each].x) || !std::isfinite(points[each].y)) return std::unexpected(mlibs::message::format("point {} is not a number", each));
    // From left to right (and up, on one upright): each point then is outside what those before it make.
    std::vector<std::uint32_t> order(points.size());
    std::iota(order.begin(), order.end(), 0u);
    std::ranges::stable_sort(order, [&](std::uint32_t one, std::uint32_t other) {
        return points[one].x != points[other].x ? points[one].x < points[other].x : points[one].y < points[other].y;
    });
    for (std::size_t each = 1; each < order.size(); ++each)
        if (points[order[each - 1]] == points[order[each]])
            return std::unexpected(mlibs::message::format("points {} and {} are at one place", std::min(order[each - 1], order[each]), std::max(order[each - 1], order[each])));

    Delaunay out;
    out.points_.assign(points.begin(), points.end());
    const auto of = [&](std::uint32_t point) { return points[point]; };
    // The first point off the line of those before it makes the first triangles with them.
    std::size_t off = 2;
    while (off < order.size() && turn(of(order[0]), of(order[1]), of(order[off])) == 0) ++off;
    if (off >= order.size()) {
        for (std::size_t each = 1; each < order.size(); ++each) out.edge_.push_back({order[each - 1], order[each]});
        return out;
    }
    std::vector<std::uint32_t> around(order.begin(), order.begin() + static_cast<std::ptrdiff_t>(off));  // the edge, counter-clockwise
    if (turn(of(order[0]), of(order[1]), of(order[off])) < 0) std::ranges::reverse(around);
    for (std::size_t each = 1; each < around.size(); ++each) out.triangles_.push_back({around[each - 1], around[each], order[off]});
    around.push_back(order[off]);
    // Every other point, to each piece of the edge it sees.
    for (std::size_t next = off + 1; next < order.size(); ++next) {
        const std::uint32_t point = order[next];
        std::vector<std::uint32_t> after;
        bool placed = false;
        const auto sees = [&](std::size_t piece) { return turn(of(around[piece]), of(around[(piece + 1) % around.size()]), of(point)) < 0; };
        for (std::size_t piece = 0; piece < around.size(); ++piece) {
            const bool before = sees((piece + around.size() - 1) % around.size()), here = sees(piece);
            if (here) out.triangles_.push_back({around[(piece + 1) % around.size()], around[piece], point});
            if (!(before && here)) after.push_back(around[piece]);  // between two pieces seen: inside now
            if (here && !before) after.push_back(point), placed = true;
        }
        if (placed) around = std::move(after);
    }
    for (std::size_t piece = 0; piece < around.size(); ++piece) out.edge_.push_back({around[piece], around[(piece + 1) % around.size()]});

    // Two triangles across an edge whose far corner is in the other's circle are cut the other way, until none is.
    // Each cut raises the least of the angles, so it ends; the bound is a guard for what rounding might turn about.
    for (std::size_t round = 0; round < points.size() * points.size() + 1; ++round) {
        std::map<std::array<std::uint32_t, 2>, std::array<std::size_t, 2>> sides;  // an edge (as its triangle goes round): the triangle, the corner across
        for (std::size_t which = 0; which < out.triangles_.size(); ++which)
            for (std::size_t corner = 0; corner < 3; ++corner) sides[{out.triangles_[which][corner], out.triangles_[which][(corner + 1) % 3]}] = {which, (corner + 2) % 3};
        std::vector<bool> changed(out.triangles_.size());
        bool cut = false;
        for (const auto& [side, mine] : sides) {
            const auto across = sides.find({side[1], side[0]});
            if (side[0] > side[1] || across == sides.end() || changed[mine[0]] || changed[across->second[0]]) continue;
            Triangle& one = out.triangles_[mine[0]];
            Triangle& other = out.triangles_[across->second[0]];
            const std::uint32_t near = one[mine[1]], far = other[across->second[1]];
            if (!in_circle(of(side[0]), of(side[1]), of(near), of(far)) || turn(of(near), of(side[0]), of(far)) <= 0 || turn(of(far), of(side[1]), of(near)) <= 0) continue;
            one = {near, side[0], far}, other = {far, side[1], near};
            changed[mine[0]] = changed[across->second[0]] = true, cut = true;
        }
        if (!cut) break;
    }
    return out;
}

Delaunay::Place Delaunay::place(Vec2 at) const noexcept {
    // The points with a share, the others left out.
    const auto kept = [](std::span<const std::uint32_t> points, std::span<const double> shares) {
        Place place;
        for (std::size_t each = 0; each < points.size(); ++each)
            if (shares[each] > 0) place.points[place.count] = points[each], place.shares[place.count++] = shares[each];
        return place;
    };
    if (points_.size() == 1) return {.points = {0}, .shares = {1}, .count = 1};
    for (const Triangle& triangle : triangles_) {
        const Vec2 one = points_[triangle[0]], two = points_[triangle[1]], three = points_[triangle[2]];
        const double whole = turn(one, two, three), first = turn(two, three, at), second = turn(three, one, at), third = turn(one, two, at);
        if (whole <= 0 || first < 0 || second < 0 || third < 0) continue;
        const double to_second = second / whole, to_third = third / whole;
        return kept(triangle, std::array{std::max(0.0, 1 - to_second - to_third), to_second, to_third});
    }
    // Outside (or in the hair between two triangles' roundings): the nearest place on the edges.
    double nearest = std::numeric_limits<double>::max(), share = 0;
    std::array<std::uint32_t, 2> best{};
    const auto try_piece = [&](std::uint32_t from, std::uint32_t to) {
        const double x = static_cast<double>(points_[to].x) - points_[from].x, y = static_cast<double>(points_[to].y) - points_[from].y;
        const double to_x = static_cast<double>(at.x) - points_[from].x, to_y = static_cast<double>(at.y) - points_[from].y;
        const double along = std::clamp((to_x * x + to_y * y) / (x * x + y * y), 0.0, 1.0);
        const double off_x = to_x - along * x, off_y = to_y - along * y, off = off_x * off_x + off_y * off_y;
        if (off < nearest) nearest = off, share = along, best = {from, to};
    };
    for (const auto& piece : edge_) try_piece(piece[0], piece[1]);
    for (const Triangle& triangle : triangles_)
        for (std::size_t corner = 0; corner < 3; ++corner) try_piece(triangle[corner], triangle[(corner + 1) % 3]);
    return kept(best, std::array{1 - share, share});
}

}  // namespace mlibs::geom
