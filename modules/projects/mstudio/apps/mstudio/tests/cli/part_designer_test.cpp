// The part designer's acceptance (D-417's fifth) over modules/plugins/part: the designer's view in the editors over the
// subject `part`, headless — the plate in the viewport, a hole clicked and named with its radius, the radius changed where
// it is shown and on screen the next frame, a point dragged on the flat sketch, each one entry of the person's history
// that gives the file its bytes back; the window's picture kept; and `mstudio plugin check` passes.
import std;
import mcpplibs.mtest;
import mcpplibs.os;
import meng.agent;
import mlibs.i18n;
import mlibs.json;
import mlibs.testing;
import openas;
import omui.host.headless;
import mstudio.editors;
import mstudio.cli;
import mstudio.part;

using namespace mcpplibs::mtest;
namespace agent = meng::agent;
namespace editors = mstudio::editors;

namespace {

std::filesystem::path plugin_source_of() {
    const std::filesystem::path repository = std::filesystem::path(__FILE__).parent_path().parent_path().parent_path().parent_path().parent_path();
    for (const std::filesystem::path& package : {repository, repository / "modules"})
        if (std::filesystem::exists(package / "modules" / "plugins" / "part" / "part.designer.plugin.xdef.ts")) return package / "modules" / "plugins" / "part";
    return repository / "modules" / "plugins" / "part";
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

// A project with the plugin's fixture part, and the plugin copied beside it.
struct Project {
    std::filesystem::path root, plugin, document;
    explicit Project(std::string_view name) {
        root = mlibs::testing::scratch_dir("mstudio-part-designer") / std::string(name);
        std::error_code error;
        std::filesystem::remove_all(root, error);
        plugin = root / "plugins" / "part";
        std::filesystem::create_directories(plugin, error);
        for (const auto& entry : std::filesystem::directory_iterator(plugin_source, error))
            if (!mcpplibs::os::fs::utf8(entry.path().filename()).starts_with('.'))
                std::filesystem::copy(entry.path(), plugin / entry.path().filename(), std::filesystem::copy_options::recursive, error);
        document = root / "plate.part.xdef.json";
        std::filesystem::copy_file(plugin_source / "fixtures" / "plate.part.xdef.json", document, error);
    }
};

// The workbench's window over the project: the parts, the designer in an area showing the plate.
struct Window {
    std::vector<agent::Subject*> held;
    mstudio::PluginHost host{{.workbench_major = mstudio::workbench_major,
                              .request = [this](const mstudio::Manifest& plugin, std::string_view request) { return answered(plugin, request); },
                              .limits = {},
                              .told = {},
                              .author_cap = {}}};
    mstudio::part::Parts parts;
    std::unique_ptr<mstudio::Workbench> workbench;
    std::unique_ptr<editors::Studio> studio;
    omui::Headless headless{[] {
        omui::HeadlessOptions options;
        options.size = {760, 900};
        return options;
    }()};

    explicit Window(const Project& project) : parts(project.root) {
        host.add_builtin(manifest_of("mstudio.part", mstudio::Role::domain), [this](const mstudio::Manifest&) {
            auto made = std::make_unique<Lent>();
            made->lent = {&parts};
            return made;
        });
        expect(fatal(host.enable("mstudio.part").has_value()));
        const auto name = host.discover_plugin(project.plugin);
        expect(fatal(name.has_value())) << (name ? "" : mstudio::to_text(name.error()));
        mstudio::Layout layout;
        mstudio::LayoutNode area;
        area.kind = mstudio::LayoutNode::Kind::area;
        area.area = mstudio::Area{.id = "design", .editor = "part-designer", .of = "plate", .state = R"({"time":0})"};
        layout.home = "design";
        layout.windows.push_back({.id = "main", .title = "Meng Studio", .root = std::move(area)});
        workbench = std::make_unique<mstudio::Workbench>(std::move(layout), host);
        editors::add_editors(*workbench);
        (void)host.enable(*name);
        expect(fatal(host.find(*name)->state == mstudio::PluginState::active)) << host.find(*name)->why;
        held = {workbench.get()};
        std::ranges::copy(host.subjects(), std::back_inserter(held));
        studio = std::make_unique<editors::Studio>(*workbench, std::vector<agent::Subject*>{&parts});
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
    omui::NodeId node(std::string_view id) { return headless.find(id); }
    std::string get(std::string_view id, std::string_view property) { return headless.text(id, property); }
    void click(omui::Point at) {
        headless.step({omui::PointerEvent{.kind = omui::PointerKind::down, .position = at, .button = omui::MouseButton::left, .buttons = 1}});
        headless.step({omui::PointerEvent{.kind = omui::PointerKind::up, .position = at, .button = omui::MouseButton::left}});
        headless.settle();
    }
    // One of a node's actions, as an agent on the interface sends it: empty when done, else what it said.
    std::string act(std::string_view id, std::string_view action, omui::Value args) { return headless.act(id, action, std::move(args)); }
    // A click over the viewport, place after place, until the face it names starts with `wanted`.
    bool choose(std::string_view wanted) {
        const omui::Rect box = headless.runtime().drawn_bounds(node("view"));
        for (float y = box.y + 8; y < box.y + box.height; y += 6)
            for (float x = box.x + 8; x < box.x + box.width; x += 6) {
                click({x, y});
                if (get("face.shown", "text").starts_with(wanted)) return true;
            }
        return false;
    }
    // The person's own history: what the window's session takes back.
    bool undo() {
        const bool done = studio->ask(R"({"op":"undo"})").done;
        headless.settle();
        return done;
    }
};

}  // namespace

static UTest cases{"mstudio.part_designer", [] {
    "the plate in the viewport, a hole chosen and named with its radius, the radius changed and undone"_test = [] {
        const Project project("chosen");
        Window window(project);
        expect(window.get("shown/title", "text").starts_with("plate · 6 mm")) << window.get("shown/title", "text") << " — " << window.get("area.design.missing", "text");
        const std::string scene = window.get("view", "scene");
        expect(scene.contains("\"path\"") && scene.contains("hole-1") && scene.contains("\"thickness\":6")) << scene;
        expect(fatal(window.choose("hole-"))) << "no click named a hole";
        const std::string face = window.get("face.shown", "text");
        expect(face.ends_with("· radius 4 mm")) << face;
        expect(window.get("view", "selected").starts_with("object.plate/hole-")) << window.get("view", "selected");
        const std::string before = read(project.document);
        expect(window.act("dimension.value", "set_value", omui::Value{}.set("value", 5.0)).empty()) << "the dimension's field";
        expect(window.get("face.shown", "text").ends_with("· radius 5 mm")) << window.get("face.shown", "text");
        expect(read(project.document).contains("\"hole-radius\": 5"));
        // (The arcs' radii in the path on screen, as the solver left them.)
        const std::string shown = window.get("view", "scene");
        std::size_t arcs = 0, wrong = 0;
        for (std::size_t at = shown.find('A'); at != std::string::npos; at = shown.find('A', at + 1), ++arcs)
            wrong += std::abs(std::strtod(shown.c_str() + at + 1, nullptr) - 5) > 1e-9;
        expect(arcs == 8u && wrong == 0u) << "the plate on screen is cut with the new radius: " << shown;
        expect(window.undo()) << "the person's one entry";
        expect(read(project.document) == before) << "byte for byte";
    };

    "a point dragged on the flat sketch goes through the solver, one entry of the history; the picture kept"_test = [] {
        const Project project("dragged");
        Window window(project);
        expect(fatal(window.choose("hole-"))) << "the chosen hole's sketch is the one drawn flat";
        const std::string items = window.get("sketch.points", "items");
        expect(items.contains("\"p1\"")) << items;
        const std::filesystem::path picture = mlibs::testing::scratch_dir("mstudio-part-designer-picture") / "designer.png";
        expect(window.headless.save_png(picture).has_value()) << "the window's picture, the README's";
        const std::string before = read(project.document);
        const auto parsed = omui::parse_json(items);
        expect(fatal(parsed.has_value()));
        // One hole's middle, then every one of them together: still one entry, taken back whole.
        for (const bool every : {false, true}) {
            omui::Value::List moved;
            for (const omui::Value& each : *parsed->list())
                if (each.get("id") && (every || each.get("id")->as_string() == "p1")) {
                    omui::Value item = each;
                    item.set("x", each.get("x")->as_double() + 10).set("y", each.get("y")->as_double() - 10);
                    moved.push_back(std::move(item));
                }
            expect(!every || moved.size() > 1u) << moved.size();
            expect(window.act("sketch.points", "transform", omui::Value{}.set("items", omui::Value(std::move(moved))).set("what", "move")).empty());
            expect(read(project.document) != before) << "written where they were dragged";
            expect(window.undo());
            expect(read(project.document) == before) << (every ? "all of them" : "the one");
        }
    };

    "a point with lines on it deleted: what stood on it goes too, said on the bar, all put back by one undo"_test = [] {
        const Project project("deleted");
        Window window(project);
        const std::string before = read(project.document);
        expect(window.studio->ask(R"({"op":"select","subject":"part","at":["plate/steps/1/1"]})").done);
        window.headless.settle();
        window.headless.key(omui::Key::delete_);
        window.headless.settle();
        // Its two lines, and the five constraints that held it or them.
        expect(window.headless.text("workbench.told") == "7 others went with it") << window.headless.text("workbench.told");
        expect(!read(project.document).contains("\"lower\"") && !read(project.document).contains("\"left\"")) << read(project.document);
        expect(window.undo());
        expect(read(project.document) == before) << "byte for byte";
        // A line of its and a constraint on it chosen with it: each is gone with the point, or before it; one change still.
        expect(window.studio->ask(R"({"op":"select","subject":"part","at":["plate/steps/1/1","plate/steps/1/5","plate/steps/1/15"]})").done);
        window.headless.settle();
        window.headless.key(omui::Key::delete_);
        window.headless.settle();
        expect(window.headless.text("workbench.told") == "5 others went with it") << window.headless.text("workbench.told");
        expect(window.undo());
        expect(read(project.document) == before) << "byte for byte";
    };

    "the designer in Chinese, the language changed while it is open, and back; the picture kept"_test = [] {
        const Project project("language");
        Window window(project);
        expect(fatal(window.choose("hole-")));
        const auto speak = [&](std::string_view language) {
            omui::languages().request({*mlibs::i18n::Locale::parse(language)});
            window.headless.settle();
        };
        const std::string hole = window.get("face.shown", "text").substr(0, window.get("face.shown", "text").find(' '));
        speak("zh-Hans");
        expect(eq(window.get("shown/title", "text"), std::format("plate · 厚 6 mm · {}", hole)));
        expect(eq(window.get("face.shown", "text"), std::format("{} · 半径 4 mm", hole)));
        expect(eq(window.get("parameters.title", "text"), std::string("参数")));
        expect(window.get("dimension.name", "text").starts_with("半径")) << window.get("dimension.name", "text");
        const std::filesystem::path picture = mlibs::testing::scratch_dir("mstudio-part-designer-picture") / "designer-zh.png";
        expect(window.headless.save_png(picture).has_value());
        speak("en");
        expect(eq(window.get("parameters.title", "text"), std::string("Parameters"))) << "and back";
    };

    "`mstudio plugin check` passes on the designer as it is in the repository"_test = [] {
        std::ostringstream out, err;
        const int code = mstudio::cli::run(std::vector<std::string>{"mstudio", "plugin", "check", mcpplibs::os::fs::utf8(plugin_source)}, out, err);
        expect(code == 0) << out.str() << err.str();
    };
}};
