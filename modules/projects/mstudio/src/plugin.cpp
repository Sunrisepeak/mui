// mstudio:plugin (plugin.cppm): a manifest read from its snapshot, every problem where it is.
module mstudio;

import std;
import meng.agent;
import mlibs.json;
import mlibs.names;
import mlibs.xdef;
import openas;
import mcpplibs.os;

namespace mstudio {

namespace {

constexpr std::array plugin_fields = std::to_array<std::string_view>(
    {"name", "summary", "version", "role", "tier", "base", "design", "catalogs", "entry", "arguments", "contributes", "activation", "requires", "effects", "services", "author", "budget"});
constexpr std::array contribution_fields = std::to_array<std::string_view>({"editors", "panels", "cards", "widgets", "importers", "exporters", "settings"});
constexpr std::array activation_fields = std::to_array<std::string_view>({"kinds", "operations", "domains"});
constexpr std::array places = std::to_array<std::string_view>({"left", "right", "bottom", "floating"});

// A name of words: lowercase letters, digits and '-', '.' between words.
bool dotted_name(std::string_view name) {
    if (name.empty() || name.front() == '.' || name.back() == '.' || name.contains("..")) return false;
    return std::ranges::all_of(name, [](char letter) { return (letter >= 'a' && letter <= 'z') || (letter >= '0' && letter <= '9') || letter == '-' || letter == '.' || letter == '_'; });
}

// What collects a document's problems as it is read.
struct Reader {
    const mlibs::json::Document& document;
    std::vector<Problem> problems;

    void add(const mlibs::json::Node& at, std::string text, std::string hint = {}) {
        const auto said = document.problem(at, std::move(text), std::move(hint));
        problems.push_back({.pointer = said.at, .text = said.message, .hint = said.hint, .line = said.line, .column = said.column});
    }
    // Every member is one the kind has.
    void fields(const mlibs::json::Node& object, std::span<const std::string_view> known, std::string_view what) {
        for (const auto& [key, value] : object.members())
            if (!std::ranges::contains(known, key)) add(value, std::format("no field of {}", what), mlibs::names::nearest(key, known));
    }
    std::string text(const mlibs::json::Node& at, std::string_view what, bool required) {
        if (!at) {
            if (required) add(at, std::format("{} is missing", what));
            return {};
        }
        if (!at.is_string()) {
            add(at, std::format("{} is text", what));
            return {};
        }
        return *at.text();
    }
    std::vector<std::string> texts(const mlibs::json::Node& at, std::string_view what) {
        std::vector<std::string> out;
        if (!at) return out;
        if (!at.is_array()) {
            add(at, std::format("{} is a list of text", what));
            return out;
        }
        for (const auto& item : at.items()) {
            if (item.is_string()) out.push_back(*item.text());
            else add(item, std::format("{}: each is text", what));
        }
        return out;
    }
};

// "50ms", "2s"; "8MB", "512KB", "1GB": a budget's amounts.
std::optional<std::chrono::milliseconds> parse_time(std::string_view text) {
    double amount = 0;
    const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), amount);
    if (error != std::errc{} || amount <= 0) return std::nullopt;
    const std::string_view unit(end, static_cast<std::size_t>(text.data() + text.size() - end));
    if (unit == "ms") return std::chrono::milliseconds(static_cast<std::int64_t>(std::ceil(amount)));
    if (unit == "s") return std::chrono::milliseconds(static_cast<std::int64_t>(std::ceil(amount * 1000)));
    return std::nullopt;
}
std::optional<std::size_t> parse_size(std::string_view text) {
    double amount = 0;
    const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), amount);
    if (error != std::errc{} || amount <= 0) return std::nullopt;
    const std::string_view unit(end, static_cast<std::size_t>(text.data() + text.size() - end));
    const double scale = unit == "KB" ? 1024.0 : unit == "MB" ? 1024.0 * 1024 : unit == "GB" ? 1024.0 * 1024 * 1024 : 0;
    if (scale == 0) return std::nullopt;
    return static_cast<std::size_t>(amount * scale);
}

std::optional<Role> parse_role(std::string_view text) {
    if (text == "domain") return Role::domain;
    if (text == "view") return Role::view;
    if (text == "service") return Role::service;
    return std::nullopt;
}
std::optional<Tier> parse_tier(std::string_view text) {
    if (text == "builtin") return Tier::builtin;
    if (text == "script") return Tier::script;
    if (text == "service") return Tier::service;
    return std::nullopt;
}

}  // namespace

