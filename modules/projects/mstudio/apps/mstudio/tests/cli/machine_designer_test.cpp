// The state machine designer's acceptance (plan 2026-12-21 DS2) over modules/plugins/machine: the designer drawn in the
// editors over hanim's `machine` subject, headless — the machine at the area's moment as a graph (the active state
// marked, each transition with what takes it and its fade), its inputs and what plays; a transition taken out in the
// graph is the machine's own edit and the trial's frame after it changes, the person's undo taking it back; a state
// moved is its `at`, the others fixed where they are drawn; the input panel writes into the trial at the moment; and
// `mstudio plugin check` passes on it. A canvas's behaviour is drawn and edited the same way (CV1.9): an edge taken out,
// a transition's operations changed by an agent, and the canvas that runs it goes on by the changed file.
import std;
import mcpplibs.mtest;
import mcpplibs.os;
import meng.agent;
import mlibs.json;
import openas;
import omui.host.headless;
import omui.ui.canvas;
import omui.ui.canvas.kit;
import omui.ui.canvas.design;
import mstudio.editors;
import mstudio.cli;
import hanim.machine.tool;

using namespace mcpplibs::mtest;
namespace agent = meng::agent;
namespace editors = mstudio::editors;

namespace {

// The designer in mstudio's package (`modules/plugins/machine` of it), as the timeline designer's test finds its own.
std::filesystem::path plugin_source_of() {
    const std::filesystem::path repository = std::filesystem::path(__FILE__).parent_path().parent_path().parent_path().parent_path().parent_path();
    for (const std::filesystem::path& package : {repository, repository / "modules"})
        if (std::filesystem::exists(package / "modules" / "plugins" / "machine" / "machine.designer.plugin.xdef.ts")) return package / "modules" / "plugins" / "machine";
    return repository / "modules" / "plugins" / "machine";
}
const std::filesystem::path plugin_source = plugin_source_of();

// hanim's example button (apps/hanim/examples/button.machine.xdef.json).
constexpr std::string_view button = R"({"$format": "machine@1", "machine": {
  "sources": ["rest", "glow", "squash"],
  "inputs": [{"name": "hovered", "type": "boolean"}, {"name": "press", "type": "trigger"}],
  "states": [
    {"name": "idle", "play": {"source": "rest"}},
    {"name": "hover", "play": {"source": "glow", "length": 1}},
    {"name": "pressed", "play": {"source": "squash", "length": 0.4, "loop": false}}
  ],
  "initial": "idle",
  "transitions": [
    {"from": "idle", "to": "hover", "when": {"input": "hovered", "is": true}, "fade": 0.25},
    {"from": "hover", "to": "idle", "when": {"not": {"input": "hovered", "is": true}}, "fade": 0.25},
    {"from": "hover", "to": "pressed", "when": {"input": "press", "fired": true}, "fade": 0},
    {"from": "pressed", "to": "hover", "after": 0.4, "fade": 0.1, "ease": "out_cubic"}
  ],
  "blend": {"fade": 0.2, "ease": "smoothstep"},
  "trial": [
    {"at": 0.5, "set": "hovered", "value": true},
    {"at": 1.2, "fire": "press"},
    {"at": 2.2, "set": "hovered", "value": false}
  ],
  "length": 3
}})";

// A canvas's behaviour: a card is held by a press, carried by the pointer and let go (the plugin's fixture).
std::string note() { return mcpplibs::os::fs::read(plugin_source / "fixtures" / "note.behavior.xdef.ts").value_or(""); }

struct Reply {
    std::string data, code, text;
    bool done = false;
};

Reply ask(agent::Session& session, std::string_view line) {
    Reply out;
    session.request(line, [&](std::string_view record) {
        auto parsed = mlibs::json::Document::parse(record, "record");
        if (!parsed) return;
        const auto root = parsed->root();
        const auto kind = root["kind"].text().value_or("");
        if (kind == "data" && out.data.empty()) out.data = root["data"].dump();
        if (kind == "error") {
            out.code = root["code"].text().value_or("");
            out.text = root["text"].text().value_or("");
        }
        if (kind == "result") out.done = root["exitCode"].integer() == 0;
    });
    return out;
}

std::string read(const std::filesystem::path& file) { return mcpplibs::os::fs::read(file).value_or(""); }

