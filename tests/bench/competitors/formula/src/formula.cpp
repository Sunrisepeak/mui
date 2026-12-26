// hanim's side of py/formula.py: x² + 1 → x³ + 1, the two formulas set by mlibs.text in Latin Modern Math, matched by
// structure (hanim.math) and morphed over one second, drawn frame after frame at 60 frames a second into an
// 854 × 480 surface by mrender's CPU renderer on one thread — what Manim's Cairo renderer does with
// TransformMatchingTex at the same size, the formula as wide. The clock runs round a frame: sought, recorded, drawn.
// Setting and matching the formulas and preparing the program is timed apart (`setup_ms`, warm). Writes the scene for
// Manim (DIR/formula-morph.json) and frame 30, straight RGBA, as DIR/formula-morph.hanim.rgba.
//
// Then ten segments (EV7), each one formula morphed into another the same way — scripts, a fraction, an exponential,
// a sum, a radical, a square expanded, an integral, an identity, a derivative — one line, `formula-segments`: every
// frame of the ten, and each segment's median (`segment_<n>_median_ms`). Their scenes for Manim go to
// DIR/formula-segments.json.
//
// With --corpus FILE --mathjax JSONL (js/mathjax.mjs: each formula's SVG and box from MathJax), the corpus's pictures
// beside MathJax's (EV7) instead: each formula set by mlibs.text in Latin Modern Math and drawn at 48 pixels an em,
// MathJax's SVG drawn at the same size on the same baseline (its TeX fonts), each picture's ink (coverage of half or
// more) compared — the share of either picture's ink that the other has within two pixels (0.04 em) — one line,
// `formula-corpus`; with --sheet DIR,
// the pictures overlaid forty to a sheet (DIR/formula-corpus-<n>.png: ours blue, MathJax's red, both black).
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
import showcase.bench.formula;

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

// Ten segments: each one formula morphed into another, and the parts Manim's TransformMatchingTex matches by.
struct Segment {
    std::string_view from, to;
    std::vector<std::string_view> from_parts, to_parts;
};
const std::vector<Segment>& segments() {
    static const std::vector<Segment> all{
        {"x^2 + 1", "x^3 + 1", {"x^2", "+", "1"}, {"x^3", "+", "1"}},
        {"a^2 + b^2", "c^2", {"a^2", "+", "b^2"}, {"c^2"}},
        {"\\frac{a}{b}", "\\frac{a + 1}{b}", {"\\frac{a}{b}"}, {"\\frac{a + 1}{b}"}},
        {"e^{i\\pi} + 1", "0", {"e^{i\\pi}", "+", "1"}, {"0"}},
        {"\\sum_{i=1}^{n} i", "\\frac{n(n+1)}{2}", {"\\sum_{i=1}^{n}", "i"}, {"\\frac{n(n+1)}{2}"}},
        {"\\sqrt{x}", "x^{1/2}", {"\\sqrt{x}"}, {"x^{1/2}"}},
        {"(a + b)^2", "a^2 + 2ab + b^2", {"(a + b)^2"}, {"a^2", "+", "2ab", "+", "b^2"}},
        {"\\int_0^1 x \\, dx", "\\frac{1}{2}", {"\\int_0^1", "x \\, dx"}, {"\\frac{1}{2}"}},
        {"\\sin^2\\theta + \\cos^2\\theta", "1", {"\\sin^2\\theta", "+", "\\cos^2\\theta"}, {"1"}},
        {"f(x) = x^2", "f'(x) = 2x", {"f(x)", "=", "x^2"}, {"f'(x)", "=", "2x"}},
    };
    return all;
}

