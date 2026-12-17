// The rules over the workspace's manifests (the second group moved from tools/lint/lint.py): toml,
// members, manifest, layering, modules, determinism's flags, project-dag and layout.
module omui.devtools.lint;

import std;
import tomlplusplus;
import mlibs.json;
import mlibs.xdef;
import mlibs.xdef.tool;
import omui.devtools.deps;
import :tree;

namespace omui::devtools::lint {

namespace fs = std::filesystem;
namespace deps = omui::devtools::deps;

namespace {

constexpr std::array skip_dirs{"target", ".git", ".mcpp", ".xlings", ".claude", ".cache", "build", "node_modules", "fixtures", ".venv", "__pycache__"};

// Layers (D-80, D-82; convergence plan §9.2). A name says who owns a package, a directory which group it
// is in, and the layer comes from this table: the longest path prefix that holds a member gives its layer,
// so one project may span layers (hanim.core is base, hanim is gfx). A layer may depend on the layers
// listed for it (path dependencies in [dependencies] and target dependencies).
//
// The independent components (mlibs, hanim, mrender, meng's kernels below the UI) know nothing of omui
// (D-55); omui never depends on the game layer (meng/game, D-161); gongfu's core depends on the standard
// library alone, so that it can leave the repository unchanged, and the rest of gongfu on no UI.
constexpr std::pair<std::string_view, std::string_view> path_layers[]{
    // mlibs: the layer groups
    {"modules/base/utils", "utils"},  // the bottom: small tools, the standard library alone
    {"modules/base", "base"},
    {"modules/gfx", "gfx"},
    {"modules/content", "content"},
    {"modules/media", "media"},
    {"modules/base/mpal", "base"},  // the OS's services above mcpplibs.os: no UI, used by omui's hosts
    // the projects (plan §9.2)
    {"modules/projects/hanim/core", "base"},
    {"modules/projects/hanim/timeline", "base"},  // tracks of clips, their file and edits: hanim.core and mlibs alone
    {"modules/projects/hanim", "gfx"},
    {"modules/projects/mrender", "gfx"},
    {"modules/projects/mrender/text", "content"},  // text as the renderer draws it: above mlibs.text
    {"modules/base/dynamics", "base"},  // the solver core (hanim and the engine use it, D-133, D-231)
    {"modules/projects/meng/kernel/dynamics", "base"},  // the engine's families on it (cellular and matter use them)
    {"modules/projects/meng/kernel/cellular", "base"},  // its CPU part
    {"modules/projects/meng/kernel/cellular/rhi", "gfx"},
    {"modules/projects/meng/kernel/cellular/present", "gfx"},  // cells to an mrender image
    {"modules/projects/meng/kernel/audio", "media"},
    {"modules/projects/meng/kernel/video", "media"},
    {"modules/projects/meng/kernel/matter", "base"},     // materials, their states and laws (D-165)
    {"modules/projects/meng/kernel/particles", "base"},  // things that fly in 3D, a carrier of matter (D-166)
    {"modules/projects/meng/kernel/field", "base"},      // the air and its wind, a carrier of matter (M6.5 T5.2)
    {"modules/projects/meng/kernel/matter/lab", "gfx"},  // the material lab: the lattice's presenter and the renderer's frame
    {"modules/projects/meng/game", "game"},              // above the interface: world, input, net, ui (the bridge), runtime
    {"modules/projects/gongfu", "gongfu"},
    {"modules/projects/omui", "ui"},
    {"modules/projects/omui/host", "host"},
    {"modules/projects/omui/components", "components"},
    {"modules/projects/omui/lang", "lang"},
    {"modules/projects/omui/sdk", "sdk"},
    {"modules/projects/omui/tools", "tools"},  // omui's toolkit: the command line, MCP, the generator (plan §4.5)
    {"modules/projects/xtools", "tools"},      // the toolchain whole: every project's toolkit composed (plan §4.5, D-208)
    {"modules/projects/oweb", "site"},         // the site framework on omui, beside the game layer (0.1.0 plan §4.4, D-275)
    {"modules/ui", "ui"},
    {"components", "components"},
    {"lang", "lang"},
    {"mgame", "game"},
    {"spec", "spec"},
    // build code, tools and the consumers
    {"tools", "tools"},
    {"mcpp", "mcpp"},
    {"modules/projects/omui/entry", "app"},  // omui's programs: the composition roots
    {"tests", "app"},
    {"examples", "app"},
    {"showcase", "app"},
    {"site", "app"},
    {".", "app"},
};
// A directory that is its own layer, not the prefix of one: gongfu's core.
constexpr std::pair<std::string_view, std::string_view> exact_layers[]{{"modules/projects/gongfu", "gongfu.core"}};
constexpr std::array independent{"utils", "base", "gfx", "content", "media"};

struct Allowed {
    std::string_view layer;
    std::vector<std::string_view> may;  // "*": any
};

const std::vector<Allowed>& layer_rules() {
    static const std::vector<Allowed> table = [] {
        const std::vector<std::string_view> below_ui{"utils", "base", "gfx", "content", "media", "spec"};
        const auto with = [&](std::vector<std::string_view> more) {
            auto all = below_ui;
            all.insert(all.end(), more.begin(), more.end());
            return all;
        };
        return std::vector<Allowed>{
            {"utils", {}},
            {"base", {"utils", "base"}},
            {"gfx", {"utils", "base", "gfx"}},
            {"content", {"utils", "base", "gfx", "content"}},
            {"media", {"utils", "base", "gfx", "content", "media"}},
            {"gongfu.core", {}},
            {"gongfu", {"utils", "base", "gfx", "gongfu.core", "gongfu"}},
            {"spec", {}},
            {"ui", with({"ui"})},
            {"host", with({"ui", "host"})},
            {"components", with({"ui", "components"})},
            // utils: mlibs.error, the error contract every layer answers in; base: mlibs.ts, the tool kernel's TypeScript (D-209)
            {"lang", {"utils", "base", "spec", "ui", "components", "lang"}},
            {"sdk", with({"ui", "host", "components", "sdk"})},
            {"game", with({"ui", "host", "components", "game", "gongfu.core", "gongfu"})},
            {"site", with({"ui", "host", "components", "lang", "sdk", "site"})},  // on omui; nothing of the game layer, which has nothing of it
            {"tools", {"*"}},
            {"mcpp", {"tools", "mcpp", "base"}},  // build code only: the plugins, their shared base, the foundation's (mlibs.build) and the generator they run
            {"app", {"*"}},
        };
    }();
    return table;
}

// Projects (D-161, D-208): the units that are each a repository of their own (the split, design 2026-12-17), and
// the projects each may depend on. Test dependencies count: a project whose tests need a project above it could
// not be built alone. Every project says who it is in its identity (`<name>.project.xdef.ts`, evaluated: no
// snapshot is committed, D-310): the projects it may depend on (a project's name covers its parts), and the
// parts of it that sit lower (meng's kernels, gongfu's core); every directory under modules/projects/ has one.
// The longest path prefix that holds a member names its project; mlibs is `modules` when no identity says so,
// the specification is `spec`; what no project holds (tools, examples, tests, entries) is free.
std::string list_of(const auto& names);

// The tiers (D-231): dependencies point down only, tests included. Products and works sit on all three.
constexpr std::array<std::string_view, 4> tiers{"foundation", "framework", "engine", "product"};
// The edges up a tier that are still to be cut, each with its task: the lint passes them and refuses every
// other; an edge here that no manifest has any more is a cut done, to be struck off. None now (A5, A6 done).
struct Pending {
    std::string_view from, to, task;
};
constexpr std::array<Pending, 0> pending_cuts{};

struct ProjectPart {
    std::string path;  // "modules/projects/meng/kernel/matter"
    std::string name;  // "meng.sim"
    std::string project;  // the identity it is of ("meng"): naming the project names its parts
    std::size_t tier = 0;  // its index in `tiers`
    bool exact = false;  // that member alone
    std::set<std::string> may;
    std::map<std::string, std::string> through;  // a project reached only through one member (the bridge, D-162)
};
struct Projects {
    std::vector<ProjectPart> parts;
    std::vector<Problem> problems;  // an identity missing or not one
};

constexpr std::string_view projects_root = "modules/projects";
constexpr std::string_view repos_table = "mui.repos.xdef.ts";

Projects read_projects(const fs::path& root) {
    Projects projects;
    std::error_code error;
    std::vector<std::string> identities;
    for (auto& file : every_file(root))
        if (file.ends_with(".project.xdef.ts")) identities.push_back(std::move(file));
    // Every directory under modules/projects/ is a project and says who it is.
    for (const auto& child : fs::directory_iterator(root / path_of(projects_root), error)) {
        if (!child.is_directory(error)) continue;
        const std::string leaf = utf8_of(child.path().filename());
        const std::string place = std::format("{}/{}", projects_root, leaf);
        if (!std::ranges::contains(identities, std::format("{}/{}.project.xdef.ts", place, leaf)))
            projects.problems.push_back({"project-dag", place, std::format("says not who it is: {}.project.xdef.ts (defineProject), D-208", leaf)});
    }
    const auto names = [](mlibs::json::Node list) {
        std::set<std::string> out;
        for (const auto& item : list.items())
            if (auto name = item.text()) out.insert(std::move(*name));
        return out;
    };
    const auto registry = identities.empty() ? std::expected<mlibs::xdef::Registry, std::string>{} : mlibs::xdef::Registry::read(root);
    if (!registry) projects.problems.push_back({"project-dag", "mcpp.toml", registry.error()});
    bool mlibs_said = false;
    for (const auto& file : registry ? identities : std::vector<std::string>{}) {
        const std::string leaf = file.substr(file.rfind('/') + 1, file.size() - file.rfind('/') - 1 - std::string_view(".project.xdef.ts").size());
        const std::string place = file.contains('/') ? file.substr(0, file.rfind('/')) : ".";
        const auto evaluated = mlibs::xdef::snapshot(root / path_of(file), *registry);
        if (!evaluated) {
            projects.problems.push_back({"project-dag", file, evaluated.error().text()});
            continue;
        }
        const auto document = mlibs::json::Document::parse(*evaluated, file);
        const auto project = document ? document->root()["project"] : mlibs::json::Node{};
        if (const auto wrong = document ? mlibs::xdef::format_problem(document->root()["$format"].text(), "project", 1) : std::nullopt) {
            projects.problems.push_back({"project-dag", file, *wrong});
            continue;
        }
        if (!document || !project.is_object()) {
            projects.problems.push_back({"project-dag", file, "is not a project's identity (export default defineProject({ … }))"});
            continue;
        }
        if (project["name"].text() != leaf) {
            projects.problems.push_back({"project-dag", file, std::format("names the project {}: an identity's name is its file's ({})",
                                                                           project["name"].text().value_or("nothing"), leaf)});
            continue;
        }
        const auto tier_of = [&](mlibs::json::Node node, std::size_t otherwise) -> std::optional<std::size_t> {
            if (!node) return otherwise;
            const auto found = std::ranges::find(tiers, node.text().value_or(""));
            if (found == tiers.end()) return std::nullopt;
            return static_cast<std::size_t>(found - tiers.begin());
        };
        const auto tier = tier_of(project["tier"], tiers.size());
        if (!tier || *tier == tiers.size()) {
            projects.problems.push_back({"project-dag", file, std::format("names no tier: `tier` is one of {} (D-231)", list_of(tiers))});
            continue;
        }
        mlibs_said = mlibs_said || leaf == "mlibs";
        projects.parts.push_back({.path = place, .name = leaf, .project = leaf, .tier = *tier, .may = names(project["dependsOn"])});
        for (const auto& part : project["parts"].items()) {
            const std::string under = part["path"].text().value_or(".");
            const auto own_tier = tier_of(part["tier"], *tier);
            if (!own_tier) projects.problems.push_back({"project-dag", file, std::format("a part ({}) names no tier of {} (D-231)", under, list_of(tiers))});
            ProjectPart one{.path = under == "." ? place : std::format("{}/{}", place, under),
                            .name = part["name"].text().value_or(leaf),
                            .project = leaf,
                            .tier = own_tier.value_or(*tier),
                            .exact = part["exact"].boolean().value_or(false),
                            .may = names(part["dependsOn"])};
            for (const auto& [other, member] : part["through"].members())
                one.through[other] = std::format("{}/{}", place, member.text().value_or(""));
            projects.parts.push_back(std::move(one));
        }
    }
    if (!mlibs_said) projects.parts.push_back({.path = "modules", .name = "mlibs", .project = "mlibs"});  // the foundation, as the specification
    projects.parts.push_back({.path = "spec", .name = "spec", .project = "spec"});
    // omui's build plugins (mcpp/, D-231): omui's, of its tier, though not under its directory — a package below omui
    // that builds with them would need omui to build.
    if (const auto omui = std::ranges::find(projects.parts, std::string("omui"), &ProjectPart::name); omui != projects.parts.end()) {
        ProjectPart plugins = *omui;
        plugins.path = "mcpp";
        projects.parts.push_back(std::move(plugins));
    }
    // Every project an identity names is one of them.
    std::set<std::string> known;
    for (const auto& part : projects.parts) known.insert(part.name);
    for (const auto& part : projects.parts)
        for (const auto& other : part.may)
            if (!known.contains(other))
                projects.problems.push_back({"project-dag", part.path, std::format("{} may depend on {}: no project has that name", part.name, other)});
    return projects;
}

const ProjectPart* project_of(const Projects& projects, std::string_view member) {
    for (const auto& part : projects.parts)
        if (part.exact && member == part.path) return &part;
    const ProjectPart* best = nullptr;
    for (const auto& part : projects.parts) {
        if (part.exact || !(member == part.path || (member.starts_with(part.path) && member.substr(part.path.size()).starts_with('/')))) continue;
        if (!best || part.path.size() > best->path.size()) best = &part;
    }
    return best;
}

// Where the path-is-the-name rule (D-80) holds, and the directories whose README lists the packages under them.
constexpr std::array library_roots{"modules", "mgame", "components", "lang", "tools", "showcase", "mcpp"};
constexpr std::array readme_roots{"modules", "mgame", "components", "lang", "tools", "tests", "examples", "showcase", "mcpp"};

// The longest prefix of `member` in a table (".": the root, the shortest of all).
template <std::size_t N>
std::optional<std::string_view> longest(std::string_view member, const std::pair<std::string_view, std::string_view> (&table)[N]) {
    std::optional<std::string_view> best, value;
    for (const auto& [prefix, named] : table) {
        if (!(prefix == "." || member == prefix || (member.starts_with(prefix) && member.substr(prefix.size()).starts_with('/')))) continue;
        if (!best || *best == "." || prefix.size() > best->size()) {
            best = prefix;
            value = named;
        }
    }
    return value;
}

std::optional<std::string_view> layer_of(std::string_view member) {
    for (const auto& [path, layer] : exact_layers)
        if (member == path) return layer;
    return longest(member, path_layers);
}

const Allowed* rule_for(std::string_view member) {
    const auto layer = layer_of(member);
    if (!layer) return nullptr;
    const auto& table = layer_rules();
    const auto found = std::ranges::find(table, *layer, &Allowed::layer);
    return found == table.end() ? nullptr : &*found;
}

std::string list_of(const auto& names) {
    std::vector<std::string> sorted(names.begin(), names.end());
    std::ranges::sort(sorted);
    std::string text = "[";
    for (const auto& name : sorted) text += std::format("{}'{}'", text.size() > 1 ? ", " : "", name);
    return text + "]";
}

const toml::table* table_at(const toml::table& data, std::string_view key) {
    const auto* node = data.get(key);
    return node ? node->as_table() : nullptr;
}

std::string package_name(const toml::table& data) {
    const auto* package = table_at(data, "package");
    if (!package) return {};
    const std::string name = package->get("name") ? package->get("name")->value_or(std::string{}) : std::string{};
    const auto* space = package->get("namespace");
    return space && space->value<std::string>() ? *space->value<std::string>() + "." + name : name;
}

bool has_skipped_part(std::string_view path) {
    for (auto part : std::views::split(path, '/'))
        if (std::ranges::contains(skip_dirs, std::string_view(part.begin(), part.end()))) return true;
    return false;
}

}  // namespace

std::optional<std::string> read_text(const fs::path& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) return std::nullopt;
    return std::string(std::istreambuf_iterator<char>(in), {});
}

