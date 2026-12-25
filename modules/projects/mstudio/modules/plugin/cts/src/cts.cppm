// mstudio.plugin.cts — Meng Studio's plugin suite (the design 2026-12-20 §16, the plan's P1): a plugin found in its
// directory, held headless in a plugin host beside the workbench, and what it must do to be one of the workbench's
// as conformance cases (mlibs.cts) — passed, failed, or unsupported from what the plugin itself says it has not.
//
//     import mstudio.plugin.cts;
//     mstudio::plugin::cts::declare({.directory = "plugins/notes"});            // mtest's cases: notes/plugin.manifest, …
//     const auto tally = mstudio::plugin::cts::check("plugins/notes");         // the same cases, counted here
//     std::println("{}", mstudio::plugin::cts::report(tally, "plugins/notes"));  // a JSON record a case, then the totals
//
// A domain plugin's design is also run through meng.agent.cts's design suite (`declare_design`), the node, property
// and value it writes from the plugin's cases (`cases@1`'s `design`).
export module mstudio.plugin.cts;

import std;
export import mlibs.cts;
export import mstudio;

export namespace mstudio::plugin::cts {

// The contract the cases check, and its version.
inline constexpr std::string_view contract = "mstudio.plugin@1";

// A built-in plugin a checked plugin may require (its manifest's `requires`), as the tool that has it gives it: its
// manifest, and how it is made over a project's directory. The cases hold it beside the plugin that requires it, over
// that plugin's fixtures — a copy of its `fixtures/` directory made for each case, the project its examples are
// asked in (a designer's examples edit its domain's documents).
struct Provided {
    Manifest manifest;
    std::function<std::unique_ptr<Plugin>(const std::filesystem::path& project)> make;
};

struct PluginProbe {
    // The plugin's own directory: its manifest (`<name>.plugin.xdef.ts`) inside it, and the files it names.
    std::filesystem::path directory;
    // What it may require. A requirement none of these meets is not held: the plugin is refused, saying which.
    std::vector<Provided> provided;
};

// What a plugin has, as the cases need it: `code` (a script's or a service's), `service`, `writes`, `face`, `state`, `author`, `cases`, `domain`.
[[nodiscard]] std::vector<std::string> capabilities(const std::filesystem::path& directory, const std::vector<Provided>& provided = {});

// Every case against the plugin: mtest's conformance cases `<plugin>/plugin.<case>` (and `<plugin>/design.<case>` for
// a domain). `who.subject` names it (its manifest's name when none is given).
void declare(const PluginProbe& probe, mlibs::cts::Against who = {}, std::source_location at = std::source_location::current());

// The same cases run here and counted (a tool's, not mtest's).
[[nodiscard]] mlibs::cts::Tally check(const std::filesystem::path& directory, std::vector<Provided> provided = {});
// A tally as records: one JSON object a line a case ({"case","status","level","failures","missing","evidence"}), then
// {"plugin","directory","passed","failed","unsupported"}.
[[nodiscard]] std::string report(const mlibs::cts::Tally& tally, const std::filesystem::path& directory);

// Whether a report says that nothing failed. A call past its budget of time counts where a time means something, a release
// build on a machine nothing else uses (OMUI_BENCH=1), and not in a test's build beside other work.
[[nodiscard]] bool passed(std::string_view report);

// The ids of the cases a plugin may be run through, in the suite's order (the design suite's not among them).
[[nodiscard]] std::vector<std::string> case_ids();

}  // namespace mstudio::plugin::cts
