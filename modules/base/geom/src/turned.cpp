// mlibs.geom.api:turned — a region turned about the y axis. Its surfaces are those its edges sweep, each cut along the edge
// and round the axis into blocks of cells, finely only where the view asks; two blocks, and two edges, that meet share every
// corner on what they meet along, so the mesh is closed. An edge on the axis sweeps nothing.
module mlibs.geom.api;

import std;
import mlibs.math;
import :region_cut;

namespace mlibs::geom {

namespace {

namespace det = mlibs::math::det;
using namespace cutting;

// A block of an edge's surface: from `t0` to `t1` along the edge and from `s0` to `s1` of a turn, cut evenly into `along`
// by `round` cells (powers of two, `most_across` at most).
struct Block {
    std::uint32_t rim = 0;
    double        t0 = 0, t1 = 1, s0 = 0, s1 = 1;
    std::uint32_t along = 1, round = 1;
    friend bool operator==(const Block& one, const Block& other) noexcept {
        return one.rim == other.rim && one.t0 == other.t0 && one.t1 == other.t1 && one.s0 == other.s0 && one.s1 == other.s1 && one.along == other.along && one.round == other.round;
    }
};
constexpr std::uint32_t most_across = 8;
struct TurnedCuts {
    std::vector<Block> blocks;  // each edge's surface cut into them, as finely as each place asks
    Vec3d              middle;
    bool               even = true;
    friend bool operator==(const TurnedCuts& one, const TurnedCuts& other) noexcept {
        return one.even == other.even && one.middle == other.middle && one.blocks == other.blocks;
    }
};

// A box in doubles, grown about places.
struct Box3d {
    Vec3d low{std::numeric_limits<double>::infinity(), std::numeric_limits<double>::infinity(), std::numeric_limits<double>::infinity()};
    Vec3d high{-std::numeric_limits<double>::infinity(), -std::numeric_limits<double>::infinity(), -std::numeric_limits<double>::infinity()};
    void  grow(Vec3d place) noexcept {
        low = {std::min(low.x, place.x), std::min(low.y, place.y), std::min(low.z, place.z)};
        high = {std::max(high.x, place.x), std::max(high.y, place.y), std::max(high.z, place.z)};
    }
    void spread(double by) noexcept { low = low - Vec3d{by, by, by}, high = high + Vec3d{by, by, by}; }
};

// A share of a turn's cosine and sine, exact at the quarters: the seam is one place bit for bit.
std::pair<double, double> around(double share) noexcept {
    share -= std::floor(share);
    const double quarters = share * 4;
    if (quarters == std::floor(quarters)) {
        constexpr std::array<std::pair<double, double>, 4> exact{{{1, 0}, {0, 1}, {-1, 0}, {0, -1}}};
        return exact[static_cast<std::size_t>(quarters) % 4];
    }
    return {det::cos(det::two_pi * share), det::sin(det::two_pi * share)};
}
Vec3d swept_to(Vec2d profile, std::pair<double, double> turn) noexcept { return {profile.x * turn.first, profile.y, -profile.x * turn.second}; }

// An edge of the profile as its surface is cut: its place at `t` and the way out of the matter there. An arc's middle,
// first angle and sweep are found once, not at every place.
struct Curve {
    Vec2d  from;
    Edge   edge;
    double radius = 0, begin = 0, sweep = 0;
    double out = 1;
    [[nodiscard]] std::pair<Vec2d, Vec2d> at(double t) const noexcept {
        if (edge.kind == Edge::Kind::arc) {
            const double angle = begin + sweep * t;
            const Vec2d radial{det::cos(angle), det::sin(angle)};
            const Vec2d place = t <= 0 ? from : t >= 1 ? edge.to : edge.first + radial * radius;
            return {place, radial * (sweep > 0 ? out : -out)};
        }
        const Vec2d way = direction_at(from, edge, t);
        const double size = std::sqrt(way.x * way.x + way.y * way.y);
        return {point_at(from, edge, t), size > 0 ? Vec2d{way.y / size, -way.x / size} * out : Vec2d{1, 0}};
    }
};
Curve curve_of(const Rim& rim) noexcept {
    Curve out{.from = rim.from, .edge = rim.edge, .out = rim.out};
    if (rim.edge.kind == Edge::Kind::arc) {
        out.radius = rim.radius;
        out.begin = det::atan2(rim.from.y - rim.edge.first.y, rim.from.x - rim.edge.first.x);
        out.sweep = rim.edge.clockwise ? -rim.sweep : rim.sweep;
    }
    return out;
}
// A place of an edge in the profile's plane: what arithmetic leaves next to the axis is on it.
Vec2d on_profile(Vec2d place, double near_axis) noexcept { return {place.x > near_axis ? place.x : 0.0, place.y}; }
bool on_axis(const Rim& rim) noexcept { return rim.edge.kind == Edge::Kind::line && rim.from.x == 0 && rim.edge.to.x == 0; }

// A block, cut into as many cells as how near it is asks, halved first where that is more than `most_across` one way: all
// of it alike where the shape is small in the picture (`even`: within that), else only what the view has and the eye
// faces, within what its nearness asks. `left` bounds how many are looked at.
void refine(const Rim& rim, const Curve& curve, const View& view, double even, const Block& cell, int depth, int& left, std::vector<Block>& out) {
    const double along = cell.t1 - cell.t0, round = cell.s1 - cell.s0;
    const double sag = rim.bend * along * along / 8;
    const double large = std::max({view.size.x, view.size.y, view.size.z});
    double widest = 0, facing = -std::numeric_limits<double>::infinity();
    Box3d box;
    std::array<std::pair<double, double>, 3> turns{};
    if (!(even > 0))
        for (int column = 0; column <= 2; ++column) turns[static_cast<std::size_t>(column)] = around(cell.s0 + round * column / 2);
    for (int row = 0; row <= 2; ++row) {
        const double t = cell.t0 + along * row / 2;
        const auto [profile, normal] = curve.at(t);
        widest = std::max(widest, profile.x);
        if (even > 0) continue;
        for (const auto& turn : turns) {
            const Vec3d place = swept_to(profile, turn), way = swept_to(normal, turn);
            box.grow(place);
            facing = std::max(facing, way.x * (view.own.x - place.x) + way.y * (view.own.y - place.y) + way.z * (view.own.z - place.z));
        }
    }
    widest += sag;
    // The surface bends both ways, and how far a triangle is off is the two sags together.
    const double along_off = sag * large, round_off = widest * large * (det::two_pi * round) * (det::two_pi * round) / 8;
    double within = even;
    bool seen = true;
    if (!(even > 0)) {
        // What the places between those looked at may add: the edge's bend and the ring's.
        const double more = sag + widest * (det::pi * round) * (det::pi * round) / 2;
        box.spread(more);
        seen = facing + (more + widest * det::pi * round + along * rim.length) / 2 >= 0 && !outside(view, box.low, box.high);
        if (seen) within = view.asked.apart * std::max(far_from(view, box.low, box.high), view.asked.nearest) / std::max(view.asked.pixels, 1e-12);
    }
    // As many cells each way as brings the two sags within it, the larger halved first.
    std::uint32_t across = 1, around_it = 1;
    double down = along_off, turn = round_off;
    while (seen && down + turn > within && across <= most_across && around_it <= most_across) {
        if (down >= turn) across *= 2, down /= 4;
        else around_it *= 2, turn /= 4;
    }
    if (depth >= 40 || --left < 0 || (across <= most_across && around_it <= most_across)) {
        Block made = cell;
        made.along = std::min(across, most_across), made.round = std::min(around_it, most_across);
        out.push_back(made);
        return;
    }
    const bool halve_along = across > most_across, halve_round = around_it > most_across;
    const double t = (cell.t0 + cell.t1) / 2, s = (cell.s0 + cell.s1) / 2;
    for (int row = 0; row < (halve_along ? 2 : 1); ++row)
        for (int column = 0; column < (halve_round ? 2 : 1); ++column) {
            Block part = cell;
            if (halve_along) (row ? part.t0 : part.t1) = t;
            if (halve_round) (column ? part.s0 : part.s1) = s;
            refine(rim, curve, view, even, part, depth + 1, left, out);
        }
}

TurnedCuts cuts_of_turned(const Plate& plate, std::span<const Curve> curves, const Asked& asked) {
    TurnedCuts out;
    const View view = view_of(asked, 0);
    const double wide = std::max(plate.high.x, 0.0);
    const Vec3d low{-wide, plate.low.y, -wide}, high{wide, plate.high.y, wide};
    const double reach = long_of(times((high - low) * 0.5, view.size)), away = far_from(view, low, high);
    out.even = away > 0 && asked.pixels * reach <= 1024 * away;
    const double even = out.even ? std::max(asked.apart * std::max(away, asked.nearest) / std::max(asked.pixels, 1e-12), 1e-300) : 0.0;
    constexpr int sectors = 16;
    for (std::uint32_t which = 0; which < plate.rims.size(); ++which) {
        const Rim& rim = plate.rims[which];
        if (on_axis(rim)) continue;
        std::vector<double> at = rim.always;
        for (int piece = 1; piece < rim.pieces; ++piece) at.push_back(static_cast<double>(piece) / rim.pieces);
        tidy(at);
        int left = 1 << 14;
        for (std::size_t piece = 0; piece + 1 < at.size(); ++piece)
            for (int sector = 0; sector < sectors; ++sector)
                refine(rim, curves[which], view, even, {which, at[piece], at[piece + 1], static_cast<double>(sector) / sectors, static_cast<double>(sector + 1) / sectors}, 0, left, out.blocks);
    }
    if (out.even) {
        out.middle = (low + high) * 0.5;
        return out;
    }
    // The place of the surface nearest the eye, which the corners are given from, as closely as a step of the cuts has it.
    const double from_axis = std::sqrt(view.own.x * view.own.x + view.own.z * view.own.z);
    const auto toward = around(det::atan2(-view.own.z, view.own.x) / det::two_pi);
    double near = std::numeric_limits<double>::infinity();
    Vec3d nearest{};
    for (const Rim& rim : plate.rims) {
        if (on_axis(rim)) continue;
        const Vec3d place = swept_to(point_at(rim.from, rim.edge, edges::nearest(rim.from, rim.edge, {from_axis, view.own.y}).first), toward);
        if (const double far = long_of(times(place - view.own, view.size)); far < near) near = far, nearest = place;
    }
    near = std::max(near, asked.nearest);
    const auto whole = [&](double value, double size) {
        const double step = power_below(std::max(near / size, 1e-300));
        return std::round(value / step) * step;
    };
    out.middle = {whole(nearest.x, view.size.x), whole(nearest.y, view.size.y), whole(nearest.z, view.size.z)};
    return out;
}

// The corners of one edge's surface, by {t of the edge, s of a turn}: which vertex each is, once one is made of it.
struct CornerHash {
    std::size_t operator()(const std::pair<double, double>& at) const noexcept {
        const std::uint64_t mixed = std::bit_cast<std::uint64_t>(at.first) * 0x9E3779B97F4A7C15u ^ std::bit_cast<std::uint64_t>(at.second);
        return static_cast<std::size_t>((mixed * 0xC2B2AE3D27D4EB4Fu) >> 17);
    }
};
using Corners = std::unordered_map<std::pair<double, double>, std::uint32_t, CornerHash>;
constexpr std::uint32_t unmade = std::numeric_limits<std::uint32_t>::max();

// The places that cut from `from` to `to` into `count` (a power of two), each the middle of its two neighbours, so that
// two blocks that meet have the same places to the bit.
void cut_evenly(double from, double to, std::uint32_t count, std::array<double, most_across + 1>& out) {
    out[0] = from, out[count] = to;
    for (std::uint32_t step = count; step > 1; step /= 2)
        for (std::uint32_t at = step / 2; at < count; at += step) out[at] = (out[at - step / 2] + out[at + step / 2]) / 2;
}

// The mesh of the blocks. A block's inner corners are its own; those on its sides are shared by every block that has one
// there (finer neighbours, a finer ring of the edge it meets), so there is no gap however unlike their sizes. All blocks
// halve the same sectors and pieces, so a side has a corner within it only if it has one at its middle.
ClusteredMesh build_turned(const Plate& plate, std::span<const Curve> curves, const TurnedCuts& cuts) {
    const double near_axis = 1e-12 * std::max(plate.high.x - plate.low.x, plate.high.y - plate.low.y);
    const auto wrapped = [](double share) { return share == 1 ? 0.0 : share; };
    // Where an edge ends the next begins, at one place: the two rings there are one.
    std::vector<std::size_t> next(plate.rims.size()), before(plate.rims.size());
    for (std::size_t contour = 0; contour + 1 < plate.begins.size(); ++contour)
        for (std::size_t which = plate.begins[contour]; which < plate.begins[contour + 1]; ++which) {
            next[which] = which + 1 == plate.begins[contour + 1] ? plate.begins[contour] : which + 1;
            before[next[which]] = which;
        }
    std::vector<Corners> corners(plate.rims.size());
    std::array<double, most_across + 1> along{}, round{};
    for (const Block& block : cuts.blocks) {
        Corners& mine = corners[block.rim];
        cut_evenly(block.t0, block.t1, block.along, along), cut_evenly(block.s0, block.s1, block.round, round);
        for (std::uint32_t at = 0; at <= block.round; ++at) mine.try_emplace({block.t0, wrapped(round[at])}, unmade), mine.try_emplace({block.t1, wrapped(round[at])}, unmade);
        for (std::uint32_t at = 1; at < block.along; ++at) mine.try_emplace({along[at], wrapped(block.s0)}, unmade), mine.try_emplace({along[at], wrapped(block.s1)}, unmade);
        if (block.along < 2 || block.round < 2)
            for (std::uint32_t row = 0; row <= block.along; ++row)
                for (std::uint32_t column = 0; column <= block.round; ++column) mine.try_emplace({along[row], wrapped(round[column])}, unmade);
        if (block.t1 == 1 && !on_axis(plate.rims[next[block.rim]]))
            for (std::uint32_t at = 0; at <= block.round; ++at) corners[next[block.rim]].try_emplace({0, wrapped(round[at])}, unmade);
        if (block.t0 == 0 && !on_axis(plate.rims[before[block.rim]]))
            for (std::uint32_t at = 0; at <= block.round; ++at) corners[before[block.rim]].try_emplace({1, wrapped(round[at])}, unmade);
    }

    Mesh mesh;
    std::vector<std::uint32_t> runs, parts;
    std::uint32_t count = 0;
    const auto close = [&](std::size_t which) {
        if (count) runs.push_back(count), parts.push_back(plate.rims[which].edge.part), count = 0;
    };
    const auto triangle = [&](std::size_t which, std::uint32_t one, std::uint32_t two, std::uint32_t three) {
        const Vec3 a = mesh.positions[one], b = mesh.positions[two], c = mesh.positions[three];
        if (a == b || b == c || c == a) return;  // on the axis: no room in it
        if (count == most_cluster_triangles) close(which);
        // Matter left of the way along the edge: the outside is seen with these in the order given.
        if (plate.rims[which].out > 0) mesh.indices.insert(mesh.indices.end(), {one, two, three});
        else mesh.indices.insert(mesh.indices.end(), {one, three, two});
        ++count;
    };
    // A corner made: the profile's place and way out at its `t`, the turn at its `s`.
    const auto put = [&](const std::pair<Vec2d, Vec2d>& profile, std::pair<double, double> turn, double t, double s) {
        const auto index = static_cast<std::uint32_t>(mesh.positions.size());
        mesh.positions.push_back(mlibs::math::narrowed(swept_to(on_profile(profile.first, near_axis), turn) - cuts.middle));
        mesh.normals.push_back(mlibs::math::narrowed(swept_to(profile.second, turn)));
        mesh.tangents.push_back({static_cast<float>(-turn.second), 0, static_cast<float>(-turn.first), 1});
        mesh.uvs.push_back({static_cast<float>(s), static_cast<float>(t)});
        return index;
    };
    const auto profile_at = [&](std::size_t which, double t) {
        auto out = curves[which].at(t);
        // (An edge's end is where the next begins, to the bit.)
        if (t == 1) out.first = plate.rims[next[which]].from;
        return out;
    };
    // One block's rows (the profile at each `t`), columns (the turn at each `s`), inner corners, and the corners on a
    // side in the order the side is walked.
    std::array<std::pair<Vec2d, Vec2d>, most_across + 1> rows{};
    std::array<std::pair<double, double>, most_across + 1> columns{};
    std::array<std::uint32_t, (most_across + 1) * (most_across + 1)> inner{};
    std::vector<std::pair<std::uint32_t, double>> side;  // a corner and how far along the side it is
    std::vector<std::uint32_t> about;
    for (std::size_t each = 0; each < cuts.blocks.size(); ++each) {
        const Block& block = cuts.blocks[each];
        const std::size_t which = block.rim;
        if (each && cuts.blocks[each - 1].rim != block.rim) close(cuts.blocks[each - 1].rim);
        Corners& known = corners[which];
        const std::uint32_t across = block.along, turns = block.round;
        cut_evenly(block.t0, block.t1, across, along), cut_evenly(block.s0, block.s1, turns, round);
        for (std::uint32_t row = 0; row <= across; ++row) rows[row] = profile_at(which, along[row]);
        for (std::uint32_t column = 0; column <= turns; ++column) columns[column] = around(round[column]);
        const auto vertex = [&](Corners::iterator at) {
            if (at->second == unmade) at->second = put(profile_at(which, at->first.first), around(at->first.second), at->first.first, at->first.second);
            return at->second;
        };
        // The side from one {t, s} to another: its two ends and every corner between, each with how far it is along.
        const auto walk = [&](std::pair<double, double> from, std::pair<double, double> to) {
            side.clear();
            const auto reach = [&](std::pair<double, double> place) { return std::abs(place.first - from.first) + std::abs(place.second - from.second); };
            const auto between = [&](this const auto& self, std::pair<double, double> low, std::pair<double, double> high) -> void {
                const std::pair<double, double> half{(low.first + high.first) / 2, (low.second + high.second) / 2};
                const auto found = known.find({half.first, wrapped(half.second)});
                if (found == known.end() || half == low || half == high) return;
                self(low, half);
                side.push_back({vertex(found), reach(half)});
                self(half, high);
            };
            side.push_back({vertex(known.find({from.first, wrapped(from.second)})), 0.0});
            between(from, to);
            side.push_back({vertex(known.find({to.first, wrapped(to.second)})), reach(to)});
        };
        if (across < 2 || turns < 2) {
            // No inner corners: each of its cells by the corners about it, two triangles or a fan from its middle.
            for (std::uint32_t row = 0; row < across; ++row)
                for (std::uint32_t column = 0; column < turns; ++column) {
                    const std::array<std::pair<double, double>, 4> ends{{{along[row], round[column]}, {along[row], round[column + 1]}, {along[row + 1], round[column + 1]}, {along[row + 1], round[column]}}};
                    about.clear();
                    for (std::size_t edge = 0; edge < 4; ++edge) {
                        walk(ends[edge], ends[(edge + 1) % 4]);
                        for (std::size_t at = 0; at + 1 < side.size(); ++at) about.push_back(side[at].first);
                    }
                    if (about.size() == 4) {
                        triangle(which, about[0], about[1], about[2]), triangle(which, about[0], about[2], about[3]);
                    } else {
                        const double t = (along[row] + along[row + 1]) / 2, s = (round[column] + round[column + 1]) / 2;
                        const std::uint32_t middle = put(profile_at(which, t), around(s), t, s);
                        for (std::size_t at = 0; at < about.size(); ++at) triangle(which, middle, about[at], about[(at + 1) % about.size()]);
                    }
                }
            continue;
        }
        const std::array<std::pair<double, double>, 4> ends{{{block.t0, block.s0}, {block.t0, block.s1}, {block.t1, block.s1}, {block.t1, block.s0}}};
        const auto at = [&](std::uint32_t row, std::uint32_t column) -> std::uint32_t& { return inner[row * (turns + 1) + column]; };
        for (std::uint32_t row = 1; row < across; ++row)
            for (std::uint32_t column = 1; column < turns; ++column) at(row, column) = put(rows[row], columns[column], along[row], round[column]);
        for (std::uint32_t row = 1; row + 1 < across; ++row)
            for (std::uint32_t column = 1; column + 1 < turns; ++column) {
                triangle(which, at(row, column), at(row, column + 1), at(row + 1, column + 1));
                triangle(which, at(row, column), at(row + 1, column + 1), at(row + 1, column));
            }
        // Each side, with its own blocks' corners and any finer neighbour's, joined to the inner row beside it: the two
        // walked together, whichever is behind stepping on.
        for (std::size_t edge = 0; edge < 4; ++edge) {
            const bool turning = edge % 2 == 0;  // a side of one `t`, walked round
            const std::uint32_t cells = turning ? turns : across;
            // The inner row's corners, and how far along the side each is, in the side's own direction.
            const auto beside = [&](std::uint32_t step) {
                const std::uint32_t along_side = edge < 2 ? step : cells - step;
                const std::uint32_t row = turning ? (edge == 0 ? 1 : across - 1) : along_side;
                const std::uint32_t column = turning ? along_side : (edge == 1 ? turns - 1 : 1);
                const double far = turning ? std::abs(round[along_side] - ends[edge].second) : std::abs(along[along_side] - ends[edge].first);
                return std::pair<std::uint32_t, double>{at(row, column), far};
            };
            walk(ends[edge], ends[(edge + 1) % 4]);
            std::size_t outer = 0;
            std::uint32_t step = 1;
            while (outer + 1 < side.size() || step + 1 < cells) {
                if (outer + 1 < side.size() && (step + 1 >= cells || side[outer + 1].second <= beside(step + 1).second)) {
                    triangle(which, side[outer].first, side[outer + 1].first, beside(step).first);
                    ++outer;
                } else {
                    triangle(which, side[outer].first, beside(step + 1).first, beside(step).first);
                    ++step;
                }
            }
        }
    }
    if (!cuts.blocks.empty()) close(cuts.blocks.back().rim);
    ClusteredMesh out = clustered(std::move(mesh), runs).value_or(ClusteredMesh{});
    for (std::size_t which = 0; which < out.clusters.size() && which < parts.size(); ++which) out.clusters[which].part = parts[which];
    return out;
}

struct CutTurned final : Drawn {
    TurnedCuts cuts;
};

class TurnedShape final : public Shape {
public:
    explicit TurnedShape(Plate profile) : profile_(std::move(profile)) {
        for (const Rim& rim : profile_.rims) curves_.push_back(curve_of(rim));
    }
    Box3 bounds() const override {
        const auto reach = static_cast<float>(std::max(profile_.high.x, 0.0));
        return {{-reach, static_cast<float>(profile_.low.y), -reach}, {reach, static_cast<float>(profile_.high.y), reach}};
    }
    std::shared_ptr<const Drawn> drawn_for(const Asked& asked, std::shared_ptr<const Drawn> before) const override {
        TurnedCuts cuts = cuts_of_turned(profile_, curves_, asked);
        // (`before` is this shape's own, so a `CutTurned`.)
        if (before && static_cast<const CutTurned&>(*before).cuts == cuts) return before;
        if (!cuts.even) return made(std::move(cuts));
        const std::scoped_lock lock(mutex_);
        for (const auto& one : alike_)
            if (one->cuts == cuts) return one;
        return alike_.emplace_back(made(std::move(cuts)));
    }
    std::string part_name(std::uint32_t part) const override { return part < profile_.region.parts.size() ? profile_.region.parts[part] : std::string{}; }

private:
    std::shared_ptr<const CutTurned> made(TurnedCuts cuts) const {
        auto out = std::make_shared<CutTurned>();
        out->mesh = build_turned(profile_, curves_, cuts);
        out->bounds = geom::bounds(out->mesh.mesh);
        out->middle = cuts.middle, out->cuts = std::move(cuts);
        return out;
    }

