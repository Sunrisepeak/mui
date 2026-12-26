// hanim's side of py/lottie.py: one animation, made here from a seed and written as a Lottie file with mlibs.lottie's
// model and writer, played by ThorVG and rlottie (Lottie's native players) there and by hanim here from the same file
// (read by mlibs.lottie, mapped by hanim.lottie, each frame recorded as a display list and drawn by mrender's CPU
// renderer; the plan 2026-12-21's EV2). 200 rounded rectangles, each moving through three places, turning, scaling
// and fading, on the same cubic-bezier eases, 2 s at 60 frames a second on a 512 × 512 stage; every frame drawn whole on
// one thread, the frames visited in a scrambled order (frame 37·k mod 120: never the next frame), the clock round the
// recording and the drawing.
//
//   omui-bench-lottie --out DIR [--runs N]      DIR/lottie-200.json, DIR/lottie-200.hanim.rgba (frame 60); one JSON line
//   omui-bench-lottie --compare DIR             frame 60 of each player (DIR/lottie-200.<player>.rgba) beside hanim's
//   omui-bench-lottie --corpus DIR --files SRC  a Lottie corpus (SRC) as ThorVG drew it (py/lottie_corpus.py wrote DIR)
//                                               beside hanim.lottie's drawing: frames within ThorVG's, file by file
//   omui-bench-lottie --out DIR --phases        where a frame's time goes: the frame recorded (hanim.lottie's values at
//                                               the frame and the display list), mrender's drawing (each part's median
//                                               over the frames); the drawing's background alone
import std;
import mcpplibs.cmdline;
import mlibs.math;
import mlibs.geom;
import hanim.lottie;
import mlibs.image;
import mlibs.json;
import mrender.raster;
import mrender.vector;

