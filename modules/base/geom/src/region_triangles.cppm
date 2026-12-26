// mlibs.geom.api:region_triangles — places of the plane joined by triangles with some of their sides given (a constrained
// Delaunay triangulation), in doubles: what a region's flat faces are cut into. Which side of three places a fourth is on is
// decided exactly, so the triangles never fold however near two sides run. (`:delaunay` joins scattered floats for
// interpolation and keeps no given sides.) Internal to the library.
module mlibs.geom.api:region_triangles;

import std;
import mlibs.math;

namespace mlibs::geom::triangles {

using mlibs::math::Vec2d;

class Mesh {
public:
    struct Triangle {
        std::array<std::int32_t, 3> corner;   // counter-clockwise
        std::array<std::int32_t, 3> across;   // the triangle on the side opposite each corner; −1: none
        std::array<std::uint8_t, 3> given;    // how often that side was given, modulo 2 (kept sides are not turned)
        std::array<bool, 3>         kept;     // whether it was given at all
    };

    // The places, none twice.
    explicit Mesh(std::vector<Vec2d> places);
    // A side from place `from` to place `to` given (through places lying on it). False where it crosses one given before.
    [[nodiscard]] bool keep(std::int32_t from, std::int32_t to);
    // A further place put in (left out if it is on a side or at a corner).
    void insert(Vec2d place);
    // Whether each triangle is within: an odd number of given sides from outside.
    [[nodiscard]] std::vector<bool> inside() const;

    [[nodiscard]] std::span<const Triangle> triangles() const noexcept { return triangles_; }
    [[nodiscard]] std::span<const Vec2d> places() const noexcept { return places_; }

private:
    [[nodiscard]] std::int32_t corner_at(std::int32_t triangle, std::int32_t place) const noexcept;
    [[nodiscard]] std::int32_t side_toward(std::int32_t triangle, std::int32_t neighbour) const noexcept;
    void relink(std::int32_t triangle, std::int32_t was, std::int32_t is) noexcept;
    void flip(std::int32_t triangle, std::int32_t side) noexcept;
    [[nodiscard]] bool may_flip(std::int32_t triangle, std::int32_t side) const noexcept;
    void settle(std::vector<std::pair<std::int32_t, std::int32_t>>& sides);
    [[nodiscard]] std::pair<std::int32_t, std::int32_t> side_of(std::int32_t from, std::int32_t to) const noexcept;

    std::vector<Vec2d>        places_;
    std::vector<Triangle>     triangles_;
    std::vector<std::int32_t> at_;    // a triangle that has each place as a corner
    std::int32_t              last_ = 0;
};

}  // namespace mlibs::geom::triangles
