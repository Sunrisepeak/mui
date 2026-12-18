// omui.devtools.program — omui's own commands beside mlibs.devtools' (design 2026-12-17 §5.1, D-312): the acceptance
// steps (`check …`), the agents' evaluations (`eval …`), a screen reader's protocol (`atspi`), the README media, a wasm
// program in a real page (`browser`), the site's page tools (`site …`) and the benchmarks (`bench …`). omui-devtools
// is them with mlibs.devtools' commands; the system's tool composes them with the rest of the tree's.
export module omui.devtools.program;

import std;
import mlibs.devtools.program;

export namespace omui::devtools::program {

[[nodiscard]] std::vector<mlibs::devtools::program::Command> commands();

}  // namespace omui::devtools::program
