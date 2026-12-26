// openmui.raster:canvas — drawing onto a surface.
//
// Fills, strokes, images and shadows composite source-over in premultiplied
// sRGB-encoded 8-bit arithmetic with exact /255 rounding (spec R-1); layers
// composite with the W3C Compositing and Blending modes. Clips are a scissor
// rectangle and, for anything else, a coverage mask. An optional object-id
// buffer records which node drew each pixel — the CPU half of pixel
// provenance (devtools trace a pixel to the source that produced it).
export module mrender.raster.api:canvas;

import std;
import mlibs.geom;
import :surface;
import :rasterizer;
import :paint;
import :stroke;

export namespace mrender::raster {

using mlibs::geom::CornerRadii;

enum class Blend : std::uint8_t {
    normal, multiply, screen, overlay, darken, lighten, color_dodge, color_burn, hard_light, soft_light,
    difference, exclusion, plus, erase,
};

// A track matte's mode (mrender.display's MatteMode, in the same order): the coverage a matte pixel gives.
enum class Matte : std::uint8_t { alpha, alpha_inverted, luminance, luminance_inverted };

// The coverage (0…255) a premultiplied matte pixel gives: its alpha, or its luminance — SVG's luminanceToAlpha
// (0.2125, 0.7154, 0.0721) of the premultiplied sRGB-encoded channels, so luma × alpha, in 16-bit fixed point with the
// weights summing to 65536 (white is 255) — and 255 minus it when inverted. The GPU's matte pass is this, step for step.
[[nodiscard]] constexpr std::uint8_t matte_coverage(Rgba8 pixel, Matte mode) noexcept {
    const bool luminance = mode == Matte::luminance || mode == Matte::luminance_inverted;
    const std::uint32_t value =
        luminance ? (13926u * pixel.r + 46884u * pixel.g + 4726u * pixel.b + 32768u) >> 16 : static_cast<std::uint32_t>(pixel.a);
    const bool inverted = mode == Matte::alpha_inverted || mode == Matte::luminance_inverted;
    return static_cast<std::uint8_t>(inverted ? 255u - value : value);
}

// What a box shadow's coverage is made in — its shape and the box's, their
// coverage, the blur's sums — kept by a caller that draws shadows again (a
// Canvas has one), so a shadow drawn again allocates nothing.
struct ShadowScratch {
    PathBuilder                shape, box;
    Coverage                   blurred, inside, hole;
    std::vector<std::uint32_t> sums, passed;
};

class Canvas {
public:
    explicit Canvas(Surface& target);
    Canvas(const Canvas&) = delete;
    Canvas& operator=(const Canvas&) = delete;

    // Starts over on `target`: no clips, no layers, no row restriction. The
    // buffers (rasteriser cells, layer surfaces, clip masks) are kept, so a
    // renderer that reuses its canvas allocates nothing per frame.
    void reset(Surface& target);

    // Draws only rows [top, bottom) and leaves the others as they are. The
    // pixels in those rows are byte-for-byte what drawing the whole surface
    // gives: rows rasterise independently, and the columns are clipped as
    // they are for the whole surface. This is what damage-region rendering
    // stands on. Call before any clip or layer is pushed.
    void restrict_rows(std::int32_t top, std::int32_t bottom);

    void fill_path(PathData path, FillRule rule, const Paint& paint, const Affine& m = {});
    void stroke_path(PathData path, const Stroke& stroke, const Paint& paint, const Affine& m = {});
    void fill_rect(const Rect& r, const Paint& paint, const Affine& m = {});
    void fill_round_rect(const Rect& r, const CornerRadii& radii, const Paint& paint, const Affine& m = {});
    // Composites a coverage mask, its bounds moved by (dx, dy) device pixels
    // (glyph masks are made once and placed many times).
    void fill_coverage(const Coverage& coverage, const Paint& paint, int dx = 0, int dy = 0);
    void draw_image(const ImageView& image, const Rect& source, const Rect& dest, Sampling sampling, float opacity,
                    const Affine& m = {});
    // CSS box-shadow: blur is the blur radius (σ = blur / 2).
    void box_shadow(const Rect& r, const CornerRadii& radii, Point offset, float blur, float spread, Color color,
                    bool inset, const Affine& m = {});

    void push_clip_rect(const Rect& r, const Affine& m = {});
    void push_clip_round_rect(const Rect& r, const CornerRadii& radii, const Affine& m = {});
    void push_clip_path(PathData path, FillRule rule, const Affine& m = {});
    void pop_clip();

    // Subsequent drawing goes to a transparent layer, composited by pop_layer.
    void push_layer(float opacity, Blend blend = Blend::normal);
    void pop_layer();

    // A track matte. What follows push_matte is drawn into the matte, which composites nothing and writes no object
    // id; what follows matte_content into the content's layer (the matte set aside); pop_matte composites the content
    // source-over, each pixel scaled by matte_coverage of the matte's pixel there, and leaves a pixel's object id the
    // content's only where that coverage is at least half (where less, the id it had before the content). A matte
    // popped before its content draws nothing. matte_content on anything but a matte does nothing; pop_matte pops the
    // innermost layer, whatever it is (pop_layer's twin).
    void push_matte(Matte mode);
    void matte_content();
    void pop_matte();

