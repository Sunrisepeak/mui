// mstudio.devtools.program: Meng Studio's own commands — the evaluations that use what they judge (eval) — for
// mstudio-devtools and for the programs that compose it (the system's tool).
export module mstudio.devtools.program;

import std;
import mlibs.devtools.program;

export namespace mstudio::devtools::program {

[[nodiscard]] std::vector<mlibs::devtools::program::Command> commands();

}  // namespace mstudio::devtools::program
