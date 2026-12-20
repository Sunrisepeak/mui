// mlibs.geom:arc — a curve's length as a table, and the parameter at a length: what moves a thing along a
// curve at the speed asked for, not faster where its controls are far apart. In the plane and in space alike
// (any point with x, y and, when it has one, z); double precision, lengths summed in order: the same table
// everywhere.
export module mlibs.geom.api:arc;

import std;

export namespace mlibs::geom {

template <class Point>
concept PlanePoint = requires(const Point& point) {
    { point.x } -> std::convertible_to<double>;
    { point.y } -> std::convertible_to<double>;
};

// The straight distance between two points, in double precision (z counted when the type has one).
template <PlanePoint Point>
[[nodiscard]] double distance_between(const Point& from, const Point& to) noexcept {
    const double across = static_cast<double>(to.x) - static_cast<double>(from.x);
    const double up = static_cast<double>(to.y) - static_cast<double>(from.y);
    if constexpr (requires { to.z; }) {
        const double deep = static_cast<double>(to.z) - static_cast<double>(from.z);
        return std::sqrt(across * across + up * up + deep * deep);
    } else {
        return std::sqrt(across * across + up * up);
    }
}

// The length along a curve at `steps` even steps of its parameter 0 … 1: lengths[i] is the length of the
// chords up to parameter i / steps. `parameter(distance)` goes back, linear between two samples.
class ArcTable {
public:
    ArcTable() = default;
    // The chords of `point_at(parameter)` at `steps` (at least 1) even steps.
    template <class Curve>
        requires PlanePoint<std::invoke_result_t<const Curve&, double>>
    [[nodiscard]] static ArcTable measure(std::size_t steps, const Curve& point_at) {
        ArcTable out;
        steps = std::max<std::size_t>(steps, 1);
        out.lengths_.reserve(steps + 1);
        out.lengths_.push_back(0.0);
        auto previous = point_at(0.0);
        double sum = 0;
        for (std::size_t step = 1; step <= steps; ++step) {
            const auto here = point_at(static_cast<double>(step) / static_cast<double>(steps));
            sum += distance_between(previous, here);
            out.lengths_.push_back(sum);
            previous = here;
        }
        return out;
    }
    // Lengths already summed (the first 0, none decreasing); none when they are not.
    [[nodiscard]] static std::optional<ArcTable> of(std::vector<double> lengths);

    [[nodiscard]] double length() const noexcept { return lengths_.empty() ? 0.0 : lengths_.back(); }
    [[nodiscard]] std::size_t steps() const noexcept { return lengths_.empty() ? 0 : lengths_.size() - 1; }
    [[nodiscard]] std::span<const double> lengths() const noexcept { return lengths_; }
    // The parameter 0 … 1 where the curve has gone `distance` (clamped to 0 … length()).
    [[nodiscard]] double parameter(double distance) const noexcept;
    // Every length finite, the first 0, none decreasing.
    [[nodiscard]] bool valid() const noexcept;

private:
    std::vector<double> lengths_;
};

}  // namespace mlibs::geom
