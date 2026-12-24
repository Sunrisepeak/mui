module mrender.cts;

import std;
import mlibs.cts;
import mlibs.geom;
import mlibs.image;
import mlibs.rhi;
import mlibs.trace;
import mrender.graph;
import mrender.raster;
import mrender.vector;

namespace render = mrender;
namespace raster = mrender::raster;
namespace geom = mlibs::geom;
namespace rhi = mlibs::rhi;

namespace mrender::cts {
namespace {

// The device under test and where failing pictures go.
struct Bench {
    rhi::Device& device;
    Options      options;
};

// The cases were device tests; their bodies say check(…) and check_eq(…) as
// tests do. While a case runs, those record into its Check.
thread_local mlibs::cts::Check* current = nullptr;
void check(bool ok, std::string_view why = {}, std::source_location at = std::source_location::current()) {
    if (current) current->that(ok, why.empty() ? std::string_view("check failed") : why, at);
}
template <class A, class B>
void check_eq(const A& got, const B& want, std::source_location at = std::source_location::current()) {
    if (!current) return;
    if (got == want) { current->that(true, {}, at); return; }
    if constexpr (std::formattable<A, char> && std::formattable<B, char>) current->that(false, std::format("expected {}, got {}", want, got), at);
    else current->that(false, "not the expected value", at);
}
// A path's text in UTF-8, never through the code page (lint `paths`).
std::string utf8(const std::filesystem::path& p) {
    const std::u8string u = p.generic_u8string();
    return std::string(u.begin(), u.end());
}
// A failing picture's directory, made when the runner gave one.
thread_local const Bench* running = nullptr;
std::filesystem::path scratch_dir(std::string_view what) {
    if (!running || running->options.scratch.empty()) return {};
    auto dir = running->options.scratch / what;
    std::error_code ec;
    std::filesystem::create_directories(dir, ec);
    return dir;
}
// A case as the suite lists it: declared against a device when the suite is.
struct Listed {
    std::string                 id;
    mlibs::cts::Level           level = mlibs::cts::Level::exact;
    std::function<void(Bench&)> body;
};
using Cases = std::vector<Listed>;
void add_case(Cases& suite, std::string id, mlibs::cts::Level level, std::function<void(Bench&)> body) {
    suite.push_back({std::move(id), level, std::move(body)});
}

namespace graph_cases {
// Actual desktop device graph CTS; portable mock-device cases stay in render/tests.
namespace {
constexpr auto target_usage = mlibs::rhi::TextureUsage::color_target | mlibs::rhi::TextureUsage::sampled;


} // namespace
void add(Cases& suite) {
    add_case(suite, "render.graph.layers-and-culling", mlibs::cts::Level::semantic, [](Bench& bench) {  // on a device: a layer made, copied to the target; what nothing reads never runs
        rhi::Device* device = &bench.device;
        mrender::TexturePool pool(*device);
        pool.begin_frame();
        constexpr std::uint32_t W = 24, H = 16;
        auto target = device->create(mlibs::rhi::TextureDesc{mlibs::rhi::Format::rgba8_unorm, W, H, target_usage, "graph.target"});
        check(target.has_value());
        if (!target) return;
        mrender::Graph g(pool);
        const mrender::TextureNeed need{W, H, mlibs::rhi::Format::rgba8_unorm, target_usage};
        auto red = g.transient(need, "red");
        auto blue = g.transient(need, "blue");
        check(red && blue);
        g.pass({.name = "test.clear", .writes = {*target}}, [&](mlibs::rhi::CommandList& l) {
            l.begin_render({*target, mlibs::rhi::LoadOp::clear, {0, 0, 0, 1}});
            l.end_render();
        });
        g.pass({.name = "test.red", .writes = {*red}}, [&](mlibs::rhi::CommandList& l) {
            l.begin_render({*red, mlibs::rhi::LoadOp::clear, {1, 0, 0, 1}});
            l.end_render();
        });
        g.pass({.name = "test.blue", .writes = {*blue}}, [&](mlibs::rhi::CommandList& l) {
            l.begin_render({*blue, mlibs::rhi::LoadOp::clear, {0, 0, 1, 1}});
            l.end_render();
        });
        // The left half from the red layer; the blue one is read by nothing.
        g.pass({.name = "test.copy", .reads = {*red}, .writes = {*target}},
               [&](mlibs::rhi::CommandList& l) { l.copy(*red, mlibs::rhi::Region{0, 0, W / 2, H}, *target, 0, 0); });
        mlibs::rhi::CommandList list;
        auto report = g.record(list, std::span(&*target, 1));
        check(report && report->recorded == 3 && report->culled == 1);
        auto submitted = device->submit(list);
        check(submitted.has_value(), submitted ? "" : submitted.error().message);
        auto px = device->read(*target, mlibs::rhi::Region{0, 0, W, H});
        check(px.has_value());
        if (px) {
            auto at = [&](std::uint32_t x, std::uint32_t y) {
                const std::size_t i = (y * W + x) * 4;
                return std::array{std::to_integer<int>((*px)[i]), std::to_integer<int>((*px)[i + 1]), std::to_integer<int>((*px)[i + 2]),
                                  std::to_integer<int>((*px)[i + 3])};
            };
            check(at(0, 0) == std::array{255, 0, 0, 255} && at(W / 2 - 1, H - 1) == std::array{255, 0, 0, 255},
                  std::format("left {}", at(0, 0)));
            check(at(W / 2, 0) == std::array{0, 0, 0, 255} && at(W - 1, H - 1) == std::array{0, 0, 0, 255},
                  std::format("right {}: the blue layer never ran", at(W - 1, 0)));
        }
        // The next frame reuses both layers: nothing made.
        pool.begin_frame();
        mrender::Graph next(pool);
        check(next.transient(need, "red").has_value() && next.transient(need, "blue").has_value());
        check_eq(pool.made(), std::size_t{2});
        device->destroy(*target);
    });
}

}  // namespace graph_cases

namespace vector_cases {
// The GPU backend against the CPU reference, scene by scene, on the
// machine's device (lavapipe on Linux and Windows CI, Metal on macOS; with
// OMUI_REQUIRE_GPU=1 a missing device fails). The GPU works in the CPU's
// bytes — coverage as raster makes it (rectangles in 1/256 pixel, the
// rasteriser's masks), premultiplied 8-bit colours, gradient tables at the
// same index, images sampled with the same integer weights, every product a
// rounded mul255 — and leaves source-over to the blending unit, which on an
// exact unit (lavapipe) gives the CPU's bytes: those scenes allow a level, for
// units that round a last bit differently.
//
// Rounded rectangles are where the two differ, and the GPU is the exact one:
// it covers a pixel by the area of the true circle (or, rotated, by signed
// distance), while the CPU flattens arcs to chords within 1/32 pixel, which
// loses at most ⅔ · 1/32 of a pixel where an arc runs nearly along a pixel's
// side: 255 · 2/3 / 32 ≈ 5.3 levels, plus a level of rounding on each side,
// so 8; only edge pixels may differ. Rotated, the GPU's distance is exact
// along straight edges and approximate across a corner or an arc, which the
// transforms scene allows two levels more.

namespace render = mrender;
namespace raster = mrender::raster;
namespace geom = mlibs::geom;
namespace rhi = mlibs::rhi;

namespace {

constexpr std::uint32_t W = 160, H = 120;




// Glyphs without fonts: glyph n is a box (n + 2) / 10 em wide and 0.7 em
// tall, its masks made by the rasteriser at the subpixel offset asked for.
class Boxes final : public render::GlyphSource {
public:
    render::GlyphMask mask(render::FontRef, std::uint32_t glyph, float size, geom::Point fraction) override {
        const auto key = std::format("{}/{}/{}/{}", glyph, size, fraction.x, fraction.y);
        auto it = masks_.find(key);
        if (it == masks_.end()) {
            raster::PathBuilder pb;
            const float w = (static_cast<float>(glyph) + 2) / 10 * size, h = 0.7f * size;
            pb.rect({fraction.x, fraction.y - h, w, h});
            auto c = std::make_unique<raster::Coverage>();
            raster::fill_coverage(pb.data(), {}, raster::FillRule::nonzero, {-1000, -1000, 4000, 4000}, *c);
            it = masks_.emplace(key, std::move(c)).first;
        }
        return {it->second.get(), nullptr, {}};
    }
    raster::PathData outline(render::FontRef, std::uint32_t glyph) override {
        auto it = outlines_.find(glyph);
        if (it == outlines_.end()) {
            auto pb = std::make_unique<raster::PathBuilder>();
            pb->rect({0, -0.7f, (static_cast<float>(glyph) + 2) / 10, 0.7f});
            it = outlines_.emplace(glyph, std::move(pb)).first;
        }
        return it->second->data();
    }

private:
    std::map<std::string, std::unique_ptr<raster::Coverage>> masks_;
    std::map<std::uint32_t, std::unique_ptr<raster::PathBuilder>> outlines_;
};

// The boxes as a text engine keeps them: a mask for each of four subpixel phases a pixel on each axis (as
// mrender.text's glyph cache does), what it gives every fraction of a phase the same mask — and it says so.
class Phased final : public render::GlyphSource {
public:
    static constexpr int phases = 4;
    std::size_t made = 0;  // masks it rasterised
    render::GlyphMask mask(render::FontRef, std::uint32_t glyph, float size, geom::Point fraction) override {
        const int px = render::phase_of(fraction.x, phases), py = render::phase_of(fraction.y, phases);
        const auto key = std::format("{}/{}/{}/{}", glyph, size, px, py);
        auto it = masks_.find(key);
        if (it == masks_.end()) {
            ++made;
            raster::PathBuilder pb;
            const float w = (static_cast<float>(glyph) + 2) / 10 * size, h = 0.7f * size;
            const float ox = static_cast<float>(px) / phases, oy = static_cast<float>(py) / phases;
            pb.rect({ox, oy - h, w, h});
            auto c = std::make_unique<raster::Coverage>();
            raster::fill_coverage(pb.data(), {}, raster::FillRule::nonzero, {-1000, -1000, 4000, 4000}, *c);
            it = masks_.emplace(key, std::move(c)).first;
        }
        return {it->second.get(), nullptr, {}};
    }
    raster::PathData outline(render::FontRef font, std::uint32_t glyph) override { return boxes_.outline(font, glyph); }
    int mask_phases() const noexcept override { return phases; }

private:
    std::map<std::string, std::unique_ptr<raster::Coverage>> masks_;
    Boxes boxes_;
};

// Glyphs with curves and holes: a disc, a ring (its inner contour wound the
// other way), a bowl (a cubic and a quadratic), each an em tall or less.
class Rounds final : public render::GlyphSource {
public:
    render::GlyphMask mask(render::FontRef font, std::uint32_t glyph, float size, geom::Point fraction) override {
        const auto key = std::format("{}/{}/{}/{}", glyph, size, fraction.x, fraction.y);
        auto it = masks_.find(key);
        if (it == masks_.end()) {
            auto made = std::make_unique<raster::Coverage>();
            raster::fill_coverage(outline(font, glyph), geom::Affine::translate(fraction.x, fraction.y) * geom::Affine::scale(size, size),
                                  raster::FillRule::nonzero, {-1000, -1000, 4000, 4000}, *made);
            it = masks_.emplace(key, std::move(made)).first;
        }
        return {it->second.get(), nullptr, {}};
    }
    raster::PathData outline(render::FontRef, std::uint32_t glyph) override {
        auto it = outlines_.find(glyph);
        if (it == outlines_.end()) {
            auto path = std::make_unique<raster::PathBuilder>();
            // A circle as four cubics.
            auto circle = [&](geom::Point centre, float radius) {
                const float reach = radius * 0.5522848f;
                path->move_to({centre.x + radius, centre.y});
                path->cubic_to({centre.x + radius, centre.y + reach}, {centre.x + reach, centre.y + radius}, {centre.x, centre.y + radius});
                path->cubic_to({centre.x - reach, centre.y + radius}, {centre.x - radius, centre.y + reach}, {centre.x - radius, centre.y});
                path->cubic_to({centre.x - radius, centre.y - reach}, {centre.x - reach, centre.y - radius}, {centre.x, centre.y - radius});
                path->cubic_to({centre.x + reach, centre.y - radius}, {centre.x + radius, centre.y - reach}, {centre.x + radius, centre.y});
                path->close();
            };
            switch (glyph % 3) {
            case 0: circle({0.3f, -0.35f}, 0.3f); break;
            case 1:
                circle({0.35f, -0.35f}, 0.34f);
                // The hole, against the disc's direction.
                path->move_to({0.35f, -0.55f}).quad_to({0.15f, -0.55f}, {0.15f, -0.35f}).quad_to({0.15f, -0.15f}, {0.35f, -0.15f});
                path->quad_to({0.55f, -0.15f}, {0.55f, -0.35f}).quad_to({0.55f, -0.55f}, {0.35f, -0.55f}).close();
                break;
            default:
                path->move_to({0.05f, -0.7f}).line_to({0.6f, -0.7f}).cubic_to({0.7f, -0.3f}, {0.5f, 0.0f}, {0.3f, 0.0f});
                path->quad_to({0.0f, -0.1f}, {0.05f, -0.7f}).close();
                break;
            }
            it = outlines_.emplace(glyph, std::move(path)).first;
        }
        return it->second->data();
    }

private:
    std::map<std::string, std::unique_ptr<raster::Coverage>> masks_;
    std::map<std::uint32_t, std::unique_ptr<raster::PathBuilder>> outlines_;
};

struct Tolerance {
    int         max_diff;        // the largest channel difference anywhere
    std::size_t max_off_pixels;  // pixels differing by more than 1
};

struct Rig {
    rhi::Device&         d;
    render::GpuRenderer  gpu;
    render::CpuRenderer  cpu;
    rhi::Texture         target;
    render::ImageStore   images;
    Boxes                glyphs;
    render::RenderReport last{};  // the GPU's, of the last compare
    std::size_t          glyph_masks = std::numeric_limits<std::size_t>::max();  // GpuOptions::glyph_masks of the next compares
    render::GlyphSource* source = nullptr;                                       // their glyphs, when not the boxes

