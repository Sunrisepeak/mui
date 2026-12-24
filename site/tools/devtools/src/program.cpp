module site.devtools.program;

import std;
import mcpplibs.cmdline;
import mcpplibs.os;
import mlibs.devtools.program;
import site.devtools.check;

namespace site::devtools::program {

namespace cmd = mcpplibs::cmdline;
namespace fs = std::filesystem;
using mlibs::devtools::program::Command;
using mlibs::devtools::program::root;

namespace {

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
    return out;
}

}  // namespace site::devtools::program
