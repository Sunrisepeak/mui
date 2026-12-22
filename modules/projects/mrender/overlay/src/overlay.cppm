// mrender.overlay — what an editor lays over a 3D scene's picture (MR6): the grid of the ground, the handles that
// move, turn or scale what is selected, the outline that says what is.
//
//     overlay::grid(list, view, {width, height}, {.origin = {0, -1, 0}}, depth);
//     overlay::Gizmo gizmo;  overlay::layout(gizmo, manipulator, view, {width, height});
//     overlay::draw(list, gizmo, manipulator);                      // the handles, each a node of its own
//     const auto handle = overlay::pick(gizmo, pointer);            // the one under the pointer
//
// It draws nothing and owns no device: each overlay is *described* as commands of a `mrender.display` list, so any
// renderer of the list — the CPU reference, the GPU — draws it alike and `frame.at` answers it by node. The scene's
// picture is the mesh pass's; this is what goes on top of it.
export module mrender.overlay;

import std;
export import mrender.scene;
import mlibs.math;
import mlibs.geom;
import mrender.display;

export namespace mrender::overlay {

using scene::Box3;
using scene::Id;
using scene::Mat4;
using scene::Vec3;
using scene::View;

// ---- The viewport's overlays (MR6) ------------------------------------------------------------------------------
//
// What an editor lays over a scene's picture: the grid of the ground, the handles that move, turn or scale what is
// selected, and the outline that says what is. Each is *described* as commands of a display list in the picture's
// pixels (x right, y down, the view's whole width and height): any renderer of the list draws them, the CPU
// reference and the GPU alike, and `frame.at` answers them by node (`Handle` below, `grid_node`, `outline_node`).
//
// An overlay is drawn over the scene's pixels as a list that begins with them (a `draw_image` of the colour) or
// onto a surface that holds them: where it is not, nothing is written. A pixel the overlay does not cover is the
// scene's, byte for byte (tests/overlay_test.cpp holds it to that on the CPU and on both GPUs).
//
// What hides what is the scene's own depth: pass the pass's depth (`Depth`) and a grid line or an outline is not
// drawn where something nearer stands (an outline is then drawn fainter instead, its `behind`). Handles are always
// on top.
//
// The same arithmetic everywhere: only +, −, × and ÷ and the deterministic sine and cosine; the same list on
// every machine.

using mlibs::geom::Color;
using mlibs::geom::Point;

// The picture the view fills, in pixels (the depth image's width and height).
struct Viewport {
    float width = 0, height = 0;
};
struct Screen {
    Point         at;
    float         depth = 0;       // clip depth 0 … 1 (what the projection gives)
    bool          ahead = false;   // in front of the camera: where it is not, `at` means nothing
};
[[nodiscard]] Screen project(const View& view, Viewport viewport, Vec3 world) noexcept;
// How many world units span `pixels` across the picture at `world`, turned to face the camera: what keeps a
// handle one size on the screen whatever its distance. 0 behind the camera.
[[nodiscard]] float world_length(const View& view, Viewport viewport, Vec3 world, float pixels) noexcept;

// The ray of a pixel of the picture: from the eye, through the pixel's centre (`pixel` in the picture's pixels, y
// down), a unit direction, away from the camera — what a pointer asks of the scene. None where the view's matrices
// have no inverse. For `mlibs.geom`'s `on_axis` and `on_plane`, and a pick by the scene's tree.
[[nodiscard]] std::optional<mlibs::geom::Ray> pointer_ray(const View& view, Viewport viewport, Point pixel) noexcept;

// The pass's depth: what is nearest at each pixel. `reversed`: 1 is nearest (a reversed projection).
struct Depth {
    int                      width = 0, height = 0;
    std::span<const float>   values;
    bool                     reversed = false;
    float                    tolerance = 2e-3f;   // of the distance to the far side: a line on a surface is not behind it
    [[nodiscard]] bool empty() const noexcept { return values.empty(); }
    // Whether the surface drawn at the pixel is nearer than depth `z` there: the point is behind it.
    [[nodiscard]] bool hides(Point pixel, float z) const noexcept;
};

struct LineStyle {
    Color colour = Color::white();
    float width = 1;
    float behind = 0;      // the share of its alpha where something nearer stands (0: not drawn there)
    bool  round = false;   // round ends
};
// A segment of the world, in the picture: the visible runs in `colour`, those behind a surface by `behind`.
void line(mrender::DisplayList& list, const View& view, Viewport viewport, Vec3 from, Vec3 to, const LineStyle& style,
          const Depth& depth = {});

// The ground: lines every `spacing` in the plane through `origin` whose normal is `up`, `half_cells` each side of
// the middle, every `major_every`-th stronger, the two that pass through the origin coloured as their axes, and
// all of it fading with the distance from the eye (to nothing at `reach`).
struct Grid {
    Vec3        origin;
    Vec3        up{0, 1, 0};
    float       spacing = 1;
    int         half_cells = 20;
    int         major_every = 5;
    float       reach = 0;            // the distance from the eye at which the lines are gone; 0: the grid's width
    // The numbers of the lines that cross at `origin`, counted along the first axis and the second: a grid laid about
    // a place far from where counting began (its middle near the eye, so that a float holds it) has its stronger lines
    // and its axes — the lines of number 0 — where they are in the world.
    std::array<std::int64_t, 2> at{0, 0};
    float       width = 1;
    Color       minor = Color{0.62f, 0.64f, 0.68f, 0.22f};
    Color       major = Color{0.72f, 0.74f, 0.78f, 0.42f};
    Color       strong = Color{0.72f, 0.74f, 0.78f, 0.42f};        // every `major_every`-th of the major ones
    Color       axis_first = Color{0.90f, 0.30f, 0.32f, 0.85f};    // the line along the first in-plane axis
    Color       axis_second = Color{0.28f, 0.50f, 0.95f, 0.85f};   // along the second
};
// The grid for an eye `away` from what it looks at: lines a power of ten apart, chosen by the distance. Going out, a
// decade's fine lines fade as its stronger ones take their place, so that no line comes or goes at once. `about` is the
// place looked at, `from` where the picture's own middle is (what is drawn is held to it): both in the world, in doubles.
[[nodiscard]] Grid grid_about(double away, mlibs::math::Vec3d about, mlibs::math::Vec3d from);
inline constexpr std::uint32_t grid_node = 0x7C000001;
void grid(mrender::DisplayList& list, const View& view, Viewport viewport, const Grid& grid, const Depth& depth = {});

// The same grid as pixels: laid over a picture (rgba8, a row after a row from the top, alpha 255) by what each pixel
// of the ground is — the reference of `mrender.overlay.gpu`'s `GridPass`, which draws it on a device by the same
// arithmetic. Each pixel's own ray meets the plane; the distance there to the nearest line of each direction, in
// pixels (the ground's change from this pixel to the next), gives its cover (a line `width` across, edges one pixel
// wide); a line fades with the distance from the eye as `grid` does; and the depth hides it: the pixel's point of the
// ground is behind what is drawn there, as `Depth::hides` says. A pixel with no line on it is not written; one with
// is `colour × alpha + what was there × (1 − alpha)`, rounded. No list, no stroke — what a picture of a scene can
// show at any size and at the display's rate, which a few hundred strokes cannot.
void paint_grid(std::span<std::uint8_t> rgba, int width, int height, const View& view, const Grid& grid, const Depth& depth = {});

// An instance's box (the mesh's own, moved by `world`): its twelve edges.
inline constexpr std::uint32_t outline_node_base = 0x7E000000;
[[nodiscard]] constexpr std::uint32_t outline_node(Id id) noexcept {
    return outline_node_base + static_cast<std::uint32_t>(id & 0x00ffffff);
}
void outline_box(mrender::DisplayList& list, const View& view, Viewport viewport, const Mat4& world, const Box3& bounds,
                 const LineStyle& style, const Depth& depth = {}, std::uint32_t node = 0);
// The silhouette of what a mask marks (a pixel each, row after row from the top; nonzero is in): the pixel edges
// between a marked pixel and one that is not (or the picture's edge), as one stroke `width` across, centred on
// the edge — half of it inside.
//
// `window`: where the mask can be marked, a rectangle of pixels (`width` 0: the whole picture). Only it is looked
// at — a silhouette of a small thing costs the window and not the picture — and the edges found are the same.
struct Window {
    int x = 0, y = 0, width = 0, height = 0;
};
void outline_mask(mrender::DisplayList& list, int width, int height, std::span<const std::uint8_t> mask, const Color& colour,
                  float stroke_width = 2, std::uint32_t node = 0, Window window = {});

// Handles that move, turn or scale what is selected. They keep their size on the screen (`size` pixels from the
// middle to the tip of an axis), and are `Part`s: a polyline or a quad to pick and draw.
enum class Tool : std::uint8_t { translate, rotate, scale };
enum class Handle : std::uint8_t { none, x, y, z, xy, yz, zx, free };
inline constexpr std::uint32_t handle_node_base = 0x7D000000;
[[nodiscard]] constexpr std::uint32_t handle_node(Handle handle) noexcept { return handle_node_base + static_cast<std::uint32_t>(handle); }
[[nodiscard]] constexpr Handle handle_of_node(std::uint32_t node) noexcept {
    return node > handle_node_base && node <= handle_node_base + static_cast<std::uint32_t>(Handle::free)
               ? static_cast<Handle>(node - handle_node_base)
               : Handle::none;
}
[[nodiscard]] std::string_view text(Handle handle) noexcept;
[[nodiscard]] std::string_view text(Tool tool) noexcept;

struct Manipulator {
    Mat4   at;                    // where it stands (its place; its turn when `local`; scale is ignored)
    Tool   tool = Tool::translate;
    bool   local = false;         // its axes are those of `at`; else the world's
    float  size = 96;             // pixels from the middle to an axis's tip
    Handle hovered = Handle::none;
    Handle active = Handle::none; // being dragged
};
// What the handles are in the picture.
struct Part {
    Handle              handle = Handle::none;
    std::vector<Point>  points;       // a polyline (an axis: from near the middle to the tip; a ring: closed), or a quad
    std::vector<std::uint8_t> facing; // a ring's point: toward the camera (1) or away (0)
    bool                filled = false;   // a quad: picked inside it
    bool                closed = false;
};
struct Gizmo {
    bool                 valid = false;      // the middle is in front of the camera
    Point                centre;
    std::array<Vec3, 3>  axes{};             // the world's directions of its three axes (unit)
    float                length = 0;         // an axis's length in the world
    Vec3                 origin;
    std::vector<Part>    parts;
};
void layout(Gizmo& out, const Manipulator& manipulator, const View& view, Viewport viewport);
// Records the handles; each is a node (`handle_node`).
void draw(mrender::DisplayList& list, const Gizmo& gizmo, const Manipulator& manipulator);
// The handle under the pointer, within `reach` pixels (a quad: inside it); none when there is none. The nearest
// wins, the smaller part (the centre) first on a tie.
[[nodiscard]] Handle pick(const Gizmo& gizmo, Point pointer, float reach = 6) noexcept;


}  // namespace mrender::overlay
