// showcase.devtools.program: the showcase's own commands — the benchmarks against the best of each field (bench) — for
// showcase-devtools and for the programs that compose it (the system's tool).
export module showcase.devtools.program;

import std;
import mlibs.devtools.program;

export namespace showcase::devtools::program {

[[nodiscard]] std::vector<mlibs::devtools::program::Command> commands();

}  // namespace showcase::devtools::program
