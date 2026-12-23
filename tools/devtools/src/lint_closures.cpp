// The rules over what the manifests reach (the third group moved from tools/lint/lint.py): licenses,
// platforms, pins and closure.
module mlibs.devtools.lint;

import std;
import tomlplusplus;
import mcpplibs.os;
import :tree;

namespace mlibs::devtools::lint {

namespace fs = std::filesystem;

namespace {

const toml::table* table_at(const toml::table* data, std::string_view key) {
    if (!data) return nullptr;
    const auto* node = data->get(key);
    return node ? node->as_table() : nullptr;
}

std::string string_at(const toml::table* data, std::string_view key) {
    if (!data || !data->get(key)) return {};
    return data->get(key)->value_or(std::string{});
}

std::vector<std::string> strings_at(const toml::table* data, std::string_view key) {
    std::vector<std::string> out;
    if (const auto* list = data && data->get(key) ? data->get(key)->as_array() : nullptr)
        for (const auto& item : *list)
            if (auto text = item.value<std::string>()) out.push_back(*text);
    return out;
}

std::string package_name(const toml::table& data) {
    const auto* package = table_at(&data, "package");
    const std::string name = string_at(package, "name"), space = string_at(package, "namespace");
    return space.empty() ? name : space + "." + name;
}

// A dependency's own table: the TOML node as a table, or null for a bare version string.
const toml::table* spec_of(const toml::node* node) { return node ? node->as_table() : nullptr; }

// A dependency's value as the script printed it (a version string, or the table): compared, not shown.
std::string spelled(const toml::node* node) {
    if (!node) return {};
    if (auto text = node->value<std::string>()) return std::format("'{}'", *text);
    std::ostringstream out;
    if (const auto* table = node->as_table()) out << *table;
    return out.str();
}

std::vector<const toml::table*> tables_of(const toml::table& data, std::initializer_list<std::string_view> kinds, bool targets_too = true) {
    std::vector<const toml::table*> out;
    for (const auto kind : kinds) out.push_back(table_at(&data, kind));
    if (targets_too)
        if (const auto* targets = table_at(&data, "target"))
            for (const auto& [_, target] : *targets)
                for (const auto kind : kinds) out.push_back(table_at(target.as_table(), kind));
    return out;
}

// Licences (D-83): GPL and AGPL never, dynamic linking included; LGPL only as an optional plugin linked
// dynamically. tools/lint/licenses.toml lists every index package the workspace reaches.
std::set<std::string> index_packages(const Workspace& workspace) {
    std::set<std::string> names;
    std::vector<const toml::table*> manifests;
    for (const auto& member : workspace.members)
        if (member.data) manifests.push_back(&*member.data);
    if (workspace.root_data) manifests.push_back(&*workspace.root_data);
    for (const auto* data : manifests)
        for (const auto* table : tables_of(*data, {"dependencies", "dev-dependencies", "build-dependencies"}))
            if (table)
                for (const auto& [name, node] : flatten(*table))
                    if (const auto* spec = spec_of(node); !spec || !(spec->get("path") || spec->get("git"))) names.insert(name);  // a path or a lower repository: ours
    if (const auto lock = mcpplibs::os::fs::read(workspace.root / "mcpp.lock")) {
        try {
            const auto data = toml::parse(*lock);
            // The index's packages the build resolved, each by its full name (a lock may key one by its short name,
            // `cmdline` of the namespace mcpplibs); a package from git or a path is not the index's.
            if (const auto* packages = table_at(&data, "package"))
                for (const auto& [key, entry] : *packages) {
                    const auto* one = entry.as_table();
                    const std::string source = one && one->get("source") ? one->get("source")->value_or(std::string()) : std::string();
                    if (!source.empty() && !source.starts_with("index")) continue;
                    std::string name(key.str());
                    // A package resolved with a patch carries its patch's hash (`compat.clipper2+p53e7…`): the
                    // package is the one before it.
                    if (const auto patched = name.find("+p"); patched != std::string::npos) name.resize(patched);
                    if (const auto space = one && one->get("namespace") ? one->get("namespace")->value<std::string>() : std::nullopt;
                        space && !space->empty() && !name.starts_with(*space + "."))
                        name = std::format("{}.{}", *space, name);
                    names.insert(std::move(name));
                }
        } catch (const toml::parse_error&) {
        }
    }
    return names;
}

// The licences a local mcpp index's descriptor lists, when one is there.
std::optional<std::vector<std::string>> index_licences(std::string_view name) {
    const fs::path indices = mcpplibs::os::fs::from_utf8(mcpplibs::os::env::get("HOME").value_or("")) / ".mcpp" / "indices";
    std::error_code error;
    std::vector<fs::path> roots;
    for (const auto& index : fs::directory_iterator(indices, error))
        if (fs::is_directory(index.path() / "pkgs")) roots.push_back(index.path() / "pkgs");
    std::ranges::sort(roots);
    for (const auto& pkgs : roots) {
        std::vector<fs::path> candidates;
        const auto add_named = [&](std::string_view file) {
            for (const auto& group : fs::directory_iterator(pkgs, error))
                if (fs::exists(group.path() / mcpplibs::os::fs::from_utf8(std::string(file) + ".lua"))) candidates.push_back(group.path() / mcpplibs::os::fs::from_utf8(std::string(file) + ".lua"));
        };
        add_named(name);
        if (name.starts_with("mcpplibs.mwrap.")) candidates.push_back(pkgs / "mwrap" / mcpplibs::os::fs::from_utf8(std::string(name.substr(15)) + ".lua"));
        if (name.starts_with("mcpplibs.")) add_named(name.substr(9));
        for (const auto& file : candidates) {
            const auto text = mcpplibs::os::fs::read(file);
            if (!text) continue;
            static const std::regex licences(R"(licenses\s*=\s*\{([^}]*)\})");
            static const std::regex quoted(R"lit("([^"]+)")lit");
            std::smatch found;
            std::vector<std::string> out;
            if (std::regex_search(*text, found, licences)) {
                const std::string inside = found[1].str();
                for (std::sregex_iterator it(inside.begin(), inside.end(), quoted), end; it != end; ++it) out.push_back((*it)[1].str());
            }
            return out;
        }
    }
    return std::nullopt;
}

std::string python_list(std::vector<std::string> names) {
    std::string text = "[";
    for (const auto& name : names) text += std::format("{}'{}'", text.size() > 1 ? ", " : "", name);
    return text + "]";
}

}  // namespace

std::vector<std::string> features_on(const toml::table& data, const std::set<std::string>& asked, bool defaults) {
    const auto* table = table_at(&data, "features");
    std::vector<std::string> pending(asked.begin(), asked.end());
    if (defaults)
        for (auto& name : strings_at(table, "default")) pending.push_back(std::move(name));
    std::set<std::string> active;
    while (!pending.empty()) {
        const std::string feature = std::move(pending.back());
        pending.pop_back();
        if (active.contains(feature) || feature.contains('/')) continue;
        active.insert(feature);
        const toml::node* spec = table ? table->get(feature) : nullptr;
        if (!spec) continue;
        if (const auto* list = spec->as_array()) {
            for (const auto& item : *list)
                if (auto text = item.value<std::string>()) pending.push_back(*text);
        } else if (const auto* inner = spec->as_table()) {
            for (auto& name : strings_at(inner, "implies")) pending.push_back(std::move(name));
        }
    }
    return {active.begin(), active.end()};
}

std::vector<Problem> check_licences(const Workspace& workspace) {
    std::vector<Problem> problems;
    const auto text = mcpplibs::os::fs::read(workspace.root / "tools" / "lint" / "licenses.toml");
    toml::table table;
    if (text) {
        try {
            table = toml::parse(*text);
        } catch (const toml::parse_error& failure) {
            return {{"licenses", "tools/lint/licenses.toml", std::format("not valid TOML: {}", failure.description())}};
        }
    }
    const auto* listed = table_at(&table, "packages");
    const auto* dynamic = table_at(&table, "dynamic");
    for (const auto& name : index_packages(workspace)) {
        const toml::node* entry = listed ? listed->get(name) : nullptr;
        if (!entry) {
            problems.push_back({"licenses", name, "not in tools/lint/licenses.toml: list it with its licences (SPDX) before depending on it"});
            continue;
        }
        std::vector<std::string> licences;
        if (const auto* list = entry->as_array())
            for (const auto& item : *list)
                if (auto one = item.value<std::string>()) licences.push_back(*one);
        for (const auto& licence : licences) {
            if (licence.starts_with("GPL-") || licence.starts_with("AGPL-"))
                problems.push_back({"licenses", name, std::format("{}: no GPL or AGPL in openmui, dynamically linked or not (D-83)", licence)});
            else if (licence.starts_with("LGPL-") && !(dynamic && dynamic->contains(name)))
                problems.push_back({"licenses", name, std::format("{}: an LGPL library only as an optional plugin, linked dynamically and listed under [dynamic] (D-83)", licence)});
        }
        auto known = index_licences(name);
        if (known && !known->empty()) {
            auto sorted_known = *known, sorted_listed = licences;
            std::ranges::sort(sorted_known);
            std::ranges::sort(sorted_listed);
            if (sorted_known != sorted_listed)
                problems.push_back({"licenses", name, std::format("tools/lint/licenses.toml says {}, the index says {}", python_list(licences), python_list(*known))});
        }
    }
    return problems;
}

// Third-party libraries only as modules (D-355): a member names no `compat.*` package (in a dependency table of
// any kind, or a feature's forward) — the switches are its wrap's features; and one library is reached through one
// wrap in the whole tree, not a standalone `mcpplibs.mwrap.<lib>` in one member and the collection's feature
// `<lib>` in another. `tools/lint/thirdparty.toml`'s [owed] names a member still owing it and what removes it; an
// entry no member needs any more is reported too.
std::vector<Problem> check_wraps(const Workspace& workspace) {
    std::vector<Problem> problems;
    // The collection's features that only forward a standalone package of the organisation (its catalog's
    // standalone kind): the same wrap as `mcpplibs.mwrap.<lib>`.
    static const std::set<std::string> forwarded{"slint", "llamacpp", "openssl", "libjpeg_turbo", "opencv", "ffmpeg", "nanobind",
                                                 "protobuf", "grpc", "boost", "jolt", "sdl3", "onnxruntime"};
    std::map<std::string, std::string> owed;  // member → the package it still names
    if (const auto text = mcpplibs::os::fs::read(workspace.root / "tools" / "lint" / "thirdparty.toml")) {
        try {
            const toml::table table = toml::parse(*text);
            if (const auto* rows = table_at(&table, "owed"))
                for (const auto& [member, row] : *rows) owed[std::string(member.str())] = string_at(row.as_table(), "package");
        } catch (const toml::parse_error& failure) {
            return {{"thirdparty", "tools/lint/thirdparty.toml", std::format("not valid TOML: {}", failure.description())}};
        }
    }
    std::set<std::string> owing;
    std::map<std::string, std::set<std::string>> standalone, collection;  // library → members
    for (const auto& member : workspace.members) {
        if (!member.data) continue;
        const auto note = [&](const std::string& name, std::string_view where) {
            if (name.starts_with("compat.")) {
                if (const auto it = owed.find(member.path); it != owed.end() && it->second == name) {
                    owing.insert(member.path);
                    return;
                }
                problems.push_back({"thirdparty", member.path + "/mcpp.toml",
                                    std::format("{} names {}: a third-party library through its wrap's module and features, never compat.* (D-355)", where, name)});
            } else if (name.starts_with("mcpplibs.mwrap.")) {
                standalone[name.substr(std::string_view("mcpplibs.mwrap.").size())].insert(member.path);
            }
        };
        const auto collect = [&](const toml::table* table, std::string_view where) {
            if (!table) return;
            for (const auto& [name, node] : flatten(*table)) {
                note(name, where);
                if (name == "mcpplibs.mwrap")
                    for (const auto& feature : strings_at(spec_of(node), "features")) collection[feature.substr(0, feature.find('-'))].insert(member.path);
            }
        };
        for (const auto* table : tables_of(*member.data, {"dependencies", "dev-dependencies", "build-dependencies"})) collect(table, "a dependency");
        if (const auto* features = table_at(&*member.data, "feature-deps"))
            for (const auto& [_, table] : *features) collect(table.as_table(), "a feature's dependency");
        if (const auto* features = table_at(&*member.data, "features"))
            for (const auto& [name, spec] : *features)
                for (const auto& target : strings_at(spec.as_table(), "forward")) {
                    const std::string package = target.substr(0, target.find('/'));
                    if (package.starts_with("compat.")) note(package, std::format("the feature `{}` forwards to", name.str()));
                    else if (package == "mcpplibs.mwrap") {
                        const std::string feature = target.substr(target.find('/') + 1);
                        collection[feature.substr(0, feature.find('-'))].insert(member.path);
                    }
                }
    }
    for (const auto& [member, package] : owed)
        if (!owing.contains(member))
            problems.push_back({"thirdparty", "tools/lint/thirdparty.toml",
                                std::format("[owed] names {} for {}, which it no longer names: take the entry out", member, package)});
    for (const auto& [library, built_in] : collection) {
        const auto alone = standalone.find(library);
        if (alone == standalone.end() || forwarded.contains(library)) continue;
        problems.push_back({"thirdparty", *alone->second.begin() + "/mcpp.toml",
                            std::format("{} is reached through two wraps: mcpplibs.mwrap.{} here and the collection's feature `{}` in {}: one library, one wrap (D-355)",
                                        library, library, library, *built_in.begin())});
    }
    return problems;
}

// Platforms (D-84): a package that says it runs on the Web (`platforms` lists "emscripten") depends — its
// tests too — only on packages of the workspace that say so as well (CI's Web row tests exactly those).
std::vector<Problem> check_platforms(const Workspace& workspace) {
    std::vector<Problem> problems;
    std::set<std::string> web, known;
    for (const auto& member : workspace.members) {
        if (!member.data) continue;
        known.insert(member.path);
        if (std::ranges::contains(strings_at(table_at(&*member.data, "package"), "platforms"), "emscripten")) web.insert(member.path);
    }
    // A target table counts on the Web only when its selector can choose the Web: `cfg(os = "emscripten")` or a
    // selector that names no system; `cfg(not(os = "emscripten"))` or another system's is native (mcpp#942).
    const auto chooses_web = [](std::string_view selector) {
        if (selector.contains("emscripten")) return !selector.contains("not(");
        return !selector.contains("os =") && !selector.contains("os=");
    };
    for (const auto& path : web) {
        const Member& member = *workspace.find(path);
        std::vector<const toml::table*> tables = tables_of(*member.data, {"dependencies", "dev-dependencies"}, false);
        if (const auto* targets = table_at(&*member.data, "target"))
            for (const auto& [selector, target] : *targets)
                if (chooses_web(selector.str()))
                    for (const auto kind : {"dependencies", "dev-dependencies"}) tables.push_back(table_at(target.as_table(), kind));
        for (const auto* table : tables) {
            if (!table) continue;
            for (const auto& [name, node] : flatten(*table)) {
                const auto at = spec_of(node) ? dependency_at(workspace, member.path, name, *spec_of(node)) : std::nullopt;
                if (!at) continue;
                const std::string& dependency = *at;
                if (known.contains(dependency) && !web.contains(dependency))
                    problems.push_back({"platforms", member.path,
                                        std::format("runs on the Web (emscripten) but depends on {} ({}), which does not say it does", dependency, name)});
            }
        }
    }
    return problems;
}

// A graph-wide pin of the root ([package.metadata.openmui.pins]) is declared, the same, by every member
// whose graph reaches the package it is for — and by every template's project, which reaches them all.
std::vector<Problem> check_pins(const Workspace& workspace) {
    std::vector<Problem> problems;
    if (!workspace.root_data) return problems;
    const auto* pins = table_at(table_at(table_at(table_at(&*workspace.root_data, "package"), "metadata"), "openmui"), "pins");
    if (!pins || pins->empty()) return problems;
    std::map<std::string, const toml::node*> root_dependencies;
    if (const auto* table = table_at(&*workspace.root_data, "dependencies"))
        for (const auto& [name, node] : flatten(*table)) root_dependencies[name] = node;

    std::map<std::string, std::map<std::string, const toml::node*>> loaded;
    const auto dependencies_of = [&](const std::string& path) -> const std::map<std::string, const toml::node*>& {
        auto [it, fresh] = loaded.try_emplace(path);
        if (!fresh) return it->second;
        const Member* member = workspace.find(path);
        const toml::table* data = member && member->data ? &*member->data : (path == "." ? &*workspace.root_data : nullptr);
        if (!data) return it->second;
        for (const auto* table : {table_at(data, "dependencies"), table_at(data, "dev-dependencies")})
            if (table)
                for (const auto& [name, node] : flatten(*table)) it->second[name] = node;
        if (const auto* targets = table_at(data, "target"))
            for (const auto& [_, target] : *targets)
                if (const auto* table = table_at(target.as_table(), "dependencies"))
                    for (const auto& [name, node] : flatten(*table)) it->second[name] = node;
        return it->second;
    };
    const std::function<bool(const std::string&, const std::string&, std::set<std::string>&)> reaches =
        [&](const std::string& path, const std::string& package, std::set<std::string>& seen) {
            if (!seen.insert(path).second) return false;
            for (const auto& [name, node] : dependencies_of(path)) {
                if (name == package) return true;
                if (const auto at = spec_of(node) ? dependency_at(workspace, path, name, *spec_of(node)) : std::nullopt)
                    if (!at->empty() && reaches(*at, package, seen)) return true;
            }
            return false;
        };

    // A template's project depends on openmui itself, so it reaches every pinned package.
    std::vector<std::pair<std::string, toml::table>> templates;
    std::error_code error;
    const fs::path directory = workspace.root / "modules/projects/omui/sdk/templates";
    std::vector<fs::path> files;
    for (const auto& entry : fs::directory_iterator(directory, error))
        if (fs::exists(entry.path() / "mcpp.toml.in")) files.push_back(entry.path() / "mcpp.toml.in");
    std::ranges::sort(files);
    for (const auto& file : files) {
        const std::string where = mcpplibs::os::fs::generic_utf8(file.lexically_relative(workspace.root));
        // Placeholders as mcpp renders them (`{{project.name}}` → a name).
        static const std::regex placeholder(R"(\{\{[^}]*\}\})");
        const std::string text = std::regex_replace(mcpplibs::os::fs::read(file).value_or(""), placeholder, "placeholder");
        try {
            templates.emplace_back(where, toml::parse(text));
        } catch (const toml::parse_error& failure) {
            problems.push_back({"pins", where, std::format("not valid TOML: {}", failure.description())});
        }
    }

    for (const auto& [key, value] : *pins) {
        const std::string pinned(key.str()), package = value.value_or(std::string{});
        const auto want = root_dependencies.find(pinned);
        if (want == root_dependencies.end()) {
            problems.push_back({"pins", "mcpp.toml", std::format("pins `{}` but does not declare it in [dependencies]", pinned)});
            continue;
        }
        const std::string wanted = spelled(want->second);
        for (const auto& [where, data] : templates) {
            std::string have;
            if (const auto* table = table_at(&data, "dependencies"))
                for (const auto& [name, node] : flatten(*table))
                    if (name == pinned) have = spelled(node);
            if (have != wanted) problems.push_back({"pins", where, std::format("an openmui project reaches {}: declare `{} = {}`", package, pinned, wanted)});
        }
        for (const auto& member : workspace.members) {
            std::set<std::string> seen;
            if (!reaches(member.path, package, seen)) continue;
            const auto& own = dependencies_of(member.path);
            const auto have = own.find(pinned);
            const std::string spelled_have = have == own.end() ? std::string{} : spelled(have->second);
            if (spelled_have != wanted)
                problems.push_back({"pins", member.path, std::format("reaches {}: declare `{} = {}` as the root does{}", package, pinned, wanted,
                                                                     have == own.end() ? std::string{} : std::format(" (it has {})", spelled_have))});
        }
    }
    return problems;
}

// Dependency closures that stay small (D-55; plan §5.3 ⑤), by package identity: a package's [dependencies],
// its target dependencies and the feature-deps of the features it is built with (its defaults and what each
// edge asks for), followed through path dependencies.
std::set<std::string> closure_of(const Workspace& workspace, const std::string& member, const std::set<std::string>& asked_first, bool defaults_first) {
    std::set<std::string> names;
    std::set<std::tuple<std::string, std::set<std::string>, bool>> seen;
    std::vector<std::tuple<std::string, std::set<std::string>, bool>> pending{{member, asked_first, defaults_first}};
    while (!pending.empty()) {
        auto [path, asked, defaults] = std::move(pending.back());
        pending.pop_back();
        if (!seen.insert({path, asked, defaults}).second) continue;
        const Member* found = workspace.find(path);
        std::optional<toml::table> read;
        const toml::table* data = found && found->data ? &*found->data : nullptr;
        if (!data) {  // a path dependency outside the members: read it here
            const auto text = mcpplibs::os::fs::read(workspace.root / mcpplibs::os::fs::from_utf8(path) / "mcpp.toml");
            if (!text) continue;
            try {
                read = toml::parse(*text);
            } catch (const toml::parse_error&) {
                continue;
            }
            data = &*read;
        }
        names.insert(package_name(*data));
        std::vector<const toml::table*> tables{table_at(data, "dependencies")};
        if (const auto* targets = table_at(data, "target"))
            for (const auto& [_, target] : *targets) tables.push_back(table_at(target.as_table(), "dependencies"));
        for (const auto feature : features_on(*data, asked, defaults)) tables.push_back(table_at(table_at(data, "feature-deps"), feature));
        for (const auto* table : tables) {
            if (!table) continue;
            for (const auto& [key, node] : flatten(*table)) {
                const auto at = spec_of(node) ? dependency_at(workspace, path, key, *spec_of(node)) : std::nullopt;
                if (!at) continue;
                const std::string& dependency = *at;
                if (dependency.empty() || !fs::is_regular_file(workspace.root / mcpplibs::os::fs::from_utf8(dependency) / "mcpp.toml")) continue;
                const auto* spec = spec_of(node);
                const auto features = strings_at(spec, "features");
                const bool own_defaults = !spec || !spec->get("default-features") || spec->get("default-features")->value_or(true);
                pending.emplace_back(dependency, std::set<std::string>(features.begin(), features.end()), own_defaults);
            }
        }
    }
    return names;
}

std::vector<Problem> check_closures(const Workspace& workspace, std::span<const Closure> closures) {
    std::vector<Problem> problems;
    std::map<std::string, std::string> by_name;
    for (const auto& member : workspace.members)
        if (member.data) by_name[package_name(*member.data)] = member.path;
    if (std::ranges::none_of(closures, [&](const Closure& rule) { return by_name.contains(rule.package); })) return problems;  // a tree without them
    // Where each reached package is, for its repository: the members, and the packages beside the tree.
    std::map<std::string, std::string> where = by_name;
    for (const auto& external : workspace.externals)
        if (external.data) where.try_emplace(package_name(*external.data), external.path);
    for (const auto& rule : closures) {
        const auto found = by_name.find(rule.package);
        if (found == by_name.end()) {
            problems.push_back({"closure", rule.package, "a package the closure rules name is not a member; update its repository's identity (`lint.closures`)"});
            continue;
        }
        auto reached = closure_of(workspace, found->second, {}, true);
        reached.erase(rule.package);
        // A bare name among `never` is a repository's, and so are the packages it names: `meng` is the engine's, while
        // magent's `meng.agent*` share the system's namespace without being the engine's (D-326). A package found in
        // another repository the tree knows (a member, or a checkout beside it in a repository of its own) is not it.
        const auto repository_of = [&](const std::string& name) -> std::string {
            const auto found = where.find(name);
            if (found == where.end()) return {};
            const Place place = workspace.place(found->second);
            return place.repository ? place.repository->name : std::string{};
        };
        for (const auto& name : reached) {
            const bool extra = !rule.only.empty() ? !std::ranges::contains(rule.only, name)
                                                  : std::ranges::any_of(rule.never, [&](std::string_view prefix) {
                                                        const bool under = name == prefix || (name.starts_with(prefix) && name.substr(prefix.size()).starts_with('.'));
                                                        if (!under || prefix.contains('.')) return under;
                                                        const std::string landed = repository_of(name);
                                                        return landed.empty() || landed == prefix;
                                                    });
            if (extra)
                problems.push_back({"closure", found->second, std::format("reaches {}, which its closure must not (the lint's closures)", name)});
        }
    }
    return problems;
}

std::vector<Closure> repository_closures(const Workspace& workspace) {
    // Each repository's own (its identity's `lint.closures`, design 2026-12-17 §5.1): `only`, nothing else may be
    // reached; `never`, none of these (a name, or a name and the packages below it).
    std::vector<Closure> out;
    for (const RepositoryData* data : workspace.checked()) std::ranges::copy(data->closures, std::back_inserter(out));
    return out;
}

}  // namespace mlibs::devtools::lint
