// omui-devtools deps — every dependency in one place (D-311, the split's SP3): the root's
// [workspace.dependencies] holds each package's source once — a member's path, a version — and a member
// writes `x.workspace = true` with only what is its own (features, default-features, tools, host-module,
// reexport, platforms). Without --write it says what would change. The same table writer makes each
// repository's root table at the export (SP7), its lower repositories by `git` and `rev`.
export module omui.devtools.deps;

import std;
import tomlplusplus;

export namespace omui::devtools::deps {

struct Plan {
    std::map<std::string, std::string> root;                       // a key → its source as an inline TOML value
    std::vector<std::pair<std::string, std::string>> manifests;    // a manifest's path from the root → its new text
    std::size_t entries = 0;                                       // the member entries taken in
    std::vector<std::string> problems;                             // two sources for one key; an entry it cannot read
};

// What the tree's manifests become when every member's dependencies are the root's, or why not. Members whose
// manifest is another repository's (`spec`) keep theirs.
[[nodiscard]] std::expected<Plan, std::string> plan(const std::filesystem::path& root);
// The plan written: each member's manifest, and the root's [workspace.dependencies] put in place.
[[nodiscard]] std::expected<void, std::string> write(const std::filesystem::path& root, const Plan& plan);

// A member's manifest as its build reads it: each `workspace = true` entry of its dependency tables given the root's
// source (its path made the member's), the member's own fields kept. What it found: entries that write a source of
// their own, entries the root's table does not name, entries it answered.
struct Inherited {
    std::vector<std::string> sourced, missing, answered;
};
Inherited resolve(toml::table& member, std::string_view member_path, const toml::table& root);

// A [workspace.dependencies] table's text: its keys in order, a key quoted where another key is its dotted
// prefix (`"a.b.c"` beside `a.b`, else TOML reads the child as a field of the parent's entry).
[[nodiscard]] std::string table_text(const std::map<std::string, std::string>& entries, std::string_view header = "[workspace.dependencies]");

// A key as written in a table that also holds `keys`: quoted when one of them is its dotted prefix.
[[nodiscard]] std::string key_text(std::string_view key, const std::set<std::string>& keys);

}  // namespace omui::devtools::deps
