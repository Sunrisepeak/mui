// mlibs.geom.api:form — a shape kept as what it is, and the mesh one view of it needs (the closing plan's §15, D-415).
//
//     const geom::Formed ball{.form = geom::Form::sphere, .size = {2, 2, 2}};
//     const geom::Pieces seen = geom::pieces_for(ball, {.eye = eye, .pixels = 900, .bounds = bounds, .nearest = 0.01});
//     const auto mesh = geom::mesh_of(ball, seen);         // its corners from `seen.middle`
//
// A ball cut into a fixed number of flat pieces is a polygon as soon as it is looked at closely. Here the shape stays a
// function of two numbers a face, and its mesh is made for a view: as many pieces as leave the mesh no further from the
// shape than a tenth of a pixel, and only where the view has it — so that however near the eye is, the pieces are a few
// hundred a side and no more. How many follows from the shape's own bend and the distance; nothing is tried and measured.
//
// The pieces are a function of the shape and the view alone, whatever was seen before. They are cut at halves of halves,
// so that two faces that meet share their corners, and one mesh does for all the views of a zoom until the next halving:
// both are within the tenth of a pixel, and the step from one to the other is not seen. The corners are worked out in
// doubles and given from a middle near what is seen: a shape kilometres across is held to a small part of a pixel where a
// tenth of a millimetre of it fills the view.
export module mlibs.geom.api:form;

import std;
import mlibs.math;
import :solid;
import :mesh;

export namespace mlibs::geom {

using mlibs::math::Vec3d;

// One across in each direction, about its middle; a sheet lies in x–z and faces +Y.
enum class Form : std::uint8_t { box, sphere, cylinder, sheet };
// A form as it stands, its middle the origin: so large along each of its own axes, then turned.
struct Formed {
    Form              form = Form::box;
    Vec3d             size{1, 1, 1};
    mlibs::math::Quat turn;
};
// A side of what a view holds: a place is within it where dot(inward, place) + offset ≥ 0.
struct Side {
    Vec3d  inward;
    double offset = 0;
};
// What a view asks of a form, from the form's middle.
struct Asked {
    Vec3d             eye;
    double            pixels = 1;    // how many of them a thing 1 across is, 1 away
    std::vector<Side> bounds;        // none: all of the form is wanted
    double            nearest = 1e-3;  // nearer to the eye than this nothing is drawn
    double            apart = 0.1;   // how far, in pixels, the mesh may be from the form
};
// One face's part that is seen: from … to of each of its two numbers (0 … 1 is all of it; round a form the first may run
// past 1: once round again), and into how many it is cut each way.
struct Piece {
    std::uint8_t  face = 0;
    double        u_from = 0, u_to = 1, v_from = 0, v_to = 1;
    std::uint32_t across = 1, along = 1;
    friend bool operator==(const Piece&, const Piece&) = default;
};
struct Pieces {
    std::vector<Piece> seen;
    Vec3d              middle;       // what the mesh's corners are given from
    bool               whole = false;  // every face, all of it
    friend bool operator==(const Pieces&, const Pieces&) = default;
};
[[nodiscard]] Pieces pieces_for(const Formed& formed, const Asked& asked);
// The mesh of those pieces: positions less `middle`, normals, tangents and picture places, in clusters.
[[nodiscard]] ClusteredMesh mesh_of(const Formed& formed, const Pieces& pieces);

}  // namespace mlibs::geom