// A project with the button's machine and the note's behaviour, and the designer copied beside it (its files, not its
// history).
struct Project {
    std::filesystem::path root, plugin, machine, behavior;
    explicit Project(std::string_view name) {
        root = std::filesystem::temp_directory_path() / "mstudio-machine-designer" / std::string(name);
        std::error_code error;
        std::filesystem::remove_all(root, error);
        plugin = root / "plugins" / "machine";
        std::filesystem::create_directories(plugin, error);
        for (const auto& entry : std::filesystem::directory_iterator(plugin_source, error))
            if (!mcpplibs::os::fs::utf8(entry.path().filename()).starts_with('.'))
                std::filesystem::copy(entry.path(), plugin / entry.path().filename(), std::filesystem::copy_options::recursive, error);
        machine = root / "button.machine.xdef.json";
        (void)mcpplibs::os::fs::write_atomic(machine, button);
        behavior = root / "note.behavior.xdef.ts";
        (void)mcpplibs::os::fs::write_atomic(behavior, note());
    }
};

// The project's documents as the designer requires them (`hanim.documents`: here the machines alone; `omui.behaviors`),
// lent by the window.
struct Lent final : mstudio::Plugin {
    agent::Subject* subject = nullptr;
    std::vector<agent::Subject*> subjects() override { return {subject}; }
};
mstudio::Manifest documents_manifest(std::string_view name) {
    mstudio::Manifest manifest;
    manifest.name = std::string(name);
    manifest.version = {0, 1, 0};
    manifest.role = mstudio::Role::domain;
    manifest.tier = mstudio::Tier::builtin;
    manifest.design = std::string(agent::design_protocol);
    manifest.effects = {"read", "reversible"};
    return manifest;
}

// The workbench's window over the project: its machines and behaviours designed, the designer in an area showing one of
// them (`button` at a moment of its trial).
struct Window {
    std::vector<agent::Subject*> held;
    mstudio::PluginHost host{{.workbench_major = mstudio::workbench_major,
                              .request = [this](const mstudio::Manifest& plugin, std::string_view request) { return answered(plugin, request); },
                              .limits = {},
                              .told = {},
                              .author_cap = {}}};
    hanim::machine::tool::Machines machines;
    omui::world::design::Behaviors behaviors;
    std::unique_ptr<mstudio::Workbench> workbench;
    std::unique_ptr<editors::Studio> studio;
    omui::Headless headless{[] {
        omui::HeadlessOptions options;
        options.size = {900, 640};
        return options;
    }()};

    Window(const Project& project, double moment, std::string_view of = "button") : machines(project.root), behaviors(project.root) {
        for (const auto& [name, subject] : {std::pair<std::string_view, agent::Subject*>{"hanim.documents", &machines}, {"omui.behaviors", &behaviors}}) {
            host.add_builtin(documents_manifest(name), [subject](const mstudio::Manifest&) {
                auto made = std::make_unique<Lent>();
                made->subject = subject;
                return made;
            });
            expect(fatal(host.enable(name).has_value()));
        }
        const auto name = host.discover_plugin(project.plugin);
        expect(fatal(name.has_value())) << (name ? "" : mstudio::to_text(name.error()));
        mstudio::Layout layout;
        mstudio::LayoutNode area;
        area.kind = mstudio::LayoutNode::Kind::area;
        area.area = mstudio::Area{.id = "designer", .editor = "machine-designer", .of = std::string(of), .state = std::format(R"({{"time":{}}})", moment)};
        layout.home = "designer";
        layout.windows.push_back({.id = "main", .title = "Meng Studio", .root = std::move(area)});
        workbench = std::make_unique<mstudio::Workbench>(std::move(layout), host);
        editors::add_editors(*workbench);
        (void)host.enable(*name);
        expect(fatal(host.find(*name)->state == mstudio::PluginState::active)) << "an area that opens a machine activates it once it is enabled";
        held = {workbench.get()};
        std::ranges::copy(host.subjects(), std::back_inserter(held));  // the machines among them, through the lent plugin
        studio = std::make_unique<editors::Studio>(*workbench, std::vector<agent::Subject*>{&machines, &behaviors});
        editors::attach(*studio, headless.runtime());
        headless.mount("main", editors::window(*studio));
        headless.settle();
    }
    ~Window() { editors::detach(*studio, headless.runtime()); }

