// mstudio — Meng Studio's command line (D-294). Live Design's commands, over omui's: its catalog's operations
// (`mstudio design sync`, `mstudio design film`, `mstudio mcp`) through the tool kernel's command line, whose tree,
// help and sheets are made from the catalog (D-324), and `mstudio agent <verb> <app> …`, omui's agent command with
// the designer's catalog carried (design.* typed).
//
// Records out, one a line; exit 0 done, 1 failed (why, and the ways out), 2 arguments that make no request.
module mstudio.cli;

import std;
import openas;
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

}  // namespace

// The application's frames made by its development player (Meng Studio's, found in the project as omui dev finds it,
// or on PATH), with the designer: `player_args` after the launch's own.
int run_player(const std::filesystem::path& app, std::vector<std::string> player_args, std::ostream& out, std::ostream& err) {
    const auto players = mlibs::project::contributions(mcpplibs::os::fs::utf8(app), "omui", "dev-player");
    const auto launch = players && !players->empty() ? mlibs::project::launch_of(players->front())
                                                     : mlibs::project::launch_of({.program = "mstudio-player"});
    if (!launch || (!launch->built && (!players || players->empty()))) {
        err << "mstudio: no development player here — add Meng Studio's mstudio.player to the project (a dev-dependency), "
               "or put mstudio-player on PATH\n";
        return 1;
    }
    std::vector<std::string> words = launch->args;
    std::ranges::move(player_args, std::back_inserter(words));
    return run_program("frames", launch->built ? mcpplibs::os::fs::utf8(launch->program) : std::string("mcpp"), std::move(words), launch->cwd, out, err);
}

namespace {

// The film (design.film): the application, with the designer, makes the frames and the description — the
// development player — and the engine's video toolkit encodes them, as a program (`meng video render`); without it the
// frames stay where they were made. A replay (`replay`) is filmed as the page plays it, its frames beside it.
int design_film(const meng::agent::Arguments& a, std::ostream& out, std::ostream& err) {
    const std::string branch = a.value("branch").value_or("");
    const auto app = std::filesystem::current_path();
    const std::string replay = a.value("replay").value_or("");
    std::filesystem::path frames = app / ".omui" / "design" / "film" / (branch.empty() ? std::string("head") : branch);
    if (!replay.empty()) {
        const std::filesystem::path file = std::filesystem::absolute(mcpplibs::os::fs::from_utf8(replay));
        std::string stem = mcpplibs::os::fs::utf8(file.filename());
        if (const auto dot = stem.find('.'); dot != std::string::npos) stem.resize(dot);
        frames = file.parent_path() / std::format("{}.film", stem);
    }
    std::vector<std::string> args{"--manifest", mcpplibs::os::fs::utf8(app), "--design-film", mcpplibs::os::fs::utf8(frames)};
    if (!branch.empty()) args.insert(args.end(), {"--film-branch", branch});
    if (!replay.empty()) args.insert(args.end(), {"--film-replay", mcpplibs::os::fs::utf8(std::filesystem::absolute(mcpplibs::os::fs::from_utf8(replay)))});
    for (const std::string_view key : {"fps", "seconds"})
        if (auto given = a.value(key)) args.insert(args.end(), {std::format("--film-{}", key), *given});
    if (const int made = run_player(app, std::move(args), out, err); made != 0) return made;
    const std::string film = a.value("out").value_or("design.webm");
    const std::string description = mcpplibs::os::fs::utf8(frames / "design.video.xdef.json");
    const int rendered = run_program("film", "meng", {"video", "render", description, "--out", film}, {}, out, err);
    if (rendered == 127)
        err << std::format("mstudio: the frames are in {}; the engine's toolkit renders them: meng video render {} --out {}\n", mcpplibs::os::fs::utf8(frames),
                           description, film);
    return rendered;
}

// One of the catalog's operations, its records to `out` and what went wrong to `err`; the exit code.
int operation(std::string_view op, const meng::agent::Arguments& a, const openas::Actor& actor, const std::filesystem::path& program, std::ostream& out, std::ostream& err,
              std::shared_ptr<void>& played) {
    const std::string_view name = op.substr(op.starts_with("mstudio.") ? 8 : 0);
    if (name == "design.sync") return design_sync(mcpplibs::os::fs::from_utf8(a.value("dir").value_or(".")), true, out, err);
    if (name == "design.film") return design_film(a, out, err);
    if (name == "new") return project_new(a, actor, out, err);
    if (name == "check") return project_check(a, out, err);
    if (name == "render") return project_render(a, out, err);
    if (name == "open") return open_workbench(a, program, out, err);
    if (name == "work.list") return work_list(a, out, err);
    if (name == "work.cut") return work_cut(a, out, err);
    if (name == "work.still") return work_still(a, out, err, played);
    if (name == "work.film") return work_film(a, out, err);
    if (name == "plugin.new") return plugin_new(a, actor, out, err);
    if (name == "plugin.check") return plugin_check(a, out, err);
    if (name == "plugin.index") return plugin_index(a, out, err);
    if (name == "plugin.list") return plugin_list(a, out, err);
    if (name == "plugin.dev") return plugin_dev(a, out, err);
    if (name == "mcp") return omui::cli::serve_mcp(a, err, carried);
    if (name == "serve") {
        // Another program's own: what it asks is asked as whoever started it.
        Studio asked;
        meng::agent::SubjectSession session({&asked}, {.actor = actor});
        return meng::agent::serve(session, std::cin, out);
    }
    if (name == "connect") return connect(a, out, err);
    if (name == "pack") return pack(a, out, err);
    if (name == "install") return install(a, out, err);
    if (name == "join") return join(a, out, err);
    if (name == "relay") return relay(a, out, err);
    err << std::format("`{}` is no operation of mstudio's\n", op);
    return 2;
}

}  // namespace