fs::path path_of(std::string_view utf8) { return fs::path(std::u8string(reinterpret_cast<const char8_t*>(utf8.data()), utf8.size())); }

std::string utf8_of(const fs::path& path) {
    const auto text = path.generic_u8string();
    return std::string(reinterpret_cast<const char*>(text.data()), text.size());
}

Workspace Workspace::read(const fs::path& root) {
    Workspace workspace{.root = root};
    const auto parse = [](const std::string& text, std::string& error) -> std::optional<toml::table> {
        try {
            return toml::parse(text);
        } catch (const toml::parse_error& failure) {
            error = std::format("{}:{}", failure.source().begin.line, std::string(failure.description()));
            return std::nullopt;
        }
    };
    const auto text = read_text(root / "mcpp.toml");
    if (!text) return workspace;
    workspace.root_data = parse(*text, workspace.root_error);
    if (!workspace.root_data) return workspace;
    const auto* space = table_at(*workspace.root_data, "workspace");
    const auto* listed = space && space->get("members") ? space->get("members")->as_array() : nullptr;
    if (!listed) return workspace;
    for (const auto& entry : *listed) {
        const auto pattern = entry.value<std::string>();
        if (!pattern) continue;
        std::vector<std::string> paths;
        if (pattern->ends_with("/*")) {  // a directory's children that hold a manifest
            std::error_code error;
            const fs::path parent = root / path_of(pattern->substr(0, pattern->size() - 2));
            for (const auto& child : fs::directory_iterator(parent, error))
                if (fs::exists(child.path() / "mcpp.toml")) paths.push_back(utf8_of(child.path().lexically_relative(root)));
            std::ranges::sort(paths);
        } else {
            paths.push_back(*pattern);
        }
        for (auto& path : paths) {
            Member member{.path = path};
            if (auto manifest = read_text(root / path_of(path) / "mcpp.toml")) {
                member.text = std::move(*manifest);
                member.data = parse(member.text, member.error);
            }
            workspace.members.push_back(std::move(member));
        }
    }
    // The root's table (D-311): each member read as its build reads it.
    for (auto& member : workspace.members)
        if (member.data) {
            auto found = deps::resolve(*member.data, member.path, *workspace.root_data);
            member.sourced = std::move(found.sourced);
            member.missing = std::move(found.missing);
            member.inherited = std::move(found.answered);
        }
    return workspace;
}

