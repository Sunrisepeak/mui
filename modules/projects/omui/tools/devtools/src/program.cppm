// omui.devtools.program — omui's own commands beside mlibs.devtools' (design 2026-12-17 §5.1, D-312): the acceptance
// steps (`check …`), the agents' evaluations (`eval …`), a screen reader's protocol (`atspi`), the README media, a wasm
// program in a real page (`browser`), the site's page tools (`site …`) and the benchmarks (`bench …`). omui-devtools
// is them with mlibs.devtools' commands; the system's tool composes them with the rest of the tree's.
export module omui.devtools.program;

import std;
import mlibs.devtools.program;

export namespace omui::devtools::program {

[[nodiscard]] std::vector<mlibs::devtools::program::Command> commands();

// `ask-page` (ask_page.cpp): a page asked as its agents ask it, from a command line.
struct AskPage {
    std::string page;                  // the packed page's directory, or its address
    std::filesystem::path profile;     // the browser's, kept between calls (none: one of the call's own)
    std::vector<std::string> requests; // each one JSON object
    std::filesystem::path chrome;
    std::chrono::milliseconds wait{60000}, settle{800};  // until it answers; what it is given after it does, and before it goes
};
// Each request's records, a line each, on `out`; the largest exit code of their results (2: a request, or the page, is none).
int ask_page(const AskPage& asked, std::ostream& out, std::ostream& err);

}  // namespace omui::devtools::program