    // Both renders of `dl`; how they differ.
    std::string compare(const render::DisplayList& dl, std::string_view name, Tolerance t, float scale = 1) {
        const geom::Color bg = geom::Color::hex(0xf8fafc);
        raster::Surface ref(W, H);
        render::GlyphSource* from = source ? source : &glyphs;
        cpu.render(dl, ref, {&images, from}, {.scale = scale, .background = bg});
        auto report = gpu.render(dl, target, {&images, from}, {.scale = scale, .background = bg, .glyph_masks = glyph_masks});
        if (!report) return std::format("{}: the GPU render failed: {}", name, report.error().message);
        last = *report;
        auto bytes = d.read(target, {0, 0, W, H});
        if (!bytes) return std::format("{}: read back: {}", name, bytes.error().message);
        int worst = 0;
        std::size_t off = 0;
        std::uint32_t wx = 0, wy = 0;
        for (std::uint32_t y = 0; y < H; ++y)
            for (std::uint32_t x = 0; x < W; ++x) {
                const raster::Rgba8 c = ref.at(static_cast<int>(x), static_cast<int>(y));
                const auto* g = reinterpret_cast<const std::uint8_t*>(bytes->data()) + (y * W + x) * 4;
                const int diff = std::max({std::abs(c.r - g[0]), std::abs(c.g - g[1]), std::abs(c.b - g[2]), std::abs(c.a - g[3])});
                if (diff > 1) ++off;
                if (diff > worst) worst = diff, wx = x, wy = y;
            }
        if (current) current->evidence(std::string(name), std::format("max diff {}, {} pixels off by more than 1 (allowed {} and {})", worst, off, t.max_diff, t.max_off_pixels));
        if (worst <= t.max_diff && off <= t.max_off_pixels) return {};
        // Both images, to look at.
        const auto dir = scratch_dir("render-gpu");
        if (!dir.empty()) {
            mlibs::image::View cv{reinterpret_cast<const std::uint8_t*>(ref.pixels().data()), W, H, W * 4};
            mlibs::image::View gv{reinterpret_cast<const std::uint8_t*>(bytes->data()), W, H, W * 4};
            static_cast<void>(mlibs::image::save_png(dir / std::format("{}.cpu.png", name), cv));
            static_cast<void>(mlibs::image::save_png(dir / std::format("{}.gpu.png", name), gv));
        }
        const raster::Rgba8 c = ref.at(static_cast<int>(wx), static_cast<int>(wy));
        const auto* g = reinterpret_cast<const std::uint8_t*>(bytes->data()) + (wy * W + wx) * 4;
        return std::format("{}: max diff {} at ({}, {}): cpu ({}, {}, {}, {}) gpu ({}, {}, {}, {}); {} pixels off (images in {})", name, worst,
                           wx, wy, c.r, c.g, c.b, c.a, g[0], g[1], g[2], g[3], off, dir.empty() ? std::string("nowhere") : utf8(dir));
    }
};

render::Paint gradient(render::GradientKind kind, geom::Point a, geom::Point b, float radius, render::Spread spread,
                       std::span<const render::GradientStop> stops) {
    render::Paint p;
    p.kind = render::Paint::Kind::gradient;
    p.gradient.kind = kind;
    p.gradient.start = a;
    p.gradient.end = b;
    p.gradient.radius = radius;
    p.gradient.spread = spread;
    p.gradient.stops = stops;
    return p;
}

const std::array<render::GradientStop, 3> rainbow{{{0, geom::Color::hex(0xef4444)}, {0.5f, geom::Color::hex(0x22c55e)}, {1, geom::Color{0.2f, 0.3f, 0.9f, 0.6f}}}};
// Three stops at 0: a padded gradient lays the first before its start, the ramp begins at the last (MR7).
const std::array<render::GradientStop, 4> tied{{{0, geom::Color::hex(0x111827)}, {0, geom::Color::hex(0xdc2626)}, {0, geom::Color{0.5f, 0.5f, 0.5f, 0.8f}}, {1, geom::Color::hex(0xf8fafc)}}};

// Liquid glass (D-64) over a busy backdrop — stripes, a gradient, a ring —
// with a mark on the glass as its content; one shape, or a group's.
void glass_scene(render::DisplayList& dl, std::vector<std::pair<std::string_view, float>> values, std::vector<render::EffectShape> shapes = {}) {
    dl.fill_rect({0, 0, 160, 120}, geom::Color::hex(0xf8fafc));
    for (int i = 0; i < 8; ++i)
        dl.fill_rect({static_cast<float>(i) * 20.0f + 2.5f, 0, 9, 120}, geom::Color{0.15f + 0.1f * static_cast<float>(i), 0.3f, 0.8f - 0.08f * static_cast<float>(i), 1});
    dl.fill_rect({0, 70, 160, 50}, gradient(render::GradientKind::linear, {0, 70}, {160, 120}, 0, render::Spread::pad, rainbow));
    render::Path ring;
    ring.add_circle({80, 60}, 30).add_circle({80, 60}, 22);
    dl.fill_path(ring, render::FillRule::even_odd, render::Paint::solid(geom::Color::hex(0x111827)));
    const geom::Rect layer{30.5f, 25, 100, 70};
    const auto ref = render::effects().find("liquid_glass");
    check(ref.has_value(), "liquid_glass is a built-in");
    if (!ref) return;
    if (shapes.empty()) shapes.push_back({layer, geom::CornerRadii::all(24)});
    const auto params = render::effects().params(*ref, values);
    dl.push_layer(1, render::BlendMode::normal, *ref, params, layer, shapes);
    render::Path mark;
    mark.move_to({72, 50}).line_to({92, 60}).line_to({72, 70}).close();
    dl.fill_path(mark, render::FillRule::nonzero, render::Paint::solid(geom::Color{0.05f, 0.05f, 0.1f, 0.9f}));
    dl.pop_layer();
}

// An effect layer over content both backends draw alike (a gradient
// rectangle, a path ring, a dot): what differs is the effect alone.
void effect_scene(render::DisplayList& dl, std::string_view name, std::vector<std::pair<std::string_view, float>> values,
                  render::BlendMode mode = render::BlendMode::normal, float opacity = 1) {
    const geom::Rect layer{24.5f, 18, 110, 84};
    dl.fill_rect({0, 0, 160, 120}, geom::Color::hex(0xf1f5f9));
    dl.fill_rect({0, 60, 160, 60}, geom::Color{0.2f, 0.4f, 0.9f, 0.5f});
    const auto ref = render::effects().find(name);
    check(ref.has_value(), std::format("the effect {}", name));
    if (!ref) return;
    const auto params = render::effects().params(*ref, values);
    dl.push_layer(opacity, mode, *ref, params, layer);
    render::Paint card;
    card.kind = render::Paint::Kind::gradient;
    card.gradient.start = {layer.x, layer.y};
    card.gradient.end = {layer.right(), layer.bottom()};
    static const std::array<render::GradientStop, 3> stops{
        {{0, geom::Color::hex(0x4f46e5)}, {0.5f, geom::Color::hex(0xdb2777)}, {1, geom::Color{0.96f, 0.62f, 0.04f, 0.8f}}}};
    card.gradient.stops = stops;
    dl.fill_rect(layer, card);
    render::Path ring;
    ring.add_circle({layer.x + 55, layer.y + 42}, 26).add_circle({layer.x + 55, layer.y + 42}, 18);
    dl.fill_path(ring, render::FillRule::even_odd, render::Paint::solid(geom::Color::white()));
    render::Path dot;
    dot.add_circle({layer.x + 55, layer.y + 42}, 7);
    dl.fill_path(dot, render::FillRule::nonzero, render::Paint::solid(geom::Color::hex(0x0f172a)));
    dl.pop_layer();
}

// cpu_test's lit scene: a bevelled disc's picture and normal map, six lit
// copies (upright, turned 90°, mirrored; turned 30°, a mask of ink, smooth).
void lit_meshes(render::DisplayList& dl, Rig& r, geom::Color key = {1, 1, 1, 1}) {
    const raster::Rgba8 base{210, 160, 130, 255};
    mlibs::image::Image disc;
    disc.width = disc.height = 48;
    disc.rgba.assign(48 * 48 * 4, 0);
    std::vector<raster::Rgba8> px(48 * 48);
    for (int y = 0; y < 48; ++y)
        for (int x = 0; x < 48; ++x) {
            const int dx = 2 * x + 1 - 48, dy = 2 * y + 1 - 48;
            if (dx * dx + dy * dy > 40 * 40) continue;
            px[static_cast<std::size_t>(y * 48 + x)] = base;
            std::uint8_t* p = disc.rgba.data() + (y * 48 + x) * 4;
            p[0] = base.r, p[1] = base.g, p[2] = base.b, p[3] = 255;
        }
    const render::ImageRef picture = r.images.add(48, 48, px);
    const mlibs::image::Image n = mlibs::image::normal_map(disc, {.bevel = 12, .smooth = 2});
    std::vector<raster::Rgba8> npx(48 * 48);
    std::memcpy(npx.data(), n.rgba.data(), n.rgba.size());
    // A list keeps its own copy of a material.
    render::Material material, ink, smooth;
    material = {.normal = r.images.add(48, 48, std::move(npx)), .light = {-1, -1}, .light_z = 0.8f, .shadow = geom::Color::hex(0x5b4a8a),
                .shadow_strength = 0.55f, .bands = 3, .softness = 0.06f, .rim = geom::Color{1, 0.95f, 0.85f, 1}, .rim_strength = 0.9f,
                .rim_width = 0.45f, .key = key};
    ink = material;
    ink.shadow_strength = 0;
    ink.rim = geom::Color{0.75f, 0.9f, 1, 1};
    ink.rim_strength = 1;
    smooth = material;
    smooth.bands = 0;
    const std::array<geom::Point, 4> uv{{{0, 0}, {48, 0}, {48, 48}, {0, 48}}};
    const std::array<std::uint16_t, 6> tri{0, 1, 2, 0, 2, 3};
    auto placed = [&](const geom::Affine& m) {
        std::array<geom::Point, 4> at{};
        for (std::size_t i = 0; i < 4; ++i) at[i] = m.apply(uv[i]);
        return at;
    };
    const geom::Affine centred = geom::Affine::translate(-24, -24);
    const auto mesh = [&](const geom::Affine& m, const render::Material& mat) {
        dl.draw_mesh(picture, placed(m * centred), uv, tri, render::Sampling::linear, 1, 0.5f, &mat);
    };
    mesh(geom::Affine::translate(32, 32), material);
    // Unlit draws between lit ones: the pipelines switch and switch back.
    dl.fill_rect({56, 4, 48, 8}, geom::Color{0.2f, 0.5f, 0.9f, 0.6f});
    dl.draw_mesh_mask(picture, placed(geom::Affine::translate(80, 60) * geom::Affine::scale(0.5f, 0.5f) * centred), uv, tri,
                      geom::Color{0.9f, 0.2f, 0.3f, 0.8f});
    mesh(geom::Affine::translate(80, 32) * geom::Affine::rotation(0, 1), material);
    mesh(geom::Affine::translate(128, 32) * geom::Affine::scale(-1, 1), material);
    mesh(geom::Affine::translate(32, 88) * render::rotate(0.5235988f), material);
    dl.draw_mesh_mask(picture, placed(geom::Affine::translate(80, 88) * centred), uv, tri, geom::Color{0.04f, 0.04f, 0.07f, 1},
                      render::Sampling::linear, 0.5f, &ink);
    mesh(geom::Affine::translate(128, 88), smooth);
}

using Scene = std::function<void(render::DisplayList&, Rig&)>;
struct Case {
    std::string_view name;
    Scene            build;
    Tolerance        tolerance;
};

const std::vector<Case>& cases() {
    static const std::vector<Case> all{
        {"rects",
         [](render::DisplayList& dl, Rig&) {
             dl.fill_rect({10, 10, 60, 40}, geom::Color::hex(0x6366f1));
             dl.fill_rect({30.25f, 20.5f, 70.5f, 50.75f}, geom::Color{0.9f, 0.2f, 0.3f, 0.5f});
             dl.fill_rect({0.4f, 90.6f, 159.2f, 0.8f}, geom::Color::hex(0x0f172a));
             dl.fill_rect({120.5f, 5, 30, 100}, geom::Color{0, 0.6f, 0.4f, 0.75f});
         },
         {1, 0}},
        {"gradients",
         [](render::DisplayList& dl, Rig&) {
             dl.fill_rect({0, 0, 80, 60}, gradient(render::GradientKind::linear, {0, 0}, {80, 30}, 0, render::Spread::pad, rainbow));
             dl.fill_rect({80, 0, 80, 60}, gradient(render::GradientKind::radial, {120, 30}, {120, 30}, 18, render::Spread::repeat, rainbow));
             dl.fill_rect({0, 60, 80, 60}, gradient(render::GradientKind::linear, {20, 80}, {40, 100}, 0, render::Spread::reflect, rainbow));
             dl.fill_rect({80, 60, 80, 60}, gradient(render::GradientKind::conic, {120, 90}, {}, 0.5f, render::Spread::pad, rainbow));
         },
         {1, 0}},
        // A radial gradient's focal point off its centre (MR7): inside, padded; near the edge, reflected; given outside,
        // moved just inside; and scaled by a transform.
        {"focal",
         [](render::DisplayList& dl, Rig&) {
             dl.fill_rect({0, 0, 80, 60}, gradient(render::GradientKind::radial, {40, 30}, {28, 22}, 26, render::Spread::pad, rainbow));
             dl.fill_rect({80, 0, 80, 60}, gradient(render::GradientKind::radial, {120, 30}, {134, 30}, 16, render::Spread::reflect, rainbow));
             dl.fill_rect({0, 60, 80, 60}, gradient(render::GradientKind::radial, {40, 90}, {90, 90}, 22, render::Spread::repeat, rainbow));
             dl.push_transform(geom::Affine::translate(120, 90) * geom::Affine::scale(2.5f, 2.5f));
             dl.fill_rect({-16, -12, 32, 24}, gradient(render::GradientKind::radial, {0, 0}, {-6, 4}, 12, render::Spread::pad, rainbow));
             dl.pop_transform();
         },
         {1, 0}},
        // Stops meeting at 0, padded: before the start the first, from it the ramp from the last; along a row, across
        // the rectangle's diagonal, and scaled by a transform.
        {"stops at 0",
         [](render::DisplayList& dl, Rig&) {
             dl.fill_rect({0, 0, 160, 40}, gradient(render::GradientKind::linear, {40, 0}, {140, 0}, 0, render::Spread::pad, tied));
             dl.fill_rect({0, 40, 80, 80}, gradient(render::GradientKind::linear, {30, 60}, {70, 110}, 0, render::Spread::pad, tied));
             dl.push_transform(geom::Affine::translate(120, 80) * geom::Affine::scale(2, 2));
             dl.fill_rect({-20, -20, 40, 20}, gradient(render::GradientKind::linear, {6, -4}, {-10, -18}, 0, render::Spread::pad, tied));
             dl.pop_transform();
         },
         {1, 0}},
        {"rounded",
         [](render::DisplayList& dl, Rig&) {
             dl.fill_round_rect({10, 10, 70, 50}, geom::CornerRadii::all(12), render::Paint::solid(geom::Color::hex(0x0ea5e9)));
             dl.fill_round_rect({60.5f, 40.25f, 80, 60}, {4, 20, 0, 30}, render::Paint::solid(geom::Color{0.95f, 0.6f, 0.1f, 0.7f}));
             dl.fill_round_rect({100, 8, 50, 30}, geom::CornerRadii::all(40), render::Paint::solid(geom::Color::hex(0x16a34a)));
         },
         {8, 240}},
        // A rounded rectangle's stroke: the area between its outer and inner
        // rrects (render's stroke_ring), the GPU's exact, the CPU's arcs as
        // chords — two arcs a corner, so twice the edge pixels of a fill.
        {"rounded strokes",
         [](render::DisplayList& dl, Rig&) {
             dl.stroke_round_rect({10.5f, 10.5f, 60, 40}, geom::CornerRadii::all(8), 3, render::Paint::solid(geom::Color::hex(0x7c3aed)));
             dl.stroke_round_rect({90, 10, 50, 30}, geom::CornerRadii::all(3), 10, render::Paint::solid(geom::Color{0.86f, 0.15f, 0.15f, 0.8f}));
             dl.stroke_round_rect({20.25f, 64.75f, 120, 44}, {14, 0, 22, 4}, 1.5f, render::Paint::solid(geom::Color::hex(0x0f766e)));
         },
         {8, 480}},
        // Continuous-curvature corners (smoothing): no closed-form area, so
        // both renderers cover the one shared outline (mlibs.geom::rounded_rect).
        {"smoothed corners",
         [](render::DisplayList& dl, Rig&) {
             dl.fill_round_rect({10, 10, 70, 50}, geom::CornerRadii::all(16).smoothed(0.6f), render::Paint::solid(geom::Color::hex(0x4f46e5)));
             dl.fill_round_rect({60.5f, 40.25f, 80, 60}, geom::CornerRadii{4, 20, 0, 30}.smoothed(1), render::Paint::solid(geom::Color{0.95f, 0.6f, 0.1f, 0.7f}));
             dl.stroke_round_rect({100.5f, 8.5f, 50, 30}, geom::CornerRadii::all(12).smoothed(0.6f), 3, render::Paint::solid(geom::Color::hex(0x0f766e)));
         },
         {1, 0}},
        {"strokes",
         [](render::DisplayList& dl, Rig&) {
             dl.stroke_round_rect({90, 10, 50, 40}, {}, 2, render::Paint::solid(geom::Color::hex(0xdc2626)));
             render::Path star;
             star.move_to({40, 62}).line_to({52, 110}).line_to({12, 80}).line_to({68, 80}).line_to({28, 110}).close();
             dl.fill_path(star, render::FillRule::even_odd, gradient(render::GradientKind::linear, {12, 62}, {68, 110}, 0, render::Spread::pad, rainbow));
             render::Path wave;
             wave.move_to({80, 90}).cubic_to({100, 60}, {120, 120}, {150, 80});
             const std::array<float, 2> dashes{8, 4};
             dl.stroke_path(wave, {.width = 4, .cap = render::LineCap::round, .dashes = dashes}, render::Paint::solid(geom::Color::hex(0x0891b2)));
         },
         {1, 0}},
        {"shadows",
         [](render::DisplayList& dl, Rig&) {
             dl.box_shadow({20, 20, 50, 40}, geom::CornerRadii::all(8), {0, 4}, 12, 2, {0, 0, 0, 0.35f});
             dl.fill_rect({20, 20, 50, 40}, geom::Color::white());
             dl.box_shadow({95, 25, 50, 50}, geom::CornerRadii::all(10), {3, 3}, 8, 0, {0.1f, 0.1f, 0.4f, 0.5f}, true);
         },
         {1, 0}},
        {"clips",
         [](render::DisplayList& dl, Rig&) {
             dl.push_clip({10.5f, 10.5f, 140, 100});
             dl.push_clip({20, 20, 120, 80}, geom::CornerRadii::all(24));
             dl.fill_rect({0, 0, 160, 120}, gradient(render::GradientKind::linear, {0, 0}, {160, 0}, 0, render::Spread::pad, rainbow));
             render::Path circle;
             circle.add_circle({80, 60}, 30);
             dl.push_clip(circle, render::FillRule::nonzero);
             dl.fill_rect({0, 0, 160, 120}, geom::Color{0, 0, 0, 0.5f});
             dl.pop_clip();
             dl.pop_clip();
             dl.pop_clip();
         },
         {1, 0}},
        {"transforms",
         [](render::DisplayList& dl, Rig&) {
             dl.push_transform(geom::Affine::translate(50, 60) * render::rotate(0.35f));
             dl.fill_rect({-25, -15, 50, 30}, geom::Color::hex(0x2563eb));
             render::Path tri;
             tri.move_to({-10, -30}).line_to({20, -40}).line_to({0, -20}).close();
             dl.fill_path(tri, render::FillRule::nonzero, render::Paint::solid(geom::Color::hex(0xf97316)));
             dl.pop_transform();
             dl.push_transform(geom::Affine::translate(115, 60) * render::rotate(-0.6f) * geom::Affine::scale(1.5f, 1.5f));
             dl.fill_round_rect({-15, -10, 30, 20}, geom::CornerRadii::all(6), render::Paint::solid(geom::Color::hex(0x059669)));
             dl.pop_transform();
         },
         {10, 100}},
        {"layers",
         [](render::DisplayList& dl, Rig&) {
             dl.push_layer(0.5f);
             dl.fill_rect({10, 10, 80, 60}, geom::Color::hex(0xdc2626));
             dl.fill_rect({50, 40, 80, 60}, geom::Color::hex(0x2563eb));
             dl.push_layer(0.6f);
             dl.fill_rect({30, 30, 100, 30}, geom::Color::hex(0x16a34a));
             dl.pop_layer();
             dl.pop_layer();
         },
         {1, 0}},
        {"blend modes",
         [](render::DisplayList& dl, Rig&) {
             // A backdrop with opaque, translucent and empty parts, and every
             // mode over it in a cell: whole, under a fractional rectangle
             // clip, and under a rounded (mask) clip. Colour dodge and burn
             // divide by the source, so a last bit a GPU's division rounds
             // differently can grow to two levels.
             dl.fill_rect({0, 0, 160, 80}, gradient(render::GradientKind::linear, {0, 0}, {160, 0}, 0, render::Spread::pad, rainbow));
             dl.fill_rect({0, 50, 160, 40}, geom::Color{0.95f, 0.85f, 0.2f, 0.5f});
             for (int mode = 0; mode <= static_cast<int>(render::BlendMode::erase); ++mode) {
                 const float x = static_cast<float>(mode % 5) * 32, y = static_cast<float>(mode / 5) * 40;
                 const int clip = mode % 3;
                 if (clip == 1) dl.push_clip({x + 2.5f, y + 3.25f, 26.5f, 33.5f});
                 if (clip == 2) dl.push_clip({x + 1, y + 2, 30, 36}, geom::CornerRadii::all(9));
                 dl.push_layer(mode % 2 ? 0.8f : 1.0f, static_cast<render::BlendMode>(mode));
                 dl.fill_rect({x, y, 32, 40}, gradient(render::GradientKind::linear, {x, y}, {x + 32, y + 40}, 0, render::Spread::pad, rainbow));
                 // Shapes both backends cover alike (a fractional rectangle, a path),
                 // so what differs is the blending alone.
                 dl.fill_rect({x + 4.5f, y + 6.25f, 14, 20.5f}, render::Paint::solid(geom::Color{0.1f, 0.2f, 0.8f, 0.7f}));
                 render::Path dot;
                 dot.add_circle({x + 20, y + 26}, 9);
                 dl.fill_path(dot, render::FillRule::nonzero, render::Paint::solid(geom::Color{0.9f, 0.9f, 0.95f, 0.85f}));
                 dl.pop_layer();
                 if (clip != 0) dl.pop_clip();
             }
         },
         {2, 8}},
        {"blend arithmetic",
         [](render::DisplayList& dl, Rig&) {
             // Layers whose pixels both backends make alike (pixel-aligned solid
             // rectangles), over a backdrop of the same kind with alphas from 0
             // to 1: the blend shader against composite_pixel, at
             // two opacities and under a rounded mask.
             // Channels of 0 or 1 under alphas of n/255: premultiplied, the
             // same bytes however a backend rounds.
             auto exact = [](int bits, int alpha) {
                 return geom::Color{static_cast<float>(bits & 1), static_cast<float>((bits >> 1) & 1), static_cast<float>((bits >> 2) & 1),
                                    static_cast<float>(alpha) / 255.0f};
             };
             for (int band = 0; band < 6; ++band)
                 dl.fill_rect({0, static_cast<float>(band * 20), 160, 20}, exact(band + 1, band * 51));
             for (int mode = 1; mode <= static_cast<int>(render::BlendMode::erase); ++mode) {
                 const float x = static_cast<float>((mode - 1) % 7) * 22 + 2, y = static_cast<float>((mode - 1) / 7) * 60;
                 if (mode % 4 == 0) dl.push_clip({x, y + 4, 20, 52}, geom::CornerRadii::all(8));
                 dl.push_layer(mode % 2 ? 0.6f : 1.0f, static_cast<render::BlendMode>(mode));
                 for (int k = 0; k < 4; ++k)
                     dl.fill_rect({x, y + static_cast<float>(k * 15), 20, 15},
                                  exact(7 - k - mode % 3, 64 + k * 63));
                 dl.pop_layer();
                 if (mode % 4 == 0) dl.pop_clip();
             }
         },
         {1, 0}},
        {"track mattes",
         [](render::DisplayList& dl, Rig&) {
             // Each mode in a cell over a backdrop of opaque, translucent and empty parts: a matte of a soft
             // gradient disc and a translucent bar, a content of a gradient and a dot; whole, under a fractional
             // rectangle clip, under a rounded (mask) clip, and inside a translucent layer.
             dl.fill_rect({0, 0, 160, 60}, gradient(render::GradientKind::linear, {0, 0}, {160, 0}, 0, render::Spread::pad, rainbow));
             dl.fill_rect({0, 90, 160, 30}, geom::Color{0.95f, 0.85f, 0.2f, 0.5f});
             static const std::array<render::GradientStop, 2> fade{{{0, geom::Color{1, 1, 1, 1}}, {1, geom::Color{0.2f, 0.6f, 1, 0}}}};
             for (int mode = 0; mode < 4; ++mode) {
                 const float x = static_cast<float>(mode) * 40;
                 for (int row = 0; row < 2; ++row) {
                     const float y = static_cast<float>(row) * 60;
                     const int clip = (mode + row) % 3;
                     if (clip == 1) dl.push_clip({x + 2.5f, y + 3.25f, 35.5f, 53.5f});
                     if (clip == 2) dl.push_clip({x + 1, y + 2, 38, 56}, geom::CornerRadii::all(9));
                     if (row == 1) dl.push_layer(0.7f);
                     dl.push_matte(static_cast<render::MatteMode>(mode));
                     render::Path disc;
                     disc.add_circle({x + 20, y + 24}, 16);
                     dl.fill_path(disc, render::FillRule::nonzero,
                                  gradient(render::GradientKind::radial, {x + 20, y + 24}, {x + 20, y + 24}, 16, render::Spread::pad, fade));
                     dl.fill_rect({x + 4.5f, y + 44.25f, 31, 10.5f}, geom::Color{0.9f, 0.3f, 0.6f, 0.6f});
                     dl.matte_content();
                     dl.fill_rect({x, y, 40, 60}, gradient(render::GradientKind::linear, {x, y}, {x + 40, y + 60}, 0, render::Spread::pad, rainbow));
                     render::Path dot;
                     dot.add_circle({x + 28, y + 40}, 7);
                     dl.fill_path(dot, render::FillRule::nonzero, render::Paint::solid(geom::Color{0.1f, 0.1f, 0.2f, 0.9f}));
                     dl.pop_matte();
                     if (row == 1) dl.pop_layer();
                     if (clip != 0) dl.pop_clip();
                 }
             }
         },
         {1, 0}},
        {"matte arithmetic",
         [](render::DisplayList& dl, Rig&) {
             // Mattes and contents whose pixels both backends make alike (pixel-aligned solid rectangles, channels of 0
             // or 1 under alphas of n/255): matte_coverage and the composite against the reference, every mode, the
             // matte's alpha and colour stepped, and a matte nested in another's content.
             auto exact = [](int bits, int alpha) {
                 return geom::Color{static_cast<float>(bits & 1), static_cast<float>((bits >> 1) & 1), static_cast<float>((bits >> 2) & 1),
                                    static_cast<float>(alpha) / 255.0f};
             };
             for (int band = 0; band < 6; ++band) dl.fill_rect({0, static_cast<float>(band * 20), 160, 20}, exact(band + 1, band * 51));
             for (int mode = 0; mode < 4; ++mode) {
                 const float x = static_cast<float>(mode) * 40;
                 dl.push_matte(static_cast<render::MatteMode>(mode));
                 for (int k = 0; k < 8; ++k) dl.fill_rect({x, static_cast<float>(k * 12), 32, 12}, exact(7 - k, 32 * k + 31));
                 dl.matte_content();
                 dl.fill_rect({x + 4, 0, 30, 120}, exact(mode + 2, 255 - mode * 40));
                 dl.push_matte(static_cast<render::MatteMode>(3 - mode));
                 dl.fill_rect({x + 20, 100, 20, 20}, exact(5, 200));
                 dl.matte_content();
                 dl.fill_rect({x + 16, 96, 24, 24}, exact(6, 255));
                 dl.pop_matte();
                 dl.pop_matte();
             }
         },
         {1, 0}},
        {"effect dissolve", [](render::DisplayList& dl, Rig&) { effect_scene(dl, "dissolve", {{"progress", 0.45f}, {"seed", 7}, {"grain", 3}}); }, {1, 0}},
        {"effect wipe", [](render::DisplayList& dl, Rig&) { effect_scene(dl, "wipe", {{"progress", 0.4f}, {"angle", 30}, {"softness", 0.2f}}); }, {1, 0}},
        {"effect reveal", [](render::DisplayList& dl, Rig&) { effect_scene(dl, "reveal", {{"progress", 0.6f}, {"x", 0.3f}, {"y", 0.6f}}); }, {1, 0}},
        {"effect displace", [](render::DisplayList& dl, Rig&) { effect_scene(dl, "displace", {{"amount", 6}, {"wavelength", 30}, {"phase", 0.2f}}); }, {1, 0}},
        {"effect noise", [](render::DisplayList& dl, Rig&) { effect_scene(dl, "noise", {{"amount", 0.3f}, {"seed", 3}}); }, {1, 0}},
        {"effect chromatic", [](render::DisplayList& dl, Rig&) { effect_scene(dl, "chromatic", {{"offset", 3}, {"angle", 20}}); }, {1, 0}},
        {"effect blur", [](render::DisplayList& dl, Rig&) { effect_scene(dl, "blur", {{"radius", 9}}); }, {1, 0}},
        {"effect pixelate", [](render::DisplayList& dl, Rig&) { effect_scene(dl, "pixelate", {{"size", 7}}); }, {1, 0}},
        {"effect particles", [](render::DisplayList& dl, Rig&) { effect_scene(dl, "particles", {{"progress", 0.35f}, {"seed", 5}, {"size", 4}}); }, {1, 0}},
        {"effect neon", [](render::DisplayList& dl, Rig&) { effect_scene(dl, "neon", {{"radius", 10}, {"intensity", 1.2f}, {"sweep", 0.35f}}); }, {1, 0}},
        {"effect crt", [](render::DisplayList& dl, Rig&) { effect_scene(dl, "crt", {{"curvature", 0.12f}, {"scanlines", 0.6f}, {"mask", 0.4f}}); }, {1, 0}},
        {"effect paper", [](render::DisplayList& dl, Rig&) { effect_scene(dl, "paper", {{"grain", 0.6f}, {"warmth", 0.8f}, {"grain_size", 2}}); }, {1, 0}},
        {"effect tone", [](render::DisplayList& dl, Rig&) { effect_scene(dl, "tone", {{"color_r", 0.85f}, {"color_g", 0.81f}, {"color_b", 0.74f}, {"amount", 0.8f}}); }, {1, 0}},
        {"effect wobble", [](render::DisplayList& dl, Rig&) { effect_scene(dl, "wobble", {{"amount", 3}, {"size", 14}, {"ink", 0.8f}}); }, {1, 0}},
        {"effect metaball",
         [](render::DisplayList& dl, Rig&) {
             dl.fill_rect({0, 0, 160, 120}, geom::Color::hex(0x0f172a));
             const std::vector<render::EffectShape> shapes{{{20.5f, 40, 70, 40}, geom::CornerRadii::all(20)}, {{100.5f, 44, 32, 32}, geom::CornerRadii::all(16)}};
             const auto ref = render::effects().find("metaball");
             const auto params = render::effects().params(*ref, std::vector<std::pair<std::string_view, float>>{{"smoothness", 24}});
             dl.push_layer(1, render::BlendMode::normal, *ref, params, {10.5f, 30, 140, 60}, shapes);
             for (const auto& sh : shapes) dl.fill_round_rect(sh.rect, sh.radii, render::Paint::solid(geom::Color::hex(0xe0e7ff)));
             dl.pop_layer();
         },
         // The content is two rounded rectangles: their edges as the rounded rectangles scene allows.
         {8, 240}},
        {"effect under a clip and a blend mode",
         [](render::DisplayList& dl, Rig&) {
             dl.push_clip({10, 10, 140, 100}, geom::CornerRadii::all(16));
             effect_scene(dl, "reveal", {{"progress", 0.7f}}, render::BlendMode::multiply, 0.8f);
             dl.pop_clip();
         },
         {1, 0}},
        {"liquid glass", [](render::DisplayList& dl, Rig&) { glass_scene(dl, {}); }, {2, 40}},
        {"liquid glass, frosted with dispersion",
         [](render::DisplayList& dl, Rig&) { glass_scene(dl, {{"blur", 6}, {"dispersion", 0.8f}, {"tint_a", 0.25f}, {"thickness", 18}}); },
         {2, 40}},
        {"liquid glass, a group merging",
         [](render::DisplayList& dl, Rig&) {
             glass_scene(dl, {{"smoothness", 20}, {"ior", 1.6f}},
                         {{{30.5f, 30, 52, 52}, geom::CornerRadii::all(26)}, {{90, 40, 44, 44}, geom::CornerRadii::all(22)}});
         },
         {2, 40}},
        {"images",
         [](render::DisplayList& dl, Rig& r) {
             std::vector<raster::Rgba8> px(16 * 16);
             for (int y = 0; y < 16; ++y)
                 for (int x = 0; x < 16; ++x) {
                     const auto v = static_cast<std::uint8_t>((x ^ y) * 16);
                     px[static_cast<std::size_t>(y * 16 + x)] = {v, static_cast<std::uint8_t>(255 - v), 128, 255};
                 }
             const render::ImageRef img = r.images.add(16, 16, std::move(px));
             dl.draw_image(img, {0, 0, 16, 16}, {8, 8, 64, 64}, render::Sampling::nearest, 1);
             dl.draw_image(img, {4, 4, 8, 8}, {88, 8, 64, 64}, render::Sampling::nearest, 0.6f);
             render::Paint pattern;
             pattern.kind = render::Paint::Kind::image;
             pattern.image = img;
             pattern.color = geom::Color{1, 1, 1, 0.8f};
             pattern.sampling = render::Sampling::nearest;
             pattern.image_transform = geom::Affine::scale(2, 2);
             dl.fill_rect({10, 80, 140, 32}, pattern);
         },
         {1, 0}},
        {"mesh",
         [](render::DisplayList& dl, Rig& r) {
             std::vector<raster::Rgba8> px(16 * 16);
             for (int y = 0; y < 16; ++y)
                 for (int x = 0; x < 16; ++x) px[static_cast<std::size_t>(y * 16 + x)] = {static_cast<std::uint8_t>(x * 16), static_cast<std::uint8_t>(y * 16), 200, 255};
             const render::ImageRef img = r.images.add(16, 16, std::move(px));
             // A strip bent like an arm at its elbow.
             std::array<geom::Point, 6> uv{{{0, 0}, {8, 0}, {16, 0}, {0, 16}, {8, 16}, {16, 16}}};
             std::array<geom::Point, 6> at{{{10, 20}, {60, 30}, {100, 70}, {10, 60}, {50, 70}, {80, 100}}};
             std::array<std::uint16_t, 12> tri{0, 1, 4, 0, 4, 3, 1, 2, 5, 1, 5, 4};
             dl.draw_mesh(img, at, uv, tri);
         },
         {2, 60}},
        // Weighted bones (hanim.skeleton's linear blend skinning): a strip of 7 × 10 vertices hanging from its top, the
        // lower bone turned about the elbow by 0, 0.6 and 1.2 radians, each vertex's place the mix of the two bones'
        // by its weight — many small triangles that share edges, at three poses: no crack, the CPU's bytes.
        {"weighted mesh, three poses",
         [](render::DisplayList& dl, Rig& r) {
             std::vector<raster::Rgba8> px(24 * 36);
             for (int y = 0; y < 36; ++y)
                 for (int x = 0; x < 24; ++x) px[static_cast<std::size_t>(y * 24 + x)] = {static_cast<std::uint8_t>(40 + x * 8), static_cast<std::uint8_t>(30 + y * 6), static_cast<std::uint8_t>(((x / 4 + y / 4) & 1) ? 220 : 120), 255};
             const render::ImageRef img = r.images.add(24, 36, std::move(px));
             for (int pose = 0; pose < 3; ++pose) {
                 const float turn = 0.6f * static_cast<float>(pose);
                 const geom::Point elbow{12, 16};
                 std::vector<geom::Point> uv, at;
                 std::vector<std::uint16_t> tri;
                 for (int row = 0; row < 10; ++row)
                     for (int column = 0; column < 7; ++column) {
                         const geom::Point rest{static_cast<float>(column) * 4, static_cast<float>(row) * 4};
                         const float weight = std::clamp((static_cast<float>(row) - 3) / 2, 0.0f, 1.0f);
                         const float c = std::cos(turn), s = std::sin(turn);
                         const geom::Point turned{elbow.x + (rest.x - elbow.x) * c - (rest.y - elbow.y) * s, elbow.y + (rest.x - elbow.x) * s + (rest.y - elbow.y) * c};
                         uv.push_back(rest);
                         at.push_back({6 + static_cast<float>(pose) * 52 + (rest.x * (1 - weight) + turned.x * weight) * 1.5f, 8 + (rest.y * (1 - weight) + turned.y * weight) * 1.5f});
                     }
                 for (int row = 0; row < 9; ++row)
                     for (int column = 0; column < 6; ++column) {
                         const auto v = [&](int rr, int cc) { return static_cast<std::uint16_t>(rr * 7 + cc); };
                         tri.insert(tri.end(), {v(row, column), v(row, column + 1), v(row + 1, column + 1), v(row, column), v(row + 1, column + 1), v(row + 1, column)});
                     }
                 dl.draw_mesh(img, at, uv, tri);
             }
         },
         {1, 0}},
        // Lit meshes (Material): the shading's float arithmetic is the CPU's, step
        // for step, but a GPU's division and square root need not round as
        // IEEE does, so a channel may land a level apart.
        {"lit meshes", [](render::DisplayList& dl, Rig& r) { lit_meshes(dl, r); }, {2, 40}},
        // The same in a coloured light (a stage's sunset): the lit side warmed, the shade its own.
        {"lit meshes, a coloured light", [](render::DisplayList& dl, Rig& r) { lit_meshes(dl, r, geom::Color::hex(0xffb070)); }, {2, 40}},
        {"glyphs",
         [](render::DisplayList& dl, Rig&) {
             std::array<render::Glyph, 6> run{};
             for (std::uint32_t i = 0; i < run.size(); ++i) run[i] = {i, {static_cast<float>(i) * 14.3f, 0}, i, i, 0, 0};
             dl.draw_glyphs({1}, 16, {8.4f, 30.6f}, run, render::Paint::solid(geom::Color::hex(0x0f172a)));
             std::array<render::GlyphStyle, 6> styles{};
             styles[1].opacity = 0.5f;
             styles[2].tint = geom::Color{1, 0, 0, 1};
             styles[3].transform = geom::Affine::translate(0, -6);
             styles[4].transform = render::rotate(0.4f);
             dl.draw_glyphs({1}, 20, {8, 80}, run, render::Paint::solid(geom::Color::hex(0x1d4ed8)), styles);
             dl.draw_glyphs({1}, 14, {8, 110}, run,
                            gradient(render::GradientKind::linear, {8, 0}, {120, 0}, 0, render::Spread::pad, rainbow));
         },
         {1, 0}},
    };
    return all;
}

}  // namespace

void add(Cases& suite) {

    // Effect layers of the frame's own surface share one surface, a cell each (plan §5.9 step b):
    // their content in one pass, their effects in one, their results instances of one texture — and
    // each layer's bytes what a surface of its own gave.
    add_case(suite, "render.vector.layers-folded", mlibs::cts::Level::tolerance, [](Bench& bench) {
        constexpr std::uint32_t W = 160, H = 120;
        rhi::Device* device = &bench.device;
        auto gpu = render::GpuRenderer::create(*device); check(gpu.has_value()); if (!gpu) return;
        auto target = device->create(rhi::TextureDesc{rhi::Format::rgba8_unorm, W, H,
            rhi::TextureUsage::color_target | rhi::TextureUsage::sampled, "test.folded"});
        check(target.has_value()); if (!target) return;
        Rig rig{*device, std::move(*gpu), {}, *target, {}, {}, {}};
        const auto metaball = render::effects().find("metaball"), tone = render::effects().find("tone");
        check(metaball.has_value() && tone.has_value(), "the effects");
        if (!metaball || !tone) return;
        const auto merging = render::effects().params(*metaball, std::vector<std::pair<std::string_view, float>>{{"smoothness", 10}});
        const auto toned = render::effects().params(*tone, std::vector<std::pair<std::string_view, float>>{{"color_r", 0.85f}, {"color_g", 0.6f}, {"color_b", 0.3f}, {"amount", 0.7f}});
        for (float scale : {1.f, 1.5f}) {
            render::DisplayList dl;
            dl.fill_rect({0, 0, 160, 120}, geom::Color::hex(0x0f172a));
            for (int which = 0; which < 6; ++which) {
                // Layers side by side, one under the frame's edge, of two effects in turn, one of them faded.
                const geom::Rect layer{4.5f + static_cast<float>(which % 3) * 52, 6 + static_cast<float>(which / 3) * 56, 46, 44};
                const std::vector<render::EffectShape> shapes{{{layer.x + 4, layer.y + 8, 22, 22}, geom::CornerRadii::all(11)},
                                                              {{layer.x + 26, layer.y + 14, 14, 14}, geom::CornerRadii::all(7)}};
                if (which % 2 == 0) dl.push_layer(which == 4 ? 0.6f : 1, render::BlendMode::normal, *metaball, merging, layer, shapes);
                else dl.push_layer(1, render::BlendMode::normal, *tone, toned, layer);
                for (const auto& shape : shapes) dl.fill_round_rect(shape.rect, shape.radii, render::Paint::solid(geom::Color::hex(which % 2 ? 0x38bdf8 : 0xe0e7ff)));
                dl.pop_layer();
                // What the parent draws between two layers lies over the one before and under the one after.
                dl.fill_rect({layer.x + 30, layer.y + 30, 24, 10}, geom::Color{0.9f, 0.2f, 0.3f, 0.5f});
            }
            // A surface each, then the shared one: the same bytes, pixel for pixel.
            const geom::Color background = geom::Color::hex(0xf8fafc);
            auto apart = rig.gpu.render(dl, rig.target, {&rig.images, &rig.glyphs}, {.scale = scale, .background = background, .fold_layers = false});
            check(apart.has_value() && apart->layers_folded == 0, "a surface each");
            auto each = rig.d.read(rig.target, {0, 0, W, H});
            auto together = rig.gpu.render(dl, rig.target, {&rig.images, &rig.glyphs}, {.scale = scale, .background = background});
            auto shared = rig.d.read(rig.target, {0, 0, W, H});
            check(together.has_value() && each.has_value() && shared.has_value(), "both renders read back");
            if (!apart || !together || !each || !shared) continue;
            std::size_t differing = 0;
            for (std::size_t at = 0; at < each->size(); ++at) differing += (*each)[at] != (*shared)[at];
            check(differing == 0, std::format("scale {}: {} bytes differ between a surface each and the shared one", scale, differing));
            // One of the six lies off the frame at the larger scale: it is not drawn at all.
            const std::size_t on_frame = scale > 1 ? 5 : 6;
            check(together->effects_skipped == 0 && together->layers_folded == on_frame,
                  std::format("scale {}: {} layers folded, {} effects skipped", scale, together->layers_folded, together->effects_skipped));
            // The frame before them, their content, their effects, the frame after: not three passes a layer.
            check(together->gpu_passes <= 4 && apart->gpu_passes >= 3 * on_frame, std::format("{} passes shared, {} apart", together->gpu_passes, apart->gpu_passes));
            // And as the CPU draws them, as near as a surface each is.
            const auto problem = rig.compare(dl, std::format("six layers sharing a surface, scale {}", scale), {8, 640}, scale);
            check(problem.empty(), problem);
        }
        device->destroy(*target);
    });

    // Glyphs no run keeps, where no mask is made of a glyph, go as the frame's own run (plan §5.9 step c):
    // a small instance each through the kept pipeline — and every byte what a primitive each gave.
    add_case(suite, "render.vector.frame-glyphs", mlibs::cts::Level::tolerance, [](Bench& bench) {
        constexpr std::uint32_t W = 200, H = 150;
        rhi::Device* device = &bench.device;
        auto gpu = render::GpuRenderer::create(*device); check(gpu.has_value()); if (!gpu) return;
        auto target = device->create(rhi::TextureDesc{rhi::Format::rgba8_unorm, W, H,
            rhi::TextureUsage::color_target | rhi::TextureUsage::sampled, "test.frame-glyphs"});
        check(target.has_value()); if (!target) return;
        Rig rig{*device, std::move(*gpu), {}, *target, {}, {}, {}};
        std::array<render::Glyph, 12> run{};
        for (std::uint32_t i = 0; i < run.size(); ++i) run[i] = {i % 6, {static_cast<float>(i) * 14.3f, 0}, i, i, 0, 0};
        std::array<render::GlyphStyle, 12> styles{};
        styles[1].opacity = 0.5f;
        styles[2].tint = geom::Color{1, 0, 0, 1};
        styles[3].transform = geom::Affine::translate(0, -6);
        styles[4].transform = render::rotate(0.4f);
        styles[7].opacity = 0;
        for (float scale : {1.f, 1.5f}) {
            render::DisplayList dl;
            dl.fill_rect({0, 0, 200, 150}, geom::Color::hex(0xf8fafc));
            // Two runs one after the other (one draw), a rectangle between them and the next, a run cut by
            // its clip (some glyphs wholly outside), one under a turned transform, one too short to be framed.
            dl.draw_glyphs({1}, 16, {8.4f, 24.6f}, run, render::Paint::solid(geom::Color::hex(0x0f172a)));
            dl.draw_glyphs({1}, 12, {8, 44}, run, render::Paint::solid(geom::Color{0.1f, 0.3f, 0.8f, 0.7f}), styles);
            dl.fill_round_rect({6, 52, 150, 30}, geom::CornerRadii::all(6), render::Paint::solid(geom::Color::hex(0xe0e7ff)));
            dl.push_clip({20, 54, 70, 26});
            dl.draw_glyphs({1}, 18, {8, 76}, run, render::Paint::solid(geom::Color::hex(0x1d4ed8)));
            dl.pop_clip();
            dl.push_transform(geom::Affine::translate(30, 100) * render::rotate(-0.2f) * geom::Affine::scale(1.3f, 0.9f));
            dl.draw_glyphs({1}, 14, {0, 0}, run, render::Paint::solid(geom::Color::hex(0x7c2d12)), styles);
            dl.pop_transform();
            dl.draw_glyphs({1}, 14, {8, 140}, std::span(run).first(6), render::Paint::solid(geom::Color::hex(0x14532d)));
            const geom::Color background = geom::Color::white();
            auto apart = rig.gpu.render(dl, rig.target, {&rig.images, &rig.glyphs}, {.scale = scale, .background = background, .glyph_masks = 0, .frame_glyphs = false});
            auto each = rig.d.read(rig.target, {0, 0, W, H});
            auto together = rig.gpu.render(dl, rig.target, {&rig.images, &rig.glyphs}, {.scale = scale, .background = background, .glyph_masks = 0});
            auto framed = rig.d.read(rig.target, {0, 0, W, H});
            check(apart.has_value() && together.has_value() && each.has_value() && framed.has_value(), "both renders read back");
            if (!apart || !together || !each || !framed) continue;
            std::size_t differing = 0;
            for (std::size_t at = 0; at < each->size(); ++at) differing += (*each)[at] != (*framed)[at];
            check(differing == 0, std::format("scale {}: {} bytes differ between a primitive each and the frame's run", scale, differing));
            check(apart->glyphs_framed == 0 && together->glyphs_framed > 20 && together->glyphs_framed < 48,
                  std::format("scale {}: {} glyphs framed (none where it is off; the faded, the cut and the short run are not)", scale, together->glyphs_framed));
            check(together->instances + together->glyphs_framed <= apart->instances && together->uploaded < apart->uploaded,
                  std::format("scale {}: {} primitives and {} bytes with the run, {} and {} without", scale, together->instances, together->uploaded, apart->instances, apart->uploaded));
        }
        device->destroy(*target);
    });

    // A renderer whose first frame is one line of text, its glyphs kept on the device: no primitive has been
    // drawn yet, so there is no room for any — the frame draws the line, and the next its shapes.
    add_case(suite, "render.vector.text-first", mlibs::cts::Level::tolerance, [](Bench& bench) {
        rhi::Device* device = &bench.device;
        auto gpu = render::GpuRenderer::create(*device);
        check(gpu.has_value(), gpu ? "" : gpu.error().message);
        if (!gpu) return;
        auto target = device->create(rhi::TextureDesc{rhi::Format::rgba8_unorm, W, H,
                                                      rhi::TextureUsage::color_target | rhi::TextureUsage::sampled, "test.text-first"});
        check(target.has_value());
        if (!target) return;
        Rig rig{*device, std::move(*gpu), {}, *target, {}, {}, {}};
        rig.glyph_masks = 0;
        std::array<render::Glyph, 10> run{};
        for (std::uint32_t index = 0; index < run.size(); ++index) run[index] = {index % 6, {static_cast<float>(index) * 13.7f, 0}, index, index, 0, 0};
        render::DisplayList line;
        line.draw_glyphs({1}, 16, {8.4f, 40.6f}, run, render::Paint::solid(geom::Color::hex(0x0f172a)));
        const std::string first = rig.compare(line, "a line of text alone, first", {1, 0});
        check(first.empty(), first);
        check(rig.last.glyphs_framed == run.size() && rig.last.instances == 0,
              std::format("{} glyphs of the run and {} primitives", rig.last.glyphs_framed, rig.last.instances));
        render::DisplayList shapes;
        shapes.fill_rect({4, 20, 150, 30}, render::Paint::solid(geom::Color::hex(0xe0e7ff)));
        shapes.draw_glyphs({1}, 16, {8.4f, 40.6f}, run, render::Paint::solid(geom::Color::hex(0x0f172a)));
        const std::string second = rig.compare(shapes, "the line over a shape, next", {1, 0});
        check(second.empty(), second);
        device->destroy(*target);
    });

    // Deep magnification (D-188, plan §5.9 gap 4): content in its own coordinates under a camera's
    // translation and scale, against the same shapes written where they land (worked out in doubles).
    // The bound: while the magnified content is no more than 2^18 pixels across, every path of the
    // renderer — the reference, a primitive each, the frame's run, a kept run — puts it within a
    // sixty-fourth of a pixel of there, and within a thirteenth up to 2^20; beyond, a float's last place
    // is what is lost (content and transforms are single precision), and the measure says how much. A
    // drawing larger than that is divided into nodes: a canvas places each in doubles.
    add_case(suite, "render.vector.deep-zoom", mlibs::cts::Level::tolerance, [](Bench& bench) {
        constexpr std::uint32_t W = 160, H = 60;
        rhi::Device* device = &bench.device;
        auto gpu = render::GpuRenderer::create(*device); check(gpu.has_value()); if (!gpu) return;
        auto target = device->create(rhi::TextureDesc{rhi::Format::rgba8_unorm, W, H,
            rhi::TextureUsage::color_target | rhi::TextureUsage::sampled, "test.deep-zoom"});
        check(target.has_value()); if (!target) return;
        Rig rig{*device, std::move(*gpu), {}, *target, {}, {}, {}};
        const geom::Color background = geom::Color::white();
        const double extent = 1000;  // the content's own width, in its units
        // The worst channel difference between two images.
        auto apart = [&](const std::vector<std::byte>& one, const std::vector<std::byte>& other) {
            int worst = 0;
            for (std::size_t at = 0; at < one.size(); ++at) worst = std::max(worst, std::abs(static_cast<int>(one[at]) - static_cast<int>(other[at])));
            return worst;
        };
        for (const double across : {1.0e4, 262144.0, 1048576.0, 1.6e7}) {
            const double zoom = across / extent;
            const double middle = extent / 2, origin_x = 12.3 - middle * zoom, origin_y = 9.6 - middle * zoom;
            // The content: a line of glyphs and a bar at its middle, a few device pixels in size.
            render::DisplayList content, there;
            std::array<render::Glyph, 10> run{}, landed{};
            for (std::uint32_t index = 0; index < run.size(); ++index) {
                run[index] = {index % 6, {static_cast<float>(index * 13.7 / zoom), 0}, index, index, 0, 0};
                landed[index] = {index % 6, {static_cast<float>(index * 13.7), 0}, index, index, 0, 0};
            }
            const auto ink = render::Paint::solid(geom::Color::hex(0x0f172a));
            content.draw_glyphs({1}, static_cast<float>(16 / zoom), {static_cast<float>(middle), static_cast<float>(middle + 20 / zoom)}, run, ink);
            content.fill_rect({static_cast<float>(middle + 0.25 / zoom), static_cast<float>(middle + 30.5 / zoom), static_cast<float>(100.5 / zoom), static_cast<float>(6.25 / zoom)},
                              geom::Color::hex(0x1d4ed8));
            there.draw_glyphs({1}, 16, {12.3f, 29.6f}, landed, ink);
            there.fill_rect({12.55f, 40.1f, 100.5f, 6.25f}, geom::Color::hex(0x1d4ed8));
            const geom::Affine camera = geom::Affine::translate(static_cast<float>(origin_x), static_cast<float>(origin_y)) * geom::Affine::scale(static_cast<float>(zoom), static_cast<float>(zoom));
            render::DisplayList magnified, kept;
            magnified.push_transform(camera);
            magnified.append(content);
            magnified.pop_transform();
            kept.push_transform(camera);
            kept.append(content, 77, static_cast<std::uint64_t>(across));
            kept.pop_transform();
            // The reference.
            raster::Surface cpu_there(W, H), cpu_magnified(W, H);
            rig.cpu.render(there, cpu_there, {&rig.images, &rig.glyphs}, {.scale = 1, .background = background});
            rig.cpu.render(magnified, cpu_magnified, {&rig.images, &rig.glyphs}, {.scale = 1, .background = background});
            int on_cpu = 0;
            for (std::uint32_t y = 0; y < H; ++y)
                for (std::uint32_t x = 0; x < W; ++x) {
                    const raster::Rgba8 one = cpu_there.at(static_cast<int>(x), static_cast<int>(y)), other = cpu_magnified.at(static_cast<int>(x), static_cast<int>(y));
                    on_cpu = std::max({on_cpu, std::abs(one.r - other.r), std::abs(one.g - other.g), std::abs(one.b - other.b)});
                }
            // The device, a host's frames: where they land, a primitive each, the frame's run, a kept run.
            auto draw = [&](const render::DisplayList& list, bool frame_glyphs) -> std::optional<std::vector<std::byte>> {
                auto report = rig.gpu.render(list, rig.target, {&rig.images, &rig.glyphs}, {.scale = 1, .background = background, .glyph_masks = 0, .frame_glyphs = frame_glyphs});
                if (!report) return std::nullopt;
                rig.last = *report;
                auto bytes = rig.d.read(rig.target, {0, 0, W, H});
                if (!bytes) return std::nullopt;
                return std::move(*bytes);
            };
            const auto gpu_there = draw(there, true), each = draw(magnified, false), framed = draw(magnified, true), held = draw(kept, true);
            check(gpu_there && each && framed && held, "the device's frames read back");
            if (!gpu_there || !each || !framed || !held) continue;
            check(rig.last.glyphs_kept + rig.last.glyphs_kept_made > 0, "the kept run's glyphs were kept");
            const int primitive = apart(*gpu_there, *each), run_of_frame = apart(*gpu_there, *framed), run_kept = apart(*gpu_there, *held);
            if (current) current->evidence(std::format("content {:.0f} px across", across),
                                           std::format("levels apart from where it lands — the reference {}, a primitive each {}, the frame's run {}, a kept run {}", on_cpu, primitive, run_of_frame, run_kept));
            // A sixty-fourth of a pixel is four levels of an edge's coverage; the device's own arithmetic adds one.
            const int allowed = across <= 262144.0 ? 5 : across <= 1048576.0 ? 20 : 255;
            if (allowed < 255)
                check(on_cpu <= allowed && primitive <= allowed && run_of_frame <= allowed && run_kept <= allowed,
                      std::format("{:.0f} px across: the reference {} levels, a primitive each {}, the frame's run {}, a kept run {}", across, on_cpu, primitive, run_of_frame, run_kept));
        }
        device->destroy(*target);
    });

    add_case(suite, "render.vector.pixelate-dpi", mlibs::cts::Level::tolerance, [](Bench& bench) {  // pixel grid units strength and identity on the real compute backend at multiple DPI
        rhi::Device* device = &bench.device;
        auto gpu = render::GpuRenderer::create(*device); check(gpu.has_value()); if (!gpu) return;
        auto target = device->create(rhi::TextureDesc{rhi::Format::rgba8_unorm, W, H,
            rhi::TextureUsage::color_target | rhi::TextureUsage::sampled, "test.pixelate"});
        check(target.has_value()); if (!target) return;
        Rig rig{*device, std::move(*gpu), {}, *target, {}, {}, {}};
        for (float scale : {1.f, 1.25f, 2.f}) for (float device_pixels : {0.f, 1.f}) for (float amount : {0.f, .5f, 1.f}) {
            render::DisplayList dl;
            dl.push_clip({3.5f, 4.25f, 110, 80});
            effect_scene(dl, "pixelate", {{"size", 7}, {"amount", amount}, {"device_pixels", device_pixels}, {"origin_x", -2}, {"origin_y", 3}},
                render::BlendMode::multiply, .8f);
            dl.pop_clip();
            const auto name = std::format("pixelate DPI {} unit {} amount {}", scale, device_pixels, amount);
            const auto problem = rig.compare(dl, name, {1, 0}, scale);
            check(problem.empty(), problem); check(rig.last.effects_skipped == 0);
        }
        device->destroy(*target);
    });

    add_case(suite, "render.vector.opacity-dpi", mlibs::cts::Level::tolerance, [](Bench& bench) {  // composed opacity matches CPU on the real pixel backend including identity and transparency
        rhi::Device* device = &bench.device;
        auto gpu=render::GpuRenderer::create(*device);check(gpu.has_value());if(!gpu)return;
        auto target=device->create(rhi::TextureDesc{rhi::Format::rgba8_unorm,W,H,
            rhi::TextureUsage::color_target|rhi::TextureUsage::sampled,"test.opacity"});
        check(target.has_value());if(!target)return;
        Rig rig{*device,std::move(*gpu),{},*target,{},{},{}};
        for(float dpi:{1.f,1.25f,2.f})for(float amount:{0.f,.25f,.5f,.75f,1.f}) {
            render::DisplayList dl;dl.push_clip({3.5f,4.25f,110,80});
            effect_scene(dl,"opacity",{{"amount",amount}},render::BlendMode::multiply,.8f);dl.pop_clip();
            const auto problem=rig.compare(dl,std::format("opacity DPI {} amount {}",dpi,amount),{1,0},dpi);
            check(problem.empty(),problem);check(rig.last.effects_skipped==0);
        }
        device->destroy(*target);
    });
    // Each scene as the CPU reference draws it, within the scene's tolerance: a case a scene.
    for (std::size_t index = 0; index < cases().size(); ++index) {
        std::string slug(cases()[index].name);
        for (auto& ch : slug) ch = ch == ' ' || ch == ',' ? '-' : ch;
        while (slug.find("--") != std::string::npos) slug.erase(slug.find("--"), 1);
        add_case(suite, "render.vector.scene." + slug, mlibs::cts::Level::tolerance, [index](Bench& bench) {
            rhi::Device* device = &bench.device;
            auto gpu = render::GpuRenderer::create(*device);
            check(gpu.has_value(), gpu ? "" : gpu.error().message);
            if (!gpu) return;
            auto target = device->create(rhi::TextureDesc{rhi::Format::rgba8_unorm, W, H,
                                                          rhi::TextureUsage::color_target | rhi::TextureUsage::sampled, "test.target"});
            check(target.has_value());
            if (!target) return;
            Rig rig{*device, std::move(*gpu), {}, *target, {}, {}, {}};
            const Case& c = cases()[index];
            render::DisplayList dl;
            c.build(dl, rig);
            const std::string problem = rig.compare(dl, c.name, c.tolerance);
            check(problem.empty(), problem);
            device->destroy(*target);
        });
    }

    add_case(suite, "render.vector.image-update", mlibs::cts::Level::tolerance, [](Bench& bench) {  // an image updated in place (D-132): the same pixels as the CPU every frame, and only the changed rectangles uploaded
        rhi::Device* device = &bench.device;
        auto gpu = render::GpuRenderer::create(*device);
        check(gpu.has_value(), gpu ? "" : gpu.error().message);
        if (!gpu) return;
        auto target = device->create(rhi::TextureDesc{rhi::Format::rgba8_unorm, W, H, rhi::TextureUsage::color_target | rhi::TextureUsage::sampled, "test.target"});
        check(target.has_value());
        if (!target) return;
        Rig rig{*device, std::move(*gpu), {}, *target, {}, {}, {}};
        constexpr int side = 48;
        auto first = std::make_shared<raster::Surface>(side, side);
        for (int y = 0; y < side; ++y)
            for (int x = 0; x < side; ++x) first->at(x, y) = raster::Rgba8{static_cast<std::uint8_t>(x * 5), static_cast<std::uint8_t>(y * 5), 120, 255};
        const auto image = rig.images.add(std::shared_ptr<const raster::Surface>(first));
        render::DisplayList dl;
        dl.draw_image(image, {0, 0, side, side}, {8, 8, side * 2, side * 2}, render::Sampling::nearest);
        check(rig.compare(dl, "image-update first", {1, 0}).empty(), "the first frame");
        const auto whole = rig.last.uploaded;
        for (int frame = 0; frame < 3; ++frame) {
            auto next = std::make_shared<raster::Surface>(*rig.images.get(image));
            const geom::PixelRect changed{5 + frame * 10, 7 + frame * 9, 6, 4};
            for (int y = changed.y; y < changed.y + changed.height; ++y)
                for (int x = changed.x; x < changed.x + changed.width; ++x) next->at(x, y) = raster::Rgba8{250, static_cast<std::uint8_t>(60 * frame), 20, 255};
            check(rig.images.update(image, std::shared_ptr<const raster::Surface>(next), std::array{changed}), "updated");
            const std::string problem = rig.compare(dl, std::format("image-update frame {}", frame), {1, 0});
            check(problem.empty(), problem);
            // The image's bytes this frame: its changed rectangle's, not the whole image's again.
            check(rig.last.uploaded < whole && rig.last.uploaded >= static_cast<std::size_t>(changed.width * changed.height * 4),
                  std::format("frame {}: {} bytes uploaded (the whole image took {})", frame, rig.last.uploaded, whole));
        }
        device->destroy(*target);
    });

    add_case(suite, "render.vector.mask-atlas", mlibs::cts::Level::tolerance, [](Bench& bench) {  // masks are kept from frame to frame; the atlas grows, and past its size is emptied — every frame the CPU's pixels
        rhi::Device* device = &bench.device;
        auto gpu = render::GpuRenderer::create(*device);
        if (!gpu) return;
        auto target = device->create(rhi::TextureDesc{rhi::Format::rgba8_unorm, W, H,
                                                      rhi::TextureUsage::color_target | rhi::TextureUsage::sampled, "test.target"});
        if (!target) return;
        Rig rig{*device, std::move(*gpu), {}, *target, {}, {}, {}};
        // n circles, each a mask of its own (no two alike: the centre's
        // fraction and the radius differ), faint so all show.
        auto circles = [](render::DisplayList& dl, int n, float seed) {
            for (int i = 0; i < n; ++i) {
                const float f = static_cast<float>(i);
                render::Path c;
                c.add_circle({80 + std::fmod(f * 0.37f + seed, 1.0f) - 0.5f + static_cast<float>(i % 7) - 3, 60 + std::fmod(f * 0.61f + seed, 1.0f) - 0.5f},
                             40 + std::fmod(f * 0.13f + seed, 9.0f));
                dl.fill_path(c, render::FillRule::nonzero, render::Paint::solid(geom::Color{0.1f, 0.3f, 0.8f, 0.02f}));
            }
        };
        render::DisplayList few;
        circles(few, 30, 0.1f);
        check(rig.compare(few, "masks: first", {1, 0}).empty());
        const geom::Color bg = geom::Color::hex(0xf8fafc);
        auto again = rig.gpu.render(few, *target, {&rig.images, &rig.glyphs}, {.scale = 1, .background = bg});
        check(again.has_value());
        if (again) {
            check_eq(again->masks_made, std::size_t{0});
            check_eq(again->masks_reused, std::size_t{30});
            // Only the frame's instances go up again.
            check_eq(again->uploaded, std::size_t{30} * 192);
        }
        // A frame of more masks than the atlas's first size holds (it grows),
        // then frames of others: past its free size it is emptied of what
        // earlier frames left, and still draws what the CPU draws.
        std::size_t emptied = 0;
        for (float seed : {0.3f, 0.55f, 0.8f}) {
            render::DisplayList many;
            circles(many, 1200, seed);
            const std::string problem = rig.compare(many, std::format("masks: 1200 ({})", seed), {1, 0});
            check(problem.empty(), problem);
            check_eq(rig.last.masks_made, std::size_t{1200});
            emptied += rig.last.atlas_emptied;
        }
        check_eq(emptied, std::size_t{3});  // each needs more than its free size, beside the last frame's
        auto last = rig.gpu.render(few, *target, {&rig.images, &rig.glyphs}, {.scale = 1, .background = bg});
        check(last.has_value());
        if (last) check(last->masks_made + last->masks_reused == 30, "the first frame's masks, made again or kept");
    });

    add_case(suite, "render.vector.glyph-phases", mlibs::cts::Level::tolerance, [](Bench& bench) {  // text moved by less than its source's phase (a view scrolled by a fraction of a pixel) is drawn from the masks the atlas has: none made or sent again, the reference's bytes
        rhi::Device* device = &bench.device;
        auto gpu = render::GpuRenderer::create(*device);
        check(gpu.has_value(), gpu ? "" : gpu.error().message);
        if (!gpu) return;
        auto target = device->create(rhi::TextureDesc{rhi::Format::rgba8_unorm, W, H, rhi::TextureUsage::color_target | rhi::TextureUsage::sampled, "test.target"});
        check(target.has_value());
        if (!target) return;
        Rig rig{*device, std::move(*gpu), {}, *target, {}, {}, {}};
        Phased phased;
        rig.source = &phased;
        // A line of text where a view that scrolls has it: its origin `down` from where it was, by a fraction.
        auto text = [](render::DisplayList& dl, float down) {
            std::array<render::Glyph, 8> run{};
            for (std::uint32_t index = 0; index < run.size(); ++index) run[index] = {index, {static_cast<float>(index) * 11.3f, 0}, index, index, 0, 0};
            dl.draw_glyphs({1}, 14, {6.3f, 30.02f + down}, run, render::Paint::solid(geom::Color::hex(0x0f172a)));
        };
        render::DisplayList first;
        text(first, 0);
        check(rig.compare(first, "a line of text", {1, 0}).empty(), "the first frame");
        check(rig.last.masks_made > 0, "its masks made");
        // 0.02 and 0.08 of a pixel are one phase of four (the nearest quarter: 0): the same masks.
        render::DisplayList moved;
        text(moved, 0.06f);
        const std::string same = rig.compare(moved, "the line moved within its phase", {1, 0});
        check(same.empty(), same);
        check_eq(rig.last.masks_made, std::size_t{0});
        // A quarter further is another phase: its masks made once.
        render::DisplayList further;
        text(further, 0.25f);
        check(rig.compare(further, "the line in the next phase", {1, 0}).empty(), "the next phase");
        check(rig.last.masks_made > 0, "the next phase's masks made");
        render::DisplayList back;
        text(back, 0.04f);
        check(rig.compare(back, "the line back in the first phase", {1, 0}).empty(), "back");
        check_eq(rig.last.masks_made, std::size_t{0});
        device->destroy(*target);
    });

    add_case(suite, "render.vector.glyphs-outlined", mlibs::cts::Level::tolerance, [](Bench& bench) {  // a frame's glyph masks limited: text in motion is covered on the device from its outlines, at rest it is the reference's bytes
        rhi::Device* device = &bench.device;
        auto gpu = render::GpuRenderer::create(*device);
        check(gpu.has_value(), gpu ? "" : gpu.error().message);
        if (!gpu) return;
        auto target = device->create(rhi::TextureDesc{rhi::Format::rgba8_unorm, W, H, rhi::TextureUsage::color_target | rhi::TextureUsage::sampled, "test.target"});
        check(target.has_value());
        if (!target) return;
        Rig rig{*device, std::move(*gpu), {}, *target, {}, {}, {}};
        Rounds rounds;
        rig.source = &rounds;
        auto text = [](render::DisplayList& dl, float size, float turn) {
            std::array<render::Glyph, 6> run{};
            for (std::uint32_t index = 0; index < run.size(); ++index) run[index] = {index, {static_cast<float>(index) * 0.8f * size, 0}, index, index, 0, 0};
            dl.draw_glyphs({1}, size, {6.3f, 8.6f + size}, run, render::Paint::solid(geom::Color::hex(0x0f172a)));
            std::array<render::GlyphStyle, 6> styles{};
            styles[1].opacity = 0.5f;
            styles[2].transform = render::rotate(turn);
            styles[4].transform = geom::Affine::translate(0, -3) * render::rotate(-turn);
            dl.draw_glyphs({1}, size, {6.3f, 12.2f + size * 2.2f}, run, gradient(render::GradientKind::linear, {0, 0}, {120, 0}, 0, render::Spread::pad, rainbow), styles);
            // Smoothed corners have no closed form: a mask at rest, the same outlines in motion — the fill's, and a stroke's ring.
            const geom::CornerRadii corners = geom::CornerRadii::all(11).smoothed(0.6f);
            // Their shadows first, as an interface lays them: the blur evaluated at the pixel while they move —
            // one under smoothed corners, sharp and close; one under circles, wide, spread and offset.
            dl.box_shadow({70.3f, 58.6f, 50 + size, 44.5f}, corners, {0, 1.5f}, 3, 0, geom::Color{0, 0, 0, 0.5f});
            dl.box_shadow({8.4f, 66.2f, 52.5f, 30 + size * 0.5f}, geom::CornerRadii{4, 9, 14, 0}, {2.5f, 4}, 6 + size * 0.3f, 1.5f, geom::Color{0.1f, 0.1f, 0.4f, 0.6f});
            dl.fill_round_rect({70.3f, 58.6f, 50 + size, 44.5f}, corners, render::Paint::solid(geom::Color{0.1f, 0.5f, 0.3f, 0.7f}));
            dl.stroke_round_rect({8.4f, 66.2f, 52.5f, 30 + size * 0.5f}, corners, 3, render::Paint::solid(geom::Color::hex(0xb91c1c)));
            // A path that changes with the frame (a shape morphing): two discs, by the non-zero rule.
            render::Path drops;
            drops.add_circle({128.4f, 20.3f}, 5 + size * 0.2f).add_circle({146.2f, 34.6f}, 6.5f);
            dl.fill_path(drops, render::FillRule::nonzero, render::Paint::solid(geom::Color::hex(0x7c3aed)));
        };
        // A scale changing every frame, no mask ever made: each frame the outlines', within the reference's
        // own flattening of a curve (chords within 1/32 pixel at the size drawn lose a little of a curved
        // edge's pixels; the outlines are flattened at the level's largest size, finer): measured, 5 levels
        // at the most, on curved edges only, the device's side the darker.
        constexpr Tolerance moving{5, 400};
        rig.glyph_masks = 0;
        for (int frame = 0; frame < 6; ++frame) {
            render::DisplayList dl;
            const float size = 7.0f + static_cast<float>(frame) * 5.3f;
            text(dl, size, 0.2f + 0.1f * static_cast<float>(frame));
            const std::string problem = rig.compare(dl, std::format("glyphs outlined at {}", size), moving);
            check(problem.empty(), problem);
            check_eq(rig.last.glyphs_outlined, std::size_t{17});
            check_eq(rig.last.masks_made, std::size_t{0});
        }
        // Shadows alone, moving and their blur changing (the passes' width from 1 to 12 pixels): what the
        // pixel's evaluation is from the reference's three box passes over its rasterised shape.
        for (int frame = 0; frame < 8; ++frame) {
            render::DisplayList dl;
            const float along = static_cast<float>(frame);
            dl.box_shadow({20.3f + along * 1.7f, 14.6f, 56, 30 + along}, geom::CornerRadii::all(9), {0, 2}, 1.5f + along * 2.1f, 0, geom::Color{0, 0, 0, 0.8f});
            dl.box_shadow({92.4f, 60.2f + along * 0.6f, 44, 40}, geom::CornerRadii{0, 6, 20, 3}, {-3, 2.5f}, 9 - along, 2, geom::Color{0.5f, 0, 0.1f, 0.9f});
            dl.box_shadow({14.5f, 74.5f, 50, 30}, geom::CornerRadii::all(14).smoothed(0.6f), {1, 3}, 4 + along, -1, geom::Color{0, 0.2f, 0.5f, 0.7f});
            // A hairline: a blur too small to blur, the shape spread half a pixel past its box.
            dl.box_shadow({100.3f + along * 0.4f, 12.7f, 18, 18}, geom::CornerRadii::all(9), {0, 0}, 0.5f, 0.5f, geom::Color{0, 0, 0, 0.6f});
            // Where a box's curved edge meets its shadow the reference's chords (1/32 pixel under a flat arc: 8 levels of
            // coverage across a pixel) show through the shadow's colour; the blur itself is within 2 (the frames after these).
            // The hairline is all curved edge — two circles' chords in each of its sixty pixels.
            const std::string problem = rig.compare(dl, std::format("shadows at the pixel, frame {}", frame), {8, 200});
            check(problem.empty(), problem);
            check_eq(rig.last.masks_made, std::size_t{0});
        }
        // Square boxes with rounded shadows (the spread's radius), so no curved edge of a box is in the way:
        // the blur's evaluation against the reference's passes — 2 levels at the most (the passes round to a
        // level each; a corner's rows are taken in four parts).
        for (int frame = 0; frame < 6; ++frame) {
            render::DisplayList dl;
            const float along = static_cast<float>(frame);
            dl.box_shadow({24.3f + along * 1.3f, 20.6f, 40, 30}, {}, {0, 2}, 2 + along * 3, 6, geom::Color{0, 0, 0, 0.9f});
            dl.box_shadow({96.7f, 58.2f + along * 0.7f, 36, 44}, {}, {-2.5f, 3}, 14 - along * 2, 11, geom::Color{0.5f, 0, 0.1f, 0.9f});
            const std::string problem = rig.compare(dl, std::format("blur at the pixel, frame {}", frame), {2, 80});
            check(problem.empty(), problem);
            check_eq(rig.last.masks_made, std::size_t{0});
        }
        // A shadow under a transform that stretches its box (a knob drawn out like a drop): its corners ellipses.
        for (int frame = 0; frame < 4; ++frame) {
            render::DisplayList dl;
            const float along = static_cast<float>(frame);
            dl.push_transform(geom::Affine::translate(20.4f + along, 16.3f) * geom::Affine::scale(1.0f + along * 0.35f, 1.0f - along * 0.12f));
            dl.box_shadow({0, 0, 50, 34}, geom::CornerRadii::all(17), {0, 3}, 7, 0, geom::Color{0, 0, 0, 0.8f});
            dl.pop_transform();
            dl.push_transform(geom::Affine::translate(30.2f, 70.6f) * geom::Affine::scale(0.8f, 1.0f + along * 0.2f));
            dl.box_shadow({0, 0, 60, 30}, geom::CornerRadii{3, 12, 6, 9}, {2, 2}, 5, 2, geom::Color{0.4f, 0, 0.3f, 0.9f});
            dl.pop_transform();
            const std::string problem = rig.compare(dl, std::format("shadows stretched, frame {}", frame), {8, 120});
            check(problem.empty(), problem);
            check_eq(rig.last.masks_made, std::size_t{0});
        }
        // Rounded clips under a scale that changes every frame (a canvas's windows under its camera): covered
        // from their outlines, each primitive under them reading the frame's record — no mask of the surface's
        // size made or sent. A smoothed one, a circles' one within it (and a plain rectangle's between), and
        // one turned. Along a clip's curved edge the reference's chords against the outline's finer ones, as a
        // fill's: measured, 6 levels at the most.
        for (int frame = 0; frame < 6; ++frame) {
            render::DisplayList dl;
            const float zoom = 0.55f + static_cast<float>(frame) * 0.23f;
            dl.push_transform(geom::Affine::translate(6.3f + static_cast<float>(frame), 4.6f) * geom::Affine::scale(zoom, zoom * 1.004f));
            dl.push_clip({0, 0, 84, 60}, geom::CornerRadii::all(12).smoothed(0.6f));
            dl.fill_rect({-10, -10, 120, 90}, gradient(render::GradientKind::linear, {0, 0}, {84, 60}, 0, render::Spread::pad, rainbow));
            dl.push_clip({6, 5, 70, 48});
            dl.push_clip({-4, 14, 60, 60}, geom::CornerRadii{20, 4, 0, 9});
            dl.fill_rect({-20, 0, 140, 90}, render::Paint::solid(geom::Color{0.05f, 0.1f, 0.3f, 0.8f}));
            dl.fill_round_rect({10, 20, 40, 30}, geom::CornerRadii::all(8), render::Paint::solid(geom::Color::hex(0xfacc15)));
            std::array<render::Glyph, 4> run{};
            for (std::uint32_t index = 0; index < run.size(); ++index) run[index] = {index, {static_cast<float>(index) * 9.0f, 0}, index, index, 0, 0};
            dl.draw_glyphs({1}, 12, {-2.5f, 30.4f}, run, render::Paint::solid(geom::Color::white()));
            dl.pop_clip();
            dl.pop_clip();
            dl.pop_clip();
            dl.pop_transform();
            dl.push_transform(geom::Affine::translate(118.4f, 70.3f) * render::rotate(0.3f + 0.1f * static_cast<float>(frame)));
            dl.push_clip({-22, -16, 44, 32}, geom::CornerRadii::all(10));
            dl.fill_rect({-40, -40, 80, 80}, render::Paint::solid(geom::Color::hex(0x16a34a)));
            dl.pop_clip();
            dl.pop_transform();
            const std::string problem = rig.compare(dl, std::format("rounded clips from outlines, frame {}", frame), {6, 200});
            check(problem.empty(), problem);
            check_eq(rig.last.clips_outlined, std::size_t{3});
            check_eq(rig.last.masks_made, std::size_t{0});
            check(rig.last.uploaded < 48 * 1024, std::format("frame {}: {} bytes sent (a mask of the surface's size is not made)", frame, rig.last.uploaded));
        }
        // A layer blended under such a clip: the blend's pass reads no records, and is given the clip as a mask.
        for (int frame = 0; frame < 2; ++frame) {
            render::DisplayList dl;
            dl.fill_rect({0, 0, 160, 120}, render::Paint::solid(geom::Color::hex(0xfde68a)));
            dl.push_transform(geom::Affine::scale(1.0f + 0.2f * static_cast<float>(frame), 1.0f + 0.2f * static_cast<float>(frame)));
            dl.push_clip({10.4f, 8.2f, 90, 70}, geom::CornerRadii::all(18).smoothed(0.6f));
            dl.push_layer(0.9f, render::BlendMode::multiply);
            dl.fill_rect({0, 0, 160, 120}, render::Paint::solid(geom::Color::hex(0x38bdf8)));
            dl.pop_layer();
            dl.pop_clip();
            dl.pop_transform();
            const std::string problem = rig.compare(dl, std::format("a blended layer under a rounded clip, frame {}", frame), {3, 8});
            check(problem.empty(), problem);
            check_eq(rig.last.clips_outlined, std::size_t{1});
        }
        // A kept run (a canvas's window under its camera): its glyphs' instances made once and kept on the
        // device; a frame of the zoom sends where the run lies and no glyph. The first frame makes them; the
        // frames after draw them as they are, until the scale has left what their outlines' levels serve
        // (half to twice) and they are made again. Rectangles and a clip between the lines keep their order.
        {
            render::DisplayList window;
            window.fill_round_rect({0, 0, 120, 70}, geom::CornerRadii::all(9), render::Paint::solid(geom::Color::hex(0xf8fafc)));
            window.push_clip({2, 2, 116, 66}, geom::CornerRadii::all(8).smoothed(0.6f));
            std::array<render::Glyph, 6> run{};
            for (std::uint32_t index = 0; index < run.size(); ++index) run[index] = {index, {static_cast<float>(index) * 9.5f, 0}, index, index, 0, 0};
            window.draw_glyphs({1}, 12, {6.3f, 18.6f}, run, render::Paint::solid(geom::Color::hex(0x0f172a)));
            window.fill_rect({4, 24, 60, 3}, render::Paint::solid(geom::Color::hex(0x38bdf8)));
            std::array<render::GlyphStyle, 6> styles{};
            styles[1].opacity = 0.5f;
            styles[3].transform = render::rotate(0.4f);
            styles[4].tint = geom::Color{1, 0, 0, 1};
            window.push_transform(geom::Affine::translate(3, 30));
            window.draw_glyphs({1}, 15, {4.1f, 14.2f}, run, render::Paint::solid(geom::Color{0.1f, 0.4f, 0.2f, 0.9f}), styles);
            window.pop_transform();
            window.draw_glyphs({1}, 9, {8, 62}, run, gradient(render::GradientKind::linear, {0, 0}, {60, 0}, 0, render::Spread::pad, rainbow));
            window.pop_clip();
            std::size_t made_in_all = 0;
            for (int frame = 0; frame < 8; ++frame) {
                render::DisplayList dl;
                const float zoom = 0.6f * std::pow(1.19f, static_cast<float>(frame));
                dl.push_transform(geom::Affine::translate(5.3f + static_cast<float>(frame) * 0.7f, 3.4f) * geom::Affine::scale(zoom, zoom));
                dl.append(window, 41, 1);
                dl.pop_transform();
                const std::string problem = rig.compare(dl, std::format("a kept run, frame {}", frame), {5, 520});  // measured: 5 levels, 509 pixels at the largest (the edges of twice the text)
                check(problem.empty(), problem);
                // The two lines of one colour are kept (12 glyphs); the gradient's line is encoded each frame.
                check_eq(rig.last.glyphs_kept + rig.last.glyphs_kept_made, std::size_t{12});
                check(frame > 0 || rig.last.glyphs_kept_made == 12, "the first frame makes the run's instances");
                made_in_all += rig.last.glyphs_kept_made;
                check_eq(rig.last.masks_made, std::size_t{0});
            }
            // 0.6 to 2.0 times: made at the first frame and once more past twice its scale.
            check_eq(made_in_all, std::size_t{24});
            // Its content changed: made again.
            window.fill_rect({70, 40, 20, 8}, render::Paint::solid(geom::Color::hex(0xf97316)));
            render::DisplayList dl;
            dl.push_transform(geom::Affine::scale(1.3f, 1.3f));
            dl.append(window, 41, 2);
            dl.pop_transform();
            check(rig.compare(dl, "a kept run at a new revision", {5, 520}).empty(), "a new revision");
            check_eq(rig.last.glyphs_kept_made, std::size_t{12});
        }
        // At rest with masks allowed: asked for once, drawn from outlines; asked again, made — the reference's bytes.
        rig.glyph_masks = 256;
        render::DisplayList still;
        text(still, 21.5f, 0.35f);
        check(rig.compare(still, "glyphs first asked", moving).empty(), "the first frame at rest");
        check_eq(rig.last.glyphs_outlined, std::size_t{17});
        const std::string settled = rig.compare(still, "glyphs at rest", {1, 0});
        check(settled.empty(), settled);
        check_eq(rig.last.glyphs_outlined, std::size_t{0});
        check(rig.last.masks_made > 0, "the masks were made in the second frame");
        check(rig.compare(still, "glyphs kept", {1, 0}).empty(), "the third frame");
        check_eq(rig.last.masks_made, std::size_t{0});
        // One mask a frame: the rest stay outlines until their turn.
        rig.glyph_masks = 1;
        render::DisplayList other;
        text(other, 17.25f, 0.6f);
        check(rig.compare(other, "glyphs, one mask a frame: asked", moving).empty(), "asked");
        check(rig.compare(other, "glyphs, one mask a frame: first", moving).empty(), "the first made");
        // The one glyph's, and the path's and the two shadows' (at rest they are masks: their own few a frame).
        check_eq(rig.last.masks_made, std::size_t{4});
        check_eq(rig.last.glyphs_outlined, std::size_t{13});
        device->destroy(*target);
    });

    add_case(suite, "render.vector.graph-passes", mlibs::cts::Level::semantic, [](Bench& bench) {  // a frame is the render graph's (D-81): each pass that runs a trace span, the same passes frame after frame
        rhi::Device* device = &bench.device;
        auto gpu = render::GpuRenderer::create(*device);
        if (!gpu) return;
        auto target = device->create(rhi::TextureDesc{rhi::Format::rgba8_unorm, 64, 48, rhi::TextureUsage::color_target, "test.graph"});
        if (!target) return;
        render::DisplayList dl;
        dl.push_layer(0.5f);
        dl.fill_rect({4, 4, 40, 30}, geom::Color::hex(0xdc2626));
        dl.push_layer(0.6f, render::BlendMode::multiply);
        dl.fill_rect({20, 16, 40, 30}, geom::Color::hex(0x2563eb));
        dl.pop_layer();
        dl.pop_layer();
        mlibs::trace::start();
        auto first = gpu->render(dl, *target, {});
        const auto t = mlibs::trace::stop();
        check(first.has_value());
        if (!first) return;
        // The target's pass, each layer's, the multiply's composite, and the target and outer layer again after them.
        check(first->gpu_passes >= 4 && first->gpu_passes_culled == 0, std::format("{} passes, {} left out", first->gpu_passes, first->gpu_passes_culled));
        std::size_t spans = 0;
        bool blend = false;
        for (const auto& e : t.events)
            if (e.kind == mlibs::trace::Kind::begin && std::string_view(e.category) == "render") {
                ++spans;
                blend = blend || std::string_view(e.name) == "render.vector.blend";
            }
        check(spans == first->gpu_passes && blend, std::format("{} spans of {} passes; the multiply composited", spans, first->gpu_passes));
        auto second = gpu->render(dl, *target, {});
        check(second && second->gpu_passes == first->gpu_passes, "the same frame again, the same passes");
    });

    add_case(suite, "render.vector.unsupported-counted", mlibs::cts::Level::semantic, [](Bench& bench) {  // what the GPU does not draw yet is counted, as the CPU counts what it skips
        rhi::Device* device = &bench.device;
        auto gpu = render::GpuRenderer::create(*device);
        if (!gpu) return;
        auto target = device->create(rhi::TextureDesc{rhi::Format::rgba8_unorm, 8, 8, rhi::TextureUsage::color_target, "test.small"});
        if (!target) return;
        render::DisplayList dl;
        dl.external_texture(7, {0, 0, 4, 4});
        auto report = gpu->render(dl, *target, {});
        check(report.has_value());
        if (report) check(report->external_skipped == 1 && report->commands == dl.size());
    });

    add_case(suite, "render.vector.image-upload-once", mlibs::cts::Level::semantic, [](Bench& bench) {  // an image of the store is uploaded once, whatever frames draw it, and released when the store drops it
        rhi::Device* device = &bench.device;
        auto gpu = render::GpuRenderer::create(*device);
        auto target = device->create(rhi::TextureDesc{rhi::Format::rgba8_unorm, W, H, rhi::TextureUsage::color_target, "test.target"});
        if (!gpu || !target) return;
        render::ImageStore images;
        const render::ImageRef big = images.add(256, 256, std::vector<raster::Rgba8>(256 * 256, raster::Rgba8{30, 60, 90, 255}));
        render::DisplayList dl;
        dl.draw_image(big, {0, 0, 256, 256}, {0, 0, 160, 120});
        auto first = gpu->render(dl, *target, {&images, nullptr});
        auto second = gpu->render(dl, *target, {&images, nullptr});
        check(first && second, "both frames drew");
        if (!first || !second) return;
        check(first->uploaded >= 256u * 256 * 4, std::format("the first frame uploads the image ({} bytes)", first->uploaded));
        check(second->uploaded < 256u * 256, std::format("the second does not ({} bytes)", second->uploaded));
        images.remove(big);
        render::DisplayList empty;
        check(gpu->render(empty, *target, {&images, nullptr}).has_value(), "a frame after the store dropped it");
    });

    add_case(suite, "render.vector.external-texture", mlibs::cts::Level::tolerance, [](Bench& bench) {  // an external texture the program made on the device is drawn like an image of its pixels
        rhi::Device* device = &bench.device;
        auto gpu = render::GpuRenderer::create(*device);
        if (!gpu) return;
        auto target = device->create(rhi::TextureDesc{rhi::Format::rgba8_unorm, W, H,
                                                      rhi::TextureUsage::color_target | rhi::TextureUsage::sampled, "test.target"});
        // A "video frame": a texture uploaded by the program, premultiplied.
        constexpr std::uint32_t fw = 12, fh = 9;
        std::vector<raster::Rgba8> px(fw * fh);
        for (std::uint32_t y = 0; y < fh; ++y)
            for (std::uint32_t x = 0; x < fw; ++x)
                px[y * fw + x] = {static_cast<std::uint8_t>(x * 20), static_cast<std::uint8_t>(y * 28), 90, 255};
        auto frame = device->create(rhi::TextureDesc{rhi::Format::rgba8_unorm, fw, fh, rhi::TextureUsage::sampled, "test.video"});
        check(target.has_value() && frame.has_value());
        if (!target || !frame) return;
        rhi::CommandList up;
        up.upload(*frame, rhi::Region{0, 0, fw, fh}, std::as_bytes(std::span(px)));
        check(device->submit(up).has_value());
        render::DisplayList dl;
        dl.fill_rect({0, 0, W, H}, geom::Color::white());
        dl.external_texture(42, {20.5f, 10, 96, 72}, 0.9f);
        render::GpuOptions o;
        o.background = geom::Color::white();
        o.external = [&](std::uint64_t id) -> std::optional<rhi::Texture> { return id == 42 ? std::optional(*frame) : std::nullopt; };
        auto report = gpu->render(dl, *target, {}, o);
        check(report.has_value() && report->external_skipped == 0);
        auto got = device->read(*target, rhi::Region{0, 0, W, H});
        // The CPU's draw_image of the same pixels, bilinear, is the reference.
        render::ImageStore images;
        const render::ImageRef ref = images.add(static_cast<int>(fw), static_cast<int>(fh), std::vector<raster::Rgba8>(px));
        render::DisplayList same;
        same.fill_rect({0, 0, W, H}, geom::Color::white());
        same.draw_image(ref, {0, 0, fw, fh}, {20.5f, 10, 96, 72}, render::Sampling::linear, 0.9f);
        raster::Surface cpu(static_cast<int>(W), static_cast<int>(H));
        render::CpuRenderer r;
        (void)r.render(same, cpu, {&images, nullptr}, {.scale = 1, .background = geom::Color::white()});
        check(got.has_value());
        if (!got) return;
        int worst = 0;
        for (std::size_t i = 0; i < got->size(); ++i)
            worst = std::max(worst, std::abs(std::to_integer<int>((*got)[i]) - static_cast<int>(cpu.bytes()[i])));
        check(worst <= 1, std::format("the external texture is {} levels from the CPU's image of its pixels", worst));
    });
}

}  // namespace vector_cases

namespace mix_cases {
// Required-device runs exercise the real GPU pipelines and read back pixels.
namespace render = mrender;
namespace raster = mrender::raster;
namespace geom = mlibs::geom;
namespace rhi = mlibs::rhi;
namespace {
constexpr std::uint32_t W = 128, H = 96;

render::Path contour() {
    render::Path path;
    path.move_to({63.25f, 8.5f}).cubic_to({112, 5}, {120, 80}, {80, 84})
        .line_to({11.5f, 70.25f}).quad_to({8, 30}, {63.25f, 8.5f}).close(); return path;
}
void compare(rhi::Device& device, render::GpuRenderer& gpu, rhi::Texture target,
             const render::DisplayList& list, render::ImageStore* images = nullptr) {
    raster::Surface reference(W, H); render::CpuRenderer cpu;
    const auto cr = cpu.render(list, reference, {images, nullptr});
    check_eq(cr.invalid_paints, std::size_t{0}); check_eq(cr.missing_images, std::size_t{0});
    const auto report = gpu.render(list, target, {images, nullptr});
    check(report.has_value(), report ? "" : report.error().message); if (!report) return;
    check_eq(report->invalid_paints, std::size_t{0}); check_eq(report->missing_images, std::size_t{0});
    const auto bytes = device.read(target, {0, 0, W, H});
    check(bytes.has_value()); if (!bytes) return;
    unsigned worst = 0, off = 0;
    for (std::uint32_t y = 0; y < H; ++y) for (std::uint32_t x = 0; x < W; ++x) {
        const auto a = reference.at(static_cast<int>(x), static_cast<int>(y));
        const auto* b = reinterpret_cast<const std::uint8_t*>(bytes->data()) + (y * W + x) * 4;
        const auto difference = static_cast<unsigned>(std::max({std::abs(a.r - b[0]), std::abs(a.g - b[1]), std::abs(a.b - b[2]), std::abs(a.a - b[3])}));
        worst = std::max(worst, difference); off += difference > 2 ? 1u : 0u;
    }
    // Leaf shading and coverage use the existing CPU/GPU contract. Mixture
    // fields accumulate in rgba16_float, then quantize to RGBA8 once; allow
    // two levels for that precision and the final device blend rounding.
    if (current) current->evidence("paint-mix", std::format("max {} /255, pixels beyond 2: {}", worst, off));
    check(worst <= 2); check_eq(off, 0u);
}
}
void add(Cases& suite) {
    add_case(suite, "render.paint-mix.lit-fields", mlibs::cts::Level::tolerance, [](Bench& bench) {  // gradient and differently lit image fields mix before a shared path and clip mask
        rhi::Device* device = &bench.device;
        auto gpu = render::GpuRenderer::create(*device); check(gpu.has_value()); if (!gpu) return;
        const auto target = device->create(rhi::TextureDesc{rhi::Format::rgba8_unorm, W, H, rhi::TextureUsage::color_target | rhi::TextureUsage::sampled});
        check(target.has_value()); if (!target) return;
        const std::array<render::GradientStop, 2> stops{{{0, geom::Color{0.9f, 0.1f, 0.2f, 0.4f}}, {1, geom::Color{0.1f, 0.9f, 0.2f, 0.9f}}}};
        render::Paint gradient; gradient.kind = render::Paint::Kind::gradient; gradient.gradient.start = {0, 0};
        gradient.gradient.end = {W, H}; gradient.gradient.stops = stops;
        render::ImageStore images;
        const auto image = images.add(2, 2, std::vector<raster::Rgba8>{{180, 120, 60, 255}, {40, 80, 160, 200}, {10, 30, 70, 100}, {20, 100, 40, 180}});
        const auto normal = images.add(2, 2, std::vector<raster::Rgba8>(4, raster::Rgba8{128, 128, 255, 255}));
        render::Material material; material.normal = normal; material.key = {0.7f, 0.4f, 1, 1};
        render::Paint picture; picture.kind = render::Paint::Kind::image; picture.image = image; picture.material = &material;
        picture.color = geom::Color::white(); picture.image_transform = geom::Affine::translate(7.25f, 3.5f) * geom::Affine::scale(55, 35);
        const auto plan = render::PreparedPaintMix::prepare(gradient, picture); check(plan.has_value()); if (!plan) return;
        for (double t : {0.0, 0.25, 0.5, 0.75, 1.0, 0.37}) {
            render::DisplayList list;
            list.push_clip({14, 9, 95, 72}, geom::CornerRadii::all(10));
            list.push_transform(geom::Affine::translate(1.25f, 2.5f));
            const auto paint = plan->record(t, list); check(paint.has_value()); if (!paint) continue;
            list.fill_path(contour(), render::FillRule::nonzero, *paint);
            list.pop_transform(); list.pop_clip();
            compare(*device, *gpu, *target, list, &images);
        }
        device->destroy(*target);
    });
    add_case(suite, "render.paint-mix.sixteen-leaves", mlibs::cts::Level::tolerance, [](Bench& bench) {  // sixteen distinct translucent leaves and one opaque mixture retain once-only coverage
        rhi::Device* device = &bench.device;
        auto gpu = render::GpuRenderer::create(*device); check(gpu.has_value()); if (!gpu) return;
        const auto target = device->create(rhi::TextureDesc{rhi::Format::rgba8_unorm, W, H, rhi::TextureUsage::color_target | rhi::TextureUsage::sampled});
        check(target.has_value()); if (!target) return;
        std::array<render::WeightedPaint, 16> terms;
        for (std::size_t i = 0; i < terms.size(); ++i) {
            const auto f = static_cast<float>(i) / 15;
            terms[i] = {render::Paint::solid({f, 1 - f, 0.7f, 0.2f + f * 0.7f}), 1.0f / 16};
        }
        render::Paint paint; paint.kind = render::Paint::Kind::mix; paint.mix = terms;
        render::DisplayList list; list.fill_path(contour(), render::FillRule::nonzero, paint);
        compare(*device, *gpu, *target, list);
        for (auto& term : terms) term.paint.color.a = 1;
        list.clear(); list.stroke_path(contour(), {.width = 5.5f, .join = render::LineJoin::round}, paint);
        compare(*device, *gpu, *target, list);
        device->destroy(*target);
    });
}

}  // namespace mix_cases

namespace bounds_cases {
// Capture is the region an effect reads; output bounds are where it may
// change its source. Check the latter against actual CPU/GPU pixels.

namespace render = mrender;
namespace raster = mrender::raster;
namespace geom = mlibs::geom;
namespace rhi = mlibs::rhi;

namespace {
constexpr int W = 192, H = 144;
constexpr geom::Rect layer{64, 48, 64, 48};

struct Case {
    std::string_view name;
    std::vector<render::EffectShape> shapes;
    float smoothness = 0, thickness = 12, blur = 0;
};

std::vector<Case> cases() {
    const render::EffectShape single{layer, geom::CornerRadii::all(8)};
    const std::vector<render::EffectShape> pair{
        {{64, 48, 28, 48}, geom::CornerRadii::all(8)}, {{100, 48, 28, 48}, geom::CornerRadii::all(8)}};
    return {{"single", {single}}, {"single smooth", {single}, 12}, {"pair smooth", pair, 12},
            {"eight overlapping", std::vector<render::EffectShape>(8, single), 12},
            {"thick frosted", pair, 12, 70, 18}, {"thin frosted", {single}, 0, 4, 18}};
}

std::vector<float> params(render::EffectRef ref, const Case& c) {
    const std::array<std::pair<std::string_view, float>, 5> values{{
        {"smoothness", c.smoothness}, {"thickness", c.thickness}, {"blur", c.blur}, {"tint_a", 0.6f}, {"adaptive", 0}}};
    return render::effects().params(ref, values);
}

geom::Rect scaled(geom::Rect r, float scale) { return {r.x * scale, r.y * scale, r.width * scale, r.height * scale}; }

geom::Rect geometry(const Case& c) {
    float left = layer.x, top = layer.y, right = layer.right(), bottom = layer.bottom();
    for (const auto& shape : c.shapes) {
        left = std::min(left, shape.rect.x);
        top = std::min(top, shape.rect.y);
        right = std::max(right, shape.rect.right());
        bottom = std::max(bottom, shape.rect.bottom());
    }
    return {left, top, right - left, bottom - top};
}

bool inside(geom::Rect r, geom::Point p, float reach) {
    return p.x >= r.x - reach && p.x < r.right() + reach && p.y >= r.y - reach && p.y < r.bottom() + reach;
}

void compare(std::span<const raster::Rgba8> source, std::span<const raster::Rgba8> result,
             const Case& c, float scale, float reach) {
    const int width = static_cast<int>(static_cast<float>(W) * scale);
    const int height = static_cast<int>(static_cast<float>(H) * scale);
    const auto bounds = scaled(geometry(c), scale);
    int outside = 0, escaped = 0, changed = 0, beyond_geometry = 0;
    for (int y = 0; y < height; ++y)
        for (int x = 0; x < width; ++x) {
            const auto i = static_cast<std::size_t>(y * width + x);
            const bool different = source[i] != result[i];
            const geom::Point p{static_cast<float>(x) + 0.5f, static_cast<float>(y) + 0.5f};
            // One logical pixel is a conservative allowance for the CPU and
            // shader's half-device-pixel glass coverage ramp.
            if (!inside(bounds, p, (reach + 1) * scale)) {
                ++outside;
                escaped += different;
            }
            changed += different;
            if (!inside(bounds, p, scale)) beyond_geometry += different;
        }
    check(outside > 1000, std::format("{} has substantial outside-source evidence", c.name));
    check(escaped == 0, std::format("{} scale {}: {} pixels outside output reach + AA differ from input", c.name, scale, escaped));
    check(changed > 50, std::format("{} actually runs the effect", c.name));
    if (c.name == "eight overlapping")
        check(beyond_geometry > 0, "smooth unions really generate pixels beyond geometry; zero reach would be false");
}

// The layer's own content extends outside the declared geometry, but within
// capture reach. It must survive: output reach describes newly written
// pixels, not a clip for existing source commands.
void scene(render::DisplayList& dl, render::EffectRef ref, const Case& c, bool effect) {
    dl.fill_rect({0, 0, W, H}, geom::Color::hex(0x243456));
    for (int x = 0; x < W; x += 8)
        dl.fill_rect({static_cast<float>(x), 0, 4, H}, geom::Color::hex(0xc07845));
    const auto p = params(ref, c);
    if (effect) dl.push_layer(1, render::BlendMode::normal, ref, p, layer, c.shapes);
    dl.fill_rect({60, 56, 3, 6}, geom::Color::hex(0x18bca1));
    dl.fill_rect({88, 70, 6, 5}, geom::Color::hex(0x152141));
    if (effect) dl.pop_layer();
}


}  // namespace

void add(Cases& suite) {
    add_case(suite, "render.effect.content-scopes", mlibs::cts::Level::tolerance, [](Bench& bench) {  // nested content scopes and scaled objects agree on actual CPU and GPU filter sizes
        rhi::Device* device = &bench.device;
        auto gpu=render::GpuRenderer::create(*device);check(gpu.has_value());if(!gpu)return;
        const auto blur=*render::effects().find("blur");
        for(float dpi:{1.f,2.f}) {
            const auto w=static_cast<std::uint32_t>(W*dpi),h=static_cast<std::uint32_t>(H*dpi);
            auto texture=device->create(rhi::TextureDesc{rhi::Format::rgba8_unorm,w,h,
                rhi::TextureUsage::color_target|rhi::TextureUsage::sampled,"test.content_scopes"});
            check(texture.has_value());if(!texture)return;
            std::array<std::vector<std::byte>,3> images;
            for(int variant=0;variant<3;++variant) {
                render::DisplayList list;
                if(variant!=2)list.push_transform(geom::Affine::translate(20,20)*geom::Affine::scale(2,2));
                for(float radius:{2.f,3.f}) {
                    const auto values=render::effects().params(blur,std::array{std::pair<std::string_view,float>{"radius",radius}});
                    const auto box=variant==0?geom::Rect{}:variant==1?geom::Rect{0,0,30,30}:geom::Rect{20,20,60,60};
                    list.push_layer(1,render::BlendMode::normal,blur,values,box,{},
                        variant==0?render::LayerBoundsMode::content:render::LayerBoundsMode::declared);
                }
                list.fill_rect(variant==2?geom::Rect{30,30,20,20}:geom::Rect{5,5,10,10},geom::Color::white());
                list.pop_layer();list.pop_layer();if(variant!=2)list.pop_transform();
                const auto report=gpu->render(list,*texture,{}, {.scale=dpi});check(report && report->effects_skipped==0);
                if(!report)return;
                const auto bytes=device->read(*texture,{0,0,w,h});check(bytes.has_value());if(!bytes)return;
                images[static_cast<std::size_t>(variant)].assign(bytes->begin(),bytes->end());
                raster::Surface reference(static_cast<int>(w),static_cast<int>(h));render::CpuRenderer cpu;
                const auto cpu_report=cpu.render(list,reference,{}, {.scale=dpi});check(cpu_report.effects_skipped==0);
                const auto expected=std::as_bytes(reference.pixels());int worst=0;
                for(std::size_t i=0;i<expected.size();++i)worst=std::max(worst,std::abs(std::to_integer<int>(expected[i])-std::to_integer<int>((*bytes)[i])));
                check(worst<=2,std::format("DPI {} variant {}: two nested filter roundings differ by at most two levels, got {}",dpi,variant,worst));
            }
            for(std::size_t variant=1;variant<3;++variant) {
                int worst=0;for(std::size_t i=0;i<images[0].size();++i)
                    worst=std::max(worst,std::abs(std::to_integer<int>(images[0][i])-std::to_integer<int>(images[variant][i])));
                check(worst<=2,"GPU automatic, declared and flattened captures describe the same picture");
            }
            device->destroy(*texture);
        }
    });
    add_case(suite, "render.effect.output-bounds", mlibs::cts::Level::semantic, [](Bench& bench) {  // real GPU glass preserves source outside output bounds with single and smooth grouped shapes
        rhi::Device* device = &bench.device;
        auto gpu = render::GpuRenderer::create(*device);
        check(gpu.has_value(), gpu ? "" : gpu.error().message);
        if (!gpu) return;
        auto texture = device->create(rhi::TextureDesc{rhi::Format::rgba8_unorm, W, H,
            rhi::TextureUsage::color_target | rhi::TextureUsage::sampled, "test.output_bounds"});
        check(texture.has_value());
        if (!texture) return;
        const auto ref = render::effects().find("liquid_glass");
        check(ref.has_value());
        if (!ref) return;
        for (const auto& c : cases()) {
            std::array<std::vector<raster::Rgba8>, 2> images;
            bool complete = true;
            for (int variant = 0; variant < 2; ++variant) {
                render::DisplayList dl;
                scene(dl, *ref, c, variant != 0);
                const auto report = gpu->render(dl, *texture, {}, {.scale = 1, .background = geom::Color::transparent()});
                check(report.has_value(), report ? "" : report.error().message);
                if (!report) { complete = false; break; }
                check(report->effects_skipped == 0, "real shader path runs");
                const auto bytes = device->read(*texture, {0, 0, W, H});
                check(bytes.has_value(), bytes ? "" : bytes.error().message);
                if (!bytes) { complete = false; break; }
                images[static_cast<std::size_t>(variant)].resize(W * H);
                std::memcpy(images[static_cast<std::size_t>(variant)].data(), bytes->data(), W * H * 4);
            }
            if (!complete) continue;
            const auto p = params(*ref, c);
            compare(images[0], images[1], c, 1, *render::effects().output_reach(*ref, p));
            check(images[0][56 * W + 60] == images[1][56 * W + 60], "source command outside geometry survives output-reach declaration");
        }
    });
}

}  // namespace bounds_cases

Cases suite() {
    Cases s;
    graph_cases::add(s);
    vector_cases::add(s);
    mix_cases::add(s);
    bounds_cases::add(s);
    return s;
}

}  // namespace

rhi::ShaderFormats shader_formats() { return render::gpu_shader_formats(); }

std::vector<std::string> cases() {
    std::vector<std::string> out;
    for (const Listed& one : suite()) out.push_back(one.id);
    return out;
}

void declare(rhi::Device& device, mlibs::cts::Against who, Options options, std::source_location at) {
    if (who.subject.empty()) who.subject = device.caps().device;
    Bench bench{device, std::move(options)};
    Cases all = suite();
    mlibs::cts::against(
        std::move(who),
        [&bench, &all, at] {
            for (Listed& one : all)
                mlibs::cts::declare({.id = std::move(one.id), .contract = "mrender@1", .level = one.level, .needs = {},
                                     .body = [&bench, body = std::move(one.body)](mlibs::cts::Check& c) {
                                         current = &c;
                                         running = &bench;
                                         body(bench);
                                         current = nullptr;
                                         running = nullptr;
                                     }},
                                    at);
        },
        at);
}

}  // namespace mrender::cts
