module mlibs.devtools.deps;

import std;
import tomlplusplus;
import mcpplibs.os;

namespace mlibs::devtools::deps {

namespace fs = std::filesystem;

namespace {

// The tables a member's dependencies are in: its own, its tests', its build's, each feature's, each target block's.
std::vector<toml::table*> dependency_tables(toml::table& data) {
    std::vector<toml::table*> out;
    const auto take = [&](toml::table* table, std::string_view key) {
        if (auto* found = table ? table->get_as<toml::table>(key) : nullptr) out.push_back(found);
    };
    for (const auto key : {"dependencies", "dev-dependencies", "build-dependencies"}) take(&data, key);
    if (auto* features = data.get_as<toml::table>("feature-deps"))
        for (auto& [_, one] : *features)
            if (auto* table = one.as_table()) out.push_back(table);
    if (auto* targets = data.get_as<toml::table>("target"))
        for (auto& [_, target] : *targets)
            for (const auto key : {"dependencies", "dev-dependencies", "build-dependencies"}) take(target.as_table(), key);
    return out;
}

// The index just past the TOML value that starts at `at` in `line`: a string, an inline table or array (nested,
// strings inside skipped), or a bare word.
std::size_t value_end(std::string_view line, std::size_t at) {
    if (at >= line.size()) return line.size();
    const char first = line[at];
    if (first == '"' || first == '\'') {
        for (std::size_t index = at + 1; index < line.size(); ++index) {
            if (first == '"' && line[index] == '\\') {
                ++index;
                continue;
            }
            if (line[index] == first) return index + 1;
        }
        return line.size();
    }
    if (first == '{' || first == '[') {
        int depth = 0;
        for (std::size_t index = at; index < line.size(); ++index) {
            const char character = line[index];
            if (character == '"' || character == '\'') {
                index = value_end(line, index) - 1;
                continue;
            }
            if (character == '{' || character == '[') ++depth;
            if (character == '}' || character == ']') {
                if (--depth == 0) return index + 1;
            }
        }
        return line.size();
    }
    std::size_t index = at;
    while (index < line.size() && line[index] != ' ' && line[index] != '\t' && line[index] != '#' && line[index] != ',' && line[index] != '}') ++index;
    return index;
}

// The source fields of a dependency: where it comes from, not what the member asks of it.
constexpr std::array source_fields{std::string_view("path"), std::string_view("version"), std::string_view("git"), std::string_view("rev"),
                                   std::string_view("tag"), std::string_view("branch"), std::string_view("workspace")};

}  // namespace

const toml::table* table_at(const toml::table* data, std::string_view key) {
    const auto* node = data ? data->get(key) : nullptr;
    return node ? node->as_table() : nullptr;
}

const toml::table* table_at(const toml::table& data, std::string_view key) {
    return table_at(&data, key);
}

std::string string_at(const toml::table* data, std::string_view key) {
    const auto* node = data ? data->get(key) : nullptr;
    return node ? node->value_or(std::string{}) : std::string{};
}

std::vector<std::string> strings_at(const toml::table* data, std::string_view key) {
    std::vector<std::string> out;
    const auto* node = data ? data->get(key) : nullptr;
    if (const auto* list = node ? node->as_array() : nullptr)
        for (const auto& item : *list)
            if (auto text = item.value<std::string>())
                out.push_back(*text);
    return out;
}

std::string package_name(const toml::table& data) {
    const auto* package = table_at(data, "package");
    const std::string name = string_at(package, "name"), space = string_at(package, "namespace");
    return space.empty() ? name : space + "." + name;
}

std::vector<std::pair<std::string, const toml::node*>> entries(const toml::table& table,
                                                               std::string_view prefix) {
    std::vector<std::pair<std::string, const toml::node*>> out;
    for (const auto& [key, value] : table) {
        const std::string name = std::string(prefix) + std::string(key.str());
        const auto* inner = value.as_table();
        if (inner && !inner->contains("path") && !inner->contains("git") &&
            !inner->contains("version") && !inner->contains("workspace")) {
            std::ranges::move(entries(*inner, name + "."), std::back_inserter(out));
            continue;
        }
        out.emplace_back(name, &value);
    }
    return out;
}

std::set<std::string> features_on(const toml::table& data, const std::set<std::string>& asked,
                                  bool defaults) {
    const auto* table = table_at(data, "features");
    std::vector<std::string> pending(asked.begin(), asked.end());
    if (defaults)
        for (auto& name : strings_at(table, "default"))
            pending.push_back(std::move(name));
    std::set<std::string> active;
    while (!pending.empty()) {
        const std::string feature = std::move(pending.back());
        pending.pop_back();
        if (feature.contains('/') || !active.insert(feature).second)
            continue;
        const toml::node* spec = table ? table->get(feature) : nullptr;
        if (!spec)
            continue;
        if (const auto* list = spec->as_array()) {
            for (const auto& item : *list)
                if (auto text = item.value<std::string>())
                    pending.push_back(*text);
        } else if (const auto* inner = spec->as_table()) {
            for (auto& name : strings_at(inner, "implies"))
                pending.push_back(std::move(name));
        }
    }
    return active;
}

std::expected<Rewritten, std::string> rewrite(std::string_view text, const std::function<std::optional<std::string>(const std::string&, const toml::node&)>& decide) {
    toml::table data;
    try {
        data = toml::parse(text);
    } catch (const toml::parse_error& failure) {
        return std::unexpected(std::format("not TOML at line {}: {}", failure.source().begin.line, failure.description()));
    }
    std::vector<std::string> lines;
    for (const auto part : std::views::split(text, '\n')) lines.emplace_back(part.begin(), part.end());
    Rewritten out;
    for (auto* table : dependency_tables(data)) {
        std::vector<std::pair<std::string, const toml::node*>> found;
        found = entries(*table);
        for (const auto& [name, node] : found) {
            const auto source = decide(name, *node);
            if (!source) continue;
            // Its line: the value's, or (for `x.workspace = true`) the line of its one field.
            const auto* spec = node->as_table();
            const toml::node* placed = spec && !spec->is_inline() && spec->get("workspace") ? spec->get("workspace") : node;
            const auto line_number = static_cast<std::size_t>(placed->source().begin.line);
            if (line_number == 0 || line_number > lines.size()) return std::unexpected(std::format("{} has no place in the text", name));
            std::string& line = lines[line_number - 1];
            const std::size_t indent = line.find_first_not_of(" \t");
            // The key as written: up to `=` (an inline value) or `.workspace` (a dotted one).
            std::string key;
            std::size_t after = 0;  // where the value written for the key ends
            if (spec && !spec->is_inline()) {
                const auto dotted = line.find(".workspace", indent);
                if (dotted == std::string::npos) return std::unexpected(std::format("line {}: {} is not `key.workspace = true`", line_number, name));
                key = line.substr(indent, dotted - indent);
                after = value_end(line, line.find_first_not_of(" \t", line.find('=', dotted) + 1));
            } else {
                const std::size_t start = static_cast<std::size_t>(node->source().begin.column) - 1;
                const std::size_t equals = line.rfind('=', start == 0 ? 0 : start - 1);
                if (equals == std::string::npos || start >= line.size()) return std::unexpected(std::format("line {}: {} is not one `key = value` line", line_number, name));
                key = line.substr(indent, equals - indent);
                while (!key.empty() && (key.back() == ' ' || key.back() == '\t')) key.pop_back();
                after = value_end(line, start);
            }
            // The member's own fields, as written, in their order.
            std::vector<std::pair<std::size_t, std::string>> own;
            if (spec && spec->is_inline())
                for (const auto& [field, value] : *spec) {
                    if (std::ranges::contains(source_fields, field.str())) continue;
                    if (static_cast<std::size_t>(field.source().begin.line) != line_number)
                        return std::unexpected(std::format("line {}: {}'s fields are not on its line", line_number, name));
                    const std::size_t from = static_cast<std::size_t>(field.source().begin.column) - 1;
                    own.emplace_back(from, line.substr(from, value_end(line, static_cast<std::size_t>(value.source().begin.column) - 1) - from));
                }
            std::ranges::sort(own);
            std::string written = std::format("{} = {{ {}", key, *source);
            for (const auto& [_, field] : own) written += ", " + field;
            line = line.substr(0, indent) + written + " }" + line.substr(after);
            out.changed.push_back(name);
        }
    }
    for (std::size_t at = 0; at < lines.size(); ++at) out.text += lines[at] + (at + 1 < lines.size() ? "\n" : "");
    return out;
}

Inherited resolve(toml::table& member, std::string_view member_path, const toml::table& root) {
    Inherited out;
    std::map<std::string, const toml::node*> sources;
    if (const auto* space = root.get_as<toml::table>("workspace"))
        if (const auto* table = space->get_as<toml::table>("dependencies")) {
            std::vector<std::pair<std::string, const toml::node*>> found;
            found = entries(*table);
            for (const auto& [name, node] : found) sources.emplace(name, node);
        }
    const auto walk = [&](this const auto& self, toml::table& table, const std::string& prefix) -> void {
        for (auto&& [key, value] : table) {
            const std::string name = prefix + std::string(key.str());
            auto* inner = value.as_table();
            if (inner && !inner->contains("path") && !inner->contains("git") && !inner->contains("version") && !inner->contains("workspace")) {
                self(*inner, name + ".");
                continue;
            }
            if (!inner || !inner->contains("workspace")) continue;
            const auto found = sources.find(name);
            if (found == sources.end()) {
                out.missing.push_back(name);
                continue;
            }
            inner->erase("workspace");
            out.answered.push_back(name);
            if (const auto version = found->second->value<std::string>()) {
                inner->insert_or_assign("version", *version);
                continue;
            }
            const auto* spec = found->second->as_table();
            if (!spec) continue;
            for (auto&& [field, given] : *spec) {
                if (field.str() == "path") {
                    const fs::path relative = mcpplibs::os::fs::from_utf8(given.value_or(std::string{}))
                                                  .lexically_relative(member_path == "." ? fs::path() : mcpplibs::os::fs::from_utf8(member_path));
                    inner->insert_or_assign("path", mcpplibs::os::fs::generic_utf8(relative));
                } else if (!inner->contains(field.str())) {
                    inner->insert(field.str(), given);
                }
            }
        }
    };
    for (auto* table : dependency_tables(member)) walk(*table, "");
    return out;
}

std::string key_text(std::string_view key, const std::set<std::string>& keys) {
    const bool child = std::ranges::any_of(keys, [&](const std::string& other) { return key.size() > other.size() && key.starts_with(other) && key[other.size()] == '.'; });
    const bool bare = std::ranges::all_of(key, [](char character) { return std::isalnum(static_cast<unsigned char>(character)) || character == '_' || character == '-' || character == '.'; });
    return child || !bare ? std::format("\"{}\"", key) : std::string(key);
}

std::string table_text(const std::map<std::string, std::string>& entries, std::string_view header) {
    std::set<std::string> keys;
    for (const auto& [key, _] : entries) keys.insert(key);
    std::size_t width = 0;
    for (const auto& key : keys) width = std::max(width, key_text(key, keys).size());
    std::string out = std::format("{}\n", header);
    for (const auto& [key, value] : entries) {
        const std::string written = key_text(key, keys);
        out += std::format("{}{} = {}\n", written, std::string(width - written.size(), ' '), value);
    }
    return out;
}

}  // namespace mlibs::devtools::deps
