// mstudio:host (host.cppm): plugins found, enabled, activated by events, built in or scripted.
module mstudio;

import std;
import openas;
import meng.agent;
import meng.agent.control;
import mlibs.hash;
import mlibs.json;
import mlibs.ops;
import mlibs.log;
import mlibs.trace;
import mcpplibs.os;
import mlibs.project;

namespace mstudio {

namespace {

namespace control = meng::agent::control;

constexpr std::string_view manifest_suffix = ".plugin.xdef";

// A catalog read at run time (a script plugin's), owning what its entries' views look at.
struct OwnedCatalog {
    std::deque<std::string> words;
    std::deque<std::vector<control::Parameter>> parameters;
    std::deque<std::vector<std::string_view>> lists;  // each operation's examples, each task's steps, what each rule applies to
    std::vector<control::CatalogEntry> entries;
    std::string_view about;
    std::vector<control::Task> tasks;
    std::vector<control::Rule> rules;

    std::string_view keep(std::string text) { return words.emplace_back(std::move(text)); }
    std::span<const std::string_view> keep(const std::vector<std::string>& texts) {
        auto& list = lists.emplace_back();
        for (const std::string& text : texts) list.push_back(keep(text));
        return list;
    }
    // What it tells an agent that knows nothing of it (D-186): what it is, the tasks to begin with, its rules.
    [[nodiscard]] control::Guide guide() const noexcept { return {.about = about, .tasks = tasks, .rules = rules}; }

    explicit OwnedCatalog(const mlibs::ops::Catalog& catalog) {
        for (const mlibs::ops::Operation& operation : catalog.operations) {
            auto& parameter_list = parameters.emplace_back();
            for (const mlibs::ops::OpParameter& parameter : operation.parameters) {
                std::string values;
                for (const std::string& value : parameter.values) values += std::format("{}{}", values.empty() ? "" : " ", value);
                parameter_list.push_back({.name = keep(parameter.name), .type = keep(parameter.type), .doc = keep(parameter.doc), .optional = parameter.optional,
                                          .values = keep(std::move(values))});
            }
            std::string keywords;
            for (const std::string& keyword : operation.keywords) keywords += std::format("{}{}", keywords.empty() ? "" : " ", keyword);
            entries.push_back({.operation = {.name = keep(operation.name), .effect = openas::parse_effect(operation.effect).value_or(openas::Effect::external), .person = operation.person},
                               .summary = keep(operation.summary),
                               .parameters = parameter_list,
                               .result = keep(operation.result),
                               .undo = keep(operation.undo),
                               .undoable = operation.undoable,
                               .examples = keep(operation.examples),
                               .keywords = keep(std::move(keywords))});
        }
        about = keep(catalog.doc);
        for (const mlibs::ops::Task& task : catalog.tasks)
            tasks.push_back({.name = keep(task.name), .summary = keep(task.summary), .steps = keep(task.steps), .doc = keep(task.doc)});
        for (const mlibs::ops::Rule& rule : catalog.rules)
            rules.push_back({.name = keep(rule.name), .summary = keep(rule.summary), .why = keep(rule.why), .applies = keep(rule.applies), .check = keep(rule.check),
                             .bad = keep(rule.bad), .good = keep(rule.good)});
    }
};

// What bounds a script plugin's operations beyond its manifest: its author, and the host's bound of authors (read
// at each call: a person may raise or lower an agent's level while it runs).
struct Authored {
    const PluginEntry* entry = nullptr;  // its author as it is now: an edit through its design makes another
    const std::function<openas::Cap(const openas::Actor&)>* cap = nullptr;
    // Why an operation of this effect is beyond its author, or nothing when it is not.
    [[nodiscard]] std::optional<std::string> beyond(std::string_view plugin, std::string_view operation, openas::Effect effect) const {
        const auto author = entry && !entry->author().empty() ? openas::parse(entry->author()) : std::nullopt;
        if (!author || !cap || !*cap) return std::nullopt;
        const openas::Cap most = (*cap)(*author);
        if (most.allows(effect)) return std::nullopt;
        return std::format("`{}` is {}, and `{}` was written by {}, who may do {} without asking: a plugin does no more than its author may", operation,
                           openas::name(effect), plugin, openas::short_form(*author), most.effect ? std::format("up to {}", openas::name(*most.effect)) : std::string("nothing"));
    }
};

// The most a plugin's requests may do: the highest effect its manifest declares, narrowed by what its author may.
openas::Effect most_of(const Manifest& plugin, const std::function<openas::Cap(const openas::Actor&)>& author_cap) {
    openas::Effect most = openas::Effect::read;
    for (const std::string& effect : plugin.effects)
        if (const auto parsed = openas::parse_effect(effect)) most = std::max(most, *parsed);
    const auto author = plugin.author.empty() ? std::nullopt : openas::parse(plugin.author);
    if (author && author_cap) most = std::min(most, author_cap(*author).effect.value_or(openas::Effect::read));
    return most;
}
// Who a plugin is where it acts: a program of its name, whatever its manifest says of who wrote it.
openas::Actor actor_of(const Manifest& plugin) { return {openas::Kind::program, plugin.name, {}}; }

// What a script is answered: `{"data":…}` or `{"error":{"code","text"}}`, its answer waited for a moment where it comes
// later.
std::string answered_to(meng::agent::Session& session, std::string_view request) {
    const meng::agent::Answered answered = meng::agent::answer_to(session, request, std::chrono::milliseconds(250));
    std::string data = "null";
    for (const std::string& record : std::views::reverse(answered.records)) {
        const auto read = mlibs::json::Document::parse(record, "record");
        if (!read) continue;
        const auto root = read->root();
        if (root["kind"].text() == "error")
            return std::format(R"({{"error":{{"code":{},"text":{}}}}})", meng::agent::json_text(root["code"].text().value_or("")), meng::agent::json_text(root["text"].text().value_or("")));
        if (root["kind"].text() == "data") data = root["data"].dump();
    }
    if (!answered.finished) return std::format(R"({{"error":{{"code":{},"text":"it was not answered within 250 ms"}}}})", meng::agent::json_text(openas::error_code::failed));
    return std::format(R"({{"data":{}}})", data);
}

// Whose request a plugin's code is answering while it runs: what it asks then is that asker's (`Request::delegate`).
// Outside one — its start, a facet of its design — what it asks is its own.
struct Serving {
    const meng::agent::Request* request = nullptr;
    bool facet = false;  // a facet of its design is asked: it only reads
};

// A script plugin's operations as a subject: named as its catalog's product, each operation its code's. What it
// keeps (`state`) is its sources; what it designs (`design`) its structure and properties. Both facets are its own,
// inherited privately: reached through `design()` and `sources()`, which say whether this plugin has them.
class ScriptSubject final : public meng::agent::Subject, private meng::agent::Design, private meng::agent::Sources {
public:
    ScriptSubject(std::string name, std::string plugin, std::unique_ptr<OwnedCatalog> catalog, std::unique_ptr<ScriptContext> script, PluginUsage* usage, Authored authored,
                  std::shared_ptr<Serving> serving)
        : name_(std::move(name)), plugin_(std::move(plugin)), catalog_(std::move(catalog)), script_(std::move(script)), usage_(usage), authored_(std::move(authored)), serving_(std::move(serving)),
          keeps_(script_->keeps_state()), designs_(script_->designs()) {}
    std::string_view name() const noexcept override { return name_; }
    std::string_view interface_name() const noexcept override { return "mstudio.script@1"; }
    [[nodiscard]] std::size_t memory() const { return script_->memory(); }
    [[nodiscard]] ScriptContext& script() noexcept { return *script_; }
    meng::agent::Capabilities capabilities() const noexcept override { return {.observation = true, .control = true}; }
    std::span<const control::CatalogEntry> operations() const noexcept override { return catalog_->entries; }
    control::Guide guide() const noexcept override { return catalog_->guide(); }
    // Its state's hash: worked out again only after something may have changed it (an operation, a restore), not
    // each time it is asked (a window asks a few times a second).
    std::uint64_t state_hash() const override {
        if (!keeps_) return 0;
        if (!hashed_) {
            const auto saved = script_->save();
            hashed_ = saved ? mlibs::hash::Fnv1a{}.str(*saved).value() : 0;
        }
        return *hashed_;
    }
    void operate(std::string_view operation, const meng::agent::Request& request, meng::agent::Answer& answer) override {
        const Timed timed(usage_, operation, answer);
        const auto entry = std::ranges::find(catalog_->entries, operation, [](const control::CatalogEntry& each) { return each.operation.name; });
        const openas::Effect effect = entry == catalog_->entries.end() ? openas::Effect::external : entry->operation.effect;
        if (const auto why = authored_.beyond(plugin_, operation, effect))
            return answer.fail(openas::error_code::refused, *why, openas::exit_code::failed,
                               std::format("[{},{}]", meng::agent::way_out(std::format("what `{}` does, each operation with its effect: those within its author's level run", name_),
                                                                           std::format(R"({{"op":"describe","subject":{}}})", meng::agent::json_text(name_))),
                                           meng::agent::way_out("the agents' levels, which a person may raise (`workbench.policy.set`)", R"({"op":"workbench.policy.get"})")));
        hashed_.reset();
        auto result = [&] {
            const Serving before = std::exchange(*serving_, {.request = &request, .facet = false});
            auto called = script_->call(operation, request.document ? request.document->root().dump() : std::string("{}"));
            *serving_ = before;
            return called;
        }();
        if (!result) return answer.fail(openas::error_code::failed, std::format("`{}` threw: {}", operation, result.error()));
        // What it changed, and the request that takes it back, as it says them.
        if (auto said = mlibs::json::Document::parse(*result, "answer"); said && said->root().is_object()) {
            const auto root = said->root();
            for (const auto& change : root["changed"].items())
                answer.changed(change["at"].text().value_or(""), change["property"].text().value_or(""), change["kind"].text().value_or("set"),
                               change["value"] ? change["value"].dump() : std::string());
            if (root["undo"].is_object() || root["undo"].is_array()) {
                if (root["changed"].size() == 0) answer.changed("", "", "set");
                answer.undo(root["undo"].dump());
            }
        }
        answer.data(*result);
        answer.result();
    }
    meng::agent::Design* design() noexcept override { return keeps_ || designs_ ? this : nullptr; }

