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
import mrender.film;
import mrender.rhi.sdl;
import mrender.tool;
import meng.audition;

namespace {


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
    documents.render_on([](std::string_view asked) { return mrender::rhi::sdl::drawer(asked, mrender::film::Film::shader_formats()); });
    hanim::timeline::tool::Timelines timelines;
    mrender::tool::Renderer renderer(argv.empty() ? std::filesystem::path{} : mcpplibs::os::fs::from_utf8(argv.front()));
    // Films are meng.video's toolkit, with omui's sources (a view's frames, its data kinds), composed here (films.cpp).
    const std::unique_ptr<meng::agent::Subject> films = meng::cli::films();
    meng::audition::Audition audition;  // a timeline's gain heard and seen: hanim, meng.audio and omui together
    // A toolkit is its program's subjects: the hanim command's are its documents and its timelines.
    const std::vector<std::pair<std::string_view, std::vector<meng::agent::Subject*>>> toolkits{
        {"hanim", {&documents, &timelines}}, {"mrender", {&renderer}}, {"video", {films.get()}}, {"audition", {&audition}}};
    // Each linked toolkit's own command line, the project's offered ones, `toolkits` and `mcp`: the program's
    // commands beside the linked catalogs, in the tool kernel's one tree (D-324).
    std::vector<meng::agent::Mount> mounts;
    // omui's command line is a function of its words (agent, page, the project's catalog): called as `omui` calls it.
    mounts.push_back({.name = "omui", .summary = "omui's command line: a project's commands, its documents, running applications",
                      .run = [](std::span<const std::string_view> rest, std::ostream& out, std::ostream& errors) {
                          std::vector<std::string> words{"omui"};
                          words.insert(words.end(), rest.begin(), rest.end());
                          return omui::cli::run(words, out, errors);
                      }});
    for (const auto& [name, subjects] : toolkits)
        mounts.push_back({.name = std::string(name),
                          .summary = std::format("{}'s toolkit: its own command line (`meng {} --help`)", name, name),
                          .run = [&in, name, subjects](std::span<const std::string_view> words, std::ostream& out, std::ostream& errors) {
                              meng::agent::SubjectSession session(subjects, {.command_line = true});
                              if (!words.empty() && words.front() == "mcp")
                                  return meng::agent::serve_mcp(session, in, out, {.name = std::string(name), .version = "0.1.0"});
                              // `meng video render …` as `video render …`: its words name video.render.
                              return meng::agent::command_line(session, words, out, errors,
                                                                {.product = name == "video" || name == "audition" ? std::string(name) : std::string(), .version = "0.1.0", .program = std::format("meng {}", name)});
                          }});
    // The toolkits the project offers: found by name, run as their own programs (the dependency graph read once).
    const std::vector<mlibs::project::Contribution> offers = offered();
    mounts.push_back({.name = "toolkits", .summary = "The toolkits this project offers (its dependency graph's contributions), each with its program",
                      .run = [&offers](std::span<const std::string_view>, std::ostream& out, std::ostream&) {
                          for (const auto& toolkit : offers)
                              out << std::format(R"({{"toolkit":"{}","program":"{}","package":"{}"}})", toolkit.name, toolkit.program, toolkit.package) << '\n';
                          return 0;
                      }});
    for (const auto& toolkit : offers)
        mounts.push_back({.name = toolkit.name, .summary = std::format("{}'s toolkit `{}`, run as its own program", toolkit.package, toolkit.program),
                          .run = [&in, toolkit](std::span<const std::string_view> words, std::ostream& out, std::ostream& errors) {
                              const std::vector<std::string> passed(words.begin(), words.end());
                              return run_offered(toolkit, passed, in, out, errors);
                          }});
    // A running application's catalogs carried, reached through omui's command: `meng find` and `describe` cover them.
    const omui::cli::Reached reached("meng omui");
    meng::agent::SubjectSession session({&project, &documents, &timelines, &renderer, films.get(), &audition}, {.carried = reached.carried(), .command_line = true});
    mounts.push_back({.name = "mcp", .summary = "Every linked toolkit's operations to an MCP client, on standard input and output",
                      .run = [&in, &session](std::span<const std::string_view>, std::ostream& out, std::ostream&) {
                          return meng::agent::serve_mcp(session, in, out, {.name = "meng", .version = "0.1.0"});
                      }});
    const std::vector<std::string_view> words(given.begin(), given.end());
    const int code = meng::agent::command_line(
        session, words, out, errors,
        {.version = "0.1.0", .about = "meng — the toolchain whole: every project's toolkit behind one tool kernel; an operation by its whole name runs in "
                                      "whichever linked toolkit has it.",
         .mounts = std::move(mounts)});
    // An operation none of the linked toolkits has may be a found toolkit's: say which ones the project offers.
    if (code == 1 && !words.empty() && words.front().contains('.'))
        if (!offers.empty()) {
            std::string names;
            for (const auto& toolkit : offers) names += std::format("{}`meng {} {} …`", names.empty() ? "" : ", ", toolkit.name, words.front());
            errors << std::format("meng: the project also offers toolkits not linked here; an operation of theirs runs through them: {}\n", names);
        }
    return code;
}

}  // namespace meng::cli