    std::string answered(const mstudio::Manifest& plugin, std::string_view request) {
        const auto author = plugin.author.empty() ? std::nullopt : openas::parse(plugin.author);
        agent::SubjectSession session(held, {.actor = author.value_or(openas::Actor{openas::Kind::program, plugin.name, {}})});
        const Reply reply = ask(session, request);
        if (!reply.code.empty()) return std::format(R"({{"error":{{"code":{},"text":{}}}}})", agent::json_text(reply.code), agent::json_text(reply.text));
        return std::format(R"({{"data":{}}})", reply.data.empty() ? std::string("null") : reply.data);
    }
    omui::NodeId node(std::string_view tail) {
        omui::Runtime& runtime = headless.runtime();
        std::vector<omui::NodeId> stack{runtime.root()};
        while (!stack.empty()) {
            const omui::NodeId at = stack.back();
            stack.pop_back();
            if (runtime.path(at).ends_with(tail)) return at;
            std::ranges::copy(runtime.children(at), std::back_inserter(stack));
        }
        return {};
    }
    std::string text(std::string_view tail) {
        const omui::NodeId found = node(tail);
        if (!headless.runtime().valid(found)) return "(none)";
        const omui::Value value = headless.runtime().get(found, "text");
        return value.type() == omui::Value::Type::text ? std::string(value.as_string()) : std::string("(not text)");
    }
    // The graph the editor holds, as JSON.
    std::string graph() {
        const omui::NodeId found = node("machine/states");
        return headless.runtime().valid(found) ? headless.runtime().get(found, "graph").json() : std::string("(none)");
    }
    // A person's action on the graph editor (what a gesture or a key performs), then the window settled.
    bool act(std::string_view action, omui::Value args) {
        const omui::NodeId found = node("machine/states");
        if (!headless.runtime().valid(found)) return false;
        omui::Invocation invocation;
        invocation.actor = {"person", "you", {}};
        invocation.args = std::move(args);
        const bool done = headless.tree().act(headless.runtime().path(found), action, invocation).exit_code() == std::optional<int>(0);
        headless.settle();
        return done;
    }
    // A person's click on a node: down and up at its middle (false when it is not drawn within the window).
    bool click(std::string_view tail) {
        const omui::NodeId found = node(tail);
        if (!headless.runtime().valid(found)) return false;
        const omui::Rect box = headless.runtime().drawn_bounds(found);
        if (box.width <= 0 || box.height <= 0 || box.x + box.width / 2 >= 900 || box.y + box.height / 2 >= 640) return false;
        const omui::Point at{box.x + box.width / 2, box.y + box.height / 2};
        headless.step({omui::PointerEvent{.kind = omui::PointerKind::down, .position = at, .button = omui::MouseButton::left, .buttons = 1}});
        headless.step({omui::PointerEvent{.kind = omui::PointerKind::up, .position = at, .button = omui::MouseButton::left}});
        headless.settle();
        return true;
    }
    // The machine as `machine.check` reads it now: its transitions, as JSON.
    std::string transitions() {
        agent::SubjectSession session({&machines}, {});
        const Reply checked = ask(session, R"({"op":"machine.check","file":"button.machine.xdef.json"})");
        auto parsed = mlibs::json::Document::parse(checked.data.empty() ? std::string_view("{}") : std::string_view(checked.data), "check");
        return parsed ? parsed->root()["transitions"].dump() : std::string();
    }
};

// The kernel's changes of a subject, as the person's session reads them: each batch once.
std::size_t batches(editors::Studio& studio, std::string_view subject) {
    const auto read = studio.ask(std::format(R"({{"op":"changes","subject":{},"since":0}})", agent::json_text(subject)));
    std::set<std::int64_t> seen;
    if (auto parsed = mlibs::json::Document::parse(read.data.empty() ? std::string_view("{}") : std::string_view(read.data), "changes"))
        for (const auto& change : parsed->root()["changes"].items()) seen.insert(change["batch"].integer().value_or(-1));
    return seen.size();
}

}  // namespace

