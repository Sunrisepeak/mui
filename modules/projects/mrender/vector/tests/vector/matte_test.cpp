// Track mattes on the CPU reference (mrender.display's PushMatte): content drawn through another drawing's alpha or
// luminance, each inverted too — every pixel the coverage raster::matte_coverage gives, composited source-over; the
// matte draws nothing of its own and owns no pixel (frame.at); bands drawn at once give the serial bytes and ids.
import std;
import mlibs.geom;
import mlibs.image;
import mlibs.memory;
import mlibs.testing;
import mrender.raster;
import mrender.vector;
import mrender.vector.svg;
import mcpplibs.mtest;

using namespace mlibs::testing;
using namespace mcpplibs::mtest;
namespace render = mrender;
namespace geom = mlibs::geom;
namespace raster = mrender::raster;

namespace {

constexpr int width = 96, height = 64;

constexpr std::array modes{render::MatteMode::alpha, render::MatteMode::alpha_inverted, render::MatteMode::luminance,
                           render::MatteMode::luminance_inverted};

raster::Matte raster_mode(render::MatteMode mode) { return static_cast<raster::Matte>(mode); }

// Three cells of a matte drawn over the left 72 columns: opaque white, translucent white, opaque red; nothing beyond.
// The content is an opaque blue over the whole surface, the backdrop a translucent green.
const geom::Color backdrop{0.1f, 0.6f, 0.2f, 0.75f};
const geom::Color content{0.15f, 0.3f, 0.9f, 1};
const std::array<geom::Color, 3> cells{geom::Color{1, 1, 1, 1}, geom::Color{1, 1, 1, 0.5f}, geom::Color{1, 0, 0, 1}};

void matte_scene(render::DisplayList& dl, render::MatteMode mode) {
    dl.fill_rect({0, 0, width, height}, backdrop);
    dl.push_matte(mode);
    for (std::size_t cell = 0; cell < cells.size(); ++cell) dl.fill_rect({static_cast<float>(cell) * 24, 0, 24, height}, cells[cell]);
    dl.matte_content();
    dl.begin_node(7);
    dl.fill_rect({0, 0, width, height}, content);
    dl.end_node();
    dl.pop_matte();
}

raster::Surface draw(const render::DisplayList& list, render::CpuRenderer& renderer, render::CpuOptions options = {}) {
    raster::Surface pixels(width, height);
    options.object_ids = true;
    const auto report = renderer.render(list, pixels, {}, options);
    expect(list.balanced() && report.invalid_paints == 0);
    return pixels;
}

// What the reference composites at a pixel: `over` scaled by `coverage`, source-over `under`.
raster::Rgba8 expected(raster::Rgba8 under, raster::Rgba8 over, std::uint32_t coverage) {
    const raster::Rgba8 scaled = raster::scaled_scalar(over, coverage);
    return raster::over_scalar(under, scaled);
}

// A pool for tests: one thread per task, so bands really run at the same time.
struct Threads final : render::Parallel {
    void run(std::size_t count, mlibs::memory::FunctionRef<void(std::size_t)> body) override {
        std::vector<std::jthread> threads;
        for (std::size_t i = 0; i < count; ++i) threads.emplace_back([&body, i] { body(i); });
    }
};

std::expected<std::vector<std::uint8_t>, std::string> png(std::span<const std::uint8_t> rgba, int picture_width, int picture_height) {
    return mlibs::image::encode_png({rgba.data(), picture_width, picture_height, picture_width * 4, mlibs::image::Alpha::premultiplied});
}

render::Paint linear(geom::Point from, geom::Point to, std::span<const render::GradientStop> stops) {
    render::Paint paint;
    paint.kind = render::Paint::Kind::gradient;
    paint.gradient.kind = render::GradientKind::linear;
    paint.gradient.start = from;
    paint.gradient.end = to;
    paint.gradient.stops = stops;
    return paint;
}

}  // namespace

