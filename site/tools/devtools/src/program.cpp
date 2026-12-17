module site.devtools.program;

import std;
import mcpplibs.cmdline;
import mcpplibs.os;
import mlibs.devtools.program;
import site.devtools.check;
import site.devtools.pages;

namespace site::devtools::program {

namespace cmd = mcpplibs::cmdline;
namespace fs = std::filesystem;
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
    namespace site = site::devtools::pages;
    if (!options.has_subcommand()) {
        std::cerr << "usage: site-devtools site split [DIR] [--routes R,…] | profile DIR PROFILE [--route R] [--idle MS] | drive URL OUT [SECONDS] [WIDTH] [HEIGHT] [SCRIPT]\n";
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
                std::cerr << "site-devtools site profile: --idle takes milliseconds\n";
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
            std::cerr << std::format("site-devtools site drive: {} is a number\n", numbers[index]);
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
            std::cerr << "site-devtools site drive: --click takes X,Y\n";
            return 2;
        }
        asked.click = std::pair{*x, *y};
    }
    asked.no_script = given.is_flag_set("no-script");
    return site::drive(asked);
}

// `check site [PART…]`: the site as it ships, in a real browser.
int check_site(const cmd::ParsedArgs& given, const fs::path& root) {
    std::vector<std::string> parts;
    for (std::size_t index = 0; index < given.positional_count(); ++index) parts.push_back(given.positional(index));
    return site::devtools::check::site(root, mcpplibs::os::fs::from_utf8(given.value("page").value_or("")),
                                       mcpplibs::os::fs::from_utf8(given.value("omui").value_or("")), std::move(parts));
}

}  // namespace

std::vector<Command> commands() {
    using cmd::Arg, cmd::Option;
    std::vector<Command> out;
    out.push_back({.app = cmd::App("site")
        .description("The site, its one page, as it ships, in a real browser: its delivery within budget, then the Live Design key, Copy, the visitor's agent connected through omui connect, the bridge stopped")
        .option(Option("page").takes_value().value_name("DIR").help("the built site (default: the site's, omui build --web)"))
        .option(Option("omui").takes_value().value_name("PATH").help("this omui program rather than omui.cli built here"))
        .arg(Arg("part").help("these parts (default: both): delivery path"))
                       .action([](const cmd::ParsedArgs& given) { return check_site(given, root()); }), .group = "check", .group_description = "The site's acceptance steps: each builds what it needs, runs it and holds the result"});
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
    return out;
}

}  // namespace site::devtools::program
