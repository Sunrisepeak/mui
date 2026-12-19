// mlibs.devtools.deps — a manifest's dependency sources, read and rewritten (the split, design 2026-12-17 §6).
// The export (SP7) rewrites each member's dependency on a lower repository from its `path` to that repository's
// `git` and `rev`, line by line: the key as written, the member's own fields (features, default-features, tools,
// host-module, reexport, platforms) and its comment kept. `resolve` reads an inherited entry
// (`x.workspace = true`) as the build reads it, for the tools that walk the graph (lint, release index).
//
// Every source once in the root's [workspace.dependencies] (D-311 as first written) waits for mcpp: 2026.12.13.2
// refuses `workspace = true` in a path package that the planning workspace does not list — the members' build
// programs (planned in a workspace of their own) and an out-of-tree consumer by path — so a member that a build
// program imports cannot inherit (design §6).
export module mlibs.devtools.deps;

import std;
import tomlplusplus;

export namespace mlibs::devtools::deps {

// A manifest's text with each dependency's source rewritten: `decide` is given an entry's name (dotted keys
// joined) and its node, and answers the new source as inline TOML fields (`git = "…", rev = "…"`), or nothing
// to keep the entry. Each rewritten line keeps its key as written, the member's own fields and its comment.
// Every entry `decide` changed; or why the text cannot be rewritten (not TOML, an entry on lines of its own).
struct Rewritten {
    std::string text;
    std::vector<std::string> changed;
};
[[nodiscard]] std::expected<Rewritten, std::string> rewrite(std::string_view text,
                                                           const std::function<std::optional<std::string>(const std::string&, const toml::node&)>& decide);

// A member's manifest as its build reads it: each `workspace = true` entry of its dependency tables given the root's
// source (its path made the member's), the member's own fields kept. What it found: entries the root's table does not
// name, entries it answered.
struct Inherited {
    std::vector<std::string> missing, answered;
};
Inherited resolve(toml::table& member, std::string_view member_path, const toml::table& root);

// A [workspace.dependencies] table's text: its keys in order, a key quoted where another key is its dotted
// prefix (`"a.b.c"` beside `a.b`, else TOML reads the child as a field of the parent's entry).
[[nodiscard]] std::string table_text(const std::map<std::string, std::string>& entries, std::string_view header = "[workspace.dependencies]");

// A key as written in a table that also holds `keys`: quoted when one of them is its dotted prefix.
[[nodiscard]] std::string key_text(std::string_view key, const std::set<std::string>& keys);

}  // namespace mlibs::devtools::deps
