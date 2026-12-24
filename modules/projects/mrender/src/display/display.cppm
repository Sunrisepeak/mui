// mrender.display — contract ⑤, what a frame draws (spec §7).
//
// Components paint into a display list; a renderer (the CPU reference raster
// or the GPU renderer of mrender.vector, the cell renderer of mrender.cells)
// turns it into pixels or a terminal's cells. A package of its own: what
// draws needs only these types, and no renderer comes with them. The list is plain data: commands
// whose variable parts (path points, glyphs, gradient stops) live in the
// list's arena, so building a frame's list of the same shape as the last
// allocates nothing, and two lists can be compared or hashed for caching.
//
// `begin_node`/`end_node` bracket what a node drew: the renderer can write an
// object-id buffer from them, which is how devtools trace a pixel to the node
// and the source line that produced it.
export module mrender.display;

import std;
import mlibs.geom;
import mlibs.memory;

export namespace mrender {

using mlibs::geom::Affine;
using mlibs::geom::Color;
using mlibs::geom::CornerRadii;
using mlibs::geom::Point;
using mlibs::geom::Rect;
using mlibs::geom::Size;

// A rotation with the deterministic sine and cosine (mlibs.math): the same
// matrix on every platform.
[[nodiscard]] Affine rotate(float radians) noexcept;

using mlibs::geom::FillRule;
enum class LineCap : std::uint8_t { butt, round, square };
enum class LineJoin : std::uint8_t { miter, round, bevel };

using mlibs::geom::PathVerb;
using mlibs::geom::PathView;

// Direct, one-call recording into a display list's own arena. A writer
// populates every element; it must not clear/move/reenter that list or retain
// writable spans. The list validates commands and finite coordinates after it.
using mlibs::geom::MutablePathView;
enum class PathRecordError : std::uint8_t { invalid_storage_count, invalid_path };

class DisplayList;
class RecordedPath {
public:
    // Bounds are a value, safe to inspect even after the recording expires.
    [[nodiscard]] Rect bounds() const noexcept { return bounds_; }
private:
    friend class DisplayList;
    const DisplayList* owner_ = nullptr;
    std::uint64_t generation_ = 0;
    PathView path_;
    Rect bounds_;
};

// A path being built.
class Path {
public:
    Path& move_to(Point p);
    Path& line_to(Point p);
    Path& quad_to(Point control, Point p);
    Path& cubic_to(Point c1, Point c2, Point p);
    // An elliptical arc in SVG's parameterisation, approximated by cubics.
    Path& arc_to(Point radii, float x_rotation, bool large_arc, bool sweep, Point p);
    Path& close();

    Path& add_rect(const Rect& r);
    Path& add_rounded_rect(const Rect& r, const CornerRadii& radii);
    Path& add_ellipse(const Rect& r);
    Path& add_circle(Point center, float radius) { return add_ellipse({center.x - radius, center.y - radius, 2 * radius, 2 * radius}); }