const Member* Workspace::find(std::string_view path) const {
    const auto found = std::ranges::find(members, path, &Member::path);
    return found == members.end() ? nullptr : &*found;
}

std::vector<std::pair<std::string, const toml::node*>> flatten(const toml::table& table, std::string prefix) {
    std::vector<std::pair<std::string, const toml::node*>> out;
    for (const auto& [key, value] : table) {
        const std::string name = prefix + std::string(key.str());
        const auto* inner = value.as_table();
        if (inner && !inner->contains("path") && !inner->contains("git") && !inner->contains("version") && !inner->contains("workspace")) {
            std::ranges::move(flatten(*inner, name + "."), std::back_inserter(out));
            continue;
        }
        out.emplace_back(name, &value);
    }
    return out;
}

std::string resolved(std::string_view member, std::string_view relative) {
    const fs::path joined = (path_of(member == "." ? "" : member) / path_of(relative)).lexically_normal();
    std::string text = utf8_of(joined);
    while (text.ends_with('/')) text.pop_back();
    if (text.empty() || text == ".") return ".";
    if (text.starts_with("..")) return {};
    return text;
}

std::vector<Edge> edges_of(const Workspace& workspace, const Member& member) {
    std::vector<Edge> out;
    if (!member.data) return out;
    // The root's table (D-311): an entry a member inherits by `workspace = true`, by its key.
    std::map<std::string, const toml::table*> inherited;
    if (workspace.root_data)
        if (const auto* space = table_at(*workspace.root_data, "workspace"))
            if (const auto* table = table_at(*space, "dependencies"))
                for (const auto& [name, node] : flatten(*table))
                    if (const auto* spec = node->as_table()) inherited.emplace(name, spec);
    std::vector<std::pair<const toml::table*, std::string_view>> tables{{table_at(*member.data, "dependencies"), ""},
                                                                         {table_at(*member.data, "dev-dependencies"), " for its tests"},
                                                                         {table_at(*member.data, "build-dependencies"), " to build"}};
    if (const auto* features = table_at(*member.data, "feature-deps"))
        for (const auto& [_, one] : *features) tables.emplace_back(one.as_table(), "");
    if (const auto* targets = table_at(*member.data, "target"))
        for (const auto& [_, target] : *targets)
            if (const auto* one = target.as_table()) {
                tables.emplace_back(table_at(*one, "dependencies"), "");
                tables.emplace_back(table_at(*one, "dev-dependencies"), " for its tests");
                tables.emplace_back(table_at(*one, "build-dependencies"), " to build");
            }
    const auto path_in = [](const toml::table& spec) { return spec.get("path") ? spec.get("path")->value<std::string>() : std::nullopt; };
    for (const auto& [table, what] : tables) {
        if (!table) continue;
        for (const auto& [name, node] : flatten(*table)) {
            const auto* spec = node->as_table();
            if (!spec) continue;
            if (const auto path = path_in(*spec)) {
                out.push_back({resolved(member.path, *path), name, what});
            } else if (spec->get("workspace") && spec->get("workspace")->value_or(false)) {
                const auto found = inherited.find(name);
                if (const auto root_path = found == inherited.end() ? std::nullopt : path_in(*found->second)) out.push_back({resolved(".", *root_path), name, what});
            }
        }
    }
    return out;
}

