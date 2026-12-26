// The 3D designer's acceptance (the plan's DS4) over modules/plugins/scene: the designer's view in the editors over hanim's
// documents, headless — the opened world drawn as a viewport's scene, its nodes a row each; the crate moved through the
// viewport (one edit of its `at`), a swatch painting the ball, each the document's own edit, the person's undo giving the
// file its bytes back; and `mstudio plugin check` passes.
import std;
import mcpplibs.mtest;
import mcpplibs.os;
import meng.agent;
import mlibs.json;
import openas;
import omui.host.headless;
import mstudio.editors;
import mstudio.plugin.cts;
import mstudio.cli;
import hanim.studio;

using namespace mcpplibs::mtest;
namespace agent = meng::agent;
namespace editors = mstudio::editors;

namespace {

std::filesystem::path plugin_source_of() {
    const std::filesystem::path repository = std::filesystem::path(__FILE__).parent_path().parent_path().parent_path().parent_path().parent_path();
    for (const std::filesystem::path& package : {repository, repository / "modules"})
        if (std::filesystem::exists(package / "modules" / "plugins" / "scene" / "scene.designer.plugin.xdef.ts")) return package / "modules" / "plugins" / "scene";
    return repository / "modules" / "plugins" / "scene";
}
const std::filesystem::path plugin_source = plugin_source_of();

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

// A project with the plugin's fixture document, and the plugin copied beside it.
struct Project {
    std::filesystem::path root, plugin, document;
    explicit Project(std::string_view name) {
        root = std::filesystem::temp_directory_path() / "mstudio-scene-designer" / std::string(name);
        std::error_code error;
        std::filesystem::remove_all(root, error);
        plugin = root / "plugins" / "scene";
        std::filesystem::create_directories(plugin, error);
        for (const auto& entry : std::filesystem::directory_iterator(plugin_source, error))
            if (!mcpplibs::os::fs::utf8(entry.path().filename()).starts_with('.'))
                std::filesystem::copy(entry.path(), plugin / entry.path().filename(), std::filesystem::copy_options::recursive, error);
        document = root / "yard.animation.xdef.json";
        std::filesystem::copy_file(plugin_source / "fixtures" / "yard.animation.xdef.json", document, error);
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

// The workbench's window over the project: hanim's documents, the designer in an area showing the yard's
// world.
struct Window {
    std::vector<agent::Subject*> held;
    mstudio::PluginHost host{{.workbench_major = mstudio::workbench_major,
                              .request = [this](const mstudio::Manifest& plugin, std::string_view request) { return answered(plugin, request); },
                              .limits = {},
                              .told = {},
                              .author_cap = {}}};
    hanim::studio::Documents documents;
    std::unique_ptr<mstudio::Workbench> workbench;
    std::unique_ptr<editors::Studio> studio;
    omui::Headless headless{[] {
        omui::HeadlessOptions options;
        options.size = {900, 640};
        return options;
    }()};

    explicit Window(const Project& project) : documents(project.root) {
        host.add_builtin(manifest_of("hanim.documents", mstudio::Role::domain), [this](const mstudio::Manifest&) {
            auto made = std::make_unique<Lent>();
            made->lent = {&documents};
            return made;
        });
        expect(fatal(host.enable("hanim.documents").has_value()));
        const auto name = host.discover_plugin(project.plugin);
        expect(fatal(name.has_value())) << (name ? "" : mstudio::to_text(name.error()));
        mstudio::Layout layout;
        mstudio::LayoutNode area;
        area.kind = mstudio::LayoutNode::Kind::area;
        area.area = mstudio::Area{.id = "scene", .editor = "scene-designer", .of = "yard/world", .state = R"({"time":0})"};
        layout.home = "scene";
        layout.windows.push_back({.id = "main", .title = "Meng Studio", .root = std::move(area)});
        workbench = std::make_unique<mstudio::Workbench>(std::move(layout), host);
        editors::add_editors(*workbench);
        (void)host.enable(*name);
        expect(fatal(host.find(*name)->state == mstudio::PluginState::active)) << "an area that opens an object activates it once it is enabled";
        held = {workbench.get()};
        std::ranges::copy(host.subjects(), std::back_inserter(held));
        studio = std::make_unique<editors::Studio>(*workbench, std::vector<agent::Subject*>{&documents});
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
    std::string get(std::string_view id, std::string_view property) { return headless.text(id, property); }
    bool click(std::string_view id) { return headless.click(id) && headless.settle() > 0; }
    // One of the viewport's actions on the view, as an agent on the interface sends it: empty when done, else what it said.
    std::string act(std::string_view action, omui::Value args) { return headless.act("view", action, std::move(args)); }
    // A node chosen by the person, as a press on it does through the designer.
    void choose(std::string_view node) {
        expect(studio->ask(std::format(R"({{"op":"select","subject":"document","at":["yard/world/{}"]}})", node)).done);
        headless.settle();
    }
    // A node of the world as the document has it now.
    std::string world_node(const Project& project, std::string_view id) {
        auto parsed = mlibs::json::Document::parse(read(project.document), "document");
        if (parsed)
            for (const auto& each : parsed->root()["world"]["nodes"].items())
                if (each["id"].text() == id) return each.dump();
        return {};
    }
};

}  // namespace

static UTest cases{"mstudio.scene_designer", [] {
    "the opened world: a viewport's scene of its three nodes, seen whole; the one pressed is the person's choice, by its name and what it is made of"_test = [] {
        const Project project("shown");
        Window window(project);
        expect(window.get("area.scene.missing", "text").empty()) << window.get("area.scene.missing", "text");
        const std::string scene = window.get("view", "scene");
        for (const std::string_view id : {"yard_world_floor", "yard_world_crate", "yard_world_ball"}) expect(scene.contains(id)) << id << " in " << scene;
        expect(!window.headless.find("yard_world_ball/chosen.row/name")) << "nothing is chosen";
        window.choose("ball");
        expect(window.headless.save_png(std::filesystem::temp_directory_path() / "mstudio-scene-designer" / "chosen.png").has_value());
        expect(eq(window.get("yard_world_ball/chosen.row/name", "text"), std::string("ball"))) << window.get("yard_world_ball/chosen.row/name", "text");
        expect(eq(window.get("view", "selected"), std::string("object.yard_world_ball")));
    };

    "the crate moved through the viewport: one edit of its `at`; a swatch paints the ball; the person's undo gives the bytes back"_test = [] {
        const Project project("edit");
        Window window(project);
        const std::string before = read(project.document);
        const std::string moved = window.act("move_object", omui::Value{}.set("object", "yard_world_crate").set("x", 0.0).set("y", 0.0).set("z", 1.0));
        expect(fatal(moved.empty())) << moved;
        expect(window.world_node(project, "crate").contains(R"("at":[0,0,1])")) << window.world_node(project, "crate");
        expect(window.studio->ask(R"({"op":"undo"})").done);
        window.headless.settle();
        expect(read(project.document) == before) << "taken back to the byte";
        window.choose("ball");
        expect(fatal(window.click("yard_world_ball/chosen.row/paint.warm")));
        expect(window.world_node(project, "ball").contains("#ff6a3d")) << window.world_node(project, "ball");
        expect(window.studio->ask(R"({"op":"undo"})").done);
        expect(read(project.document) == before) << "the paint taken back to the byte";
    };

    "mstudio plugin check passes on the designer as it is in the repository"_test = [] {
        std::ostringstream out, err;
        (void)mstudio::cli::run(std::vector<std::string>{"mstudio", "plugin", "check", mcpplibs::os::fs::utf8(plugin_source)}, out, err);
        expect(mstudio::plugin::cts::passed(out.str())) << out.str() << err.str();
    };
}};