    [[nodiscard]] Path transformed(const Affine& m) const;
    [[nodiscard]] Rect bounds() const noexcept;  // of the points, including control points
    [[nodiscard]] bool empty() const noexcept { return verbs_.empty(); }
    [[nodiscard]] PathView view() const noexcept { return {verbs_, points_}; }
    [[nodiscard]] std::span<const PathVerb> verbs() const noexcept { return verbs_; }
    [[nodiscard]] std::span<const Point> points() const noexcept { return points_; }
    void clear() noexcept {
        verbs_.clear();
        points_.clear();
    }

private:
    std::vector<PathVerb> verbs_;
    std::vector<Point>    points_;
    Point                 start_{};
    Point                 current_{};
};

struct StrokeStyle {
    float                   width = 1;
    LineCap                 cap = LineCap::butt;
    LineJoin                join = LineJoin::miter;
    float                   miter_limit = 4;
    std::span<const float>  dashes;  // on, off, on, off … (arena-owned in a list)
    float                   dash_offset = 0;
    // The part of each contour drawn, as fractions of its length (see
    // mrender::raster::Stroke): trimmed before dashing.
    float                   trim_start = 0;
    float                   trim_end = 1;
    float                   trim_offset = 0;
};

struct GradientStop {
    float offset = 0;
    Color color;
};

enum class GradientKind : std::uint8_t { linear, radial, conic };
enum class Spread : std::uint8_t { pad, repeat, reflect };

struct Gradient {
    GradientKind                    kind = GradientKind::linear;
    Point                           start;          // linear: from; radial and conic: centre
    Point                           end;            // linear: to; radial: focal point
    float                           radius = 0;     // radial: end radius; conic: start angle (radians)
    Spread                          spread = Spread::pad;
    std::span<const GradientStop>   stops;          // arena-owned in a list
};

struct ImageRef {
    std::uint32_t id = 0;
    friend constexpr bool operator==(ImageRef a, ImageRef b) noexcept { return a.id == b.id; }
};

struct FontRef {
    std::uint32_t id = 0;
    friend constexpr bool operator==(FontRef a, FontRef b) noexcept { return a.id == b.id; }
};

struct EffectRef {
    std::uint32_t id = 0;  // 0: none
};

enum class Sampling : std::uint8_t { nearest, linear };

// Stylised (cel) lighting of a picture: how a skinned fighter's cloth, skin
// and hands answer the stage's light as they move, or a UI picture a light
// passing over it. `normal` is a tangent-space normal map aligned with the
// picture (openmui.image's normal_map: R = x right, G = y down, B = out of
// the picture; 128 is zero), sampled where the colour is. Its xy turns with
// the rotation — and the mirror — of whatever maps the picture to the
// screen (a triangle's affine, the list's transforms), so a part keeps
// facing the light, not its picture, as it turns or flips.
//
// The light is a direction toward it in screen space (device pixels, y
// down: light {-1, -1} with light_z 0.7 is the upper left, a little in
// front), the same for every part of a figure however the parts are
// transformed.
// Lambert n·l, cut into `bands` levels (0 or 1: smooth) whose edges are
// `softness` wide, multiplies the colour toward `shadow` by
// `shadow_strength` where it is unlit; where the normal grazes (n·z below
// `rim_width`) and faces the light in the screen's plane, `rim` is added
// (by its alpha and `rim_strength`). Premultiplied alpha is kept: the alpha
// never changes, no channel exceeds it.
struct Material {
    ImageRef normal;
    Point    light{-0.6f, -0.6f};  // toward the light, screen space (y down)
    float    light_z = 0.5f;       // its part out of the screen, toward the viewer
    Color    shadow{0.35f, 0.3f, 0.5f, 1};
    float    shadow_strength = 0.6f;
    int      bands = 2;            // ≤ 16
    float    softness = 0.08f;     // a band's edge, in lambert (0: hard; the GPU may then put a pixel on the edge in the other band)
    Color    rim{1, 1, 1, 1};
    float    rim_strength = 0.6f;
    float    rim_width = 0.35f;
    Color    key{1, 1, 1, 1};      // the light's colour on the lit side (white: the picture as painted)
    friend constexpr bool operator==(const Material&, const Material&) noexcept = default;
};

struct WeightedPaint;
inline constexpr std::size_t max_paint_mix_terms = 16;

struct Paint {
    // image_mask: the image's alpha as coverage of `color` (a black ink
    // stroke's silhouette as a rim of light, a picture as a stencil).
    enum class Kind : std::uint8_t { solid, gradient, image, image_mask, mix };
    Kind     kind = Kind::solid;
    Color    color;              // solid, image_mask; the tint (alpha) of an image paint
    Gradient gradient;
    ImageRef image;
    Affine   image_transform;    // image space to paint space
    Sampling sampling = Sampling::linear;
    // Lit by a material (image and image_mask; arena-owned in a list).
    const Material* material = nullptr;
    // A flat convex mixture of leaf brushes in premultiplied sRGB. The
    // current geometry/clip coverage is applied ONCE after material shading.
    // Leaf kind must not be mix; resources remain owned by their store.
    // Not a std::span: WeightedPaint is incomplete here (mlibs::memory::View).
    mlibs::memory::View<const WeightedPaint> mix;
    float mix_opacity = 1;

