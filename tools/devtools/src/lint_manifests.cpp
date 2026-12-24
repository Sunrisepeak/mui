// The rules over the workspace's manifests (the second group moved from tools/lint/lint.py): toml,
// members, manifest, layering, modules, determinism's flags, project-dag, member-dag and layout.
module mlibs.devtools.lint;

import std;
import mcpplibs.os;
import tomlplusplus;
import mlibs.json;
import mlibs.xdef;
import mlibs.xdef.tool;
import mlibs.devtools.deps;
import mlibs.devtools.repos;
import :tree;

namespace mlibs::devtools::lint {

namespace fs = std::filesystem;
namespace deps = mlibs::devtools::deps;

namespace {

constexpr std::array skip_dirs{"target", ".git", ".mcpp", ".xlings", ".claude", ".cache", "build", "node_modules", "fixtures", ".venv", "__pycache__"};

// Layers (D-80, D-82; convergence plan §9.2). A name says who owns a package, a directory which group it is in,
// and the layer comes from its repository's table (its identity's `lint.layers`, design 2026-12-17 §5.1): the
// longest prefix of its path there that holds a member gives its layer, so one project may span layers (hanim.core
// is base, hanim is gfx). A layer may depend on the layers listed for it (path dependencies in [dependencies] and
// target dependencies).
//
// The independent components (mlibs, hanim, mrender, meng's kernels below the UI) know nothing of omui (D-55);
// omui never depends on the game layer (meng/game, D-161); gongfu's core depends on the standard library alone,
// so that it can leave the repository unchanged, and the rest of gongfu on no UI.
//
// A repository whose identity states no table, and a path of none (the specification beside, the system's own),
// take this one: the mlibs group directories, the build code and the consumers.
constexpr std::pair<std::string_view, std::string_view> default_layers[]{
    {"modules/base/utils", "utils"},  // the bottom: small tools, the standard library alone
    {"modules/base", "base"},
    {"modules/gfx", "gfx"},
    {"modules/content", "content"},
    {"modules/media", "media"},
    {"modules/ui", "ui"},
    {"spec", "spec"},
    {"tools", "tools"},
    {"mcpp", "mcpp"},
    {"tests", "app"},
    {"examples", "app"},
    {".", "app"},
};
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
            // utils: mlibs.error, the error contract every layer answers in; base: mlibs.ts, the tool kernel's TypeScript (D-209);
            // gfx: the define modules of the kinds an engine below owns (hanim's "hanim/define"), which omui's tools compose
            {"lang", {"utils", "base", "gfx", "spec", "ui", "components", "lang"}},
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
// Edges the split still has to cut (design 2026-12-17 §8.2), each with the task that cuts it: lint `repo-dag` and
// `project-dag` let them stand, and repo-dag says when one is gone, to be struck off.
constexpr std::array<Pending, 0> pending_repo_cuts{};  // SP8's three are cut

struct ProjectPart {
    std::string path;  // "modules/projects/meng/modules/kernel/matter"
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
constexpr std::string_view repos_table = repos::table_file;

const ProjectPart* project_of(const Projects& projects, std::string_view member);

// `under` below `place` ("." the root, "../mlibs" beside it).
std::string joined(std::string_view place, std::string_view under) {
    if (place.empty() || place == ".") return std::string(under.empty() ? "." : under);
    return under.empty() || under == "." ? std::string(place) : std::format("{}/{}", place, under);
}

Projects read_projects(const Workspace& workspace) {
    const fs::path& root = workspace.root;
    Projects projects;
    std::error_code error;
    std::vector<std::string> identities;
    for (auto& file : every_file(root))
        if (file.ends_with(".project.xdef.ts")) identities.push_back(std::move(file));
    // The repositories beside the tree that its packages reach: each says who it is at its checkout's root.
    for (const auto& repository : workspace.repositories)
        if (repository.root.starts_with("../") && !repository.identity.empty()) identities.push_back(repository.identity);
    // Every directory under modules/projects/ is a project and says who it is.
    for (const auto& child : fs::directory_iterator(root / mcpplibs::os::fs::from_utf8(projects_root), error)) {
        if (!child.is_directory(error)) continue;
        const std::string leaf = mcpplibs::os::fs::generic_utf8(child.path().filename());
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
        const auto evaluated = mlibs::xdef::snapshot(root / mcpplibs::os::fs::from_utf8(file), *registry);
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
        // A part's path is its repository's (the identity lands at the repository's root): found here through the table
        // or the repository's checkout; an identity that is no repository's root (a project below a tree that is none)
        // names its parts from its own directory.
        const Place where = workspace.place(file);
        const bool root_of_repository = where.repository && where.repository->identity == file;
        const auto in_tree = [&](std::string_view under) {
            if (root_of_repository)
                if (auto here = workspace.here(where.repository->name, under)) return *here;
            return joined(place, under);
        };
        for (const auto& part : project["parts"].items()) {
            const std::string under = part["path"].text().value_or(".");
            const auto own_tier = tier_of(part["tier"], *tier);
            if (!own_tier) projects.problems.push_back({"project-dag", file, std::format("a part ({}) names no tier of {} (D-231)", under, list_of(tiers))});
            ProjectPart one{.path = in_tree(under),
                            .name = part["name"].text().value_or(leaf),
                            .project = leaf,
                            .tier = own_tier.value_or(*tier),
                            .exact = part["exact"].boolean().value_or(false),
                            .may = names(part["dependsOn"])};
            for (const auto& [other, member] : part["through"].members()) one.through[other] = in_tree(member.text().value_or(""));
            projects.parts.push_back(std::move(one));
        }
    }
    // The foundation, as the specification, where no identity says it: a tree that is no repository of its own.
    if (!mlibs_said && workspace.own.empty()) projects.parts.push_back({.path = "modules", .name = "mlibs", .project = "mlibs"});
    projects.parts.push_back({.path = "spec", .name = "spec", .project = "spec"});
    projects.parts.push_back({.path = "../spec", .name = "spec", .project = "spec"});  // a repository's checkout beside it
    // A repository's paths outside its identity's directory — mlibs' tools/devtools, omui's build plugins (mcpp/build:
    // a package below omui that builds with them would need omui to build), a consumer probe — are its project's, at
    // its tier, as system.repos.xdef.ts lands them. The system's own (its records and tool) are no project's.
    if (workspace.table)
        for (const auto& repository : workspace.table->repositories) {
            const auto home = std::ranges::find_if(projects.parts, [&](const ProjectPart& part) { return part.name == repository.name && part.project == repository.name; });
            if (home == projects.parts.end()) continue;
            const ProjectPart base = *home;
            for (const auto& [from, to] : repository.paths) {
                const ProjectPart* covering = project_of(projects, from);
                if (covering && covering->project == base.project) continue;
                ProjectPart part = base;
                part.path = from;
                projects.parts.push_back(std::move(part));
            }
        }
    // Every project an identity names is one of them — where the tree holds them all (a repository of its own knows
    // those its packages reach, not every one its identity may name).
    if (workspace.own.empty()) {
        std::set<std::string> known;
        for (const auto& part : projects.parts) known.insert(part.name);
        for (const auto& part : projects.parts)
            for (const auto& other : part.may)
                if (!known.contains(other))
                    projects.problems.push_back({"project-dag", part.path, std::format("{} may depend on {}: no project has that name", part.name, other)});
    }
    return projects;
}

const ProjectPart* project_of(const Projects& projects, std::string_view member) {
    for (const auto& part : projects.parts)
        if (part.exact && member == part.path) return &part;
    // The longest part that holds the member; "." (a repository's identity at the tree's root) holds every path of the tree.
    const auto length = [](const ProjectPart& part) { return part.path == "." ? std::size_t{0} : part.path.size() + 1; };
    const ProjectPart* best = nullptr;
    for (const auto& part : projects.parts) {
        const bool holds = part.path == "." ? !member.starts_with("../")
                                            : member == part.path || (member.starts_with(part.path) && member.substr(part.path.size()).starts_with('/'));
        if (part.exact || !holds) continue;
        if (!best || length(part) > length(*best)) best = &part;
    }
    return best;
}

// Where the path-is-the-name rule (D-80) holds, and the directories whose README lists the packages under them.
constexpr std::array library_roots{"modules", "mgame", "components", "lang", "tools", "showcase", "mcpp"};
constexpr std::array readme_roots{"modules", "mgame", "components", "lang", "tools", "tests", "examples", "showcase", "mcpp"};

// The value of the longest prefix of `path` in a table of (prefix, value) rows ("." the root, the shortest of all).
std::optional<std::string> longest(std::string_view path, const auto& table) {
    std::optional<std::string> value;
    std::size_t best = 0;
    for (const auto& [prefix, named] : table) {
        const std::string_view head = prefix;
        const bool everything = head == "." || head.empty();
        if (!(everything || path == head || (path.starts_with(head) && path.substr(head.size()).starts_with('/')))) continue;
        const std::size_t length = everything ? 0 : head.size() + 1;
        if (!value || length > best) {
            best = length;
            value = std::string(named);
        }
    }
    return value;
}

const Allowed* rule_for(const Workspace& workspace, std::string_view member) {
    const auto layer = layer_of(workspace, member);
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

bool has_skipped_part(const fs::path& root, std::string_view path) {
    fs::path at = root;
    for (auto part : std::views::split(path, '/')) {
        at /= mcpplibs::os::fs::from_utf8(std::string_view(part.begin(), part.end()));
        if (skipped_directory(at)) return true;
    }
    return false;
}

// A path beside the tree's checkout ("../mlibs/modules/base/math"): the checkout that holds it ("../mlibs").
std::string checkout_of(std::string_view path) {
    std::size_t at = 0;
    while (path.substr(at).starts_with("../")) at += 3;
    const auto slash = path.find('/', at);
    return std::string(path.substr(0, slash == std::string_view::npos ? path.size() : slash));
}

// The identities directly in a directory of the tree ("" its root): `<name>.project.xdef.ts`.
std::vector<std::string> identities_in(const fs::path& root, std::string_view directory) {
    std::vector<std::string> out;
    std::error_code error;
    for (const auto& entry : fs::directory_iterator(root / mcpplibs::os::fs::from_utf8(directory), error)) {
        const std::string name = mcpplibs::os::fs::generic_utf8(entry.path().filename());
        if (name.ends_with(".project.xdef.ts") && entry.is_regular_file(error)) out.push_back(directory.empty() ? name : std::format("{}/{}", directory, name));
    }
    std::ranges::sort(out);
    return out;
}

// What an identity's `lint` says of its repository's paths (design 2026-12-17 §5.1).
void read_lint(mlibs::json::Node lint, RepositoryData& data, std::vector<Problem>& problems) {
    if (!lint) return;
    if (!lint.is_object()) {
        problems.push_back({"project-dag", data.identity, "`lint` is an object: what the lint keeps of the repository's paths (layers, closures, scripts …)"});
        return;
    }
    const auto texts = [](mlibs::json::Node list) {
        std::vector<std::string> out;
        for (const auto& item : list.items())
            if (auto text = item.text()) out.push_back(std::move(*text));
        return out;
    };
    for (const auto& [path, layer] : lint["layers"].members()) data.layers.emplace_back(std::string(path), layer.text().value_or(""));
    for (const auto& [path, layer] : lint["exactLayers"].members()) data.exact_layers.emplace_back(std::string(path), layer.text().value_or(""));
    data.deterministic = texts(lint["deterministic"]);
    data.agent_surface = texts(lint["agentSurface"]);
    for (const auto& [path, why] : lint["owed"].members()) data.owed.emplace_back(std::string(path), why.text().value_or(""));
    for (const auto& rule : lint["closures"].items())
        data.closures.push_back({.package = rule["package"].text().value_or(""), .only = texts(rule["only"]), .never = texts(rule["never"])});
    for (const auto& script : lint["scripts"].items())
        data.scripts.push_back({.pattern = script["pattern"].text().value_or(""),
                                .kind = script["kind"].text().value_or(""),
                                .why = script["why"].text().value_or(""),
                                .until = script["until"].text().value_or("")});
}

}  // namespace

bool skipped_directory(const fs::path& directory) {
    const std::string name = mcpplibs::os::fs::generic_utf8(directory.filename());
    std::error_code error;
    return std::ranges::contains(skip_dirs, std::string_view(name)) && (name != "build" || !fs::exists(directory / "mcpp.toml", error));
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
    const auto text = mcpplibs::os::fs::read(root / "mcpp.toml");
    if (!text) return workspace;
    workspace.root_data = parse(*text, workspace.root_error);
    if (!workspace.root_data) return workspace;
    const auto* space = deps::table_at(*workspace.root_data, "workspace");
    const auto* listed = space && space->get("members") ? space->get("members")->as_array() : nullptr;
    if (!listed) return workspace;
    for (const auto& entry : *listed) {
        const auto pattern = entry.value<std::string>();
        if (!pattern) continue;
        std::vector<std::string> paths;
        if (pattern->ends_with("/*")) {  // a directory's children that hold a manifest
            std::error_code error;
            const fs::path parent = root / mcpplibs::os::fs::from_utf8(pattern->substr(0, pattern->size() - 2));
            for (const auto& child : fs::directory_iterator(parent, error))
                if (fs::exists(child.path() / "mcpp.toml")) paths.push_back(mcpplibs::os::fs::generic_utf8(child.path().lexically_relative(root)));
            std::ranges::sort(paths);
        } else {
            paths.push_back(*pattern);
        }
        for (auto& path : paths) {
            Member member{.path = path};
            if (auto manifest = mcpplibs::os::fs::read(root / mcpplibs::os::fs::from_utf8(path) / "mcpp.toml")) {
                member.text = std::move(*manifest);
                member.data = parse(member.text, member.error);
            }
            workspace.members.push_back(std::move(member));
        }
    }
    // A repository whose core is its root package (mpal, magent, hanim: D-327) lists only the others in [workspace];
    // the root package is a member as mcpp builds it, so its rules (closures, layers, surfaces) hold for it too.
    if (deps::table_at(*workspace.root_data, "package")) {
        Member member{.path = ".", .text = *text};
        member.data = parse(member.text, member.error);
        workspace.members.insert(workspace.members.begin(), std::move(member));
    }
    // The root's [workspace.dependencies]: each member read as its build reads it.
    for (auto& member : workspace.members)
        if (member.data) {
            auto found = deps::resolve(*member.data, member.path, *workspace.root_data);
            member.missing = std::move(found.missing);
            member.inherited = std::move(found.answered);
        }
    // The packages the members reach beside the tree (another repository's checkout, "../mlibs/…"), and those they
    // reach in turn: read for what they are (their names, modules, labels, slots), as their own repository checks them.
    {
        std::set<std::string> seen;
        std::vector<std::string> open;
        const auto reach = [&](const Member& member) {
            for (const auto& edge : edges_of(workspace, member))
                if (edge.dependency.starts_with("../")) open.push_back(edge.dependency);
        };
        for (const auto& member : workspace.members) reach(member);
        while (!open.empty()) {
            const std::string path = std::move(open.back());
            open.pop_back();
            if (!seen.insert(path).second) continue;
            auto manifest = mcpplibs::os::fs::read(root / mcpplibs::os::fs::from_utf8(path) / "mcpp.toml");
            if (!manifest) continue;
            Member external{.path = path, .text = std::move(*manifest)};
            external.data = parse(external.text, external.error);
            reach(external);
            workspace.externals.push_back(std::move(external));
        }
        std::ranges::sort(workspace.externals, {}, &Member::path);
    }
    // The repositories and what each one's identity says of its paths (`lint`).
    std::error_code error;
    if (fs::exists(root / mcpplibs::os::fs::from_utf8(repos::table_file), error))
        if (auto table = repos::read(root); table && *table) workspace.table = std::move(**table);
    const auto registry = mlibs::xdef::Registry::read(root);
    const auto add = [&](std::string name, std::string directory, std::string identity) {
        RepositoryData data{.name = std::move(name), .root = std::move(directory), .identity = std::move(identity)};
        if (registry && !data.identity.empty())
            if (const auto made = mlibs::xdef::snapshot(root / mcpplibs::os::fs::from_utf8(data.identity), *registry))
                if (const auto document = mlibs::json::Document::parse(*made, data.identity)) {
                    read_lint(document->root()["project"]["lint"], data, workspace.problems);
                    data.summary = document->root()["project"]["summary"].text().value_or("");
                }
        workspace.repositories.push_back(std::move(data));
    };
    const auto leaf_of = [](std::string_view file) {
        const std::string_view name = file.substr(file.rfind('/') == std::string_view::npos ? 0 : file.rfind('/') + 1);
        return std::string(name.substr(0, name.size() - std::string_view(".project.xdef.ts").size()));
    };
    if (workspace.table) {
        // The system's tree: the table's repositories, each identity where its root's file comes from.
        for (const auto& repository : workspace.table->repositories) {
            const auto identity = workspace.table->origin(repository.name, repository.name + ".project.xdef.ts");
            add(repository.name, workspace.table->origin(repository.name, "").value_or(""),
                identity && fs::exists(root / mcpplibs::os::fs::from_utf8(*identity), error) ? *identity : std::string());
        }
    } else {
        // A repository of its own: the identity at its root. A tree that is none (a planted one): each project's below it.
        auto here = identities_in(root, "");
        if (!here.empty()) workspace.own = leaf_of(here.front());
        if (here.empty())
            for (auto& file : every_file(root))
                if (file.ends_with(".project.xdef.ts")) here.push_back(std::move(file));
        for (const auto& file : here) add(leaf_of(file), file.contains('/') ? file.substr(0, file.rfind('/')) : std::string(), file);
        // The checkouts beside it that its packages reach, each with its identity (the specification's has none).
        std::set<std::string> checkouts;
        for (const auto& external : workspace.externals) checkouts.insert(checkout_of(external.path));
        for (const auto& checkout : checkouts) {
            const auto found = identities_in(root, checkout);
            add(found.empty() ? checkout.substr(checkout.rfind('/') + 1) : leaf_of(found.front()), checkout, found.empty() ? std::string() : found.front());
        }
    }
    return workspace;
}

const Member* Workspace::find(std::string_view path) const {
    if (const auto found = std::ranges::find(members, path, &Member::path); found != members.end()) return &*found;
    const auto found = std::ranges::find(externals, path, &Member::path);
    return found == externals.end() ? nullptr : &*found;
}

const RepositoryData* Workspace::repository(std::string_view name) const {
    const auto found = std::ranges::find(repositories, name, &RepositoryData::name);
    return found == repositories.end() ? nullptr : &*found;
}

Place Workspace::place(std::string_view path) const {
    if (path == ".") path = "";
    if (table) {
        if (table->external_of(path)) return {nullptr, std::string(path)};
        if (const auto landed = table->place(path)) return {repository(table->repositories[landed->repository].name), landed->path};
        // A package's directory whose files are taken one by one (gongfu's core): where its manifest lands.
        if (const auto landed = table->place(std::format("{}/mcpp.toml", path)); landed && landed->path.ends_with("mcpp.toml")) {
            const std::string_view at = std::string_view(landed->path).substr(0, landed->path.size() - std::string_view("mcpp.toml").size());
            return {repository(table->repositories[landed->repository].name), std::string(at.empty() ? at : at.substr(0, at.size() - 1))};
        }
        return {nullptr, std::string(path)};
    }
    // The deepest repository whose directory holds it ("" the tree's root holds what does not climb out of it).
    const RepositoryData* best = nullptr;
    for (const auto& data : repositories) {
        if (data.root.empty() ? path.starts_with("../") : !repos::within(path, data.root)) continue;
        if (!best || data.root.size() > best->root.size()) best = &data;
    }
    if (!best) return {nullptr, std::string(path)};
    if (best->root.empty()) return {best, std::string(path)};
    return {best, path.size() > best->root.size() ? std::string(path.substr(best->root.size() + 1)) : std::string()};
}

std::optional<std::string> Workspace::here(std::string_view name, std::string_view path) const {
    if (path == ".") path = "";
    if (table) {
        auto found = table->origin(name, path);
        if (found && found->empty()) found = ".";
        return found;
    }
    const RepositoryData* data = repository(name);
    if (!data) return std::nullopt;
    if (data->root.empty()) return std::string(path.empty() ? std::string_view(".") : path);
    return path.empty() ? data->root : std::format("{}/{}", data->root, path);
}

std::vector<const RepositoryData*> Workspace::checked() const {
    std::vector<const RepositoryData*> out;
    for (const auto& data : repositories)
        if (table || !data.root.starts_with("../")) out.push_back(&data);
    return out;
}

std::optional<std::string> layer_of(const Workspace& workspace, std::string_view path) {
    const Place at = workspace.place(path);
    if (at.repository && (!at.repository->layers.empty() || !at.repository->exact_layers.empty())) {
        for (const auto& [exact, layer] : at.repository->exact_layers)
            if (at.path == exact || (exact == "." && at.path.empty())) return layer;
        if (auto layer = longest(at.path, at.repository->layers)) return layer;
    }
    // The default table, on the path in this tree with what climbs out of it taken off (the specification beside it is spec).
    std::string_view rest = path;
    while (rest.starts_with("../")) rest.remove_prefix(3);
    return longest(rest, default_layers);
}

std::vector<std::string> deterministic_members(const Workspace& workspace) {
    std::vector<std::string> out;
    for (const RepositoryData* data : workspace.checked())
        for (const auto& path : data->deterministic)
            if (auto here = workspace.here(data->name, path)) out.push_back(std::move(*here));
    return out;
}

bool owns(std::string_view member, std::string_view file) {
    if (member == ".") return !file.contains('/') || file.starts_with("src/") || file.starts_with("tests/");
    return file.size() > member.size() && file.starts_with(member) && file[member.size()] == '/';
}

std::string_view within_member(std::string_view member, std::string_view file) { return member == "." ? file : file.substr(member.size() + 1); }

bool says_agent_surface(const Workspace& workspace, std::string_view member) {
    const Place at = workspace.place(member);
    return at.repository && std::ranges::any_of(at.repository->agent_surface, [&](const std::string& prefix) {
               // `src` is the root package, the one package that lies there (D-468); `.` is every package of the repository.
               return prefix == "." || (prefix == "src" && at.path.empty()) || repos::within(at.path, prefix);
           });
}

std::string resolved(std::string_view member, std::string_view relative) {
    const fs::path joined = (mcpplibs::os::fs::from_utf8(member == "." ? "" : member) / mcpplibs::os::fs::from_utf8(relative)).lexically_normal();
    std::string text = mcpplibs::os::fs::generic_utf8(joined);
    while (text.ends_with('/')) text.pop_back();
    if (text.empty() || text == ".") return ".";
    return text;
}

std::optional<std::string> dependency_at(const Workspace& workspace, std::string_view member, std::string_view name, const toml::table& spec) {
    if (const auto* path = spec.get("path")) {
        const auto text = path->value<std::string>();
        return text ? std::optional(resolved(member, *text)) : std::nullopt;
    }
    const auto address = spec.get("git") ? spec.get("git")->value<std::string>() : std::nullopt;
    if (!address) return std::nullopt;
    auto [at, fresh] = workspace.by_git.try_emplace({*address, std::string(name)});
    if (fresh)
        if (const auto found = mlibs::xdef::beside(workspace.root, *address, name)) {
            fs::path from = fs::absolute(workspace.root).lexically_normal();
            if (!from.has_filename()) from = from.parent_path();
            at->second = resolved(".", mcpplibs::os::fs::generic_utf8(found->lexically_relative(from)));
        }
    return at->second.empty() ? std::nullopt : std::optional(at->second);
}

std::vector<Edge> edges_of(const Workspace& workspace, const Member& member) {
    std::vector<Edge> out;
    if (!member.data) return out;
    // The root's table (D-311): an entry a member inherits by `workspace = true`, by its key. A package beside the
    // tree inherits from its own repository's root, which names no path of this tree.
    std::map<std::string, const toml::table*> inherited;
    if (workspace.root_data && !member.path.starts_with("../"))
        if (const auto* space = deps::table_at(*workspace.root_data, "workspace"))
            if (const auto* table = deps::table_at(*space, "dependencies"))
                for (const auto& [name, node] : deps::entries(*table))
                    if (const auto* spec = node->as_table()) inherited.emplace(name, spec);
    std::vector<std::pair<const toml::table*, std::string_view>>
        tables{{deps::table_at(*member.data, "dependencies"), ""},
               {deps::table_at(*member.data, "dev-dependencies"), " for its tests"},
               {deps::table_at(*member.data, "build-dependencies"), " to build"}};
    if (const auto* features = deps::table_at(*member.data, "feature-deps"))
        for (const auto& [_, one] : *features) tables.emplace_back(one.as_table(), "");
    if (const auto* targets = deps::table_at(*member.data, "target"))
        for (const auto& [_, target] : *targets)
            if (const auto* one = target.as_table()) {
                tables.emplace_back(deps::table_at(*one, "dependencies"), "");
                tables.emplace_back(deps::table_at(*one, "dev-dependencies"), " for its tests");
                tables.emplace_back(deps::table_at(*one, "build-dependencies"), " to build");
            }
    const auto path_in = [](const toml::table& spec) { return spec.get("path") ? spec.get("path")->value<std::string>() : std::nullopt; };
    for (const auto& [table, what] : tables) {
        if (!table) continue;
        for (const auto& [name, node] : deps::entries(*table)) {
            const auto* spec = node->as_table();
            if (!spec) continue;
            if (spec->get("path") || spec->get("git")) {
                if (auto at = dependency_at(workspace, member.path, name, *spec)) out.push_back({std::move(*at), name, what});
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
    const auto deterministic = deterministic_members(workspace);

    // Every manifest under the tree is a listed member (the templates' are not packages).
    std::vector<std::string> manifests;
    for (const auto& file : every_file(workspace.root)) {
        if (!file.ends_with("/mcpp.toml"))
            continue;
        const std::string directory = file.substr(0, file.rfind('/'));
        if (listed.contains(directory) ||
            directory.starts_with("modules/projects/omui/modules/sdk/templates/") ||
            has_skipped_part(workspace.root, directory))
            continue;
        manifests.push_back(directory);
    }
    std::ranges::sort(manifests);
    for (const auto& directory : manifests) add("members", directory + "/mcpp.toml", "a package that is not a workspace member");

    for (const auto& member : workspace.members) {
        if (member.text.empty() && !fs::exists(workspace.root / mcpplibs::os::fs::from_utf8(member.path) / "mcpp.toml")) {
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
        // A member that inherits (`x.workspace = true`) a key the root's [workspace.dependencies] does not name.
        for (const auto& name : member.missing)
            add("manifest", member.path, std::format("{} inherits from the root's [workspace.dependencies], which does not name it: add its source there", name));
        const Allowed* allowed = rule_for(workspace, member.path);
        if (!allowed) {
            add("layering", member.path, std::format("a member in no known layer ({}): give its path one in its repository's identity (`lint.layers`)",
                                                     layer_of(workspace, member.path).value_or("none")));
            continue;
        }
        std::vector<const toml::table*> tables{deps::table_at(*member.data, "dependencies")};
        if (const auto* targets = deps::table_at(*member.data, "target"))
            for (const auto& [_, target] : *targets)
                if (const auto* one = target.as_table())
                    tables.push_back(deps::table_at(*one, "dependencies"));
        const bool any = std::ranges::contains(allowed->may, std::string_view("*"));
        for (const auto* table : tables) {
            if (!table || any) continue;
            for (const auto& [name, node] : deps::entries(*table)) {
                const auto* spec = node->as_table();
                const auto at = spec ? dependency_at(workspace, member.path, name, *spec) : std::nullopt;
                if (!at || at->empty()) continue;
                const std::string& dependency = *at;
                const auto layer = layer_of(workspace, dependency);
                if (layer && std::ranges::contains(allowed->may, std::string_view(*layer))) continue;
                const auto own = layer_of(workspace, member.path);
                add(own && std::ranges::contains(independent, std::string_view(*own)) ? "modules" : "layering", member.path,
                    std::format("depends on {} ({}); allowed layers: {}", dependency, name, allowed->may.empty() ? std::string("std only") : list_of(allowed->may)));
            }
        }
        if (std::ranges::contains(deterministic, member.path)) {
            std::string flags;
            if (const auto* build = deps::table_at(*member.data, "build"))
                if (const auto* list = build->get("cxxflags") ? build->get("cxxflags")->as_array() : nullptr)
                    for (const auto& flag : *list) flags += flag.value_or(std::string{}) + " ";
            if (!flags.contains("-ffp-contract=off")) add("determinism", member.path + "/mcpp.toml", "missing -ffp-contract=off in [build] cxxflags");
        }
    }
    // The root's table names only what a member inherits, or what it overrides for the whole graph (`override = true`).
    std::set<std::string> inherited;
    for (const auto& member : workspace.members) inherited.insert(member.inherited.begin(), member.inherited.end());
    if (const auto* space =
            workspace.root_data ? deps::table_at(*workspace.root_data, "workspace") : nullptr)
        if (const auto* table = deps::table_at(*space, "dependencies"))
            for (const auto& [name, node] : deps::entries(*table))
                if (const auto* spec = node->as_table(); !inherited.contains(name) && !(spec && spec->get("override") && spec->get("override")->value_or(false)))
                    add("manifest", "mcpp.toml", std::format("[workspace.dependencies] names {}, which no member inherits: take it out", name));
    return problems;
}

std::vector<Problem> check_projects(const Workspace& workspace) {
    const Projects projects = read_projects(workspace);
    std::vector<Problem> problems = projects.problems;
    std::ranges::copy(workspace.problems, std::back_inserter(problems));
    for (const auto& member : workspace.members) {
        const ProjectPart* own = project_of(projects, member.path);
        if (!own || !member.data) continue;
        for (const auto& [dependency, name, what] : edges_of(workspace, member)) {
            if (dependency.empty()) continue;
            if (std::ranges::any_of(pending_repo_cuts, [&](const Pending& edge) { return edge.from == member.path && edge.to == dependency; })) continue;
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
            else if (other->tier > own->tier)
                problems.push_back({"project-dag", member.path,
                                    std::format("depends on {} ({}){}: {} is of the {} tier, {} of the {}; dependencies point down only (D-231)", dependency,
                                                name, what, own->name, tiers[own->tier], other->name, tiers[other->tier])});
        }
    }
    return problems;
}

// member-dag: a package that reaches itself through its dependencies, its tests' and its build's among them. No order
// builds such packages together, so the build tool plans each member of a selection alone and builds it apart: forty
// packages' tests took twenty minutes to plan where eleven seconds do (2026-12-23). Each circle is said once, by its
// shortest way round.
std::vector<Problem> check_members(const Workspace& workspace) {
    std::map<std::string, std::vector<Edge>> reaches;
    for (const auto& member : workspace.members) reaches.emplace(member.path, edges_of(workspace, member));
    std::vector<Problem> problems;
    std::set<std::string> said;
    for (const auto& [start, _] : reaches) {
        if (said.contains(start)) continue;
        std::map<std::string, std::pair<std::string, const Edge*>> through;  // a package reached: from which, by which edge
        std::deque<std::string> open{start};
        while (!open.empty() && !through.contains(start)) {
            const std::string at = std::move(open.front());
            open.pop_front();
            for (const auto& edge : reaches.at(at))
                if (reaches.contains(edge.dependency) && through.try_emplace(edge.dependency, at, &edge).second) open.push_back(edge.dependency);
        }
        if (!through.contains(start)) continue;
        std::string way;
        std::string at = start;
        do {
            const auto& [before, edge] = through.at(at);
            way = std::format(" → {}{}", at, edge->what) + way;
            said.insert(at);
            at = before;
        } while (at != start);
        problems.push_back({"member-dag", start,
                            std::format("reaches itself: {}{}. A test that needs a package above its own stands with that package", start, way)});
    }
    return problems;
}

// repo-dag (the split, design 2026-12-17 §4.1, §8: SP1). The repositories' table (`system.repos.xdef.ts`, where the
// tree has one) puts each file in one repository: the longest prefix among the repositories' paths decides,
// `shared` files go to all, `external` paths are another organisation's repository. A repository's identity is the
// `<name>.project.xdef.ts` that lands at its root: its layer and the projects it depends on (a part's name stands
// for its project's repository). A member's dependency into another repository names one its own repository's
// identity declares, tests included; the declared repositories sit at its layer or below and form no cycle.
namespace {

// Files no repository takes: what a build writes beside the sources, and a worktree's `.git` file.
constexpr std::array unplaced_files{std::string_view("mcpp.lock"), std::string_view(".git"), std::string_view("xlings.toml"), std::string_view("xlings.lock")};

// What the lint knows of a repository beyond the table: its identity's layer and the repositories it declares.
struct Declared {
    std::optional<std::int64_t> layer;
    std::set<std::string> repositories;  // external ones by their path here
};

}  // namespace

std::vector<Problem> check_repos(const Workspace& workspace) {
    std::vector<Problem> problems;
    const fs::path& root = workspace.root;
    std::error_code error;
    if (!fs::exists(root / mcpplibs::os::fs::from_utf8(repos_table), error)) return problems;
    const auto add = [&](std::string where, std::string message) { problems.push_back({"repo-dag", std::move(where), std::move(message)}); };
    const auto registry = mlibs::xdef::Registry::read(root);
    if (!registry) {
        add("mcpp.toml", registry.error());
        return problems;
    }
    const auto evaluate = [&](std::string_view file) -> std::optional<mlibs::json::Document> {
        auto made = mlibs::xdef::snapshot(root / mcpplibs::os::fs::from_utf8(file), *registry);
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
    const auto read = repos::read(root);
    if (!read) {
        add(std::string(repos_table), read.error());
        return problems;
    }
    if (!*read) return problems;  // gone since it was looked for: a tree without one
    const repos::Table& table = **read;
    for (const auto& problem : table.problems) add(std::string(repos_table), problem);
    const auto& repositories = table.repositories;
    std::vector<Declared> declared(repositories.size());
    const auto place = [&](std::string_view path) -> std::pair<std::size_t, std::string> {
        const auto landed = table.place(path);
        return landed ? std::pair{landed->repository, landed->path} : std::pair{std::string::npos, std::string()};
    };
    const auto external_of = [&](std::string_view path) { return table.external_of(path); };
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
        if (std::ranges::contains(table.shared, file) || external_of(file) || program_state(file) || std::ranges::contains(unplaced_files, std::string_view(file))) continue;
        const auto [at, landing] = place(file);
        if (at == std::string::npos) {
            add(file, std::format("lands in no repository: give it one in {} (design §4.5)", repos_table));
            continue;
        }
        if (landing == repositories[at].name + ".project.xdef.ts") identity_of[repositories[at].name] = file;
    }
    // Each repository but the system's own (the one the table lands in) says who it is at its root.
    const std::size_t system = place(std::string(repos_table)).first;
    std::map<std::string, std::size_t> repository_of_project;  // a project's or a part's name → its repository
    std::vector<std::set<std::string>> named(repositories.size());
    for (std::size_t at = 0; at < repositories.size(); ++at) {
        const auto& repository = repositories[at];
        if (at == system) continue;
        const auto found = identity_of.find(repository.name);
        if (found == identity_of.end()) {
            add(std::string(repos_table), std::format("{} has no identity: the file that lands at its root as {}.project.xdef.ts (D-310)", repository.name, repository.name));
            continue;
        }
        const auto identity = evaluate(found->second);
        if (!identity) continue;
        const auto project = identity->root()["project"];
        if (project["name"].text() != repository.name) add(found->second, std::format("lands at {}'s root and names the project {}", repository.name, project["name"].text().value_or("nothing")));
        declared[at].layer = project["layer"].integer();
        if (!declared[at].layer || *declared[at].layer < 0 || *declared[at].layer > 5) add(found->second, "states no `layer` from 0 to 5 (design §3.1)");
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
            if (table.external.contains(name)) {
                declared[at].repositories.insert(name);
                continue;
            }
            const auto found = repository_of_project.find(name);
            if (found != repository_of_project.end() && found->second != at) declared[at].repositories.insert(repositories[found->second].name);
        }
    // The declared repositories: at the layer or below, no cycle.
    const auto index_of = [&](std::string_view name) {
        const auto found = std::ranges::find(repositories, name, &repos::Repository::name);
        return found == repositories.end() ? std::string::npos : static_cast<std::size_t>(found - repositories.begin());
    };
    for (std::size_t own = 0; own < repositories.size(); ++own)
        for (const auto& other : declared[own].repositories) {
            const auto& repository = repositories[own];
            const auto at = index_of(other);
            if (at == std::string::npos || !declared[own].layer || !declared[at].layer) continue;
            if (*declared[at].layer > *declared[own].layer)
                add(identity_of[repository.name], std::format("{} (layer {}) depends on {} (layer {}): repositories depend on their layer or below", repository.name,
                                                              *declared[own].layer, other, *declared[at].layer));
        }
    std::vector<int> state(repositories.size(), 0);  // 0 unseen, 1 on the path, 2 done
    std::vector<std::string> path;
    const auto visit = [&](this const auto& self, std::size_t at) -> void {
        state[at] = 1;
        path.push_back(repositories[at].name);
        for (const auto& other : declared[at].repositories) {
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
        if (own == std::string::npos || own == system) continue;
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
            if (declared[own].repositories.contains(target)) continue;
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
    // split: a path a source builds from its own place (`__FILE__`) and the names written after it is one place here
    // and in its repository exported alone, unless the table moves them apart (a package to modules/, its tools/ at the
    // root). A climb out of the repository is the source rule's; a place the test makes itself is not checked.
    const auto up = [](std::string_view path, std::size_t times) -> std::optional<std::string> {
        std::string out(path);
        for (std::size_t step = 0; step < times; ++step) {
            if (out.empty()) return std::nullopt;
            const auto slash = out.rfind('/');
            out = slash == std::string::npos ? std::string() : out.substr(0, slash);
        }
        return out;
    };
    for (const auto& file : every_file(root)) {
        if (!file.ends_with(".cpp") && !file.ends_with(".cppm")) continue;
        const auto [at, landing] = place(file);
        if (at == std::string::npos || at == system) continue;
        const auto text = mcpplibs::os::fs::read(root / mcpplibs::os::fs::from_utf8(file));
        if (!text || !text->contains("parent_path()")) continue;
        std::size_t number = 0;
        for (const auto part : std::views::split(std::string_view(*text), '\n')) {
            ++number;
            const std::string_view line(part.begin(), part.end());
            if (!line.contains("parent_path()") || !line.contains("__FILE__") || line.contains("REPO-OK:")) continue;
            std::size_t climbs = 0, last = std::string_view::npos;
            for (std::size_t found = line.find(".parent_path()"); found != std::string_view::npos; found = line.find(".parent_path()", found + 1)) ++climbs, last = found;
            if (climbs == 0) continue;
            --climbs;  // the first takes the file to its directory
            // The names after it: `/ "a" / "b/c"`.
            std::string tail;
            for (std::size_t cursor = last + std::string_view(".parent_path()").size();;) {
                while (cursor < line.size() && line[cursor] == ' ') ++cursor;
                if (cursor >= line.size() || line[cursor] != '/') break;
                ++cursor;
                while (cursor < line.size() && line[cursor] == ' ') ++cursor;
                if (cursor >= line.size() || line[cursor] != '"') break;
                const auto close = line.find('"', cursor + 1);
                if (close == std::string_view::npos) break;
                tail += std::format("/{}", line.substr(cursor + 1, close - cursor - 1));
                cursor = close + 1;
            }
            if (tail.empty()) continue;
            const auto here = up(file, climbs + 1);
            const auto there = up(landing, climbs + 1);
            if (!here || !there) continue;
            const std::string named_here = here->empty() ? tail.substr(1) : *here + tail;
            const std::string named_there = there->empty() ? tail.substr(1) : *there + tail;
            std::error_code missing;
            if (!fs::exists(root / mcpplibs::os::fs::from_utf8(named_here), missing)) continue;
            const auto [lands, exported] = place(named_here);
            if (lands == at && exported == named_there) continue;
            problems.push_back({"split", std::format("{}:{}", file, number),
                                std::format("builds `{}` from this file's place: exported alone ({}), that is `{}`, while what it names lands at `{}`{}; "
                                            "find it where both layouts have it, or read what a package installs",
                                            named_here, repositories[at].name, named_there, exported,
                                            lands == at || lands == std::string::npos ? std::string() : std::format(" of {}", repositories[lands].name))});
        }
    }
    return problems;
}

std::vector<Problem> check_layout(const Workspace& workspace) {
    std::vector<Problem> problems;
    std::map<std::string, std::string> names, families;  // each member's package, and the name the packages inside it take
    for (const auto& member : workspace.members)
        if (member.data) {
            names[member.path] = families[member.path] = deps::package_name(*member.data);
            // A package published under another namespace keeps its module's name for its family (sunrisepeak.hanim's
            // module is hanim: hanim.core lies inside it): its primary-module.
            const toml::table* package = deps::table_at(*member.data, "package");
            const toml::table* metadata = package ? deps::table_at(*package, "metadata") : nullptr;
            const toml::table* openmui = metadata ? deps::table_at(*metadata, "openmui") : nullptr;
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
        // A project's root package is named by its identity, its directory by the project (its repository's name):
        // magent's root package is meng.agent (design 2026-12-20).
        const bool project_root = fs::exists(workspace.root / mcpplibs::os::fs::from_utf8(member.path) / mcpplibs::os::fs::from_utf8(directory + ".project.xdef.ts"));
        // A program for users is named by the program people type (D-327): apps/hanim holds the package whose program
        // is hanim (sunrisepeak.hanim.studio).
        const std::string_view above = slash == std::string::npos ? std::string_view{} : std::string_view(member.path).substr(0, slash);
        const bool app = (above == "apps" || above.ends_with("/apps")) && [&] {
            const toml::table* targets = deps::table_at(*member.data, "targets");
            if (!targets)
                return false;
            for (const auto& [name, node] : *targets)
                if (const toml::table* target = node.as_table(); target && name.str() == directory && target->get("kind") &&
                                                                  target->get("kind")->value_or(std::string{}) == "bin")
                    return true;
            return false;
        }();
        if (leaf != last && !project_root && !app)
            problems.push_back({"layout", member.path, std::format("the directory is `{}` but the package is {}: a library's path is its name (D-80)", directory, full)});
        const std::string parent = slash == std::string::npos ? std::string(".") : member.path.substr(0, slash);
        // Compared by family: a package published under its maintainer's namespace (sunrisepeak.hanim.core) is in
        // its module's family (hanim.core, inside hanim; D-292).
        if (const auto found = families.find(parent); found != families.end() && !families[member.path].starts_with(found->second + "."))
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
        const auto text = mcpplibs::os::fs::read(workspace.root / mcpplibs::os::fs::from_utf8(directory) / "README.md");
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

}  // namespace mlibs::devtools::lint
