// mlibs.geom.outline's step back to curves: runs of a combined outline's points along one verb of
// either source become that verb's part (no Clipper2 here).
module mlibs.geom.outline;

import std;
import mlibs.geom;

namespace mlibs::geom {

namespace {

struct Point2 {
    double x = 0, y = 0;
};

Point2 lerp(Point2 a, Point2 b, double t) noexcept {
    return {a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t};
}

// One verb of a source outline: what it draws from where.
struct Drawn {
    PathVerb kind = PathVerb::line;   // line, quad or cubic (a close draws a line)
    std::array<Point2, 4> control{};  // its start, then its points
    std::size_t count = 2;            // control points used
    [[nodiscard]] Point2 at(double t) const noexcept {
        std::array<Point2, 4> work = control;  // de Casteljau: the same arithmetic as cutting
        for (std::size_t level = count - 1; level > 0; --level)
            for (std::size_t index = 0; index < level; ++index)
                work[index] = lerp(work[index], work[index + 1], t);
        return work[0];
    }
    // The derivative at t (the hodograph's point).
    [[nodiscard]] Point2 derivative(double t) const noexcept {
        if (count < 2)
            return {};
        const double degree = static_cast<double>(count - 1);
        std::array<Point2, 3> work{};
        for (std::size_t index = 0; index + 1 < count; ++index)
            work[index] = {degree * (control[index + 1].x - control[index].x),
                           degree * (control[index + 1].y - control[index].y)};
        for (std::size_t level = count - 2; level > 0; --level)
            for (std::size_t index = 0; index < level; ++index)
                work[index] = lerp(work[index], work[index + 1], t);
        return work[0];
    }
    // The part from `from` to `to` (to < from: run backwards).
    [[nodiscard]] Drawn part(double from, double to) const noexcept {
        if (to < from) {
            Drawn forward = part(to, from);
            std::reverse(forward.control.begin(),
                         forward.control.begin() + static_cast<std::ptrdiff_t>(count));
            return forward;
        }
        Drawn out = *this;
        // [0, to] of the whole, then [from / to, 1] of that.
        const auto split = [&](std::array<Point2, 4> points, double t, bool keep_left) {
            std::array<Point2, 4> left{}, right{};
            for (std::size_t level = count; level > 0; --level) {
                left[count - level] = points[0];
                right[level - 1] = points[level - 1];
                for (std::size_t index = 0; index + 1 < level; ++index)
                    points[index] = lerp(points[index], points[index + 1], t);
            }
            return keep_left ? left : right;
        };
        if (to < 1)
            out.control = split(out.control, to, true);
        const double inner = to > 0 ? from / to : 0;
        if (inner > 0)
            out.control = split(out.control, inner, false);
        return out;
    }
};

// Every verb of an outline as drawn (move: nothing; close: the line back to the contour's start).
std::vector<Drawn> drawn(PathView path) {
    std::vector<Drawn> out(path.verbs.size() + 1);
    Point2 current{}, start{};
    std::size_t point = 0;
    bool open = false;
    for (std::size_t verb = 0; verb < path.verbs.size(); ++verb) {
        Drawn& one = out[verb];
        one.control[0] = current;
        const auto take = [&] {
            const Point& next = path.points[point++];
            return Point2{next.x, next.y};
        };
        switch (path.verbs[verb]) {
            case PathVerb::move:
                current = start = take();
                one.control[0] = current;
                one.count = 1;
                open = true;
                break;
            case PathVerb::line:
                if (!open)
                    one.control[0] = current = start;
                one.control[1] = current = take();
                open = true;
                break;
            case PathVerb::quad:
            case PathVerb::cubic:
                {
                    if (!open)
                        one.control[0] = current = start;
                    one.kind = path.verbs[verb];
                    one.count = path.verbs[verb] == PathVerb::quad ? 3 : 4;
                    for (std::size_t index = 1; index < one.count; ++index)
                        one.control[index] = take();
                    current = one.control[one.count - 1];
                    open = true;
                    break;
                }
            case PathVerb::close:
                one.control[1] = start;
                current = start;
                open = false;
                break;
        }
    }
    return out;
}

// The parameter where a curve passes nearest a point, and the squared distance there: the nearest
// of 32 even samples, then a golden-section search around it (a fixed number of steps, so the same
// everywhere).
std::pair<double, double> project(const Drawn& curve, Point2 point) noexcept {
    const auto distance = [&](double t) {
        const Point2 at = curve.at(t);
        return (at.x - point.x) * (at.x - point.x) + (at.y - point.y) * (at.y - point.y);
    };
    constexpr int samples = 32;
    int best = 0;
    double best_value = distance(0);
    for (int sample = 1; sample <= samples; ++sample)
        if (const double value = distance(static_cast<double>(sample) / samples);
            value < best_value) {
            best_value = value;
            best = sample;
        }
    constexpr double ratio = 0.6180339887498949;
    double low = std::max(0, best - 1) / static_cast<double>(samples),
           high = std::min(samples, best + 1) / static_cast<double>(samples);
    double left = high - ratio * (high - low), right = low + ratio * (high - low);
    double left_value = distance(left), right_value = distance(right);
    for (int step = 0; step < 60; ++step) {
        if (left_value <= right_value) {
            high = right;
            right = left;
            right_value = left_value;
            left = high - ratio * (high - low);
            left_value = distance(left);
        } else {
            low = left;
            left = right;
            left_value = right_value;
            right = low + ratio * (high - low);
            right_value = distance(right);
        }
    }
    const double t = (low + high) / 2;
    return {t, distance(t)};
}

struct Key {
    Origin::Source source = Origin::Source::first;
    std::size_t verb = 0;
    double t = 0;
    std::size_t end = 0;  // a flattened end of the contour it is on
};

class Restorer {
public:
    Restorer(const Combined& combined, PathView first, PathView second)
        : combined_(combined),
          first_(drawn(first)),
          second_(drawn(second)),
          first_verbs_(first.verbs.size()),
          second_verbs_(second.verbs.size()) {}