    [[nodiscard]] static Paint solid(Color c) noexcept {
        Paint p;
        p.color = c;
        return p;
    }
};

struct WeightedPaint {
    Paint paint;
    float weight = 0;
};
enum class PaintMixError : std::uint8_t {
    invalid_weight, not_normalized, nested_mix, term_budget, invalid_progress,
    output_too_small, unprepared, invalid_options, invalid_leaf
};
[[nodiscard]] std::expected<void, PaintMixError> validate_paint_mix(const Paint& paint) noexcept;

enum class BlendMode : std::uint8_t {
    normal, multiply, screen, overlay, darken, lighten, color_dodge, color_burn, hard_light, soft_light,
    difference, exclusion, plus, erase,
};

struct Glyph {
    std::uint32_t id = 0;
    Point         position;  // the glyph's origin relative to the run's origin (baseline)
    // Where it came from (D-68): the first byte of its cluster in the source
    // text, and its grapheme, word and line in the paragraph. Nothing draws
    // with these; glyph-level animation, text ranges and selection address them.
    std::uint32_t cluster = 0, grapheme = 0, word = 0, line = 0;
};

// One glyph's own style over its run's (D-68): an affine transform about the
// glyph's origin (its pen position on the baseline), an opacity, and a tint
// mixed over the run's colour by the tint's alpha. The default is no change.
struct GlyphStyle {
    Affine transform;
    float  opacity = 1;
    Color  tint{0, 0, 0, 0};
    [[nodiscard]] bool plain() const noexcept { return transform == Affine{} && opacity == 1 && tint.a == 0; }
    [[nodiscard]] bool translation_only() const noexcept {
        return transform.a == 1 && transform.b == 0 && transform.c == 0 && transform.d == 1;
    }
};

// A rounded rectangle's stroke (centred on its edge) as the area between two
// rounded rectangles: the outer edge — each radius grown by half the width, a
// sharp corner kept sharp as a miter joins it — and the inner, each radius
// shrunk by as much and none below zero. Every reader draws it so: the CPU
// fills the two even-odd, the GPU subtracts their exact areas (ui.slang's
// rring), the SVG writer gives the two as one even-odd path, and none strokes
// a curve (whose inner offset over-covers).
struct Ring {
    Rect        outer;
    CornerRadii outer_radii;
    Rect        inner;
    CornerRadii inner_radii;
    bool        hollow = false;  // the inner is not empty
};

inline Ring stroke_ring(const Rect& r, const CornerRadii& radii, float width) noexcept {
    const float h = width / 2;
    const CornerRadii f = radii.zero() ? CornerRadii{} : radii.fitted(r.size());
    auto out = [h](float x) { return x > 0 ? x + h : 0.0f; };
    auto in = [h](float x) { return std::max(x - h, 0.0f); };
    Ring ring;
    ring.outer = {r.x - h, r.y - h, r.width + width, r.height + width};
    ring.outer_radii = {out(f.top_left), out(f.top_right), out(f.bottom_right), out(f.bottom_left), f.smoothing};
    ring.inner = {r.x + h, r.y + h, r.width - width, r.height - width};
    ring.inner_radii = {in(f.top_left), in(f.top_right), in(f.bottom_right), in(f.bottom_left), f.smoothing};
    ring.hollow = ring.inner.width > 0 && ring.inner.height > 0;
    return ring;
}

// ── commands ──────────────────────────────────────────────────────────────

// How a shape's edges meet the device's pixels. `device`, for a rounded stroke: the width becomes a whole number of
// device pixels, at least one (so a width of zero is the hairline: one device pixel at any scale), and each outer
// edge moves out to a pixel's edge, so a border is rows of full pixels whatever the scale or a node's fractional
// origin; for a rectangle (a divider, a rule): each edge to the nearest pixel's edge, each side at least one device
// pixel. The list keeps what was asked; every reader places it under its own transform (`placed`).
enum class PixelAlign : std::uint8_t { none, device };
struct FillRect      { Rect rect; Paint paint; PixelAlign align = PixelAlign::none; };
struct FillRoundRect { Rect rect; CornerRadii radii; Paint paint; };
struct StrokeRoundRect { Rect rect; CornerRadii radii; float width; Paint paint; PixelAlign align = PixelAlign::none; };  // centred on the edge
struct BoxShadow     { Rect rect; CornerRadii radii; Point offset; float blur; float spread; Color color; bool inset; };
struct FillPath      { PathView path; FillRule rule; Paint paint; };
struct StrokePath    { PathView path; StrokeStyle style; Paint paint; };
struct DrawImage     { ImageRef image; Rect source; Rect dest; Sampling sampling; float opacity; };
// `styles` is empty, or one style per glyph (D-68).
struct DrawGlyphs    { FontRef font; float size; Point origin; std::span<const Glyph> glyphs; Paint paint; std::span<const GlyphStyle> styles; };
struct PushClipRect  { Rect rect; CornerRadii radii; };
struct PushClipPath  { PathView path; FillRule rule; };
struct PopClip       {};
struct PushTransform { Affine transform; };
struct PopTransform  {};
// A shape an effect reads (D-64): a rounded rectangle in the layer's space.
// A glass group's layer carries each member's; none: the layer's bounds.
struct EffectShape {
    Rect        rect;
    CornerRadii radii;
};
enum class LayerBoundsMode : std::uint8_t { declared, content };
struct PushLayer     { float opacity; BlendMode blend; EffectRef effect; std::span<const float> params; Rect bounds;
                       std::span<const EffectShape> shapes = {}; LayerBoundsMode bounds_mode = LayerBoundsMode::declared; };
struct PopLayer      {};
// A track matte (After Effects' track matte, Lottie's `tt`, CSS `mask-mode`): content drawn through another drawing.
// PushMatte, the matte's commands, MatteContent, the content's commands, PopMatte. The matte draws no pixel of its
// own: each of its pixels gives a coverage — its alpha, or its luminance (0.2125 R + 0.7154 G + 0.0721 B of the
// premultiplied sRGB-encoded colour, so luma × alpha: SVG's luminanceToAlpha, as Lottie players compute it) — and
// the inverted modes take 255 minus it. The content is drawn as a layer, then composited source-over with every pixel
// scaled by that coverage. Outside the matte's drawing the coverage is 0 (inverted: 255). A matte with no
// MatteContent draws nothing. `frame.at` answers the content's node, never the matte's.
enum class MatteMode : std::uint8_t { alpha, alpha_inverted, luminance, luminance_inverted };
struct PushMatte     { MatteMode mode = MatteMode::alpha; };
struct MatteContent  {};
struct PopMatte      {};
struct ExternalTexture { std::uint64_t texture; Rect dest; float opacity; Sampling sampling = Sampling::linear; };
struct BeginNode     { std::uint32_t node; };
struct EndNode       {};
// An explicit owner's border box in the current transform. Non-rendering metadata:
// unlike ink bounds it also exists for transparent controls and containers.
// opacity is a motion's coverage multiplier; surrounding layers apply too.
// placement/constraint describe the current target layout allocation, separate
// from sampled geometry. constraint records natural parent content size, not
// evidence of why allocation changed; callers explicitly identify external
// constraint transactions. visual excludes the owner's layout translation.
// sampled_placement_origin is the sampled allocation origin in parent space,
// before visual/presence transforms. Absent: placement.origin(). This lineage
// lets a live reference follow allocation without discarding state animation.
struct NodeFrame     { std::uint32_t node; Rect rect; float opacity = 1; Rect placement; Size constraint; Affine visual;
                       std::optional<Point> sampled_placement_origin; };

// Named layout allocations and paint parts are metadata, not extra nodes.
// Reference keys are stable model IDs in an owner's border coordinates.
// A sampled part retains its reference lineage so a later responsive rebase
// can resolve the same state against current allocations, instead of treating
// an in-flight state displacement as a stale layout coordinate.
struct ReferenceWeight { std::string_view key; double weight = 1; };
// box describes rect/rrect/stroke/shadow carrier geometry. It is not a
// promise to stretch arbitrary path content, glyphs or opaque effect groups.
enum class PartKind : std::uint8_t { content, box };
struct PartFrame {
    std::uint32_t owner = 0; // zero: the current node marker
    std::string_view role, id;
    Rect allocation;
    Point anchor{0.5f, 0.5f};
    PartKind kind = PartKind::content;
    std::span<const ReferenceWeight> lineage;
};
struct ReferenceBox { std::uint32_t owner; std::string_view key; Rect allocation; };
struct BeginPart { const PartFrame* frame; }; // arena-owned, like material payloads
struct EndPart {};

// The stroke as drawn under `m` (device pixels): as given unless aligned to the device; aligned only under a
// transform that keeps the axes and scales them alike (a rotated or skewed one draws it as given, a zero width
// as one device pixel). The CPU, the GPU, the damage and the SVG writer all draw this.
[[nodiscard]] StrokeRoundRect placed(const StrokeRoundRect& stroke, const Affine& m) noexcept;
[[nodiscard]] FillRect placed(const FillRect& fill, const Affine& m) noexcept;

using Command = std::variant<FillRect, FillRoundRect, StrokeRoundRect, BoxShadow, FillPath, StrokePath, DrawImage,
                             DrawGlyphs, PushClipRect, PushClipPath, PopClip, PushTransform, PopTransform, PushLayer,
                             PopLayer, ExternalTexture, BeginNode, EndNode, NodeFrame, ReferenceBox, BeginPart, EndPart,
                             PushMatte, MatteContent, PopMatte>;

// FNV-1a of a command's content (its payloads included, never addresses),
// continuing from `seed`: DisplayList::hash is this over every command.
[[nodiscard]] std::uint64_t hash_command(const Command& command, std::uint64_t seed) noexcept;

class DisplayList {
public:
    DisplayList() = default;
    DisplayList(const DisplayList&) = delete;
    DisplayList& operator=(const DisplayList&) = delete;
    DisplayList(DisplayList&& other) noexcept;
    DisplayList& operator=(DisplayList&& other) noexcept;

