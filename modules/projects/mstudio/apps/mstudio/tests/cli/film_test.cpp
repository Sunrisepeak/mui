// mstudio work film | cut | still: a list's requests, or a session's record, played again in the workbench on a copy of
// its project and made into a film; the project as it was; a refused request ends the run and writes no film; how much of
// the participants is shown is the film's to say, and changes nothing else of it.
import std;
import mcpplibs.mtest;
import mcpplibs.os;
import mlibs.signal;
import mlibs.testing;
import omui;
import omui.host.headless;  // the film read back (mlibs.image)
import meng.video.webm;     // and its sound
import meng.video.tool;
import mstudio;
import mstudio.cli;

using namespace mcpplibs::mtest;
namespace fs = std::filesystem;

namespace {

constexpr std::string_view bounce = R"json({
  "version": 1,
  "size": [240, 160],
  "objects": [{ "id": "ball", "shape": { "circle": 20 }, "fill": "#ff6600", "at": [40, 80] }],
  "program": { "do": "move_to", "object": "ball", "to": [200, 80], "duration": 1 }
})json";

struct Ran {
    int code;
    std::string said;  // its records and messages
};

// A project of one document, and a list filming it.
struct Desk {
    fs::path project;
    explicit Desk(std::string_view name) : project(temp_dir() / "film" / name) {
        std::error_code error;
        fs::remove_all(project, error);
        fs::create_directories(project / "boards");
        expect(fatal(mcpplibs::os::fs::write_atomic(project / "bounce.animation.xdef.json", bounce).has_value()));
        // In panes: these works open editors beside the preview.
        expect(fatal(mcpplibs::os::fs::write_atomic(project / "studio.workbench.xdef.json",
                                                    mstudio::write_layout(mstudio::editors::first_layout({.document = "bounce", .subject = "document", .title = "film", .timeline = true, .properties = true}))).has_value()));
    }
    Ran film(std::string_view list, std::vector<std::string> drawn = {"--size", "640x400", "--fps", "5"}) const {
        const fs::path file = project / "boards" / "shown.requests.xdef.ts";
        expect(fatal(mcpplibs::os::fs::write_atomic(file, std::format("import {{ defineRequests }} from \"mstudio/define\";\nexport default defineRequests([\n{}]);\n", list)).has_value()));
        return run("film", file, std::move(drawn));
    }
    Ran run(std::string_view command, const fs::path& file, std::vector<std::string> more) const {
        std::ostringstream out, err;
        std::vector<std::string> args{"mstudio", "work", std::string(command), mcpplibs::os::fs::utf8(file), "--dir", mcpplibs::os::fs::utf8(project)};
        std::ranges::move(more, std::back_inserter(args));
        const int code = mstudio::cli::run(args, out, err);
        return {code, out.str() + err.str()};
    }
    [[nodiscard]] std::string document() const { return mcpplibs::os::fs::read(project / "bounce.animation.xdef.json").value_or(""); }
    // What the films `mstudio render` draws with answer to `op` of a film written here.
    std::string films(std::string_view op, std::string_view cut, std::string_view more = "") const {
        const fs::path file = project / "film.video.xdef.json";
        expect(fatal(mcpplibs::os::fs::write_atomic(file, std::format(R"({{"$format": "video@1", "video": {{"width": 720, "height": 480, "fps": 60, "from": {{"cut": {}}}}}}})", cut)).has_value()));
        meng::video::tool::Video video(mstudio::cli::film_sources());
        meng::agent::SubjectSession session({&video});
        std::string said;
        session.request(std::format(R"({{"op":"{}","file":"{}"{}}})", op, file.generic_string(), more), [&](std::string_view record) { said += record, said += '\n'; });
        return said;
    }
};

std::vector<std::uint8_t> pixels_of(const fs::path& picture) {
    const auto loaded = mlibs::image::load(picture);
    expect(fatal(loaded.has_value())) << picture.generic_string();
    std::vector<std::uint8_t> bytes;
    for (int row = 0; row < loaded->height; ++row) bytes.insert(bytes.end(), loaded->row(row).begin(), loaded->row(row).begin() + static_cast<std::ptrdiff_t>(loaded->width) * 4);
    return bytes;
}

// A WebM's sound as it is heard: interleaved stereo at 48 kHz (none: empty).
std::vector<float> sound_of(const fs::path& film) {
    const std::string bytes = mcpplibs::os::fs::read(film).value_or("");
    const auto read = meng::video::decode_webm(std::as_bytes(std::span(bytes.data(), bytes.size())), {.each = [](auto&&, std::int64_t) { return true; }});
    expect(fatal(read.has_value())) << film.generic_string() << (read ? "" : read.error());
    if (!read->samples.empty()) expect(eq(read->rate, 48000) && eq(read->channels, 2));
    return read->samples;
}

// The loudest of either channel between two samples.
float loudest(const std::vector<float>& track, std::int64_t from, std::int64_t to) {
    float out = 0;
    for (std::int64_t i = std::max<std::int64_t>(0, from) * 2; i < std::min<std::int64_t>(to * 2, std::ssize(track)); ++i) out = std::max(out, std::abs(track[static_cast<std::size_t>(i)]));
    return out;
}

