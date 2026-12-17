module omui.devtools.templates;

import std;
import tomlplusplus;
import mcpplibs.os;
import mlibs.devtools.members;

namespace omui::devtools::templates {

namespace fs = std::filesystem;

std::map<std::string, std::string> member_paths(const fs::path& root) {
    std::map<std::string, std::string> paths;
    for (const auto& path : mlibs::devtools::members::expanded(root)) {
        try {
            const auto data = toml::parse(mcpplibs::os::fs::read(root / mcpplibs::os::fs::from_utf8(path) / "mcpp.toml").value_or(""));
            const std::string name = data["package"]["name"].value_or(std::string{}), space = data["package"]["namespace"].value_or(std::string{});
            if (!name.empty()) paths[space.empty() ? name : std::format("{}.{}", space, name)] = path;
        } catch (const toml::parse_error&) {
        }
    }
    return paths;
}

std::string pointed_at(std::string_view manifest, const std::map<std::string, std::string>& members,
                       std::string_view checkout) {
    std::string out;
    bool dependencies = false;
    for (const auto part : std::views::split(manifest, '\n')) {
        std::string line(part.begin(), part.end());
        const auto first = line.find_first_not_of(" \t");
        if (first != std::string::npos && line[first] == '[') {
            const auto close = line.find(']', first);
            dependencies =
                close != std::string::npos &&
                std::string_view(line).substr(first, close - first).ends_with("dependencies");
        } else if (const auto equals = line.find('=');
                   dependencies && equals != std::string::npos && line.find('#') > equals) {
            std::string name = line.substr(0, equals);
            std::erase_if(name, [](char character) {
                return character == '"' || character == ' ' || character == '\t';
            });
            const auto member = members.find(name);
            const auto value = line.find_first_not_of(" \t", equals + 1);
            if (member != members.end() && value != std::string::npos) {
                const std::string path = std::format("path = \"{}/{}\"", checkout, member->second);
                if (line[value] == '"') {
                    const auto end = line.find('"', value + 1);
                    if (end != std::string::npos)
                        line.replace(value, end + 1 - value, std::format("{{ {} }}", path));
                } else if (line[value] == '{') {
                    const auto key = line.find("version", value);
                    const auto open = key == std::string::npos ? key : line.find('"', key);
                    const auto end = open == std::string::npos ? open : line.find('"', open + 1);
                    if (end != std::string::npos)
                        line.replace(key, end + 1 - key, path);
                }
            }
        }
        out += line;
        out += '\n';
    }
    if (!manifest.ends_with('\n') && !out.empty())
        out.pop_back();
    return out;
}

std::string toml_problem(std::string_view manifest) {
    try {
        static_cast<void>(toml::parse(manifest));
        return {};
    } catch (const toml::parse_error& failure) {
        return std::format("{}:{}: {}", failure.source().begin.line, failure.source().begin.column, failure.description());
    }
}

}  // namespace omui::devtools::templates
