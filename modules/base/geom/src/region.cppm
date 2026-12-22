// mlibs.geom.api:region — a part of the plane by its exact edges, and what it is in space with a thickness.
//
//     geom::Region plate = geom::rectangle({0, 0}, {120, 80});                      // edges: "right", "top", …
//     plate = *geom::combine(plate, geom::disc({30, 20}, 4, "hole-1"), geom::Combine::subtract);   // import mlibs.geom.outline;
//     geom::area(plate);                                                            // 120 × 80 − 16π, not nearly
//     const auto shape = geom::shape_of(plate, 6);                                  // 6 thick: a solid; 0: flat
//
// One model for two dimensions and three: what is drawn on a plane is a region, and a plate is the region with a
// thickness. Edges are lines, arcs of circles and Bézier curves in doubles, as whoever drew them has them — a hole is a
// circle and stays one; it is cut into pieces only for a view (`Shape::drawn_for`), as finely as the view asks.
//
// Each edge is of a part, and a part has a name: "hole-1", "edge-3". A region combined with another keeps the edges it is
// left with, each a piece of the edge it was, and their names: the wall of a hole in a plate is called what the circle was.
export module mlibs.geom.api:region;

import std;
import mlibs.math;
import :path;
import :form;

export namespace mlibs::geom {

using mlibs::math::Vec2d;

// An edge, from where the one before it ends.
struct Edge {
    enum class Kind : std::uint8_t { line, arc, quadratic, cubic };
    Kind          kind = Kind::line;
    Vec2d         to;                  // where it ends
    Vec2d         first, second;       // an arc's middle (first); a quadratic's control (first); a cubic's two
    bool          clockwise = false;   // an arc: which way round, seen with +Y up; one that ends where it begins goes all the way
    std::uint32_t part = 0;            // which of the region's parts it is of
    friend bool operator==(const Edge& one, const Edge& other) noexcept {
        return one.kind == other.kind && one.to == other.to && one.first == other.first && one.second == other.second && one.clockwise == other.clockwise && one.part == other.part;
    }
};
// Edges one after another, the last ending where the first begins.
struct Contour {
    Vec2d             from;
    std::vector<Edge> edges;
    friend bool operator==(const Contour& one, const Contour& other) noexcept { return one.from == other.from && one.edges == other.edges; }
};
// The places its contours go round an odd number of times: a contour inside another is a hole in it, whichever way it
// is drawn. A value: changed, it is another.
struct Region {
    std::vector<Contour>     contours;
    std::vector<std::string> parts;    // each part's name, by its number
    friend bool operator==(const Region& one, const Region& other) noexcept { return one.contours == other.contours && one.parts == other.parts; }
};

// What is wrong with it, by the contour and the edge: a number that is not finite, a contour that does not come back to
// where it began, an arc whose ends are not as far from its middle as each other, a part that has no name.
[[nodiscard]] std::expected<void, std::string> check(const Region& region);

[[nodiscard]] Region rectangle(Vec2d low, Vec2d high);                        // its edges: "bottom", "right", "top", "left"
[[nodiscard]] Region disc(Vec2d middle, double radius, std::string name = "edge");
[[nodiscard]] Region region_of(PathView path, FillRule rule = FillRule::nonzero);  // each verb's edge "edge-<n>", from 1
[[nodiscard]] PathData path_of(const Region& region);                         // floats: arcs as cubics, for drawing in the plane

// Measured on the edges themselves: a circle's area is πr², to a double's figures.
[[nodiscard]] double length(const Contour& contour, std::size_t edge);
[[nodiscard]] double area(const Region& region);
[[nodiscard]] Vec2d  centroid(const Region& region);
[[nodiscard]] std::optional<double> radius(const Contour& contour, std::size_t edge);  // of an arc

// The region in the x–y plane, `thickness` thick along +Z from it; 0: flat, seen from both sides. Its parts are "bottom"
// (z = 0), "top" and each of the region's own, the wall along that edge. Closed; as near the shape as a view asks.
[[nodiscard]] std::shared_ptr<const Shape> shape_of(const Region& region, double thickness);

}  // namespace mlibs::geom