std::string to_text(const std::vector<Problem>& problems) {
    std::string out;
    for (const Problem& problem : problems)
        out += std::format("{}{}{}: {}{}", out.empty() ? "" : "\n", problem.pointer.empty() ? "/" : problem.pointer,
                           problem.line ? std::format(" (line {}, column {})", problem.line, problem.column) : std::string(), problem.text,
                           problem.hint.empty() ? std::string() : std::format(" ({})", problem.hint));
    return out;
}

std::string_view role_name(Role role) noexcept {
    switch (role) {
        case Role::domain: return "domain";
        case Role::view: return "view";
        case Role::service: return "service";
    }
    return "view";
}
std::string_view tier_name(Tier tier) noexcept {
    switch (tier) {
        case Tier::builtin: return "builtin";
        case Tier::script: return "script";
        case Tier::service: return "service";
    }
    return "builtin";
}

std::optional<Version> parse_version(std::string_view text) {
    Version version;
    int* parts[] = {&version.major, &version.minor, &version.patch};
    std::size_t at = 0;
    for (std::size_t index = 0; index < 3; ++index) {
        const auto [end, error] = std::from_chars(text.data() + at, text.data() + text.size(), *parts[index]);
        if (error != std::errc{} || *parts[index] < 0) return std::nullopt;
        at = static_cast<std::size_t>(end - text.data());
        if (index < 2) {
            if (at >= text.size() || text[at] != '.') return std::nullopt;
            ++at;
        }
    }
    return at == text.size() ? std::optional(version) : std::nullopt;
}

std::string version_text(const Version& version) { return std::format("{}.{}.{}", version.major, version.minor, version.patch); }

bool Requirement::admits(const Version& version) const {
    if (range == "*") return true;
    const bool caret = range.starts_with('^');
    std::string wanted(caret ? std::string_view(range).substr(1) : std::string_view(range));
    // `^0.1` is `^0.1.0`.
    if (std::ranges::count(wanted, '.') == 1) wanted += ".0";
    const auto least = parse_version(wanted);
    if (!least) return false;
    if (!caret) return version == *least;
    // The same leftmost nonzero part, and at least this.
    if (least->major != 0) return version.major == least->major && version >= *least;
    return version.major == 0 && version.minor == least->minor && version >= *least;
}