    void fill_rect(const Rect& r, const Paint& p, PixelAlign align = PixelAlign::none);
    void fill_rect(const Rect& r, Color c, PixelAlign align = PixelAlign::none) { fill_rect(r, Paint::solid(c), align); }
    void fill_round_rect(const Rect& r, const CornerRadii& radii, const Paint& p);
    void stroke_round_rect(const Rect& r, const CornerRadii& radii, float width, const Paint& p, PixelAlign align = PixelAlign::none);
    void box_shadow(const Rect& r, const CornerRadii& radii, Point offset, float blur, float spread, Color c, bool inset = false);
    void fill_path(const Path& path, FillRule rule, const Paint& p);
    void stroke_path(const Path& path, const StrokeStyle& style, const Paint& p);
    // Allocates only from this list's reusable arena; writer is called once.
    // A RecordedPath can be painted repeatedly without copying its geometry.
    // It expires on clear, move or destruction and cannot be used in another
    // list. Invalid/stale recordings return false without appending commands.
    [[nodiscard]] std::expected<RecordedPath, PathRecordError> record_path(
        std::size_t verbs, std::size_t points, mlibs::memory::FunctionRef<void(MutablePathView)> writer);
    [[nodiscard]] bool fill_path(const RecordedPath& path, FillRule rule, const Paint& p);
    [[nodiscard]] bool stroke_path(const RecordedPath& path, const StrokeStyle& style, const Paint& p);
    // Native writer is called once into this list's reusable arena. Leaf
    // payloads (stops/materials) are owned before returning the Paint.
    [[nodiscard]] std::expected<Paint, PaintMixError> record_paint_mix(
        std::size_t terms, mlibs::memory::FunctionRef<void(std::span<WeightedPaint>)> writer, float opacity = 1);
    void draw_image(ImageRef image, const Rect& source, const Rect& dest, Sampling s = Sampling::linear, float opacity = 1);
    // A textured mesh (2D skinning: a picture bent by bones): triangles of
    // `indices` over `positions` (where each vertex is drawn) and `uvs` (where
    // it is in the image, pixels). Each triangle is the image mapped onto it —
    // its own affine — grown by `seam` pixels about its middle, so neighbours
    // overlap and no crack shows between them. Recorded as fills, so every
    // renderer draws it as it draws any image-painted path.
    //
    // With a material, each triangle is lit (Material): the normal map
    // sampled with the colour's uvs, turned by the triangle's own affine.
    void draw_mesh(ImageRef image, std::span<const Point> positions, std::span<const Point> uvs, std::span<const std::uint16_t> indices,
                   Sampling s = Sampling::linear, float opacity = 1, float seam = 0.5f, const Material* material = nullptr);
    // The same mesh with the picture as a mask: its alpha in `color` (lit too,
    // with a material).
    void draw_mesh_mask(ImageRef image, std::span<const Point> positions, std::span<const Point> uvs, std::span<const std::uint16_t> indices,
                        Color color, Sampling s = Sampling::linear, float seam = 0.5f, const Material* material = nullptr);
    void draw_glyphs(FontRef font, float size, Point origin, std::span<const Glyph> glyphs, const Paint& p,
                     std::span<const GlyphStyle> styles = {});
    // The same, the `count` glyphs written in place by `fill` (given them
    // default-constructed, in the list's arena): a producer with a glyph type
    // of its own (a text library's) converts them without a buffer of its own.
    template <class Fill>
        requires std::invocable<Fill&, std::span<Glyph>>
    void draw_glyphs(FontRef font, float size, Point origin, std::size_t count, Fill&& fill, const Paint& p) {
        std::span<Glyph> glyphs = glyph_storage(count);
        fill(glyphs);
        add_glyphs(font, size, origin, glyphs, p);
    }
    // Gives the DrawGlyphs command at `index` per-glyph styles (one per glyph),
    // or removes them (empty): how the runtime animates any node's text after
    // the node painted it (D-68).
    void style_glyphs(std::size_t index, std::span<const GlyphStyle> styles);
    // Moves the FillRect or FillRoundRect at `index` by `offset` and fades its
    // solid paint by `opacity`: a text's decoration (an underline, an inline
    // code's background) following its glyphs' motion (D-68).
    void move_fill(std::size_t index, Point offset, float opacity);
    void push_clip(const Rect& r, const CornerRadii& radii = {});
    void push_clip(const Path& path, FillRule rule = FillRule::nonzero);
    void pop_clip();
    void push_transform(const Affine& m);
    void pop_transform();
    void push_layer(float opacity, BlendMode blend = BlendMode::normal, EffectRef effect = {},
                    std::span<const float> params = {}, Rect bounds = {}, std::span<const EffectShape> shapes = {},
                    LayerBoundsMode bounds_mode = LayerBoundsMode::declared);
    void pop_layer();
    // A track matte (PushMatte): push_matte(mode), the matte's drawing, matte_content(), the content's, pop_matte().
    void push_matte(MatteMode mode = MatteMode::alpha);
    void matte_content();
    void pop_matte();
    // `sampling`: nearest for a texture of pixels meant to stay pixels (a cellular field, D-132).
    void external_texture(std::uint64_t texture, const Rect& dest, float opacity = 1, Sampling sampling = Sampling::linear);
    void begin_node(std::uint32_t node);
    void end_node();
    void node_frame(std::uint32_t node, Rect rect, float opacity = 1, Rect placement = {}, Size constraint = {}, Affine visual = {},
                    std::optional<Point> sampled_placement_origin = {});
    void reference_box(std::uint32_t owner, std::string_view key, Rect allocation);
    void begin_part(const PartFrame& frame);
    // Copies both bases directly into the reusable arena. There is no
    // per-frame heap vector; extraction coalesces repeated reference keys.
    void begin_part(const PartFrame& from, const PartFrame& to, double progress);
    void end_part();

