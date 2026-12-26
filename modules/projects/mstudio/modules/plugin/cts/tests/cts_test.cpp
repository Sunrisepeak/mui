// The plugin suite on the plugins `mstudio plugin new` writes (the plan's P1: "a template-generated plugin passes the
// suite"): the three roles' templates, and one an agent wrote, declared as mtest's conformance cases — every case
// passed, or unsupported for what the template has not. Then the suite's teeth: a view without ids, a catalog
// that says nothing to begin with, a write that says no undo, a write that does not take back what it changed, a plugin beyond its budget, each failing the case
// that checks it; a manifest that does not read failing the first; a requirement held only when it is provided.
import std;
import mstudio;
import mstudio.plugin.cts;
import mcpplibs.mtest;
import mcpplibs.os;

using namespace mcpplibs::mtest;
namespace plugin_cts = mstudio::plugin::cts;  // not `suite`: mtest has one (clang finds both)

namespace {

std::filesystem::path made(const std::filesystem::path& root, std::string name, mstudio::Role role, std::string author = {}, mstudio::Face face = mstudio::Face::editor) {
    std::error_code error;
    std::filesystem::remove_all(root / name, error);
    const auto written = mstudio::write_plugin(root / name, {.name = name, .role = role, .face = face, .tier = mstudio::Tier::script, .author = std::move(author)});
    if (!written) std::println("{}", written.error());
    return root / name;
}

void rewrite(const std::filesystem::path& file, std::string_view from, std::string_view to) {
    std::string text = mcpplibs::os::fs::read(file).value_or("");
    if (const auto at = text.find(from); at != std::string::npos) text.replace(at, from.size(), to);
    (void)mcpplibs::os::fs::write_atomic(file, text);
}

// The status a tally gives a case ("" when it has none).
std::string status(const mlibs::cts::Tally& tally, std::string_view id) {
    for (const auto& entry : tally.cases)
        if (entry.id == id) return std::string(mlibs::cts::name(entry.status));
    return {};
}

std::filesystem::path root() { return std::filesystem::temp_directory_path() / "mstudio-plugin-cts"; }

}  // namespace

