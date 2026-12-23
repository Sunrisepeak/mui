// mlibs.xdef.tool: the registry's use, snapshots, the checker and the migration (the manifests are read in native/).
module mlibs.xdef.tool;

import std;
import mcpplibs.os;
import mlibs.json;
import mlibs.project;
import mlibs.ts;
import mlibs.xdef;

namespace mlibs::xdef {

namespace {

constexpr std::array build_trees{"target", ".git", ".mcpp", ".xlings", ".cache", "node_modules", ".venv", "__pycache__"};

}  // namespace

const Kind* Registry::find(std::string_view kind) const {
    const auto found = std::ranges::find(kinds, kind, &Kind::name);
    return found == kinds.end() ? nullptr : &*found;
}

std::vector<mlibs::ts::NamedModule> Registry::modules() const {
    std::map<std::string, std::vector<mlibs::ts::DefinedKind>> by_module;
    for (const auto& kind : kinds)
        if (!kind.module.empty()) by_module[kind.module].push_back({kind.name, kind.major});
    std::vector<mlibs::ts::NamedModule> out = offered;
    for (const auto& [module, names] : by_module)
        out.push_back({module, std::format("// {}: its owner's kinds (mlibs.xdef registry).\n", module) + mlibs::ts::define_module(names)});
    return out;
}

std::optional<std::filesystem::path> workspace_of(const std::filesystem::path& path) {
    std::error_code error;
    auto here = std::filesystem::absolute(path, error).lexically_normal();
    if (!std::filesystem::is_directory(here, error)) here = here.parent_path();
    for (; !here.empty(); here = here.parent_path()) {
        std::ifstream in(here / "mcpp.toml", std::ios::binary);
        if (in) {
            const std::string text{std::istreambuf_iterator<char>(in), {}};
            if (text.starts_with("[workspace]") || text.contains("\n[workspace]")) return here;
        }
        if (here == here.parent_path()) break;
    }
    return std::nullopt;
}

std::expected<std::string, mlibs::ts::TsFailure> snapshot(const std::filesystem::path& file, const Registry& registry) {
    auto data = mlibs::ts::evaluate(file, {.modules = registry.modules()});
    if (!data) return std::unexpected(std::move(data.error()));
    return data->snapshot();
}

std::filesystem::path project_of(const std::filesystem::path& file) {
    std::error_code error;
    const auto own = std::filesystem::absolute(file, error).lexically_normal().parent_path();
    for (auto here = own; !here.empty(); here = here.parent_path()) {
        if (std::filesystem::is_regular_file(here / "mcpp.toml", error)) return here;
        if (here == here.parent_path()) break;
    }
    return own;
}

namespace {

// What a module in `near` imports by name: `built_in` (a program's own), then what the workspace it is in offers,
// else the one the program runs in.
std::expected<std::vector<mlibs::ts::NamedModule>, std::string> modules_for(const std::filesystem::path& near,
                                                                           std::span<const mlibs::ts::NamedModule> built_in) {
    std::vector<mlibs::ts::NamedModule> modules(built_in.begin(), built_in.end());
    auto workspace = workspace_of(near);
    if (!workspace) workspace = workspace_of(std::filesystem::current_path());
    if (workspace) {
        auto registry = Registry::read(*workspace);
        if (!registry) return std::unexpected(registry.error());
        for (auto& module : registry->modules())
            if (!std::ranges::contains(modules, module.name, &mlibs::ts::NamedModule::name)) modules.push_back(std::move(module));
    }
    return modules;
}

}  // namespace

std::expected<Content, std::string> content(std::string_view written, std::span<const mlibs::ts::NamedModule> built_in) {
    const mlibs::ts::Address address = mlibs::ts::address_of(written);
    const std::string name = mcpplibs::os::fs::utf8(address.file.filename());
    if (!name.ends_with(".ts")) {
        auto text = mcpplibs::os::fs::read(address.file);
        if (!text) return std::unexpected(std::format("{}: {}", written, text.error().message()));
        return Content{{.kind = {}, .json = std::move(*text), .format = {}}, address.file.parent_path()};
    }
    auto modules = modules_for(address.file, built_in);
    if (!modules) return std::unexpected(modules.error());
    // A data module's paths are from its own directory, as its snapshot's beside it are.
    const auto base = parse_name(name) ? address.file.parent_path() : project_of(address.file);
    auto data = mlibs::ts::evaluate(address.file, {.root = project_of(address.file), .modules = std::move(*modules), .exported = address.exported});
    if (!data) return std::unexpected(data.error().text());
    return Content{std::move(*data), base};
}

std::expected<mlibs::ts::Contents, std::string> contents(const std::filesystem::path& project,
                                                         std::span<const mlibs::ts::NamedModule> built_in) {
    const auto model = mlibs::project::read(project);
    if (!model) return std::unexpected(model.error());
    std::vector<std::filesystem::path> entries;
    for (const auto& package : model->packages)
        for (const auto& entry : package.entries)
            if (entry.file.ends_with(".ts")) entries.push_back(package.dir / mcpplibs::os::fs::from_utf8(entry.file));
    if (entries.empty()) return mlibs::ts::Contents{};
    auto modules = modules_for(entries.front(), built_in);
    if (!modules) return std::unexpected(modules.error());
    auto read = mlibs::ts::contents(entries, {.root = model->root, .modules = std::move(*modules)});
    if (!read) return std::unexpected(read.error().text());
    return std::move(*read);
}

std::vector<Problem> check(const std::filesystem::path& root, const Registry& registry) {
    std::vector<Problem> problems;
    for (const auto& problem : registry.problems) problems.push_back({"mcpp.toml", problem});
    std::vector<std::filesystem::path> files;
    std::error_code error;
    for (auto walker = std::filesystem::recursive_directory_iterator(root, std::filesystem::directory_options::skip_permission_denied, error);
         walker != std::filesystem::recursive_directory_iterator(); walker.increment(error)) {
        if (error) break;
        const auto leaf = mcpplibs::os::fs::utf8(walker->path().filename());
        if (walker->is_directory(error)) {
            // Build trees, a test's fixtures (wrong on purpose), and another repository (a submodule) are skipped.
            const bool other_repository = std::filesystem::exists(walker->path() / ".git", error);
            if (std::ranges::contains(build_trees, leaf) || leaf == "fixtures" || other_repository || (leaf.starts_with('.') && leaf != ".agents"))
                walker.disable_recursion_pending();
            continue;
        }
        if (parse_name(leaf)) files.push_back(walker->path());
    }
    std::ranges::sort(files);
    for (const auto& file : files) {
        const auto relative = mcpplibs::os::fs::generic_utf8(file.lexically_relative(root));
        const auto name = *parse_name(mcpplibs::os::fs::utf8(file.filename()));
        if (name.container != container) {
            problems.push_back({relative, std::format("named with the earlier container's suffix (.{}.): `xdef migrate` renames it .{}.", name.container, container)});
            continue;
        }
        const Kind* kind = registry.find(name.kind);
        if (!kind) {
            problems.push_back({relative, std::format("a {} file, and no package registers the kind {} ([[package.metadata.openmui.xdef]] kinds)",
                                                      name.kind, name.kind)});
            continue;
        }
        // Declared data has a define module; what has none is made in code (`src/<name>.ts`) or written by tools (D-421).
        if (name.extension == "ts" && kind->module.empty()) {
            problems.push_back({relative, std::format("a {} is not declared data: {}'s module makes it in code, in a file of its own name (`{}.ts`)", name.kind, kind->owner, name.name)});
            continue;
        }
        if (name.extension == "json") {
            // A snapshot (`{"<kind>": value}`) names its format: the reader's first check, held for committed files too.
            std::ifstream in(file, std::ios::binary);
            const std::string text{std::istreambuf_iterator<char>(in), {}};
            // A document in its owner's own shape that already says `$format` says it right too.
            const auto document = mlibs::json::Document::parse(text, relative);
            if (!document || !document->root().is_object()) continue;
            const auto root = document->root();
            const bool snapshot_shaped = root[name.kind] && std::ranges::all_of(root.members(), [&](const auto& member) {
                return member.first == name.kind || member.first == format_key;
            });
            if (snapshot_shaped || root[format_key])
                if (const auto wrong = format_problem(root[format_key].text(), name.kind, kind->major)) problems.push_back({relative, *wrong});
            continue;
        }
        if (name.extension != "ts") continue;
        // A module with a committed snapshot beside it: the snapshot is what the module says now.
        auto sibling = file;
        sibling.replace_extension(".json");
        std::ifstream in(sibling, std::ios::binary);
        if (!in) continue;
        const std::string committed{std::istreambuf_iterator<char>(in), {}};
        auto made = snapshot(file, registry);
        if (!made) {
            problems.push_back({relative, made.error().text()});
            continue;
        }
        if (*made != committed)
            problems.push_back({mcpplibs::os::fs::generic_utf8(sibling.lexically_relative(root)),
                                std::format("is not what {} evaluates to now: `xdef snapshot {} --write`", mcpplibs::os::fs::utf8(file.filename()), relative)});
    }
    return problems;
}

namespace {

// The texts a migration reads: sources, data, documents, scripts, manifests.
constexpr std::array text_extensions{".cpp", ".cppm", ".h", ".ts", ".mts", ".js", ".mjs", ".json", ".jsonl", ".md", ".toml", ".yml", ".yaml",
                                     ".txt", ".html", ".css", ".slang", ".sh", ".ps1", ".py", ".in", ".mcpp", ".svg", ".xml"};

bool identifier(char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_'; }

// `.xdef.ts`, `.xdef.json`, `.xdef.jsonl` (not followed by more of a word) become `.xdef.…`.
std::string rewritten(std::string_view text, std::size_t& count) {
    const std::string from = std::format(".{}.", earlier_container), to = std::format(".{}.", container);
    std::string out;
    out.reserve(text.size());
    std::size_t at = 0;
    while (true) {
        const auto found = text.find(from, at);
        if (found == std::string_view::npos) break;
        const auto rest = text.substr(found + from.size());
        std::size_t length = 0;
        for (const std::string_view extension : {"jsonl", "json", "ts"})
            if (rest.starts_with(extension) && (rest.size() == extension.size() || !identifier(rest[extension.size()]))) {
                length = extension.size();
                break;
            }
        out.append(text.substr(at, found - at));
        out.append(length ? to : from);
        count += length ? 1 : 0;
        at = found + from.size();
    }
    out.append(text.substr(at));
    return out;
}

}  // namespace

Migration migrate(const std::filesystem::path& root, const Registry& registry, bool write, std::span<const std::string> notes) {
    Migration migration;
    std::vector<std::filesystem::path> files;
    std::error_code error;
    for (auto walker = std::filesystem::recursive_directory_iterator(root, std::filesystem::directory_options::skip_permission_denied, error);
         walker != std::filesystem::recursive_directory_iterator(); walker.increment(error)) {
        if (error) break;
        const auto leaf = mcpplibs::os::fs::utf8(walker->path().filename());
        if (walker->is_directory(error)) {
            // Build trees, tools' caches, and another repository (a submodule: its own `.git`) are not this tree's.
            const bool other_repository = std::filesystem::exists(walker->path() / ".git", error);
            if (std::ranges::contains(build_trees, leaf) || other_repository || (leaf.starts_with('.') && leaf != ".agents" && leaf != ".github"))
                walker.disable_recursion_pending();
            continue;
        }
        if (walker->is_regular_file(error)) files.push_back(walker->path());
    }
    std::ranges::sort(files);
    for (const auto& file : files) {
        const auto relative = mcpplibs::os::fs::generic_utf8(file.lexically_relative(root));
        const auto extension = mcpplibs::os::fs::utf8(file.extension());
        const bool note = extension == ".md" && std::ranges::any_of(notes, [&](const std::string& prefix) { return relative.starts_with(prefix); });
        if (!note && std::ranges::contains(text_extensions, extension)) {
            std::ifstream in(file, std::ios::binary);
            const std::string text{std::istreambuf_iterator<char>(in), {}};
            std::size_t count = 0;
            if (!text.contains('\0'))
                if (auto changed = rewritten(text, count); count) {
                    migration.edited.push_back(relative);
                    migration.replacements += count;
                    if (write) std::ofstream(file, std::ios::binary) << changed;
                }
        }
        const auto name = parse_name(mcpplibs::os::fs::utf8(file.filename()));
        if (!name || name->container != earlier_container || !registry.find(name->kind)) continue;
        auto moved = file;
        moved.replace_filename(mcpplibs::os::fs::from_utf8(std::format("{}.{}.{}.{}", name->name, name->kind, container, name->extension)));
        migration.renamed.emplace_back(relative, mcpplibs::os::fs::generic_utf8(moved.lexically_relative(root)));
        if (write) std::filesystem::rename(file, moved, error);
    }
    return migration;
}

}  // namespace mlibs::xdef
