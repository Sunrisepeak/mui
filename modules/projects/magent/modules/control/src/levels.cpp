// meng.agent.control: the four levels and their kind, `policy@1` (control.cppm; the design 2026-12-20 §13.4).
module meng.agent.control;

import std;
import openas;
import mlibs.json;
import mlibs.quote;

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
    case Level::propose:
        return {.cap = openas::Cap{openas::Effect::reversible}, .enabled = {}, .input = {}, .mode = {}, .operations = {},
                .asks = std::vector<std::string>(merges.begin(), merges.end())};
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

Level earned(const Trust& trust, Level ceiling, const Record& record) noexcept {
    if (!trust.on || ceiling <= trust.floor) return ceiling;
    const std::uint64_t promote = std::max<std::uint32_t>(trust.promote, 1);
    const std::uint64_t lost = record.undone * trust.undone + record.refused * promote;
    const std::uint64_t score = record.kept > lost ? record.kept - lost : 0;
    const std::uint64_t above = std::min<std::uint64_t>(score / promote, static_cast<std::uint64_t>(ceiling) - static_cast<std::uint64_t>(trust.floor));
    return static_cast<Level>(static_cast<std::uint64_t>(trust.floor) + above);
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
        if (key != "level" && key != "agents" && key != "merges" && key != "trust")
            return std::unexpected(std::format("/policy/{}: no such field (a policy has level, agents, merges, trust)", key));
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
    if (const auto trust = body["trust"]; trust) {
        if (!trust.is_object()) return std::unexpected(std::string("/policy/trust: {floor, promote, undone} — levels earned by a record, between the floor and each agent's level"));
        for (const auto& [key, value] : trust.members())
            if (key != "on" && key != "floor" && key != "promote" && key != "undone")
                return std::unexpected(std::format("/policy/trust/{}: no such field (trust has on, floor, promote, undone)", key));
        out.trust.on = trust["on"].boolean().value_or(true);
        if (const auto floor = trust["floor"]; floor) {
            const auto parsed_floor = parse_level(floor.text().value_or(""));
            if (!parsed_floor) return std::unexpected(std::format("/policy/trust/floor: one of {}", words()));
            out.trust.floor = *parsed_floor;
        }
        for (const auto& [name, field] : {std::pair{"promote", &out.trust.promote}, std::pair{"undone", &out.trust.undone}})
            if (const auto given = trust[name]; given) {
                const auto number = given.integer();
                if (!number || *number < (std::string_view(name) == "promote" ? 1 : 0) || *number > 1000000)
                    return std::unexpected(std::format("/policy/trust/{}: a whole number{}", name, std::string_view(name) == "promote" ? ", 1 or more" : ""));
                *field = static_cast<std::uint32_t>(*number);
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
            out += std::format("{}{}:\"{}\"", comma ? "," : "", mlibs::quote::json(actor), level_name(level));
            comma = true;
        }
        out += "}";
    }
    out += ",\"merges\":[";
    for (std::size_t index = 0; index < levels.merges.size(); ++index) out += std::format("{}{}", index ? "," : "", mlibs::quote::json(levels.merges[index]));
    out += "]";
    if (levels.trust.on)
        out += std::format(R"(,"trust":{{"floor":"{}","promote":{},"undone":{}}})", level_name(levels.trust.floor), levels.trust.promote, levels.trust.undone);
    return out + "}}";
}

}  // namespace meng::agent::control
