// mlibs-devtools: mlibs.devtools' commands as a program of their own (design 2026-12-17 §5.1, D-312) — what every
// repository's tool carries: the lint, govern, ci and its lanes, api, docs, closure, llvm, consumer, gpu, lead,
// incremental and rename. A repository's own program (`<repository>-devtools`) adds its checks to these.
import std;
import mlibs.devtools.program;

int main(int argc, char** argv) {
    namespace program = mlibs::devtools::program;
    return program::main(argc, argv, "mlibs-devtools",
                         "The repositories' common tool: the lint, CI's lanes and runs, the machine's share, the exported surfaces and pages",
                         program::generic());
}
