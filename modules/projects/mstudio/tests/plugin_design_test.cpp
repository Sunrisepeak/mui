// A plugin as a designed subject (the plan's P2): its files are the sources of the subject `plugin`; an agent edits
// a view through the design service (`props`, then the write it names), the plugin reloaded with its state kept, the
// session's `undo` putting the file's bytes back; an edit that does not load refused with the files as they were;
// commits, branches and a switch in its history; the agent who edits it its author, whatever the manifest's file
// says — its writes refused beyond that agent's level (§13.8) — and an agent's plugin enabled only by a person who is
// shown its effects; the state's hash read again only after a change.
import std;
import mstudio;
import meng.agent;
import meng.agent.control;
import openas;
import mlibs.json;
import mcpplibs.mtest;
import mcpplibs.os;

using namespace mcpplibs::mtest;
namespace agent = meng::agent;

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

std::filesystem::path made(std::string_view test, std::string name, std::string author = {}) {
    const auto root = temp_dir() / std::string(test);
    std::error_code error;
    std::filesystem::remove_all(root, error);
    const auto written = mstudio::write_plugin(root / name, {.name = name, .role = mstudio::Role::view, .tier = mstudio::Tier::script, .author = std::move(author)});
    expect(written.has_value()) << (written ? "" : written.error());
    return root / name;
}

// A plugin held beside a workbench, its files a design.
struct Held {
    mstudio::PluginHost host;
    std::unique_ptr<mstudio::Workbench> workbench;
    std::unique_ptr<mstudio::PluginDesign> design;
    std::shared_ptr<meng::agent::control::Levels> levels = std::make_shared<meng::agent::control::Levels>();
    explicit Held(const std::filesystem::path& directory) {
        workbench = std::make_unique<mstudio::Workbench>(mstudio::Layout{}, host);
        workbench->govern({.levels = levels});
        const auto name = host.discover_plugin(directory);
        expect(name.has_value());
        (void)host.enable(*name);
        expect(host.activate(*name).has_value());
        design = std::make_unique<mstudio::PluginDesign>(host, *name);
    }
    std::vector<agent::Subject*> subjects() {
        std::vector<agent::Subject*> out{workbench.get(), design.get()};
        std::ranges::copy(host.subjects(), std::back_inserter(out));
        return out;
    }
};

std::string read(const std::filesystem::path& file) { return mcpplibs::os::fs::read(file).value_or(""); }

}  // namespace

