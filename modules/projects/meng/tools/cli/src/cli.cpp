// meng — the toolchain whole (convergence plan §4.5, D-203): every project's toolkit behind one tool kernel (T0).
// A toolkit's command behaves the same under it — the same library, the same request:
//
//   meng hanim document.check rise.json      is   hanim document.check rise.json
//   meng omui build --release                is   omui build --release
//   meng document.check rise.json            an operation by its whole name, whichever linked toolkit has it
//   meng subjects | find WORDS | describe X  what is here, across the linked toolkits
//   meng mcp                                 every linked toolkit's operations to an MCP client, on stdio
//
// The toolkits above the engine's own layers — gongfu's studio, Meng Studio — are not linked: they offer themselves
// in their manifests (`[package.metadata.meng.contributes] toolkit`), and meng finds them at run time in the
// dependency graph of the project it was started in (D-305, D-313):
//
//   meng gongfu-studio fighter.check DIR     is   gongfu-studio fighter.check DIR   (where the project has gongfu)
//   meng studio design sync                  is   mstudio design sync               (where it has Meng Studio)
//
// Records out, one a line; exit 0 done, 1 failed (why, and the ways out), 2 arguments that make no request.
module meng.cli;

import std;
import mcpplibs.os;
import mlibs.project;
import omui.cli;
import hanim.studio;
import hanim.timeline.tool;
import mrender.tool;
import meng.audition;

namespace {

constexpr std::string_view usage =
    "meng — the toolchain whole: every project's toolkit behind one tool kernel\n\n"
    "  meng <toolkit> <words…>    a toolkit's own command line: omui, hanim, hanim-timeline, mrender, video, audition;\n"
    "                             and those the project offers (gongfu-studio, studio, …: `meng toolkits` lists them)\n"
    "  meng <operation> <words…>  an operation by its whole name (document.check, effect.preview, video.render …)\n"
    "  meng subjects | find WORDS | describe NAME   what is here, across the toolkits\n"
    "  meng mcp                   every toolkit's operations to an MCP client, on stdio\n";

// The toolkits the project offers meng (found in its dependency graph, never linked): each name and how it starts.
std::vector<mlibs::project::Contribution> offered() {
    auto found = mlibs::project::contributions(".", "meng", "toolkit");
    return found ? std::move(*found) : std::vector<mlibs::project::Contribution>{};
}

// A found toolkit's own command line, its words passed on: its output relayed, its exit code answered. A person's
// terminal (this program's own streams) is the toolkit's; a caller's streams get what it wrote.
int run_offered(const mlibs::project::Contribution& toolkit, std::span<const std::string> words, std::istream& in, std::ostream& out, std::ostream& errors) {
    const auto launch = mlibs::project::launch_of(toolkit);
    if (!launch) {
        errors << std::format("meng: {} offers the toolkit `{}`, and nothing starts it: put {} on PATH, or mcpp\n", toolkit.package, toolkit.name, toolkit.program);
        return 1;
    }
    mcpplibs::os::process::spawn_options options;
    options.program = launch->program;
    options.args = launch->args;
    options.args.insert(options.args.end(), words.begin(), words.end());
    if (!launch->cwd.empty()) options.cwd = launch->cwd;
    if (&out == &std::cout && &in == &std::cin) {
        options.in = options.out = options.err = mcpplibs::os::process::stdio::inherit;
        auto process = mcpplibs::os::process::process::spawn(options);
        if (!process) {
            errors << std::format("meng: {} did not start: {}\n", toolkit.program, process.error().message());
            return 1;
        }
        const auto status = process->wait();
        return status ? status->shell_code() : 1;
    }
    const std::string input{std::istreambuf_iterator<char>(in), {}};
    auto ran = mcpplibs::os::process::run(std::move(options), input);
    if (!ran) {
        errors << std::format("meng: {} did not start: {}\n", toolkit.program, ran.error().message());
        return 1;
    }
    out << ran->out;
    errors << ran->err;
    return ran->status.shell_code();
}

}  // namespace

