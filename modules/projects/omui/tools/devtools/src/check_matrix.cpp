// CI's matrix on one Linux machine (moved from tools/ci/local.sh): lint, GCC 16 (dev and release), LLVM 23, the
// readers of foreign text on a small stack, the benchmarks' budgets, the acceptance steps, and the Windows target built
// with MinGW and run under wine. The pinned determinism hashes in the tests make a pass on every row the same
// cross-toolchain gate the hosted matrix is. Each step's result lines are shown and its outcome recorded for the tree it
// ran on (mlibs.devtools.preflight, D-406): what a request for CI's matrix asks first. The status is 1 when a step failed.
module omui.devtools.check;

import std;
import mcpplibs.os;
import mlibs.devtools.preflight;
import mlibs.devtools.run;
import omui.devtools.support;

namespace omui::devtools::check {

namespace run = mlibs::devtools::run;
namespace preflight = mlibs::devtools::preflight;

using namespace support;
namespace fs = std::filesystem;

namespace {

// The members that read text from outside (D-405): each is tested once more with the stack a thread has on macOS, the
// smallest of the platforms', so a file nested as deep as a reader allows is read or refused there, not a crash.
constexpr std::array<std::string_view, 9> readers{"modules/base/utils", "modules/base/json", "modules/base/svg", "modules/base/lottie", "modules/base/expr",
                                                  "modules/base/ts", "modules/content/markdown", "modules/content/text", "modules/projects/hanim/modules/document"};
constexpr int small_stack = 512;  // KB

struct Asked {
    std::string_view                                        name;     // as `--steps` and the record call it
    std::string_view                                        says;     // its heading
    std::function<std::expected<void, std::string>()>       does;     // or what failed, a line
};

std::expected<void, std::string> held(int failures, std::string_view what) {
    if (failures == 0) return {};
    return std::unexpected(std::format("{} {}", failures, what));
}

}  // namespace

int matrix(const fs::path& root, const std::vector<std::string>& members, const std::vector<std::string>& only) {
    // omui.reflect is C++26 with a graph of its own: the GCC dev row tests it by itself, as CI does.
    std::vector<std::string> select{"--workspace", "--exclude", "omui.reflect"};
    if (!members.empty()) {
        select.clear();
        for (const auto& member : members) select.insert(select.end(), {"-p", member});
    }
    // mcpp over the selection: its result and failure lines shown; the first failure when it did not pass.
    const auto row = [&](std::vector<std::string> args, std::vector<std::pair<std::string, std::string>> variables = {}) -> std::expected<void, std::string> {
        variables.emplace_back("MCPP_JOBS", std::to_string(run::share_of_machine()));
        const auto done = run::program(root, "mcpp", std::move(args), {.merged = true, .variables = std::move(variables)});
        std::string first;
        for (auto part : std::views::split(std::string_view(done ? done->out : done.error()), '\n')) {
            const std::string_view line(part.begin(), part.end());
            if (!line.contains("result") && !line.contains("FAIL")) continue;
            std::cout << line << '\n';
            if (first.empty() && line.contains("FAIL")) first = line;
        }
        if (!done) return std::unexpected(done.error());
        if (done->status != 0) return std::unexpected(first.empty() ? std::format("mcpp ended with {}", done->status) : first);
        return {};
    };
    const auto test = [&](std::initializer_list<std::string_view> with) {
        std::vector<std::string> args{"test"};
        args.insert(args.end(), select.begin(), select.end());
        args.insert(args.end(), with.begin(), with.end());
        return row(std::move(args));
    };
    // Test programs run one by one, as `command` starts each; how many failed.
    const auto each = [&](std::vector<std::string> args, auto&& command) -> std::expected<void, std::string> {
        const auto programs = run::tests(root, std::move(args));
        if (!programs) return std::unexpected(programs.error());
        int failures = 0;
        for (const auto& [name, program] : *programs) {
            const auto ran = command(program);
            const bool passed = ran && ran->status == 0;
            std::cout << std::format("  {}  {}\n", passed ? "ok  " : "FAIL", mcpplibs::os::fs::utf8(program.filename()));
            if (!passed) std::cout << (ran ? ran->out : ran.error()), ++failures;
        }
        return held(failures, "programs failed");
    };
    const auto self = mcpplibs::os::env::image();
    if (!self) return failed("this program's own image is unknown");
    const std::string devtools = mcpplibs::os::fs::utf8(*self);

    std::vector<Asked> steps{
        {"lint", "lint", [&]() -> std::expected<void, std::string> {
             const auto linted = run::program(root, devtools, {"--root", mcpplibs::os::fs::utf8(root), "lint"}, {.shown = true});
             if (!linted || linted->status != 0) return std::unexpected("lint: problems");
             const auto tested = run::program(root, devtools, {"--root", mcpplibs::os::fs::utf8(root), "lint", "--self-test"});
             return held(!tested || tested->status != 0, "of the rules' own tests failed");
         }},
        {"tests", "gcc@16.1.0 dev", [&] { return test({"--toolchain", "gcc@16.1.0"}); }},
        {"stack", "the readers of foreign text on a stack of 512 KB (D-405)", [&] {
             std::vector<std::string> args;
             for (const auto reader : readers) args.insert(args.end(), {"-p", std::string(reader)});
             return each(std::move(args), [&](const fs::path& program) {
                 return run::program(root, "bash", {"-c", std::format("ulimit -s {} && exec \"$0\"", small_stack), mcpplibs::os::fs::utf8(program)}, {.merged = true});
             });
         }},
        {"budgets", "benchmarks against their budgets (release)", [&] {
             return row({"test", "-p", "showcase.bench", "--profile", "release", "budgets"}, {{"OMUI_BENCH", "1"}});
         }},
        {"reflect", "omui.reflect (C++26, gcc@16.1.0 dev)", [&] { return held(reflect(root, "dev"), "failed"); }},
        {"release", "gcc@16.1.0 release", [&] { return test({"--toolchain", "gcc@16.1.0", "--profile", "release"}); }},
        {"llvm", "llvm@23.1.3 dev", [&] { return test({"--toolchain", "llvm@23.1.3"}); }},
        {"features", "feature selection (M0 ⑤)", [&] { return held(features(root), "failed"); }},
        {"templates", "templates (M0 ①)", [&] { return held(templates(root), "failed"); }},
        {"agent", "agent e2e (example 07 in its own process)", [&] { return held(agent_e2e(root, {}), "failed"); }},
    };
    if (mcpplibs::os::env::find_executable("wine"))
        steps.push_back({"windows", "x86_64-windows-gnu under wine", [&] {
                             std::vector<std::string> args{"--target", "x86_64-windows-gnu"};
                             args.insert(args.end(), select.begin(), select.end());
                             return each(std::move(args), [&](const fs::path& program) {
                                 return run::program(root, "timeout", {"300", "wine", mcpplibs::os::fs::utf8(program)}, {.merged = true, .variables = {{"WINEDEBUG", "-all"}}});
                             });
                         }});
    for (const std::string& name : only)
        if (!std::ranges::contains(steps, name, &Asked::name)) {
            std::string names;
            for (const Asked& step : steps) names += std::format("{}{}", names.empty() ? "" : ", ", step.name);
            return failed(std::format("no step `{}`: {}", name, names));
        }

    // A step counts for the tree it ran on: none while files are changed and not committed, or when they change under it.
    const auto before = preflight::tree(root);
    if (!members.empty()) std::cout << "not recorded: some members, not the workspace\n";
    else if (!before) std::cout << std::format("not recorded: {}\n", before.error());
    int failures = 0;
    for (const Asked& step : steps) {
        if (!only.empty() && !std::ranges::contains(only, step.name)) continue;
        if (!members.empty() && step.name == "reflect") continue;
        std::cout << std::format("\n== {}\n", step.says) << std::flush;
        const auto started = std::chrono::steady_clock::now();
        const auto done = step.does();
        if (!done) std::cout << std::format("::error::{}: {}\n", step.name, done.error()), ++failures;
        if (!members.empty() || !before) continue;
        if (preflight::tree(root) != before) {
            std::cout << std::format("not recorded: the files changed while `{}` ran\n", step.name);
            continue;
        }
        const double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - started).count();
        if (const auto noted = preflight::note(root, *before, {std::string(step.name), done.has_value(), seconds, run::today(), done ? std::string() : done.error()}); !noted)
            std::cout << std::format("not recorded: {}\n", noted.error());
    }
    std::cout << (failures == 0 ? "\nmatrix: every step passed\n" : std::format("\nmatrix: {} step(s) failed\n", failures));
    return failures == 0 ? 0 : 1;
}

}  // namespace omui::devtools::check