std::vector<Problem> check_manifests(const Workspace& workspace) {
    std::vector<Problem> problems;
    const auto add = [&](std::string_view rule, std::string where, std::string message) {
        problems.push_back({std::string(rule), std::move(where), std::move(message)});
    };
    if (!workspace.root_error.empty()) {
        add("toml", "mcpp.toml", std::format("is not TOML ({}). Where a package and one below it are both dependencies (`a.b` and `a.b.c`), "
                                             "the child's key is quoted: `\"a.b.c\" = …` (AGENTS §5)", workspace.root_error));
        return problems;
    }
    std::set<std::string> listed;
    for (const auto& member : workspace.members) listed.insert(member.path);
    const auto* root_space = workspace.root_data ? table_at(*workspace.root_data, "workspace") : nullptr;
    const bool rooted = root_space && table_at(*root_space, "dependencies");

    // Every manifest under the tree is a listed member (the templates' are not packages).
    std::error_code error;
    std::vector<std::string> manifests;
    for (auto it = fs::recursive_directory_iterator(workspace.root, fs::directory_options::skip_permission_denied, error);
         it != fs::recursive_directory_iterator(); it.increment(error)) {
        if (error) break;
        const std::string name = utf8_of(it->path().filename());
        if (it->is_directory(error)) {
            if (std::ranges::contains(skip_dirs, std::string_view(name))) it.disable_recursion_pending();
            continue;
        }
        if (name != "mcpp.toml") continue;
        const std::string directory = utf8_of(it->path().parent_path().lexically_relative(workspace.root));
        if (directory == "." || listed.contains(directory) || directory.starts_with("modules/projects/omui/sdk/templates/") || has_skipped_part(directory))
            continue;
        manifests.push_back(directory);
    }
    std::ranges::sort(manifests);
    for (const auto& directory : manifests) add("members", directory + "/mcpp.toml", "a package that is not a workspace member");

    for (const auto& member : workspace.members) {
        if (member.text.empty() && !fs::exists(workspace.root / path_of(member.path) / "mcpp.toml")) {
            add("members", member.path, "listed as a member, but has no mcpp.toml");
            continue;
        }
        if (!member.data) {
            add("toml", member.path + "/mcpp.toml:" + member.error.substr(0, member.error.find(':')),
                std::format("is not TOML ({}). Where a package and one below it are both dependencies (`a.b` and `a.b.c`), the child's key is "
                            "quoted: `\"a.b.c\" = …` (AGENTS §5)", member.error.substr(member.error.find(':') + 1)));
            continue;
        }
        // Namespaced dependencies are dotted keys of the one table (`compat.sdl3 = "3.4.18"`), never tables of their own.
        for (auto part : std::views::split(std::string_view(member.text), '\n')) {
            std::string_view line(part.begin(), part.end());
            while (!line.empty() && (line.back() == '\r' || line.back() == ' ' || line.back() == '\t')) line.remove_suffix(1);
            for (const std::string_view table : {"dependencies", "dev-dependencies"}) {
                const std::string opening = std::format("[{}.", table);
                if (!line.starts_with(opening) || !line.ends_with(']')) continue;
                const std::string_view name = line.substr(opening.size(), line.size() - opening.size() - 1);
                if (name.empty() || !std::ranges::all_of(name, [](char c) { return std::isalnum(static_cast<unsigned char>(c)) || c == '_' || c == '-'; }))
                    continue;
                add("manifest", member.path, std::format("[{}.{}]: write `{}.<name> = ...` under [{}]", table, name, name, table));
            }
        }
        // D-311: where the root has a table, a member's dependency takes its source from it (the standard's own
        // manifest aside).
        if (rooted && member.path != "spec") {
            for (const auto& name : member.sourced)
                add("manifest", member.path, std::format("{} writes its own source: the root's [workspace.dependencies] holds it once, the member writes "
                                                         "`{}.workspace = true` and its own fields (D-311; `omui-devtools deps --write`)", name, name));
            for (const auto& name : member.missing)
                add("manifest", member.path, std::format("{} inherits from the root's table, which does not name it: add its source there (D-311)", name));
        }
        const Allowed* allowed = rule_for(member.path);
        if (!allowed) {
            add("layering", member.path, "a member in no known layer; add it to the lint's layer table (tools/devtools/src/lint_manifests.cpp)");
            continue;
        }
        std::vector<const toml::table*> tables{table_at(*member.data, "dependencies")};
        if (const auto* targets = table_at(*member.data, "target"))
            for (const auto& [_, target] : *targets)
                if (const auto* one = target.as_table()) tables.push_back(table_at(*one, "dependencies"));
        const bool any = std::ranges::contains(allowed->may, std::string_view("*"));
        for (const auto* table : tables) {
            if (!table || any) continue;
            for (const auto& [name, node] : flatten(*table)) {
                const auto* spec = node->as_table();
                const auto path = spec && spec->get("path") ? spec->get("path")->value<std::string>() : std::nullopt;
                if (!path) continue;
                const std::string dependency = resolved(member.path, *path);
                if (dependency.empty()) continue;
                const auto layer = layer_of(dependency);
                if (layer && std::ranges::contains(allowed->may, *layer)) continue;
                const auto own = layer_of(member.path);
                add(own && std::ranges::contains(independent, *own) ? "modules" : "layering", member.path,
                    std::format("depends on {} ({}); allowed layers: {}", dependency, name, allowed->may.empty() ? std::string("std only") : list_of(allowed->may)));
            }
        }
        if (std::ranges::contains(deterministic_members(), std::string_view(member.path))) {
            std::string flags;
            if (const auto* build = table_at(*member.data, "build"))
                if (const auto* list = build->get("cxxflags") ? build->get("cxxflags")->as_array() : nullptr)
                    for (const auto& flag : *list) flags += flag.value_or(std::string{}) + " ";
            if (!flags.contains("-ffp-contract=off")) add("determinism", member.path + "/mcpp.toml", "missing -ffp-contract=off in [build] cxxflags");
        }
    }
    // D-311: the root's table names only what a member inherits.
    std::set<std::string> inherited;
    for (const auto& member : workspace.members) inherited.insert(member.inherited.begin(), member.inherited.end());
    if (const auto* space = workspace.root_data ? table_at(*workspace.root_data, "workspace") : nullptr)
        if (const auto* table = table_at(*space, "dependencies"))
            for (const auto& [name, _] : flatten(*table))
                if (!inherited.contains(name))
                    add("manifest", "mcpp.toml", std::format("[workspace.dependencies] names {}, which no member inherits: take it out (D-311)", name));
    return problems;
}

