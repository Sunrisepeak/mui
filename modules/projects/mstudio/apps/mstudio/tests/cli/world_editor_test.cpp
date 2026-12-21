// The world editor's acceptance (the world plan's WO15) in Meng Studio's editors, headless, over meng's worlds (the
// built-in domain `meng.world`: meng.runtime's one subject `world`): the 3D designer shows a world document's entities
// and moves one through the viewport — one edit of its `at`, the person's undo giving the file its bytes back; the
// outline and the properties read the same addresses; the timeline's markers are the world's consequences; and the
// world is played from its document in the same window's session: its seats sat in, a step played.
import std;
import mcpplibs.mtest;
import mcpplibs.os;
import meng.agent;
import mlibs.json;
import openas;
import omui.host.headless;
import mstudio.editors;
import mstudio.cli;
import meng.runtime.world;
import meng.matter.lab;
import hanim.studio;

using namespace mcpplibs::mtest;
namespace agent = meng::agent;
namespace editors = mstudio::editors;

namespace {

std::filesystem::path scene_source_of() {
    const std::filesystem::path repository = std::filesystem::path(__FILE__).parent_path().parent_path().parent_path().parent_path().parent_path();
    for (const std::filesystem::path& package : {repository, repository / "modules"})
        if (std::filesystem::exists(package / "modules" / "plugins" / "scene" / "scene.designer.plugin.xdef.ts")) return package / "modules" / "plugins" / "scene";
    return repository / "modules" / "plugins" / "scene";
}
const std::filesystem::path scene_source = scene_source_of();
const std::filesystem::path panel_source = scene_source.parent_path() / "world";

constexpr std::string_view yard = R"({"$format":"world@2","world":{"settings":{"hz":60,"duration":2},"entities":[
  {"id":"floor","body":"fixed","shape":{"box":[6,0.5,6]},"at":[0,-0.5,0]},
  {"id":"crate","shape":{"box":[0.5,0.5,0.5]},"at":[0,2,0]},
  {"id":"hero","character":{},"at":[2,0.05,0],"seat":"player"}]}}
)";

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

// A project with a world document, and the 3D designer copied beside it.
struct Project {
    std::filesystem::path root, plugin, panel, document;
    explicit Project(std::string_view name) {
        root = std::filesystem::temp_directory_path() / "mstudio-world-editor" / std::string(name);
        std::error_code error;
        std::filesystem::remove_all(root, error);
        plugin = root / "plugins" / "scene";
        std::filesystem::create_directories(plugin, error);
        for (const auto& entry : std::filesystem::directory_iterator(scene_source, error))
            if (!mcpplibs::os::fs::utf8(entry.path().filename()).starts_with('.'))
                std::filesystem::copy(entry.path(), plugin / entry.path().filename(), std::filesystem::copy_options::recursive, error);
        panel = root / "plugins" / "world";
        std::filesystem::create_directories(panel, error);
        for (const auto& entry : std::filesystem::directory_iterator(panel_source, error))
            if (!mcpplibs::os::fs::utf8(entry.path().filename()).starts_with('.'))
                std::filesystem::copy(entry.path(), panel / entry.path().filename(), std::filesystem::copy_options::recursive, error);
        std::filesystem::create_directories(root / "hanim", error);
        document = root / "yard.world.xdef.json";
        std::ofstream(document, std::ios::binary) << yard;
    }
};

struct Lent final : mstudio::Plugin {
    std::vector<agent::Subject*> lent;
    std::vector<agent::Subject*> subjects() override { return lent; }
};
mstudio::Manifest manifest_of(std::string name, mstudio::Role role) {
    mstudio::Manifest manifest;
    manifest.name = std::move(name);
    manifest.version = {0, 1, 0};
    manifest.role = role;
    manifest.tier = mstudio::Tier::builtin;
    if (role == mstudio::Role::domain) manifest.design = std::string(agent::design_protocol);
    manifest.effects = {"read", "reversible"};
    return manifest;
}

// The workbench's window over the project: meng's worlds, the 3D designer in an area showing the yard.
struct Window {
    std::vector<agent::Subject*> held;
    std::shared_ptr<agent::Claims> claims = std::make_shared<agent::Claims>();
    mstudio::PluginHost host{{.workbench_major = mstudio::workbench_major,
                              .request = [this](const mstudio::Manifest& plugin, std::string_view request) { return answered(plugin, request); },
                              .limits = {},
                              .told = {},
                              .author_cap = {}}};
    meng::runtime::World world;
    hanim::studio::Documents documents;  // the 3D designer's other domain (its own cases' worlds): none here
    std::unique_ptr<mstudio::Workbench> workbench;
    std::unique_ptr<editors::Studio> studio;
    omui::Headless headless{[] {
        omui::HeadlessOptions options;
        options.size = {900, 640};
        return options;
    }()};