    // Appends another list's commands (copying their payloads into this arena).
    void append(const DisplayList& other);
    // The same, the commands marked as a run that is `id`'s content at `revision`: what a renderer may
    // keep of them from frame to frame while both stay the same (D-188: a device renderer keeps the run's
    // glyphs on the device, and a frame sends where the run lies). One that keeps nothing draws them as any.
    void append(const DisplayList& other, std::uint64_t id, std::uint64_t revision);
    struct KeptRun {
        std::size_t   first = 0, count = 0;  // the commands
        std::uint64_t id = 0, revision = 0;
    };
    [[nodiscard]] std::span<const KeptRun> kept_runs() const noexcept { return kept_runs_; }
    // One command of another list, with its payload copied into this one.
    void append_command(const Command& c) { commands_.push_back(own(c)); }

    [[nodiscard]] std::span<const Command> commands() const noexcept { return commands_; }
    [[nodiscard]] std::size_t size() const noexcept { return commands_.size(); }
    [[nodiscard]] bool empty() const noexcept { return commands_.empty(); }
    // Pushes and pops are balanced (a matte's MatteContent between its push and pop, at most once; mattes at most 64 deep).
    [[nodiscard]] bool balanced() const noexcept;
    // A hash of the content (not of addresses): equal lists hash equal.
    [[nodiscard]] std::uint64_t hash() const noexcept;

