// What the lint's rules share (internal to mlibs.devtools.lint): the tree's
// files and the workspace's manifests, read once, and each group's check.
module mlibs.devtools.lint:tree;

import std;
import tomlplusplus;
import mlibs.devtools.repos;
import :problem;

namespace mlibs::devtools::lint {

std::optional<std::string> read_text(const std::filesystem::path& path);
std::filesystem::path path_of(std::string_view utf8);  // a "/" path from the root, as the file system's
std::string utf8_of(const std::filesystem::path& path);  // the other way, "/" separated

// A member: its path from the root, its manifest's text, and the manifest read (absent when it is not TOML).
// Its manifest as the rules read it: an entry that inherits (`x.workspace = true`) carries the root's source, its
// path made the member's, under the member's own fields.
struct Member {
    std::string path;
    std::string text;
    std::optional<toml::table> data;
    std::string error;                 // why it is not TOML, with its line
    std::vector<std::string> missing;  // its entries that inherit a key the root's table does not hold
    std::vector<std::string> inherited;  // its entries the root's table answers
};

// A closure that stays small: `only` the packages listed, or `never` these (a name, or a name and those below it).
struct Closure {
    std::string package;
    std::vector<std::string> only, never;
};

// What a repository's identity tells the lint of its own paths (`lint` in `<name>.project.xdef.ts`, design 2026-12-17
// §5.1: the rules' data are each repository's). Every path is the repository's own, from its root; the lint reads it
// in the system's tree, where the table places this tree's paths in the repositories, and in the repository itself, alike.
struct RepositoryData {
    std::string name;
    std::string root;      // its directory in this tree when one holds all of it ("" the tree's root, "../mlibs" beside it)
    std::string identity;  // its identity's file in this tree ("" when it has none)
    std::string summary;   // its identity's one sentence (the README's opening says it word for word)
    std::vector<std::pair<std::string, std::string>> layers;        // a path prefix → its layer (D-82): the longest that holds a member
    std::vector<std::pair<std::string, std::string>> exact_layers;  // a member that is a layer of its own (gongfu's core)
    std::vector<std::string> deterministic;                         // members whose results are identical bits
    std::vector<Closure> closures;                                  // its packages' closures that stay small
    std::vector<std::string> agent_surface;                         // where its packages each say their agent surface (D-174)
    std::vector<std::pair<std::string, std::string>> owed;          // a member still owing its agent surface → what brings it
    struct Script {
        std::string pattern, kind, why, until;  // a glob of its paths; `until`: a pending one's checkpoint
    };
    std::vector<Script> scripts;  // the scripts it keeps, each with its kind and reason (D-206)
};

// A path's repository and its path there (no repository: a path of no repository the tree knows, as the
// specification's, kept as it is).
struct Place {
    const RepositoryData* repository = nullptr;
    std::string path;
};

struct Workspace {
    std::filesystem::path root;
    std::vector<Member> members;    // in the root manifest's order; listed ones without a manifest have no text
    std::vector<Member> externals;  // the packages members reach by path outside the root ("../mlibs/…"): read for their facts
    std::optional<toml::table> root_data;
    std::string root_error;
    // The system's table (system.repos.xdef.ts), in the system's tree: it places every path in a repository.
    std::optional<repos::Table> table;
    // The repositories: the table's in the system's tree; else each identity of the tree (the root's, and a project's below it
    // where the tree is no repository's) and each one beside it that an external's checkout holds.
    std::vector<RepositoryData> repositories;
    std::string own;                // the repository at the tree's root, when it is one of its own ("" in the system's tree)
    std::vector<Problem> problems;  // what an identity's `lint` says that does not read
    // A package taken by git → its path in the checkout beside the tree ("../mlibs/…"; empty: not there), found once.
    mutable std::map<std::pair<std::string, std::string>, std::string> by_git;
    // The run's clock, when its parts are timed (`lint --times`): a part of a group of rules done.
    std::function<void(std::string_view)> lap;

