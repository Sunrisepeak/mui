// mlibs.geom's constrained triangulation (`:region_triangles`): the places joined from left to right to what those before
// them make, the sides turned until no triangle's circle holds a neighbour's far corner (Lawson), each given side brought in
// by turning those that cross it (Sloan), and further places put in one at a time.
module mlibs.geom.api;

import std;
import mlibs.math;
import :region_triangles;

namespace mlibs::geom::triangles {

namespace {

// The sum of two numbers and what rounding left out (Knuth).
std::pair<double, double> two_sum(double one, double other) noexcept {
    const double sum = one + other, back = sum - one;
    return {sum, (one - (sum - back)) + (other - back)};
}
// Twice the area of the three places, above 0 counter-clockwise, its sign exact: by plain arithmetic where that is surely right, else
// as an exact sum of the six products' two parts each (Shewchuk's expansions).
double orient(Vec2d first, Vec2d second, Vec2d third) noexcept {
    const double left = (first.x - third.x) * (second.y - third.y), right = (first.y - third.y) * (second.x - third.x), plain = left - right;
    if (std::abs(plain) > 3.3306690738754716e-16 * (std::abs(left) + std::abs(right))) return plain;
    const std::array<std::pair<double, double>, 6> factors{{{first.x, second.y}, {first.x, -third.y}, {second.x, third.y}, {second.x, -first.y}, {third.x, first.y}, {third.x, -second.y}}};
    std::array<double, 24> sum{};
    std::size_t count = 0;
    const auto add = [&](double value) {
        std::size_t kept = 0;
        for (std::size_t at = 0; at < count; ++at) {
            const auto [total, lost] = two_sum(value, sum[at]);
            value = total;
            if (lost != 0) sum[kept++] = lost;
        }
        sum[kept++] = value;
        count = kept;
    };
    for (const auto& [one, other] : factors) {
        const double product = one * other;
        add(std::fma(one, other, -product));
        add(product);
    }
    return count ? sum[count - 1] : 0;
}
// Whether `inside` is within the circle of the three (counter-clockwise), by more than rounding.
bool in_circle(Vec2d first, Vec2d second, Vec2d third, Vec2d inside) noexcept {
    const Vec2d to_first = first - inside, to_second = second - inside, to_third = third - inside;
    const auto square = [](Vec2d way) { return way.x * way.x + way.y * way.y; };
    const double one = square(to_first) * (to_second.x * to_third.y - to_second.y * to_third.x), two = square(to_second) * (to_first.x * to_third.y - to_first.y * to_third.x), three = square(to_third) * (to_first.x * to_second.y - to_first.y * to_second.x);
    return one - two + three > 1e-12 * (std::abs(one) + std::abs(two) + std::abs(three));
}

}  // namespace

Mesh::Mesh(std::vector<Vec2d> places) : places_(std::move(places)), at_(places_.size(), -1) {
    std::vector<std::int32_t> order(places_.size());
    std::ranges::iota(order, 0);
    std::ranges::sort(order, [&](std::int32_t one, std::int32_t other) {
        const Vec2d left = places_[static_cast<std::size_t>(one)], right = places_[static_cast<std::size_t>(other)];
        return left.x != right.x ? left.x < right.x : left.y < right.y;
    });
    const auto place = [&](std::int32_t which) { return places_[static_cast<std::size_t>(which)]; };
    std::size_t off = 2;
    while (off < order.size() && orient(place(order[0]), place(order[1]), place(order[off])) == 0) ++off;
    if (off >= order.size()) return;  // all on one line: nothing has room

    // The hull, counter-clockwise: for each place its next and the one before, and the triangle and side of the step on from it.
    std::vector<std::int32_t> next(places_.size(), -1), before(places_.size(), -1);
    std::vector<std::pair<std::int32_t, std::int32_t>> outer(places_.size(), {-1, -1});
    const auto add = [&](std::int32_t first, std::int32_t second, std::int32_t third) {
        const auto which = static_cast<std::int32_t>(triangles_.size());
        triangles_.push_back({{first, second, third}, {-1, -1, -1}, {0, 0, 0}, {false, false, false}});
        at_[static_cast<std::size_t>(first)] = at_[static_cast<std::size_t>(second)] = at_[static_cast<std::size_t>(third)] = which;
        return which;
    };
    const auto join = [&](std::int32_t one, std::int32_t side, std::int32_t other, std::int32_t other_side) {
        triangles_[static_cast<std::size_t>(one)].across[static_cast<std::size_t>(side)] = other;
        triangles_[static_cast<std::size_t>(other)].across[static_cast<std::size_t>(other_side)] = one;
    };
    // The first place off the line, joined to each step of the line before it.
    const std::int32_t apex = order[off];
    const bool turned = orient(place(order[0]), place(order[1]), place(apex)) < 0;
    std::vector<std::int32_t> line(order.begin(), order.begin() + static_cast<std::ptrdiff_t>(off));
    if (turned) std::ranges::reverse(line);  // so that the apex is on its left
    std::int32_t previous = -1;
    for (std::size_t at = 0; at + 1 < line.size(); ++at) {
        const std::int32_t which = add(line[at], line[at + 1], apex);
        if (previous >= 0) join(previous, 0, which, 1);  // previous's side opposite its first corner: b → apex
        next[static_cast<std::size_t>(line[at])] = line[at + 1], outer[static_cast<std::size_t>(line[at])] = {which, 2};
        previous = which;
    }
    next[static_cast<std::size_t>(line.back())] = apex, outer[static_cast<std::size_t>(line.back())] = {previous, 0};
    next[static_cast<std::size_t>(apex)] = line.front(), outer[static_cast<std::size_t>(apex)] = {0, 1};
    for (std::size_t which = 0; which < places_.size(); ++which)
        if (next[which] >= 0) before[static_cast<std::size_t>(next[which])] = static_cast<std::int32_t>(which);

    std::int32_t newest = apex;
    for (std::size_t at = off + 1; at < order.size(); ++at) {
        const std::int32_t point = order[at];
        // The steps of the hull it sees: those about the newest place, one after another.
        const auto sees = [&](std::int32_t from) { return orient(place(from), place(next[static_cast<std::size_t>(from)]), place(point)) < 0; };
        std::int32_t first = newest;
        while (sees(before[static_cast<std::size_t>(first)])) first = before[static_cast<std::size_t>(first)];
        std::int32_t last = first;
        while (sees(last)) last = next[static_cast<std::size_t>(last)];
        if (first == last) {  // (it sees none about the newest: search all the way round)
            std::int32_t from = next[static_cast<std::size_t>(newest)];
            while (from != newest && !(sees(from) && !sees(before[static_cast<std::size_t>(from)]))) from = next[static_cast<std::size_t>(from)];
            first = last = from;
            while (sees(last)) last = next[static_cast<std::size_t>(last)];
        }
        std::int32_t made = -1, begun = -1;
        for (std::int32_t from = first; from != last;) {
            const std::int32_t to = next[static_cast<std::size_t>(from)];
            const auto [old, side] = outer[static_cast<std::size_t>(from)];
            // The new triangle on the step's far side: to → from → point.
            const std::int32_t which = add(to, from, point);
            join(which, 2, old, side);
            if (made >= 0) join(which, 0, made, 1);
            else begun = which;
            made = which;
            from = to;
        }
        for (std::int32_t from = next[static_cast<std::size_t>(first)]; from != last;) {
            const std::int32_t to = next[static_cast<std::size_t>(from)];
            next[static_cast<std::size_t>(from)] = before[static_cast<std::size_t>(from)] = -1;
            from = to;
        }
        next[static_cast<std::size_t>(first)] = point, before[static_cast<std::size_t>(point)] = first;
        next[static_cast<std::size_t>(point)] = last, before[static_cast<std::size_t>(last)] = point;
        outer[static_cast<std::size_t>(first)] = {begun, 0};  // from `first` to point: the side opposite `to` of the first made
        outer[static_cast<std::size_t>(point)] = {made, 1};   // from point to `last`: the side opposite `from` of the last
        newest = point;
    }
    std::vector<std::pair<std::int32_t, std::int32_t>> sides;
    for (std::int32_t which = 0; which < static_cast<std::int32_t>(triangles_.size()); ++which)
        for (std::int32_t side = 0; side < 3; ++side) sides.push_back({which, side});
    settle(sides);
}

std::int32_t Mesh::corner_at(std::int32_t triangle, std::int32_t place) const noexcept {
    const auto& corner = triangles_[static_cast<std::size_t>(triangle)].corner;
    return corner[0] == place ? 0 : corner[1] == place ? 1 : 2;
}
std::int32_t Mesh::side_toward(std::int32_t triangle, std::int32_t neighbour) const noexcept {
    const auto& across = triangles_[static_cast<std::size_t>(triangle)].across;
    return across[0] == neighbour ? 0 : across[1] == neighbour ? 1 : 2;
}
void Mesh::relink(std::int32_t triangle, std::int32_t was, std::int32_t is) noexcept {
    if (triangle >= 0) triangles_[static_cast<std::size_t>(triangle)].across[static_cast<std::size_t>(side_toward(triangle, was))] = is;
}

// Whether the two triangles on a side make a four-cornered shape that the other diagonal cuts too.
bool Mesh::may_flip(std::int32_t triangle, std::int32_t side) const noexcept {
    const Triangle& one = triangles_[static_cast<std::size_t>(triangle)];
    const std::int32_t other = one.across[static_cast<std::size_t>(side)];
    if (other < 0) return false;
    const Triangle& two = triangles_[static_cast<std::size_t>(other)];
    const Vec2d apex = places_[static_cast<std::size_t>(one.corner[static_cast<std::size_t>(side)])], left = places_[static_cast<std::size_t>(one.corner[static_cast<std::size_t>((side + 1) % 3)])],
                right = places_[static_cast<std::size_t>(one.corner[static_cast<std::size_t>((side + 2) % 3)])], far = places_[static_cast<std::size_t>(two.corner[static_cast<std::size_t>(side_toward(other, triangle))])];
    return orient(apex, left, far) > 0 && orient(far, right, apex) > 0;
}

// Two triangles on a side, `apex left right` and `far right left`, become `apex left far` and `far right apex`.
void Mesh::flip(std::int32_t triangle, std::int32_t side) noexcept {
    const Triangle one = triangles_[static_cast<std::size_t>(triangle)];
    const std::int32_t other = one.across[static_cast<std::size_t>(side)];
    const Triangle two = triangles_[static_cast<std::size_t>(other)];
    const auto i = static_cast<std::size_t>(side), j = static_cast<std::size_t>(side_toward(other, triangle));
    const std::int32_t apex = one.corner[i], left = one.corner[(i + 1) % 3], right = one.corner[(i + 2) % 3], far = two.corner[j];
    const std::size_t across_right = (i + 1) % 3, across_left = (i + 2) % 3, across_before = (j + 1) % 3, across_after = (j + 2) % 3;
    triangles_[static_cast<std::size_t>(triangle)] = {{apex, left, far}, {two.across[across_before], other, one.across[across_left]}, {two.given[across_before], 0, one.given[across_left]}, {two.kept[across_before], false, one.kept[across_left]}};
    triangles_[static_cast<std::size_t>(other)] = {{far, right, apex}, {one.across[across_right], triangle, two.across[across_after]}, {one.given[across_right], 0, two.given[across_after]}, {one.kept[across_right], false, two.kept[across_after]}};
    relink(two.across[across_before], other, triangle);
    relink(one.across[across_right], triangle, other);
    at_[static_cast<std::size_t>(apex)] = at_[static_cast<std::size_t>(left)] = triangle;
    at_[static_cast<std::size_t>(far)] = at_[static_cast<std::size_t>(right)] = other;
}

// Sides not given turned until none has the far corner within the near triangle's circle.
void Mesh::settle(std::vector<std::pair<std::int32_t, std::int32_t>>& sides) {
    std::size_t turns = places_.size() * places_.size() + 64 * places_.size() + 64;  // (a guard rounding cannot pass)
    while (!sides.empty() && turns) {
        const auto [triangle, side] = sides.back();
        sides.pop_back();
        const Triangle& one = triangles_[static_cast<std::size_t>(triangle)];
        const std::int32_t other = one.across[static_cast<std::size_t>(side)];
        if (other < 0 || one.kept[static_cast<std::size_t>(side)]) continue;
        const std::int32_t far = triangles_[static_cast<std::size_t>(other)].corner[static_cast<std::size_t>(side_toward(other, triangle))];
        if (!in_circle(places_[static_cast<std::size_t>(one.corner[0])], places_[static_cast<std::size_t>(one.corner[1])], places_[static_cast<std::size_t>(one.corner[2])], places_[static_cast<std::size_t>(far)]))
            continue;
        if (!may_flip(triangle, side)) continue;
        flip(triangle, side);
        --turns;
        sides.insert(sides.end(), {{triangle, 0}, {triangle, 2}, {other, 0}, {other, 2}});
    }
}

// The triangle and side whose side is from `from` to `to`, going round `from`; −1: there is none.
std::pair<std::int32_t, std::int32_t> Mesh::side_of(std::int32_t from, std::int32_t to) const noexcept {
    const std::int32_t start = at_[static_cast<std::size_t>(from)];
    for (const int way : {1, 2}) {
        std::int32_t triangle = start;
        for (std::size_t steps = 0; triangle >= 0 && steps <= triangles_.size(); ++steps) {
            const std::int32_t corner = corner_at(triangle, from);
            const Triangle& one = triangles_[static_cast<std::size_t>(triangle)];
            for (const std::int32_t offset : {1, 2}) {
                const std::int32_t far = (corner + offset) % 3, side = (corner + 3 - offset) % 3;
                if (one.corner[static_cast<std::size_t>(far)] == to) return {triangle, side};
            }
            // Round the place to the triangle on one of its two sides.
            triangle = one.across[static_cast<std::size_t>((corner + way) % 3)];
            if (triangle == start) break;
        }
    }
    return {-1, -1};
}

bool Mesh::keep(std::int32_t from, std::int32_t to) {
    if (triangles_.empty() || from == to) return true;
    const Vec2d begin = places_[static_cast<std::size_t>(from)], end = places_[static_cast<std::size_t>(to)];
    const auto mark = [&](std::int32_t triangle, std::int32_t side) {
        Triangle& one = triangles_[static_cast<std::size_t>(triangle)];
        const std::int32_t other = one.across[static_cast<std::size_t>(side)];
        one.kept[static_cast<std::size_t>(side)] = true, one.given[static_cast<std::size_t>(side)] ^= 1;
        if (other >= 0) {
            Triangle& two = triangles_[static_cast<std::size_t>(other)];
            const auto back = static_cast<std::size_t>(side_toward(other, triangle));
            two.kept[back] = true, two.given[back] ^= 1;
        }
    };
    if (const auto [triangle, side] = side_of(from, to); triangle >= 0) {
        mark(triangle, side);
        return true;
    }
    // Round `from` to the triangle the side leaves it through: the one whose other two corners it passes between.
    std::int32_t start = -1;
    {
        const std::int32_t first = at_[static_cast<std::size_t>(from)];
        for (const int way : {1, 2}) {
            std::int32_t triangle = first;
            for (std::size_t steps = 0; start < 0 && triangle >= 0 && steps <= triangles_.size(); ++steps) {
                const std::int32_t corner = corner_at(triangle, from);
                const Triangle& one = triangles_[static_cast<std::size_t>(triangle)];
                const std::int32_t first_corner = one.corner[static_cast<std::size_t>((corner + 1) % 3)], second_corner = one.corner[static_cast<std::size_t>((corner + 2) % 3)];
                for (const std::int32_t on : {first_corner, second_corner}) {
                    const Vec2d place = places_[static_cast<std::size_t>(on)];
                    const double onward = (place.x - begin.x) * (end.x - begin.x) + (place.y - begin.y) * (end.y - begin.y);
                    if (orient(begin, end, place) == 0 && onward > 0 && onward < (end.x - begin.x) * (end.x - begin.x) + (end.y - begin.y) * (end.y - begin.y))
                        return keep(from, on) && keep(on, to);  // through a place on it
                }
                if (orient(begin, places_[static_cast<std::size_t>(first_corner)], end) > 0 && orient(begin, places_[static_cast<std::size_t>(second_corner)], end) < 0) start = triangle;
                triangle = one.across[static_cast<std::size_t>((corner + way) % 3)];
                if (triangle == first) break;
            }
            if (start >= 0) break;
        }
    }
    if (start < 0) return false;
    // The sides it crosses, one after another.
    std::deque<std::pair<std::int32_t, std::int32_t>> crossed;  // as pairs of places: turning moves them between triangles
    std::int32_t triangle = start, side = corner_at(start, from);
    for (std::size_t steps = 0; steps <= triangles_.size(); ++steps) {
        const Triangle& one = triangles_[static_cast<std::size_t>(triangle)];
        const std::int32_t first_corner = one.corner[static_cast<std::size_t>((side + 1) % 3)], second_corner = one.corner[static_cast<std::size_t>((side + 2) % 3)];
        if (one.kept[static_cast<std::size_t>(side)]) return false;  // it crosses one given before
        crossed.emplace_back(first_corner, second_corner);
        const std::int32_t next = one.across[static_cast<std::size_t>(side)];
        if (next < 0) return false;
        const std::int32_t far_side = side_toward(next, triangle), far = triangles_[static_cast<std::size_t>(next)].corner[static_cast<std::size_t>(far_side)];
        if (far == to) break;
        const Vec2d place = places_[static_cast<std::size_t>(far)];
        const double where = orient(begin, end, place);
        if (where == 0) return keep(from, far) && keep(far, to);
        // Out through the side opposite the corner that is on the same side of the given one as the far one.
        const std::int32_t same = (orient(begin, end, places_[static_cast<std::size_t>(first_corner)]) > 0) == (where > 0) ? first_corner : second_corner;
        triangle = next;
        side = corner_at(next, same);
    }
    // Turned away, until none crosses.
    std::vector<std::pair<std::int32_t, std::int32_t>> made;
    std::size_t turns = 16 * crossed.size() * crossed.size() + 64;
    while (!crossed.empty()) {
        if (!turns--) return false;
        const auto [first_corner, second_corner] = crossed.front();
        crossed.pop_front();
        const auto [at, its] = side_of(first_corner, second_corner);
        if (at < 0) continue;
        if (!may_flip(at, its)) {
            crossed.emplace_back(first_corner, second_corner);
            continue;
        }
        flip(at, its);
        const std::int32_t tip = triangles_[static_cast<std::size_t>(at)].corner[0], other_tip = triangles_[static_cast<std::size_t>(at)].corner[2];
        const Vec2d first = places_[static_cast<std::size_t>(tip)], second = places_[static_cast<std::size_t>(other_tip)];
        const bool still = tip != from && other_tip != from && tip != to && other_tip != to && orient(begin, end, first) * orient(begin, end, second) < 0 && orient(first, second, begin) * orient(first, second, end) < 0;
        if (still) crossed.emplace_back(tip, other_tip);
        else made.emplace_back(tip, other_tip);
    }
    const auto [there, its] = side_of(from, to);
    if (there < 0) return false;
    mark(there, its);
    std::vector<std::pair<std::int32_t, std::int32_t>> sides;
    for (const auto& [first_corner, second_corner] : made)
        if (const auto [at, side_at] = side_of(first_corner, second_corner); at >= 0) sides.emplace_back(at, side_at);
    settle(sides);
    return true;
}

void Mesh::insert(Vec2d place) {
    if (triangles_.empty()) return;
    // Walk to the triangle it is in.
    std::int32_t triangle = std::min<std::int32_t>(last_, static_cast<std::int32_t>(triangles_.size()) - 1);
    std::int32_t on = -1;
    for (std::size_t steps = 0;; ++steps) {
        if (steps > triangles_.size()) return;
        const Triangle& one = triangles_[static_cast<std::size_t>(triangle)];
        std::int32_t out = -1;
        on = -1;
        for (std::int32_t side = 0; side < 3 && out < 0; ++side) {
            const double where = orient(places_[static_cast<std::size_t>(one.corner[static_cast<std::size_t>((side + 1) % 3)])], places_[static_cast<std::size_t>(one.corner[static_cast<std::size_t>((side + 2) % 3)])], place);
            if (where < 0) out = side;
            else if (where == 0) on = side;
        }
        if (out < 0) break;
        triangle = one.across[static_cast<std::size_t>(out)];
        if (triangle < 0) return;
    }
    last_ = triangle;
    const Triangle one = triangles_[static_cast<std::size_t>(triangle)];
    for (const std::int32_t corner : one.corner)
        if (places_[static_cast<std::size_t>(corner)] == place) return;
    if (on >= 0) return;  // on a side: left out, rather than cut two
    const auto point = static_cast<std::int32_t>(places_.size());
    places_.push_back(place);
    at_.push_back(triangle);
    const auto [first_of, second_of, third_of] = one.corner;
    const auto after = static_cast<std::int32_t>(triangles_.size()), last = after + 1;
    // Three about the point, each keeping one side of the triangle it cuts.
    triangles_[static_cast<std::size_t>(triangle)] = {{point, second_of, third_of}, {one.across[0], after, last}, {one.given[0], 0, 0}, {one.kept[0], false, false}};
    triangles_.push_back({{point, third_of, first_of}, {one.across[1], last, triangle}, {one.given[1], 0, 0}, {one.kept[1], false, false}});
    triangles_.push_back({{point, first_of, second_of}, {one.across[2], triangle, after}, {one.given[2], 0, 0}, {one.kept[2], false, false}});
    relink(one.across[1], triangle, after);
    relink(one.across[2], triangle, last);
    at_[static_cast<std::size_t>(first_of)] = after, at_[static_cast<std::size_t>(second_of)] = triangle, at_[static_cast<std::size_t>(third_of)] = after;
    std::vector<std::pair<std::int32_t, std::int32_t>> sides{{triangle, 0}, {after, 0}, {last, 0}};
    settle(sides);
}

std::vector<bool> Mesh::inside() const {
    std::vector<bool> out(triangles_.size(), false), seen(triangles_.size(), false);
    std::vector<std::int32_t> open;
    for (std::size_t which = 0; which < triangles_.size(); ++which)
        for (std::size_t side = 0; side < 3; ++side)
            if (triangles_[which].across[side] < 0 && !seen[which]) {
                seen[which] = true;
                out[which] = triangles_[which].given[side] != 0;
                open.push_back(static_cast<std::int32_t>(which));
            }
    while (!open.empty()) {
        const auto which = static_cast<std::size_t>(open.back());
        open.pop_back();
        for (std::size_t side = 0; side < 3; ++side) {
            const std::int32_t next = triangles_[which].across[side];
            if (next < 0 || seen[static_cast<std::size_t>(next)]) continue;
            seen[static_cast<std::size_t>(next)] = true;
            out[static_cast<std::size_t>(next)] = out[which] != (triangles_[which].given[side] != 0);
            open.push_back(next);
        }
    }
    return out;
}

}  // namespace mlibs::geom::triangles