std::vector<Problem> check_projects(const Workspace& workspace) {
    const Projects projects = read_projects(workspace.root);
    std::vector<Problem> problems = projects.problems;
    std::set<std::pair<std::string_view, std::string_view>> pending_seen;
    for (const auto& member : workspace.members) {
        const ProjectPart* own = project_of(projects, member.path);
        if (!own || !member.data) continue;
        for (const auto& [dependency, name, what] : edges_of(workspace, member)) {
            if (dependency.empty()) continue;
            const ProjectPart* other = project_of(projects, dependency);
            if (!other)
                problems.push_back({"project-dag", member.path, std::format("depends on {} ({}){}: a consumer, which no project depends on", dependency, name, what)});
            else if (other->name != own->name && !own->may.contains(other->name) && !(other->project != own->project && own->may.contains(other->project)))
                problems.push_back({"project-dag", member.path,
                                    std::format("depends on {} ({}){}: {} may depend on {}, not on {}", dependency, name, what, own->name,
                                                own->may.empty() ? std::string("no project") : list_of(own->may), other->name)});
            else if (const auto bridge = own->through.find(other->name); bridge != own->through.end() && member.path != bridge->second)
                problems.push_back({"project-dag", member.path,
                                    std::format("depends on {} ({}){}: in {} only {} knows {} (D-162)", dependency, name, what, own->name,
                                                bridge->second, other->name)});
            else if (other->tier > own->tier) {
                const auto cut = std::ranges::find_if(pending_cuts, [&](const Pending& edge) { return edge.from == member.path && edge.to == dependency; });
                if (cut != pending_cuts.end()) pending_seen.insert({cut->from, cut->to});
                else
                    problems.push_back({"project-dag", member.path,
                                        std::format("depends on {} ({}){}: {} is of the {} tier, {} of the {}; dependencies point down only (D-231)", dependency,
                                                    name, what, own->name, tiers[own->tier], other->name, tiers[other->tier])});
            }
        }
    }
    for (const auto& edge : pending_cuts)
        if (!pending_seen.contains({edge.from, edge.to}) && workspace.find(edge.from))
            problems.push_back({"project-dag", std::string(edge.from),
                                std::format("no longer depends on {}: the cut is done ({}); strike it off the pending cuts", edge.to, edge.task)});
    return problems;
}

