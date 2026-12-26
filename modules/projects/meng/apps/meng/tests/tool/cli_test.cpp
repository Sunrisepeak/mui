// meng: every toolkit behind one tool kernel — a toolkit's command the same under it, an operation reached by its
// whole name, what is here across the toolkits, and an MCP server that lists no operation holding a terminal.
import std;
import mcpplibs.mtest;
import meng.cli;
import meng.video.tool;
import hanim.studio;
import mrender.raster;
import mlibs.image;

using namespace mcpplibs::mtest;

namespace {

struct Ran {
    int code = -1;
    std::string out, err;
};

Ran run(std::vector<std::string> words, std::string_view input = {}) {
    words.insert(words.begin(), "meng");
    std::istringstream in{std::string(input)};
    std::ostringstream out, err;
    const int code = meng::cli::run(words, in, out, err);
    return {code, out.str(), err.str()};
}

}  // namespace

static UTest cases{"meng", [] {
    "every toolkit's subject is here: what answers is the toolkit's own"_test = [] {
        const Ran here = run({"subjects"});
        expect(eq(here.code, 0)) << here.err;
        for (const std::string_view subject : {R"("omui")", R"("document")", R"("timeline")", R"("mrender")", R"("video")", R"("audition")"})
            expect(here.out.contains(subject)) << subject << " in " << here.out;
        // What answers an intent, across them: compiling an effect's shader is mrender's.
        const Ran found = run({"find", "compile effect shader device formats"});
        expect(eq(found.code, 0) && found.out.contains("effect.check")) << found.out;
        // Every linked toolkit's catalog in one tree, its sheets agreeing with it (cmdline's check, D-324).
        const Ran checked = run({"--agent-skill-check"});
        expect(eq(checked.code, 0) && checked.out.empty()) << checked.out << checked.err;
    };

    "the toolkits a project offers, found at run time and never linked: run as their own programs (D-313)"_test = [] {
        // A project outside any workspace whose graph has a package that offers meng a toolkit — here a program every
        // machine running these tests has (mcpp), as gongfu's studio offers `gongfu-studio` and Meng Studio `mstudio`.
        const auto dir = std::filesystem::temp_directory_path() / std::format("meng-offered-{}", std::random_device{}());
        std::filesystem::create_directories(dir / "app");
        std::filesystem::create_directories(dir / "kit");
        std::ofstream(dir / "app" / "mcpp.toml", std::ios::binary) << "[package]\nname = \"app\"\n[dev-dependencies]\ndemo.kit = { path = \"../kit\" }\n";
        std::ofstream(dir / "kit" / "mcpp.toml", std::ios::binary)
            << "[package]\nnamespace = \"demo\"\nname = \"kit\"\n[package.metadata.meng.contributes]\ntoolkit = { name = \"pm\", program = \"mcpp\" }\n";
        const auto here = std::filesystem::current_path();
        std::filesystem::current_path(dir / "app");
        const Ran listed = run({"toolkits"});
        const Ran passed = run({"pm", "--version"});
        const Ran unknown = run({"fighter.check", "fighters"});
        std::filesystem::current_path(here);
        expect(eq(listed.code, 0) && listed.out.contains(R"({"toolkit":"pm","program":"mcpp","package":"demo.kit"})")) << listed.out;
        expect(eq(passed.code, 0) && passed.out.contains("mcpp")) << "its words passed on, its output relayed: " << passed.out << passed.err;
        expect(eq(unknown.code, 1) && unknown.err.contains("`meng pm fighter.check …`")) << "an operation none linked has: the offered toolkits said" << unknown.err;
        std::error_code ignored;
        std::filesystem::remove_all(dir, ignored);
    };

    "a toolkit's command is its own under meng: the same request, the same answer"_test = [] {
        // As `hanim document.check --help` answers it: hanim.studio's subject alone, asked the same way.
        hanim::studio::Documents documents;
        meng::agent::SubjectSession alone({&documents}, {.command_line = true});
        std::ostringstream own, own_errors;
        const std::array asked{std::string_view("document.check"), std::string_view("--help")};
        const int own_code = meng::agent::command_line(alone, asked, own, own_errors);
        const Ran composed = run({"hanim", "document.check", "--help"});
        expect(eq(composed.code, own_code) && eq(composed.out, own.str())) << composed.out;
        // omui's command line is omui's: its words, its answer.
        const Ran omui = run({"omui", "templates"});
        expect(eq(omui.code, 0) && omui.out.contains(R"("template":"app-ts")")) << omui.out << omui.err;
        // An operation by its whole name reaches the toolkit that has it; a name none has is not found, with the nearest.
        const Ran described = run({"describe", "effect.check"});
        expect(eq(described.code, 0) && described.out.contains(R"("name":"effect.check")")) << described.out;
        const Ran unknown = run({"effect.chek", "here"});
        expect(eq(unknown.code, 1) && unknown.out.contains("not-found") && unknown.out.contains("effect.check")) << unknown.out;
    };

    "one MCP server over every toolkit: what holds a terminal is not a tool"_test = [] {
        const Ran served = run({"mcp"}, R"({"jsonrpc":"2.0","id":1,"method":"initialize","params":{}})" "\n" R"({"jsonrpc":"2.0","id":2,"method":"tools/list"})" "\n");
        expect(eq(served.code, 0)) << served.err;
        for (const std::string_view tool : {"omui_build", "document_check", "timeline_check", "effect_check", "video_render"})
            expect(served.out.contains(std::format(R"("name":"{}")", tool))) << tool;
        for (const std::string_view held : {"omui_dev", "omui_run", "omui_connect", "omui_mcp"})
            expect(!served.out.contains(std::format(R"("name":"{}")", held))) << held << " holds a terminal";
    };

    "a film of an omui view: the video toolkit's operation with omui's view source composed in, the same pixels twice (RC3.3)"_test = [] {
        const auto dir = temp_dir();  // the case's own: two runs at once do not share it
        std::ofstream(dir / "hello.view.xdef.json", std::ios::binary) << R"({"omui": "0.1", "view": {"root": {"type": "text", "props": {"text": "openmui"}}}})";
        std::array<std::string, 2> last;
        for (std::size_t round = 0; round < 2; ++round) {
            const auto out = dir / std::format("view{}", round);
            const Ran ran = run({"video", "render", (dir / "hello.view.xdef.json").generic_string(), "--size", "160x90", "--frames", "3", "--out", out.generic_string() + "/"});
            expect(eq(ran.code, 0) && ran.out.contains("frame-00002.png")) << ran.out << ran.err;
            const auto found = ran.out.find(R"("hash":")", ran.out.find("frame-00002.png") == std::string::npos ? 0 : ran.out.rfind(R"({"bytes")"));
            // The hash's value, whatever its length: up to its closing quote.
            if (found != std::string::npos) {
                const auto from = found + std::string_view(R"("hash":")").size(), to = ran.out.find('"', from);
                if (to != std::string::npos) last[round] = ran.out.substr(from, to - from);
            }
        }
        expect(!last[0].empty() && last[0] == last[1]) << "the view's frames, the same both times";
        // By its whole name too, across the toolkits.
        const Ran named = run({"video.timing", "--fps", "30", "--frames", "2"});
        expect(eq(named.code, 0) && named.out.contains(R"("samples":3200)")) << named.out;
    };

    "a film's description module rendered where no workspace is: what the engine's modules offer is carried in the program (a project of its own)"_test = [] {
        // Under the system's temporary directory, not this repository's (whose root is a workspace).
        const auto dir = std::filesystem::temp_directory_path() / std::format("meng-outside-{}", std::random_device{}());
        std::filesystem::create_directories(dir);
        std::ofstream(dir / "card.ts", std::ios::binary)
            << "import { film } from \"meng/video\";\n\nexport default film({ size: [32, 18], fps: 10, seconds: 0.5, from: { card: \"sync\" } });\n";
        // Run from there, as in a project of its own: nothing above it or here is a workspace.
        const auto here = std::filesystem::current_path();
        std::filesystem::current_path(dir);
        const Ran ran = run({"video", "render", (dir / "card.ts").generic_string(), "--out", (dir / "card.y4m").generic_string()});
        std::filesystem::current_path(here);
        expect(eq(ran.code, 0) && ran.out.contains(R"("frames":5)")) << ran.out << ran.err;
        std::error_code ignored;
        std::filesystem::remove_all(dir, ignored);
    };

    "a source a program registers is cut between two animations: each shot the pixels it has alone, a dissolve between them"_test = [] {
        const auto dir = temp_dir();
        const auto moving = [](std::string_view fill) {
            return std::format(R"({{"version": 1, "size": [96, 64], "background": "#102030", "objects": [{{"id": "ball", "shape": {{"circle": 12}}, "fill": "{}", "at": [16, 32]}}],
                "program": {{"do": "move_to", "object": "ball", "to": [80, 32], "duration": 0.5, "ease": "linear"}}}})", fill);
        };
        std::ofstream(dir / "a.animation.xdef.json", std::ios::binary) << moving("#ff8800");
        std::ofstream(dir / "b.animation.xdef.json", std::ios::binary) << moving("#22ddee");
        // The program's own source: one colour, a step lighter each frame.
        struct Rising final : meng::video::FrameSource {
            std::vector<std::uint8_t> pixels;
            int width = 0, height = 0;
            std::expected<mlibs::image::View, std::string> frame(std::int64_t index) override {
                pixels.assign(static_cast<std::size_t>(width) * static_cast<std::size_t>(height) * 4, static_cast<std::uint8_t>(60 + 20 * index));
                for (std::size_t at = 3; at < pixels.size(); at += 4) pixels[at] = 255;
                return mlibs::image::View{pixels.data(), width, height, width * 4, mlibs::image::Alpha::premultiplied};
            }
        };
        meng::video::tool::Sources sources = meng::cli::video_sources();
        sources.kinds.emplace("rising", meng::video::tool::Source{
            .frames = [](const meng::video::Description& shot, const std::filesystem::path&, std::int64_t)
                -> std::expected<std::unique_ptr<meng::video::FrameSource>, meng::video::tool::Source::Refused> {
                auto made = std::make_unique<Rising>();
                made->width = shot.width, made->height = shot.height;
                return made;
            }});
        meng::video::tool::Video video(std::move(sources));
        meng::agent::SubjectSession session({&video});
        const auto render = [&](std::string_view name, std::string_view from, std::string_view seconds) {
            const auto film = dir / std::format("{}.video.xdef.json", name);
            std::ofstream(film, std::ios::binary) << std::format(R"({{"$format": "video@1", "video": {{"width": 96, "height": 64, "fps": 10, {}"from": {}}}}})", seconds, from);
            std::string said;
            session.request(std::format(R"({{"op":"video.render","file":"{}","out":"{}"}})", film.generic_string(), (dir / std::format("{}-{{:02}}.png", name)).generic_string()),
                            [&](std::string_view record) { said += record, said += '\n'; });
            expect(said.contains(R"("exitCode":0)")) << name << ": " << said;
        };
        render("cut", R"({"cut": [{"animation": "a.animation.xdef.json", "seconds": 0.5}, {"rising": "up", "seconds": 0.5, "dissolve": 0.2}, {"animation": "b.animation.xdef.json", "seconds": 0.5, "dissolve": 0.2}]})", "");
        render("a", R"({"animation": "a.animation.xdef.json"})", "");
        render("up", R"({"rising": "up"})", R"("seconds": 0.5, )");
        render("b", R"({"animation": "b.animation.xdef.json"})", "");
        const auto picture = [&](std::string_view name, int frame) {
            const auto loaded = mlibs::image::load(dir / std::format("{}-{:02}.png", name, frame));
            expect(fatal(loaded.has_value())) << name << frame;
            std::vector<std::uint8_t> bytes;
            for (int row = 0; row < loaded->height; ++row) bytes.insert(bytes.end(), loaded->row(row).begin(), loaded->row(row).begin() + static_cast<std::ptrdiff_t>(loaded->width) * 4);
            return bytes;
        };
        // 0.5 + 0.3 + 0.3 s: 11 frames; the second shot from frame 3, alone from 5; the third from 6, alone from 8.
        expect(!std::filesystem::exists(dir / "cut-11.png"));
        for (int frame = 0; frame < 3; ++frame) expect(picture("cut", frame) == picture("a", frame)) << "a alone: " << frame;
        expect(picture("cut", 5) == picture("up", 2)) << "the program's own alone";
        for (int frame = 8; frame < 11; ++frame) expect(picture("cut", frame) == picture("b", frame - 6)) << "b alone: " << frame;
        // Through a dissolve, neither: each pixel between the two.
        const auto between = [&](int frame, std::string_view from, int of_from, std::string_view to, int of_to) {
            const auto mixed = picture("cut", frame), before = picture(from, of_from), after = picture(to, of_to);
            bool within = true;
            for (std::size_t at = 0; at < mixed.size(); ++at) within = within && mixed[at] >= std::min(before[at], after[at]) && mixed[at] <= std::max(before[at], after[at]);
            expect(within && mixed != before && mixed != after) << "frame " << frame;
        };
        between(3, "a", 3, "up", 0);
        between(4, "a", 4, "up", 1);
        between(6, "up", 3, "b", 0);
        between(7, "up", 4, "b", 1);
        std::error_code ignored;
        std::filesystem::remove_all(dir, ignored);
    };

    "a size asked for is the size made: a pixel off the animation's shape is laid into it, far off is refused with the nearest that fits"_test = [] {
        const auto dir = temp_dir();
        const auto file = dir / "wide.animation.xdef.json";
        std::ofstream(file, std::ios::binary) << R"({"version": 1, "size": [1920, 804], "background": "#102030", "objects": [{"id": "ball", "shape": {"circle": 200}, "fill": "#ff8800", "at": [960, 402]}],
            "program": {"do": "move_to", "object": "ball", "to": [1200, 402], "duration": 0.1}})";
        // 240 x 100.5 of it: 240 x 100 and 240 x 101 are both a pixel or less off.
        for (const auto [width, height] : {std::pair{240, 100}, std::pair{240, 101}}) {
            const auto out = dir / std::format("{}", height);
            const Ran ran = run({"video", "render", file.generic_string(), "--size", std::format("{}x{}", width, height), "--frames", "2", "--out", out.generic_string() + "/"});
            expect(fatal(eq(ran.code, 0))) << ran.out << ran.err;
            const auto drawn = mlibs::image::load(out / "frame-00000.png");
            expect(fatal(drawn.has_value()));
            expect(eq(drawn->width, width) && eq(drawn->height, height));
            const Ran encoded = run({"video", "render", file.generic_string(), "--size", std::format("{}x{}", width, height), "--frames", "2", "--out", (out / "film.webm").generic_string()});
            expect(eq(encoded.code, 0)) << encoded.out << encoded.err;
        }
        const Ran off = run({"video", "render", file.generic_string(), "--size", "240x150", "--frames", "2", "--out", (dir / "off").generic_string() + "/"});
        expect(eq(off.code, 1) && off.out.contains("the nearest size that fits is 240x101")) << off.out << off.err;
        // In a cut it is drawn whole, as large as fits, black about it.
        const auto cut = dir / "square.video.xdef.json";
        std::ofstream(cut, std::ios::binary) << R"({"$format": "video@1", "video": {"width": 240, "height": 200, "fps": 30, "from": {"cut": [{"animation": "wide.animation.xdef.json", "seconds": 0.1}]}}})";
        const Ran framed = run({"video", "render", cut.generic_string(), "--frames", "2", "--out", (dir / "square").generic_string() + "/"});
        expect(fatal(eq(framed.code, 0))) << framed.out << framed.err;
        const auto square = mlibs::image::load(dir / "square" / "frame-00000.png");
        expect(fatal(square.has_value()));
        expect(eq(square->width, 240) && eq(square->height, 200));
        const auto at = [&](int x, int y) { const auto pixel = square->row(y).subspan(static_cast<std::size_t>(x) * 4); return std::array{int{pixel[0]}, int{pixel[1]}, int{pixel[2]}}; };
        expect(at(2, 10) == std::array{0, 0, 0} && at(2, 190) == std::array{0, 0, 0} && at(2, 100) == std::array{0x10, 0x20, 0x30} && at(120, 100) == std::array{0xff, 0x88, 0x00});
    };

    "an animation document is a film: as long and as large as it is, each frame the studio's own; one described at another size is drawn at it"_test = [] {
        const auto dir = std::filesystem::temp_directory_path() / std::format("meng-animation-{}", std::random_device{}());
        std::filesystem::create_directories(dir);
        constexpr std::string_view text = R"({"version": 1, "size": [96, 64], "background": "#102030", "objects": [{"id": "ball", "shape": {"circle": 12}, "fill": "#ff8800", "at": [16, 32]}],
            "look": {"shutter": {"angle": 180, "samples": 2}, "rate": 30}, "program": {"do": "move_to", "object": "ball", "to": [80, 32], "duration": 0.5, "ease": "linear"}})";
        std::ofstream(dir / "ball.animation.xdef.json", std::ios::binary) << text;
        std::ofstream(dir / "large.video.xdef.json", std::ios::binary) << R"({"$format": "video@1", "video": {"width": 192, "height": 128, "fps": 30, "from": {"animation": "ball.animation.xdef.json"}}})";
        // Drawn by the CPU, as the studio's own frame below is: a graphics card's differs by a level in places.
        const Ran film = run({"video", "render", (dir / "ball.animation.xdef.json").string(), "--fps", "30", "--device", "cpu", "--out", (dir / "shots/{:03}.png").string()});
        expect(eq(film.code, 0) && film.out.contains(R"("frames":15)") && film.out.contains(R"("width":96)")) << film.out << film.err;
        const auto document = hanim::document::read(text, hanim::studio::extensions());
        auto studio = hanim::studio::Studio::open(*document);
        for (const int frame : {0, 7, 14}) {
            mrender::raster::Surface own(96, 64);
            expect(fatal(studio->render(hanim::seconds(frame / 30.0), own).has_value()));
            const auto drawn = mlibs::image::load(dir / std::format("shots/{:03}.png", frame));
            expect(fatal(drawn.has_value())) << frame;
            int apart = 0;
            for (int row = 0; row < 64; ++row)
                for (int column = 0; column < 96; ++column) {
                    const auto pixel = own.at(column, row);
                    const auto* seen = drawn->row(row).data() + column * 4;
                    apart = std::max({apart, std::abs(pixel.r - seen[0]), std::abs(pixel.g - seen[1]), std::abs(pixel.b - seen[2])});
                }
            expect(eq(apart, 0)) << "frame " << frame;
        }
        const Ran large = run({"video", "still", (dir / "large.video.xdef.json").string(), "--at", "0.2", "--out", (dir / "still.png").string()});
        const auto still = mlibs::image::load(dir / "still.png");
        expect(eq(large.code, 0) && still && still->width == 192 && still->height == 128) << large.out << large.err;
        const Ran wrong = run({"video", "render", (dir / "ball.animation.xdef.json").string(), "--size", "96x96", "--out", (dir / "x.y4m").string()});
        expect(eq(wrong.code, 1) && wrong.out.contains("not the animation's shape")) << wrong.out;
        std::error_code ignored;
        std::filesystem::remove_all(dir, ignored);
    };
}};