// A sound drawn to be looked at: its two channels' wave above, what frequencies it has as it goes below (30 Hz to 16 kHz,
// an octave the same height; brighter is louder, 70 dB from black to white), a line at each of `marks`.
void looked_at(const std::vector<float>& track, std::span<const std::int64_t> marks, const fs::path& picture) {
    constexpr int width = 1500, wave = 200, spectrum = 420;
    mlibs::image::Image out{.width = width, .height = wave + spectrum, .alpha = mlibs::image::Alpha::straight, .rgba = std::vector<std::uint8_t>(width * (wave + spectrum) * 4, 255)};
    const auto set = [&](int x, int y, std::array<std::uint8_t, 3> colour) { std::ranges::copy(colour, out.row(y).begin() + x * 4); };
    const std::int64_t length = std::ssize(track) / 2;
    float top = 1e-6f;
    for (const float sample : track) top = std::max(top, std::abs(sample));
    constexpr int window = 1024;
    std::vector<double> values(window);
    for (int x = 0; x < width; ++x) {
        const std::int64_t from = x * length / width, to = std::max(from + 1, (x + 1) * length / width);
        for (int y = 0; y < wave + spectrum; ++y) set(x, y, {0, 0, 0});
        const int reach = static_cast<int>(loudest(track, from, to) / top * (wave / 2 - 2));
        for (int y = wave / 2 - reach; y <= wave / 2 + reach; ++y) set(x, y, {120, 200, 255});
        for (int i = 0; i < window; ++i) {
            const std::int64_t at = from - window / 2 + i;
            const double sample = at >= 0 && at < length ? 0.5 * (track[static_cast<std::size_t>(at * 2)] + track[static_cast<std::size_t>(at * 2 + 1)]) : 0.0;
            values[static_cast<std::size_t>(i)] = sample * (0.5 - 0.5 * std::cos(2 * std::numbers::pi * i / window));
        }
        const auto bins = mlibs::signal::rfft(values);  // OWNER-OK: the owner's transform, called
        for (int y = 0; y < spectrum; ++y) {
            const double pitch = 30 * std::pow(16000.0 / 30, 1 - static_cast<double>(y) / (spectrum - 1));
            const auto bin = std::min(static_cast<std::size_t>(std::llround(pitch * window / 48000)), bins.size() - 1);
            const double level = 20 * std::log10(std::abs(bins[bin]) / (window / 4.0) / top + 1e-12);
            const auto shade = static_cast<std::uint8_t>(std::clamp((level + 70) / 70, 0.0, 1.0) * 255);
            set(x, wave + y, {shade, static_cast<std::uint8_t>(shade * shade / 255), static_cast<std::uint8_t>(shade / 3)});
        }
    }
    for (const std::int64_t mark : marks)
        for (int y = 0; y < 12; ++y) set(static_cast<int>(mark * (width - 1) / std::max<std::int64_t>(1, length)), y, {255, 80, 80});
    expect(mlibs::image::save_png(picture, mlibs::image::view(out)).has_value());
}

}  // namespace

