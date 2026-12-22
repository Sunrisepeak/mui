// mlibs.geom.offset — an outline of the plane grown or shrunk by a distance, and a line made a band.
//
//     const auto grown = geom::offset(circle.view(), 2, {.join = geom::Join::round});
//     const auto road = geom::offset(line.view(), 4, {.ends = geom::Ends::round});   // 8 wide
//
// A curve moved sideways is no curve of its kind, so the outline is cut into chords first, within `tolerance`, and the
// result is lines. The moved chords are cleared up on an integer grid (Clipper2, through mwrap's wrap): the same outline
// gives the same bytes on every machine. To combine outlines, `combine` their regions (mlibs.geom): nothing is cut there.
export module mlibs.geom.offset;

import std;
export import mlibs.geom;

export namespace mlibs::geom {

// How an offset turns a corner, and how it ends an open contour.
enum class Join : std::uint8_t { miter, round, bevel, square };
enum class Ends : std::uint8_t {
    closed,  // each contour is an outline: its inside grows or shrinks
    joined,  // each contour is a line drawn closed: a band along it
    butt,    // each contour is an open line, cut square at its ends
    square,  // an open line, its ends extended by the distance
    round,   // an open line, its ends rounded
};

struct OffsetOptions {
    Join   join = Join::miter;
    Ends   ends = Ends::closed;
    double miter_limit = 4;            // a miter longer than this many distances becomes a square
    float  tolerance = 1.0f / 64;      // how far a chord may stray from the curve, a round join's and end's too
    double grid = 1.0 / 4096;          // units of the plane
};

// The outline moved `distance` outward (inward when below 0): closed contours of lines. Refused, with why: an outline that
// is not a valid path, a coordinate too large for the grid, a distance that is not finite, a miter limit below 1.
[[nodiscard]] std::expected<PathData, std::string> offset(PathView outline, double distance, OffsetOptions options = {});

}  // namespace mlibs::geom