namespace {

constexpr int side = 512, frames = 120, rate = 60, objects = 200;
constexpr std::string_view scene = "lottie-200";

struct Thing {
    double width, height, radius;
    std::array<double, 3> color;
    std::array<std::array<double, 2>, 3> at;  // where it is at frames 0, 60 and 120
    double turn;                              // degrees, by frame 120
    double scale;                             // at frame 60, back to 1 at 120
    double opacity;                           // at frame 120, from 1
};

std::vector<Thing> things() {
    mlibs::math::SplitMix64 stream(0x10771e);
    const auto between = [&](double low, double high) { return low + (high - low) * mlibs::math::unit24(stream.next()); };
    std::vector<Thing> out;
    for (int index = 0; index < objects; ++index) {
        Thing thing{};
        thing.width = between(16, 64), thing.height = between(16, 64), thing.radius = between(2, 8);
        thing.color = {between(0.2, 1), between(0.2, 1), between(0.2, 1)};
        for (auto& place : thing.at) place = {between(40, side - 40), between(40, side - 40)};
        thing.turn = between(-180, 180), thing.scale = between(0.6, 1.6), thing.opacity = between(0.3, 1);
        out.push_back(thing);
    }
    return out;
}

namespace lt = mlibs::lottie;

// easeInOutCubic as a cubic bezier: each change's two halves.
lt::Easing handle(double x, double y) { return {{x}, {y}, {}}; }

template <class T>
lt::Property<T> keyed(T first, T middle, T last) {
    lt::Property<T> out;
    out.animated = true;
    for (const auto& [time, value] : std::array{std::pair{0.0, first}, std::pair{60.0, middle}, std::pair{120.0, last}}) {
        lt::Keyframe<T> key;
        key.time = time;
        key.value = value;
        if (time < 120) key.out = handle(0.65, 0), key.in = handle(0.35, 1);
        out.keyframes.push_back(std::move(key));
    }
    return out;
}

// The animation in mlibs.lottie's model: a shape layer a thing, the first thing at the bottom (Lottie draws its first
// layer on top).
lt::Animation lottie_of(const std::vector<Thing>& all) {
    lt::Animation out;
    out.frame_rate = rate, out.in_point = 0, out.out_point = frames, out.width = side, out.height = side;
    out.extra.members.push_back({"v", R"("5.7.0")"});
    for (std::size_t index = all.size(); index-- > 0;) {
        const Thing& thing = all[index];
        lt::Layer layer;
        layer.type = 4;
        layer.index = static_cast<int>(index + 1);
        layer.in_point = 0, layer.out_point = frames;
        layer.extra.members.push_back({"st", "0"});
        lt::Transform transform;
        transform.anchor = lt::PositionProperty{.value = lt::Vector{0, 0}};
        transform.position = keyed<lt::Vector>({thing.at[0][0], thing.at[0][1]}, {thing.at[1][0], thing.at[1][1]}, {thing.at[2][0], thing.at[2][1]});
        transform.rotation = keyed<double>(0, thing.turn / 2, thing.turn);
        transform.scale = keyed<lt::Vector>({100, 100, 100}, {thing.scale * 100, thing.scale * 100, 100}, {100, 100, 100});
        transform.opacity = keyed<double>(100, (1 + thing.opacity) * 50, thing.opacity * 100);
        layer.transform = std::move(transform);
        lt::Group group;
        group.items.push_back(lt::Shape{.type = "rc",
                                        .kind = lt::Rectangle{.position = {.value = lt::Vector{0, 0}},
                                                              .size = {.value = lt::Vector{thing.width, thing.height}},
                                                              .roundness = lt::ScalarProperty{.value = thing.radius}}});
        group.items.push_back(lt::Shape{.type = "fl",
                                        .kind = lt::Fill{.opacity = {.value = 100.0}, .color = {.value = lt::Color{thing.color[0], thing.color[1], thing.color[2], 1.0}}, .rule = {}}});
        lt::Transform identity;
        identity.anchor = lt::PositionProperty{.value = lt::Vector{0, 0}};
        identity.position = lt::PositionProperty{.value = lt::Vector{0, 0}};
        identity.scale = lt::VectorProperty{.value = lt::Vector{100, 100}};
        identity.rotation = lt::ScalarProperty{.value = 0.0};
        identity.opacity = lt::ScalarProperty{.value = 100.0};
        group.items.push_back(lt::Shape{.type = "tr", .kind = lt::ShapeTransform{std::move(identity)}});
        layer.kind = lt::ShapeLayer{{lt::Shape{.type = "gr", .kind = std::move(group)}}};
        out.layers.push_back(std::move(layer));
    }
    return out;
}

bool write(const std::filesystem::path& file, std::string_view text) {
    std::ofstream out(file, std::ios::binary);
    out.write(text.data(), static_cast<std::streamsize>(text.size()));
    return static_cast<bool>(out);
}

std::optional<std::vector<std::uint8_t>> read(const std::filesystem::path& file) {
    std::ifstream in(file, std::ios::binary);
    if (!in) return std::nullopt;
    return std::vector<std::uint8_t>{std::istreambuf_iterator<char>(in), {}};
}

// Frame 60 of each player beside hanim's: the mean difference of a channel, and the pixels a channel of which is more
// than 16 of 255 away (straight RGBA on white, as each player writes it).
int compare(const std::filesystem::path& dir) {
    const auto ours = read(dir / std::format("{}.hanim.rgba", scene));
    if (!ours) return 1;
    for (const std::string_view player : {"thorvg", "rlottie"}) {
        const auto theirs = read(dir / std::format("{}.{}.rgba", scene, player));
        if (!theirs || theirs->size() != ours->size()) continue;
        double sum = 0;
        std::size_t off = 0;
        for (std::size_t pixel = 0; pixel < ours->size(); pixel += 4) {
            int worst = 0;
            for (int channel = 0; channel < 3; ++channel) {
                const int difference = std::abs(int((*ours)[pixel + channel]) - int((*theirs)[pixel + channel]));
                sum += difference, worst = std::max(worst, difference);
            }
            off += worst > 16;
        }
        std::println(R"({{"scene":"{}","player":"{}","mean_difference":{:.3f},"pixels_off_percent":{:.3f}}})", scene, player, sum / (ours->size() / 4 * 3),
                     100.0 * off / (ours->size() / 4));
    }
    return 0;
}

// One picture of three: hanim's, the other player's and, white, the pixels further apart than the corpus allows.
std::expected<void, std::string> beside(const mrender::raster::Surface& ours, std::span<const std::uint8_t> theirs, const std::filesystem::path& path) {
    const int width = ours.width(), height = ours.height();
    std::vector<std::uint8_t> pixels(static_cast<std::size_t>(width) * 3 * height * 4, 255);
    for (int y = 0; y < height; ++y)
        for (int x = 0; x < width; ++x) {
            const auto mine = ours.at(x, y);
            const std::uint8_t* given = theirs.data() + (static_cast<std::size_t>(y) * width + x) * 4;
            const std::array<int, 4> own{mine.r, mine.g, mine.b, mine.a};
            int difference = 0;
            for (int channel = 0; channel < 4; ++channel) difference = std::max(difference, std::abs(own[channel] - given[channel]));
            std::uint8_t* row = pixels.data() + static_cast<std::size_t>(y) * width * 3 * 4;
            // Over a middle grey, so what either leaves transparent shows.
            for (int channel = 0; channel < 3; ++channel) {
                row[x * 4 + channel] = static_cast<std::uint8_t>(own[channel] + 128 * (255 - own[3]) / 255);
                row[(width + x) * 4 + channel] = static_cast<std::uint8_t>(given[channel] + 128 * (255 - given[3]) / 255);
                row[(2 * width + x) * 4 + channel] = difference > 64 ? 255 : 0;
            }
        }
    if (const auto saved = mlibs::image::save_png(path, {pixels.data(), width * 3, height, width * 3 * 4, mlibs::image::Alpha::straight}); !saved)
        return std::unexpected(std::format("cannot write {}", path.string()));
    return {};
}

// A Lottie corpus beside ThorVG (py/lottie_corpus.py wrote DIR: each file's frames as ThorVG draws them and a manifest):
// each file read by mlibs.lottie, mapped by hanim.lottie and drawn at the same frames and size by mrender's CPU
// renderer. Where js/skottie.mjs has drawn them too, the second player's: a frame that agrees with either is what one of
// the format's own players shows. With `pictures`, each frame apart is written there: hanim's, ThorVG's and where they differ, side by side.
// A frame agrees when at most 1 % of its pixels have a premultiplied channel more than 64 of 255 from
// ThorVG's. One JSON line a file (its frames' pixels apart, hanim's refusals), then the corpus's.
int corpus(const std::filesystem::path& thorvg, const std::filesystem::path& files, const std::filesystem::path& pictures) {
    const auto manifest_text = read(thorvg / "manifest.json");
    if (!manifest_text) {
        std::println(std::cerr, "omui-bench-lottie: no {}", (thorvg / "manifest.json").string());
        return 1;
    }
    const auto manifest = mlibs::json::Document::parse(std::string_view(reinterpret_cast<const char*>(manifest_text->data()), manifest_text->size()), "manifest.json");
    if (!manifest) return 1;
    std::size_t frames = 0, within = 0, either = 0, alike = 0, animations = 0, refused = 0;
    // Of the files nothing was refused of: what hanim says it draws. Where it refuses an effect and ThorVG draws none
    // either, that the two agree says nothing.
    std::size_t whole_frames = 0, whole_within = 0, whole_either = 0;
    for (const auto& animation : manifest->root()["animations"].items()) {
        if (!animation["loaded"].boolean().value_or(false)) continue;
        const std::string file(animation["file"].text().value_or(""));
        std::filesystem::path path;
        for (const auto& entry : std::filesystem::recursive_directory_iterator(files))
            if (entry.path().filename() == file) path = entry.path();
        const auto text = read(path);
        if (!text) continue;
        const auto model = mlibs::lottie::read(std::string_view(reinterpret_cast<const char*>(text->data()), text->size()), file);
        if (!model) {
            std::println(R"({{"file":"{}","read":false}})", file);
            continue;
        }
        const auto scene = hanim::lottie::import(*model);
        ++animations, refused += !scene.refused.empty();
        const int width = static_cast<int>(animation["width"].integer().value_or(0)), height = static_cast<int>(animation["height"].integer().value_or(0));
        std::string apart, apart_second;
        std::size_t index = 0, agreeing = 0;
        for (const auto& frame : animation["frames"].items()) {
            mrender::DisplayList list;
            scene.draw_frame(frame.number().value_or(0), list);
            mrender::raster::Surface surface(width, height);
            mrender::CpuRenderer renderer;
            (void)renderer.render(list, surface, {}, {.scale = static_cast<float>(width) / static_cast<float>(scene.width)});
            const std::string stem = std::format("{}.{}", std::filesystem::path(file).stem().string(), index++);
            const auto theirs = read(thorvg / (stem + ".rgba")), second = read(thorvg / (stem + ".skottie.rgba"));
            if (!theirs || theirs->size() != static_cast<std::size_t>(width) * height * 4) continue;
            // The share of the pixels, a hundredth, further than 64 of 255 apart: of a player's picture and hanim's, or
            // of the two players' own, which says how far one may be from another and still be right.
            const auto percent = [&](std::span<const std::uint8_t> given, std::span<const std::uint8_t> other = {}) {
                std::size_t off = 0;
                for (int y = 0; y < height; ++y)
                    for (int x = 0; x < width; ++x) {
                        const std::size_t at = (static_cast<std::size_t>(y) * width + x) * 4;
                        const auto drawn = surface.at(x, y);
                        const std::array<std::uint8_t, 4> here = other.empty() ? std::array<std::uint8_t, 4>{drawn.r, drawn.g, drawn.b, drawn.a}
                                                                               : std::array<std::uint8_t, 4>{other[at], other[at + 1], other[at + 2], other[at + 3]};
                        int most = 0;
                        for (std::size_t channel = 0; channel < 4; ++channel) most = std::max(most, std::abs(int(here[channel]) - int(given[at + channel])));
                        off += most > 64;
                    }
                return 100.0 * static_cast<double>(off) / (static_cast<double>(width) * height);
            };
            const bool   both = second && second->size() == theirs->size();
            const double from_first = percent(*theirs), from_second = both ? percent(*second) : 100;
            alike += both && percent(*theirs, *second) <= 1;
            const bool   agrees = from_first <= 1;
            ++frames, within += agrees, agreeing += agrees, either += agrees || from_second <= 1;
            if (scene.refused.empty()) ++whole_frames, whole_within += agrees, whole_either += agrees || from_second <= 1;
            if (!agrees && !pictures.empty())
                if (const auto kept = beside(surface, *theirs, pictures / (stem + ".png")); !kept) std::println(std::cerr, "omui-bench-lottie: {}", kept.error());
            apart += std::format("{}{:.3f}", apart.empty() ? "" : ",", from_first);
            if (second) apart_second += std::format("{}{:.3f}", apart_second.empty() ? "" : ",", from_second);
        }
        std::println(R"({{"file":"{}","frames_within":{},"percent_apart":[{}],"percent_apart_skottie":[{}],"refusals":{}}})", file, agreeing, apart, apart_second, scene.refused.size());
    }
    std::println(R"({{"corpus":"{}","player":"{}","animations":{},"with_refusals":{},"frames":{},"within":{},"fraction":{:.4f},"within_either":{},"fraction_either":{:.4f},"players_alike":{},"nothing_refused":{{"frames":{},"within":{},"within_either":{}}}}})", files.filename().string(),
                 manifest->root()["player"].text().value_or(""), animations, refused, frames, within, frames ? static_cast<double>(within) / frames : 0.0, either, frames ? static_cast<double>(either) / frames : 0.0, alike, whole_frames, whole_within, whole_either);
    return 0;
}

}  // namespace

