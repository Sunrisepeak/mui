module omui.ui.manipulate;

import std;

namespace omui::manipulate {

namespace {

// How far a place is from the line between two.
double from_line(Vec from, Vec to, Vec at) noexcept {
    const double x = to.x - from.x, y = to.y - from.y, squared = x * x + y * y;
    const double along = squared > 0 ? std::clamp(((at.x - from.x) * x + (at.y - from.y) * y) / squared, 0.0, 1.0) : 0.0;
    return std::hypot(at.x - (from.x + along * x), at.y - (from.y + along * y));
}

}  // namespace

double distance_to(std::span<const Vec> stroke, Vec at) noexcept {
    if (stroke.size() == 1) return std::hypot(at.x - stroke.front().x, at.y - stroke.front().y);
    double nearest = std::numeric_limits<double>::infinity();
    for (std::size_t index = 0; index + 1 < stroke.size(); ++index) nearest = std::min(nearest, from_line(stroke[index], stroke[index + 1], at));
    return nearest;
}

double share(const Brush& brush, double distance) noexcept { return distance < brush.radius ? brush.strength * (1 - distance / brush.radius) : 0; }

double stroked(double value, const Brush& brush, double distance) noexcept {
    const double part = share(brush, distance);
    return brush.erase ? value * (1 - part) : value + (1 - value) * part;
}

std::vector<Vec> simplified(std::span<const Vec> stroke, double tolerance) {
    // Douglas and Peucker's: between two places kept, the furthest from their line is kept while it is over the tolerance.
    if (stroke.size() < 3) return {stroke.begin(), stroke.end()};
    std::vector<bool> kept(stroke.size(), false);
    kept.front() = kept.back() = true;
    std::vector<std::pair<std::size_t, std::size_t>> open{{0, stroke.size() - 1}};
    while (!open.empty()) {
        const auto [first, last] = open.back();
        open.pop_back();
        std::size_t furthest = first;
        double most = tolerance;
        for (std::size_t index = first + 1; index < last; ++index)
            if (const double away = from_line(stroke[first], stroke[last], stroke[index]); away > most) most = away, furthest = index;
        if (furthest == first) continue;
        kept[furthest] = true;
        open.push_back({first, furthest});
        open.push_back({furthest, last});
    }
    std::vector<Vec> out;
    for (std::size_t index = 0; index < stroke.size(); ++index)
        if (kept[index]) out.push_back(stroke[index]);
    return out;
}

}  // namespace omui::manipulate
