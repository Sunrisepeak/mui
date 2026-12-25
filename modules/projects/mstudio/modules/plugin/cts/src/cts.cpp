// mstudio.plugin.cts (cts.cppm): a plugin held headless beside a workbench, and the suite's cases on it.
module mstudio.plugin.cts;

import std;
import openas;
import meng.agent;
import meng.agent.control;
import meng.agent.cts;
import mlibs.json;
import omui.view;
import omui.viewdoc;
import omui.ui.base;
import omui.lang.ts;
import mlibs.ts;
import mcpplibs.os;

namespace mstudio::plugin::cts {

namespace {

using mlibs::cts::Check;
using mlibs::cts::Level;
namespace agent = meng::agent;
namespace control = meng::agent::control;

// What a session answered to one request.
struct Reply {
    std::string data, code, text;
    std::size_t ways = 0;  // the error's ways out
    bool done = false;
};

Reply ask(agent::Session& session, std::string_view line) {
    // Held by the answer too: one given up here may still come.
    struct Coming {
        Reply out;
        bool ended = false;
    };
    const auto coming = std::make_shared<Coming>();
    bool& ended = coming->ended;
    session.request(line, [coming](std::string_view record) {
        auto& [out, ended] = *coming;
        auto parsed = mlibs::json::Document::parse(record, "record");
        if (!parsed) return;
        const auto root = parsed->root();
        const std::string kind = root["kind"].text().value_or("");
        if (kind == "data" && out.data.empty()) out.data = root["data"].dump();
        if (kind == "error") {
            out.code = root["code"].text().value_or("");
            out.text = root["text"].text().value_or("");
            out.ways = root["next"].size();
        }
        if (kind == "result") out.done = root["exitCode"].integer() == 0, ended = true;
    });
    // A service's answer may come later: the session pumped until it does.
    for (const auto began = std::chrono::steady_clock::now(); !ended && std::chrono::steady_clock::now() - began < std::chrono::seconds(30);) {
        session.poll();
        if (!ended) std::this_thread::sleep_for(std::chrono::microseconds(200));
    }
    return coming->out;
}

std::optional<std::filesystem::path> manifest_in(const std::filesystem::path& directory, std::size_t* count = nullptr) {
    std::vector<std::filesystem::path> found;
    std::error_code error;
    for (const auto& file : std::filesystem::directory_iterator(mcpplibs::os::fs::extended(directory), error)) {
        const std::string name = mcpplibs::os::fs::utf8(file.path().filename());
        if (name.ends_with(".plugin.xdef.ts") || name.ends_with(".plugin.xdef.json")) found.push_back(directory / file.path().filename());
    }
    if (count) *count = found.size();
    if (found.size() != 1) return std::nullopt;
    return found.front();
}

std::optional<std::filesystem::path> cases_of(const std::filesystem::path& directory, std::string_view name) {
    for (const std::string_view suffix : {".cases.xdef.ts", ".cases.xdef.json"}) {
        const auto file = directory / mcpplibs::os::fs::from_utf8(std::format("{}{}", name, suffix));
        std::error_code error;
        if (std::filesystem::is_regular_file(mcpplibs::os::fs::extended(file), error)) return file;
    }
    return std::nullopt;
}

// An empty directory no other check has, in this process or another one's.
std::filesystem::path directory_of_its_own(std::string_view name) {
    static const std::uint32_t process = std::random_device{}();
    static std::atomic<std::uint64_t> made{0};
    std::filesystem::path out =
        std::filesystem::temp_directory_path() / "mstudio-plugin-check" / std::format("{}-{:08x}-{}", name, process, made.fetch_add(1));
    std::error_code error;
    std::filesystem::create_directories(mcpplibs::os::fs::extended(out), error);
    return out;
}

// A plugin held headless as the workbench holds one: a plugin host, a workbench beside it (an empty layout), the
// plugin's own requests answered through a session as its author's — or, when it names none, as a program of its
// name. Made where it stays (the host's request answers through it).
struct Desk {
    std::filesystem::path directory;
    std::filesystem::path home;     // where the plugins beside it are: its directory's parent, or that of the one it is a copy of
    std::filesystem::path project;  // the copy of the plugin's fixtures what it requires is made over (none: nothing)
    std::shared_ptr<control::Levels> levels = std::make_shared<control::Levels>();
    std::unique_ptr<PluginHost> host;
    std::unique_ptr<Workbench> workbench;
    std::vector<std::string> required;  // the provided plugins held beside it, by name
    std::string name, why;              // why it is not held, when it is not

