// mlibs.geom.api:region — two regions combined, on their exact edges.
//
// Every place two edges cross or touch is found on the edges themselves and made one place; each edge is cut there, and
// what two edges share is one piece. A piece stays where what is asked differs from one side of it to the other, turned so
// that what is kept lies to its left, and the pieces are walked into contours. What is on a side of a piece is told by the
// pieces alone, by a way out from its middle, so that the answers agree with what is drawn however near two edges run.
// Nothing is flattened and no grid decides: a hole that reaches a millionth past an edge is a notch that deep.
module mlibs.geom.api;

import std;
import mlibs.math;
import mlibs.message;

namespace mlibs::geom {

namespace {

double dot(Vec2d one, Vec2d other) noexcept { return one.x * other.x + one.y * other.y; }
double cross(Vec2d one, Vec2d other) noexcept { return one.x * other.y - one.y * other.x; }
double apart(Vec2d one, Vec2d other) noexcept { return std::sqrt(dot(other - one, other - one)); }

// The places edges end at, each once: places nearer than `within` are the first of them.
class Places {
public:
    explicit Places(double within) : within_(within) {}
    std::size_t number(Vec2d place) {
        for (auto near = by_x_.lower_bound(place.x - within_); near != by_x_.end() && near->first <= place.x + within_; ++near)
            if (apart(at_[near->second], place) <= within_) return near->second;
        by_x_.emplace(place.x, at_.size());
        at_.push_back(place);
        return at_.size() - 1;
    }
    [[nodiscard]] Vec2d at(std::size_t number) const noexcept { return at_[number]; }

private:
    double                          within_;
    std::vector<Vec2d>              at_;
    std::multimap<double, std::size_t> by_x_;
};

struct Source {
    Vec2d from;
    Edge  edge;
};
struct Cut {
    double      at;
    std::size_t place;
};
// A piece of an edge, between two places.
struct Piece {
    std::size_t from, to;
    Edge        edge;      // from the place `from`; ends at the place `to`
    std::size_t source;
    double      begin, end;  // on the source
    std::array<bool, 2> odd{};  // whether each region draws it an odd number of times
};

// Where a cubic crosses itself: the two places on it, one and the same. From B(s) = B(t) with s ≠ t, which is linear in
// s + t and s² + st + t².
std::optional<std::pair<double, double>> loop_of(Vec2d from, const Edge& edge) noexcept {
    if (edge.kind != Edge::Kind::cubic) return std::nullopt;
    const Vec2d third = edge.to - from + (edge.first - edge.second) * 3, second = (from - edge.first * 2 + edge.second) * 3, first = (edge.first - from) * 3;
    const double both = cross(third, second);
    if (both == 0) return std::nullopt;
    const double sum = -cross(third, first) / both, squares = -cross(first, second) / both, product = sum * sum - squares;
    const double inside = sum * sum - 4 * product;
    if (!(inside > 0)) return std::nullopt;
    const double one = (sum - std::sqrt(inside)) / 2, other = (sum + std::sqrt(inside)) / 2;
    if (!(one >= 0 && other <= 1)) return std::nullopt;
    return std::pair{one, other};
}
// The same edge with the axes the other way round: what goes up it goes across.
Edge lying(Edge edge) noexcept {
    for (Vec2d* at : {&edge.to, &edge.first, &edge.second}) std::swap(at->x, at->y);
    edge.clockwise = !edge.clockwise;
    return edge;
}

Vec2d unit(Vec2d way) noexcept {
    const double long_ = std::sqrt(dot(way, way));
    return long_ > 0 ? way * (1 / long_) : Vec2d{1, 0};
}
// The angle from `one` clockwise to `other`, above 0 and up to a full turn, as a number that grows with it (no trigonometry).
double clockwise(Vec2d one, Vec2d other) noexcept {
    const double along = dot(one, other), aside = -cross(one, other);
    const double slope = along / std::max(std::abs(along) + std::abs(aside), 1e-300);
    const double turned = aside >= 0 ? 1 - slope : 3 + slope;  // 0 … 4
    return turned > 1e-12 ? turned : 4;
}

bool same_line(const Edge& one, Vec2d from, const Edge& next, double within) noexcept {
    const Vec2d first = one.to - from, second = next.to - one.to;
    const double long_ = std::sqrt(dot(first, first));
    return dot(first, second) > 0 && std::abs(cross(first, second)) <= within * (long_ + std::sqrt(dot(second, second)));
}
// Two pieces one after the other that are one edge: of one part, on one line or one circle gone round the same way.
std::optional<Edge> joined(const Piece& one, const Piece& next, Vec2d from, const std::vector<Source>& sources, double within) {
    const Edge &first = one.edge, &second = next.edge;
    if (first.part != second.part || first.kind != second.kind) return std::nullopt;
    Edge out = first;
    out.to = second.to;
    if (first.kind == Edge::Kind::line) return same_line(first, from, second, within) && !(out.to == from) ? std::optional{out} : std::nullopt;
    if (first.kind == Edge::Kind::arc)
        return apart(first.first, second.first) <= within && first.clockwise == second.clockwise && std::abs(apart(from, first.first) - apart(first.to, second.first)) <= within ? std::optional{out} : std::nullopt;
    // A curve cut where nothing came of it: the source's own piece, whole.
    if (one.source != next.source || one.end != next.begin) return std::nullopt;
    const Source& source = sources[one.source];
    out = piece_of(source.from, source.edge, one.begin, next.end);
    out.to = second.to;
    return out;
}

}  // namespace

std::expected<Region, std::string> combine(const Region& first, const Region& second, Combine how) {
    if (const auto good = check(first); !good) return std::unexpected("the first region: " + good.error());
    if (const auto good = check(second); !good) return std::unexpected("the second region: " + good.error());

    // The edges of both, their parts by name.
    Region out;
    std::vector<Source> sources;
    std::array<std::size_t, 2> ends{};  // where each region's edges end
    edges::Extent extent;
    const std::array<const Region*, 2> both{&first, &second};
    for (std::size_t operand = 0; operand < 2; ++operand) {
        for (const Contour& contour : both[operand]->contours) {
            Vec2d from = contour.from;
            for (Edge edge : contour.edges) {
                const std::string& name = both[operand]->parts[edge.part];
                const auto known = std::ranges::find(out.parts, name);
                edge.part = static_cast<std::uint32_t>(known - out.parts.begin());
                if (known == out.parts.end()) out.parts.push_back(name);
                sources.push_back({from, edge});
                extent.join(edges::extent_of(from, edge));
                from = edge.to;
            }
        }
        ends[operand] = sources.size();
    }
    if (sources.empty()) return Region{};
    const double across = std::max(extent.high.x - extent.low.x, extent.high.y - extent.low.y);
    const double within = 1e-10 * across + 1e-13 * std::max({std::abs(extent.low.x), std::abs(extent.low.y), std::abs(extent.high.x), std::abs(extent.high.y)});

    // Where each edge is cut: at its ends and where it meets another.
    Places places(within);
    std::vector<std::vector<Cut>> cuts(sources.size());
    for (std::size_t which = 0; which < sources.size(); ++which)
        cuts[which] = {{0, places.number(sources[which].from)}, {1, places.number(sources[which].edge.to)}};
    std::vector<edges::Extent> extents;
    for (const Source& source : sources) extents.push_back(edges::extent_of(source.from, source.edge));
    std::vector<std::size_t> order(sources.size());
    std::ranges::iota(order, std::size_t{0});
    std::ranges::stable_sort(order, {}, [&](std::size_t which) { return extents[which].low.x; });
    std::vector<std::pair<std::size_t, std::size_t>> pairs;
    for (std::size_t at = 0; at < order.size(); ++at)
        for (std::size_t next = at + 1; next < order.size() && extents[order[next]].low.x <= extents[order[at]].high.x + within; ++next)
            if (extents[order[at]].near(extents[order[next]], within)) pairs.emplace_back(std::min(order[at], order[next]), std::max(order[at], order[next]));
    std::ranges::sort(pairs);
    for (const auto& [one, other] : pairs)
        for (const Meeting& meeting : meetings(sources[one].from, sources[one].edge, sources[other].from, sources[other].edge, within)) {
            const std::size_t place = places.number(meeting.at);
            cuts[one].push_back({meeting.one, place});
            cuts[other].push_back({meeting.other, place});
        }

    for (std::size_t which = 0; which < sources.size(); ++which)
        if (const auto loop = loop_of(sources[which].from, sources[which].edge)) {
            const std::size_t place = places.number(point_at(sources[which].from, sources[which].edge, loop->first));
            cuts[which].push_back({loop->first, place});
            cuts[which].push_back({loop->second, place});
        }

    // The pieces, each once.
    std::vector<Piece> pieces;
    std::multimap<std::pair<std::size_t, std::size_t>, std::size_t> between;
    for (std::size_t which = 0; which < sources.size(); ++which) {
        std::vector<Cut>& mine = cuts[which];
        std::ranges::stable_sort(mine, {}, &Cut::at);
        const Source& source = sources[which];
        Cut last = mine.front();
        for (std::size_t next = 1; next < mine.size(); ++next) {
            const Cut cut = mine[next];
            const Vec2d from = places.at(last.place), to = places.at(cut.place);
            Edge edge = piece_of(source.from, source.edge, last.at, cut.at);
            edge.to = to;
            // Two cuts that are next to nothing apart along the edge are one place, or a step straight across: never an arc
            // or a curve, which between places a hair out of order would go the long way round.
            if (apart(point_at(source.from, source.edge, (last.at + cut.at) / 2), point_at(source.from, source.edge, last.at)) <= 4 * within) {
                if (last.place == cut.place) {
                    last.at = cut.at;
                    continue;
                }
                edge = {.kind = Edge::Kind::line, .to = to, .part = edge.part};
            }
            const std::pair key{std::min(last.place, cut.place), std::max(last.place, cut.place)};
            const Vec2d middle = point_at(from, edge, 0.5);
            const std::size_t operand = which < ends[0] ? 0 : 1;
            std::size_t known = pieces.size();
            for (auto [at, end] = between.equal_range(key); at != end && known == pieces.size(); ++at) {
                const Piece& other = pieces[at->second];
                if (apart(point_at(places.at(other.from), other.edge, 0.5), middle) <= 4 * within) known = at->second;
            }
            if (known == pieces.size()) {
                between.emplace(key, pieces.size());
                pieces.push_back({last.place, cut.place, edge, which, last.at, cut.at});
            }
            pieces[known].odd[operand] = !pieces[known].odd[operand];
            last = cut;
        }
    }

    // What each side of a piece is in, and whether what is asked differs between them. The way out from its middle goes
    // across if the piece rises more than it goes across there, and up if not.
    const auto asked = [&](bool one, bool other) {
        switch (how) {
        case Combine::unite: return one || other;
        case Combine::subtract: return one && !other;
        case Combine::intersect: return one && other;
        case Combine::exclude: return one != other;
        }
        return false;
    };
    struct Placed {
        Vec2d         from;
        Edge          edge;
        edges::Extent extent;
    };
    std::array<std::vector<Placed>, 2> drawn;  // as they are, and with the axes changed over
    for (const Piece& piece : pieces) {
        const Vec2d from = places.at(piece.from);
        const Edge other = lying(piece.edge);
        drawn[0].push_back({from, piece.edge, edges::extent_of(from, piece.edge)});
        drawn[1].push_back({{from.y, from.x}, other, edges::extent_of({from.y, from.x}, other)});
    }
    std::vector<Piece> kept;
    for (std::size_t which = 0; which < pieces.size(); ++which) {
        const Piece& piece = pieces[which];
        const Vec2d from = places.at(piece.from), middle = point_at(from, piece.edge, 0.5), way = direction_at(from, piece.edge, 0.5);
        const std::size_t turned = std::abs(way.y) >= std::abs(way.x) ? 0 : 1;
        const Vec2d start = turned ? Vec2d{middle.y, middle.x} : middle;
        std::array<bool, 2> beyond{};  // on the side the way goes out to, in each region
        for (std::size_t other = 0; other < pieces.size(); ++other) {
            const Placed& placed = drawn[turned][other];
            // The piece itself is crossed where the way begins (not counted), and may be again further on, as a circle is.
            const Vec2d out_from = other == which ? start + Vec2d{within, 0} : start;
            if (placed.extent.low.y > out_from.y || placed.extent.high.y < out_from.y || placed.extent.high.x < out_from.x) continue;
            if (edges::right_of(placed.from, placed.edge, out_from) % 2 != 0)
                for (std::size_t operand = 0; operand < 2; ++operand) beyond[operand] = beyond[operand] != pieces[other].odd[operand];
        }
        // Across the piece itself, the other side.
        const bool left_is_beyond = turned ? way.x > 0 : way.y < 0;
        const bool out_there = asked(beyond[0], beyond[1]), here = asked(beyond[0] != piece.odd[0], beyond[1] != piece.odd[1]);
        if (out_there == here) continue;
        Piece one = piece;
        if ((left_is_beyond ? out_there : here) == false) {
            one.edge = piece_of(from, piece.edge, 1, 0);
            one.edge.to = from;
            std::swap(one.from, one.to);
            std::swap(one.begin, one.end);
        }
        kept.push_back(one);
    }

    // Walked into contours: at a place, on to the first way out clockwise from the way back, so that what is kept stays on the
    // left; where the walk comes to a place again, what lies between is a contour of its own.
    std::multimap<std::size_t, std::size_t> leaving;  // a place: the pieces that begin there
    std::vector<std::size_t> degree;
    const auto count = [&](std::size_t place) -> std::size_t& {
        if (place >= degree.size()) degree.resize(place + 1);
        return degree[place];
    };
    for (std::size_t which = 0; which < kept.size(); ++which) {
        leaving.emplace(kept[which].from, which);
        ++count(kept[which].from), ++count(kept[which].to);
    }
    std::vector<bool> used(kept.size(), false);
    std::vector<std::vector<Piece>> loops;
    for (std::size_t start = 0; start < kept.size(); ++start) {
        if (used[start]) continue;
        std::vector<std::size_t> walk;
        std::map<std::size_t, std::size_t> seen;  // a place: where in the walk it was left
        std::size_t current = start;
        for (;;) {
            used[current] = true;
            seen.emplace(kept[current].from, walk.size());
            walk.push_back(current);
            const std::size_t end = kept[current].to;
            if (const auto again = seen.find(end); again != seen.end()) {
                const std::size_t cut = again->second;
                std::vector<Piece> loop;
                for (std::size_t at = cut; at < walk.size(); ++at) loop.push_back(kept[walk[at]]), seen.erase(kept[walk[at]].from);
                walk.resize(cut);
                loops.push_back(std::move(loop));
                if (walk.empty()) break;
            }
            // The way back, a little way along the piece that came.
            const Piece& came = kept[walk.back()];
            const Vec2d here = places.at(end), back = unit(point_at(places.at(came.from), came.edge, 1 - 1e-4) - here);
            double best = 5;
            std::size_t chosen = kept.size();
            for (auto [at, last] = leaving.equal_range(end); at != last; ++at) {
                if (used[at->second]) continue;
                const Piece& piece = kept[at->second];
                const double turned = clockwise(back, unit(point_at(here, piece.edge, 1e-4) - here));
                if (turned < best) best = turned, chosen = at->second;
            }
            if (chosen == kept.size()) return std::unexpected(std::string("the two do not combine to closed outlines: edges of one region cross each other within a ten thousand millionth of its size; move them apart"));
            current = chosen;
        }
    }

    // Pieces that are one edge again are one edge; parts left are numbered in the order they had.
    for (const std::vector<Piece>& loop : loops) {
        std::vector<Piece> run;
        const auto take = [&](const Piece& piece) {
            if (!run.empty() && count(run.back().to) == 2)
                if (const auto one = joined(run.back(), piece, places.at(run.back().from), sources, within)) {
                    run.back().edge = *one, run.back().to = piece.to, run.back().end = piece.end;
                    return;
                }
            run.push_back(piece);
        };
        for (const Piece& piece : loop) take(piece);
        while (run.size() > 1 && count(run.back().to) == 2) {
            const auto one = joined(run.back(), run.front(), places.at(run.back().from), sources, within);
            if (!one) break;
            run.front().from = run.back().from, run.front().edge = *one, run.front().begin = run.back().begin;
            run.pop_back();
        }
        Contour contour{places.at(run.front().from), {}};
        for (const Piece& piece : run) contour.edges.push_back(piece.edge);
        // What has no room in it is nothing.
        if (std::abs(edges::signed_area(contour)) > within * across) out.contours.push_back(std::move(contour));
    }
    std::vector<std::string> names;
    std::vector<bool> left(out.parts.size(), false);
    for (const Contour& contour : out.contours)
        for (const Edge& edge : contour.edges) left[edge.part] = true;
    std::vector<std::uint32_t> number(out.parts.size(), 0);
    for (std::size_t part = 0; part < out.parts.size(); ++part)
        if (left[part]) number[part] = static_cast<std::uint32_t>(names.size()), names.push_back(out.parts[part]);
    for (Contour& contour : out.contours)
        for (Edge& edge : contour.edges) edge.part = number[edge.part];
    out.parts = std::move(names);
    return out;
}

}  // namespace mlibs::geom
