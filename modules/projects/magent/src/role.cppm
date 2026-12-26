// meng.agent:role — a role (`role@1`, the plan 2026-12-21 §4.9, D-336): what a participant is here for. A line a
// person reads; the level it works at by default; the subjects it works with; and what it reviews — the subjects
// whose changes are its to look at. A session given a role (SessionOptions::role) asks only those subjects, works at
// that level at most, answers `role`, and reads its review duties as `changes` with `duties`.
//
//     {"$format":"role@1","role":{"name":"reviewer","doc":"Looks at what agents changed in the worlds",
//                                 "level":"observe","subjects":["world","asset"],"reviews":["world"]}}
export module meng.agent:role;

import std;
import meng.agent.control;

export namespace meng::agent {

struct Role {
    std::string name, doc;
    meng::agent::control::Level level = meng::agent::control::Level::edit;
    std::vector<std::string> subjects;  // the subjects it works with (`*` at the end: a prefix); none: every one
    std::vector<std::string> reviews;   // the subjects whose changes it reviews (the same patterns)

    [[nodiscard]] bool works_with(std::string_view subject) const;
    [[nodiscard]] bool reviews_in(std::string_view subject) const;
};

// A role from its snapshot. Error: what is wrong, at its JSON pointer, with the words allowed.
[[nodiscard]] std::expected<Role, std::string> read_role(std::string_view snapshot);
// Its snapshot: the same role, the same bytes.
[[nodiscard]] std::string write_role(const Role& role);
// As a JSON object (what `role` answers).
[[nodiscard]] std::string json_of(const Role& role);

}  // namespace meng::agent
