// mlibs.geom.api:region — regions combined, on their exact edges; and the region that contours which cross fill.
//
// Every place two edges cross or touch is found on the edges themselves and made one place; each edge is cut there, and
// what two edges share is one piece. A piece stays where what is asked differs from one side of it to the other, turned so
// that what is kept lies to its left, and the pieces are walked into contours. What is on a side of a piece is told by the
// pieces alone, by a way out from its middle, so that the answers agree with what is drawn however near two edges run.
// Nothing is flattened and no grid decides: a hole that reaches a millionth past an edge is a notch that deep. However many
// are combined, it is done once: a word's letters cost what their edges cost.
module mlibs.geom.api;

import std;
import mlibs.math;
import mlibs.message;

namespace mlibs::geom {

namespace {

double dot(Vec2d one, Vec2d other) noexcept { return one.x * other.x + one.y * other.y; }
double cross(Vec2d one, Vec2d other) noexcept { return one.x * other.y - one.y * other.x; }
double apart(Vec2d one, Vec2d other) noexcept { return std::sqrt(dot(other - one, other - one)); }

constexpr std::size_t none = std::numeric_limits<std::size_t>::max();

// The places edges end at, each once: places nearer than `within` are the first of them. Found by the square of a net
// they lie in, one far wider than `within`, and those beside it where they lie near its edge.
class Places {
public:
    Places(double within, std::size_t expected) : within_(within), square_(within * 1024), heads_(std::bit_ceil(expected * 2 + 16), none) { at_.reserve(expected), next_.reserve(expected); }
    std::size_t number(Vec2d place) {
        const auto [low_x, high_x] = squares(place.x);
        const auto [low_y, high_y] = squares(place.y);
        for (double x = low_x; x <= high_x; ++x)
            for (double y = low_y; y <= high_y; ++y)
                for (std::size_t known = heads_[slot(x, y)]; known != none; known = next_[known])
                    if (apart(at_[known], place) <= within_) return known;
        std::size_t& head = heads_[slot(std::floor(place.x / square_), std::floor(place.y / square_))];
        at_.push_back(place), next_.push_back(head);
        return head = at_.size() - 1;
    }
    [[nodiscard]] Vec2d at(std::size_t number) const noexcept { return at_[number]; }
    [[nodiscard]] std::size_t count() const noexcept { return at_.size(); }

private:
    [[nodiscard]] std::pair<double, double> squares(double along) const noexcept { return {std::floor((along - within_) / square_), std::floor((along + within_) / square_)}; }
    [[nodiscard]] std::size_t slot(double x, double y) const noexcept {
        const std::uint64_t mixed = (std::bit_cast<std::uint64_t>(x + 0.0) * 0x9e3779b97f4a7c15u) ^ (std::bit_cast<std::uint64_t>(y + 0.0) * 0xc2b2ae3d27d4eb4fu);
        return static_cast<std::size_t>((mixed ^ mixed >> 32) * 0x9e3779b97f4a7c15u >> 20) & (heads_.size() - 1);
    }

