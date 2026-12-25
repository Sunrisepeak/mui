// The window's acceptance (window design 2026-12-23 §6). One piece of work — two areas made and another editor put in
// each, an object found, a value of it changed, what came of it seen, the change taken back — done by a hand with a
// pointer and no key, and by an agent's requests alone: the same layout, the same files (D-443). And how much of a
// project a desktop's window shows at once.
import std;
import mcpplibs.mtest;
import mcpplibs.os;
import mlibs.hash;
import mlibs.testing;
import meng.agent;
import openas;
import omui.host.headless;
import omui.ui.window;
import mstudio.project;
import mstudio.project.behaviors;
import mstudio.project.designers;

using namespace mcpplibs::mtest;
namespace editors = mstudio::editors;

namespace {

constexpr std::string_view shot = "src/shots/greet.ts";

// A project made in code, of its own each time: a film of one shot, a dot in it that turns.
std::filesystem::path in_code(std::string_view name, std::string_view objects) {
    const auto directory = temp_dir() / std::string(name);
    std::filesystem::remove_all(mcpplibs::os::fs::extended(directory));
    std::filesystem::create_directories(mcpplibs::os::fs::extended(directory / "src" / "shots"));
    const auto write = [&](std::string_view file, std::string_view text) { expect(fatal(mcpplibs::os::fs::write_atomic(directory / file, text).has_value())) << file; };
    write("mcpp.toml", "[package]\nname = \"hello\"\nversion = \"0.1.0\"\n[package.metadata.openmui]\ndomains = [\"hanim\", \"meng.video\", \"meng.audio\"]\n"
                       "[package.metadata.openmui.entries]\nfilm = \"src/film.ts\"\n");
    write("src/film.ts", "import { film } from \"meng/video\";\nimport { greet } from \"./shots/greet.ts\";\nexport default film({ size: [320, 160], fps: 30, cut: [{ animation: greet }] });\n");
    write(shot, std::format("import {{ animation }} from \"hanim\";\nexport const greet = animation({{\n  size: [320, 160], background: \"#ffffff\",\n  objects: [\n{}  ],\n"
                            "  program: {{ do: \"wait\", duration: 1 }},\n}});\n", objects));
    return directory;
}

struct Opened {
    std::filesystem::path directory;
    std::unique_ptr<mstudio::Project> project;
    omui::Headless window;

    Opened(std::string_view name, std::string_view objects, omui::Size size)
        : directory(in_code(name, objects)), window([&] {
              omui::HeadlessOptions options;
              options.size = size;
              return options;
          }()) {
        auto opened = mstudio::Project::open({.directory = directory, .name = "hello", .domains = {mstudio::animation()}, .panes = true, .record = false});
        expect(fatal(opened.has_value())) << (opened ? "" : opened.error());
        project = std::move(*opened);
        project->attach(window.runtime());
        // The frame's own words come after the editors', as in a desktop's window: every word is a message somebody has.
        omui::register_window_components();
        window.mount("main", editors::window(project->studio()));
        window.settle();
        std::string unsaid;
        for (const auto& node : window.tree().snapshot().nodes)
            for (const std::string_view text : {std::string_view(node.name), std::string_view(node.description)})
                if (text.starts_with("studio.")) unsaid += std::format("{} ", text);
        expect(unsaid.empty()) << unsaid;
    }
    ~Opened() { project->detach(window.runtime()); }