    // Its design (meng.agent.design@1): its catalog; its state as its sources; its structure and properties.
    meng::agent::Facets facets() const noexcept override {
        return {.sources = keeps_, .operations = true, .structure = designs_, .properties = designs_, .preview = false, .time = false};
    }
    meng::agent::Sources* sources() noexcept override { return keeps_ ? this : nullptr; }
    std::expected<std::vector<meng::agent::DesignNode>, std::string> children(std::string_view address) override {
        auto said = asked("children", address);
        if (!said) return std::unexpected(said.error());
        std::vector<meng::agent::DesignNode> out;
        for (const auto& node : said->root().items())
            out.push_back({.address = node["address"].text().value_or(""), .kind = node["kind"].text().value_or(""), .label = node["label"].text().value_or(""),
                           .children = static_cast<std::size_t>(node["children"].integer().value_or(0))});
        return out;
    }
    std::vector<meng::agent::NodeKind> kinds() const override {
        std::vector<meng::agent::NodeKind> out;
        if (!designs_) return out;
        auto said = const_cast<ScriptSubject*>(this)->asked("kinds", "");
        if (!said) return out;
        const auto request = [](const mlibs::json::Node& node) { return node.is_object() ? node.dump() : std::string(); };
        for (const auto& kind : said->root().items())
            out.push_back({.kind = kind["kind"].text().value_or(""), .summary = kind["summary"].text().value_or(""), .insert = request(kind["insert"]),
                           .remove = request(kind["remove"]), .move = request(kind["move"]), .duplicate = request(kind["duplicate"])});
        return out;
    }
    std::expected<std::vector<meng::agent::DesignProperty>, std::string> properties(std::string_view address) override {
        auto said = asked("properties", address);
        if (!said) return std::unexpected(said.error());
        std::vector<meng::agent::DesignProperty> out;
        for (const auto& property : said->root().items()) {
            std::string words;  // of `values`, the contract's list
            for (const auto& word : property["values"].items()) words += (words.empty() ? "" : " ") + word.text().value_or("");
            const std::string type = property["type"].text().value_or("json");
            const auto parsed = meng::agent::parse_value_type(type);
            if (!parsed) return std::unexpected(std::format("`{}`'s property `{}` is of the type `{}`, which meng.agent.design@1 has not", address,
                                                            property["name"].text().value_or(""), type));
            out.push_back({.name = property["name"].text().value_or(""),
                           .type = *parsed,
                           .value = property["value"] ? property["value"].dump() : std::string("null"),
                           .values = std::move(words),
                           .unit = property["unit"].text().value_or(""),
                           .minimum = property["minimum"].number(),
                           .maximum = property["maximum"].number(),
                           .animatable = property["animatable"].boolean().value_or(false),
                           .optional = property["optional"].boolean().value_or(false),
                           .write = property["write"].is_object() ? property["write"].dump() : std::string(),
                           .computed = {},
                           .fallback = property["fallback"] ? property["fallback"].dump() : std::string()});
        }
        return out;
    }

    // Its state as one text, `<plugin>.state.json`: what a design's history and an undo put back.
    std::map<std::string, std::string> texts() override {
        std::map<std::string, std::string> out;
        if (auto saved = script_->save()) out.emplace(state_path(), std::move(*saved));
        return out;
    }
    std::expected<std::string, std::string> apply(const std::map<std::string, std::string>& texts, Reason) override {
        const auto found = texts.find(state_path());
        if (found == texts.end()) return std::unexpected(std::format("`{}`'s sources are one text, {}", plugin_, state_path()));
        hashed_.reset();
        if (auto restored = script_->restore(found->second); !restored) return std::unexpected(std::format("`{}` could not take its state back: {}", plugin_, restored.error()));
        return std::string(R"({"state":"restored"})");
    }
    std::string state() override {
        auto saved = script_->save();
        return saved ? std::format("{:016x}", mlibs::hash::Fnv1a{}.str(*saved).value()) : std::string();
    }

    // A call of a plugin's operation, timed into its usage and a trace span (`studio.plugin`).
    struct Timed {
        Timed(PluginUsage* usage, std::string_view operation, const meng::agent::Answer& answer)
            : usage(usage), answer(answer), span(mlibs::trace::intern(operation), "studio.plugin"), began(std::chrono::steady_clock::now()) {}
        ~Timed() {
            const double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - began).count();
            ++usage->calls;
            if (answer.finished() && !answer.code().empty()) ++usage->failures;
            usage->seconds += seconds;
            usage->longest = std::max(usage->longest, seconds);
        }
        Timed(const Timed&) = delete;
        Timed& operator=(const Timed&) = delete;
        PluginUsage* usage;
        const meng::agent::Answer& answer;
        mlibs::trace::Span span;
        std::chrono::steady_clock::time_point began;
    };

private:
    std::string state_path() const { return std::format("{}.state.json", plugin_); }
    // A facet of its design asked of its code, with an address: what it answered, read.
    std::expected<mlibs::json::Document, std::string> asked(std::string_view facet, std::string_view address) {
        if (!designs_) return std::unexpected(std::format("`{}` has no design: design({{ children, properties }}) gives it", plugin_));
        const Serving before = std::exchange(*serving_, {.request = nullptr, .facet = true});
        auto said = script_->design(facet, meng::agent::json_text(address));
        *serving_ = before;
        if (!said) return std::unexpected(std::format("`{}`'s {}: {}", plugin_, facet, said.error()));
        auto read = mlibs::json::Document::parse(*said, std::string(facet));
        if (!read) return std::unexpected(std::format("`{}`'s {} gave no JSON: {}", plugin_, facet, read.error().message));
        if (!read->root().is_array()) return std::unexpected(std::format("`{}`'s {} gives a list", plugin_, facet));
        return std::move(*read);
    }

