// meng-system split — a repository of the split exported from this tree (design 2026-12-17 §7, SP7; RC3.13, D-55):
// its files from `system.repos.xdef.ts`, each where it lands; its members' manifests with every dependency rewritten
// (one in the same repository by its new relative path, one in a lower repository beside it by path or by its address
// and commit) and its `repo` pointed at the repository it lands in; a root manifest of its own (its members, the
// workspace's tools and target tables). Building and
// testing what it writes is the drill: whatever a repository needs and does not declare is missing there.
export module meng.system.split;

import std;

export namespace meng::system::split {

struct Plan {
    std::string repository;
    std::vector<std::pair<std::string, std::string>> members;  // a member here → its directory there ("" the root)
    std::vector<std::pair<std::string, std::string>> files;    // a tracked file here → where it lands there
};

// How an exported repository reaches another: beside it by path (the drill: the repositories exported into one
// directory, each `<dir>/<name>`, the specification `<dir>/spec`), or by its address at a commit (the cut-over).
struct Reach {
    std::map<std::string, std::string> revisions;  // a repository → its commit; empty: beside it, by path
};

// What the repository's tree holds, or why not (no table, no such repository, a member that lands nowhere).
[[nodiscard]] std::expected<Plan, std::string> plan(const std::filesystem::path& root, std::string_view repository);
// The tree written at `out` (made empty first). Every dependency a member writes is rewritten: none still names
// a path of this tree.
[[nodiscard]] std::expected<void, std::string> write(const std::filesystem::path& root, const Plan& plan, const std::filesystem::path& out,
                                                     const Reach& reach = {});
// A repository's address, from its identity (`repository`), or why there is none.
[[nodiscard]] std::expected<std::string, std::string> address(const std::filesystem::path& root, std::string_view repository);
// The repositories an export writes, in the table's order (lowest first).
[[nodiscard]] std::expected<std::vector<std::string>, std::string> exported(const std::filesystem::path& root);
// Every repository of the table, and the specification, exported beside one another under `out` (the drill).
[[nodiscard]] std::expected<std::vector<std::string>, std::string> write_all(const std::filesystem::path& root, const std::filesystem::path& out);

struct Tested {
    std::string repository;
    int status = 0;  // mcpp test's, as a shell reports it
};

// The drill's second half: each repository written by write_all at `out/<name>` (those named in `only`, else every
// one, lowest first) tested as a workspace of its own — `mcpp test --workspace --profile <profile>` within the
// machine's share, its output passed through — less the members a workspace run leaves out wherever they land.
[[nodiscard]] std::expected<std::vector<Tested>, std::string> test(const std::filesystem::path& root, const std::filesystem::path& out,
                                                                   const std::vector<std::string>& only, std::string_view profile);

}  // namespace meng::system::split