    Plate                                                 profile_;
    std::vector<Curve>                                    curves_;
    mutable std::mutex                                    mutex_;
    mutable std::vector<std::shared_ptr<const CutTurned>> alike_;
};

}  // namespace

std::shared_ptr<const Shape> turned(const Region& region) {
    Plate profile = cutting::plate_of(region, 0);
    const double size = std::max(profile.high.x - profile.low.x, profile.high.y - profile.low.y);
    if (profile.low.x < -1e-9 * size) profile = cutting::plate_of({}, 0);  // across the axis: nothing to turn
    return std::make_shared<TurnedShape>(std::move(profile));
}

std::shared_ptr<const Shape> capsule(double radius, double half_height) {
    if (!(radius > 0) || !std::isfinite(radius) || !std::isfinite(half_height)) return turned(Region{});
    const double half = std::max(half_height, 0.0);
    const auto to = [](Edge::Kind kind, Vec2d at, std::uint32_t part, Vec2d centre = {}) { return Edge{.kind = kind, .to = at, .first = centre, .part = part}; };
    Contour profile{.from = {0, -half - radius}, .edges = {}};
    profile.edges.push_back(to(Edge::Kind::arc, {radius, -half}, 0, {0, -half}));
    if (half > 0) profile.edges.push_back(to(Edge::Kind::line, {radius, half}, 1));
    profile.edges.push_back(to(Edge::Kind::arc, {0, half + radius}, 2, {0, half}));
    profile.edges.push_back(to(Edge::Kind::line, {0, -half - radius}, 3));
    return turned(Region{{std::move(profile)}, {"lower-cap", "side", "upper-cap", "axis"}});
}

std::shared_ptr<const Shape> cone(double radius, double height) {
    if (!(radius > 0) || !(height > 0) || !std::isfinite(radius) || !std::isfinite(height)) return turned(Region{});
    const auto line = [](Vec2d at, std::uint32_t part) { return Edge{.kind = Edge::Kind::line, .to = at, .part = part}; };
    const double half = height / 2;
    return turned(Region{{Contour{{0, -half}, {line({radius, -half}, 0), line({0, half}, 1), line({0, -half}, 2)}}}, {"base", "side", "axis"}});
}

}  // namespace mlibs::geom