static UTest cases{"mstudio.machine_designer", [] {
    "the machine at the area's moment: its states with the active one, its transitions, the inputs and what plays"_test = [] {
        const Project project("draw");
        Window window(project, 1.0);
        expect(window.text("machine/header/title") == "button at 1 s") << window.text("machine/header/title") << " — " << window.text("area.designer.missing");
        auto graph = mlibs::json::Document::parse(window.graph(), "graph");
        expect(fatal(graph.has_value())) << window.graph();
        const auto nodes = graph->root()["nodes"].items();
        expect(fatal(nodes.size() == 3u)) << window.graph();
        expect(nodes[0]["id"].text() == "idle" && nodes[0]["kind"].text() == "initial" && nodes[0]["label"].text() == "idle · rest") << window.graph();
        expect(nodes[1]["id"].text() == "hover" && nodes[1]["kind"].text() == "active") << "hover is what is active at 1 s: " << window.graph();
        const auto edges = graph->root()["edges"].items();
        expect(fatal(edges.size() == 4u)) << window.graph();
        expect(edges[0]["id"].text() == "t0" && edges[0]["label"].text() == "when hovered · 0.25 s") << window.graph();
        expect(edges[2]["label"].text() == "when press fired" && edges[3]["label"].text() == "after 0.4 s · 0.1 s") << window.graph();
        expect(window.text("input.hovered/value") == "true" && window.text("input.press/write") != "(none)") << window.text("input.hovered/value");
        expect(window.text("source0/playing").starts_with("glow (hover)")) << window.text("source0/playing");
    };

    "a transition taken out in the graph is the machine's edit: the trial's frame after it changes; undo puts it back"_test = [] {
        const Project project("disconnect");
        Window window(project, 1.3);
        expect(window.text("source0/playing").starts_with("squash (pressed)")) << "pressed at 1.3 s: " << window.text("source0/playing");
        const std::string before = window.transitions();
        expect(fatal(window.act("disconnect", omui::Value{}.set("edge", "t2"))));
        expect(window.transitions() != before && !window.transitions().contains(R"("to":"pressed","label":"hover → pressed)")) << window.transitions();
        expect(window.text("source0/playing").starts_with("glow (hover)")) << "no press taken: still hover at 1.3 s: " << window.text("source0/playing");
        expect(batches(*window.studio, "machine.designer") == 1u) << "one edit of the graph, one change";
        const auto undone = window.studio->ask(R"({"op":"undo"})");
        expect(undone.done) << undone.text;
        window.headless.settle();
        expect(window.transitions() == before) << window.transitions();
        expect(window.text("source0/playing").starts_with("squash (pressed)")) << window.text("source0/playing");
    };

    "a state moved is written as its `at`, the others fixed where they are drawn; the next reading draws it there"_test = [] {
        const Project project("move");
        Window window(project, 1.0);
        expect(fatal(window.act("move_node", omui::Value{}.set("node", "pressed").set("x", 400.0).set("y", 200.0))));
        auto machine = mlibs::json::Document::parse(read(project.machine), "machine");
        expect(fatal(machine.has_value()));
        const auto states = machine->root()["machine"]["states"].items();
        expect(states[2]["at"].dump() == "[400,200]") << read(project.machine);
        expect(states[0]["at"].is_array() && states[1]["at"].is_array()) << "the others are fixed where they were drawn: " << read(project.machine);
        expect(window.graph().contains(R"("id":"pressed")") && window.graph().contains("[400,200]")) << window.graph();
        expect(window.studio->ask(R"({"op":"undo"})").done);
        expect(read(project.machine) == button) << "taken back to the byte: " << read(project.machine);
    };

    "the input panel tries the machine live: a press fired at the moment cuts to its squash"_test = [] {
        const Project project("input");
        Window window(project, 1.0);
        expect(window.text("source0/playing").starts_with("glow (hover)")) << window.text("source0/playing");
        expect(fatal(window.click("input.press/write")));
        expect(window.text("source0/playing").starts_with("squash (pressed)")) << window.text("source0/playing");
        expect(read(project.machine).contains(R"({ "at": 1, "fire": "press" })")) << read(project.machine);
        expect(window.studio->ask(R"({"op":"undo"})").done);
        window.headless.settle();
        expect(window.text("source0/playing").starts_with("glow (hover)")) << window.text("source0/playing");
    };

    "a canvas's behaviour: its states, transitions and variables drawn, what it does in a state listed; an edge taken out is the file's edit, its undo the bytes"_test = [] {
        const Project project("behavior");
        Window window(project, 0, "note/note");
        expect(window.text("machine/header/title") == "note/note" && window.text("inputs.title") == "Variables" && window.text("sources.title") == "Without leaving")
            << window.text("machine/header/title") << " — " << window.text("area.designer.missing");
        auto graph = mlibs::json::Document::parse(window.graph(), "graph");
        expect(fatal(graph.has_value())) << window.graph();
        const auto nodes = graph->root()["nodes"].items(), edges = graph->root()["edges"].items();
        expect(fatal(nodes.size() == 2u && edges.size() == 3u)) << window.graph();
        expect(nodes[0]["id"].text() == "idle" && nodes[0]["kind"].text() == "initial" && nodes[1]["at"].dump() == "[260,40]") << window.graph();
        expect(edges[0]["label"].text() == "on pointer_down when hit != null && !vars.locked" && edges[1]["label"].text() == "on pointer_up") << window.graph();
        expect(window.text("input.locked/value") == "boolean" && window.text("input.locked/write") == "(none)") << window.text("input.locked/value");
        expect(window.text("t1/playing") == "carrying on pointer_move: move(hit.node, delta.world)") << window.text("t1/playing");
        expect(fatal(window.act("disconnect", omui::Value{}.set("edge", "t3"))));
        expect(!read(project.behavior).contains("pointer_cancel") && read(project.behavior).contains("// as far as the pointer went")) << read(project.behavior);
        expect(batches(*window.studio, "machine.designer") == 1u);
        expect(window.studio->ask(R"({"op":"undo"})").done);
        expect(read(project.behavior) == note()) << "taken back to the byte: " << read(project.behavior);
        // A state moved: its `at` alone.
        expect(fatal(window.act("move_node", omui::Value{}.set("node", "carrying").set("x", 300.0).set("y", 120.0))));
        expect(read(project.behavior).contains("at: [300, 120],") && read(project.behavior).contains("at: [40, 40],")) << read(project.behavior);
        expect(window.studio->ask(R"({"op":"undo"})").done && read(project.behavior) == note());
    };

    "an agent edits the behaviour a canvas is running, with no window of the editor's: the next event of the drag goes by the changed file"_test = [] {
        const Project project("behavior-live");
        Window window(project, 0, "note/note");
        omui::register_canvas_kit();
        expect(window.behaviors.load() == std::vector<std::string>{"note"}) << "the process that runs them loads the directory";
        omui::world::Scene& scene = omui::world::scene("machine-designer-live");
        scene.clear();
        scene.kind("card", {});
        const auto card = scene.add({.kind = "card", .x = -300, .y = -200, .width = 100, .height = 100, .key = "a"});
        omui::Headless canvas({.size = {800, 600}});
        canvas.mount("main", omui::column({.width = 800, .height = 600},
                                          {omui::canvas({.id = "board", .behaviors = std::vector<std::string>{"note"}, .scene = "machine-designer-live", .width = 800, .height = 600})}));
        canvas.settle();
        const auto move_to = [&](float x) { canvas.step({omui::PointerEvent{.kind = omui::PointerKind::move, .position = {x, 150}, .buttons = 1}}); };
        canvas.step({omui::PointerEvent{.kind = omui::PointerKind::down, .position = {150, 150}, .button = omui::MouseButton::left, .buttons = 1, .clicks = 1}});
        move_to(160);
        expect(scene.rect(card).x == -290.0) << scene.rect(card).x;
        // The agent, through the kernel alone: what a move does in `carrying`, by the transition the designer lists.
        agent::SubjectSession session(window.held, {.actor = {openas::Kind::agent, "claude", {}}});
        const Reply changed = ask(session, R"json({"op":"behavior.set","node":"note/note/transitions/1","property":"do","value":["move(hit.node, {'x': delta.world.x * 3, 'y': 0})"]})json");
        expect(changed.done) << changed.text;
        move_to(170);
        expect(scene.rect(card).x == -260.0) << "the drag went on, by the changed file: " << scene.rect(card).x;
        canvas.step({omui::PointerEvent{.kind = omui::PointerKind::up, .position = {170, 150}, .button = omui::MouseButton::left}});
    };

    "mstudio plugin check passes on the designer as it is in the repository"_test = [] {
        std::ostringstream out, err;
        const int code = mstudio::cli::run(std::vector<std::string>{"mstudio", "plugin", "check", mcpplibs::os::fs::utf8(plugin_source)}, out, err);
        expect(eq(code, 0) && out.str().contains(R"("failed":0)")) << out.str() << err.str();
    };
}};
