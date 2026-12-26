// mlibs.devtools.program: mlibs.devtools' own commands — CI read against the red list and CI's lanes, a command held
// within the machine's share, the incremental build check, a code name renamed, a package's exported surface, the
// generated pages, CI's LLVM before a push, the consumer probes, the lint, a GPU for the device tests, the lead
// ledger — and the program a repository's parts make of them.
module mlibs.devtools.program;

import std;
import mcpplibs.cmdline;
import mcpplibs.cmdline.agent_skills;
import mcpplibs.os;
import nlohmann.json;
import mlibs.devtools.api;
import mlibs.devtools.ci;
import mlibs.devtools.closure;
import mlibs.devtools.consumer;
import mlibs.devtools.docs;
import mlibs.devtools.govern;
import mlibs.devtools.gpu;
import mlibs.devtools.incremental;
import mlibs.devtools.lanes;
import mlibs.devtools.lead;
import mlibs.devtools.lint;
import mlibs.devtools.members;
import mlibs.devtools.preflight;
import mlibs.devtools.rename;
import mlibs.devtools.repos;
import mlibs.devtools.run;
import mlibs.devtools.size;

namespace mlibs::devtools::program {

namespace cmd = mcpplibs::cmdline;
namespace rec = mlibs::devtools::ci;
namespace lanes = mlibs::devtools::lanes;
namespace ws = mlibs::devtools::members;
namespace fs = std::filesystem;
using json = nlohmann::json;

namespace {

fs::path& line_root() {
    static fs::path root = ".";
    return root;
}

std::expected<std::string, std::string> gh(std::vector<std::string> args) {
    const auto program = mcpplibs::os::env::find_executable("gh");
    if (!program) return std::unexpected("`gh` is not on PATH (GitHub's command line reads the run)");
    mcpplibs::os::process::spawn_options options;
    options.program = *program;
    options.args = std::move(args);
    auto ran = mcpplibs::os::process::run(std::move(options));
    if (!ran) return std::unexpected(std::format("gh did not start: {}", ran.error().message()));
    if (ran->status.shell_code() != 0) return std::unexpected(std::format("gh: {}", ran->err));
    return std::move(ran->out);
}

struct Reported {
    rec::Member member;
    std::string package;
    std::vector<rec::Known> known;  // per failure
};

struct Report {
    std::string run;
    std::vector<std::pair<rec::Row, std::vector<Reported>>> rows;
    int fresh = 0;  // failures no red row names
};

Report reconcile(std::string run, std::vector<rec::Row> rows, std::span<const rec::Red> reds, const fs::path& root) {
    Report report{std::move(run)};
    for (auto& row : rows) {
        std::vector<Reported> members;
        for (auto& member : row.members) {
            Reported one{member};
            if (auto manifest = mcpplibs::os::fs::read(root / member.path / "mcpp.toml")) one.package = rec::package_of(*manifest);
            for (const auto& failure : member.failures) {
                one.known.push_back(rec::known_in(rec::names_of(member, failure, one.package), reds));
                if (one.known.back().rows.empty()) ++report.fresh;
            }
            members.push_back(std::move(one));
        }
        report.rows.emplace_back(std::move(row), std::move(members));
    }
    return report;
}

void print_text(const Report& report, std::ostream& out) {
    std::size_t failed = 0;
    for (const auto& [row, members] : report.rows) failed += row.conclusion == "failure" || !members.empty() || !row.build_errors.empty();
    out << std::format("run {}: {} rows, {} with failures, {} failure(s) not in the red list\n", report.run, report.rows.size(), failed,
                       report.fresh);
    for (const auto& [row, members] : report.rows) {
        const bool clean = members.empty() && row.build_errors.empty();
        if (clean && row.conclusion != "failure") {
            out << std::format("  {:9} {}\n", row.conclusion.empty() ? "ok" : row.conclusion, row.name);
            continue;
        }
        out << std::format("\n✗ {}{}\n", row.name, row.summary.empty() ? "" : " — " + row.summary);
        for (const auto& error : row.build_errors) out << "    " << error << '\n';
        for (const auto& one : members) {
            out << std::format("  {}{}\n", one.member.path, one.package.empty() ? "" : " (" + one.package + ")");
            for (std::size_t at = 0; at < one.member.failures.size(); ++at) {
                const auto& failure = one.member.failures[at];
                out << std::format("    {}: {}\n", failure.program.empty() ? "package" : failure.program, failure.why);
                if (!failure.last_passed.empty() && failure.cases.empty())
                    out << std::format("      after: {}\n", failure.last_passed.substr(0, 160));
                for (const auto& name : failure.cases) out << "      FAIL " << name << '\n';
                for (const auto& line : failure.head) out << "        " << line << '\n';
                const auto list = [](const std::vector<int>& numbers) {
                    std::string text;
                    for (int number : numbers) text += std::format("{}{}", text.empty() ? "" : ", ", number);
                    return text;
                };
                const auto& known = one.known[at];
                if (!known.rows.empty()) out << "      known: red " << list(known.rows) << '\n';
                else if (!known.package_rows.empty())
                    out << "      NEW: no red row names it (its package is in red " << list(known.package_rows) << ")\n";
                else out << "      NEW: no red row names it\n";
            }
        }
    }
}

json as_json(const Report& report) {
    json rows = json::array();
    for (const auto& [row, members] : report.rows) {
        json list = json::array();
        for (const auto& one : members) {
            json failures = json::array();
            for (std::size_t at = 0; at < one.member.failures.size(); ++at) {
                const auto& failure = one.member.failures[at];
                failures.push_back({{"program", failure.program},
                                    {"why", failure.why},
                                    {"cases", failure.cases},
                                    {"head", failure.head},
                                    {"last_passed", failure.last_passed},
                                    {"red", one.known[at].rows},
                                    {"package_red", one.known[at].package_rows}});
            }
            list.push_back({{"path", one.member.path}, {"package", one.package}, {"failures", std::move(failures)}});
        }
        rows.push_back({{"name", row.name},
                        {"conclusion", row.conclusion},
                        {"summary", row.summary},
                        {"build_errors", row.build_errors},
                        {"members", std::move(list)}});
    }
    return {{"run", report.run}, {"fresh", report.fresh}, {"rows", std::move(rows)}};
}

void conclude(std::vector<rec::Row>& rows, const json& jobs) {
    if (!jobs.contains("jobs")) return;
    for (const auto& job : jobs["jobs"]) {
        const std::string name = job.value("name", "");
        const std::string conclusion = job.contains("conclusion") && job["conclusion"].is_string() ? job["conclusion"].get<std::string>()
                                       : job.value("status", "");
        auto found = std::ranges::find(rows, name, &rec::Row::name);
        if (found == rows.end()) rows.push_back(rec::Row{name, conclusion});
        else found->conclusion = conclusion;
    }
}

// RC0.10: the workspace's tests by blocks of members — the same members and cases as the whole run.
int blocks_test(const cmd::ParsedArgs& options, const fs::path& root) {
    const auto manifest = mcpplibs::os::fs::read(root / "mcpp.toml");
    if (!manifest) {
        std::cerr << run::program_name() << " ci test: no mcpp.toml in the workspace (--root names it)\n";
        return 2;
    }
    const auto excluded = options.option_or_empty("exclude").values;
    std::vector<std::string> members;
    for (const auto& path : ws::listed(*manifest)) {
        const auto own = mcpplibs::os::fs::read(root / mcpplibs::os::fs::from_utf8(path) / "mcpp.toml");
        const std::string package = own ? rec::package_of(*own) : std::string{};
        if (std::ranges::contains(excluded, path) || (!package.empty() && std::ranges::contains(excluded, package))) continue;
        members.push_back(path);
    }
    std::size_t count = 12;
    if (const auto given = options.value("blocks")) {
        const auto parsed = std::from_chars(given->data(), given->data() + given->size(), count);
        if (parsed.ec != std::errc{} || count == 0) {
            std::cerr << std::format("{} ci test: --blocks takes a positive number, not `{}`\n", run::program_name(), *given);
            return 2;
        }
    }
    // Those asked for apart are a block each, after the others (a member whose build program shares a package with others
    // in its block takes that package's features with it: mcpp#1134).
    const auto wanted_apart = options.option_or_empty("apart").values;
    std::vector<std::string> together, apart;
    for (const auto& member : members) (std::ranges::contains(wanted_apart, member) ? apart : together).push_back(member);
    if (apart.size() != wanted_apart.size()) {
        std::cerr << run::program_name() << " ci test: --apart names a member by its path in the workspace, each once\n";
        return 2;
    }
    auto split = ws::blocks(together, count);
    for (const auto& member : apart) split.push_back({member});
    if (const auto problem = ws::cover_problem(members, split); !problem.empty()) {
        std::cerr << run::program_name() << " ci test: the blocks are not the workspace: " << problem << '\n';
        return 2;
    }
    const std::string profile = options.value("profile").value_or("dev");
    std::println("{} members in {} blocks (the workspace less {} excluded)", members.size(), split.size(), excluded.size());
    std::vector<std::size_t> failed;
    for (std::size_t index = 0; index < split.size(); ++index) {
        std::vector<std::string> args{"test", "--profile", profile};
        for (const auto& member : split[index]) {
            args.push_back("-p");
            args.push_back(member);
        }
        std::println("== block {}/{}: {}", index + 1, split.size(), split[index].front() + " … " + split[index].back());
        std::cout.flush();  // before mcpp writes its own (synchronised with C's stdout)
        if (options.is_flag_set("list")) {
            for (const auto& member : split[index]) std::println("   {}", member);
            continue;
        }
        const auto ran = mlibs::devtools::run::program(root, "mcpp", args, {.shown = true});
        if (!ran || ran->status != 0) {
            failed.push_back(index + 1);
            std::println("== block {}/{} failed{}", index + 1, split.size(), ran ? "" : ": " + ran.error());
        }
    }
    if (options.is_flag_set("list")) return 0;
    if (!failed.empty()) {
        std::string named;
        for (const auto block : failed) named += std::format("{}{}", named.empty() ? "" : ", ", block);
        std::println("blocks result FAILED: block {} of {}", named, split.size());
        return 1;
    }
    std::println("blocks result ok: {} blocks\nworkspace result ok", split.size());
    return 0;
}

int ci_lanes(const cmd::ParsedArgs& given, std::string_view command, const fs::path& root);

int ci(const cmd::ParsedArgs& options, const fs::path& root) {
    if (!options.has_subcommand()) {
        std::cerr << "usage: " << run::program_name() << " ci [--json] run ID | log FILE [--jobs FILE] | plan [--lanes S] [--commit REV] | request SELECTION… | test [--blocks N] [--exclude P]… [--profile P] [--list]\n";
        return 2;
    }
    if (options.subcommand_name() == "test") return blocks_test(options.subcommand()->get(), root);
    if (options.subcommand_name() == "plan" || options.subcommand_name() == "request")
        return ci_lanes(options.subcommand()->get(), options.subcommand_name(), root);
    const std::string status_name = options.value("status").value_or(".agents/docs/STATUS.md");
    const auto status = mcpplibs::os::fs::read(options.value("status") ? mcpplibs::os::fs::from_utf8(status_name) : root / ".agents/docs/STATUS.md");
    if (!status) {
        std::cerr << std::format("{} ci: cannot read the red list at {} (--status names it)\n", run::program_name(), status_name);
        return 2;
    }
    const auto reds = rec::read_red_list(*status);
    const cmd::ParsedArgs& sub = options.subcommand()->get();
    std::string run, log;
    json jobs;
    if (options.subcommand_name() == "run") {
        run = sub.positional(0);
        auto listed = gh({"run", "view", run, "--json", "jobs"});
        if (!listed) {
            std::cerr << run::program_name() << " ci: " << listed.error() << '\n';
            return 2;
        }
        jobs = json::parse(*listed, nullptr, false);
        auto failed = gh({"run", "view", run, "--log-failed"});
        if (!failed) {
            std::cerr << run::program_name() << " ci: " << failed.error() << '\n';
            return 2;
        }
        log = std::move(*failed);
    } else {
        run = sub.positional(0);
        auto read = mcpplibs::os::fs::read(mcpplibs::os::fs::from_utf8(run));
        if (!read) {
            std::cerr << std::format("{} ci: cannot read {}\n", run::program_name(), run);
            return 2;
        }
        log = std::move(*read);
        if (auto file = sub.value("jobs")) {
            auto text = mcpplibs::os::fs::read(mcpplibs::os::fs::from_utf8(*file));
            if (!text) {
                std::cerr << std::format("{} ci: cannot read {}\n", run::program_name(), *file);
                return 2;
            }
            jobs = json::parse(*text, nullptr, false);
        }
    }
    auto rows = rec::read_log(log);
    if (jobs.is_object()) conclude(rows, jobs);
    const auto report = reconcile(run, std::move(rows), reds, root);
    if (options.is_flag_set("json")) std::cout << as_json(report).dump(2) << '\n';
    else print_text(report, std::cout);
    return report.fresh > 0 ? 1 : 0;
}

// `git ARGS…` in the workspace: its output.
std::expected<std::string, std::string> git_text(const fs::path& root, std::vector<std::string> args) {
    const auto program = mcpplibs::os::env::find_executable("git");
    if (!program) return std::unexpected("`git` is not on PATH");
    mcpplibs::os::process::spawn_options options;
    options.program = *program;
    options.args = {"-C", mcpplibs::os::fs::utf8(root)};
    options.args.insert(options.args.end(), args.begin(), args.end());
    auto ran = mcpplibs::os::process::run(std::move(options));
    if (!ran) return std::unexpected(std::format("git did not start: {}", ran.error().message()));
    if (ran->status.shell_code() != 0) return std::unexpected(std::format("git {}: {}", args.front(), ran->err));
    return std::move(ran->out);
}

// `git ARGS…` in the workspace: its output's lines.
std::expected<std::vector<std::string>, std::string> git_lines(const fs::path& root, std::vector<std::string> args) {
    auto text = git_text(root, std::move(args));
    if (!text) return std::unexpected(text.error());
    std::vector<std::string> lines;
    for (const auto part : std::views::split(std::string_view(*text), '\n'))
        if (!std::string_view(part.begin(), part.end()).empty()) lines.emplace_back(part.begin(), part.end());
    return lines;
}

// What a request lacks of this machine's own record (D-406), a line each; empty: nothing.
std::string unchecked(const fs::path& root, const lanes::Before& before) {
    if (before.steps.empty()) return {};
    const auto tree = preflight::tree(root);
    if (!tree) return std::format("  {}\n", tree.error());
    const auto record = preflight::recorded(root);
    if (!record) return std::format("  {}\n", record.error());
    std::string out;
    for (const std::string& line : preflight::lacking(*record, *tree, before.steps)) out += std::format("  {}\n", line);
    return out;
}

// ci plan | request (D-254): which of CI's lanes a run tests, from .github/ci.lanes.xdef.json.
int ci_lanes(const cmd::ParsedArgs& given, std::string_view command, const fs::path& root) {
    const auto text = mcpplibs::os::fs::read(root / ".github/ci.lanes.xdef.json");
    if (!text) {
        std::cerr << run::program_name() << " ci: cannot read .github/ci.lanes.xdef.json (the lanes' catalogue)\n";
        return 2;
    }
    const auto catalogue = lanes::read(*text);
    if (!catalogue) {
        std::cerr << std::format("{} ci: .github/ci.lanes.xdef.json: {}\n", run::program_name(), catalogue.error());
        return 2;
    }
    const bool request = command == "request";
    std::string selection, message;
    if (request) {
        for (std::size_t index = 0; index < given.positional_count(); ++index) selection += std::format("{} ", given.positional(index));
    } else {
        selection = given.value("lanes").value_or("");
        auto read = git_text(root, {"log", "-1", "--format=%B", given.value("commit").value_or("HEAD")});
        if (!read) {
            std::cerr << std::format("{} ci plan: the commit's message: {}\n", run::program_name(), read.error());
            return 2;
        }
        message = std::move(*read);
    }
    const std::string event = request ? "request" : given.value("event").value_or("pull_request");
    const auto planned = lanes::plan(*catalogue, event, selection, message);
    if (!planned) {
        std::cerr << std::format("{} ci {}: {}\n", run::program_name(), command, planned.error());
        return 2;
    }
    const std::string described = lanes::describe(*catalogue, *planned);
    std::cout << described;
    const auto append = [](const std::string& path, const std::string& content) {
        return mcpplibs::os::fs::append(mcpplibs::os::fs::from_utf8(path), content).has_value();
    };
    std::string outputs = lanes::outputs(*catalogue, *planned);
    // The split lane's rows: one per repository an export writes (system.repos.xdef.ts, design 2026-12-17 SP7), or
    // those the selection names (`split:omui`).
    if (const auto table = mlibs::devtools::repos::read(root); table && *table) {
        const auto exported = (**table).exported();
        const auto named = planned->only.find("split");
        std::string names;
        for (const auto& name : exported)
            if (named == planned->only.end() || std::ranges::contains(named->second, name))
                names += std::format("{}\"{}\"", names.empty() ? "" : ",", name);
        if (named != planned->only.end())
            for (const auto& name : named->second)
                if (!std::ranges::contains(exported, name)) {
                    std::cerr << std::format("{} ci {}: `split:{}`: no repository of that name is exported (system.repos.xdef.ts)\n",
                                             run::program_name(), command, name);
                    return 2;
                }
        outputs += std::format("repositories=[{}]\n", names);
    }
    if (const auto output = given.value("github-output"); output && !append(std::string(*output), outputs)) {
        std::cerr << run::program_name() << " ci plan: cannot write the step's outputs\n";
        return 2;
    }
    if (const auto summary = given.value("summary"); summary) append(std::string(*summary), described);
    if (!request && !given.is_flag_set("dispatch")) return 0;
    if (request && planned->minutes >= catalogue->before.minutes)
        if (const auto refused = unchecked(root, catalogue->before); !refused.empty()) {
            std::cerr << std::format("{} ci request: {} runner minutes are asked for and this machine has not checked what they would test:\n{}  run: {}\n",
                                     run::program_name(), planned->minutes, refused, catalogue->before.run);
            return 2;
        }
    std::string ref(given.value("ref").value_or(""));
    if (ref.empty()) {
        const auto branch = git_lines(root, {"rev-parse", "--abbrev-ref", "HEAD"});
        if (branch && !branch->empty() && branch->front() != "HEAD") ref = branch->front();
    }
    if (ref.empty() && (!planned->requested.empty() || !planned->workflows.empty())) {
        std::cerr << run::program_name() << " ci: no branch to request the runs on (--ref names it)\n";
        return 2;
    }
    int failed = 0;
    const auto run = [&](std::vector<std::string> args, std::string_view what) {
        auto ran = gh(std::move(args));
        if (ran) {
            std::cout << std::format("requested {} on {}\n", what, ref);
        } else {
            std::cerr << std::format("{} ci: requesting {}: {}\n", run::program_name(), what, ran.error());
            ++failed;
        }
    };
    if (!planned->requested.empty()) {
        std::string names;
        for (const auto& name : planned->requested) {
            const auto named = planned->only.find(name);
            if (named == planned->only.end()) names += (names.empty() ? "" : " ") + name;
            else for (const auto& row : named->second) names += std::format("{}{}:{}", names.empty() ? "" : " ", name, row);
        }
        run({"workflow", "run", "ci.yml", "--ref", ref, "-f", "lanes=" + names}, std::format("ci.yml ({})", names));
    }
    for (const auto& workflow : planned->workflows) run({"workflow", "run", workflow, "--ref", ref}, workflow);
    return failed > 0 ? 1 : 0;
}

// The LLVM CI's rows build with, as .github/workflows/ci.yml names it ("llvm@23.1.3").
std::string ci_llvm(const fs::path& root) {
    const auto text = mcpplibs::os::fs::read(root / ".github/workflows/ci.yml");
    if (!text) return {};
    const auto at = text->find("llvm@");
    if (at == std::string::npos) return {};
    auto end = at + 5;
    while (end < text->size() && (std::isdigit(static_cast<unsigned char>((*text)[end])) || (*text)[end] == '.')) ++end;
    return text->substr(at, end - at);
}

int llvm(const cmd::ParsedArgs& options, const fs::path& root) {
    const auto manifest = mcpplibs::os::fs::read(root / "mcpp.toml");
    if (!manifest) {
        std::cerr << run::program_name() << " llvm: no mcpp.toml in the workspace (--root names it)\n";
        return 2;
    }
    const auto paths = ws::listed(*manifest);
    const auto inherited = ws::inherited(*manifest);
    std::vector<ws::Member> all;
    for (const auto& path : paths) {
        const auto own = mcpplibs::os::fs::read(root / mcpplibs::os::fs::from_utf8(path) / "mcpp.toml");
        all.push_back({path, own ? ws::uses_of(path, *own, paths, inherited) : std::vector<std::string>{}});
    }
    std::vector<std::string> chosen = options.option_or_empty("package").values;
    for (auto& path : chosen)
        while (path.ends_with('/')) path.pop_back();
    for (const auto& path : chosen)
        if (!std::ranges::contains(paths, path)) {
            std::cerr << std::format("{} llvm: `{}` is not a workspace member (a path as mcpp.toml lists it)\n", run::program_name(), path);
            return 2;
        }
    if (chosen.empty()) {
        const std::string since = options.value("since").value_or("@{upstream}");
        auto changed = git_lines(root, {"diff", "--name-only", since});
        if (!changed) {
            std::cerr << run::program_name() << " llvm: " << changed.error() << " (--since REF names the change's base)\n";
            return 2;
        }
        auto fresh = git_lines(root, {"ls-files", "--others", "--exclude-standard"});
        if (fresh) changed->insert(changed->end(), fresh->begin(), fresh->end());
        for (const auto& file : *changed) {
            const auto owner = ws::owner_of(file, all);
            if (!owner.empty() && !std::ranges::contains(chosen, owner)) chosen.push_back(owner);
        }
        if (chosen.empty()) {
            std::cout << std::format("nothing to compile: no member's files differ from {}\n", since);
            return 0;
        }
    }
    const auto picked = options.is_flag_set("no-consumers") ? chosen : ws::with_consumers(chosen, all);
    const std::string toolchain = options.value("toolchain").value_or(ci_llvm(root));
    if (toolchain.empty()) {
        std::cerr << run::program_name() << " llvm: CI's LLVM not found in .github/workflows/ci.yml (--toolchain names one)\n";
        return 2;
    }
    std::vector<std::string> args{"test", "--toolchain", toolchain, "--profile", options.value("profile").value_or("ci"), "--no-run"};
    for (const auto& path : picked) args.insert(args.end(), {"-p", path});
    std::cout << std::format("{} member(s) changed, {} with their direct consumers; {}\n", chosen.size(), picked.size(), toolchain);
    for (const auto& path : picked) std::cout << "  " << path << (std::ranges::contains(chosen, path) ? "" : "  (consumer)") << '\n';
    std::string shown = std::format("{} govern -- mcpp", run::program_name());
    for (const auto& arg : args) shown += " " + arg;
    std::cout << shown << '\n';
    if (options.is_flag_set("dry")) return 0;
    // Within 90% of the machine (AGENTS §5).
    namespace held = mlibs::devtools::govern;
    held::Options given{.jobs = mlibs::devtools::run::share_of_machine(), .cwd = root};
    given.command = {"mcpp"};
    given.command.insert(given.command.end(), args.begin(), args.end());
    const auto status = held::run(given);
    if (!status) {
        std::cerr << run::program_name() << " llvm: " << status.error() << '\n';
        return 2;
    }
    return *status;
}

int govern(const cmd::ParsedArgs& options) {
    namespace held = mlibs::devtools::govern;
    held::Options given;
    const auto number = [](std::string_view text, auto& value) {
        const auto [end, failed] = std::from_chars(text.data(), text.data() + text.size(), value);
        return failed == std::errc{} && end == text.data() + text.size();
    };
    given.jobs = mlibs::devtools::run::share_of_machine();
    if (const auto jobs = options.value("jobs"); jobs && (!number(*jobs, given.jobs) || given.jobs < 1)) {
        std::cerr << run::program_name() << " govern: --jobs takes a count of at least 1\n";
        return 2;
    }
    given.low_priority = !options.is_flag_set("normal-priority");
    if (const auto floor = options.value("memory-floor"); floor && (!number(*floor, given.memory_floor) || given.memory_floor < 0 || given.memory_floor >= 1)) {
        std::cerr << run::program_name() << " govern: --memory-floor takes a share in [0, 1)\n";
        return 2;
    }
    if (const auto every = options.value("interval")) {
        std::int64_t milliseconds = 0;
        if (!number(*every, milliseconds) || milliseconds < 10) {
            std::cerr << run::program_name() << " govern: --interval takes milliseconds, at least 10\n";
            return 2;
        }
        given.interval = std::chrono::milliseconds(milliseconds);
    }
    for (std::size_t index = 0; index < options.positional_count(); ++index) given.command.push_back(options.positional(index));
    const auto status = held::run(given);
    if (!status) {
        std::cerr << run::program_name() << " govern: " << status.error() << '\n';
        return 127;
    }
    return *status;
}

int incremental(const cmd::ParsedArgs& options) {
    namespace check = mlibs::devtools::incremental;
    check::Options given;
    given.packages = options.option_or_empty("package").values;
    given.workspace = options.is_flag_set("workspace");
    given.excluded = options.option_or_empty("exclude").values;
    if (given.workspace == !given.packages.empty()) {
        std::cerr << run::program_name() << " incremental: either --workspace or -p MEMBER …\n";
        return 2;
    }
    if (!given.excluded.empty() && !given.workspace) {
        std::cerr << run::program_name() << " incremental: --exclude goes with --workspace\n";
        return 2;
    }
    given.profile = options.value("profile").value_or("dev");
    given.toolchain = options.value("toolchain").value_or("");
    given.locked = options.is_flag_set("locked");
    if (const auto report = options.value("report")) given.report = mcpplibs::os::fs::from_utf8(*report);
    const auto mcpp = mcpplibs::os::env::get("MCPP");
    if (mcpp && !mcpp->empty()) given.mcpp = mcpplibs::os::fs::from_utf8(*mcpp);
    else if (const auto found = mcpplibs::os::env::find_executable("mcpp")) given.mcpp = *found;
    else {
        std::cerr << run::program_name() << " incremental: `mcpp` is not on PATH (MCPP names it)\n";
        return 2;
    }
    return check::check(given, std::cout, std::cerr) ? 0 : 1;
}

int surface(const cmd::ParsedArgs& options, const fs::path& root) {
    const auto members = options.option_or_empty("package").values;
    if (members.empty()) {
        std::cerr << run::program_name() << " api: -p MEMBER … (a path as the workspace lists it)\n";
        return 2;
    }
    int differs = 0;
    for (const std::string& member : members) {
        const fs::path directory = root / mcpplibs::os::fs::from_utf8(member);
        const auto manifest = mcpplibs::os::fs::read(directory / "mcpp.toml");
        if (!manifest) {
            std::cerr << std::format("{} api: no mcpp.toml in {}\n", run::program_name(), member);
            return 2;
        }
        const std::string now = mlibs::devtools::api::surface(directory, mlibs::devtools::api::interface_globs(*manifest));
        const fs::path file = directory / "api.omui.txt";
        if (options.is_flag_set("check")) {
            if (mcpplibs::os::fs::read(file) != now) {
                std::cerr << std::format("{}: api.omui.txt is not its surface now ({} api -p {} --write)\n", member, run::program_name(), member);
                ++differs;
            }
        } else if (options.is_flag_set("write")) {
            (void)mcpplibs::os::fs::write(file, now);
            std::cout << std::format("wrote {}/api.omui.txt ({} lines)\n", member, std::ranges::count(now, '\n'));
        } else {
            std::cout << now;
        }
    }
    return differs ? 1 : 0;
}

int lint(const cmd::ParsedArgs& options, const fs::path& root) {
    namespace lint = mlibs::devtools::lint;
    if (options.is_flag_set("list")) {
        for (const auto& rule : lint::rules()) std::cout << std::format("  {:14} {}\n", rule.name, rule.summary);
        return 0;
    }
    if (options.is_flag_set("self-test")) {
        std::error_code error;
        const fs::path scratch = fs::temp_directory_path(error) / std::format("devtools-lint-{}", std::chrono::steady_clock::now().time_since_epoch().count());
        const int failed = lint::self_test(root, scratch, std::cout);
        fs::remove_all(scratch, error);
        return failed ? 1 : 0;
    }
    std::vector<lint::Spent> spent;
    const auto problems = lint::run(root, options.option_or_empty("rule").values, options.is_flag_set("times") ? &spent : nullptr);
    // A known duplicate is said before the problems and not counted: the change it names removes it.
    for (const auto& problem : problems)
        if (!problem.counts()) std::cout << problem.text() << '\n';
    for (const auto& problem : problems)
        if (problem.counts()) std::cout << problem.text() << '\n';
    for (const auto& [part, time] : spent) std::cout << std::format("  {:22} {:8.2f} s\n", part, time.count());
    const auto counted = std::ranges::count_if(problems, [](const lint::Problem& problem) { return problem.counts(); });
    std::cout << std::format("lint: {} problem(s)\n", counted);
    return counted == 0 ? 0 : 1;
}

int lead_command(const cmd::ParsedArgs& options, const fs::path& root) {
    namespace lead = mlibs::devtools::lead;
    if (options.subcommand_name() == "check") {
        const auto found = lead::problems(root);
        for (const auto& [where, what] : found) std::cout << std::format("[lead] {}: {}\n", where, what);
        return found.empty() ? 0 : 1;
    }
    const cmd::ParsedArgs& sub = options.has_subcommand() ? options.subcommand()->get() : options;
    if (options.subcommand_name() == "sample") {
        int round = 0;
        const std::string round_text = sub.value("round").value_or("");
        const auto [end, failed] = std::from_chars(round_text.data(), round_text.data() + round_text.size(), round);
        if (failed != std::errc{} || end != round_text.data() + round_text.size() || !sub.value("series") || !sub.value("out")) {
            std::cerr << run::program_name() << " lead sample: --series NAME --round K --out FILE -- COMMAND…\n";
            return 2;
        }
        mcpplibs::os::process::spawn_options run;
        run.program = sub.positional(0);
        for (std::size_t index = 1; index < sub.positional_count(); ++index) run.args.push_back(sub.positional(index));
        auto done = mcpplibs::os::process::run(std::move(run));
        if (!done) {
            std::cerr << std::format("{} lead sample: {} did not start: {}\n", run::program_name(), sub.positional(0), done.error().message());
            return 127;
        }
        if (done->status.shell_code() != 0) {
            std::cerr << done->err;
            return done->status.shell_code();
        }
        const std::string series = *sub.value("series");
        const auto records = lead::samples(done->out, series, sub.value("series-field").value_or(""), sub.value("key").value_or(""), round);
        if (records.empty()) {
            std::cerr << std::format("{} lead sample: {} printed no JSON line\n", run::program_name(), series);
            return 1;
        }
        return lead::append(fs::path(*sub.value("out")), records) ? 0 : 2;
    }
    const fs::path ledger = root / lead::ledger_path;
    if (options.subcommand_name() == "verdict") {
        std::vector<std::string> skipped;
        const auto judged =
            lead::verdicts_of(root, fs::path(sub.positional(0)), lead::context_here(root), skipped);
        if (!judged) {
            std::cerr << run::program_name() << " lead verdict: " << judged.error() << '\n';
            return 2;
        }
        for (const auto& id : skipped) std::cerr << std::format("{} lead verdict: {}: no paired samples\n", run::program_name(), id);
        std::vector<std::string> records;
        for (const auto& verdict : *judged) {
            std::cout << verdict.said << '\n';
            records.push_back(verdict.record);
        }
        return sub.is_flag_set("dry-run") || lead::append(ledger, records) ? 0 : 2;
    }
    if (options.subcommand_name() == "capability") {
        std::vector<std::string> names, supports;
        for (const auto& item : sub.option_or_empty("competitor").values) {
            const auto equals = item.find('=');
            const std::string support = equals == std::string::npos ? std::string{} : item.substr(equals + 1);
            if (!std::ranges::contains(lead::supports, std::string_view(support))) {
                std::cerr << std::format("{} lead capability: {}: support is one of none, partial, app-defined, full\n", run::program_name(), item);
                return 2;
            }
            names.push_back(item.substr(0, equals));
            supports.push_back(support);
        }
        const std::string test = sub.value("test").value_or("");
        if (names.empty() || !sub.value("project") || !sub.value("feature") || !sub.value("about") || test.empty()) {
            std::cerr << run::program_name() << " lead capability: --project P --feature F --about TEXT --test PATH --competitor NAME=SUPPORT…\n";
            return 2;
        }
        if (!fs::exists(root / test)) {
            std::cerr << std::format("{} lead capability: {} does not exist\n", run::program_name(), test);
            return 2;
        }
        auto competitors = nlohmann::ordered_json::array();
        for (std::size_t at = 0; at < names.size(); ++at) competitors.push_back({{"name", names[at]}, {"support", supports[at]}});
        const auto made = lead::context_here(root);
        const nlohmann::ordered_json record{{"kind", "capability"},     {"date", made.date},         {"project", *sub.value("project")},
                                            {"feature", *sub.value("feature")}, {"about", *sub.value("about")}, {"test", test},
                                            {"competitors", competitors}, {"verdict", lead::capability_verdict(supports)}, {"commit", made.commit}};
        std::cout << record.dump() << '\n';
        return lead::append(ledger, std::vector{record.dump()}) ? 0 : 2;
    }
    if (options.subcommand_name() != "docs") {
        std::cerr << "usage: " << run::program_name() << " lead sample … | verdict SAMPLES | capability … | docs | check\n";
        return 2;
    }
    const auto written = lead::write_pages(root);
    if (!written) {
        std::cerr << run::program_name() << " lead docs: " << written.error() << '\n';
        return 2;
    }
    for (const auto& path : *written) std::cout << std::format("wrote {}\n", path);
    return 0;
}

int docs(const cmd::ParsedArgs& options, const fs::path& root) {
    const auto inventory = mlibs::devtools::docs::read(root);
    if (!inventory) {
        std::cerr << run::program_name() << " docs: " << inventory.error() << '\n';
        return 2;
    }
    const auto reference = mlibs::devtools::docs::reference_of(root);
    if (!reference) {
        std::cerr << run::program_name() << " docs: " << reference.error() << '\n';
        return 2;
    }
    int stale = 0;
    for (const std::string_view language : {"en", "zh"})
        for (const std::string_view page : {"maturity", "experimental", "reference"}) {
            const std::string written = page == "maturity"     ? mlibs::devtools::docs::maturity_page(*inventory, language)
                                        : page == "experimental" ? mlibs::devtools::docs::experimental_page(*inventory, language)
                                                                 : mlibs::devtools::docs::reference_page(*reference, language);
            const std::string where = std::format("docs/{}/{}.md", language, page);
            const fs::path target = root / mcpplibs::os::fs::from_utf8(where);
            if (mcpplibs::os::fs::read(target) == written) continue;
            if (options.is_flag_set("check")) {
                std::cerr << std::format("{} docs: {} is not current ({} docs)\n", run::program_name(), where, run::program_name());
                ++stale;
                continue;
            }
            (void)mcpplibs::os::fs::write(target, written);
            std::cout << std::format("wrote {}\n", where);
        }
    return stale ? 1 : 0;
}

int closure(const cmd::ParsedArgs& options, const fs::path& root) {
    const auto report = mlibs::devtools::closure::check(root);
    if (!report) {
        std::cerr << run::program_name() << " closure: " << report.error() << '\n';
        return 2;
    }
    int stale = 0;
    for (const std::string_view language : {"en", "zh"}) {
        const std::string written = mlibs::devtools::closure::page(*report, language);
        const std::string where = std::format("docs/{}/closure.md", language);
        const fs::path target = root / mcpplibs::os::fs::from_utf8(where);
        if (mcpplibs::os::fs::read(target) == written) continue;
        if (options.is_flag_set("check")) {
            std::cerr << std::format("{} closure: {} is not current ({} closure)\n", run::program_name(), where, run::program_name());
            ++stale;
            continue;
        }
        (void)mcpplibs::os::fs::write(target, written);
        std::cout << std::format("wrote {}\n", where);
    }
    std::cout << std::format("closure: {} passed, {} owed\n", report->passed(), report->owed());
    if (options.is_flag_set("gate") && report->owed() > 0) return 1;
    return stale ? 1 : 0;
}

// `rename FROM TO [--write]`: an internal code name renamed everywhere it is a word (D-208).
int rename_command(const cmd::ParsedArgs& asked, const fs::path& root) {
    const std::string from(asked.positional(0)), to(asked.positional(1));
    auto planned = mlibs::devtools::rename::plan(root, from, to);
    if (!planned) {
        std::cerr << run::program_name() << " rename: " << planned.error() << '\n';
        return 2;
    }
    std::size_t words = 0;
    for (const auto& [path, count] : planned->edits) {
        std::println("{:>5}  {}", count, path);
        words += count;
    }
    for (const auto& [path, moved] : planned->moves) std::println("moves  {} → {}", path, moved);
    std::println("{} → {}: {} words in {} files, {} paths moved{}", from, to, words, planned->edits.size(), planned->moves.size(), asked.is_flag_set("write") ? "" : " (nothing written: --write)");
    if (!asked.is_flag_set("write")) return 0;
    if (auto applied = mlibs::devtools::rename::apply(root, *planned, from, to); !applied) {
        std::cerr << run::program_name() << " rename: " << applied.error() << '\n';
        return 1;
    }
    std::println("written; next: {} lint, then build what moved", run::program_name());
    return 0;
}

// `consumer PROBE`: an out-of-tree consumer probe built and run as a user's.
int consumer_command(const cmd::ParsedArgs& given, const fs::path& root) {
    mlibs::devtools::consumer::Options options;
    if (const auto output = given.value("output")) options.output = fs::absolute(mcpplibs::os::fs::from_utf8(*output));
    options.keep_project = given.is_flag_set("keep-project");
    options.web = given.is_flag_set("web");
    if (const auto openas = given.value("openas-package")) options.openas = fs::absolute(mcpplibs::os::fs::from_utf8(*openas));
    return mlibs::devtools::consumer::probe(root, given.positional(0), options);
}

// `lower`: the repositories below this one checked out beside it, each at the commit its manifests take.
int lower_command(const fs::path& root) {
    const auto checked = mlibs::devtools::repos::lower(root);
    if (!checked) {
        std::cerr << run::program_name() << " lower: " << checked.error() << '\n';
        return 1;
    }
    for (const auto& one : *checked) {
        std::println("  {:<9} {} ../{}: {}", one.directory, one.revision.substr(0, 12), one.directory, one.state);
        for (const auto& other : one.also) std::println("  {:<9} also taken by {} (the first commit is checked out)", "", other);
    }
    if (checked->empty()) std::println("no repository below this one (no dependency by git)");
    return 0;
}

// `gpu [-- COMMAND…]`: a device for the GPU tests, its variables written or a command run with them.
int gpu_command(const cmd::ParsedArgs& given) {
    namespace device = mlibs::devtools::gpu;
    const auto prepared = device::prepare(given.is_flag_set("real") ? device::Device::real : device::Device::software);
    if (!prepared) {
        std::cerr << run::program_name() << " gpu: " << prepared.error() << '\n';
        return 1;
    }
    for (const auto& line : prepared->said) std::cout << "gpu: " << line << '\n';
    if (given.positional_count() == 0) {
        const auto github = mcpplibs::os::env::get("GITHUB_ENV");
        std::string added;
        for (const auto& [name, value] : prepared->variables) {
            std::cout << std::format("gpu: {}={}\n", name, value);
            added += std::format("{}={}\n", name, value);
        }
        return github && !mcpplibs::os::fs::append(mcpplibs::os::fs::from_utf8(*github), added) ? 2 : 0;
    }
    mcpplibs::os::process::spawn_options run;
    run.program = given.positional(0);
    for (std::size_t index = 1; index < given.positional_count(); ++index) run.args.push_back(given.positional(index));
    run.out = run.err = mcpplibs::os::process::stdio::inherit;  // it becomes this program
    for (const auto& [name, value] : prepared->variables) run.env.emplace_back(name, value);
    // A command run here on the software device makes no window either (CI's rows set this themselves).
    if (!mcpplibs::os::is_macos && !mcpplibs::os::env::get("SDL_VIDEO_DRIVER")) run.env.emplace_back("SDL_VIDEO_DRIVER", "offscreen");
    const auto failed = mcpplibs::os::process::exec(std::move(run));
    std::cerr << std::format("{} gpu: {} did not start: {}\n", run::program_name(), given.positional(0), failed ? std::string("returned") : failed.error().message());
    return 127;
}

}  // namespace

const fs::path& root() { return line_root(); }

namespace {

// `check size -p MEMBER`: a program's bytes, held to its budget when given.
int size_command(const cmd::ParsedArgs& given, const fs::path& root) {
    if (!given.value("package")) {
        std::cerr << run::program_name() << " check size: -p MEMBER\n";
        return 2;
    }
    return mlibs::devtools::size::size(root, {.package = *given.value("package"),
                                              .json = mcpplibs::os::fs::from_utf8(given.value("json").value_or("")),
                                              .markdown = mcpplibs::os::fs::from_utf8(given.value("markdown").value_or("")),
                                              .budget = mcpplibs::os::fs::from_utf8(given.value("budget").value_or("")),
                                              .native = given.is_flag_set("native")});
}

}  // namespace

std::vector<Command> generic() {
    using cmd::Arg, cmd::Option;
    std::vector<Command> out;
    out.push_back({.app = cmd::App("size")
        .description("A package's WebAssembly bytes as a release ships them (or, --native, this machine's program as dist builds it), by owner; held to a budget when given")
        .option(Option("native").help("this machine's program in the size profile (dist's code, its symbols kept), not the Web's"))
        .option(Option("package").short_name('p').takes_value().value_name("MEMBER").help("the program's package"))
        .option(Option("json").takes_value().value_name("FILE").help("the report (default: target/<package>.wasm-size.json)"))
        .option(Option("markdown").takes_value().value_name("FILE").help("the report as a table"))
        .option(Option("budget").takes_value().value_name("FILE").help("its budgets (<name>.budget.xdef.json)"))
                       .action([](const cmd::ParsedArgs& given) { return size_command(given, root()); }), .group = "check", .group_description = "The acceptance steps: each builds what it needs, runs it and holds the result"});
    out.push_back({.app = cmd::App("ci")
            .description("A CI run read row by row and set against STATUS's red list (exit 1 when a failure is new)")
            .option(Option("status").takes_value().value_name("FILE").help("the red list (default: .agents/docs/STATUS.md)"))
            .option(Option("json").help("the report as JSON"))
            .subcommand(cmd::App("run")
                            .description("Read a run from GitHub (gh run view: its jobs and its failed jobs' logs)")
                            .arg(Arg("id").required().help("the run's number")))
            .subcommand(cmd::App("log")
                            .description("Read a saved log (gh run view RUN --log-failed > FILE)")
                            .arg(Arg("file").required().help("the log"))
                            .option(Option("jobs").takes_value().value_name("FILE").help("the run's jobs (gh run view RUN --json jobs)")))
            .subcommand(cmd::App("plan")
                            .description("Which of CI's lanes a run tests and which it requests (.github/ci.lanes.xdef.json, D-254); by default, what pushing HEAD to a pull request runs")
                            .option(Option("event").takes_value().value_name("EVENT").help("pull_request (default), workflow_dispatch, push or schedule"))
                            .option(Option("lanes").takes_value().value_name("SELECTION").help("the lanes the run is given: lanes and groups, -name takes one away, none"))
                            .option(Option("commit").takes_value().value_name("REV").help("the commit whose `CI:` trailer names a pull request's lanes (default: HEAD)"))
                            .option(Option("dispatch").help("request what the plan requests (gh workflow run)"))
                            .option(Option("ref").takes_value().value_name("BRANCH").help("the branch requested runs run on (default: the current one)"))
                            .option(Option("github-output").takes_value().value_name("FILE").help("append the step's outputs: matrix, rows, each job's lane and the split's repositories"))
                            .option(Option("summary").takes_value().value_name("FILE").help("append the plan in Markdown")))
            .subcommand(cmd::App("request")
                            .description("Request lanes on GitHub (gh workflow run): ci.yml's as one run, each workflow its own; prints the runner minutes. A matrix is refused until this machine has checked the same tree (the catalogue's `before`, D-406)")
                            .option(Option("ref").takes_value().value_name("BRANCH").help("the branch (default: the current one)"))
                            .arg(Arg("selection").required().help("lanes and groups, -name takes one away (ci plan --lanes … says what they are)")))
            .subcommand(cmd::App("test")
                            .description("The workspace's tests as several `mcpp test`s, one a block of members (RC0.10: a failure's report and the disk a build takes held to a block; mcpp#945, which stopped the whole run, fixed in 2026.11.17.2): the blocks are checked to be the members each once; every block runs; `workspace result ok` when all pass")
                            .option(Option("blocks").takes_value().value_name("N").help("how many (default: 12)"))
                            .option(Option("exclude").takes_value().multiple().value_name("PACKAGE").help("a member left out, by its package's name or path"))
                            .option(Option("apart").takes_value().multiple().value_name("MEMBER").help("a member that is a block of its own, by its path"))
                            .option(Option("profile").takes_value().value_name("P").help("the build profile (default: dev)"))
                            .option(Option("list").help("say the blocks; run nothing")))
                       .action([](const cmd::ParsedArgs& given) { return ci(given, root()); })});
    out.push_back({.app = cmd::App("govern")
            .description("Run a command within 90% of this machine: MCPP_JOBS, at most that many of its compilers and linkers at once, fewer while memory is short, at low priority (AGENTS §5)")
            .option(Option("jobs").takes_value().value_name("N").help("how many may run at once (default: 90% of the cores and of the memory at 2.25 GB a compile)"))
            .option(Option("normal-priority").help("not under ionice and nice"))
            .option(Option("memory-floor").takes_value().value_name("SHARE").help("under this share of the memory available, fewer (default: 0.10)"))
            .option(Option("interval").takes_value().value_name("MS").help("how often it looks (default: 250)"))
            .arg(Arg("command").required().help("after --: the command and its arguments"))
                       .action([](const cmd::ParsedArgs& given) { return govern(given); })});
    out.push_back({.app = cmd::App("incremental")
            .description("Build twice: the second, unchanged, must leave every compilation output untouched (exit 1 when one changed)")
            .option(Option("package").short_name('p').takes_value().multiple().value_name("MEMBER").help("these members"))
            .option(Option("workspace").help("the whole workspace"))
            .option(Option("exclude").takes_value().multiple().value_name("MEMBER").help("not this one (with --workspace)"))
            .option(Option("profile").takes_value().value_name("P").help("default: dev"))
            .option(Option("toolchain").takes_value().value_name("T").help("default: mcpp's"))
            .option(Option("locked").help("mcpp's --locked"))
            .option(Option("report").takes_value().value_name("FILE").help("default: target/incremental.report.xdef.json"))
                       .action([](const cmd::ParsedArgs& given) { return incremental(given); })});
    out.push_back({.app = cmd::App("rename")
            .description("An internal code name renamed everywhere it is a word (D-208): packages, modules, namespaces, programs, paths, docs; .agents/ kept")
            .arg(cmd::Arg("from").required().help("the code name now (meng)"))
            .arg(cmd::Arg("to").required().help("the new one"))
            .option(Option("write").help("carry it out (else: what would change)"))
                       .action([](const cmd::ParsedArgs& given) { return rename_command(given, root()); })});
    out.push_back({.app = cmd::App("api")
            .description("A package's exported surface, as its interface units declare it: printed, written to api.omui.txt, or checked against it")
            .option(Option("package").short_name('p').takes_value().multiple().value_name("MEMBER").help("the members (paths as the workspace lists them)"))
            .option(Option("write").help("write each member's api.omui.txt"))
            .option(Option("check").help("exit 1 where a member's api.omui.txt is not its surface now"))
                       .action([](const cmd::ParsedArgs& given) { return surface(given, root()); })});
    out.push_back({.app = cmd::App("docs")
            .description("Write docs/{en,zh}/maturity.md, experimental.md and reference.md: every package's label, the experimental READMEs, the catalogs and contracts (plan §6.3, D-145)")
            .option(Option("check").help("only say whether the pages are current (exit 1 when not)"))
                       .action([](const cmd::ParsedArgs& given) { return docs(given, root()); })});
    out.push_back({.app = cmd::App("closure")
            .description("Write docs/{en,zh}/closure.md: each project's closure checklist read from the tree (plan §5.1, gate 3)")
            .option(Option("check").help("only say whether the pages are current (exit 1 when not)"))
            .option(Option("gate").help("exit 1 while a project owes an item (the release gate)"))
                       .action([](const cmd::ParsedArgs& given) { return closure(given, root()); })});
    out.push_back({.app = cmd::App("llvm")
            .description("Compile what a change touches and its direct consumers, tests included, with CI's LLVM and profile (not run)")
            .option(Option("since").takes_value().value_name("REF").help("the change: files differing from REF, and new ones (default: @{upstream})"))
            .option(Option("package").short_name('p').takes_value().multiple().value_name("MEMBER").help("these members instead of the change's"))
            .option(Option("toolchain").takes_value().value_name("T").help("default: the LLVM of CI's rows (.github/workflows/ci.yml)"))
            .option(Option("profile").takes_value().value_name("P").help("default: ci"))
            .option(Option("no-consumers").help("only the members themselves"))
            .option(Option("dry").help("say what would be compiled, and how"))
                       .action([](const cmd::ParsedArgs& given) { return llvm(given, root()); })});
    out.push_back({.app = cmd::App("consumer")
            .description("An out-of-tree consumer probe: a fresh project built and run as a user's, what mcpp resolved and compiled audited")
            .arg(Arg("probe").required().help("hanim-core, hanim-api, hanim-play, omui-hanim, hanim-features or meng"))
            .option(Option("output").takes_value().value_name("FILE").help("the report (default under target/)"))
            .option(Option("keep-project").help("leave the fresh project in the temporary directory"))
            .option(Option("web").help("omui-hanim: on wasm32-emscripten too"))
            .option(Option("openas-package").takes_value().value_name("DIR").help("hanim-play: an unpacked OpenAS binary artifact in place of the published one"))
                       .action([](const cmd::ParsedArgs& given) { return consumer_command(given, root()); })});
    out.push_back({.app = cmd::App("lint")
            .description("The repository's rules, checked (exit 1 when a rule is broken)")
            .option(Option("rule").takes_value().multiple().value_name("NAME").help("only these rules"))
            .option(Option("list").help("the rules and what each checks"))
            .option(Option("self-test").help("each rule's violation planted in a tree of its own: caught, and by it alone"))
            .option(Option("times").help("how long each part of the run took (the tree read, each group of rules, the sources)"))
                       .action([](const cmd::ParsedArgs& given) { return lint(given, root()); })});
    out.push_back({.app = cmd::App("lower")
            .description("The repositories this one takes by git checked out beside it, each at its commit, and theirs in turn: what the lint reads (design 2026-12-17 §4.4)")
                       .action([](const cmd::ParsedArgs&) { return lower_command(root()); })});
    out.push_back({.app = cmd::App("gpu")
            .description("A GPU for the device tests: the variables written to $GITHUB_ENV (or printed), or a command run with them")
            .option(Option("real").help("this machine's NVIDIA GPU (Linux), not CI's software device"))
            .arg(Arg("command").help("after --: the command to run on the device"))
                       .action([](const cmd::ParsedArgs& given) { return gpu_command(given); })});
    out.push_back({.app = cmd::App("lead")
            .description("The lead ledger (D-135): samples, verdicts, capabilities, its pages and its check")
            .subcommand(cmd::App("sample")
                            .description("Run a benchmark; tag each JSON line it prints with the series, the round and the key; append the samples")
                            .option(Option("series").takes_value().value_name("NAME").help("the series (when the line names none)"))
                            .option(Option("series-field").takes_value().value_name("F").help("each line's series from this field"))
                            .option(Option("round").takes_value().value_name("K").help("the round"))
                            .option(Option("key").takes_value().value_name("KEY").help("the key, where the line has no scene"))
                            .option(Option("out").takes_value().value_name("FILE").help("the samples file"))
                            .arg(Arg("command").required().help("after --: the benchmark and its arguments")))
            .subcommand(cmd::App("verdict")
                            .description("Judge every measured metric by the samples; append one ledger line each")
                            .arg(Arg("samples").required().help("the samples file"))
                            .option(Option("dry-run").help("print the verdicts, write nothing")))
            .subcommand(cmd::App("capability")
                            .description("Record a capability against competitors (none | partial | app-defined | full)")
                            .option(Option("project").takes_value().value_name("P"))
                            .option(Option("feature").takes_value().value_name("F"))
                            .option(Option("about").takes_value().value_name("TEXT"))
                            .option(Option("test").takes_value().value_name("PATH").help("the test that shows it"))
                            .option(Option("competitor").takes_value().multiple().value_name("NAME=SUPPORT")))
            .subcommand(cmd::App("docs").description("Write docs/{en,zh}/lead.md and the evaluation summary from the ledger"))
            .subcommand(cmd::App("check").description("The signature features against the ledger (lint `lead`; exit 1 when one is wrong)"))
                       .action([](const cmd::ParsedArgs& given) { return lead_command(given, root()); })});
    return out;
}

int main(int argc, char** argv, std::string_view name, std::string_view description, std::vector<Command> commands) {
    run::name_program(name);
    // The top level in the order commands are given; a group where its first command is, made once.
    struct Entry {
        cmd::App app;
        std::string group;      // the group's name, for a group
        bool described = false;  // the group's description given (the first part's that gives one)
    };
    std::vector<Entry> entries;
    for (auto& command : commands) {
        if (command.group.empty()) {
            entries.push_back({.app = std::move(command.app)});
            continue;
        }
        auto found = std::ranges::find(entries, command.group, &Entry::group);
        if (found == entries.end()) {
            entries.push_back({.app = cmd::App(command.group), .group = command.group});
            found = std::prev(entries.end());
        }
        if (!command.group_description.empty() && !found->described) {
            static_cast<void>(found->app.description(command.group_description));
            found->described = true;
        }
        static_cast<void>(found->app.subcommand(std::move(command.app)));
    }
    cmd::App application = cmd::App(std::string(name))
                                .description(std::string(description))
                                .option(cmd::Option("root").takes_value().value_name("DIR").help("the workspace (default: here)"));
    for (auto& entry : entries) static_cast<void>(application.subcommand(std::move(entry.app)));
    // Each command's --agent-skill-doc, written from the tree (D-324): a toolkit's every subcommand for an agent.
    cmd::agent_skills::install_from_tree(application);
    cmd::Argv args(argv, argv + argc);
    auto parsed = application.parse_from(args);
    if (!parsed) {
        if (!parsed.error().is_error()) return 0;
        std::cerr << std::format("{}: {}\n", name, parsed.error().message);
        return 2;
    }
    if (const auto answered = application.answer_flags(*parsed)) return *answered;
    line_root() = mcpplibs::os::fs::from_utf8(parsed->value("root").value_or("."));
    return application.run(*parsed);
}

}  // namespace mlibs::devtools::program
