// mlibs.geom.api:region_cut — a region's edges made ready to be cut for a view, and what of a view those cuts need: what
// the shapes made from a region share (one with a thickness, one turned about an axis). Internal to the library; defined
// with `:region`'s shape in region_mesh.cpp.
module mlibs.geom.api:region_cut;

import std;
import mlibs.math;
import :form;
import :region;

namespace mlibs::geom::cutting {

using mlibs::math::Vec2d;
using mlibs::math::Vec3d;

// One edge of the region, ready to be cut: a rim of the faces and the foot of a wall.
struct Rim {
    Vec2d         from;
    Edge          edge;
    std::uint32_t part = 0;       // the shape's: the region's plus the two faces
    double        length = 0;
    double        bend = 0;       // how much its way changes at most, per square of `t`; 0: straight
    double        radius = 0, sweep = 0;  // an arc's
    double        out = 1;        // where matter is: +1 the outward side is to the right of the way along it, −1 to the left
    int           pieces = 1;     // as few as it is ever cut into, a power of two
    std::vector<double> always;   // places it is cut at in every view: where it touches another
};

struct Plate {
    Region            region;
    double            thickness = 0;
    std::vector<Rim> rims;
    std::vector<std::size_t> begins;  // the first side of each contour, and the count of them
    Vec2d             low, high;
};

// What of the view an edge's cuts need: which faces show, and the eye in the shape's own axes, sized and not.
struct View {
    const Asked& asked;
    Vec3d        size, eye, own;  // the sizes, not signed; the eye in the sized shape's axes; the eye in the shape's own
    std::vector<Bounding> bounds;
    bool         top = true, bottom = true;
};

// The sizes of a view, a box or a step: half of a half of one no more than `wanted`; the largest power of two no more
// than a number above 0, and the first no less than one.
double half_of(double wanted) noexcept;
double power_below(double value) noexcept;
int    power_of_two(double wanted) noexcept;
// `value` to a whole step of the largest power of two no more than `near` over `size`: the middle corners are
// given from moves by whole steps of it.
double snapped(double value, double near, double size) noexcept;

double long_of(Vec3d vector) noexcept;
Vec3d  times(Vec3d vector, Vec3d by) noexcept;

// The region's edges as rims (none: a region `check` refuses), with where they touch one another.
Plate plate_of(const Region& region, double thickness);
// Places from 0 to 1 closer and closer to `about`, the nearest `step` from it and each next four times as far; then
// `tidy`: in order, once each, both ends among them.
void close_about(std::vector<double>& out, double about, double step);
void tidy(std::vector<double>& places);
View view_of(const Asked& asked, double thickness);
// Whether the box from `low` to `high`, in the shape's own units, is wholly outside the view; how far it is from the eye.
bool   outside(const View& view, Vec3d low, Vec3d high) noexcept;
double far_from(const View& view, Vec3d low, Vec3d high) noexcept;

}  // namespace mlibs::geom::cutting