    explicit Desk(std::filesystem::path where, const std::vector<Provided>& provided = {}, std::filesystem::path neighbours = {})
        : directory(std::move(where)), home(neighbours.empty() ? directory.parent_path() : std::move(neighbours)) {
        // A service runs in its project: a copy of its fixtures.
        std::error_code error;
        if (std::filesystem::is_directory(mcpplibs::os::fs::extended(directory / "fixtures"), error)) project = fixtures();
        host = std::make_unique<PluginHost>(HostOptions{.workbench_major = workbench_major,
                                                        .request = [this](const Manifest& plugin, std::string_view request) { return answer_plugin(plugin, request, subjects()); },
                                                        .limits = {},
                                                        .service_limits = {},
                                                        .project = project,
                                                        .told = {},
                                                        .author_cap = {}});
        workbench = std::make_unique<Workbench>(Layout{}, *host);
        workbench->govern({.access = {}, .levels = levels, .approvals = {}, .claims = {}, .facts = {}, .changes = {}, .clock = {}});
        auto found = host->discover_plugin(directory);
        if (!found) {
            why = to_text(found.error());
            return;
        }
        name = *found;
        // What it requires that the tool provides, enabled first, over a copy of its fixtures; a requirement nothing
        // provides is the host's to refuse.
        for (const Requirement& requirement : host->find(name)->manifest.requirements)
            for (const Provided& one : provided) {
                if (one.manifest.name != requirement.name) continue;
                if (project.empty()) project = fixtures();
                host->add_builtin(one.manifest, [make = one.make, at = project](const Manifest&) { return make(at); });
                if (auto enabled = host->enable(one.manifest.name); !enabled) {
                    why = enabled.error();
                    return;
                }
                required.push_back(one.manifest.name);
            }
        // One that is a plugin beside it (its directory's neighbours), and what that requires.
        if (!beside(host->find(name)->manifest)) return;
        if (auto enabled = host->enable(name); !enabled) {
            why = enabled.error();
            return;
        }
        if (auto active = host->activate(name); !active) why = active.error();
        if (held()) meet();
    }
    // A service answers once its program has started: waited for.
    void meet() {
        if (host->find(name)->manifest.tier != Tier::service) return;
        const auto began = std::chrono::steady_clock::now();
        while (host->find(name)->state == PluginState::active && !host->find(name)->service->met && std::chrono::steady_clock::now() - began < std::chrono::seconds(10)) {
            (void)host->poll();
            std::this_thread::sleep_for(std::chrono::microseconds(200));
        }
        if (const PluginEntry* entry = host->find(name); entry->state != PluginState::active) why = entry->why;
        else if (!entry->service->met) why = std::format("`{}`'s program answered nothing: {}", name, entry->service->last);
    }
    bool beside(const Manifest& manifest) {
        std::error_code error;
        for (const Requirement& requirement : manifest.requirements) {
            if (host->find(requirement.name)) continue;
            for (const auto& folder : std::filesystem::directory_iterator(mcpplibs::os::fs::extended(home), error)) {
                const auto place = home / folder.path().filename();
                const auto file = folder.is_directory(error) && !mcpplibs::os::fs::utf8(place.filename()).starts_with('.') ? manifest_in(place) : std::nullopt;
                if (!file || !mcpplibs::os::fs::utf8(file->filename()).starts_with(requirement.name + ".plugin.")) continue;
                if (const auto found = host->discover_plugin(place); !found || !beside(host->find(*found)->manifest)) continue;
                if (auto enabled = host->enable(requirement.name); !enabled) {
                    why = enabled.error();
                    return false;
                }
                break;
            }
        }
        return true;
    }
    ~Desk() {
        workbench.reset();
        host.reset();
        std::error_code error;
        if (!project.empty()) std::filesystem::remove_all(mcpplibs::os::fs::extended(project), error);
    }
    Desk(const Desk&) = delete;
    Desk& operator=(const Desk&) = delete;

    // A directory of its own holding a copy of the plugin's `fixtures/` (empty when it has none).
    [[nodiscard]] std::filesystem::path fixtures() const {
        const std::filesystem::path out = directory_of_its_own(name);
        std::error_code error;
        if (std::filesystem::is_directory(mcpplibs::os::fs::extended(directory / "fixtures"), error))
            std::filesystem::copy(mcpplibs::os::fs::extended(directory / "fixtures"), mcpplibs::os::fs::extended(out), std::filesystem::copy_options::recursive, error);
        return out;
    }