    void index_cells() {
        for (std::size_t end = 0; end < combined_.ends.size(); ++end)
            cells_[cell(end)].push_back(end);
    }

    Restored run() {
        index_cells();
        Restored out;
        std::size_t point = 0, begin = 0;
        for (const PathVerb verb : combined_.path.verbs) {
            if (verb != PathVerb::close) {
                ++point;
                continue;
            }
            contour(begin, point, out);
            begin = point;
        }
        return out;
    }
private:
    [[nodiscard]] const Drawn* verb_of(Origin::Source source, std::size_t verb) const noexcept {
        const auto& table = source == Origin::Source::first ? first_ : second_;
        return verb < table.size() ? &table[verb] : nullptr;
    }
    [[nodiscard]] std::size_t verb_count(Origin::Source source) const noexcept {
        return source == Origin::Source::first ? first_verbs_ : second_verbs_;
    }

    // The flattened contour an end is in: [start, end) of `ends`, and its closing verb.
    [[nodiscard]] std::tuple<std::size_t, std::size_t, std::size_t>
    contour_of(std::size_t end) const noexcept {
        const auto& starts = combined_.contour_starts;
        const auto found = std::upper_bound(starts.begin(), starts.end(), end);
        const std::size_t index = static_cast<std::size_t>(found - starts.begin()) - 1;
        const std::size_t last =
            index + 1 < starts.size() ? starts[index + 1] : combined_.ends.size();
        return {starts[index], last, combined_.contour_closes[index]};
    }

    // Where a flattened point is: its verb and parameter, and the same place named by its
    // neighbours' verbs.
    void keys_of_end(std::size_t end, std::vector<Key>& out) const {
        const Origin& origin = combined_.ends[end];
        out.push_back({origin.source, origin.verb, origin.t, end});
        const auto [start, last, closing] = contour_of(end);
        if (end + 1 < last && combined_.ends[end + 1].verb != origin.verb)
            out.push_back({origin.source, combined_.ends[end + 1].verb, 0, end});
        if (end == start) {
            out.push_back({origin.source, closing, 1, end});
            // A contour drawn back to its start: the last verb's end is this point (Clipper2 keeps
            // one of the two).
            const Point2 here = position(start), there = position(last - 1);
            if (last - 1 > start && here.x == there.x && here.y == there.y)
                out.push_back({origin.source, combined_.ends[last - 1].verb,
                               combined_.ends[last - 1].t, last - 1});
        }
        if (end + 1 == last)
            out.push_back({origin.source, closing, 0, end});
    }

