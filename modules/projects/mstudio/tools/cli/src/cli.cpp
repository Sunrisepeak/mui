// mstudio — Meng Studio's command line (D-294). Live Design's commands, over omui's:
//
//   mstudio design sync [--dir DIR]          the design's history carried into git as design/<branch>
//   mstudio design film [--out F] …          the design's history as a film (the application with the designer
//                                            makes the frames; the engine's video toolkit, `meng video`, encodes them)
//   mstudio agent <verb> <app> …             omui's agent command with the designer's catalog: design.* typed
//   mstudio mcp                              omui's MCP server with the designer's verbs as design_* tools
//
// Records out, one a line; exit 0 done, 1 failed (why, and the ways out), 2 arguments that make no request.
module mstudio.cli;

import std;
import mcpplibs.os;
import mlibs.project;
import omui.core;
import omui.cli;
import mstudio.designer;

namespace mstudio::cli {

namespace {

using omui::Value;

// The designer's catalog, as omui's command line and MCP server carry a catalog of verbs from above.
const std::array<omui::cli::Verbs, 1> carried{{{"design", designer::ops::catalog, designer::ops::guide, designer::ops::listing}}};

// Runs a program (in `cwd` when given) with this process's terminal; its exit code, a record of it on `out`.
int run_program(std::string_view step, std::string_view program, std::vector<std::string> args, const std::filesystem::path& cwd, std::ostream& out,
                std::ostream& err) {
    Value::List command{Value(std::string(program))};
    for (const auto& word : args) command.push_back(Value(word));
    int code = 127;
    if (const auto found = mcpplibs::os::env::find_executable(program)) {
        mcpplibs::os::process::spawn_options options;
        options.program = *found;
        options.args = std::move(args);
        if (!cwd.empty()) options.cwd = cwd;
        options.out = options.err = mcpplibs::os::process::stdio::inherit;
        if (auto process = mcpplibs::os::process::process::spawn(options)) {
            const auto status = process->wait();
            code = status ? status->shell_code() : 1;
        } else {
            err << std::format("mstudio: {} did not start: {}\n", program, process.error().message());
        }
    } else {
        err << std::format("mstudio: `{}` is not on PATH\n", program);
    }
    out << Value{}.set("step", std::string(step)).set("command", Value(std::move(command))).set("exit", static_cast<double>(code)).json() << '\n';
    return code;
}

// The film (design.film): the application, with the designer, makes the frames and the description — the
// development player (Meng Studio's, found in the project as omui dev finds it, or on PATH) — and the engine's
// video toolkit encodes them, as a program (`meng video render`); without it the frames stay where they were made.
int design_film(const mlibs::agent::Arguments& a, std::ostream& out, std::ostream& err) {
    const std::string branch = a.value("branch").value_or("");
    const auto app = std::filesystem::current_path();
    const auto frames = app / ".omui" / "design" / "film" / (branch.empty() ? std::string("head") : branch);
    std::vector<std::string> args{"--manifest", mcpplibs::os::fs::utf8(app), "--design-film", mcpplibs::os::fs::utf8(frames)};
    if (!branch.empty()) args.insert(args.end(), {"--film-branch", branch});
    for (const std::string_view key : {"fps", "seconds"})
        if (auto given = a.value(key)) args.insert(args.end(), {std::format("--film-{}", key), *given});
    const auto players = mlibs::project::contributions(".", "omui", "dev-player");
    const auto launch = players && !players->empty() ? mlibs::project::launch_of(players->front())
                                                     : mlibs::project::launch_of({.program = "mstudio-player"});
    if (!launch || (!launch->built && (!players || players->empty()))) {
        err << "mstudio design film: no development player here — add Meng Studio's mstudio.player to the project (a dev-dependency), "
               "or put mstudio-player on PATH\n";
        return 1;
    }
    std::vector<std::string> words = launch->args;
    std::ranges::move(args, std::back_inserter(words));
    const int made = run_program("frames", launch->built ? mcpplibs::os::fs::utf8(launch->program) : std::string("mcpp"), std::move(words), launch->cwd, out, err);
    if (made != 0) return made;
    const std::string film = a.value("out").value_or("design.webm");
    const std::string description = mcpplibs::os::fs::utf8(frames / "design.video.xdef.json");
    const int rendered = run_program("film", "meng", {"video", "render", description, "--out", film}, {}, out, err);
    if (rendered == 127)
        err << std::format("mstudio: the frames are in {}; the engine's toolkit renders them: meng video render {} --out {}\n", mcpplibs::os::fs::utf8(frames),
                           description, film);
    return rendered;
}

// One of the catalog's operations, its records to `out` and what went wrong to `err`; the exit code.
int operation(std::string_view op, const mlibs::agent::Arguments& a, std::ostream& out, std::ostream& err) {
    const std::string_view name = op.substr(op.starts_with("mstudio.") ? 8 : 0);
    if (name == "design.sync") return design_sync(mcpplibs::os::fs::from_utf8(a.value("dir").value_or(".")), true, out, err);
    if (name == "design.film") return design_film(a, out, err);
    if (name == "mcp") return omui::cli::serve_mcp(a, err, carried);
    err << std::format("`{}` is no operation of mstudio's\n", op);
    return 2;
}

}  // namespace

std::span<const omui::cli::Verbs> designer_verbs() noexcept { return carried; }

void Studio::operate(std::string_view op, const mlibs::agent::Request& request, mlibs::agent::Answer& answer) {
    // What holds the terminal (a server) writes to it as it goes and answers its exit code.
    if (const auto entry = std::ranges::find(ops::catalog, op, [](const auto& e) { return e.operation.name; }); entry != ops::catalog.end() && entry->terminal) {
        const int code = operation(op, mlibs::agent::Arguments(request), live_out ? *live_out : std::cout, live_errors ? *live_errors : std::cerr);
        if (code != 0) return answer.fail("failed", std::format("{} ended with {}", op, code), code);
        return answer.result(0);
    }
    std::ostringstream out, err;
    const int code = operation(op, mlibs::agent::Arguments(request), out, err);
    // Each record it wrote is a data record of the answer; anything else, its text.
    std::istringstream lines(out.str());
    std::string text;
    for (std::string line; std::getline(lines, line);) {
        if (line.starts_with('{')) answer.data(line);
        else if (!line.empty()) text += line + "\n";
    }
    if (!text.empty()) answer.data(Value{}.set("text", text).json());
    if (code != 0) {
        std::string said = err.str();
        while (!said.empty() && said.back() == '\n') said.pop_back();
        answer.fail(code == 2 ? std::string_view("invalid-argument") : std::string_view("failed"), said.empty() ? std::format("{} ended with {}", op, code) : said);
    }
}

int run(std::span<const std::string> argv, std::ostream& out, std::ostream& err) {
    std::vector<std::string> words(argv.begin() + static_cast<std::ptrdiff_t>(std::min<std::size_t>(argv.size(), 1)), argv.end());
    if (words.empty() || words.front() == "--help" || words.front() == "-h" || words.front() == "help") {
        out << "mstudio — Meng Studio: Live Design's commands\n\n"
               "  mstudio design sync [--dir DIR]   Live Design's history carried into git as design/<branch>\n"
               "  mstudio design film [--out F] [--branch B] [--fps N] [--seconds S]   the history as a captioned film\n"
               "  mstudio agent <verb> <app> …      a running application's operations, Live Design's design.* among them\n"
               "  mstudio mcp                       omui's MCP server with Live Design's verbs as design_* tools\n\n"
               "`omui dev` starts Meng Studio's development player when Meng Studio is in the project (its designer linked).\n"
               "mstudio <command> --help describes one; mstudio find WORDS finds one.\n";
        return 0;
    }
    if (words.front() == "--version" || words.front() == "-V") {
        out << "mstudio 0.1.0\n";
        return 0;
    }
    // A running application's operations: omui's agent command with the designer's catalog carried.
    if (words.front() == "agent") {
        std::optional<std::string> dir;
        if (const auto at = std::ranges::find(words.begin() + 1, words.end(), std::string("--dir")); at != words.end() && at + 1 != words.end()) {
            dir = *(at + 1);
            words.erase(at, at + 2);
        }
        words.erase(words.begin());
        return omui::cli::agent(std::move(words), dir, out, err, carried);
    }
    Studio studio;
    studio.live_out = &out;
    studio.live_errors = &err;
    mlibs::agent::SubjectSession session({&studio}, {.command_line = true});
    // A name of two words (design sync) is one.
    if (words.size() > 1 && !words[1].starts_with("-") &&
        std::ranges::any_of(ops::catalog, [&](const auto& entry) { return entry.operation.name == std::format("mstudio.{}.{}", words[0], words[1]); })) {
        words[0] += "." + words[1];
        words.erase(words.begin() + 1);
    }
    // A name of its catalog is taken whole (`design.sync` is mstudio.design.sync).
    if (const std::string whole = words.front().starts_with("mstudio.") ? words.front() : "mstudio." + words.front();
        std::ranges::any_of(ops::catalog, [&](const auto& entry) { return entry.operation.name == whole; }))
        words.front() = whole;
    const std::vector<std::string_view> viewed(words.begin(), words.end());
    return mlibs::agent::command_line(session, viewed, out, err, {.product = "mstudio"});
}

}  // namespace mstudio::cli
