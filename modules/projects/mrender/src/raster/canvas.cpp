module mrender.raster.api;

import std;
import mlibs.geom;

namespace mrender::raster {

namespace {

PixelRect intersect(PixelRect a, PixelRect b) {
    std::int32_t l = std::max(a.x, b.x), t = std::max(a.y, b.y);
    std::int32_t r = std::min(a.x + a.width, b.x + b.width), bb = std::min(a.y + a.height, b.y + b.height);
    if (r <= l || bb <= t) return {l, t, 0, 0};
    return {l, t, r - l, bb - t};
}

// Exact analytic coverage of an axis-aligned rectangle (the fast path of UI
// backgrounds): per-column × per-row coverage of the fractional edges;
// `cols` holds each column's (the caller's, kept).
void rect_coverage(const Rect& r, PixelRect clip, Coverage& out, std::vector<std::uint32_t>& cols) {
    out.values.clear();
    out.bounds = {};
    auto sub = [](float v) { return static_cast<std::int64_t>(std::floor(static_cast<double>(v) * 256.0 + 0.5)); };
    std::int64_t l = sub(r.x), t = sub(r.y), rr = sub(r.right()), b = sub(r.bottom());
    if (rr <= l || b <= t) return;
    std::int32_t x0 = static_cast<std::int32_t>(l >> 8), y0 = static_cast<std::int32_t>(t >> 8);
    std::int32_t x1 = static_cast<std::int32_t>((rr + 255) >> 8), y1 = static_cast<std::int32_t>((b + 255) >> 8);
    PixelRect box = intersect({x0, y0, x1 - x0, y1 - y0}, clip);
    if (box.empty()) return;
    auto span = [](std::int64_t lo, std::int64_t hi, std::int32_t px) {
        std::int64_t a = std::max<std::int64_t>(lo, static_cast<std::int64_t>(px) * 256);
        std::int64_t c = std::min<std::int64_t>(hi, static_cast<std::int64_t>(px + 1) * 256);
        return static_cast<std::uint32_t>(std::max<std::int64_t>(0, c - a));  // 0..256
    };
    out.bounds = box;
    out.values.resize(static_cast<std::size_t>(box.width) * box.height);
    cols.resize(static_cast<std::size_t>(box.width));
    // Through plain pointers: a byte written below may alias anything, and would make the vectors
    // be read again every pixel.
    std::uint32_t* const columns = cols.data();
    std::uint8_t* const values = out.values.data();
    for (std::int32_t x = 0; x < box.width; ++x)
        columns[x] = span(l, rr, box.x + x);
    // Separable: a row whose coverage is the one above's is that row's bytes (every row between the
    // top and the bottom edge's), copied instead of computed again.
    std::uint32_t above = 257;  // no row has it (0..256)
    for (std::int32_t y = 0; y < box.height; ++y) {
        std::uint32_t row = span(t, b, box.y + y);
        std::uint8_t* dst = values + static_cast<std::size_t>(y) * box.width;
        if (row == above) {
            std::memcpy(dst, dst - box.width, static_cast<std::size_t>(box.width));
            continue;
        }
        above = row;
        for (std::int32_t x = 0; x < box.width; ++x) {
            std::uint32_t c = (columns[x] * row + 128) >> 8;  // 0..256
            dst[x] = static_cast<std::uint8_t>(c > 255 ? 255 : c);
        }
    }
}

std::uint8_t to8(float v) { return static_cast<std::uint8_t>(static_cast<int>(std::clamp(v, 0.0f, 1.0f) * 255.0f + 0.5f)); }

// W3C Compositing and Blending §10: separable blend functions on
// unpremultiplied colour channels.
float blend_channel(Blend mode, float cb, float cs) {
    switch (mode) {
        case Blend::multiply: return cb * cs;
        case Blend::screen: return cb + cs - cb * cs;
        case Blend::overlay: return blend_channel(Blend::hard_light, cs, cb);
        case Blend::darken: return std::min(cb, cs);
        case Blend::lighten: return std::max(cb, cs);
        case Blend::color_dodge:
            if (cb == 0) return 0;
            if (cs == 1) return 1;
            return std::min(1.0f, cb / (1 - cs));
        case Blend::color_burn:
            if (cb == 1) return 1;
            if (cs == 0) return 0;
            return 1 - std::min(1.0f, (1 - cb) / cs);
        case Blend::hard_light:
            return cs <= 0.5f ? cb * 2 * cs : blend_channel(Blend::screen, cb, 2 * cs - 1);
        case Blend::soft_light: {
            if (cs <= 0.5f) return cb - (1 - 2 * cs) * cb * (1 - cb);
            float d = cb <= 0.25f ? ((16 * cb - 12) * cb + 4) * cb : std::sqrt(cb);
            return cb + (2 * cs - 1) * (d - cb);
        }
        case Blend::difference: return std::abs(cb - cs);
        case Blend::exclusion: return cb + cs - 2 * cb * cs;
        default: return cs;
    }
}

Rgba8 composite_pixel(Rgba8 d, Rgba8 s, Blend mode) {
    switch (mode) {
        case Blend::normal: {
            std::uint32_t inv = 255u - s.a;
            return {static_cast<std::uint8_t>(s.r + mul255(d.r, inv)), static_cast<std::uint8_t>(s.g + mul255(d.g, inv)),
                    static_cast<std::uint8_t>(s.b + mul255(d.b, inv)), static_cast<std::uint8_t>(s.a + mul255(d.a, inv))};
        }
        case Blend::plus:
            return {static_cast<std::uint8_t>(std::min(255, d.r + s.r)), static_cast<std::uint8_t>(std::min(255, d.g + s.g)),
                    static_cast<std::uint8_t>(std::min(255, d.b + s.b)), static_cast<std::uint8_t>(std::min(255, d.a + s.a))};
        case Blend::erase: {
            std::uint32_t inv = 255u - s.a;  // destination-out
            return {static_cast<std::uint8_t>(mul255(d.r, inv)), static_cast<std::uint8_t>(mul255(d.g, inv)),
                    static_cast<std::uint8_t>(mul255(d.b, inv)), static_cast<std::uint8_t>(mul255(d.a, inv))};
        }
        default: {
            if (s.a == 0) return d;
            float sa = s.a / 255.0f, da = d.a / 255.0f;
            auto channel = [&](std::uint8_t sc, std::uint8_t dc) {
                float cs = sc / 255.0f / sa;
                float cb = da > 0 ? dc / 255.0f / da : 0.0f;
                float b = blend_channel(mode, std::clamp(cb, 0.0f, 1.0f), std::clamp(cs, 0.0f, 1.0f));
                // co = cs·αs·(1 − αb) + cb·αb·(1 − αs) + αs·αb·B(cb, cs), premultiplied
                return to8((sc / 255.0f) * (1 - da) + (dc / 255.0f) * (1 - sa) + sa * da * b);
            };
            return {channel(s.r, d.r), channel(s.g, d.g), channel(s.b, d.b), to8(sa + da - sa * da)};
        }
    }
}

}  // namespace

// A shape for clips and shadows.
void rounded_rect_path(PathBuilder& pb, const Rect& r, const CornerRadii& radii) { mlibs::geom::rounded_rect(pb, r, radii); }


Canvas::Canvas(Surface& target) : base_(&target) {
    clips_.push_back({{0, 0, target.width(), target.height()}, nullptr});
}

void Canvas::reset(Surface& target) {
    base_ = &target;
    clips_.clear();
    clips_.push_back({{0, 0, target.width(), target.height()}, nullptr});
    while (!layers_.empty()) {
        Layer& layer = layers_.back();
        layer_pool_.push_back(std::move(layer.surface));
        if (layer.matte) layer_pool_.push_back(std::move(layer.matte));
        if (layer.ids.capacity()) id_pool_.push_back(std::move(layer.ids));
        layers_.pop_back();
    }
    mattes_ = 0;
    object_id_ = 0;
    ids_ = {};  // enable_object_ids or use_object_ids again for this frame
}

void Canvas::restrict_rows(std::int32_t top, std::int32_t bottom) {
    clips_.front().scissor = intersect({0, 0, base_->width(), base_->height()}, {0, top, base_->width(), bottom - top});
}

void Canvas::enable_object_ids() {
    const std::size_t n = static_cast<std::size_t>(base_->width()) * static_cast<std::size_t>(base_->height());
    if (own_ids_.size() != n) own_ids_.assign(n, 0);
    ids_ = own_ids_;
}

void Canvas::use_object_ids(std::span<std::uint32_t> ids) noexcept {
    const std::size_t n = static_cast<std::size_t>(base_->width()) * static_cast<std::size_t>(base_->height());
    ids_ = ids.size() == n ? ids : std::span<std::uint32_t>{};
}

void Canvas::clear_object_ids(std::int32_t top, std::int32_t bottom) noexcept {
    if (ids_.empty()) return;
    top = std::clamp(top, 0, base_->height());
    bottom = std::clamp(bottom, top, base_->height());
    std::fill(ids_.begin() + static_cast<std::ptrdiff_t>(top) * base_->width(), ids_.begin() + static_cast<std::ptrdiff_t>(bottom) * base_->width(), 0u);
}

std::shared_ptr<Mask> Canvas::take_mask() {
    // A mask nobody else holds (no clip on the stack refers to it) is free.
    for (auto& m : mask_pool_)
        if (m.use_count() == 1) {
            if (m->width() != base_->width() || m->height() != base_->height()) m->resize(base_->width(), base_->height(), 0);
            return m;
        }
    mask_pool_.push_back(std::make_shared<Mask>(base_->width(), base_->height(), 0));
    return mask_pool_.back();
}

namespace {

// A premultiplied colour scaled by coverage k (0…255), exactly as composite does it.
[[gnu::always_inline]] inline Rgba8 scaled(Rgba8 s, std::uint32_t k) noexcept {
    if (k == 255) return s;
    return {static_cast<std::uint8_t>(mul255(s.r, k)), static_cast<std::uint8_t>(mul255(s.g, k)),
            static_cast<std::uint8_t>(mul255(s.b, k)), static_cast<std::uint8_t>(mul255(s.a, k))};
}

// Source-over of s onto d; an opaque source replaces (s + d·0 = s exactly).
[[gnu::always_inline]] inline Rgba8 over(Rgba8 d, Rgba8 s) noexcept { return over_scalar(d, s); }

}  // namespace

template<class Shading>
void Canvas::composite(const Coverage& cov, const Shading& shader, int dx, int dy) {
    const Clip& c = clip();
    PixelRect placed{cov.bounds.x + dx, cov.bounds.y + dy, cov.bounds.width, cov.bounds.height};
    PixelRect box = intersect(placed, c.scissor);
    if (box.empty()) return;
    Surface& dst = target();
    if (shader.solid()) {
        // One colour: no shading per row, and a covered opaque pixel is a store.
        const Rgba8 sc = shader.solid_color();
        if (sc == Rgba8{}) return;  // transparent black draws nothing
        // A row at a time on :blend's widest path (a pixel of no coverage, or whose scaled colour is nothing, is
        // kept as it is: over of nothing). A pixel at least half covered is the node's (its scaled colour is never
        // nothing then: one colour's channel of 1 at half coverage still rounds to 1).
        const bool ids = writes_ids();
        if (c.mask) coverage_row_.resize(static_cast<std::size_t>(box.width));
        for (std::int32_t y = box.y; y < box.y + box.height; ++y) {
            const std::uint8_t* k = cov.values.data() + static_cast<std::size_t>(y - placed.y) * placed.width + (box.x - placed.x);
            if (c.mask) {
                const std::uint8_t* mk = c.mask->row(y) + box.x;
                for (std::int32_t i = 0; i < box.width; ++i) coverage_row_[static_cast<std::size_t>(i)] = static_cast<std::uint8_t>(mul255(k[i], mk[i]));
                k = coverage_row_.data();
            }
            over_coverage(dst.row(y) + box.x, box.width, sc, k);
            if (ids) {
                std::uint32_t* id = ids_.data() + static_cast<std::size_t>(y) * base_->width() + box.x;
                for (std::int32_t i = 0; i < box.width; ++i)
                    if (k[i] >= 128) id[i] = object_id_;
            }
        }
        return;
    }
    row_.resize(static_cast<std::size_t>(box.width));
    const bool ids = writes_ids();  // a node drawn into a layer still owns its pixels
    for (std::int32_t y = box.y; y < box.y + box.height; ++y) {
        const std::uint8_t* cv = cov.values.data() + static_cast<std::size_t>(y - placed.y) * placed.width + (box.x - placed.x);
        const std::uint8_t* mk = c.mask ? c.mask->row(y) + box.x : nullptr;
        shader.shade(box.x, y, box.width, row_.data());
        Rgba8* out = dst.row(y) + box.x;
        const Rgba8* in = row_.data();
        std::uint32_t* id = ids ? ids_.data() + static_cast<std::size_t>(y) * base_->width() + box.x : nullptr;
        if (!mk) {
            // No mask: the coverage alone (255 inside a rectangle: the shaded colour itself).
            for (std::int32_t i = 0; i < box.width; ++i) {
                const std::uint32_t k = cv[i];
                if (k == 0) continue;
                const Rgba8 s = scaled(in[i], k);
                if (s == Rgba8{}) continue;
                out[i] = over(out[i], s);
                if (id && k >= 128) id[i] = object_id_;
            }
            continue;
        }
        for (std::int32_t i = 0; i < box.width; ++i) {
            const std::uint32_t k = mul255(cv[i], mk[i]);
            if (k == 0) continue;
            const Rgba8 s = scaled(in[i], k);
            if (s == Rgba8{}) continue;
            out[i] = over(out[i], s);
            if (id && k >= 128) id[i] = object_id_;
        }
    }
}

template<class Shading>
void Canvas::composite(const Spans& spans, const Shading& shader) {
    // The dense composite's arithmetic, a run at a time: one coverage value
    // per run, so one scaled colour per run for a solid paint.
    const Clip& c = clip();
    const PixelRect box = c.scissor;
    if (box.empty() || spans.empty()) return;
    Surface& dst = target();
    const bool ids = writes_ids();
    const bool solid = shader.solid();
    const Rgba8 sc = shader.solid_color();
    if (solid && sc == Rgba8{}) return;
    for (const Span& run : spans.runs) {
        if (run.y < box.y || run.y >= box.y + box.height) continue;
        const std::int32_t x0 = std::max(run.x, box.x), x1 = std::min(run.x + run.length, box.x + box.width);
        if (x1 <= x0) continue;
        const std::int32_t n = x1 - x0;
        Rgba8* out = dst.row(run.y) + x0;
        std::uint32_t* id = ids ? ids_.data() + static_cast<std::size_t>(run.y) * base_->width() + x0 : nullptr;
        if (!solid) {
            row_.resize(static_cast<std::size_t>(n));
            shader.shade(x0, run.y, n, row_.data());
        }
        if (c.mask) {
            const std::uint8_t* mk = c.mask->row(run.y) + x0;
            for (std::int32_t i = 0; i < n; ++i) {
                const std::uint32_t k = mul255(run.value, mk[i]);
                if (k == 0) continue;
                const Rgba8 s = scaled(solid ? sc : row_[static_cast<std::size_t>(i)], k);
                if (s == Rgba8{}) continue;
                out[i] = over(out[i], s);
                if (id && k >= 128) id[i] = object_id_;
            }
            continue;
        }
        const std::uint32_t k = run.value;
        if (solid) {
            const Rgba8 s = scaled(sc, k);
            if (s == Rgba8{}) continue;
            if (s.a == 255) std::fill_n(out, n, s);
            else
                for (std::int32_t i = 0; i < n; ++i) out[i] = over(out[i], s);
        } else {
            for (std::int32_t i = 0; i < n; ++i) {
                const Rgba8 s = scaled(row_[static_cast<std::size_t>(i)], k);
                if (s == Rgba8{}) continue;
                out[i] = over(out[i], s);
                if (id && k >= 128) id[i] = object_id_;
            }
            continue;
        }
        if (id && k >= 128) std::fill_n(id, n, object_id_);
    }
}

void Canvas::composite(const Coverage& coverage, const Paint& paint, int dx, int dy) {
    if (paint.kind == Paint::Kind::solid) { composite(coverage, SolidShading(paint), dx, dy); return; }
    if (paint.kind != Paint::Kind::mix) { composite(coverage, Shader(paint), dx, dy); return; }
    if (!mix_shader_) mix_shader_ = std::make_unique<MixShader>();
    if (mix_shader_->reset(paint)) composite(coverage, *mix_shader_, dx, dy);
}
void Canvas::composite(const Spans& spans, const Paint& paint) {
    if (paint.kind == Paint::Kind::solid) { composite(spans, SolidShading(paint)); return; }
    if (paint.kind != Paint::Kind::mix) { composite(spans, Shader(paint)); return; }
    if (!mix_shader_) mix_shader_ = std::make_unique<MixShader>();
    if (mix_shader_->reset(paint)) composite(spans, *mix_shader_);
}

template<class Shading>
void Canvas::composite_runs(FillRule rule, const Shading& shader) {
    // composite(Spans)'s arithmetic, a run as the rasteriser gives it: nothing
    // kept between the sweep and the pixels.
    const Clip& c = clip();
    const PixelRect box = c.scissor;
    if (box.empty()) return;
    Surface& dst = target();
    const bool ids = writes_ids();
    const bool solid = shader.solid();
    const Rgba8 sc = shader.solid_color();
    if (solid && sc == Rgba8{}) return;
    if (solid && !c.mask) {
        // One colour, no mask: a shape's inside as runs, its edges a stretch at a time (:blend's widest path).
        rasterizer_.rasterize_rows(polygons_, rule, box, [&](std::int32_t y, std::int32_t x, std::int32_t length, std::uint8_t value, const std::uint8_t* values) {
            if (y < box.y || y >= box.y + box.height) return;
            const std::int32_t x0 = std::max(x, box.x), x1 = std::min(x + length, box.x + box.width);
            if (x1 <= x0) return;
            const std::int32_t n = x1 - x0;
            Rgba8* out = dst.row(y) + x0;
            std::uint32_t* id = ids ? ids_.data() + static_cast<std::size_t>(y) * base_->width() + x0 : nullptr;
            if (!values) {
                const Rgba8 s = scaled(sc, value);
                if (s == Rgba8{}) return;
                over_run(out, n, s);
                if (id && value >= 128) std::fill_n(id, n, object_id_);
                return;
            }
            const std::uint8_t* coverage = values + (x0 - x);
            static_assert(Rasterizer::piece_slack >= coverage_slack, "a piece's coverage is read whole past its last");
            over_coverage_padded(out, n, sc, coverage);
            if (id)
                for (std::int32_t i = 0; i < n; ++i)
                    if (coverage[i] >= 128) id[i] = object_id_;
        });
        return;
    }
    rasterizer_.rasterize_runs(polygons_, rule, box, [&](std::int32_t y, std::int32_t x, std::int32_t length, std::uint8_t value) {
        if (y < box.y || y >= box.y + box.height) return;
        const std::int32_t x0 = std::max(x, box.x), x1 = std::min(x + length, box.x + box.width);
        if (x1 <= x0) return;
        const std::int32_t n = x1 - x0;
        Rgba8* out = dst.row(y) + x0;
        std::uint32_t* id = ids ? ids_.data() + static_cast<std::size_t>(y) * base_->width() + x0 : nullptr;
        if (!solid && !c.mask && value == 255 && shader.opaque()) {
            // Full coverage of an opaque shading: scaled() and over() give the shaded colour itself.
            shader.shade(x0, y, n, out);
            if (id) std::fill_n(id, n, object_id_);
            return;
        }
        if (!solid) {
            row_.resize(static_cast<std::size_t>(n));
            shader.shade(x0, y, n, row_.data());
        }
        if (c.mask) {
            const std::uint8_t* mk = c.mask->row(y) + x0;
            for (std::int32_t i = 0; i < n; ++i) {
                const std::uint32_t k = mul255(value, mk[i]);
                if (k == 0) continue;
                const Rgba8 s = scaled(solid ? sc : row_[static_cast<std::size_t>(i)], k);
                if (s == Rgba8{}) continue;
                out[i] = over(out[i], s);
                if (id && k >= 128) id[i] = object_id_;
            }
            return;
        }
        const std::uint32_t k = value;
        if (solid) {
            const Rgba8 s = scaled(sc, k);
            if (s == Rgba8{}) return;
            over_run(out, n, s);
        } else {
            for (std::int32_t i = 0; i < n; ++i) {
                const Rgba8 s = scaled(row_[static_cast<std::size_t>(i)], k);
                if (s == Rgba8{}) continue;
                out[i] = over(out[i], s);
                if (id && k >= 128) id[i] = object_id_;
            }
            return;
        }
        if (id && k >= 128) std::fill_n(id, n, object_id_);
    });
}

void Canvas::composite_runs(FillRule rule, const Paint& paint) {
    if (paint.kind == Paint::Kind::solid) { composite_runs(rule, SolidShading(paint)); return; }
    if (paint.kind != Paint::Kind::mix) { composite_runs(rule, Shader(paint)); return; }
    if (!mix_shader_) mix_shader_ = std::make_unique<MixShader>();
    if (mix_shader_->reset(paint)) composite_runs(rule, *mix_shader_);
}

void Canvas::fill_path(PathData path, FillRule rule, const Paint& paint, const Affine& m) {
    polygons_.clear();
    flatten(path, m, polygons_);
    composite_runs(rule, paint);
}

void Canvas::stroke_path(PathData path, const Stroke& stroke, const Paint& paint, const Affine& m) {
    polygons_.clear();
    stroke_outline(path, m, stroke, polygons_, stroke_);
    composite_runs(FillRule::nonzero, paint);
}

void Canvas::fill_rect(const Rect& r, const Paint& paint, const Affine& m) {
    if (m.translation_only() || (m.b == 0 && m.c == 0)) {
        if (paint.kind == Paint::Kind::mix) {
            rect_coverage(m.map(r), clip().scissor, coverage_, columns_);
            composite(coverage_, paint); return;
        }
        if (paint.kind == Paint::Kind::solid) {
            const SolidShading solid(paint);
            if (!clip().mask) {
                fill_solid_rect(m.map(r), solid.solid_color());
                return;
            }
            rect_coverage(m.map(r), clip().scissor, coverage_, columns_);
            composite(coverage_, solid);
            return;
        }
        const Shader shader(paint);
        rect_coverage(m.map(r), clip().scissor, coverage_, columns_);
        composite(coverage_, shader);
        return;
    }
    path_.clear();
    path_.rect(r);
    fill_path(path_.data(), FillRule::nonzero, paint, m);
}

// rect_coverage and composite fused for one colour and no mask: the same
// sub-pixel edges, the same coverage per pixel ((column · row + 128) >> 8),
// the same blending — without the coverage buffer; a fully covered run of an
// opaque colour is a fill.
void Canvas::fill_solid_rect(const Rect& r, Rgba8 sc) {
    if (sc == Rgba8{}) return;
    auto sub = [](float v) { return static_cast<std::int64_t>(std::floor(static_cast<double>(v) * 256.0 + 0.5)); };
    const std::int64_t l = sub(r.x), t = sub(r.y), rr = sub(r.right()), b = sub(r.bottom());
    if (rr <= l || b <= t) return;
    const auto x0 = static_cast<std::int32_t>(l >> 8), y0 = static_cast<std::int32_t>(t >> 8);
    const auto x1 = static_cast<std::int32_t>((rr + 255) >> 8), y1 = static_cast<std::int32_t>((b + 255) >> 8);
    const PixelRect box = intersect({x0, y0, x1 - x0, y1 - y0}, clip().scissor);
    if (box.empty()) return;
    auto span = [](std::int64_t lo, std::int64_t hi, std::int32_t px) {
        const std::int64_t a = std::max<std::int64_t>(lo, static_cast<std::int64_t>(px) * 256);
        const std::int64_t c = std::min<std::int64_t>(hi, static_cast<std::int64_t>(px + 1) * 256);
        return static_cast<std::uint32_t>(std::max<std::int64_t>(0, c - a));  // 0..256
    };
    // Columns fully inside: [full_l, full_r).
    const std::int32_t full_l = std::max(box.x, static_cast<std::int32_t>((l + 255) >> 8));
    const std::int32_t full_r = std::min(box.x + box.width, static_cast<std::int32_t>(rr >> 8));
    Surface& dst = target();
    const bool ids = writes_ids();
    for (std::int32_t y = box.y; y < box.y + box.height; ++y) {
        const std::uint32_t row = span(t, b, y);
        Rgba8* out = dst.row(y);
        std::uint32_t* id = ids ? ids_.data() + static_cast<std::size_t>(y) * base_->width() : nullptr;
        auto pixel = [&](std::int32_t x, std::uint32_t col) {
            std::uint32_t k = (col * row + 128) >> 8;
            if (k > 255) k = 255;
            if (k == 0) return;
            const Rgba8 s = scaled(sc, k);
            if (s == Rgba8{}) return;
            out[x] = over(out[x], s);
            if (id && k >= 128) id[x] = object_id_;
        };
        std::int32_t x = box.x;
        for (; x < std::min(full_l, box.x + box.width); ++x) pixel(x, span(l, rr, x));
        if (full_r > x) {
            // Interior columns: coverage is the row's alone.
            const std::uint32_t k = std::min<std::uint32_t>((256 * row + 128) >> 8, 255);
            if (k != 0) {
                const Rgba8 s = scaled(sc, k);
                if (!(s == Rgba8{})) {
                    if (s.a == 255) std::fill(out + x, out + full_r, s);
                    else
                        for (std::int32_t i = x; i < full_r; ++i) out[i] = over(out[i], s);
                    if (id && k >= 128) std::fill(id + x, id + full_r, object_id_);
                }
            }
            x = full_r;
        }
        for (; x < box.x + box.width; ++x) pixel(x, span(l, rr, x));
    }
}

void Canvas::fill_round_rect(const Rect& r, const CornerRadii& radii, const Paint& paint, const Affine& m) {
    if (radii.zero()) return fill_rect(r, paint, m);
    path_.clear();
    rounded_rect_path(path_, r, radii);
    fill_path(path_.data(), FillRule::nonzero, paint, m);
}

void Canvas::fill_coverage(const Coverage& coverage, const Paint& paint, int dx, int dy) {
    composite(coverage, paint, dx, dy);
}

void Canvas::draw_image(const ImageView& image, const Rect& source, const Rect& dest, Sampling sampling, float opacity,
                        const Affine& m) {
    if (source.empty() || dest.empty() || !image.pixels) return;
    Paint p;
    p.kind = Paint::Kind::image;
    p.image = image;
    p.sampling = sampling;
    p.color = Color::white();
    p.opacity = opacity;
    p.transform = m * Affine::translate(dest.x, dest.y) *
                  Affine::scale(dest.width / source.width, dest.height / source.height) *
                  Affine::translate(-source.x, -source.y);
    fill_rect(dest, p, m);
}

void blur(Coverage& c, float sigma) {
    std::vector<std::uint32_t> sums, passed;
    blur(c, sigma, sums, passed);
}

void blur(Coverage& c, float sigma, std::vector<std::uint32_t>& buf, std::vector<std::uint32_t>& tmp) {
    if (!(sigma > 0.25f) || c.empty()) return;
    // W3C Filter Effects: d = floor(σ·3·√(2π)/4 + 0.5), three box passes.
    int d = static_cast<int>(std::floor(sigma * 3.0f * 2.5066282746310002f / 4.0f + 0.5f));
    if (d < 1) return;
    int r = d / 2;
    int grow = 3 * (r + 1);
    PixelRect nb{c.bounds.x - grow, c.bounds.y - grow, c.bounds.width + 2 * grow, c.bounds.height + 2 * grow};
    buf.assign(static_cast<std::size_t>(nb.width) * nb.height, 0);
    for (std::int32_t y = 0; y < c.bounds.height; ++y)
        for (std::int32_t x = 0; x < c.bounds.width; ++x)
            buf[static_cast<std::size_t>(y + grow) * nb.width + (x + grow)] = c.values[static_cast<std::size_t>(y) * c.bounds.width + x];
    tmp.resize(buf.size());  // every value written by a pass before it is read
    auto pass = [&](bool horizontal, int lo, int hi) {
        // Box of [−lo, +hi] around each pixel; sums in integers, the mean rounded.
        int size = lo + hi + 1;
        int w = nb.width, h = nb.height;
        int lines = horizontal ? h : w, len = horizontal ? w : h;
        for (int line = 0; line < lines; ++line) {
            auto at = [&](int i) -> std::uint32_t& {
                return horizontal ? buf[static_cast<std::size_t>(line) * w + i] : buf[static_cast<std::size_t>(i) * w + line];
            };
            auto out = [&](int i) -> std::uint32_t& {
                return horizontal ? tmp[static_cast<std::size_t>(line) * w + i] : tmp[static_cast<std::size_t>(i) * w + line];
            };
            std::uint32_t sum = 0;
            for (int i = -lo; i <= hi; ++i)
                if (i >= 0 && i < len) sum += at(i);
            for (int i = 0; i < len; ++i) {
                out(i) = (sum + static_cast<std::uint32_t>(size / 2)) / static_cast<std::uint32_t>(size);
                int add = i + hi + 1, sub = i - lo;
                if (add < len) sum += at(add);
                if (sub >= 0) sum -= at(sub);
            }
        }
        buf.swap(tmp);
    };
    // An odd d: three centred boxes; an even d: two offset boxes and one of d + 1 (W3C).
    for (bool horizontal : {true, false}) {
        if (d % 2 == 1) {
            for (int i = 0; i < 3; ++i) pass(horizontal, r, r);
        } else {
            pass(horizontal, r, r - 1);
            pass(horizontal, r - 1, r);
            pass(horizontal, r, r);
        }
    }
    c.bounds = nb;
    c.values.resize(buf.size());
    // Through plain pointers (a byte written may alias anything: the vectors would be read again
    // every value).
    std::uint8_t* const values = c.values.data();
    const std::uint32_t* const sums = buf.data();
    const std::size_t count = buf.size();
    for (std::size_t i = 0; i < count; ++i)
        values[i] = static_cast<std::uint8_t>(std::min<std::uint32_t>(255, sums[i]));
}

void box_shadow_coverage(const Rect& r, const CornerRadii& radii, Point offset, float blur_radius, float spread, bool inset,
                         const Affine& m, PixelRect scissor, Coverage& out, Polygons& polygons, Rasterizer& rasterizer) {
    ShadowScratch scratch;
    box_shadow_coverage(r, radii, offset, blur_radius, spread, inset, m, scissor, out, polygons, rasterizer, scratch);
}

void box_shadow_coverage(const Rect& r, const CornerRadii& radii, Point offset, float blur_radius, float spread, bool inset,
                         const Affine& m, PixelRect scissor, Coverage& out, Polygons& polygons_, Rasterizer& rasterizer_,
                         ShadowScratch& scratch) {
    out.values.clear();
    out.bounds = {};
    float sigma = blur_radius / 2;
    PathBuilder& pb = scratch.shape;
    pb.clear();
    Coverage& shape = scratch.blurred;
    PixelRect everywhere{-(1 << 20), -(1 << 20), 1 << 21, 1 << 21};
    if (!inset) {
        Rect s{r.x + offset.x - spread, r.y + offset.y - spread, r.width + 2 * spread, r.height + 2 * spread};
        CornerRadii rr{std::max(0.0f, radii.top_left + spread), std::max(0.0f, radii.top_right + spread),
                       std::max(0.0f, radii.bottom_right + spread), std::max(0.0f, radii.bottom_left + spread)};
        rounded_rect_path(pb, s, rr);
        // Rasterise beyond the clip by the blur's reach, so the blur sees the whole edge.
        int reach = 8 + static_cast<int>(std::ceil(3 * blur_radius * m.max_scale()));
        PixelRect sc = scissor;
        PixelRect limit = intersect(everywhere, {sc.x - reach, sc.y - reach, sc.width + 2 * reach, sc.height + 2 * reach});
        polygons_.clear();
        flatten(pb.data(), m, polygons_);
        rasterizer_.rasterize(polygons_, FillRule::nonzero, limit, shape);
        blur(shape, sigma * m.max_scale(), scratch.sums, scratch.passed);
        if (shape.empty()) return;
        // The shadow shows outside the box only (CSS): shadow × (1 − box).
        PathBuilder& box = scratch.box;
        box.clear();
        rounded_rect_path(box, r, radii);
        Coverage& inside = scratch.inside;
        polygons_.clear();
        flatten(box.data(), m, polygons_);
        rasterizer_.rasterize(polygons_, FillRule::nonzero, shape.bounds, inside);
        if (!inside.empty()) {
            // The scratch's buffers through plain pointers and its bounds as values (a byte written
            // may alias them).
            const PixelRect within = inside.bounds, around = shape.bounds;
            std::uint8_t* const shaded = shape.values.data();
            const std::uint8_t* const covered = inside.values.data();
            for (std::int32_t y = within.y; y < within.y + within.height; ++y)
                for (std::int32_t x = within.x; x < within.x + within.width; ++x) {
                    std::size_t i =
                        static_cast<std::size_t>(y - around.y) * around.width + (x - around.x);
                    const std::uint8_t box_coverage =
                        covered[static_cast<std::size_t>(y - within.y) * within.width +
                                (x - within.x)];
                    shaded[i] = static_cast<std::uint8_t>(mul255(shaded[i], 255u - box_coverage));
                }
        }
        std::swap(out, shape);  // the scratch keeps out's old buffer
    } else {
        // Inset: the blurred complement of the shrunk, offset box, inside the box.
        Rect s{r.x + offset.x + spread, r.y + offset.y + spread, std::max(0.0f, r.width - 2 * spread),
               std::max(0.0f, r.height - 2 * spread)};
        CornerRadii rr{std::max(0.0f, radii.top_left - spread), std::max(0.0f, radii.top_right - spread),
                       std::max(0.0f, radii.bottom_right - spread), std::max(0.0f, radii.bottom_left - spread)};
        PathBuilder& box = scratch.box;
        box.clear();
        rounded_rect_path(box, r, radii);
        // The box's coverage, in `out`: each of its values is multiplied by the hole's below, in place.
        Coverage& outer = out;
        polygons_.clear();
        flatten(box.data(), m, polygons_);
        rasterizer_.rasterize(polygons_, FillRule::nonzero, scissor, outer);
        if (outer.empty()) return;
        PixelRect pad{outer.bounds.x - 4 - static_cast<int>(3 * blur_radius), outer.bounds.y - 4 - static_cast<int>(3 * blur_radius),
                      outer.bounds.width + 8 + static_cast<int>(6 * blur_radius), outer.bounds.height + 8 + static_cast<int>(6 * blur_radius)};
        rounded_rect_path(pb, s, rr);
        polygons_.clear();
        flatten(pb.data(), m, polygons_);
        rasterizer_.rasterize(polygons_, FillRule::nonzero, pad, shape);
        // Complement within the padded box, then blur.
        Coverage& hole = scratch.hole;
        hole.bounds = pad;
        hole.values.assign(static_cast<std::size_t>(pad.width) * pad.height, 255);
        {
            const PixelRect shrunk = shape.bounds;
            std::uint8_t* const holes = hole.values.data();
            const std::uint8_t* const shrunk_values = shape.values.data();
            for (std::int32_t y = 0; y < shrunk.height; ++y)
                for (std::int32_t x = 0; x < shrunk.width; ++x) {
                    std::size_t i = static_cast<std::size_t>(y + shrunk.y - pad.y) * pad.width +
                                    (x + shrunk.x - pad.x);
                    holes[i] = static_cast<std::uint8_t>(
                        255 - shrunk_values[static_cast<std::size_t>(y) * shrunk.width + x]);
                }
        }
        blur(hole, sigma * m.max_scale(), scratch.sums, scratch.passed);
        const PixelRect box_bounds = outer.bounds, hole_bounds = hole.bounds;
        // out's own values (`outer` is `out`): each multiplied in place.
        std::uint8_t* const box_values = outer.values.data();
        const std::uint8_t* const hole_values = hole.values.data();
        for (std::int32_t y = 0; y < box_bounds.height; ++y)
            for (std::int32_t x = 0; x < box_bounds.width; ++x) {
                int gx = x + box_bounds.x, gy = y + box_bounds.y;
                std::uint32_t h = 0;
                if (gx >= hole_bounds.x && gy >= hole_bounds.y &&
                    gx < hole_bounds.x + hole_bounds.width &&
                    gy < hole_bounds.y + hole_bounds.height)
                    h = hole_values[static_cast<std::size_t>(gy - hole_bounds.y) *
                                        hole_bounds.width +
                                    (gx - hole_bounds.x)];
                std::size_t i = static_cast<std::size_t>(y) * box_bounds.width + x;
                box_values[i] = static_cast<std::uint8_t>(mul255(box_values[i], h));
            }
    }
}


void Canvas::box_shadow(const Rect& r, const CornerRadii& radii, Point offset, float blur_radius, float spread,
                        Color color, bool inset, const Affine& m) {
    box_shadow_coverage(r, radii, offset, blur_radius, spread, inset, m, clip().scissor, shadow_, polygons_, rasterizer_, shadow_scratch_);
    if (!shadow_.empty()) composite(shadow_, SolidShading(Paint::solid(color)));
}

void Canvas::push_mask(const Coverage& coverage) {
    const Clip& below = clip();
    std::shared_ptr<Mask> mask = take_mask();  // only `box` of it is read: no need to clear the rest
    PixelRect box = intersect(coverage.bounds, below.scissor);
    for (std::int32_t y = box.y; y < box.y + box.height; ++y) {
        std::uint8_t* row = mask->row(y);
        const std::uint8_t* b = below.mask ? below.mask->row(y) : nullptr;
        for (std::int32_t x = box.x; x < box.x + box.width; ++x) {
            std::uint32_t v = coverage.at(x, y);
            row[x] = static_cast<std::uint8_t>(b ? mul255(v, b[x]) : v);
        }
    }
    clips_.push_back({box, std::move(mask)});
}

void Canvas::push_clip_rect(const Rect& r, const Affine& m) {
    Rect d = m.map(r);
    bool axis_aligned = m.b == 0 && m.c == 0;
    // A rectangle on pixel edges is a scissor; anything else becomes a mask.
    bool on_pixels = d.x == std::floor(d.x) && d.y == std::floor(d.y) && d.right() == std::floor(d.right()) &&
                     d.bottom() == std::floor(d.bottom());
    if (axis_aligned && on_pixels) {
        PixelRect s{static_cast<std::int32_t>(d.x), static_cast<std::int32_t>(d.y), static_cast<std::int32_t>(d.width),
                    static_cast<std::int32_t>(d.height)};
        clips_.push_back({intersect(clip().scissor, s), clip().mask});
        return;
    }
    if (axis_aligned) {
        rect_coverage(d, clip().scissor, scratch_, columns_);
        push_mask(scratch_);
        return;
    }
    path_.clear();
    path_.rect(r);
    push_clip_path(path_.data(), FillRule::nonzero, m);
}

void Canvas::push_clip_round_rect(const Rect& r, const CornerRadii& radii, const Affine& m) {
    if (radii.zero()) return push_clip_rect(r, m);
    path_.clear();
    rounded_rect_path(path_, r, radii);
    push_clip_path(path_.data(), FillRule::nonzero, m);
}

void Canvas::push_clip_path(PathData path, FillRule rule, const Affine& m) {
    polygons_.clear();
    flatten(path, m, polygons_);
    rasterizer_.rasterize(polygons_, rule, clip().scissor, scratch_);
    if (scratch_.empty()) {
        clips_.push_back({{0, 0, 0, 0}, nullptr});
        return;
    }
    push_mask(scratch_);
}

void Canvas::pop_clip() {
    if (clips_.size() > 1) clips_.pop_back();
}

// A layer's surface the size of the target, its clip's box cleared (only the clip's rows are drawn into and
// composited).
std::unique_ptr<Surface> Canvas::take_surface() {
    std::unique_ptr<Surface> surface;
    if (!layer_pool_.empty()) {
        surface = std::move(layer_pool_.back());
        layer_pool_.pop_back();
        if (surface->width() != base_->width() || surface->height() != base_->height()) surface->resize(base_->width(), base_->height());
    } else {
        surface = std::make_unique<Surface>(base_->width(), base_->height());
    }
    const PixelRect box = clip().scissor;
    for (std::int32_t y = box.y; y < box.y + box.height; ++y) std::fill_n(surface->row(y) + box.x, box.width, Rgba8{});
    return surface;
}

void Canvas::push_layer(float opacity, Blend blend) {
    layers_.push_back({take_surface(), std::clamp(opacity, 0.0f, 1.0f), blend, clips_.size()});
}

void Canvas::push_matte(Matte mode) {
    layers_.push_back({take_surface(), 1, Blend::normal, clips_.size(), Role::matte, mode});
    ++mattes_;
}

void Canvas::matte_content() {
    if (layers_.empty() || layers_.back().role != Role::matte) return;
    std::unique_ptr<Surface> matte = std::move(layers_.back().surface);
    const Matte mode = layers_.back().mode;
    layers_.pop_back();
    --mattes_;
    Layer content{take_surface(), 1, Blend::normal, clips_.size(), Role::content, mode, std::move(matte)};
    if (!ids_.empty()) {
        // The ids of the clip's box as they are before the content draws: what a pixel the matte hides keeps.
        if (!id_pool_.empty()) {
            content.ids = std::move(id_pool_.back());
            id_pool_.pop_back();
        }
        content.ids.resize(ids_.size());
        const PixelRect box = clip().scissor;
        const auto width = static_cast<std::size_t>(base_->width());
        for (std::int32_t y = box.y; y < box.y + box.height; ++y) {
            const std::size_t row = static_cast<std::size_t>(y) * width + static_cast<std::size_t>(box.x);
            std::copy_n(ids_.data() + row, box.width, content.ids.data() + row);
        }
    }
    layers_.push_back(std::move(content));
}

void Canvas::pop_matte() { pop_layer(); }

void Canvas::composite_matte(Layer& layer) {
    Surface& dst = target();
    const Clip& c = clip();
    const PixelRect box = c.scissor;
    const auto width = static_cast<std::size_t>(base_->width());
    const bool ids = !ids_.empty() && mattes_ == 0 && layer.ids.size() == ids_.size();
    for (std::int32_t y = box.y; y < box.y + box.height; ++y) {
        const Rgba8* src = layer.surface->row(y);
        const Rgba8* matte = layer.matte->row(y);
        Rgba8* out = dst.row(y);
        const std::uint8_t* mk = c.mask ? c.mask->row(y) : nullptr;
        const std::size_t row = static_cast<std::size_t>(y) * width;
        for (std::int32_t x = box.x; x < box.x + box.width; ++x) {
            const std::uint32_t coverage = matte_coverage(matte[x], layer.mode);
            if (ids && coverage < 128) ids_[row + static_cast<std::size_t>(x)] = layer.ids[row + static_cast<std::size_t>(x)];
            Rgba8 s = src[x];
            if (s.a == 0 && s.r == 0 && s.g == 0 && s.b == 0) continue;
            const std::uint32_t k = mul255(mk ? mk[x] : 255u, coverage);
            if (k != 255)
                s = {static_cast<std::uint8_t>(mul255(s.r, k)), static_cast<std::uint8_t>(mul255(s.g, k)),
                     static_cast<std::uint8_t>(mul255(s.b, k)), static_cast<std::uint8_t>(mul255(s.a, k))};
            out[x] = composite_pixel(out[x], s, Blend::normal);
        }
    }
}

void Canvas::pop_layer() {
    if (layers_.empty()) return;
    Layer layer = std::move(layers_.back());
    layers_.pop_back();
    struct Return {
        Canvas& canvas;
        Layer&  layer;
        ~Return() {
            canvas.layer_pool_.push_back(std::move(layer.surface));
            if (layer.matte) canvas.layer_pool_.push_back(std::move(layer.matte));
            if (layer.ids.capacity()) canvas.id_pool_.push_back(std::move(layer.ids));
        }
    } give_back{*this, layer};
    if (layer.role == Role::matte) {  // a matte with no content: nothing drawn
        --mattes_;
        return;
    }
    if (layer.role == Role::content) {
        composite_matte(layer);
        return;
    }
    Surface& dst = target();
    const Clip& c = clip();
    std::uint32_t op = static_cast<std::uint32_t>(layer.opacity * 255.0f + 0.5f);
    PixelRect box = c.scissor;
    for (std::int32_t y = box.y; y < box.y + box.height; ++y) {
        const Rgba8* src = layer.surface->row(y);
        Rgba8* out = dst.row(y);
        const std::uint8_t* mk = c.mask ? c.mask->row(y) : nullptr;
        for (std::int32_t x = box.x; x < box.x + box.width; ++x) {
            Rgba8 s = src[x];
            if (s.a == 0 && s.r == 0 && s.g == 0 && s.b == 0) continue;
            std::uint32_t k = mk ? mul255(op, mk[x]) : op;
            if (k != 255)
                s = {static_cast<std::uint8_t>(mul255(s.r, k)), static_cast<std::uint8_t>(mul255(s.g, k)),
                     static_cast<std::uint8_t>(mul255(s.b, k)), static_cast<std::uint8_t>(mul255(s.a, k))};
            out[x] = composite_pixel(out[x], s, layer.blend);
        }
    }
}

}  // namespace mrender::raster
