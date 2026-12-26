// omui.devtools.page — a packed page's program and the page itself in a real browser (from the website's tool, whose
// page was the first to be split; Meng Studio's is another).
//
// split    the program cut in two by what its first screen runs (D5; Part 2 plan §4.1, LD2):
// wasm-split instruments
//          a copy, a copy of the page runs it at its first screen at each route asked (`profile`),
//          wasm-split cuts the program by the merged profile, and `omui-gen dist-toy-split` puts
//          both halves in the package (the second compiled after the first frame on the home
//          routes, before main elsewhere). Without a browser or wasm-split the page stays whole,
//          with a notice — a failure under OMUI_REQUIRE_BROWSER=1 (CI).
// profile  a packed page whose program is wasm-split's instrumented build, opened at a route,
// waited on for its first
//          frame, used as a visitor uses a first screen (the pointer across it, the page scrolled
//          to its end and back), left idle; then the program writes which of its functions ran
//          (`__write_profile`).
// drive    a page in a real browser in real time: loaded and left to run, then a script evaluated
// in it (awaited),
//          and the page captured; what it logged and threw printed.
export module omui.devtools.page;

import std;

export namespace omui::devtools::page {

// routes: the first screens profiled ("" the page's own; "/zh" … a route's), their profiles merged. names: the program's symbol
// map (Emscripten's --emit-symbol-map, beside the build's program), when given the first half said by owner
// (target/page-split/first.owners.{md,json}: what its first frame waits for, B3). budget: the most each half may weigh
// (`<name>.budget.xdef.json`: the metrics `page.first`, what a page takes to open, and `page.later`, what comes after its first
// frame), a half over its row a failure.
struct Split {
    std::filesystem::path page;
    std::vector<std::string> routes{""};
    std::filesystem::path names, budget;
};
[[nodiscard]] int split(const std::filesystem::path& root, const Split& asked);

struct Profile {
    std::filesystem::path page, out;
    std::string route;  // e.g. /zh
    std::string renderer = "cpu";  // what draws the page: cpu, webgl or webgpu (software ones: a machine without a display); none
                                   // or refused: the page's own choice where there is no GPU and no storage, or a software GPU it refuses
    int idle_ms = 4000;
};
[[nodiscard]] int profile(const Profile& asked);

struct Drive {
    std::string url;  // or a built page's directory, served as Pages serves it (a route's of a built site: with its site)
    std::filesystem::path out;  // the PNG
    double seconds = 6;
    int width = 1280, height = 800;
    std::string script;
    std::vector<std::string> flags;                  // none: --disable-gpu
    std::optional<std::pair<double, double>> click;  // a person's click there first
    bool no_script = false;  // the page as a reader without JavaScript has it (the script still evaluated)
};
[[nodiscard]] int drive(const Drive& asked);

// The page with its loader's decoded size for the program, `"<wasm>":<size>`, set to `size` (it
// must state it once).
[[nodiscard]] std::expected<std::string, std::string>
with_decoded_size(std::string_view page, std::string_view wasm, std::uint64_t size);

// The newest of `<version>/bin/<tool>` paths, by their versions (mlibs.version).
[[nodiscard]] std::optional<std::filesystem::path> newest(std::vector<std::filesystem::path> paths);

}  // namespace omui::devtools::page
