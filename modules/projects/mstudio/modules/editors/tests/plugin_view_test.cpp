// A script plugin's editor in the window (the plan's P2, the design's §20 item 6): an area whose editor type a plugin
// contributes draws the plugin's view document; an agent edits the view's source through the design service (the
// subject `plugin`'s `props`, then the write it names) and the window shows it at the next settle; the change is the
// agent's on record and its `undo` puts the file's bytes back, the window following; the view's button sends the
// plugin's own operation as the person's request.
import std;
import mstudio.editors;
import omui.host.headless;
import meng.agent;
import mlibs.json;
import mcpplibs.os;
import openas;
import mcpplibs.mtest;

using namespace mcpplibs::mtest;
namespace agent = meng::agent;
namespace editors = mstudio::editors;

namespace {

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

mstudio::Layout one_area(std::string editor) {
    mstudio::Layout layout;
    layout.home = editor;
    mstudio::LayoutNode root;
    root.kind = mstudio::LayoutNode::Kind::area;
    root.area = {.id = editor, .editor = editor, .of = {}, .state = {}};
    layout.windows.push_back({.id = "main", .title = "Meng Studio", .root = std::move(root)});
    return layout;
}

struct Window {
    mstudio::PluginHost host;
    std::unique_ptr<mstudio::Workbench> workbench;
    std::unique_ptr<mstudio::PluginDesign> design;
    std::unique_ptr<editors::Studio> studio;
    omui::Headless headless{[] {
        omui::HeadlessOptions options;
        options.size = {640, 400};
        return options;
    }()};
    explicit Window(const std::filesystem::path& directory) {
        const auto name = host.discover_plugin(directory);
        expect(fatal(name.has_value()));
        (void)host.enable(*name);
        expect(fatal(host.activate(*name).has_value()));
        workbench = std::make_unique<mstudio::Workbench>(one_area(*name), host);
        editors::add_editors(*workbench);
        design = std::make_unique<mstudio::PluginDesign>(host, *name);
        studio = std::make_unique<editors::Studio>(*workbench, std::vector<agent::Subject*>{design.get()});
        editors::attach(*studio, headless.runtime());
        headless.mount("main", editors::window(*studio));
        headless.settle();
    }
    ~Window() { editors::detach(*studio, headless.runtime()); }
    omui::NodeId node(std::string_view id) {
        omui::Runtime& runtime = headless.runtime();
        std::vector<omui::NodeId> stack{runtime.root()};
        while (!stack.empty()) {
            const omui::NodeId at = stack.back();
            stack.pop_back();
            if (runtime.path(at).ends_with(std::format("/{}", id))) return at;
            std::ranges::copy(runtime.children(at), std::back_inserter(stack));
        }
        return {};
    }
    std::string text(std::string_view id) {
        const omui::NodeId found = node(id);
        if (!headless.runtime().valid(found)) return "(none)";
        const omui::Value value = headless.runtime().get(found, "text");
        return value.type() == omui::Value::Type::text ? std::string(value.as_string()) : std::string("(not text)");
    }
    bool press(std::string_view id) {
        const omui::NodeId found = node(id);
        if (!headless.runtime().valid(found)) return false;
        const omui::Rect box = headless.runtime().drawn_bounds(found);
        if (box.width <= 0 || box.height <= 0) return false;
        // What is seen at its middle: the node (or what it holds), not another over it.
        const omui::Point at{box.x + box.width / 2, box.y + box.height / 2};
        omui::NodeId hit = headless.runtime().hit_test(at);
        while (headless.runtime().valid(hit) && hit != found) hit = headless.runtime().parent(hit);
        if (hit != found) return false;
        headless.click(at);
        headless.settle();
        return true;
    }
};

}  // namespace

