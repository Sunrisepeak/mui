// mlibs.devtools.size — a program's bytes held to its budget (`check size`; moved from omui-devtools, design 2026-12-17
// §5.1): a package built for wasm32-emscripten as a release is (-O2, the wasm-size profile: its functions' names kept,
// left out of the count) or for this machine (--native: at each profile its budget's rows name), weighed by mlibs.size
// — sections, code by owner, largest functions — and, given a budget (<name>.budget.xdef.json), its bytes held to it.
// Every repository's tool has it: each holds its own programs to their budgets (mrender's yard, omui's launcher).
export module mlibs.devtools.size;

import std;

export namespace mlibs::devtools::size {

struct Size {
    std::string package;             // e.g. site
    std::filesystem::path json;      // the report (default: target/<package>.wasm-size.json)
    std::filesystem::path markdown;  // and as a table, when asked
    std::filesystem::path budget;    // the budgets, when it has them
    bool native = false;             // this machine's program (its symbols kept), not the Web's: built at each profile the
                                     // budget's rows name (budget_profiles; `size`, dist's code, where they name none)
};

[[nodiscard]] int size(const std::filesystem::path& root, const Size& asked);

// The measured bytes held to a budget file's {"budgets": [{"metric", "max"}]}: each one over it, as a message. Given
// a profile, only the rows measured at it are held — a row's own `profile`, or `fallback` where it names none — and
// the messages say it.
[[nodiscard]] std::vector<std::string> over_budget(const std::map<std::string, std::uint64_t>& measured, std::string_view budget_text,
                                                   std::string_view profile = {}, std::string_view fallback = {});

// The profiles a budget file's rows are measured at, each once and in the rows' order: a row's `profile`, or
// `fallback` where it names none (check size --native's is `size`, dist's code; the terminal's tiers say `small`,
// compiled size-optimised). A file that is not JSON with its budgets: `fallback` alone.
[[nodiscard]] std::vector<std::string> budget_profiles(std::string_view budget_text, std::string_view fallback);

}  // namespace mlibs::devtools::size