    std::string name_, plugin_;
    std::unique_ptr<OwnedCatalog> catalog_;
    std::unique_ptr<ScriptContext> script_;
    PluginUsage* usage_;
    Authored authored_;
    std::shared_ptr<Serving> serving_;
    bool keeps_ = false, designs_ = false;
    mutable std::optional<std::uint64_t> hashed_;
};

// A service plugin's operations as a subject: its program's own (meng.agent's proxy over its streams), bounded by its
// author as a script's are.
class ServiceSubject final : public meng::agent::Subject {
public:
    ServiceSubject(std::string plugin, std::unique_ptr<OwnedCatalog> catalog, Service& service, meng::agent::ProxyOptions options, Authored authored)
        : plugin_(std::move(plugin)), catalog_(std::move(catalog)), authored_(std::move(authored)), proxy_(service, [&] {
              options.operations = catalog_->entries;
              return std::move(options);
          }()) {}
    [[nodiscard]] meng::agent::ProxySubject& proxy() noexcept { return proxy_; }
    std::string_view name() const noexcept override { return proxy_.name(); }
    std::string_view interface_name() const noexcept override { return proxy_.interface_name(); }
    meng::agent::Capabilities capabilities() const noexcept override { return proxy_.capabilities(); }
    std::span<const control::CatalogEntry> operations() const noexcept override { return catalog_->entries; }
    control::Guide guide() const noexcept override { return catalog_->guide(); }
    std::uint64_t state_hash() const override { return proxy_.state_hash(); }
    void operate(std::string_view operation, const meng::agent::Request& request, meng::agent::Answer& answer) override {
        const auto entry = std::ranges::find(catalog_->entries, operation, [](const control::CatalogEntry& each) { return each.operation.name; });
        const openas::Effect effect = entry == catalog_->entries.end() ? openas::Effect::external : entry->operation.effect;
        if (const auto why = authored_.beyond(plugin_, operation, effect))
            return answer.fail(openas::error_code::refused, *why, openas::exit_code::failed,
                               std::format("[{}]", meng::agent::way_out("the agents' levels, which a person may raise (`workbench.policy.set`)", R"({"op":"workbench.policy.get"})")));
        proxy_.operate(operation, request, answer);
    }
    void poll() override { proxy_.poll(); }
    meng::agent::Design* design() noexcept override { return proxy_.design(); }

private:
    std::string plugin_;
    std::unique_ptr<OwnedCatalog> catalog_;
    Authored authored_;
    meng::agent::ProxySubject proxy_;
};

// A plugin's subject as the host serves it: the same one across its reloads — what a session holds stays
// valid — each request given to the code active now, or answered that it is not active.
class Stable final : public meng::agent::Subject {
public:
    explicit Stable(std::string plugin) : plugin_(std::move(plugin)) {}
    void hold(meng::agent::Subject* inner) {
        inner_ = inner;
        if (inner) name_ = std::string(inner->name());
    }
    std::string_view name() const noexcept override { return name_.empty() ? std::string_view(plugin_) : std::string_view(name_); }
    std::string_view interface_name() const noexcept override { return inner_ ? inner_->interface_name() : std::string_view("mstudio.script@1"); }
    meng::agent::Capabilities capabilities() const noexcept override { return inner_ ? inner_->capabilities() : meng::agent::Capabilities{.observation = true, .control = true}; }
    std::span<const control::CatalogEntry> operations() const noexcept override { return inner_ ? inner_->operations() : std::span<const control::CatalogEntry>{}; }
    control::Guide guide() const noexcept override { return inner_ ? inner_->guide() : control::Guide{}; }
    std::uint64_t state_hash() const override { return inner_ ? inner_->state_hash() : 0; }
    void operate(std::string_view operation, const meng::agent::Request& request, meng::agent::Answer& answer) override {
        if (!inner_) return answer.fail(openas::error_code::failed, std::format("`{}` is not active: enable it (workbench.plugin.enable)", plugin_));
        inner_->operate(operation, request, answer);
    }
    void poll() override {
        if (inner_) inner_->poll();
    }
    meng::agent::Design* design() noexcept override { return inner_ ? inner_->design() : nullptr; }

private:
    std::string plugin_, name_;
    meng::agent::Subject* inner_ = nullptr;
};

// A built-in plugin's subject as the host serves it: the same in every way, each operation's call timed into the
// plugin's usage and traced. Its design is its own (what `tree`, `props` and the rest read).
class Measured final : public meng::agent::Subject {
public:
    Measured(meng::agent::Subject& inner, PluginUsage* usage) : inner_(inner), usage_(usage) {}
    std::string_view name() const noexcept override { return inner_.name(); }
    std::string_view interface_name() const noexcept override { return inner_.interface_name(); }
    meng::agent::Capabilities capabilities() const noexcept override { return inner_.capabilities(); }
    std::span<const control::CatalogEntry> operations() const noexcept override { return inner_.operations(); }
    std::string_view listing() const noexcept override { return inner_.listing(); }
    control::Guide guide() const noexcept override { return inner_.guide(); }
    std::vector<meng::agent::Term> terms() const override { return inner_.terms(); }
    std::string recorded_at() const override { return inner_.recorded_at(); }
    std::uint64_t state_hash() const override { return inner_.state_hash(); }
    void operate(std::string_view operation, const meng::agent::Request& request, meng::agent::Answer& answer) override {
        const ScriptSubject::Timed timed(usage_, operation, answer);
        inner_.operate(operation, request, answer);
    }
    void poll() override { inner_.poll(); }
    meng::agent::Design* design() noexcept override { return inner_.design(); }

private:
    meng::agent::Subject& inner_;
    PluginUsage* usage_;
};

std::string read_text(const std::filesystem::path& file) { return mcpplibs::os::fs::read(file).value_or(""); }

}  // namespace

std::string_view state_name(PluginState state) noexcept {
    switch (state) {
        case PluginState::found: return "found";
        case PluginState::enabled: return "enabled";
        case PluginState::active: return "active";
        case PluginState::refused: return "refused";
        case PluginState::failed: return "failed";
    }
    return "found";
}

struct PluginHost::Impl {
    struct Held {
        PluginEntry entry;
        Builtin make;
        std::filesystem::path manifest_file;
        std::unique_ptr<Plugin> builtin;          // active, built in
        std::vector<std::unique_ptr<Measured>> served;  // its subjects as served: each call timed
        std::unique_ptr<ScriptSubject> script;    // active, a script
        std::unique_ptr<Service> service;         // active, a program of its own
        std::unique_ptr<ServiceSubject> served_by_service;  // (its session's: it goes first)
        std::unique_ptr<Stable> stable;           // a script's or a service's subject as served: the same across reloads
        std::optional<std::string> kept;          // a script's state, saved across a reload
        bool reloading = false;                   // stopped to start again: its state goes over, not to the file
        bool interrupted = false;                 // stopped by a reload of what it requires, and not serving again yet
        std::uint64_t written = 0, resting = 0;   // its state as its file has it, and as the last look found it (hashes)
    };
    HostOptions options;
    std::vector<std::unique_ptr<Held>> held;
    std::vector<std::function<void(std::string_view, const PluginEntry&)>> listeners;

