// A plugin as `mstudio plugin new` writes it (the plan's P1), in the host alone: the three roles' templates read,
// activated and served; a write answered with what takes it back, which the session's `undo` sends, the plugin's
// state the same text as before; its state kept across a reload of changed code; a domain's design read as any
// designed subject's; an operation beyond its author's level refused, saying why, the rest served (§20 item 15);
// its cases read.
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

// A new plugin of a role, written into a directory of its own under `root`.
std::filesystem::path made(const std::filesystem::path& root, std::string name, mstudio::Role role, std::string author = {}) {
    std::error_code error;
    std::filesystem::remove_all(root / name, error);
    const auto written = mstudio::write_plugin(root / name, {.name = name, .role = role, .tier = mstudio::Tier::script, .author = std::move(author)});
    expect(written.has_value()) << (written ? "" : written.error());
    return root / name;
}

std::string saved(agent::Subject& subject) {
    auto* design = subject.design();
    if (!design || !design->sources()) return {};
    std::string out;
    for (const auto& [path, text] : design->sources()->texts()) out += path + "\n" + text;
    return out;
}

}  // namespace

static UTest cases{"mstudio.scaffold", [] {
    "the three roles' templates: read, activated, a write and its undo give the state back byte for byte"_test = [] {
        const auto root = temp_dir() / "scaffold-roles";
        for (const auto role : {mstudio::Role::view, mstudio::Role::domain, mstudio::Role::service}) {
            const std::string name = std::format("{}.notes", mstudio::role_name(role));
            (void)made(root, name, role);
            mstudio::PluginHost host;
            const auto problems = host.discover(root);
            expect(problems.empty()) << mstudio::to_text(problems);
            const auto enabled = host.enable(name);
            const auto active = host.activate(name);
            expect(enabled.has_value() && active.has_value()) << (active ? "" : active.error());
            if (!active) continue;
            const mstudio::PluginEntry* entry = host.find(name);
            expect(entry->manifest.time_budget == std::chrono::milliseconds(50) && entry->manifest.memory_budget == 8u * 1024 * 1024);
            expect(entry->manifest.has_face() == (role != mstudio::Role::service)) << name;
            agent::Subject* subject = host.subjects().front();
            agent::SubjectSession session(host.subjects());
            const std::string before = saved(*subject);
            expect(!before.empty()) << "its state is its sources";
            const Reply set = ask(session, std::format(R"({{"op":"{}.set","key":"first","text":"Hello"}})", name));
            expect(set.done && set.data.contains(R"("undo":)")) << set.text;
            expect(saved(*subject) != before);
            const Reply undone = ask(session, R"({"op":"undo"})");
            expect(undone.done) << undone.text;
            expect(saved(*subject) == before) << "the undo the plugin said, sent by the session: its state byte for byte";
            const auto files = mstudio::plugin_template({.name = name, .role = role});
            expect(files.has_value() && std::ranges::any_of(*files, [](const auto& file) { return file.path.string().ends_with(".view.xdef.ts"); }) ==
                                            (role != mstudio::Role::service));
            const auto read = mstudio::load_cases(root / name / std::format("{}.cases.xdef.ts", name));
            expect(read.has_value() && read->cases.size() == 2) << (read ? "" : mstudio::to_text(read.error()));
            if (read) expect(read->address.empty() == (role != mstudio::Role::domain)) << name;
        }
    };

    "a domain's design: its notes a tree, their text a property written by its own request"_test = [] {
        const auto root = temp_dir() / "scaffold-domain";
        (void)made(root, "notes", mstudio::Role::domain);
        mstudio::PluginHost host;
        (void)host.discover(root);
        (void)host.enable("notes");
        expect(host.activate("notes").has_value());
        agent::SubjectSession session(host.subjects());
        const Reply tree = ask(session, R"({"op":"tree","subject":"notes"})");
        expect(tree.done && tree.data.contains(R"("address":"welcome")")) << tree.data << tree.text;
        const Reply props = ask(session, R"({"op":"props","subject":"notes","at":"welcome"})");
        expect(props.done && props.data.contains(R"("type":"text")") && props.data.contains("notes.set")) << props.data << props.text;
        const Reply missing = ask(session, R"({"op":"props","subject":"notes","at":"nowhere"})");
        expect(!missing.done && missing.text.contains("no note")) << missing.text;
    };

    "a reload keeps its state: changed code serves what it was asked to remember"_test = [] {
        const auto root = temp_dir() / "scaffold-reload";
        const auto directory = made(root, "notes", mstudio::Role::view);
        mstudio::PluginHost host;
        (void)host.discover(root);
        (void)host.enable("notes");
        expect(host.activate("notes").has_value());
        {
            agent::SubjectSession session(host.subjects());
            expect(ask(session, R"({"op":"notes.set","key":"kept","text":"across"})").done);
        }
        expect(!host.changed("notes"));
        (void)mcpplibs::os::fs::write_atomic(directory / "main.ts", mcpplibs::os::fs::read(directory / "main.ts").value_or("") + "\n// changed\n");
        expect(host.changed("notes")) << "an edit of its code is seen";
        const auto reloaded = host.reload("notes");
        expect(reloaded.has_value() && !host.changed("notes")) << (reloaded ? "" : reloaded.error());
        agent::SubjectSession session(host.subjects());
        expect(ask(session, R"({"op":"notes.list"})").data.contains(R"({"key":"kept","text":"across"})"));
    };

    "beyond its author: an agent at `observe` wrote it — its write refused with why and the ways out, its reading served"_test = [] {
        const auto root = temp_dir() / "scaffold-author";
        (void)made(root, "notes", mstudio::Role::view, "agent:helper");
        auto levels = std::make_shared<meng::agent::control::Levels>();
        levels->agents["agent:helper"] = meng::agent::control::Level::observe;
        mstudio::PluginHost host;
        (void)host.discover(root);
        mstudio::Workbench workbench(mstudio::Layout{}, host);
        workbench.govern({.levels = levels});
        (void)host.enable("notes");
        expect(host.activate("notes").has_value());
        agent::SubjectSession person(host.subjects(), {.actor = {openas::Kind::person, "ana", {}}});
        const Reply refused = ask(person, R"({"op":"notes.set","key":"a","text":"b"})");
        expect(refused.code == "refused" && refused.text.contains("agent:helper") && refused.text.contains("up to read")) << refused.text;
        expect(ask(person, R"({"op":"notes.list"})").done) << "what is within its author's level runs";
        levels->agents["agent:helper"] = meng::agent::control::Level::propose;
        expect(ask(person, R"({"op":"notes.set","key":"a","text":"b"})").done) << "its author raised by a person: it runs";
    };

    "the template refuses what it is not: a name that is none, a tier it does not write"_test = [] {
        const auto bad = mstudio::plugin_template({.name = "Bad Name"});
        expect(!bad && bad.error().contains("no plugin's name"));
        const auto builtin = mstudio::plugin_template({.name = "fine", .role = mstudio::Role::view, .tier = mstudio::Tier::builtin});
        expect(!builtin && builtin.error().contains("script plugin"));
        const auto root = temp_dir() / "scaffold-twice";
        (void)made(root, "twice", mstudio::Role::view);
        const auto again = mstudio::write_plugin(root / "twice", {.name = "twice"});
        expect(!again && again.error().contains("there already"));
        expect(mstudio::holds(R"({"a":1,"b":[{"c":2,"d":3}]})", R"({"b":[{"c":2}]})") && !mstudio::holds(R"({"b":[]})", R"({"b":[{"c":2}]})"));
        expect(mstudio::holds(R"({"a":[0.0,1.50]})", R"({"a":[0,1.5]})") && !mstudio::holds(R"({"a":0.5})", R"({"a":0})")) << "a number is its value, however it is written";
    };
}};