// repo-dag (the split, design 2026-12-17 §4.1, §8: SP1). The repositories' table (`mui.repos.xdef.ts`, where the
// tree has one) puts each file in one repository: the longest prefix among the repositories' paths decides,
// `shared` files go to all, `external` paths are another organisation's repository. A repository's identity is the
// `<name>.project.xdef.ts` that lands at its root: its layer and the projects it depends on (a part's name stands
// for its project's repository). A member's dependency into another repository names one its own repository's
// identity declares, tests included; the declared repositories sit at its layer or below and form no cycle.
namespace {

// The edges across repositories still to be cut, each with its task (design §8): passed, and named when gone.
constexpr std::array<Pending, 4> pending_repo_cuts{{
    {"modules/projects/xtools", "modules/projects/gongfu/studio", "SP4: the total entry finds gongfu's at run time by its contribution manifest (RL9)"},
    {"modules/projects/omui/entry/player", "modules/projects/omui/designer", "SP8: the designer leaves omui for Meng Studio; the player keeps its slot"},
    {"modules/projects/omui/lang/js", "modules/projects/omui/designer", "SP8: the tests take the slot's conformance stand-in"},
    {"modules/projects/xtools", "modules/projects/omui/designer", "SP8: the workspace's composition goes with the designer"},
}};

// Files a build writes beside the sources, in no repository.
constexpr std::array unplaced_files{std::string_view("mcpp.lock")};

struct Repository {
    std::string name;
    std::vector<std::pair<std::string, std::string>> paths;  // from this tree → in the repository ("" its root)
    std::optional<std::int64_t> layer;
    std::set<std::string> declared;  // the repositories its identity depends on (external ones by their name)
};

bool within(std::string_view path, std::string_view prefix) {
    return prefix.empty() || path == prefix || (path.starts_with(prefix) && path.size() > prefix.size() && path[prefix.size()] == '/');
}

}  // namespace