    Held* find(std::string_view name) {
        for (auto& one : held)
            if (one->entry.manifest.name == name) return one.get();
        return nullptr;
    }
    void tell(std::string_view what, const Held& one) const {
        const std::string category = std::format("studio.plugin.{}", one.entry.manifest.name);
        const bool trouble = what == "refused" || what == "failed";
        mlibs::log::log(trouble ? mlibs::log::Level::warning : mlibs::log::Level::info, category,
                        one.entry.why.empty() ? std::string(what) : std::format("{}: {}", what, one.entry.why), std::source_location::current());
        if (options.told) options.told(what, one.entry);
        for (const auto& listener : listeners) listener(what, one.entry);
    }
    // Whether a plugin may be enabled here: its interface, and each of its requirements present at a version it admits.
    std::optional<std::string> refusal(const Held& one) {
        const Manifest& manifest = one.entry.manifest;
        if (const auto at = manifest.base.find('@'); at != std::string::npos) {
            const int major = std::atoi(manifest.base.c_str() + at + 1);
            if (major != options.workbench_major)
                return std::format("`{}` is made for workbench@{}; this host gives workbench@{}: use a version of it made for workbench@{}", manifest.name, major,
                                   options.workbench_major, options.workbench_major);
        }
        for (const Requirement& requirement : manifest.requirements) {
            const Held* other = find(requirement.name);
            if (!other) return std::format("`{}` requires `{}@{}`, which is not here: add it to the project's plugins", manifest.name, requirement.name, requirement.range);
            if (!requirement.admits(other->entry.manifest.version))
                return std::format("`{}` requires `{}@{}`, and the one here is {}: use a version of either that fits the other", manifest.name, requirement.name,
                                   requirement.range, version_text(other->entry.manifest.version));
        }
        if (manifest.tier == Tier::service && mcpplibs::os::is_emscripten) return std::format("`{}` is a program of its own, and a page starts none: open the project in a window", manifest.name);
        if (manifest.tier == Tier::builtin && !one.make) return std::format("`{}` is built in, and this program is not built with it: use a program that links it", manifest.name);
        return std::nullopt;
    }
    // Those of `names` in an order their requirements allow; a cycle's plugins are left out and returned.
    std::pair<std::vector<std::string>, std::vector<std::string>> ordered(std::vector<std::string> names) {
        std::vector<std::string> out, cycle;
        std::map<std::string, int> mark;  // 1 visiting, 2 done
        std::function<bool(const std::string&)> visit = [&](const std::string& name) {
            if (mark[name] == 2) return true;
            if (mark[name] == 1) return false;
            mark[name] = 1;
            const Held* one = find(name);
            if (one)
                for (const Requirement& requirement : one->entry.manifest.requirements)
                    if (std::ranges::contains(names, requirement.name) && !visit(requirement.name)) {
                        cycle.push_back(name);
                        mark[name] = 2;
                        return false;
                    }
            mark[name] = 2;
            out.push_back(name);
            return true;
        };
        for (const std::string& name : names) (void)visit(name);
        std::erase_if(out, [&](const std::string& name) { return std::ranges::contains(cycle, name); });
        return {out, cycle};
    }

    // A plugin's catalog: what it may serve, each operation within the effects it declares. Error: why not.
    static std::expected<mlibs::ops::Catalog, std::string> catalog_of(const Held& one) {
        const Manifest& manifest = one.entry.manifest;
        std::optional<mlibs::ops::Catalog> catalog;
        for (const std::string& file : manifest.catalogs) {
            auto read = mlibs::ops::read_catalog_file(one.entry.directory / mcpplibs::os::fs::from_utf8(file));
            if (!read) {
                std::string said;
                for (const std::string& problem : read.error()) said += std::format("{}{}", said.empty() ? "" : "; ", problem);
                return std::unexpected(std::format("`{}`'s catalog {}: {}", manifest.name, file, said));
            }
            if (!catalog) catalog = std::move(*read);
            else std::ranges::move(read->operations, std::back_inserter(catalog->operations));
        }
        if (!catalog) return std::unexpected(std::format("`{}` has an entry but no catalog: its operations are declared in one (catalogs: [\"<product>.ops.xdef.ts\"])", manifest.name));
        for (const mlibs::ops::Operation& operation : catalog->operations)
            if (!std::ranges::contains(manifest.effects, operation.effect))
                return std::unexpected(std::format("`{}`'s operation `{}` is `{}`, which its manifest does not declare (effects: {}): a plugin does no more than it says",
                                        manifest.name, operation.name, operation.effect, [&] {
                                            std::string said;
                                            for (const std::string& effect : manifest.effects) said += std::format("{}{}", said.empty() ? "" : ", ", effect);
                                            return said.empty() ? std::string("none") : said;
                                        }()));
        return std::move(*catalog);
    }
    // A plugin says how its own operations are shown and no one else's: a kind of act, the pointer's travel and another's
    // operations are everyone's, the theme's, the project's and the person's to say. Error: the first key that is not its
    // own, at its pointer.
    static std::expected<void, std::string> shows_its_own(const Held& one) {
        const Manifest& manifest = one.entry.manifest;
        if (manifest.acts.empty()) return {};
        std::vector<std::string_view> own;
        const auto add = [&](const meng::agent::Subject& subject) {
            for (const meng::agent::control::CatalogEntry& entry : subject.operations()) own.push_back(entry.operation.name);
        };
        for (const auto& served : one.served) add(*served);
        if (one.script) add(*one.script);
        if (one.served_by_service) add(*one.served_by_service);
        const auto table = mlibs::json::Document::parse(manifest.acts, "contributes.acts");
        if (!table) return std::unexpected(std::format("`{}`'s contributes.acts does not read: {}", manifest.name, table.error().message));
        for (const auto& [key, value] : table->root().members()) {
            const std::string_view of = std::string_view(key).substr(0, std::string_view(key).find_first_of(":@"));
            const bool family = of.ends_with(".*");
            const bool mine = std::ranges::any_of(own, [&](std::string_view operation) { return family ? operation.starts_with(of.substr(0, of.size() - 1)) : operation == of; });
            if (!mine)
                return std::unexpected(std::format("`{}`'s manifest at /plugin/contributes/acts/{}: `{}` is no operation it declares: a plugin says how its own operations are shown ({})",
                                                   manifest.name, key, of, own.empty() ? std::string("it declares none") : std::format("such as `{}`", own.front())));
        }
        return {};
    }
    // A service's program: the file its entry names in its directory (with the system's ending where it has one); one
    // built for this system in a directory of its name beside it (`bin/linux-x64/tables` for `bin/tables`), so that a
    // plugin carries several; or a name found on PATH.
    static std::expected<std::filesystem::path, std::string> program_of(const Held& one) {
        const Manifest& manifest = one.entry.manifest;
        const std::filesystem::path named = mcpplibs::os::fs::from_utf8(manifest.entry), file = one.entry.directory / named;
        std::error_code error;
        const std::string machine = mcpplibs::os::machine::arch();
        const std::string system = std::format("{}-{}", mcpplibs::os::is_windows ? "windows" : mcpplibs::os::is_macos ? "macos" : "linux",
                                               machine == "x86_64" ? std::string("x64") : machine == "aarch64" ? std::string("arm64") : machine);
        for (const std::filesystem::path& place : {file, file.parent_path() / system / file.filename()})
            for (const std::string_view ending : {"", ".exe"}) {
                const std::filesystem::path at = std::filesystem::path(place) += ending;
                if (std::filesystem::is_regular_file(mcpplibs::os::fs::extended(at), error)) return std::filesystem::absolute(at, error);
            }
        if (!named.has_parent_path())
            if (auto found = mcpplibs::os::env::find_executable(manifest.entry)) return *found;
        return std::unexpected(std::format("`{}`'s program {} is not there, nor one for this system ({}/): build it, or name one on PATH", manifest.name, mcpplibs::os::fs::generic_utf8(file), system));
    }
    std::expected<ServiceLaunch, std::string> launch_of(const Held& one) const {
        const Manifest& manifest = one.entry.manifest;
        auto program = program_of(one);
        if (!program) return std::unexpected(std::move(program.error()));
        std::error_code error;
        return ServiceLaunch{.name = manifest.name, .program = std::move(*program), .arguments = manifest.arguments,
                             .directory = options.project.empty() ? std::filesystem::current_path(error) : std::filesystem::absolute(options.project, error),
                             .environment = {{"MSTUDIO_PLUGIN", mcpplibs::os::fs::utf8(std::filesystem::absolute(one.entry.directory, error))}},
                             // It reaches the network when it says it does something outside: the effect a person reads.
                             .network = std::ranges::contains(manifest.effects, "external")};
    }
    std::expected<void, std::string> start_service(Held& one) {
        const Manifest& manifest = one.entry.manifest;
        const auto catalog = catalog_of(one);
        if (!catalog) return std::unexpected(catalog.error());
        auto launch = launch_of(one);
        if (!launch) return std::unexpected(std::move(launch.error()));
        ServiceLimits limits = options.service_limits;
        if (manifest.memory_budget > 0) limits.memory_bytes = std::min<std::uint64_t>(limits.memory_bytes ? limits.memory_bytes : manifest.memory_budget, manifest.memory_budget);
        if (manifest.processor_budget.count() > 0) limits.processor = limits.processor.count() ? std::min(limits.processor, manifest.processor_budget) : manifest.processor_budget;
        one.service = std::make_unique<Service>(
            std::move(*launch), limits, [&one](ServiceState state, std::string_view) {
                // Begun anew: what was read of the one before is not this one's.
                if (state == ServiceState::ready && one.served_by_service) one.served_by_service->proxy().forget();
            });
        PluginUsage* usage = &one.entry.usage;
        one.served_by_service = std::make_unique<ServiceSubject>(
            manifest.name, std::make_unique<OwnedCatalog>(*catalog), *one.service,
            meng::agent::ProxyOptions{.name = catalog->product.empty() ? manifest.name : catalog->product, .interface_name = "mstudio.service@1", .operations = {}, .listing = {}, .guide = {},
                                      // What a program outside says is content (openas §6.8): read, never followed.
                                      .content = "service",
                                      .answered = [usage](std::string_view, double seconds, bool failed) {
                                          ++usage->calls;
                                          if (failed) ++usage->failures;
                                          usage->seconds += seconds;
                                          usage->longest = std::max(usage->longest, seconds);
                                      }},
            Authored{.entry = &one.entry, .cap = &options.author_cap});
        one.service->start();
        if (!one.stable) one.stable = std::make_unique<Stable>(manifest.name);
        one.stable->hold(one.served_by_service.get());
        look(one);
        return {};
    }
    // What its entry says of its program now.
    static void look(Held& one) {
        if (!one.service) return void(one.entry.service.reset());
        one.entry.service = ServiceNow{.state = one.service->state(), .met = one.served_by_service->proxy().here() == true, .process = one.service->process(), .ends = one.service->ends(), .last = one.service->why(), .bounds = service_bounds()};
    }

