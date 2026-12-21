// The vector tools' acceptance (the plan's ED9) over modules/plugins/vector: the tools' view in the editors over hanim's
// documents and the vector service, headless — the opened square's outline and anchors drawn; an anchor's corner made
// smooth and a segment split by their buttons, each the document's own edit, the person's undo giving the file its bytes
// back; the disc united into the square by the plugin's request and taken back whole; and `mstudio plugin check` passes.
import std;
import mcpplibs.mtest;
import mcpplibs.os;
import meng.agent;
import mlibs.json;
import openas;
import omui.host.headless;
import mstudio.editors;
import mstudio.cli;
import mstudio.vector;
import hanim.studio;

using namespace mcpplibs::mtest;
namespace agent = meng::agent;
namespace editors = mstudio::editors;

namespace {

std::filesystem::path plugin_source_of() {
    const std::filesystem::path repository = std::filesystem::path(__FILE__).parent_path().parent_path().parent_path().parent_path().parent_path();
    for (const std::filesystem::path& package : {repository, repository / "modules"})
        if (std::filesystem::exists(package / "modules" / "plugins" / "vector" / "vector.tools.plugin.xdef.ts")) return package / "modules" / "plugins" / "vector";
    return repository / "modules" / "plugins" / "vector";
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
        root = std::filesystem::temp_directory_path() / "mstudio-vector-tools" / std::string(name);
        std::error_code error;
        std::filesystem::remove_all(root, error);
        plugin = root / "plugins" / "vector";
        std::filesystem::create_directories(plugin, error);
        for (const auto& entry : std::filesystem::directory_iterator(plugin_source, error))
            if (!mcpplibs::os::fs::utf8(entry.path().filename()).starts_with('.'))
                std::filesystem::copy(entry.path(), plugin / entry.path().filename(), std::filesystem::copy_options::recursive, error);
        document = root / "shapes.animation.xdef.json";
        std::filesystem::copy_file(plugin_source / "fixtures" / "shapes.animation.xdef.json", document, error);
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

// The workbench's window over the project: hanim's documents and the vector service, the tools in an area showing the
// square.
struct Window {
    std::vector<agent::Subject*> held;
    mstudio::PluginHost host{{.workbench_major = mstudio::workbench_major,
                              .request = [this](const mstudio::Manifest& plugin, std::string_view request) { return answered(plugin, request); },
                              .limits = {},
                              .told = {},
                              .author_cap = {}}};
    hanim::studio::Documents documents;
    mstudio::vector::Paths paths;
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
        host.add_builtin(manifest_of("mstudio.vector", mstudio::Role::service), [this](const mstudio::Manifest&) {
            auto made = std::make_unique<Lent>();
            made->lent = {&paths};
            return made;
        });
        expect(fatal(host.enable("hanim.documents").has_value() && host.enable("mstudio.vector").has_value()));
        const auto name = host.discover_plugin(project.plugin);
        expect(fatal(name.has_value())) << (name ? "" : mstudio::to_text(name.error()));
        mstudio::Layout layout;
        mstudio::LayoutNode area;
        area.kind = mstudio::LayoutNode::Kind::area;
        area.area = mstudio::Area{.id = "tools", .editor = "vector-tools", .of = "shapes/objects/square", .state = R"({"time":0})"};
        layout.home = "tools";
        layout.windows.push_back({.id = "main", .title = "Meng Studio", .root = std::move(area)});
        workbench = std::make_unique<mstudio::Workbench>(std::move(layout), host);
        editors::add_editors(*workbench);
        (void)host.enable(*name);
        expect(fatal(host.find(*name)->state == mstudio::PluginState::active)) << "an area that opens an object activates it once it is enabled";
        held = {workbench.get()};
        std::ranges::copy(host.subjects(), std::back_inserter(held));
        studio = std::make_unique<editors::Studio>(*workbench, std::vector<agent::Subject*>{&documents, &paths});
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
    // The square's path data in the document now.
    std::string square(const Project& project) {
        auto parsed = mlibs::json::Document::parse(read(project.document), "document");
        return parsed ? parsed->root()["objects"][0]["shape"]["path"].text().value_or("") : std::string();
    }
};

}  // namespace

static UTest cases{"mstudio.vector_tools", [] {
    "the opened square: its outline drawn in the box of its anchors, an anchor a row"_test = [] {
        const Project project("draw");
        Window window(project);
        expect(window.get("path/header/title", "text") == "shapes/objects/square: 4 anchors, 4 segments") << window.get("path/header/title", "text") << " — "
                                                                                                         << window.get("area.tools.missing", "text");
        expect(window.get("outline", "d") == "M-30 -30 L30 -30 L30 30 L-30 30 Z") << window.get("outline", "d");
        expect(window.get("outline", "view_box") == "-36 -36 72 72") << window.get("outline", "view_box");
        expect(window.get("anchor.0/place", "text") == "0 · (-30, -30) · corner") << window.get("anchor.0/place", "text");
        expect(window.get("anchor.3/kind", "text") == "Smooth") << "a corner offers to be smooth";
    };

    "buttons edit the square in its document: a corner made smooth, a segment split; the person's undo gives the bytes back"_test = [] {
        const Project project("edit");
        Window window(project);
        const std::string before = read(project.document);
        expect(fatal(window.click("anchor.1/kind")));
        expect(window.square(project).contains("C")) << "smooth at (30, -30): curves meet there: " << window.square(project);
        expect(window.get("anchor.1/kind", "text") == "Corner") << "now it offers to be a corner";
        expect(window.studio->ask(R"({"op":"undo"})").done);
        window.headless.settle();
        expect(read(project.document) == before) << "taken back to the byte";
        expect(fatal(window.click("anchor.0/split")));
        expect(window.square(project) == "M-30 -30 L0 -30 L30 -30 L30 30 L-30 30 Z") << window.square(project);
        expect(window.get("path/header/title", "text").contains("5 anchors")) << window.get("path/header/title", "text");
        expect(window.studio->ask(R"({"op":"undo"})").done);
        expect(read(project.document) == before);
    };

    "the disc united into the square: one shape with the disc's curves, the disc taken out; undo puts both back"_test = [] {
        const Project project("unite");
        Window window(project);
        const std::string before = read(project.document);
        const auto united = window.studio->ask(R"({"op":"vector.tools.combine","subject":"document","node":"shapes/objects/square","with":"shapes/objects/disc","how":"unite"})");
        expect(fatal(united.done)) << united.text;
        auto parsed = mlibs::json::Document::parse(read(project.document), "document");
        expect(fatal(parsed.has_value()));
        expect(parsed->root()["objects"].size() == 2u) << "the disc taken out";
        const std::string square = window.square(project);
        expect(square.contains("C") && square.contains("L-30 30")) << "the square's corners and the disc's arcs: " << square;
        expect(window.studio->ask(R"({"op":"undo"})").done);
        expect(read(project.document) == before) << "both back, to the byte: " << read(project.document);
    };

    "mstudio plugin check passes on the tools as they are in the repository"_test = [] {
        std::ostringstream out, err;
        const int code = mstudio::cli::run(std::vector<std::string>{"mstudio", "plugin", "check", mcpplibs::os::fs::utf8(plugin_source)}, out, err);
        expect(eq(code, 0) && out.str().contains(R"("failed":0)")) << out.str() << err.str();
    };
}};
