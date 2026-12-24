// mstudio:declared — the kinds Meng Studio owns (xdef, D-209), declared in TypeScript: `plugin@1`, `workbench@1` (a
// workbench's layout), `cases@1` (a plugin's cases) and `requests@1` (requests at their seconds, which `mstudio
// work film` plays), each defined by `mstudio/define` (`definePlugin`, `defineWorkbench`, `defineCases`,
// `defineRequests`) and evaluated deterministically to its snapshot.
export module mstudio:declared;

import std;
import mlibs.json;
import mlibs.ts;
import :plugin;

export namespace mstudio {

inline constexpr std::string_view define_name = "mstudio/define";
// The define module's JavaScript: `definePlugin`, `defineWorkbench`, `defineCases`, `defineRequests`.
[[nodiscard]] std::string define_module();

// A declaration's snapshot: `<name>.<kind>.xdef.ts` evaluated, or a `….xdef.json` read as it is; `kind` is the one it
// must be. `beside`: the define modules of other owners it may import too (a cut is hanim's, a table of acts omui's).
// Error: the problems, at the file's place.
[[nodiscard]] std::expected<std::string, std::vector<mlibs::json::Problem>> declared_snapshot(const std::filesystem::path& file, std::string_view kind, mlibs::ts::DataOptions beside = {});

}  // namespace mstudio