    void clear() noexcept;
    // Room for `commands` commands: a list rebuilt every frame (clear, then
    // draw) whose frames vary in size allocates nothing below it.
    void reserve(std::size_t commands) { commands_.reserve(commands); }

    // Recolours the commands [from, to): `f` maps each solid (and image
    // mask) paint's colour and each shadow's (a picture drawn, then turned
    // grey, tinted, faded — whoever drew it). Gradients and images keep theirs.
    template <class F>
    void recolor(std::size_t from, std::size_t to, F&& f) {
        for (std::size_t i = from; i < std::min(to, commands_.size()); ++i)
            std::visit(
                [&](auto& c) {
                    if constexpr (requires { c.paint; }) {
                        if (c.paint.kind == Paint::Kind::solid || c.paint.kind == Paint::Kind::image_mask) c.paint.color = f(c.paint.color);
                    } else if constexpr (requires { c.color; }) {
                        c.color = f(c.color);
                    }
                },
                commands_[i]);
    }

    // Gives every rounded shape of the commands [from, to) — rounded fills,
    // rounded strokes, shadows, rounded clips — `smoothing` where it has none
    // of its own: a theme's corners over whatever a component drew.
    void smooth_corners(std::size_t from, std::size_t to, float smoothing);

private:
    Path mesh_scratch_;  // draw_mesh's triangle, reused
    // The material copied last into the arena: the triangles of a mesh (and a
    // run of commands appended) share one copy.
    struct LastMaterial {
        const Material* at = nullptr;
        LastMaterial() = default;
        LastMaterial(LastMaterial&& o) noexcept : at(std::exchange(o.at, nullptr)) {}
        LastMaterial& operator=(LastMaterial&& o) noexcept {
            at = std::exchange(o.at, nullptr);
            return *this;
        }
    } material_;
    const Material* own(const Material* m);
    const PartFrame* own(const PartFrame& part);
    void mesh(const Paint& base, std::span<const Point> positions, std::span<const Point> uvs, std::span<const std::uint16_t> indices, float seam);
    Paint own(const Paint& p);
    PathView own(const Path& p);
    StrokeStyle own(const StrokeStyle& s);
    Command own(const Command& c);
    std::span<Glyph> glyph_storage(std::size_t count);
    void add_glyphs(FontRef font, float size, Point origin, std::span<const Glyph> placed, const Paint& p);

    std::vector<Command> commands_;
    std::vector<KeptRun> kept_runs_;  // in the commands' order
    mlibs::memory::Arena                arena_{16 * 1024};
    std::uint64_t        path_generation_ = 1;
};

}  // namespace mrender