    [[nodiscard]] bool held() const { return why.empty(); }
    [[nodiscard]] const PluginEntry* entry() const { return host->find(name); }
    [[nodiscard]] std::vector<agent::Subject*> subjects() {
        std::vector<agent::Subject*> out{workbench.get()};
        std::ranges::copy(host->subjects(), std::back_inserter(out));
        return out;
    }
    // The plugin's own subject (its catalog's).
    [[nodiscard]] agent::Subject* plugin() {
        const auto served = host->subjects(name);
        return served.empty() ? nullptr : served.front();
    }
    // A session as someone: a person by default, every declared operation run (no access decides).
    [[nodiscard]] std::unique_ptr<agent::SubjectSession> session(openas::Actor actor = {openas::Kind::person, "plugin-check", {}},
                                                                 std::shared_ptr<const control::Access> access = {}) {
        return std::make_unique<agent::SubjectSession>(subjects(), agent::SessionOptions{.access = std::move(access), .actor = std::move(actor)});
    }
    // What the plugin and the workbench hold now: the plugin's sources, its state's hash, the workbench's sources.
    [[nodiscard]] std::string snapshot() {
        std::string out;
        if (agent::Subject* subject = plugin()) {
            out += std::format("state {:016x}\n", subject->state_hash());
            if (auto* design = subject->design(); design && design->sources())
                for (const auto& [path, text] : design->sources()->texts()) out += std::format("{}\n{}\n", path, text);
        }
        for (const auto& [path, text] : workbench->sources().texts()) out += std::format("{}\n{}\n", path, text);
        // And the documents of what it requires: a designer's edits are theirs.
        for (const std::string& other : required)
            for (agent::Subject* subject : host->subjects(other))
                if (auto* design = subject->design(); design && design->sources())
                    for (const auto& [path, text] : design->sources()->texts()) out += std::format("{} {}\n{}\n", other, path, text);
        return out;
    }

};

// A request an operation is asked with: its first example, or itself alone.
std::string example_of(const control::CatalogEntry& entry) {
    if (!entry.examples.empty()) return std::string(entry.examples.front());
    return std::format(R"({{"op":{}}})", agent::json_text(entry.operation.name));
}

// Every element of a view document's tree with its id ("" when it has none) and where it is. An element a loop's
// body holds is named by its row's key (view documents' own rule: it has no id of its own), as `{key}`.
void elements(const mlibs::json::Node& node, std::string_view pointer, std::vector<std::pair<std::string, std::string>>& out, bool keyed = false) {
    if (node.is_object()) {
        if (node["type"].is_string()) out.emplace_back(keyed ? std::string("{key}") : node["id"].text().value_or(""), std::string(pointer));
        const bool loop = node["for"].is_string();
        for (const auto& [key, member] : node.members())
            if (key != "props" && key != "on" && key != "animate") elements(member, std::format("{}/{}", pointer, key), out, loop && key == "body");
    } else if (node.is_array()) {
        const auto items = node.items();
        for (std::size_t index = 0; index < items.size(); ++index) elements(items[index], std::format("{}/{}", pointer, index), out, keyed);
    }
}

std::vector<std::string> views_of(const Manifest& manifest) {
    std::vector<std::string> out;
    for (const auto& editor : manifest.editors) out.push_back(editor.view);
    for (const auto& panel : manifest.panels) out.push_back(panel.view);
    for (const auto& card : manifest.cards) out.push_back(card.view);
    for (const auto& widget : manifest.widgets) out.push_back(widget.view);
    if (!manifest.bar.empty()) out.push_back(manifest.bar);
    return out;
}

// A domain plugin as the design suite takes one: a designed subject that holds its desk, everything its plugin's.
// `files`: the plugin's own files as a design (PluginDesign), on a copy of its directory made for it — the design
// suite writes what it is given and the plugin checked is left as it was.
class HostedDesign final : public agent::DesignSubject {
public:
    explicit HostedDesign(const std::filesystem::path& directory, bool files = false, const std::vector<Provided>& provided = {}) {
        std::filesystem::path held = directory;
        if (files) {
            copied_ = directory_of_its_own(mcpplibs::os::fs::utf8(directory.filename()));
            held = copied_ / directory.filename();
            std::error_code error;
            std::filesystem::create_directories(mcpplibs::os::fs::extended(held), error);
            for (const auto& entry : std::filesystem::directory_iterator(mcpplibs::os::fs::extended(directory), error))
                if (!mcpplibs::os::fs::utf8(entry.path().filename()).starts_with('.'))
                    std::filesystem::copy(entry.path(), mcpplibs::os::fs::extended(held) / entry.path().filename(), std::filesystem::copy_options::recursive, error);
        }
        desk_ = std::make_unique<Desk>(held, provided, directory.parent_path());
        if (files && desk_->held()) {
            files_ = std::make_unique<PluginDesign>(*desk_->host, desk_->name);
            inner_ = files_.get();
        } else {
            inner_ = desk_->held() ? desk_->plugin() : nullptr;
        }
        design_ = inner_ ? inner_->design() : nullptr;
    }
    ~HostedDesign() override {
        files_.reset();
        desk_.reset();
        std::error_code error;
        if (!copied_.empty()) std::filesystem::remove_all(mcpplibs::os::fs::extended(copied_), error);
    }
    std::string_view name() const noexcept override { return inner_ ? inner_->name() : std::string_view(desk_->name); }
    std::string_view interface_name() const noexcept override { return inner_ ? inner_->interface_name() : std::string_view("mstudio.script@1"); }
    agent::Capabilities capabilities() const noexcept override { return inner_ ? inner_->capabilities() : agent::Capabilities{}; }
    std::span<const control::CatalogEntry> operations() const noexcept override { return inner_ ? inner_->operations() : std::span<const control::CatalogEntry>{}; }
    std::string_view listing() const noexcept override { return inner_ ? inner_->listing() : std::string_view{}; }
    control::Guide guide() const noexcept override { return inner_ ? inner_->guide() : control::Guide{}; }
    std::uint64_t state_hash() const override { return inner_ ? inner_->state_hash() : 0; }
    void operate(std::string_view operation, const agent::Request& request, agent::Answer& answer) override {
        if (!inner_) return answer.fail(openas::error_code::failed, std::format("the plugin is not held: {}", desk_->why));
        inner_->operate(operation, request, answer);
    }
    void poll() override {
        if (inner_) inner_->poll();
    }
    agent::Facets facets() const noexcept override { return design_ ? design_->facets() : agent::Facets{}; }
    agent::Sources* sources() noexcept override { return design_ ? design_->sources() : nullptr; }
    std::optional<Place> place_of(const agent::Request& request) const override { return design_ ? design_->place_of(request) : std::nullopt; }
    std::expected<std::vector<agent::DesignNode>, std::string> children(std::string_view address) override {
        return design_ ? design_->children(address) : std::unexpected(std::string("no design"));
    }
    std::vector<agent::NodeKind> kinds() const override { return design_ ? design_->kinds() : std::vector<agent::NodeKind>{}; }
    std::expected<std::vector<agent::DesignProperty>, std::string> properties(std::string_view address) override {
        return design_ ? design_->properties(address) : std::unexpected(std::string("no design"));
    }
    std::expected<agent::DesignTime, std::string> time(std::string_view at) override { return design_ ? design_->time(at) : std::unexpected(std::string("no design")); }
    std::vector<std::string> formats() const override { return design_ ? design_->formats() : std::vector<std::string>{}; }
    std::expected<agent::Picture, std::string> preview(const agent::PreviewAsk& ask) override {
        return design_ ? design_->preview(ask) : std::unexpected(std::string("no design"));
    }
    std::expected<std::vector<std::string>, std::string> at(std::string_view of, double x, double y, double time) override {
        return design_ ? design_->at(of, x, y, time) : std::unexpected(std::string("no design"));
    }

private:
    std::filesystem::path copied_;  // the directory made for the copy; empty where there is none
    std::unique_ptr<Desk> desk_;
    std::unique_ptr<PluginDesign> files_;
    agent::Subject* inner_ = nullptr;
    agent::Design* design_ = nullptr;
};

void registered() {
    static std::once_flag once;
    std::call_once(once, [] { omui::register_base_components(); });
}

// A view document's JSON (`….ts` evaluated); why it is none.
std::expected<std::string, std::string> view_json_of(const std::filesystem::path& directory, std::string_view view) {
    const auto path = directory / mcpplibs::os::fs::from_utf8(view);
    if (view.ends_with(".json")) return std::string(mcpplibs::os::fs::read(path).value_or(""));
    auto data = mlibs::ts::evaluate(path, omui::lang::ts::data_options({}));  // a tool in a page too
    if (!data) return std::unexpected(std::format("`{}` evaluates: {}", view, data.error().text()));
    if (data->kind != "view") return std::unexpected(std::format("`{}`'s default export is defineView(…) from \"openmui/define\", not a {}", view, data->kind));
    return std::move(data->json);
}

// What a view says that is not a message: a text, a label, a hint written in it, words in it.
void bare_words(const mlibs::json::Node& at, std::vector<std::string>& out) {
    constexpr std::array<std::string_view, 5> said{"text", "label", "placeholder", "hint", "title"};
    const auto letter = [](char each) { return (each >= 'a' && each <= 'z') || (each >= 'A' && each <= 'Z') || static_cast<unsigned char>(each) >= 0x80; };
    for (const auto& [name, value] : at.members()) {
        if (name == "props")
            for (const auto& [property, given] : value.members())
                if (const auto text = given.text(); text && std::ranges::contains(said, property) && std::ranges::count_if(*text, letter) > 1) out.push_back(std::format("{}: \"{}\"", property, *text));
        if (value.is_object() || value.is_array()) bare_words(value, out);
    }
    for (const auto& item : at.items()) bare_words(item, out);
}
// The messages a view names: `{"tr": "<key>"}`, and `tr('<key>'` in an expression; `tr('job_' + …` names those that
// begin so, `job_*` here.
void named_words(const mlibs::json::Node& at, std::set<std::string>& out) {
    for (const auto& [name, value] : at.members()) {
        const auto text = value.text();
        if (name == "tr" && text) out.emplace(*text);
        if (name == "expr" && text)
            for (std::size_t from = text->find("tr('"); from != std::string_view::npos; from = text->find("tr('", from + 4))
                if (const std::size_t end = text->find('\'', from + 4); end != std::string_view::npos && (from == 0 || (*text)[from - 1] != 'e')) {
                    const std::size_t after = text->find_first_not_of(' ', end + 1);
                    const bool begins = after != std::string_view::npos && (*text)[after] == '+';
                    out.emplace(std::string(text->substr(from + 4, end - from - 4)) + (begins ? "*" : ""));
                }
        named_words(value, out);
    }
    for (const auto& item : at.items()) named_words(item, out);
}

constexpr auto ids = std::to_array<std::string_view>({"plugin.manifest", "plugin.activate", "plugin.guide", "plugin.operations.decided", "plugin.commands.headless", "plugin.undo.restores", "plugin.views.ids", "plugin.bar",
                                                      "plugin.words", "plugin.budget", "plugin.reload.state", "plugin.service.protocol", "plugin.author.excess", "plugin.cases"});

}  // namespace

std::vector<std::string> case_ids() { return {ids.begin(), ids.end()}; }

std::vector<std::string> capabilities(const std::filesystem::path& directory, const std::vector<Provided>& provided) {
    std::vector<std::string> out;
    const auto file = manifest_in(directory);
    if (!file) return out;
    const auto manifest = load_manifest(*file);
    if (!manifest) return out;
    // (A bar, or views alone, are a manifest and their documents: nothing of theirs runs.)
    if (manifest->tier == Tier::service || (manifest->tier == Tier::script && (!manifest->entry.empty() || !manifest->catalogs.empty()))) out.emplace_back("code");
    if (manifest->tier == Tier::service) out.emplace_back("service");
    if (manifest->has_face()) out.emplace_back("face");
    if (!manifest->bar.empty()) out.emplace_back("bar");
    if (!manifest->messages.empty()) out.emplace_back("words");
    if (!manifest->author.empty()) out.emplace_back("author");
    if (manifest->role == Role::domain) out.emplace_back("domain");
    if (cases_of(directory, manifest->name)) out.emplace_back("cases");
    if (manifest->tier != Tier::builtin) {
        Desk desk(directory, provided);
        if (agent::Subject* subject = desk.held() ? desk.plugin() : nullptr) {
            if (std::ranges::any_of(subject->operations(), [](const control::CatalogEntry& entry) { return entry.operation.effect != openas::Effect::read; }))
                out.emplace_back("writes");
            // What it keeps: a script's as its sources, a service's as the hash it gives.
            if (auto* design = subject->design(); (design && design->sources()) || (manifest->tier == Tier::service && subject->state_hash() != 0)) out.emplace_back("state");
        }
    }
    return out;
}

void declare(const PluginProbe& probe, mlibs::cts::Against who, std::source_location at) {
    const std::filesystem::path directory = probe.directory;
    const std::vector<Provided> provided = probe.provided;
    const auto file = manifest_in(directory);
    const auto manifest = file ? load_manifest(*file) : std::expected<Manifest, std::vector<mlibs::json::Problem>>(std::unexpected(std::vector<mlibs::json::Problem>{}));
    if (who.subject.empty()) who.subject = manifest ? manifest->name : mcpplibs::os::fs::utf8(directory.filename());
    const std::vector<std::string> has = capabilities(directory, provided);
    who.has = [has](std::string_view capability) { return std::ranges::contains(has, capability); };
    const std::string name = manifest ? manifest->name : std::string();
    const std::string of(contract);
    mlibs::cts::against(
        who,
        [&] {
            mlibs::cts::declare({.id = "plugin.manifest", .contract = of, .level = Level::semantic, .needs = {}, .body = [directory](Check& check) {
                                     std::size_t count = 0;
                                     const auto found = manifest_in(directory, &count);
                                     if (!check.that(found.has_value(), std::format("one manifest in {} (<name>.plugin.xdef.ts), not {}", mcpplibs::os::fs::generic_utf8(directory), count)))
                                         return;
                                     const auto read = load_manifest(*found);
                                     if (!check.that(read.has_value(), read ? std::string() : std::format("the manifest reads: {}", to_text(read.error())))) return;
                                     std::vector<std::string> named = read->catalogs;
                                     // (A service's program may be one on PATH, or have the system's ending: `plugin.activate` starts it.)
                                     if (!read->entry.empty() && read->tier != Tier::service) named.push_back(read->entry);
                                     std::ranges::copy(views_of(*read), std::back_inserter(named));
                                     for (const std::string& each : named) {
                                         std::error_code error;
                                         check.that(std::filesystem::is_regular_file(mcpplibs::os::fs::extended(directory / mcpplibs::os::fs::from_utf8(each)), error),
                                                    std::format("the manifest names `{}`, which is not in the plugin's directory", each));
                                     }
                                     check.evidence("files", std::to_string(named.size()));
                                 }},
                                at);
            mlibs::cts::declare({.id = "plugin.activate", .contract = of, .level = Level::semantic, .needs = {"code"}, .body = [directory, provided](Check& check) {
                                     Desk desk(directory, provided);
                                     if (!check.that(desk.held(), std::format("enabled and activated beside a workbench: {}", desk.why))) return;
                                     check.that(desk.entry()->state == PluginState::active, "it is active");
                                     agent::Subject* subject = desk.plugin();
                                     if (!check.that(subject != nullptr, "it serves a subject")) return;
                                     check.that(!subject->operations().empty(), "its subject serves its catalog's operations");
                                     check.evidence("subject", subject->name());
                                 }},
                                at);
            mlibs::cts::declare(
                {.id = "plugin.guide", .contract = of, .level = Level::semantic, .needs = {"code"}, .body = [directory, provided](Check& check) {
                     Desk desk(directory, provided);
                     if (!check.that(desk.held(), std::format("held: {}", desk.why))) return;
                     agent::Subject* subject = desk.plugin();
                     if (subject->operations().empty()) return check.evidence("tasks", "none: it has no operation");
                     const control::Guide guide = subject->guide();
                     check.that(!guide.about.empty(), "it says what it is (its catalog's `doc`)");
                     check.that(!guide.tasks.empty(), "it gives a task to begin with (its catalog's `tasks`)");
                     for (const control::Task& task : guide.tasks) {
                         check.that(!task.steps.empty(), std::format("the task `{}` has steps", task.name));
                         // Each task from the start, its steps in order, as they are written.
                         Desk fresh(directory, provided);
                         if (!check.that(fresh.held(), std::format("held: {}", fresh.why))) return;
                         auto person = fresh.session();
                         for (const std::string_view step : task.steps) {
                             const Reply reply = ask(*person, std::string(step));
                             if (!check.that(reply.done, std::format("the task `{}`: {} is done as it is written: {}", task.name, step, reply.text))) break;
                         }
                     }
                     check.evidence("tasks", std::to_string(guide.tasks.size()));
                 }},
                at);
            mlibs::cts::declare(
                {.id = "plugin.operations.decided", .contract = of, .level = Level::semantic, .needs = {"code"}, .body = [directory, provided](Check& check) {
                     Desk desk(directory, provided);
                     if (!check.that(desk.held(), std::format("held: {}", desk.why))) return;
                     agent::Subject* subject = desk.plugin();
                     control::Policy policy;
                     policy.cap = openas::Cap{openas::Effect::read};
                     auto reading = desk.session({openas::Kind::agent, "plugin-check", {}}, std::make_shared<const control::Access>(policy));
                     std::size_t refused = 0, read = 0;
                     for (const control::CatalogEntry& entry : subject->operations()) {
                         const std::string request = example_of(entry);
                         const Reply reply = ask(*reading, request);
                         if (entry.operation.effect == openas::Effect::read) {
                             check.that(reply.code != openas::error_code::refused, std::format("`{}` reads: an agent held to reading is answered ({})", entry.operation.name, reply.text));
                             ++read;
                         } else {
                             check.that(reply.code == openas::error_code::refused, std::format("`{}` is {}: an agent held to reading is refused (got `{}`)", entry.operation.name,
                                                                                                openas::name(entry.operation.effect), reply.code));
                             check.that(reply.ways > 0, std::format("`{}`'s refusal carries the ways out", entry.operation.name));
                             check.that(!entry.undo.empty(), std::format("`{}` changes something and says how it is taken back (its catalog's `undo`)", entry.operation.name));
                             ++refused;
                         }
                     }
                     check.evidence("decided", std::format("{} read, {} refused", read, refused));
                 }},
                at);
            mlibs::cts::declare(
                {.id = "plugin.commands.headless", .contract = of, .level = Level::semantic, .needs = {"code"}, .body = [directory, provided](Check& check) {
                     Desk desk(directory, provided);
                     if (!check.that(desk.held(), std::format("held: {}", desk.why))) return;
                     auto person = desk.session();
                     std::size_t done = 0;
                     for (const control::CatalogEntry& entry : desk.plugin()->operations()) {
                         check.that(!entry.examples.empty(), std::format("`{}` shows how it is asked (an example in its catalog)", entry.operation.name));
                         const Reply reply = ask(*person, example_of(entry));
                         if (check.that(reply.done, std::format("`{}`'s example is done headless: {}", entry.operation.name, reply.text))) ++done;
                     }
                     check.evidence("done", std::to_string(done));
                 }},
                at);
            mlibs::cts::declare(
                {.id = "plugin.undo.restores", .contract = of, .level = Level::exact, .needs = {"code", "writes"}, .body = [directory, provided](Check& check) {
                     Desk desk(directory, provided);
                     if (!check.that(desk.held(), std::format("held: {}", desk.why))) return;
                     auto person = desk.session();
                     std::size_t restored = 0;
                     for (const control::CatalogEntry& entry : desk.plugin()->operations()) {
                         if (entry.operation.effect == openas::Effect::read) continue;
                         const std::string before = desk.snapshot();
                         const Reply changed = ask(*person, example_of(entry));
                         if (!check.that(changed.done, std::format("`{}`'s example is done: {}", entry.operation.name, changed.text))) continue;
                         const Reply undone = ask(*person, R"({"op":"undo"})");
                         check.that(undone.done, std::format("`{}` is taken back by the session's `undo` (its answer's `undo`): {}", entry.operation.name, undone.text));
                         if (check.that(desk.snapshot() == before, std::format("`{}` taken back: the plugin's state and the workbench's sources byte for byte as before",
                                                                                entry.operation.name)))
                             ++restored;
                     }
                     check.evidence("restored", std::to_string(restored));
                 }},
                at);
            mlibs::cts::declare(
                {.id = "plugin.views.ids", .contract = of, .level = Level::semantic, .needs = {"face"}, .body = [directory](Check& check) {
                     const auto found = manifest_in(directory);
                     const auto read = found ? load_manifest(*found) : std::expected<Manifest, std::vector<mlibs::json::Problem>>(std::unexpected(std::vector<mlibs::json::Problem>{}));
                     if (!check.that(read.has_value(), "the manifest reads")) return;
                     registered();
                     std::size_t nodes = 0;
                     for (const std::string& view : views_of(*read)) {
                         const auto json = view_json_of(directory, view);
                         if (!check.that(json.has_value(), json ? std::string() : json.error())) continue;
                         const omui::viewdoc::ReadResult document = omui::viewdoc::read(*json, {.file = view});
                         for (const omui::viewdoc::Diagnostic& diagnostic : document.diagnostics)
                             if (diagnostic.level == omui::viewdoc::Diagnostic::Level::error || diagnostic.code == "explicit-ids")
                                 check.that(false, std::format("`{}`: {}", view, diagnostic.text(view)));
                         auto parsed = mlibs::json::Document::parse(*json, view);
                         if (!check.that(parsed.has_value(), std::format("`{}` is JSON", view))) continue;
                         std::vector<std::pair<std::string, std::string>> found_ids;
                         elements(parsed->root()["view"]["root"], "/view/root", found_ids);
                         std::set<std::string> seen;
                         for (const auto& [id, pointer] : found_ids) {
                             ++nodes;
                             check.that(!id.empty(), std::format("`{}` {}: a node of an interface has an explicit id", view, pointer));
                             if (!id.empty() && id != "{key}") check.that(seen.insert(id).second, std::format("`{}` {}: the id `{}` is there twice", view, pointer, id));
                         }
                     }
                     check.evidence("nodes", std::to_string(nodes));
                 }},
                at);
            mlibs::cts::declare(
                {.id = "plugin.bar", .contract = of, .level = Level::semantic, .needs = {"bar"}, .body = [directory](Check& check) {
                     const auto found = manifest_in(directory);
                     const auto read = found ? load_manifest(*found) : std::expected<Manifest, std::vector<mlibs::json::Problem>>(std::unexpected(std::vector<mlibs::json::Problem>{}));
                     if (!check.that(read.has_value(), "the manifest reads")) return;
                     registered();
                     const auto json = view_json_of(directory, read->bar);
                     if (!check.that(json.has_value(), json ? std::string() : json.error())) return;
                     omui::viewdoc::PlacedOptions window;
                     window.load.file = read->bar;
                     window.models.emplace(bar_models.begin(), bar_models.end());
                     window.load.provide = [](std::string_view name) { return std::ranges::contains(bar_given, name) ? std::optional(omui::signal<omui::Value>({})) : std::nullopt; };
                     for (const omui::viewdoc::Diagnostic& wrong : omui::viewdoc::not_placeable(*json, window)) check.that(false, wrong.text(read->bar));
                     // What it places of the window's own, each once; any other slot stays empty.
                     std::size_t placed = 0;
                     for (const std::string_view place : bar_places) placed += json->contains(std::format("\"slot\":\"{}\"", place));
                     check.evidence("placed", std::to_string(placed));
                 }},
                at);
            mlibs::cts::declare(
                {.id = "plugin.words", .contract = of, .level = Level::semantic, .needs = {"words"}, .body = [directory](Check& check) {
                     const auto found = manifest_in(directory);
                     const auto read = found ? load_manifest(*found) : std::expected<Manifest, std::vector<mlibs::json::Problem>>(std::unexpected(std::vector<mlibs::json::Problem>{}));
                     if (!check.that(read.has_value(), "the manifest reads")) return;
                     registered();
                     const auto& english = read->messages.at("en");
                     for (const auto& [language, messages] : read->messages)
                         for (const auto& [key, message] : english) check.that(messages.contains(key), std::format("`{}` says `{}` too", language, key));
                     std::size_t named = 0;
                     for (const std::string& view : views_of(*read)) {
                         const auto json = view_json_of(directory, view);
                         const auto parsed = json ? mlibs::json::Document::parse(*json, view) : std::expected<mlibs::json::Document, mlibs::json::Problem>(std::unexpect);
                         if (!check.that(parsed.has_value(), std::format("`{}` reads", view))) continue;
                         std::vector<std::string> bare;
                         bare_words(parsed->root(), bare);
                         for (const std::string& one : bare) check.that(false, std::format("`{}` says {} in one language: a message of `contributes.messages`, `{{ tr: \"{}.<key>\" }}`", view, one, read->name));
                         std::set<std::string> keys;
                         named_words(parsed->root(), keys);
                         const std::string own = read->name + ".";
                         for (const std::string& key : keys)
                             if (key.starts_with(own)) {
                                 const std::string_view name = std::string_view(key).substr(own.size());
                                 const bool there = name.ends_with('*') ? std::ranges::any_of(english, [&](const auto& each) { return each.first.starts_with(name.substr(0, name.size() - 1)); })
                                                                        : english.contains(std::string(name));
                                 ++named, check.that(there, std::format("`{}` names `{}`, which the plugin's words have", view, key));
                             }
                     }
                     check.evidence("messages", std::to_string(english.size()));
                     check.evidence("languages", std::to_string(read->messages.size()));
                     check.evidence("named", std::to_string(named));
                 }},
                at);
            mlibs::cts::declare(
                {.id = "plugin.budget", .contract = of, .level = Level::tolerance, .needs = {"code"}, .body = [directory, provided](Check& check) {
                     Desk desk(directory, provided);
                     if (!check.that(desk.held(), std::format("held: {}", desk.why))) return;
                     auto person = desk.session();
                     const ScriptLimits host{};
                     const auto given = desk.entry()->manifest.time_budget;
                     const double time = static_cast<double>((given.count() > 0 ? given : host.time).count());
                     // Whatever else the machine does only adds to a call: an operation's shortest is its own cost, and
                     // the plugin's the longest of those. Each example is asked once, one over the budget again.
                     std::map<std::string, double, std::less<>> own;
                     for (int round = 0; round < 12; ++round)
                         for (const control::CatalogEntry& example : desk.plugin()->operations()) {
                             const auto known = own.find(example.operation.name);
                             if (known != own.end() && known->second * 1000 <= time) continue;
                             const double before = desk.entry()->usage.seconds;
                             (void)ask(*person, example_of(example));
                             const double took = desk.entry()->usage.seconds - before;
                             if (known == own.end()) own.emplace(example.operation.name, took);
                             else known->second = std::min(known->second, took);
                         }
                     const PluginEntry& entry = *desk.entry();
                     const auto longest = std::ranges::max_element(own, {}, [](const auto& one) { return one.second; });
                     const std::size_t memory = entry.manifest.memory_budget > 0 ? entry.manifest.memory_budget : host.memory_bytes;
                     check.that(entry.usage.calls > 0, "its examples were asked");
                     if (longest != own.end())
                         check.that(longest->second * 1000 <= time, std::format("its longest call, `{}` in {:.3f} ms, within its budget of {} ms", longest->first, longest->second * 1000, time));
                     check.that(entry.usage.memory <= memory, std::format("its runtime's memory, {} bytes, within its budget of {}", entry.usage.memory, memory));
                     check.evidence("longest_ms", std::format("{:.3f}", longest == own.end() ? 0.0 : longest->second * 1000));
                     check.evidence("memory_bytes", std::to_string(entry.usage.memory));
                 }},
                at);
            mlibs::cts::declare(
                {.id = "plugin.reload.state", .contract = of, .level = Level::exact, .needs = {"code", "state"}, .body = [directory, provided](Check& check) {
                     Desk desk(directory, provided);
                     if (!check.that(desk.held(), std::format("held: {}", desk.why))) return;
                     {
                         auto person = desk.session();
                         for (const control::CatalogEntry& entry : desk.plugin()->operations())
                             if (entry.operation.effect != openas::Effect::read) {
                                 (void)ask(*person, example_of(entry));
                                 break;
                             }
                     }
                     const std::string before = desk.snapshot();
                     const auto reloaded = desk.host->reload(desk.name);
                     if (!check.that(reloaded.has_value(), std::format("it reloads: {}", reloaded ? std::string() : reloaded.error()))) return;
                     desk.meet();
                     check.that(desk.plugin() != nullptr && desk.snapshot() == before, "reloaded, its state is the one before byte for byte");
                 }},
                at);
            mlibs::cts::declare(
                {.id = "plugin.service.protocol", .contract = of, .level = Level::semantic, .needs = {"service"}, .body = [directory, provided](Check& check) {
                     // Its program alone, sent what no host would send: each request is answered and ended, and it serves on.
                     Desk desk(directory, provided);
                     if (!check.that(desk.held(), std::format("held: {}", desk.why))) return;
                     const auto launch = desk.host->launch_of(desk.name);
                     if (!check.that(launch.has_value(), launch ? std::string() : launch.error())) return;
                     Service service(*launch, {});
                     service.start();
                     for (const std::string_view request : {R"({"op":"nothing.there"})", R"({"op":"tree","subject":"nobody"})", R"({"op":"subjects","at":[1,{"a":null}],"text":"\u0000\n\"é"})"}) {
                         const Reply said = ask(service, request);
                         check.that(said.done || !said.code.empty(), std::format("`{}` is answered, done or an error: {}", request, said.text));
                     }
                     check.that(ask(service, R"({"op":"subjects"})").data.contains(desk.plugin()->name()), "it serves on, naming its subject");
                     check.that(service.ends() == 0, std::format("its program did not end: {}", service.why()));
                     service.stop();
                 }},
                at);
            mlibs::cts::declare(
                {.id = "plugin.author.excess", .contract = of, .level = Level::semantic, .needs = {"code", "author"}, .body = [directory, provided](Check& check) {
                     Desk desk(directory, provided);
                     if (!check.that(desk.held(), std::format("held: {}", desk.why))) return;
                     const auto author = openas::parse(desk.entry()->manifest.author);
                     if (!check.that(author.has_value(), "its author is an actor")) return;
                     const bool person_wrote = author->kind == openas::Kind::person;
                     desk.levels->agents[openas::short_form(*author)] = control::Level::observe;
                     auto person = desk.session();
                     std::size_t refused = 0;
                     for (const control::CatalogEntry& entry : desk.plugin()->operations()) {
                         const Reply reply = ask(*person, example_of(entry));
                         if (entry.operation.effect == openas::Effect::read || person_wrote) {
                             check.that(reply.code != openas::error_code::refused, std::format("`{}` is within its author's level: it runs ({})", entry.operation.name, reply.text));
                             continue;
                         }
                         const bool said = reply.code == openas::error_code::refused && reply.text.contains(openas::short_form(*author)) && reply.ways > 0;
                         if (check.that(said, std::format("`{}` ({}) is beyond its author at observe: refused, naming its author, with the ways out (got `{}`: {})",
                                                          entry.operation.name, openas::name(entry.operation.effect), reply.code, reply.text)))
                             ++refused;
                     }
                     check.evidence("refused", std::to_string(refused));
                 }},
                at);
            mlibs::cts::declare(
                {.id = "plugin.cases", .contract = of, .level = Level::semantic, .needs = {"code", "cases"}, .body = [directory, provided, name](Check& check) {
                     const auto file = cases_of(directory, name);
                     if (!check.that(file.has_value(), "its cases are there")) return;
                     const auto read = load_cases(*file);
                     if (!check.that(read.has_value(), read ? std::string() : std::format("its cases read: {}", to_text(read.error())))) return;
                     std::size_t steps = 0;
                     for (const PluginCase& each : read->cases) {
                         Desk desk(directory, provided);
                         if (!check.that(desk.held(), std::format("held: {}", desk.why))) return;
                         auto person = desk.session();
                         for (std::size_t index = 0; index < each.steps.size(); ++index) {
                             const CaseStep& step = each.steps[index];
                             const Reply reply = ask(*person, step.ask);
                             const std::string where = std::format("`{}` step {}", each.name, index + 1);
                             if (!step.fails.empty()) {
                                 check.that(reply.code == step.fails, std::format("{} fails `{}` (got `{}`: {})", where, step.fails, reply.code, reply.text));
                             } else {
                                 check.that(reply.done, std::format("{} is done: {}", where, reply.text));
                                 if (!step.gives.empty()) check.that(holds(reply.data, step.gives), std::format("{} gives {} (got {})", where, step.gives, reply.data));
                             }
                             ++steps;
                         }
                     }
                     check.evidence("steps", std::to_string(steps));
                 }},
                at);
        },
        at);
    // Its files as a design (the dev session's `plugin` subject): the design suite on a copy, writing its cases — or,
    // without them, its entry — with a line more, which still loads.
    if (manifest && manifest->tier == Tier::script) {
        const auto cases = cases_of(directory, manifest->name);
        // Its cases; without them its code, else what it shows.
        const std::string path = cases ? mcpplibs::os::fs::generic_utf8(cases->filename()) : !manifest->entry.empty() ? manifest->entry : !manifest->bar.empty() ? manifest->bar : manifest->editors.empty() ? std::string() : manifest->editors.front().view;
        const std::string text = mcpplibs::os::fs::read(directory / mcpplibs::os::fs::from_utf8(path)).value_or("");
        agent::cts::DesignProbe files{.make = [directory, provided]() -> std::unique_ptr<agent::DesignSubject> { return std::make_unique<HostedDesign>(directory, true, provided); },
                                      .address = path,
                                      .property = "text",
                                      .value = agent::json_text(text + "\n// a line more\n"),
                                      .picture = {},
                                      .x = 0,
                                      .y = 0,
                                      .time = 0,
                                      .drawn = {}};
        agent::cts::declare_design(files, {.subject = who.subject + ".files", .has = {}, .required = {}}, at);
    }
    // A domain's design, through the design suite: the node, property and value its cases name.
    if (manifest && manifest->role == Role::domain) {
        agent::cts::DesignProbe design{.make = [directory, provided]() -> std::unique_ptr<agent::DesignSubject> { return std::make_unique<HostedDesign>(directory, false, provided); }};
        if (const auto cases = cases_of(directory, manifest->name))
            if (const auto read = load_cases(*cases)) {
                design.address = read->address;
                design.property = read->property;
                design.value = read->value;
            }
        agent::cts::declare_design(design, {.subject = who.subject, .has = {}, .required = {}}, at);
    }
}