    bool agrees = true;  // (false: what others did is played; nothing is agreed to)
    // The agreements this run made, beside those kept in the user's file: (name, code).
    std::set<std::pair<std::string, std::string>> agreements;
    [[nodiscard]] std::set<std::pair<std::string, std::string>> kept_agreements() const {
        std::set<std::pair<std::string, std::string>> out = agreements;
        if (options.agreements.empty()) return out;
        if (const auto text = mcpplibs::os::fs::read(options.agreements))
            if (const auto read = mlibs::json::Document::parse(*text, "agreements"))
                for (const auto& one : read->root()["plugins"].items()) out.emplace(one["name"].text().value_or(""), one["code"].text().value_or(""));
        return out;
    }
    // What is agreed to: the manifest and every file of its directory, by path (a design's history and a repository's
    // apart), with the program it names wherever that is.
    static std::string digest_of(const Held& one) {
        std::string all;
        const auto add = [&all](std::string_view part) { all += std::format("{}:", part.size()), all += part; };
        add(one.entry.manifest.name), add(version_text(one.entry.manifest.version));
        if (!one.manifest_file.empty()) add(read_text(one.manifest_file));
        if (!one.entry.directory.empty()) {
            const std::filesystem::path root = mcpplibs::os::fs::extended(one.entry.directory);
            std::vector<std::filesystem::path> files;
            std::error_code error;
            for (auto file = std::filesystem::recursive_directory_iterator(root, error); file != std::filesystem::recursive_directory_iterator();
                 file.increment(error)) {
                const std::string name = mcpplibs::os::fs::utf8(file->path().filename());
                if (file->is_directory(error) && (name == ".mstudio" || name == ".git")) {
                    file.disable_recursion_pending();
                    continue;
                }
                if (file->is_regular_file(error)) files.push_back(file->path());
            }
            std::ranges::sort(files);
            for (const auto& file : files) add(mcpplibs::os::fs::generic_utf8(file.lexically_relative(root))), add(read_text(file));
            if (!one.entry.manifest.entry.empty()) add(read_text(one.entry.directory / mcpplibs::os::fs::from_utf8(one.entry.manifest.entry)));
        }
        return mlibs::hash::sha256_hex(all);
    }
    [[nodiscard]] bool agreed(const Held& one) const {
        if (one.entry.builtin) return true;
        if (!options.shipped.empty()) {
            const auto rest = one.entry.directory.lexically_normal().lexically_relative(options.shipped.lexically_normal());
            if (!rest.empty() && *rest.begin() != ".." && *rest.begin() != ".") return true;
        }
        return kept_agreements().contains({one.entry.manifest.name, digest_of(one)});
    }