std::expected<Manifest, std::vector<Problem>> read_manifest(std::string_view snapshot, std::string_view file) {
    auto document = mlibs::json::Document::parse(snapshot, std::string(file));
    if (!document) {
        const auto& failure = document.error();
        return std::unexpected(std::vector<Problem>{{.pointer = failure.at, .text = failure.message, .hint = failure.hint, .line = failure.line, .column = failure.column}});
    }
    Reader reader{*document, {}};
    const auto root = document->root();
    if (const auto wrong = mlibs::xdef::format_problem(root["$format"].text(), "plugin", 1)) {
        reader.add(root, *wrong, "export default definePlugin({ … }) from \"mstudio/define\"");
        return std::unexpected(std::move(reader.problems));
    }
    const auto plugin = root["plugin"];
    if (!plugin.is_object()) {
        reader.add(root, "a plugin's manifest is an object", "definePlugin({ name: \"…\", version: \"0.1.0\", role: \"view\", tier: \"script\" })");
        return std::unexpected(std::move(reader.problems));
    }
    reader.fields(plugin, plugin_fields, "a plugin's manifest");
    Manifest manifest;
    manifest.name = reader.text(plugin["name"], "its name", true);
    if (!manifest.name.empty() && !dotted_name(manifest.name))
        reader.add(plugin["name"], "a name is words of lowercase letters and digits, a '.' between", "\"animation.timeline\"");
    manifest.summary = reader.text(plugin["summary"], "what it is, in a line", false);
    if (manifest.summary.contains('\n') || manifest.summary.size() > 200) reader.add(plugin["summary"], "what it is, in one line of at most 200 bytes");
    const std::string version = reader.text(plugin["version"], "its version", true);
    if (!version.empty()) {
        if (const auto parsed = parse_version(version)) manifest.version = *parsed;
        else reader.add(plugin["version"], "a version is major.minor.patch", "\"0.1.0\"");
    }
    if (const std::string role = reader.text(plugin["role"], "its role", true); !role.empty()) {
        if (const auto parsed = parse_role(role)) manifest.role = *parsed;
        else reader.add(plugin["role"], "a role is domain, view or service");
    }
    if (const std::string tier = reader.text(plugin["tier"], "its tier", true); !tier.empty()) {
        if (const auto parsed = parse_tier(tier)) manifest.tier = *parsed;
        else reader.add(plugin["tier"], "a tier is builtin, script or service");
    }
    if (plugin["base"]) manifest.base = reader.text(plugin["base"], "its base", false);
    manifest.design = reader.text(plugin["design"], "the design protocol", false);
    manifest.catalogs = reader.texts(plugin["catalogs"], "its catalogs");
    manifest.entry = reader.text(plugin["entry"], "its entry", false);
    manifest.arguments = reader.texts(plugin["arguments"], "its program's arguments");
    manifest.effects = reader.texts(plugin["effects"], "its effects");
    for (std::size_t index = 0; index < manifest.effects.size(); ++index)
        if (!openas::parse_effect(manifest.effects[index])) reader.add(plugin["effects"][index], "an effect is openas's: read, reversible, irreversible or external");
    manifest.services = reader.texts(plugin["services"], "its services");
    manifest.author = reader.text(plugin["author"], "its author", false);
    if (!manifest.author.empty() && !openas::parse(manifest.author))
        reader.add(plugin["author"], "its author is an actor as openas writes one", "\"agent:helper\", \"person:ana\"");
    if (const auto budget = plugin["budget"]) {
        if (!budget.is_object()) reader.add(budget, "its budget is an object", "budget: { time: \"50ms\", memory: \"8MB\" }");
        reader.fields(budget, std::to_array<std::string_view>({"time", "memory", "processor"}), "a budget");
        if (const std::string time = reader.text(budget["time"], "a call's time", false); !time.empty()) {
            if (const auto parsed = parse_time(time)) manifest.time_budget = *parsed;
            else reader.add(budget["time"], "a call's time is a number of ms or s", "\"50ms\"");
        }
        if (const std::string processor = reader.text(budget["processor"], "its processor time", false); !processor.empty()) {
            if (const auto parsed = parse_time(processor)) manifest.processor_budget = *parsed;
            else reader.add(budget["processor"], "its processor time is a number of ms or s", "\"60s\"");
        }
        if (const std::string memory = reader.text(budget["memory"], "its memory", false); !memory.empty()) {
            if (const auto parsed = parse_size(memory)) manifest.memory_budget = *parsed;
            else reader.add(budget["memory"], "its memory is a number of KB, MB or GB", "\"8MB\"");
        }
    }

    if (const auto contributes = plugin["contributes"]) {
        if (!contributes.is_object()) reader.add(contributes, "its contributions are an object");
        reader.fields(contributes, contribution_fields, "a plugin's contributions");
        for (const auto& editor : contributes["editors"].items()) {
            reader.fields(editor, std::to_array<std::string_view>({"id", "opens", "view"}), "an editor");
            manifest.editors.push_back({.id = reader.text(editor["id"], "an editor's id", true), .opens = reader.texts(editor["opens"], "the kinds it opens"),
                                        .view = reader.text(editor["view"], "its view", true)});
        }
        for (const auto& panel : contributes["panels"].items()) {
            reader.fields(panel, std::to_array<std::string_view>({"id", "view", "place"}), "a panel");
            PanelContribution made{.id = reader.text(panel["id"], "a panel's id", true), .view = reader.text(panel["view"], "its view", true),
                                   .place = panel["place"] ? reader.text(panel["place"], "its place", false) : std::string("right")};
            if (!std::ranges::contains(places, made.place)) reader.add(panel["place"], "a panel's place is left, right, bottom or floating", mlibs::names::nearest(made.place, places));
            manifest.panels.push_back(std::move(made));
        }
        for (const auto& card : contributes["cards"].items()) {
            reader.fields(card, std::to_array<std::string_view>({"id", "view"}), "a card");
            manifest.cards.push_back({.id = reader.text(card["id"], "a card's id", true), .view = reader.text(card["view"], "its view", true)});
        }
        for (const auto& widget : contributes["widgets"].items()) {
            reader.fields(widget, std::to_array<std::string_view>({"type", "view"}), "a widget");
            WidgetContribution made{.type = reader.text(widget["type"], "the type it shows", true), .view = reader.text(widget["view"], "its view", true)};
            if (!made.type.empty() && !meng::agent::parse_value_type(made.type)) reader.add(widget["type"], "a widget shows a property type of meng.agent.design@1");
            manifest.widgets.push_back(std::move(made));
        }
        manifest.importers = reader.texts(contributes["importers"], "the formats it imports");
        manifest.exporters = reader.texts(contributes["exporters"], "the formats it exports");
        if (const auto settings = contributes["settings"]) {
            if (!settings.is_object()) reader.add(settings, "its settings are an object: a name each, with its type and default");
            for (const auto& [name, setting] : settings.members()) {
                reader.fields(setting, std::to_array<std::string_view>({"type", "default"}), "a setting");
                Setting made{.name = name, .type = reader.text(setting["type"], "a setting's type", true), .value = setting["default"] ? setting["default"].dump() : "null"};
                if (!made.type.empty() && !meng::agent::parse_value_type(made.type)) reader.add(setting["type"], "a setting's type is a property type of meng.agent.design@1");
                manifest.settings.push_back(std::move(made));
            }
        }
    }
    if (const auto activation = plugin["activation"]) {
        reader.fields(activation, activation_fields, "a plugin's activation");
        manifest.kinds = reader.texts(activation["kinds"], "the kinds that activate it");
        manifest.operations = reader.texts(activation["operations"], "the operations that activate it");
        manifest.domains = reader.texts(activation["domains"], "the domains that activate it");
    }
    const auto required = reader.texts(plugin["requires"], "what it requires");
    for (std::size_t index = 0; index < required.size(); ++index) {
        const auto at = required[index].find('@');
        Requirement requirement{.name = required[index].substr(0, at), .range = at == std::string::npos ? std::string("*") : required[index].substr(at + 1)};
        const bool range_reads = requirement.range == "*" || parse_version(requirement.range.starts_with('^') ? requirement.range.substr(1) : requirement.range) ||
                                 parse_version((requirement.range.starts_with('^') ? requirement.range.substr(1) : requirement.range) + ".0");
        if (!dotted_name(requirement.name) || !range_reads) reader.add(plugin["requires"][index], "a requirement is a plugin's name and a version range", "\"hanim.design@^0.1\"");
        manifest.requirements.push_back(std::move(requirement));
    }

    // What the roles and tiers allow (D-332): a service has no face, and nor has a process; a domain names its protocol.
    if (manifest.tier == Tier::service && manifest.has_face())
        reader.add(plugin["contributes"], "a service runs in a process of its own and has no face: its views are a script plugin's",
                   "move the editors, panels, cards and widgets to a script plugin that requires this one");
    if (manifest.role == Role::service && manifest.has_face()) reader.add(plugin["contributes"], "a service plugin has no face", "role: \"view\" for a plugin with editors or panels");
    if (manifest.role == Role::view && !manifest.has_face()) reader.add(plugin["role"], "a view plugin contributes an editor, a panel, a card or a widget");
    if (manifest.role == Role::domain && manifest.design.empty()) reader.add(plugin["design"], "a domain plugin names the protocol it implements", "design: \"meng.agent.design@1\"");
    if (manifest.tier == Tier::service && manifest.entry.empty()) reader.add(plugin["entry"], "a service names its program", "entry: \"bin/tables\"");
    if (manifest.tier != Tier::service && !manifest.arguments.empty()) reader.add(plugin["arguments"], "arguments are a service's program's");
    if (manifest.tier == Tier::script && manifest.entry.empty() && !manifest.has_face())
        reader.add(plugin["entry"], "a script plugin has an entry module or views", "entry: \"main.ts\"");
    if (!manifest.base.empty()) {
        const auto at = manifest.base.find('@');
        int major = 0;
        const std::string_view number = at == std::string::npos ? std::string_view() : std::string_view(manifest.base).substr(at + 1);
        const auto [end, error] = std::from_chars(number.data(), number.data() + number.size(), major);
        if (at == std::string::npos || manifest.base.substr(0, at) != "workbench" || error != std::errc{} || end != number.data() + number.size())
            reader.add(plugin["base"], "its base is the workbench's interface and its major version", std::format("\"{}\"", workbench_interface));
    }
    if (!reader.problems.empty()) return std::unexpected(std::move(reader.problems));
    return manifest;
}

std::expected<Manifest, std::vector<Problem>> load_manifest(const std::filesystem::path& file) {
    auto snapshot = declared_snapshot(file, "plugin");
    if (!snapshot) return std::unexpected(std::move(snapshot.error()));
    return read_manifest(*snapshot, mcpplibs::os::fs::generic_utf8(file));
}

}  // namespace mstudio