mlibs::cts::Tally check(const std::filesystem::path& directory, std::vector<Provided> provided) {
    return mlibs::cts::tally([&] { declare({.directory = directory, .provided = std::move(provided)}); });
}

std::string report(const mlibs::cts::Tally& tally, const std::filesystem::path& directory) {
    std::string out;
    std::string plugin;
    for (const mlibs::cts::Tally::Entry& entry : tally.cases) {
        if (plugin.empty()) plugin = entry.subject;  // the plugin's own cases come first
        std::string failures, missing, evidence;
        for (const mlibs::cts::Failure& failure : entry.failures)
            failures += std::format("{}{{\"where\":{},\"why\":{}}}", failures.empty() ? "" : ",", agent::json_text(failure.where), agent::json_text(failure.why));
        for (const std::string& lacked : entry.missing) missing += std::format("{}{}", missing.empty() ? "" : ",", agent::json_text(lacked));
        for (const auto& [kind, value] : entry.evidence) evidence += std::format("{}{}:{}", evidence.empty() ? "" : ",", agent::json_text(kind), agent::json_text(value));
        out += std::format(R"({{"case":{},"status":{},"level":{},"failures":[{}],"missing":[{}],"evidence":{{{}}}}})", agent::json_text(entry.id),
                           agent::json_text(mlibs::cts::name(entry.status)), agent::json_text(mlibs::cts::name(entry.level)), failures, missing, evidence)
             + "\n";
    }
    out += std::format(R"({{"plugin":{},"directory":{},"passed":{},"failed":{},"unsupported":{}}})", agent::json_text(plugin),
                       agent::json_text(mcpplibs::os::fs::generic_utf8(directory)), tally.count(mlibs::cts::Status::passed), tally.count(mlibs::cts::Status::failed),
                       tally.count(mlibs::cts::Status::unsupported))
           + "\n";
    return out;
}

bool passed(std::string_view report) {
    const bool timed = !mcpplibs::os::env::get("OMUI_BENCH").value_or("").empty();
    std::size_t told = 0;
    for (const auto part : std::views::split(report, '\n')) {
        const std::string_view line(part.begin(), part.end());
        if (!line.contains(R"("status":)")) continue;
        ++told;
        if (!line.contains(R"("status":"failed")")) continue;
        const bool late_alone = line.contains(R"("case":"plugin.budget")") && line.contains("its longest call") && !line.contains("its runtime's memory");
        if (timed || !late_alone) return false;
    }
    return told > 0;
}

}  // namespace mstudio::plugin::cts