static UTest cases{"render.matte", [] {
    "the coverage of a matte pixel: alpha, luma x alpha, and each inverted"_test = [] {
        const raster::Rgba8 white{255, 255, 255, 255}, half{128, 128, 128, 128}, red{255, 0, 0, 255}, none{};
        expect(eq(raster::matte_coverage(white, raster::Matte::luminance), 255));
        expect(eq(raster::matte_coverage(white, raster::Matte::alpha), 255));
        expect(eq(raster::matte_coverage(half, raster::Matte::alpha), 128));
        expect(eq(raster::matte_coverage(half, raster::Matte::luminance), 128));  // premultiplied: luma x alpha
        expect(eq(raster::matte_coverage(red, raster::Matte::luminance), 54));    // 0.2125 of 255
        expect(eq(raster::matte_coverage(raster::Rgba8{0, 255, 0, 255}, raster::Matte::luminance), 182));
        expect(eq(raster::matte_coverage(raster::Rgba8{0, 0, 255, 255}, raster::Matte::luminance), 18));
        expect(eq(raster::matte_coverage(red, raster::Matte::alpha_inverted), 0));
        expect(eq(raster::matte_coverage(red, raster::Matte::luminance_inverted), 201));
        expect(eq(raster::matte_coverage(none, raster::Matte::alpha_inverted), 255));
        expect(eq(raster::matte_coverage(none, raster::Matte::luminance_inverted), 255));
        // Luminance never exceeds alpha (premultiplied channels do not).
        for (std::uint32_t alpha = 0; alpha < 256; alpha += 17)
            expect(raster::matte_coverage(raster::Rgba8{static_cast<std::uint8_t>(alpha), static_cast<std::uint8_t>(alpha),
                                                        static_cast<std::uint8_t>(alpha), static_cast<std::uint8_t>(alpha)},
                                          raster::Matte::luminance) == alpha);
    };

    "each mode composites the content by the matte's coverage, pixel for pixel"_test = [] {
        const raster::Rgba8 under = raster::premultiply(backdrop), over = raster::premultiply(content);
        for (const render::MatteMode mode : modes) {
            render::DisplayList dl;
            matte_scene(dl, mode);
            render::CpuRenderer renderer;
            const raster::Surface pixels = draw(dl, renderer);
            for (int cell = 0; cell < 4; ++cell) {
                const raster::Rgba8 matte = cell < 3 ? raster::premultiply(cells[static_cast<std::size_t>(cell)]) : raster::Rgba8{};
                const std::uint32_t coverage = raster::matte_coverage(matte, raster_mode(mode));
                const raster::Rgba8 want = expected(under, over, coverage);
                const int x = cell * 24 + 12;
                expect(pixels.at(x, 30) == want) << std::format("mode {}, cell {}", static_cast<int>(mode), cell);
                // The pixel is the content's where at least half of it shows; the backdrop's (no node) elsewhere.
                expect(eq(renderer.object_at(x, 30, width), coverage >= 128 ? 7u : 0u)) << std::format("mode {}, cell {}", static_cast<int>(mode), cell);
            }
        }
    };

    "a matte with no content draws nothing; one inside a layer and a clip, nested in another's content"_test = [] {
        render::DisplayList bare, plain;
        bare.fill_rect({0, 0, width, height}, backdrop);
        plain.fill_rect({0, 0, width, height}, backdrop);
        bare.push_matte(render::MatteMode::alpha_inverted);
        bare.fill_rect({10, 10, 40, 40}, content);
        bare.pop_matte();
        render::CpuRenderer a, b;
        expect(eq(draw(bare, a).hash(), draw(plain, b).hash()));

        // An outer alpha matte (the left half) whose content is an inner luminance-inverted matte (the top half) of
        // the blue, under a clip and a half layer: blue shows where left and not top, within the clip.
        render::DisplayList nested;
        nested.fill_rect({0, 0, width, height}, geom::Color::white());
        nested.push_clip({4, 4, 88, 56});
        nested.push_layer(0.5f);
        nested.push_matte(render::MatteMode::alpha);
        nested.fill_rect({0, 0, 48, height}, geom::Color::black());
        nested.matte_content();
        nested.push_matte(render::MatteMode::luminance_inverted);
        nested.fill_rect({0, 0, width, 32}, geom::Color::white());
        nested.matte_content();
        nested.fill_rect({0, 0, width, height}, content);
        nested.pop_matte();
        nested.pop_matte();
        nested.pop_layer();
        nested.pop_clip();
        render::CpuRenderer c;
        const raster::Surface pixels = draw(nested, c);
        const raster::Rgba8 white{255, 255, 255, 255};
        const raster::Rgba8 shown = raster::over_scalar(white, raster::scaled_scalar(raster::premultiply(content), 128));
        expect(pixels.at(20, 48) == shown);   // left, bottom: through both
        expect(pixels.at(20, 16) == white);   // top: the inner matte hides it
        expect(pixels.at(70, 48) == white);   // right: the outer matte hides it
        expect(pixels.at(2, 48) == white);    // outside the clip
    };

    if constexpr (threads) "bands drawn at the same time give the serial bytes and ids; a frame drawn again the same"_test = [] {
        Threads pool;
        for (const render::MatteMode mode : modes) {
            render::DisplayList dl;
            matte_scene(dl, mode);
            render::CpuRenderer serial, parallel;
            const raster::Surface one = draw(dl, serial);
            const raster::Surface two = draw(dl, parallel, {.parallel = &pool, .rows_per_task = 8});
            expect(std::ranges::equal(one.bytes(), two.bytes()));
            expect(std::ranges::equal(serial.object_ids(), parallel.object_ids()));
            expect(eq(draw(dl, serial).hash(), one.hash()));
        }
    };

    "as SVG: alpha and luminance mattes are masks, an inverted one an island of the reference's pixels"_test = [] {
        for (const render::MatteMode mode : modes) {
            render::DisplayList dl;
            matte_scene(dl, mode);
            const auto picture = render::svg::write(dl, {}, {.view = {0, 0, width, height}, .encode_png = png});
            expect(fatal(picture.has_value()));
            const bool inverted = mode == render::MatteMode::alpha_inverted || mode == render::MatteMode::luminance_inverted;
            if (inverted) {
                expect(eq(picture->report.islands.size(), std::size_t{1}));
                expect(picture->report.islands.front().why == render::svg::Why::matte);
                expect(picture->text.contains(R"(data-island="matte")"));
                expect(!picture->text.contains("<mask"));
            } else {
                expect(picture->report.islands.empty());
                expect(picture->text.contains(mode == render::MatteMode::alpha ? "mask-type:alpha" : "mask-type:luminance"));
                expect(picture->text.contains(R"svg(<g mask="url(#m)svg"));
                expect(picture->text.find("</mask>") < picture->text.find(R"(data-node="7")"));
            }
        }
        // A matte with no content: a mask nothing is drawn through.
        render::DisplayList bare;
        bare.push_matte();
        bare.fill_rect({0, 0, 8, 8}, geom::Color::white());
        bare.pop_matte();
        const auto picture = render::svg::write(bare, {}, {.view = {0, 0, width, height}});
        expect(picture && picture->text.contains("</mask>") && !picture->text.contains("url(#m"));
    };

    "the four modes side by side, the picture of the README"_test = [] {
        // Each panel: a checkered backdrop, a matte of a soft disc and a bar (white fading to clear, and a bar of
        // three colours), a content of a diagonal gradient.
        constexpr int panel = 128, gap = 8;
        constexpr int picture_width = 4 * panel + 5 * gap, picture_height = panel + 2 * gap;
        render::DisplayList dl;
        dl.fill_rect({0, 0, picture_width, picture_height}, geom::Color::hex(0x0f172a));
        const std::array disc{render::GradientStop{0, geom::Color{1, 1, 1, 1}}, render::GradientStop{0.6f, geom::Color{1, 1, 1, 1}},
                              render::GradientStop{1, geom::Color{1, 1, 1, 0}}};
        const std::array colours{render::GradientStop{0, geom::Color::hex(0xf97316)}, render::GradientStop{0.5f, geom::Color::hex(0xec4899)},
                                 render::GradientStop{1, geom::Color::hex(0x6366f1)}};
        for (std::size_t index = 0; index < modes.size(); ++index) {
            const float x = static_cast<float>(gap + static_cast<int>(index) * (panel + gap)), y = gap;
            for (int row = 0; row < 8; ++row)
                for (int column = 0; column < 8; ++column)
                    dl.fill_rect({x + static_cast<float>(column * 16), y + static_cast<float>(row * 16), 16, 16},
                                 (row + column) % 2 ? geom::Color::hex(0x334155) : geom::Color::hex(0x1e293b));
            dl.push_matte(modes[index]);
            render::Paint soft;
            soft.kind = render::Paint::Kind::gradient;
            soft.gradient.kind = render::GradientKind::radial;
            soft.gradient.start = soft.gradient.end = {x + 64, y + 52};
            soft.gradient.radius = 44;
            soft.gradient.stops = disc;
            render::Path circle;
            circle.add_circle({x + 64, y + 52}, 44);
            dl.fill_path(circle, render::FillRule::nonzero, soft);
            dl.fill_rect({x + 12, y + 102, 34, 16}, geom::Color{1, 1, 1, 1});
            dl.fill_rect({x + 47, y + 102, 34, 16}, geom::Color{0.5f, 0.5f, 0.5f, 1});
            dl.fill_rect({x + 82, y + 102, 34, 16}, geom::Color{1, 0, 0, 1});
            dl.matte_content();
            dl.fill_rect({x, y, panel, panel}, linear({x, y}, {x + panel, y + panel}, colours));
            dl.pop_matte();
        }
        render::CpuRenderer renderer;
        raster::Surface pixels(picture_width, picture_height);
        (void)renderer.render(dl, pixels, {});
        // Alpha: the disc's centre shows the content; inverted: the backdrop's checker.
        const raster::Rgba8 centre_alpha = pixels.at(gap + 64, gap + 52), centre_inverted = pixels.at(2 * gap + panel + 64, gap + 52);
        expect(centre_alpha.r > 200 || centre_alpha.b > 200);
        expect(centre_inverted == raster::premultiply(geom::Color::hex(0x334155)) || centre_inverted == raster::premultiply(geom::Color::hex(0x1e293b)));
        const auto dir = scratch_dir("render-matte");
        expect(mlibs::image::save_png(dir / "matte.png", {reinterpret_cast<const std::uint8_t*>(pixels.pixels().data()), picture_width, picture_height,
                                                          picture_width * 4, mlibs::image::Alpha::premultiplied})
                   .has_value());
        std::println("    {:016x}  ({})", pixels.hash(), (dir / "matte.png").generic_string());
    };
}};
