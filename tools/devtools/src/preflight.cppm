// mlibs.devtools.preflight — what this machine has checked of a tree, and whether that is enough to ask CI for a
// matrix (D-406). A matrix finds what this machine cannot (another system, another compiler); what it can find is
// found here first, for minutes instead of hours of runners.
//
// The record (target/preflight.report.xdef.json) is of a tree, git's HEAD^{tree}, not of a commit: a message
// reworded or commits put together leave it standing, a changed file does not. Steps are recorded as they end, so a
// run broken off is taken up where it stopped (`local --steps budgets`).
export module mlibs.devtools.preflight;

import std;

export namespace mlibs::devtools::preflight {

struct Step {
    std::string name;     // "lint", "tests", "stack", "budgets"
    bool        passed = false;
    double      seconds = 0;
    std::string on;       // YYYY-MM-DD
    std::string failure;  // when it did not pass: what failed, a line
};

struct Record {
    std::string       tree;   // git's name of what was checked; empty: nothing recorded
    std::vector<Step> steps;  // in the order they ended, each name once
    [[nodiscard]] const Step* step(std::string_view name) const;
};

[[nodiscard]] std::filesystem::path file(const std::filesystem::path& root);

[[nodiscard]] std::expected<Record, std::string> read(std::string_view text);
[[nodiscard]] std::string                        written(const Record& record);

// `record` with `step` ended on `tree`: a step of the same name replaced, the steps of another tree dropped.
[[nodiscard]] Record with(Record record, std::string_view tree, Step step);

// Of the steps `asked`, each that is not recorded as passed on `tree`, and why: "tests: not run", "lint: failed (…)".
[[nodiscard]] std::vector<std::string> lacking(const Record& record, std::string_view tree, std::span<const std::string> asked);

// The tree the working copy is: HEAD's — or why it is none (tracked files changed and not committed).
[[nodiscard]] std::expected<std::string, std::string> tree(const std::filesystem::path& root);

// The record of `root`; none kept: an empty one.
[[nodiscard]] std::expected<Record, std::string> recorded(const std::filesystem::path& root);
[[nodiscard]] std::expected<void, std::string>   note(const std::filesystem::path& root, std::string_view tree, Step step);

}  // namespace mlibs::devtools::preflight
