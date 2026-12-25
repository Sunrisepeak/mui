// mstudio open — Meng Studio's workbench on a project (cli.cppm): hanim's documents as a built-in domain plugin, the
// project's layout or a first one (the outline beside the preview), the window of mstudio.editors.
module mstudio.cli;

import std;
import openas;
import mcpplibs.os;
import mlibs.json;
import meng.agent;
import mstudio.editors;
import mstudio.project;
import mstudio.project.worlds;
import mstudio.project.behaviors;
import mstudio.project.assets;
import mstudio.project.films;
import mstudio.project.parts;
import mstudio.project.vector;
import mstudio.project.designers;
import mstudio.project.content;
import mstudio.project.views;
import meng.agent.documents.code;
import meng.cli;
import omui;
import mstudio.plugin.cts;
import mlibs.quote;
import mlibs.rhi;
import mlibs.ts;
import mrender.film;
import mrender.rhi.sdl;

namespace mstudio::cli {

namespace {

// A replay of the project's design (`--replay`) as a built-in domain: the subject `replay`, edited by the generic
// editors and its operations, filmed by the development player as the page plays it.
struct ReplayPlugin final : Plugin {
    std::unique_ptr<mstudio::ReplayDesign> design;
    std::vector<meng::agent::Subject*> subjects() override {
        if (!design) return {};
        return {design.get()};
    }
};

// What films a project's replay: its development player, `design.film` with the replay (as `mstudio design film
// --replay`), the frames into `out`.
mstudio::ReplayOwner replay_owner(const std::filesystem::path& app, const std::filesystem::path& file) {
    return {.picture = {},
            .film = [app, file](const meng::agent::Replay&, const std::filesystem::path& out, int fps) -> std::expected<std::string, std::string> {
                std::ostringstream records, problems;
                const int made = run_player(app, {"--manifest", mcpplibs::os::fs::utf8(app), "--design-film", mcpplibs::os::fs::utf8(out), "--film-replay",
                                                  mcpplibs::os::fs::utf8(file), "--film-fps", std::to_string(fps)},
                                            records, problems);
                if (made != 0) return std::unexpected(std::format("the development player could not film it ({}): {}", made, problems.str()));
                return std::format(R"({{"out":{},"description":{}}})", mlibs::quote::json(mcpplibs::os::fs::utf8(out)),
                                   mlibs::quote::json(mcpplibs::os::fs::utf8(out / "design.video.xdef.json")));
            }};
}

// How long a frame of a window of 1152x648 points takes on the slowest device a film is made on (the CPU draws it), and
// how much `mstudio serve` holds: the engine and one window's surfaces, and of a picture's pixels the frames a WebP
// file keeps until it is written (at most 64 million of them).
constexpr std::chrono::milliseconds slowest_frame{250};
constexpr std::uint64_t             serving_bytes = std::uint64_t{2} << 30;
constexpr std::uint64_t             held_pixels = 64'000'000;

// What a live window's pictures are drawn on, on their thread: a device of their own, so that no picture holds the window's.
// It is made as the window opens; the first picture, a small one, does not wait for it.
struct PictureDevice {
    mrender::rhi::sdl::Making making;
    std::unique_ptr<mlibs::rhi::Device> device;
    bool first = true;

