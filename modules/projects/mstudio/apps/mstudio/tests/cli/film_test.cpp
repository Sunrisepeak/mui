// mstudio workbench film: the workbench on a copy of a project, a list's requests asked at their seconds by their actors
// and recorded as an animated WebP; the project as it was; a refused request ends the run and writes no film.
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
        std::ostringstream out, err;
        std::vector<std::string> args{"mstudio", "workbench", "film", mcpplibs::os::fs::utf8(file), "--dir", mcpplibs::os::fs::utf8(project)};
        std::ranges::move(drawn, std::back_inserter(args));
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
}};
