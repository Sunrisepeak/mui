// mlibs.geom.api:region — a part of the plane by its exact edges, and what it is in space with a thickness.
//
//     geom::Region plate = geom::rectangle({0, 0}, {120, 80});                      // edges: "right", "top", …
//     plate = *geom::combine(plate, geom::disc({30, 20}, 4, "hole-1"), geom::Combine::subtract);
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
import :combine;
import :mesh;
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
// where it began, an edge of no length, an arc whose ends are not as far from its middle as each other, a part that has
// no name or one a face of a plate has ("top", "bottom").
[[nodiscard]] std::expected<void, std::string> check(const Region& region);

[[nodiscard]] Region rectangle(Vec2d low, Vec2d high);                        // its edges: "lower", "right", "upper", "left"
[[nodiscard]] Region disc(Vec2d middle, double radius, std::string name = "edge");
// The places contours fill as they are drawn: they may cross themselves and one another, and go round either way. What
// comes back is a region as `combine` gives them, the edges inside it gone.
[[nodiscard]] std::expected<Region, std::string> region_of(const Region& drawn, FillRule rule);
// The same of a path: each drawing verb's edge "edge-<n>", from 1, a line that closes a contour one too.
[[nodiscard]] std::expected<Region, std::string> region_of(PathView path, FillRule rule = FillRule::nonzero);
[[nodiscard]] PathData path_of(const Region& region);                         // floats: arcs as cubics, for drawing in the plane

// A region as text, the form every module above reads and writes: SVG path data (M L A Q C Z, absolute, the shortest
// digits that read back the same) and, beside it, the name of each edge it draws, in order — a closing line `Z` draws
// among them. An arc of a whole circle is written as two halves (and one near half a turn as two parts, so that its middle
// is told well); reading joins the neighbouring arcs of one circle and name again, so a hole is one edge both ways.
[[nodiscard]] std::string text_of(const Region& region);
[[nodiscard]] std::vector<std::string> names_of(const Region& region);
// From path data: relative commands, H, V, S and T too; no names: "edge-<n>". Refused, with the place in the text: what is
// no path data, an arc of an ellipse that is no circle, a contour left open that no Z closes, more or fewer names than
// edges, and what `check` refuses. Edges of no length are none.
[[nodiscard]] std::expected<Region, std::string> region_of(std::string_view path, std::span<const std::string> names = {});

// The two combined, on their exact edges: each edge of the result is a piece of an edge it was (an arc stays an arc), of
// the part it was of — two parts of one name are one part — and each place two edges cross or touch is one place, bit for
// bit, the end of the pieces on both. Contours go round with the material on their left: an outline counter-clockwise, a
// hole in it clockwise. The same regions give the same bits. Refused: a region `check` refuses.
[[nodiscard]] std::expected<Region, std::string> combine(const Region& first, const Region& second, Combine how);
// Any number at once, for what their edges cost: `subtract` is the first less all the others, `exclude` what is in an odd
// number of them.
[[nodiscard]] std::expected<Region, std::string> combine(std::span<const Region> of, Combine how);

// Measured on the edges themselves: a circle's area is πr², to a double's figures. For contours that do not cross
// themselves or one another, as `combine` gives them (a region that does: `combine` it with an empty one first).
[[nodiscard]] double length(const Contour& contour, std::size_t edge);
[[nodiscard]] double area(const Region& region);
[[nodiscard]] Vec2d  centroid(const Region& region);
[[nodiscard]] std::optional<double> radius(const Contour& contour, std::size_t edge);  // of an arc
[[nodiscard]] bool   holds(const Region& region, Vec2d place);                  // whether the place is in it (on its edge: either)

// An edge as a curve from where the one before it ends, `from`, to its end as `t` goes from 0 to 1 (an arc by its angle).
[[nodiscard]] Vec2d point_at(Vec2d from, const Edge& edge, double t);
[[nodiscard]] Vec2d direction_at(Vec2d from, const Edge& edge, double t);      // the way it goes there, per unit of `t`
// Its piece from `begin` to `end` (below `begin`: run backwards), starting at `point_at(from, edge, begin)`.
[[nodiscard]] Edge  piece_of(Vec2d from, const Edge& edge, double begin, double end);
// Where two edges come within `within` of each other: where they cross, where one touches the other, and at the ends of
// what they share.
struct Meeting {
    double one = 0, other = 0;  // the place on each, 0 to 1
    Vec2d  at;
};
[[nodiscard]] std::vector<Meeting> meetings(Vec2d from_one, const Edge& one, Vec2d from_other, const Edge& other, double within);
// The shortest way between two edges, 0 where they meet: its length and its two ends.
struct Between {
    double length = 0;
    Vec2d  one, other;
};
[[nodiscard]] Between distance_between(Vec2d from_one, const Edge& one, Vec2d from_other, const Edge& other);

// The region in the x–y plane, `thickness` thick along +Z from it; 0: flat, seen from both sides. Its parts are "bottom"
// (z = 0), "top" and each of the region's own, the wall along that edge. Closed; as near the shape as a view asks.
[[nodiscard]] std::shared_ptr<const Shape> shape_of(const Region& region, double thickness);
// The same, to a length instead of for a view: a closed mesh no further than `within` from the shape, its parts as above.
// What is written to a file.
[[nodiscard]] ClusteredMesh mesh_of(const Region& region, double thickness, double within);

}  // namespace mlibs::geom

// What the library's own parts use of the edges.
namespace mlibs::geom::edges {

struct Extent {
    Vec2d low{std::numeric_limits<double>::infinity(), std::numeric_limits<double>::infinity()};
    Vec2d high{-std::numeric_limits<double>::infinity(), -std::numeric_limits<double>::infinity()};
    void  grow(Vec2d place) noexcept { low = {std::min(low.x, place.x), std::min(low.y, place.y)}, high = {std::max(high.x, place.x), std::max(high.y, place.y)}; }
    void  join(const Extent& other) noexcept { grow(other.low), grow(other.high); }
    [[nodiscard]] bool near(const Extent& other, double within) const noexcept {
        return low.x <= other.high.x + within && other.low.x <= high.x + within && low.y <= other.high.y + within && other.low.y <= high.y + within;
    }
};
[[nodiscard]] Extent extent_of(Vec2d from, const Edge& edge) noexcept;
[[nodiscard]] Extent extent_of(const Contour& contour) noexcept;
// `meetings` into a list kept from one pair to the next.
void meetings(Vec2d from_one, const Edge& one, Vec2d from_other, const Edge& other, double within, std::vector<Meeting>& out);
// Whether the edge crosses the way from the place toward +x, and which way: +1 going up, −1 going down, 0 not.
[[nodiscard]] int right_of(Vec2d from, const Edge& edge, Vec2d place) noexcept;
// The place of the edge nearest a point, and how far it is.
[[nodiscard]] std::pair<double, double> nearest(Vec2d from, const Edge& edge, Vec2d place) noexcept;
// How often the contour goes round the place, signed (by the way it goes: counter-clockwise +1).
[[nodiscard]] int winding(const Contour& contour, Vec2d place) noexcept;
// The signed area the contour goes round, above 0 counter-clockwise.
[[nodiscard]] double signed_area(const Contour& contour) noexcept;
// For each contour, how many of the others it lies within.
[[nodiscard]] std::vector<int> depths(const Region& region);

}  // namespace mlibs::geom::edges
