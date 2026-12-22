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
import mstudio.project.vector;
import mstudio.project.designers;
import omui;
import mstudio.plugin.cts;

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
                return std::format(R"({{"out":{},"description":{}}})", mlibs::json::quote(mcpplibs::os::fs::utf8(out)),
                                   mlibs::json::quote(mcpplibs::os::fs::utf8(out / "design.video.xdef.json")));
            }};
}

// The domains `mstudio open` opens.
std::vector<Domain> domains() { return {animation(), behaviors(), worlds(), material_lab(), project_assets(), vector_operations()}; }

}  // namespace

std::vector<plugin::cts::Provided> project_plugins() {
    std::vector<plugin::cts::Provided> out;
    for (Domain& domain : domains()) out.push_back({.manifest = std::move(domain.manifest), .make = std::move(domain.make)});
    return out;
}

int open_workbench(const meng::agent::Arguments& arguments, std::ostream& out, std::ostream& err) {
    const std::filesystem::path dir = mcpplibs::os::fs::from_utf8(arguments.value("dir").value_or("."));
    Opening opening{.directory = dir, .domains = domains(), .plugins = {}, .installed = installed_plugins(dir), .carried = {}, .document = arguments.value("document").value_or(""),
                    .told = [&err](std::string_view what) { err << std::format("mstudio open: {}\n", what); }};
    if (const auto given = arguments.value("plugins")) opening.plugins.push_back(mcpplibs::os::fs::from_utf8(*given));
    // The workbench's own designers, laid once in this user's cache.
    if (auto carried = designers(mcpplibs::os::dirs::cache().value_or(std::filesystem::temp_directory_path()) / "mstudio")) opening.carried = std::move(*carried);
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
    auto opened = Project::open(std::move(opening));
    if (!opened) {
        err << std::format("mstudio open: {}\n", opened.error());
        return std::filesystem::is_directory(dir) ? 1 : 2;
    }
    Project& project = **opened;
    editors::Studio& studio = project.studio();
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
    if (const auto name = arguments.value("agent_name")) options.agent_name = *name;
    if (const auto directory = arguments.value("agent_dir")) options.agent_dir = mcpplibs::os::fs::from_utf8(*directory);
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
    spec.title = "Meng Studio";
    spec.size = {1280, 800};
    spec.view = [&studio] { return editors::window(studio); };
    // Shared with other machines (`--share HOST:PORT`, CO1): the window is the workspace's authority, what participants
    // ask served each frame; its address and key said on the output as it starts.
    std::unique_ptr<meng::agent::remote::Authority> authority;
    const std::optional<std::string> share = arguments.value("share");
    const std::string address = arguments.value("address").value_or("");
    spec.setup = [&project, &studio, &authority, share, address, &out, &err](omui::Runtime& runtime) {
        project.attach(runtime);
        if (share) {
            auto started = share_workbench(studio, *share, address, err);
            if (!started) {
                err << std::format("mstudio open: not shared: {}\n", started.error());
                return;
            }
            authority = std::move(*started);
            out << std::format(R"({{"shared":{{"at":{},"authority":{}}}}})", mlibs::json::quote(authority->local().to_string()),
                               mlibs::json::quote(authority->public_key().hex()))
                << '\n' << std::flush;
            // What participants asked, served at the window's safe point, about each frame (until it stops sharing).
            auto tick = std::make_shared<std::function<void()>>();
            *tick = [&runtime, &authority, weak = std::weak_ptr<std::function<void()>>(tick)] {
                if (!authority) return;
                (void)authority->poll();
                if (const auto next = weak.lock()) runtime.ambient_after(omui::seconds(1.0 / 120.0), [next] { (*next)(); });
            };
            (*tick)();
        }
    };
    // The layout's other windows (an area detached) on the desktop beside the first, followed while it runs.
    std::optional<editors::FollowedWindows> followed;
    spec.windows = [&studio, &followed](omui::Windows& windows) {
        followed.emplace(studio, editors::WindowsHost{.open = [&windows](std::string_view id, std::string_view title) { return windows.open(id, title); },
                                                      .close = [&windows](std::string_view id) { windows.close(id); }});
    };
    spec.teardown = [&project, &studio, &followed, &authority](omui::Runtime& runtime) {
        if (authority) {
            studio.remove_subject(&authority->subject());
            authority.reset();
        }
        followed.reset();
        project.detach(runtime);
    };
    const int code = omui::run(std::move(spec), options);
    out << std::format(R"({{"dir":{},"domain":{},"exit":{}}})", mlibs::json::quote(mcpplibs::os::fs::utf8(std::filesystem::absolute(dir))),
                       mlibs::json::quote(studio.domain()), code)
        << '\n';
    return code;
}

}  // namespace mstudio::cli
