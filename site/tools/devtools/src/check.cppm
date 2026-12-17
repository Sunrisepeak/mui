// site.devtools.check — the site, its one page (G5), as it ships, in a real browser (moved from omui-devtools' check):
// its delivery within its budget (delivery.budget.xdef.json), then the visitor's path — the Live Design key, Copy,
// the circle breathing while it waits, the visitor's agent connected by `omui connect <code>` and named with its omui
// and platform, the bridge stopped, reduced motion (target/site-perf.json, target/site.json).
export module site.devtools.check;

import std;

export namespace site::devtools::check {

// `built` (the site's `omui build --web` when empty) — these parts (none: both): "delivery" within its budget, "path"
// the visitor's with an agent connected by omui connect (omui: built when not given).
[[nodiscard]] int site(const std::filesystem::path& root, const std::filesystem::path& built, const std::filesystem::path& omui,
                       std::vector<std::string> parts);

}  // namespace site::devtools::check
