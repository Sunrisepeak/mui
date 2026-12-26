// The kinds' registry read from a workspace's manifests (mlibs.xdef): toml++ reports a manifest that is not
// TOML by throwing, so it is read here, in a native unit, and the error becomes a problem.
module mlibs.xdef.tool;

import std;
import mcpplibs.os;
import tomlplusplus;
import mlibs.xdef;
import mlibs.project;

namespace mlibs::xdef {

namespace {

// The members a root manifest lists, `dir/*` as the children that hold a manifest.
std::vector<std::filesystem::path> members(const std::filesystem::path& workspace, const toml::table& root) {
    std::vector<std::filesystem::path> out;
    const auto* list = root["workspace"]["members"].as_array();
    if (!list) return out;
    for (const auto& entry : *list) {
        const auto pattern = entry.value<std::string>();
        if (!pattern) continue;
        if (pattern->ends_with("/*")) {
            std::vector<std::filesystem::path> children;
            std::error_code error;
            for (const auto& child : std::filesystem::directory_iterator(workspace / mcpplibs::os::fs::from_utf8(pattern->substr(0, pattern->size() - 2)), error))
                if (std::filesystem::exists(child.path() / "mcpp.toml", error)) children.push_back(child.path());
            std::ranges::sort(children);
            out.insert(out.end(), children.begin(), children.end());
        } else {
            out.push_back(workspace / mcpplibs::os::fs::from_utf8(*pattern));
        }
    }
    return out;
}

// A directory's one spelling: normal, without a trailing separator ("a/b/.." is "a").
std::filesystem::path directory_of(const std::filesystem::path& path) {
    auto normal = path.lexically_normal();
    return normal.has_filename() || !normal.has_parent_path() ? normal : normal.parent_path();
}

std::string package_name(const toml::table& manifest) {
    const auto space = manifest["package"]["namespace"].value<std::string>();
    const auto name = manifest["package"]["name"].value<std::string>().value_or("?");
    return space ? std::format("{}.{}", *space, name) : name;
}

// The checkouts beside a workspace, each read once: the packages one holds, by name. A workspace takes hundreds of
// packages by git, and a checkout has as many manifests, so a look for one package does not read them again.
class Checkouts {
public:
    explicit Checkouts(const std::filesystem::path& workspace) : beside_(directory_of(std::filesystem::absolute(workspace)).parent_path()) {}

    std::optional<std::filesystem::path> find(std::string_view address, std::string_view package) {
        const std::string name = beside_directory(address);
        if (name.empty()) return std::nullopt;
        const auto [checkout, added] = read_.try_emplace(name);
        if (added) checkout->second = packages_of(beside_ / mcpplibs::os::fs::from_utf8(name));
        const auto found = checkout->second.find(package);
        return found == checkout->second.end() ? std::nullopt : std::optional(found->second);
    }

private:
    using Packages = std::map<std::string, std::filesystem::path, std::less<>>;

    // The first of a name is the one: the root's own package, then the members in their order.
    static Packages packages_of(const std::filesystem::path& checkout) {
        Packages out;
        std::string problem;
        const auto root = project::read_toml(checkout / "mcpp.toml", problem);
        if (!root) return out;
        if ((*root)["package"].as_table()) out.emplace(package_name(*root), directory_of(checkout));
        for (const auto& member : members(checkout, *root))
            if (const auto manifest = project::read_toml(member / "mcpp.toml", problem); manifest && (*manifest)["package"].as_table())
                out.emplace(package_name(*manifest), directory_of(member));
        return out;
    }

