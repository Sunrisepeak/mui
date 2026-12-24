module omui.ui.palette;

import std;
import omui.core;
import meng.agent.control;
import openas;
import mlibs.json;
import mlibs.apart;

namespace omui::palette {

namespace {

std::string lower(std::string_view text) {
    std::string out(text);
    for (char& letter : out) letter = static_cast<char>(std::tolower(static_cast<unsigned char>(letter)));
    return out;
}

[[nodiscard]] std::vector<std::string> words_of(std::string_view text) {
    std::vector<std::string> out;
    for (const auto part : std::views::split(text, ' '))
        if (const std::string_view word(part.begin(), part.end()); !word.empty()) out.push_back(lower(word));
    return out;
}

[[nodiscard]] Effect effect_of(openas::Effect effect) noexcept {
    switch (effect) {
        case openas::Effect::read: return Effect::read;
        case openas::Effect::reversible: return Effect::reversible;
        case openas::Effect::irreversible: return Effect::irreversible;
        default: return Effect::external;
    }
}

// JSON as a Value (a `json` parameter's text).
[[nodiscard]] Value value_of(const mlibs::json::Node& node) {
    if (node.is_object()) {
        Value out{Value::Map{}};
        for (const auto& [key, member] : node.members()) out.set(key, value_of(member));
        return out;
    }
    if (node.is_array()) {
        Value::List list;
        for (std::size_t index = 0; index < node.size(); ++index) list.push_back(value_of(node[index]));
        return Value(std::move(list));
    }
    if (const auto text = node.text()) return Value(*text);
    if (const auto flag = node.boolean()) return Value(*flag);
    if (const auto number = node.number()) return *number == std::floor(*number) && std::abs(*number) < 9e15 ? Value(static_cast<std::int64_t>(*number)) : Value(*number);
    return {};
}

[[nodiscard]] bool fits(const Param& param, const Value& value) {
    const std::string& type = param.type;
    if (type == "bool") return value.type() == Value::Type::boolean;
    if (type == "integer") return value.type() == Value::Type::integer;
    if (type == "number" || type == "seconds") return value.is_number();
    if (type == "string") return value.type() == Value::Type::text;
    return true;  // json, and a named kind: the catalog's runner reads it
}

}  // namespace

// ── The set ─────────────────────────────────────────────────────────────

void CommandSet::remove(std::string_view source) {
    for (std::size_t index = commands_.size(); index-- > 0;)
        if (commands_[index].source == source) commands_.erase(commands_.begin() + static_cast<std::ptrdiff_t>(index)), runners_.erase(runners_.begin() + static_cast<std::ptrdiff_t>(index));
}

void CommandSet::add(Command command, Runner runner) {
    if (command.id.empty()) command.id = command.operation;
    // The operation's name where no other set has it, else with its source.
    if (std::ranges::any_of(commands_, [&](const Command& other) { return other.id == command.id; })) command.id = command.source + "." + command.operation;
    runners_.push_back({command.source, std::move(runner)});
    commands_.push_back(std::move(command));
}

// A catalog's summary as a command's name: its first clause, before what explains it; the summary whole is still what is
// searched (`match`).
std::string name_of(std::string_view summary) {
    std::size_t end = summary.size();
    for (const std::string_view stop : {" — ", ": ", "; ", ". ", " (", ", as "}) end = std::min(end, summary.find(stop));
    std::string out(summary.substr(0, end));
    std::erase(out, '`');
    return out;
}

void CommandSet::add_catalog(std::string source, std::span<const meng::agent::control::CatalogEntry> entries, Runner runner) {
    mlibs::apart::bring_data();  // their parameters' words, where a page carries them apart
    remove(source);
    for (const meng::agent::control::CatalogEntry& entry : entries) {
        Command command;
        command.source = source;
        command.operation = std::string(entry.operation.name);
        command.title = entry.summary.empty() ? command.operation : name_of(entry.summary);
        command.about = std::string(entry.summary);
        command.keywords = std::string(entry.keywords);
        command.effect = effect_of(entry.operation.effect);
        command.person = entry.operation.person;
        for (const meng::agent::control::Parameter& parameter : entry.parameters) {
            Param param{std::string(parameter.name), std::string(parameter.type), std::string(parameter.doc), {}, parameter.optional};
            for (const std::string& word : words_of(parameter.values)) param.values.push_back(word);
            command.params.push_back(std::move(param));
        }
        add(std::move(command), runner);
    }
}

const Command* CommandSet::find(std::string_view id) const noexcept {
    const auto at = std::ranges::find(commands_, id, &Command::id);
    return at == commands_.end() ? nullptr : &*at;
}

std::vector<const Command*> CommandSet::match(std::string_view query) const {
    const std::vector<std::string> words = words_of(query);
    std::vector<const Command*> out;
    for (const Command& command : commands_) {
        const std::string said = lower(command.operation + " " + command.title + " " + command.about + " " + command.keywords);
        if (std::ranges::all_of(words, [&](const std::string& word) { return said.contains(word); })) out.push_back(&command);
    }
    std::ranges::stable_sort(out, [&](const Command* a, const Command* b) {
        const auto starts = [&](const Command* command) { return !words.empty() && (lower(command->title).starts_with(words.front()) || lower(command->operation).starts_with(words.front())); };
        if (starts(a) != starts(b)) return starts(a);
        if (a->person != b->person) return a->person;
        return a->id < b->id;
    });
    return out;
}

Outcome CommandSet::run(const Command& command, const Value& args, std::string_view answer, const Actor& by) const {
    const std::size_t index = static_cast<std::size_t>(&command - commands_.data());
    if (index >= commands_.size()) return {false, "that command is not of this set", {}};
    if (command.person && by.kind != "person")
        return {false, std::format("`{}` is for the person at the machine: ask them to run it", command.id), {}};
    for (const Param& param : command.params) {
        const Value* value = args.get(param.name);
        if (!value || value->is_null()) {
            if (param.optional) continue;
            return {false, std::format("`{}` needs `{}` ({}{}): {{\"{}\": …}}", command.id, param.name, param.type, param.doc.empty() ? "" : ", " + param.doc, param.name), {}};
        }
        if (!fits(param, *value)) return {false, std::format("`{}` of `{}` is {}, not {}", param.name, command.id, name(value->type()), param.type), {}};
        if (!param.values.empty() && value->type() == Value::Type::text && !std::ranges::contains(param.values, std::string(value->as_string()))) {
            std::string set;
            for (const std::string& word : param.values) set += (set.empty() ? "" : ", ") + word;
            return {false, std::format("`{}` of `{}` takes {}, not `{}`", param.name, command.id, set, value->as_string()), {}};
        }
    }
    if (command.asks() && answer != "yes")
        return {false, std::format("`{}` is {}: it runs only when it is answered \"yes\"", command.id, command.effect == Effect::external ? "an operation that reaches outside" : "an operation that cannot be taken back"), {}};
    return runners_[index].runner({command.source, command.operation, args.is_null() ? Value(Value::Map{}) : args, std::string(answer), by});
}

CommandSet& command_set(std::string_view name) {
    static std::map<std::string, CommandSet, std::less<>> sets;
    const auto at = sets.find(name);
    return at != sets.end() ? at->second : sets.emplace(std::string(name), CommandSet{}).first->second;
}

std::expected<Value, std::string> read_argument(const Param& param, std::string_view text) {
    std::string_view trimmed = text;
    while (trimmed.starts_with(' ')) trimmed.remove_prefix(1);
    while (trimmed.ends_with(' ')) trimmed.remove_suffix(1);
    const std::string& type = param.type;
    Value value;
    if (type == "bool") {
        const std::string word = lower(trimmed);
        if (word == "yes" || word == "true" || word == "on" || word == "1") value = Value(true);
        else if (word == "no" || word == "false" || word == "off" || word == "0") value = Value(false);
        else return std::unexpected(std::format("`{}` is yes or no", param.name));
    } else if (type == "integer") {
        std::int64_t number = 0;
        const auto parsed = std::from_chars(trimmed.data(), trimmed.data() + trimmed.size(), number);
        if (trimmed.empty() || parsed.ec != std::errc{} || parsed.ptr != trimmed.data() + trimmed.size()) return std::unexpected(std::format("`{}` is a whole number", param.name));
        value = Value(number);
    } else if (type == "number" || type == "seconds") {
        double number = 0;
        const auto parsed = std::from_chars(trimmed.data(), trimmed.data() + trimmed.size(), number);
        if (trimmed.empty() || parsed.ec != std::errc{} || parsed.ptr != trimmed.data() + trimmed.size() || !std::isfinite(number)) return std::unexpected(std::format("`{}` is a number", param.name));
        value = Value(number);
    } else if (type == "json") {
        const auto document = mlibs::json::Document::parse(std::string(trimmed), "argument");
        if (!document) return std::unexpected(std::format("`{}` is JSON", param.name));
        value = value_of(document->root());
    } else {
        value = Value(std::string(trimmed));
    }
    if (!param.values.empty()) {
        const std::string word = lower(trimmed);
        if (!std::ranges::contains(param.values, word)) {
            std::string set;
            for (const std::string& one : param.values) set += (set.empty() ? "" : ", ") + one;
            return std::unexpected(std::format("`{}` takes {}", param.name, set));
        }
        value = Value(word);
    }
    return value;
}

}  // namespace omui::palette
