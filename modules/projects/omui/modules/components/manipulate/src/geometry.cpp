module omui.ui.manipulate;

import std;

namespace omui::manipulate {

namespace {

constexpr double epsilon = 1e-9;

// The edges (left, right or top, bottom) of a box as a pair.
struct Span {
    double low = 0, high = 0;
};

[[nodiscard]] double clean(double value) noexcept {
    // 0.15 and not 0.15000000000000002: what the arithmetic of a few boxes gives is what a person would write.
    return std::abs(value) < 1e9 ? std::round(value * 1e9) / 1e9 : value;
}

// The nearest of `lines` (those of one axis) to one of `features`, within `distance`: how far to move, and the line.
struct Meet {
    double delta = 0;
    bool   found = false;
};
Meet nearest(std::span<const double> features, const std::vector<Line>& lines, Axis axis, double distance) {
    Meet best;
    for (const Line& line : lines) {
        if (line.axis != axis) continue;
        for (const double feature : features) {
            const double gap = line.at - feature;
            if (std::abs(gap) > distance + epsilon) continue;
            if (!best.found || std::abs(gap) < std::abs(best.delta) - epsilon) best = {gap, true};  // the nearest; of two as near, the first
        }
    }
    return best;
}

double nearest_multiple(double value, double step) noexcept { return std::round(value / step) * step; }

void guide_lines(std::vector<Guide>& out, const Box& box, const Targets& targets, std::span<const double> xs, std::span<const double> ys) {
    for (const Line& line : targets.lines) {
        const std::span<const double> features = line.axis == Axis::x ? xs : ys;
        if (!std::ranges::any_of(features, [&](double at) { return std::abs(line.at - at) <= 1e-6; })) continue;
        const double low = line.axis == Axis::x ? box.y : box.x, high = line.axis == Axis::x ? box.bottom() : box.right();
        Guide guide{line.axis, line.at, std::min(low, line.from), std::max(high, line.to)};
        if (std::ranges::find(out, guide) == out.end()) out.push_back(guide);
    }
}

void add_box_lines(std::vector<Line>& lines, const Box& box, const std::string& source) {
    for (const double at : {box.x, box.centre_x(), box.right()}) lines.push_back({Axis::x, at, box.y, box.bottom(), source});
    for (const double at : {box.y, box.centre_y(), box.bottom()}) lines.push_back({Axis::y, at, box.x, box.right(), source});
}

}  // namespace

Box union_of(std::span<const Box> boxes) noexcept {
    if (boxes.empty()) return {};
    double left = boxes[0].x, top = boxes[0].y, right = boxes[0].right(), bottom = boxes[0].bottom();
    for (const Box& box : boxes) left = std::min(left, box.x), top = std::min(top, box.y), right = std::max(right, box.right()), bottom = std::max(bottom, box.bottom());
    return {left, top, right - left, bottom - top};
}

Box union_of(std::span<const Item> items) noexcept {
    std::vector<Box> boxes;
    boxes.reserve(items.size());
    for (const Item& item : items) boxes.push_back(item.box);
    return union_of(boxes);
}

// ── Handles ──

std::string_view name(Handle handle) noexcept {
    constexpr std::array<std::string_view, 9> names{"move", "top_left", "top", "top_right", "right", "bottom_right", "bottom", "bottom_left", "left"};
    return names[static_cast<std::size_t>(handle)];
}

std::optional<Handle> parse_handle(std::string_view text) noexcept {
    for (std::size_t at = 0; at < 9; ++at)
        if (name(static_cast<Handle>(at)) == text) return static_cast<Handle>(at);
    return std::nullopt;
}

Edges edges_of(Handle handle) noexcept {
    switch (handle) {
        case Handle::move: return {};
        case Handle::top_left: return {true, true, false, false};
        case Handle::top: return {false, true, false, false};
        case Handle::top_right: return {false, true, true, false};
        case Handle::right: return {false, false, true, false};
        case Handle::bottom_right: return {false, false, true, true};
        case Handle::bottom: return {false, false, false, true};
        case Handle::bottom_left: return {true, false, false, true};
        case Handle::left: return {true, false, false, false};
    }
    return {};
}

Vec handle_point(const Box& box, Handle handle) noexcept {
    switch (handle) {
        case Handle::move: return {box.centre_x(), box.centre_y()};
        case Handle::top_left: return {box.x, box.y};
        case Handle::top: return {box.centre_x(), box.y};
        case Handle::top_right: return {box.right(), box.y};
        case Handle::right: return {box.right(), box.centre_y()};
        case Handle::bottom_right: return {box.right(), box.bottom()};
        case Handle::bottom: return {box.centre_x(), box.bottom()};
        case Handle::bottom_left: return {box.x, box.bottom()};
        case Handle::left: return {box.x, box.centre_y()};
    }
    return {};
}

Box resize(const Box& from, Handle handle, Vec delta, ResizeOptions options) noexcept {
    if (handle == Handle::move) return {from.x + delta.x, from.y + delta.y, from.width, from.height};
    const Edges edges = edges_of(handle);
    double left = from.x, top = from.y, right = from.right(), bottom = from.bottom();
    if (edges.left) left += delta.x, options.from_centre ? right -= delta.x : 0;
    if (edges.right) right += delta.x, options.from_centre ? left -= delta.x : 0;
    if (edges.top) top += delta.y, options.from_centre ? bottom -= delta.y : 0;
    if (edges.bottom) bottom += delta.y, options.from_centre ? top -= delta.y : 0;
    if (options.keep_ratio && from.width > epsilon && from.height > epsilon) {
        const bool corner = (edges.left || edges.right) && (edges.top || edges.bottom);
        const double centre_x = from.centre_x(), centre_y = from.centre_y();
        double width = right - left, height = bottom - top;
        const double sign_x = width < 0 ? -1 : 1, sign_y = height < 0 ? -1 : 1;
        if (corner) {
            const double scale = std::max(std::abs(width) / from.width, std::abs(height) / from.height);
            width = sign_x * from.width * scale, height = sign_y * from.height * scale;
            if (options.from_centre) left = centre_x - width / 2, right = centre_x + width / 2, top = centre_y - height / 2, bottom = centre_y + height / 2;
            else {
                // The opposite corner stays.
                if (edges.left) left = right - width; else right = left + width;
                if (edges.top) top = bottom - height; else bottom = top + height;
            }
        } else if (edges.left || edges.right) {
            const double scale = std::abs(width) / from.width;
            height = from.height * scale;
            top = centre_y - height / 2, bottom = centre_y + height / 2;
        } else {
            const double scale = std::abs(height) / from.height;
            width = from.width * scale;
            left = centre_x - width / 2, right = centre_x + width / 2;
        }
    }
    // Past the opposite edge it flips.
    if (left > right) std::swap(left, right);
    if (top > bottom) std::swap(top, bottom);
    // Never below the least: the dragged edge gives way.
    if (right - left < options.min_width) {
        if (edges.left && !options.from_centre) left = right - options.min_width;
        else if (edges.right && !options.from_centre) right = left + options.min_width;
        else {
            const double centre = (left + right) / 2;
            left = centre - options.min_width / 2, right = centre + options.min_width / 2;
        }
    }
    if (bottom - top < options.min_height) {
        if (edges.top && !options.from_centre) top = bottom - options.min_height;
        else if (edges.bottom && !options.from_centre) bottom = top + options.min_height;
        else {
            const double centre = (top + bottom) / 2;
            top = centre - options.min_height / 2, bottom = centre + options.min_height / 2;
        }
    }
    return {clean(left), clean(top), clean(right - left), clean(bottom - top)};
}

// ── Snapping ──

Targets Targets::of(std::span<const Item> others, const Box* frame, std::span<const Line> guides, double grid_x, double grid_y) {
    Targets out;
    out.grid_x = grid_x, out.grid_y = grid_y;
    for (const Item& item : others) add_box_lines(out.lines, item.box, item.id);
    if (frame) add_box_lines(out.lines, *frame, "frame");
    for (const Line& guide : guides)
        out.lines.push_back({guide.axis, guide.at, -std::numeric_limits<double>::infinity(), std::numeric_limits<double>::infinity(), "guide"});
    return out;
}

Snapped snap_move(const Box& proposed, const Targets& targets, double distance) {
    Snapped out;
    out.box = proposed;
    const std::array<double, 3> xs{proposed.x, proposed.centre_x(), proposed.right()};
    const std::array<double, 3> ys{proposed.y, proposed.centre_y(), proposed.bottom()};
    if (const Meet meet = nearest(xs, targets.lines, Axis::x, distance); meet.found) out.box.x += meet.delta, out.snapped_x = true;
    else if (targets.grid_x > 0) {
        const double to = nearest_multiple(proposed.x, targets.grid_x);
        if (std::abs(to - proposed.x) <= distance + epsilon) out.box.x = to, out.snapped_x = true;
    }
    if (const Meet meet = nearest(ys, targets.lines, Axis::y, distance); meet.found) out.box.y += meet.delta, out.snapped_y = true;
    else if (targets.grid_y > 0) {
        const double to = nearest_multiple(proposed.y, targets.grid_y);
        if (std::abs(to - proposed.y) <= distance + epsilon) out.box.y = to, out.snapped_y = true;
    }
    out.box = {clean(out.box.x), clean(out.box.y), out.box.width, out.box.height};
    const std::array<double, 3> now_x{out.box.x, out.box.centre_x(), out.box.right()};
    const std::array<double, 3> now_y{out.box.y, out.box.centre_y(), out.box.bottom()};
    guide_lines(out.guides, out.box, targets, now_x, now_y);
    return out;
}

Snapped snap_resize(const Box& proposed, Handle handle, const Targets& targets, double distance) {
    Snapped out;
    out.box = proposed;
    const Edges edges = edges_of(handle);
    double left = proposed.x, top = proposed.y, right = proposed.right(), bottom = proposed.bottom();
    const auto meet_edge = [&](double& edge, Axis axis, double grid) {
        const std::array<double, 1> feature{edge};
        if (const Meet meet = nearest(feature, targets.lines, axis, distance); meet.found) {
            edge += meet.delta;
            return true;
        }
        if (grid > 0) {
            const double to = nearest_multiple(edge, grid);
            if (std::abs(to - edge) <= distance + epsilon) {
                edge = to;
                return true;
            }
        }
        return false;
    };
    if (edges.left) out.snapped_x |= meet_edge(left, Axis::x, targets.grid_x);
    if (edges.right) out.snapped_x |= meet_edge(right, Axis::x, targets.grid_x);
    if (edges.top) out.snapped_y |= meet_edge(top, Axis::y, targets.grid_y);
    if (edges.bottom) out.snapped_y |= meet_edge(bottom, Axis::y, targets.grid_y);
    out.box = {clean(left), clean(top), clean(right - left), clean(bottom - top)};
    std::vector<double> xs, ys;
    if (edges.left) xs.push_back(out.box.x);
    if (edges.right) xs.push_back(out.box.right());
    if (edges.top) ys.push_back(out.box.y);
    if (edges.bottom) ys.push_back(out.box.bottom());
    guide_lines(out.guides, out.box, targets, xs, ys);
    return out;
}

// ── Align and distribute ──

std::string_view name(Align align) noexcept {
    constexpr std::array<std::string_view, 6> names{"left", "centre_x", "right", "top", "centre_y", "bottom"};
    return names[static_cast<std::size_t>(align)];
}

std::optional<Align> parse_align(std::string_view text) noexcept {
    for (std::size_t at = 0; at < 6; ++at)
        if (name(static_cast<Align>(at)) == text) return static_cast<Align>(at);
    return std::nullopt;
}

std::vector<Change> align(std::span<const Item> items, Align edge, const Box* to) {
    const Box target = to ? *to : union_of(items);
    std::vector<Change> out;
    for (const Item& item : items) {
        if (item.locked) continue;
        Box box = item.box;
        switch (edge) {
            case Align::left: box.x = target.x; break;
            case Align::centre_x: box.x = target.x + (target.width - box.width) / 2; break;
            case Align::right: box.x = target.right() - box.width; break;
            case Align::top: box.y = target.y; break;
            case Align::centre_y: box.y = target.y + (target.height - box.height) / 2; break;
            case Align::bottom: box.y = target.bottom() - box.height; break;
        }
        box.x = clean(box.x), box.y = clean(box.y);
        if (!(box == item.box)) out.push_back({item.id, box});
    }
    return out;
}

std::expected<std::vector<Change>, std::string> distribute(std::span<const Item> items, Axis axis, Spread spread) {
    std::vector<const Item*> movable;
    for (const Item& item : items)
        if (!item.locked) movable.push_back(&item);
    if (movable.size() < 3)
        return std::unexpected(std::format("distribute needs three items that can move (there {} {}): select more, or unlock some", movable.size() == 1 ? "is" : "are", movable.size()));
    const auto low = [&](const Item* item) { return axis == Axis::x ? item->box.x : item->box.y; };
    const auto size = [&](const Item* item) { return axis == Axis::x ? item->box.width : item->box.height; };
    const auto centre = [&](const Item* item) { return low(item) + size(item) / 2; };
    std::ranges::stable_sort(movable, [&](const Item* a, const Item* b) { return spread == Spread::gaps ? low(a) < low(b) : centre(a) < centre(b); });
    std::vector<double> places(movable.size());  // where each one's low edge goes
    if (spread == Spread::gaps) {
        double total = 0;
        for (const Item* item : movable) total += size(item);
        const double span = low(movable.back()) + size(movable.back()) - low(movable.front());
        const double gap = (span - total) / static_cast<double>(movable.size() - 1);
        double at = low(movable.front());
        for (std::size_t index = 0; index < movable.size(); ++index) places[index] = at, at += size(movable[index]) + gap;
    } else {
        const double first = centre(movable.front()), last = centre(movable.back());
        const double step = (last - first) / static_cast<double>(movable.size() - 1);
        for (std::size_t index = 0; index < movable.size(); ++index) places[index] = first + step * static_cast<double>(index) - size(movable[index]) / 2;
    }
    std::vector<Change> out;
    for (std::size_t index = 0; index < movable.size(); ++index) {
        Box box = movable[index]->box;
        (axis == Axis::x ? box.x : box.y) = clean(places[index]);
        if (!(box == movable[index]->box)) out.push_back({movable[index]->id, box});
    }
    // In the items' own order, not the order along the axis.
    std::ranges::stable_sort(out, [&](const Change& a, const Change& b) {
        const auto place = [&](const Change& change) { return std::ranges::find(items, change.id, &Item::id) - items.begin(); };
        return place(a) < place(b);
    });
    return out;
}

// ── Marquee ──

std::vector<std::string> inside(std::span<const Item> items, const Box& marquee, Marquee mode) {
    std::vector<std::string> out;
    for (const Item& item : items)
        if (mode == Marquee::touch ? marquee.intersects(item.box) : marquee.encloses(item.box)) out.push_back(item.id);
    return out;
}

Box between(Vec a, Vec b) noexcept {
    return {std::min(a.x, b.x), std::min(a.y, b.y), std::abs(a.x - b.x), std::abs(a.y - b.y)};
}

}  // namespace omui::manipulate
