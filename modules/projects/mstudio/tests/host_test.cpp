// The plugin host (the plan's S3): plugins found in a directory, a bad manifest said where it is; a built-in plugin
// enabled, activated at once and deactivated; a script plugin activated by the operation that names it, served as a
// subject, asking the workbench through the host and nothing else; a catalog's effect beyond the manifest's refused;
// requirements checked, a circle broken; a plugin for another workbench refused with the way out; a script changed
// and reloaded, served at once; a project's declared domains activating the plugins that serve them.
import std;
import mlibs.json;
import mstudio;
import meng.agent.cts;
import meng.agent.control;
import mcpplibs.mtest;
import mcpplibs.os;

using namespace mcpplibs::mtest;
namespace agent = meng::agent;

namespace {

const std::filesystem::path plugins = std::filesystem::path(__FILE__).parent_path() / "data" / "plugins";

mstudio::Manifest manifest(std::string name, std::vector<std::string> needs = {}, std::string base = "workbench@1") {
    mstudio::Manifest out;
    out.name = std::move(name);
    out.version = {0, 1, 0};
    out.role = mstudio::Role::service;
    out.tier = mstudio::Tier::builtin;
    out.base = std::move(base);
    for (std::string& requirement : needs) out.requirements.push_back({.name = std::move(requirement), .range = "^0.1"});
    return out;
}

// A built-in plugin serving the suite's sample design.
struct PosterPlugin final : mstudio::Plugin {
    meng::agent::cts::Poster poster;
    std::vector<agent::Subject*> subjects() override { return {&poster}; }
};

// A built-in plugin whose subject answers at its third look, as one does that has another program do the work.
struct SlowSubject final : agent::Subject {
    meng::agent::cts::Poster     poster;  // whose card and catalog it speaks
    std::optional<agent::Answer> pending;
    int                          looks = 0;
    std::string_view name() const noexcept override { return poster.name(); }
    std::string_view interface_name() const noexcept override { return poster.interface_name(); }
    agent::Capabilities capabilities() const noexcept override { return poster.capabilities(); }
    std::span<const meng::agent::control::CatalogEntry> operations() const noexcept override { return poster.operations(); }
    void operate(std::string_view, const agent::Request&, agent::Answer& answer) override { pending = answer.later(); }
    void poll() override {
        if (pending && ++looks == 3) {
            pending->result();
            pending.reset();
        }
    }
};
struct SlowPlugin final : mstudio::Plugin {
    SlowSubject slow;
    std::vector<agent::Subject*> subjects() override { return {&slow}; }
    bool owes() const override { return slow.pending.has_value(); }
};

std::vector<std::string> asked(agent::Session& session, std::string_view line) {
    std::vector<std::string> out;
    session.request(line, [&](std::string_view record) { out.emplace_back(record); });
    return out;
}

}  // namespace

