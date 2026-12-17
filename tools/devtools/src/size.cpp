// mlibs.devtools.size: a program's bytes held to its budget (moved from omui-devtools' check size; the analysis is
// mlibs.size): built for the Web as a release is with its names kept (the wasm-size profile), or for this machine at
// each profile the budget's rows name, weighed by section and owner, and — given `<name>.budget.xdef.json` — each
// metric held to its row, the packages it links and the providers it installs held to the lists the budget gives.
module mlibs.devtools.size;

import std;
import mcpplibs.os;
import nlohmann.json;
import mlibs.size;
import mlibs.devtools.run;

namespace mlibs::devtools::size {

namespace fs = std::filesystem;
using json = nlohmann::json;

namespace {

int failed(std::string_view message) {
    std::cout << "::error::" << message << '\n';
    return 1;
}

std::string kib(std::uint64_t bytes) { return std::format("{:.0f} KiB", static_cast<double>(bytes) / 1024.0); }

// A program's bytes by section and owner (mlibs.size), its report written as JSON (and as a table, when asked); the
// report's text, or why there is none.
std::expected<std::string, std::string> weigh(const fs::path& program, const fs::path& report, const fs::path& markdown) {
    const auto text = mcpplibs::os::fs::read(program);
    if (!text) return std::unexpected(std::format("cannot read {}", mcpplibs::os::fs::utf8(program)));
    const auto bytes = std::as_bytes(std::span(*text));
    const auto measured = mlibs::size::program_size({reinterpret_cast<const std::uint8_t*>(bytes.data()), bytes.size()}, 40);
    if (!measured) return std::unexpected(std::format("{}: {}", mcpplibs::os::fs::utf8(program), measured.error()));
    std::string out = mlibs::size::to_json(*measured);
    std::error_code error;
    fs::create_directories(report.parent_path(), error);
    if (!(std::ofstream(report, std::ios::binary) << out)) return std::unexpected(std::format("cannot write {}", mcpplibs::os::fs::utf8(report)));
    if (!markdown.empty()) std::ofstream(markdown, std::ios::binary) << mlibs::size::to_markdown(*measured);
    return out;
}

}  // namespace

std::vector<std::string> over_budget(const std::map<std::string, std::uint64_t>& measured, std::string_view budget_text, std::string_view profile,
                                     std::string_view fallback) {
    std::vector<std::string> out;
    const auto budgets = json::parse(budget_text, nullptr, false);
    if (budgets.is_discarded() || !budgets.contains("budgets")) return {"the budget file is not JSON with its budgets"};
    for (const auto& budget : budgets["budgets"]) {
        if (!profile.empty() && budget.value("profile", std::string(fallback)) != profile) continue;  // measured at another profile
        const std::string metric = budget.value("metric", "");
        const std::string at = profile.empty() ? std::string() : std::format(" at the {} profile", profile);
        const auto found = measured.find(metric);
        if (found == measured.end()) {
            out.push_back(std::format("{}{} is not measured", metric, at));
            continue;
        }
        const auto most = budget.value("max", std::uint64_t{0});
        if (found->second > most) out.push_back(std::format("{}{} is {} B, over its budget of {} B", metric, at, found->second, most));
    }
    return out;
}

std::vector<std::string> budget_profiles(std::string_view budget_text, std::string_view fallback) {
    std::vector<std::string> out;
    const auto budgets = json::parse(budget_text, nullptr, false);
    if (!budgets.is_discarded() && budgets.contains("budgets") && budgets["budgets"].is_array())
        for (const auto& budget : budgets["budgets"])
            if (const std::string profile = budget.value("profile", std::string(fallback)); !std::ranges::contains(out, profile))
                out.push_back(profile);
    if (out.empty()) out.emplace_back(fallback);
    return out;
}

namespace {

// The profile a native program's budget rows are measured at where they name none: dist's code (-O3) with its symbol
// table kept.
constexpr std::string_view dist_profile = "size";

// One build of a program at one profile, weighed: what it loads, the packages built into it, the providers installed.
struct Weighed {
    std::map<std::string, std::uint64_t> measured;  // program.shipped, program.code, program.data
    std::set<std::string>                links;
    std::set<std::string>                installed;
    bool                                 composed = false;
};

// A program built for this machine at `profile`, its symbol table kept: mlibs.size says what it loads and which
// owner each byte is (B3). `report` is where its report is written; `markdown` too, when asked.
std::expected<Weighed, std::string> weigh_native(const fs::path& root, const Size& asked, std::string_view profile, const fs::path& report,
                                                 const fs::path& markdown) {
    const auto built = run::build(root, {"-p", asked.package, "--profile", std::string(profile)});
    if (!built) return std::unexpected(std::format("{} did not build in the {} profile: {}", asked.package, profile, built.error()));
    const auto program = std::ranges::find_if(*built, [](const run::Artifact& artifact) { return artifact.kind == "bin"; });
    if (program == built->end()) return std::unexpected(std::format("{}'s build reported no program", asked.package));
    const auto written = weigh(program->path, report, markdown);
    if (!written) return std::unexpected(written.error());
    const auto measured_report = json::parse(*written, nullptr, false);
    if (measured_report.is_discarded()) return std::unexpected("the size report is not JSON");
    Weighed weighed;
    weighed.measured = {{"program.shipped", measured_report.value("shipped", std::uint64_t{0})},
                        {"program.code", measured_report.value("code", std::uint64_t{0})},
                        {"program.data", measured_report.value("data", std::uint64_t{0})}};
    const auto& measured = weighed.measured;
    const double shipped = std::max<double>(1.0, static_cast<double>(measured.at("program.shipped")));
    std::cout << std::format("{} ({} profile): {} loaded — code {}, data {}; {} symbols\n", asked.package, profile, kib(measured.at("program.shipped")),
                             kib(measured.at("program.code")), kib(measured.at("program.data")), measured_report.value("functions", 0));
    int listed = 0;
    for (const auto& owner : measured_report.value("owners", json::array())) {
        if (listed++ == 15) break;
        const auto bytes = owner.value("bytes", std::uint64_t{0});
        std::cout << std::format("  {:>9}  {:4.1f}%  {}\n", kib(bytes), 100.0 * static_cast<double>(bytes) / shipped, owner.value("name", ""));
    }
    // What it links (B5): the packages built into the program, from the build's resolution — beside its own bin/.
    std::set<std::string>& links = weighed.links;
    fs::path               program_out;  // the package's build-output directory, where its build program writes
    for (fs::path up = program->path.parent_path(); up.has_relative_path(); up = up.parent_path()) {
        const auto resolution = json::parse(mcpplibs::os::fs::read(up / "resolution.json").value_or(""), nullptr, false);
        if (resolution.is_discarded()) continue;
        std::error_code same_error;
        for (const auto& package : resolution["graph"].value("packages", json::array())) {
            const auto instances = package.value("instances", json::array());
            if (std::ranges::find(instances, json("target")) == instances.end() || package.value("root", false)) continue;
            const auto& id = package["package"];
            const std::string name = id.value("namespace", "") + "." + id.value("name", "");
            // The program's own package, asked by its name or its directory: a workspace member selected by `-p` is not
            // the graph's root (mcpp 2026.11.27.1 marks it requested by the workspace), and it is not a link of its own.
            const std::string manifest_dir = package.value("manifest_dir", "");
            const bool own = name == asked.package ||
                             (!manifest_dir.empty() && fs::equivalent(mcpplibs::os::fs::from_utf8(manifest_dir), root / asked.package, same_error));
            if (!own) links.insert(name);
            else program_out = mcpplibs::os::fs::from_utf8(package.value("outDir", ""));
        }
        break;
    }
    std::cout << std::format("{} links {} packages\n", asked.package, links.size());
    // What it is composed of (mlibs.compose, K4): each slot of the build, and the provider installed at it or why
    // none is — from the composition its build program wrote (mlibs.build.compose's report), when it writes one.
    if (const auto composition = json::parse(mcpplibs::os::fs::read(program_out / "composition.json").value_or(""), nullptr, false);
        !program_out.empty() && !composition.is_discarded()) {
        weighed.composed = true;
        for (const auto& slot : composition.value("slots", json::array())) {
            const auto providers = slot.value("providers", json::array());
            for (const auto& provider : providers) {
                const bool is_installed = provider.value("installed", false);
                if (is_installed) weighed.installed.insert(provider.value("package", ""));
                std::cout << std::format("  {} {} {} ({})\n", slot.value("id", ""), is_installed ? "<-" : "without", provider.value("package", ""),
                                         provider.value("why", ""));
            }
            if (providers.empty()) std::cout << std::format("  {} has no provider in this build\n", slot.value("id", ""));
        }
    }
    return weighed;
}

// Each profile the budget's rows are measured at (`size`, dist's code, where they name none; the terminal's tiers say
// `small`, compiled size-optimised as the terminal design's §5 states), built once and weighed: the rows at it held to
// what it measured. The first profile's report is `--json`'s (default target/<package>.size.json), another's beside it
// with the profile before the extension; what it links and installs is the graph's, held once.
int native_size(const fs::path& root, const Size& asked) {
    const std::string budget_text = asked.budget.empty() ? std::string() : mcpplibs::os::fs::read(root / asked.budget).value_or("");
    const auto profiles = asked.budget.empty() ? std::vector<std::string>{std::string(dist_profile)} : budget_profiles(budget_text, dist_profile);
    const fs::path first_report = asked.json.empty() ? root / "target" / (asked.package + ".size.json") : asked.json;
    std::vector<std::string> over;
    std::optional<Weighed>   graph;  // the first build's links and installs
    for (const std::string& profile : profiles) {
        fs::path report = first_report;
        if (profile != profiles.front())
            report.replace_filename(mcpplibs::os::fs::from_utf8(
                std::format("{}.{}{}", mcpplibs::os::fs::utf8(report.stem()), profile, mcpplibs::os::fs::utf8(report.extension()))));
        auto weighed = weigh_native(root, asked, profile, report, profile == profiles.front() ? asked.markdown : fs::path());
        if (!weighed) return failed(weighed.error());
        if (!asked.budget.empty())
            for (std::string& message : over_budget(weighed->measured, budget_text, profile, dist_profile)) over.push_back(std::move(message));
        if (!graph) graph = std::move(*weighed);
    }
    if (asked.budget.empty()) return 0;
    const std::set<std::string>& links = graph->links;
    const std::set<std::string>& installed = graph->installed;
    const bool composed = graph->composed;
    // The budget's `links`, when it lists them: the program links exactly those — one more or one fewer is said.
    if (const auto budget = json::parse(budget_text, nullptr, false); !budget.is_discarded() && budget.contains("links")) {
        std::set<std::string> expected;
        for (const auto& name : budget["links"]) expected.insert(name.get<std::string>());
        for (const auto& name : links)
            if (!expected.contains(name)) over.push_back(std::format("{} now links {}, which its budget's links do not list", asked.package, name));
        for (const auto& name : expected)
            if (!links.contains(name)) over.push_back(std::format("{} no longer links {}: take it out of its budget's links", asked.package, name));
    }
    // The budget's `installs`, when it lists them: the providers the program installs are exactly those.
    if (const auto budget = json::parse(budget_text, nullptr, false); !budget.is_discarded() && budget.contains("installs")) {
        std::set<std::string> expected;
        for (const auto& name : budget["installs"]) expected.insert(name.get<std::string>());
        if (!composed)
            over.push_back(std::format("{} wrote no composition (mlibs.build.compose's report in its build.mcpp), and its budget lists installs", asked.package));
        for (const auto& name : installed)
            if (!expected.contains(name)) over.push_back(std::format("{} now installs {}, which its budget's installs do not list", asked.package, name));
        for (const auto& name : expected)
            if (composed && !installed.contains(name))
                over.push_back(std::format("{} no longer installs {}: its world left it out, or take it out of its budget's installs", asked.package, name));
    }
    for (const auto& message : over) std::cout << "::error::" << message << '\n';
    if (over.empty()) std::cout << std::format("ok   within {}\n", mcpplibs::os::fs::generic_utf8(asked.budget));
    return over.empty() ? 0 : 1;
}

}  // namespace

int size(const fs::path& root, const Size& asked) {
    if (asked.native) return native_size(root, asked);
    std::vector<std::string> args{"-p", asked.package, "--target", "wasm32-emscripten", "--profile", "wasm-size"};
    const auto built = run::build(root, std::move(args));
    if (!built) return failed(std::format("{} did not build for the Web with its names kept: {}", asked.package, built.error()));
    const auto program = std::ranges::find_if(*built, [](const run::Artifact& artifact) { return artifact.kind == "bin"; });
    if (program == built->end()) return failed(std::format("{}'s build reported no program", asked.package));
    fs::path wasm = program->path;
    wasm.replace_extension(".wasm");
    const fs::path report = asked.json.empty() ? root / "target" / (asked.package + ".wasm-size.json") : asked.json;
    const auto written = weigh(wasm, report, asked.markdown);
    if (!written) return failed(written.error());
    const auto measured_report = json::parse(*written, nullptr, false);
    if (measured_report.is_discarded()) return failed("the size report is not JSON");
    std::error_code error;
    const std::map<std::string, std::uint64_t> measured{{"wasm.shipped", measured_report.value("shipped", std::uint64_t{0})},
                                                        {"wasm.code", measured_report.value("code", std::uint64_t{0})},
                                                        {"wasm.data", measured_report.value("data", std::uint64_t{0})},
                                                        {"js.bytes", static_cast<std::uint64_t>(fs::file_size(program->path, error))}};
    const double code = std::max<double>(1.0, static_cast<double>(measured.at("wasm.code")));
    std::cout << std::format("{}: {} of Wasm shipped — code {}, data {}; {} functions ({} named); {} of JavaScript\n", asked.package,
                             kib(measured.at("wasm.shipped")), kib(measured.at("wasm.code")), kib(measured.at("wasm.data")),
                             measured_report.value("functions", 0), measured_report.value("named", 0), kib(measured.at("js.bytes")));
    int listed = 0;
    for (const auto& owner : measured_report.value("owners", json::array())) {
        if (listed++ == 12) break;
        const auto bytes = owner.value("bytes", std::uint64_t{0});
        std::cout << std::format("  {:>9}  {:4.1f}%  {}\n", kib(bytes), 100.0 * static_cast<double>(bytes) / code, owner.value("name", ""));
    }
    if (asked.budget.empty()) return 0;
    const auto over = over_budget(measured, mcpplibs::os::fs::read(root / asked.budget).value_or(""));
    for (const auto& message : over) std::cout << "::error::" << message << '\n';
    if (over.empty()) std::cout << std::format("ok   within {}\n", mcpplibs::os::fs::generic_utf8(asked.budget));
    return over.empty() ? 0 : 1;
}

}  // namespace mlibs::devtools::size
