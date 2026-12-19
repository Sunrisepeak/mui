// omui-devtools: omui's tool (design 2026-12-17 §5.1, D-312) — mlibs.devtools' commands (the lint, govern, ci and
// its lanes, api, docs …) and omui's own: the acceptance steps, the agents' evaluations, AT-SPI, the README media, a
// wasm program in a real page, the site's page tools and the benchmarks.
import std;
import mlibs.devtools.program;
import omui.devtools.program;

int main(int argc, char** argv) {
    auto commands = mlibs::devtools::program::generic();
    std::ranges::move(omui::devtools::program::commands(), std::back_inserter(commands));
    return mlibs::devtools::program::main(argc, argv, "omui-devtools",
                                          "omui's tool: the repositories' common commands and omui's acceptance steps, evaluations and benchmarks",
                                          std::move(commands));
}