namespace meng::cli {

int run(std::span<const std::string> argv, std::istream& in, std::ostream& out, std::ostream& errors) {
    const std::vector<std::string> given(argv.begin() + static_cast<std::ptrdiff_t>(std::min<std::size_t>(argv.size(), 1)), argv.end());
    // Each toolkit's subject, as its own program makes it; fidelity.run runs model.look in this program, which has it.
    omui::cli::Project project;
    hanim::studio::Documents documents;
    hanim::timeline::tool::Timelines timelines;
    mrender::tool::Renderer renderer(argv.empty() ? std::filesystem::path{} : mcpplibs::os::fs::from_utf8(argv.front()));
    // Films are meng.video's toolkit, with omui's sources (a view's frames, its data kinds), composed here (films.cpp).
    const std::unique_ptr<mlibs::agent::Subject> films = meng::cli::films();
    meng::audition::Audition audition;  // a timeline's gain heard and seen: hanim, meng.audio and omui together
    const std::vector<std::pair<std::string_view, mlibs::agent::Subject*>> toolkits{
        {"hanim", &documents}, {"hanim-timeline", &timelines}, {"mrender", &renderer}, {"video", films.get()}, {"audition", &audition}};
    if (!given.empty()) {
        // omui's command line is a function of its words (agent, page, the project's catalog): called as `omui` calls it.
        if (given.front() == "omui") {
            std::vector<std::string> words{"omui"};
            words.insert(words.end(), given.begin() + 1, given.end());
            return omui::cli::run(words, out, errors);
        }
        if (const auto toolkit = std::ranges::find(toolkits, std::string_view(given.front()), &std::pair<std::string_view, mlibs::agent::Subject*>::first);
            toolkit != toolkits.end()) {
            mlibs::agent::SubjectSession session({toolkit->second}, {.command_line = true});
            const std::vector<std::string_view> words(given.begin() + 1, given.end());
            if (!words.empty() && words.front() == "mcp")
                return mlibs::agent::serve_mcp(session, in, out, {.name = std::string(toolkit->first), .version = "0.1.0"});
            // `meng video render …` as `video render …`: its words name video.render.
            return mlibs::agent::command_line(session, words, out, errors, {.product = toolkit->first == "video" || toolkit->first == "audition" ? std::string(toolkit->first) : std::string()});
        }
        // The toolkits the project offers: found by name, run as their own programs.
        if (given.front() == "toolkits") {
            for (const auto& toolkit : offered())
                out << std::format(R"({{"toolkit":"{}","program":"{}","package":"{}"}})", toolkit.name, toolkit.program, toolkit.package) << '\n';
            return 0;
        }
        const auto found = offered();
        if (const auto toolkit = std::ranges::find(found, given.front(), &mlibs::project::Contribution::name); toolkit != found.end())
            return run_offered(*toolkit, std::span(given).subspan(1), in, out, errors);
    }
    if (given.empty() || given.front() == "--help" || given.front() == "-h" || given.front() == "help") {
        out << usage;
        return 0;
    }
    mlibs::agent::SubjectSession session({&project, &documents, &timelines, &renderer, films.get(), &audition}, {.command_line = true});
    const std::vector<std::string_view> words(given.begin(), given.end());
    if (words.front() == "mcp") return mlibs::agent::serve_mcp(session, in, out, {.name = "meng", .version = "0.1.0"});
    const int code = mlibs::agent::command_line(session, words, out, errors);
    // An operation none of the linked toolkits has may be a found toolkit's: say which ones the project offers.
    if (code == 1 && words.front().contains('.'))
        if (const auto found = offered(); !found.empty()) {
            std::string names;
            for (const auto& toolkit : found) names += std::format("{}`meng {} {} …`", names.empty() ? "" : ", ", toolkit.name, words.front());
            errors << std::format("meng: the project also offers toolkits not linked here; an operation of theirs runs through them: {}\n", names);
        }
    return code;
}

}  // namespace meng::cli
