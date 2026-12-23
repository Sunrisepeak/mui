// mstudio work film | cut | still: a list's requests, or a session's record, played again in the workbench on a copy of
// its project and made into a film; the project as it was; a refused request ends the run and writes no film; how much of
// the participants is shown is the film's to say, and changes nothing else of it.
import std;
import mcpplibs.mtest;
import mcpplibs.os;
import omui.host.headless;  // the film read back (mlibs.image)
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
};

}  // namespace

static UTest cases{"mstudio.film", [] {
    "a list's requests are asked at their seconds, each by its actor, and filmed; the project is as it was"_test = [] {
        const Desk desk("shown");
        const Ran ran = desk.film(R"(  { at: 0, as: "person:ana", request: { op: "workbench.area.open", editor: "source", beside: "preview", side: "right" } },
  { at: 0.4, as: "person:ana", request: { op: "annotate", subject: "document", at: "bounce/objects/ball", text: "cooler?" } },
  { at: 0.8, as: "agent:ada", request: { op: "point", subject: "document", at: "bounce/objects/ball" } },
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
        for (const std::string_view name : {"shown-1.webp", "shown-2.webp"}) {
            const auto film = mlibs::image::load_animated_webp(desk.project / "boards" / name);
            expect(fatal(film.has_value())) << name << (film ? "" : film.error());
            expect(eq(film->width, 1280) && eq(film->height, 800));
            for (const auto& frame : film->frames) lasts += frame.delay_ms;
        }
        expect(eq(lasts, 3000u)) << lasts;
        expect(!fs::exists(desk.project / "boards" / "shown-3.webp") && !fs::exists(desk.project / "boards" / "shown.webp"));
    };

    "how much of the participants is shown is the film's to say: the same work, its pointers going from act to act, or nothing of them"_test = [] {
        const Desk desk("shown-or-not");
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