static UTest cases{"mstudio.editors.plugin", [] {
    "a plugin's view drawn; an agent's edit of its source shown at the next settle, on record, and taken back to the byte"_test = [] {
        const auto root = temp_dir() / "plugin-view";
        std::error_code error;
        std::filesystem::remove_all(root, error);
        const auto written = mstudio::write_plugin(root / "notes", {.name = "notes", .role = mstudio::Role::view, .tier = mstudio::Tier::script, .author = {}});
        expect(fatal(written.has_value())) << (written ? "" : written.error());
        Window window(root / "notes");
        expect(window.text("notes.title") == "notes notes") << window.text("notes.title") << " — " << window.text("area.notes.missing");

        // An agent edits the view's source as the design service gives it: `props`, then the write it names.
        agent::SubjectSession helper({window.design.get()}, {.actor = {openas::Kind::agent, "helper", {}}});
        const Reply props = ask(helper, R"({"op":"props","subject":"plugin","at":"ui/notes.view.xdef.ts"})");
        auto parsed = mlibs::json::Document::parse(props.data, "props");
        expect(fatal(props.done && parsed.has_value())) << props.text;
        const auto file = root / "notes" / "ui" / "notes.view.xdef.ts";
        const std::string before = mcpplibs::os::fs::read(file).value_or("");
        std::string after = before;
        after.replace(after.find(R"(text: "notes notes")"), 19, R"(text: "Notes, by the helper")");
        std::string request = parsed->root()["properties"][0]["write"].dump();
        request.replace(request.find(R"({"$value":{}})"), 13, agent::json_text(after));
        const Reply edited = ask(helper, request);
        expect(fatal(edited.done)) << edited.text;
        window.headless.settle();
        expect(window.text("notes.title") == "Notes, by the helper") << "shown at the next settle: " << window.text("notes.title");
        // On record: the agent's change of the file, which its undo takes back to the byte.
        const Reply changes = ask(helper, R"({"op":"changes","subject":"plugin","since":0})");
        expect(changes.data.contains(R"("address":"ui/notes.view.xdef.ts")") && changes.data.contains("agent:helper")) << changes.data;
        expect(ask(helper, R"({"op":"undo"})").done);
        expect(mcpplibs::os::fs::read(file).value_or("") == before) << "the bytes back";
        window.headless.settle();
        expect(window.text("notes.title") == "notes notes") << window.text("notes.title");
    };

    "the commits: the plugin's branches and log; a commit pressed shows its lines; its state seen, a branch made there, what runs committed; a branch merged, what both changed settled by a press"_test = [] {
        const auto root = temp_dir() / "plugin-commits";
        std::error_code error;
        std::filesystem::remove_all(root, error);
        expect(fatal(mstudio::write_plugin(root / "notes", {.name = "notes", .role = mstudio::Role::view, .tier = mstudio::Tier::script, .author = {}}).has_value()));
        Window window(root / "notes");
        const auto file = root / "notes" / "ui" / "notes.view.xdef.ts";
        const std::string first_text = mcpplibs::os::fs::read(file).value_or("");
        // An agent commits the plugin as written, then a retitled view.
        agent::SubjectSession helper({window.design.get()}, {.actor = {openas::Kind::agent, "helper", {}}});
        expect(fatal(ask(helper, R"({"op":"plugin.history.commit","message":"as written"})").done));
        std::string retitled = first_text;
        retitled.replace(retitled.find(R"(text: "notes notes")"), 19, R"(text: "Notes, retitled")");
        expect(fatal(ask(helper, std::format(R"({{"op":"plugin.edit","path":"ui/notes.view.xdef.ts","text":{}}})", agent::json_text(retitled))).done));
        expect(fatal(ask(helper, R"({"op":"plugin.history.commit","message":"retitled"})").done));
        const Reply listed = ask(helper, R"({"op":"plugin.history"})");
        auto log = mlibs::json::Document::parse(listed.data, "history");
        expect(fatal(log.has_value() && log->root()["log"].size() == 2)) << listed.data;
        const std::string latest = log->root()["log"][0]["id"].text().value_or("").substr(0, 8), oldest = log->root()["log"][1]["id"].text().value_or("").substr(0, 8);

        expect(fatal(window.studio->ask(R"({"op":"workbench.area.open","editor":"commits","of":"plugin","side":"right","id":"log"})").done));
        window.headless.settle();
        expect(window.text("commits.log.branch.main") == "● main") << window.text("commits.log.branch.main");
        expect(window.text(std::format("commits.log.commit.{}", latest)).contains("retitled · agent:helper")) << window.text(std::format("commits.log.commit.{}", latest));
        expect(window.node("commits.log.diff") == omui::NodeId{}) << "no commit shown yet";
        // Pressed: the area's state names it, and its lines against its parent show.
        expect(fatal(window.press(std::format("commits.log.commit.{}", latest))));
        bool shown_in_state = false;
        for (const mstudio::Area* each : mstudio::areas_of(window.workbench->layout()))
            if (each->id == "log") shown_in_state = each->state.contains(latest);
        expect(shown_in_state) << "the commit shown is the area's state";
        const omui::NodeId block = window.node("commits.log.diff.0");
        expect(fatal(window.headless.runtime().valid(block)));
        std::string lines;
        for (const omui::NodeId line : window.headless.runtime().children(block)) {
            const omui::Value value = window.headless.runtime().get(line, "text");
            if (value.type() == omui::Value::Type::text) lines += std::string(value.as_string()) + "\n";
        }
        expect(lines.contains("ui/notes.view.xdef.ts, from line") && lines.contains("− ") && lines.contains("notes notes") && lines.contains("+ ") && lines.contains("Notes, retitled"))
            << lines;
        // The oldest seen: the file as it was; a branch made there by name.
        expect(fatal(window.press(std::format("commits.log.commit.{}", oldest))));
        expect(window.text("commits.log.diff.first").contains("The first commit")) << window.text("commits.log.diff.first");
        expect(fatal(window.press("commits.log.see")));
        expect(mcpplibs::os::fs::read(file).value_or("") == first_text) << "its state seen: the file as committed first";
        expect(window.headless.runtime().perform(window.node("commits.log.name"), "set_value", omui::Value{}.set("value", std::string("variant"))));
        window.headless.settle();
        expect(fatal(window.press("commits.log.fork")));
        expect(window.text("commits.log.branch.variant") == "variant") << "the branch made there, listed";
        // Back on main's last, a change made: committed here with its words, by the person.
        expect(fatal(window.press("commits.log.branch.main")));
        expect(ask(helper, R"({"op":"plugin.history.switch","to":"main"})").done);
        expect(ask(helper, std::format(R"({{"op":"plugin.edit","path":"ui/notes.view.xdef.ts","text":{}}})", agent::json_text(retitled + "\n"))).done);
        window.studio->refresh();  // as the window reads the domains a few times a second
        window.headless.settle();
        expect(window.text("commits.log.uncommitted.text") == "What runs is not committed.") << window.text("commits.log.uncommitted.text");
        expect(window.headless.runtime().perform(window.node("commits.log.message"), "set_value", omui::Value{}.set("value", std::string("a line at the end"))));
        window.headless.settle();
        expect(fatal(window.press("commits.log.save")));
        const Reply after = ask(helper, R"({"op":"plugin.history"})");
        expect(after.data.contains(R"("message":"a line at the end","actor":"person:you")")) << after.data;
        expect(window.node("commits.log.uncommitted") == omui::NodeId{}) << "nothing left to commit";

        // The other branch retitles the same line its own way, and changes the plugin's cases: merged from here, the line
        // both changed is said with a way to settle it; ours kept, the rest is taken.
        expect(ask(helper, R"({"op":"plugin.history.switch","to":"variant"})").done);
        std::string theirs = first_text;
        theirs.replace(theirs.find(R"(text: "notes notes")"), 19, R"(text: "Notes, another way")");
        const auto cases = root / "notes" / "notes.cases.xdef.ts";
        const std::string more = mcpplibs::os::fs::read(cases).value_or("") + "// tried\n";
        expect(ask(helper, std::format(R"({{"op":"plugin.edit","files":{{"ui/notes.view.xdef.ts":{},"notes.cases.xdef.ts":{}}}}})", agent::json_text(theirs), agent::json_text(more))).done);
        expect(ask(helper, R"({"op":"plugin.history.commit","message":"another way"})").done);
        expect(ask(helper, R"({"op":"plugin.history.switch","to":"main"})").done);
        window.studio->refresh();
        window.headless.settle();
        expect(fatal(window.press("commits.log.branch.variant")));
        expect(window.text("commits.log.merge") == "Merge variant into main") << window.text("commits.log.merge");
        expect(fatal(window.press("commits.log.merge")));
        expect(window.text("commits.log.refused").contains("ui/notes.view.xdef.ts")) << window.text("commits.log.refused");
        expect(!mcpplibs::os::fs::read(cases).value_or("").contains("// tried")) << "nothing merged yet";
        expect(fatal(window.press("commits.log.way.0"))) << window.text("commits.log.way.0");
        expect(window.node("commits.log.refused") == omui::NodeId{} && window.node("commits.log.ways") == omui::NodeId{});
        expect(mcpplibs::os::fs::read(cases).value_or("").contains("// tried") && mcpplibs::os::fs::read(file).value_or("").contains("Notes, retitled"));
    };

    "rows whose key a list cannot take (an address with `/`) are refused where they would show, with what to do — never an empty list in silence"_test = [] {
        const auto root = temp_dir() / "plugin-view-keys";
        std::error_code error;
        std::filesystem::remove_all(root, error);
        expect(fatal(mstudio::write_plugin(root / "lister", {.name = "lister", .role = mstudio::Role::view, .tier = mstudio::Tier::script, .author = {}}).has_value()));
        // The template's view, with a list of the notes: a model `list` filled from `lister.list`, a text a row.
        const auto edit = [&](const std::filesystem::path& file, std::string_view find, std::string_view put) {
            std::string text = mcpplibs::os::fs::read(root / "lister" / file).value_or("");
            const auto at = text.find(find);
            expect(fatal(at != std::string::npos)) << std::string(find);
            text.replace(at, find.size(), put);
            expect(mcpplibs::os::fs::write_atomic(root / "lister" / file, text).has_value());
        };
        edit("ui/lister.view.xdef.ts", R"(signals: { shown: { type: "int", value: 0 } },)", R"(signals: { shown: { type: "int", value: 0 } }, models: { list: "note" },)");
        edit("ui/lister.view.xdef.ts", R"(        {
          type: "row",)", R"(        { type: "column", id: "lister.rows", children: [{ for: "note", in: "list", body: [{ type: "text", props: { text: { expr: "note.text" } } }] }] },
        {
          type: "row",)");
        edit("main.ts", "({ notes: Object.keys", "({ rows: Object.keys");
        Window window(root / "lister");
        expect(window.studio->ask(R"({"op":"lister.set","key":"first","text":"One"})").done);
        window.headless.settle();
        expect(window.text("lister.rows/first") == "One") << window.text("lister.rows/first") << " / " << window.text("area.lister.refused");
        expect(window.studio->ask(R"({"op":"lister.set","key":"a/b","text":"Two"})").done);
        window.headless.settle();
        const std::string said = window.text("area.lister.refused");
        expect(said.contains("`a/b` is not a key") && said.contains("lister.list") && said.contains("last step")) << said;
    };

    "the view's button sends the plugin's operation as the person's request"_test = [] {
        const auto root = temp_dir() / "plugin-view-button";
        std::error_code error;
        std::filesystem::remove_all(root, error);
        expect(fatal(mstudio::write_plugin(root / "keeper", {.name = "keeper", .role = mstudio::Role::view, .tier = mstudio::Tier::script, .author = {}}).has_value()));
        Window window(root / "keeper");
        expect(fatal(window.press("keeper.add")));
        const auto listed = window.studio->ask(R"({"op":"keeper.list"})");
        expect(listed.done && listed.data.contains(R"({"key":"from-view","text":"Added"})")) << listed.data << listed.text;
        const Reply facts = ask(window.studio->session(), R"({"op":"log","subject":"keeper"})");
        expect(facts.data.contains(R"("operation":"keeper.set")") && facts.data.contains(R"("by":{"kind":"person","name":"you"})")) << facts.data;
    };

    "a second area of a plugin's type draws it too; disabled, the area says how to enable it"_test = [] {
        const auto root = temp_dir() / "plugin-view-missing";
        std::error_code error;
        std::filesystem::remove_all(root, error);
        expect(fatal(mstudio::write_plugin(root / "absent", {.name = "absent", .role = mstudio::Role::view, .tier = mstudio::Tier::script, .author = {}}).has_value()));
        Window window(root / "absent");
        expect(window.studio->ask(R"({"op":"workbench.area.open","editor":"absent","id":"again"})").done);
        window.headless.settle();
        expect(window.text("plugin.again/absent/absent.title") == "absent notes") << "a second area of the same plugin draws it too";
        expect(window.studio->ask(R"({"op":"workbench.plugin.disable","name":"absent"})").done);
        window.headless.settle();
        expect(window.text("area.again.missing").contains("enable it")) << window.text("area.again.missing");
    };
}};
