// mlibs.devtools.repos — the repositories of the split (design 2026-12-17 §4.1, §4.5): the table `mui.repos.xdef.ts`
// read (evaluated, D-310), and where a path of this tree lands — in which repository, at which path there. The lint's
// repo-dag and the export (split) read it the same way.
export module mlibs.devtools.repos;

import std;

export namespace mlibs::devtools::repos {

inline constexpr std::string_view table_file = "mui.repos.xdef.ts";

struct Repository {
    std::string name;
    std::vector<std::pair<std::string, std::string>> paths;  // from this tree → in the repository ("" its root)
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
    // The repositories an export writes: every one but the one the table itself lands in (mui: the system's records
    // stay here), in the table's order, lowest first.
    [[nodiscard]] std::vector<std::string> exported() const;
};

// The tree's table, or nothing when it has none (a repository of its own), or why it cannot be read.
[[nodiscard]] std::expected<std::optional<Table>, std::string> read(const std::filesystem::path& root);

// A path of a repository, in this tree: through the table where there is one (mui: tests/eval of mstudio is tools/eval
// here), the path itself in the repository of its own, and a repository below in its checkout beside it (../oweb); a
// repository's tool names its paths once, in its own terms.
[[nodiscard]] std::filesystem::path in_tree(const std::filesystem::path& root, std::string_view repository, std::string_view path);

// Whether `path` is `prefix` or lies under it ("" is every path's prefix).
[[nodiscard]] bool within(std::string_view path, std::string_view prefix);

}  // namespace mlibs::devtools::repos