    void begin() {
        mrender::rhi::sdl::Options options;
        options.formats = mrender::film::Film::shader_formats(), options.hardware_only = true;
        making = mrender::rhi::sdl::create_async(mrender::rhi::sdl::environment_options(std::move(options)));
    }
    mlibs::rhi::Device* here() {
        if (std::exchange(first, false) && !(making.valid() && making.ready())) return nullptr;
        if (making.valid())
            if (auto made = making.get(); made && !(*made)->caps().software) device = std::move(*made);
        return device.get();
    }
};

// What plays recorded work beside the window: the command's own operations (`mstudio serve`) in a process of its own,
// its bounds set from what it is asked for — a request answered once every frame it steps has been drawn.
work::Processes served(std::filesystem::path program) {
    if (program.empty()) return {};
    return [program = std::move(program)](const std::filesystem::path& project, const work::Need& need) -> std::unique_ptr<meng::agent::Session> {
        const std::uint64_t pixels = std::uint64_t{need.width} * need.height;
        const double larger = std::max(1.0, static_cast<double>(pixels) / (1152.0 * 648.0));
        ServiceLimits limits;
        limits.start = std::chrono::seconds{60};
        limits.answer = std::chrono::seconds{120} + std::chrono::duration_cast<std::chrono::milliseconds>(slowest_frame * (larger * static_cast<double>(need.frames)));
        limits.memory_bytes = serving_bytes + held_pixels * 4 + pixels * 64;
        auto service = std::make_unique<Service>(ServiceLaunch{.name = "work", .program = program, .arguments = {"serve"}, .directory = project, .environment = {}, .network = false}, limits);
        service->start();
        return service;
    };
}

}  // namespace

std::vector<Domain> domains(std::function<mlibs::rhi::Device*()> draws_on, work::Processes played) {
    // A cut of recorded work is drawn by who plays the work.
    std::function<TimelinePictures(const std::filesystem::path&)> cuts;
    if (played) cuts = [played](const std::filesystem::path& project) -> TimelinePictures { return work::pictures(project, played); };
    // What hanim's documents and the films share of a project: its code, and the drawing of its shots.
    const auto shared = std::make_shared<Shared>();
    return {animation(std::move(draws_on), std::move(cuts), shared), behaviors(), views(), worlds(), material_lab(), project_assets({films()}), vector_operations(), parts(), works(std::move(played)),
            content(meng::cli::video_sources(), {}, shared)};
}

std::vector<plugin::cts::Provided> project_plugins() {
    std::vector<plugin::cts::Provided> out;
    for (Domain& domain : domains()) out.push_back({.manifest = std::move(domain.manifest), .make = std::move(domain.make)});
    return out;
}

int open_workbench(const meng::agent::Arguments& arguments, const std::filesystem::path& program, std::ostream& out, std::ostream& err) {
    const std::filesystem::path cache = mcpplibs::os::dirs::cache().value_or(std::filesystem::temp_directory_path()) / "mstudio";
    // What the project's modules and the plugins' evaluate to is kept, by this very program: opened again, only what changed
    // is run.
    if (std::error_code error; !program.empty()) {
        const auto size = std::filesystem::file_size(mcpplibs::os::fs::extended(program), error);
        const auto when = error ? std::filesystem::file_time_type() : std::filesystem::last_write_time(mcpplibs::os::fs::extended(program), error);
        if (!error) mlibs::ts::keep_evaluated(cache / "evaluated", std::format("{} {}", size, when.time_since_epoch().count()));
    }
    std::filesystem::path dir = mcpplibs::os::fs::from_utf8(arguments.value("dir").value_or("."));
    // Another's project (`--join`): this participant's copy of it, kept for the next time.
    std::optional<editors::Following::Options> follows;
    if (arguments.value("join")) {
        auto asked = joining(arguments, err);
        if (!asked) {
            err << std::format("mstudio open: {}\n", asked.error());
            return 2;
        }
        follows = std::move(*asked);
        if (!arguments.value("dir"))
            dir = mcpplibs::os::dirs::data().value_or(std::filesystem::temp_directory_path()) / "mstudio" / "shared" / follows->invitation.copy_name();
        std::error_code made;
        std::filesystem::create_directories(mcpplibs::os::fs::extended(dir), made);
    }
    const std::optional<std::string> share = arguments.value("share");
    std::optional<openas::Actor> person;
    if (const auto named = arguments.value("as")) {
        person = openas::parse(*named);
        if (!person || person->kind != openas::Kind::person) {
            err << std::format("mstudio open: `--as {}` is a person as openas writes one (person:ana)\n", *named);
            return 2;
        }
    } else if (share) {
        person = openas::Actor{openas::Kind::person, "owner", {}};
    }
    const auto pictured = std::make_shared<PictureDevice>();
    Opening opening{.directory = dir, .domains = domains({}, served(program)), .plugins = {}, .installed = installed_plugins(dir), .agreements = user_agreements(), .carried = {}, .document = arguments.value("document").value_or(""), .panes = arguments.flag("panes"),
                    .follows = std::move(follows), .person = person, .told = [&err](std::string_view what) { err << std::format("mstudio open: {}\n", what); },
                    .record = !arguments.value("png"),  // (a picture of it is no work)
                    .pictures = [program, pictured] { return domains([pictured] { return pictured->here(); }, served(program)); }};
    if (const auto given = arguments.value("plugins")) {
        opening.plugins.push_back(mcpplibs::os::fs::from_utf8(*given));
        if (std::error_code error; !std::filesystem::is_directory(mcpplibs::os::fs::extended(opening.plugins.back()), error)) {
            err << std::format("mstudio open: `--plugins {}` is no directory\n", *given);
            return 2;
        }
    }
    // The workbench's own designers, laid once in this user's cache.
    if (auto carried = designers(cache)) opening.carried = std::move(*carried);
    else err << std::format("mstudio open: without its designers: {}\n", carried.error());
    // A replay of the design (`--replay`): its steps edited in the window, filmed by the development player.
    if (const auto given = arguments.value("replay")) {
        const std::filesystem::path file = std::filesystem::absolute(mcpplibs::os::fs::from_utf8(*given));
        const mstudio::ReplayOwner owner = replay_owner(std::filesystem::absolute(dir), file);
        if (auto opened = mstudio::ReplayDesign::open(file, owner); !opened) {
            err << std::format("mstudio open: {}\n", opened.error());
            return 1;
        }
        // Read from its file each time the plugin is made (a stop and a start: what the file holds then).
        opening.domains.push_back({.manifest = domain_manifest("mstudio.replay"),
                                   .make = [file, owner](const std::filesystem::path&) -> std::unique_ptr<Plugin> {
                                       auto made = std::make_unique<ReplayPlugin>();
                                       if (auto opened = mstudio::ReplayDesign::open(file, owner)) made->design = std::move(*opened);
                                       return made;
                                   },
                                   .draws = {}});
    }
    // As one path, wherever the program was started (`mstudio open` inside a project gives `.`).
    const std::filesystem::path place = meng::agent::documents::directory_of(std::filesystem::absolute(dir));
    if (std::error_code error; !std::filesystem::is_directory(mcpplibs::os::fs::extended(place), error)) {
        err << std::format("mstudio open: `{}` is no directory: name a project's (`--dir`)\n", mcpplibs::os::fs::utf8(dir));
        return 2;
    }
    const std::string name = mcpplibs::os::fs::utf8(place.filename());
    omui::RunOptions options;
    if (const auto png = arguments.value("png")) {
        options.headless = true;
        options.png = mcpplibs::os::fs::from_utf8(*png);
    }
    // How the window runs: the options omui's own programs take, for a run that is measured on a real screen.
    if (arguments.value("gpu")) options.gpu = arguments.flag("gpu");
    if (const auto position = arguments.value("position")) {
        int x = 0, y = 0;
        const auto comma = position->find(',');
        if (comma == std::string::npos || std::from_chars(position->data(), position->data() + comma, x).ec != std::errc{} ||
            std::from_chars(position->data() + comma + 1, position->data() + position->size(), y).ec != std::errc{}) {
            err << std::format("mstudio open: `--position {}` is X,Y in the screen's coordinates (`--position 1920,0`)\n", *position);
            return 2;
        }
        options.position = std::array<int, 2>{x, y};
    }
    options.devices = !arguments.flag("no_devices");
    options.agent_name = arguments.value("agent_name").value_or(name);
    if (const auto directory = arguments.value("agent_dir")) options.agent_dir = mcpplibs::os::fs::from_utf8(*directory);
    if (const auto asked = arguments.value("agent_mode")) {
        options.agent_mode = omui::parse_agent_mode(*asked);
        if (!options.agent_mode) {
            err << std::format("mstudio open: `--agent-mode {}` is \"development\" or \"dual-user\"\n", *asked);
            return 2;
        }
    }
    if (const auto frames = arguments.value("frames")) {
        int count = 0;
        if (std::from_chars(frames->data(), frames->data() + frames->size(), count).ec != std::errc{} || count < 1) {
            err << std::format("mstudio open: `--frames {}` is a count of frames, at least 1\n", *frames);
            return 2;
        }
        options.frames = count;
    }
    if (const auto profile = arguments.value("profile")) options.profile = mcpplibs::os::fs::from_utf8(*profile);
    omui::AppSpec spec;
    spec.id = "dev.meng.studio";
    spec.title = std::format("{} — Meng Studio", name);
    spec.size = {1280, 800};
    // The window first, as it was when it closed, and then the project is read: its domains, its plugins, its first documents.
    std::unique_ptr<Project> project;
    const bool on_device = !options.headless && arguments.value("gpu").value_or("true") != "false";
    if (!options.headless) spec.launch_picture = place / ".mstudio" / "pictures" / "window.picture";
    spec.opens = [&, pictured, opening = std::make_shared<Opening>(std::move(opening))]() -> std::expected<void, std::string> {
        if (on_device) pictured->begin();
        auto opened = Project::open(std::move(*opening));
        if (!opened) {
            err << std::format("mstudio open: {}\n", opened.error());
            return std::unexpected(std::string());  // (said)
        }
        project = std::move(*opened);
        // Nothing to see in it yet: a small film to begin with, where it is no project yet, and how an agent gets here.
        project->studio().beginning.command = std::format("mstudio agent call {} '{{\"op\":\"subjects\"}}' --actor agent:<name>", options.agent_name);
        project->studio().beginning.missing = [place] { return cli::missing_entry(place); };
        if (std::error_code none; !std::filesystem::exists(mcpplibs::os::fs::extended(place / "mcpp.toml"), none))
            project->studio().beginning.write = [place, name]() -> std::expected<void, std::string> {
                return write_project(place, "film", project_name(name) ? name : "film").transform([](const auto&) {});
            };
        return {};
    };
    // Its bar is the window's title bar, on every system.
    spec.bar = [&project] { return editors::bar(project->studio()); };
    spec.frame.title_bar = 40;
    // The bar's two corners are round, the work's below it square.
    spec.frame.corners = omui::WindowFrameCorners::top;
    spec.transparent_frame = true;
    spec.view = [&project] { return editors::window(project->studio(), false); };
    // Shared with other machines (`--share HOST:PORT`, CO1): the window is the project's authority; its address and key
    // said on the output as it starts.
    const std::string address = arguments.value("address").value_or("");
    const std::string tls = arguments.value("tls").value_or("");
    spec.setup = [&project, share, address, tls, &out, &err](omui::Runtime& runtime) {
        project->attach(runtime);
        if (!share) return;
        auto options = sharing(*share, address, tls, err);
        const auto started = options ? project->share(std::move(*options)) : std::expected<meng::agent::remote::Authority*, std::string>(std::unexpected(options.error()));
        if (!started) {
            err << std::format("mstudio open: not shared: {}\n", started.error());
            return;
        }
        out << std::format(R"({{"shared":{{"at":{},"authority":{}}}}})", mlibs::quote::json((*started)->local().to_string()), mlibs::quote::json((*started)->public_key().hex())) << '\n'
            << std::flush;
    };
    // The layout's other windows (an area detached) on the desktop beside the first, followed while it runs.
    std::optional<editors::FollowedWindows> followed;
    spec.windows = [&project, &followed](omui::Windows& windows) {
        followed.emplace(project->studio(), editors::WindowsHost{.open = [&windows](std::string_view id, std::string_view title) { return windows.open(id, title); },
                                                      .close = [&windows](std::string_view id) { windows.close(id); }});
    };
    spec.teardown = [&project, &followed, pictured](omui::Runtime& runtime) {
        followed.reset();
        project->detach(runtime);
        project->studio().draws_apart({}, {});  // its thread ended, then what it drew on, while the window system is there
        pictured->device.reset(), pictured->making = {};
    };
    const int code = omui::run(std::move(spec), options);
    if (!project) return code;
    out << std::format(R"({{"dir":{},"domain":{},"exit":{}}})", mlibs::quote::json(mcpplibs::os::fs::utf8(std::filesystem::absolute(dir))),
                       mlibs::quote::json(project->studio().domain()), code)
        << '\n';
    return code;
}

}  // namespace mstudio::cli