    double                   within_, square_;
    std::vector<Vec2d>       at_;
    std::vector<std::size_t> next_, heads_;  // the places of one slot, one after another
};

struct Source {
    Vec2d from;
    Edge  edge;
};
// Where a source is cut.
struct Cut {
    std::size_t source;
    double      at;
    std::size_t place;
};
// A piece of an edge, between two places.
struct Piece {
    std::size_t from, to;
    Edge        edge;      // from the place `from`; ends at the place `to`
    std::size_t source;
    double      begin, end;  // on the source
    std::size_t drawn = none;   // who draws it, the first of them (`Drawn`)
    std::size_t next = none;    // another between the same places
};
// That one of what is combined draws a piece: how often, less how often the other way.
struct Drawn {
    std::size_t operand;
    int         turns;
    std::size_t next;
};
// One of what is combined: its contours, and which places they fill.
struct Operand {
    std::span<const Contour>     contours;
    std::span<const std::string> parts;
    FillRule                     rule = FillRule::even_odd;
};
// The pieces by how high they lie: those a way out at a height may cross, without looking at the others.
class Heights {
public:
    Heights(std::span<const edges::Extent> of) {
        for (const edges::Extent& one : of) low_ = std::min(low_, one.low.y), high_ = std::max(high_, one.high.y);
        const std::size_t count = std::clamp<std::size_t>(of.size() / 2, 1, 512);
        share_ = high_ > low_ ? static_cast<double>(count) / (high_ - low_) : 0;
        begins_.assign(count + 1, 0);
        const auto each = [&](const auto& take) {
            for (std::size_t which = 0; which < of.size(); ++which)
                for (std::size_t bin = bin_of(of[which].low.y), last = bin_of(of[which].high.y); bin <= last; ++bin) take(which, bin);
        };
        each([&](std::size_t, std::size_t bin) { ++begins_[bin + 1]; });
        for (std::size_t bin = 0; bin < count; ++bin) begins_[bin + 1] += begins_[bin];
        pieces_.resize(begins_.back());
        std::vector<std::size_t> next(begins_.begin(), begins_.end() - 1);
        each([&](std::size_t which, std::size_t bin) { pieces_[next[bin]++] = which; });
    }
    [[nodiscard]] std::span<const std::size_t> at(double height) const noexcept {
        const std::size_t bin = bin_of(height);
        return std::span(pieces_).subspan(begins_[bin], begins_[bin + 1] - begins_[bin]);
    }

private:
    [[nodiscard]] std::size_t bin_of(double height) const noexcept { return static_cast<std::size_t>(std::clamp((height - low_) * share_, 0.0, static_cast<double>(begins_.size() - 2))); }

