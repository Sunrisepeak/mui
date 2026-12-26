// mstudio:scaffold — a plugin's first files, as `mstudio plugin new` writes them (the design 2026-12-20 §16, the plan's
// P1): its manifest (`<name>.plugin.xdef.ts`), its catalog (`<name>.ops.xdef.ts`), its code (`main.ts`: an operation
// that writes and says how it is taken back, one that reads, its state kept), a view (`ui/<id>.view.xdef.ts`: an
// editor type's, every node with an explicit id) for a plugin with a face, a domain's design (its notes as nodes with
// a written property), and its cases (`<name>.cases.xdef.ts`: requests and what each gives, which
// `mstudio plugin check` runs beside the suite). A bar for the window (`Face::bar`) is a manifest and a view alone: what
// it shows it is given, what it does are the window's verbs. As generated, it passes `mstudio.plugin.cts`.
//
// A plugin's cases are the kind `cases@1` (this package's): the steps an agent would send, through the same session.
//
//     // notes.cases.xdef.ts
//     import { defineCases } from "mstudio/define";
//     export default defineCases({
//       design: { address: "welcome", property: "text", value: "Changed" },   // a domain's: a value the suite writes
//       cases: [{ name: "set-then-undo", steps: [
//         { ask: { op: "notes.set", key: "first", text: "Hello" }, gives: { key: "first" } },
//         { ask: { op: "undo" } },
//         { ask: { op: "notes.get", key: "first" }, fails: "not-found" },
//       ] }],
//     });
export module mstudio:scaffold;

import std;
import mlibs.json;
import :plugin;

export namespace mstudio {

enum class Face : std::uint8_t { editor, bar };  // what a view plugin puts in the window: an editor of its own; the bar over it

struct PluginTemplate {
    std::string name;  // the plugin's name: words of lowercase letters and digits, '.' between
    Role role = Role::view;
    Face face = Face::editor;
    Tier tier = Tier::script;
    std::string author;  // who writes it, as openas writes an actor; empty: not said
};

struct TemplateFile {
    std::filesystem::path path;  // inside the plugin's directory
    std::string text;
};

// The files of a new plugin. Error: a name that is none, or a tier the template is not (it writes script plugins:
// a built-in plugin is C++ linked into a program; a service a program of its own: examples/tables is one).
[[nodiscard]] std::expected<std::vector<TemplateFile>, std::string> plugin_template(const PluginTemplate& ask);
// Those files written into `directory`, which must not hold any of them yet: the paths written. Error: why not.
[[nodiscard]] std::expected<std::vector<std::filesystem::path>, std::string> write_plugin(const std::filesystem::path& directory, const PluginTemplate& ask);

// A plugin's cases (`cases@1`): each a named list of steps — a request, and what its answer gives (a JSON object its
// data holds: members compared where given, lists whole) or the error it fails with.
struct CaseStep {
    std::string ask;    // the request, as JSON
    std::string gives;  // empty: anything; else JSON its data must hold
    std::string fails;  // empty: it is done; else the error's code
};
struct PluginCase {
    std::string name;
    std::vector<CaseStep> steps;
};
struct PluginCases {
    // A domain's: a node, one of its properties and a value unlike its first one (JSON) — what the design suite writes.
    std::string address, property, value;
    std::vector<PluginCase> cases;
};
[[nodiscard]] std::expected<PluginCases, std::vector<mlibs::json::Problem>> read_cases(std::string_view snapshot, std::string_view file);
[[nodiscard]] std::expected<PluginCases, std::vector<mlibs::json::Problem>> load_cases(const std::filesystem::path& file);
// Whether `data` holds `wanted` (both JSON): an object's members where given, recursively; a list whole, item by item;
// anything else equal.
[[nodiscard]] bool holds(std::string_view data, std::string_view wanted);

}  // namespace mstudio