    explicit Window(const Project& project, std::string editor = "scene-designer") : world(project.root), documents(project.root / "hanim") {
        host.add_builtin(manifest_of("meng.world", mstudio::Role::domain), [this](const mstudio::Manifest&) {
            auto made = std::make_unique<Lent>();
            made->lent = {&world};
            return made;
        });
        expect(fatal(host.enable("meng.world").has_value()));
        host.add_builtin(manifest_of("hanim.documents", mstudio::Role::domain), [this](const mstudio::Manifest&) {
            auto made = std::make_unique<Lent>();
            made->lent = {&documents};
            return made;
        });
        expect(fatal(host.enable("hanim.documents").has_value()));
        const auto name = host.discover_plugin(editor == "scene-designer" ? project.plugin : project.panel);
        expect(fatal(name.has_value())) << (name ? "" : mstudio::to_text(name.error()));
        mstudio::Layout layout;
        mstudio::LayoutNode area;
        area.kind = mstudio::LayoutNode::Kind::area;
        area.area = mstudio::Area{.id = "scene", .editor = editor, .of = "yard", .state = R"({"time":0})"};
        layout.home = "scene";
        layout.windows.push_back({.id = "main", .title = "Meng Studio", .root = std::move(area)});
        workbench = std::make_unique<mstudio::Workbench>(std::move(layout), host);
        editors::add_editors(*workbench);
        (void)host.enable(*name);
        expect(fatal(host.find(*name)->state == mstudio::PluginState::active)) << "an area that opens a world activates it once it is enabled";
        held = {workbench.get()};
        std::ranges::copy(host.subjects(), std::back_inserter(held));
        studio = std::make_unique<editors::Studio>(*workbench, std::vector<agent::Subject*>{&world});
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
    std::string get(std::string_view tail, std::string_view property) {
        const omui::NodeId found = node(tail);
        if (!headless.runtime().valid(found)) return "(none)";
        const omui::Value value = headless.runtime().get(found, property);
        return value.type() == omui::Value::Type::text ? std::string(value.as_string()) : value.json();
    }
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
    // One of the viewport's actions on the view, as an agent on the interface sends it: empty when done, else what it said.
    std::string act(std::string_view action, omui::Value args) {
        const omui::NodeId view = node("/view");
        if (!headless.runtime().valid(view)) return "no viewport";
        omui::Invocation call;
        call.actor = {"person", "you", {}};
        call.args = std::move(args);
        const auto answer = headless.tree().act(headless.runtime().path(view), action, call);
        headless.settle();
        if (answer.exit_code() == std::optional<int>(0)) return {};
        std::string said = std::string(action) + ":";
        for (const auto& record : answer.records()) said += " " + record.json();
        return said;
    }
};

}  // namespace

