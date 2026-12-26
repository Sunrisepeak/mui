// omui.ui.manipulate:brush — a brush's arithmetic: how much a stroke leaves of a value, by how near its line came.
export module omui.ui.manipulate:brush;

import std;
import :geometry;

export namespace omui::manipulate {

struct ValuePoint {
    Vec    at;
    double value = 0;  // 0 … 1
};
struct Brush {
    double radius = 10;     // above 0
    double strength = 0.5;  // 0 … 1
    bool   erase = false;
};

// How far a place is from a stroke: the nearest of its lines (one place: from it). Infinite for no stroke.
[[nodiscard]] double distance_to(std::span<const Vec> stroke, Vec at) noexcept;
// The share a stroke gives at a distance from it: the strength at its line, falling evenly to 0 at the radius.
[[nodiscard]] double share(const Brush& brush, double distance) noexcept;
// What a stroke leaves of a value: the share of what it lacks added, or of what it has taken.
[[nodiscard]] double stroked(double value, const Brush& brush, double distance) noexcept;
// A stroke as heard from a pointer with the places left out that its line passes within `tolerance` of: the ends
// stay, and no point's distance to it changes by more than the tolerance.
[[nodiscard]] std::vector<Vec> simplified(std::span<const Vec> stroke, double tolerance);

}  // namespace omui::manipulate
