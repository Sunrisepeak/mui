// mlibs.geom.outline — outlines of the plane combined: union, difference, intersection and
// exclusive or, under the nonzero and even-odd rules.
//
//     const auto both = geom::combine(circle.view(), square.view(), geom::Combine2D::unite);
//     // both->path: the outline of both; both->origins[i]: where its point i came from
//
// Each curve is flattened with marks — every point it becomes remembers its operand, its verb and
// its parameter — the polygons are combined on an integer grid (Clipper2, through mwrap's wrap:
// exact where it decides, so the same outlines give the same bytes on every machine), and every
// point of the result says where it came from: a point of the first or second outline (its verb and
// parameter), or a crossing of the two (the two segments it lies on). That is what lets the result
// be turned back into curves and each piece be traced to the segment of the original it came from.
export module mlibs.geom.outline;

import std;
export import mlibs.geom;

export namespace mlibs::geom {

enum class Combine2D : std::uint8_t {
    unite,      // what is in either
    subtract,   // what is in the first and not in the second
    intersect,  // what is in both
    exclude,    // what is in one and not both
};

struct OutlineOptions {
    float tolerance = 1.0f / 64;  // how far a flattened curve may stray from the curve
    double grid = 1.0 / 4096;     // the grid the polygons are combined on (units of the plane)
};

// Where a point of a combined outline came from.
struct Origin {
    enum class Source : std::uint8_t { first, second, crossing };
    Source source = Source::first;
    std::size_t verb =
        0;  // first or second: the verb of that outline the point lies on (its end for a line)
    double t = 0;  // first or second: the parameter on that verb, 0 to 1
    // crossing: the two segments of the flattened outlines it lies on, each as its two ends
    // (indices of `Combined::ends`); first or second: its own index there, four times
    std::array<std::size_t, 4> ends{};
};

struct Combined {
    PathData path;                // closed contours of lines: move, line …, close
    std::vector<Origin> origins;  // one for each point of `path`
    // The flattened points of both outlines, which `Origin::ends` indexes; where each flattened
    // contour begins among them, and the verb that closes it (its outline's verb count when none).
    std::vector<Origin> ends;
    std::vector<std::size_t> contour_starts;
    std::vector<std::size_t> contour_closes;
};

// The two outlines combined. Each is closed contour by contour (an open one is closed by a line).
// Refused, with why: an outline that is not a valid path, a coordinate too large for the grid.
[[nodiscard]] std::expected<Combined, std::string> combine(PathView first, PathView second,
                                                           Combine2D how,
                                                           FillRule rule = FillRule::nonzero,
                                                           OutlineOptions options = {});

// A piece of a restored outline: the part of a verb of either outline it is, `from` to `to` on that
// verb's parameter (`to` below `from` when the piece runs backwards along it). A piece the
// combination made that lies on neither — a straight join where the grid merged points — is not
// traced.
struct Piece {
    bool traced = true;
    Origin::Source source = Origin::Source::first;  // first or second
    std::size_t verb = 0;
    double from = 0, to = 1;
};

struct Restored {
    PathData path;              // closed contours of lines, quadratics and cubics
    std::vector<Piece> pieces;  // one for each line, quad and cubic of `path`, in order
};

// The curves of a combined outline back: each run of its points along one verb of either outline
// becomes that verb's part between the run's ends (a line, a quadratic or a cubic cut from the
// original with de Casteljau's construction, its ends the combined outline's own points, so
// contours stay closed and shared ends shared). A crossing's parameter on each curve is found on
// the curve itself, between the flattened points around it.
[[nodiscard]] Restored restore_curves(const Combined& combined, PathView first, PathView second);

// combine, then restore_curves.
[[nodiscard]] std::expected<Restored, std::string> combine_curves(PathView first, PathView second,
                                                                  Combine2D how,
                                                                  FillRule rule = FillRule::nonzero,
                                                                  OutlineOptions options = {});

// The area an outline encloses under its rule, its curves flattened within `tolerance` (for a
// combined result, exact on its grid).
[[nodiscard]] double enclosed_area(PathView outline, FillRule rule = FillRule::nonzero,
                                   float tolerance = 1.0f / 64);

}  // namespace mlibs::geom
