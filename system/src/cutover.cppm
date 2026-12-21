// meng.system.cutover — the cut-over (design 2026-12-17 §7, SP9): each repository of the split, lowest first, exported
// by address (its lower repositories at the commits the train holds), committed on its `design` branch over the seed
// (a later run adds a commit, D-298; `restart` begins the branch again from main), pushed, and its pull request #1
// opened; each commit written into the train (`train.xdef.json`, D-296) before the repository above it is exported.
// What a repository receives says nothing of this tree: the tree is internal, its commits and its name stay here.
export module meng.system.cutover;

import std;

export namespace meng::system::cutover {

inline constexpr std::string_view train_file = "train.xdef.json";

// One repository on the train: its address, the branch its work is on, and the commit the system is at.
struct Car {
    std::string name;
    std::string address;
    std::string branch = "design";
    std::string commit;  // on `branch`
    std::string from;    // mui's commit it was exported from
};

struct Train {
    std::vector<Car> cars;  // the table's order, lowest first
};

[[nodiscard]] std::expected<Train, std::string> read(const std::filesystem::path& root);
[[nodiscard]] std::string written(const Train& train);  // as train.xdef.json holds it

struct Asked {
    std::vector<std::string> only;  // these repositories (none: every one), still lowest first
    std::filesystem::path work;     // the clones and the exports (default: target/cutover)
    std::string message;            // the round's commit, after `<repository>: ` (default: the design checkpoint)
    std::string ci;                 // its last paragraph `CI: <lanes>` (D-254): `test` runs each repository's tests
    bool push = false;              // `design` pushed to each repository
    bool pull_request = false;      // and its pull request opened when it has none, else its title and text current
    bool restart = false;           // each design branch begun again from main (pushed with a lease)
    bool merge = false;             // each repository's pull request merged into main with a merge commit, lowest first
};

// How git and gh act on a repository whose table entry names an account (one outside the organisation, the plan
// 2026-12-21's EG5): git's credential helper gh's, and GH_TOKEN that account's token. An empty account: nothing set,
// the environment's credentials act.
struct Acting {
    std::vector<std::string> git;                                // git's options before its command
    std::vector<std::pair<std::string, std::string>> variables;  // set for git and gh
};
[[nodiscard]] Acting acting(std::string_view account, std::string_view token);

// A round of only some repositories takes every one above the lowest it names: a repository above takes its lower
// ones at the train's commits, so one left out would keep a lower repository's older commit beside the newer one (two
// copies of a module in its build). Of `order` (lowest first), those above the lowest of `only` that it leaves out.
[[nodiscard]] std::vector<std::string> left_above(std::span<const std::string> order, std::span<const std::string> only);

// Each repository asked, in order: exported, committed, and (asked) pushed and proposed; the train written after each.
// What each did is said on the standard output; the first failure ends it.
[[nodiscard]] int run(const std::filesystem::path& root, const Asked& asked);

}  // namespace meng::system::cutover
