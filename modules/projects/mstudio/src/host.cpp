// mstudio:host (host.cppm): plugins found, enabled, activated by events, built in or scripted.
module mstudio;

import std;
import openas;
import meng.agent;
import meng.agent.control;
import mlibs.hash;
import mlibs.json;
import mlibs.ops;
import mlibs.ts;
import mlibs.log;
import mlibs.trace;
import mcpplibs.os;

namespace mstudio {

namespace {

namespace control = meng::agent::control;

constexpr std::string_view manifest_suffix = ".plugin.xdef";

// A catalog read at run time (a script plugin's), owning what its entries' views look at.
struct OwnedCatalog {
    std::deque<std::string> words;
    std::deque<std::vector<control::Parameter>> parameters;
    std::deque<std::vector<std::string_view>> examples;
    std::vector<control::CatalogEntry> entries;

    std::string_view keep(std::string text) { return words.emplace_back(std::move(text)); }

    explicit OwnedCatalog(const mlibs::ops::Catalog& catalog) {
        for (const mlibs::ops::Operation& operation : catalog.operations) {
            auto& parameter_list = parameters.emplace_back();
            for (const mlibs::ops::OpParameter& parameter : operation.parameters) {
                std::string values;
                for (const std::string& value : parameter.values) values += std::format("{}{}", values.empty() ? "" : " ", value);
                parameter_list.push_back({.name = keep(parameter.name), .type = keep(parameter.type), .doc = keep(parameter.doc), .optional = parameter.optional,
                                          .values = keep(std::move(values))});
            }
            auto& example_list = examples.emplace_back();
            for (const std::string& example : operation.examples) example_list.push_back(keep(example));
            std::string keywords;
            for (const std::string& keyword : operation.keywords) keywords += std::format("{}{}", keywords.empty() ? "" : " ", keyword);
            entries.push_back({.operation = {.name = keep(operation.name), .effect = openas::parse_effect(operation.effect).value_or(openas::Effect::external), .person = operation.person},
                               .summary = keep(operation.summary),
                               .parameters = parameter_list,
                               .result = keep(operation.result),
                               .undo = keep(operation.undo),
                               .undoable = operation.undoable,
                               .examples = example_list,
                               .keywords = keep(std::move(keywords))});
        }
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

// A script plugin's operations as a subject: named as its catalog's product, each operation its code's. What it
// keeps (`state`) is its sources; what it designs (`design`) its structure and properties.
class ScriptSubject final : public meng::agent::Subject, meng::agent::Design, meng::agent::Sources {
public:
    ScriptSubject(std::string name, std::string plugin, std::unique_ptr<OwnedCatalog> catalog, std::unique_ptr<ScriptContext> script, PluginUsage* usage, Authored authored)
        : name_(std::move(name)), plugin_(std::move(plugin)), catalog_(std::move(catalog)), script_(std::move(script)), usage_(usage), authored_(std::move(authored)),
          keeps_(script_->keeps_state()), designs_(script_->designs()) {}
    std::string_view name() const noexcept override { return name_; }
    std::string_view interface_name() const noexcept override { return "mstudio.script@1"; }
    [[nodiscard]] std::size_t memory() const { return script_->memory(); }
    [[nodiscard]] ScriptContext& script() noexcept { return *script_; }
    meng::agent::Capabilities capabilities() const noexcept override { return {.observation = true, .control = true}; }
    std::span<const control::CatalogEntry> operations() const noexcept override { return catalog_->entries; }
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
        auto result = script_->call(operation, request.document ? request.document->root().dump() : std::string("{}"));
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
                           .remove = request(kind["remove"]), .move = request(kind["move"])});
        return out;
    }
    std::expected<std::vector<meng::agent::DesignProperty>, std::string> properties(std::string_view address) override {
        auto said = asked("properties", address);
        if (!said) return std::unexpected(said.error());
        std::vector<meng::agent::DesignProperty> out;
        for (const auto& property : said->root().items()) {
            const std::string type = property["type"].text().value_or("json");
            const auto parsed = meng::agent::parse_value_type(type);
            if (!parsed) return std::unexpected(std::format("`{}`'s property `{}` is of the type `{}`, which meng.agent.design@1 has not", address,
                                                            property["name"].text().value_or(""), type));
            out.push_back({.name = property["name"].text().value_or(""),
                           .type = *parsed,
                           .value = property["value"] ? property["value"].dump() : std::string("null"),
                           .values = property["values"].text().value_or(""),
                           .unit = property["unit"].text().value_or(""),
                           .minimum = property["minimum"].number(),
                           .maximum = property["maximum"].number(),
                           .animatable = property["animatable"].boolean().value_or(false),
                           .optional = property["optional"].boolean().value_or(false),
                           .write = property["write"].is_object() ? property["write"].dump() : std::string()});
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
        auto said = script_->design(facet, meng::agent::json_text(address));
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
    bool keeps_ = false, designs_ = false;
    mutable std::optional<std::uint64_t> hashed_;
};

// A script plugin's subject as the host serves it: the same one across its reloads — what a session holds stays
// valid — each request given to the code active now, or answered that it is not active.
class Stable final : public meng::agent::Subject {
public:
    explicit Stable(std::string plugin) : plugin_(std::move(plugin)) {}
    void hold(ScriptSubject* inner) noexcept {
        inner_ = inner;
        if (inner) name_ = std::string(inner->name());
    }
    std::string_view name() const noexcept override { return name_.empty() ? std::string_view(plugin_) : std::string_view(name_); }
    std::string_view interface_name() const noexcept override { return "mstudio.script@1"; }
    meng::agent::Capabilities capabilities() const noexcept override { return {.observation = true, .control = true}; }
    std::span<const control::CatalogEntry> operations() const noexcept override { return inner_ ? inner_->operations() : std::span<const control::CatalogEntry>{}; }
    std::uint64_t state_hash() const override { return inner_ ? inner_->state_hash() : 0; }
    void operate(std::string_view operation, const meng::agent::Request& request, meng::agent::Answer& answer) override {
        if (!inner_) return answer.fail(openas::error_code::failed, std::format("`{}` is not active: enable it (workbench.plugin.enable)", plugin_));
        inner_->operate(operation, request, answer);
    }
    meng::agent::Design* design() noexcept override { return inner_ ? inner_->design() : nullptr; }

private:
    std::string plugin_, name_;
    ScriptSubject* inner_ = nullptr;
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

// A plugin's catalog: its declaration (`<product>.ops.xdef.ts`) evaluated with `defineOps` alone — a plugin lives in
// a project or a person's directory, in no workspace whose registry mlibs.ops would read — or its snapshot read.
std::expected<mlibs::ops::Catalog, std::vector<std::string>> read_plugin_catalog(const std::filesystem::path& file) {
    const std::string name = mcpplibs::os::fs::utf8(file.filename());
    if (!name.ends_with(".ts")) return mlibs::ops::read_catalog_file(file);
    // mlibs.ops's kind as its manifest declares it (`kinds = { ops = 2 }`), the one define function a catalog takes.
    constexpr std::array<mlibs::ts::DefinedKind, 1> kinds{mlibs::ts::DefinedKind{"ops", 2}};
    const auto data = mlibs::ts::evaluate(file, {.modules = {{"mlibs/define", mlibs::ts::define_module(kinds)}}});
    if (!data) return std::unexpected(std::vector<std::string>{std::format("{}: {}", name, data.error().message)});
    if (data->kind != "ops") return std::unexpected(std::vector<std::string>{std::format("{}: its default export is a `{}`, not defineOps(…) from \"mlibs/define\"", name, data->kind)});
    return mlibs::ops::read_catalog(data->snapshot(), name);
}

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
        std::unique_ptr<Stable> stable;           // a script's subject as served: the same across reloads
        std::optional<std::string> kept;          // a script's state, saved across a reload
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
        if (manifest.tier == Tier::service) return std::format("`{}` runs as a service (a process of its own): this host serves built-in and script plugins in 0.1.0", manifest.name);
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

    std::expected<void, std::string> start(Held& one) {
        Manifest& manifest = one.entry.manifest;
        if (one.entry.state == PluginState::active) return {};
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
            // Its catalog: what it may serve, each operation within the effects it declares.
            std::optional<mlibs::ops::Catalog> catalog;
            for (const std::string& file : manifest.catalogs) {
                auto read = read_plugin_catalog(one.entry.directory / mcpplibs::os::fs::from_utf8(file));
                if (!read) {
                    std::string said;
                    for (const std::string& problem : read.error()) said += std::format("{}{}", said.empty() ? "" : "; ", problem);
                    return fail(std::format("`{}`'s catalog {}: {}", manifest.name, file, said));
                }
                if (!catalog) catalog = std::move(*read);
                else std::ranges::move(read->operations, std::back_inserter(catalog->operations));
            }
            if (!catalog) return fail(std::format("`{}` has an entry but no catalog: its operations are declared in one (catalogs: [\"<product>.ops.xdef.ts\"])", manifest.name));
            for (const mlibs::ops::Operation& operation : catalog->operations)
                if (!std::ranges::contains(manifest.effects, operation.effect))
                    return fail(std::format("`{}`'s operation `{}` is `{}`, which its manifest does not declare (effects: {}): a plugin does no more than it says",
                                            manifest.name, operation.name, operation.effect, [&] {
                                                std::string said;
                                                for (const std::string& effect : manifest.effects) said += std::format("{}{}", said.empty() ? "" : ", ", effect);
                                                return said.empty() ? std::string("none") : said;
                                            }()));
            const Manifest copy = manifest;
            // Its own budget, where it declares one, within the host's limits.
            ScriptLimits limits = options.limits;
            if (manifest.time_budget.count() > 0) limits.time = std::min(limits.time, manifest.time_budget);
            if (manifest.memory_budget > 0) limits.memory_bytes = std::min(limits.memory_bytes, manifest.memory_budget);
            auto script = ScriptContext::open(one.entry.directory / mcpplibs::os::fs::from_utf8(manifest.entry),
                                              [this, copy](std::string_view request) {
                                                  if (!options.request) return std::string(R"({"error":{"code":"refused","text":"this host answers no plugin's requests"}})");
                                                  return options.request(copy, request);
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
                                                         std::move(authored));
            // What it kept before a reload, given back.
            if (one.kept && one.script->script().keeps_state()) {
                if (auto restored = one.script->script().restore(*one.kept); !restored) {
                    one.script.reset();
                    one.kept.reset();
                    return fail(std::format("`{}` could not take its state back after the reload: {}", manifest.name, restored.error()));
                }
            }
            one.kept.reset();
            one.entry.usage.memory = one.script->memory();
            if (!one.stable) one.stable = std::make_unique<Stable>(manifest.name);
            one.stable->hold(one.script.get());
        }
        one.entry.state = PluginState::active;
        one.entry.why.clear();
        tell("activated", one);
        return {};
    }
    void stop(Held& one) {
        if (one.entry.state != PluginState::active) return;
        // Those that require it stop first.
        for (auto& other : held)
            if (other->entry.state == PluginState::active &&
                std::ranges::any_of(other->entry.manifest.requirements, [&](const Requirement& requirement) { return requirement.name == one.entry.manifest.name; }))
                stop(*other);
        one.served.clear();
        one.builtin.reset();
        if (one.stable) one.stable->hold(nullptr);
        one.script.reset();
        one.entry.usage.memory = 0;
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
            std::vector<std::filesystem::path> files;
            std::error_code error;
            // What is hidden (a design's history, `.mstudio/`) is not its code.
            for (auto file = std::filesystem::recursive_directory_iterator(one.entry.directory, error); file != std::filesystem::recursive_directory_iterator();
                 file.increment(error)) {
                if (mcpplibs::os::fs::utf8(file->path().filename()).starts_with('.')) {
                    if (file->is_directory(error)) file.disable_recursion_pending();
                    continue;
                }
                if (file->is_regular_file(error)) files.push_back(file->path());
            }
            std::ranges::sort(files);
            for (const auto& file : files) hash.str(mcpplibs::os::fs::generic_utf8(file.lexically_relative(one.entry.directory))).str(read_text(file));
        }
        return hash.value();
    }
    // A plugin from its manifest's file: its name, or its problems (a name found twice is one).
    std::expected<std::string, std::vector<Problem>> add(const std::filesystem::path& file);
    std::vector<std::string> activate_where(const std::function<bool(const Manifest&)>& wanted) {
        std::vector<std::string> out;
        for (auto& one : held)
            if (one->entry.state == PluginState::enabled && wanted(one->entry.manifest))
                if (start(*one)) out.push_back(one->entry.manifest.name);
        return out;
    }
};

PluginHost::PluginHost(HostOptions options) : impl_(std::make_unique<Impl>()) { impl_->options = std::move(options); }
PluginHost::~PluginHost() = default;

void PluginHost::add_builtin(Manifest manifest, Builtin make) {
    auto one = std::make_unique<Impl::Held>();
    one->entry.manifest = std::move(manifest);
    one->entry.builtin = true;
    one->make = std::move(make);
    one->entry.code = Impl::code_of(*one);
    impl_->held.push_back(std::move(one));
}

std::vector<Problem> PluginHost::discover(const std::filesystem::path& directory) {
    std::vector<Problem> problems;
    std::error_code error;
    std::vector<std::filesystem::path> found;
    for (const auto& folder : std::filesystem::directory_iterator(directory, error)) {
        if (!folder.is_directory()) continue;
        for (const auto& file : std::filesystem::directory_iterator(folder.path(), error)) {
            const std::string name = mcpplibs::os::fs::utf8(file.path().filename());
            if (name.ends_with(std::string(manifest_suffix) + ".ts") || name.ends_with(std::string(manifest_suffix) + ".json")) found.push_back(file.path());
        }
    }
    std::ranges::sort(found);
    for (const auto& file : found) {
        auto added = impl_->add(file);
        if (!added) std::ranges::move(added.error(), std::back_inserter(problems));
    }
    return problems;
}

std::expected<std::string, std::vector<Problem>> PluginHost::discover_plugin(const std::filesystem::path& directory) {
    std::vector<std::filesystem::path> found;
    std::error_code error;
    for (const auto& file : std::filesystem::directory_iterator(directory, error)) {
        const std::string name = mcpplibs::os::fs::utf8(file.path().filename());
        if (name.ends_with(std::string(manifest_suffix) + ".ts") || name.ends_with(std::string(manifest_suffix) + ".json")) found.push_back(file.path());
    }
    if (found.size() != 1)
        return std::unexpected(std::vector<Problem>{{.pointer = "",
                                                     .text = std::format("{} holds {} manifests: a plugin's directory holds one, <name>.plugin.xdef.ts",
                                                                         mcpplibs::os::fs::generic_utf8(directory), found.size()),
                                                     .hint = "mstudio plugin new <name> writes one"}});
    return impl_->add(found.front());
}

std::expected<std::string, std::vector<Problem>> PluginHost::Impl::add(const std::filesystem::path& file) {
    std::vector<Problem> problems;
    {
        auto manifest = load_manifest(file);
        if (!manifest) {
            for (Problem problem : manifest.error()) {
                if (!problem.text.starts_with(mcpplibs::os::fs::utf8(file))) problem.text = std::format("{}: {}", mcpplibs::os::fs::generic_utf8(file), problem.text);
                problems.push_back(std::move(problem));
            }
            return std::unexpected(std::move(problems));
        }
        if (find(manifest->name)) {
            problems.push_back({.pointer = "/plugin/name", .text = std::format("{}: `{}` is here twice; the first found is kept", mcpplibs::os::fs::generic_utf8(file), manifest->name)});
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
    if (manifest.kinds.empty() && manifest.operations.empty() && manifest.domains.empty()) return activate(name);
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
    // Its state, kept for the code that follows (what it was asked to remember survives an edit of its code).
    if (was_active && one->script && one->script->script().keeps_state()) {
        auto saved = one->script->script().save();
        if (!saved) return std::unexpected(std::format("`{}`'s state could not be kept: {}", name, saved.error()));
        one->kept = std::move(*saved);
    }
    impl_->stop(*one);
    one->entry.code = Impl::code_of(*one);  // seen, whether it reads or not: a broken edit is said once
    if (!one->manifest_file.empty()) {
        auto manifest = load_manifest(one->manifest_file);
        if (!manifest) return std::unexpected(to_text(manifest.error()));
        one->entry.manifest = std::move(*manifest);
    }
    one->entry.code = Impl::code_of(*one);
    impl_->tell("reloaded", *one);
    if (one->entry.state == PluginState::failed) one->entry.state = PluginState::enabled;
    return was_active || one->entry.state == PluginState::enabled ? impl_->start(*one) : std::expected<void, std::string>{};
}

bool PluginHost::changed(std::string_view name) const {
    const Impl::Held* one = impl_->find(name);
    return one && !one->manifest_file.empty() && Impl::code_of(*one) != one->entry.code;
}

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

// A script's memory is read when its usage is: measuring walks its heap, too much to do after every call.
std::vector<const PluginEntry*> PluginHost::plugins() const {
    std::vector<const PluginEntry*> out;
    for (const auto& one : impl_->held) {
        if (one->script) one->entry.usage.memory = one->script->memory();
        out.push_back(&one->entry);
    }
    return out;
}

const PluginEntry* PluginHost::find(std::string_view name) const {
    Impl::Held* one = impl_->find(name);
    if (one && one->script) one->entry.usage.memory = one->script->memory();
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
    for (const std::string& name : order()) {
        Impl::Held* one = impl_->find(name);
        if (!one || one->entry.state != PluginState::active) continue;
        for (const auto& served : one->served) out.push_back(served.get());
        if (one->script && one->stable) out.push_back(one->stable.get());
    }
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