    // A flattened end's place on its outline's curve.
    [[nodiscard]] Point2 position(std::size_t end) const noexcept {
        const Origin& origin = combined_.ends[end];
        const Drawn* curve = verb_of(origin.source, origin.verb);
        return curve ? curve->at(origin.t) : Point2{};
    }

    // The curve a key names: a verb of its outline, or a contour's closing line when no close verb
    // draws it.
    [[nodiscard]] Drawn curve_of(Origin::Source source, std::size_t verb,
                                 std::size_t end_in_contour) const noexcept {
        if (verb < verb_count(source))
            if (const Drawn* curve = verb_of(source, verb))
                return *curve;
        const auto [start, last, closing] = contour_of(end_in_contour);
        Drawn line;
        line.control[0] = position(last - 1);
        line.control[1] = position(start);
        return line;
    }

    // A crossing's place on the flattened segments between ends a and b (Clipper2 names an edge by
    // its ends, which may skip points it merged): the segment nearest the crossing, then the
    // parameter where that verb's curve passes nearest it.
    std::optional<Key> on_segment(std::size_t a, std::size_t b, Point2 crossing) const {
        if (a >= combined_.ends.size() || b >= combined_.ends.size() || a == b)
            return std::nullopt;
        const std::size_t low = std::min(a, b), high = std::max(a, b);
        const auto [start, last, closing] = contour_of(low);
        if (high >= last)
            return std::nullopt;
        // The segments from low to high one way round the contour, or the other.
        std::vector<std::pair<std::size_t, std::size_t>> segments;
        const std::size_t forward = high - low, length = last - start;
        if (2 * forward <= length) {
            for (std::size_t at = low + 1; at <= high; ++at)
                segments.push_back({at - 1, at});
        } else {
            for (std::size_t at = high + 1; at < last; ++at)
                segments.push_back({at - 1, at});
            segments.push_back({last - 1, start});
            for (std::size_t at = start + 1; at <= low; ++at)
                segments.push_back({at - 1, at});
        }
        const auto chord_distance = [&](std::size_t one, std::size_t other) {
            const Point2 p = position(one), q = position(other);
            const double dx = q.x - p.x, dy = q.y - p.y, length2 = dx * dx + dy * dy;
            const double t =
                length2 > 0
                    ? std::clamp(((crossing.x - p.x) * dx + (crossing.y - p.y) * dy) / length2, 0.0,
                                 1.0)
                    : 0;
            const double ex = p.x + dx * t - crossing.x, ey = p.y + dy * t - crossing.y;
            return ex * ex + ey * ey;
        };
        std::size_t best = 0;
        for (std::size_t index = 1; index < segments.size(); ++index)
            if (chord_distance(segments[index].first, segments[index].second) <
                chord_distance(segments[best].first, segments[best].second))
                best = index;
        const auto [from_end, to_end] = segments[best];
        const Origin& upper = combined_.ends[to_end];
        Key key{upper.source, upper.verb, 0};
        double from = 0, to = upper.t;
        if (to_end == start) {  // the closing line
            key.verb = closing;
            to = 1;
        } else {
            const Origin& lower = combined_.ends[from_end];
            from = lower.verb == upper.verb ? lower.t : 0;
        }
        key.end = from_end;
        const Drawn curve = curve_of(key.source, key.verb, from_end);
        // Golden-section search for the nearest point: a fixed number of steps, so the same
        // everywhere.
        const auto distance = [&](double t) {
            const Point2 at = curve.at(t);
            return (at.x - crossing.x) * (at.x - crossing.x) +
                   (at.y - crossing.y) * (at.y - crossing.y);
        };
        constexpr double ratio = 0.6180339887498949;
        double low_t = from, high_t = to;
        double left = high_t - ratio * (high_t - low_t), right = low_t + ratio * (high_t - low_t);
        double left_value = distance(left), right_value = distance(right);
        for (int step = 0; step < 80; ++step) {
            if (left_value <= right_value) {
                high_t = right;
                right = left;
                right_value = left_value;
                left = high_t - ratio * (high_t - low_t);
                left_value = distance(left);
            } else {
                low_t = left;
                left = right;
                left_value = right_value;
                right = low_t + ratio * (high_t - low_t);
                right_value = distance(right);
            }
        }
        key.t = (low_t + high_t) / 2;
        return key;
    }

