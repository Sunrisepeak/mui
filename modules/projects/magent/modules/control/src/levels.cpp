// meng.agent.control: the four levels and their kind, `policy@1` (control.cppm; the design 2026-12-20 §13.4).
module meng.agent.control;

import std;
import openas;
import mlibs.json;

namespace meng::agent::control {

namespace {

constexpr std::array<std::string_view, 4> level_names{"observe", "propose", "edit", "open"};

std::string words() {
    std::string out;
    for (const std::string_view name : level_names) out += std::format("{}{}", out.empty() ? "" : ", ", name);
    return out;
}

}  // namespace

std::optional<Level> parse_level(std::string_view text) noexcept {
    for (std::size_t index = 0; index < level_names.size(); ++index)
        if (level_names[index] == text) return static_cast<Level>(index);
    return std::nullopt;
}

std::string_view level_name(Level level) noexcept { return level_names[static_cast<std::size_t>(level)]; }

Restrictions restrictions_of(Level level, std::span<const std::string> merges) {
    switch (level) {
    case Level::observe: return {.cap = openas::Cap{openas::Effect::read}, .enabled = {}, .input = {}, .mode = {}, .operations = {}};
    case Level::propose: {
        std::vector<std::string> out;
        for (const std::string& merge : merges) out.push_back("!" + merge);
        if (out.empty()) out.push_back("*");
        return {.cap = openas::Cap{openas::Effect::reversible}, .enabled = {}, .input = {}, .mode = {}, .operations = std::move(out)};
    }
    case Level::edit: return {.cap = {}, .enabled = {}, .input = {}, .mode = Mode::dual_user, .operations = {}};
    case Level::open: return {};
    }
    return {};
}

Policy policy_of(Level level, std::span<const std::string> merges) {
    Policy policy;
    policy.mode = level == Level::open ? Mode::development : Mode::dual_user;
    policy.source = std::format("level:{}", level_name(level));
    policy.user = restrictions_of(level, merges);
    return policy;
}

Level Levels::of(const openas::Actor& actor) const {
    const auto own = agents.find(openas::short_form(actor));
    return own != agents.end() ? own->second : level;
}

std::expected<Levels, std::string> read_levels(std::string_view snapshot) {
    auto parsed = mlibs::json::Document::parse(snapshot, "policy");
    if (!parsed) return std::unexpected(std::format("policy@1: {}", parsed.error().message));  // where: line and column
    const auto root = parsed->root();
    if (root["$format"].text().value_or("") != "policy@1")
        return std::unexpected(std::string("/$format: a policy's snapshot is {\"$format\":\"policy@1\",\"policy\":{…}}"));
    const auto body = root["policy"];
    if (!body.is_object()) return std::unexpected(std::string("/policy: an object with `level`, and `agents` and `merges` when wanted"));
    Levels out;
    for (const auto& [key, value] : body.members())
        if (key != "level" && key != "agents" && key != "merges")
            return std::unexpected(std::format("/policy/{}: no such field (a policy has level, agents, merges)", key));
    if (const auto level = body["level"]; level) {
        const auto parsed_level = parse_level(level.text().value_or(""));
        if (!parsed_level) return std::unexpected(std::format("/policy/level: one of {}", words()));
        out.level = *parsed_level;
    }
    for (const auto& [actor, level] : body["agents"].members()) {
        const auto named = openas::parse(actor);
        if (!named) return std::unexpected(std::format("/policy/agents/{}: an actor as openas writes one (`agent:helper`)", mlibs::json::escape(actor)));
        const auto parsed_level = parse_level(level.text().value_or(""));
        if (!parsed_level) return std::unexpected(std::format("/policy/agents/{}: one of {}", mlibs::json::escape(actor), words()));
        out.agents.insert_or_assign(openas::short_form(*named), *parsed_level);
    }
    if (const auto merges = body["merges"]; merges) {
        if (!merges.is_array()) return std::unexpected(std::string("/policy/merges: a list of operations (`design.history.merge`, `*.history.merge`)"));
        out.merges.clear();
        for (std::size_t index = 0; index < merges.size(); ++index) {
            const auto merge = merges[index].text();
            if (!merge || merge->empty()) return std::unexpected(std::format("/policy/merges/{}: an operation's name or pattern", index));
            out.merges.push_back(*merge);
        }
    }
    return out;
}

std::string write_levels(const Levels& levels) {
    std::string out = std::format(R"({{"$format":"policy@1","policy":{{"level":"{}")", level_name(levels.level));
    if (!levels.agents.empty()) {
        out += ",\"agents\":{";
        bool comma = false;
        for (const auto& [actor, level] : levels.agents) {
            out += std::format("{}{}:\"{}\"", comma ? "," : "", mlibs::json::quote(actor), level_name(level));
            comma = true;
        }
        out += "}";
    }
    out += ",\"merges\":[";
    for (std::size_t index = 0; index < levels.merges.size(); ++index) out += std::format("{}{}", index ? "," : "", mlibs::json::quote(levels.merges[index]));
    return out + "]}}";
}

}  // namespace meng::agent::control