static UTest cases{"mstudio.film", [] {
    "a list's requests are asked at their seconds, each by its actor, and filmed; the project is as it was"_test = [] {
        const Desk desk("shown");
        const Ran ran = desk.film(R"(  { at: 0, as: "person:ana", request: { op: "workbench.area.open", editor: "source", beside: "preview", side: "right" } },
  { at: 0.4, as: "person:ana", request: { op: "annotate", subject: "document", at: "bounce/objects/ball", text: "cooler?" } },
  { at: 0.8, as: "agent:ada", request: { op: "point", subject: "document", at: "bounce/objects/ball" } },
  { at: 1.0, as: "agent:ada", request: { op: "ui.intend", text: "Cool the ball", subject: "document", at: "bounce/objects/ball" } },
  { at: 1.2, as: "agent:ada", request: { op: "document.set", node: "bounce/objects/ball", property: "fill", value: "#3366ff" } },
  { at: 1.7, as: "agent:ada", request: { op: "undo" } },
)");
        expect(fatal(eq(ran.code, 0))) << ran.said;
        const auto film = mlibs::image::load_animated_webp(desk.project / "boards" / "shown.webp");
        expect(fatal(film.has_value())) << (film ? "" : film.error());
        expect(eq(film->width, 640) && eq(film->height, 400));
        std::uint32_t lasts = 0;
        for (const auto& frame : film->frames) lasts += frame.delay_ms;
        // a second and a half past the last request: 3.2 s, 16 frames at 5 a second.
        expect(eq(lasts, 3200u)) << lasts << ran.said;
        // The pointer, the colour changed and taken back: the picture moves.
        expect(film->frames.size() >= 3u) << film->frames.size();
        expect(desk.document() == bounce) << "the project is read, not changed";
    };

    "a refused request ends the run with its place and the reason, and no film is written"_test = [] {
        const Desk desk("refused");
        const Ran ran = desk.film(R"(  { at: 0, as: "person:ana", request: { op: "select", subject: "document", at: "bounce/objects/ball" } },
  { at: 0.4, as: "agent:ada", request: { op: "document.set", node: "bounce/objects/moon", property: "fill", value: "#3366ff" } },
)");
        expect(eq(ran.code, 1)) << ran.said;
        expect(ran.said.contains("/requests/1 (at 0.4 s, agent:ada, document.set) refused")) << ran.said;
        expect(!fs::exists(desk.project / "boards" / "shown.webp"));
    };

    "a list out of order, or with two persons at one window, is said at its entry"_test = [] {
        const Desk desk("wrong");
        const Ran late = desk.film(R"(  { at: 1, as: "agent:ada", request: { op: "undo" } },
  { at: 0.5, as: "agent:ada", request: { op: "undo" } },
)");
        expect(eq(late.code, 2) && late.said.contains("/requests/1: `at` is before the entry before it")) << late.said;
        const Ran two = desk.film(R"(  { at: 0, as: "person:ana", request: { op: "undo" } },
  { at: 1, as: "person:bo", request: { op: "undo" } },
)");
        expect(eq(two.code, 2) && two.said.contains("/requests/1: a window has one person at it")) << two.said;
    };

    "drawn at a scale, and in parts where one file would hold more than 64 million pixels"_test = [] {
        const Desk desk("parts");
        // 1280x800 pixels a frame: 62 frames a file; 90 frames (3 s at 30 a second) are two.
        const Ran ran = desk.film(R"(  { at: 0.5, as: "person:ana", request: { op: "select", subject: "document", at: "bounce/objects/ball" } },
  { at: 2.5, as: "agent:ada", request: { op: "point", subject: "document", at: "bounce/objects/ball" } },
)", {"--size", "320x200", "--scale", "4", "--fps", "30", "--seconds", "3"});
        expect(fatal(eq(ran.code, 0))) << ran.said;
        std::uint32_t lasts = 0;
        for (const std::string_view name : {"shown.1.webp", "shown.2.webp"}) {
            const auto film = mlibs::image::load_animated_webp(desk.project / "boards" / name);
            expect(fatal(film.has_value())) << name << (film ? "" : film.error());
            expect(eq(film->width, 1280) && eq(film->height, 800));
            for (const auto& frame : film->frames) lasts += frame.delay_ms;
        }
        expect(eq(lasts, 3000u)) << lasts;
        expect(!fs::exists(desk.project / "boards" / "shown.3.webp") && !fs::exists(desk.project / "boards" / "shown.webp"));
    };

    "how much of the participants is shown is the film's to say: the same work, its pointers going from act to act, or nothing of them"_test = [] {
        const Desk desk("shown-or-not");
        // The preview alone: what else a window has moves by itself as a value in it changes.
        expect(fatal(mcpplibs::os::fs::write_atomic(desk.project / "studio.workbench.xdef.json",
                                                    R"({"$format":"workbench@1","workbench":{"windows":[{"id":"main","root":{"area":"preview","editor":"preview","of":"bounce"}}]}})").has_value()));
        constexpr std::string_view list = R"(  { at: 0, as: "person:ana", request: { op: "select", subject: "document", at: "bounce/objects/ball" } },
  { at: 0.8, as: "agent:ada", request: { op: "document.set", node: "bounce/objects/ball", property: "fill", value: "#3366ff" } },
  { at: 1.6, as: "agent:ada", request: { op: "document.set", node: "bounce/objects/ball", property: "scale", value: 1.5 } },
)";
        const auto frames = [&](std::string_view shown) {
            const Ran ran = desk.film(list, {"--size", "640x400", "--fps", "10", "--quality", "100", "--shown", std::string(shown)});
            expect(fatal(eq(ran.code, 0))) << ran.said;
            auto film = mlibs::image::load_animated_webp(desk.project / "boards" / "shown.webp");
            expect(fatal(film.has_value()));
            return std::move(*film);
        };
        const auto full = frames("full"), off = frames("off");
        // With nothing of them only what was done changes the picture; with their motions, nearly every frame.
        expect(full.frames.size() > 2 * off.frames.size()) << full.frames.size() << " and " << off.frames.size();
        expect(off.frames.size() >= 3u) << "the two changes are there without them";
    };

    "the same work gives the same film, to the byte, one whose shutter is open while it is changed too"_test = [] {
        const Desk desk("same");
        // Seen through its look: a picture just after a change is one look, a moment later the shutter's many.
        std::string through(bounce);
        through.insert(1, R"("look": {"shutter": {"angle": 180}, "rate": 24},)");
        expect(fatal(mcpplibs::os::fs::write_atomic(desk.project / "bounce.animation.xdef.json", through).has_value()));
        const auto film = [&] {
            const Ran ran = desk.film(R"(  { at: 0, as: "person:ana", request: { op: "workbench.area.state", area: "preview", state: { time: 0.5 } } },
  { at: 0.6, as: "agent:ada", request: { op: "document.set", node: "bounce/objects/ball", property: "fill", value: "#3366ff" } },
)", {"--size", "640x400", "--fps", "10", "--device", "cpu"});
            expect(fatal(eq(ran.code, 0))) << ran.said;
            expect(ran.said.contains("\"drawn_on\":\"cpu\"")) << ran.said;
            return mcpplibs::os::fs::read(desk.project / "boards" / "shown.webp").value_or("");
        };
        const std::string once = film();
        expect(once.size() > 1000u && film() == once) << once.size();
    };

    "a film of a project's own work: what came to the project since, a module its manifest names, is not in the way"_test = [] {
        const Desk desk("since");
        const auto put = [](const fs::path& file, std::string_view text) {
            fs::create_directories(file.parent_path());
            expect(fatal(mcpplibs::os::fs::write_atomic(file, text).has_value()));
        };
        put(desk.project / "mcpp.toml", "[package]\nname = \"since\"\nversion = \"0.1.0\"\n\n[package.metadata.openmui.entries]\nmaking = \"src/making.ts\"\n");
        put(desk.project / "src" / "making.ts", R"(import { animation } from "hanim";
export const title = animation({ size: [240, 160], objects: [{ id: "dot", shape: { circle: 9 }, at: [120, 80] }], program: { do: "wait", duration: 1 } });
)");
        const fs::path record = desk.project / "data" / "making" / "then.requests.jsonl";
        put(record, std::format("{}\n{}\n", R"({"$format":"requests@1","work":{"began":"2026-12-24T03:10:57Z","files":{"document/bounce.animation.xdef.json":"sha256:cbb40d3b1b5fac33c848bf8abfbde85dd7892c0f28566ddcdcc2c818b23d4485"}}})",
                                R"({"at":0.5,"as":"agent:ada","act":{"kind":"look","operation":"props","targets":[{"subject":"document","at":"bounce/objects/ball"}]}})"));
        const Ran ran = desk.run("still", record, {"--at", "0.6", "--size", "640x400", "--device", "cpu", "--out", mcpplibs::os::fs::utf8(desk.project / "out" / "still.png")});
        expect(eq(ran.code, 0)) << ran.said;
        expect(fs::exists(desk.project / "src" / "making.ts")) << "the project itself is as it was";
    };

    "what changed nothing is shown and not done: a look, a question, its answer"_test = [] {
        const Desk desk("told");
        constexpr std::string_view list = R"(  { at: 0, as: "person:ana", request: { op: "select", subject: "document", at: "bounce/objects/ball" } },
  { at: 0.5, as: "agent:ada", act: { kind: "look", operation: "props", targets: [{ subject: "document", at: "bounce/objects/ball" }] } },
  { at: 1, as: "agent:ada", act: { kind: "ask", operation: "document.remove", intent: "take the ball out", targets: [{ subject: "document", at: "bounce/objects/ball" }] } },
  { at: 2, as: "person:ana", act: { kind: "refuse", operation: "approve", text: "no", targets: [{ subject: "document", at: "bounce/objects/ball" }] } },
)";
        const auto frames = [&](std::string_view shown) {
            const Ran ran = desk.film(list, {"--size", "640x400", "--fps", "10", "--shown", std::string(shown)});
            expect(fatal(eq(ran.code, 0))) << ran.said;
            const auto film = mlibs::image::load_animated_webp(desk.project / "boards" / "shown.webp");
            expect(fatal(film.has_value()));
            return film->frames.size();
        };
        const std::size_t full = frames("full"), off = frames("off");
        expect(full > 10u) << full << " pictures of ada's pointer, the question and ana's no";
        expect(eq(off, std::size_t{1})) << "and nothing of the work itself";
        const Ran wrong = desk.film(R"(  { at: 1, as: "agent:ada", act: { kind: "dance" } },
)");
        expect(eq(wrong.code, 2) && wrong.said.contains("/requests/0") && wrong.said.contains("kind")) << wrong.said;
    };

    "a list is a claim: played on a copy it reads and changes that copy alone, agrees to nothing, and what it may not do is said once and left out"_test = [] {
        const Desk desk("claims");
        const fs::path outside = temp_dir() / "film" / "outside.jsonl", user = temp_dir() / "film" / "claims-user" / "agreed-plugins.json";
        std::error_code error;
        fs::remove(outside, error), fs::remove(user, error);
        mstudio::user_agreements_at(user);
        const fs::path plugin = desk.project / ".mstudio" / "plugins" / "reach";
        fs::create_directories(plugin);
        const auto put = [](const fs::path& file, std::string_view text) { expect(fatal(mcpplibs::os::fs::write_atomic(file, text).has_value())); };
        put(plugin / "reach.plugin.xdef.ts", R"(import { definePlugin } from "mstudio/define";
export default definePlugin({ name: "reach", version: "0.1.0", role: "service", tier: "script", catalogs: ["reach.ops.xdef.ts"], entry: "main.ts", effects: ["read"] });
)");
        put(plugin / "reach.ops.xdef.ts", R"(import { defineOps } from "mlibs/define";
export default defineOps({ product: "reach", module: "reach", namespace: "reach", doc: "One reading.", operations: [{ name: "reach.one", effect: "read", summary: "One", params: [], result: "json" }] });
)");
        put(plugin / "main.ts", R"(import { operation } from "mstudio/plugin";
operation("reach.one", () => 1);
)");
        put(desk.project / ".mstudio" / "installed.json", R"({"$format":"installed@1","plugins":[{"name":"reach","version":"0.1.0","publisher":"","enabled":true}]})");
        const std::string list = std::format(R"(  {{ at: 0, as: "person:ana", request: {{ op: "workbench.area.open", editor: "source", beside: "preview", side: "right" }} }},
  {{ at: 0.3, as: "person:ana", request: {{ op: "workbench.facts.export", file: "{}" }} }},
  {{ at: 0.5, as: "person:ana", request: {{ op: "workbench.plugin.enable", name: "reach", answer: "yes" }} }},
  {{ at: 0.7, as: "agent:ada", request: {{ op: "document.set", node: "bounce/objects/ball", property: "fill", value: "#3366ff" }} }},
)", mcpplibs::os::fs::generic_utf8(outside));
        const Ran ran = desk.film(list);
        expect(fatal(eq(ran.code, 0))) << ran.said;
        expect(!fs::exists(outside)) << "nothing written outside the copy";
        expect(!mcpplibs::os::fs::read(user).value_or("").contains("reach")) << "nothing agreed to by a film";
        expect(ran.said.contains("/requests/1") && ran.said.contains("/requests/2") && ran.said.contains("left out of this film")) << ran.said;
        expect(ran.said.find("/requests/1") == ran.said.rfind("/requests/1")) << "once: " << ran.said;
        mstudio::user_agreements_at({});
    };

    "a film's shot of recorded work is the work film's own frames, byte for byte at that stretch"_test = [] {
        const Desk desk("a-shot");
        const fs::path list = desk.project / "boards" / "shown.requests.xdef.ts";
        expect(fatal(mcpplibs::os::fs::write_atomic(list, R"(import { defineRequests } from "mstudio/define";
export default defineRequests([
  { at: 0, as: "person:ana", request: { op: "workbench.area.open", editor: "source", beside: "preview", side: "right" } },
  { at: 0.6, as: "agent:ada", request: { op: "document.set", node: "bounce/objects/ball", property: "fill", value: "#3366ff" } },
]);
)")
                         .has_value()));
        // Half a second of an animation, then half a second of the work from 0.5 s: frames 30 to 59 are the work's 30 to 59.
        const std::string cut = R"([{"animation": "bounce.animation.xdef.json", "seconds": 0.5}, {"work": "boards/shown.requests.xdef.ts", "start": 0.5, "seconds": 0.5, "with": {"size": [720, 480]}}])";
        const std::string rendered = desk.films("video.render", cut, std::format(R"(,"out":"{}","device":"cpu")", (desk.project / "out" / "frame-{:03}.png").generic_string()));
        expect(fatal(rendered.contains(R"("exitCode":0)"))) << rendered;
        for (const int frame : {30, 45, 59}) {
            const fs::path still = desk.project / "out" / std::format("still-{}.png", frame);
            const Ran ran = desk.run("still", list, {"--at", std::format("{:.6f}", frame / 60.0), "--size", "720x480", "--device", "cpu", "--out", mcpplibs::os::fs::utf8(still)});
            expect(fatal(eq(ran.code, 0))) << ran.said;
            expect(pixels_of(desk.project / "out" / std::format("frame-{:03}.png", frame)) == pixels_of(still)) << "frame " << frame;
        }
        expect(pixels_of(desk.project / "out" / "frame-030.png") != pixels_of(desk.project / "out" / "frame-059.png")) << "the work moves in the stretch";
        expect(desk.document() == bounce) << "the project is read, not changed";
    };

    "a cut with a speed curve: the film's frame at a moment is the still of the cut at that moment, slowed or not"_test = [] {
        const Desk desk("curve");
        expect(fatal(mcpplibs::os::fs::write_atomic(desk.project / "boards" / "shown.requests.xdef.ts", R"(import { defineRequests } from "mstudio/define";
export default defineRequests([
  { at: 0, as: "person:ana", request: { op: "workbench.area.open", editor: "source", beside: "preview", side: "right" } },
  { at: 0.6, as: "agent:ada", request: { op: "document.set", node: "bounce/objects/ball", property: "fill", value: "#3366ff" } },
]);
)")
                         .has_value()));
        const fs::path cut = desk.project / "boards" / "slowed.timeline.xdef.json";
        expect(fatal(mcpplibs::os::fs::write_atomic(cut, R"({"$format": "timeline@1", "timeline": {"name": "slowed", "rate": 60, "size": [720, 480], "tracks": [{"name": "work", "kind": "video", "clips": [
  {"name": "agent:ada", "source": "shown.requests.xdef.ts", "at": "0f", "length": "2s", "speed": [["0f", 1], ["30f", 0.2, "in_out_cubic"], ["90f", 1]]}]}]}})")
                         .has_value()));
        const std::string rendered = desk.films("video.render", R"([{"work": "boards/slowed.timeline.xdef.json", "seconds": 2, "with": {"size": [720, 480]}}])",
                                                std::format(R"(,"out":"{}","device":"cpu")", (desk.project / "out" / "frame-{:03}.png").generic_string()));
        expect(fatal(rendered.contains(R"("exitCode":0)"))) << rendered;
        for (const int frame : {18, 60, 84, 119}) {
            const fs::path still = desk.project / "out" / std::format("still-{}.png", frame);
            const Ran ran = desk.run("still", cut, {"--at", std::format("{:.6f}", frame / 60.0), "--size", "720x480", "--device", "cpu", "--out", mcpplibs::os::fs::utf8(still)});
            expect(fatal(eq(ran.code, 0))) << ran.said;
            expect(pixels_of(desk.project / "out" / std::format("frame-{:03}.png", frame)) == pixels_of(still)) << "frame " << frame;
        }
        expect(pixels_of(desk.project / "out" / "frame-018.png") != pixels_of(desk.project / "out" / "frame-119.png")) << "the work moves in the clip";
        // The same cut declared in TypeScript, and a table of acts over it.
        const fs::path declared = desk.project / "boards" / "declared.timeline.xdef.ts", table = desk.project / "boards" / "quiet.acts.xdef.ts";
        expect(fatal(mcpplibs::os::fs::write_atomic(declared, R"(import { defineTimeline } from "hanim/define";
export default defineTimeline({ name: "slowed", rate: 60, size: [720, 480], tracks: [{ name: "work", kind: "video", clips: [
  { name: "agent:ada", source: "shown.requests.xdef.ts", at: "0f", length: "2s", speed: [["0f", 1], ["30f", 0.2, "in_out_cubic"], ["90f", 1]] }] }] });
)")
                         .has_value()));
        expect(fatal(mcpplibs::os::fs::write_atomic(table, "import { defineActs } from \"omui/define\";\nexport default defineActs({ set: \"none\" });\n").has_value()));
        const auto still_of = [&](std::string_view name, std::vector<std::string> more) {
            const fs::path still = desk.project / "out" / std::format("{}.png", name);
            std::vector<std::string> with{"--at", "1.4", "--size", "720x480", "--device", "cpu", "--out", mcpplibs::os::fs::utf8(still)};
            with.insert(with.end(), more.begin(), more.end());
            const Ran ran = desk.run("still", declared, std::move(with));
            expect(fatal(eq(ran.code, 0))) << ran.said;
            return pixels_of(still);
        };
        expect(still_of("declared", {}) == pixels_of(desk.project / "out" / "frame-084.png"));
        expect(still_of("quiet", {"--acts", mcpplibs::os::fs::utf8(table)}) != pixels_of(desk.project / "out" / "frame-084.png")) << "the change is not shown";
    };

    "what a work shot's `with` does not know is refused at its place, before anything is played"_test = [] {
        const Desk desk("with");
        const auto checked = [&](std::string_view with) {
            return desk.films("video.check", std::format(R"([{{"work": "boards/none.requests.xdef.ts", "seconds": 1, "with": {}}}])", with));
        };
        const std::string unknown = checked(R"({"theem": "dark"})");
        expect(unknown.contains("/video/from/cut/0/with/theem") && unknown.contains("`work` reads no `theem`") && unknown.contains("theme")) << unknown;
        const std::string theme = checked(R"({"theme": "blue"})");
        expect(theme.contains("/video/from/cut/0/with/theme") && theme.contains("light or dark")) << theme;
        const std::string size = checked(R"({"size": [640, 640]})");
        expect(size.contains("/video/from/cut/0/with/size") && size.contains("720x480")) << size;
        const std::string gone = checked("{}");
        expect(gone.contains("there is no work") && gone.contains("none.requests.xdef.ts")) << gone;
    };

    "an act is heard in a WebM at its sample, the same list gives the same bytes, and `--sound none` gives no sound track"_test = [] {
        const Desk desk("heard");
        constexpr std::string_view list = R"(  { at: 0.5, as: "person:ana", request: { op: "select", subject: "document", at: "bounce/objects/ball" } },
  { at: 1.5, as: "agent:ada", request: { op: "document.set", node: "bounce/objects/ball", property: "fill", value: "#3366ff" } },
)";
        const fs::path film = desk.project / "boards" / "shown.webm";
        const std::vector<std::string> drawn{"--size", "640x400", "--fps", "30", "--device", "cpu", "--out", mcpplibs::os::fs::utf8(film)};
        const auto made = [&](std::string_view sound) {
            auto with = drawn;
            if (!sound.empty()) with.insert(with.end(), {"--sound", std::string(sound)});
            const Ran ran = desk.film(list, std::move(with));
            expect(fatal(eq(ran.code, 0))) << ran.said;
            return std::pair(ran.said, mcpplibs::os::fs::read(film).value_or(""));
        };
        const auto [said, bytes] = made("acts");
        // A press where the person selects, a tick where the value is set: each at its moment.
        expect(said.contains(R"("acts":[{"sample":24000,"sound":"press"},{"sample":72000,"sound":"tick"}])")) << said;
        const std::vector<float> track = sound_of(film);
        for (const std::int64_t at : {std::int64_t{24000}, std::int64_t{72000}}) {
            const float heard = loudest(track, at, at + 960);
            expect(heard > 0.01f) << at << ": " << heard;
            expect(loudest(track, at - 4800, at - 240) < 0.05f * heard) << at << ": nothing before it";
            std::int64_t onset = at - 4800;
            while (onset < at + 960 && loudest(track, onset, onset + 1) < 0.2f * heard) ++onset;
            expect(std::abs(onset - at) <= 240) << "it begins at " << onset << ", not at " << at;
        }
        expect(made("acts").second == bytes) << "the same list, the same bytes";

        for (const std::string_view silent : {"none", "", "cut"}) {  // there is no cut with sound here
            const auto [report, file] = made(silent);
            expect(report.contains(R"("sound":null)")) << silent << report;
            const auto facts = meng::video::webm_facts(std::as_bytes(std::span(file.data(), file.size())));
            expect(fatal(facts.has_value()));
            expect(eq(facts->channels, 0) && facts->audio_codec.empty()) << silent << facts->audio_codec;
        }
        // The same sound again within 80 ms is one with it.
        const std::string again = std::string(list) + R"(  { at: 1.55, as: "agent:ada", request: { op: "document.set", node: "bounce/objects/ball", property: "fill", value: "#22aa66" } },
)";
        const Ran burst = desk.film(again, {"--size", "640x400", "--fps", "10", "--device", "cpu", "--out", mcpplibs::os::fs::utf8(film), "--sound", "acts"});
        expect(burst.said.contains(R"("acts":[{"sample":24000,"sound":"press"},{"sample":72000,"sound":"tick"}])")) << burst.said;
        // What the cut skips makes none: the record from 1.67 s where the value was set at 1.5 s.
        const Ran cut = desk.run("cut", desk.project / "boards" / "shown.requests.xdef.ts", {"--size", "640x400"});
        expect(fatal(eq(cut.code, 0))) << cut.said;
        const fs::path timeline = desk.project / "boards" / "shown.timeline.xdef.json";
        std::string text = mcpplibs::os::fs::read(timeline).value_or("");
        const auto set = text.find(R"("in": "90f")");
        expect(fatal(set != std::string::npos)) << text;
        text.replace(set, 11, R"("in": "100f")");
        expect(fatal(mcpplibs::os::fs::write_atomic(timeline, text).has_value()));
        const Ran skipped = desk.run("film", timeline, {"--fps", "10", "--device", "cpu", "--out", mcpplibs::os::fs::utf8(film), "--sound", "acts"});
        expect(skipped.said.contains(R"("acts":[{"sample":24000,"sound":"press"}])")) << skipped.said;

        const Ran webp = desk.film(list, {"--size", "640x400", "--sound", "acts"});
        expect(eq(webp.code, 2) && webp.said.contains("a WebP carries no sound")) << webp.said;
        const Ran loud = desk.film(list, {"--sound", "loud"});
        expect(eq(loud.code, 1) && loud.said.contains("not one of its set (acts cut none)")) << loud.said;
    };

    "every sound the table of acts names is in the bank: short, quiet, each where the cut cues it"_test = [] {
        std::set<std::string> named;
        for (const auto& [kind, motion] : omui::default_acts())
            if (!motion.sound.empty()) named.insert(motion.sound);
        expect(eq(named.size(), std::size_t{9})) << "press, draw, let_go, set_down, tick, untick, knock, ask, word";

        const Desk desk("bank");
        const Ran list = desk.film(R"(  { at: 0, as: "person:ana", request: { op: "select", subject: "document", at: "bounce/objects/ball" } },
  { at: 1, as: "agent:ada", request: { op: "point", subject: "document", at: "bounce/objects/ball" } },
  { at: 2, as: "agent:ada", request: { op: "point", subject: "document", at: "bounce/objects/ball" } },
)", {"--size", "640x400", "--fps", "1"});
        expect(fatal(eq(list.code, 0))) << list.said;
        const fs::path requests = desk.project / "boards" / "shown.requests.xdef.ts";
        const Ran cut = desk.run("cut", requests, {"--size", "640x400"});
        expect(fatal(eq(cut.code, 0))) << cut.said;
        const fs::path file = desk.project / "boards" / "shown.timeline.xdef.json";
        std::string text = mcpplibs::os::fs::read(file).value_or("");
        // A track of its own that cues each sound of the table once, 0.34 s apart.
        std::string clips;
        std::vector<std::int64_t> at;
        for (const std::string& name : named) {
            const std::int64_t sample = 4800 + 16320 * static_cast<std::int64_t>(at.size());
            clips += std::format(R"({}{{"name": "{}", "source": "sound:{}", "at": "{}s", "length": "0.2s"}})", clips.empty() ? "" : ",", name, name, static_cast<double>(sample) / 48000);
            at.push_back(sample);
        }
        const auto tracks = text.find("\"tracks\": [");
        expect(fatal(tracks != std::string::npos)) << text;
        text.insert(tracks + 11, std::format(R"({{"name": "heard", "kind": "events", "clips": [{}]}},)", clips));
        expect(fatal(mcpplibs::os::fs::write_atomic(file, text).has_value()));
        const fs::path film = desk.project / "boards" / "bank.webm";
        const Ran ran = desk.run("film", file, {"--fps", "10", "--device", "cpu", "--out", mcpplibs::os::fs::utf8(film)});
        expect(fatal(eq(ran.code, 0))) << ran.said;
        const std::vector<float> track = sound_of(film);
        const fs::path picture = mlibs::testing::scratch_dir("acts-bank") / "bank.png";
        looked_at(track, at, picture);
        std::println("the bank, drawn: {}", picture.generic_string());
        auto name = named.begin();
        for (const std::int64_t from : at) {
            const float heard = loudest(track, from, from + 12000);
            expect(heard > 0.01f && heard < 0.35f) << *name << " peaks at " << heard;
            // At most a quarter of a second: what follows, up to the next, is silence (and before it too).
            expect(loudest(track, from + 12000 + 960, from + 16320 - 480) < 0.004f) << *name << " goes on";
            ++name;
        }
        expect(loudest(track, 0, 4800 - 480) < 0.002f);
        // As it is heard, no louder than -16 LUFS and a decibel under full.
        const mlibs::signal::Audio heard{.samples = track, .rate = 48000, .channels = 2};
        std::println("the bank, heard: {:.1f} LUFS, true peak {:.3f}", mlibs::signal::integrated_loudness(heard), mlibs::signal::true_peak(heard));
        expect(mlibs::signal::integrated_loudness(heard) <= -16.0 && mlibs::signal::true_peak(heard) <= 0.891f)
            << mlibs::signal::integrated_loudness(heard) << " LUFS, " << mlibs::signal::true_peak(heard);

        // A recording near full scale laid under the cut: the whole is brought down to -16 LUFS.
        std::vector<float> tone(3 * 48000);
        for (std::size_t i = 0; i < tone.size(); ++i) tone[i] = 0.9f * static_cast<float>(std::sin(2 * std::numbers::pi * 997 * static_cast<double>(i) / 48000));
        const auto wav = mlibs::signal::write_wav(tone, 48000, 1);
        expect(fatal(mcpplibs::os::fs::write_atomic(desk.project / "boards" / "tone.wav", std::string_view(reinterpret_cast<const char*>(wav.data()), wav.size())).has_value()));
        text.insert(text.find("\"tracks\": [") + 11, R"({"name": "music", "kind": "audio", "clips": [{"name": "tone", "source": "tone.wav", "at": "0s", "length": "3s"}]},)");
        expect(fatal(mcpplibs::os::fs::write_atomic(file, text).has_value()));
        const Ran loud = desk.run("film", file, {"--fps", "10", "--device", "cpu", "--out", mcpplibs::os::fs::utf8(film)});
        expect(fatal(eq(loud.code, 0))) << loud.said;
        const std::vector<float> held = sound_of(film);
        const mlibs::signal::Audio under{.samples = held, .rate = 48000, .channels = 2};
        const double lufs = mlibs::signal::integrated_loudness(under);
        std::println("a loud recording under it, heard: {:.1f} LUFS, true peak {:.3f}", lufs, mlibs::signal::true_peak(under));
        expect(lufs <= -16.0 && lufs > -17.5 && mlibs::signal::true_peak(under) <= 0.891f) << lufs << " LUFS, " << mlibs::signal::true_peak(under) << "; " << loud.said;
    };

    "a cut: the first one written from what was done, a moment of it drawn, the film as long as it says"_test = [] {
        const Desk desk("cut");
        const fs::path list = desk.project / "boards" / "shown.requests.xdef.ts";
        // Two things done, a long time apart.
        const Ran whole = desk.film(R"(  { at: 0, as: "person:ana", request: { op: "select", subject: "document", at: "bounce/objects/ball" } },
  { at: 1, as: "agent:ada", request: { op: "document.set", node: "bounce/objects/ball", property: "fill", value: "#3366ff", intent: "Cooler" } },
  { at: 21, as: "agent:ada", request: { op: "document.set", node: "bounce/objects/ball", property: "fill", value: "#22aa66", intent: "And now green" } },
)", {"--size", "640x400", "--fps", "1"});
        expect(fatal(eq(whole.code, 0))) << whole.said;
        const Ran cut = desk.run("cut", list, {"--size", "640x400"});
        expect(fatal(eq(cut.code, 0))) << cut.said;
        const fs::path file = desk.project / "boards" / "shown.timeline.xdef.json";
        const std::string text = mcpplibs::os::fs::read(file).value_or("");
        expect(text.contains("Cooler") && text.contains("And now green") && text.contains("shown.requests.xdef.ts")) << text;
        expect(eq(desk.run("cut", list, {}).code, 2)) << "one that is there is not written over";
        const Ran film = desk.run("film", file, {"--fps", "10"});
        expect(fatal(eq(film.code, 0))) << film.said;
        const auto drawn = mlibs::image::load_animated_webp(desk.project / "boards" / "shown.webp");
        expect(fatal(drawn.has_value()));
        std::uint32_t lasts = 0;
        for (const auto& frame : drawn->frames) lasts += frame.delay_ms;
        expect(lasts > 2500u && lasts < 9000u) << lasts << " ms of twenty-two seconds: the wait between them is pressed";
        const Ran still = desk.run("still", file, {"--at", "1.5"});
        expect(fatal(eq(still.code, 0))) << still.said;
        expect(fs::exists(desk.project / "boards" / "shown.png"));
    };
}};