    // Where two curves meet near their keys: Newton's method on C1(t1) = C2(t2), a fixed number of
    // steps. The refined keys and the point, or nothing when it does not settle.
    std::optional<Point2> meet(Key& one, Key& other) const {
        const Drawn first = curve_of(one.source, one.verb, one.end);
        const Drawn second = curve_of(other.source, other.verb, other.end);
        double t1 = one.t, t2 = other.t;
        for (int step = 0; step < 32; ++step) {
            const Point2 p = first.at(t1), q = second.at(t2);
            const Point2 dp = first.derivative(t1), dq = second.derivative(t2);
            const double fx = p.x - q.x, fy = p.y - q.y;
            const double determinant = dp.x * -dq.y - (-dq.x) * dp.y;
            if (std::abs(determinant) < 1e-300)
                break;
            const double step1 = (fx * -dq.y - (-dq.x) * fy) / determinant;
            const double step2 = (dp.x * fy - dp.y * fx) / determinant;
            t1 = std::clamp(t1 - step1, 0.0, 1.0);
            t2 = std::clamp(t2 - step2, 0.0, 1.0);
        }
        const Point2 p = first.at(t1), q = second.at(t2);
        const double gap = (p.x - q.x) * (p.x - q.x) + (p.y - q.y) * (p.y - q.y);  // squared
        if (const double scale = 1e-9 * (1 + std::abs(p.x) + std::abs(p.y)); !(gap < scale * scale))
            return std::nullopt;
        one.t = t1;
        other.t = t2;
        return p;
    }

    std::vector<Key> keys_of(std::size_t point, Point2& placed) const {
        std::vector<Key> out;
        const Origin& origin = combined_.origins[point];
        placed = {combined_.path.points[point].x, combined_.path.points[point].y};
        if (origin.source != Origin::Source::crossing) {
            if (origin.ends[0] < combined_.ends.size()) {
                keys_of_end(origin.ends[0], out);
                // The same place in the other outline (or the same one): the points of the grid's
                // cell it is in.
                if (const auto twins = cells_.find(cell(origin.ends[0])); twins != cells_.end())
                    for (const std::size_t twin : twins->second)
                        if (twin != origin.ends[0])
                            keys_of_end(twin, out);
                placed = position(origin.ends[0]);  // the point on its curve, not on the grid
            } else {
                out.push_back({origin.source, origin.verb, origin.t});
            }
            return out;
        }
        auto first = on_segment(origin.ends[0], origin.ends[1], placed);
        auto second = on_segment(origin.ends[2], origin.ends[3], placed);
        if (first && second && (first->source != second->source || first->verb != second->verb))
            if (const auto where = meet(*first, *second))
                placed = *where;
        if (first)
            out.push_back(*first);
        if (second)
            out.push_back(*second);
        return out;
    }

