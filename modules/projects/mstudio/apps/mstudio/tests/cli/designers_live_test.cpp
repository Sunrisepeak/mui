// Every designer edited while it is open (the plan 2026-12-21's acceptance 15): the workbench on a project with its
// designers, one after another shown in an area; an agent, through the designer's own design (`plugin.edit`), puts a line
// into its view, and the window's next frame has it — the area and the plugin's state as they were; taken back by its
// `undo`, the frame after has it no more. An edit that does not read leaves the view as it was.
import std;
import mcpplibs.mtest;
import mcpplibs.os;
import openas;
import meng.agent;
import mlibs.json;
import omui.host.headless;
import mstudio.project;
import mstudio.project.worlds;
import mstudio.project.behaviors;
import mstudio.project.assets;
import mstudio.project.vector;
import mstudio.project.parts;

using namespace mcpplibs::mtest;
namespace agent = meng::agent;
namespace editors = mstudio::editors;
namespace fs = std::filesystem;

namespace {

const fs::path designers = fs::path(__FILE__).parent_path().parent_path().parent_path().parent_path().parent_path() / "modules" / "plugins";

constexpr std::string_view bounce = R"json({
  "version": 1,
  "size": [240, 160],
  "objects": [{ "id": "ball", "shape": { "circle": 20 }, "fill": "#ff6600", "at": [40, 80] }],
  "program": { "do": "move_to", "object": "ball", "to": [200, 80], "duration": 1 }
})json";

// Whether a node of this id is in the window (a path's last segment).
bool shows(const omui::Headless& window, std::string_view id) { return static_cast<bool>(window.find(id)); }

struct Reply {
    bool done = false;
    std::string data, text;
};
Reply ask(agent::Session& session, std::string_view line) {
    Reply out;
    session.request(line, [&](std::string_view record) {
        const auto parsed = mlibs::json::Document::parse(record, "record");
        if (!parsed) return;
        const auto root = parsed->root();
        const auto kind = root["kind"].text().value_or("");
        if (kind == "data" && out.data.empty()) out.data = root["data"].dump();
        if (kind == "error") out.text = root["text"].text().value_or("");
        if (kind == "result") out.done = root["exitCode"].integer() == 0;
    });
    return out;
}

}  // namespace

static UTest cases{"mstudio.designers", [] {
    "an agent changes each designer's view while it is open: the next frame shows it, and its undo the frame after"_test = [] {
        const fs::path root = temp_dir() / "designers-live";
        std::error_code error;
        fs::remove_all(mcpplibs::os::fs::extended(root), error);
        fs::create_directories(mcpplibs::os::fs::extended(root / "project"));
        fs::copy(mcpplibs::os::fs::extended(designers), mcpplibs::os::fs::extended(root / "plugins"), fs::copy_options::recursive);
        expect(fatal(mcpplibs::os::fs::write_atomic(root / "project" / "bounce.animation.xdef.json", bounce).has_value()));
        // In panes, so that one area shows each designer in turn.
        expect(fatal(mcpplibs::os::fs::write_atomic(root / "project" / "studio.workbench.xdef.json", mstudio::write_layout(editors::first_layout({.document = "bounce", .subject = "document"}))).has_value()));
        std::string told;
        auto opened = mstudio::Project::open({.directory = root / "project",
                                              .domains = {mstudio::animation(), mstudio::behaviors(), mstudio::worlds(), mstudio::material_lab(), mstudio::project_assets(), mstudio::vector_operations(), mstudio::parts()},
                                              .plugins = {root / "plugins"},
                                              .told = [&told](std::string_view what) { told += std::format("{}\n", what); }});
        expect(fatal(opened.has_value())) << (opened ? "" : opened.error());
        mstudio::Project& project = **opened;
        omui::HeadlessOptions options;
        options.size = {1200, 800};
        omui::Headless headless(options);
        project.attach(headless.runtime());
        headless.mount("main", editors::window(project.studio()));
        headless.settle();

        std::vector<std::pair<std::string, mstudio::EditorContribution>> held;
        for (const mstudio::PluginEntry* entry : project.plugins().plugins())
            if (!entry->builtin)
                for (const auto& editor : entry->manifest.editors) held.emplace_back(entry->manifest.name, editor);
        expect(held.size() >= 7u) << held.size() << " designers\n" << told;
        for (const auto& [name, editor] : held) {
            const auto shown = project.studio().ask(std::format(R"({{"op":"workbench.area.switch","area":"preview","editor":"{}"}})", editor.id));
            expect(fatal(shown.done)) << name << ": " << shown.text;
            expect(project.plugins().activate(name).has_value()) << name;
            headless.settle();
            mstudio::PluginDesign design(project.plugins(), name);
            agent::SubjectSession helper({&design}, {.actor = {openas::Kind::agent, "helper", {}}});
            const fs::path file = project.plugins().find(name)->directory / mcpplibs::os::fs::from_utf8(editor.view);
            const std::string view = mcpplibs::os::fs::read(file).value_or("");
            const auto children = view.find("children: [", view.find("root:"));
            expect(fatal(children != std::string::npos)) << name;
            const auto with = [&](std::string_view line) { return view.substr(0, children + 11) + std::string(line) + view.substr(children + 11); };
            const auto edit = [&](const std::string& text) {
                return ask(helper, std::format(R"({{"op":"plugin.edit","path":{},"text":{}}})", agent::json_text(editor.view), agent::json_text(text)));
            };
            expect(!shows(headless, "seen-by-an-agent"));
            const Reply done = edit(with(R"({ type: "text", id: "seen-by-an-agent", props: { text: "Seen by an agent" } }, )"));
            expect(done.done) << name << ": " << done.text;
            (void)headless.advance(omui::seconds(1.0 / 60));
            expect(shows(headless, "seen-by-an-agent")) << name << ": not in the next frame";
            // One that is no view: the view stays as it is.
            (void)edit(with("{ type: 7 }, "));
            (void)headless.advance(omui::seconds(1.0 / 60));
            expect(shows(headless, "seen-by-an-agent")) << name << ": a view that does not read took the place of one that does";
            for (int turn = 0; turn < 2 && ask(helper, R"({"op":"undo"})").done; ++turn) {}
            (void)headless.advance(omui::seconds(1.0 / 60));
            expect(!shows(headless, "seen-by-an-agent")) << name << ": taken back";
            expect(mcpplibs::os::fs::read(file).value_or("") == view) << name << ": to the byte";
        }
        project.detach(headless.runtime());
    };
}};
