// mlibs.geom.api:edit — a path's anchors and handles edited, a pen's path, shapes, path data written (see edit.cppm).
module mlibs.geom.api;

import std;
import mlibs.math;

namespace mlibs::geom {

namespace {

namespace det = mlibs::math::det;

constexpr double pi = 3.14159265358979323846;
// A quarter circle as one cubic: each handle this share of the radius along the tangent.
constexpr double kappa = 0.55228474983079339840;

struct D2 {
    double x = 0, y = 0;
};
D2 wide(Point p) { return {p.x, p.y}; }
Point narrow(D2 p) { return {static_cast<float>(p.x), static_cast<float>(p.y)}; }
D2 lerp(D2 a, D2 b, double t) { return {a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t}; }
double length(D2 a, D2 b) { return std::sqrt((b.x - a.x) * (b.x - a.x) + (b.y - a.y) * (b.y - a.y)); }

// A contour as anchors; the segment from anchor i to i + 1 (a closed contour's last to its first) is a line when
// neither has a handle facing it, else a cubic (a missing handle at its anchor).
struct Anchored {
    std::vector<Anchor> nodes;
    bool closed = false;
};

std::vector<Anchored> read(PathView path) {
    std::vector<Anchored> out;
    std::size_t point = 0;
    for (const PathVerb verb : path.verbs) {
        switch (verb) {
            case PathVerb::move:
                out.push_back({.nodes = {Anchor{.at = path.points[point], .in = {}, .out = {}, .contour = out.size()}}, .closed = false});
                point += 1;
                break;
            case PathVerb::line:
                if (out.empty()) return out;
                out.back().nodes.push_back({.at = path.points[point], .in = {}, .out = {}, .contour = out.size() - 1});
                point += 1;
                break;
            case PathVerb::quad: {
                if (out.empty()) return out;
                const D2 start = wide(out.back().nodes.back().at), control = wide(path.points[point]), end = wide(path.points[point + 1]);
                out.back().nodes.back().out = narrow(lerp(start, control, 2.0 / 3.0));
                out.back().nodes.push_back({.at = path.points[point + 1], .in = narrow(lerp(end, control, 2.0 / 3.0)), .out = {}, .contour = out.size() - 1});
                point += 2;
                break;
            }
            case PathVerb::cubic:
                if (out.empty()) return out;
                out.back().nodes.back().out = path.points[point];
                out.back().nodes.push_back({.at = path.points[point + 2], .in = path.points[point + 1], .out = {}, .contour = out.size() - 1});
                point += 3;
                break;
            case PathVerb::close:
                if (out.empty()) return out;
                out.back().closed = true;
                // Back on its first anchor: that anchor, counted once, takes the last one's handle.
                if (auto& nodes = out.back().nodes; nodes.size() > 1 && nodes.back().at == nodes.front().at) {
                    nodes.front().in = nodes.back().in;
                    nodes.pop_back();
                }
                break;
        }
    }
    // A handle on its anchor draws as none: the same shape, a line where neither side has one.
    for (Anchored& contour : out)
        for (Anchor& node : contour.nodes) {
            if (node.in && *node.in == node.at) node.in.reset();
            if (node.out && *node.out == node.at) node.out.reset();
        }
    return out;
}

PathData write(const std::vector<Anchored>& contours) {
    PathData out;
    const auto segment = [&](const Anchor& from, const Anchor& to) {
        if (!from.out && !to.in) {
            out.verbs.push_back(PathVerb::line);
            out.points.push_back(to.at);
            return;
        }
        out.verbs.push_back(PathVerb::cubic);
        out.points.push_back(from.out.value_or(from.at));
        out.points.push_back(to.in.value_or(to.at));
        out.points.push_back(to.at);
    };
    for (const Anchored& contour : contours) {
        if (contour.nodes.empty()) continue;
        out.verbs.push_back(PathVerb::move);
        out.points.push_back(contour.nodes.front().at);
        for (std::size_t index = 1; index < contour.nodes.size(); ++index) segment(contour.nodes[index - 1], contour.nodes[index]);
        if (contour.closed) {
            // The closing segment written when it is a curve; a straight one is the close itself.
            if (contour.nodes.size() > 1 && (contour.nodes.back().out || contour.nodes.front().in)) segment(contour.nodes.back(), contour.nodes.front());
            out.verbs.push_back(PathVerb::close);
        }
    }
    return out;
}

struct Place {
    std::size_t contour = 0, index = 0;
};
std::optional<Place> anchor_place(const std::vector<Anchored>& contours, std::size_t anchor) {
    for (std::size_t contour = 0; contour < contours.size(); ++contour) {
        if (anchor < contours[contour].nodes.size()) return Place{contour, anchor};
        anchor -= contours[contour].nodes.size();
    }
    return std::nullopt;
}
std::size_t segment_count(const Anchored& contour) {
    if (contour.nodes.size() < 2) return 0;
    return contour.nodes.size() - (contour.closed ? 0 : 1);
}
std::optional<Place> segment_place(const std::vector<Anchored>& contours, std::size_t segment) {
    for (std::size_t contour = 0; contour < contours.size(); ++contour) {
        const std::size_t count = segment_count(contours[contour]);
        if (segment < count) return Place{contour, segment};
        segment -= count;
    }
    return std::nullopt;
}
std::size_t total(const std::vector<Anchored>& contours) {
    std::size_t out = 0;
    for (const Anchored& contour : contours) out += contour.nodes.size();
    return out;
}

std::expected<std::vector<Anchored>, std::string> checked(PathView path) {
    if (const auto info = inspect_path(path); !info) return std::unexpected(std::string("not a valid path (its verbs and points do not agree)"));
    return read(path);
}
std::string no_anchor(std::size_t anchor, std::size_t count) { return std::format("the path has no anchor {}: it has {} (0 … {})", anchor, count, count == 0 ? 0 : count - 1); }

}  // namespace

AnchorKind Anchor::kind() const noexcept {
    if (!in || !out) return AnchorKind::corner;
    const D2 back{in->x - at.x, in->y - at.y}, ahead{out->x - at.x, out->y - at.y};
    const double back_length = std::sqrt(back.x * back.x + back.y * back.y), ahead_length = std::sqrt(ahead.x * ahead.x + ahead.y * ahead.y);
    if (back_length == 0 || ahead_length == 0) return AnchorKind::corner;
    // Opposite: the cross product near zero and the dot product negative, to the floats' precision.
    const double cross = back.x * ahead.y - back.y * ahead.x, dot = back.x * ahead.x + back.y * ahead.y;
    if (std::abs(cross) > 1e-4 * back_length * ahead_length || dot >= 0) return AnchorKind::corner;
    return std::abs(back_length - ahead_length) <= 1e-4 * std::max(back_length, ahead_length) ? AnchorKind::symmetric : AnchorKind::smooth;
}

std::vector<Anchor> anchors(PathView path) {
    std::vector<Anchor> out;
    if (!inspect_path(path)) return out;
    for (const Anchored& contour : read(path))
        for (const Anchor& node : contour.nodes) out.push_back(node);
    return out;
}

std::size_t segments(PathView path) {
    if (!inspect_path(path)) return 0;
    std::size_t out = 0;
    for (const Anchored& contour : read(path)) out += segment_count(contour);
    return out;
}

std::expected<PathData, std::string> move_anchor(PathView path, std::size_t anchor, Point to) {
    auto contours = checked(path);
    if (!contours) return std::unexpected(contours.error());
    const auto place = anchor_place(*contours, anchor);
    if (!place) return std::unexpected(no_anchor(anchor, total(*contours)));
    Anchor& node = (*contours)[place->contour].nodes[place->index];
    const D2 by{static_cast<double>(to.x) - node.at.x, static_cast<double>(to.y) - node.at.y};
    const auto carried = [&](Point p) { return narrow({p.x + by.x, p.y + by.y}); };
    if (node.in) node.in = carried(*node.in);
    if (node.out) node.out = carried(*node.out);
    node.at = to;
    return write(*contours);
}

std::expected<PathData, std::string> move_handle(PathView path, std::size_t anchor, Side side, Point to, Mirror mirror) {
    auto contours = checked(path);
    if (!contours) return std::unexpected(contours.error());
    const auto place = anchor_place(*contours, anchor);
    if (!place) return std::unexpected(no_anchor(anchor, total(*contours)));
    Anchored& contour = (*contours)[place->contour];
    Anchor& node = contour.nodes[place->index];
    // A handle faces a segment: the first anchor of an open contour has none before it, the last none after.
    const bool first = place->index == 0, last = place->index + 1 == contour.nodes.size();
    if (!contour.closed && ((side == Side::in && first) || (side == Side::out && last)))
        return std::unexpected(std::format("anchor {} has no segment {} it: it {} its open contour", anchor, side == Side::in ? "before" : "after", side == Side::in ? "begins" : "ends"));
    std::optional<Point>& moved = side == Side::in ? node.in : node.out;
    std::optional<Point>& other = side == Side::in ? node.out : node.in;
    moved = to;
    const bool other_faces = contour.closed || (side == Side::in ? !last : !first);
    if (mirror != Mirror::none && other_faces) {
        const D2 at = wide(node.at), dragged{static_cast<double>(to.x) - at.x, static_cast<double>(to.y) - at.y};
        const double dragged_length = std::sqrt(dragged.x * dragged.x + dragged.y * dragged.y);
        if (dragged_length > 0) {
            const double kept = other ? length(at, wide(*other)) : dragged_length;
            const double reach = mirror == Mirror::angle_and_length ? dragged_length : kept;
            other = narrow({at.x - dragged.x / dragged_length * reach, at.y - dragged.y / dragged_length * reach});
        }
    }
    return write(*contours);
}

std::expected<PathData, std::string> insert_anchor(PathView path, std::size_t segment, double t) {
    auto contours = checked(path);
    if (!contours) return std::unexpected(contours.error());
    if (!(t > 0 && t < 1)) return std::unexpected(std::format("an anchor goes inside a segment: t between 0 and 1, not {}", t));
    const auto place = segment_place(*contours, segment);
    if (!place) return std::unexpected(std::format("the path has no segment {}: it has {}", segment, segments(path)));
    Anchored& contour = (*contours)[place->contour];
    const std::size_t next = (place->index + 1) % contour.nodes.size();
    Anchor& from = contour.nodes[place->index];
    Anchor& to = contour.nodes[next];
    Anchor middle{.at = {}, .in = {}, .out = {}, .contour = place->contour};
    if (!from.out && !to.in) {
        middle.at = narrow(lerp(wide(from.at), wide(to.at), t));
    } else {
        // De Casteljau: the cubic split at t, both halves the same curve.
        const D2 p0 = wide(from.at), p1 = wide(from.out.value_or(from.at)), p2 = wide(to.in.value_or(to.at)), p3 = wide(to.at);
        const D2 a = lerp(p0, p1, t), b = lerp(p1, p2, t), c = lerp(p2, p3, t);
        const D2 d = lerp(a, b, t), e = lerp(b, c, t);
        const D2 split = lerp(d, e, t);
        from.out = narrow(a);
        to.in = narrow(c);
        middle.in = narrow(d);
        middle.at = narrow(split);
        middle.out = narrow(e);
    }
    contour.nodes.insert(contour.nodes.begin() + static_cast<std::ptrdiff_t>(place->index + 1), middle);
    return write(*contours);
}

std::expected<PathData, std::string> remove_anchor(PathView path, std::size_t anchor) {
    auto contours = checked(path);
    if (!contours) return std::unexpected(contours.error());
    const auto place = anchor_place(*contours, anchor);
    if (!place) return std::unexpected(no_anchor(anchor, total(*contours)));
    Anchored& contour = (*contours)[place->contour];
    if (contour.nodes.size() <= 2) return std::unexpected(std::format("anchor {}'s contour keeps two anchors at least: take the contour out instead", anchor));
    contour.nodes.erase(contour.nodes.begin() + static_cast<std::ptrdiff_t>(place->index));
    return write(*contours);
}

std::expected<PathData, std::string> set_anchor_kind(PathView path, std::size_t anchor, AnchorKind kind) {
    auto contours = checked(path);
    if (!contours) return std::unexpected(contours.error());
    const auto place = anchor_place(*contours, anchor);
    if (!place) return std::unexpected(no_anchor(anchor, total(*contours)));
    Anchored& contour = (*contours)[place->contour];
    Anchor& node = contour.nodes[place->index];
    if (kind == AnchorKind::corner) {
        node.in.reset();
        node.out.reset();
        return write(*contours);
    }
    const std::size_t count = contour.nodes.size();
    const bool first = place->index == 0, last = place->index + 1 == count;
    const std::optional<Point> before = (!first || contour.closed) && count > 1 ? std::optional(contour.nodes[(place->index + count - 1) % count].at) : std::nullopt;
    const std::optional<Point> after = (!last || contour.closed) && count > 1 ? std::optional(contour.nodes[(place->index + 1) % count].at) : std::nullopt;
    if (!before && !after) return std::unexpected(std::format("anchor {} has no neighbour to be smooth between", anchor));
    const D2 at = wide(node.at);
    // The direction: from the anchor before to the one after (an end's: along its one segment).
    const D2 from = before ? wide(*before) : at, to = after ? wide(*after) : at;
    const double span = length(from, to);
    if (span == 0) return std::unexpected(std::format("anchor {}'s neighbours meet: no direction to be smooth along", anchor));
    const D2 along{(to.x - from.x) / span, (to.y - from.y) / span};
    double back = before ? (node.in ? length(at, wide(*node.in)) : length(at, wide(*before)) / 3) : 0;
    double ahead = after ? (node.out ? length(at, wide(*node.out)) : length(at, wide(*after)) / 3) : 0;
    if (kind == AnchorKind::symmetric && before && after) back = ahead = (back + ahead) / 2;
    if (before) node.in = narrow({at.x - along.x * back, at.y - along.y * back});
    if (after) node.out = narrow({at.x + along.x * ahead, at.y + along.y * ahead});
    return write(*contours);
}

std::expected<PathData, std::string> pen(std::span<const PenPoint> points, bool closed) {
    if (points.empty()) return std::unexpected(std::string("a pen's path has one click at least"));
    if (closed && points.size() < 2) return std::unexpected(std::string("a closed pen path has two clicks at least"));
    Anchored contour{.nodes = {}, .closed = closed};
    for (const PenPoint& point : points) {
        Anchor node{.at = point.at, .in = {}, .out = {}, .contour = 0};
        if (point.out && !(*point.out == point.at)) {
            node.out = *point.out;
            node.in = narrow({2.0 * point.at.x - point.out->x, 2.0 * point.at.y - point.out->y});
        }
        contour.nodes.push_back(node);
    }
    // An open contour's ends face nothing outside it.
    if (!closed) {
        contour.nodes.front().in.reset();
        contour.nodes.back().out.reset();
    }
    return write({contour});
}

PathData rectangle_path(Rect rect, float radius) {
    const double left = rect.x, top = rect.y, right = static_cast<double>(rect.x) + rect.width, bottom = static_cast<double>(rect.y) + rect.height;
    const double r = std::clamp(static_cast<double>(radius), 0.0, std::min(std::abs(static_cast<double>(rect.width)), std::abs(static_cast<double>(rect.height))) / 2);
    Anchored contour{.nodes = {}, .closed = true};
    const auto add = [&](D2 at, std::optional<D2> in, std::optional<D2> out) {
        contour.nodes.push_back({.at = narrow(at), .in = in ? std::optional(narrow(*in)) : std::nullopt, .out = out ? std::optional(narrow(*out)) : std::nullopt, .contour = 0});
    };
    if (r == 0) {
        add({left, top}, {}, {});
        add({right, top}, {}, {});
        add({right, bottom}, {}, {});
        add({left, bottom}, {}, {});
        return write({contour});
    }
    const double h = r * kappa;
    add({left + r, top}, D2{left + r - h, top}, {});
    add({right - r, top}, {}, D2{right - r + h, top});
    add({right, top + r}, D2{right, top + r - h}, {});
    add({right, bottom - r}, {}, D2{right, bottom - r + h});
    add({right - r, bottom}, D2{right - r + h, bottom}, {});
    add({left + r, bottom}, {}, D2{left + r - h, bottom});
    add({left, bottom - r}, D2{left, bottom - r + h}, {});
    add({left, top + r}, {}, D2{left, top + r - h});
    return write({contour});
}

PathData ellipse_path(Point centre, Point radii) {
    const D2 c = wide(centre);
    const double rx = radii.x, ry = radii.y, hx = rx * kappa, hy = ry * kappa;
    Anchored contour{.nodes = {}, .closed = true};
    const auto add = [&](D2 at, D2 in, D2 out) { contour.nodes.push_back({.at = narrow(at), .in = narrow(in), .out = narrow(out), .contour = 0}); };
    add({c.x, c.y - ry}, {c.x - hx, c.y - ry}, {c.x + hx, c.y - ry});
    add({c.x + rx, c.y}, {c.x + rx, c.y - hy}, {c.x + rx, c.y + hy});
    add({c.x, c.y + ry}, {c.x + hx, c.y + ry}, {c.x - hx, c.y + ry});
    add({c.x - rx, c.y}, {c.x - rx, c.y + hy}, {c.x - rx, c.y - hy});
    return write({contour});
}

namespace {
// Corners at equal angles from the top, clockwise in a y-down plane; `radius_of(i)` each one's distance.
template <class Radius>
PathData around(Point centre, int corners, float turn, Radius&& radius_of) {
    Anchored contour{.nodes = {}, .closed = true};
    for (int index = 0; index < corners; ++index) {
        const double angle = (static_cast<double>(turn) - 90.0 + 360.0 * index / corners) * pi / 180.0;
        const double radius = radius_of(index);
        contour.nodes.push_back({.at = narrow({centre.x + radius * det::cos(angle), centre.y + radius * det::sin(angle)}), .in = {}, .out = {}, .contour = 0});
    }
    return write({contour});
}
}  // namespace

std::expected<PathData, std::string> polygon_path(Point centre, float radius, int sides, float turn) {
    if (sides < 3 || sides > 1024) return std::unexpected(std::format("a polygon has 3 … 1024 sides, not {}", sides));
    if (!(radius > 0) || !std::isfinite(radius)) return std::unexpected(std::string("a polygon's radius is more than 0"));
    return around(centre, sides, turn, [&](int) { return static_cast<double>(radius); });
}

std::expected<PathData, std::string> star_path(Point centre, float outer, float inner, int points, float turn) {
    if (points < 2 || points > 512) return std::unexpected(std::format("a star has 2 … 512 points, not {}", points));
    if (!(outer > 0) || !(inner > 0) || !std::isfinite(outer) || !std::isfinite(inner)) return std::unexpected(std::string("a star's radii are more than 0"));
    return around(centre, points * 2, turn, [&](int index) { return static_cast<double>(index % 2 == 0 ? outer : inner); });
}

PathData top_left_starts(PathView path) {
    if (!inspect_path(path)) return {};
    std::vector<Anchored> contours = read(path);
    for (Anchored& contour : contours) {
        if (!contour.closed || contour.nodes.size() < 2) continue;
        const auto first = std::ranges::min_element(contour.nodes, [](const Anchor& one, const Anchor& other) {
            return one.at.y != other.at.y ? one.at.y < other.at.y : one.at.x < other.at.x;
        });
        std::ranges::rotate(contour.nodes, first);
    }
    return write(contours);
}

std::string format_path_data(PathView path, int decimals) {
    decimals = std::clamp(decimals, 0, 9);
    const auto number = [&](float value) {
        std::string out = std::format("{:.{}f}", static_cast<double>(value), decimals);
        if (out.contains('.')) {
            while (out.ends_with('0')) out.pop_back();
            if (out.ends_with('.')) out.pop_back();
        }
        if (out == "-0") out = "0";
        return out;
    };
    std::string out;
    std::size_t point = 0;
    const auto add = [&](char letter, std::size_t count) {
        if (!out.empty()) out += ' ';
        out += letter;
        for (std::size_t index = 0; index < count; ++index) {
            const Point& p = path.points[point + index];
            out += std::format("{}{} {}", index == 0 ? "" : " ", number(p.x), number(p.y));
        }
        point += count;
    };
    for (const PathVerb verb : path.verbs) {
        switch (verb) {
            case PathVerb::move: add('M', 1); break;
            case PathVerb::line: add('L', 1); break;
            case PathVerb::quad: add('Q', 2); break;
            case PathVerb::cubic: add('C', 3); break;
            case PathVerb::close: add('Z', 0); break;
        }
    }
    return out;
}

}  // namespace mlibs::geom
