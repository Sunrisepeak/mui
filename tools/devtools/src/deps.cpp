module omui.devtools.deps;

import std;
import tomlplusplus;
import mcpplibs.os;
import omui.devtools.members;

namespace omui::devtools::deps {

namespace fs = std::filesystem;

namespace {

std::string read(const fs::path& file) {
    std::ifstream in(file, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), {}};
}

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

// A dependency entry: its name (dotted keys joined) and its value. A table that names no source holds names below it.
void entries(const toml::table& table, const std::string& prefix, std::vector<std::pair<std::string, const toml::node*>>& out) {
    for (const auto& [key, value] : table) {
        const std::string name = prefix + std::string(key.str());
        const auto* inner = value.as_table();
        if (inner && !inner->contains("path") && !inner->contains("git") && !inner->contains("version") && !inner->contains("workspace")) {
            entries(*inner, name + ".", out);
            continue;
        }
        out.emplace_back(name, &value);
    }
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

// The source fields of a dependency: what the root's entry says, not the member.
constexpr std::array source_fields{std::string_view("path"), std::string_view("version"), std::string_view("git"), std::string_view("rev"),
                                   std::string_view("tag"), std::string_view("branch"), std::string_view("workspace")};

std::string package_of(const fs::path& manifest) {
    toml::table data;
    try {
        data = toml::parse(read(manifest));
    } catch (const toml::parse_error&) {
        return {};
    }
    const auto* package = data.get_as<toml::table>("package");
    if (!package) return {};
    const std::string name = package->get("name") ? package->get("name")->value_or(std::string{}) : std::string{};
    const auto space = package->get("namespace") ? package->get("namespace")->value<std::string>() : std::nullopt;
    return space ? *space + "." + name : name;
}

}  // namespace

Inherited resolve(toml::table& member, std::string_view member_path, const toml::table& root) {
    Inherited out;
    std::map<std::string, const toml::node*> sources;
    if (const auto* space = root.get_as<toml::table>("workspace"))
        if (const auto* table = space->get_as<toml::table>("dependencies")) {
            std::vector<std::pair<std::string, const toml::node*>> found;
            entries(*table, "", found);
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
            if (!inner || !inner->contains("workspace")) {
                out.sourced.push_back(name);
                continue;
            }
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

std::expected<Plan, std::string> plan(const fs::path& root) {
    const std::string root_manifest = read(root / "mcpp.toml");
    if (root_manifest.empty()) return std::unexpected("no mcpp.toml at the root");
    std::vector<std::string> paths;
    for (auto& listed : members::listed(root_manifest)) {
        if (!listed.ends_with("/*")) {
            paths.push_back(std::move(listed));
            continue;
        }
        std::error_code error;
        std::vector<std::string> children;
        for (const auto& child : fs::directory_iterator(root / mcpplibs::os::fs::from_utf8(listed.substr(0, listed.size() - 2)), error))
            if (fs::exists(child.path() / "mcpp.toml", error)) children.push_back(mcpplibs::os::fs::generic_utf8(child.path().lexically_relative(root)));
        std::ranges::sort(children);
        paths.insert(paths.end(), children.begin(), children.end());
    }
    Plan out;
    std::map<std::string, std::string> first_of;  // a key → the member that gave its source first
    for (const auto& member : paths) {
        if (member == "spec") continue;  // the standard's repository writes its own
        const fs::path file = root / mcpplibs::os::fs::from_utf8(member) / "mcpp.toml";
        const std::string text = read(file);
        toml::table data;
        try {
            data = toml::parse(text, mcpplibs::os::fs::utf8(file));
        } catch (const toml::parse_error& failure) {
            out.problems.push_back(std::format("{}/mcpp.toml:{}: {}", member, failure.source().begin.line, failure.description()));
            continue;
        }
        std::vector<std::string> lines;
        for (const auto part : std::views::split(std::string_view(text), '\n')) lines.emplace_back(part.begin(), part.end());
        bool changed = false;
        for (auto* table : dependency_tables(data)) {
            std::vector<std::pair<std::string, const toml::node*>> found;
            entries(*table, "", found);
            for (const auto& [name, node] : found) {
                const auto* spec = node->as_table();
                if (spec && spec->contains("workspace")) continue;  // taken in already
                if (spec && spec->contains("git")) continue;        // a repository's commit: the export's to write
                std::string source;
                if (const auto version = node->value<std::string>()) {
                    source = std::format("\"{}\"", *version);
                } else if (spec && spec->get("version")) {
                    source = std::format("\"{}\"", spec->get("version")->value_or(std::string{}));
                } else if (spec && spec->get("path")) {
                    const fs::path target = (fs::path(mcpplibs::os::fs::from_utf8(member)) / mcpplibs::os::fs::from_utf8(spec->get("path")->value_or(std::string{}))).lexically_normal();
                    std::string from_root = mcpplibs::os::fs::generic_utf8(target);
                    while (from_root.ends_with('/')) from_root.pop_back();
                    if (from_root.starts_with("..")) {
                        out.problems.push_back(std::format("{}/mcpp.toml: {} lies outside the tree ({})", member, name, from_root));
                        continue;
                    }
                    if (const auto identity = package_of(root / target / "mcpp.toml"); identity != name)
                        out.problems.push_back(std::format("{}/mcpp.toml: the key {} names {}, whose package is {}", member, name, from_root, identity.empty() ? "unreadable" : identity));
                    source = std::format("{{ path = \"{}\" }}", from_root);
                } else {
                    out.problems.push_back(std::format("{}/mcpp.toml: {} names no source", member, name));
                    continue;
                }
                if (const auto [at, fresh] = out.root.emplace(name, source); !fresh && at->second != source) {
                    out.problems.push_back(std::format("{} is {} for {} and {} for {}: one source a package", name, at->second, first_of[name], source, member));
                    continue;
                }
                first_of.try_emplace(name, member);
                // The member's line: its key as written, `workspace = true` and only its own fields, its comment kept.
                const auto line_number = static_cast<std::size_t>(node->source().begin.line);
                if (line_number == 0 || line_number > lines.size()) {
                    out.problems.push_back(std::format("{}/mcpp.toml: {} has no place in the text", member, name));
                    continue;
                }
                std::string& line = lines[line_number - 1];
                const std::size_t start = static_cast<std::size_t>(node->source().begin.column) - 1;
                const std::size_t equals = line.rfind('=', start == 0 ? 0 : start - 1);
                if (equals == std::string::npos || start >= line.size()) {
                    out.problems.push_back(std::format("{}/mcpp.toml:{}: {} is not one `key = value` line", member, line_number, name));
                    continue;
                }
                const std::size_t indent = line.find_first_not_of(" \t");
                std::string key = line.substr(indent, equals - indent);
                while (!key.empty() && (key.back() == ' ' || key.back() == '\t')) key.pop_back();
                const std::string rest = line.substr(value_end(line, start));
                std::vector<std::pair<std::size_t, std::string>> own;  // a field's column and its text as written
                if (spec)
                    for (const auto& [field, value] : *spec) {
                        if (std::ranges::contains(source_fields, field.str())) continue;
                        if (static_cast<std::size_t>(field.source().begin.line) != line_number) {
                            out.problems.push_back(std::format("{}/mcpp.toml:{}: {}'s fields are not on its line", member, line_number, name));
                            continue;
                        }
                        const std::size_t from = static_cast<std::size_t>(field.source().begin.column) - 1;
                        const std::size_t to = value_end(line, static_cast<std::size_t>(value.source().begin.column) - 1);
                        own.emplace_back(from, line.substr(from, to - from));
                    }
                std::ranges::sort(own);
                std::string written;
                if (own.empty()) {
                    written = std::format("{}.workspace = true", key);
                } else {
                    written = std::format("{} = {{ workspace = true", key);
                    for (const auto& [_, field] : own) written += ", " + field;
                    written += " }";
                }
                line = line.substr(0, indent) + written + rest;
                changed = true;
                ++out.entries;
            }
        }
        if (!changed) continue;
        std::string joined;
        for (std::size_t at = 0; at < lines.size(); ++at) joined += lines[at] + (at + 1 < lines.size() ? "\n" : "");
        out.manifests.emplace_back(member + "/mcpp.toml", std::move(joined));
    }
    // The root's table: what was there, and what the members gave.
    toml::table root_data;
    try {
        root_data = toml::parse(root_manifest);
    } catch (const toml::parse_error& failure) {
        return std::unexpected(std::format("mcpp.toml:{}: {}", failure.source().begin.line, failure.description()));
    }
    if (const auto* space = root_data.get_as<toml::table>("workspace"))
        if (const auto* table = space->get_as<toml::table>("dependencies")) {
            std::vector<std::pair<std::string, const toml::node*>> found;
            entries(*table, "", found);
            for (const auto& [name, node] : found) {
                std::ostringstream written;
                if (const auto version = node->value<std::string>()) written << std::format("\"{}\"", *version);
                else if (const auto* spec = node->as_table(); spec && spec->get("path")) written << std::format("{{ path = \"{}\" }}", spec->get("path")->value_or(std::string{}));
                else if (spec && spec->get("version")) written << std::format("\"{}\"", spec->get("version")->value_or(std::string{}));
                else continue;
                if (const auto [at, fresh] = out.root.emplace(name, written.str()); !fresh && at->second != written.str())
                    out.problems.push_back(std::format("{} is {} in the root's table and {} for {}", name, written.str(), at->second, first_of[name]));
            }
        }
    return out;
}

std::expected<void, std::string> write(const fs::path& root, const Plan& plan) {
    if (!plan.problems.empty()) return std::unexpected(std::format("{} problem(s); nothing written", plan.problems.size()));
    for (const auto& [manifest, text] : plan.manifests) {
        std::ofstream out(root / mcpplibs::os::fs::from_utf8(manifest), std::ios::binary);
        if (!(out << text)) return std::unexpected(std::format("{} cannot be written", manifest));
    }
    // The root's table in place of the one it had, or after the rest.
    std::string manifest = read(root / "mcpp.toml");
    const std::string header = "[workspace.dependencies]";
    const std::string table = table_text(plan.root, header);
    if (const auto start = manifest.find("\n" + header + "\n"); start != std::string::npos) {
        const auto next = manifest.find("\n[", start + header.size() + 2);
        manifest = manifest.substr(0, start + 1) + table + (next == std::string::npos ? std::string() : manifest.substr(next));
    } else {
        while (manifest.ends_with("\n\n")) manifest.pop_back();
        manifest += std::format("\n# Every dependency of every member, its source once (D-311): a member's path, a version. Members write\n"
                                "# `x.workspace = true` and only what is their own; `omui-devtools deps --write` keeps this table.\n{}",
                                table);
    }
    std::ofstream out(root / "mcpp.toml", std::ios::binary);
    if (!(out << manifest)) return std::unexpected("mcpp.toml cannot be written");
    return {};
}

}  // namespace omui::devtools::deps
