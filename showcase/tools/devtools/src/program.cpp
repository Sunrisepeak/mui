module showcase.devtools.program;

import std;
import mcpplibs.cmdline;
import mcpplibs.os;
import mlibs.devtools.program;
import showcase.devtools.bench;

namespace showcase::devtools::program {

namespace cmd = mcpplibs::cmdline;
namespace fs = std::filesystem;
namespace bench = showcase::devtools::bench;
using mlibs::devtools::program::Command;
using mlibs::devtools::program::root;

namespace {

// `bench STEP`: a benchmark against the best of its field.
int bench_step(std::string_view name, const cmd::ParsedArgs& given, const fs::path& root) {
    if (name == "material3") {
        const auto status = bench::material3(root, mcpplibs::os::fs::from_utf8(given.positional(0)));
        if (!status) {
            std::cerr << "showcase-devtools bench material3: " << status.error() << '\n';
            return 2;
        }
        return *status;
    }
    if (name == "materials") return bench::materials_controls(root);
    if (name == "apps") return bench::apps(root, given);
    if (name == "windows") return bench::windows(root, given);
    if (name == "sites") return bench::sites(root, given);
    bench::Options options;
    if (given.is_flag_set("ledger")) {
        options.rounds = 15;
        if (const auto rounds = given.value("rounds")) {
            const auto [end, failed] = std::from_chars(rounds->data(), rounds->data() + rounds->size(), options.rounds);
            if (failed != std::errc{} || end != rounds->data() + rounds->size() || options.rounds < 1) {
                std::cerr << "showcase-devtools bench competitors: --rounds takes a count of at least 1\n";
                return 2;
            }
        }
        options.dry_run = given.is_flag_set("dry-run");
        if (const auto key = given.value("key")) options.key = std::string(*key);
    }
    const auto status = bench::competitors(root, options);
    if (!status) {
        std::cerr << "showcase-devtools bench competitors: " << status.error() << '\n';
        return 2;
    }
    return *status;
}

}  // namespace

std::vector<Command> commands() {
    using cmd::Arg, cmd::Option;
    std::vector<Command> out;
    out.push_back({.app = cmd::App("competitors")
        .description("Build our side, install the pinned competitors, run every comparison")
        .option(Option("ledger").help("the lead ledger: rounds alternating, each metric judged, the ledger and its pages written"))
        .option(Option("rounds").takes_value().value_name("N").help("with --ledger: how many (default: 15)"))
        .option(Option("dry-run").help("with --ledger: print the verdicts, write nothing"))
        .option(Option("key").takes_value().value_name("KEY").help("with --ledger: only this comparison's sides (switch-1000, drive-1000, …), the other metrics as the ledger has them"))
                       .action([](const cmd::ParsedArgs& given) { return bench_step("competitors", given, root()); }), .group = "bench", .group_description = "The benchmarks against the best of each field (bench/competitors)"});
    out.push_back({.app = bench::apps_command_line()
                       .action([](const cmd::ParsedArgs& given) { return bench_step("apps", given, root()); }), .group = "bench"});
    out.push_back({.app = bench::windows_command_line()
                       .action([](const cmd::ParsedArgs& given) { return bench_step("windows", given, root()); }), .group = "bench"});
    out.push_back({.app = bench::sites_command_line()
                       .action([](const cmd::ParsedArgs& given) { return bench_step("sites", given, root()); }), .group = "bench"});
    out.push_back({.app = cmd::App("material3")
        .description("Material 3's controls in four states (rest, hover, pressed, focus), captured from their page as the competitor's side of the controls' review")
        .arg(Arg("out").required().help("OUT/<control>-<state>.png"))
                       .action([](const cmd::ParsedArgs& given) { return bench_step("material3", given, root()); }), .group = "bench"});
    out.push_back({.app = cmd::App("materials")
        .description("The controls' comparison material: ours from the components' quality lab beside Material 3's, four states each, under target/compare-material")
                       .action([](const cmd::ParsedArgs& given) { return bench_step("materials", given, root()); }), .group = "bench"});
    return out;
}

}  // namespace showcase::devtools::program
