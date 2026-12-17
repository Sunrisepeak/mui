// What the lint's rules share (internal to omui.devtools.lint): the tree's
// files and the workspace's manifests, read once, and each group's check.
module omui.devtools.lint:tree;

import std;
import tomlplusplus;
import :problem;

namespace omui::devtools::lint {

std::optional<std::string> read_text(const std::filesystem::path& path);
std::filesystem::path path_of(std::string_view utf8);  // a "/" path from the root, as the file system's
std::string utf8_of(const std::filesystem::path& path);  // the other way, "/" separated

// A member: its path from the root, its manifest's text, and the manifest read (absent when it is not TOML).
// Its manifest as the rules read it: an entry that inherits (`x.workspace = true`, D-311) carries the root's
// source, its path made the member's, under the member's own fields.
struct Member {
    std::string path;
    std::string text;
    std::optional<toml::table> data;
    std::string error;                 // why it is not TOML, with its line
    std::vector<std::string> sourced;  // its entries that write a source of their own (a path, a version)
    std::vector<std::string> missing;  // its entries that inherit a key the root's table does not hold
    std::vector<std::string> inherited;  // its entries the root's table answers
};

struct Workspace {
    std::filesystem::path root;
    std::vector<Member> members;  // in the root manifest's order; listed ones without a manifest have no text
    std::optional<toml::table> root_data;
    std::string root_error;

    static Workspace read(const std::filesystem::path& root);
    [[nodiscard]] const Member* find(std::string_view path) const;
};

// A dependency table's entries with their names joined again (`compat.sdl3`): a table that is not
// a dependency's own (no path, git, version or workspace key) holds names below it.
std::vector<std::pair<std::string, const toml::node*>> flatten(const toml::table& table, std::string prefix = {});

// The member a path dependency names, from the root ("" when it lies outside).
std::string resolved(std::string_view member, std::string_view relative);

// A member's dependency on another member: a `path`, or `workspace = true` resolved through the root's
// [workspace.dependencies] (D-311). The member it names, its key, and the table it is in.
struct Edge {
    std::string dependency;  // the member's path from the root ("" when it lies outside the tree)
    std::string name;        // its key (`mlibs.math`)
    std::string_view what;   // "", " for its tests" or " to build"
};
// Every edge of a member's tables: dependencies, dev-, build-, each feature's, each target block's.
std::vector<Edge> edges_of(const Workspace& workspace, const Member& member);

// Every file under the root (skipping build and tool directories), as "/" paths, in order.
std::vector<std::string> every_file(const std::filesystem::path& root);

// The members whose results are part of A-level conformance (identical bits).
std::span<const std::string_view> deterministic_members() noexcept;

// A closure that stays small: `only` the packages listed, or `never` these (a name, or a name and those below it).
struct Closure {
    std::string package;
    std::vector<std::string> only, never;
};
std::span<const Closure> repository_closures();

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
std::vector<Problem> check_platforms(const Workspace& workspace);  // platforms
std::vector<Problem> check_pins(const Workspace& workspace);       // pins
std::vector<Problem> check_closures(const Workspace& workspace, std::span<const Closure> closures);  // closure
std::vector<Problem> check_modules(const Workspace& workspace);    // imports, module-closure
// documents, media, ops, skills, agent-surface, typescript, matter, shader-inputs, status, maturity, platform-table
std::vector<Problem> check_data(const Workspace& workspace, std::span<const std::pair<std::string, std::string>> owed);
std::vector<Problem> check_docs(const Workspace& workspace);  // docs-code (lint_docs.cpp)
// The packages still owing their agent surface, each with what brings it.
std::span<const std::pair<std::string, std::string>> repository_owed();

}  // namespace omui::devtools::lint
