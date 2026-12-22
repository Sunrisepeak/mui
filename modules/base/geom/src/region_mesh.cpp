// mlibs.geom.api:region — a region with a thickness as a shape: each edge cut for the view, the flat faces triangles
// between those cuts, the walls on the rims of the faces that have no neighbour within. So the mesh is closed whatever the
// cuts are, and a wall and a face that meet have the same corners.
//
// How an edge is cut is a function of the view alone, at halves of halves: finely where its bend or its nearness asks and the
// view has it (or a face it bounds), coarsely where not; closer and closer about the place nearest the eye, on arcs and
// straight edges alike, so that no corner far off decides where a place close by is drawn. A face near the eye has further
// corners of its own about the place under it, for the same reason.
module mlibs.geom.api;

import std;
import mlibs.math;
import mlibs.message;
import :region_triangles;

namespace mlibs::geom {

namespace {

namespace det = mlibs::math::det;

double along(Vec3d one, Vec3d other) noexcept { return one.x * other.x + one.y * other.y + one.z * other.z; }
double long_of(Vec3d vector) noexcept { return std::sqrt(along(vector, vector)); }
Vec3d times(Vec3d vector, Vec3d by) noexcept { return {vector.x * by.x, vector.y * by.y, vector.z * by.z}; }
Vec3d turned(const mlibs::math::Quat& by, Vec3d vector) noexcept {
    const Vec3d axis{by.x, by.y, by.z};
    const auto cross = [](Vec3d one, Vec3d other) { return Vec3d{one.y * other.z - one.z * other.y, one.z * other.x - one.x * other.z, one.x * other.y - one.y * other.x}; };
    const Vec3d twice = cross(axis, vector) * 2.0;
    return vector + twice * static_cast<double>(by.w) + cross(axis, twice);
}
// A half of a half … of one, no more than `wanted`.
double half_of(double wanted) noexcept {
    double step = 1;
    while (step > wanted && step > 0x1p-40) step *= 0.5;
    return step;
}

// One edge of the region, ready to be cut: a rim of the faces and the foot of a wall.
struct Rim {
    Vec2d         from;
    Edge          edge;
    std::uint32_t part = 0;       // the shape's: the region's plus the two faces
    double        length = 0;
    double        bend = 0;       // how much its way changes at most, per square of `t`; 0: straight
    double        radius = 0, sweep = 0;  // an arc's
    double        out = 1;        // where matter is: +1 the outward side is to the right of the way along it, −1 to the left
    int           pieces = 1;     // as few as it is ever cut into, a power of two
    std::vector<double> always;   // places it is cut at in every view: where it touches another
};

struct PlateCuts {
    std::vector<std::vector<double>> at;    // each side's places, 0 to 1
    std::vector<double>              up;    // the walls', 0 to 1 of the thickness
    std::vector<Vec2d>               more;  // the faces' own places near the eye
    Vec3d                            middle;
    bool                             even = true;
    friend bool operator==(const PlateCuts& one, const PlateCuts& other) noexcept {
        return one.even == other.even && one.middle == other.middle && one.up == other.up && one.at == other.at && one.more == other.more;
    }
};

struct Plate {
    Region            region;
    double            thickness = 0;
    std::vector<Rim> rims;
    std::vector<std::size_t> begins;  // the first side of each contour, and the count of them
    Vec2d             low, high;
};

// The largest power of two no more than a number above 0 (exact: the number's own exponent).
double power_below(double value) noexcept {
    int exponent = 0;
    std::frexp(value, &exponent);
    return std::ldexp(0.5, exponent);
}

int power_of_two(double wanted) noexcept {
    int out = 1;
    while (out < wanted && out < (1 << 16)) out *= 2;
    return out;
}

Plate plate_of(const Region& region, double thickness) {
    Plate out;
    out.region = region;
    out.thickness = std::isfinite(thickness) && thickness > 0 ? thickness : 0;
    if (!check(region)) out.region = {};
    edges::Extent extent;
    const std::vector<int> deep = edges::depths(out.region);
    for (std::size_t which = 0; which < out.region.contours.size(); ++which) {
        const Contour& contour = out.region.contours[which];
        // Matter on the left of the way round a contour held (an even depth) that goes counter-clockwise, and so on.
        const bool left = (edges::signed_area(contour) > 0) == (deep[which] % 2 == 0);
        out.begins.push_back(out.rims.size());
        Vec2d from = contour.from;
        for (std::size_t index = 0; index < contour.edges.size(); ++index) {
            const Edge& edge = contour.edges[index];
            Rim rim{.from = from, .edge = edge, .part = edge.part + 2, .length = length(contour, index), .out = left ? 1.0 : -1.0};
            if (edge.kind == Edge::Kind::arc) {
                rim.radius = *radius(contour, index);
                rim.sweep = rim.length / rim.radius;
                rim.bend = rim.radius * rim.sweep * rim.sweep;
                rim.pieces = power_of_two(rim.sweep / (det::pi / 8));
            } else if (edge.kind != Edge::Kind::line) {
                const Vec2d first = from - edge.first * 2 + (edge.kind == Edge::Kind::cubic ? edge.second : edge.to);
                rim.bend = 2 * std::sqrt(first.x * first.x + first.y * first.y);
                if (edge.kind == Edge::Kind::cubic) {
                    const Vec2d second = edge.first - edge.second * 2 + edge.to;
                    rim.bend = 3 * std::max(rim.bend, 2 * std::sqrt(second.x * second.x + second.y * second.y));
                }
                rim.pieces = rim.bend > 0 ? 8 : 1;
            }
            out.rims.push_back(std::move(rim));
            extent.join(edges::extent_of(from, edge));
            from = edge.to;
        }
    }
    out.begins.push_back(out.rims.size());
    if (!out.rims.empty()) out.low = extent.low, out.high = extent.high;
    // Where edges touch within themselves (a hole tangent to the outline): a corner of both in every view.
    const double within = 1e-10 * std::max(out.high.x - out.low.x, out.high.y - out.low.y);
    for (std::size_t one = 0; one < out.rims.size(); ++one) {
        const edges::Extent mine = edges::extent_of(out.rims[one].from, out.rims[one].edge);
        for (std::size_t other = one + 1; other < out.rims.size(); ++other) {
            if (!mine.near(edges::extent_of(out.rims[other].from, out.rims[other].edge), within)) continue;
            for (const Meeting& meeting : meetings(out.rims[one].from, out.rims[one].edge, out.rims[other].from, out.rims[other].edge, within)) {
                if (meeting.one > 1e-9 && meeting.one < 1 - 1e-9) out.rims[one].always.push_back(meeting.one);
                if (meeting.other > 1e-9 && meeting.other < 1 - 1e-9) out.rims[other].always.push_back(meeting.other);
            }
        }
    }
    return out;
}

// Places from 0 to 1 closer and closer to `about`, the nearest `step` from it and each next four times as far.
void close_about(std::vector<double>& out, double about, double step) {
    if (step >= 0.5) return;
    about = std::clamp(std::round(about / step) * step, 0.0, 1.0);
    out.push_back(about);
    for (double far = step; far < 1; far *= 4) out.push_back(about - far), out.push_back(about + far);
}
void tidy(std::vector<double>& places) {
    std::erase_if(places, [](double at) { return !(at >= 0 && at <= 1); });
    places.push_back(0), places.push_back(1);
    std::ranges::sort(places);
    const auto same = std::ranges::unique(places);
    places.erase(same.begin(), same.end());
}

// What of the view an edge's cuts need: which faces show, and the eye in the shape's own axes, sized and not.
struct View {
    const Asked& asked;
    Vec3d        size, eye, own;  // the sizes, not signed; the eye in the sized shape's axes; the eye in the shape's own
    std::vector<Bounding> bounds;
    bool         top = true, bottom = true;
};

View view_of(const Asked& asked, double thickness) {
    const Vec3d size{std::max(std::abs(asked.size.x), 1e-300), std::max(std::abs(asked.size.y), 1e-300), std::max(std::abs(asked.size.z), 1e-300)};
    const mlibs::math::Quat back{-asked.turn.x, -asked.turn.y, -asked.turn.z, asked.turn.w};
    const Vec3d eye = turned(back, asked.eye);
    const auto divided = [&](double value, double by) { return value / (std::abs(by) > 1e-300 ? by : 1e-300); };
    View out{asked, size, eye, {divided(eye.x, asked.size.x), divided(eye.y, asked.size.y), divided(eye.z, asked.size.z)}, {}};
    for (const Bounding& side : asked.bounds) {
        // A side of the view, in the shape's own axes before its sizes.
        const Vec3d inward = turned(back, side.inward);
        out.bounds.push_back({times(inward, asked.size), side.offset});
    }
    out.top = out.own.z > thickness;
    out.bottom = out.own.z < (thickness > 0 ? 0.0 : thickness);
    if (thickness == 0) out.bottom = out.top = out.own.z != 0;  // (one face, seen from either side)
    return out;
}
// Whether the box from `low` to `high`, in the shape's own units, is wholly outside the view.
bool outside(const View& view, Vec3d low, Vec3d high) noexcept {
    const Vec3d middle = (low + high) * 0.5, half = (high - low) * 0.5;
    return std::ranges::any_of(view.bounds, [&](const Bounding& side) {
        return along(side.inward, middle) + std::abs(side.inward.x) * half.x + std::abs(side.inward.y) * half.y + std::abs(side.inward.z) * half.z + side.offset < 0;
    });
}
// How far the box is from the eye, in sized units.
double far_from(const View& view, Vec3d low, Vec3d high) noexcept {
    const auto past = [](double value, double from, double to) { return value < from ? from - value : value > to ? value - to : 0.0; };
    return long_of(times({past(view.own.x, low.x, high.x), past(view.own.y, low.y, high.y), past(view.own.z, low.z, high.z)}, view.size));
}

// Whether a stretch of a side's wall faces the eye somewhere.
bool faces(const Rim& rim, double begin, double end, const View& view) {
    const Vec2d eye{view.own.x, view.own.y};
    if (rim.edge.kind == Edge::Kind::arc) {
        const Vec2d middle = rim.edge.first, toward = eye - middle;
        // Outward from the middle where matter is within the circle.
        const double radially = (rim.out > 0) != rim.edge.clockwise ? 1 : -1;
        double most = -std::numeric_limits<double>::infinity();
        for (const double t : {begin, (begin + end) / 2, end}) {
            const Vec2d place = point_at(rim.from, rim.edge, t) - middle;
            most = std::max(most, radially * ((toward.x * place.x + toward.y * place.y) / rim.radius - rim.radius));
        }
        // (What the places between may add to the three.)
        const double angle = rim.sweep * (end - begin) / 4;
        return most + std::sqrt(toward.x * toward.x + toward.y * toward.y) * angle * angle / 2 >= 0;
    }
    if (rim.edge.kind != Edge::Kind::line) return true;
    const Vec2d way = rim.edge.to - rim.from, off = eye - rim.from;
    return rim.out * (way.y * off.x - way.x * off.y) >= 0;
}

// The cuts of one side for a view that is near: halved where the piece is too coarse for how near it is, if it is seen.
void cut_rim(const Rim& rim, const View& view, double thickness, double begin, double end, int depth, std::vector<double>& out) {
    const double step = end - begin;
    const Vec2d one = point_at(rim.from, rim.edge, begin), other = point_at(rim.from, rim.edge, end);
    const double sag = rim.bend * step * step / 8;
    const Vec2d low{std::min(one.x, other.x) - sag, std::min(one.y, other.y) - sag}, high{std::max(one.x, other.x) + sag, std::max(one.y, other.y) + sag};
    const Vec3d foot{low.x, low.y, 0}, head{high.x, high.y, thickness};
    double near = std::numeric_limits<double>::infinity();
    const auto look = [&](Vec3d from, Vec3d to) {
        if (!outside(view, from, to)) near = std::min(near, far_from(view, from, to));
    };
    if (view.top) look({low.x, low.y, thickness}, head);
    if (view.bottom) look(foot, {high.x, high.y, 0});
    if (thickness > 0 && faces(rim, begin, end, view)) look(foot, head);
    if (near == std::numeric_limits<double>::infinity()) return;  // none of it is wanted
    const double large = std::max(view.size.x, view.size.y), within = view.asked.apart * std::max(near, view.asked.nearest) / std::max(view.asked.pixels, 1e-12);
    if (depth >= 40 || out.size() > 4096 || rim.bend * large * step * step / 8 <= within) return;
    const double middle = (begin + end) / 2;
    out.push_back(middle);
    cut_rim(rim, view, thickness, begin, middle, depth + 1, out);
    cut_rim(rim, view, thickness, middle, end, depth + 1, out);
}

PlateCuts cuts_of(const Plate& plate, const Asked& asked) {
    PlateCuts out;
    out.up = {0, 1};
    const double thickness = plate.thickness;
    const View view = view_of(asked, thickness);
    const Vec3d low{plate.low.x, plate.low.y, 0}, high{plate.high.x, plate.high.y, thickness};
    const double reach = long_of(times((high - low) * 0.5, view.size)), away = far_from(view, low, high);
    constexpr double large_in_picture = 1024;
    out.even = away > 0 && asked.pixels * reach <= large_in_picture * away;
    const double large = std::max(view.size.x, view.size.y);
    for (const Rim& rim : plate.rims) {
        std::vector<double>& at = out.at.emplace_back(rim.always);
        if (out.even) {
            const double within = asked.apart * std::max(away, asked.nearest) / std::max(asked.pixels, 1e-12);
            const int pieces = std::max(rim.pieces, power_of_two(std::sqrt(rim.bend * large / (8 * within))));
            for (int piece = 1; piece < pieces; ++piece) at.push_back(static_cast<double>(piece) / pieces);
        } else {
            for (int piece = 0; piece < rim.pieces; ++piece) {
                const double begin = static_cast<double>(piece) / rim.pieces, end = static_cast<double>(piece + 1) / rim.pieces;
                if (piece) at.push_back(begin);
                cut_rim(rim, view, thickness, begin, end, 0, at);
            }
            // Closer and closer about its place nearest the eye, if that place is wanted.
            const double t = edges::nearest(rim.from, rim.edge, {view.own.x, view.own.y}).first;
            const Vec2d place = point_at(rim.from, rim.edge, t);
            const Vec3d foot{place.x, place.y, 0}, head{place.x, place.y, thickness};
            const double near = std::max(far_from(view, foot, head), asked.nearest), across = rim.length * large;
            const bool wanted = (view.top || view.bottom || faces(rim, t, t, view)) && !(outside(view, foot, head));
            if (wanted && across > 0) close_about(at, t, half_of(near / across));
        }
        tidy(at);
    }
    if (out.even) {
        out.middle = (low + high) * 0.5;
        return out;
    }
    // The place of the shape nearest the eye, which the corners are given from, as closely as a step of the cuts has it.
    const Vec3d nearest{std::clamp(view.own.x, low.x, high.x), std::clamp(view.own.y, low.y, high.y), std::clamp(view.own.z, 0.0, thickness)};
    const double near = std::max(far_from(view, {nearest.x, nearest.y, nearest.z}, {nearest.x, nearest.y, nearest.z}), asked.nearest);
    const auto whole = [&](double value, double size) {
        const double step = power_below(std::max(near / size, 1e-300));
        return std::round(value / step) * step;
    };
    out.middle = {whole(nearest.x, view.size.x), whole(nearest.y, view.size.y), whole(nearest.z, view.size.z)};
    if (thickness > 0) {
        const double across = thickness * view.size.z;
        close_about(out.up, std::clamp(view.own.z / thickness, 0.0, 1.0), half_of(near / across));
        tidy(out.up);
    }
    // The faces' own corners about the place under the eye, each ring four times as far as the one before.
    const double extent = std::max((high.x - low.x) * view.size.x, (high.y - low.y) * view.size.y);
    for (const double level : {thickness, 0.0}) {
        if ((level == thickness ? !view.top : !view.bottom) || (level == 0 && thickness == 0)) continue;
        const Vec2d under{std::clamp(view.own.x, low.x, high.x), std::clamp(view.own.y, low.y, high.y)};
        const double off = std::max(far_from(view, {under.x, under.y, level}, {under.x, under.y, level}), asked.nearest);
        if (off * 8 >= extent) continue;
        const double first = power_below(off);
        const auto snapped = [&](double value, double size) { return std::round(value * size / first) * first / size; };
        const Vec2d middle{snapped(under.x, view.size.x), snapped(under.y, view.size.y)};
        const auto add = [&](Vec2d place, double ring) {
            // Within the region, and not so near its edge that it makes a sliver there.
            if (!holds(plate.region, place)) return;
            for (const Rim& rim : plate.rims)
                if (edges::nearest(rim.from, rim.edge, place).second * std::min(view.size.x, view.size.y) < ring / 4) return;
            out.more.push_back(place);
        };
        add(middle, first);
        for (double ring = first; ring < extent; ring *= 4)
            for (const Vec2d way : {Vec2d{1, 0}, Vec2d{1, 1}, Vec2d{0, 1}, Vec2d{-1, 1}, Vec2d{-1, 0}, Vec2d{-1, -1}, Vec2d{0, -1}, Vec2d{1, -1}})
                add({middle.x + way.x * ring / view.size.x, middle.y + way.y * ring / view.size.y}, ring);
        break;  // (the two faces have the same corners within)
    }
    return out;
}

// The boundary as places and the steps between them, a step knowing its side and where on it.
struct Boundary {
    struct Step {
        std::int32_t from, to;
        std::size_t  rim;
        double       begin, end;
    };
    std::vector<Vec2d> places;
    std::vector<Step>  steps;
};

Boundary boundary_of(const Plate& plate, const std::vector<std::vector<double>>& at) {
    Boundary out;
    std::map<std::pair<double, double>, std::int32_t> numbers;
    const auto number = [&](Vec2d place) {
        const auto [known, added] = numbers.try_emplace({place.x, place.y}, static_cast<std::int32_t>(out.places.size()));
        if (added) out.places.push_back(place);
        return known->second;
    };
    for (std::size_t which = 0; which < plate.rims.size(); ++which) {
        const Rim& rim = plate.rims[which];
        std::int32_t previous = number(rim.from);
        for (std::size_t piece = 1; piece < at[which].size(); ++piece) {
            const std::int32_t next = number(point_at(rim.from, rim.edge, at[which][piece]));
            if (next != previous) out.steps.push_back({previous, next, which, at[which][piece - 1], at[which][piece]});
            previous = next;
        }
    }
    return out;
}

// Steps that cross, halved, until none does: coarse chords of an edge can cross what the edge itself does not.
void uncross(const Plate& plate, std::vector<std::vector<double>>& at) {
    for (int round = 0; round < 24; ++round) {
        const Boundary boundary = boundary_of(plate, at);
        const auto place = [&](std::int32_t which) { return boundary.places[static_cast<std::size_t>(which)]; };
        std::vector<std::size_t> order(boundary.steps.size());
        std::ranges::iota(order, std::size_t{0});
        const auto left = [&](std::size_t step) { return std::min(place(boundary.steps[step].from).x, place(boundary.steps[step].to).x); };
        const auto right = [&](std::size_t step) { return std::max(place(boundary.steps[step].from).x, place(boundary.steps[step].to).x); };
        std::ranges::sort(order, {}, left);
        const auto turn_of = [](Vec2d begin, Vec2d end, Vec2d other_begin) { return (end.x - begin.x) * (other_begin.y - begin.y) - (end.y - begin.y) * (other_begin.x - begin.x); };
        std::set<std::size_t> crossed;
        for (std::size_t first = 0; first < order.size(); ++first)
            for (std::size_t next = first + 1; next < order.size() && left(order[next]) <= right(order[first]); ++next) {
                const Boundary::Step &one = boundary.steps[order[first]], &other = boundary.steps[order[next]];
                if (one.from == other.from || one.from == other.to || one.to == other.from || one.to == other.to) continue;
                const Vec2d begin = place(one.from), end = place(one.to), other_begin = place(other.from), other_end = place(other.to);
                if (turn_of(begin, end, other_begin) * turn_of(begin, end, other_end) < 0 && turn_of(other_begin, other_end, begin) * turn_of(other_begin, other_end, end) < 0) crossed.insert(order[first]), crossed.insert(order[next]);
            }
        if (crossed.empty()) return;
        std::set<std::size_t> changed;
        for (const std::size_t step : crossed) {
            const Boundary::Step& one = boundary.steps[step];
            if (plate.rims[one.rim].bend > 0) at[one.rim].push_back((one.begin + one.end) / 2), changed.insert(one.rim);
        }
        if (changed.empty()) return;  // (straight edges cross: nothing a cut would mend)
        for (const std::size_t rim : changed) tidy(at[rim]);
    }
}

ClusteredMesh build(const Plate& plate, const PlateCuts& cuts) {
    std::vector<std::vector<double>> at = cuts.at;
    uncross(plate, at);
    const Boundary boundary = boundary_of(plate, at);
    triangles::Mesh flat(boundary.places);
    // Which side and where each step between two places came from, for the walls.
    std::map<std::pair<std::int32_t, std::int32_t>, std::size_t> from_step;
    for (std::size_t step = 0; step < boundary.steps.size(); ++step) {
        const Boundary::Step& one = boundary.steps[step];
        if (flat.keep(one.from, one.to)) from_step.try_emplace({std::min(one.from, one.to), std::max(one.from, one.to)}, step);
    }
    for (const Vec2d place : cuts.more) flat.insert(place);
    const std::vector<bool> inside = flat.inside();
    const std::span<const triangles::Mesh::Triangle> found = flat.triangles();
    const std::span<const Vec2d> places = flat.places();

    const Vec3d middle = cuts.middle;
    const double thickness = plate.thickness, wide = std::max(plate.high.x - plate.low.x, 1e-300), tall = std::max(plate.high.y - plate.low.y, 1e-300);
    Mesh mesh;
    std::vector<std::uint32_t> runs, parts;
    const auto corner = [&](Vec2d place, double height, Vec3 normal, Vec4 tangent, Vec2 uv) {
        const auto which = static_cast<std::uint32_t>(mesh.positions.size());
        mesh.positions.push_back(mlibs::math::narrowed(Vec3d{place.x, place.y, height} - middle));
        mesh.normals.push_back(normal), mesh.tangents.push_back(tangent), mesh.uvs.push_back(uv);
        return which;
    };
    std::uint32_t run = 0, run_part = 0;
    const auto close_run = [&] {
        if (run) runs.push_back(run), parts.push_back(run_part), run = 0;
    };
    const auto triangle = [&](std::uint32_t one, std::uint32_t two, std::uint32_t three, std::uint32_t part) {
        const Vec3 at_one = mesh.positions[one], at_two = mesh.positions[two], at_three = mesh.positions[three];
        if (at_one == at_two || at_two == at_three || at_three == at_one) return;  // no room in it, and its sides cancel
        if (part != run_part || run == most_cluster_triangles) close_run(), run_part = part;
        for (const std::uint32_t index : {one, two, three}) mesh.indices.push_back(index);
        ++run;
    };

    // The two faces: the triangles within, the same turned over below. In bands across, so that a cluster's are near one another.
    std::vector<std::size_t> order;
    for (std::size_t which = 0; which < found.size(); ++which)
        if (inside[which]) order.push_back(which);
    const std::size_t bands = 1 + static_cast<std::size_t>(std::sqrt(static_cast<double>(order.size()) / most_cluster_triangles));
    std::ranges::sort(order, {}, [&](std::size_t which) {
        const auto& corners = found[which].corner;
        const Vec2d first = places[static_cast<std::size_t>(corners[0])], second = places[static_cast<std::size_t>(corners[1])], third = places[static_cast<std::size_t>(corners[2])];
        const double x = (first.x + second.x + third.x) / 3, y = (first.y + second.y + third.y) / 3;
        const auto band = static_cast<std::size_t>(std::clamp((y - plate.low.y) / tall * static_cast<double>(bands), 0.0, static_cast<double>(bands - 1)));
        return std::pair{band, band % 2 ? -x : x};
    });
    for (const bool top : {true, false}) {
        std::vector<std::uint32_t> made(places.size(), std::numeric_limits<std::uint32_t>::max());
        const auto at_face = [&](std::int32_t place) {
            std::uint32_t& known = made[static_cast<std::size_t>(place)];
            const Vec2d where = places[static_cast<std::size_t>(place)];
            if (known == std::numeric_limits<std::uint32_t>::max())
                known = corner(where, top ? thickness : 0, {0, 0, top ? 1.0f : -1.0f}, {1, 0, 0, top ? 1.0f : -1.0f},
                               {static_cast<float>((where.x - plate.low.x) / wide), static_cast<float>(1 - (where.y - plate.low.y) / tall)});
            return known;
        };
        for (const std::size_t which : order) {
            const auto& corners = found[which].corner;
            const std::uint32_t first = at_face(corners[0]), second = at_face(corners[1]), third = at_face(corners[2]);
            if (top) triangle(first, second, third, 1);
            else triangle(first, third, second, 0);
        }
        close_run();
    }
    // The walls: up each side of a face that has nothing within across it, along the edge it was cut from.
    if (thickness > 0) {
        struct Wall {
            std::size_t  step;
            std::int32_t from, to;  // matter to the left
            double       walked;
        };
        std::vector<Wall> walls;
        for (std::size_t which = 0; which < found.size(); ++which) {
            if (!inside[which]) continue;
            for (std::size_t side = 0; side < 3; ++side) {
                const std::int32_t across = found[which].across[side];
                if (across >= 0 && inside[static_cast<std::size_t>(across)]) continue;
                const std::int32_t tail = found[which].corner[(side + 1) % 3], head = found[which].corner[(side + 2) % 3];
                const auto step = from_step.find({std::min(tail, head), std::max(tail, head)});
                if (step != from_step.end()) walls.push_back({step->second, tail, head, 0});
            }
        }
        std::ranges::sort(walls, {}, [&](const Wall& wall) { return std::pair{boundary.steps[wall.step].rim, boundary.steps[wall.step].begin}; });
        for (const Wall& wall : walls) {
            const Boundary::Step& step = boundary.steps[wall.step];
            const Rim& rim = plate.rims[step.rim];
            const Vec2d tail = places[static_cast<std::size_t>(wall.from)], head = places[static_cast<std::size_t>(wall.to)], way = head - tail;
            const double long_ = std::sqrt(way.x * way.x + way.y * way.y);
            const Vec2d out{way.y / long_, -way.x / long_};  // to the right of the way, where matter is not
            // At each end the edge's own way out, turned to the same side as the step's.
            const auto normal = [&](Vec2d place) {
                Vec2d outward = out;
                if (rim.edge.kind == Edge::Kind::arc) {
                    outward = (place - rim.edge.first) * (1 / rim.radius);
                } else if (rim.edge.kind != Edge::Kind::line) {
                    const Vec2d tangent = direction_at(rim.from, rim.edge, place == tail ? step.begin : step.end);
                    const double size = std::sqrt(tangent.x * tangent.x + tangent.y * tangent.y);
                    if (size > 0) outward = {tangent.y / size, -tangent.x / size};
                }
                if (outward.x * out.x + outward.y * out.y < 0) outward = outward * -1.0;
                return Vec3{static_cast<float>(outward.x), static_cast<float>(outward.y), 0};
            };
            const Vec3 one = normal(tail), other = normal(head);
            const Vec4 tangent{static_cast<float>(way.x / long_), static_cast<float>(way.y / long_), 0, 1};
            const float u0 = static_cast<float>(step.begin), u1 = static_cast<float>(step.end);
            for (std::size_t level = 0; level + 1 < cuts.up.size(); ++level) {
                const double low = cuts.up[level] * thickness, high = cuts.up[level + 1] * thickness;
                const float v0 = static_cast<float>(1 - cuts.up[level]), v1 = static_cast<float>(1 - cuts.up[level + 1]);
                const std::uint32_t first = corner(tail, low, one, tangent, {u0, v0}), second = corner(head, low, other, tangent, {u1, v0}),
                                    third = corner(head, high, other, tangent, {u1, v1}), fourth = corner(tail, high, one, tangent, {u0, v1});
                triangle(first, second, third, rim.part);
                triangle(first, third, fourth, rim.part);
            }
        }
        close_run();
    }
    ClusteredMesh out = clustered(std::move(mesh), runs).value_or(ClusteredMesh{});
    for (std::size_t which = 0; which < out.clusters.size() && which < parts.size(); ++which) out.clusters[which].part = parts[which];
    return out;
}

struct CutPlate final : Drawn {
    PlateCuts cuts;
};

class PlateShape final : public Shape {
public:
    explicit PlateShape(Plate plate) : plate_(std::move(plate)) {}
    Box3 bounds() const override {
        return {{static_cast<float>(plate_.low.x), static_cast<float>(plate_.low.y), 0}, {static_cast<float>(plate_.high.x), static_cast<float>(plate_.high.y), static_cast<float>(plate_.thickness)}};
    }
    std::shared_ptr<const Drawn> drawn_for(const Asked& asked, std::shared_ptr<const Drawn> before) const override {
        PlateCuts cuts = cuts_of(plate_, asked);
        // (`before` is this shape's own, so a `CutPlate`.)
        if (before && static_cast<const CutPlate&>(*before).cuts == cuts) return before;
        if (!cuts.even) return made(std::move(cuts));
        const std::scoped_lock lock(mutex_);
        for (const auto& one : alike_)
            if (one->cuts == cuts) return one;
        return alike_.emplace_back(made(std::move(cuts)));
    }
    std::string part_name(std::uint32_t part) const override {
        if (part == 0) return "bottom";
        if (part == 1) return "top";
        return part - 2 < plate_.region.parts.size() ? plate_.region.parts[part - 2] : std::string{};
    }

private:
    std::shared_ptr<const CutPlate> made(PlateCuts cuts) const {
        auto out = std::make_shared<CutPlate>();
        out->mesh = build(plate_, cuts);
        out->bounds = geom::bounds(out->mesh.mesh);
        out->middle = cuts.middle, out->cuts = std::move(cuts);
        return out;
    }

    Plate                                                plate_;
    mutable std::mutex                                   mutex_;
    mutable std::vector<std::shared_ptr<const CutPlate>> alike_;
};

}  // namespace

std::shared_ptr<const Shape> shape_of(const Region& region, double thickness) { return std::make_shared<PlateShape>(plate_of(region, thickness)); }

ClusteredMesh mesh_of(const Region& region, double thickness, double within) {
    const Plate plate = plate_of(region, thickness);
    PlateCuts cuts;
    cuts.up = {0, 1};
    const double near = std::max(within, 1e-12 * std::max(plate.high.x - plate.low.x, plate.high.y - plate.low.y));
    for (const Rim& rim : plate.rims) {
        std::vector<double>& at = cuts.at.emplace_back(rim.always);
        const int pieces = std::max(rim.pieces, power_of_two(std::sqrt(rim.bend / (8 * near))));
        for (int piece = 1; piece < pieces; ++piece) at.push_back(static_cast<double>(piece) / pieces);
        tidy(at);
    }
    return build(plate, cuts);
}

}  // namespace mlibs::geom
