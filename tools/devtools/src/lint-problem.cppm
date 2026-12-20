// What a rule answers (mlibs.devtools.lint): a problem, and a rule's name and summary.
export module mlibs.devtools.lint:problem;

import std;

export namespace mlibs::devtools::lint {

struct Problem {
    std::string rule;     // "macros", "layering", "owner" …
    std::string where;    // a path from the root, with ":line" for a source
    std::string message;  // what is wrong and what to do
    std::string until;    // a known duplicate's: the change that removes it (said, not counted); empty for a problem

    // Whether it counts against the tree: a known duplicate is said until the change it names removes it.
    [[nodiscard]] bool counts() const noexcept { return until.empty(); }
    [[nodiscard]] std::string text() const {
        return until.empty() ? std::format("[{}] {}: {}", rule, where, message) : std::format("[{}] {}: {} (known, until {})", rule, where, message, until);
    }
    bool operator==(const Problem&) const = default;
};

// How long one part of a run took: the tree read, a group of rules, the sources' patterns.
struct Spent {
    std::string                   part;
    std::chrono::duration<double> time;
};

// A rule: its name and one line for --list.
struct Rule {
    std::string_view name;
    std::string_view summary;
};

}  // namespace mlibs::devtools::lint
