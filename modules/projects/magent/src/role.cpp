// meng.agent:role — a role read, written and asked (see role.cppm).
module meng.agent;

import std;
import mlibs.json;
import meng.agent.control;
import :role;
import mlibs.quote;

namespace meng::agent {

namespace {

bool matches(std::span<const std::string> patterns, std::string_view subject) {
    return std::ranges::any_of(patterns, [&](const std::string& pattern) {
        return pattern == "*" || pattern == subject || (pattern.ends_with('*') && subject.starts_with(std::string_view(pattern).substr(0, pattern.size() - 1)));
    });
}

std::string list_of(std::span<const std::string> words) {
    std::string out = "[";
    for (std::size_t index = 0; index < words.size(); ++index) out += std::format("{}{}", index ? "," : "", mlibs::quote::json(words[index]));
    return out + "]";
}

}  // namespace

bool Role::works_with(std::string_view subject) const { return subjects.empty() || matches(subjects, subject); }
bool Role::reviews_in(std::string_view subject) const { return matches(reviews, subject); }

std::expected<Role, std::string> read_role(std::string_view snapshot) {
    auto parsed = mlibs::json::Document::parse(snapshot, "role");
    if (!parsed) return std::unexpected(std::format("role@1: {}", parsed.error().message));
    const auto root = parsed->root();
    if (root["$format"].text().value_or("") != "role@1") return std::unexpected(std::string("/$format: a role's snapshot is {\"$format\":\"role@1\",\"role\":{…}}"));
    const auto body = root["role"];
    if (!body.is_object()) return std::unexpected(std::string("/role: an object with `name`, and `doc`, `level`, `subjects`, `reviews` when wanted"));
    for (const auto& [key, value] : body.members())
        if (key != "name" && key != "doc" && key != "level" && key != "subjects" && key != "reviews")
            return std::unexpected(std::format("/role/{}: no such field (a role has name, doc, level, subjects, reviews)", key));
    Role out;
    out.name = body["name"].text().value_or("");
    if (out.name.empty() || !std::ranges::all_of(out.name, [](char letter) { return std::isalnum(static_cast<unsigned char>(letter)) || letter == '-' || letter == '_'; }))
        return std::unexpected(std::string("/role/name: a word — letters, digits, '-' and '_' (`reviewer`)"));
    out.doc = body["doc"].text().value_or("");
    if (const auto level = body["level"]; level) {
        const auto parsed_level = meng::agent::control::parse_level(level.text().value_or(""));
        if (!parsed_level) return std::unexpected(std::string("/role/level: one of observe, propose, edit, open"));
        out.level = *parsed_level;
    }
    for (const auto& [key, into] : {std::pair{"subjects", &out.subjects}, std::pair{"reviews", &out.reviews}}) {
        const auto list = body[key];
        if (!list) continue;
        if (!list.is_array()) return std::unexpected(std::format("/role/{}: a list of subjects' names (`world`, or a prefix `design*`)", key));
        for (std::size_t index = 0; index < list.size(); ++index) {
            const auto word = list[index].text();
            if (!word || word->empty()) return std::unexpected(std::format("/role/{}/{}: a subject's name", key, index));
            into->emplace_back(*word);
        }
    }
    return out;
}

std::string json_of(const Role& role) {
    return std::format(R"({{"name":{},"doc":{},"level":"{}","subjects":{},"reviews":{}}})", mlibs::quote::json(role.name), mlibs::quote::json(role.doc),
                       meng::agent::control::level_name(role.level), list_of(role.subjects), list_of(role.reviews));
}

std::string write_role(const Role& role) { return std::format(R"({{"$format":"role@1","role":{}}})", json_of(role)); }

}  // namespace meng::agent