    double low_ = std::numeric_limits<double>::infinity(), high_ = -std::numeric_limits<double>::infinity(), share_ = 0;
    std::vector<std::size_t> begins_, pieces_;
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

std::expected<Region, std::string> arranged(std::span<const Operand> of, Combine how) {
    // The edges of all, their parts by name.
    Region out;
    std::vector<Source> sources;
    std::vector<std::size_t> operand_of;  // of a source
    std::map<std::string_view, std::uint32_t> named;
    edges::Extent extent;
    for (std::size_t operand = 0; operand < of.size(); ++operand) {
        std::vector<std::uint32_t> number(of[operand].parts.size(), std::numeric_limits<std::uint32_t>::max());
        for (const Contour& contour : of[operand].contours) {
            Vec2d from = contour.from;
            for (Edge edge : contour.edges) {
                std::uint32_t& part = number[edge.part];
                if (part == std::numeric_limits<std::uint32_t>::max()) {
                    const auto [known, fresh] = named.emplace(of[operand].parts[edge.part], static_cast<std::uint32_t>(out.parts.size()));
                    if (fresh) out.parts.push_back(of[operand].parts[edge.part]);
                    part = known->second;
                }
                edge.part = part;
                sources.push_back({from, edge});
                operand_of.push_back(operand);
                extent.join(edges::extent_of(from, edge));
                from = edge.to;
            }
        }
    }
    if (sources.empty()) return Region{};
    const double across = std::max(extent.high.x - extent.low.x, extent.high.y - extent.low.y);
    const double within = 1e-10 * across + 1e-13 * std::max({std::abs(extent.low.x), std::abs(extent.low.y), std::abs(extent.high.x), std::abs(extent.high.y)});

    // Where each edge is cut: at its ends and where it meets another.
    Places places(within, 2 * sources.size());
    std::vector<Cut> cuts;
    cuts.reserve(4 * sources.size());
    for (std::size_t which = 0; which < sources.size(); ++which)
        cuts.push_back({which, 0, places.number(sources[which].from)}), cuts.push_back({which, 1, places.number(sources[which].edge.to)});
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
    std::vector<Meeting> met;
    for (const auto& [one, other] : pairs) {
        edges::meetings(sources[one].from, sources[one].edge, sources[other].from, sources[other].edge, within, met);
        for (const Meeting& meeting : met) {
            const std::size_t place = places.number(meeting.at);
            cuts.push_back({one, meeting.one, place}), cuts.push_back({other, meeting.other, place});
        }
    }

    for (std::size_t which = 0; which < sources.size(); ++which)
        if (const auto loop = loop_of(sources[which].from, sources[which].edge)) {
            const std::size_t place = places.number(point_at(sources[which].from, sources[which].edge, loop->first));
            cuts.push_back({which, loop->first, place}), cuts.push_back({which, loop->second, place});
        }
    std::ranges::stable_sort(cuts, [](const Cut& one, const Cut& other) { return one.source != other.source ? one.source < other.source : one.at < other.at; });

    // The pieces, each once.
    std::vector<Piece> pieces;
    std::vector<Drawn> drawn_by;
    pieces.reserve(cuts.size()), drawn_by.reserve(cuts.size());
    std::vector<std::size_t> between(places.count(), none);  // the lower of its two places: the pieces there
    for (std::size_t first = 0, end = 0; first < cuts.size(); first = end) {
        const std::size_t which = cuts[first].source;
        for (end = first; end < cuts.size() && cuts[end].source == which;) ++end;
        const Source& source = sources[which];
        Cut last = cuts[first];
        for (std::size_t next = first + 1; next < end; ++next) {
            const Cut cut = cuts[next];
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
            const std::size_t low = std::min(last.place, cut.place), high = std::max(last.place, cut.place);
            std::size_t known = between[low];
            while (known != none && !(std::max(pieces[known].from, pieces[known].to) == high && apart(point_at(places.at(pieces[known].from), pieces[known].edge, 0.5), point_at(from, edge, 0.5)) <= 4 * within)) known = pieces[known].next;
            const bool fresh = known == none;
            if (fresh) {
                known = pieces.size();
                pieces.push_back({.from = last.place, .to = cut.place, .edge = edge, .source = which, .begin = last.at, .end = cut.at, .next = between[low]});
                between[low] = known;
            }
            Piece& piece = pieces[known];
            const int turn = fresh || dot(direction_at(from, edge, 0.5), direction_at(places.at(piece.from), piece.edge, 0.5)) >= 0 ? 1 : -1;
            std::size_t by = piece.drawn;
            while (by != none && drawn_by[by].operand != operand_of[which]) by = drawn_by[by].next;
            if (by == none) drawn_by.push_back({operand_of[which], turn, piece.drawn}), piece.drawn = drawn_by.size() - 1;
            else drawn_by[by].turns += turn;
            last = cut;
        }
    }

    // What each side of a piece is in, and whether what is asked differs between them: told by a way out from its middle,
    // which goes across if the piece rises more than it goes across there, and up if not. Where a piece ends and one other
    // goes on, its sides go on too, so a way out is followed once for each stretch between places where more meet.
    std::vector<int> turns(of.size());  // how often each goes round a place
    const auto asked = [&] {
        std::size_t inside = 0;
        for (std::size_t operand = 0; operand < of.size(); ++operand)
            inside += of[operand].rule == FillRule::nonzero ? turns[operand] != 0 : turns[operand] % 2 != 0;
        switch (how) {
        case Combine::unite: return inside > 0;
        case Combine::subtract: return inside == 1 && (of.front().rule == FillRule::nonzero ? turns.front() != 0 : turns.front() % 2 != 0);
        case Combine::intersect: return inside == of.size();
        case Combine::exclude: return inside % 2 != 0;
        }
        return false;
    };
    const auto count_in = [&](const Piece& piece, int by) {
        for (std::size_t at = piece.drawn; at != none; at = drawn_by[at].next) turns[drawn_by[at].operand] += drawn_by[at].turns * by;
    };
    // The pieces as they are, and with the axes changed over: made when a way out goes there.
    struct Seen {
        std::vector<Vec2d>         from;
        std::vector<Edge>          edge;
        std::vector<edges::Extent> span;
        std::optional<Heights>     heights;
    };
    std::array<Seen, 2> as_seen;
    const auto seen_by = [&](std::size_t turned) -> const Seen& {
        Seen& seen = as_seen[turned];
        if (seen.heights) return seen;
        seen.from.reserve(pieces.size()), seen.edge.reserve(pieces.size()), seen.span.reserve(pieces.size());
        for (const Piece& piece : pieces) {
            const Vec2d from = places.at(piece.from);
            seen.from.push_back(turned ? Vec2d{from.y, from.x} : from), seen.edge.push_back(turned ? lying(piece.edge) : piece.edge);
            seen.span.push_back(edges::extent_of(seen.from.back(), seen.edge.back()));
        }
        seen.heights.emplace(seen.span);
        return seen;
    };
    // Whether what is asked holds to the left of a piece, and to its right.
    struct Sides {
        bool told = false, left = false, right = false;
    };
    const auto look_out = [&](std::size_t which) -> Sides {
        const Piece& piece = pieces[which];
        const Vec2d from = places.at(piece.from), middle = point_at(from, piece.edge, 0.5), way = direction_at(from, piece.edge, 0.5);
        const std::size_t turned = std::abs(way.y) >= std::abs(way.x) ? 0 : 1;
        const Vec2d start = turned ? Vec2d{middle.y, middle.x} : middle;
        const Seen& seen = seen_by(turned);
        std::ranges::fill(turns, 0);  // on the side the way goes out to
        for (const std::size_t other : seen.heights->at(start.y)) {
            const edges::Extent& span = seen.span[other];
            // The piece itself is crossed where the way begins (not counted), and may be again further on, as a circle is.
            const Vec2d out_from = other == which ? start + Vec2d{within, 0} : start;
            if (span.low.y > out_from.y || span.high.y < out_from.y || span.high.x < out_from.x) continue;
            // (With the axes changed over, what goes round one way goes round the other.)
            if (const int crossed = edges::right_of(seen.from[other], seen.edge[other], out_from)) count_in(pieces[other], turned ? -crossed : crossed);
        }
        // Across the piece itself, the other side: gone round once more to its left than to its right.
        const bool left_is_beyond = turned ? way.x > 0 : way.y < 0;
        const bool out_there = asked();
        count_in(piece, left_is_beyond ? -1 : 1);
        const bool here = asked();
        return {true, left_is_beyond ? out_there : here, left_is_beyond ? here : out_there};
    };
    std::vector<std::size_t> meet(places.count(), 0);  // how many pieces end at a place, and the last two
    std::vector<std::array<std::size_t, 2>> at_place(places.count(), {none, none});
    for (std::size_t which = 0; which < pieces.size(); ++which)
        for (const std::size_t place : {pieces[which].from, pieces[which].to}) at_place[place][meet[place]++ % 2] = which;
    std::vector<Sides> sides(pieces.size());
    std::vector<Piece> kept;
    for (std::size_t which = 0; which < pieces.size(); ++which) {
        if (!sides[which].told) {
            sides[which] = look_out(which);
            for (const bool onward : {true, false}) {
                // The sides as one goes along: on from its end, and back from where it begins.
                const bool left = onward ? sides[which].left : sides[which].right, right = onward ? sides[which].right : sides[which].left;
                std::size_t current = which, place = onward ? pieces[which].to : pieces[which].from;
                while (meet[place] == 2) {
                    const std::size_t next = at_place[place][0] == current ? at_place[place][1] : at_place[place][0];
                    if (sides[next].told) break;
                    const bool along = pieces[next].from == place;
                    sides[next] = {true, along ? left : right, along ? right : left};
                    current = next, place = along ? pieces[next].to : pieces[next].from;
                }
            }
        }
        if (sides[which].left == sides[which].right) continue;
        const Piece& piece = pieces[which];
        Piece one = piece;
        if (!sides[which].left) {
            const Vec2d from = places.at(piece.from);
            one.edge = piece_of(from, piece.edge, 1, 0);
            one.edge.to = from;
            std::swap(one.from, one.to);
            std::swap(one.begin, one.end);
        }
        kept.push_back(one);
    }

    // Walked into contours: at a place, on to the first way out clockwise from the way back, so that what is kept stays on the
    // left; where the walk comes to a place again, what lies between is a contour of its own.
    std::vector<std::size_t> leaving(places.count() + 1, 0), degree(places.count(), 0);  // a place: where the pieces that begin there are among `out_of`
    for (const Piece& piece : kept) ++leaving[piece.from + 1], ++degree[piece.from], ++degree[piece.to];
    for (std::size_t place = 0; place < places.count(); ++place) leaving[place + 1] += leaving[place];
    std::vector<std::size_t> out_of(kept.size()), filled(leaving.begin(), leaving.end() - 1);
    for (std::size_t which = 0; which < kept.size(); ++which) out_of[filled[kept[which].from]++] = which;
    std::vector<bool> used(kept.size(), false);
    std::vector<std::vector<Piece>> loops;
    std::vector<std::size_t> seen(places.count(), none);  // a place: where in the walk it was left
    for (std::size_t start = 0; start < kept.size(); ++start) {
        if (used[start]) continue;
        std::vector<std::size_t> walk;
        std::size_t current = start;
        for (;;) {
            used[current] = true;
            seen[kept[current].from] = walk.size();
            walk.push_back(current);
            const std::size_t end = kept[current].to;
            if (const std::size_t cut = seen[end]; cut != none) {
                std::vector<Piece> loop;
                for (std::size_t at = cut; at < walk.size(); ++at) loop.push_back(kept[walk[at]]), seen[kept[walk[at]].from] = none;
                walk.resize(cut);
                loops.push_back(std::move(loop));
                if (walk.empty()) break;
            }
            // The way back, a little way along the piece that came.
            const Piece& came = kept[walk.back()];
            const Vec2d here = places.at(end), back = unit(point_at(places.at(came.from), came.edge, 1 - 1e-4) - here);
            double best = 5;
            std::size_t chosen = kept.size();
            for (std::size_t at = leaving[end]; at < leaving[end + 1]; ++at) {
                if (used[out_of[at]]) continue;
                const Piece& piece = kept[out_of[at]];
                const double turned = clockwise(back, unit(point_at(here, piece.edge, 1e-4) - here));
                if (turned < best) best = turned, chosen = out_of[at];
            }
            if (chosen == kept.size()) return std::unexpected(std::string("these do not combine to closed outlines: edges of one cross each other within a ten thousand millionth of its size; move them apart"));
            current = chosen;
        }
    }

    // Pieces that are one edge again are one edge; parts left are numbered in the order they had.
    for (const std::vector<Piece>& loop : loops) {
        std::vector<Piece> run;
        const auto take = [&](const Piece& piece) {
            if (!run.empty() && degree[run.back().to] == 2)
                if (const auto one = joined(run.back(), piece, places.at(run.back().from), sources, within)) {
                    run.back().edge = *one, run.back().to = piece.to, run.back().end = piece.end;
                    return;
                }
            run.push_back(piece);
        };
        for (const Piece& piece : loop) take(piece);
        while (run.size() > 1 && degree[run.back().to] == 2) {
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

}  // namespace

std::expected<Region, std::string> combine(std::span<const Region> of, Combine how) {
    std::vector<Operand> operands;
    for (const Region& region : of) {
        if (const auto good = check(region); !good) return std::unexpected(mlibs::message::format("region {} of {}: {}", operands.size() + 1, of.size(), good.error()));
        operands.push_back({region.contours, region.parts});
    }
    return arranged(operands, how);
}

std::expected<Region, std::string> combine(const Region& first, const Region& second, Combine how) {
    const std::array<const Region*, 2> both{&first, &second};
    std::array<Operand, 2> operands;
    for (std::size_t which = 0; which < 2; ++which) {
        if (const auto good = check(*both[which]); !good) return std::unexpected((which ? "the second region: " : "the first region: ") + good.error());
        operands[which] = {both[which]->contours, both[which]->parts};
    }
    return arranged(operands, how);
}

std::expected<Region, std::string> region_of(const Region& drawn, FillRule rule) {
    if (const auto good = check(drawn); !good) return std::unexpected(good.error());
    const Operand one{drawn.contours, drawn.parts, rule};
    return arranged({&one, 1}, Combine::unite);
}

}  // namespace mlibs::geom