static UTest cases{"mstudio.plugin.cts", [] {
    // The templates as generated, as mtest's cases: <name>/plugin.manifest, …, a domain's design.* too.
    plugin_cts::declare({.directory = made(root(), "notes", mstudio::Role::view)});
    plugin_cts::declare({.directory = made(root(), "keeper", mstudio::Role::domain)});
    plugin_cts::declare({.directory = made(root(), "counter", mstudio::Role::service)});
    plugin_cts::declare({.directory = made(root(), "helper.notes", mstudio::Role::view, "agent:helper")});
    plugin_cts::declare({.directory = made(root(), "strip", mstudio::Role::view, {}, mstudio::Face::bar)});

    "the templates counted: none failed, and what each lacks unsupported, not passed"_test = [] {
        for (const auto& [name, role, author] : std::to_array<std::tuple<std::string, mstudio::Role, std::string>>(
                 {{"view.tally", mstudio::Role::view, ""}, {"domain.tally", mstudio::Role::domain, "agent:maker"}, {"service.tally", mstudio::Role::service, ""}})) {
            const auto tally = plugin_cts::check(made(root() / "counted", name, role, author));
            // Of the suite's plugin.* cases, what the tier (a script: no program to speak to), the role and the author
            // leave unsupported; the rest passed.
            const std::size_t all = plugin_cts::case_ids().size(), lacking = 2u + (role == mstudio::Role::service ? 2u : 0u)  // a program and a bar; a face, and words
                                         + (author.empty() ? 1u : 0u);
            const auto plugin_cases = std::ranges::count_if(tally.cases, [](const auto& entry) { return entry.id.starts_with("plugin."); });
            const auto plugin_passed =
                std::ranges::count_if(tally.cases, [](const auto& entry) { return entry.id.starts_with("plugin.") && entry.status == mlibs::cts::Status::passed; });
            expect(tally.ok() && std::size_t(plugin_cases) == all && std::size_t(plugin_passed) == all - lacking) << name << "\n" << tally.text();
            expect(status(tally, "plugin.views.ids") == (role == mstudio::Role::service ? "unsupported" : "passed")) << name;
            expect(status(tally, "plugin.words") == (role == mstudio::Role::service ? "unsupported" : "passed")) << name;
            expect(status(tally, "plugin.author.excess") == (author.empty() ? "unsupported" : "passed")) << name;
            if (role == mstudio::Role::domain) {
                // The design suite: structure, properties, operations and sources it has; preview and time it says it lacks.
                expect(status(tally, "design.write.inverse") == "passed" && status(tally, "design.changes.follow") == "passed") << tally.text();
                expect(status(tally, "design.preview.same") == "unsupported" && status(tally, "design.time.spans") == "unsupported") << tally.text();
            }
            const std::string said = plugin_cts::report(tally, root() / "counted" / name);
            expect(said.contains(R"("case":"plugin.manifest","status":"passed")") && said.contains(R"("failed":0)")) << said;
        }
    };

    "a bar as generated passes; one that asks for what the window does not give, or does not read, fails `plugin.bar`, saying where"_test = [] {
        const auto directory = made(root() / "faults", "ribbon", mstudio::Role::view, {}, mstudio::Face::bar);
        const auto good = plugin_cts::check(directory);
        expect(good.ok() && status(good, "plugin.bar") == "passed" && status(good, "plugin.words") == "passed" && status(good, "plugin.activate") == "unsupported") << good.text();
        const auto view = directory / "ui" / "ribbon.view.xdef.ts";
        rewrite(view, "keys: { type: \"map\", provided: true },", "keys: { type: \"map\", provided: true }, weather: { type: \"map\", provided: true },");
        const auto asks = plugin_cts::check(directory);
        expect(status(asks, "plugin.bar") == "failed" && asks.text().contains("weather")) << asks.text();
        rewrite(view, "weather: {", "wea ther: {");
        expect(status(plugin_cts::check(directory), "plugin.bar") == "failed");
    };

    "a view without an id fails `plugin.views.ids`, saying where"_test = [] {
        const auto directory = made(root() / "faults", "anonymous", mstudio::Role::view);
        rewrite(directory / "ui" / "anonymous.view.xdef.ts", R"(id: "anonymous.more", )", "");
        const auto tally = plugin_cts::check(directory);
        expect(status(tally, "plugin.views.ids") == "failed") << tally.text();
        expect(tally.text().contains("explicit id") || tally.text().contains("no id")) << tally.text();
    };

    "a view with a text in one language, a message it has not, and a language short of one fail `plugin.words`, each said"_test = [] {
        const auto directory = made(root() / "faults", "tongue", mstudio::Role::view);
        const auto view = directory / "ui" / "tongue.view.xdef.ts";
        rewrite(view, R"({ tr: "tongue.more" })", R"("Show more")");
        rewrite(view, R"({ tr: "tongue.add" })", R"({ tr: "tongue.append" })");
        rewrite(directory / "tongue.plugin.xdef.ts", R"(more: "再显示一条", )", "");
        const auto tally = plugin_cts::check(directory);
        expect(status(tally, "plugin.words") == "failed") << tally.text();
        expect(tally.text().contains("Show more") && tally.text().contains("tongue.append") && tally.text().contains("`zh-Hans` says `more` too")) << tally.text();
    };

    "a catalog with no task to begin with, and a task whose step is refused, fail `plugin.guide`"_test = [] {
        const auto lost = made(root() / "faults", "lost", mstudio::Role::view);
        rewrite(lost / "lost.ops.xdef.ts", "  tasks: [", "  // tasks: [");
        std::string text = mcpplibs::os::fs::read(lost / "lost.ops.xdef.ts").value_or("");
        const auto from = text.find("  // tasks: [");
        text.replace(from, text.rfind("});") - from, "");
        (void)mcpplibs::os::fs::write_atomic(lost / "lost.ops.xdef.ts", text);
        const auto silent = plugin_cts::check(lost);
        expect(status(silent, "plugin.guide") == "failed" && silent.text().contains("a task to begin with")) << silent.text();
        const auto stray = made(root() / "faults", "stray", mstudio::Role::view);
        rewrite(stray / "stray.ops.xdef.ts", R"(steps: [{ op: "stray.set", key: "first")", R"(steps: [{ op: "stray.set", key: "")");
        const auto stopped = plugin_cts::check(stray);
        expect(status(stopped, "plugin.guide") == "failed" && stopped.text().contains("keep-a-note")) << stopped.text();
    };

    "a write that says no undo, and one that takes back less than it changed, fail `plugin.undo.restores`"_test = [] {
        const auto silent = made(root() / "faults", "silent", mstudio::Role::view);
        rewrite(silent / "main.ts", "undo: {", "unsaid: {");
        const auto quiet = plugin_cts::check(silent);
        expect(status(quiet, "plugin.undo.restores") == "failed") << quiet.text();
        expect(status(quiet, "plugin.cases") == "failed") << "its own case sends the undo too";
        const auto leaky = made(root() / "faults", "leaky", mstudio::Role::view);
        rewrite(leaky / "main.ts", "else notes[asked.key] = text;", "else notes[asked.key] = text;\n  notes[`${asked.key}.copy`] = text ?? \"\";");
        const auto leaked = plugin_cts::check(leaky);
        expect(status(leaked, "plugin.undo.restores") == "failed") << leaked.text();
    };

    "an operation beyond its budget fails `plugin.budget`; a manifest that does not read fails `plugin.manifest`"_test = [] {
        const auto slow = made(root() / "faults", "slow", mstudio::Role::service);
        rewrite(slow / "main.ts", "operation(\"slow.list\", () => (", "operation(\"slow.list\", () => (spin(), ");
        rewrite(slow / "main.ts", "type Notes", "const spin = () => { let total = 0; for (let index = 0; index < 4e7; ++index) total += index; return total; };\ntype Notes");
        const auto tally = plugin_cts::check(slow);
        expect(status(tally, "plugin.budget") == "failed") << tally.text();
        const auto broken = made(root() / "faults", "broken", mstudio::Role::view);
        rewrite(broken / "broken.plugin.xdef.ts", R"(version: "0.1.0")", R"(version: "one")");
        const auto unread = plugin_cts::check(broken);
        expect(status(unread, "plugin.manifest") == "failed" && !unread.ok()) << unread.text();
    };

    "a plugin that requires another: refused, saying which, when nothing provides it; held over a copy of its fixtures when the tool does"_test = [] {
        const auto directory = made(root() / "requiring", "reader", mstudio::Role::view);
        rewrite(directory / "reader.plugin.xdef.ts", R"(version: "0.1.0",)", "version: \"0.1.0\",\n  requires: [\"keeper.store@^0.1\"],");
        std::error_code error;
        std::filesystem::create_directories(directory / "fixtures", error);
        (void)mcpplibs::os::fs::write_atomic(directory / "fixtures" / "kept.txt", "kept");
        const auto refused = plugin_cts::check(directory);
        expect(status(refused, "plugin.activate") == "failed" && refused.text().contains("keeper.store@^0.1")) << refused.text();
        mstudio::Manifest store;
        store.name = "keeper.store";
        store.version = {0, 1, 0};
        store.role = mstudio::Role::service;
        store.tier = mstudio::Tier::builtin;
        store.effects = {"read"};
        std::vector<std::string> seen;  // each case's project: what its copy of the fixtures holds
        std::set<std::string> projects;
        const auto held = plugin_cts::check(directory, {{.manifest = store, .make = [&](const std::filesystem::path& project) {
                                                             seen.push_back(mcpplibs::os::fs::read(project / "kept.txt").value_or(""));
                                                             projects.insert(mcpplibs::os::fs::utf8(project));
                                                             return std::make_unique<mstudio::Plugin>();
                                                         }}});
        expect(held.ok() && status(held, "plugin.activate") == "passed") << held.text();
        expect(!seen.empty() && std::ranges::all_of(seen, [](const std::string& text) { return text == "kept"; })) << "a copy of the fixtures";
        expect(projects.size() > 1u && std::ranges::none_of(projects, [](const std::string& project) { return std::filesystem::exists(mcpplibs::os::fs::from_utf8(project)); }))
            << "a copy a case, gone after it";
        expect(std::filesystem::exists(directory / "fixtures" / "kept.txt")) << "the plugin's own fixtures untouched";
    };

    "an agent's plugin beyond its level: its writes refused, saying its author"_test = [] {
        const auto tally = plugin_cts::check(made(root() / "faults", "eager", mstudio::Role::view, "agent:eager"));
        expect(status(tally, "plugin.author.excess") == "passed") << tally.text();
        const auto said = plugin_cts::report(tally, root());
        expect(said.contains(R"("refused":"1")")) << said;
    };
}};
