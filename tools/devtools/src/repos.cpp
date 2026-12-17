module mlibs.devtools.repos;

import std;
import mcpplibs.os;
import mlibs.json;
import mlibs.xdef;
import mlibs.xdef.tool;

namespace mlibs::devtools::repos {

bool within(std::string_view path, std::string_view prefix) {
    return prefix.empty() || path == prefix || (path.starts_with(prefix) && path.size() > prefix.size() && path[prefix.size()] == '/');
}

std::optional<Landing> Table::place(std::string_view path) const {
    std::optional<Landing> best;
    std::size_t length = 0;
    for (std::size_t at = 0; at < repositories.size(); ++at)
        for (const auto& [from, to] : repositories[at].paths)
            if (within(path, from) && (!best || from.size() > length)) {
                length = from.size();
                // What follows the prefix, without its slash; the root's prefix ("") takes the whole path.
                const std::string rest(from.empty() ? path : path.substr(std::min(path.size(), from.size() + 1)));
                best = Landing{.repository = at, .path = to.empty() ? rest : rest.empty() ? to : std::format("{}/{}", to, rest)};
            }
    return best;
}

std::optional<std::string> Table::external_of(std::string_view path) const {
    for (const auto& [prefix, _] : external)
        if (within(path, prefix)) return prefix;
    return std::nullopt;
}

const Repository* Table::find(std::string_view name) const {
    const auto found = std::ranges::find(repositories, name, &Repository::name);
    return found == repositories.end() ? nullptr : &*found;
}

std::vector<std::string> Table::exported() const {
    const auto system = place(table_file);
    std::vector<std::string> out;
    for (std::size_t at = 0; at < repositories.size(); ++at)
        if (!system || system->repository != at) out.push_back(repositories[at].name);
    return out;
}

std::expected<std::optional<Table>, std::string> read(const std::filesystem::path& root) {
    std::error_code error;
    if (!std::filesystem::exists(root / mcpplibs::os::fs::from_utf8(table_file), error)) return std::optional<Table>{};
    const auto registry = mlibs::xdef::Registry::read(root);
    if (!registry) return std::unexpected(registry.error());
    const auto made = mlibs::xdef::snapshot(root / mcpplibs::os::fs::from_utf8(table_file), *registry);
    if (!made) return std::unexpected(std::format("{}: {}", table_file, made.error().text()));
    const auto document = mlibs::json::Document::parse(*made, std::string(table_file));
    if (!document) return std::unexpected(document.error().message);
    if (const auto wrong = mlibs::xdef::format_problem(document->root()["$format"].text(), "repos", 1)) return std::unexpected(std::format("{}: {}", table_file, *wrong));
    const auto repos = document->root()["repos"];
    Table table;
    for (const auto& item : repos["shared"].items())
        if (auto file = item.text()) table.shared.push_back(std::move(*file));
    for (const auto& [path, address] : repos["external"].members()) table.external.emplace(path, address.text().value_or(""));
    std::map<std::string, std::string> claimed;  // a path → the repository that took it first
    for (const auto& one : repos["repos"].items()) {
        Repository repository{.name = one["name"].text().value_or("")};
        for (const auto& [from, to] : one["paths"].members()) {
            if (const auto [at, fresh] = claimed.emplace(from, repository.name); !fresh)
                table.problems.push_back(std::format("{} is taken by {} and by {}: a path is one repository's", from, at->second, repository.name));
            repository.paths.emplace_back(from, to.text().value_or(""));
        }
        table.repositories.push_back(std::move(repository));
    }
    return std::optional<Table>(std::move(table));
}

}  // namespace mlibs::devtools::repos