    bool press(std::string_view id) { return window.click(id) && window.settle() > 0; }
    // The wheel turned over an area until something in it is in sight: where that is then.
    omui::Rect brought(std::string_view id, std::string_view area) {
        const omui::Point over = window.bounds(area).center();
        for (int turn = 0; turn < 40 && window.bounds(id).height < 10; ++turn) window.scroll(over, {0, 40}), window.settle();
        return window.bounds(id);
    }
    std::string code() const { return mcpplibs::os::fs::read(directory / shot).value_or(""); }
    // The areas as they stand, without what each shows of its own (a row open, a moment).
    std::string layout() const {
        mstudio::Layout bare = project->workbench().layout();
        for (const mstudio::Area* each : mstudio::areas_of(project->workbench().layout()))
            if (mstudio::Area* mine = mstudio::find_area(bare, each->id)) mine->state.clear();
        return mstudio::write_layout(bare);
    }
    // What the preview shows, by its pixels.
    std::uint64_t shown() {
        const omui::Rect at = window.bounds("preview.preview");
        const auto& drawn = window.pixels();
        mlibs::hash::Fnv1a hash;
        for (int row = static_cast<int>(at.y); row < static_cast<int>(at.bottom()); ++row)
            hash.bytes(std::as_bytes(std::span(drawn.row(row), static_cast<std::size_t>(drawn.width())).subspan(static_cast<std::size_t>(at.x), static_cast<std::size_t>(at.width))));
        return hash.value();
    }
    // The shot's own picture at its start: what is chosen in the window, and by whom, is no part of it.
    std::uint64_t picture() {
        const auto drawn = project->studio().drawing("src/shots/greet.ts#greet", 0);
        expect(fatal(drawn.has_value() && drawn->list != nullptr)) << (drawn ? "" : drawn.error());
        return drawn->list->hash();
    }
    // What an actor asked that changes something, in order.
    std::vector<meng::agent::Fact> asked(std::string_view actor) const {
        std::vector<meng::agent::Fact> out = project->workbench().governance().facts->read({.limit = 200, .actor = actor});
        std::erase_if(out, [](const meng::agent::Fact& fact) { return fact.effect == openas::Effect::read; });
        return out;
    }
};

// A file as it comes to be: a window's writes are made behind it.
bool comes_to(const Opened& at, const std::function<bool(const std::string&)>& holds) {
    for (int turn = 0; turn < 200; ++turn) {
        if (holds(at.code())) return true;
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    return false;
}

// Kept, to be looked at.
const std::filesystem::path& pictures() {
    static const std::filesystem::path directory = mlibs::testing::scratch_dir("mstudio-window");
    return directory;
}

constexpr std::string_view dot = "    { id: \"dot\", shape: { rect: [60, 30] }, fill: \"#ff6600\", at: [160, 80], rotation: 0.5 },\n";

}  // namespace

UTest cases{"mstudio.project.window", [] {
    "a piece of work done by a pointer alone, and the same by an agent's requests: one layout, one file, and all of it taken back"_test = [] {
        Opened hand("window-hand", dot, {1280, 800});
        const std::string before = hand.code();
        const auto plain = hand.shown();
        // An area beside the preview, the properties in it; one below, the timeline in it.
        expect(fatal(hand.press("area.preview.more") && hand.press("area.preview.more.split_right")));
        expect(fatal(hand.press("area.preview-2.editor") && hand.press("area.preview-2.choice.properties"))) << hand.layout();
        expect(fatal(hand.press("area.preview.more") && hand.press("area.preview.more.split_down")));
        expect(fatal(hand.press("area.preview-3.editor") && hand.press("area.preview-3.choice.timeline"))) << hand.layout();
        const auto smaller = hand.shown();
        expect(smaller != plain);
        // The dot found in the outline, turned by the end of its number that adds.
        expect(fatal(hand.press("outline.outline/src.shots.greet.ts_greet.objects.dot")));
        const omui::Rect turns = hand.brought("properties.preview-2.rotation", "properties.preview-2");
        expect(hand.window.save_png(pictures() / "hand.png").has_value());
        expect(fatal(turns.width > 0));
        const auto chosen = hand.shown();
        hand.window.click(omui::Point{turns.right() - 8, turns.center().y});
        hand.window.settle();
        expect(hand.shown() != chosen) << "seen";
        expect(comes_to(hand, [&](const std::string& code) { return code != before; })) << "written";
        const std::string changed = hand.code();
        expect(changed.contains("rotation: ") && !changed.contains("rotation: 0.5 ")) << changed;
        expect(hand.window.save_png(pictures() / "hand-changed.png").has_value());

        // Every press that changed something was a request, kept. An agent sends the same to a window of its own.
        const auto asked = hand.asked("person:you");
        std::vector<std::string> operations;
        for (const auto& fact : asked) operations.push_back(fact.operation);
        expect(operations == std::vector<std::string>{"workbench.area.open", "workbench.area.switch", "workbench.area.open", "workbench.area.switch", "document.set"}) << std::format("{}", operations);
        Opened other("window-requests", dot, {1280, 800});
        const auto& books = other.project->workbench().governance();
        meng::agent::SubjectSession ada(other.project->studio().subjects(), {.actor = {openas::Kind::agent, "ada", {}}, .facts = books.facts, .changes = books.changes, .claims = books.claims, .clock = books.clock});
        const auto send = [&](std::string_view request) {
            std::string said;
            ada.request(request, [&](std::string_view record) { said += record; });
            other.window.settle();
            expect(said.contains("\"exitCode\":0")) << request << " → " << said;
        };
        for (const auto& fact : asked) send(fact.request);
        expect(eq(other.layout(), hand.layout()));
        expect(comes_to(other, [&](const std::string& code) { return code == changed; })) << other.code();
        expect(other.picture() == hand.picture()) << "and the shot the same picture";

        // Taken back: by the bar's arrow, by the request.
        expect(fatal(hand.press("workbench.undo")));
        send(R"({"op":"undo"})");
        expect(comes_to(hand, [&](const std::string& code) { return code == before; })) << hand.code();
        expect(comes_to(other, [&](const std::string& code) { return code == before; })) << other.code();
        expect(hand.shown() == chosen);
        // Done again by the other arrow, which has nothing left to do then.
        expect(fatal(hand.press("workbench.redo")));
        expect(comes_to(hand, [&](const std::string& code) { return code == changed; })) << hand.code();
        expect(hand.window.text("workbench.redo", "disabled") == "true" && hand.window.text("workbench.undo", "disabled") != "true");
    };

    "a desktop's window shows a project's outline forty rows at a time"_test = [] {
        std::string objects;
        for (int index = 0; index < 60; ++index)
            objects += std::format("    {{ id: \"dot_{:02}\", shape: {{ circle: 4 }}, fill: \"#336699\", at: [{}, {}] }},\n", index, 10 + 5 * index, 80);
        Opened desk("window-rows", objects, {1920, 1080});
        // (So many do not open by themselves: one of them chosen anywhere is shown where it is.)
        expect(desk.project->studio().ask(R"({"op":"select","subject":"document","at":["src/shots/greet.ts#greet/objects/dot_00"]})").done);
        desk.window.settle();
        const omui::Rect list = desk.window.bounds("outline.outline");
        int rows = 0;
        for (int index = 0; index < 60; ++index) {
            const omui::Rect row = desk.window.bounds(std::format("outline.outline/src.shots.greet.ts_greet.objects.dot_{:02}", index));
            if (row.height > 0 && row.y >= list.y && row.bottom() <= list.bottom() + 0.5f) ++rows;
        }
        metric("rows", rows, "rows");
        expect(rows >= 36) << rows << " of the objects, with the groups' own rows above them";
        expect(desk.window.save_png(pictures() / "rows.png").has_value());
    };

    "a project with nothing to see offers a way to begin; taken, what it made is on the canvas"_test = [] {
        const auto directory = temp_dir() / "nothing-yet";
        std::filesystem::remove_all(mcpplibs::os::fs::extended(directory));
        std::filesystem::create_directories(mcpplibs::os::fs::extended(directory));
        auto opened = mstudio::Project::open({.directory = directory, .name = "new", .domains = {mstudio::animation()}, .record = false});
        expect(fatal(opened.has_value())) << (opened ? "" : opened.error());
        mstudio::Project& project = **opened;
        project.studio().beginning = {.write = [&]() -> std::expected<void, std::string> {
                                          std::filesystem::copy(mcpplibs::os::fs::extended(in_code("nothing-yet.made", "    { id: \"dot\", shape: { circle: 20 }, at: [40, 80], fill: \"#ff8a3d\" },\n")), mcpplibs::os::fs::extended(directory), std::filesystem::copy_options::recursive);
                                          return {};
                                      },
                                      .command = "mstudio agent call new"};
        omui::HeadlessOptions options;
        options.size = {1000, 700};
        omui::Headless window(options);
        project.attach(window.runtime());
        window.mount("main", editors::window(project.studio()));
        window.settle();
        const omui::Rect all = window.bounds("canvas.canvas"), said = window.bounds("canvas.canvas.none");
        expect(std::abs(said.center().x - all.center().x) < 2 && window.bounds("canvas.canvas.command").width > 0 && !(window.bounds("canvas.canvas.zoom").width > 0)) << "in the middle; nothing to zoom";
        expect(window.click("canvas.canvas.begin"));
        window.settle();
        expect(std::filesystem::exists(mcpplibs::os::fs::extended(directory / shot))) << "written";
        expect(!(window.bounds("canvas.canvas.begin").width > 0) && window.bounds("canvas.canvas.zoom").width > 0) << "and shown";
        project.detach(window.runtime());
    };
    "what has no picture lies on the canvas as its designer shows it, seen and not worked on; entered it fills the window, by its name on the bar; what cannot be drawn says why in its place"_test = [] {
        const auto carried = mstudio::designers(temp_dir() / "canvas-designers.carried");
        expect(fatal(carried.has_value())) << (carried ? "" : carried.error());
        const auto directory = temp_dir() / "canvas-designers";
        std::filesystem::remove_all(mcpplibs::os::fs::extended(directory));
        const auto write = [&](std::string_view file, std::string_view text) { expect(fatal(mcpplibs::os::fs::write_atomic(directory / file, text).has_value())) << file; };
        std::filesystem::create_directories(mcpplibs::os::fs::extended(directory / "data"));
        write("mcpp.toml", "[package]\nname = \"hello\"\nversion = \"0.1.0\"\n[package.metadata.openmui]\ndomains = [\"hanim\", \"omui.behaviors\"]\n");
        write("data/door.machine.xdef.json", R"({"$format": "machine@1", "machine": {"sources": ["shut", "open"], "inputs": [{"name": "near", "type": "boolean"}], "initial": "closed",
            "states": [{"name": "closed", "play": {"source": "shut"}}, {"name": "opened", "play": {"source": "open"}}],
            "transitions": [{"from": "closed", "to": "opened", "when": {"input": "near", "is": true}}, {"from": "opened", "to": "closed", "when": {"not": {"input": "near", "is": true}}}]}})");
        write("data/torn.animation.xdef.json", R"({"version": 1, "size": [200, 100], "objects": [], "world": {"camera": {"at": [0, 0, 5], "look": [0, 0, 0]}, "nodes": [{"id": "figure", "mesh": {"gltf": "nowhere.glb"}}]},
            "program": {"do": "wait", "duration": 1}})");
        auto opened = mstudio::Project::open({.directory = directory, .name = "hello", .domains = {mstudio::animation(), mstudio::behaviors()}, .carried = *carried, .record = false});
        expect(fatal(opened.has_value())) << (opened ? "" : opened.error());
        mstudio::Project& project = **opened;
        omui::HeadlessOptions options;
        options.size = {1200, 800};
        omui::Headless window(options);
        project.attach(window.runtime());
        window.mount("main", editors::window(project.studio()));
        window.settle();
        window.step(), window.settle();  // (why one has no picture is said once it was tried)
        expect(window.save_png(pictures() / "designed.png").has_value());
        expect(window.bounds("states").width > 0) << "the machine's graph";
        expect(!window.find("inputs.title")) << "nothing over it on the canvas";
        expect(window.text("preview.canvas.document.torn.why").contains("nowhere.glb")) << "why there is no picture of it: " << window.text("preview.canvas.document.torn.why");
        const float tall = window.bounds("preview.canvas.document.torn.why").height;
        expect(tall > 12 && tall < 90) << "in words of one size, however far off it is seen: " << tall;
        // Pressed twice, it is entered; Escape goes back.
        const omui::Point at = window.bounds("states").center();
        for (const int clicks : {1, 2})
            for (const omui::PointerKind kind : {omui::PointerKind::down, omui::PointerKind::up})
                window.step({omui::PointerEvent{.kind = kind, .position = at, .button = omui::MouseButton::left, .buttons = kind == omui::PointerKind::up ? 0u : 1u, .clicks = static_cast<std::uint8_t>(clicks)}});
        window.settle();
        expect(project.workbench().in_designer()) << "entered";
        expect(eq(window.text("workbench.title"), std::string("hello / door"))) << window.text("workbench.title");
        expect(window.bounds("states").width > 1100 && static_cast<bool>(window.find("inputs.title"))) << "over the whole window, its inputs over it";
        expect(window.save_png(pictures() / "entered.png").has_value());
        expect(project.studio().selection.peek().empty()) << "nothing of it chosen yet";
        window.key(omui::Key::escape);
        window.settle();
        expect(!project.workbench().in_designer() && eq(window.text("workbench.title"), std::string("hello")));
        project.detach(window.runtime());
    };
}};