std::vector<Problem> check_repos(const Workspace& workspace) {
    std::vector<Problem> problems;
    const fs::path& root = workspace.root;
    std::error_code error;
    if (!fs::exists(root / path_of(repos_table), error)) return problems;
    const auto add = [&](std::string where, std::string message) { problems.push_back({"repo-dag", std::move(where), std::move(message)}); };
    const auto registry = mlibs::xdef::Registry::read(root);
    if (!registry) {
        add("mcpp.toml", registry.error());
        return problems;
    }
    const auto evaluate = [&](std::string_view file) -> std::optional<mlibs::json::Document> {
        auto made = mlibs::xdef::snapshot(root / path_of(file), *registry);
        if (!made) {
            add(std::string(file), made.error().text());
            return std::nullopt;
        }
        auto document = mlibs::json::Document::parse(*made, std::string(file));
        if (!document) {
            add(std::string(file), document.error().message);
            return std::nullopt;
        }
        return std::move(*document);
    };
    const auto table = evaluate(repos_table);
    if (!table) return problems;
    const auto repos = table->root()["repos"];
    if (const auto wrong = mlibs::xdef::format_problem(table->root()["$format"].text(), "repos", 1)) {
        add(std::string(repos_table), *wrong);
        return problems;
    }
    std::set<std::string> shared;
    for (const auto& item : repos["shared"].items())
        if (auto file = item.text()) shared.insert(std::move(*file));
    std::map<std::string, std::string> external;  // a path → the repository's name
    for (const auto& [path, _] : repos["external"].members()) external.emplace(path, path);
    std::vector<Repository> repositories;
    std::map<std::string, std::string> claimed;  // a path → the repository that took it first
    for (const auto& one : repos["repos"].items()) {
        Repository repository{.name = one["name"].text().value_or("")};
        for (const auto& [from, to] : one["paths"].members()) {
            if (const auto [at, fresh] = claimed.emplace(from, repository.name); !fresh)
                add(std::string(repos_table), std::format("{} is taken by {} and by {}: a path is one repository's", from, at->second, repository.name));
            repository.paths.emplace_back(from, to.text().value_or(""));
        }
        repositories.push_back(std::move(repository));
    }
    // Where a path lands: the longest prefix; `npos` when none takes it.
    const auto place = [&](std::string_view path) -> std::pair<std::size_t, std::string> {
        std::size_t best = std::string::npos, length = 0;
        std::string landing;
        for (std::size_t at = 0; at < repositories.size(); ++at)
            for (const auto& [from, to] : repositories[at].paths)
                if (within(path, from) && (best == std::string::npos || from.size() > length)) {
                    best = at;
                    length = from.size();
                    // What follows the prefix, without its slash; the root's prefix ("") takes the whole path.
                    const std::string rest(from.empty() ? path : path.substr(std::min(path.size(), from.size() + 1)));
                    landing = to.empty() ? rest : rest.empty() ? to : std::format("{}/{}", to, rest);
                }
        return {best, landing};
    };
    const auto external_of = [&](std::string_view path) -> std::optional<std::string> {
        for (const auto& [prefix, name] : external)
            if (within(path, prefix)) return name;
        return std::nullopt;
    };
    // Every file lands in one repository.
    std::map<std::string, std::string> identity_of;  // a repository → its identity's file
    // A program's state beside the sources (`.mtest/`, `.openmui/`) is no repository's; `.agents` and `.github` are.
    const auto program_state = [](std::string_view file) {
        for (auto part : std::views::split(file.substr(0, file.rfind('/') == std::string_view::npos ? 0 : file.rfind('/')), '/')) {
            const std::string_view segment(part.begin(), part.end());
            if (segment.starts_with('.') && segment != ".agents" && segment != ".github") return true;
        }
        return false;
    };
    for (const auto& file : every_file(root)) {
        if (shared.contains(file) || external_of(file) || program_state(file) || std::ranges::contains(unplaced_files, std::string_view(file))) continue;
        const auto [at, landing] = place(file);
        if (at == std::string::npos) {
            add(file, std::format("lands in no repository: give it one in {} (design §4.5)", repos_table));
            continue;
        }
        if (landing == repositories[at].name + ".project.xdef.ts") identity_of[repositories[at].name] = file;
    }
    // Each repository but this one says who it is at its root.
    std::map<std::string, std::size_t> repository_of_project;  // a project's or a part's name → its repository
    std::vector<std::set<std::string>> named(repositories.size());
    for (std::size_t at = 0; at < repositories.size(); ++at) {
        auto& repository = repositories[at];
        if (repository.name == "mui") continue;
        const auto found = identity_of.find(repository.name);
        if (found == identity_of.end()) {
            add(std::string(repos_table), std::format("{} has no identity: the file that lands at its root as {}.project.xdef.ts (D-310)", repository.name, repository.name));
            continue;
        }
        const auto identity = evaluate(found->second);
        if (!identity) continue;
        const auto project = identity->root()["project"];
        if (project["name"].text() != repository.name) add(found->second, std::format("lands at {}'s root and names the project {}", repository.name, project["name"].text().value_or("nothing")));
        repository.layer = project["layer"].integer();
        if (!repository.layer || *repository.layer < 0 || *repository.layer > 5) add(found->second, "states no `layer` from 0 to 5 (design §3.1)");
        if (!project["repository"].text()) add(found->second, "states no `repository` (its address, design §4.1)");
        repository_of_project[repository.name] = at;
        for (const auto& name : project["dependsOn"].items())
            if (auto text = name.text()) named[at].insert(std::move(*text));
        for (const auto& part : project["parts"].items()) {
            if (auto name = part["name"].text()) repository_of_project[*name] = at;
            for (const auto& name : part["dependsOn"].items())
                if (auto text = name.text()) named[at].insert(std::move(*text));
        }
    }
    // A project of the tree that is no repository's own (one still to merge) names its repository's projects.
    for (const auto& file : every_file(root)) {
        if (!file.ends_with(".project.xdef.ts") || std::ranges::contains(std::views::values(identity_of), file)) continue;
        const auto [at, _] = place(file);
        const std::string leaf = file.substr(file.rfind('/') + 1, file.size() - file.rfind('/') - 1 - std::string_view(".project.xdef.ts").size());
        if (at != std::string::npos) repository_of_project.try_emplace(leaf, at);
    }
    for (std::size_t at = 0; at < repositories.size(); ++at)
        for (const auto& name : named[at]) {
            if (external.contains(name)) {
                repositories[at].declared.insert(name);
                continue;
            }
            const auto found = repository_of_project.find(name);
            if (found != repository_of_project.end() && found->second != at) repositories[at].declared.insert(repositories[found->second].name);
        }
    // The declared repositories: at the layer or below, no cycle.
    const auto index_of = [&](std::string_view name) {
        const auto found = std::ranges::find(repositories, name, &Repository::name);
        return found == repositories.end() ? std::string::npos : static_cast<std::size_t>(found - repositories.begin());
    };
    for (const auto& repository : repositories)
        for (const auto& other : repository.declared) {
            const auto at = index_of(other);
            if (at == std::string::npos || !repository.layer || !repositories[at].layer) continue;
            if (*repositories[at].layer > *repository.layer)
                add(identity_of[repository.name], std::format("{} (layer {}) depends on {} (layer {}): repositories depend on their layer or below", repository.name,
                                                              *repository.layer, other, *repositories[at].layer));
        }
    std::vector<int> state(repositories.size(), 0);  // 0 unseen, 1 on the path, 2 done
    std::vector<std::string> path;
    const auto visit = [&](this const auto& self, std::size_t at) -> void {
        state[at] = 1;
        path.push_back(repositories[at].name);
        for (const auto& other : repositories[at].declared) {
            const auto next = index_of(other);
            if (next == std::string::npos) continue;
            if (state[next] == 1) {
                std::string cycle;
                for (auto it = std::ranges::find(path, other); it != path.end(); ++it) cycle += *it + " → ";
                add(std::string(repos_table), std::format("the repositories depend in a cycle: {}{}", cycle, other));
            } else if (state[next] == 0) {
                self(next);
            }
        }
        path.pop_back();
        state[at] = 2;
    };
    for (std::size_t at = 0; at < repositories.size(); ++at)
        if (state[at] == 0) visit(at);
    // Every member's edge into another repository is declared.
    std::set<std::pair<std::string_view, std::string_view>> pending_seen;
    for (const auto& member : workspace.members) {
        const auto [own, _] = place(member.path + "/mcpp.toml");
        if (own == std::string::npos || repositories[own].name == "mui") continue;
        for (const auto& [dependency, name, what] : edges_of(workspace, member)) {
            if (dependency.empty()) continue;
            std::string target;
            if (const auto outside = external_of(dependency)) {
                target = *outside;
            } else {
                const auto [at, _] = place(dependency + "/mcpp.toml");
                if (at == std::string::npos || at == own) continue;
                target = repositories[at].name;
            }
            if (repositories[own].declared.contains(target)) continue;
            const auto cut = std::ranges::find_if(pending_repo_cuts, [&](const Pending& edge) { return edge.from == member.path && edge.to == dependency; });
            if (cut != pending_repo_cuts.end()) {
                pending_seen.insert({cut->from, cut->to});
                continue;
            }
            add(member.path, std::format("depends on {} ({}){}, of {}: {} declares no dependency on it (its identity's dependsOn)", dependency, name, what, target,
                                         repositories[own].name));
        }
    }
    for (const auto& edge : pending_repo_cuts)
        if (!pending_seen.contains({edge.from, edge.to}) && workspace.find(edge.from))
            add(std::string(edge.from), std::format("no longer depends on {}: the cut is done ({}); strike it off the pending cuts", edge.to, edge.task));
    return problems;
}

