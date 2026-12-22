// The skeleton designer's acceptance (the plan's DS5, its two-dimensional part) over modules/plugins/skeleton: the
// designer's view in the editors over hanim's rigs, headless — the arm's bones a row each in tree order; a child added at
// the lower arm's tip by its button, the rig's own insert, the person's undo giving the file its bytes back; the upper
// arm's weight painted by a stroke over the hand's picture; a bone made to reach and keyed at the area's moment; and
// `mstudio plugin check` passes.
import std;
import mcpplibs.mtest;
import mcpplibs.os;
import meng.agent;
import mlibs.json;
import openas;
import omui.host.headless;
import omui.ui.manipulate;
import mstudio.editors;
import mstudio.cli;
import hanim.studio;
import hanim.rig.tool;

using namespace mcpplibs::mtest;
namespace agent = meng::agent;
namespace editors = mstudio::editors;

namespace {

std::filesystem::path plugin_source_of() {
    const std::filesystem::path repository = std::filesystem::path(__FILE__).parent_path().parent_path().parent_path().parent_path().parent_path();
    for (const std::filesystem::path& package : {repository, repository / "modules"})
        if (std::filesystem::exists(package / "modules" / "plugins" / "skeleton" / "skeleton.designer.plugin.xdef.ts")) return package / "modules" / "plugins" / "skeleton";
    return repository / "modules" / "plugins" / "skeleton";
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
        root = std::filesystem::temp_directory_path() / "mstudio-skeleton-designer" / std::string(name);
        std::error_code error;
        std::filesystem::remove_all(root, error);
        plugin = root / "plugins" / "skeleton";
        std::filesystem::create_directories(plugin, error);
        for (const auto& entry : std::filesystem::directory_iterator(plugin_source, error))
            if (!mcpplibs::os::fs::utf8(entry.path().filename()).starts_with('.'))
                std::filesystem::copy(entry.path(), plugin / entry.path().filename(), std::filesystem::copy_options::recursive, error);
        document = root / "arm.rig.xdef.json";
        std::filesystem::copy_file(plugin_source / "fixtures" / "arm.rig.xdef.json", document, error);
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

// The workbench's window over the project: hanim's documents and rigs, the designer in an area showing the arm.
struct Window {
    std::vector<agent::Subject*> held;
    mstudio::PluginHost host{{.workbench_major = mstudio::workbench_major,
                              .request = [this](const mstudio::Manifest& plugin, std::string_view request) { return answered(plugin, request); },
                              .limits = {},
                              .told = {},
                              .author_cap = {}}};
    hanim::studio::Documents documents;
    hanim::rig::tool::Rigs rigs;
    std::unique_ptr<mstudio::Workbench> workbench;
    std::unique_ptr<editors::Studio> studio;
    omui::Headless headless{[] {
        omui::HeadlessOptions options;
        options.size = {900, 640};
        return options;
    }()};

    explicit Window(const Project& project) : documents(project.root), rigs(project.root) {
        host.add_builtin(manifest_of("hanim.documents", mstudio::Role::domain), [this](const mstudio::Manifest&) {
            auto made = std::make_unique<Lent>();
            made->lent = {&documents, &rigs};
            return made;
        });
        expect(fatal(host.enable("hanim.documents").has_value()));
        const auto name = host.discover_plugin(project.plugin);
        expect(fatal(name.has_value())) << (name ? "" : mstudio::to_text(name.error()));
        mstudio::Layout layout;
        mstudio::LayoutNode area;
        area.kind = mstudio::LayoutNode::Kind::area;
        area.area = mstudio::Area{.id = "skeleton", .editor = "skeleton-designer", .of = "arm", .state = R"({"time":0})"};
        layout.home = "skeleton";
        layout.windows.push_back({.id = "main", .title = "Meng Studio", .root = std::move(area)});
        workbench = std::make_unique<mstudio::Workbench>(std::move(layout), host);
        editors::add_editors(*workbench);
        (void)host.enable(*name);
        expect(fatal(host.find(*name)->state == mstudio::PluginState::active)) << "an area that opens an object activates it once it is enabled";
        held = {workbench.get()};
        std::ranges::copy(host.subjects(), std::back_inserter(held));
        studio = std::make_unique<editors::Studio>(*workbench, std::vector<agent::Subject*>{&rigs, &documents});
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

static UTest cases{"mstudio.skeleton_designer", [] {
    "the arm's bones a row each in tree order; a child added at the lower arm's tip, the person's undo giving the bytes back"_test = [] {
        const Project project("bones");
        Window window(project);
        expect(window.get("upper/bone.name", "text").starts_with("· upper · 40 long")) << window.get("upper/bone.name", "text") << " — " << window.get("area.skeleton.missing", "text");
        expect(window.get("lower/bone.name", "text").starts_with("· · lower")) << window.get("lower/bone.name", "text");
        const std::string before = read(project.document);
        expect(fatal(window.click("lower/bone.name")));
        expect(fatal(window.click("chosen/lower/child")));
        expect(read(project.document).contains(R"("name": "lower-2")")) << read(project.document);
        expect(window.studio->ask(R"({"op":"undo"})").done);
        expect(read(project.document) == before) << "taken back to the byte";
    };

    "a stroke over the hand's picture paints the chosen bone's weight: one change, shown at once, the person's undo giving the bytes back"_test = [] {
        const Project project("stroke");
        Window window(project);
        const std::string before = read(project.document);
        expect(fatal(window.click("upper/bone.name")));
        const omui::NodeId brush = window.node("/weights");
        expect(fatal(window.headless.runtime().valid(brush)));
        auto* painter = window.headless.runtime().component<omui::PointBrush>(brush);
        expect(fatal(painter != nullptr && painter->points().size() == 4u)) << window.get("/weights", "points");
        expect(painter->points()[1].value == 0 && painter->points()[0].value == 0.5) << "the hand's far end has nothing of the upper arm, its near end a half";
        // Along the hand's upper edge, 4 above it (y down in the picture).
        const omui::Rect box = window.headless.runtime().drawn_bounds(brush);
        const auto pointer = [&](double x, double y, omui::PointerKind kind) {
            const omui::Point at = painter->drawn({x, y});
            return omui::PointerEvent{.kind = kind, .position = {box.x + at.x, box.y + at.y}, .button = omui::MouseButton::left, .buttons = kind == omui::PointerKind::up ? 0u : 1u};
        };
        window.headless.step({pointer(40, -10, omui::PointerKind::down)});
        for (int step = 1; step <= 9; ++step) window.headless.step({pointer(40 + 4.0 * step, -10, omui::PointerKind::move)});
        const auto out = std::filesystem::temp_directory_path() / "mstudio-skeleton-designer";
        expect(window.headless.save_png(out / "stroke.png").has_value());
        window.headless.step({pointer(76, -10, omui::PointerKind::up)});
        window.headless.settle();
        const std::string now = read(project.document);
        expect(now.contains(R"({ "bone": "upper", "at": [76, 6], "weight": 0.3 })")) << "half of 1 − 4/10, at the brush's own strength" << now;
        painter = window.headless.runtime().component<omui::PointBrush>(window.node("/weights"));
        expect(fatal(painter != nullptr));
        expect(std::abs(painter->points()[1].value - 0.3) < 1e-6) << "shown";
        expect(window.studio->ask(R"({"op":"undo"})").done && read(project.document) == before) << "one change, taken back to the byte";
    };

    "the spare bone made to reach, its elbowless constraint's mix written; keyed at the area's moment and unkeyed"_test = [] {
        const Project project("reach");
        Window window(project);
        expect(fatal(window.click("spare/bone.name")));
        expect(fatal(window.click("chosen/spare/reach")));
        expect(read(project.document).contains(R"("name": "spare-reach")") && read(project.document).contains(R"("name": "spare-target")")) << read(project.document);
        expect(window.get("arm_ik_spare-reach/constraint.name", "text").contains("spare reaches spare-target · mix 1")) << window.get("arm_ik_spare-reach/constraint.name", "text");
        const std::string before = read(project.document);
        expect(fatal(window.click("chosen/spare/on")));
        expect(read(project.document).contains(R"("bone": "spare", "channel": "rotate")") && read(project.document).contains(R"({ "time": 0, "value": 15 })")) << read(project.document);
        expect(fatal(window.click("chosen/spare/unkey")));
        expect(read(project.document) == before) << read(project.document);
    };

    "mstudio plugin check passes on the designer as it is in the repository"_test = [] {
        std::ostringstream out, err;
        const int code = mstudio::cli::run(std::vector<std::string>{"mstudio", "plugin", "check", mcpplibs::os::fs::utf8(plugin_source)}, out, err);
        expect(eq(code, 0) && out.str().contains(R"("failed":0)")) << out.str() << err.str();
    };
}};