std::span<const omui::cli::Verbs> designer_verbs() noexcept { return carried; }

void Studio::operate(std::string_view op, const meng::agent::Request& request, meng::agent::Answer& answer) {
    // What holds the terminal (a server) writes to it as it goes and answers its exit code.
    if (const auto entry = std::ranges::find(ops::catalog, op, [](const auto& e) { return e.operation.name; }); entry != ops::catalog.end() && entry->terminal) {
        const int code = operation(op, meng::agent::Arguments(request), request.actor, program, live_out ? *live_out : std::cout, live_errors ? *live_errors : std::cerr, played_);
        if (code != 0) return answer.fail("failed", std::format("{} ended with {}", op, code), code);
        return answer.result(0);
    }
    std::ostringstream out, err;
    const int code = operation(op, meng::agent::Arguments(request), request.actor, program, out, err, played_);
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
        answer.fail(code == 2 ? std::string_view("invalid-argument") : std::string_view("failed"), said.empty() ? std::format("{} ended with {}", op, code) : said, code);
    }
}

int run(std::span<const std::string> argv, std::ostream& out, std::ostream& err) {
    const std::vector<std::string> words(argv.begin() + static_cast<std::ptrdiff_t>(std::min<std::size_t>(argv.size(), 1)), argv.end());
    // A running application's operations: omui's agent command with the designer's catalog carried.
    const auto running = [](std::span<const std::string_view> rest, std::ostream& out, std::ostream& err) {
        std::vector<std::string> words(rest.begin(), rest.end());
        std::optional<std::string> dir;
        if (const auto at = std::ranges::find(words, std::string("--dir")); at != words.end() && at + 1 != words.end()) {
            dir = *(at + 1);
            words.erase(at, at + 2);
        }
        return omui::cli::agent(std::move(words), dir, out, err, carried);
    };
    Studio studio;
    // Started by a path, or found on PATH by the name it was started with.
    if (!argv.empty()) {
        const std::filesystem::path started = mcpplibs::os::fs::from_utf8(argv.front());
        std::error_code error;
        if (started.has_parent_path()) studio.program = std::filesystem::absolute(started, error);
        else if (const auto found = mcpplibs::os::env::find_executable(argv.front())) studio.program = *found;
    }
    studio.live_out = &out;
    studio.live_errors = &err;
    // A running application's catalogs carried, the designer's among them: `mstudio find` and `describe` cover them.
    const omui::cli::Reached reached("mstudio", carried);
    // A person's command line: the person at the terminal asks (an agent reaches these operations through its own session).
    meng::agent::SubjectSession session({&studio}, {.carried = reached.carried(), .actor = {openas::Kind::person, "user", {}}, .command_line = true});
    const std::vector<std::string_view> viewed(words.begin(), words.end());
    return meng::agent::command_line(
        session, viewed, out, err,
        {.product = "mstudio",
         .version = "0.1.0",
         .about = "Meng Studio: Live Design's commands. `omui dev` starts its development player when it is in the project (its designer linked).",
         .mounts = {{.name = "agent", .summary = "A running application's operations, Live Design's design.* among them", .run = running}}});
}

}  // namespace mstudio::cli