static UTest cases{"mstudio.plugin_design", [] {
    "a folder counts what is directly in it, whatever lies deeper"_test = [] {
        const auto directory = made("plugin-folders", "folders");
        for (const std::string_view name : {"one", "two", "three"}) {
            std::filesystem::create_directories(directory / "ui" / "fixtures");
            expect(mcpplibs::os::fs::write_atomic(directory / "ui" / "fixtures" / std::format("{}.txt", name), "x").has_value());
        }
        Held held{directory};
        for (const std::string folder : {"ui", "ui/fixtures"}) {
            const auto inside = held.design->children(folder), beside = held.design->children(folder == "ui" ? "" : "ui");
            expect(fatal(inside.has_value() && beside.has_value()));
            const auto told = std::ranges::find(*beside, folder, &agent::DesignNode::address);
            expect(fatal(told != beside->end())) << folder;
            expect(eq(told->children, inside->size())) << folder;
        }
    };

    "an agent edits a view through the design service; the plugin reloaded, its state kept; undo puts the bytes back"_test = [] {
        const auto directory = made("design-edit", "notes");
        Held held(directory);
        auto changes = std::make_shared<agent::Changes>();
        agent::SubjectSession helper(held.subjects(), {.actor = {openas::Kind::agent, "helper", {}}, .changes = changes});
        expect(ask(helper, R"({"op":"notes.set","key":"kept","text":"across"})").done);
        // The tree: its files, `ui` a folder; a view's text and the request that writes it.
        const Reply tree = ask(helper, R"({"op":"tree","subject":"plugin","depth":2})");
        expect(tree.done && tree.data.contains(R"("address":"ui")") && tree.data.contains(R"("address":"ui/notes.view.xdef.ts")") && tree.data.contains(R"("kind":"view")"))
            << tree.data;
        const Reply props = ask(helper, R"({"op":"props","subject":"plugin","at":"ui/notes.view.xdef.ts"})");
        auto parsed = mlibs::json::Document::parse(props.data, "props");
        expect(fatal(props.done && parsed.has_value())) << props.text;
        const std::string write = parsed->root()["properties"][0]["write"].dump();
        const std::string before = read(directory / "ui" / "notes.view.xdef.ts");
        std::string after = before;
        after.replace(after.find("notes notes"), 11, "notes, edited");
        std::string request = write;
        request.replace(request.find(R"({"$value":{}})"), 13, agent::json_text(after));
        const Reply edited = ask(helper, request);
        expect(edited.done && edited.data.contains(R"("author":"agent:helper")")) << edited.text;
        expect(read(directory / "ui" / "notes.view.xdef.ts") == after) << "the file is the text written";
        expect(held.host.find("notes")->state == mstudio::PluginState::active);
        expect(ask(helper, R"({"op":"notes.list"})").data.contains(R"({"key":"kept","text":"across"})")) << "reloaded, its state kept";
        const Reply undone = ask(helper, R"({"op":"undo"})");
        expect(undone.done) << undone.text;
        expect(read(directory / "ui" / "notes.view.xdef.ts") == before) << "the bytes back";
        // One stretch of it, without the rest of the file said again.
        const Reply twice = ask(helper, R"({"op":"plugin.edit","path":"ui/notes.view.xdef.ts","find":"}, style: ","put":"}, tone: "})");
        expect(!twice.done && twice.text.contains("2 times, at lines 15, 16") && read(directory / "ui" / "notes.view.xdef.ts") == before) << twice.text;
        const Reply stretch = ask(helper, R"({"op":"plugin.edit","path":"ui/notes.view.xdef.ts","find":"text: { tr: \"notes.title\" }","put":"text: \"notes, stretched\""})");
        expect(stretch.done && stretch.data.contains(R"("lines":{"ui/notes.view.xdef.ts":[15,15]})")) << stretch.text << stretch.data;
        std::string stretched = before;
        constexpr std::string_view worded = R"(text: { tr: "notes.title" })";
        stretched.replace(stretched.find(worded), worded.size(), "text: \"notes, stretched\"");
        expect(read(directory / "ui" / "notes.view.xdef.ts") == stretched);
        expect(ask(helper, R"({"op":"undo"})").done && read(directory / "ui" / "notes.view.xdef.ts") == before);
    };

    "a file that is no text — a picture — is told by its size, put in and taken out by its bytes, and a change of it taken back to them"_test = [] {
        const auto directory = made("design-bytes", "notes");
        const std::string picture("\x89PNG\r\n\x1a\n\0\0\xff\xfe", 12), other("\0\x01\x02", 3);
        expect(mcpplibs::os::fs::write_atomic(directory / "mark.png", picture).has_value());
        Held held(directory);
        agent::SubjectSession helper(held.subjects(), {.actor = {openas::Kind::agent, "helper", {}}, .changes = std::make_shared<agent::Changes>()});
        const Reply props = ask(helper, R"({"op":"props","subject":"plugin","at":"mark.png"})");
        expect(props.done && props.data.contains(R"("name":"bytes")") && props.data.contains(R"("value":12)") && !props.data.contains("plugin.edit")) << props.data << props.text;
        expect(ask(helper, R"({"op":"plugin.edit","path":"mark.png","text":{"base64":"AAEC"}})").done && read(directory / "mark.png") == other);
        expect(ask(helper, R"({"op":"undo"})").done && read(directory / "mark.png") == picture) << "the very bytes";
        expect(ask(helper, R"({"op":"plugin.edit","path":"mark.png","text":null})").done && !std::filesystem::exists(directory / "mark.png"));
        expect(ask(helper, R"({"op":"undo"})").done && read(directory / "mark.png") == picture);
        expect(ask(helper, R"({"op":"plugin.edit","path":"mark.png","text":{"base64":"?"}})").code == "invalid-argument");
        expect(ask(helper, R"({"op":"plugin.edit","path":"mark.png","text":7})").text.contains("base64")) << "neither text nor bytes";
    };

    "an edit that does not load is refused, its files as they were; the history keeps commits, branches and a switch"_test = [] {
        const auto directory = made("design-history", "notes");
        Held held(directory);
        agent::SubjectSession helper(held.subjects(), {.actor = {openas::Kind::agent, "helper", {}}});
        const std::string code = read(directory / "main.ts");
        const Reply broken = ask(helper, std::format(R"({{"op":"plugin.edit","path":"main.ts","text":{}}})", agent::json_text(code + "\noperation(\"notes.extra\", () => 1);\n")));
        expect(broken.code == "failed" && broken.text.contains("does not load") && broken.text.contains("its catalog does not declare")) << broken.text;
        expect(read(directory / "main.ts") == code && held.host.find("notes")->state == mstudio::PluginState::active) << "nothing changed";
        expect(ask(helper, R"({"op":"plugin.edit","path":"../outside.ts","text":"x"})").code == "invalid-argument");
        const Reply first = ask(helper, R"({"op":"plugin.history.commit","message":"as written"})");
        expect(first.done && first.data.contains(R"("actor":"agent:helper")")) << first.text;
        expect(ask(helper, R"({"op":"plugin.history.branch","name":"helper/try"})").done);
        expect(ask(helper, R"({"op":"plugin.history.switch","to":"helper/try"})").done);
        expect(ask(helper, std::format(R"({{"op":"plugin.edit","path":"notes.cases.xdef.ts","text":{}}})", agent::json_text(read(directory / "notes.cases.xdef.ts") + "// tried\n"))).done);
        expect(ask(helper, R"({"op":"plugin.history.commit","message":"tried"})").done);
        const std::string on_branch = read(directory / "notes.cases.xdef.ts");
        const Reply back = ask(helper, R"({"op":"plugin.history.switch","to":"main"})");
        expect(back.done && !read(directory / "notes.cases.xdef.ts").contains("// tried")) << back.text;
        // A switch's undo: back on the branch, the files as the switch found them, the bytes they had, the plugin loaded with them.
        const Reply undone = ask(helper, R"({"op":"undo"})");
        expect(undone.done && read(directory / "notes.cases.xdef.ts") == on_branch) << undone.text;
        expect(held.host.find("notes")->state == mstudio::PluginState::active) << "reloaded";
        const Reply history = ask(helper, R"({"op":"plugin.history"})");
        expect(history.data.contains(R"("main")") && history.data.contains(R"("head":"helper/try")")) << history.data;
        expect(std::filesystem::exists(directory / ".mstudio" / "history") && !held.host.changed("notes")) << "its history is no code of it";
    };

    "the agent who edits it is its author: its writes refused beyond that agent's level; enabling it is a person's"_test = [] {
        const auto directory = made("design-author", "notes", "person:ana");
        {
            Held held(directory);
            expect(held.host.find("notes")->author() == "person:ana");
            agent::SubjectSession helper(held.subjects(), {.actor = {openas::Kind::agent, "helper", {}}});
            expect(ask(helper, std::format(R"({{"op":"plugin.edit","path":"notes.cases.xdef.ts","text":{}}})", agent::json_text(read(directory / "notes.cases.xdef.ts") + "\n"))).done);
            expect(held.host.find("notes")->author() == "agent:helper") << "not what the file says";
            held.levels->agents["agent:helper"] = meng::agent::control::Level::observe;
            agent::SubjectSession person(held.subjects(), {.actor = {openas::Kind::person, "ana", {}}});
            const Reply refused = ask(person, R"({"op":"notes.set","key":"a","text":"b"})");
            expect(refused.code == "refused" && refused.text.contains("agent:helper")) << refused.text;
            expect(ask(helper, R"({"op":"plugin.history.commit","message":"by the helper"})").done);
        }
        // Another session (no edit yet): its last commit's agent is still its author; enabling it is a person's decision.
        mstudio::PluginHost host;
        mstudio::Workbench workbench(mstudio::Layout{}, host);
        (void)host.discover_plugin(directory);
        mstudio::PluginDesign design(host, "notes");
        expect(host.find("notes")->author() == "agent:helper");
        agent::SubjectSession agent_session({&workbench}, {.actor = {openas::Kind::agent, "other", {}}});
        const Reply by_agent = ask(agent_session, R"({"op":"workbench.plugin.enable","name":"notes"})");
        expect(by_agent.code == "refused" && by_agent.text.contains("person's decision") && by_agent.text.contains("reversible")) << by_agent.text;
        agent::SubjectSession person({&workbench}, {.actor = {openas::Kind::person, "ana", {}}});
        const Reply asked = ask(person, R"({"op":"workbench.plugin.enable","name":"notes"})");
        expect(asked.code == "needs-answer" && asked.text.contains("agent:helper")) << asked.text;
        expect(ask(person, R"({"op":"workbench.plugin.enable","name":"notes","answer":"yes"})").done);
    };

    "a project's own plugins are among its sources: edited with everything else, by their author, to no effect they did not have"_test = [] {
        const auto project = temp_dir() / "plugin-files";
        std::error_code error;
        std::filesystem::remove_all(project, error);
        expect(mstudio::write_plugin(project / "plugins" / "notes", {.name = "notes", .role = mstudio::Role::view, .tier = mstudio::Tier::script}).has_value());
        mstudio::PluginHost host({.project = project});
        expect(fatal(host.discover_plugin(project / "plugins" / "notes").has_value()));
        expect(host.agree("notes").has_value() && host.enable("notes").has_value() && host.activate("notes").has_value());
        mstudio::PluginFiles files(host, project, {".view.xdef.ts"});
        mstudio::ProjectHistory history([&] { return std::vector<agent::Subject*>{&files}; }, project / ".mstudio" / "history");
        history.on_ask([&](const meng::agent::Request& request) { files.by(request.actor, request.joined); });
        agent::SubjectSession helper({&history, &files}, {.actor = {openas::Kind::agent, "helper", {}}, .changes = std::make_shared<agent::Changes>()});

        // What it brings is told whole: its languages among it.
        mstudio::Workbench workbench(mstudio::Layout{}, host);
        agent::SubjectSession looks({&workbench}, {.actor = {openas::Kind::agent, "helper", {}}});
        const Reply told = ask(looks, R"({"op":"workbench.plugin.describe","name":"notes"})");
        expect(told.data.contains(R"("languages":["en","zh-Hans"])") && !told.data.contains("\"bar\"")) << told.data;

        const std::string at = "plugin/plugins/notes/notes.plugin.xdef.ts";
        const auto manifest = project / "plugins" / "notes" / "notes.plugin.xdef.ts";
        const std::string was = read(manifest);
        const auto texts = files.sources()->texts();
        expect(texts.contains("plugins/notes/notes.plugin.xdef.ts") && std::ranges::none_of(texts, [](const auto& one) { return one.first.ends_with(".view.xdef.ts"); }));
        const auto listed = files.children("plugins/notes");
        expect(listed && std::ranges::contains(*listed, "manifest", &agent::DesignNode::kind));

        const auto edit = [&](std::string_view find, std::string_view put) {
            return ask(helper, std::format(R"({{"op":"project.edit","texts":{{"{}":{{"find":{},"put":{}}}}}}})", at, agent::json_text(find), agent::json_text(put)));
        };
        const Reply done = edit("Add a note", "Write one");
        expect(fatal(done.done)) << done.code << " " << done.text;
        expect(read(manifest).contains("Write one") && host.find("notes")->state == mstudio::PluginState::active && host.agreed("notes")) << "loaded again, agreed to still";
        expect(eq(host.find("notes")->author(), std::string("agent:helper")));
        expect(ask(helper, R"({"op":"undo"})").done && read(manifest) == was) << "to the byte";

        const Reply more = edit(R"(effects: ["read", "reversible"])", R"(effects: ["read", "reversible", "external"])");
        expect(!more.done && more.text.contains("external") && more.text.contains("person") && read(manifest) == was) << more.text;
        const Reply broken = edit("effects:", "effects");
        expect(!broken.done && read(manifest) == was && host.find("notes")->state == mstudio::PluginState::active) << broken.text;

        // Changed by one who joined from elsewhere, it stops: it runs again once the person here enables it (their yes was to
        // it as it was made here), and a person who joined is not that person.
        agent::SubjectSession ben({&history, &files}, {.actor = {openas::Kind::person, "ben", {}}, .changes = std::make_shared<agent::Changes>(), .proven = true, .joined = true});
        const Reply theirs = ask(ben, std::format(R"({{"op":"project.edit","texts":{{"{}":{{"find":"Add a note","put":"Put a note"}}}}}})", at));
        expect(fatal(theirs.done)) << theirs.text;
        expect(host.find("notes")->state == mstudio::PluginState::found && !host.agreed("notes"));
        agent::SubjectSession bens({&workbench}, {.actor = {openas::Kind::person, "ben", {}}, .proven = true, .joined = true});
        const Reply enables = ask(bens, R"({"op":"workbench.plugin.enable","name":"notes","answer":"yes"})");
        expect(!enables.done && host.find("notes")->state == mstudio::PluginState::found) << enables.text;
        agent::SubjectSession ana({&workbench}, {.actor = {openas::Kind::person, "ana", {}}});
        expect(ask(ana, R"({"op":"workbench.plugin.enable","name":"notes","answer":"yes"})").done && host.agreed("notes"));

        // A new one is found, not run; a file of none is refused, and so is taking one away whole.
        std::string another = was;
        for (auto place = another.find("\"notes"); place != std::string::npos; place = another.find("\"notes", place + 1)) another.replace(place, 6, "\"lists");
        const Reply made = ask(helper, std::format(R"({{"op":"project.edit","texts":{{"plugin/plugins/lists/lists.plugin.xdef.ts":{}}}}})", agent::json_text(another)));
        expect(made.done && host.find("lists") && host.find("lists")->state == mstudio::PluginState::found) << made.text;
        const Reply nowhere = ask(helper, R"({"op":"project.edit","texts":{"plugin/elsewhere/a.ts":"1"}})");
        expect(!nowhere.done && nowhere.text.contains("manifest")) << nowhere.text;
        const Reply gone = ask(helper, R"({"op":"project.edit","texts":{"plugin/plugins/lists/lists.plugin.xdef.ts":null}})");
        expect(!gone.done && gone.text.contains("directory") && std::filesystem::exists(project / "plugins" / "lists" / "lists.plugin.xdef.ts")) << gone.text;
    };

    "a script's state hash is read again only after something may have changed it"_test = [] {
        const auto directory = made("design-hash", "notes");
        Held held(directory);
        agent::Subject* script = held.host.subjects().front();
        const std::uint64_t first = script->state_hash();
        expect(script->state_hash() == first);
        agent::SubjectSession person(held.subjects(), {.actor = {openas::Kind::person, "ana", {}}});
        expect(ask(person, R"({"op":"notes.set","key":"a","text":"b"})").done);
        expect(script->state_hash() != first) << "an operation made it read again";
    };
}};
