// mlibs.geom.api:region — the edges as curves, what a region is made of them, and what is measured on them.
module mlibs.geom.api;

import std;
import mlibs.math;
import mlibs.message;

namespace mlibs::geom {

namespace {

namespace det = mlibs::math::det;
constexpr double turn = det::two_pi;

double dot(Vec2d one, Vec2d other) noexcept { return one.x * other.x + one.y * other.y; }
double cross(Vec2d one, Vec2d other) noexcept { return one.x * other.y - one.y * other.x; }
double norm(Vec2d vector) noexcept { return std::sqrt(dot(vector, vector)); }
double apart(Vec2d one, Vec2d other) noexcept { return norm(other - one); }
bool finite(Vec2d place) noexcept { return std::isfinite(place.x) && std::isfinite(place.y); }
Vec2d mixed(Vec2d one, Vec2d other, double share) noexcept { return one + (other - one) * share; }

// An arc by its middle, its radius, the angle it begins at and how far it goes round (above 0 counter-clockwise).
struct Round {
    Vec2d  middle;
    double radius = 0, begin = 0, sweep = 0;
    [[nodiscard]] Vec2d at(double t) const noexcept {
        const double angle = begin + t * sweep;
        return middle + Vec2d{det::cos(angle), det::sin(angle)} * radius;
    }
    // Where on it an angle is, by its `t`; above 1: the angle is not one of its.
    [[nodiscard]] double parameter(Vec2d place) const noexcept {
        double gone = det::atan2(place.y - middle.y, place.x - middle.x) - begin;
        if (sweep > 0) {
            while (gone < 0) gone += turn;
            while (gone >= turn) gone -= turn;
        } else {
            while (gone > 0) gone -= turn;
            while (gone <= -turn) gone += turn;
        }
        return gone / sweep;
    }
};
Round round_of(Vec2d from, const Edge& edge) noexcept {
    Round out{edge.first, apart(from, edge.first), det::atan2(from.y - edge.first.y, from.x - edge.first.x), 0};
    if (edge.to == from) {
        out.sweep = edge.clockwise ? -turn : turn;
        return out;
    }
    out.sweep = det::atan2(edge.to.y - edge.first.y, edge.to.x - edge.first.x) - out.begin;
    if (!edge.clockwise && out.sweep <= 0) out.sweep += turn;
    if (edge.clockwise && out.sweep >= 0) out.sweep -= turn;
    return out;
}

// A Bézier's control points (a line's are its ends): `count` of them.
struct Bent {
    std::array<Vec2d, 4> at{};
    std::size_t          count = 2;
    [[nodiscard]] Vec2d place(double t) const noexcept {
        if (count == 1) return at[0];
        std::array<Vec2d, 4> work = at;
        for (std::size_t level = count - 1; level > 0; --level)
            for (std::size_t index = 0; index < level; ++index) work[index] = mixed(work[index], work[index + 1], t);
        return work[0];
    }
    [[nodiscard]] Bent derivative() const noexcept {
        Bent out;
        out.count = count - 1;
        for (std::size_t index = 0; index + 1 < count; ++index) out.at[index] = (at[index + 1] - at[index]) * static_cast<double>(count - 1);
        return out;
    }
    // Its two parts at `t` (de Casteljau).
    [[nodiscard]] std::pair<Bent, Bent> split(double t) const noexcept {
        std::array<Vec2d, 4> work = at;
        Bent left{{}, count}, right{{}, count};
        for (std::size_t level = count; level > 0; --level) {
            left.at[count - level] = work[0];
            right.at[level - 1] = work[level - 1];
            for (std::size_t index = 0; index + 1 < level; ++index) work[index] = mixed(work[index], work[index + 1], t);
        }
        return {left, right};
    }
};
Bent bent_of(Vec2d from, const Edge& edge) noexcept {
    switch (edge.kind) {
    case Edge::Kind::quadratic: return {{from, edge.first, edge.to}, 3};
    case Edge::Kind::cubic: return {{from, edge.first, edge.second, edge.to}, 4};
    case Edge::Kind::line:
    case Edge::Kind::arc: break;
    }
    return {{from, edge.to}, 2};
}

// Where a function that is below 0 at `low` and above at `high` is 0: Newton's steps from `t` while they stay between, a
// half of what is left where one does not; until a step moves nothing. `at(t)`: the value and its slope.
template <typename At>
double root_of(const At& at, double low, double high, double t) noexcept {
    for (int step = 0; step < 100; ++step) {
        const auto [value, slope] = at(t);
        if (value == 0) return t;
        (value < 0 ? low : high) = t;
        double next = slope > 0 ? t - value / slope : low;
        if (!(next > low && next < high)) next = (low + high) / 2;
        if (next == t || !(next > low && next < high)) return t;
        t = next;
    }
    return t;
}

// The parameter of a Bézier nearest a place: the best of even samples, then where the way to the place is square to the
// curve, between the samples beside it.
double nearest_on(const Bent& curve, Vec2d place) noexcept {
    const auto far = [&](double t) {
        const Vec2d off = curve.place(t) - place;
        return dot(off, off);
    };
    constexpr int samples = 32;
    int best = 0;
    double least = far(0);
    for (int sample = 1; sample <= samples; ++sample)
        if (const double here = far(static_cast<double>(sample) / samples); here < least) best = sample, least = here;
    const Bent first = curve.derivative(), second = first.derivative();
    const auto square = [&](double t) {
        const Vec2d off = curve.place(t) - place, way = first.place(t);
        return std::pair{dot(off, way), dot(way, way) + dot(off, second.place(t))};
    };
    const double at = static_cast<double>(best) / samples;
    double t = at;
    // Towards the side where it comes nearer still; at an end that way there is none.
    if (const double along = square(at).first; along > 0 && best > 0) t = root_of(square, static_cast<double>(best - 1) / samples, at, at);
    else if (along < 0 && best < samples) t = root_of(square, at, static_cast<double>(best + 1) / samples, at);
    if (far(t) > least) t = at;
    for (const double end : {0.0, 1.0})
        if (far(end) < far(t)) t = end;
    return t;
}

// A rising or falling stretch of a height: whether a level is crossed, counted +1 up and −1 down, its low end taken and its high end left.
int step(double begin, double end, double level) noexcept {
    if (begin <= level && level < end) return 1;
    if (end <= level && level < begin) return -1;
    return 0;
}
}  // namespace

// The crossings of the way to the right of `place` by one edge.
int edges::right_of(Vec2d from, const Edge& edge, Vec2d place) noexcept {
    switch (edge.kind) {
    case Edge::Kind::line: {
        const int counted = step(from.y, edge.to.y, place.y);
        if (!counted) return 0;
        return from.x + (place.y - from.y) / (edge.to.y - from.y) * (edge.to.x - from.x) > place.x ? counted : 0;
    }
    case Edge::Kind::arc: {
        // Cut at its top and its foot: each piece rises or falls, on one side of the middle.
        const double reach = apart(from, edge.first);
        if (place.x > edge.first.x + reach) return 0;
        if (place.x < edge.first.x - reach) return step(from.y, edge.to.y, place.y);
        const Round arc = round_of(from, edge);
        std::array<std::pair<double, double>, 4> cuts{{{0, from.y}}};  // where (by `t`) and how high
        std::size_t count = 1;
        const double quarter = det::half_pi;
        for (int which = -3; which <= 4; ++which) {
            const double angle = quarter + det::pi * which, t = (angle - arc.begin) / arc.sweep;
            if (t > 0 && t < 1 && count < 3) cuts[count++] = {t, arc.middle.y + (which % 2 == 0 ? arc.radius : -arc.radius)};
        }
        std::ranges::sort(cuts.begin() + 1, cuts.begin() + count);
        cuts[count++] = {1, edge.to.y};
        int out = 0;
        for (std::size_t piece = 0; piece + 1 < count; ++piece) {
            const int counted = step(cuts[piece].second, cuts[piece + 1].second, place.y);
            if (!counted) continue;
            const double up = place.y - arc.middle.y, across = std::sqrt(std::max(0.0, (arc.radius - up) * (arc.radius + up)));
            const bool right = det::cos(arc.begin + (cuts[piece].first + cuts[piece + 1].first) / 2 * arc.sweep) > 0;
            if (arc.middle.x + (right ? across : -across) > place.x) out += counted;
        }
        return out;
    }
    case Edge::Kind::quadratic:
    case Edge::Kind::cubic: break;
    }
    const Bent curve = bent_of(from, edge);
    // Every point of it to the right, or none: its ends tell.
    const auto beside = [&](const auto& way) { return std::all_of(curve.at.begin(), curve.at.begin() + static_cast<std::ptrdiff_t>(curve.count), way); };
    if (beside([&](Vec2d at) { return at.x > place.x; })) return step(from.y, edge.to.y, place.y);
    if (beside([&](Vec2d at) { return at.x <= place.x; })) return 0;
    const Bent slope = curve.derivative();
    // Cut where its height turns: the roots of the derivative's height, of the first or second degree.
    std::array<double, 4> cuts{0, 0, 0, 0};
    std::size_t count = 1;
    const auto take = [&](double t) {
        if (t > 0 && t < 1) cuts[count++] = t;
    };
    if (slope.count == 2) {
        const double begin = slope.at[0].y, end = slope.at[1].y;
        if (begin != end) take(begin / (begin - end));
    } else {
        const double a = slope.at[0].y - 2 * slope.at[1].y + slope.at[2].y, b = 2 * (slope.at[1].y - slope.at[0].y), c = slope.at[0].y;
        if (a == 0) {
            if (b != 0) take(-c / b);
        } else if (const double inside = b * b - 4 * a * c; inside > 0) {
            const double half = -0.5 * (b + (b < 0 ? -std::sqrt(inside) : std::sqrt(inside)));
            take(half / a);
            if (half != 0) take(c / half);
        }
    }
    std::ranges::sort(cuts.begin(), cuts.begin() + count);
    cuts[count++] = 1;
    int out = 0;
    for (std::size_t piece = 0; piece + 1 < count; ++piece) {
        const double low = cuts[piece], high = cuts[piece + 1];
        const double begin = piece == 0 ? from.y : curve.place(low).y, end = piece + 2 == count ? edge.to.y : curve.place(high).y;
        const int counted = step(begin, end, place.y);
        if (!counted) continue;
        const double way = begin < end ? 1 : -1;
        const double t = root_of([&](double at) { return std::pair{(curve.place(at).y - place.y) * way, slope.place(at).y * way}; }, low, high, (low + high) / 2);
        if (curve.place(t).x > place.x) out += counted;
    }
    return out;
}

namespace {

// What an edge adds to the integrals over a region, by Green's theorem: of ½(x dy − y dx), ½x² dy and −½y² dx.
struct Sums {
    double area = 0, x = 0, y = 0;
};
Sums sums_of(Vec2d from, const Edge& edge, Vec2d origin) noexcept {
    const Vec2d begin = from - origin, end = edge.to - origin;
    switch (edge.kind) {
    case Edge::Kind::line:
        return {cross(begin, end) / 2, (end.y - begin.y) * (begin.x * begin.x + begin.x * end.x + end.x * end.x) / 6, -(end.x - begin.x) * (begin.y * begin.y + begin.y * end.y + end.y * end.y) / 6};
    case Edge::Kind::arc: {
        const Round arc = round_of(from, edge);
        const Vec2d middle = arc.middle - origin, one = begin - middle, two = end - middle;
        const double square = arc.radius * arc.radius, up = two.y - one.y, across = two.x - one.x, both = two.x * two.y - one.x * one.y;
        const double up_cubed = two.y * two.y * two.y - one.y * one.y * one.y, across_cubed = two.x * two.x * two.x - one.x * one.x * one.x;
        return {(square * arc.sweep + middle.x * up - middle.y * across) / 2,
                (middle.x * middle.x * up + middle.x * (square * arc.sweep + both) + square * up - up_cubed / 3) / 2,
                (-middle.y * middle.y * across + middle.y * (square * arc.sweep - both) - square * across + across_cubed / 3) / 2};
    }
    case Edge::Kind::quadratic:
    case Edge::Kind::cubic: break;
    }
    // Polynomials of the eighth degree at most: Gauss's rule of five places is exact to the ninth.
    Bent curve = bent_of(from, edge);
    for (std::size_t index = 0; index < curve.count; ++index) curve.at[index] = curve.at[index] - origin;
    const Bent slope = curve.derivative();
    const double near = std::sqrt(5 - 2 * std::sqrt(10.0 / 7)) / 3, outer = std::sqrt(5 + 2 * std::sqrt(10.0 / 7)) / 3;
    const double near_weight = (322 + 13 * std::sqrt(70.0)) / 900, outer_weight = (322 - 13 * std::sqrt(70.0)) / 900;
    Sums out;
    for (const auto& [at, weight] : {std::pair{-outer, outer_weight}, std::pair{-near, near_weight}, std::pair{0.0, 128.0 / 225}, std::pair{near, near_weight}, std::pair{outer, outer_weight}}) {
        const double t = (at + 1) / 2;
        const Vec2d place = curve.place(t), way = slope.place(t);
        out.area += weight / 2 * cross(place, way) / 2;
        out.x += weight / 2 * place.x * place.x * way.y / 2;
        out.y -= weight / 2 * place.y * place.y * way.x / 2;
    }
    return out;
}

double speed_over(const Bent& slope, double begin, double end) noexcept {
    const double near = std::sqrt(5 - 2 * std::sqrt(10.0 / 7)) / 3, outer = std::sqrt(5 + 2 * std::sqrt(10.0 / 7)) / 3;
    const double near_weight = (322 + 13 * std::sqrt(70.0)) / 900, outer_weight = (322 - 13 * std::sqrt(70.0)) / 900;
    double sum = 0;
    for (const auto& [at, weight] : {std::pair{-outer, outer_weight}, std::pair{-near, near_weight}, std::pair{0.0, 128.0 / 225}, std::pair{near, near_weight}, std::pair{outer, outer_weight}})
        sum += weight * norm(slope.place(begin + (end - begin) * (at + 1) / 2));
    return sum * (end - begin) / 2;
}
// A Bézier's length: halves measured until a half and its halves agree.
double length_over(const Bent& slope, double begin, double end, double whole, int depth) noexcept {
    const double middle = (begin + end) / 2, first = speed_over(slope, begin, middle), second = speed_over(slope, middle, end);
    if (depth >= 24 || std::abs(first + second - whole) <= 1e-14 * (first + second)) return first + second;
    return length_over(slope, begin, middle, first, depth + 1) + length_over(slope, middle, end, second, depth + 1);
}
double length_of(Vec2d from, const Edge& edge) noexcept {
    if (edge.kind == Edge::Kind::line) return apart(from, edge.to);
    if (edge.kind == Edge::Kind::arc) {
        const Round arc = round_of(from, edge);
        return arc.radius * std::abs(arc.sweep);
    }
    const Bent slope = bent_of(from, edge).derivative();
    return length_over(slope, 0, 1, speed_over(slope, 0, 1), 0);
}

// The size of coordinates a region is told apart at: a part in ten thousand million of it.
double fineness(Vec2d low, Vec2d high) noexcept {
    const double across = std::max(high.x - low.x, high.y - low.y), far = std::max({std::abs(low.x), std::abs(low.y), std::abs(high.x), std::abs(high.y)});
    return 1e-10 * across + 1e-13 * far;
}

}  // namespace

Vec2d point_at(Vec2d from, const Edge& edge, double t) {
    if (t <= 0) return from;
    if (t >= 1) return edge.to;
    if (edge.kind == Edge::Kind::arc) return round_of(from, edge).at(t);
    return bent_of(from, edge).place(t);
}

Vec2d direction_at(Vec2d from, const Edge& edge, double t) {
    if (edge.kind == Edge::Kind::arc) {
        const Round arc = round_of(from, edge);
        const double angle = arc.begin + t * arc.sweep;
        return Vec2d{-det::sin(angle), det::cos(angle)} * (arc.radius * arc.sweep);
    }
    return bent_of(from, edge).derivative().place(t);
}

Edge piece_of(Vec2d from, const Edge& edge, double begin, double end) {
    const bool backwards = end < begin;
    Edge out = edge;
    out.to = point_at(from, edge, end);
    if (edge.kind == Edge::Kind::arc) {
        if (backwards) out.clockwise = !edge.clockwise;
        return out;
    }
    if (edge.kind == Edge::Kind::line) return out;
    Bent curve = bent_of(from, edge);
    const double low = std::min(begin, end), high = std::max(begin, end);
    if (high < 1) curve = curve.split(high).first;
    if (low > 0 && high > 0) curve = curve.split(low / high).second;
    if (backwards) std::reverse(curve.at.begin(), curve.at.begin() + static_cast<std::ptrdiff_t>(curve.count));
    out.first = curve.at[1];
    if (curve.count == 4) out.second = curve.at[2];
    return out;
}

namespace edges {

Extent extent_of(Vec2d from, const Edge& edge) noexcept {
    Extent out;
    out.grow(from), out.grow(edge.to);
    if (edge.kind == Edge::Kind::arc) {
        const Round arc = round_of(from, edge);
        for (const Vec2d way : {Vec2d{1, 0}, Vec2d{0, 1}, Vec2d{-1, 0}, Vec2d{0, -1}}) {
            const Vec2d place = arc.middle + way * arc.radius;
            if (arc.parameter(place) <= 1) out.grow(place);
        }
    } else if (edge.kind != Edge::Kind::line) {
        out.grow(edge.first);
        if (edge.kind == Edge::Kind::cubic) out.grow(edge.second);
    }
    return out;
}

Extent extent_of(const Contour& contour) noexcept {
    Extent out;
    Vec2d from = contour.from;
    for (const Edge& edge : contour.edges) out.join(extent_of(from, edge)), from = edge.to;
    return out;
}

std::pair<double, double> nearest(Vec2d from, const Edge& edge, Vec2d place) noexcept {
    double t = 0;
    if (edge.kind == Edge::Kind::line) {
        const Vec2d way = edge.to - from;
        const double square = dot(way, way);
        t = square > 0 ? std::clamp(dot(place - from, way) / square, 0.0, 1.0) : 0;
    } else if (edge.kind == Edge::Kind::arc) {
        const Round arc = round_of(from, edge);
        if (place == arc.middle) return {0, arc.radius};
        t = arc.parameter(place);
        if (t > 1) t = apart(place, from) <= apart(place, edge.to) ? 0 : 1;
    } else {
        t = nearest_on(bent_of(from, edge), place);
    }
    return {t, apart(point_at(from, edge, t), place)};
}

int winding(const Contour& contour, Vec2d place) noexcept {
    int out = 0;
    Vec2d from = contour.from;
    for (const Edge& edge : contour.edges) out += right_of(from, edge, place), from = edge.to;
    return out;
}

double signed_area(const Contour& contour) noexcept {
    double sum = 0;
    Vec2d from = contour.from;
    for (const Edge& edge : contour.edges) sum += sums_of(from, edge, contour.from).area, from = edge.to;
    return sum;
}

std::vector<int> depths(const Region& region) {
    const std::size_t count = region.contours.size();
    std::vector<Extent> extents;
    for (const Contour& contour : region.contours) extents.push_back(extent_of(contour));
    std::vector<int> out(count, 0);
    for (std::size_t inner = 0; inner < count; ++inner) {
        const Contour& contour = region.contours[inner];
        const double within = fineness(extents[inner].low, extents[inner].high);
        for (std::size_t outer = 0; outer < count; ++outer) {
            const Extent &mine = extents[inner], &theirs = extents[outer];
            if (outer == inner || mine.low.x < theirs.low.x - within || mine.low.y < theirs.low.y - within || mine.high.x > theirs.high.x + within || mine.high.y > theirs.high.y + within) continue;
            // A place of the inner contour that is not on the outer one: contours that do not cross are within or not all along.
            const Contour& other = region.contours[outer];
            const auto on_other = [&](Vec2d place) {
                Vec2d from = other.from;
                for (const Edge& edge : other.edges) {
                    if (nearest(from, edge, place).second <= 8 * within) return true;
                    from = edge.to;
                }
                return false;
            };
            bool told = false;
            for (const double t : {0.5, 0.25, 0.75, 0.125, 0.625}) {
                Vec2d from = contour.from;
                for (const Edge& edge : contour.edges) {
                    const Vec2d place = point_at(from, edge, t);
                    from = edge.to;
                    if (on_other(place)) continue;
                    out[inner] += winding(other, place) % 2 != 0;
                    told = true;
                    break;
                }
                if (told) break;
            }
        }
    }
    return out;
}

}  // namespace edges

namespace {

// A few points an edge lies among: a line's ends, a curve's control points, an arc's ends and where the ways it sets out
// and arrives cross (one of less than half a turn; of more, the corners round its circle).
struct Hull {
    std::array<Vec2d, 4> at{};
    std::size_t          count = 0;
    [[nodiscard]] std::span<const Vec2d> points() const noexcept { return {at.data(), count}; }
};
Hull hull_of(Vec2d from, const Edge& edge) noexcept {
    if (edge.kind != Edge::Kind::arc) {
        const Bent bent = bent_of(from, edge);
        return {bent.at, bent.count};
    }
    const Vec2d middle = edge.first, one = from - middle, other = edge.to - middle;
    const double turned = edge.clockwise ? cross(other, one) : cross(one, other), square = dot(one, one);
    if (turned > 0 && dot(one, other) > -0.9 * square) return {{from, middle + (one + other) * (square / (square + dot(one, other))), edge.to}, 3};
    const double reach = std::sqrt(square) * (1 + 1e-12);
    return {{middle + Vec2d{-reach, -reach}, middle + Vec2d{reach, -reach}, middle + Vec2d{reach, reach}, middle + Vec2d{-reach, reach}}, 4};
}
// Whether a straight line parts the two by more than `within`: one along either's chord, or across the axes.
bool parted(const Hull& one, const Hull& other, double within) noexcept {
    const auto by = [&](Vec2d normal, double long_) {
        double low = std::numeric_limits<double>::infinity(), high = -low, other_low = low, other_high = -low;
        for (const Vec2d at : one.points()) low = std::min(low, dot(at, normal)), high = std::max(high, dot(at, normal));
        for (const Vec2d at : other.points()) other_low = std::min(other_low, dot(at, normal)), other_high = std::max(other_high, dot(at, normal));
        return std::max(other_low - high, low - other_high) > within * long_;
    };
    if (by({1, 0}, 1) || by({0, 1}, 1)) return true;
    for (const Hull* hull : {&one, &other}) {
        const Vec2d chord = hull->at[hull->count - 1] - hull->at[0];
        if (const double long_ = norm(chord); long_ > 0 && by({-chord.y, chord.x}, long_)) return true;
    }
    return false;
}
// Two that share the place, each at an end of its own: whether a line through it has the rest of the one on one side and
// the rest of the other on the other, so that they share nothing else.
bool part_at(Vec2d place, const Hull& one, const Hull& other) noexcept {
    const auto away = [&](const Hull& hull) {
        const bool first = hull.at[0] == place;
        for (std::size_t step = 0; step < hull.count; ++step)
            if (const Vec2d way = hull.at[first ? step : hull.count - 1 - step] - place; norm(way) > 0) return way * (1 / norm(way));
        return Vec2d{};
    };
    if (!(one.at[0] == place || one.at[one.count - 1] == place) || !(other.at[0] == place || other.at[other.count - 1] == place)) return false;
    const Vec2d normal = away(one) - away(other);
    const auto beyond = [&](const Hull& hull, double side) { return std::ranges::all_of(hull.points(), [&](Vec2d at) { return at == place || dot(at - place, normal) * side > 0; }); };
    return beyond(one, 1) && beyond(other, -1);
}

}  // namespace

std::vector<Meeting> meetings(Vec2d from_one, const Edge& one, Vec2d from_other, const Edge& other, double within) {
    std::vector<Meeting> out;
    edges::meetings(from_one, one, from_other, other, within, out);
    return out;
}

void edges::meetings(Vec2d from_one, const Edge& one, Vec2d from_other, const Edge& other, double within, std::vector<Meeting>& out) {
    out.clear();
    const Hull hull = hull_of(from_one, one), other_hull = hull_of(from_other, other);
    if (parted(hull, other_hull, within)) return;
    const auto add = [&](double first, double second, Vec2d at) {
        if (std::ranges::none_of(out, [&](const Meeting& kept) { return apart(kept.at, at) <= within; })) out.push_back({first, second, at});
    };
    // An end of one on the other: where they touch there, and where what they share ends. (An end both have is one at once.)
    const auto beside = [&](Vec2d place, const Hull& of) { return !parted({{place}, 1}, of, within); };
    for (const double t : {0.0, 1.0}) {
        const Vec2d place = t == 0 ? from_one : one.to;
        if (place == from_other) add(t, 0, place);
        else if (place == other.to) add(t, 1, place);
        else if (!beside(place, other_hull)) continue;
        else if (const auto [u, far] = edges::nearest(from_other, other, place); far <= within) add(t, u, place);
    }
    for (const double u : {0.0, 1.0}) {
        const Vec2d place = u == 0 ? from_other : other.to;
        if (place == from_one || place == one.to || !beside(place, hull)) continue;
        if (const auto [t, far] = edges::nearest(from_one, one, place); far <= within) add(t, u, place);
    }
    if (out.size() == 1 && part_at(out.front().at, hull, other_hull)) return;
    // A place on the line or the circle of both: on each edge's stretch of it?
    const auto both = [&](Vec2d place) {
        const auto [t, first] = edges::nearest(from_one, one, place);
        const auto [u, second] = edges::nearest(from_other, other, place);
        if (first <= within && second <= within) add(t, u, place);
    };
    const auto line_and_arc = [&](Vec2d from, const Edge& line, Vec2d start, const Edge& bow) {
        const Round arc = round_of(start, bow);
        const Vec2d way = line.to - from;
        const double long_ = norm(way);
        if (!(long_ > 0)) return;
        const Vec2d along = way * (1 / long_);
        const double foot = dot(arc.middle - from, along), off = std::abs(cross(along, arc.middle - from));
        if (std::abs(off - arc.radius) <= within) {
            both(from + along * foot);
        } else if (off < arc.radius) {
            const double half = std::sqrt((arc.radius - off) * (arc.radius + off));
            both(from + along * (foot - half)), both(from + along * (foot + half));
        }
    };
    if (one.kind == Edge::Kind::line && other.kind == Edge::Kind::line) {
        const Vec2d first = one.to - from_one, second = other.to - from_other;
        const double sine = cross(first, second);
        if (std::abs(sine) > 1e-12 * norm(first) * norm(second)) {
            const double t = cross(from_other - from_one, second) / sine;
            if (t > -0.5 && t < 1.5) both(from_one + first * t);
        }
    } else if (one.kind == Edge::Kind::line && other.kind == Edge::Kind::arc) {
        line_and_arc(from_one, one, from_other, other);
    } else if (one.kind == Edge::Kind::arc && other.kind == Edge::Kind::line) {
        line_and_arc(from_other, other, from_one, one);
    } else if (one.kind == Edge::Kind::arc && other.kind == Edge::Kind::arc) {
        const Round first = round_of(from_one, one), second = round_of(from_other, other);
        const double far = apart(first.middle, second.middle);
        if (far > within) {  // (one circle's arcs share only what their ends mark)
            const Vec2d toward = (second.middle - first.middle) * (1 / far);
            const double sum = first.radius + second.radius, gap = std::abs(first.radius - second.radius);
            if (std::abs(far - sum) <= within) {
                both(first.middle + toward * first.radius);
            } else if (std::abs(far - gap) <= within) {
                both(first.middle + toward * (first.radius >= second.radius ? first.radius : -first.radius));
            } else if (far < sum && far > gap) {
                const double along = (far + (first.radius - second.radius) * sum / far) / 2;
                const double aside = std::sqrt(std::max(0.0, (first.radius - along) * (first.radius + along)));
                const Vec2d foot = first.middle + toward * along, side{-toward.y, toward.x};
                both(foot + side * aside), both(foot - side * aside);
            }
        }
    } else {
        // A curve on one side: the two are halved where their boxes meet, and Newton's method finds the place from there.
        const Bent first = bent_of(from_one, one), second = bent_of(from_other, other);
        const auto same = [&](bool backwards) {
            if (one.kind != other.kind) return false;
            for (std::size_t index = 0; index < first.count; ++index)
                if (apart(first.at[index], second.at[backwards ? first.count - 1 - index : index]) > within) return false;
            return true;
        };
        // What two share along a stretch is marked by its ends already.
        const bool shared = out.size() >= 2 && edges::nearest(from_other, other, point_at(from_one, one, (out[0].one + out[1].one) / 2)).second <= within;
        if (same(false) || same(true) || shared) return;
        struct Piece {
            Vec2d  from;
            Edge   edge;
            double begin, end;
        };
        int looks = 0;
        const std::size_t ends = out.size();  // those found above
        const auto look = [&](this const auto& self, const Piece& a, const Piece& b, int depth) -> void {
            const Hull mine_among = hull_of(a.from, a.edge), theirs_among = hull_of(b.from, b.edge);
            if (++looks > 20000 || parted(mine_among, theirs_among, within)) return;
            for (std::size_t end = 0; end < ends; ++end)
                if (part_at(out[end].at, mine_among, theirs_among)) return;
            const edges::Extent mine = edges::extent_of(a.from, a.edge), theirs = edges::extent_of(b.from, b.edge);
            if (!mine.near(theirs, within)) return;
            const double wide = std::max(mine.high.x - mine.low.x, mine.high.y - mine.low.y), other_wide = std::max(theirs.high.x - theirs.low.x, theirs.high.y - theirs.low.y);
            const double small = std::max(16 * within, 1e-3 * (apart(first.at[0], first.at[1]) + apart(second.at[0], second.at[1])));
            if (depth < 24 && (wide > small || other_wide > small)) {
                const auto halves = [](const Piece& piece) {
                    const double middle = (piece.begin + piece.end) / 2;
                    const Edge low = piece_of(piece.from, piece.edge, 0, 0.5), high = piece_of(piece.from, piece.edge, 0.5, 1);
                    return std::array<Piece, 2>{Piece{piece.from, low, piece.begin, middle}, Piece{low.to, high, middle, piece.end}};
                };
                if (wide >= other_wide)
                    for (const Piece& half : halves(a)) self(half, b, depth + 1);
                else
                    for (const Piece& half : halves(b)) self(a, half, depth + 1);
                return;
            }
            double t = (a.begin + a.end) / 2, u = (b.begin + b.end) / 2;
            for (int round = 0; round < 32; ++round) {
                const double before = t, other_before = u;
                const Vec2d off = point_at(from_one, one, t) - point_at(from_other, other, u);
                const Vec2d way = direction_at(from_one, one, t), other_way = direction_at(from_other, other, u);
                const double sine = cross(way, other_way);
                if (std::abs(sine) > 1e-9 * norm(way) * norm(other_way)) {
                    t = std::clamp(t - cross(off, other_way) / sine, 0.0, 1.0);
                    u = std::clamp(u - cross(off, way) / sine, 0.0, 1.0);
                } else {  // they run alike there: each to the other's nearest place in turn
                    u = edges::nearest(from_other, other, point_at(from_one, one, t)).first;
                    t = edges::nearest(from_one, one, point_at(from_other, other, u)).first;
                }
                if (t == before && u == other_before) break;
            }
            const Vec2d place = point_at(from_one, one, t);
            if (apart(place, point_at(from_other, other, u)) <= within) add(t, u, place);
        };
        look({from_one, one, 0, 1}, {from_other, other, 0, 1}, 0);
    }
}

Between distance_between(Vec2d from_one, const Edge& one, Vec2d from_other, const Edge& other) {
    edges::Extent extent = edges::extent_of(from_one, one);
    extent.join(edges::extent_of(from_other, other));
    if (const auto met = meetings(from_one, one, from_other, other, fineness(extent.low, extent.high)); !met.empty()) return {0, met.front().at, met.front().at};
    Between out{std::numeric_limits<double>::infinity(), {}, {}};
    const auto take = [&](Vec2d mine, Vec2d theirs) {
        if (const double far = apart(mine, theirs); far < out.length) out = {far, mine, theirs};
    };
    const auto from_first = [&](Vec2d place) { take(place, point_at(from_other, other, edges::nearest(from_other, other, place).first)); };
    const auto from_second = [&](Vec2d place) { take(point_at(from_one, one, edges::nearest(from_one, one, place).first), place); };
    for (const double t : {0.0, 1.0}) from_first(point_at(from_one, one, t)), from_second(point_at(from_other, other, t));
    // Where the way between them is square to both: from a circle's middle, along the other's normal.
    const auto toward = [&](Vec2d start, const Edge& bow, Vec2d way, const auto& from_it) {
        const Round arc = round_of(start, bow);
        const double long_ = norm(way);
        if (!(long_ > 0)) return;
        for (const double side : {arc.radius / long_, -arc.radius / long_})
            if (const Vec2d place = arc.middle + way * side; arc.parameter(place) <= 1) from_it(place);
    };
    const auto square_to = [](Vec2d from, const Edge& line) { return Vec2d{-(line.to.y - from.y), line.to.x - from.x}; };
    if (one.kind == Edge::Kind::arc && other.kind == Edge::Kind::line) toward(from_one, one, square_to(from_other, other), from_first);
    if (other.kind == Edge::Kind::arc && one.kind == Edge::Kind::line) toward(from_other, other, square_to(from_one, one), from_second);
    if (one.kind == Edge::Kind::arc && other.kind == Edge::Kind::arc) {
        toward(from_one, one, other.first - one.first, from_first);
        toward(from_other, other, other.first - one.first, from_second);
    }
    if (one.kind == Edge::Kind::quadratic || one.kind == Edge::Kind::cubic || other.kind == Edge::Kind::quadratic || other.kind == Edge::Kind::cubic) {
        for (int sample = 0; sample <= 64; ++sample) {
            double t = sample / 64.0, u = 0;
            for (int round = 0; round < 8; ++round) {
                u = edges::nearest(from_other, other, point_at(from_one, one, t)).first;
                t = edges::nearest(from_one, one, point_at(from_other, other, u)).first;
            }
            take(point_at(from_one, one, t), point_at(from_other, other, u));
        }
    }
    return out;
}

std::expected<void, std::string> check(const Region& region) {
    using mlibs::message::format;
    for (std::size_t which = 0; which < region.parts.size(); ++which) {
        if (region.parts[which].empty()) return std::unexpected(format("part {} has no name: give it one, its walls are called by it", which));
        if (region.parts[which] == "top" || region.parts[which] == "bottom")
            return std::unexpected(format("part {} is called \"{}\", a name the faces of a plate have: call it otherwise", which, region.parts[which]));
    }
    for (std::size_t which = 0; which < region.contours.size(); ++which) {
        const Contour& contour = region.contours[which];
        const auto refused = [&](std::size_t edge, std::string_view why) { return std::unexpected(format("contour {}, edge {}: {}", which, edge, why)); };
        if (contour.edges.empty()) return std::unexpected(format("contour {} has no edges: leave it out", which));
        if (!finite(contour.from)) return std::unexpected(format("contour {} begins at a place that is not a number", which));
        Vec2d from = contour.from;
        for (std::size_t at = 0; at < contour.edges.size(); ++at) {
            const Edge& edge = contour.edges[at];
            const bool curved = edge.kind != Edge::Kind::line;
            if (!finite(edge.to) || (curved && !finite(edge.first)) || (edge.kind == Edge::Kind::cubic && !finite(edge.second))) return refused(at, "a number that is not finite: find where it was computed");
            if (edge.part >= region.parts.size()) return refused(at, "its part is not one of the region's: add the part's name to `parts`");
            if (edge.kind == Edge::Kind::arc) {
                const double radius = apart(from, edge.first);
                if (!(radius > 0)) return refused(at, "an arc whose start is its middle: give it a radius");
                if (std::abs(apart(edge.to, edge.first) - radius) > 1e-9 * std::max({radius, std::abs(edge.first.x), std::abs(edge.first.y)}))
                    return refused(at, "an arc whose ends are not as far from its middle as each other: put its end on the circle through its start");
            } else if (edge.to == from && (!curved || (edge.first == from && (edge.kind == Edge::Kind::quadratic || edge.second == from)))) {
                return refused(at, "an edge of no length: leave it out");
            }
            from = edge.to;
        }
        if (!(from == contour.from)) return refused(contour.edges.size() - 1, "the last edge does not end where the contour began: end it there, the same numbers");
    }
    return {};
}

Region rectangle(Vec2d low, Vec2d high) {
    const Vec2d from{std::min(low.x, high.x), std::min(low.y, high.y)}, to{std::max(low.x, high.x), std::max(low.y, high.y)};
    const auto side = [](Vec2d end, std::uint32_t part) { return Edge{.kind = Edge::Kind::line, .to = end, .part = part}; };
    return {{{from, {side({to.x, from.y}, 0), side(to, 1), side({from.x, to.y}, 2), side(from, 3)}}}, {"lower", "right", "upper", "left"}};
}

Region disc(Vec2d middle, double radius, std::string name) {
    const Vec2d from{middle.x + radius, middle.y};
    return {{{from, {Edge{.kind = Edge::Kind::arc, .to = from, .first = middle}}}}, {std::move(name)}};
}

std::expected<Region, std::string> region_of(PathView path, FillRule rule) {
    auto reader = PathReader::make(path);
    if (!reader) return std::unexpected(std::string("not a path: ") + std::string(describe(reader.error().code).text));
    const auto wide = [](Point point) { return Vec2d{point.x, point.y}; };
    Region out;
    Contour contour;
    const auto draw = [&](Edge edge) {
        edge.part = static_cast<std::uint32_t>(out.parts.size());
        out.parts.push_back(mlibs::message::format("edge-{}", out.parts.size() + 1));
        contour.edges.push_back(edge);
    };
    const auto finish = [&] {
        if (contour.edges.empty()) return;
        if (!(contour.edges.back().to == contour.from)) draw({.kind = Edge::Kind::line, .to = contour.from});
        out.contours.push_back(std::move(contour));
        contour = {};
    };
    while (const auto command = reader->next()) {
        if (command->verb == PathVerb::move || command->begins_contour) {
            finish();
            contour = {wide(command->contour_start), {}};
        }
        const Vec2d from = contour.edges.empty() ? contour.from : contour.edges.back().to;
        switch (command->verb) {
        case PathVerb::move: break;
        case PathVerb::line:
            if (!(wide(command->end) == from)) draw({.kind = Edge::Kind::line, .to = wide(command->end)});
            break;
        case PathVerb::quad:
            if (!(wide(command->end) == from && wide(command->operands[0]) == from)) draw({.kind = Edge::Kind::quadratic, .to = wide(command->end), .first = wide(command->operands[0])});
            break;
        case PathVerb::cubic:
            if (!(wide(command->end) == from && wide(command->operands[0]) == from && wide(command->operands[1]) == from))
                draw({.kind = Edge::Kind::cubic, .to = wide(command->end), .first = wide(command->operands[0]), .second = wide(command->operands[1])});
            break;
        case PathVerb::close: finish(); break;
        }
    }
    finish();
    return region_of(out, rule);
}

PathData path_of(const Region& region) {
    PathData out;
    const auto point = [&](Vec2d place) { out.points.push_back({static_cast<float>(place.x), static_cast<float>(place.y)}); };
    for (const Contour& contour : region.contours) {
        out.verbs.push_back(PathVerb::move), point(contour.from);
        Vec2d from = contour.from;
        for (const Edge& edge : contour.edges) {
            switch (edge.kind) {
            case Edge::Kind::line: out.verbs.push_back(PathVerb::line), point(edge.to); break;
            case Edge::Kind::quadratic: out.verbs.push_back(PathVerb::quad), point(edge.first), point(edge.to); break;
            case Edge::Kind::cubic: out.verbs.push_back(PathVerb::cubic), point(edge.first), point(edge.second), point(edge.to); break;
            case Edge::Kind::arc: {
                const Round arc = round_of(from, edge);
                const int pieces = std::max(1, static_cast<int>(std::ceil(std::abs(arc.sweep) / det::half_pi - 1e-9)));
                const double each = arc.sweep / pieces, handle = 4.0 / 3 * det::sin(each / 4) / det::cos(each / 4) * arc.radius;
                for (int piece = 0; piece < pieces; ++piece) {
                    const double begin = arc.begin + each * piece, end = begin + each;
                    const Vec2d start = piece == 0 ? from : arc.at(static_cast<double>(piece) / pieces);
                    const Vec2d stop = piece + 1 == pieces ? edge.to : arc.at(static_cast<double>(piece + 1) / pieces);
                    out.verbs.push_back(PathVerb::cubic);
                    point(start + Vec2d{-det::sin(begin), det::cos(begin)} * handle), point(stop - Vec2d{-det::sin(end), det::cos(end)} * handle), point(stop);
                }
                break;
            }
            }
            from = edge.to;
        }
        out.verbs.push_back(PathVerb::close);
    }
    return out;
}

double length(const Contour& contour, std::size_t edge) {
    if (edge >= contour.edges.size()) return 0;
    return length_of(edge ? contour.edges[edge - 1].to : contour.from, contour.edges[edge]);
}

namespace {

// The integrals over the region, about `origin`: each contour's, counted or taken away by how deep it lies.
Sums sums_of(const Region& region, Vec2d origin) {
    const std::vector<int> deep = edges::depths(region);
    Sums out;
    for (std::size_t which = 0; which < region.contours.size(); ++which) {
        const Contour& contour = region.contours[which];
        Sums one;
        Vec2d from = contour.from;
        for (const Edge& edge : contour.edges) {
            const Sums added = sums_of(from, edge, origin);
            one.area += added.area, one.x += added.x, one.y += added.y;
            from = edge.to;
        }
        // Whichever way it goes round: as a place held (an even depth) or as a hole (an odd one).
        const double way = (one.area < 0) != (deep[which] % 2 != 0) ? -1.0 : 1.0;
        out.area += way * one.area, out.x += way * one.x, out.y += way * one.y;
    }
    return out;
}

}  // namespace

double area(const Region& region) { return region.contours.empty() ? 0 : sums_of(region, region.contours.front().from).area; }

Vec2d centroid(const Region& region) {
    if (region.contours.empty()) return {};
    const Vec2d origin = region.contours.front().from;
    const Sums sums = sums_of(region, origin);
    if (sums.area == 0) return origin;
    return origin + Vec2d{sums.x / sums.area, sums.y / sums.area};
}

std::optional<double> radius(const Contour& contour, std::size_t edge) {
    if (edge >= contour.edges.size() || contour.edges[edge].kind != Edge::Kind::arc) return std::nullopt;
    return apart(edge ? contour.edges[edge - 1].to : contour.from, contour.edges[edge].first);
}

bool holds(const Region& region, Vec2d place) {
    int around = 0;
    for (const Contour& contour : region.contours) around += edges::winding(contour, place);
    return around % 2 != 0;
}

}  // namespace mlibs::geom
