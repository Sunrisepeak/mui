// mlibs.devtools.repos — the repositories of the split (design 2026-12-17 §4.1, §4.5): the table `system.repos.xdef.ts`
// read (evaluated, D-310), and where a path of this tree lands — in which repository, at which path there. The lint's
// repo-dag and the export (split) read it the same way.
export module mlibs.devtools.repos;

import std;

export namespace mlibs::devtools::repos {

inline constexpr std::string_view table_file = "system.repos.xdef.ts";

struct Repository {
    std::string name;
    std::vector<std::pair<std::string, std::string>> paths;  // from this tree → in the repository ("" its root)
    // The GitHub login whose credentials push to it and open, edit and merge its pull requests: a repository outside
    // the organisation (hanim's, its owner's). Empty: the environment's (GH_TOKEN, or the default login).
    std::string account;
};

struct Landing {
    std::size_t repository = 0;  // its index in Table::repositories
    std::string path;            // where it lands there ("" the root)
};

struct Table {
    std::vector<std::string> shared;              // files every repository carries
    std::map<std::string, std::string> external;  // a path of this tree → another organisation's repository's address
    std::vector<Repository> repositories;
    std::vector<std::string> problems;            // a path two repositories take

    // Where a path lands: the longest prefix among the repositories' paths ("" takes every path); nothing when none.
    [[nodiscard]] std::optional<Landing> place(std::string_view path) const;
    // The external repository a path is in (the specification's), by its path here.
    [[nodiscard]] std::optional<std::string> external_of(std::string_view path) const;
    // The other way: the path here a repository's path comes from (its longest mapping holding it; a directory whose
    // files are taken one by one, the one directory they come from), or nothing.
    [[nodiscard]] std::optional<std::string> origin(std::string_view repository, std::string_view path) const;
    [[nodiscard]] const Repository* find(std::string_view name) const;
    // The repositories an export writes: every one but the one the table itself lands in (the system's tree: its records
    // stay here), in the table's order, lowest first.
    [[nodiscard]] std::vector<std::string> exported() const;
};

// The tree's table, or nothing when it has none (a repository of its own), or why it cannot be read.
[[nodiscard]] std::expected<std::optional<Table>, std::string> read(const std::filesystem::path& root);

// A path of a repository, in this tree: through the table where there is one (the system's tree: tests/eval of mstudio is tools/eval
// here), the path itself in the repository of its own, and a repository below in its checkout beside it (../oweb); a
// repository's tool names its paths once, in its own terms.
[[nodiscard]] std::filesystem::path in_tree(const std::filesystem::path& root, std::string_view repository, std::string_view path);

// A repository below this one, checked out beside it.
struct Lower {
    std::string address, revision;  // as the first manifest that takes it names them
    std::string directory;          // beside the tree (mlibs::xdef::beside_directory)
    std::string state;              // cloned, fetched, had it, or there and not a clone (left as it is)
    std::vector<std::string> also;  // another manifest that takes it at another commit (the first one's is checked out)
};

// The repositories the tree's manifests take by git, and those theirs take in turn, each checked out beside the tree
// at its commit (`<repo>-devtools lower`, CI's step before the lint): the lint and the registry read their packages
// there (mlibs::xdef::beside). A directory there that is no clone is left as it is.
[[nodiscard]] std::expected<std::vector<Lower>, std::string> lower(const std::filesystem::path& root);

// Whether `path` is `prefix` or lies under it ("" is every path's prefix).
[[nodiscard]] bool within(std::string_view path, std::string_view prefix);

}  // namespace mlibs::devtools::repos