std::expected<Played, std::string> play(const hanim::math::FormulaFont& font, std::string_view from_latex = "x^2 + 1", std::string_view to_latex = "x^3 + 1") {
    const auto set = [&](std::string_view latex) { return hanim::math::typeset(latex, font, {.size = size, .origin = {0, 0}, .ink = {1, 1, 1, 1}, .outline = 0}); };
    auto from = set(from_latex), to = set(to_latex);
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
        .option(Option("runs").value_type<int>().help("passes over the 60 frames, after one to warm up (default 3)"))
        .option(Option("corpus").takes_value().value_name("FILE").help("the corpus's pictures beside MathJax's instead: its formulas, one a line"))
        .option(Option("mathjax").takes_value().value_name("JSONL").help("with --corpus: MathJax's answers (js/mathjax.mjs)"))
        .option(Option("sheet").takes_value().value_name("DIR").help("with --corpus: the pictures overlaid, forty a sheet"));
    auto parsed = line.parse(argc, argv);
    if (!parsed) {
        if (!parsed.error().is_error()) return 0;
        std::println(std::cerr, "omui-bench-formula: {}", parsed.error().message);
        return 2;
    }
    const std::filesystem::path out = parsed->value("out").value_or("");
    const std::filesystem::path corpus_file = parsed->value("corpus").value_or("");
    if (out.empty() && corpus_file.empty()) {
        std::println(std::cerr, "omui-bench-formula: --out DIR (omui-bench-formula --help)");
        return 2;
    }
    const int runs = std::max(1, parsed->value_as<int>("runs").value_or(3));
    if (!out.empty()) std::filesystem::create_directories(out);
    mlibs::text::FontCollection fonts{mlibs::text::harfbuzz::shaper()};
    const auto file = mlibs::text::FontCollection::default_file("latinmodern-math.otf");
    const auto face = file ? fonts.add_file(*file) : std::expected<mlibs::text::FaceId, std::string>(std::unexpected(std::string("no latinmodern-math.otf beside the program")));
    if (!face) {
        std::println(std::cerr, "omui-bench-formula: {}", face.error());
        return 1;
    }
    if (!corpus_file.empty())
        return showcase::bench::formula::corpus_beside_mathjax(corpus_file, parsed->value("mathjax").value_or(""), parsed->value("sheet").value_or(""), {&fonts, *face});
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
    const auto at = [](const std::vector<double>& sorted, double percent) {
        return sorted[std::min(sorted.size() - 1, static_cast<std::size_t>(std::ceil(percent / 100 * sorted.size())) - 1)];
    };
    const auto mean = [](const std::vector<double>& values) {
        double sum = 0;
        for (const double one : values) sum += one;
        return sum / static_cast<double>(values.size());
    };
    std::println(R"({{"scene":"formula-morph","frames":{},"median_ms":{:.3f},"p95_ms":{:.3f},"mean_ms":{:.3f},"setup_ms":{:.3f}}})", times.size(), at(times, 50),
                 at(times, 95), mean(times), setups[setups.size() / 2]);

    // The ten segments, each played as the first was: every frame of each pass after the first, timed.
    std::string scenes = "[", each;
    std::vector<double> all;
    for (std::size_t index = 0; index < segments().size(); ++index) {
        const auto& segment = segments()[index];
        auto made = play({&fonts, *face}, segment.from, segment.to);
        if (!made) {
            std::println(std::cerr, "omui-bench-formula: segment {}: {}", index + 1, made.error());
            return 1;
        }
        const auto quoted = [](const std::vector<std::string_view>& parts) {
            std::string out = "[";
            for (const auto part : parts) {
                out += out.size() > 1 ? ",\"" : "\"";
                for (const char c : part) out += c == '\\' ? std::string("\\\\") : std::string(1, c);
                out += '"';
            }
            return out + "]";
        };
        scenes += std::format("{}{{\"from_parts\":{},\"to_parts\":{},\"formula_width\":{:.3f}}}", index ? "," : "", quoted(segment.from_parts),
                              quoted(segment.to_parts), made->formula_width);
        const auto segment_needs = made->drawing.requirements();
        std::vector<mlibs::geom::Affine> segment_world(segment_needs.buffers.world_transforms);
        std::vector<float> segment_parameters(segment_needs.buffers.backend_parameters);
        std::vector<mlibs::geom::Rect> segment_layers(segment_needs.buffers.effect_layers), segment_bounds(segment_needs.tracks + segment_needs.scopes);
        std::vector<std::size_t> segment_members(segment_needs.scopes), segment_order(segment_needs.tracks), segment_stack(segment_needs.scope_depth);
        std::vector<double> spent_here;
        for (int pass = 0; pass < 1 + runs; ++pass)
            for (int frame = 0; frame < frames; ++frame) {
                const auto begun = clock::now();
                if (!made->engine.seek(made->playback, hanim::seconds(static_cast<double>(frame) / rate))) return 1;
                const auto now = made->engine.program_frame(made->playback);
                if (!now) return 1;
                list.clear();
                if (!made->drawing.record(now->scene, list,
                                          {{&staging, segment_world, segment_parameters, segment_layers}, segment_bounds, segment_members, segment_order, segment_stack}))
                    return 1;
                const auto report = renderer.render(list, surface, {}, {.background = mlibs::geom::Color{0, 0, 0, 1}});
                if (report.invalid_paints != 0) return 1;
                if (pass > 0) spent_here.push_back(spent(begun, clock::now()));
            }
        all.insert(all.end(), spent_here.begin(), spent_here.end());
        std::ranges::sort(spent_here);
        each += std::format(",\"segment_{}_median_ms\":{:.3f}", index + 1, at(spent_here, 50));
    }
    std::ofstream(out / "formula-segments.json", std::ios::binary)
        << std::format(R"({{"width":{},"height":{},"rate":{},"frames":{},"segments":{}]}})", width, height, rate, frames, scenes);
    std::ranges::sort(all);
    std::println(R"({{"scene":"formula-segments","segments":{},"frames":{},"median_ms":{:.3f},"p95_ms":{:.3f},"mean_ms":{:.3f}{}}})", segments().size(), all.size(),
                 at(all, 50), at(all, 95), mean(all), each);
    return 0;
}
