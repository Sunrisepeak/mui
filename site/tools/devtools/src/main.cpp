// site-devtools: the site's tool (design 2026-12-17 §5.1, D-312) — the repositories' common commands for this
// repository (the lint, ci and its lanes, govern, api, docs, closure, llvm, consumer, gpu, lead, incremental, rename)
// and its own: the page tools (site) and the page as it ships (check site).
import std;
import mlibs.devtools.program;
import site.devtools.program;

int main(int argc, char** argv) {
    auto all = mlibs::devtools::program::generic();
    std::ranges::move(site::devtools::program::commands(), std::back_inserter(all));
    return mlibs::devtools::program::main(argc, argv, "site-devtools", "The site's tool: its page tools and its check, with the repositories' common commands",
                                          std::move(all));
}
