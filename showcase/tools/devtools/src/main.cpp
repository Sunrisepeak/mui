// showcase-devtools: the showcase's tool (design 2026-12-17 §5.1, D-312) — the repositories' common commands for this
// repository (the lint, ci and its lanes, govern, api, docs, closure, llvm, consumer, gpu, lead, incremental, rename)
// and its own: the benchmarks against the best of each field (bench).
import std;
import mlibs.devtools.program;
import showcase.devtools.program;

int main(int argc, char** argv) {
    auto all = mlibs::devtools::program::generic();
    std::ranges::move(showcase::devtools::program::commands(), std::back_inserter(all));
    return mlibs::devtools::program::main(argc, argv, "showcase-devtools", "The showcase's tool: the benchmarks, with the repositories' common commands",
                                          std::move(all));
}
