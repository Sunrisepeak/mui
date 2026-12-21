// mlibs.geom.api:edit — a path edited as a drawing program edits it (the plan's ED9): its anchors and their handles,
// an anchor moved or a handle turned, an anchor put on a segment without changing the shape, taken out, made a corner
// or smooth; a path drawn with a pen or made as a shape; and path data written back as text.
//
//     auto path = geom::parse_path_data("M0 0 C10 0 20 10 20 20").value();
//     auto split = geom::insert_anchor(path.view(), 0, 0.5);            // the same curve, three anchors
//     auto moved = geom::move_handle(split->view(), 1, geom::Side::out, {30, 12}, geom::Mirror::angle);
//     std::string d = geom::format_path_data(moved->view());            // "M0 0 C5 0 …"
//
// A contour is anchors joined by segments, each a line or a cubic: an anchor's `in` handle is the control point before
// it, its `out` handle the one after (none: a line meets it there; a handle on its anchor is none, the same shape). A
// quadratic is read as the cubic that draws it.
// A closed contour that returns to its start ends on its first anchor, which is counted once. Anchors and segments are
// numbered through the path, contour by contour; a closed contour's closing segment is its last. The new points are
// computed in double from the path's and stored as its floats: an inserted anchor lies on the curve to the floats'
// precision. Refusals name what was asked and why.
export module mlibs.geom.api:edit;

import std;
import :primitives;
import :path;

export namespace mlibs::geom {

enum class Side : std::uint8_t { in, out };
// How the other handle follows a handle moved: not at all, turned to stay opposite, or turned and given its length.
enum class Mirror : std::uint8_t { none, angle, angle_and_length };
enum class AnchorKind : std::uint8_t { corner, smooth, symmetric };

struct Anchor {
    Point at;
    std::optional<Point> in, out;
    std::size_t contour = 0;
    // Smooth: both handles there and opposite; symmetric: also of one length; else a corner.
    [[nodiscard]] AnchorKind kind() const noexcept;
};

// Every anchor of the path, in order.
[[nodiscard]] std::vector<Anchor> anchors(PathView path);
// How many segments the path has (a closed contour's closing one counted).
[[nodiscard]] std::size_t segments(PathView path);

// The anchor moved to `to`, its handles with it.
[[nodiscard]] std::expected<PathData, std::string> move_anchor(PathView path, std::size_t anchor, Point to);
// A handle moved to `to` (an anchor's missing handle made there); the other as `mirror` says.
[[nodiscard]] std::expected<PathData, std::string> move_handle(PathView path, std::size_t anchor, Side side, Point to, Mirror mirror = Mirror::none);
// An anchor at `t` (between 0 and 1, both excluded) of segment `segment`: the segment split there, the shape unchanged.
[[nodiscard]] std::expected<PathData, std::string> insert_anchor(PathView path, std::size_t segment, double t);
// The anchor taken out: the segments around it become one, from the handle before the one and after the other (a line
// when neither has one). A contour keeps two anchors at least.
[[nodiscard]] std::expected<PathData, std::string> remove_anchor(PathView path, std::size_t anchor);
// The anchor made a corner (its handles taken in: lines meet there), smooth (handles opposite, along the line from the
// anchor before to the one after, each a third of its segment's chord; kept lengths where it had handles) or
// symmetric (also of one length, their mean).
[[nodiscard]] std::expected<PathData, std::string> set_anchor_kind(PathView path, std::size_t anchor, AnchorKind kind);

// What the pen lays: each click an anchor; a drag from it gives its `out` handle, its `in` handle opposite at the same
// length. `closed`: the last joined back to the first.
struct PenPoint {
    Point at;
    std::optional<Point> out;
};
[[nodiscard]] std::expected<PathData, std::string> pen(std::span<const PenPoint> points, bool closed = false);

// Shapes as paths, each one closed contour drawn clockwise in a y-down plane from its top (a rectangle from its top
// left): a rectangle with corners of `radius` (a quarter circle each, as one cubic, at most half the shorter side), an
// ellipse (four cubics), a regular polygon of `sides`, a star of `points` between two radii; `turn` in degrees.
[[nodiscard]] PathData rectangle_path(Rect rect, float radius = 0);
[[nodiscard]] PathData ellipse_path(Point centre, Point radii);
[[nodiscard]] std::expected<PathData, std::string> polygon_path(Point centre, float radius, int sides, float turn = 0);
[[nodiscard]] std::expected<PathData, std::string> star_path(Point centre, float outer, float inner, int points, float turn = 0);

// The same path with each closed contour starting at its top-left anchor (the least y, then the least x): one form for
// outlines that a combination or an offset begins anywhere along.
[[nodiscard]] PathData top_left_starts(PathView path);

// Path data as SVG writes it: absolute M, L, Q, C and Z, each number with at most `decimals` digits after the point
// (trailing zeros dropped, no negative zero), one space between the parts.
[[nodiscard]] std::string format_path_data(PathView path, int decimals = 3);

}  // namespace mlibs::geom