int main(int argc, char** argv) {
    using mcpplibs::cmdline::App, mcpplibs::cmdline::Option;
    const auto line = App("omui-bench-lottie")
        .description("hanim playing the animation Lottie's players play")
        .option(Option("out").takes_value().value_name("DIR").help("where the animation, the document and frame 60 go; with --corpus: the frames apart as pictures"))
        .option(Option("runs").value_type<int>().help("passes over the 120 frames, after one to warm up (default 3)"))
        .option(Option("compare").takes_value().value_name("DIR").help("frame 60 of each player beside hanim's"))
        .option(Option("corpus").takes_value().value_name("DIR").help("a corpus's frames as ThorVG drew them (py/lottie_corpus.py) beside hanim.lottie's"))
        .option(Option("files").takes_value().value_name("DIR").help("with --corpus: where the corpus's files are"))
        .option(Option("phases").help("with --out: where a frame's time goes (recording, drawing)"));
    auto parsed = line.parse(argc, argv);
    if (!parsed) {
        if (!parsed.error().is_error()) return 0;
        std::println(std::cerr, "omui-bench-lottie: {}", parsed.error().message);
        return 2;
    }
    if (const auto dir = parsed->value("compare")) return compare(*dir);
    if (const auto dir = parsed->value("corpus")) return corpus(*dir, parsed->value("files").value_or("."), parsed->value("out").value_or(""));
    const std::filesystem::path out = parsed->value("out").value_or("");
    if (out.empty()) {
        std::println(std::cerr, "omui-bench-lottie: --out DIR (omui-bench-lottie --help)");
        return 2;
    }
    const int runs = std::max(1, parsed->value_as<int>("runs").value_or(3));
    std::filesystem::create_directories(out);
    // The file as the players read it, and hanim's scene from that file.
    const std::string written = mlibs::lottie::write(lottie_of(things()));
    if (!write(out / std::format("{}.json", scene), written)) return 1;
    const auto model = mlibs::lottie::read(written, std::format("{}.json", scene));
    if (!model) {
        std::println(std::cerr, "omui-bench-lottie: the written file does not read back");
        return 1;
    }
    const hanim::lottie::Scene played = hanim::lottie::import(*model);
    if (!played.refused.empty()) {
        std::println(std::cerr, "omui-bench-lottie: {}", played.refused.front().text());
        return 1;
    }
    mrender::DisplayList list;
    mrender::CpuRenderer renderer;
    mrender::raster::Surface surface(side, side);
    // A frame: recorded (hanim.lottie's values at the frame, the display list) and drawn; with `parts`, each part's
    // time in milliseconds.
    const auto draw = [&](int frame, std::array<double, 2>* parts = nullptr) -> bool {
        using clock = std::chrono::steady_clock;
        const auto begun = clock::now();
        list.clear();
        played.draw_frame(frame, list);
        const auto recorded = clock::now();
        const auto report = renderer.render(list, surface, {}, {.background = mlibs::geom::Color::white()});
        if (parts) {
            const auto spent = [](clock::time_point from, clock::time_point to) { return std::chrono::duration<double, std::milli>(to - from).count(); };
            *parts = {spent(begun, recorded), spent(recorded, clock::now())};
        }
        return report.invalid_paints == 0 && report.effects_skipped == 0;
    };
    if (parsed->is_flag_set("phases")) {
        std::array<std::vector<double>, 2> parts;
        for (int pass = 0; pass < 1 + runs; ++pass)
            for (int visit = 0; visit < frames; ++visit) {
                std::array<double, 2> spent{};
                if (!draw(visit * 37 % frames, &spent)) {
                    std::println(std::cerr, "omui-bench-lottie: frame {} was not drawn", visit * 37 % frames);
                    return 1;
                }
                if (pass > 0)
                    for (std::size_t part = 0; part < parts.size(); ++part) parts[part].push_back(spent[part]);
            }
        const auto median = [](std::vector<double> values) {
            std::ranges::sort(values);
            return values[values.size() / 2];
        };
        // The drawing's floor: the stage alone, its background, with nothing on it.
        using clock = std::chrono::steady_clock;
        const mrender::DisplayList nothing;
        std::vector<double> background;
        for (int run = 0; run < (1 + runs) * frames; ++run) {
            const auto begun = clock::now();
            (void)renderer.render(nothing, surface, {}, {.background = mlibs::geom::Color::white()});
            if (run >= frames) background.push_back(std::chrono::duration<double, std::milli>(clock::now() - begun).count());
        }
        std::println(R"({{"inside":"draw","background_ms":{:.3f}}})", median(background));
        std::println(R"({{"player":"hanim","scene":"{}","record_ms":{:.3f},"draw_ms":{:.3f},"layers":{}}})", scene, median(parts[0]), median(parts[1]), model->layers.size());
        return 0;
    }
    std::vector<double> times;
    for (int pass = 0; pass < 1 + runs; ++pass)
        for (int visit = 0; visit < frames; ++visit) {
            const int frame = visit * 37 % frames;
            const auto start = std::chrono::steady_clock::now();
            const bool drawn = draw(frame);
            const auto spent = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
            if (!drawn) {
                std::println(std::cerr, "omui-bench-lottie: frame {} was not drawn", frame);
                return 1;
            }
            if (pass > 0) times.push_back(spent);
        }
    // Frame 60, straight RGBA on white, for --compare.
    if (!draw(60)) return 1;
    std::vector<std::uint8_t> rgba;
    for (int y = 0; y < side; ++y)
        for (int x = 0; x < side; ++x) {
            const auto& pixel = surface.row(y)[x];
            rgba.insert(rgba.end(), {pixel.r, pixel.g, pixel.b, pixel.a});
        }
    if (!write(out / std::format("{}.hanim.rgba", scene), std::string_view(reinterpret_cast<const char*>(rgba.data()), rgba.size()))) return 1;
    double mean = 0;
    for (const double time : times) mean += time;
    mean /= static_cast<double>(times.size());
    std::ranges::sort(times);
    const auto at = [&](double percent) { return times[std::min(times.size() - 1, static_cast<std::size_t>(std::ceil(percent / 100 * times.size())) - 1)]; };
    std::println(R"({{"player":"hanim","scene":"{}","objects":{},"frames":{},"median_ms":{:.3f},"p95_ms":{:.3f},"mean_ms":{:.3f}}})", scene, objects, times.size(), at(50),
                 at(95), mean);
    return 0;
}
