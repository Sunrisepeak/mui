// A project read from its manifests (mlibs.project): toml++ reports a manifest that is not TOML by throwing, so
// manifests are read here, in a native unit, and the error becomes a problem.
module mlibs.project;

import std;
import mcpplibs.os;
import tomlplusplus;

namespace mlibs::project {

std::optional<toml::table> read_toml(const std::filesystem::path& file, std::string& problem) {
    const auto text = mcpplibs::os::fs::read(file);
    if (!text) {
        problem = std::format("{}: cannot be read", mcpplibs::os::fs::utf8(file));
        return std::nullopt;
    }
    try {
        return toml::parse(*text);
    } catch (const toml::parse_error& failure) {
        problem = std::format("{}:{}: {}", mcpplibs::os::fs::utf8(file), failure.source().begin.line, failure.description());
        return std::nullopt;
    }
}

namespace {

constexpr std::array build_trees{"target",       ".git",  ".mcpp",       ".xlings", ".cache",
                                 "node_modules", ".venv", "__pycache__", ".omui"};

// Whether `dir` is another repository's: its own `.git`, or a path the root's `.gitmodules` lists — a submodule checked
// out, or exported without its `.git` (a split tree, an archive), is kept by its own rules all the same.
bool another_repository(const std::filesystem::path& dir, const std::filesystem::path& root) {
    std::error_code error;
    if (dir == root) return false;
    if (std::filesystem::exists(dir / ".git", error)) return true;
    std::ifstream modules(root / ".gitmodules", std::ios::binary);
    const std::string relative = mcpplibs::os::fs::generic_utf8(dir.lexically_relative(root));
    for (std::string line; std::getline(modules, line);) {
        const auto equals = line.find('=');
        if (equals == std::string::npos) continue;
        const auto trim = [](std::string_view text) {
            while (!text.empty() && (text.front() == ' ' || text.front() == '\t')) text.remove_prefix(1);
            while (!text.empty() && (text.back() == ' ' || text.back() == '\t' || text.back() == '\r')) text.remove_suffix(1);
            return text;
        };
        if (trim(std::string_view(line).substr(0, equals)) == "path" && trim(std::string_view(line).substr(equals + 1)) == relative) return true;
    }
    return false;
}

// Every key of a dependency table, dotted names flattened (`mcpplibs.os = "…"` is one key, `"omui.lang" = {…}` too).
void keys_of(const toml::table& table, std::string prefix, const std::filesystem::path& from, const std::filesystem::path& root, Package& package) {
    for (const auto& [key, value] : table) {
        const std::string name = prefix.empty() ? std::string(key.str()) : std::format("{}.{}", prefix, key.str());
        if (const auto* inner = value.as_table()) {
            if (const auto path = (*inner)["path"].value<std::string>()) {
                package.dependencies.push_back(name);
                package.path_dependencies.push_back(mcpplibs::os::fs::generic_utf8((from / mcpplibs::os::fs::from_utf8(*path)).lexically_normal().lexically_relative(root)));
            } else if ((*inner)["version"] || (*inner)["git"]) {
                package.dependencies.push_back(name);
            } else {
                keys_of(*inner, name, from, root, package);
            }
        } else {
            package.dependencies.push_back(name);
        }
    }
}

// What a package offers `frontend` (`[package.metadata.<frontend>.contributes]`), of `role` (every role when empty):
// a role's value is the program that fills it, a table (`name`, `program`, `file`), or an array of tables, several
// of one role. An entry of another shape is skipped.
void offered_by(const toml::table& manifest, const std::filesystem::path& dir, std::string_view frontend, std::string_view role,
                std::vector<Contribution>& found) {
    const auto space = manifest["package"]["namespace"].value<std::string>();
    const std::string name = manifest["package"]["name"].value<std::string>().value_or("");
    const std::string package = space ? std::format("{}.{}", *space, name) : name;
    const auto* offered = manifest.at_path(std::format("package.metadata.{}.contributes", frontend)).as_table();
    if (!offered) return;
    for (const auto& [key, value] : *offered) {
        if (!role.empty() && key.str() != role) continue;
        const auto one = [&](const toml::node& entry) {
            Contribution contribution{.frontend = std::string(frontend), .role = std::string(key.str()), .package = package, .dir = dir};
            if (const auto text = entry.value<std::string>()) {
                contribution.name = contribution.program = *text;
            } else if (const auto* table = entry.as_table()) {
                contribution.program = (*table)["program"].value<std::string>().value_or("");
                contribution.file = (*table)["file"].value<std::string>().value_or("");
                contribution.name = (*table)["name"].value<std::string>().value_or(contribution.program);
            } else {
                return;
            }
            found.push_back(std::move(contribution));
        };
        if (const auto* several = value.as_array())
            for (const auto& entry : *several) one(entry);
        else
            one(value);
    }
}

Package package_of(const toml::table& manifest, const std::filesystem::path& dir, const std::filesystem::path& root) {
    Package package{.dir = dir, .relative = dir == root ? std::string() : mcpplibs::os::fs::generic_utf8(dir.lexically_relative(root)),
                    .other_repository = another_repository(dir, root)};
    const auto space = manifest["package"]["namespace"].value<std::string>();
    const auto name = manifest["package"]["name"].value<std::string>().value_or("");
    package.name = space ? std::format("{}.{}", *space, name) : name;
    // Its plain values; a table's (`[package.metadata.openmui.runtime]`) as dotted keys ("runtime.openmui"), the table
    // itself said (its key, empty).
    if (const auto* metadata = manifest.at_path("package.metadata.openmui").as_table())
        for (const auto& [key, value] : *metadata) {
            if (const auto text = value.value<std::string>()) package.metadata[std::string(key.str())] = *text;
            if (const auto* table = value.as_table()) {
                package.metadata[std::string(key.str())] = "";
                for (const auto& [inner, said] : *table)
                    if (const auto text = said.value<std::string>()) package.metadata[std::format("{}.{}", key.str(), inner.str())] = *text;
            }
        }
    // The domains it holds (an array of names).
    if (const auto* domains = manifest.at_path("package.metadata.openmui.domains").as_array())
        for (const auto& domain : *domains)
            if (const auto text = domain.value<std::string>()) package.domains.push_back(*text);
    // What it starts from (`film = "src/film.ts#teaser"`), and what its own directories hold.
    if (const auto* entries = manifest.at_path("package.metadata.openmui.entries").as_table())
        for (const auto& [key, value] : *entries)
            if (const auto text = value.value<std::string>()) {
                const auto mark = text->find('#');
                package.entries.push_back({.name = std::string(key.str()), .file = text->substr(0, mark), .value = mark == std::string::npos ? std::string() : text->substr(mark + 1)});
            }
    if (const auto* directories = manifest.at_path("package.metadata.openmui.directories").as_table())
        for (const auto& [key, value] : *directories) {
            Directory one{.name = std::string(key.str())};
            if (const auto* said = value.as_table()) {
                const std::string holds = (*said)["holds"].value<std::string>().value_or("");
                for (const Holds each : {Holds::code, Holds::data})
                    if (holds == to_string(each)) one.holds = each;
                one.doc = (*said)["doc"].value<std::string>().value_or("");
            }
            package.directories.push_back(std::move(one));
        }
    // What it offers each front end.
    if (const auto* metadata = manifest.at_path("package.metadata").as_table())
        for (const auto& [frontend, table] : *metadata)
            if (table.as_table() && (*table.as_table())["contributes"]) offered_by(manifest, dir, frontend.str(), {}, package.contributes);
    // Its profile: what it says, or an application's kind (`kind = "app"`, as omui's templates write it).
    if (const auto found = package.metadata.find("profile"); found != package.metadata.end()) package.profile = found->second;
    else if (const auto kind = package.metadata.find("kind"); kind != package.metadata.end() && kind->second == "app") package.profile = "app";
    if (const auto* included = manifest.at_path("pack.include").as_array())
        for (const auto& entry : *included)
            if (const auto text = entry.value<std::string>()) package.packed.push_back(*text);
    const auto* targets = manifest["targets"].as_table();
    package.library = !targets || targets->empty();
    if (targets)
        for (const auto& [name, target] : *targets)
            if (const auto* one = target.as_table()) {
                if ((*one)["kind"].value<std::string>() == "lib") package.library = true;
                if ((*one)["kind"].value<std::string>() == "bin") package.programs.emplace_back(name.str());
            }
    for (const std::string_view section : {"dependencies", "dev-dependencies", "build-dependencies"})
        if (const auto* table = manifest[section].as_table()) keys_of(*table, "", dir, root, package);
    return package;
}

}  // namespace

std::expected<Project, std::string> read(const std::filesystem::path& given) {
    std::error_code error;
    Project project{.root = std::filesystem::absolute(given, error).lexically_normal()};
    if (project.root.filename().empty()) project.root = project.root.parent_path();  // "dir/" → "dir"
    std::string problem;
    const auto root_manifest = read_toml(project.root / "mcpp.toml", problem);
    if (!root_manifest) return std::unexpected(problem.empty() ? std::string("no mcpp.toml") : problem);
    if ((*root_manifest)["package"]) project.packages.push_back(package_of(*root_manifest, project.root, project.root));
    if (const auto* list = root_manifest->at_path("workspace.members").as_array()) {
        project.workspace = true;
        for (const auto& entry : *list) {
            const auto pattern = entry.value<std::string>();
            if (!pattern) continue;
            if (!pattern->ends_with("/*")) {
                project.members.push_back(*pattern);
                continue;
            }
            std::vector<std::string> children;
            for (const auto& child : std::filesystem::directory_iterator(project.root / mcpplibs::os::fs::from_utf8(pattern->substr(0, pattern->size() - 2)), error))
                if (std::filesystem::exists(child.path() / "mcpp.toml", error)) children.push_back(mcpplibs::os::fs::generic_utf8(child.path().lexically_relative(project.root)));
            std::ranges::sort(children);
            project.members.insert(project.members.end(), children.begin(), children.end());
        }
    } else if ((*root_manifest)["workspace"]) {
        project.workspace = true;
    }
    for (const auto& member : project.members) {
        const auto dir = project.root / mcpplibs::os::fs::from_utf8(member);
        auto manifest = read_toml(dir / "mcpp.toml", problem);
        if (!manifest) {
            project.problems.push_back(problem);
            continue;
        }
        project.packages.push_back(package_of(*manifest, dir, project.root));
    }
    // Each package's own files: under its directory, not in a nested package's or a build tree.
    std::set<std::filesystem::path> package_dirs;
    for (const auto& package : project.packages) package_dirs.insert(package.dir);
    for (auto& package : project.packages) {
        for (auto walker = std::filesystem::recursive_directory_iterator(package.dir, std::filesystem::directory_options::skip_permission_denied, error);
             walker != std::filesystem::recursive_directory_iterator(); walker.increment(error)) {
            if (error) break;
            const auto leaf = mcpplibs::os::fs::utf8(walker->path().filename());
            if (walker->is_directory(error)) {
                const bool nested = package_dirs.contains(walker->path()) || std::filesystem::exists(walker->path() / "mcpp.toml", error) ||
                                    std::filesystem::exists(walker->path() / ".git", error);
                // A dot-directory is a tool's state (.openmui, .mcpp, .git), not the package's sources.
                const bool made = leaf == "out" && walker.depth() == 0;  // the layout's: made from the rest
                if (nested || made || leaf.starts_with('.') || std::ranges::contains(build_trees, leaf)) walker.disable_recursion_pending();
                continue;
            }
            package.files.push_back(mcpplibs::os::fs::generic_utf8(walker->path().lexically_relative(package.dir)));
        }
        std::ranges::sort(package.files);
    }
    return project;
}

namespace {

// Every directory a manifest's path dependencies name, of every kind: its own tables, a feature's, a platform's.
void path_dependencies(const toml::table& manifest, const std::filesystem::path& dir, std::vector<std::filesystem::path>& out) {
    const auto from_table = [&](const toml::table& table) {
        const auto walk = [&](const auto& self, const toml::table& level) -> void {
            for (const auto& [_, value] : level)
                if (const auto* inner = value.as_table()) {
                    if (const auto path = (*inner)["path"].value<std::string>()) out.push_back((dir / mcpplibs::os::fs::from_utf8(*path)).lexically_normal());
                    else if (!(*inner)["version"] && !(*inner)["git"]) self(self, *inner);  // a dotted name's inner keys
                }
        };
        walk(walk, table);
    };
    for (const std::string_view section : {"dependencies", "dev-dependencies", "build-dependencies"})
        if (const auto* table = manifest[section].as_table()) from_table(*table);
    if (const auto* features = manifest["feature-deps"].as_table())
        for (const auto& [_, table] : *features)
            if (const auto* one = table.as_table()) from_table(*one);
    if (const auto* platforms = manifest["target"].as_table())
        for (const auto& [_, platform] : *platforms)
            if (const auto* one = platform.as_table())
                for (const std::string_view section : {"dependencies", "dev-dependencies", "build-dependencies"})
                    if (const auto* table = (*one)[section].as_table()) from_table(*table);
    if (const auto* shared = manifest.at_path("workspace.dependencies").as_table()) from_table(*shared);
}

// A workspace's members' directories ("dir/*" expanded).
std::vector<std::filesystem::path> members_of(const toml::table& manifest, const std::filesystem::path& dir) {
    std::vector<std::filesystem::path> out;
    std::error_code error;
    if (const auto* list = manifest.at_path("workspace.members").as_array())
        for (const auto& entry : *list) {
            const auto pattern = entry.value<std::string>();
            if (!pattern) continue;
            if (!pattern->ends_with("/*")) {
                out.push_back((dir / mcpplibs::os::fs::from_utf8(*pattern)).lexically_normal());
                continue;
            }
            for (const auto& child : std::filesystem::directory_iterator(dir / mcpplibs::os::fs::from_utf8(pattern->substr(0, pattern->size() - 2)), error))
                if (std::filesystem::exists(child.path() / "mcpp.toml", error)) out.push_back(child.path().lexically_normal());
        }
    return out;
}

// The workspace `dir` is a member of: the nearest manifest above it with [workspace] that lists it.
std::optional<std::filesystem::path> enclosing_workspace(const std::filesystem::path& dir) {
    std::string problem;
    for (auto above = dir.parent_path(); !above.empty(); above = above.parent_path()) {
        std::error_code error;
        if (std::filesystem::is_regular_file(above / "mcpp.toml", error))
            if (const auto manifest = read_toml(above / "mcpp.toml", problem);
                manifest && (*manifest)["workspace"]) {
                const auto members = members_of(*manifest, above);
                if (std::ranges::contains(members, dir)) return above;
            }
        if (above == above.parent_path()) break;
    }
    return std::nullopt;
}

}  // namespace

std::expected<std::vector<Contribution>, std::string> contributions(const std::filesystem::path& given, std::string_view frontend, std::string_view role) {
    std::error_code error;
    std::filesystem::path root = std::filesystem::absolute(given, error).lexically_normal();
    if (root.filename().empty()) root = root.parent_path();
    std::string problem;
    if (!read_toml(root / "mcpp.toml", problem))
        return std::unexpected(problem.empty() ? std::string("no mcpp.toml") : problem);
    // Breadth first from the project, then the workspace it is a member of: the nearest first, each package once.
    std::deque<std::filesystem::path> queue{root};
    if (const auto workspace = enclosing_workspace(root)) queue.push_back(*workspace);
    std::set<std::filesystem::path> seen;
    std::vector<Contribution> found;
    while (!queue.empty()) {
        const std::filesystem::path dir = queue.front();
        queue.pop_front();
        if (!seen.insert(dir).second) continue;
        const auto manifest = read_toml(dir / "mcpp.toml", problem);
        if (!manifest) continue;
        if ((*manifest)["package"]) offered_by(*manifest, dir, frontend, role, found);
        std::vector<std::filesystem::path> next = members_of(*manifest, dir);
        path_dependencies(*manifest, dir, next);
        for (auto& one : next)
            if (!seen.contains(one)) queue.push_back(std::move(one));
    }
    return found;
}

std::optional<Launch> launch_of(const Contribution& contribution) {
    if (contribution.program.empty()) return std::nullopt;
    if (const auto installed = mcpplibs::os::env::find_executable(contribution.program)) return Launch{.program = *installed, .built = true};
    const auto mcpp = mcpplibs::os::env::find_executable("mcpp");
    if (!mcpp) return std::nullopt;
    return Launch{.program = *mcpp, .args = {"run", "-q", contribution.program, "--"}, .cwd = contribution.dir};
}

}  // namespace mlibs::project
