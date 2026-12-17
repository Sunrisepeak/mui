// omui.devtools.program: omui's own commands — the acceptance steps (check), the agents' evaluations (eval), a screen
// reader's protocol (atspi), the README media, a wasm program in a real page (browser), the site's page tools and
// the benchmarks against the best of each field (bench) — for omui-devtools and for the programs that compose it.
module omui.devtools.program;

import std;
import mcpplibs.cmdline;
import mcpplibs.os;
import mlibs.devtools.program;
import mlibs.devtools.run;
import omui.devtools.atspi;
import omui.devtools.bench;
import omui.devtools.browser;
import omui.devtools.check;
import omui.devtools.eval;
import omui.devtools.site;

namespace omui::devtools::program {

namespace cmd = mcpplibs::cmdline;
namespace fs = std::filesystem;
namespace run = mlibs::devtools::run;
using mlibs::devtools::program::Command;
using mlibs::devtools::program::root;

namespace {

// A number, or nothing.
std::optional<double> number_of(std::string_view text) {
    double value = 0;
    const auto [end, failed] = std::from_chars(text.data(), text.data() + text.size(), value);
    if (failed != std::errc{} || end != text.data() + text.size()) return std::nullopt;
    return value;
}

int site_command(const cmd::ParsedArgs& options, const fs::path& root) {
    namespace site = omui::devtools::site;
    if (!options.has_subcommand()) {
        std::cerr << "usage: omui-devtools site split [DIR] [--routes R,…] | profile DIR PROFILE [--route R] [--idle MS] | drive URL OUT [SECONDS] [WIDTH] [HEIGHT] [SCRIPT]\n";
        return 2;
    }
    const auto& given = options.subcommand()->get();
    const auto directory = [&] { return given.positional_count() > 0 ? mcpplibs::os::fs::from_utf8(given.positional(0)) : root / "target/site"; };
    if (options.subcommand_name() == "split") {
        std::vector<std::string> routes{""};
        if (const auto asked = given.value("routes")) {
            routes.clear();
            for (auto part : std::views::split(std::string_view(*asked), ',')) routes.emplace_back(part.begin(), part.end());
            if (routes.empty()) routes.emplace_back();  // "": the page's own first screen
        }
        return site::split(root, directory(), routes, mcpplibs::os::fs::from_utf8(given.value("names").value_or("")));
    }
    if (options.subcommand_name() == "profile") {
        site::Profile asked{.site = mcpplibs::os::fs::from_utf8(given.positional(0)), .out = mcpplibs::os::fs::from_utf8(given.positional(1)),
                            .route = given.value("route").value_or("")};
        if (const auto idle = given.value("idle")) {
            const auto value = number_of(*idle);
            if (!value || *value < 0) {
                std::cerr << "omui-devtools site profile: --idle takes milliseconds\n";
                return 2;
            }
            asked.idle_ms = static_cast<int>(*value);
        }
        return site::profile(asked);
    }
    site::Drive asked{.url = given.positional(0), .out = mcpplibs::os::fs::from_utf8(given.positional(1))};
    const std::array<std::string_view, 3> numbers{"seconds", "width", "height"};
    for (std::size_t index = 0; index < numbers.size(); ++index) {
        if (given.positional_count() <= index + 2) break;
        const auto value = number_of(given.positional(index + 2));
        if (!value || *value < 0) {
            std::cerr << std::format("omui-devtools site drive: {} is a number\n", numbers[index]);
            return 2;
        }
        if (index == 0) asked.seconds = *value;
        else if (index == 1) asked.width = static_cast<int>(*value);
        else asked.height = static_cast<int>(*value);
    }
    if (given.positional_count() > 5) asked.script = given.positional(5);
    asked.flags = given.option_or_empty("flag").values;
    if (const auto click = given.value("click")) {
        const auto comma = click->find(',');
        const auto x = number_of(click->substr(0, comma)), y = comma == std::string::npos ? std::nullopt : number_of(click->substr(comma + 1));
        if (!x || !y) {
            std::cerr << "omui-devtools site drive: --click takes X,Y\n";
            return 2;
        }
        asked.click = std::pair{*x, *y};
    }
    asked.no_script = given.is_flag_set("no-script");
    return site::drive(asked);
}

// `check STEP`: CI's acceptance step of that name, with its own parse.
int check_step(std::string_view name, const cmd::ParsedArgs& given, const fs::path& root) {
    namespace step = omui::devtools::check;
    if (name == "features") return step::features(root);
    if (name == "templates") return step::templates(root, given.value("only").value_or(""));
    if (name == "browser") return step::browser_checks(root);
    if (name == "live-page") return step::live_page(root, mcpplibs::os::fs::from_utf8(given.value("page").value_or("")));
    if (name == "site") {
        std::vector<std::string> parts;
        for (std::size_t index = 0; index < given.positional_count(); ++index) parts.push_back(given.positional(index));
        return step::site(root, mcpplibs::os::fs::from_utf8(given.value("page").value_or("")), mcpplibs::os::fs::from_utf8(given.value("omui").value_or("")),
                               std::move(parts));
    }
    if (name == "dist-toy-loading") return step::dist_toy_loading(root, mcpplibs::os::fs::from_utf8(given.value("fixture").value_or("")));
    if (name == "takeover") {
        if (!given.value("page")) {
            std::cerr << "omui-devtools check takeover: --page DIR (a page built with its look: omui build --web --look)\n";
            return 2;
        }
        std::vector<int> widths;
        for (const auto part : std::views::split(given.value("widths").value_or("1280,768,390"), ',')) {
            int width = 0;
            const std::string_view digits(part.begin(), part.end());
            if (std::from_chars(digits.data(), digits.data() + digits.size(), width).ec == std::errc{} && width > 0) widths.push_back(width);
        }
        return step::takeover(root, mcpplibs::os::fs::from_utf8(*given.value("page")), given.value("path").value_or("/"), widths);
    }
    if (name == "doors") {
        if (!given.value("page")) {
            std::cerr << "omui-devtools check doors: --page DIR (a built site whose pages load a program: oweb site.build --engine)\n";
            return 2;
        }
        return step::doors(root, mcpplibs::os::fs::from_utf8(*given.value("page")), given.value("path").value_or("/"), mcpplibs::os::fs::from_utf8(given.value("oweb").value_or("")),
                           mcpplibs::os::fs::from_utf8(given.value("omui").value_or("")));
    }
    if (name == "scroll") {
        if (!given.value("page")) {
            std::cerr << "omui-devtools check scroll: --page DIR (a site built with its engine: oweb site.build --engine)\n";
            return 2;
        }
        step::Scroll asked;
        asked.page = mcpplibs::os::fs::from_utf8(*given.value("page"));
        for (const auto part : std::views::split(given.value("paths").value_or("/"), ',')) asked.paths.emplace_back(part.begin(), part.end());
        const auto whole = [](std::string_view digits, int fallback) {
            int value = 0;
            return std::from_chars(digits.data(), digits.data() + digits.size(), value).ec == std::errc{} && value > 0 ? value : fallback;
        };
        asked.rounds = whole(given.value("rounds").value_or(""), 2);
        asked.screen = given.value("screen").value_or("");
        if (const auto size = given.value("size")) {
            const std::string_view text = *size;
            const auto comma = text.find(',');
            asked.width = whole(text.substr(0, comma), asked.width);
            if (comma != std::string_view::npos) asked.height = whole(text.substr(comma + 1), asked.height);
        }
        asked.speed = whole(given.value("speed").value_or(""), 3000);
        asked.query = given.value("query").value_or("");
        asked.flags = given.option_or_empty("flag").values;
        asked.headless = given.is_flag_set("headless");
        asked.keep_trace = given.is_flag_set("trace");
        asked.spans = given.is_flag_set("spans");
        asked.gl_calls = given.is_flag_set("gl-calls");
        asked.ways = given.is_flag_set("ways");
        return step::scroll(root, asked);
    }
    if (name == "web") return step::web(root, given.value("profile").value_or("wasm-test"));
    if (name == "reflect") return step::reflect(root, given.value("profile").value_or("dev"));
    if (name == "size") {
        if (!given.value("package")) {
            std::cerr << "omui-devtools check size: -p MEMBER\n";
            return 2;
        }
        step::Size asked;
        asked.package = *given.value("package");
        asked.json = mcpplibs::os::fs::from_utf8(given.value("json").value_or(""));
        asked.markdown = mcpplibs::os::fs::from_utf8(given.value("markdown").value_or(""));
        asked.native = given.is_flag_set("native");
        asked.budget = mcpplibs::os::fs::from_utf8(given.value("budget").value_or(""));
        return step::size(root, asked);
    }
    std::vector<std::string> profile;
    if (const auto chosen = given.value("profile")) profile = {"--profile", *chosen};
    if (name == "sweep") return step::sweep(root, profile);
    if (name == "distribution") return step::distribution(root, profile);
    if (name == "android")
        return step::android(root, given.value("out") ? mcpplibs::os::fs::from_utf8(*given.value("out")) : fs::temp_directory_path() / "omui-android");
    if (name == "tools-e2e") return step::tools_e2e(root, profile);
    if (name == "agent-e2e") return step::agent_e2e(root, profile);
    if (name == "toy") {
        std::vector<std::string> packages;
        for (std::size_t index = 0; index < given.positional_count(); ++index) packages.push_back(given.positional(index));
        return step::toy(root, std::move(packages));
    }
    return step::atspi(root, profile, given.value("screen").value_or(""), given.is_flag_set("ime"));
}

// `media`: the showcases' and the site's README media.
int media_command(const cmd::ParsedArgs& given, const fs::path& root) {
    std::vector<std::string> shows;
    for (std::size_t index = 0; index < given.positional_count(); ++index) shows.push_back(given.positional(index));
    if (given.is_flag_set("showcases")) {
        std::error_code error;
        for (const auto& entry : fs::directory_iterator(root / "showcase", error))
            if (fs::is_regular_file(entry.path() / "mcpp.toml")) shows.push_back(mcpplibs::os::fs::utf8(entry.path().filename()));
        std::ranges::sort(shows);
    }
    return omui::devtools::check::media(root, std::move(shows), given.is_flag_set("check"));
}

// `browser -- PROGRAM.js …`: a wasm test program in a real page.
int browser_command(const cmd::ParsedArgs& given) {
    namespace page = omui::devtools::browser;
    page::Options options;
    if (const auto chrome = given.value("chrome")) options.chrome = mcpplibs::os::fs::from_utf8(*chrome);
    if (const auto seconds = given.value("timeout")) {
        int count = 0;
        const auto [end, failed] = std::from_chars(seconds->data(), seconds->data() + seconds->size(), count);
        if (failed != std::errc{} || end != seconds->data() + seconds->size() || count < 1) {
            std::cerr << "omui-devtools browser: --timeout takes seconds, at least 1\n";
            return 2;
        }
        options.timeout = std::chrono::seconds(count);
    }
    options.flags = given.option_or_empty("flag").values;
    for (const auto& preload : given.option_or_empty("preload").values) {
        const auto colon = preload.rfind(':');
        if (colon == std::string::npos) {
            std::cerr << "omui-devtools browser: --preload takes DIR:/DEST\n";
            return 2;
        }
        options.preloads.emplace_back(fs::absolute(mcpplibs::os::fs::from_utf8(preload.substr(0, colon))), preload.substr(colon + 1));
    }
    options.headed = given.is_flag_set("headed") || mcpplibs::os::env::get("OMUI_BROWSER_HEADED") == "1";
    options.program = mcpplibs::os::fs::from_utf8(given.positional(0));
    for (std::size_t index = 1; index < given.positional_count(); ++index) options.arguments.push_back(given.positional(index));
    const auto status = page::run(options);
    if (!status) {
        std::cerr << "omui-devtools browser: " << status.error() << '\n';
        return 2;
    }
    return *status;
}

// `bench STEP`: a benchmark against the best of its field.
int bench_step(std::string_view name, const cmd::ParsedArgs& given, const fs::path& root) {
    if (name == "material3") {
        const auto status = omui::devtools::bench::material3(root, mcpplibs::os::fs::from_utf8(given.positional(0)));
        if (!status) {
            std::cerr << "omui-devtools bench material3: " << status.error() << '\n';
            return 2;
        }
        return *status;
    }
    if (name == "apps") return omui::devtools::bench::apps(root, given);
    if (name == "windows") return omui::devtools::bench::windows(root, given);
    if (name == "sites") return omui::devtools::bench::sites(root, given);
    if (name != "competitors") {
        std::cerr << "usage: omui-devtools bench competitors [--ledger [--rounds N] [--dry-run]] | apps … | windows … | sites … | material3 OUT\n";
        return 2;
    }
    omui::devtools::bench::Options options;
    if (given.is_flag_set("ledger")) {
        options.rounds = 15;
        if (const auto rounds = given.value("rounds")) {
            const auto [end, failed] = std::from_chars(rounds->data(), rounds->data() + rounds->size(), options.rounds);
            if (failed != std::errc{} || end != rounds->data() + rounds->size() || options.rounds < 1) {
                std::cerr << "omui-devtools bench competitors: --rounds takes a count of at least 1\n";
                return 2;
            }
        }
        options.dry_run = given.is_flag_set("dry-run");
    }
    const auto status = omui::devtools::bench::competitors(root, options);
    if (!status) {
        std::cerr << "omui-devtools bench competitors: " << status.error() << '\n';
        return 2;
    }
    return *status;
}

// `atspi TALLY [NOTES]`: examples 03 and 07 read and operated through AT-SPI.
int atspi_command(const cmd::ParsedArgs& sub, const fs::path& root) {
    const auto report = omui::devtools::atspi::check(mcpplibs::os::fs::from_utf8(sub.positional(0)),
                                                     sub.positional_count() > 1 ? mcpplibs::os::fs::from_utf8(sub.positional(1)) : fs::path{},
                                                     {.screen = sub.value("screen").value_or(""), .compose = sub.is_flag_set("ime"),
                                                      .shots = root / "target" / "atspi"});
    std::cout << report.json() << '\n';
}

}  // namespace

std::vector<Command> commands() {
    using cmd::Arg, cmd::Option;
    std::vector<Command> out;
    out.push_back({.app = omui::devtools::eval::command()
                       .action([](const cmd::ParsedArgs& given) { return omui::devtools::eval::run(given, root()); })});
    out.push_back({.app = cmd::App("atspi")
        .description("Examples 03 and 07 read and operated through AT-SPI as a screen reader does; a JSON report (exit 1 when a check fails)")
        .option(Option("screen").takes_value().value_name("MONITOR").help("on the desktop's own buses, real windows on this monitor (RM2)"))
        .option(Option("ime").help("with --screen: a composition through the desktop's input method in the notes' field (RM3)"))
        .arg(Arg("tally").required().help("example 03's program (tally)"))
        .arg(Arg("notes").help("example 07's program (notes-agent)"))
                       .action([](const cmd::ParsedArgs& given) { return atspi_command(given, root()); })});
    out.push_back({.app = cmd::App("features").description("M0 ⑤: a feature selects one of two exclusive sources; both at once is refused")
                       .action([](const cmd::ParsedArgs& given) { return check_step("features", given, root()); }), .group = "check", .group_description = "CI's acceptance steps: each builds what it needs, runs it and holds the result"});
    out.push_back({.app = cmd::App("size")
        .description("A package's WebAssembly bytes as a release ships them (or, --native, this machine's program as dist builds it), by owner; held to a budget when given")
        .option(Option("native").help("this machine's program in the size profile (dist's code, its symbols kept), not the Web's"))
        .option(Option("package").short_name('p').takes_value().value_name("MEMBER").help("the program's package"))
        .option(Option("json").takes_value().value_name("FILE").help("the report (default: target/<package>.wasm-size.json)"))
        .option(Option("markdown").takes_value().value_name("FILE").help("the report as a table"))
        .option(Option("budget").takes_value().value_name("FILE").help("its budgets (<name>.budget.xdef.json)"))
                       .action([](const cmd::ParsedArgs& given) { return check_step("size", given, root()); }), .group = "check"});
    out.push_back({.app = cmd::App("templates")
        .description("Each template rendered as mcpp new renders it, pointed at this checkout, built and tested; a site's (oweb:docs) built and its site read")
        .option(Option("only").takes_value().value_name("NAME").help("one template: app-ts, component, oweb:docs …"))
                       .action([](const cmd::ParsedArgs& given) { return check_step("templates", given, root()); }), .group = "check"});
    out.push_back({.app = cmd::App("reflect")
        .description("omui.reflect's suite where the toolchain builds reflection beside C headers (V-08); a warning where not")
        .option(Option("profile").takes_value().value_name("P").help("default: dev"))
                       .action([](const cmd::ParsedArgs& given) { return check_step("reflect", given, root()); }), .group = "check"});
    out.push_back({.app = cmd::App("sweep")
        .description("Every program run headless and swept by an agent: every action performed, a dead control fails it")
        .option(Option("profile").takes_value().value_name("P").help("the programs' build profile"))
                       .action([](const cmd::ParsedArgs& given) { return check_step("sweep", given, root()); }), .group = "check"});
    out.push_back({.app = cmd::App("toy")
        .description("The games packed for Bilibili Toy and checked by Toy's own doctor (pinned)")
        .arg(Arg("package").help("the games (default: the fighting game and the breakout)"))
                       .action([](const cmd::ParsedArgs& given) { return check_step("toy", given, root()); }), .group = "check"});
    out.push_back({.app = cmd::App("tools-e2e")
        .description("hanim's, mrender's and the timeline's commands as an Agent uses them: exit statuses and answers held")
        .option(Option("profile").takes_value().value_name("P"))
                       .action([](const cmd::ParsedArgs& given) { return check_step("tools-e2e", given, root()); }), .group = "check"});
    out.push_back({.app = cmd::App("agent-e2e")
        .description("omui agent and omui mcp against example 07 and the Reaction lab, each a process of its own")
        .option(Option("profile").takes_value().value_name("P"))
                       .action([](const cmd::ParsedArgs& given) { return check_step("agent-e2e", given, root()); }), .group = "check"});
    out.push_back({.app = cmd::App("distribution")
        .description("Example 01 packed for this machine: Inter alone of the fonts (at most 0.9 MB), no window system's library (B4)")
        .option(Option("profile").takes_value().value_name("P"))
                       .action([](const cmd::ParsedArgs& given) { return check_step("distribution", given, root()); }), .group = "check"});
    out.push_back({.app = cmd::App("android")
        .description("Example 01 as an APK, checked inside; on the emulator where there is KVM: started, a tap, Back")
        .option(Option("out").takes_value().value_name("DIR").help("the screenshots and logs (default: the system's temporary directory, omui-android)"))
                       .action([](const cmd::ParsedArgs& given) { return check_step("android", given, root()); }), .group = "check"});
    out.push_back({.app = cmd::App("web")
        .description("The Web row: the members that run on the Web tested under node, the page halves' JavaScript, the yard's bytes, the browser")
        .option(Option("profile").takes_value().value_name("P").help("default: wasm-test (tests read their fixtures through node)"))
                       .action([](const cmd::ParsedArgs& given) { return check_step("web", given, root()); }), .group = "check"});
    out.push_back({.app = cmd::App("browser").description("What only a real page can check: the page backends' suites, the shaders, host.web's frames")
                       .action([](const cmd::ParsedArgs& given) { return check_step("browser", given, root()); }), .group = "check"});
    out.push_back({.app = cmd::App("live-page")
        .description("A page as it ships, in a real browser through window.omui: its design replayed in place, a look and a view document committed, kept across a reload, exported and imported")
        .option(Option("page").takes_value().value_name("DIR").help("the built page (default: example 13's, omui build --web)"))
                       .action([](const cmd::ParsedArgs& given) { return check_step("live-page", given, root()); }), .group = "check"});
    out.push_back({.app = cmd::App("site")
        .description("omui's site, its one page, as it ships, in a real browser: its delivery within budget, then the Live Design key, Copy, the visitor's agent connected through omui connect, the bridge stopped")
        .option(Option("page").takes_value().value_name("DIR").help("the built site (default: site/'s, omui build --web)"))
        .option(Option("omui").takes_value().value_name("PATH").help("this omui program rather than omui.cli built here"))
        .arg(Arg("part").help("these parts (default: both): delivery path"))
                       .action([](const cmd::ParsedArgs& given) { return check_step("site", given, root()); }), .group = "check"});
    out.push_back({.app = cmd::App("dist-toy-loading")
        .description("omui.gen's dist_toy tests, then the generated loader run against the browser's own streams, failures and retries")
        .option(Option("fixture").takes_value().value_name("FILE").help("this generated index.html, the tests not run"))
                       .action([](const cmd::ParsedArgs& given) { return check_step("dist-toy-loading", given, root()); }), .group = "check"});
    out.push_back({.app = cmd::App("takeover")
        .description("A built page with a look, its program held until its document is read: how far each word a reader sees moves when the program takes over, held to the bound")
        .option(Option("page").takes_value().value_name("DIR").help("the built page (omui build --web --look), or a built site whose pages load a program (oweb site.build --engine)"))
        .option(Option("path").takes_value().value_name("/ROUTE/").help("the page among a site's (default: /)"))
        .option(Option("widths").takes_value().value_name("W,W").help("the window's widths (default: 1280,768,390)"))
                       .action([](const cmd::ParsedArgs& given) { return check_step("takeover", given, root()); }), .group = "check"});
    out.push_back({.app = cmd::App("doors")
        .description("A built site's four doors held to one answer: fetching its files, the oweb command, the tools its page offers, connected to the page by omui connect")
        .option(Option("page").takes_value().value_name("DIR").help("the built site whose pages load a program (oweb site.build --engine)"))
        .option(Option("path").takes_value().value_name("/ROUTE/").help("the page among the site's (default: /)"))
        .option(Option("oweb").takes_value().value_name("PATH").help("this oweb program rather than oweb built here"))
        .option(Option("omui").takes_value().value_name("PATH").help("this omui program rather than omui.cli built here"))
                       .action([](const cmd::ParsedArgs& given) { return check_step("doors", given, root()); }), .group = "check"});
    out.push_back({.app = cmd::App("scroll")
        .description("A built site's pages scrolled by the wheel in a headed Chromium on a monitor: each route in turn, round after round, at rest and down and up — the browser's own frames, tasks and layouts, the machine's load beside each")
        .option(Option("page").takes_value().value_name("DIR").help("a site built with its engine (oweb site.build --engine)"))
        .option(Option("paths").takes_value().value_name("/A/,/B/").help("its routes, visited in turn (default: /)"))
        .option(Option("rounds").takes_value().value_name("N").help("how many times each (default: 2)"))
        .option(Option("screen").takes_value().value_name("MONITOR").help("the monitor the window opens on (RANDR's name: HDMI-0; default: the primary)"))
        .option(Option("size").takes_value().value_name("W,H").help("the window's size (default: 1280,900)"))
        .option(Option("speed").takes_value().value_name("PX").help("how fast the wheel turns, px a second (default: 3000)"))
        .option(Option("query").takes_value().value_name("?Q").help("after each route's address (?renderer=cpu)"))
        .option(Option("flag").takes_value().multiple().value_name("SWITCH").help("a switch for Chromium (--flag=--enable-unsafe-webgpu)"))
        .option(Option("headless").help("no window (not a performance number)"))
        .option(Option("trace").help("each phase's trace kept for Perfetto (target/scroll/)"))
        .option(Option("spans").help("the program's own spans too: where its frames go (a run for that: recording them costs it time)"))
        .option(Option("gl-calls").help("every WebGL2 call the page makes counted by name (a run for that, too)"))
        .option(Option("ways").help("the browser's ceiling for the other ways a WebGL2 frame can be shown too (desynchronized, ImageBitmap, opaque, copied onto a 2D canvas)"))
                       .action([](const cmd::ParsedArgs& given) { return check_step("scroll", given, root()); }), .group = "check"});
    out.push_back({.app = cmd::App("atspi")
        .description("Examples 03 and 07 built, then read and operated through AT-SPI on a private session bus")
        .option(Option("profile").takes_value().value_name("P").help("the examples' build profile"))
        .option(Option("screen").takes_value().value_name("MONITOR").help("the desktop's buses and real windows on this monitor instead (RM2)"))
        .option(Option("ime").help("with --screen: a composition through its input method too (RM3)"))
                       .action([](const cmd::ParsedArgs& given) { return check_step("atspi", given, root()); }), .group = "check"});
    out.push_back({.app = cmd::App("media")
        .description("The showcases' and the site's README media: what their tests draw, copied in (or, --check, held to it)")
        .option(Option("check").help("hold the committed media to what the tests drew (after the tests)"))
        .option(Option("showcases").help("every showcase, without the site"))
        .arg(Arg("show").help("showcase directory names, or site (default: every showcase and the site)"))
                       .action([](const cmd::ParsedArgs& given) { return media_command(given, root()); })});
    out.push_back({.app = cmd::App("browser")
        .description("A wasm test program (mcpp's wasm-browser profile) run in a real page of headless Chromium; its lines relayed, its exit and suites judged")
        .option(Option("chrome").takes_value().value_name("PATH").help("default: OMUI_CHROME, Playwright's headless shell, or one on PATH"))
        .option(Option("timeout").takes_value().value_name("SECONDS").help("default: 300"))
        .option(Option("flag").takes_value().multiple().value_name("SWITCH").help("a switch for Chromium (--flag=--use-angle=vulkan)"))
        .option(Option("preload").takes_value().multiple().value_name("DIR:/DEST").help("every file of DIR at /DEST before main()"))
        .option(Option("headed").help("a window on the display there is (a real GPU's Vulkan), not headless"))
        .arg(Arg("program").required().help("after --: PROGRAM.js and its arguments"))
                       .action([](const cmd::ParsedArgs& given) { return browser_command(given); })});
    out.push_back({.app = cmd::App("site")
        .description("The website's page tools: its program split by what its first screen runs, profiled; a page driven")
        .subcommand(cmd::App("split")
                        .description("The program cut in two by what its first screen runs (wasm-split, a profile in each language, omui-gen dist-toy-split)")
                        .arg(Arg("dir").help("default: target/site"))
                        .option(Option("routes").takes_value().value_name("R,…").help("the first screens profiled, by route (default: the page's own, \"\"; e.g. \",/zh\" for a second language)"))
                        .option(Option("names").takes_value().value_name("FILE").help("the program's symbol map (<program>.js.symbols beside the build's program): the first half by owner, target/site-split/first.owners.md")))
        .subcommand(cmd::App("profile")
                        .description("A page with wasm-split's instrumented program used at its first screen; the functions that ran written")
                        .option(Option("route").takes_value().value_name("R").help("the route, e.g. /zh"))
                        .option(Option("idle").takes_value().value_name("MS").help("idle at the end (default: 4000)"))
                        .arg(Arg("dir").required().help("the packed page"))
                        .arg(Arg("profile").required().help("the profile written")))
        .subcommand(cmd::App("drive")
                        .description("A page in a real browser in real time: left to run, a script evaluated, captured; its logs printed")
                        .option(Option("flag").takes_value().multiple().value_name("SWITCH").help("a switch for Chromium instead of --disable-gpu"))
                        .option(Option("click").takes_value().value_name("X,Y").help("a person's click there first"))
                        .option(Option("no-script").help("the page as a reader without JavaScript has it (the script still evaluated)"))
                        .arg(Arg("url").required().help("an address, or a built page's directory (served as Pages serves it)"))
                        .arg(Arg("out").required().help("the PNG"))
                        .arg(Arg("seconds").help("default: 6"))
                        .arg(Arg("width").help("default: 1280"))
                        .arg(Arg("height").help("default: 800"))
                        .arg(Arg("script").help("evaluated after the seconds (awaited; window.omui is the program's agent interface)")))
                       .action([](const cmd::ParsedArgs& given) { return site_command(given, root()); })});
    out.push_back({.app = cmd::App("competitors")
        .description("Build our side, install the pinned competitors, run every comparison")
        .option(Option("ledger").help("the lead ledger: rounds alternating, each metric judged, the ledger and its pages written"))
        .option(Option("rounds").takes_value().value_name("N").help("with --ledger: how many (default: 15)"))
        .option(Option("dry-run").help("with --ledger: print the verdicts, write nothing"))
                       .action([](const cmd::ParsedArgs& given) { return bench_step("competitors", given, root()); }), .group = "bench", .group_description = "The benchmarks against the best of each field (tests/bench/competitors)"});
    out.push_back({.app = omui::devtools::bench::apps_command_line()
                       .action([](const cmd::ParsedArgs& given) { return bench_step("apps", given, root()); }), .group = "bench"});
    out.push_back({.app = omui::devtools::bench::windows_command_line()
                       .action([](const cmd::ParsedArgs& given) { return bench_step("windows", given, root()); }), .group = "bench"});
    out.push_back({.app = omui::devtools::bench::sites_command_line()
                       .action([](const cmd::ParsedArgs& given) { return bench_step("sites", given, root()); }), .group = "bench"});
    out.push_back({.app = cmd::App("material3")
        .description("Material 3's controls in four states (rest, hover, pressed, focus), captured from their page as the competitor's side of the controls' review")
        .arg(Arg("out").required().help("OUT/<control>-<state>.png"))
                       .action([](const cmd::ParsedArgs& given) { return bench_step("material3", given, root()); }), .group = "bench"});
    return out;
}

}  // namespace omui::devtools::program
