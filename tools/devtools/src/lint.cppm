// mlibs.devtools.lint — the repository's rules, checked (AGENTS.md; D-206: the
// lint in C++, a subcommand of the contributors' tool). Each rule reads the
// tree as it is and answers problems: a rule's name, where, and what to do.
// `self_test` plants each rule's violation in a small tree of its own and
// shows the rule catches it and nothing else does. `lint` (every repository's tool) runs
// them in CI's lint row and in the system's local run; devtools.lint holds the
// repository to them in every test row.
export module mlibs.devtools.lint;

import std;
export import :problem;

export namespace mlibs::devtools::lint {

// The rules this module checks, in the order they run.
[[nodiscard]] std::span<const Rule> rules() noexcept;

// Every rule (or the ones named) over the tree under `root`; each part's time on `spent` when it is given.
[[nodiscard]] std::vector<Problem> run(const std::filesystem::path& root, std::span<const std::string> only = {},
                                       std::vector<Spent>* spent = nullptr);

// The texts one of which every match of an ECMAScript pattern contains (each alternative's run of plain characters, or
// a group's texts), so a file holding none of them is not searched; none where the pattern does not say, or says only
// texts under three characters.
[[nodiscard]] std::optional<std::vector<std::string>> needles(std::string_view pattern);

// The problems of the rules named (all of them when none is): what `run` keeps.
[[nodiscard]] std::vector<Problem> select(std::vector<Problem> problems, std::span<const std::string> only);

// Removes // and /* */ comments and the contents of string and character
// literals (raw strings too), keeping every line where it was; with
// `keep_literals`, only the comments (a signature that is a protocol's constant
// or a format's keys is in its literals).
[[nodiscard]] std::string strip_comments(std::string_view text, bool keep_literals = false);

// Each rule's violation, planted in a fresh tree under `scratch`: whether the
// rule caught it and no other rule complained. The repository at `root` gives
// the tables the rules read (the owners' samples). Lines for a person on
// `out`; the number of rules that failed.
int self_test(const std::filesystem::path& root, const std::filesystem::path& scratch, std::ostream& out);

}  // namespace mlibs::devtools::lint
