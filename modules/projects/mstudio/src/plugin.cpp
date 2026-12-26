// mstudio:plugin (plugin.cppm): a manifest read from its snapshot, every problem where it is.
module mstudio;

import std;
import meng.agent;
import mlibs.json.reader;
import mlibs.names;
import mlibs.xdef;
import openas;
import mcpplibs.os;
import :reading;

namespace mstudio {

bool dotted_name(std::string_view name) {
    if (name.empty() || name.front() == '.' || name.back() == '.' || name.contains("..")) return false;
    return std::ranges::all_of(name, [](char letter) { return (letter >= 'a' && letter <= 'z') || (letter >= '0' && letter <= '9') || letter == '-' || letter == '.' || letter == '_'; });
}

namespace {

constexpr std::array plugin_fields = std::to_array<std::string_view>(
    {"name", "summary", "version", "role", "tier", "base", "design", "catalogs", "entry", "arguments", "contributes", "activation", "requires", "effects", "services", "author", "budget"});
constexpr std::array contribution_fields = std::to_array<std::string_view>({"editors", "panels", "cards", "widgets", "bar", "importers", "exporters", "settings", "acts", "messages"});
constexpr std::array activation_fields = std::to_array<std::string_view>({"kinds", "operations", "domains"});
constexpr std::array places = std::to_array<std::string_view>({"left", "right", "bottom", "floating"});

using Reading = TextReader;

// The messages of one language, an object of them a level of the key.
void words_in(TextReader& reader, const mlibs::json::Node& at, const std::string& prefix, std::map<std::string, std::string, std::less<>>& out) {
    if (!at.is_object()) return reader.say(at, "a language's words are messages by their keys");
    for (const auto& [key, value] : at.members()) {
        if (value.is_object()) words_in(reader, value, prefix + key + ".", out);
        else if (const auto text = value.text()) out.insert_or_assign(prefix + key, *text);
        else reader.say(value, "a message is a text, or an object of them");
    }
}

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

std::string to_text(const std::vector<mlibs::json::Problem>& problems) {
    std::string out;
    for (const mlibs::json::Problem& problem : problems)
        out += std::format("{}{}{}: {}{}", out.empty() ? "" : "\n", problem.at.empty() ? "/" : problem.at,
                           problem.line ? std::format(" (line {}, column {})", problem.line, problem.column) : std::string(), problem.message,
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

std::expected<Manifest, std::vector<mlibs::json::Problem>> read_manifest(std::string_view snapshot, std::string_view file) {
    auto document = snapshot_of(snapshot, file, "plugin", "export default definePlugin({ … }) from \"mstudio/define\"");
    if (!document) return std::unexpected(std::move(document.error()));
    Reading reader(*document);
    const auto root = document->root();
    const auto plugin = root["plugin"];
    if (!plugin.is_object()) {
        reader.say(root, "a plugin's manifest is an object", "definePlugin({ name: \"…\", version: \"0.1.0\", role: \"view\", tier: \"script\" })");
        return std::unexpected(std::move(reader.problems));
    }
    reader.object(plugin, plugin_fields, "a plugin's manifest");
    Manifest manifest;
    manifest.name = reader.required(plugin["name"], "its name");
    if (!manifest.name.empty() && !dotted_name(manifest.name))
        reader.say(plugin["name"], "a name is words of lowercase letters and digits, a '.' between", "\"animation.timeline\"");
    manifest.summary = reader.optional(plugin["summary"], "what it is, in a line");
    if (manifest.summary.contains('\n') || manifest.summary.size() > 200) reader.say(plugin["summary"], "what it is, in one line of at most 200 bytes");
    const std::string version = reader.required(plugin["version"], "its version");
    if (!version.empty()) {
        if (const auto parsed = parse_version(version)) manifest.version = *parsed;
        else reader.say(plugin["version"], "a version is major.minor.patch", "\"0.1.0\"");
    }
    if (const std::string role = reader.required(plugin["role"], "its role"); !role.empty()) {
        if (const auto parsed = parse_role(role)) manifest.role = *parsed;
        else reader.say(plugin["role"], "a role is domain, view or service");
    }
    if (const std::string tier = reader.required(plugin["tier"], "its tier"); !tier.empty()) {
        if (const auto parsed = parse_tier(tier)) manifest.tier = *parsed;
        else reader.say(plugin["tier"], "a tier is builtin, script or service");
    }
    if (plugin["base"]) manifest.base = reader.optional(plugin["base"], "its base");
    manifest.design = reader.optional(plugin["design"], "the design protocol");
    manifest.catalogs = reader.texts(plugin["catalogs"], "its catalogs");
    manifest.entry = reader.optional(plugin["entry"], "its entry");
    manifest.arguments = reader.texts(plugin["arguments"], "its program's arguments");
    manifest.effects = reader.texts(plugin["effects"], "its effects");
    for (std::size_t index = 0; index < manifest.effects.size(); ++index)
        if (!openas::parse_effect(manifest.effects[index])) reader.say(plugin["effects"][index], "an effect is openas's: read, reversible, irreversible or external");
    manifest.services = reader.texts(plugin["services"], "its services");
    manifest.author = reader.optional(plugin["author"], "its author");
    if (!manifest.author.empty() && !openas::parse(manifest.author))
        reader.say(plugin["author"], "its author is an actor as openas writes one", "\"agent:helper\", \"person:ana\"");
    if (const auto budget = plugin["budget"]) {
        reader.object(budget, {"time", "memory", "processor"}, "a budget", "budget: { time: \"50ms\", memory: \"8MB\" }");
        if (const std::string time = reader.optional(budget["time"], "a call's time"); !time.empty()) {
            if (const auto parsed = parse_time(time)) manifest.time_budget = *parsed;
            else reader.say(budget["time"], "a call's time is a number of ms or s", "\"50ms\"");
        }
        if (const std::string processor = reader.optional(budget["processor"], "its processor time"); !processor.empty()) {
            if (const auto parsed = parse_time(processor)) manifest.processor_budget = *parsed;
            else reader.say(budget["processor"], "its processor time is a number of ms or s", "\"60s\"");
        }
        if (const std::string memory = reader.optional(budget["memory"], "its memory"); !memory.empty()) {
            if (const auto parsed = parse_size(memory)) manifest.memory_budget = *parsed;
            else reader.say(budget["memory"], "its memory is a number of KB, MB or GB", "\"8MB\"");
        }
    }

    if (const auto contributes = plugin["contributes"]) {
        reader.object(contributes, contribution_fields, "a plugin's contributions");
        for (const auto& editor : contributes["editors"].items()) {
            reader.object(editor, {"id", "opens", "view", "layout"}, "an editor");
            manifest.editors.push_back({.id = reader.required(editor["id"], "an editor's id"), .opens = reader.texts(editor["opens"], "the kinds it opens"),
                                        .view = reader.required(editor["view"], "its view"), .layout = editor["layout"] ? editor["layout"].dump() : std::string()});
            if (const std::string& layout = manifest.editors.back().layout; !layout.empty())
                if (const auto read = designer_layout(layout); !read)
                    for (const mlibs::json::Problem& problem : read.error()) reader.say(editor["layout"], std::format("its layout: {}", problem.message), problem.hint);
        }
        for (const auto& panel : contributes["panels"].items()) {
            reader.object(panel, {"id", "view", "place"}, "a panel");
            PanelContribution made{.id = reader.required(panel["id"], "a panel's id"), .view = reader.required(panel["view"], "its view"),
                                   .place = panel["place"] ? reader.optional(panel["place"], "its place") : std::string("right")};
            if (!std::ranges::contains(places, made.place)) reader.say(panel["place"], "a panel's place is left, right, bottom or floating", mlibs::names::nearest(made.place, places));
            manifest.panels.push_back(std::move(made));
        }
        for (const auto& card : contributes["cards"].items()) {
            reader.object(card, {"id", "view"}, "a card");
            manifest.cards.push_back({.id = reader.required(card["id"], "a card's id"), .view = reader.required(card["view"], "its view")});
        }
        for (const auto& widget : contributes["widgets"].items()) {
            reader.object(widget, {"type", "view"}, "a widget");
            WidgetContribution made{.type = reader.required(widget["type"], "the type it shows"), .view = reader.required(widget["view"], "its view")};
            if (!made.type.empty() && !meng::agent::parse_value_type(made.type)) reader.say(widget["type"], "a widget shows a property type of meng.agent.design@1");
            manifest.widgets.push_back(std::move(made));
        }
        manifest.bar = reader.optional(contributes["bar"], "the bar over the window, a view document");
        manifest.importers = reader.texts(contributes["importers"], "the formats it imports");
        manifest.exporters = reader.texts(contributes["exporters"], "the formats it exports");
        if (const auto settings = contributes["settings"]) {
            if (!settings.is_object()) reader.say(settings, "its settings are an object: a name each, with its type and default");
            for (const auto& [name, setting] : settings.members()) {
                reader.object(setting, {"type", "default"}, "a setting");
                Setting made{.name = name, .type = reader.required(setting["type"], "a setting's type"), .value = setting["default"] ? setting["default"].dump() : "null"};
                if (!made.type.empty() && !meng::agent::parse_value_type(made.type)) reader.say(setting["type"], "a setting's type is a property type of meng.agent.design@1");
                manifest.settings.push_back(std::move(made));
            }
        }
        if (const auto acts = contributes["acts"]) {
            if (!acts.is_object()) reader.say(acts, "its acts are a table: an operation of its own, and how it is shown");
            else manifest.acts = acts.dump();
        }
        if (const auto messages = contributes["messages"]) {
            for (const auto& [language, words] : messages.members()) words_in(reader, words, {}, manifest.messages[language]);
            if (!messages.is_object() || !messages["en"])
                reader.say(messages, "its words are a table for each language, English among them", "messages: { en: { title: \"Notes\" }, \"zh-Hans\": { title: \"便笺\" } }");
            else
                for (const auto& [language, words] : manifest.messages)
                    for (const auto& [key, message] : words)
                        if (!manifest.messages["en"].contains(key)) reader.say(messages[language], std::format("`{}` is in `{}` and not in English, which every reader falls back to", key, language));
        }
    }
    if (const auto activation = plugin["activation"]) {
        reader.object(activation, activation_fields, "a plugin's activation");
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
        if (!dotted_name(requirement.name) || !range_reads) reader.say(plugin["requires"][index], "a requirement is a plugin's name and a version range", "\"hanim.design@^0.1\"");
        manifest.requirements.push_back(std::move(requirement));
    }

    // What the roles and tiers allow (D-332): a service has no face, and nor has a process; a domain names its protocol.
    if (manifest.tier == Tier::service && manifest.has_face())
        reader.say(plugin["contributes"], "a service runs in a process of its own and has no face: its views are a script plugin's",
                   "move the editors, panels, cards, widgets and the bar to a script plugin that requires this one");
    if (manifest.role == Role::service && manifest.has_face()) reader.say(plugin["contributes"], "a service plugin has no face", "role: \"view\" for a plugin with editors or panels");
    if (manifest.role == Role::view && !manifest.has_face()) reader.say(plugin["role"], "a view plugin contributes an editor, a panel, a card, a widget or a bar");
    if (manifest.role == Role::domain && manifest.design.empty()) reader.say(plugin["design"], "a domain plugin names the protocol it implements", "design: \"meng.agent.design@1\"");
    if (manifest.tier == Tier::service && manifest.entry.empty()) reader.say(plugin["entry"], "a service names its program", "entry: \"bin/tables\"");
    if (manifest.tier != Tier::service && !manifest.arguments.empty()) reader.say(plugin["arguments"], "arguments are a service's program's");
    if (manifest.tier == Tier::script && manifest.entry.empty() && !manifest.has_face())
        reader.say(plugin["entry"], "a script plugin has an entry module or views", "entry: \"main.ts\"");
    if (!manifest.base.empty()) {
        const auto at = manifest.base.find('@');
        int major = 0;
        const std::string_view number = at == std::string::npos ? std::string_view() : std::string_view(manifest.base).substr(at + 1);
        const auto [end, error] = std::from_chars(number.data(), number.data() + number.size(), major);
        if (at == std::string::npos || manifest.base.substr(0, at) != "workbench" || error != std::errc{} || end != number.data() + number.size())
            reader.say(plugin["base"], "its base is the workbench's interface and its major version", std::format("\"{}\"", workbench_interface));
    }
    if (!reader.problems.empty()) return std::unexpected(std::move(reader.problems));
    return manifest;
}

std::expected<Manifest, std::vector<mlibs::json::Problem>> load_manifest(const std::filesystem::path& file) {
    auto snapshot = declared_snapshot(file, "plugin");
    if (!snapshot) return std::unexpected(std::move(snapshot.error()));
    return read_manifest(*snapshot, mcpplibs::os::fs::generic_utf8(file));
}

}  // namespace mstudio