    // The node id written into the object-id buffer by subsequent drawing.
    void set_object_id(std::uint32_t id) noexcept { object_id_ = id; }
    // An object-id buffer the size of the target; kept across reset() while
    // the size is the same, so a partial render updates only its rows
    // (clear_object_ids clears them first).
    void enable_object_ids();
    // Or writes them into a buffer someone else owns (width × height of the
    // target): canvases drawing disjoint rows of one surface at once share it.
    void use_object_ids(std::span<std::uint32_t> ids) noexcept;
    void clear_object_ids(std::int32_t top, std::int32_t bottom) noexcept;
    [[nodiscard]] inline std::span<const std::uint32_t> object_ids() const noexcept { return ids_; }

    [[nodiscard]] inline PixelRect bounds() const noexcept { return {0, 0, base_->width(), base_->height()}; }
    [[nodiscard]] inline std::size_t depth() const noexcept { return clips_.size() + layers_.size(); }

private:
    struct Clip {
        PixelRect             scissor;
        std::shared_ptr<Mask> mask;  // nullptr: the scissor alone
    };
    enum class Role : std::uint8_t { plain, matte, content };
    struct Layer {
        std::unique_ptr<Surface> surface;  // from layer_pool_, back to it at pop_layer
        float                    opacity;
        Blend                    blend;
        std::size_t              clip_depth;
        Role                     role = Role::plain;
        Matte                    mode = Matte::alpha;
        std::unique_ptr<Surface> matte;    // content: the matte drawn, from layer_pool_
        std::vector<std::uint32_t> ids;    // content: the object ids of the clip's box before it (from id_pool_)
    };
    std::shared_ptr<Mask> take_mask();
    std::unique_ptr<Surface> take_surface();
    [[nodiscard]] inline bool writes_ids() const noexcept { return !ids_.empty() && object_id_ && mattes_ == 0; }
    void composite_matte(Layer& layer);

    [[nodiscard]] inline Surface& target() noexcept { return layers_.empty() ? *base_ : *layers_.back().surface; }
    [[nodiscard]] inline const Clip& clip() const noexcept { return clips_.back(); }
    template<class Shading> void composite(const Coverage& coverage, const Shading& shader, int dx = 0, int dy = 0);
    template<class Shading> void composite(const Spans& spans, const Shading& shader);
    void composite(const Coverage& coverage, const Paint& paint, int dx = 0, int dy = 0);
    void composite(const Spans& spans, const Paint& paint);
    // polygons_ rasterised and composited a run at a time (fill_path, stroke_path).
    template<class Shading> void composite_runs(FillRule rule, const Shading& shader);
    void composite_runs(FillRule rule, const Paint& paint);
    void fill_solid_rect(const Rect& device, Rgba8 color);
    void push_mask(const Coverage& coverage);

    Surface*                   base_;
    std::vector<Clip>          clips_;
    std::vector<Layer>         layers_;
    std::span<std::uint32_t>   ids_;        // where object ids go (empty: nowhere)
    std::vector<std::uint32_t> own_ids_;    // enable_object_ids()'s buffer
    std::uint32_t              object_id_ = 0;
    Rasterizer                 rasterizer_;
    Polygons                   polygons_;
    Coverage                   coverage_;
    Spans                      spans_;
    std::vector<Rgba8>         row_;
    std::unique_ptr<MixShader> mix_shader_; // lazy, retained with this canvas
    std::vector<std::unique_ptr<Surface>> layer_pool_;
    std::vector<std::shared_ptr<Mask>>    mask_pool_;
    std::vector<std::vector<std::uint32_t>> id_pool_;
    int                        mattes_ = 0;  // open layers that are a matte being drawn: no object ids
    PathBuilder                path_;      // scratch for rectangles and rounded rectangles
    Coverage                   shadow_;    // scratch for box shadows
    Coverage                   scratch_;   // scratch for clips and shadows
    std::vector<std::uint32_t> columns_;   // a rectangle's coverage of each column (rect_coverage)
    std::vector<std::uint8_t>  coverage_row_;  // a row of a mask's coverage under a clip's mask
    StrokeScratch              stroke_;    // stroke_outline's
    ShadowScratch              shadow_scratch_;
};

// Blurs a coverage mask (three box passes approximating a Gaussian of
// standard deviation sigma, W3C Filter Effects §9.2), growing its bounds.
// `sums` and `passed`: the passes' storage, kept by a caller that blurs again.
void blur(Coverage& coverage, float sigma);
void blur(Coverage& coverage, float sigma, std::vector<std::uint32_t>& sums, std::vector<std::uint32_t>& passed);


// The path of a rounded rectangle (radii fitted to its size), as rounded
// fills, clips and shadows draw it.
void rounded_rect_path(PathBuilder& pb, const Rect& r, const CornerRadii& radii);

// The coverage of a CSS box shadow (σ = blur / 2): what Canvas::box_shadow
// composites, for a renderer that composites elsewhere (the GPU). The
// shadow is cut to `scissor` as a canvas's clip would; `polygons`,
// `rasterizer` and `scratch` are scratch, so a caller drawing many reuses its
// own (without `scratch`: one of its own for this call).
void box_shadow_coverage(const Rect& r, const CornerRadii& radii, Point offset, float blur, float spread, bool inset,
                         const Affine& m, PixelRect scissor, Coverage& out, Polygons& polygons, Rasterizer& rasterizer);
void box_shadow_coverage(const Rect& r, const CornerRadii& radii, Point offset, float blur, float spread, bool inset,
                         const Affine& m, PixelRect scissor, Coverage& out, Polygons& polygons, Rasterizer& rasterizer,
                         ShadowScratch& scratch);

}  // namespace mrender::raster