    std::filesystem::path beside_;
    std::map<std::string, Packages> read_;
};

// The directories of the packages a manifest takes by `path` (every dependency table, a platform's too), from its
// own directory, and by git where a checkout beside the workspace holds them.
std::vector<std::filesystem::path> path_dependencies(Checkouts& checkouts, const std::filesystem::path& directory, const toml::table& manifest) {
    std::vector<std::filesystem::path> out;
    const auto from_table = [&](const toml::table* table) {
        if (!table) return;
        // A namespaced dependency is a dotted key: its table nests (`mlibs.json = { path = … }` is mlibs → json).
        const auto visit = [&](const auto& self, const toml::table& level, const std::string& prefix) -> void {
            for (const auto& [key, node] : level) {
                const auto* spec = node.as_table();
                if (!spec) continue;
                const std::string name = prefix.empty() ? std::string(key.str()) : std::format("{}.{}", prefix, key.str());
                if (const auto path = (*spec)["path"].value<std::string>()) {
                    out.push_back(directory_of(directory / mcpplibs::os::fs::from_utf8(*path)));
                    continue;
                }
                if (const auto address = (*spec)["git"].value<std::string>()) {
                    if (auto found = checkouts.find(*address, name)) out.push_back(std::move(*found));
                    continue;
                }
                self(self, *spec, name);
            }
        };
        visit(visit, *table, "");
    };
    for (const auto* kind : {"dependencies", "dev-dependencies", "build-dependencies"}) from_table(manifest[kind].as_table());
    if (const auto* targets = manifest["target"].as_table())
        for (const auto& [_, target] : *targets)
            if (const auto* one = target.as_table())
                for (const auto* kind : {"dependencies", "dev-dependencies", "build-dependencies"}) from_table((*one)[kind].as_table());
    return out;
}

// The modules an owner offers scripts by name (D-426): `[package.metadata.typescript.contributes] module = { name, file }`,
// or a list of them.
void offered_by(const toml::table& manifest, const std::filesystem::path& directory, const std::string& owner, Registry& registry) {
    const auto offer = [&](const toml::node& entry) {
        const auto* table = entry.as_table();
        const auto name = table ? (*table)["name"].value<std::string>() : std::nullopt, file = table ? (*table)["file"].value<std::string>() : std::nullopt;
        if (!name || !file) {
            registry.problems.push_back(std::format("{}: a module it contributes says its `name` and `file`", owner));
            return;
        }
        if (std::ranges::contains(registry.offered, *name, &mlibs::ts::NamedModule::name)) {
            registry.problems.push_back(std::format("{}: the module {} is another owner's already (one name, one owner)", owner, *name));
            return;
        }
        const auto text = mcpplibs::os::fs::read(directory / mcpplibs::os::fs::from_utf8(*file));
        if (!text) {
            registry.problems.push_back(std::format("{}: the module {} it contributes is not at {}", owner, *name, *file));
            return;
        }
        registry.offered.push_back({*name, *text});
    };
    const auto modules = manifest.at_path("package.metadata.typescript.contributes.module");
    if (const auto* several = modules.as_array())
        for (const auto& entry : *several) offer(entry);
    else if (modules)
        offer(*modules.node());
}

}  // namespace

std::string beside_directory(std::string_view address) {
    while (address.ends_with('/')) address.remove_suffix(1);
    if (address.ends_with(".git")) address.remove_suffix(4);
    std::string name(address.substr(address.rfind('/') == std::string_view::npos ? 0 : address.rfind('/') + 1));
    for (auto& character : name) character = static_cast<char>(std::tolower(static_cast<unsigned char>(character)));
    if (name == "openmui" && address.contains("/openlifa/")) return "spec";  // the specification: spec/, as every tree names it
    return name;
}

std::optional<std::filesystem::path> beside(const std::filesystem::path& workspace, std::string_view address, std::string_view package) {
    return Checkouts(workspace).find(address, package);
}

std::expected<Registry, std::string> Registry::read(const std::filesystem::path& workspace) {
    std::string problem;
    const auto root = project::read_toml(workspace / "mcpp.toml", problem);
    if (!root) return std::unexpected(problem);
    Registry registry;
    std::map<std::string, std::string> owners;  // kind → its owner, for the one-owner rule
    // The workspace's members, then every package they reach by `path` outside it: a repository of the split takes
    // the packages of the repositories below it beside it, and their kinds and define modules are its data's too.
    std::vector<std::filesystem::path> packages = members(workspace, *root);
    if ((*root)["package"].as_table()) packages.insert(packages.begin(), workspace);  // a root that is a package itself
    std::set<std::filesystem::path> seen;
    Checkouts checkouts(workspace);
    for (const auto& member : packages) seen.insert(directory_of(member));
    for (std::size_t at = 0; at < packages.size(); ++at) {
        const auto member = packages[at];
        auto manifest = project::read_toml(member / "mcpp.toml", problem);
        if (!manifest) continue;  // a member that is not TOML is the lint's (toml)
        for (auto& reached : path_dependencies(checkouts, member, *manifest))
            if (std::error_code error; seen.insert(reached).second && std::filesystem::exists(reached / "mcpp.toml", error)) packages.push_back(std::move(reached));
        const std::string owner = package_name(*manifest);
        offered_by(*manifest, member, owner, registry);
        const auto* entry = manifest->at_path("package.metadata.openmui.xdef").as_table();
        if (!entry) continue;
        const auto* kinds = (*entry)["kinds"].as_table();
        if (!kinds) {
            registry.problems.push_back(std::format("{}: [package.metadata.openmui.xdef] has `kinds = {{ <kind> = <major> }}`", owner));
            continue;
        }
        std::map<std::string, std::string> module_of;  // kind → its define module
        if (const auto* modules = (*entry)["modules"].as_table())
            for (const auto& [module, list] : *modules)
                if (const auto* names = list.as_array())
                    for (const auto& name : *names)
                        if (const auto kind = name.value<std::string>()) module_of[*kind] = std::string(module.str());
        for (const auto& [key, value] : *kinds) {
            const std::string kind(key.str());
            const auto major = value.value<std::int64_t>();
            if (!major || *major < 1) {
                registry.problems.push_back(std::format("{}: the kind {} has no major version (a whole number from 1)", owner, kind));
                continue;
            }
            if (const auto [at, added] = owners.emplace(kind, owner); !added) {
                registry.problems.push_back(std::format("the kind {} has two owners: {} and {} (one kind, one owner)", kind, at->second, owner));
                continue;
            }
            const auto module = module_of.find(kind);
            registry.kinds.push_back({kind, static_cast<int>(*major), owner, module == module_of.end() ? std::string() : module->second});
            if (module != module_of.end()) module_of.erase(module);
        }
        for (const auto& [kind, module] : module_of)
            registry.problems.push_back(std::format("{}: {} defines {}, which is not among its kinds", owner, module, kind));
    }
    return registry;
}

}  // namespace mlibs::xdef