    static Workspace read(const std::filesystem::path& root);
    [[nodiscard]] bool system() const { return table.has_value(); }
    [[nodiscard]] const Member* find(std::string_view path) const;  // a member's or an external's
    // Where a path of the tree (from the root, "../…" beside it) is: its repository and its path there.
    [[nodiscard]] Place place(std::string_view path) const;
    // The other way: where a repository's path is in this tree, when it is.
    [[nodiscard]] std::optional<std::string> here(std::string_view repository, std::string_view path) const;
    [[nodiscard]] const RepositoryData* repository(std::string_view name) const;
    // The repositories whose own rules this tree keeps: every one in the system's tree, those of the tree in a repository of its own.
    [[nodiscard]] std::vector<const RepositoryData*> checked() const;
};

// A dependency table's entries with their names joined again (`compat.sdl3`): a table that is not
// a dependency's own (no path, git, version or workspace key) holds names below it.
std::vector<std::pair<std::string, const toml::node*>> flatten(const toml::table& table, std::string prefix = {});

// The package a path dependency names, from the root: "../…" when it lies beside the tree (another repository's
// checkout), "." the root.
std::string resolved(std::string_view member, std::string_view relative);

// The package a dependency's own table names, from the root: a `path` from the member's directory, or a package of
// a lower repository taken by git, where its checkout beside the tree holds it ("../mlibs/…", `lower`); nothing for
// a version from the index, or a checkout that is not there.
std::optional<std::string> dependency_at(const Workspace& workspace, std::string_view member, std::string_view name, const toml::table& spec);

// A member's dependency on another package: a `path` or git (dependency_at), or `workspace = true` resolved through
// the root's [workspace.dependencies] (D-311). The package it names, its key, and the table it is in.
struct Edge {
    std::string dependency;  // the package's path from the root ("../…" beside it)
    std::string name;        // its key (`mlibs.math`)
    std::string_view what;   // "", " for its tests" or " to build"
};
// Every edge of a member's tables: dependencies, dev-, build-, each feature's, each target block's.
std::vector<Edge> edges_of(const Workspace& workspace, const Member& member);

// A path against a glob: `*` within one segment, `**` any run of segments (none too).
bool glob_match(std::string_view pattern, std::string_view path);

// A directory no rule reads: outputs, caches and tools' state; one named build only where it is no package (mcpp/build
// and mlibs.build are).
bool skipped_directory(const std::filesystem::path& directory);

// Every file under the root (skipping build and tool directories), as "/" paths, in order.
std::vector<std::string> every_file(const std::filesystem::path& root);

// A path's layer (D-82): its repository's table, the longest prefix of its path there; a repository that states none
// (and a path of none) takes the mlibs group directories' (modules/base, modules/gfx …).
std::optional<std::string> layer_of(const Workspace& workspace, std::string_view path);

// The members whose results are part of A-level conformance (identical bits), as paths of this tree.
std::vector<std::string> deterministic_members(const Workspace& workspace);

// The closures the repositories checked here keep small (each repository's own, from its identity).
std::vector<Closure> repository_closures(const Workspace& workspace);

// Whether a member is one of the packages that say their agent surface: under its repository's `agentSurface`.
bool says_agent_surface(const Workspace& workspace, std::string_view member);
// Whether a file of the tree (from its root) is a member's own: under its directory. A repository's root package
// (".", D-327: the core) owns the top level's files, src/ and tests/, not the directories of the repository's others.
bool owns(std::string_view member, std::string_view file);
// A member's own file's path within it.
std::string_view within_member(std::string_view member, std::string_view file);

// The identities a member reaches through path dependencies, built with the features asked (and its defaults when
// `defaults`), each edge with the features it asks for.
std::set<std::string> closure_of(const Workspace& workspace, const std::string& member, const std::set<std::string>& asked, bool defaults);
// The features on: those asked, the defaults when `defaults`, and what each implies.
std::vector<std::string> features_on(const toml::table& data, const std::set<std::string>& asked, bool defaults);

// The groups' checks.
std::vector<Problem> check_manifests(const Workspace& workspace);  // toml, members, manifest, layering, modules, determinism's flags
std::vector<Problem> check_projects(const Workspace& workspace);   // project-dag
std::vector<Problem> check_repos(const Workspace& workspace);      // repo-dag
std::vector<Problem> check_layout(const Workspace& workspace);     // layout
std::vector<Problem> check_licences(const Workspace& workspace);   // licenses
std::vector<Problem> check_wraps(const Workspace& workspace);      // thirdparty (manifests: compat.*, two wraps of one library)
std::vector<Problem> check_platforms(const Workspace& workspace);  // platforms
std::vector<Problem> check_pins(const Workspace& workspace);       // pins
std::vector<Problem> check_closures(const Workspace& workspace, std::span<const Closure> closures);  // closure
std::vector<Problem> check_modules(const Workspace& workspace);    // imports, module-closure
// documents, media, ops, skills, agent-surface, typescript, matter, shader-inputs, status, maturity, platform-table
std::vector<Problem> check_data(const Workspace& workspace, std::span<const std::pair<std::string, std::string>> owed);
std::vector<Problem> check_docs(const Workspace& workspace);  // docs-code (lint_docs.cpp)
std::vector<Problem> check_shape(const Workspace& workspace);  // readme, root-shape, links (lint_shape.cpp)
// `repeated` (lint_repeated.cpp, D-431): where a run is as it should be, and who owns what one does.
struct Repeats {
    std::vector<std::pair<std::string, std::string>> except;  // two path prefixes between which a run stays (the table's)
    std::function<std::string(std::string_view)> owner;       // the owners' row a run's text answers to (empty: none)
};
std::vector<Problem> check_repeated(const std::filesystem::path& root, const Repeats& repeats);
// The packages still owing their agent surface, each with what brings it, as paths of this tree.
std::vector<std::pair<std::string, std::string>> repository_owed(const Workspace& workspace);

}  // namespace mlibs::devtools::lint
