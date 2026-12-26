// mlibs.geom.api:form — a shape as whoever has it keeps it, the mesh one view of it needs, and the forms that come with
// the library.
//
//     const std::shared_ptr<const geom::Shape> ball = geom::shape_of(geom::Form::sphere);
//     drawn = ball->drawn_for({.eye = eye, .pixels = 900, .bounds = bounds, .nearest = 0.01}, drawn);   // for this view
//     draw(drawn->mesh, placed * translation(drawn->middle));
//
// `Shape` is what a view and a kernel of solids agree on, and all they do: the one asks for a mesh near enough to the
// shape that a tenth of a pixel does not tell them apart, the other keeps the shape as it will — a function, a net of
// control points with its trims, a tree of operations — and cuts it as it knows how. A renderer sees meshes; a pointer is
// told the part of the shape that is there, by a number that is the shape's own and the same for every view.
//
// The forms here are the first shapes: a box, a ball, a post, a sheet. A ball cut into a fixed number of flat pieces is a
// polygon as soon as it is looked at closely. Here it stays a function of two numbers a face, and its mesh is made for a
// view: cut finely where the view has it, coarsely where it has not. However near the eye is, that is some hundreds of
// cuts a side and no more. How fine follows from the shape's own bend and the distance; nothing is tried and measured.
// Flat faces need no cuts for their shape; near the eye they have them all the same, closer and closer to the place the
// eye is nearest to, so that no corner far away decides where a place close by is drawn.
//
// A mesh is always the whole form, closed: what a view does not have, or the form itself hides, is coarse, not absent. Two faces that meet are cut at
// the same places. The cuts are a function of the form and the view alone, whatever was seen before, and there are
// four counts of them to a doubling: one mesh does for the views of a zoom until the next count, and both are within the
// tenth of a pixel, so the step from one to the other is not seen. Corners are worked out in doubles and given from a middle where
// the eye is nearest: floats then err by a share of how far a corner is from there, which is a share of how far it is from
// the eye, and a shape kilometres across is held to a small part of a pixel where a tenth of a millimetre of it fills the
// view.
export module mlibs.geom.api:form;

import std;
import mlibs.math;
import :solid;
import :mesh;

export namespace mlibs::geom {

using mlibs::math::Vec3d;

// A side of what a view holds: a place is within it where dot(inward, place) + offset ≥ 0.
struct Bounding {
    Vec3d  inward;
    double offset = 0;
};
// Where a form is cut, each list from 0 to 1. A box along its x, y and z; a sheet along its x and z (the first and the
// third); round forms about their middle (the first), a sphere then from pole to pole (the second), a cylinder from its
// top to its foot (the second) and its two ends from the middle out (the third).
struct Cuts {
    std::array<std::vector<double>, 3> at;
    Vec3d middle;                      // what the mesh's corners are given from
    bool  even = true;                 // not large in the picture: cut alike all over, one mesh for all that are seen from as far
    // A sphere's poles: on its x (0), y (1) or z (2). The cuts crowd there; one that is large in the picture has them on the
    // axis furthest from the way it is looked at, out of the view. Where a picture lies on it does not change.
    std::uint8_t poles = 1;
    friend bool operator==(const Cuts& one, const Cuts& other) noexcept {
        return one.even == other.even && one.poles == other.poles && one.middle == other.middle && one.at == other.at;
    }
};
// What a shape works in while it finds where it is cut: kept by who asks (in what it asks with), so that asking again
// allocates nothing. One asking at a time.
struct Cutting {
    Cuts                                   cuts;
    std::vector<std::pair<double, double>> about;  // of a round face, the stretches that are seen
};
// What a view asks of a shape that stands with its own middle at the origin, `size` times as large along each of its axes,
// then turned. The eye and the bounds are from there.
struct Asked {
    Vec3d                 size{1, 1, 1};
    mlibs::math::Quat     turn;
    Vec3d                 eye;
    double                pixels = 1;      // how many of them a thing 1 across is, 1 away
    std::vector<Bounding> bounds;          // none: all of the shape is wanted
    double                nearest = 1e-3;  // nearer to the eye than this nothing is drawn
    double                apart = 0.1;     // how far, in pixels, the mesh may be from the shape
    mutable Cutting       cutting{};       // a shape's, while it is asked
};
// A shape's mesh for a view: a value, made once and never changed. Its corners are in the shape's own axes, before size and
// turn, less `middle`: it is drawn at the shape's place · turn · size · `middle`. Two shapes alike seen alike are given one.
struct Drawn {
    ClusteredMesh mesh;
    Box3          bounds;  // of its corners
    Vec3d         middle;
    virtual ~Drawn() = default;  // what a shape remembers of how it cut it goes with it
};
// A shape. It is a value too: changed, it is another. Asked once a view and never in a loop over pixels or triangles.
class Shape {
public:
    virtual ~Shape() = default;
    // Its box, before size and turn.
    [[nodiscard]] virtual Box3 bounds() const = 0;
    // The mesh of it a view needs. A function of the shape and what is asked: `before`, the last this shape gave for the
    // same thing, is given back where it is what would be made again, and never otherwise.
    [[nodiscard]] virtual std::shared_ptr<const Drawn> drawn_for(const Asked& asked, std::shared_ptr<const Drawn> before) const = 0;
    // What a part's number (`Cluster::part`) is called, a word: "side", "top", "face-12". Empty: it has no name.
    [[nodiscard]] virtual std::string part_name(std::uint32_t part) const { static_cast<void>(part); return {}; }
};
// A mesh as a shape: the same for every view.
[[nodiscard]] std::shared_ptr<const Shape> shape_of(const ClusteredMesh& mesh);

// One across in each direction, about its middle; a sheet lies in x–z and faces +Y.
enum class Form : std::uint8_t { box, sphere, cylinder, sheet };
[[nodiscard]] std::shared_ptr<const Shape> shape_of(Form form);

[[nodiscard]] Cuts cuts_for(Form form, const Asked& asked);
// The form's mesh cut there: positions less `middle`, normals, tangents and picture places, in clusters, each of one of
// its faces (a box's +x −x +y −y +z −z; a cylinder's side, top and foot).
[[nodiscard]] ClusteredMesh mesh_of(Form form, const Cuts& cuts);

}  // namespace mlibs::geom