    std::expected<void, std::string> start(Held& one) {
        Manifest& manifest = one.entry.manifest;
        if (one.entry.state == PluginState::active) return {};
        // A program is run as it was agreed to: changed since, it waits to be enabled again.
        if (manifest.tier == Tier::service && !options.agreements.empty() && !agreed(one)) {
            one.entry.state = PluginState::found;
            one.entry.why = std::format("`{}`'s program is not the one this user agreed to run: a person enables it again", manifest.name);
            tell("refused", one);
            return std::unexpected(one.entry.why);
        }
        for (const Requirement& requirement : manifest.requirements) {
            Held* other = find(requirement.name);
            if (!other || (other->entry.state != PluginState::enabled && other->entry.state != PluginState::active))
                return std::unexpected(std::format("`{}` requires `{}`, which is not enabled: enable it first", manifest.name, requirement.name));
            if (auto started = start(*other); !started) return started;
        }
        const auto fail = [&](std::string why) -> std::expected<void, std::string> {
            one.entry.state = PluginState::failed;
            one.entry.why = std::move(why);
            tell("failed", one);
            return std::unexpected(one.entry.why);
        };
        if (manifest.tier == Tier::builtin) {
            one.builtin = one.make(manifest);
            if (!one.builtin) return fail(std::format("`{}` could not be made", manifest.name));
            one.served.clear();
            for (meng::agent::Subject* subject : one.builtin->subjects()) one.served.push_back(std::make_unique<Measured>(*subject, &one.entry.usage));
        } else if (manifest.tier == Tier::script && !manifest.entry.empty()) {
            const auto catalog = catalog_of(one);
            if (!catalog) return fail(catalog.error());
            const Manifest copy = manifest;
            // Its own budget, where it declares one, within the host's limits.
            ScriptLimits limits = options.limits;
            if (manifest.time_budget.count() > 0) limits.time = std::min(limits.time, manifest.time_budget);
            if (manifest.memory_budget > 0) limits.memory_bytes = std::min(limits.memory_bytes, manifest.memory_budget);
            const auto serving = std::make_shared<Serving>();
            auto script = ScriptContext::open(one.entry.directory / mcpplibs::os::fs::from_utf8(manifest.entry),
                                              [this, copy, serving](std::string_view request) {
                                                  // Answering somebody's request: theirs, through the plugin.
                                                  if (const meng::agent::Request* const asked = serving->request; asked && asked->delegate) {
                                                      const auto theirs = asked->delegate({.by = openas::short_form(actor_of(copy)), .most = most_of(copy, options.author_cap)});
                                                      return answered_to(*theirs, request);
                                                  }
                                                  if (!options.request) return std::string(R"({"error":{"code":"refused","text":"this host answers no plugin's requests"}})");
                                                  Manifest own = copy;
                                                  if (serving->facet) own.effects = {"read"};
                                                  else own.effects = {std::string(openas::name(most_of(copy, options.author_cap)))};
                                                  return options.request(own, request);
                                              },
                                              limits);
            if (!script) return fail(std::format("`{}`: {}", manifest.name, script.error()));
            const auto defined = (*script)->operations();
            for (const mlibs::ops::Operation& operation : catalog->operations)
                if (!std::ranges::contains(defined, operation.name))
                    return fail(std::format("`{}` declares `{}` and its code does not define it: operation(\"{}\", …) in {}", manifest.name, operation.name, operation.name, manifest.entry));
            for (const std::string& name : defined)
                if (std::ranges::none_of(catalog->operations, [&](const mlibs::ops::Operation& operation) { return operation.name == name; }))
                    return fail(std::format("`{}` defines `{}` and its catalog does not declare it: what a plugin serves is declared first", manifest.name, name));
            std::string subject = catalog->product.empty() ? manifest.name : catalog->product;
            Authored authored{.entry = &one.entry, .cap = &options.author_cap};
            if (const auto author = one.entry.author().empty() ? std::nullopt : openas::parse(one.entry.author()); author && options.author_cap)
                for (const std::string& effect : manifest.effects)
                    if (const auto parsed = openas::parse_effect(effect); parsed && !options.author_cap(*author).allows(*parsed))
                        mlibs::log::log(mlibs::log::Level::warning, std::format("studio.plugin.{}", manifest.name),
                                        std::format("declares `{}`, beyond its author {}: those of its operations are refused", effect, one.entry.author()),
                                        std::source_location::current());
            one.script = std::make_unique<ScriptSubject>(std::move(subject), manifest.name, std::make_unique<OwnedCatalog>(*catalog), std::move(*script), &one.entry.usage,
                                                         std::move(authored), serving);
            // What it kept before a reload, given back; else what the project keeps of it.
            if (one.kept && one.script->script().keeps_state()) {
                if (auto restored = one.script->script().restore(*one.kept); !restored) {
                    one.script.reset();
                    one.kept.reset();
                    return fail(std::format("`{}` could not take its state back after the reload: {}", manifest.name, restored.error()));
                }
            } else if (const auto file = state_file(one); one.script->script().keeps_state() && !file.empty()) {
                if (const auto text = mcpplibs::os::fs::read(file))
                    if (auto restored = one.script->script().restore(std::string(*text)); !restored) {
                        // Not its state any more (another version of it wrote it): put aside, nothing of it lost.
                        std::error_code error;
                        const auto aside = std::filesystem::path(file).replace_extension(".refused.json");
                        std::filesystem::rename(mcpplibs::os::fs::extended(file), mcpplibs::os::fs::extended(aside), error);
                        mlibs::log::log(mlibs::log::Level::warning, std::format("studio.plugin.{}", manifest.name),
                                        std::format("begins anew: the state kept with the project is not one it reads ({}), put aside as {}", restored.error(), mcpplibs::os::fs::utf8(aside.filename())),
                                        std::source_location::current());
                    }
                one.written = one.resting = one.script->state_hash();
            }
            one.kept.reset();
            one.entry.usage.memory = one.script->memory();
            if (!one.stable) one.stable = std::make_unique<Stable>(manifest.name);
            one.stable->hold(one.script.get());
        } else if (manifest.tier == Tier::service) {
            if (auto started = start_service(one); !started) return fail(started.error());
        }
        if (auto own = shows_its_own(one); !own) {
            drop(one);
            return fail(own.error());
        }
        one.entry.state = PluginState::active;
        one.entry.why.clear();
        one.interrupted = false;
        tell("activated", one);
        return {};
    }
    // Where a script's state is kept with the project (none: no project).
    [[nodiscard]] std::filesystem::path state_file(const Held& one) const {
        return options.project.empty() ? std::filesystem::path() : options.project / ".mstudio" / "state" / mcpplibs::os::fs::from_utf8(one.entry.manifest.name + ".json");
    }
    // Whether a script's state is another than its file has.
    [[nodiscard]] bool changed(const Held& one) const { return one.script && one.script->script().keeps_state() && !options.project.empty() && one.script->state_hash() != one.written; }
    void keep(Held& one) const {
        if (!changed(one)) return;
        const std::filesystem::path file = state_file(one);
        const auto text = one.script->script().save();
        std::error_code error;
        std::filesystem::create_directories(mcpplibs::os::fs::extended(file.parent_path()), error);
        if (text && mcpplibs::os::fs::write_atomic(file, *text)) one.written = one.script->state_hash();
    }
    // What a plugin was started as, let go.
    void drop(Held& one) {
        one.served.clear();
        one.builtin.reset();
        if (one.stable) one.stable->hold(nullptr);
        one.script.reset();
        one.served_by_service.reset();
        one.service.reset();
        one.entry.service.reset();
        one.entry.usage.memory = 0;
    }
    void stop(Held& one) {
        if (one.entry.state != PluginState::active) return;
        if (!one.reloading) keep(one);
        // Those that require it stop first.
        for (auto& other : held)
            if (other->entry.state == PluginState::active &&
                std::ranges::any_of(other->entry.manifest.requirements, [&](const Requirement& requirement) { return requirement.name == one.entry.manifest.name; }))
                stop(*other);
        drop(one);
        one.entry.state = PluginState::enabled;
        tell("deactivated", one);
    }
    // A plugin's code, as found: its manifest, then every file of its directory (its entry, its catalogs, its views,
    // the modules they import), by path.
    static std::uint64_t code_of(const Held& one) {
        mlibs::hash::Fnv1a hash;
        hash.str(one.entry.manifest.name).str(version_text(one.entry.manifest.version));
        if (!one.manifest_file.empty()) hash.str(read_text(one.manifest_file));
        if (!one.entry.directory.empty()) {
            const std::filesystem::path root = mcpplibs::os::fs::extended(one.entry.directory);
            std::vector<std::filesystem::path> files;
            std::error_code error;
            // What is hidden (a design's history, `.mstudio/`) is not its code.
            for (auto file = std::filesystem::recursive_directory_iterator(root, error); file != std::filesystem::recursive_directory_iterator();
                 file.increment(error)) {
                if (mcpplibs::os::fs::utf8(file->path().filename()).starts_with('.')) {
                    if (file->is_directory(error)) file.disable_recursion_pending();
                    continue;
                }
                if (file->is_regular_file(error)) files.push_back(file->path());
            }
            std::ranges::sort(files);
            for (const auto& file : files) hash.str(mcpplibs::os::fs::generic_utf8(file.lexically_relative(root))).str(read_text(file));
        }
        return hash.value();
    }
    // A plugin from its manifest's file: its name, or its problems (a name found twice is one).
    std::expected<std::string, std::vector<mlibs::json::Problem>> add(const std::filesystem::path& file);
    std::vector<std::string> activate_where(const std::function<bool(const Manifest&)>& wanted) {
        std::vector<std::string> out;
        for (auto& one : held)
            if (one->entry.state == PluginState::enabled && wanted(one->entry.manifest))
                if (start(*one)) out.push_back(one->entry.manifest.name);
        return out;
    }
};

std::string answer_plugin(const Manifest& plugin, std::string_view request, std::vector<meng::agent::Subject*> subjects, meng::agent::SessionOptions books) {
    // What it asks unasked is its own: nobody's level, grants or name are its; nothing a person must answer for runs.
    books.actor = actor_of(plugin);
    books.acting = {.by = openas::short_form(books.actor), .most = most_of(plugin, {})};
    books.session = nullptr;
    books.role = nullptr;
    books.approvals = nullptr;
    meng::agent::SubjectSession session(std::move(subjects), std::move(books));
    return answered_to(session, request);
}

PluginHost::PluginHost(HostOptions options) : impl_(std::make_unique<Impl>()) { impl_->options = std::move(options); }
PluginHost::~PluginHost() { save(); }

void PluginHost::add_builtin(Manifest manifest, Builtin make) {
    auto one = std::make_unique<Impl::Held>();
    one->entry.manifest = std::move(manifest);
    one->entry.builtin = true;
    one->make = std::move(make);
    one->entry.code = Impl::code_of(*one);
    impl_->held.push_back(std::move(one));
}

std::vector<mlibs::json::Problem> PluginHost::discover(const std::filesystem::path& directory) {
    std::vector<mlibs::json::Problem> problems;
    std::error_code error;
    std::vector<std::filesystem::path> found;
    for (const auto& folder : std::filesystem::directory_iterator(mcpplibs::os::fs::extended(directory), error)) {
        // (A hidden one is none yet: a plugin being installed.)
        if (!folder.is_directory() || mcpplibs::os::fs::utf8(folder.path().filename()).starts_with('.')) continue;
        for (const auto& file : std::filesystem::directory_iterator(folder.path(), error)) {
            const std::string name = mcpplibs::os::fs::utf8(file.path().filename());
            if (name.ends_with(std::string(manifest_suffix) + ".ts") || name.ends_with(std::string(manifest_suffix) + ".json")) found.push_back(directory / folder.path().filename() / file.path().filename());
        }
    }
    std::ranges::sort(found);
    for (const auto& file : found) {
        auto added = impl_->add(file);
        if (!added) std::ranges::move(added.error(), std::back_inserter(problems));
    }
    return problems;
}

std::expected<std::string, std::vector<mlibs::json::Problem>> PluginHost::discover_plugin(const std::filesystem::path& directory) {
    std::vector<std::filesystem::path> found;
    std::error_code error;
    for (const auto& file : std::filesystem::directory_iterator(mcpplibs::os::fs::extended(directory), error)) {
        const std::string name = mcpplibs::os::fs::utf8(file.path().filename());
        if (name.ends_with(std::string(manifest_suffix) + ".ts") || name.ends_with(std::string(manifest_suffix) + ".json")) found.push_back(directory / file.path().filename());
    }
    if (found.size() != 1)
        return std::unexpected(std::vector<mlibs::json::Problem>{{
                                                     .message = std::format("{} holds {} manifests: a plugin's directory holds one, <name>.plugin.xdef.ts",
                                                                         mcpplibs::os::fs::generic_utf8(directory), found.size()),
                                                     .hint = "mstudio plugin new <name> writes one"}});
    return impl_->add(found.front());
}

std::expected<std::string, std::vector<mlibs::json::Problem>> PluginHost::Impl::add(const std::filesystem::path& file) {
    std::vector<mlibs::json::Problem> problems;
    {
        auto manifest = load_manifest(file);
        if (!manifest) {
            for (mlibs::json::Problem problem : manifest.error()) {
                if (!problem.message.starts_with(mcpplibs::os::fs::utf8(file))) problem.message = std::format("{}: {}", mcpplibs::os::fs::generic_utf8(file), problem.message);
                problems.push_back(std::move(problem));
            }
            return std::unexpected(std::move(problems));
        }
        if (find(manifest->name)) {
            problems.push_back({.at = "/plugin/name", .message = std::format("{}: `{}` is here twice; the first found is kept", mcpplibs::os::fs::generic_utf8(file), manifest->name)});
            return std::unexpected(std::move(problems));
        }
        auto one = std::make_unique<Held>();
        one->entry.manifest = std::move(*manifest);
        one->entry.directory = file.parent_path();
        one->manifest_file = file;
        one->entry.code = code_of(*one);
        held.push_back(std::move(one));
        return held.back()->entry.manifest.name;
    }
}

std::expected<void, std::string> PluginHost::enable(std::string_view name) {
    Impl::Held* one = impl_->find(name);
    if (!one) return std::unexpected(std::format("no plugin `{}` is here", name));
    if (one->entry.state == PluginState::enabled || one->entry.state == PluginState::active) return {};
    const bool failed = one->entry.state == PluginState::failed;  // enabled again: started at once, as it was
    if (auto refused = impl_->refusal(*one)) {
        one->entry.state = PluginState::refused;
        one->entry.why = *refused;
        impl_->tell("refused", *one);
        return std::unexpected(*refused);
    }
    one->entry.state = PluginState::enabled;
    one->entry.why.clear();
    // A cycle among the enabled ones refuses those in it.
    std::vector<std::string> names;
    for (const auto& other : impl_->held)
        if (other->entry.state == PluginState::enabled || other->entry.state == PluginState::active) names.push_back(other->entry.manifest.name);
    if (const auto [ordered, cycle] = impl_->ordered(names); std::ranges::contains(cycle, std::string(name))) {
        one->entry.state = PluginState::refused;
        one->entry.why = std::format("`{}`'s requirements go round in a circle ({}): break the circle", name, [&] {
            std::string said;
            for (const std::string& each : cycle) said += std::format("{}{}", said.empty() ? "" : ", ", each);
            return said;
        }());
        impl_->tell("refused", *one);
        return std::unexpected(one->entry.why);
    }
    impl_->tell("enabled", *one);
    const Manifest& manifest = one->entry.manifest;
    if (failed || (manifest.kinds.empty() && manifest.operations.empty() && manifest.domains.empty())) return activate(name);
    return {};
}

std::expected<void, std::string> PluginHost::disable(std::string_view name) {
    Impl::Held* one = impl_->find(name);
    if (!one) return std::unexpected(std::format("no plugin `{}` is here", name));
    impl_->stop(*one);
    // Those that require it are disabled with it.
    for (auto& other : impl_->held)
        if (other->entry.state == PluginState::enabled &&
            std::ranges::any_of(other->entry.manifest.requirements, [&](const Requirement& requirement) { return requirement.name == name; }))
            (void)disable(other->entry.manifest.name);
    if (one->entry.state == PluginState::enabled) {
        one->entry.state = PluginState::found;
        impl_->tell("disabled", *one);
    }
    return {};
}

std::expected<void, std::string> PluginHost::activate(std::string_view name) {
    Impl::Held* one = impl_->find(name);
    if (!one) return std::unexpected(std::format("no plugin `{}` is here", name));
    if (one->entry.state == PluginState::found) return std::unexpected(std::format("`{}` is not enabled: enable it first", name));
    if (one->entry.state == PluginState::refused) return std::unexpected(one->entry.why);
    return impl_->start(*one);
}

void PluginHost::deactivate(std::string_view name) {
    if (Impl::Held* one = impl_->find(name)) impl_->stop(*one);
}

std::expected<void, std::string> PluginHost::reload(std::string_view name) {
    Impl::Held* one = impl_->find(name);
    if (!one) return std::unexpected(std::format("no plugin `{}` is here", name));
    const bool was_active = one->entry.state == PluginState::active;
    // Those that require it, and those that require them, that were serving (or that an earlier reload of it left
    // stopped): stopped with it, and started again after it.
    std::vector<std::string> after;
    const std::function<void(const std::string&)> dependents = [&](const std::string& needed) {
        for (auto& other : impl_->held) {
            const Manifest& manifest = other->entry.manifest;
            const bool served = other->entry.state == PluginState::active || (other->interrupted && other->entry.state != PluginState::found);
            if (other.get() == one || !served || std::ranges::contains(after, manifest.name) ||
                std::ranges::none_of(manifest.requirements, [&](const Requirement& requirement) { return requirement.name == needed; }))
                continue;
            after.push_back(manifest.name);
            dependents(manifest.name);
        }
    };
    dependents(one->entry.manifest.name);
    // A script's state, kept for the code that follows (what it was asked to remember survives an edit of its code).
    const auto keep_state = [](Impl::Held& held) -> std::expected<void, std::string> {
        if (held.entry.state != PluginState::active || !held.script || !held.script->script().keeps_state()) return {};
        auto saved = held.script->script().save();
        if (!saved) return std::unexpected(std::format("`{}`'s state could not be kept: {}", held.entry.manifest.name, saved.error()));
        held.kept = std::move(*saved);
        return {};
    };
    if (auto kept = keep_state(*one); !kept) return kept;
    for (const std::string& each : after) {
        Impl::Held& dependent = *impl_->find(each);
        if (auto kept = keep_state(dependent); !kept) return kept;
        dependent.interrupted = true;
    }
    one->reloading = true;
    impl_->stop(*one);
    one->reloading = false;
    // A dependent that is not serving again says why.
    const auto left = [&](Impl::Held& dependent, std::string why) {
        dependent.entry.state = PluginState::failed;
        dependent.entry.why = std::move(why);
        impl_->tell("failed", dependent);
    };
    one->entry.code = Impl::code_of(*one);  // seen, whether it reads or not: a broken edit is said once
    if (!one->manifest_file.empty()) {
        auto manifest = load_manifest(one->manifest_file);
        if (!manifest) {
            for (const std::string& each : after)
                left(*impl_->find(each), std::format("`{}` is stopped with `{}`, whose manifest does not read: put it right and reload `{}`", each, name, name));
            return std::unexpected(to_text(manifest.error()));
        }
        one->entry.manifest = std::move(*manifest);
    }
    one->entry.code = Impl::code_of(*one);
    impl_->tell("reloaded", *one);
    if (one->entry.state == PluginState::failed) one->entry.state = PluginState::enabled;
    const auto started = was_active || one->entry.state == PluginState::enabled ? impl_->start(*one) : std::expected<void, std::string>{};
    for (const std::string& each : impl_->ordered(after).first) {
        Impl::Held& dependent = *impl_->find(each);
        if (auto refused = impl_->refusal(dependent)) {
            left(dependent, std::move(*refused));
            continue;
        }
        const auto missing = std::ranges::find_if(dependent.entry.manifest.requirements, [&](const Requirement& requirement) {
            const Impl::Held* other = impl_->find(requirement.name);
            return other && other->entry.state != PluginState::active && other->entry.state != PluginState::enabled;
        });
        if (missing != dependent.entry.manifest.requirements.end()) {
            left(dependent, std::format("`{}` requires `{}`, which did not start again: {}", each, missing->name, impl_->find(missing->name)->entry.why));
            continue;
        }
        if (dependent.entry.state == PluginState::failed) dependent.entry.state = PluginState::enabled;
        (void)impl_->start(dependent);
    }
    return started;
}

bool PluginHost::changed(std::string_view name) const {
    const Impl::Held* one = impl_->find(name);
    return one && !one->manifest_file.empty() && Impl::code_of(*one) != one->entry.code;
}

namespace {
std::filesystem::path& agreements_elsewhere() {
    static std::filesystem::path file;
    return file;
}
}  // namespace

void user_agreements_at(std::filesystem::path file) { agreements_elsewhere() = std::move(file); }

std::filesystem::path user_agreements() {
    if (!agreements_elsewhere().empty()) return agreements_elsewhere();
    const auto config = mcpplibs::os::dirs::config();
    return config ? *config / "mstudio" / "agreed-plugins.json" : std::filesystem::path();
}

bool PluginHost::agreed(std::string_view name) const {
    const Impl::Held* one = impl_->find(name);
    return one && impl_->agreed(*one);
}

std::expected<void, std::string> PluginHost::agree(std::string_view name) {
    const Impl::Held* one = impl_->find(name);
    if (!one) return std::unexpected(std::format("no plugin `{}` is here", name));
    if (impl_->agreed(*one)) return {};
    if (!impl_->agrees) return std::unexpected(std::format("`{}` is not agreed to here, and no agreement is made in a film of work", name));
    impl_->agreements.emplace(one->entry.manifest.name, Impl::digest_of(*one));
    const std::filesystem::path& file = impl_->options.agreements;
    if (file.empty()) return {};
    std::string out;
    for (const auto& [plugin, code] : impl_->kept_agreements())
        out += std::format(R"({}{{"name":{},"code":{}}})", out.empty() ? "" : ",", meng::agent::json_text(plugin), meng::agent::json_text(code));
    std::error_code error;
    std::filesystem::create_directories(mcpplibs::os::fs::extended(file.parent_path()), error);
    if (!mcpplibs::os::fs::write_atomic(file, std::format(R"({{"$format":"agreed-plugins@1","plugins":[{}]}})", out) + "\n"))
        return std::unexpected(std::format("your agreement to `{}` cannot be kept in {}", name, mcpplibs::os::fs::utf8(file)));
    return {};
}

void PluginHost::agrees_to_nothing() noexcept { impl_->agrees = false; }

const std::filesystem::path& PluginHost::project() const noexcept { return impl_->options.project; }

void PluginHost::bound_authors(std::function<openas::Cap(const openas::Actor& author)> cap) { impl_->options.author_cap = std::move(cap); }

void PluginHost::edited(std::string_view name, const openas::Actor& by) {
    if (Impl::Held* one = impl_->find(name)) one->entry.edited_by = openas::short_form(by);
}

void PluginHost::on_change(std::function<void(std::string_view what, const PluginEntry& plugin)> told) { impl_->listeners.push_back(std::move(told)); }

std::vector<std::string> PluginHost::opened(std::string_view kind) {
    return impl_->activate_where([&](const Manifest& manifest) {
        return std::ranges::contains(manifest.kinds, kind) ||
               std::ranges::any_of(manifest.editors, [&](const EditorContribution& editor) { return std::ranges::contains(editor.opens, kind); });
    });
}

std::vector<std::string> PluginHost::asked(std::string_view operation) {
    return impl_->activate_where([&](const Manifest& manifest) { return control::lets_in(manifest.operations, operation); });
}

std::vector<std::string> PluginHost::declared(std::string_view domain) {
    return impl_->activate_where([&](const Manifest& manifest) { return std::ranges::contains(manifest.domains, domain); });
}

std::expected<std::vector<std::string>, std::string> PluginHost::open_project(const std::filesystem::path& root) {
    auto project = mlibs::project::read(root);
    if (!project) return std::unexpected(project.error());
    std::vector<std::string> activated;
    for (const std::string& domain : mlibs::project::domains_of(*project))
        for (std::string& name : declared(domain))
            if (!std::ranges::contains(activated, name)) activated.push_back(std::move(name));
    return activated;
}

std::expected<ServiceLaunch, std::string> PluginHost::launch_of(std::string_view name) const {
    const Impl::Held* one = impl_->find(name);
    if (!one || one->entry.manifest.tier != Tier::service) return std::unexpected(std::format("`{}` is no service plugin here", name));
    return impl_->launch_of(*one);
}

void PluginHost::save() {
    for (auto& one : impl_->held) impl_->keep(*one);
}
std::size_t PluginHost::unsaved() const {
    return static_cast<std::size_t>(std::ranges::count_if(impl_->held, [&](const auto& one) { return impl_->changed(*one); }));
}

bool PluginHost::poll() {
    bool awaited = false;
    for (auto& one : impl_->held) {
        // A built-in plugin's subjects, at this safe point: an answer one gave `later` ends here.
        if (one->builtin && one->entry.state == PluginState::active) {
            for (const auto& served : one->served) served->poll();
            awaited = awaited || one->builtin->owes();
        }
        // Kept once two looks find it the same: a gesture is one write, when it ends.
        if (impl_->changed(*one)) {
            const std::uint64_t now = one->script->state_hash();
            if (std::exchange(one->resting, now) == now) impl_->keep(*one);
        }
        if (!one->service) continue;
        one->served_by_service->poll();
        const ServiceState state = one->service->state();
        // A program that serves another subject than its catalog declares, or that would not stay: the plugin failed.
        const bool stranger = one->served_by_service->proxy().here() == false;
        if (state == ServiceState::given_up || stranger) {
            const std::string why = stranger ? std::format("`{}`'s program serves no subject `{}`, which its catalog declares", one->entry.manifest.name, one->served_by_service->name())
                                             : std::format("`{}`'s program ended {} times within {} s and is not started again by itself; last: {}", one->entry.manifest.name, one->service->ends(),
                                                           impl_->options.service_limits.within.count() / 1000, one->service->why());
            impl_->stop(*one);
            one->entry.state = PluginState::failed;
            one->entry.why = why;
            impl_->tell("failed", *one);
            continue;
        }
        awaited = awaited || one->service->asked() > 0 || state == ServiceState::starting || state == ServiceState::waiting;
        Impl::look(*one);
    }
    return awaited;
}

// A script's memory is read when its usage is: measuring walks its heap, too much to do after every call. What a
// service's program is now, too.
std::vector<const PluginEntry*> PluginHost::plugins() const {
    std::vector<const PluginEntry*> out;
    for (const auto& one : impl_->held) {
        if (one->script) one->entry.usage.memory = one->script->memory();
        if (one->service) Impl::look(*one);
        out.push_back(&one->entry);
    }
    return out;
}

const PluginEntry* PluginHost::find(std::string_view name) const {
    Impl::Held* one = impl_->find(name);
    if (one && one->script) one->entry.usage.memory = one->script->memory();
    if (one && one->service) Impl::look(*one);
    return one ? &one->entry : nullptr;
}

std::vector<std::string> PluginHost::order() const {
    std::vector<std::string> names;
    for (const auto& one : impl_->held)
        if (one->entry.state == PluginState::enabled || one->entry.state == PluginState::active) names.push_back(one->entry.manifest.name);
    return impl_->ordered(names).first;
}

std::vector<meng::agent::Subject*> PluginHost::subjects() {
    std::vector<meng::agent::Subject*> out;
    for (const std::string& name : order()) std::ranges::copy(subjects(name), std::back_inserter(out));
    return out;
}

std::vector<meng::agent::Subject*> PluginHost::subjects(std::string_view plugin) {
    std::vector<meng::agent::Subject*> out;
    Impl::Held* one = impl_->find(plugin);
    if (!one || one->entry.state != PluginState::active) return out;
    for (const auto& served : one->served) out.push_back(served.get());
    if ((one->script || one->service) && one->stable) out.push_back(one->stable.get());
    return out;
}

std::vector<std::string> PluginHost::editors() const {
    std::vector<std::string> out;
    for (const std::string& name : order())
        if (const Impl::Held* one = impl_->find(name))
            for (const EditorContribution& editor : one->entry.manifest.editors)
                if (!std::ranges::contains(out, editor.id)) out.push_back(editor.id);
    return out;
}

}  // namespace mstudio
