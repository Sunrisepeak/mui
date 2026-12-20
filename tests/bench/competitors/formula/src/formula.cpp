// hanim's side of py/formula.py: x² + 1 → x³ + 1, the two formulas set by mlibs.text in Latin Modern Math, matched by
// structure (hanim.math) and morphed over one second, drawn frame after frame at 60 frames a second into an
// 854 × 480 surface by mrender's CPU renderer on one thread — what Manim's Cairo renderer does with
// TransformMatchingTex at the same size, the formula as wide. The clock runs round a frame: sought, recorded, drawn.
// Setting and matching the formulas and preparing the program is timed apart (`setup_ms`, warm). Writes the scene for
// Manim (DIR/formula-morph.json) and frame 30, straight RGBA, as DIR/formula-morph.hanim.rgba.
//
//   omui-bench-formula --out DIR [--runs N]      one JSON line
import std;
import mcpplibs.cmdline;
import hanim;
import hanim.math;
import hanim.render.vector;
import mlibs.geom;
import mlibs.text;
import mlibs.text.harfbuzz;
import mrender.raster;
import mrender.vector;

namespace {

constexpr int width = 854, height = 480, rate = 60, frames = 60;
constexpr double size = 96;  // pixels an em

struct Played {
    hanim::Engine engine;
    hanim::PreparedProgram plan;
    hanim::PlaybackRef playback;
    hanim::vector_render::PreparedVectorProgram drawing;
    double formula_width = 0;
};

std::expected<Played, std::string> play(const hanim::math::FormulaFont& font) {
    const auto set = [&](std::string_view latex) { return hanim::math::typeset(latex, font, {.size = size, .origin = {0, 0}, .ink = {1, 1, 1, 1}, .outline = 0}); };
    auto from = set("x^2 + 1"), to = set("x^3 + 1");
    if (!from || !to) return std::unexpected(std::string("a formula was not set"));
    // Centred on the frame, as Manim centres a formula.
    const double across = from->layout.width, up = from->layout.ascent - from->layout.descent;
    const hanim::Vec2 origin{(width - across) / 2, (height + up) / 2};
    auto pair = hanim::math::match(hanim::math::placed_at(std::move(*from), origin), hanim::math::placed_at(std::move(*to), origin));
    if (!pair) return std::unexpected(std::string("the formulas were not matched"));
    auto engine = hanim::Engine::make();
    if (!engine) return std::unexpected(engine.error().text());
    auto start = engine->create_object(pair->from);
    auto end = engine->create_object(pair->to);
    if (!start || !end) return std::unexpected(std::string("the objects were not made"));
    auto plan = engine->prepare(hanim::anim::morph(*start, *end).duration(hanim::seconds(1)).easing(hanim::ease::linear));
    if (!plan) return std::unexpected(plan.error().text());
    auto drawing = hanim::vector_render::PreparedVectorProgram::bind(*plan);
    if (!drawing) return std::unexpected(drawing.error().text());
    auto playback = engine->play(*plan);
    if (!playback) return std::unexpected(playback.error().text());
    if (auto paused = engine->pause(*playback); !paused) return std::unexpected(paused.error().text());
    return Played{std::move(*engine), std::move(*plan), *playback, std::move(*drawing), across};
}

}  // namespace

