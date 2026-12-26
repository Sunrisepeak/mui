// mstudio-devtools: Meng Studio's tool (design 2026-12-17 §5.1, D-312) — the repositories' common commands for this
// repository (the lint, ci and its lanes, govern, api, docs, closure, llvm, consumer, gpu, lead, incremental, rename)
// and its own: the evaluations (eval) and the editors' states in real windows (check states).
import std;
import mlibs.devtools.program;
import mstudio.devtools.program;
import mstudio.devtools.states;

int main(int argc, char** argv) {
    if (argc > 0) mstudio::devtools::states::started_as(argv[0]);
    auto all = mlibs::devtools::program::generic();
    std::ranges::move(mstudio::devtools::program::commands(), std::back_inserter(all));
    return mlibs::devtools::program::main(argc, argv, "mstudio-devtools", "Meng Studio's tool: the evaluations, with the repositories' common commands",
                                          std::move(all));
}
