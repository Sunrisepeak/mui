// mlibs.geom.api:ribbon — the outline of a line along points, as wide at each as said, round at its ends: a side out,
// round the end, the other side back, round. A stroke whose width changes along it (a trail, a way seen in depth), as
// one closed contour to fill.
export module mlibs.geom.api:ribbon;

import std;

export namespace mlibs::geom {

// The ribbon along `along`, `halves` half its width at each (the shorter of the two says how many there are), given to
// `out` as `move_to(Place)`, `line_to(Place)`, `cubic_to(Place, Place, Place)` and `close()`: one closed contour.
// `Place` is anything made of `x` and `y`. A point nearer than 0.1 to the one kept before it is passed over, with its
// width — in the points' units, meant as a frame's pixels: a side has no direction between points on one another.
// Nothing for fewer than two points. A half width of 0 at an end is a point there, not a cap.
template <class Place, class Out>
void ribbon(std::span<const Place> along, std::span<const double> halves, Out& out) {
    constexpr double together = 0.1 * 0.1;
    constexpr double round    = 0.5522847498307936;  // a cubic's handles for a quarter circle, in radii
    const std::size_t given = std::min(along.size(), halves.size());

    // The points kept, by index: a line of up to 1024 without an allocation.
    std::array<std::uint32_t, 1024> few;
    std::vector<std::uint32_t>      many;
    std::uint32_t*                  kept = few.data();
    if (given > few.size()) many.resize(given), kept = many.data();
    std::size_t count = 0;
    for (std::size_t index = 0; index < given; ++index) {
        if (count != 0) {
            const Place &one = along[index], &before = along[kept[count - 1]];
            const double across = static_cast<double>(one.x) - static_cast<double>(before.x);
            const double down   = static_cast<double>(one.y) - static_cast<double>(before.y);
            if (across * across + down * down < together) continue;
        }
        kept[count++] = static_cast<std::uint32_t>(index);
    }
    if (count < 2) return;

    struct At {
        double x, y;
    };
    const auto placed = [](At at) {
        using Number = std::remove_cvref_t<decltype(std::declval<Place>().x)>;
        return Place{static_cast<Number>(at.x), static_cast<Number>(at.y)};
    };
    const auto plus  = [](At one, At other) { return At{one.x + other.x, one.y + other.y}; };
    const auto minus = [](At one, At other) { return At{one.x - other.x, one.y - other.y}; };
    const auto times = [](At one, double by) { return At{one.x * by, one.y * by}; };
    const auto point = [&](std::size_t index) { return At{static_cast<double>(along[kept[index]].x), static_cast<double>(along[kept[index]].y)}; };
    const auto half  = [&](std::size_t index) { return halves[kept[index]]; };
    // The way the line goes at a point: from the one before it to the one after.
    const auto ahead = [&](std::size_t index) {
        const At step = minus(point(std::min(index + 1, count - 1)), point(index == 0 ? 0 : index - 1));
        const double length = std::sqrt(step.x * step.x + step.y * step.y);
        return length > 0 ? times(step, 1 / length) : At{1, 0};
    };
    // A side's place at a point: `side` 1 on the left of the way, -1 on its right.
    const auto beside = [&](std::size_t index, double side) {
        const At way = ahead(index), aside = times(At{-way.y, way.x}, half(index));
        return side > 0 ? plus(point(index), aside) : minus(point(index), aside);
    };
    // Half a circle about `middle`, from `middle + aside` by way of `middle + tip` to `end` (`middle - aside`).
    const auto cap = [&](At middle, At tip, At aside, At end) {
        const At from = plus(middle, aside), top = plus(middle, tip);
        out.cubic_to(placed(plus(from, times(tip, round))), placed(plus(top, times(aside, round))), placed(top));
        out.cubic_to(placed(minus(top, times(aside, round))), placed(plus(minus(middle, aside), times(tip, round))), placed(end));
    };

    out.move_to(placed(beside(0, 1)));
    for (std::size_t index = 1; index < count; ++index) out.line_to(placed(beside(index, 1)));
    if (const double wide = half(count - 1); wide != 0) {
        const At way = ahead(count - 1);
        cap(point(count - 1), times(way, wide), times(At{-way.y, way.x}, wide), beside(count - 1, -1));
    }
    for (std::size_t index = count - 1; index-- > 0;) out.line_to(placed(beside(index, -1)));
    if (const double wide = half(0); wide != 0) {
        const At way = ahead(0);
        cap(point(0), times(way, -wide), times(At{way.y, -way.x}, wide), beside(0, 1));
    }
    out.close();
}

}  // namespace mlibs::geom