    void contour(std::size_t begin, std::size_t end, Restored& out) {
        if (end - begin < 2)
            return;
        std::vector<std::vector<Key>> keys;
        std::vector<Point2> placed(end - begin);
        for (std::size_t point = begin; point < end; ++point)
            keys.push_back(keys_of(point, placed[point - begin]));
        const auto shown = [&](std::size_t index) {
            return Point{static_cast<float>(placed[index].x), static_cast<float>(placed[index].y)};
        };
        // Each edge's piece: a verb both its ends lie on.
        std::vector<Piece> edges;
        const std::size_t count = end - begin;
        for (std::size_t at = 0; at < count; ++at) {
            const std::size_t next = (at + 1) % count;
            Piece piece{false, Origin::Source::first, 0, 0, 1};
            for (const Key& here : keys[at]) {
                for (const Key& there : keys[next])
                    if (here.source == there.source && here.verb == there.verb &&
                        here.t != there.t) {
                        piece = {true, here.source, here.verb, here.t, there.t};
                        break;
                    }
                if (piece.traced)
                    break;
            }
            // No verb both ends name: an edge the combination made along a verb one end is on (a
            // shared edge, a join at a vertex) — the other end projected onto that verb's curve,
            // within the grid.
            const double near = 4 * (combined_.grid > 0 ? combined_.grid : 1.0 / 4096);
            for (int side = 0; side < 2 && !piece.traced; ++side) {
                const auto& named = keys[side == 0 ? at : next];
                const Point2 other = placed[side == 0 ? next : at];
                for (const Key& key : named) {
                    const Drawn curve = curve_of(key.source, key.verb, key.end);
                    const auto [t, gap] = project(curve, other);
                    if (gap < near * near && t != key.t) {
                        piece = side == 0 ? Piece{true, key.source, key.verb, key.t, t}
                                          : Piece{true, key.source, key.verb, t, key.t};
                        break;
                    }
                }
            }
            edges.push_back(piece);
        }
        // Runs of edges along one verb, the same way, become one piece; the contour starts where a
        // run does.
        const auto continues = [&](std::size_t one, std::size_t other) {
            const Piece& a = edges[one];
            const Piece& b = edges[other];
            return a.traced && b.traced && a.source == b.source && a.verb == b.verb &&
                   b.from == a.to && (a.to > a.from) == (b.to > b.from);
        };
        std::size_t first = 0;
        while (first < count && continues((first + count - 1) % count, first))
            ++first;
        if (first == count)
            first = 0;
        out.path.verbs.push_back(PathVerb::move);
        out.path.points.push_back(shown(first));
        std::size_t done = 0;
        while (done < count) {
            const std::size_t at = (first + done) % count;
            Piece piece = edges[at];
            std::size_t length = 1;
            while (done + length < count &&
                   continues((at + length - 1) % count, (at + length) % count)) {
                piece.to = edges[(at + length) % count].to;
                ++length;
            }
            const Point to_point = shown((at + length) % count);
            const Drawn* curve = piece.traced ? verb_of(piece.source, piece.verb) : nullptr;
            if (curve && piece.verb < verb_count(piece.source) && curve->kind != PathVerb::line &&
                curve->kind != PathVerb::close) {
                const Drawn cut = curve->part(piece.from, piece.to);
                out.path.verbs.push_back(cut.kind);
                for (std::size_t index = 1; index + 1 < cut.count; ++index)
                    out.path.points.push_back({static_cast<float>(cut.control[index].x),
                                               static_cast<float>(cut.control[index].y)});
            } else {
                out.path.verbs.push_back(PathVerb::line);
            }
            out.path.points.push_back(to_point);
            out.pieces.push_back(piece);
            done += length;
        }
        out.path.verbs.push_back(PathVerb::close);
    }

    [[nodiscard]] std::pair<std::int64_t, std::int64_t> cell(std::size_t end) const noexcept {
        const Point2 at = position(end);
        const double grid = combined_.grid > 0 ? combined_.grid : 1.0 / 4096;
        return {std::llround(at.x / grid), std::llround(at.y / grid)};
    }

    const Combined& combined_;
    std::vector<Drawn> first_, second_;
    std::map<std::pair<std::int64_t, std::int64_t>, std::vector<std::size_t>> cells_;
    std::size_t first_verbs_, second_verbs_;
};

}  // namespace

Restored restore_curves(const Combined& combined, PathView first, PathView second) {
    return Restorer(combined, first, second).run();
}

std::expected<Restored, std::string> combine_curves(PathView first, PathView second, Combine2D how,
                                                    FillRule rule, OutlineOptions options) {
    auto combined = combine(first, second, how, rule, options);
    if (!combined)
        return std::unexpected(combined.error());
    return restore_curves(*combined, first, second);
}

}  // namespace mlibs::geom