static UTest cases{"mstudio.world_editor", [] {
    "the 3D designer shows a world document's entities and moves one through the viewport; the person's undo gives the bytes back"_test = [] {
        const Project project("move");
        Window window(project);
        const std::string scene = window.get("/view", "scene");
        for (const std::string_view id : {"yard_entities_floor", "yard_entities_crate", "yard_entities_hero"}) expect(scene.contains(id)) << id << " in " << scene;
        const std::string before = read(project.document);
        const std::string moved = window.act("move_object", omui::Value{}.set("object", "yard_entities_crate").set("x", 1.0).set("y", 2.0).set("z", 0.0));
        expect(fatal(moved.empty())) << moved;
        expect(read(project.document).contains(R"("at":[1,2,0])")) << read(project.document);
        expect(window.studio->ask(R"({"op":"undo"})").done);
        window.headless.settle();
        expect(read(project.document) == before) << "taken back to the byte";
    };

    "the outline, the properties and the timeline read the same world; it is played from its document, its seat sat in"_test = [] {
        const Project project("play");
        Window window(project);
        agent::SubjectSession person({&window.world}, {.actor = openas::Actor{openas::Kind::person, "you", {}}, .claims = window.claims, .clock = [] { return 0.0; }});
        const Reply tree = ask(person, R"({"op":"tree","subject":"world","at":"yard/entities"})");
        expect(tree.data.contains(R"("address":"yard/entities/hero")")) << tree.data;
        const Reply props = ask(person, R"({"op":"props","subject":"world","at":"yard/entities/crate"})");
        expect(props.data.contains(R"("name":"at")")) << props.data;
        const Reply time = ask(person, R"({"op":"time","subject":"world","at":"yard"})");
        expect(time.data.contains("floor touches crate")) << "the consequences as the timeline's markers: " << time.data;
        expect(ask(person, R"({"op":"world.play","node":"yard"})").done);
        expect(ask(person, R"({"op":"sit","subject":"world","at":"yard/entities/hero"})").done);
        expect(ask(person, R"({"op":"world.act","seat":"yard/entities/hero","axis":[-1,0]})").done && ask(person, R"({"op":"world.step","steps":30})").done);
        const Reply seen = ask(person, R"({"op":"world.observe","seat":"yard/entities/hero"})");
        expect(seen.data.contains(R"("seat":"yard/entities/hero")")) << seen.data;
        expect(ask(person, R"({"op":"world.stop"})").done);
    };

    "the world panel: Play builds the world, its seat is listed, the person sits through Sit; the consequences are listed"_test = [] {
        const Project project("panel");
        Window window(project, "world-panel");
        expect(window.get("world/title", "text") == "The world yard") << window.get("world/title", "text");
        expect(fatal(window.click("controls/play")));
        expect(window.world.played() == std::optional<std::string>("yard"));
        window.headless.settle();
        expect(fatal(window.click("yard_entities_hero/sit"))) << "the hero's seat has a row with Sit";
        const auto seated = window.world.seats();
        expect(fatal(seated.size() == 1u));
        agent::SubjectSession reader({&window.world});
        const Reply state = ask(reader, R"({"op":"world.state"})");
        expect(state.data.contains(R"("sitter":"person:you)")) << "the person sits, not the plugin: " << state.data;
        expect(window.get("world", "text") != "(none)");
        expect(fatal(window.click("controls/stop")));
        expect(!window.world.played().has_value());
    };

    "a project's material lab (`matter/`) is a domain beside its worlds: the same session reads its materials, writes a column"_test = [] {
        const Project project("lab");
        expect(fatal(meng::matter::lab::Lab::create(project.root / "matter", {.shape = {16, 8}}).has_value()));
        const auto provided = mstudio::cli::project_plugins();
        const auto lab = std::ranges::find_if(provided, [](const auto& one) { return one.manifest.name == "meng.matter.lab"; });
        expect(fatal(lab != provided.end()));
        const auto domain = lab->make(project.root);
        const auto world = std::ranges::find_if(provided, [](const auto& one) { return one.manifest.name == "meng.world"; })->make(project.root);
        auto held = domain->subjects();
        std::ranges::copy(world->subjects(), std::back_inserter(held));
        agent::SubjectSession person(held, {.actor = openas::Actor{openas::Kind::person, "ana", {}}});
        const Reply subjects = ask(person, R"({"op":"subjects"})");
        expect(subjects.data.contains(R"("name":"lab")") && subjects.data.contains(R"("name":"world")")) << subjects.data;
        const Reply tree = ask(person, R"({"op":"tree","subject":"lab","at":"materials"})");
        expect(tree.data.contains(R"("address":"materials/wood")")) << tree.data;
        expect(ask(person, R"({"op":"lab.material","name":"wood","properties":{"ignition":650}})").done);
        const Reply props = ask(person, R"({"op":"props","subject":"lab","at":"materials/wood"})");
        expect(props.data.contains(R"("name":"ignition","type":"number","value":650)")) << props.data;
        expect(lab->make(project.root.parent_path() / "none")->subjects().empty()) << "a project without a lab has none";
    };

    "mstudio plugin check passes on the world panel and on the 3D designer as they are in the repository"_test = [] {
        for (const std::filesystem::path& plugin : {panel_source, scene_source}) {
            std::ostringstream out, err;
            const int code = mstudio::cli::run(std::vector<std::string>{"mstudio", "plugin", "check", mcpplibs::os::fs::utf8(plugin)}, out, err);
            expect(eq(code, 0) && out.str().contains(R"("failed":0)")) << mcpplibs::os::fs::utf8(plugin) << ": " << out.str() << err.str();
        }
    };
}};