static UTest cases{"mstudio.host", [] {
    "found in a directory: a bad manifest said where it is, the others kept"_test = [] {
        mstudio::PluginHost host;
        const auto problems = host.discover(plugins);
        expect(host.find("notes") != nullptr && host.find("greedy") != nullptr && host.find("broken") == nullptr);
        expect(std::ranges::any_of(problems, [](const mlibs::json::Problem& problem) { return problem.at == "/plugin/version" && problem.message.contains("broken"); }))
            << mstudio::to_text(problems);
        expect(host.find("notes")->state == mstudio::PluginState::found && host.find("notes")->code != 0);
    };

    "a built-in plugin: enabled and active at once, its subjects served; disabled, gone"_test = [] {
        std::vector<std::string> told;
        mstudio::PluginHost host({.told = [&](std::string_view what, const mstudio::PluginEntry& entry) { told.push_back(std::format("{} {}", what, entry.manifest.name)); }});
        host.add_builtin(manifest("poster"), [](const mstudio::Manifest&) { return std::make_unique<PosterPlugin>(); });
        expect(host.enable("poster").has_value());
        expect(host.find("poster")->state == mstudio::PluginState::active && eq(host.subjects().size(), std::size_t{1}));
        if (host.subjects().empty()) return;
        expect(host.subjects().front()->name() == "poster");
        // Served measured: a call is counted into the plugin's usage, the subject the same in every other way.
        {
            agent::SubjectSession session(host.subjects());
            (void)asked(session, R"({"op":"poster.set","at":"sky/sun","property":"x","value":40})");
            (void)asked(session, R"({"op":"poster.set","at":"nowhere","property":"x","value":40})");
            const mstudio::PluginUsage& usage = host.find("poster")->usage;
            expect(usage.calls == 2 && usage.failures == 1 && usage.seconds > 0 && usage.longest <= usage.seconds) << usage.calls << " " << usage.failures;
            expect(host.subjects().front()->design() != nullptr) << "its design is its own";
        }
        expect(host.disable("poster").has_value() && host.subjects().empty() && host.find("poster")->state == mstudio::PluginState::found);
        expect(told == std::vector<std::string>{"enabled poster", "activated poster", "deactivated poster", "disabled poster"}) << told.size();
    };

    "a designer has an interface of its own: the nearest that opens a node is entered in the canvas's place, and left"_test = [] {
        mstudio::PluginHost host;
        host.add_builtin(manifest("poster"), [](const mstudio::Manifest&) { return std::make_unique<PosterPlugin>(); });
        expect(fatal(host.enable("poster").has_value()));
        auto read = mstudio::read_layout(R"({"$format":"workbench@1","workbench":{"home":"canvas","windows":[{"id":"main","title":"P","root":{"area":"canvas","editor":"canvas"}}]}})", "layout");
        expect(fatal(read.has_value()));
        mstudio::Workbench workbench{*read, host};
        for (const std::string_view editor : {"canvas", "properties", "history"}) workbench.add_editor({.id = std::string(editor), .opens = {"design"}, .plugin = {}, .follows = false});
        workbench.add_editor({.id = "pen", .opens = {"shape"}, .plugin = {}, .follows = false});  // a tool of the canvas
        workbench.add_editor({.id = "layers", .opens = {"layer"}, .plugin = {}, .follows = false,
                              .layout = R"({"split":"row","sizes":[3,1],"children":[{"area":"layers","editor":"layers","of":"@"},{"area":"properties","editor":"properties"}]})"});
        const auto found = workbench.designer_of("poster", "sky/sun");
        expect(fatal(found.has_value())) << (found ? "" : found.error());
        expect(eq(found->editor, std::string("layers")) && eq(found->of, std::string("sky"))) << found->editor << found->of;
        expect(!workbench.designer_of("poster", "sky/none").has_value() && !workbench.designer_of("nobody", "sky").has_value());
        agent::SubjectSession session({&workbench});
        // What was opened beside the canvas is there again after it.
        expect(std::ranges::any_of(asked(session, R"({"op":"workbench.area.open","editor":"history","side":"right"})"), [](const std::string& record) { return record.contains("\"exitCode\":0"); }));
        const std::string before = mstudio::write_layout(workbench.layout());
        expect(before.contains("history") && !workbench.in_designer()) << before;
        const std::vector<std::string> entered = asked(session, R"({"op":"workbench.designer.enter","subject":"poster","of":"sky/sun"})");
        expect(workbench.in_designer()) << (entered.empty() ? std::string() : entered.front());
        const auto areas = mstudio::areas_of(workbench.layout());
        expect(fatal(eq(areas.size(), std::size_t{2})));
        expect(areas[0]->editor == "layers" && areas[0]->of == "sky" && areas[0]->subject == "poster" && areas[1]->editor == "properties" && areas[1]->of.empty());
        (void)asked(session, R"({"op":"workbench.designer.leave"})");
        expect(!workbench.in_designer() && mstudio::write_layout(workbench.layout()) == before);
        // A tool has no interface to enter; a layout that does not read is a problem of the manifest, at its place.
        expect(std::ranges::any_of(asked(session, R"({"op":"workbench.designer.enter","subject":"poster","of":"sky/sun","editor":"pen"})"), [](const std::string& record) { return record.contains("a tool of the canvas"); }));
        expect(!mstudio::designer_layout(R"({"split":"row","children":[]})").has_value());
    };

    "a built-in subject's answer given later arrives at a pump with no further request, one owed until then"_test = [] {
        mstudio::PluginHost host;
        host.add_builtin(manifest("poster"), [](const mstudio::Manifest&) { return std::make_unique<SlowPlugin>(); });
        expect(fatal(host.enable("poster").has_value()));
        agent::SubjectSession session(host.subjects());
        std::vector<std::string> records;
        session.request(R"({"op":"poster.set","at":"sky/sun","property":"x","value":40})", [&](std::string_view record) { records.emplace_back(record); });
        expect(records.empty());
        expect(host.poll() && host.poll()) << "one is owed: the window looks every frame";
        expect(records.empty());
        expect(!host.poll()) << "answered: none is owed";
        expect(fatal(!records.empty()));
        expect(records.back().contains(R"("kind":"result")") && records.back().contains(R"("exitCode":0)")) << records.back();
    };

    "a script plugin: activated by its operation, served as a subject, asking the workbench through the host"_test = [] {
        std::vector<std::string> requests;
        meng::agent::cts::Poster poster;
        agent::SubjectSession workbench({&poster});
        mstudio::PluginHost host({.request = [&](const mstudio::Manifest& plugin, std::string_view request) {
            requests.push_back(std::format("{}: {}", plugin.name, request));
            std::string data;
            workbench.request(request, [&](std::string_view record) {
                if (record.starts_with(R"({"kind":"data")")) data = std::string(record);
            });
            return data.empty() ? std::string(R"({"error":{"code":"failed"}})") : data;
        }});
        (void)host.discover(plugins);
        expect(host.enable("notes").has_value() && host.find("notes")->state == mstudio::PluginState::enabled) << "nothing has asked for it yet";
        expect(host.asked("poster.set").empty());
        expect(host.asked("notes.add") == std::vector<std::string>{"notes"} && host.find("notes")->state == mstudio::PluginState::active);
        const auto subjects = host.subjects();
        expect(eq(subjects.size(), std::size_t{1}) && subjects.front()->name() == "notes");
        if (subjects.empty()) return;
        std::vector<agent::Subject*> theirs = subjects;
        theirs.push_back(&poster);  // as a window's session holds what there is
        agent::SubjectSession session(theirs);
        const auto added = asked(session, R"({"op":"notes.add","at":"sky/sun","text":"warmer"})");
        expect(added.front().contains(R"("last":{"at":"sky/sun","text":"WARMER"})")) << added.front();
        const auto counted = asked(session, R"({"op":"notes.count"})");
        expect(counted.front().contains(R"("nodes":2)")) << counted.front();
        expect(requests.empty()) << "what it asks while it answers is asked by its asker, in their session; the host answers what it asks unasked";
        // Its catalog is what it serves: described, decided, on record as any subject's.
        expect(asked(session, R"({"op":"describe","operation":"notes.add"})").front().contains(R"("effect":"reversible")"));
        // Its usage: the calls its operations answered, their time, and what its QuickJS runtime holds.
        const mstudio::PluginUsage& usage = host.find("notes")->usage;
        expect(usage.calls == 2 && usage.failures == 0 && usage.seconds > 0) << usage.calls;
        expect(usage.memory > 64 * 1024 && usage.memory < 32 * 1024 * 1024) << usage.memory;
    };

    "a plugin says how its own operations are shown and nothing else's: its own and their families taken, any other key refused at its place"_test = [] {
        const auto make = [](const mstudio::Manifest&) { return std::make_unique<PosterPlugin>(); };
        mstudio::PluginHost host;
        mstudio::Manifest own = manifest("poster");
        own.acts = R"({"poster.set":"none","poster.*":{"pieces":[]},"poster.insert@reviewer":"none"})";
        host.add_builtin(own, make);
        expect(host.enable("poster").has_value() && host.find("poster")->state == mstudio::PluginState::active) << host.find("poster")->why;
        // A kind of act, the pointer's travel, the kernel's own requests and another's operations are everyone's.
        for (const std::string_view key : {"set", "travel", "release", "discard", "notes.add", "note.*"}) {
            mstudio::PluginHost other;
            mstudio::Manifest one = manifest("poster");
            one.acts = std::format(R"({{"{}":"none"}})", key);
            other.add_builtin(one, make);
            (void)other.enable("poster");
            const mstudio::PluginEntry* entry = other.find("poster");
            expect(entry->state == mstudio::PluginState::failed && entry->why.contains(std::format("/plugin/contributes/acts/{}: ", key)) && other.subjects().empty()) << key << ": " << entry->why;
        }
    };

    "a project opened: each domain it declares activates the plugins that serve it, and nothing else"_test = [] {
        const auto root = temp_dir() / "host-declared";
        std::error_code error;
        std::filesystem::remove_all(root, error);
        std::filesystem::create_directories(root / "app", error);
        expect(fatal(mcpplibs::os::fs::write_atomic(root / "mcpp.toml", "[workspace]\nmembers = [\"app\"]\n").has_value()));
        expect(fatal(mcpplibs::os::fs::write_atomic(root / "app" / "mcpp.toml",
                                                     "[package]\nname = \"app\"\n[package.metadata.openmui]\ndomains = [\"poster\", \"ui\"]\n")
                         .has_value()));
        mstudio::PluginHost host;
        for (const std::string_view name : {"poster", "garden"}) {
            mstudio::Manifest declared = manifest(std::string(name));
            declared.domains = {std::string(name)};  // activated by its domain, not at once
            host.add_builtin(std::move(declared), [](const mstudio::Manifest&) { return std::make_unique<PosterPlugin>(); });
            expect(host.enable(name).has_value());
        }
        expect(host.find("poster")->state == mstudio::PluginState::enabled && host.subjects().empty()) << "a plugin with a domain waits for it";
        const auto activated = host.open_project(root);
        expect(fatal(activated.has_value())) << (activated ? "" : activated.error());
        expect(*activated == std::vector<std::string>{"poster"});
        expect(host.find("poster")->state == mstudio::PluginState::active && host.find("garden")->state == mstudio::PluginState::enabled);
        expect(host.open_project(root)->empty()) << "opened again: active already";
        expect(!host.open_project(root / "nowhere").has_value()) << "no manifest there";
    };

    "a plugin does no more than it says: an effect its manifest lacks fails its activation, saying so"_test = [] {
        mstudio::PluginHost host;
        (void)host.discover(plugins);
        const auto enabled = host.enable("greedy");  // nothing in particular activates it: activated at once, and that fails
        const auto entry = host.find("greedy");
        expect(!enabled && entry->state == mstudio::PluginState::failed && entry->why.contains("`irreversible`") && entry->why.contains("does no more than it says"))
            << entry->why;
        expect(host.subjects().empty());
    };

    "requirements: one missing or at a version it does not admit is refused with the way out; a circle is broken"_test = [] {
        mstudio::PluginHost host;
        const auto make = [](const mstudio::Manifest&) { return std::make_unique<mstudio::Plugin>(); };
        host.add_builtin(manifest("timeline", {"hanim.design"}), make);
        const auto missing = host.enable("timeline");
        expect(!missing && missing.error().contains("not here")) << (missing ? "" : missing.error());
        auto old = manifest("hanim.design");
        old.version = {0, 2, 0};
        host.add_builtin(old, make);
        mstudio::PluginHost other;
        other.add_builtin(manifest("timeline", {"hanim.design"}), make);
        other.add_builtin(old, make);
        const auto version = other.enable("timeline");
        expect(!version && version.error().contains("0.2.0")) << (version ? "" : version.error());
        mstudio::PluginHost circle;
        circle.add_builtin(manifest("a", {"b"}), make);
        circle.add_builtin(manifest("b", {"a"}), make);
        (void)circle.enable("b");  // enabled; not active, as `a` is not
        const auto round = circle.enable("a");
        expect(!round && round.error().contains("circle") && circle.find("a")->state == mstudio::PluginState::refused) << (round ? "" : round.error());
        mstudio::PluginHost later;
        later.add_builtin(manifest("future", {}, "workbench@2"), make);
        const auto future = later.enable("future");
        expect(!future && future.error().contains("workbench@2") && future.error().contains("use a version")) << (future ? "" : future.error());
    };

    "a script has the language alone: a file outside its directory, a loop that does not end, each said"_test = [] {
        const auto directory = temp_dir() / "plugins-sandbox";
        std::error_code error;
        std::filesystem::remove_all(directory, error);
        std::filesystem::create_directories(directory);
        const auto write = [&](std::string_view name, std::string_view text) { (void)mcpplibs::os::fs::write_atomic(directory / name, text); };
        write("outside.ts", R"(import { secret } from "/etc/passwd"; export const x = secret;)");
        const auto outside = mstudio::ScriptContext::open(directory / "outside.ts", {});
        expect(!outside && outside.error().contains("no files, network or processes")) << (outside ? "" : outside.error());
        write("loop.ts", R"(import { operation } from "mstudio/plugin"; operation("spin", () => { for (;;) {} });)");
        auto loop = mstudio::ScriptContext::open(directory / "loop.ts", {}, {.time = std::chrono::milliseconds(50)});
        expect(loop.has_value()) << (loop ? "" : loop.error());
        if (!loop) return;
        const auto spun = (*loop)->call("spin", "{}");
        expect(!spun && spun.error().contains("ran out of its time")) << (spun ? *spun : spun.error());
        // A call that calls itself without end is out of its stack, said; the script serves what is asked next.
        write("deep.ts", R"(import { operation } from "mstudio/plugin"; const down = (n) => 1 + down(n + 1); operation("dive", () => down(0)); operation("float", () => 1);)");
        auto deep = mstudio::ScriptContext::open(directory / "deep.ts", {});
        expect(fatal(deep.has_value())) << (deep ? "" : deep.error());
        for (int time = 0; time < 2; ++time) {
            const auto dived = (*deep)->call("dive", "{}");
            expect(!dived && dived.error().contains("Maximum call stack size exceeded")) << (dived ? *dived : dived.error());
        }
        expect((*deep)->call("float", "{}").has_value());
        write("clock.ts", R"(export const now = typeof Date;)");
        expect(mstudio::ScriptContext::open(directory / "clock.ts", {}).has_value()) << "no clock, and no failure for asking";
    };

    "a plugin reloaded: those that require it and were serving are started again after it; one that no longer can says why"_test = [] {
        const auto directory = temp_dir() / "plugins-cascade";
        std::error_code error;
        std::filesystem::remove_all(directory, error);
        const auto put = [&](std::string_view name, std::string_view version, std::string_view requires_) {
            std::filesystem::create_directories(directory / name);
            const std::string manifest = std::format(
                "import {{ definePlugin }} from \"mstudio/define\";\nexport default definePlugin({{ name: \"{0}\", version: \"{1}\", role: \"view\", tier: \"script\", requires: [{2}],\n"
                "  contributes: {{ panels: [{{ id: \"{0}\", view: \"panel.view.xdef.ts\", place: \"right\" }}] }} }});\n",
                name, version, requires_);
            (void)mcpplibs::os::fs::write_atomic(directory / name / "it.plugin.xdef.ts", manifest);
        };
        put("base", "0.1.0", "");
        put("middle", "0.1.0", "\"base@^0.1\"");
        put("top", "0.1.0", "\"middle@^0.1\"");
        std::vector<std::string> told;
        mstudio::PluginHost host({.told = [&](std::string_view what, const mstudio::PluginEntry& entry) {
            if (what == "activated") told.push_back(entry.manifest.name);
        }});
        expect(fatal(host.discover(directory).empty()));
        for (const std::string_view name : {"base", "middle", "top"}) expect(fatal(host.enable(name).has_value())) << name;
        const auto state = [&](std::string_view name) { return host.find(name)->state; };
        told.clear();
        expect(host.reload("base").has_value());
        expect(state("base") == mstudio::PluginState::active && state("middle") == mstudio::PluginState::active && state("top") == mstudio::PluginState::active);
        expect(told == std::vector<std::string>{"base", "middle", "top"}) << "each after what it requires";
        // Another version that the one above cannot take: it says why, and so does the one above it.
        put("base", "0.2.0", "");
        expect(host.reload("base").has_value() && state("base") == mstudio::PluginState::active);
        expect(state("middle") != mstudio::PluginState::active && host.find("middle")->why.contains("0.2.0")) << host.find("middle")->why;
        expect(state("top") != mstudio::PluginState::active && host.find("top")->why.contains("middle")) << host.find("top")->why;
        // Put right and reloaded: both serve again.
        put("base", "0.1.1", "");
        expect(host.reload("base").has_value());
        expect(state("middle") == mstudio::PluginState::active && state("top") == mstudio::PluginState::active) << host.find("middle")->why;
        // A manifest that does not read leaves them saying so, and reading again brings them back.
        (void)mcpplibs::os::fs::write_atomic(directory / "base" / "it.plugin.xdef.ts", "export default 1;\n");
        expect(!host.reload("base").has_value());
        expect(state("middle") != mstudio::PluginState::active && host.find("middle")->why.contains("base")) << host.find("middle")->why;
        put("base", "0.1.2", "");
        expect(host.reload("base").has_value());
        expect(state("base") == mstudio::PluginState::active && state("middle") == mstudio::PluginState::active && state("top") == mstudio::PluginState::active);
    };

    "a script changed and reloaded is served at once"_test = [] {
        const auto directory = temp_dir() / "plugins-reload";
        std::error_code error;
        std::filesystem::remove_all(directory, error);
        std::filesystem::create_directories(directory / "notes");
        std::filesystem::copy(plugins / "notes", directory / "notes", std::filesystem::copy_options::recursive);
        mstudio::PluginHost host;
        (void)host.discover(directory);
        (void)host.enable("notes");
        (void)host.asked("notes.add");
        const std::uint64_t before = host.find("notes")->code;
        (void)mcpplibs::os::fs::write_atomic(directory / "notes" / "words.ts", "export const shout = (text: string): string => `${text}!`;\n");
        (void)mcpplibs::os::fs::write_atomic(directory / "notes" / "main.ts",
                                            mcpplibs::os::fs::read(directory / "notes" / "main.ts").value_or("") + "\n// changed\n");
        expect(host.reload("notes").has_value() && host.find("notes")->state == mstudio::PluginState::active);
        expect(host.find("notes")->code != before) << "its code's hash follows its code";
        agent::SubjectSession session(host.subjects());
        expect(asked(session, R"({"op":"notes.add","at":"a","text":"hi"})").front().contains(R"("text":"hi!")"));
    };
}};