std::vector<Problem> check_layout(const Workspace& workspace) {
    std::vector<Problem> problems;
    std::map<std::string, std::string> names, families;  // each member's package, and the name the packages inside it take
    for (const auto& member : workspace.members)
        if (member.data) {
            names[member.path] = families[member.path] = package_name(*member.data);
            // A package published under another namespace keeps its module's name for its family (sunrisepeak.hanim's
            // module is hanim: hanim.core lies inside it): its primary-module.
            const toml::table* package = table_at(*member.data, "package");
            const toml::table* metadata = package ? table_at(*package, "metadata") : nullptr;
            const toml::table* openmui = metadata ? table_at(*metadata, "openmui") : nullptr;
            const std::string module = openmui && openmui->get("primary-module") ? openmui->get("primary-module")->value_or(std::string{}) : std::string{};
            if (!module.empty() && module != "*") families[member.path] = module;
        }
    for (const auto& member : workspace.members) {
        if (!names.contains(member.path)) continue;
        const std::string& full = names[member.path];
        const std::string_view top = std::string_view(member.path).substr(0, member.path.find('/'));
        if (!std::ranges::contains(library_roots, top)) continue;
        const auto slash = member.path.rfind('/');
        const std::string directory = slash == std::string::npos ? member.path : member.path.substr(slash + 1);
        std::string leaf = directory;
        std::ranges::replace(leaf, '-', '_');
        const std::string last = full.substr(full.rfind('.') == std::string::npos ? 0 : full.rfind('.') + 1);
        if (leaf != last)
            problems.push_back({"layout", member.path, std::format("the directory is `{}` but the package is {}: a library's path is its name (D-80)", directory, full)});
        const std::string parent = slash == std::string::npos ? std::string(".") : member.path.substr(0, slash);
        if (const auto found = families.find(parent); found != families.end() && !full.starts_with(found->second + "."))
            problems.push_back({"layout", member.path, std::format("{} lies in {} ({}): a package inside another is named after it ({}.{})", full, parent,
                                                                   found->second, found->second, leaf)});
    }
    // Each directory with members below it lists its children in its README.
    std::map<std::string, std::set<std::string>> children;
    for (const auto& member : workspace.members) {
        std::vector<std::string> parts;
        for (auto part : std::views::split(std::string_view(member.path), '/')) parts.emplace_back(part.begin(), part.end());
        if (parts.empty() || !std::ranges::contains(readme_roots, std::string_view(parts.front()))) continue;
        std::string directory;
        for (std::size_t at = 1; at < parts.size(); ++at) {
            directory += (at > 1 ? "/" : "") + parts[at - 1];
            children[directory].insert(parts[at]);
        }
    }
    for (const auto& [directory, kids] : children) {
        const auto text = read_text(workspace.root / path_of(directory) / "README.md");
        if (!text) {
            problems.push_back({"layout", directory, "a directory with packages under it has a README.md that lists them"});
            continue;
        }
        for (const auto& kid : kids) {
            // a link `](kid)` or `](kid/…)`
            const std::string open = "](" + kid;
            bool linked = false;
            for (auto at = text->find(open); at != std::string::npos && !linked; at = text->find(open, at + 1)) {
                const char next = at + open.size() < text->size() ? (*text)[at + open.size()] : '\0';
                if (next == ')') linked = true;
                else if (next == '/') linked = text->find(')', at + open.size()) != std::string::npos;
            }
            if (!linked) problems.push_back({"layout", directory + "/README.md", std::format("does not list `{}` (a link `]({})`)", kid, kid)});
        }
    }
    return problems;
}

}  // namespace omui::devtools::lint
