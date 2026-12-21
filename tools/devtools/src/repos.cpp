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

std::optional<std::string> Table::origin(std::string_view repository, std::string_view path) const {
    const Repository* found = find(repository);
    if (!found) return std::nullopt;
    // A directory whose files are taken one by one (gongfu's core: its manifest, sources and tests): the directory they
    // all come from, when it is one; it is nearer than a directory above that holds the path (a project's `repository/`).
    std::optional<std::string> below;
    bool one = true;
    for (const auto& [from, to] : found->paths) {
        if (to == path) return from;
        if (!within(to, path)) continue;
        const std::string_view suffix = path.empty() ? std::string_view(to) : std::string_view(to).substr(path.size() + 1);
        if (!from.ends_with(suffix) || (from.size() > suffix.size() && from[from.size() - suffix.size() - 1] != '/')) {
            one = false;
            continue;
        }
        const std::string candidate = from.size() == suffix.size() ? std::string() : from.substr(0, from.size() - suffix.size() - 1);
        if (below && *below != candidate) one = false;
        below = candidate;
    }
    if (below && one) return below;
    // The nearest directory that holds it.
    std::optional<std::string> best;
    std::size_t length = 0;
    for (const auto& [from, to] : found->paths)
        if (within(path, to) && (!best || to.size() >= length)) {
            length = to.size();
            const std::string_view rest = to.empty() ? path : path.size() > to.size() ? path.substr(to.size() + 1) : std::string_view{};
            best = rest.empty() ? from : from.empty() ? std::string(rest) : std::format("{}/{}", from, rest);
        }
    return best;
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
        Repository repository{.name = one["name"].text().value_or(""), .paths = {}, .account = std::string(one["account"].text().value_or(""))};
        for (const auto& [from, to] : one["paths"].members()) {
            if (const auto [at, fresh] = claimed.emplace(from, repository.name); !fresh)
                table.problems.push_back(std::format("{} is taken by {} and by {}: a path is one repository's", from, at->second, repository.name));
            repository.paths.emplace_back(from, to.text().value_or(""));
        }
        table.repositories.push_back(std::move(repository));
    }
    return std::optional<Table>(std::move(table));
}

std::filesystem::path in_tree(const std::filesystem::path& root, std::string_view repository, std::string_view path) {
    // The table read once a process (a tool asks for several paths of one tree).
    static std::mutex guard;
    static std::map<std::filesystem::path, std::optional<Table>> tables;
    const std::scoped_lock lock(guard);
    auto found = tables.find(root);
    if (found == tables.end()) {
        auto table = read(root);
        found = tables.emplace(root, table ? std::move(*table) : std::nullopt).first;
    }
    const auto at = [](std::string_view text) { return mcpplibs::os::fs::from_utf8(std::string(text)); };
    if (found->second) {
        const auto here = found->second->origin(repository, path);
        return here ? root / at(*here) : root / at(path);
    }
    // A repository of its own: its own path, or the checkout of a repository below beside it.
    std::error_code error;
    if (std::filesystem::exists(root / at(std::format("{}.project.xdef.ts", repository)), error)) return root / at(path);
    auto here = std::filesystem::absolute(root).lexically_normal();
    if (!here.has_filename()) here = here.parent_path();  // "x/." is "x/": its directory, not its parent
    return here.parent_path() / at(repository) / at(path);
}

}  // namespace mlibs::devtools::repos