int main(int argc, char** argv) {
    using mcpplibs::cmdline::App, mcpplibs::cmdline::Option;
    const auto line = App("omui-bench-formula")
        .description("hanim playing the formula animation Manim plays")
        .option(Option("out").takes_value().value_name("DIR").help("where the scene for Manim and frame 30 go"))
        .option(Option("runs").value_type<int>().help("passes over the 60 frames, after one to warm up (default 3)"));
    auto parsed = line.parse(argc, argv);
    if (!parsed) {
        if (!parsed.error().is_error()) return 0;
        std::println(std::cerr, "omui-bench-formula: {}", parsed.error().message);
        return 2;
    }
    const std::filesystem::path out = parsed->value("out").value_or("");
    if (out.empty()) {
        std::println(std::cerr, "omui-bench-formula: --out DIR (omui-bench-formula --help)");
        return 2;
    }
    const int runs = std::max(1, parsed->value_as<int>("runs").value_or(3));
    std::filesystem::create_directories(out);
    mlibs::text::FontCollection fonts{mlibs::text::harfbuzz::shaper()};
    const auto file = mlibs::text::FontCollection::default_file("latinmodern-math.otf");
    const auto face = file ? fonts.add_file(*file) : std::expected<mlibs::text::FaceId, std::string>(std::unexpected(std::string("no latinmodern-math.otf beside the program")));
    if (!face) {
        std::println(std::cerr, "omui-bench-formula: {}", face.error());
        return 1;
    }
    using clock = std::chrono::steady_clock;
    const auto spent = [](clock::time_point from, clock::time_point to) { return std::chrono::duration<double, std::milli>(to - from).count(); };
    std::vector<double> setups;
    std::optional<Played> played;
    for (int pass = 0; pass < 1 + runs; ++pass) {
        const auto begun = clock::now();
        auto made = play({&fonts, *face});
        if (!made) {
            std::println(std::cerr, "omui-bench-formula: {}", made.error());
            return 1;
        }
        if (pass > 0) setups.push_back(spent(begun, clock::now()));
        played.emplace(std::move(*made));
    }
    {
        std::ofstream scene(out / "formula-morph.json", std::ios::binary);
        scene << std::format(R"({{"from_parts":["x^2","+","1"],"to_parts":["x^3","+","1"],"width":{},"height":{},"rate":{},"frames":{},"formula_width":{:.3f}}})", width,
                             height, rate, frames, played->formula_width);
    }
    const auto needs = played->drawing.requirements();
    std::vector<mlibs::geom::Affine> world(needs.buffers.world_transforms);
    std::vector<float> parameters(needs.buffers.backend_parameters);
    std::vector<mlibs::geom::Rect> layers(needs.buffers.effect_layers), bounds(needs.tracks + needs.scopes);
    std::vector<std::size_t> members(needs.scopes), order(needs.tracks), stack(needs.scope_depth);
    mrender::DisplayList list, staging;
    mrender::CpuRenderer renderer;
    mrender::raster::Surface surface(width, height);
    std::vector<double> times;
    for (int pass = 0; pass < 1 + runs; ++pass)
        for (int frame = 0; frame < frames; ++frame) {
            const auto begun = clock::now();
            if (!played->engine.seek(played->playback, hanim::seconds(static_cast<double>(frame) / rate))) return 1;
            const auto now = played->engine.program_frame(played->playback);
            if (!now) return 1;
            list.clear();
            if (!played->drawing.record(now->scene, list, {{&staging, world, parameters, layers}, bounds, members, order, stack})) return 1;
            const auto report = renderer.render(list, surface, {}, {.background = mlibs::geom::Color{0, 0, 0, 1}});
            if (report.invalid_paints != 0) return 1;
            if (pass > 0) times.push_back(spent(begun, clock::now()));
            if (pass == 0 && frame == 30) {
                const auto bytes = surface.bytes();
                std::ofstream(out / "formula-morph.hanim.rgba", std::ios::binary).write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
            }
        }
    std::ranges::sort(times);
    std::ranges::sort(setups);
    const auto at = [&](double percent) { return times[std::min(times.size() - 1, static_cast<std::size_t>(std::ceil(percent / 100 * times.size())) - 1)]; };
    double sum = 0;
    for (const double one : times) sum += one;
    std::println(R"({{"scene":"formula-morph","frames":{},"median_ms":{:.3f},"p95_ms":{:.3f},"mean_ms":{:.3f},"setup_ms":{:.3f}}})", times.size(), at(50), at(95),
                 sum / static_cast<double>(times.size()), setups[setups.size() / 2]);
    return 0;
}
