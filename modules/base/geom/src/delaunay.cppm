// mlibs.geom.api:delaunay — points scattered over the plane joined by triangles, and a place among them as shares of
// the points about it: what is known at the points read between them (hanim's blend spaces: the clips about a speed
// and a way to go).
//
//     const auto joined = *geom::Delaunay::of(points);
//     const geom::Delaunay::Place place = joined.place({1.2f, 0.4f});
//     for (std::size_t each = 0; each < place.count; ++each) sum += value[place.points[each]] * place.shares[each];
//
// No triangle's circle holds another of the points, so each is as near to even-sided as the points allow; where four
// points share a circle either way of cutting them does, and one is chosen. The points of one line have no triangle:
// they are joined one after another, and a place is between two. The same bits everywhere.
export module mlibs.geom.api:delaunay;

import std;
import mlibs.math;
import :mesh;

export namespace mlibs::geom {

class Delaunay {
public:
    // Refused: no point, one that is not a number, two at one place.
    [[nodiscard]] static std::expected<Delaunay, std::string> of(std::span<const Vec2> points);

    // A place as shares of the points about it: they add to 1, none is below 0, and they change without a jump as the
    // place moves. On a point: that one alone. Outside the points: the nearest place on their edge.
    struct Place {
        std::array<std::uint32_t, 3> points{};
        std::array<double, 3>        shares{};
        std::size_t                  count = 0;
    };
    [[nodiscard]] Place place(Vec2 at) const noexcept;

    [[nodiscard]] std::span<const Vec2> points() const noexcept { return points_; }
    // Three points' numbers each, counter-clockwise; none where the points are on one line.
    [[nodiscard]] std::span<const std::array<std::uint32_t, 3>> triangles() const noexcept { return triangles_; }
    // The edge about them, two points' numbers a piece; of points on one line, the line's pieces.
    [[nodiscard]] std::span<const std::array<std::uint32_t, 2>> edge() const noexcept { return edge_; }

private:
    std::vector<Vec2>                         points_;
    std::vector<std::array<std::uint32_t, 3>> triangles_;
    std::vector<std::array<std::uint32_t, 2>> edge_;
};

}  // namespace mlibs::geom
